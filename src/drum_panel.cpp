#include "snurra/drum_panel.h"

#ifdef CONFIG_SNURRA_FX
#include "snurra/drum_sounds.h"
#endif

#include <QDialog>
#include <QHBoxLayout>
#include <QLoggingCategory>
#include <QSettings>
#include <QShortcut>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

#include "snurra/clock.h"
#include "snurra/controls.h"
#include "snurra/drum_steps.h"
#include "snurra/in_window.h"

Q_LOGGING_CATEGORY(drum_panel_log, "snurra.drum.panel", QtInfoMsg)

namespace {
/* Each knob: its name for settings and controllers, its words, its range
 * in hundredths (the tone in hundredths of an octave either way). */
struct about_t {
	const char *name;
	const char *caption;
	const char *says;
	int least, most;
	bool sound;
};
const about_t ABOUT[] = {
	{ "follow", QT_TRANSLATE_NOOP("snurra_drum_panel", "follow"), QT_TRANSLATE_NOOP("snurra_drum_panel", "Follow: left, a groove of its own; right, the track's own drums' pattern, doubled"), 0, 100, false },
	{ "density", QT_TRANSLATE_NOOP("snurra_drum_panel", "busy"), QT_TRANSLATE_NOOP("snurra_drum_panel", "How busy: left, a kick and a snare a bar; right, every sixteenth's hat and a busy kick and snare"), 0, 100, false },
	{ "broken", QT_TRANSLATE_NOOP("snurra_drum_panel", "broken"), QT_TRANSLATE_NOOP("snurra_drum_panel", "Broken: left, four on the floor; right, a broken beat, its kicks off the beat"), 0, 100, false },
	{ "swing", QT_TRANSLATE_NOOP("snurra_drum_panel", "swing"), QT_TRANSLATE_NOOP("snurra_drum_panel", "Swing: left, straight; right, the off sixteenths late, a triplet's shuffle"), 0, 100, false },
	{ "space", QT_TRANSLATE_NOOP("snurra_drum_panel", "space"), QT_TRANSLATE_NOOP("snurra_drum_panel", "Space: left, over the track's own drums; right, only where they are quiet, an answer"), 0, 100, false },
	{ "ghost", QT_TRANSLATE_NOOP("snurra_drum_panel", "ghost"), QT_TRANSLATE_NOOP("snurra_drum_panel", "Ghost: quiet snare notes between the main ones"), 0, 100, false },
	{ "fill", QT_TRANSLATE_NOOP("snurra_drum_panel", "fill"), QT_TRANSLATE_NOOP("snurra_drum_panel", "Fill: left, none; right, the phrase's last half bar a snare roll"), 0, 100, false },
	{ "memory", QT_TRANSLATE_NOOP("snurra_drum_panel", "memory"), QT_TRANSLATE_NOOP("snurra_drum_panel", "Memory: left, a new pattern each phrase and bars varied; right, one pattern kept"), 0, 100, false },
	{ "phrase", QT_TRANSLATE_NOOP("snurra_drum_panel", "phrase"), QT_TRANSLATE_NOOP("snurra_drum_panel", "Phrase: one bar, two or four; a fill ends each"), 0, 2, false },
	{ "tone", QT_TRANSLATE_NOOP("snurra_drum_panel", "tone"), QT_TRANSLATE_NOOP("snurra_drum_panel", "Tone: the drums' pitch, an octave down to an octave up"), -100, 100, true },
	{ "clap", QT_TRANSLATE_NOOP("snurra_drum_panel", "clap"), QT_TRANSLATE_NOOP("snurra_drum_panel", "Clap: left, a snare; right, a clap"), 0, 100, true },
	{ "kick", QT_TRANSLATE_NOOP("snurra_drum_panel", "kick"), QT_TRANSLATE_NOOP("snurra_drum_panel", "The kick's level"), 0, 100, true },
	{ "snare", QT_TRANSLATE_NOOP("snurra_drum_panel", "snare"), QT_TRANSLATE_NOOP("snurra_drum_panel", "The snare's level"), 0, 100, true },
	{ "hat", QT_TRANSLATE_NOOP("snurra_drum_panel", "hat"), QT_TRANSLATE_NOOP("snurra_drum_panel", "The hats' level"), 0, 100, true },
	{ "level", QT_TRANSLATE_NOOP("snurra_drum_panel", "level"), QT_TRANSLATE_NOOP("snurra_drum_panel", "Level"), 0, 100, true },
};

/* A parameter's value as a knob's, and back. */
int knob_of(const snurra_drum_params &p, const char *name) {
	const QByteArray n(name);
	if (n == "phrase") return p.phrase >= 4 ? 2 : p.phrase >= 2 ? 1 : 0;
	if (n == "tone") return int(std::lround(std::log2(std::clamp(p.tone, 0.5f, 2.0f)) * 100));
	const float v = n == "follow"    ? p.follow
	                : n == "density" ? p.density
	                : n == "broken"  ? p.broken
	                : n == "swing"   ? p.swing
	                : n == "space"   ? p.space
	                : n == "ghost"   ? p.ghost
	                : n == "fill"    ? p.fill
	                : n == "memory"  ? p.memory
	                : n == "clap"    ? p.clap
	                : n == "kick"    ? p.kick
	                : n == "snare"   ? p.snare
	                : n == "hat"     ? p.hat
	                                 : p.level;
	return int(std::lround(v * 100));
}

void set_from_knob(snurra_drum_params &p, const char *name, int value) {
	const QByteArray n(name);
	const float v = float(value) / 100.0f;
	if (n == "phrase") p.phrase = 1 << std::clamp(value, 0, 2);
	else if (n == "tone") p.tone = std::pow(2.0f, v);
	else if (n == "follow") p.follow = v;
	else if (n == "density") p.density = v;
	else if (n == "broken") p.broken = v;
	else if (n == "swing") p.swing = v;
	else if (n == "space") p.space = v;
	else if (n == "ghost") p.ghost = v;
	else if (n == "fill") p.fill = v;
	else if (n == "memory") p.memory = v;
	else if (n == "clap") p.clap = v;
	else if (n == "kick") p.kick = v;
	else if (n == "snare") p.snare = v;
	else if (n == "hat") p.hat = v;
	else if (n == "level") p.level = v;
}

std::vector<snurra_follower_panel::knob_spec> specs() {
	const snurra_drum_params made;
	std::vector<snurra_follower_panel::knob_spec> all;
	for (const about_t &about : ABOUT)
		all.push_back({ about.name, snurra_drum_panel::tr(about.caption), snurra_drum_panel::tr(about.says), about.least, about.most,
		                knob_of(made, about.name), about.sound });
	return all;
}

snurra_follower_panel::words_t words() {
	return { snurra_drum_panel::tr("drum follower"), snurra_drum_panel::tr("Drum follower on"),
		     snurra_drum_panel::tr("Drums played with the deck heard most, in its tempo, doubling or answering its own"),
		     snurra_drum_panel::tr("Pressed on a bar's first beat: the drums' bars and phrases start there"),
		     snurra_drum_panel::tr("pattern"), snurra_drum_panel::tr("sound") };
}

/* In the order of snurra_drum_kit. */
snurra_follower_panel::choice_spec kits() {
	return { "kit", snurra_drum_panel::tr("Kit: which drums play; a sound of your own for a drum pad plays in every kit"),
		     { { "electro", snurra_drum_panel::tr("electro") },
		       { "808", snurra_drum_panel::tr("808") },
		       { "909", snurra_drum_panel::tr("909") },
		       { "boom_bap", snurra_drum_panel::tr("boom bap") } } };
}

/* In the order of snurra_drum_pattern; the first the follower's own. */
snurra_follower_panel::choice_spec patterns() {
	return { "pattern", snurra_drum_panel::tr("Pattern: which family of grooves the knobs shape; the first the follower's own, four on the floor broken by \"broken\""),
		     { { "own", snurra_drum_panel::tr("own groove") },
		       { "house", snurra_drum_panel::tr("house") },
		       { "breakbeat", snurra_drum_panel::tr("breakbeat") },
		       { "garage", snurra_drum_panel::tr("two-step garage") },
		       { "half_time", snurra_drum_panel::tr("half time") },
		       { "trap", snurra_drum_panel::tr("trap") },
		       { "clave", snurra_drum_panel::tr("son clave 3-2") },
		       { "dembow", snurra_drum_panel::tr("dembow") },
		       { "dnb", snurra_drum_panel::tr("drum and bass") },
		       { "rock", snurra_drum_panel::tr("rock backbeat") } } };
}

/* Presets: a pattern and the knobs that make it, each then the person's
 * to move. Knobs in hundredths; "kit" and "pattern" places in their
 * lists. */
std::vector<snurra_follower_panel::style_spec> styles() {
	using S = snurra_follower_panel::style_spec;
	return {
		S{ snurra_drum_panel::tr("deep house"), { { "pattern", SNURRA_DRUM_HOUSE }, { "follow", 20 }, { "density", 40 }, { "broken", 0 }, { "swing", 15 }, { "ghost", 10 }, { "fill", 20 }, { "memory", 90 }, { "kit", SNURRA_DRUM_KIT_909 } } },
		S{ snurra_drum_panel::tr("techno"), { { "pattern", SNURRA_DRUM_HOUSE }, { "follow", 10 }, { "density", 60 }, { "broken", 0 }, { "swing", 0 }, { "ghost", 0 }, { "fill", 10 }, { "memory", 100 }, { "kit", SNURRA_DRUM_KIT_909 } } },
		S{ snurra_drum_panel::tr("disco"), { { "pattern", SNURRA_DRUM_HOUSE }, { "follow", 30 }, { "density", 90 }, { "broken", 0 }, { "swing", 10 }, { "ghost", 20 }, { "fill", 40 }, { "memory", 80 }, { "kit", SNURRA_DRUM_KIT_ELECTRO } } },
		S{ snurra_drum_panel::tr("funk"), { { "pattern", SNURRA_DRUM_OWN }, { "follow", 40 }, { "density", 65 }, { "broken", 60 }, { "swing", 35 }, { "ghost", 70 }, { "fill", 40 }, { "memory", 70 }, { "kit", SNURRA_DRUM_KIT_BOOM_BAP } } },
		S{ snurra_drum_panel::tr("breaks"), { { "pattern", SNURRA_DRUM_BREAKBEAT }, { "follow", 20 }, { "density", 45 }, { "broken", 0 }, { "swing", 20 }, { "ghost", 40 }, { "fill", 30 }, { "memory", 80 }, { "kit", SNURRA_DRUM_KIT_BOOM_BAP } } },
		S{ snurra_drum_panel::tr("hip hop"), { { "pattern", SNURRA_DRUM_OWN }, { "follow", 30 }, { "density", 35 }, { "broken", 80 }, { "swing", 55 }, { "ghost", 30 }, { "fill", 20 }, { "memory", 90 }, { "kit", SNURRA_DRUM_KIT_BOOM_BAP } } },
		S{ snurra_drum_panel::tr("garage"), { { "pattern", SNURRA_DRUM_GARAGE }, { "follow", 20 }, { "density", 50 }, { "broken", 0 }, { "swing", 60 }, { "ghost", 30 }, { "fill", 30 }, { "memory", 80 }, { "kit", SNURRA_DRUM_KIT_909 } } },
		S{ snurra_drum_panel::tr("dub"), { { "pattern", SNURRA_DRUM_HALF_TIME }, { "follow", 10 }, { "density", 30 }, { "broken", 0 }, { "swing", 25 }, { "ghost", 20 }, { "fill", 15 }, { "memory", 100 }, { "kit", SNURRA_DRUM_KIT_BOOM_BAP } } },
		S{ snurra_drum_panel::tr("trap"), { { "pattern", SNURRA_DRUM_TRAP }, { "follow", 10 }, { "density", 50 }, { "broken", 0 }, { "swing", 0 }, { "ghost", 0 }, { "fill", 20 }, { "memory", 70 }, { "kit", SNURRA_DRUM_KIT_808 } } },
		S{ snurra_drum_panel::tr("latin"), { { "pattern", SNURRA_DRUM_CLAVE }, { "follow", 20 }, { "density", 45 }, { "broken", 0 }, { "swing", 0 }, { "ghost", 10 }, { "fill", 20 }, { "memory", 100 }, { "kit", SNURRA_DRUM_KIT_ELECTRO } } },
		S{ snurra_drum_panel::tr("reggaeton"), { { "pattern", SNURRA_DRUM_DEMBOW }, { "follow", 10 }, { "density", 40 }, { "broken", 0 }, { "swing", 0 }, { "ghost", 0 }, { "fill", 20 }, { "memory", 100 }, { "kit", SNURRA_DRUM_KIT_808 } } },
		S{ snurra_drum_panel::tr("drum and bass"), { { "pattern", SNURRA_DRUM_DNB }, { "follow", 20 }, { "density", 55 }, { "broken", 0 }, { "swing", 0 }, { "ghost", 50 }, { "fill", 30 }, { "memory", 80 }, { "kit", SNURRA_DRUM_KIT_BOOM_BAP } } },
		S{ snurra_drum_panel::tr("rock"), { { "pattern", SNURRA_DRUM_ROCK }, { "follow", 20 }, { "density", 45 }, { "broken", 0 }, { "swing", 0 }, { "ghost", 20 }, { "fill", 50 }, { "memory", 90 }, { "kit", SNURRA_DRUM_KIT_BOOM_BAP } } },
	};
}
}

