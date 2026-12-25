#include "snurra/deck_waves.h"
#include "snurra/in_window.h"
#include "snurra/controls.h"
#include "snurra/tile.h"
#include "snurra/wave_style.h"

#include <QContextMenuEvent>
#include <QHash>
#include <QMouseEvent>
#include <QMenu>
#include <QPainter>
#include <QSettings>
#include <QTimer>
#include <QHelpEvent>
#include <QToolTip>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

/* `mark` as snurra_mark_on() makes it stand out from `ground`, kept: the
 * lanes are painted at each frame, four of them with their cues, lamps
 * and playheads, and the search for a shade that reads was some sixty
 * of them a frame. A few colours on a ground or two; let go of past a
 * hundred, as palettes and cue colours come and go. The GUI thread's. */
QColor seen_on(const QColor &mark, const QColor &ground) {
	static QHash<quint64, QRgb> seen;
	const quint64 key = (quint64(mark.rgba()) << 32) | ground.rgba();
	if (const auto found = seen.constFind(key); found != seen.constEnd()) return QColor::fromRgba(*found);
	if (seen.size() > 100) seen.clear();
	const QColor put = snurra_mark_on(mark, ground);
	seen.insert(key, put.rgba());
	return put;
}

} /* namespace */

snurra_deck_waves::snurra_deck_waves(QWidget *parent) : snurra_drawn(parent) {
	setObjectName(QStringLiteral("snurra-deck-waves"));
	setAccessibleName(tr("The decks' waveforms"));
	/* What a screen reader hears of it: each deck's place in its track,
	 * and whether it plays, as a tile's waveform says its own. */
	snurra_say_state(this, QAccessible::Graphic, [this] {
		QStringList said;
		for (int i = 0; i < deck_count(); ++i) {
			deck where;
			if (fill) fill(i, where);
			const QString name = QString(QLatin1Char(char('A' + i)));
			if (!where.loaded) said << tr("deck %1 empty").arg(name);
			else if (where.playing) said << tr("deck %1 playing, %2 of %3").arg(name, snurra_tile::clock_text(qint64(where.seconds * 1e6)), snurra_tile::clock_text(qint64(where.length * 1e6)));
			else said << tr("deck %1 stopped at %2 of %3").arg(name, snurra_tile::clock_text(qint64(where.seconds * 1e6)), snurra_tile::clock_text(qint64(where.length * 1e6)));
		}
		return said.join(QStringLiteral("; "));
	});
	setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
	setAttribute(Qt::WA_OpaquePaintEvent);
	/* Scrolling: a repaint each frame while shown, as the playheads move. */
	QTimer *frame = new QTimer(this);
	frame->setInterval(16);
	/* Repainted only when something moved -- a deck's place, new peaks,
	 * a zoom: a still view costs nothing (the holder, 2026-11-25: "they
	 * still have bad performance"). */
	connect(frame, &QTimer::timeout, this, [this] {
		if (!isVisible()) return;
		bool moved = m_stale;
		m_last.resize(m_peaks.size(), -1);
		for (int i = 0; i < int(m_peaks.size()); ++i) {
			deck where;
			if (fill) fill(i, where);
			const double at = where.loaded ? where.seconds : -1;
			if (at != m_last[size_t(i)]) moved = true;
			/* A mark set, moved or cleared while it stands still. */
			/* Its loading bar, while there is one and as it goes. */
			if (where.loading) moved = true;
			double marks = (where.playing ? 7 : 0) + (where.loading ? 1234.5 : 0) + where.cue * 3 + where.loop_from * 5 + where.loop_to * 11;
			for (int h = 0; h < 8; ++h) marks += where.hot[h] * (h + 13) + double((where.hot_colour[h] ^ unsigned(qHash(where.hot_name[h]))) % 100003) * (h + 1);
			m_last_marks.resize(m_peaks.size(), 0);
			if (marks != m_last_marks[size_t(i)]) moved = true;
			m_last_marks[size_t(i)] = marks;
			if (on_window) on_window(i, where.loaded ? at - m_span / 2 : 0, where.loaded ? at + m_span / 2 : 0);
			m_last[size_t(i)] = at;
		}
		if (moved) update();
		m_stale = false;
	});
	frame->start();
	setCursor(Qt::OpenHandCursor);
	m_layout = layout_named(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("decks/waveforms")).toString());
	/* A look chosen anywhere: every lane drawn again in it. */
	connect(&snurra_wave_style::shared(), &snurra_wave_style::changed, this, [this] {
		++m_style;
		m_stale = true;
		update();
	});
}

