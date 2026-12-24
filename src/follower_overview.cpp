#include "snurra/follower_overview.h"

#include <QAbstractSlider>
#include <QHelpEvent>
#include <QLoggingCategory>
#include <QMouseEvent>
#include <QPainter>
#include <QTimer>
#include <QToolButton>
#include <QToolTip>

#include <algorithm>
#include <cmath>

#include "snurra/arrange.h"
#include "snurra/chord_follower.h"
#include "snurra/clock.h"
#include "snurra/controls.h"
#include "snurra/follower.h"
#include "snurra/follower_panel.h"
#include "snurra/follower_rack.h"
#include "snurra/organ_follower.h"
#include "snurra/sections.h"

Q_LOGGING_CATEGORY(follower_overview_log, "snurra.follower.overview", QtInfoMsg)

namespace {
/* Across it, in beats, and of those gone by: four bars to come and the
 * beat or two just played, as far as the followers have composed. */
constexpr double BEATS = 18, BEFORE = 2;

const char *const NOTE_NAMES[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };

/* The chord the pad, or else the organ, plays in `bar`; false for none of
 * them on with that bar composed. */
bool chords_in(const snurra_follower_rack *rack, int64_t bar, snurra_chord_bar &chords) {
	for (const QString &word : rack->devices()) {
		snurra_follower *one = rack->made(word);
		if (!one || !one->on()) continue;
		if (auto *pad = dynamic_cast<snurra_chord_follower *>(one)) {
			if (pad->chords_of(bar, chords)) return true;
		} else if (auto *organ = dynamic_cast<snurra_organ_follower *>(one)) {
			if (organ->chords_of(bar, chords)) return true;
		}
	}
	return false;
}
}

QColor snurra_follower_overview::dimmed(const QColor &text, const QColor &ground) {
	/* Two parts the text's to one the ground's. */
	return QColor::fromRgbF((2 * text.redF() + ground.redF()) / 3, (2 * text.greenF() + ground.greenF()) / 3, (2 * text.blueF() + ground.blueF()) / 3);
}

QString snurra_chord_name(uint16_t mask) {
	if (!mask) return QString();
	/* The shapes tried on each root, the fullest first: a seventh's
	 * triad would be named before it otherwise. */
	struct shape_t {
		uint16_t notes;
		const char *says;
	};
	static const shape_t SHAPES[] = {
		{ 0x891, "maj7" }, { 0x491, "7" }, { 0x489, "m7" }, { 0x449, "m7b5" },
		{ 0x091, "" }, { 0x089, "m" }, { 0x049, "dim" }, { 0x111, "aug" }, { 0x0a1, "sus4" }, { 0x085, "sus2" }, { 0x081, "5" },
	};
	for (const shape_t &shape : SHAPES)
		for (int root = 0; root < 12; ++root) {
			const uint16_t turned = uint16_t(((shape.notes << root) | (shape.notes >> (12 - root))) & 0xfff);
			if (turned == mask) return QLatin1String(NOTE_NAMES[root]) + QLatin1String(shape.says);
		}
	/* Something else: its lowest class, as a reader of a lead sheet would
	 * want a root at least. */
	int lowest = 0;
	while (!(mask >> lowest & 1)) ++lowest;
	return QLatin1String(NOTE_NAMES[lowest]) + QStringLiteral("?");
}

snurra_follower_overview::snurra_follower_overview(snurra_follower_rack *rack, QWidget *parent)
        : QWidget(parent), m_rack(rack), m_timer(new QTimer(this)) {
	setObjectName(QStringLiteral("snurra-followers-overview"));
	setAccessibleName(tr("What every follower will play"));
	setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	QFont small = font();
	snurra_scale_font(small, 0.8);
	setFont(small);
	setToolTip(tr("Every follower at once on the bars to come: over them each bar's number, the part of the track it is in, where a fill comes and the chords played; in each lane what that follower will play. A name pressed turns it on or off, a lane pressed shows its knobs"));
	m_timer->setInterval(33);
	connect(m_timer, &QTimer::timeout, this, [this] {
		double beat = 0;
		const bool going = now(beat);
		if (going) m_now = beat;
		if (going || m_going) update();
		m_going = going;
	});
	connect(m_rack, &snurra_follower_rack::devices_changed, this, [this] {
		updateGeometry();
		update();
	});
}