snurra_drum_panel::snurra_drum_panel(std::function<snurra_drum_follower *()> follower, QWidget *parent, int number)
        : snurra_follower_panel("drum", number, words(), specs(), [follower] { return follower ? static_cast<snurra_follower *>(follower()) : nullptr; }, parent,
                                kits(), styles(), patterns()),
          m_drums(follower) {
	const QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
	const QString steps = kept.value(word() + QStringLiteral("/steps")).toString();
	if (!steps.isEmpty() && !snurra_drum_steps_read(steps, m_steps))
		qCWarning(drum_panel_log, "%s/steps keeps \"%s\", which is no bar of steps; begun empty", qPrintable(word()), qPrintable(steps));

	/* The window the steps are written in: a sheet over a phone's. */
	m_steps_window = new QDialog(this, SNURRA_PANEL_WINDOW);
	m_steps_window->setObjectName(QStringLiteral("snurra-drum-steps-window"));
	m_steps_window->setWindowTitle(tr("Drum steps"));
	auto *column = new QVBoxLayout(m_steps_window);
	column->setContentsMargins(4, 4, 4, 4);
	auto *top = new QHBoxLayout;
	m_written = new QToolButton(m_steps_window);
	m_written->setObjectName(QStringLiteral("snurra-drum-written"));
	m_written->setText(tr("as written"));
	m_written->setAccessibleName(tr("Drums as written"));
	m_written->setToolTip(tr("On: the drums play this bar as written, every bar from the next, in time with the deck they follow; off: they compose their own again"));
	m_written->setCheckable(true);
	m_written->setChecked(kept.value(word() + QStringLiteral("/written"), false).toBool());
	snurra_show_on(m_written);
	top->addWidget(m_written);
	auto *from = new QToolButton(m_steps_window);
	from->setObjectName(QStringLiteral("snurra-drum-steps-take"));
	from->setText(tr("from what plays"));
	from->setToolTip(tr("The bar the drums play now, into the steps, to be written on from there"));
	top->addWidget(from);
	auto *clear = new QToolButton(m_steps_window);
	clear->setObjectName(QStringLiteral("snurra-drum-steps-clear"));
	clear->setText(tr("clear"));
	clear->setToolTip(tr("Every step off"));
	top->addWidget(clear);
	top->addStretch(1);
	column->addLayout(top);
	m_editor = new snurra_drum_steps(m_steps_window);
	m_editor->set_bar(m_steps);
	m_editor->playing = [this]() -> int {
		/* Only a follower already made: a view asks nothing into being. */
		if (!on() || !m_drums) return -1;
		snurra_drum_follower *drums = m_drums();
		double beat = 0;
		if (!drums || !drums->heard_now(beat, snurra_clock_us()) || beat < 0) return -1;
		return int(std::fmod(beat, 4.0) * 4) % 16;
	};
	column->addWidget(m_editor, 1);
	/* The kit under a finger, and what it plays written down. */
	auto *under = new QHBoxLayout;
	m_record = new QToolButton(m_steps_window);
	m_record->setObjectName(QStringLiteral("snurra-drum-record"));
	m_record->setText(tr("record"));
	m_record->setAccessibleName(tr("Record the drum pads"));
	m_record->setToolTip(tr("On: what you strike on the pads is written into the steps, each on the nearest sixteenth, and played as written from then on. The drums have to be on, and a deck playing"));
	m_record->setCheckable(true);
	snurra_show_on(m_record);
	under->addWidget(m_record);
	const struct {
		int part;
		QString text, says;
		Qt::Key key;
	} pads[] = { { SNURRA_DRUM_KICK, tr("kick"), tr("Strike the kick (1)"), Qt::Key_1 },
		     { SNURRA_DRUM_SNARE, tr("snare"), tr("Strike the snare (2)"), Qt::Key_2 },
		     { SNURRA_DRUM_HAT, tr("hat"), tr("Strike the hat (3)"), Qt::Key_3 } };
	for (const auto &one : pads) {
		auto *pad = new QToolButton(m_steps_window);
		pad->setObjectName(QStringLiteral("snurra-drum-pad-%1").arg(one.part));
		pad->setText(one.text);
		pad->setAccessibleName(one.says);
		pad->setToolTip(one.says);
		pad->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		pad->setMinimumHeight(2 * fontMetrics().height() + 8);
		under->addWidget(pad, 1);
		m_pads[size_t(one.part)] = pad;
		connect(pad, &QToolButton::pressed, this, [this, part = one.part] { strike(part); });
		auto *key = new QShortcut(QKeySequence(one.key), m_steps_window);
		key->setAutoRepeat(false);
		connect(key, &QShortcut::activated, this, [this, part = one.part] { strike(part); });
	}
	column->addLayout(under);
	m_playing = new QTimer(this);
	m_playing->setInterval(40);
	connect(m_playing, &QTimer::timeout, m_editor, qOverload<>(&QWidget::update));
	connect(m_playing, &QTimer::timeout, this, &snurra_drum_panel::show_playable);
	connect(m_record, &QToolButton::toggled, this, [this](bool on) {
		qCInfo(drum_panel_log, "%s: the pads are %s", qPrintable(word()), on ? "recorded into the steps, played as written" : "recorded no more");
		if (on) m_written->setChecked(true);
	});

	m_steps_button = new QToolButton(this);
	m_steps_button->setObjectName(QStringLiteral("snurra-drum-steps-toggle"));
	m_steps_button->setText(tr("steps"));
	m_steps_button->setAccessibleName(tr("Drum steps window"));
	m_steps_button->setToolTip(tr("A bar of drums written by hand, sixteen steps a part, played as written"));
	m_steps_button->setCheckable(true);
	snurra_show_on(m_steps_button);
	add_row(new QWidget(this), { { "steps", m_steps_button } });
	add_controls({ { "record", m_record },
	               { "strike_kick", m_pads[SNURRA_DRUM_KICK] },
	               { "strike_snare", m_pads[SNURRA_DRUM_SNARE] },
	               { "strike_hat", m_pads[SNURRA_DRUM_HAT] } });
	show_playable();
	connect(m_steps_button, &QToolButton::toggled, this, [this](bool shown) {
		if (shown) {
			show_playable();
			m_playing->start();
		} else {
			m_playing->stop();
			/* Not left on where nobody sees it. */
			m_record->setChecked(false);
		}
		snurra_show_over(m_steps_window, shown);
	});
	connect(m_steps_window, &QDialog::finished, this, [this] { m_steps_button->setChecked(false); });

	connect(m_editor, &snurra_drum_steps::edited, this, [this] {
		m_steps = m_editor->bar();
		keep_steps();
	});
	connect(from, &QToolButton::clicked, this, &snurra_drum_panel::take_playing);
	connect(clear, &QToolButton::clicked, this, [this] {
		m_steps = snurra_drum_bar{};
		m_editor->set_bar(m_steps);
		keep_steps();
	});
	connect(m_written, &QToolButton::toggled, this, [this](bool on) {
		QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
		if (on) kept.setValue(word() + QStringLiteral("/written"), true);
		else kept.remove(word() + QStringLiteral("/written"));
		qCInfo(drum_panel_log, "%s plays %s from the next bar", qPrintable(word()), on ? "the steps as written" : "its own again");
		told_again();
	});
}

