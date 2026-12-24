#include "snurra/follower_view.h"

#include <QContextMenuEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QTimer>

#include <algorithm>
#include <cmath>

#include "snurra/clock.h"
#include "snurra/controls.h"
#include "snurra/follower.h"
#include "snurra/follower_overview.h"
#include "snurra/in_window.h"

namespace {
constexpr double BEATS = 15, BEFORE = 3;   /* across it, and of those gone by */
}

snurra_follower_view::snurra_follower_view(std::function<snurra_follower *()> follower, int rows, QWidget *parent)
        : QWidget(parent), m_follower(std::move(follower)), m_rows(rows), m_timer(new QTimer(this)) {
	setAccessibleName(tr("What it plays to and what it plays"));
	setToolTip(tr("What is coming: grey, what it listens to in the track; over it, what it will play. The thick lines are where it takes a bar to begin: press a beat to say it begins there. Kept for the track"));
	setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	QFont small = font();
	snurra_scale_font(small, 0.8);
	setFont(small);
	setCursor(Qt::PointingHandCursor);
	snurra_menu_on_hold(this);
	m_timer->setInterval(33);
	connect(m_timer, &QTimer::timeout, this, [this] {
		snurra_follower *one = m_follower ? m_follower() : nullptr;
		const bool going = one && one->on() && one->heard_now(m_now, snurra_clock_us());
		if (going || m_going) update();
		m_going = going;
	});
}

int snurra_follower_view::said_height() const { return fontMetrics().height() + 2; }

QSize snurra_follower_view::sizeHint() const {
	return { 240, said_height() + m_rows * std::max(14, fontMetrics().height() * 3 / 2) };
}

QSize snurra_follower_view::minimumSizeHint() const { return { 1, sizeHint().height() }; }

double snurra_follower_view::beat_at(double x) const { return m_now - BEFORE + x / std::max(1, width()) * BEATS; }
double snurra_follower_view::x_of(double beat) const { return (beat - m_now + BEFORE) / BEATS * width(); }

void snurra_follower_view::showEvent(QShowEvent *event) {
	QWidget::showEvent(event);
	m_timer->start();
}

void snurra_follower_view::hideEvent(QHideEvent *event) {
	QWidget::hideEvent(event);
	m_timer->stop();
}