int snurra_follower_overview::head_high() const { return fontMetrics().height() + 2; }
int snurra_follower_overview::lane_high() const { return std::max(12, fontMetrics().height()); }

int snurra_follower_overview::name_wide() const {
	int wide = fontMetrics().horizontalAdvance(QStringLiteral("guitar 16"));
	for (const QString &word : m_rack->devices()) wide = std::max(wide, fontMetrics().horizontalAdvance(m_rack->short_name(word)));
	return wide + 10;
}

QSize snurra_follower_overview::sizeHint() const {
	return { 360, head_high() + int(m_rack->devices().size()) * lane_high() + 1 };
}

QSize snurra_follower_overview::minimumSizeHint() const { return { name_wide() + 60, sizeHint().height() }; }

QRect snurra_follower_overview::lane_rect(int lane) const {
	const int left = name_wide();
	return { left, head_high() + lane * lane_high(), std::max(1, width() - left), lane_high() };
}

QRect snurra_follower_overview::name_rect(int lane) const { return { 0, head_high() + lane * lane_high(), name_wide(), lane_high() }; }

double snurra_follower_overview::x_of(double beat, double now) const {
	const int left = name_wide();
	return left + (beat - now + BEFORE) / BEATS * double(std::max(1, width() - left));
}

double snurra_follower_overview::beat_at(double x) const {
	const int left = name_wide();
	return m_now - BEFORE + (x - left) / double(std::max(1, width() - left)) * BEATS;
}

snurra_follower *snurra_follower_overview::leading() const {
	for (const QString &word : m_rack->devices()) {
		snurra_follower *one = m_rack->made(word);
		double beat = 0;
		if (one && one->on() && one->heard_now(beat, snurra_clock_us())) return one;
	}
	return nullptr;
}

bool snurra_follower_overview::now(double &beat) const {
	snurra_follower *one = leading();
	return one && one->heard_now(beat, snurra_clock_us());
}

int snurra_follower_overview::marks(const QString &word) const {
	snurra_follower *one = m_rack->made(word);
	double beat = 0;
	if (!one || !one->on() || !now(beat)) return 0;
	int count = 0;
	const int64_t first = int64_t(std::floor((beat - BEFORE) / 4)), last = int64_t(std::floor((beat - BEFORE + BEATS) / 4));
	const int rows = int(one->rows().size());
	for (int64_t bar = first; bar <= last; ++bar)
		for (int r = 0; r < rows; ++r) {
			snurra_follower::row_t row;
			one->row(r, bar, row);
			if (!row.known) continue;
			for (size_t s = 0; s < 16; ++s) {
				const double at = 4 * double(bar) + double(s) / 4;
				if (row.plays[s] > 0 && at >= beat - BEFORE && at < beat - BEFORE + BEATS) ++count;
			}
		}
	return count;
}

/* Where bar `bar` is among the track's parts, as the followers reckon it
 * (snurra_follower::place_of): each part begun on a bar and a phrase, a
 * fill every so many bars counted from its part's first. `part` -1 where
 * they are not known or not played by. */
snurra_place snurra_follower_overview::place_of(int64_t bar, int &part) const {
	part = -1;
	snurra_follower *one = leading();
	const int every = m_rack->fill_every();
	const snurra_follower::lead_t lead = one ? one->lead() : snurra_follower::lead_t();
	if (!one || !m_rack->by_parts() || !lead.structure || lead.structure->parts.empty() || lead.rate <= 0) return snurra_place_in_bars(snurra_structure{}, {}, bar, every);
	const int first = one->one();
	const std::vector<int64_t> starts = snurra_part_bars(*lead.structure, [&lead, first](qint64 us) { return (lead.beat_of(double(us) * lead.rate / 1e6) - first) / 4; });
	for (size_t i = 0; i < starts.size() && i < lead.structure->parts.size(); ++i)
		if (starts[i] <= bar) part = int(i);
	return snurra_place_in_bars(*lead.structure, starts, bar, every);
}