void snurra_deck_waves::set_deck_count(int count) {
	m_peaks.resize(size_t(std::max(0, count)));
	m_open.resize(m_peaks.size(), false);
	m_stem_peaks.resize(m_peaks.size());
	m_peaks_of.resize(m_peaks.size(), 0);
	m_stem_peaks_of.resize(m_peaks.size(), 0);
	/* Never squeezed out by the decks below: enough to see a beat --
	 * stacked, a row a deck; side by side, one row; vertical, a lane
	 * tall enough to read ahead in. 40 a row stacked: 48 left the deck
	 * view taller than a 768-high laptop's screen. */
	/* A lane open into its stems wants a line a stem more. */
	const int opened_rows = upright() ? 0 : int(std::count(m_open.begin(), m_open.end(), true)) * 4 * (fontMetrics().height() + 4);
	/* Four stacked, 26 each: 160 of a 900-high screen's height held
	 * four decks taller than it, the crossfader under its edge. */
	setMinimumHeight((m_layout == stacked ? std::max(1, count) * (count > 2 ? 26 : 40) : m_layout == side_by_side ? 64 : 240) + (m_layout == side_by_side ? std::min(opened_rows, 4 * (fontMetrics().height() + 4)) : opened_rows));
	/* And never so tall it stops reading as a waveform: maximized, rows
	 * as high as the window made each a wall of colour (the holder,
	 * 2026-11-25, "don't look very good or readable maximized"). Vertical
	 * lanes run along the height, which they use. */
	const int line = fontMetrics().height();
	/* A lane open into its stems has four rows more, each a line high. */
	const int opened = int(std::count(m_open.begin(), m_open.end(), true));
	setMaximumHeight(m_layout == stacked        ? std::max(1, count) * std::max(64, line * 7) + opened * 4 * (line + 4)
	                 : m_layout == side_by_side ? std::max(80, line * 8) + (opened ? 4 * (line + 4) : 0)
	                                            : QWIDGETSIZE_MAX);
	updateGeometry();
	update();
}

void snurra_deck_waves::set_peaks(int deck, int first, const std::vector<snurra_peak> &values, int of) {
	if (deck < 0 || deck >= int(m_peaks.size()) || first < 0) return;
	if (of >= 0 && of != peaks_of(deck)) return;   /* of a track before */
	std::vector<snurra_peak> &peaks = m_peaks[size_t(deck)];
	if (peaks.size() < size_t(first) + values.size()) peaks.resize(size_t(first) + values.size());
	std::copy(values.begin(), values.end(), peaks.begin() + first);
	if (m_pyramid.size() < m_peaks.size()) m_pyramid.resize(m_peaks.size());
	m_pyramid[size_t(deck)].clear();   /* built again when next drawn */
	bump_generation(deck);
	m_stale = true;
}

void snurra_deck_waves::set_stems_open(int deck, bool open) {
	if (deck < 0 || deck >= int(m_open.size()) || m_open[size_t(deck)] == open) return;
	m_open[size_t(deck)] = open;
	set_deck_count(int(m_peaks.size()));   /* its height again */
	if (on_stems_open) on_stems_open(deck, open);
}

void snurra_deck_waves::set_stem_peaks(int deck, int stem, int first, const std::vector<snurra_peak> &values, int of) {
	if (deck < 0 || deck >= int(m_stem_peaks.size()) || stem < 0 || stem >= 4 || first < 0) return;
	if (of >= 0 && of != stem_peaks_of(deck)) return;   /* of stems before */
	/* A reader's values are queued to here: those still on their way when
	 * the lane was shut came after it was cleared, and filled it again. */
	if (!stems_open(deck)) return;
	std::vector<snurra_peak> &peaks = m_stem_peaks[size_t(deck)][size_t(stem)];
	if (peaks.size() < size_t(first) + values.size()) peaks.resize(size_t(first) + values.size());
	std::copy(values.begin(), values.end(), peaks.begin() + first);
	update();
}

void snurra_deck_waves::clear_stem_peaks(int deck) {
	if (deck < 0 || deck >= int(m_stem_peaks.size())) return;
	for (std::vector<snurra_peak> &one : m_stem_peaks[size_t(deck)]) one.clear();
	++m_stem_peaks_of[size_t(deck)];
	update();
}

/* A deck's lane: a row of the whole width stacked, else a column. */
QRect snurra_deck_waves::lane_rect(int i) const {
	const int count = std::max(1, int(m_peaks.size()));
	return m_layout == stacked ? QRect(0, height() * i / count, width(), height() * (i + 1) / count - height() * i / count)
	                           : QRect(width() * i / count, 0, width() * (i + 1) / count - width() * i / count, height());
}

QRectF snurra_deck_waves::stem_row(int deck, int stem) const {
	if (upright() || !stems_open(deck) || stem < 0 || stem >= 4) return {};
	const QRect lane = lane_rect(deck);
	const double top = lane.top() + lane.height() * 0.4, each = (lane.bottom() + 1 - top) / 4;
	return QRectF(lane.left(), top + each * stem, lane.width(), each);
}

QRectF snurra_deck_waves::stem_control(int deck, int stem, int what) const {
	const QRectF row = stem_row(deck, stem);
	if (row.isEmpty()) return {};
	const double name = fontMetrics().horizontalAdvance(QStringLiteral("vocals")) + 6, button = fontMetrics().horizontalAdvance(QStringLiteral("FX")) + 8;
	return QRectF(row.left() + name + what * (button + 2), row.top() + 1, button, row.height() - 2);
}

/* Each stem a row under its deck's own waveform, on the same time: its
 * peaks about the row's middle in its colour, dimmed where it is not
 * heard; and at its start, over it, its name and its controls. */