void snurra_follower_view::paintEvent(QPaintEvent *) {
	QPainter painter(this);
	painter.setRenderHint(QPainter::Antialiasing);
	painter.fillRect(rect(), palette().color(QPalette::Base));
	const QColor text = palette().color(QPalette::Text), faint = palette().color(QPalette::Disabled, QPalette::Text), play = palette().color(QPalette::Highlight);
	/* Its words as the overview's, not in the disabled text, which on a
	 * light desktop all but vanished (2026-12-24). */
	const QColor quiet = snurra_follower_overview::dimmed(text, palette().color(QPalette::Base));
	snurra_follower *one = m_follower ? m_follower() : nullptr;
	const int top = said_height();
	if (!m_going || !one) {
		painter.setPen(quiet);
		painter.drawText(rect().adjusted(4, 0, -4, 0), Qt::AlignCenter | Qt::TextWordWrap, one && one->on() ? tr("Nothing with a beat is heard") : tr("Off"));
		return;
	}
	const std::vector<QString> names = one->rows();
	const double high = double(height() - top) / double(std::max<size_t>(1, names.size()));
	const int64_t first = int64_t(std::floor((m_now - BEFORE) / 4)), last = int64_t(std::floor((m_now - BEFORE + BEATS) / 4));
	for (size_t r = 0; r < names.size(); ++r) {
		const double bottom = top + high * double(r + 1) - 1;
		for (int64_t bar = first; bar <= last; ++bar) {
			snurra_follower::row_t row;
			one->row(int(r), bar, row);
			if (!row.known) continue;
			const double from = x_of(4 * double(bar)), step = x_of(4 * double(bar) + 1) - from;
			painter.setPen(Qt::NoPen);
			QColor grey = text;
			grey.setAlphaF(0.28f);
			painter.setBrush(grey);
			for (size_t i = 0; i < row.heard.size(); ++i) {
				const double tall = row.heard[i] * (high - 3), wide = 4 * step / double(row.heard.size());
				if (tall > 0.5) painter.drawRect(QRectF(from + double(i) * wide, bottom - tall, wide, tall));
			}
			for (size_t s = 0; s < 16; ++s) {
				if (row.plays[s] <= 0) continue;
				const double at = from + double(s) * step / 4, beat = 4 * double(bar) + double(s) / 4, tall = std::max(0.25f, row.plays[s]) * (high - 3);
				/* Just played: bright for a moment. */
				const double since = m_now - beat;
				painter.setBrush(since >= 0 && since < 0.2 ? play.lighter(150) : since >= 0 ? play.darker(150) : play);
				painter.drawRect(QRectF(at, bottom - tall, std::max(2.0, step / 12), tall));
			}
		}
		painter.setPen(faint);
		painter.drawLine(QPointF(0, bottom + 0.5), QPointF(width(), bottom + 0.5));
		painter.setPen(text);
		painter.drawText(QRectF(3, bottom - high, width(), high), Qt::AlignLeft | Qt::AlignVCenter, names[r]);
	}
	for (int64_t beat = int64_t(std::ceil(m_now - BEFORE)); double(beat) <= m_now - BEFORE + BEATS; ++beat) {
		const bool begins = ((beat % 4) + 4) % 4 == 0;
		const double x = x_of(double(beat));
		painter.setPen(QPen(begins ? text : faint, begins ? 2 : 1));
		painter.drawLine(QPointF(x, begins ? 0 : top), QPointF(x, height()));
		if (begins && beat >= 0) painter.drawText(QPointF(x + 4, fontMetrics().ascent() + 1), QString::number(beat / 4 + 1));
	}
	painter.setPen(QPen(snurra_mark_on(QColor(0xe0, 0x30, 0x30), palette().color(QPalette::Base)), 2));
	painter.drawLine(QPointF(x_of(m_now), 0), QPointF(x_of(m_now), height()));
	/* What it keeps time by, said at the right. */
	const snurra_follower::lead_t lead = one->lead();
	const QString by = lead.moving() ? tr("the beat as played") : tr("%1 BPM").arg(lead.grid.bpm(), 0, 'f', 1);
	const QString bars = one->one_pressed() ? tr("bars as you said") : tr("bars by ear");
	const QString said = by + QStringLiteral(", ") + bars;
	const int wide = fontMetrics().horizontalAdvance(said);
	if (wide + 8 < width() / 2) {
		painter.fillRect(QRect(width() - wide - 8, 0, wide + 8, top - 1), palette().color(QPalette::Base));
		painter.setPen(quiet);
		painter.drawText(QRect(0, 0, width() - 4, top), Qt::AlignRight | Qt::AlignVCenter, said);
	}
}

void snurra_follower_view::mouseReleaseEvent(QMouseEvent *event) {
	snurra_follower *one = m_follower ? m_follower() : nullptr;
	if (event->button() != Qt::LeftButton || !m_going || !one || !rect().contains(event->position().toPoint())) return;
	one->set_one_at(int64_t(std::lround(beat_at(event->position().x()))) + one->one());
}

void snurra_follower_view::contextMenuEvent(QContextMenuEvent *event) {
	snurra_follower *one = m_follower ? m_follower() : nullptr;
	if (!one) return;
	QMenu menu(this);
	QAction *again = menu.addAction(tr("Find where the bars begin by ear again"));
	again->setEnabled(one->one_pressed());
	connect(again, &QAction::triggered, this, [this] {
		if (snurra_follower *now = m_follower ? m_follower() : nullptr) now->find_one();
	});
	snurra_exec_menu(&menu, this, event->globalPos());
}