QString snurra_follower_overview::part_of(int64_t bar) const {
	int part = -1;
	const snurra_place place = place_of(bar, part);
	snurra_follower *one = leading();
	if (part < 0 || !one) return QString();
	const snurra_follower::lead_t lead = one->lead();
	const QString name = lead.structure->parts[size_t(part)].name();
	switch (place.playing) {
	case SNURRA_PLAY_THIN: return tr("%1, thin").arg(name);
	case SNURRA_PLAY_HELD: return tr("%1, held back").arg(name);
	default: return name;
	}
}

QString snurra_follower_overview::chord_of(int64_t bar, int beat) const {
	snurra_chord_bar chords;
	if (!chords_in(m_rack, bar, chords)) return QString();
	/* The chord sounding on the beat: struck there, or held from before
	 * it in the bar. */
	for (int s = std::clamp(beat, 0, 3) * 4; s >= 0; --s)
		if (chords[size_t(s)].on) return snurra_chord_name(chords[size_t(s)].mask);
	return QString();
}

void snurra_follower_overview::showEvent(QShowEvent *event) {
	QWidget::showEvent(event);
	m_timer->start();
}

void snurra_follower_overview::hideEvent(QHideEvent *event) {
	QWidget::hideEvent(event);
	m_timer->stop();
}

void snurra_follower_overview::paintEvent(QPaintEvent *) {
	QPainter painter(this);
	painter.setRenderHint(QPainter::Antialiasing);
	painter.fillRect(rect(), palette().color(QPalette::Base));
	const QColor text = palette().color(QPalette::Text), faint = palette().color(QPalette::Disabled, QPalette::Text), play = palette().color(QPalette::Highlight);
	/* Words that are not lit: between the text and the ground, not the
	 * disabled text, which on a light desktop all but vanished -- "bass",
	 * "drums" in near-white on white (seen 2026-12-24). */
	const QColor quiet = dimmed(text, palette().color(QPalette::Base));
	const QStringList words = m_rack->devices();
	const int head = head_high(), left = name_wide();
	snurra_follower *lead = m_going ? leading() : nullptr;
	const double now = m_now;
	/* The names, lit while on, each with its level under it. */
	for (int i = 0; i < int(words.size()); ++i) {
		const QRect name = name_rect(i);
		snurra_follower_panel *panel = m_rack->panel(words[i]);
		const bool on = panel && panel->on();
		if (on) painter.fillRect(name.adjusted(1, 1, -1, -1), play.darker(140));
		painter.setPen(on ? snurra_text_on(play.darker(140), palette().color(QPalette::HighlightedText)) : quiet);
		painter.drawText(name.adjusted(4, 0, -2, -2), Qt::AlignLeft | Qt::AlignVCenter, m_rack->short_name(words[i]));
		if (QAbstractSlider *level = panel ? panel->slider("level") : nullptr) {
			const double share = double(level->value() - level->minimum()) / double(std::max(1, level->maximum() - level->minimum()));
			painter.fillRect(QRectF(name.left() + 4, name.bottom() - 1, (name.width() - 8) * share, 2), on ? text : quiet);
		}
		painter.setPen(faint);
		painter.drawLine(QPointF(0, name.bottom() + 0.5), QPointF(width(), name.bottom() + 0.5));
	}
	painter.setPen(faint);
	painter.drawLine(QPointF(left - 0.5, 0), QPointF(left - 0.5, height()));
	if (!lead) {
		painter.setPen(quiet);
		painter.drawText(QRect(left + 4, 0, width() - left - 8, head), Qt::AlignLeft | Qt::AlignVCenter,
		                 tr("Turn a follower on by its name, and play a deck with beats: what each will play shows here"));
		return;
	}
	painter.setClipRect(QRect(left, 0, width() - left, height()));
	/* Each lane's coming sixteenths. */
	const int64_t first = int64_t(std::floor((now - BEFORE) / 4)), last = int64_t(std::floor((now - BEFORE + BEATS) / 4));
	const double step = x_of(1, now) - x_of(0, now);
	for (int i = 0; i < int(words.size()); ++i) {
		snurra_follower *one = m_rack->made(words[i]);
		const QRect where = lane_rect(i);
		if (!one || !one->on()) continue;
		const int rows = int(one->rows().size());
		const double high = double(where.height() - 2) / double(std::max(1, rows));
		for (int r = 0; r < rows; ++r) {
			const double bottom = where.top() + 1 + high * double(r + 1);
			for (int64_t bar = first; bar <= last; ++bar) {
				snurra_follower::row_t row;
				one->row(r, bar, row);
				if (!row.known) continue;
				for (size_t s = 0; s < 16; ++s) {
					if (row.plays[s] <= 0) continue;
					const double beat = 4 * double(bar) + double(s) / 4, tall = std::max(0.3f, row.plays[s]) * high;
					const double since = now - beat;
					painter.fillRect(QRectF(x_of(beat, now), bottom - tall, std::max(2.0, step / 6), tall),
					                 since >= 0 && since < 0.2 ? play.lighter(150) : since >= 0 ? play.darker(150) : play);
				}
			}
		}
	}
	/* The beats and bars; over them each bar's number and part, and the
	 * chords where they change. */
	QString part_before, chord_before;
	for (int64_t beat = int64_t(std::ceil(now - BEFORE)); double(beat) <= now - BEFORE + BEATS; ++beat) {
		const bool begins = ((beat % 4) + 4) % 4 == 0;
		const double x = x_of(double(beat), now);
		painter.setPen(QPen(begins ? text : faint, begins ? 1.5 : 0.5));
		painter.drawLine(QPointF(x, begins ? 0 : head), QPointF(x, height()));
		const int64_t bar = int64_t(std::floor(double(beat) / 4));
		QString said;
		if (begins && beat >= 0) {
			said = QString::number(bar + 1);
			const QString part = part_of(bar);
			if (part != part_before) said += QStringLiteral(" ") + part;
			part_before = part;
			int in = -1;
			if (place_of(bar, in).leads) said += QStringLiteral(" ") + tr("fill");
		}
		const QString chord = chord_of(bar, int(((beat % 4) + 4) % 4));
		if (!chord.isEmpty() && chord != chord_before) said += (said.isEmpty() ? QString() : QStringLiteral(" ")) + chord;
		chord_before = chord;
		if (!said.isEmpty()) {
			painter.setPen(begins ? text : quiet);
			painter.drawText(QPointF(x + 3, fontMetrics().ascent() + 1), said);
		}
	}
	painter.setPen(QPen(snurra_mark_on(QColor(0xe0, 0x30, 0x30), palette().color(QPalette::Base)), 2));
	painter.drawLine(QPointF(x_of(now, now), 0), QPointF(x_of(now, now), height()));
}