void snurra_deck_waves::paint_stems(QPainter &painter, int i, const deck &where, const QRect &lane) {
	static const QColor colours[4] = { QColor(0xe0, 0x60, 0x50), QColor(0x50, 0x90, 0xe0), QColor(0x60, 0xc0, 0x70), QColor(0xe0, 0xc0, 0x40) };
	const double pixels_a_second = lane.width() / m_span;
	const QColor ground = palette().color(QPalette::Base);
	for (int s = 0; s < 4; ++s) {
		const QRectF row = stem_row(i, s);
		if (row.isEmpty()) continue;
		painter.fillRect(row.adjusted(0, 0, 0, -1), ground);
		QColor colour = colours[s];
		if (!where.stem_on[s]) colour.setAlphaF(0.25f);
		const std::vector<snurra_peak> &peaks = m_stem_peaks[size_t(i)][size_t(s)];
		const double middle = row.center().y(), half = row.height() / 2 - 1;
		/* Column by column, the loudest of what it stands for. */
		for (int x = 0; x < int(row.width()); ++x) {
			const double from = where.seconds + (x - row.width() / 2) / pixels_a_second, to = from + 1 / pixels_a_second;
			const int a = int(std::floor(from * COLUMNS_A_SECOND)), b = std::max(a + 1, int(std::ceil(to * COLUMNS_A_SECOND)));
			float most = 0;
			for (int k = std::max(0, a); k < std::min(int(peaks.size()), b); ++k) most = std::max(most, peaks[size_t(k)].all);
			if (most <= 0) continue;
			const double h = std::min(1.0, double(most)) * half;
			painter.fillRect(QRectF(row.left() + x, middle - h, 1, 2 * h), colour);
		}
		/* Its start: the name, and a box a control, lit where on. */
		const QColor text = palette().color(QPalette::Text);
		const QString name = where.stem_name[s].isEmpty() ? QStringLiteral("%1").arg(s + 1) : where.stem_name[s];
		QRectF label(row.left(), row.top(), stem_control(i, s, 0).left() - row.left(), row.height());
		QColor shade = ground;
		shade.setAlphaF(0.8f);
		painter.fillRect(QRectF(row.left(), row.top(), stem_control(i, s, 1).right() + 2 - row.left(), row.height()), shade);
		painter.setPen(text);
		painter.drawText(label.adjusted(3, 0, 0, 0), Qt::AlignVCenter | Qt::AlignLeft, name);
		for (int what = 0; what < 2; ++what) {
			const QRectF box = stem_control(i, s, what);
			const bool on = what == 0 ? where.stem_on[s] : where.stem_fx[s];
			painter.setPen(on ? colours[s] : text);
			painter.setBrush(on ? QBrush(QColor(colours[s].red(), colours[s].green(), colours[s].blue(), 90)) : Qt::NoBrush);
			painter.drawRect(box.adjusted(0.5, 0.5, -0.5, -0.5));
			painter.setPen(text);
			painter.drawText(box, Qt::AlignCenter, what == 0 ? tr("on") : tr("FX"));
		}
		painter.setBrush(Qt::NoBrush);
	}
	/* The playhead through them all. */
	QColor head = palette().color(QPalette::Text);
	painter.fillRect(QRectF(lane.left() + lane.width() / 2.0, stem_row(i, 0).top(), 1, lane.bottom() + 1 - stem_row(i, 0).top()), head);
}

void snurra_deck_waves::clear_peaks(int deck) {
	if (deck >= 0 && deck < int(m_peaks.size())) {
		m_peaks[size_t(deck)].clear();
		++m_peaks_of[size_t(deck)];
	}
	if (deck >= 0 && deck < int(m_pyramid.size())) m_pyramid[size_t(deck)].clear();
	bump_generation(deck);
	m_stale = true;
}

void snurra_deck_waves::set_span(double seconds) {
	/* From two seconds to ten minutes: the tracks that follow in view
	 * (the holder, 2026-11-25). */
	m_span = std::clamp(seconds, 2.0, 600.0);
	m_stale = true;
	update();
}

QColor snurra_deck_waves::colour_of(int deck) {
	/* Four hues far apart, A blue and B orange as most programs give them. */
	static const QColor HUES[4] = { QColor(0x3d, 0x9b, 0xe9), QColor(0xf0, 0x8a, 0x24), QColor(0x4c, 0xc0, 0x6a), QColor(0xc0, 0x6a, 0xe0) };
	return HUES[((deck % 4) + 4) % 4];
}

QSize snurra_deck_waves::sizeHint() const {
	return QSize(600, std::max(1, int(m_peaks.size())) * 64);
}

int snurra_deck_waves::lane_at(QPointF at, double &along) const {
	const int count = int(m_peaks.size());
	if (count == 0 || !rect().contains(at.toPoint())) return -1;
	if (m_layout == stacked) {
		along = at.x();
		return std::clamp(int(at.y() * count / std::max(1, height())), 0, count - 1);
	}
	const int deck = std::clamp(int(at.x() * count / std::max(1, width())), 0, count - 1);
	along = m_layout == vertical ? at.y() : m_layout == vertical_up ? height() - at.y() : at.x() - double(width()) * deck / count;
	return deck;
}

