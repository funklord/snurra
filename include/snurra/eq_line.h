#ifndef SNURRA_EQ_LINE_H
#define SNURRA_EQ_LINE_H

#include <QContextMenuEvent>
#include <QFontMetricsF>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QToolTip>
#include <QWheelEvent>
#include <QWidget>

#include <algorithm>
#include <cmath>
#include <complex>
#include <functional>

#include "snurra/in_window.h"
#include "snurra/controls.h"
#include "snurra/deck.h"
#include "snurra/eq.h"
#include "snurra/eq_knobs.h"
#include "snurra/spectrum.h"

/*
 * The EQ as one line (the holder, 2026-11-18: "a line where segments of it
 * can be pulled up or down, and where it can be drawn from one side to the
 * other"; 2026-11-21: "needs to show proper Q and slopes and should be
 * splittable"): what the isolator does to every frequency, 20 Hz to 20
 * kHz in octaves, worked out from its own sections (snurra_isolator::
 * response) -- so the slopes between bands are the crossovers' own, a
 * killed band a notch as deep as it is. Up +6 dB at the top, 0 on the
 * dashed middle, down 2 dB a step to -22 and the kill at the bottom, as
 * the knobs had it. A faint line where each band splits.
 *
 * Held, the band under the pointer or finger goes to its height; moved
 * across while held, every band it passes takes the height it passed at,
 * so one stroke draws the whole curve. Drawn across a band's middle at
 * two heights -- a slope inside one band -- the band splits there, at the
 * grid's crossover nearest its middle (eq.h), each half the height it
 * was drawn at: the line grows the bands the drawing asks for. Let go,
 * the bands left near 0 dB and near each other join again (eq.h,
 * merge_near), so drawing a part flat takes its bands away. A
 * double-click puts the band back to 0, or, on a split, joins the two
 * bands there. The wheel steps a band. The context menu splits into 3,
 * 5, 7 or 12 bands. The DJ's three splits, at 250 Hz and 4 kHz, always
 * stay: the parts the low, mid and high knobs -- a controller's -- move
 * whole, the shape drawn inside them kept (the holder, 2026-11-21).
 */
class snurra_eq_line : public QWidget {
public:
	static constexpr int LOWEST = -12;   /* the kill */
	static constexpr int HIGHEST = 12;   /* +6 dB */
	std::function<void()> changed;
	/* What else its menu offers, first in it: what the line's owner can do. */
	std::function<void(QMenu &)> more;

