#include "snurra/bass_panel.h"

#include <QGridLayout>
#include <QHash>
#include <QHBoxLayout>
#include <QLabel>
#include <QSettings>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <climits>

#include "snurra/clock.h"
#include "snurra/controls.h"
#include "snurra/deck.h"
#include "snurra/source.h"
#include "snurra/tile.h"

namespace {
QSettings settings() { return QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")); }

/* Each knob: its name for settings and controllers, its words, its
 * range in hundredths (the lowest note in semitones), and what the
 * parameter defaults to. */
struct about_t {
	const char *name;
	const char *caption;
	const char *says;
	int least, most;
	bool sound;
};
const about_t ABOUT[] = {
	{ "follow", QT_TRANSLATE_NOOP("snurra_bass_panel", "follow"), QT_TRANSLATE_NOOP("snurra_bass_panel", "Follow: left, the key's root throughout, a drone; right, each beat's own chord"), 0, 100, false },
	{ "density", QT_TRANSLATE_NOOP("snurra_bass_panel", "busy"), QT_TRANSLATE_NOOP("snurra_bass_panel", "How busy: left, one note a bar; right, every sixteenth"), 0, 100, false },
	{ "push", QT_TRANSLATE_NOOP("snurra_bass_panel", "push"), QT_TRANSLATE_NOOP("snurra_bass_panel", "Push: left, between the kicks (an off-beat bass); middle, anywhere; right, on them"), -100, 100, false },
	{ "motion", QT_TRANSLATE_NOOP("snurra_bass_panel", "motion"), QT_TRANSLATE_NOOP("snurra_bass_panel", "Motion: left, the root only; then octaves and fifths; right, the third and the scale"), 0, 100, false },
	{ "tension", QT_TRANSLATE_NOOP("snurra_bass_panel", "tension"), QT_TRANSLATE_NOOP("snurra_bass_panel", "Tension: left, notes of the chord; then of the scale; right, notes leading into the next chord"), 0, 100, false },
	{ "memory", QT_TRANSLATE_NOOP("snurra_bass_panel", "memory"), QT_TRANSLATE_NOOP("snurra_bass_panel", "Memory: left, a new phrase each time one ends; right, one phrase kept and carried through the chords"), 0, 100, false },
	{ "phrase", QT_TRANSLATE_NOOP("snurra_bass_panel", "phrase"), QT_TRANSLATE_NOOP("snurra_bass_panel", "Phrase: one bar, two or four; each bar after the first answers it"), 0, 2, false },
	{ "space", QT_TRANSLATE_NOOP("snurra_bass_panel", "space"), QT_TRANSLATE_NOOP("snurra_bass_panel", "Space: left, over the track's own bass; right, only where it is quiet, an answer"), 0, 100, false },
	{ "length", QT_TRANSLATE_NOOP("snurra_bass_panel", "length"), QT_TRANSLATE_NOOP("snurra_bass_panel", "Length: left, short notes; right, held, tied and glided"), 0, 100, false },
	{ "lowest", QT_TRANSLATE_NOOP("snurra_bass_panel", "low"), QT_TRANSLATE_NOOP("snurra_bass_panel", "How low: the lowest the root sits, E1 to A2"), 28, 45, true },
	{ "tone", QT_TRANSLATE_NOOP("snurra_bass_panel", "tone"), QT_TRANSLATE_NOOP("snurra_bass_panel", "Tone: left, dark and round; right, bright and buzzing"), 0, 100, true },
	{ "bite", QT_TRANSLATE_NOOP("snurra_bass_panel", "bite"), QT_TRANSLATE_NOOP("snurra_bass_panel", "Bite: how hard each note's filter opens and how much it rings"), 0, 100, true },
	{ "glide", QT_TRANSLATE_NOOP("snurra_bass_panel", "glide"), QT_TRANSLATE_NOOP("snurra_bass_panel", "Glide: how slowly a tied note slides into the next"), 0, 100, true },
	{ "sub", QT_TRANSLATE_NOOP("snurra_bass_panel", "sub"), QT_TRANSLATE_NOOP("snurra_bass_panel", "Sub: a sine an octave down"), 0, 100, true },
	{ "level", QT_TRANSLATE_NOOP("snurra_bass_panel", "level"), QT_TRANSLATE_NOOP("snurra_bass_panel", "Level"), 0, 100, true },
};

/* A parameter's value as a knob's, and back. */
int knob_of(const snurra_bass_params &p, const char *name) {
	const QByteArray n(name);
	if (n == "lowest") return p.lowest;
	if (n == "phrase") return p.phrase >= 4 ? 2 : p.phrase >= 2 ? 1 : 0;
	const float v = n == "follow"    ? p.follow
	                : n == "density" ? p.density
	                : n == "push"    ? p.push
	                : n == "motion"  ? p.motion
	                : n == "tension" ? p.tension
	                : n == "memory"  ? p.memory
	                : n == "space"   ? p.space
	                : n == "length"  ? p.length
	                : n == "tone"    ? p.tone
	                : n == "bite"    ? p.bite
	                : n == "glide"   ? p.glide
	                : n == "sub"     ? p.sub
	                                 : p.level;
	return int(std::lround(v * 100));
}

void set_from_knob(snurra_bass_params &p, const char *name, int value) {
	const QByteArray n(name);
	const float v = float(value) / 100.0f;
	if (n == "lowest") p.lowest = value;
	else if (n == "phrase") p.phrase = 1 << std::clamp(value, 0, 2);
	else if (n == "follow") p.follow = v;
	else if (n == "density") p.density = v;
	else if (n == "push") p.push = v;
	else if (n == "motion") p.motion = v;
	else if (n == "tension") p.tension = v;
	else if (n == "memory") p.memory = v;
	else if (n == "space") p.space = v;
	else if (n == "length") p.length = v;
	else if (n == "tone") p.tone = v;
	else if (n == "bite") p.bite = v;
	else if (n == "glide") p.glide = v;
	else if (n == "sub") p.sub = v;
	else if (n == "level") p.level = v;
}
}

snurra_bass_panel::snurra_bass_panel(std::function<snurra_bass_follower *()> follower, QWidget *parent)
        : QWidget(parent), m_follower(std::move(follower)) {
	setObjectName(QStringLiteral("snurra-bass-panel"));
	QVBoxLayout *column = new QVBoxLayout(this);
	m_on = new QToolButton(this);
	m_on->setObjectName(QStringLiteral("snurra-bass-on"));
	m_on->setText(tr("bass follower"));
	m_on->setCheckable(true);
	m_on->setAccessibleName(tr("Bass follower on"));
	m_on->setToolTip(tr("A bass line played under the deck heard most, in its tempo and its chords"));
	snurra_show_on(m_on);
	/* The beat heard now as a bar's first, where the grid's is not. */
	m_one = new QToolButton(this);
	m_one->setObjectName(QStringLiteral("snurra-bass-one"));
	m_one->setText(tr("one"));
	m_one->setAccessibleName(tr("This beat is a bar's first"));
	m_one->setToolTip(tr("Pressed on a bar's first beat: the bass's bars and phrases start there"));
	connect(m_one, &QToolButton::clicked, this, [this] {
		if (snurra_bass_follower *follower = m_follower ? m_follower() : nullptr) follower->set_one();
	});
	QHBoxLayout *top = new QHBoxLayout;
	top->addWidget(m_on);
	top->addWidget(m_one);
	top->addStretch(1);
	column->addLayout(top);
	const snurra_bass_params made;
	QSettings kept = settings();
	m_grid = new QGridLayout;
	for (const about_t &about : ABOUT) {
		/* A cell: the knob and its word above it. */
		QWidget *cell = new QWidget(this);
		QVBoxLayout *stack = new QVBoxLayout(cell);
		stack->setContentsMargins(0, 0, 0, 0);
		snurra_knob *knob = new snurra_knob(cell);
		knob->setObjectName(QStringLiteral("snurra-bass-%1").arg(QLatin1String(about.name)));
		knob->setAccessibleName(tr(about.caption));
		knob->setToolTip(tr(about.says));
		knob->setRange(about.least, about.most);
		knob->setNotchesVisible(true);
		const int home = knob_of(made, about.name);
		knob->set_home(home);
		knob->setValue(kept.value(QStringLiteral("bass/%1").arg(QLatin1String(about.name)), home).toInt());
		knob->setFixedSize(fontMetrics().height() * 5 / 2, fontMetrics().height() * 5 / 2);
		/* Its word above it, as the mixer's: a face's caption is read
		 * poorly on the knob's light grey. */
		QLabel *said = new QLabel(tr(about.caption).toUpper(), cell);
		QFont small = said->font();
		snurra_scale_font(small, 0.8);
		said->setFont(small);
		said->setAlignment(Qt::AlignHCenter);
		stack->addWidget(said);
		stack->addWidget(knob, 0, Qt::AlignHCenter);
		(about.sound ? m_sound_cells : m_line_cells).append(cell);
		m_knobs.append({ about.name, knob, about.least, about.most, home });
		connect(knob, &QDial::valueChanged, this, [this, name = about.name, home](int value) {
			/* The person's choice kept; back at the default, nothing. */
			QSettings kept = settings();
			const QString key = QStringLiteral("bass/%1").arg(QLatin1String(name));
			if (value == home) kept.remove(key);
			else kept.setValue(key, value);
			changed();
		});
	}
	column->addLayout(m_grid);
	column->addStretch(1);
	/* Its own width is the knobs' to fill, as many to a row as fit. */
	column->setSizeConstraint(QLayout::SetNoConstraint);
	reflow(INT_MAX);
	connect(m_on, &QToolButton::toggled, this, [this](bool on) {
		if (snurra_bass_follower *follower = m_follower ? m_follower() : nullptr) {
			follower->set_params(params());
			follower->set_on(on);
		}
	});
}

/* The largest cell: the knob, or its word where that is wider. */
QSize snurra_bass_panel::widest() const {
	QSize most;
	for (QWidget *one : m_line_cells + m_sound_cells) most = most.expandedTo(one->sizeHint());
	return most;
}

/* The cells in rows of as many as fit across `wide`, the line's first,
 * then the sound's. */
void snurra_bass_panel::reflow(int wide) {
	if (m_line_cells.isEmpty()) return;
	const int cell = widest().width() + m_grid->horizontalSpacing();
	const int columns = std::clamp((wide - contentsMargins().left() - contentsMargins().right()) / std::max(1, cell), 1, int(m_line_cells.size() + m_sound_cells.size()));
	if (columns == m_columns) return;
	m_columns = columns;
	/* Columns as wide as the widest word, so none is cut. */
	for (QWidget *one : m_line_cells + m_sound_cells) one->setMinimumWidth(widest().width());
	for (QWidget *one : m_line_cells + m_sound_cells) m_grid->removeWidget(one);
	/* All on one row where they fit; else the sound's on a row of their
	 * own where the line has one; narrower, flowing on from it. */
	const int line = int(m_line_cells.size()), sound = int(m_sound_cells.size());
	const int from = columns >= line + sound ? line : columns >= line ? columns : line;
	const QList<QWidget *> all = m_line_cells + m_sound_cells;
	for (int i = 0; i < all.size(); ++i) {
		const int at = i < line ? i : from + (i - line);
		m_grid->addWidget(all[i], at / columns, at % columns);
	}
	updateGeometry();
}

QSize snurra_bass_panel::minimumSizeHint() const {
	const QSize cell = widest();
	const int columns = std::max(1, m_columns);
	const int line = int(m_line_cells.size()), sound = int(m_sound_cells.size());
	const int rows = columns >= line + sound ? 1 : columns >= line ? 1 + (sound + columns - 1) / columns : (line + sound + columns - 1) / columns;
	const QMargins margins = contentsMargins();
	const int top = m_on->sizeHint().height() + layout()->spacing();
	return { cell.width() + margins.left() + margins.right(), top + rows * (cell.height() + m_grid->verticalSpacing()) + margins.top() + margins.bottom() };
}

QSize snurra_bass_panel::sizeHint() const {
	/* All of a kind on a row. */
	const QSize cell = widest();
	const QMargins margins = contentsMargins();
	return { int(m_line_cells.size()) * (cell.width() + m_grid->horizontalSpacing()) + margins.left() + margins.right(),
		     m_on->sizeHint().height() + 2 * (cell.height() + m_grid->verticalSpacing()) + margins.top() + margins.bottom() };
}

void snurra_bass_panel::resizeEvent(QResizeEvent *event) {
	QWidget::resizeEvent(event);
	reflow(width());
}

snurra_bass_params snurra_bass_panel::params() const {
	snurra_bass_params p;
	for (const knob_t &one : m_knobs) set_from_knob(p, one.name, one.knob->value());
	return p;
}

bool snurra_bass_panel::on() const { return m_on->isChecked(); }

void snurra_bass_panel::set_on(bool on) { m_on->setChecked(on); }

void snurra_bass_panel::changed() {
	/* Not on yet: told when it is. */
	if (!m_on->isChecked() || !m_follower) return;
	if (snurra_bass_follower *follower = m_follower()) follower->set_params(params());
}

QList<QPair<QString, QWidget *>> snurra_bass_panel::controls() const {
	QList<QPair<QString, QWidget *>> all;
	all.append({ QStringLiteral("bass_on"), m_on });
	all.append({ QStringLiteral("bass_one"), m_one });
	for (const knob_t &one : m_knobs) all.append({ QStringLiteral("bass_%1").arg(QLatin1String(one.name)), one.knob });
	return all;
}

bool snurra_bass_panel::take(const QString &control, double at, int step, bool relative, bool off) {
	if (control == QLatin1String("bass_on")) {
		if (!off) m_on->toggle();
		return true;
	}
	if (control == QLatin1String("bass_one")) {
		if (!off) m_one->click();
		return true;
	}
	for (const knob_t &one : m_knobs) {
		if (control != QStringLiteral("bass_%1").arg(QLatin1String(one.name))) continue;
		const int span = one.most - one.least;
		const int value = relative ? one.knob->value() + step * std::max(1, span / 100)
		                           : one.least + int(std::lround(std::clamp(at, 0.0, 1.0) * span));
		one.knob->setValue(std::clamp(value, one.least, one.most));
		return true;
	}
	return false;
}

snurra_bass_follower::lead_t snurra_bass_lead(const QList<snurra_tile *> &tiles) {
	snurra_bass_follower::lead_t lead;
	float loudest = 0;
	for (snurra_tile *tile : tiles) {
		if (!tile || !tile->playing() || tile->deck()->heard_gain() <= loudest || !tile->beats().valid()) continue;
		if (!tile->state().player.empty()) continue;
		loudest = tile->deck()->heard_gain();
		snurra_deck *sound = tile->deck();
		lead.source = tile->state().sound_source();
		lead.audio_track = tile->state().audio_track;
		lead.grid = tile->beats();
		lead.at_us = snurra_clock_us();
		lead.frame = sound->position_at(lead.at_us);
		lead.rate = sound->rate();
		lead.tempo = double(sound->tempo());
		lead.playing = true;
		lead.semitones = tile->key_shift();
		/* A stem file plays its mix as sound track 0 once open, which its
		 * state then says; its stems are the file's own still. */
		snurra_tile_state played = tile->state();
		if (played.audio_track == 0) played.audio_track = -1;
		/* Asked twenty times a second on the GUI thread, and finding them
		 * opens the stem file with FFmpeg, 0.6 ms each: kept per track
		 * until its deck's stems change -- a separation finished while it
		 * plays (snurra_deck::attach_stems) -- or for two seconds, for one
		 * finished beside a deck that takes none. */
		struct known_t {
			int count = -1;
			int64_t at_us = 0;
			QString stems;
			QStringList names;
		};
		static QHash<QString, known_t> known;
		const QString key = lead.source + QLatin1Char('|') + QString::number(played.audio_track);
		known_t &one = known[key];
		if (one.count != sound->stem_count() || lead.at_us - one.at_us > 2000000) {
			one.count = sound->stem_count();
			one.at_us = lead.at_us;
			one.stems = snurra_tile::stems_for(played);
			one.names = one.stems.isEmpty() ? QStringList() : snurra_stem_names(one.stems);
		}
		if (known.size() > 16) {
			const known_t kept = one;
			known.clear();
			known.insert(key, kept);
		}
		lead.stems = known[key].stems;
		const QStringList names = known[key].names;
		const int bass_stem = int(names.indexOf(QStringLiteral("bass")));
		lead.track_bass = bass_stem >= 0 ? tile->stem_level(bass_stem) : 1.0f;
	}
	return lead;
}