void snurra_drum_panel::show_playable() {
	const bool can = on();
	if (!can && m_record->isChecked()) m_record->setChecked(false);
	if (m_record->isEnabled() == can) return;
	m_record->setEnabled(can);
	for (QToolButton *pad : m_pads) pad->setEnabled(can);
}

void snurra_drum_panel::strike(int part) {
	constexpr float HARD = 0.8f;   /* a click's in the steps */
	if (part < 0 || part >= SNURRA_DRUM_PARTS) return;
	snurra_drum_follower *drums = on() && m_drums ? m_drums() : nullptr;
	if (!drums) {
		qCInfo(drum_panel_log, "%s struck while it is off: not sounded", qPrintable(word()));
		return;
	}
	drums->strike(snurra_drum_part(part), HARD);
	if (!m_record->isChecked()) return;
	const int64_t now = snurra_clock_us();
	double beat = 0, later = 0;
	if (!drums->heard_now(beat, now) || !drums->heard_now(later, now + 1000000) || beat < 0 || later <= beat) {
		qCInfo(drum_panel_log, "%s struck while recording, with no deck's beat to place it by: not written", qPrintable(word()));
		return;
	}
	/* The nearest step as it is heard: an off sixteenth is late by the swing. */
	const double at = std::fmod(beat, 4.0) * 4, swing = std::clamp(double(params().swing), 0.0, 1.0) / 3;
	const int from = int(std::floor(at));
	int nearest = from;
	double away = 1e9;
	for (int step = std::max(0, from - 1); step <= from + 1; ++step)
		if (const double off = step + ((step & 1) ? swing : 0) - at; std::abs(off) < std::abs(away)) {
			away = off;
			nearest = step;
		}
	/* Struck a little early, it is written once its step has gone by: at
	 * once, the drums would play it again right after the hand. */
	const double step_ms = 1000 / (4 * (later - beat));
	const int wait_ms = away > 0 ? int(std::ceil(away * step_ms)) + 30 : 0;
	qCDebug(drum_panel_log, "%s: part %d struck %.0f ms from step %d, written there in %d ms", qPrintable(word()), part, -away * step_ms, nearest % 16 + 1, wait_ms);
	if (wait_ms == 0) m_editor->write(part, nearest % 16, HARD);
	else QTimer::singleShot(wait_ms, m_editor, [this, part, step = nearest % 16] { m_editor->write(part, step, HARD); });
}