	explicit snurra_eq_line(QWidget *parent) : QWidget(parent) {
		const int line = fontMetrics().height();
		/* Three lines high: 24 steps over two left a pixel apiece, finer
		 * than a finger; as wide as the controls let it be. */
		setFixedHeight(line * 3);
		setMinimumWidth(line * 7);
		setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		setCursor(Qt::CrossCursor);
		setContextMenuPolicy(Qt::DefaultContextMenu);
		remake();
	}
	const snurra_eq &eq() const { return m_eq; }
	/* From the tile: drawn, not told back. */
	void show_eq(const snurra_eq &eq) {
		if (eq == m_eq) return;
		const bool relaid = eq.splits != m_eq.splits;
		m_eq = eq;
		if (relaid) remake();
		update();
	}
	/* The deck's filter, from the knob beside (the holder, 2026-12-14:
	 * "show the LP/HP knob on the EQ-line when it is affected"): its
	 * slope drawn into the line, and where it cuts named on it, while it
	 * is turned; 0, none. */
	void show_filter(float position) {
		if (position == m_filter) return;
		m_filter = position;
		update();
	}
	float filter() const { return m_filter; }
	/* Bands past the DJ's three: split by drawing, or 5, 7 or 12 from its
	 * menu (eq_knobs.h, snurra_eq_line_bands); off, three only, and a
	 * line already split keeps its bands. */
	void set_more_bands(bool more) { m_more_bands = more; }
	/* A band's step, -12 (killed) to 12 (+6 dB). */
	int step(int band) const { return step_of(m_eq.band_level(band)); }
	static float db_of(int step) { return step <= LOWEST ? SNURRA_EQ_KILL : step < 0 ? 2.0f * float(step) : 0.5f * float(step); }
	static int step_of(float db) {
		/* -24 dB, kept by an older snurra, is the deepest step short of the kill. */
		return db <= SNURRA_EQ_KILL ? LOWEST : db < 0 ? std::max(LOWEST + 1, int(std::lround(db / 2))) : std::min(HIGHEST, int(std::lround(db * 2)));
	}
	/* Where on the line, across, a frequency is drawn. */
	double x_of(double hz) const { return snurra_eq_fraction_of(hz) * width(); }

protected:
	void paintEvent(QPaintEvent *) override {
		QPainter painter(this);
		painter.setRenderHint(QPainter::Antialiasing);
		const QColor text = palette().color(QPalette::Text);
		QColor faint = text;
		faint.setAlphaF(0.25f);
		painter.setPen(QPen(faint, 1, Qt::DashLine));
		painter.drawLine(QPointF(0, y_of_step(0)), QPointF(width(), y_of_step(0)));
		painter.setPen(QPen(faint, 1));
		for (int band = 1; band < m_eq.bands(); ++band) {
			const double x = x_of(SNURRA_EQ_CROSSOVERS[m_eq.first_of(band) - 1]);
			painter.drawLine(QPointF(x, 0), QPointF(x, height()));
		}
		/* Past three, each split says where it is, where there is room. */
		if (m_eq.bands() != 3) {
			QFont small = font();
			snurra_scale_font(small, 0.8);
			painter.setFont(small);
			double free_from = 0;
			for (int band = 1; band < m_eq.bands(); ++band) {
				const float hz = SNURRA_EQ_CROSSOVERS[m_eq.first_of(band) - 1];
				const QString said = hz < 1000 ? QString::number(hz) : QStringLiteral("%1k").arg(hz / 1000);
				const double x = x_of(hz) + 2, wide = QFontMetricsF(small).horizontalAdvance(said);
				if (x < free_from || x + wide > width()) continue;
				painter.drawText(QPointF(x, height() - 2), said);
				free_from = x + wide + 4;
			}
		}
		if (m_eq.bands() == 3) {
			const QString names[3] = { tr("lo"), tr("mid"), tr("hi") };
			for (int band = 0; band < 3; ++band) {
				const double from = band == 0 ? 0 : x_of(SNURRA_EQ_CROSSOVERS[m_eq.first_of(band) - 1]);
				const double to = band == 2 ? width() : x_of(SNURRA_EQ_CROSSOVERS[m_eq.first_of(band + 1) - 1]);
				painter.drawText(QRectF(from, 0, to - from, height()), Qt::AlignHCenter | Qt::AlignBottom, names[band]);
			}
		}
		/* The response, a point every two pixels: the bands' heights, the
		 * slopes between them the crossovers'. */
		float gain[SNURRA_EQ_BANDS];
		m_drawn.gains(m_eq, gain);
		/* And the filter's, as the deck makes it. */
		const double corner = snurra_deck::filter_corner(m_filter);
		snurra_isolator::biquad_t cut;
		if (corner > 0) snurra_deck::make_filter(cut, corner, m_filter > 0, RATE);
		auto cut_at = [&cut, corner](double hz) {
			if (corner <= 0) return 1.0;
			/* |H| of the one section the deck runs, at e^jw. */
			const std::complex<double> z = std::polar(1.0, 2 * M_PI * hz / RATE), z1 = 1.0 / z, z2 = z1 * z1;
			const double one = std::abs((cut.b0 + cut.b1 * z1 + cut.b2 * z2) / (1.0 + cut.a1 * z1 + cut.a2 * z2));
			return one;
		};
		QPainterPath path;
		for (int px = 0; px <= width(); px += 2) {
			const double hz = snurra_eq_hz_at(double(px) / std::max(1, width()));
			const double y = y_of_db(20 * std::log10(std::max(1e-9, m_drawn.response(hz, RATE, gain) * cut_at(hz))));
			if (px == 0) path.moveTo(px, y);
			else path.lineTo(px, y);
		}
		painter.setPen(QPen(palette().color(QPalette::Highlight), 2.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
		painter.drawPath(path);
		/* Where it cuts, named at the top, beside its corner. */
		if (corner > 0) {
			QFont small = font();
			snurra_scale_font(small, 0.8);
			painter.setFont(small);
			painter.setPen(palette().color(QPalette::Highlight));
			const QString said = (m_filter < 0 ? tr("LP") : tr("HP")) + QLatin1Char(' ')
			                     + (corner < 1000 ? QString::number(int(std::lround(corner))) : QString::number(corner / 1000, 'f', 1) + QLatin1Char('k'));
			const double wide = QFontMetricsF(small).horizontalAdvance(said);
			const double x = std::clamp(x_of(corner) + (m_filter < 0 ? -wide - 3 : 3), 0.0, std::max(0.0, width() - wide));
			painter.drawText(QPointF(x, QFontMetricsF(small).ascent() + 1), said);
		}
	}
	void mousePressEvent(QMouseEvent *event) override {
		if (event->button() != Qt::LeftButton) {
			event->ignore();
			return;
		}
		m_held = true;
		m_last_band = band_at(event->position().x());
		m_sides = 0;
		set(m_last_band, step_at(event->position().y()));
		note_side(event->position().x(), step_at(event->position().y()));
		event->accept();
	}
	void mouseMoveEvent(QMouseEvent *event) override {
		if (!m_held) {
			event->ignore();
			return;
		}
		/* This band, and any between it and the last one a quick stroke
		 * jumped over -- not the last itself, which keeps the height it
		 * was drawn at. */
		const int band = band_at(event->position().x());
		const int to = step_at(event->position().y());
		if (band != m_last_band) m_sides = 0;
		const int way = band > m_last_band ? 1 : -1;
		for (int b = m_last_band + way; band != m_last_band && b != band; b += way) set(b, to);
		set(band, to);
		m_last_band = band;
		note_side(event->position().x(), to);
		event->accept();
	}
	void mouseReleaseEvent(QMouseEvent *event) override {
		if (m_held) merge();
		m_held = false;
		event->accept();
	}
	void mouseDoubleClickEvent(QMouseEvent *event) override {
		/* On a split, the two bands there joined -- on one of the parts'
		 * three, nothing; else the band back. */
		const int split = split_near(event->position().x());
		if (split >= 0 && !snurra_eq::joinable(split)) {
			/* stays */
		} else if (split >= 0) {
			m_eq.split(split, false);
			remake();
			update();
			if (changed) changed();
		} else {
			set(band_at(event->position().x()), 0);
			merge();
		}
		event->accept();
	}
	void wheelEvent(QWheelEvent *event) override {
		const int band = band_at(event->position().x());
		set(band, step(band) + (event->angleDelta().y() > 0 ? 1 : -1));
		event->accept();
	}
	/* Hovered, the band under the pointer: where it lies and how loud. */
	bool event(QEvent *event) override {
		if (event->type() != QEvent::ToolTip) return QWidget::event(event);
		const QHelpEvent *help = static_cast<QHelpEvent *>(event);
		snurra_hint(help->globalPos(), band_said(band_at(help->pos().x())) + QLatin1Char('\n') + toolTip(), this);
		return true;
	}
	QString band_said(int band) const {
		auto hz = [](float at) { return at < 1000 ? QStringLiteral("%1 Hz").arg(at) : QStringLiteral("%1 kHz").arg(at / 1000); };
		const int first = m_eq.first_of(band), last = m_eq.last_of(band);
		const QString where = first == 0 && last == SNURRA_EQ_BANDS - 1 ? tr("all")
		                    : first == 0                              ? tr("below %1").arg(hz(SNURRA_EQ_CROSSOVERS[last]))
		                    : last == SNURRA_EQ_BANDS - 1             ? tr("above %1").arg(hz(SNURRA_EQ_CROSSOVERS[first - 1]))
		                                                              : tr("%1 to %2").arg(hz(SNURRA_EQ_CROSSOVERS[first - 1]), hz(SNURRA_EQ_CROSSOVERS[last]));
		const float db = m_eq.band_level(band);
		const QString loud = db <= SNURRA_EQ_KILL ? tr("killed") : db == 0 ? tr("0 dB") : QStringLiteral("%1%2 dB").arg(db > 0 ? QStringLiteral("+") : QString()).arg(double(db), 0, 'f', 1);
		return tr("%1: %2").arg(where, loud);
	}
	void contextMenuEvent(QContextMenuEvent *event) override {
		QMenu menu(this);
		if (more) more(menu);
		const std::pair<int, quint16> layouts[] = { { 3, snurra_eq::THREE }, { 5, snurra_eq::FIVE }, { 7, snurra_eq::SEVEN }, { 12, snurra_eq::TWELVE } };
		for (const auto &[count, splits] : layouts) {
			if (!m_more_bands && splits != snurra_eq::THREE) continue;
			QAction *action = menu.addAction(tr("%n bands", nullptr, count));
			action->setCheckable(true);
			action->setChecked(m_eq.splits == splits);
			const quint16 chosen = splits;
			connect(action, &QAction::triggered, this, [this, chosen] { relayout(chosen); });
		}
		/* And how the EQ is shown, everywhere (eq_knobs.h). */
		menu.addSeparator();
		snurra_add_eq_menu(&menu);
		snurra_add_spectrum_menu(&menu);
		snurra_exec_menu(&menu, this, event->globalPos());
	}

public:
	/* Another layout, each band taking the height its middle had. */
	void relayout(quint16 splits) {
		if (splits == m_eq.splits) return;
		m_eq.set_layout(splits);
		remake();
		update();
		if (changed) changed();
	}

private:
	static constexpr int RATE = 48000;   /* the line's own isolator: what a deck at 48 kHz does */
	snurra_eq m_eq;
	float m_filter = 0;
	bool m_more_bands = true;
	snurra_isolator m_drawn;
	bool m_held = false;
	int m_last_band = 0;

	void remake() { m_drawn.make(RATE, m_eq.splits); }
	double margin() const { return 2.5; }
	double y_of_step(double step) const {
		return margin() + (HIGHEST - step) / double(HIGHEST - LOWEST) * (height() - 2 * margin());
	}
	/* A dB as a step, steps being 0.5 dB up and 2 dB down; under -22 the
	 * last step stretched to -60, where the kill is drawn. */
	double y_of_db(double db) const {
		double step = db >= 0 ? std::min(double(HIGHEST), db * 2) : db / 2;
		if (db < -22) step = (LOWEST + 1) - std::min(1.0, (-22 - db) / 38);
		return y_of_step(step);
	}
	int step_at(double y) const {
		const double share = (y - margin()) / std::max(1.0, height() - 2 * margin());
		return std::clamp(HIGHEST - int(std::lround(share * (HIGHEST - LOWEST))), LOWEST, HIGHEST);
	}
	int band_at(double x) const {
		return m_eq.band_of(snurra_eq::fine_at(snurra_eq_hz_at(x / std::max(1, width()))));
	}
	/* Within one band, the height drawn last on each side of its middle
	 * crossover: both reached two steps or more apart, it splits there. */
	int m_side_step[2] = { 0, 0 };
	int m_sides = 0;   /* bits: which sides this stroke has drawn in the band */
	static constexpr int SPLIT_STEPS = 2;
	int middle_split(int band) const {
		const int first = m_eq.first_of(band), last = m_eq.last_of(band);
		return first < last ? (first + last) / 2 : -1;
	}
	void note_side(double x, int to) {
		const int band = m_last_band, middle = middle_split(band);
		if (middle < 0 || !m_more_bands) return;
		const int side = snurra_eq::fine_at(snurra_eq_hz_at(x / std::max(1, width()))) > middle ? 1 : 0;
		m_side_step[side] = std::clamp(to, LOWEST, HIGHEST);
		m_sides |= 1 << side;
		if (m_sides != 3 || std::abs(m_side_step[0] - m_side_step[1]) < SPLIT_STEPS) return;
		m_eq.split(middle, true);
		m_eq.set_band_level(band, db_of(m_side_step[0]));
		m_eq.set_band_level(band + 1, db_of(m_side_step[1]));
		remake();
		m_last_band = band + side;
		m_sides = 0;
		update();
		if (changed) changed();
	}
	/* The split within a few pixels of x, or -1. */
	int split_near(double x) const {
		const double reach = std::max(4.0, fontMetrics().height() / 3.0);
		for (int i = 0; i < SNURRA_EQ_BANDS - 1; ++i)
			if (((m_eq.splits >> i) & 1) && std::abs(x_of(SNURRA_EQ_CROSSOVERS[i]) - x) <= reach) return i;
		return -1;
	}
	void set(int band, int to) {
		to = std::clamp(to, LOWEST, HIGHEST);
		if (step(band) == to) return;
		m_eq.set_band_level(band, db_of(to));
		update();
		if (changed) changed();
	}
	/* A stroke done: bands left near 0 dB and near each other joined. */
	void merge() {
		if (!m_eq.merge_near()) return;
		remake();
		update();
		if (changed) changed();
	}
};

#endif
