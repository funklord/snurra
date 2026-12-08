#include "snurra/wave_style.h"

#include <QAction>
#include <QActionGroup>
#include <QMenu>
#include <QPainter>
#include <QSettings>

#include <algorithm>
#include <array>
#include <cmath>

namespace {
const QString COLOURS_KEY = QStringLiteral("waveform/colours");
const QString SHAPE_KEY = QStringLiteral("waveform/shape");

QSettings settings() {
	return QSettings(QStringLiteral("snurra"), QStringLiteral("snurra"));
}

struct stop {
	double at;
	int r, g, b;
};

/* A colour along a gradient's stops, `t` from 0 to 1. */
template <size_t N> QColor along(const std::array<stop, N> &stops, double t) {
	t = std::clamp(t, 0.0, 1.0);
	for (size_t i = 1; i < N; ++i) {
		if (t > stops[i].at) continue;
		const stop &a = stops[i - 1], &b = stops[i];
		const double u = (t - a.at) / std::max(1e-9, b.at - a.at);
		return QColor(int(a.r + (b.r - a.r) * u), int(a.g + (b.g - a.g) * u), int(a.b + (b.b - a.b) * u));
	}
	return QColor(stops[N - 1].r, stops[N - 1].g, stops[N - 1].b);
}

const std::array<stop, 6> SPECTRUM{ { { 0, 230, 40, 30 },
	                              { 0.25, 245, 140, 20 },
	                              { 0.45, 240, 220, 40 },
	                              { 0.65, 60, 200, 90 },
	                              { 0.8, 40, 190, 230 },
	                              { 1, 70, 100, 255 } } };
const std::array<stop, 4> INFRARED{ { { 0, 175, 20, 10 }, { 0.35, 225, 55, 15 }, { 0.65, 255, 125, 0 }, { 1, 255, 240, 120 } } };
const std::array<stop, 4> ULTRAVIOLET{ { { 0, 75, 10, 140 }, { 0.4, 140, 45, 225 }, { 0.7, 230, 75, 205 }, { 1, 255, 205, 255 } } };

QColor mixed(const QColor &colour, const QColor &ground, double strength) {
	if (strength >= 1) return colour;
	const double s = std::clamp(strength, 0.0, 1.0);
	return QColor::fromRgbF(float(s * colour.redF() + (1 - s) * ground.redF()), float(s * colour.greenF() + (1 - s) * ground.greenF()),
	                        float(s * colour.blueF() + (1 - s) * ground.blueF()));
}

/* Where a column's sound sits, 0 all low to 1 all high, by its bands as
 * kept -- square roots of their levels, so a hi-hat's quiet top counts
 * against a kick's loud bottom as an ear hears it; -1 for silence. */
double place_of(const snurra_peak &peak) {
	const double sum = double(peak.low) + peak.mid + peak.high;
	return sum <= 0 ? -1 : (0.5 * peak.mid + peak.high) / sum;
}
}

snurra_wave_style &snurra_wave_style::shared() {
	static snurra_wave_style *one = new snurra_wave_style;
	return *one;
}

snurra_wave_style::snurra_wave_style() {
	const QSettings kept = settings();
	m_chosen_colours = kept.value(COLOURS_KEY).toString();
	m_chosen_shape = kept.value(SHAPE_KEY).toString();
	m_colours = colours_named(m_chosen_colours);
	m_shape = shape_named(m_chosen_shape);
}

QList<QPair<QString, QString>> snurra_wave_style::colour_choices() {
	return { { tr("Default (spectrum)"), QString() },
		 { tr("The deck's colour"), QStringLiteral("deck") },
		 { tr("Spectrum: low red, high blue"), QStringLiteral("spectrum") },
		 { tr("Red, green, blue: low, mid, high"), QStringLiteral("rgb") },
		 { tr("Infrared"), QStringLiteral("infrared") },
		 { tr("Ultraviolet"), QStringLiteral("ultraviolet") } };
}

QList<QPair<QString, QString>> snurra_wave_style::shape_choices() {
	return { { tr("Default (filled)"), QString() },
		 { tr("Filled"), QStringLiteral("filled") },
		 { tr("Three bands"), QStringLiteral("bands") },
		 { tr("Bars"), QStringLiteral("bars") },
		 { tr("Half, from the bottom"), QStringLiteral("half") } };
}

snurra_wave_style::colours_t snurra_wave_style::colours_named(const QString &value) {
	if (value == QLatin1String("deck")) return deck;
	if (value == QLatin1String("rgb")) return rgb;
	if (value == QLatin1String("infrared")) return infrared;
	if (value == QLatin1String("ultraviolet")) return ultraviolet;
	return spectrum;
}

snurra_wave_style::shape_t snurra_wave_style::shape_named(const QString &value) {
	if (value == QLatin1String("bands")) return bands;
	if (value == QLatin1String("bars")) return bars;
	if (value == QLatin1String("half")) return half;
	return filled;
}