void snurra_follower_overview::mouseReleaseEvent(QMouseEvent *event) {
	if (event->button() != Qt::LeftButton) return;
	const QStringList words = m_rack->devices();
	const QPoint at = event->position().toPoint();
	for (int i = 0; i < int(words.size()); ++i) {
		if (name_rect(i).contains(at)) {
			snurra_follower_panel *panel = m_rack->panel(words[i]);
			if (!panel) return;
			qCDebug(follower_overview_log, "%s turned %s from the overview", qPrintable(words[i]), panel->on() ? "off" : "on");
			panel->on_button()->click();
			update();
			return;
		}
		if (lane_rect(i).contains(at)) {
			m_rack->show_device(words[i]);
			return;
		}
	}
}

bool snurra_follower_overview::event(QEvent *event) {
	if (event->type() != QEvent::ToolTip) return QWidget::event(event);
	const QPoint at = static_cast<QHelpEvent *>(event)->pos();
	const QStringList words = m_rack->devices();
	for (int i = 0; i < int(words.size()); ++i) {
		if (!name_rect(i).contains(at) && !lane_rect(i).contains(at)) continue;
		snurra_follower_panel *panel = m_rack->panel(words[i]);
		QAbstractSlider *level = panel ? panel->slider("level") : nullptr;
		const QString name = m_rack->short_name(words[i]);
		const QString said = !panel || !panel->on() ? tr("%1: off. Press its name to turn it on, its lane to see its knobs").arg(name)
		                                            : tr("%1: on, level %2. Press its name to turn it off, its lane to see its knobs").arg(name).arg(level ? level->value() : 0);
		QToolTip::showText(static_cast<QHelpEvent *>(event)->globalPos(), said, this);
		return true;
	}
	return QWidget::event(event);
}