void snurra_drum_panel::take_playing() {
	snurra_drum_follower *drums = on() && m_drums ? m_drums() : nullptr;
	snurra_drum_bar hits{};
	if (!drums || drums->bar_now() < 0 || !drums->hits_of(drums->bar_now(), hits)) {
		qCInfo(drum_panel_log, "%s asked for the bar it plays, but plays none", qPrintable(word()));
		return;
	}
	for (snurra_drum_step &step : hits) step.roll = 0;
	m_steps = hits;
	m_editor->set_bar(m_steps);
	qCInfo(drum_panel_log, "%s's steps taken from bar %lld as it plays", qPrintable(word()), static_cast<long long>(drums->bar_now()));
	keep_steps();
}

/* The person's bar kept as written; played anew where it plays. */
void snurra_drum_panel::keep_steps() {
	QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
	kept.setValue(word() + QStringLiteral("/steps"), snurra_drum_steps_text(m_steps));
	if (m_written->isChecked()) told_again();
}

snurra_drum_params snurra_drum_panel::params() const {
	snurra_drum_params p;
	for (const about_t &about : ABOUT) set_from_knob(p, about.name, value(about.name));
	p.kit = choice();
	p.pattern = pattern();
	p.written = m_written && m_written->isChecked();
	p.steps = m_steps;
	return p;
}

void snurra_drum_take_pad_sounds(snurra_drum_follower *drums, QObject *context) {
	if (!drums) return;
#ifndef CONFIG_SNURRA_FX
	/* Built without effects: no pads, no sounds of one's own. */
	(void)context;
#else
	auto give = [drums] {
		const snurra_drum_sounds &all = snurra_drum_sounds::all();
		drums->set_sample(SNURRA_DRUM_KICK, all.sound(snurra_fx::kick));
		drums->set_sample(SNURRA_DRUM_SNARE, all.sound(snurra_fx::snare));
		drums->set_sample(SNURRA_DRUM_HAT, all.sound(snurra_fx::hat));
	};
	give();
	QObject::connect(&snurra_drum_sounds::all(), &snurra_drum_sounds::changed, context, give);
#endif
}

void snurra_drum_panel::apply(snurra_follower *follower) {
	static_cast<snurra_drum_follower *>(follower)->set_params(params());
}
