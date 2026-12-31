/*
 * A bar of drums written by hand (drum_steps.h).
 */
#include "snurra/drum_steps.h"

#include <QAccessible>
#include <QKeyEvent>
#include <QLoggingCategory>
#include <QMouseEvent>
#include <QPainter>
#include <QStringList>

#include <algorithm>
#include <cmath>

#include "snurra/controls.h"

Q_LOGGING_CATEGORY(drum_steps_log, "snurra.drum.steps", QtInfoMsg)

namespace {
/* Drawn up or down by this many pixels: from nothing to all. */
constexpr int DRAW_ALL = 80;
constexpr float USUAL = 0.8f;
/* The parts top to foot: the hat, the snare, the kick. */
int row_of(int part) {
	return SNURRA_DRUM_PARTS - 1 - part;
}

QString part_name(int part) {
	switch (part) {
	case SNURRA_DRUM_KICK: return snurra_drum_steps::tr("kick");
	case SNURRA_DRUM_SNARE: return snurra_drum_steps::tr("snare");
	default: break;
	}
	return snurra_drum_steps::tr("hat");
}
} // namespace

snurra_drum_steps::snurra_drum_steps(QWidget *parent) : QWidget(parent) {
	setObjectName(QStringLiteral("snurra-drum-steps"));
	setFocusPolicy(Qt::StrongFocus);
	setAccessibleName(tr("Drum steps"));
	setToolTip(tr("Sixteen steps a part: a click turns one on or off, held and drawn up or down it is louder or softer; the arrows, Space and Page Up or Down do the same"));
	setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
	for (auto &step : m_was) step.fill(USUAL);
	setAccessibleDescription(said());
}

void snurra_drum_steps::set_bar(const snurra_drum_bar &bar) {
	m_bar = bar;
	for (int s = 0; s < 16; ++s)
		for (int part = 0; part < SNURRA_DRUM_PARTS; ++part)
			if (m_bar[size_t(s)].velocity[size_t(part)] > 0) m_was[size_t(s)][size_t(part)] = m_bar[size_t(s)].velocity[size_t(part)];
	setAccessibleDescription(said());
	update();
}

QSize snurra_drum_steps::sizeHint() const {
	const int line = fontMetrics().height();
	return QSize(line * 3 + 16 * line * 2, SNURRA_DRUM_PARTS * line * 2 + 4);
}

QSize snurra_drum_steps::minimumSizeHint() const {
	const int line = fontMetrics().height();
	/* A finger's least on a phone of 360: 20 by 32 a step. */
	return QSize(fontMetrics().horizontalAdvance(tr("snare")) + 8 + 16 * 18, SNURRA_DRUM_PARTS * std::max(28, line + 8));
}

QRect snurra_drum_steps::cell(int part, int step) const {
	const int names = fontMetrics().horizontalAdvance(tr("snare")) + 8;
	const double wide = double(width() - names) / 16;
	const double high = double(height()) / SNURRA_DRUM_PARTS;
	const int row = row_of(part);
	const int x0 = names + int(std::lround(step * wide)), x1 = names + int(std::lround((step + 1) * wide));
	const int y0 = int(std::lround(row * high)), y1 = int(std::lround((row + 1) * high));
	return QRect(x0, y0, x1 - x0, y1 - y0).adjusted(1, 1, -1, -1);
}

bool snurra_drum_steps::at(const QPoint &point, int &part, int &step) const {
	for (part = 0; part < SNURRA_DRUM_PARTS; ++part)
		for (step = 0; step < 16; ++step)
			if (cell(part, step).adjusted(-1, -1, 1, 1).contains(point)) return true;
	return false;
}

QString snurra_drum_steps::said() const {
	const float velocity = m_bar[size_t(m_step)].velocity[size_t(m_part)];
	if (velocity <= 0) return tr("%1, step %2 of 16: off").arg(part_name(m_part)).arg(m_step + 1);
	return tr("%1, step %2 of 16: %3 %").arg(part_name(m_part)).arg(m_step + 1).arg(int(std::lround(velocity * 100)));
}