/*
 * A scratch by hand: pressed on a deck's lane, the hand is on its
 * platter; dragged, the record moves under the playhead with the hand --
 * along a row, left pulls it forward as playing does; down a vertical
 * lane, up does -- the drag's pixels turned to seconds by the zoom; let
 * go, it plays on. Traktor's and Serato's waveforms scratch so.
 */
void snurra_deck_waves::mousePressEvent(QMouseEvent *event) {
	/* A stem's control, before a scratch. */
	if (event->button() == Qt::LeftButton)
		for (int deck = 0; deck < int(m_open.size()); ++deck)
			for (int stem = 0; stem < 4 && stems_open(deck); ++stem)
				for (int what = 0; what < 2; ++what)
					if (stem_control(deck, stem, what).contains(event->position())) {
						if (on_stem) on_stem(deck, stem, what);
						update();
						event->accept();
						return;
					}
	double along = 0;
	const int deck = event->button() == Qt::LeftButton ? lane_at(event->position(), along) : -1;
	snurra_deck_waves::deck where;
	if (deck >= 0 && fill) fill(deck, where);
	if (deck < 0 || !where.loaded) {
		QWidget::mousePressEvent(event);
		return;
	}
	m_held = deck;
	m_held_from = along;
	m_held_seconds = where.seconds;
	setCursor(Qt::ClosedHandCursor);
	if (on_hold) on_hold(deck, true);
	if (on_hand) on_hand(deck, where.seconds);
	event->accept();
}

void snurra_deck_waves::mouseMoveEvent(QMouseEvent *event) {
	if (m_held < 0) {
		QWidget::mouseMoveEvent(event);
		return;
	}
	const int count = std::max(1, int(m_peaks.size()));
	const double lane_length = upright() ? height() : m_layout == stacked ? width() : double(width()) / count;
	const double along = m_layout == vertical      ? event->position().y()
	                     : m_layout == vertical_up ? height() - event->position().y()
	                     : m_layout == stacked     ? event->position().x()
	                                               : event->position().x() - lane_length * m_held;
	const double seconds = m_held_seconds + (m_held_from - along) / (lane_length / m_span);
	if (on_hand) on_hand(m_held, std::max(0.0, seconds));
	event->accept();
}

void snurra_deck_waves::mouseReleaseEvent(QMouseEvent *event) {
	if (m_held < 0) {
		QWidget::mouseReleaseEvent(event);
		return;
	}
	const int deck = m_held;
	m_held = -1;
	setCursor(Qt::OpenHandCursor);
	if (on_hold) on_hold(deck, false);
	event->accept();
}

void snurra_deck_waves::wheelEvent(QWheelEvent *event) {
	/* Up zooms in, as a map does. */
	set_span(m_span * std::pow(0.8, event->angleDelta().y() / 120.0));
	event->accept();
}

void snurra_deck_waves::paintEvent(QPaintEvent *) {
	QPainter painter(this);
	const QPalette &colours = palette();
	painter.fillRect(rect(), colours.color(QPalette::Base));
	const int count = int(m_peaks.size());
	if (count == 0 || width() < 2 || height() < 2) return;
	QColor line = colours.color(QPalette::Text);
	line.setAlphaF(0.15f);
	for (int i = 0; i < count; ++i) {
		QRect lane = lane_rect(i);
		if (i > 0) painter.fillRect(m_layout == stacked ? QRect(0, lane.top(), width(), 1) : QRect(lane.left(), 0, 1, height()), line);
		deck where;
		if (fill) fill(i, where);
		/* Opened into its stems: its own waveform above them. */
		const bool stems = !upright() && stems_open(i) && where.stems > 0;
		const QRect whole = lane;
		if (stems) lane.setHeight(int(lane.height() * 0.4));
		painter.save();
		/* A vertical lane is a horizontal one turned a quarter: time runs
		 * down it, what is to come below the playhead. */
		double along = lane.width(), across = lane.height();
		if (m_layout == vertical) {
			painter.translate(lane.right() + 1, lane.top());
			painter.rotate(90);
			along = lane.height();
			across = lane.width();
		} else if (m_layout == vertical_up) {
			/* The other quarter: time runs up the lane, what is to come
			 * above the playhead (the holder, 2026-11-25, "like other
			 * players especially if its used on a long screen"). */
			painter.translate(lane.left(), lane.bottom() + 1);
			painter.rotate(-90);
			along = lane.height();
			across = lane.width();
		} else {
			painter.translate(lane.topLeft());
		}
		paint_lane(painter, i, where, along, across);
		painter.restore();
		if (stems) paint_stems(painter, i, where, whole);
		if (where.loading) snurra_paint_loading(painter, whole, where.loading_share, colours);
		if (where.loaded) paint_lights(painter, lights_rect(i), where.lights, QString());
	}
	if (fill_output) {
		lights_t all;
		fill_output(all);
		paint_lights(painter, lights_rect(-1), all, tr("OUT"));
	}
}