/* Kept as the person's choice; "Default" a choice too, following the
 * build's, so nothing is written for it (working-practice: a config
 * file records choices). */
void snurra_wave_style::choose_colours(const QString &value) {
	QSettings kept = settings();
	if (value.isEmpty()) kept.remove(COLOURS_KEY);
	else kept.setValue(COLOURS_KEY, value);
	m_chosen_colours = value;
	m_colours = colours_named(value);
	emit changed();
}

void snurra_wave_style::choose_shape(const QString &value) {
	QSettings kept = settings();
	if (value.isEmpty()) kept.remove(SHAPE_KEY);
	else kept.setValue(SHAPE_KEY, value);
	m_chosen_shape = value;
	m_shape = shape_named(value);
	emit changed();
}

void snurra_wave_style::add_menus(QMenu *menu) {
	auto add = [this, menu](const QString &title, const QList<QPair<QString, QString>> &choices, const QString &chosen,
	                        void (snurra_wave_style::*choose)(const QString &)) {
		QMenu *sub = menu->addMenu(title);
		QActionGroup *group = new QActionGroup(sub);
		for (const auto &choice : choices) {
			QAction *action = sub->addAction(choice.first);
			action->setCheckable(true);
			action->setChecked(chosen == choice.second);
			group->addAction(action);
			connect(action, &QAction::triggered, this, [this, choose, value = choice.second] { (this->*choose)(value); });
		}
	};
	add(tr("Waveform colours"), colour_choices(), m_chosen_colours, &snurra_wave_style::choose_colours);
	add(tr("Waveform shape"), shape_choices(), m_chosen_shape, &snurra_wave_style::choose_shape);
}

QColor snurra_wave_style::colour_of(const snurra_peak &peak, const QColor &base, const QColor &ground, double strength) const {
	QColor made = base;
	const double place = place_of(peak);
	switch (m_colours) {
	case deck: break;
	case spectrum:
		if (place >= 0) made = along(SPECTRUM, place);
		break;
	case infrared:
		if (place >= 0) made = along(INFRARED, place);
		break;
	case ultraviolet:
		if (place >= 0) made = along(ULTRAVIOLET, place);
		break;
	case rgb: {
		/* Each band's colour added in by its share, the loudest band's
		 * whole: soft reds, greens and blues rather than a screen's own,
		 * which side by side were hard to look at. */
		static const int LOW[3] = { 230, 50, 40 }, MID[3] = { 60, 210, 70 }, HIGH[3] = { 60, 110, 255 };
		const int most = std::max({ int(peak.low), int(peak.mid), int(peak.high) });
		if (most > 0) {
			int channel[3];
			for (int c = 0; c < 3; ++c)
				channel[c] = std::min(255, (peak.low * LOW[c] + peak.mid * MID[c] + peak.high * HIGH[c]) / most);
			made = QColor(channel[0], channel[1], channel[2]);
		}
		break;
	}
	}
	return mixed(made, ground, strength);
}

void snurra_wave_style::paint_column(QPainter &painter, int x, int width, double top, double height, const snurra_peak &peak, float scale,
                                     const QColor &base, const QColor &ground, double strength) const {
	if (m_shape == bars && (x / std::max(1, width)) % 3 == 2) return;
	const double centre = top + height / 2.0;
	const double reach = std::max(0.0, (height - 2) / 2.0);
	auto size = [scale](float level) { return std::min(1.0, double(level) * scale); };
	if (m_shape == bands) {
		/* Each band its colour: the low, the mid and the high of this
		 * palette, or the base darker, as is and lighter. */
		struct one {
			double size;
			QColor colour;
		};
		std::array<one, 3> parts{};
		const float levels[3] = { snurra_peak::level(peak.low), snurra_peak::level(peak.mid), snurra_peak::level(peak.high) };
		for (int b = 0; b < 3; ++b) {
			snurra_peak alone;
			(b == 0 ? alone.low : b == 1 ? alone.mid : alone.high) = 255;
			QColor colour = colour_of(alone, base, ground, 1);
			if (m_colours == deck) colour = b == 0 ? base.darker(150) : b == 2 ? base.lighter(150) : base;
			parts[size_t(b)] = { size(levels[b]), mixed(colour, ground, strength) };
		}
		std::sort(parts.begin(), parts.end(), [](const one &a, const one &b) { return a.size > b.size; });
		for (const one &part : parts) {
			const double h = std::max(0.5, part.size * reach);
			painter.fillRect(QRectF(x, centre - h, width, 2 * h), part.colour);
		}
		return;
	}
	const QColor colour = colour_of(peak, base, ground, strength);
	const double loud = size(peak.all);
	if (m_shape == half) {
		const double h = std::max(1.0, loud * (height - 2));
		painter.fillRect(QRectF(x, top + height - 1 - h, width, h), colour);
		return;
	}
	const double h = std::max(0.5, loud * reach);
	painter.fillRect(QRectF(x, centre - h, width, 2 * h), colour);
}