void snurra_drum_steps::set_velocity(int part, int step, float velocity) {
	velocity = std::clamp(velocity, 0.0f, 1.0f);
	/* Under a hundredth is off: what the settings keep. */
	if (velocity < 0.01f) velocity = 0;
	float &now = m_bar[size_t(step)].velocity[size_t(part)];
	if (now == velocity) return;
	if (velocity > 0) m_was[size_t(step)][size_t(part)] = velocity;
	now = velocity;
	qCDebug(drum_steps_log, "%s step %d set to %.2f by a hand", qPrintable(part_name(part)), step + 1, double(velocity));
	if (part == m_part && step == m_step) {
		setAccessibleDescription(said());
		QAccessibleValueChangeEvent told(this, said());
		QAccessible::updateAccessibility(&told);
	}
	update();
	emit edited();
}

void snurra_drum_steps::write(int part, int step, float velocity) {
	if (part < 0 || part >= SNURRA_DRUM_PARTS || step < 0 || step >= 16) return;
	set_velocity(part, step, velocity);
}

void snurra_drum_steps::focus_on(int part, int step) {
	m_part = std::clamp(part, 0, SNURRA_DRUM_PARTS - 1);
	m_step = (step % 16 + 16) % 16;
	setAccessibleDescription(said());
	QAccessibleEvent told(this, QAccessible::DescriptionChanged);
	QAccessible::updateAccessibility(&told);
	update();
}

void snurra_drum_steps::paintEvent(QPaintEvent *) {
	QPainter painter(this);
	painter.setRenderHint(QPainter::Antialiasing);
	const QPalette &colours = palette();
	const QColor ground = colours.color(QPalette::Base);
	painter.fillRect(rect(), ground);
	/* The marks at 3 to 1 on their ground at the least: an empty step's
	 * edge, a beat's first step stronger, the one playing lit. */
	const QColor edge = snurra_mark_on(colours.color(QPalette::PlaceholderText), ground, 3);
	const QColor on = snurra_mark_on(colours.color(QPalette::Highlight), ground, 3);
	const QColor words = colours.color(QPalette::Text);
	const int now = playing ? playing() : -1;
	painter.setPen(words);
	for (int part = 0; part < SNURRA_DRUM_PARTS; ++part) {
		const QRect first = cell(part, 0);
		painter.drawText(QRect(2, first.top(), first.left() - 4, first.height()), Qt::AlignVCenter | Qt::AlignLeft, part_name(part));
	}
	for (int step = 0; step < 16; ++step) {
		if (step == now) {
			QColor lit = on;
			lit.setAlphaF(0.3f);
			painter.fillRect(cell(SNURRA_DRUM_HAT, step).united(cell(SNURRA_DRUM_KICK, step)), lit);
		}
		for (int part = 0; part < SNURRA_DRUM_PARTS; ++part) {
			const QRect one = cell(part, step);
			const float velocity = m_bar[size_t(step)].velocity[size_t(part)];
			if (velocity > 0) {
				/* How hard, as how much of the step is filled from its foot. */
				const int high = std::max(3, int(std::lround(one.height() * velocity)));
				painter.fillRect(QRect(one.left(), one.bottom() - high + 1, one.width(), high), on);
			}
			painter.setPen(QPen(step % 4 == 0 ? words : edge, step % 4 == 0 ? 1.5 : 1));
			painter.setBrush(Qt::NoBrush);
			painter.drawRect(QRectF(one).adjusted(0.5, 0.5, -0.5, -0.5));
		}
	}
	if (hasFocus()) {
		painter.setPen(QPen(words, 2, Qt::DotLine));
		painter.drawRect(QRectF(cell(m_part, m_step)).adjusted(2, 2, -2, -2));
	}
}