void snurra_deck_waves::lights_t::set(double beats_now, double beats_a_second, double ms_since_hit) {
	known = beats_a_second > 0;
	beat = known ? beats_now : -1;
	hit_ms = ms_since_hit;
	if (!known || ms_since_hit < 0) return;
	const double then = 2 * (beats_now - ms_since_hit / 1000 * beats_a_second);   /* in half beats */
	hit_off = (then - std::floor(then + 0.5)) / 2;
}

QString snurra_deck_waves::chapter_said(const QPointF &at) const {
	double along = 0;
	const int lane = lane_at(at, along);
	deck where;
	if (lane < 0 || !fill) return QString();
	fill(lane, where);
	if (!where.loaded || !where.chapters) return QString();
	const double length = m_layout == stacked ? width() : upright() ? height() : double(width()) / std::max(1, int(m_peaks.size()));
	const double seconds = where.seconds + (along - length / 2) / length * m_span;
	for (int i = int(where.chapters->size()) - 1; i >= 0; --i) {
		const double from = double((*where.chapters)[size_t(i)].start_us) / 1e6;
		if (seconds < from) continue;
		const double to = size_t(i) + 1 < where.chapters->size() ? double((*where.chapters)[size_t(i) + 1].start_us) / 1e6 : where.length;
		return snurra_chapter_said(i, (*where.chapters)[size_t(i)].title, from, to);
	}
	return QString();
}

bool snurra_deck_waves::event(QEvent *event) {
	if (event->type() == QEvent::ToolTip) {
		const QHelpEvent *asked = static_cast<QHelpEvent *>(event);
		const QString said = chapter_said(QPointF(asked->pos()));
		if (!said.isEmpty()) {
			snurra_hint(asked->globalPos(), said, this);
			return true;
		}
	}
	return QWidget::event(event);
}

QRectF snurra_deck_waves::lights_rect(int deck) const {
	const double line = std::max(8.0, fontMetrics().height() * 0.8);
	const double wide = line * 4.6;
	if (deck < 0) return { width() - wide - line * 2.4, 2, wide + line * 2.2, line };
	const int count = std::max(1, int(m_peaks.size()));
	if (m_layout == stacked) return { 2, double(height() * deck / count) + 2, wide, line };
	return { double(width() * deck / count) + 2, 2, wide, line };
}

void snurra_deck_waves::paint_lights(QPainter &painter, const QRectF &where, const lights_t &lights, const QString &name) const {
	painter.save();
	painter.setRenderHint(QPainter::Antialiasing);
	QColor ground = palette().color(QPalette::Base);
	ground.setAlphaF(0.75f);
	painter.setPen(Qt::NoPen);
	painter.setBrush(ground);
	painter.drawRoundedRect(where, 3, 3);
	const QColor ink = palette().color(QPalette::Text);
	const double line = where.height();
	double x = where.left() + 2;
	if (!name.isEmpty()) {
		QFont small = font();
		snurra_scale_font(small, 0.65);
		painter.setFont(small);
		painter.setPen(ink);
		painter.drawText(QRectF(x, where.top(), line * 2.2, line), Qt::AlignLeft | Qt::AlignVCenter, name);
		painter.setPen(Qt::NoPen);
		x += line * 2.2;
	}
	const double whole = std::floor(lights.beat), into = lights.beat - whole;
	const int now = lights.known ? int(((int64_t(whole) % 4) + 4) % 4) : -1;
	auto lamp = [&](QPointF at, double radius, QColor lit, double bright) {
		QColor colour = ink;
		colour.setAlphaF(0.2f);
		painter.setBrush(colour);
		painter.drawEllipse(at, radius, radius);
		if (bright <= 0) return;
		lit.setAlphaF(float(std::min(1.0, bright)));
		painter.setBrush(lit);
		painter.drawEllipse(at, radius, radius);
	};
	/* A beat's lamp is bright as it falls, then dims to the next. Each
	 * colour made to stand out from the ground it is lit on, a light
	 * desktop's or a dark one's (project.md #accessibility). */
	const QColor base = palette().color(QPalette::Base);
	const QColor downbeat = seen_on(QColor(0xe8, 0x30, 0x30), base), beat = seen_on(QColor(0x30, 0xa0, 0xf0), base);
	for (int k = 0; k < 4; ++k)
		lamp(QPointF(x + line * (0.35 + 0.75 * k), where.top() + line * 0.36), line * (k == 0 ? 0.30 : 0.22), k == 0 ? downbeat : beat,
		     k == now ? 1.0 - 0.7 * into : 0);
	for (int k = 0; k < 4; ++k)
		lamp(QPointF(x + line * (0.35 + 0.75 * k), where.top() + line * 0.84), line * 0.09, ink, now >= 0 && int(into * 4) == k ? 1.0 : 0);
	/* The kick heard: 150 ms of light. */
	const bool in_step = std::abs(lights.hit_off) < 0.08;
	lamp(QPointF(x + line * 3.65, where.top() + line * 0.5), line * 0.36,
	     !lights.known ? ink : seen_on(in_step ? QColor(60, 190, 90) : QColor(0xf0, 0x90, 0x20), base),
	     lights.hit_ms >= 0 && lights.hit_ms < 150 ? 1 - lights.hit_ms / 200 : 0);
	painter.restore();
}