void snurra_drum_steps::mousePressEvent(QMouseEvent *event) {
	int part = 0, step = 0;
	if (event->button() != Qt::LeftButton || !at(event->position().toPoint(), part, step)) return QWidget::mousePressEvent(event);
	m_held_part = part;
	m_held_step = step;
	m_held_at = event->position().toPoint();
	m_drawn = false;
	focus_on(part, step);
	/* Off: on at once, at what it had; on, drawn or let go to turn off. */
	const float was = m_bar[size_t(step)].velocity[size_t(part)];
	m_turned_on = was <= 0;
	if (m_turned_on) set_velocity(part, step, m_was[size_t(step)][size_t(part)]);
	m_held_from = m_bar[size_t(step)].velocity[size_t(part)];
	event->accept();
}

void snurra_drum_steps::mouseMoveEvent(QMouseEvent *event) {
	if (m_held_part < 0) return QWidget::mouseMoveEvent(event);
	const int up = m_held_at.y() - event->position().toPoint().y();
	if (!m_drawn && std::abs(up) < 6) return;
	m_drawn = true;
	set_velocity(m_held_part, m_held_step, std::max(0.05f, m_held_from + float(up) / DRAW_ALL));
}

void snurra_drum_steps::mouseReleaseEvent(QMouseEvent *event) {
	if (m_held_part < 0) return QWidget::mouseReleaseEvent(event);
	if (!m_drawn && !m_turned_on) set_velocity(m_held_part, m_held_step, 0);
	m_held_part = m_held_step = -1;
}

void snurra_drum_steps::keyPressEvent(QKeyEvent *event) {
	const float now = m_bar[size_t(m_step)].velocity[size_t(m_part)];
	switch (event->key()) {
	case Qt::Key_Left: focus_on(m_part, m_step - 1); break;
	case Qt::Key_Right: focus_on(m_part, m_step + 1); break;
	/* Up the screen is the hat, the part after. */
	case Qt::Key_Up: focus_on(std::min(SNURRA_DRUM_PARTS - 1, m_part + 1), m_step); break;
	case Qt::Key_Down: focus_on(std::max(0, m_part - 1), m_step); break;
	case Qt::Key_Space:
	case Qt::Key_Return:
	case Qt::Key_Enter: set_velocity(m_part, m_step, now > 0 ? 0 : m_was[size_t(m_step)][size_t(m_part)]); break;
	case Qt::Key_PageUp:
	case Qt::Key_Plus: set_velocity(m_part, m_step, now + 0.1f); break;
	case Qt::Key_PageDown:
	case Qt::Key_Minus: set_velocity(m_part, m_step, std::max(now > 0 ? 0.05f : 0.0f, now - 0.1f)); break;
	default: return QWidget::keyPressEvent(event);
	}
	event->accept();
}

QString snurra_drum_steps_text(const snurra_drum_bar &bar) {
	QStringList parts;
	for (int part = 0; part < SNURRA_DRUM_PARTS; ++part) {
		QStringList steps;
		for (const snurra_drum_step &step : bar) steps << QString::number(std::lround(step.velocity[size_t(part)] * 100));
		parts << steps.join(QLatin1Char(','));
	}
	return parts.join(QLatin1Char('|'));
}

bool snurra_drum_steps_read(const QString &text, snurra_drum_bar &bar) {
	const QStringList parts = text.split(QLatin1Char('|'));
	if (parts.size() != SNURRA_DRUM_PARTS) return false;
	snurra_drum_bar read{};
	for (int part = 0; part < SNURRA_DRUM_PARTS; ++part) {
		const QStringList steps = parts[part].split(QLatin1Char(','));
		if (steps.size() != 16) return false;
		for (int s = 0; s < 16; ++s) {
			bool number = false;
			const int hundredths = steps[s].toInt(&number);
			if (!number || hundredths < 0 || hundredths > 100) return false;
			read[size_t(s)].velocity[size_t(part)] = float(hundredths) / 100.0f;
		}
	}
	bar = read;
	return true;
}