void snurra_deck_waves::paint_lane(QPainter &painter, int i, const deck &where, double along, double across) {
	const QColor text = palette().color(QPalette::Text);
	const double middle = along / 2.0;
	const double pixels_a_second = along / m_span;
	if (where.loaded) {
		/* The level of the pyramid whose entries are no wider than a
		 * pixel: one or two read for each, at any zoom. */
		const double per_pixel = COLUMNS_A_SECOND / pixels_a_second;
		const int level = per_pixel <= 2 ? 0 : int(std::floor(std::log2(per_pixel)));
		const std::vector<snurra_peak> &peaks = level_of(i, level);
		const double scale = std::ldexp(1.0, level);
		/* The deck's colour, for the plain look (wave_style.h). */
		const QColor ahead = colour_of(i);
		const QColor ground = palette().color(QPalette::Base);
		const snurra_wave_style &style = snurra_wave_style::shared();
		/*
		 * Kept, not drawn again each frame (the holder, 2026-11-25: "still
		 * having poor performance"): each lane is two images, the track
		 * drawn in each colour, column g of them being the track's time
		 * from g to g + 1 pixels at this zoom. A frame shifts them by the
		 * whole pixels the track moved, draws only the columns uncovered,
		 * and copies the left half from the one and the right from the
		 * other, a fraction of a pixel offset. Drawn whole again when the
		 * zoom, the lane or the peaks change -- the peaks at most four
		 * times a second while they arrive.
		 */
		if (m_cache.size() < m_peaks.size()) m_cache.resize(m_peaks.size());
		lane_cache &cache = m_cache[size_t(i)];
		const double exact = where.seconds * pixels_a_second;
		const int span_px = int(std::ceil(along)) + 2;
		const int64_t origin = int64_t(std::floor(exact - middle)) - 1;
		const int thick = std::max(1, int(std::ceil(across)));
		/* The column under pixel g of the track, false past its ends. */
		auto column_peak = [&](int64_t g, snurra_peak &made) {
			const double from = double(g) * per_pixel / scale;
			if (from < 0 || int(from) >= int(peaks.size())) return false;
			const double to = from + per_pixel / scale;
			if (per_pixel / scale >= 1) {
				made = peaks[size_t(from)];
				for (int c = int(from) + 1; c <= int(to) && c < int(peaks.size()); ++c) made = snurra_peak::loudest(made, peaks[size_t(c)]);
			} else {
				/* Zoomed in past a column a pixel: from one column's peak
				 * to the next, not in steps; its bands the nearer's. */
				const int c = int(std::floor(from));
				const int d = std::min(int(peaks.size()) - 1, c + 1);
				const float t = float(std::clamp(from - c, 0.0, 1.0));
				made = peaks[size_t(t < 0.5f ? c : d)];
				made.all = peaks[size_t(c)].all + (peaks[size_t(d)].all - peaks[size_t(c)].all) * t;
			}
			return true;
		};
		/* Columns [first, last) of the image, from scratch, in the look's
		 * colours: what has played as bright as what is to come, as
		 * Traktor's (the holder, 2026-12-08, "make the scrolling waveforms
		 * look like traktor's too"). */
		auto draw = [&](int first, int last) {
			QPainter on(&cache.ahead);
			on.fillRect(QRect(first, 0, last - first, cache.ahead.height()), ground);
			snurra_peak peak;
			for (int x = first; x < last; ++x)
				if (column_peak(cache.origin + x, peak)) style.paint_column(on, x, 1, 2, across - 4, peak, 1.0f, ahead, ground, 1);
		};
		const bool peaks_moved = cache.generation != m_generation_of(i);
		const bool whole = cache.ahead.width() != span_px || cache.ahead.height() != thick || cache.pixels_a_second != pixels_a_second
		                   || cache.ground != ground || cache.style != m_style || std::llabs(origin - cache.origin) >= span_px
		                   || (peaks_moved && (!cache.drawn.isValid() || cache.drawn.elapsed() > 250));
		if (whole) {
			cache.ahead = QImage(span_px, thick, QImage::Format_RGB32);
			cache.origin = origin;
			cache.pixels_a_second = pixels_a_second;
			cache.ground = ground;
			cache.style = m_style;
			cache.generation = m_generation_of(i);
			cache.drawn.start();
			draw(0, span_px);
		} else if (peaks_moved) {
			/* Peaks come that the image has not: drawn once the quarter
			 * second is up. Asked for again, or a deck standing still --
			 * loaded, not yet played -- kept what it had when the last
			 * peaks came, none (seen 2026-12-13). */
			m_stale = true;
		}
		if (!whole && origin != cache.origin) {
			const int64_t moved = origin - cache.origin;
			for (int y = 0; y < cache.ahead.height(); ++y) {
				uchar *row = cache.ahead.scanLine(y);
				if (moved > 0) std::memmove(row, row + 4 * moved, size_t(4 * (span_px - moved)));
				else std::memmove(row - 4 * moved, row, size_t(4 * (span_px + moved)));
			}
			cache.origin = origin;
			if (moved > 0) draw(int(span_px - moved), span_px);
			else draw(0, int(-moved));
		}
		/* Column 0 of the images is on screen at origin - exact + middle. */
		const double offset = double(cache.origin) - exact + middle;
		painter.drawImage(QRectF(0, 0, along, across), cache.ahead, QRectF(-offset, 0, along, across));
		/* Its marks, as its stripe shows them (tile.cpp): a loop playing
		 * a green band, the hot cues a blue line each numbered at its
		 * foot, the cue an orange point at the top. */
		auto x_of = [&](double seconds) { return middle + (seconds - where.seconds) * pixels_a_second; };
		/* Its marks made to stand out from the lane's ground, their hue
		 * kept: a cue coloured yellow by its maker was lost on a light
		 * desktop's white (project.md #accessibility). */
		const QColor lane_ground = palette().color(QPalette::Base);
		if (where.loop_to > where.loop_from) {
			QColor band = seen_on(QColor(0x40, 0xc0, 0x60), lane_ground);
			band.setAlpha(70);
			const double left = std::max(0.0, x_of(where.loop_from)), right = std::min(along, x_of(where.loop_to));
			if (right > left) painter.fillRect(QRectF(left, 0, right - left, across), band);
		}
		QFont small = painter.font();
		snurra_scale_font(small, 0.75);
		const QFontMetricsF metrics(small);
		for (int h = 0; h < 8; ++h) {
			if (where.hot[h] < 0) continue;
			const double x = x_of(where.hot[h]);
			const QString number = where.hot_name[h].isEmpty() ? QString::number(h + 1) : QStringLiteral("%1 %2").arg(h + 1).arg(where.hot_name[h]);
			const double wide = metrics.horizontalAdvance(number) + 4;
			if (x < -wide || x > along + 1) continue;
			const QColor flag = seen_on(where.hot_colour[h] ? QColor::fromRgb(where.hot_colour[h]) : QColor(0x30, 0xa0, 0xf0), lane_ground);
			painter.fillRect(QRectF(x, 0, 1, across), flag);
			const QRectF box(x, across - metrics.height(), wide, metrics.height());
			painter.fillRect(box, flag);
			painter.setFont(small);
			/* Black or white, whichever reads on the flag: white on a
			 * yellow or a pale cue colour could not be read. */
			painter.setPen(snurra_ink_on(flag));
			painter.drawText(box, Qt::AlignCenter, number);
		}
		if (where.cue >= 0) {
			const double x = x_of(where.cue);
			if (x >= -10 && x <= along + 10) {
				const double size = std::max(4.0, across / 8.0);
				painter.save();
				painter.setRenderHint(QPainter::Antialiasing);
				painter.setPen(Qt::NoPen);
				painter.setBrush(seen_on(QColor(0xf0, 0xa0, 0x30), lane_ground));
				painter.drawPolygon(QPolygonF{ QPointF(x - size, 0), QPointF(x + size, 0), QPointF(x, size * 1.4) });
				painter.restore();
			}
		}
		/* A mix's tracks: a line where one ends and the next begins, the
		 * name of each on its own side of it. */
		if (where.chapters) {
			const double top = std::max(8.0, fontMetrics().height() * 0.8) + 3;   /* under the lights */
			const QColor gold(0xd8, 0xa8, 0x20);
			QColor under = palette().color(QPalette::Base);
			under.setAlphaF(0.7f);
			painter.setFont(small);
			for (size_t c = 0; c < where.chapters->size(); ++c) {
				const double x = x_of(double((*where.chapters)[c].start_us) / 1e6);
				if (x < -along || x > 2 * along) continue;
				if (x >= 0 && x <= along) painter.fillRect(QRectF(x - 1, 0, 2, across), gold);
				auto name = [&](const QString &title, bool after) {
					if (title.isEmpty()) return;
					/* Kept in the lane while any of its track near the line is. */
					const double room = after ? along - std::max(0.0, x) : std::min(along, x);
					if (room < metrics.horizontalAdvance(QStringLiteral("MMMM..."))) return;
					const QString said = metrics.elidedText(title, Qt::ElideRight, std::min(room - 6, along / 3));
					const double wide = metrics.horizontalAdvance(said);
					const QRectF box(after ? x + 4 : x - 4 - wide, top, wide, metrics.height());
					if (box.right() < 0 || box.left() > along) return;
					painter.fillRect(box, under);
					painter.setPen(text);
					painter.drawText(box, Qt::AlignLeft | Qt::AlignVCenter, said);
				};
				name((*where.chapters)[c].title, true);
				if (c > 0) name((*where.chapters)[c - 1].title, false);
			}
		}
		/* Beats, and bars of four taller, as the grid places them. */
		if (where.beat > 0 && where.beat * pixels_a_second >= 4) {
			/* Over the track only: before its start and past its end the
			 * lane is empty, and a grid there read as beats to come in
			 * silence (Xvfb, 2026-12-24, half of every paused lane). */
			const double left = std::max(0.0, where.seconds - middle / pixels_a_second);
			const double right = std::min(where.length > 0 ? where.length : HUGE_VAL, where.seconds + (along - middle) / pixels_a_second);
			const int64_t k0 = int64_t(std::ceil((left - where.first) / where.beat));
			const int64_t k1 = int64_t(std::floor((right - where.first) / where.beat));
			QColor tick = text;
			for (int64_t k = k0; k <= k1 && k - k0 < 2000; ++k) {
				const double x = middle + (where.first + double(k) * where.beat - where.seconds) * pixels_a_second;
				const bool bar = ((k % 4) + 4) % 4 == 0;
				tick.setAlphaF(bar ? 0.7f : 0.3f);
				painter.fillRect(QRectF(x, 1, 1, bar ? across - 2 : across / 5.0), tick);
			}
		}
	}
	/* The playhead, across the lane: red, as Traktor's, as dark or light
	 * as it takes to be seen on the lane's ground. */
	painter.fillRect(QRectF(middle - 1, 0, 2, across), seen_on(QColor(0xe8, 0x30, 0x30), palette().color(QPalette::Base)));
}

const std::vector<snurra_peak> &snurra_deck_waves::level_of(int deck, int level) {
	const std::vector<snurra_peak> &peaks = m_peaks[size_t(deck)];
	if (level <= 0) return peaks;
	if (m_pyramid.size() < m_peaks.size()) m_pyramid.resize(m_peaks.size());
	std::vector<std::vector<snurra_peak>> &levels = m_pyramid[size_t(deck)];
	/* Built when asked after new peaks; while a file is still being read,
	 * a quarter second at most out of date rather than built at each
	 * piece. */
	if (levels.empty() || (m_built.isValid() && m_built.elapsed() > 250 && levels.front().size() != (peaks.size() + 1) / 2)) {
		levels.clear();
		const std::vector<snurra_peak> *below = &peaks;
		while (below->size() > 1) {
			std::vector<snurra_peak> up((below->size() + 1) / 2);
			for (size_t j = 0; j < up.size(); ++j)
				up[j] = 2 * j + 1 < below->size() ? snurra_peak::loudest((*below)[2 * j], (*below)[2 * j + 1]) : (*below)[2 * j];
			levels.push_back(std::move(up));
			below = &levels.back();
		}
		m_built.restart();
	}
	if (levels.empty()) return peaks;
	return levels[size_t(std::min(level, int(levels.size()))) - 1];
}

void snurra_deck_waves::set_layout(layout_t layout) {
	m_layout = layout;
	set_deck_count(deck_count());   /* its least height follows */
}

void snurra_deck_waves::contextMenuEvent(QContextMenuEvent *event) {
	/* The layout, kept as the person's choice -- "Default" a choice too,
	 * following the build's, so nothing is written for it. */
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	const QString chosen = settings.value(QStringLiteral("decks/waveforms")).toString();
	QMenu menu(this);
	const QList<QPair<QString, QString>> choices{ { tr("Default (stacked)"), QString() },
		                                      { tr("Stacked"), QStringLiteral("stacked") },
		                                      { tr("Side by side"), QStringLiteral("side by side") },
		                                      { tr("Vertical, time running down"), QStringLiteral("vertical") },
		                                      { tr("Vertical, time running up"), QStringLiteral("vertical up") } };
	for (const auto &choice : choices) {
		QAction *action = menu.addAction(choice.first);
		action->setCheckable(true);
		action->setChecked(chosen == choice.second);
		connect(action, &QAction::triggered, this, [this, value = choice.second] { choose_layout(value); });
	}
	/* The lane under the hand, opened into its stems or shut. */
	double along = 0;
	const int deck = lane_at(event->pos(), along);
	if (deck >= 0 && !upright()) {
		snurra_deck_waves::deck where;
		if (fill) fill(deck, where);
		menu.addSeparator();
		QAction *stems = menu.addAction(stems_open(deck) ? tr("Hide its stems") : tr("Show its stems"));
		stems->setObjectName(QStringLiteral("snurra-waves-stems"));
		stems->setEnabled(where.stems > 0 || stems_open(deck));
		if (where.stems <= 0) stems->setToolTip(tr("It has no stems: separate it first"));
		connect(stems, &QAction::triggered, this, [this, deck] { set_stems_open(deck, !stems_open(deck)); });
	}
	/* And how every waveform looks. */
	menu.addSeparator();
	snurra_wave_style::shared().add_menus(&menu);
	snurra_exec_menu(&menu, this, event->globalPos());
}

void snurra_deck_waves::hideEvent(QHideEvent *event) {
	if (on_window)
		for (int i = 0; i < int(m_peaks.size()); ++i) on_window(i, 0, 0);
	QWidget::hideEvent(event);
}

void snurra_deck_waves::choose_layout(const QString &value) {
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	if (value.isEmpty()) settings.remove(QStringLiteral("decks/waveforms"));
	else settings.setValue(QStringLiteral("decks/waveforms"), value);
	set_layout(layout_named(value));
}

snurra_deck_waves::layout_t snurra_deck_waves::layout_named(const QString &value) {
	if (value == QLatin1String("side by side")) return side_by_side;
	if (value == QLatin1String("vertical")) return vertical;
	if (value == QLatin1String("vertical up")) return vertical_up;
	return stacked;
}
