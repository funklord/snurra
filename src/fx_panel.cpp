#include "snurra/fx_panel.h"
#include "snurra/in_window.h"

#include "qtkit/qtkit_picked.h"
#include "qtkit/qtkit_plain.h"

#include <algorithm>
#include <cmath>

#include "snurra/tile.h"

#include <QActionGroup>
#include <QComboBox>
#include "snurra/file_dialog.h"
#include <QFileInfo>
#include <QFrame>
#include <QResizeEvent>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLoggingCategory>
#include <QMenu>
#include <QMouseEvent>
#include <QSettings>
#include <QStandardItemModel>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include "snurra/controls.h"
#include "snurra/deck.h"
#include "snurra/drum_sounds.h"

Q_LOGGING_CATEGORY(fx_panel_log, "snurra.fx.panel", QtInfoMsg)

namespace {
/* What each kind is called on screen, by kind. */
QString label_of(snurra_fx::kind_t kind) {
	switch (kind) {
	case snurra_fx::none: return QObject::tr("None");
	case snurra_fx::echo: return QObject::tr("Echo");
	case snurra_fx::ping_pong: return QObject::tr("Ping-pong");
	case snurra_fx::reverb: return QObject::tr("Reverb");
	case snurra_fx::flanger: return QObject::tr("Flanger");
	case snurra_fx::phaser: return QObject::tr("Phaser");
	case snurra_fx::filter: return QObject::tr("Filter sweep");
	case snurra_fx::gate: return QObject::tr("Gate");
	case snurra_fx::roll: return QObject::tr("Roll");
	case snurra_fx::crush: return QObject::tr("Crush");
	case snurra_fx::ring: return QObject::tr("Ring");
	case snurra_fx::drive: return QObject::tr("Drive");
	case snurra_fx::brake: return QObject::tr("Brake");
	case snurra_fx::backspin: return QObject::tr("Backspin");
	case snurra_fx::noise: return QObject::tr("Noise");
	case snurra_fx::siren: return QObject::tr("Siren");
	case snurra_fx::spiral: return QObject::tr("Spiral");
	case snurra_fx::reverse: return QObject::tr("Reverse");
	case snurra_fx::freeze: return QObject::tr("Freeze");
	case snurra_fx::delay: return QObject::tr("Delay");
	case snurra_fx::pitch: return QObject::tr("Pitch");
	case snurra_fx::build: return QObject::tr("Build-up");
	case snurra_fx::tremolo: return QObject::tr("Tremolo");
	case snurra_fx::autopan: return QObject::tr("Auto-pan");
	case snurra_fx::wah: return QObject::tr("Wah");
	case snurra_fx::vowel: return QObject::tr("Vowel");
	case snurra_fx::chorus: return QObject::tr("Chorus");
	case snurra_fx::helix: return QObject::tr("Helix");
	case snurra_fx::mobius: return QObject::tr("Mobius");
	case snurra_fx::slicer: return QObject::tr("Slicer");
	case snurra_fx::shimmer: return QObject::tr("Shimmer");
	case snurra_fx::noise_gate: return QObject::tr("Noise gate");
	case snurra_fx::low_pass: return QObject::tr("Low pass");
	case snurra_fx::high_pass: return QObject::tr("High pass");
	case snurra_fx::band_pass: return QObject::tr("Band pass");
	case snurra_fx::bpf_echo: return QObject::tr("BPF echo");
	case snurra_fx::echo_up: return QObject::tr("Echo up");
	case snurra_fx::noise_up: return QObject::tr("Noise up");
	case snurra_fx::spiral_up: return QObject::tr("Spiral up");
	case snurra_fx::reverb_up: return QObject::tr("Reverb up");
	case snurra_fx::hpf_echo: return QObject::tr("HPF echo");
	case snurra_fx::lpf_echo: return QObject::tr("LPF echo");
	case snurra_fx::crush_echo: return QObject::tr("Crush echo");
	case snurra_fx::spiral_down: return QObject::tr("Spiral down");
	case snurra_fx::reverb_down: return QObject::tr("Reverb down");
	}
	return QString();
}

const QString PADS_KEY = QStringLiteral("decks/effect_pads");
/* A chain's links where none was chosen: an echo into a room into a low
 * pass, the chain DJs build first. */
const snurra_fx::kind_t USUAL_LINKS[snurra_fx::LINKS] = { snurra_fx::reverb, snurra_fx::low_pass };

/* A DJM's, and its three quarters and thirds. */
const QList<QPair<QString, float>> BEATS{ { QStringLiteral("1/16"), 0.0625f }, { QStringLiteral("1/8"), 0.125f },
	                                  { QStringLiteral("1/4"), 0.25f },    { QStringLiteral("1/3"), 1 / 3.0f },
	                                  { QStringLiteral("1/2"), 0.5f },     { QStringLiteral("3/4"), 0.75f },
	                                  { QStringLiteral("1"), 1.0f },       { QStringLiteral("2"), 2.0f },
	                                  { QStringLiteral("4"), 4.0f },       { QStringLiteral("8"), 8.0f } };
/* The roll pads'. */
const QList<QPair<QString, float>> ROLLS{ { QStringLiteral("1/16"), 0.0625f }, { QStringLiteral("1/8"), 0.125f }, { QStringLiteral("1/4"), 0.25f },
	                                  { QStringLiteral("1/2"), 0.5f },     { QStringLiteral("1"), 1.0f } };

/* The effects as they are chosen from, by what they are for: thirty-odd
 * in a row were a list to read through. */
struct group_t {
	const char *name;
	QList<snurra_fx::kind_t> kinds;
};
const QList<group_t> &groups() {
	static const QList<group_t> all{
		{ QT_TRANSLATE_NOOP("QObject", "echoes"), { snurra_fx::echo, snurra_fx::delay, snurra_fx::ping_pong, snurra_fx::spiral, snurra_fx::helix } },
		{ QT_TRANSLATE_NOOP("QObject", "rooms"), { snurra_fx::reverb, snurra_fx::shimmer, snurra_fx::freeze } },
		{ QT_TRANSLATE_NOOP("QObject", "sweeps"), { snurra_fx::filter, snurra_fx::flanger, snurra_fx::phaser, snurra_fx::chorus, snurra_fx::wah, snurra_fx::vowel } },
		{ QT_TRANSLATE_NOOP("QObject", "filters"), { snurra_fx::low_pass, snurra_fx::high_pass, snurra_fx::band_pass } },
		{ QT_TRANSLATE_NOOP("QObject", "rhythm"), { snurra_fx::gate, snurra_fx::tremolo, snurra_fx::autopan, snurra_fx::slicer } },
		{ QT_TRANSLATE_NOOP("QObject", "colour"), { snurra_fx::crush, snurra_fx::drive, snurra_fx::ring, snurra_fx::pitch, snurra_fx::noise_gate } },
		{ QT_TRANSLATE_NOOP("QObject", "over the track"), { snurra_fx::noise, snurra_fx::siren, snurra_fx::mobius, snurra_fx::build } },
		{ QT_TRANSLATE_NOOP("QObject", "scenes, up"),
		  { snurra_fx::bpf_echo, snurra_fx::echo_up, snurra_fx::noise_up, snurra_fx::spiral_up, snurra_fx::reverb_up } },
		{ QT_TRANSLATE_NOOP("QObject", "scenes, down"),
		  { snurra_fx::hpf_echo, snurra_fx::lpf_echo, snurra_fx::crush_echo, snurra_fx::spiral_down, snurra_fx::reverb_down } },
	};
	return all;
}
}

snurra_fx_panel::snurra_fx_panel(QWidget *parent, const QString &title) : QWidget(parent) {
	setObjectName(QStringLiteral("snurra-fx"));
	setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
	/* Never what holds its deck wide: at a phone's width its controls
	 * narrow, their words cut, rather than keep the mixer from hiding
	 * (2026-12-08: nine pads' words had held each deck 540 px wide). */
	setMinimumWidth(1);
	m_rows = new QVBoxLayout(this);
	m_rows->setContentsMargins(0, 0, 0, 0);
	m_rows->setSpacing(2);
	const int line = fontMetrics().height();

	/* The unit: which, on, how much, its knob, its beats. */
	m_kind = new snurra_choice(this);
	m_kind->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	m_kind->setMinimumContentsLength(4);
	m_kind->setAccessibleName(tr("Effect"));
	m_kind->setToolTip(tr("The effect, after the deck's fader as a DJ mixer's beat effects"));
	auto fill = [](snurra_choice *list) {
		for (const group_t &group : groups()) {
			/* The group's word, over its effects: read, not chosen. */
			list->addItem(QObject::tr(group.name));
			QStandardItem *word = static_cast<QStandardItemModel *>(list->model())->item(list->count() - 1);
			word->setFlags(Qt::NoItemFlags);
			/* Roll, reverse, brake and backspin are the pads' below. */
			for (const snurra_fx::kind_t kind : group.kinds) list->addItem(QStringLiteral("  ") + label_of(kind), int(kind));
		}
	};
	fill(m_kind);
	m_kind->setCurrentIndex(1);
	m_on = new QToolButton(this);
	m_on_word = title.isEmpty() ? tr("FX") : title;
	m_on->setText(m_on_word);
	m_on->setAccessibleName(tr("Effect on"));
	m_on->setToolTip(tr("The effect on or off; an echo or a reverb rings on when it is turned off"));
	m_on->setCheckable(true);
	snurra_show_on(m_on);
	/* rekordbox's Release FX, at every turning off: the effect played
	 * out on the beat, the deck going on beneath. */
	m_end = new snurra_choice(this);
	m_end->setObjectName(QStringLiteral("snurra-fx-end"));
	m_end->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	m_end->setMinimumContentsLength(3);
	m_end->setAccessibleName(tr("Effect release"));
	m_end->setToolTip(tr("How the effect ends when it is turned off: ringing on as it does, or played out over its beats (a beat at least) and ending on the beat -- slowed to a stop, spun back, or its last beat echoed -- while the track plays on"));
	m_end->addItem(tr("rings"), int(snurra_fx::release_none));
	m_end->addItem(tr("brake"), int(snurra_fx::release_brake));
	m_end->addItem(tr("spin"), int(snurra_fx::release_backspin));
	m_end->addItem(tr("echo out"), int(snurra_fx::release_echo));
	m_amount = new snurra_knob(this);
	m_amount->setAccessibleName(tr("Effect amount"));
	m_amount->setToolTip(tr("How much of the effect: dry to wet, or its level; how far into a scene, turned over some bars as it builds"));
	m_amount->setRange(0, 100);
	m_amount->setValue(50);
	m_amount->set_home(50);
	m_param = new snurra_knob(this);
	m_param->setAccessibleName(tr("Effect knob"));
	m_param->setToolTip(tr("The effect's own knob: how long an echo rings, a room's size, a gate's opening, ..."));
	m_param->setRange(0, 100);
	m_param->setValue(50);
	m_param->set_home(50);
	m_extra = new snurra_knob(this);
	m_extra->setAccessibleName(tr("Effect last knob"));
	m_extra->setToolTip(tr("Its last knob: how loud a scene's noise is, how much of a room there is, how sharp a filter's peak"));
	m_extra->setRange(0, 100);
	m_extra->setValue(50);
	m_extra->set_home(50);
	for (snurra_knob *knob : { m_amount, m_param, m_extra }) {
		knob->setFixedSize(line * 2, line * 2);
		snurra_say_percent(knob);
	}
	m_beats = new snurra_choice(this);
	m_beats->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	m_beats->setMinimumContentsLength(3);
	m_beats->setAccessibleName(tr("Effect beats"));
	m_beats->setToolTip(tr("Its time in beats: an echo's, a sweep's, a gate's step"));
	for (const auto &beats : BEATS) m_beats->addItem(beats.first, beats.second);
	m_beats->setCurrentIndex(m_beats->findText(QStringLiteral("1")));   /* a beat */
	m_open = new QToolButton(this);
	m_open->setText(tr("pads"));
	m_open->setAccessibleName(tr("Effect pads"));
	m_open->setToolTip(tr("The pads shown or folded away: rolls, reverse, gate, brake, backspin, echo out and drums"));
	m_open->setCheckable(true);
	/* Back as made, as a follower's reset: offered where something is
	 * turned, its knobs' words lit (snurra_knob::set_shows_value). */
	m_reset = new QToolButton(this);
	m_reset->setObjectName(QStringLiteral("snurra-fx-reset"));
	m_reset->setText(tr("reset"));
	m_reset->setAccessibleName(tr("Reset the effect's knobs"));
	m_reset->setToolTip(tr("The effect's knobs, its beats and the parts it works on back as they were made; the words lit are those turned"));
	connect(m_reset, &QToolButton::clicked, this, [this] { reset(); });
	/* The chain: two more effects after this one, as Traktor's group, a
	 * room and a filter where none were chosen -- an echo into a reverb
	 * into a low pass, the chain DJs build first. */
	m_chain = new QToolButton(this);
	m_chain->setObjectName(QStringLiteral("snurra-fx-chain"));
	m_chain->setText(tr("chain"));
	m_chain->setAccessibleName(tr("Effect chain"));
	m_chain->setToolTip(tr("Two more effects after this one, in a row, each on and turned of its own; the effect's switch and mix are over all three"));
	m_chain->setCheckable(true);
	snurra_show_on(m_chain);
	for (int i = 0; i < snurra_fx::LINKS; ++i) {
		QToolButton *on = new QToolButton(this);
		on->setObjectName(QStringLiteral("snurra-fx-link-on-%1").arg(i + 2));
		on->setText(tr("FX %1").arg(i + 2));
		on->setAccessibleName(tr("Chained effect %1 on").arg(i + 2));
		on->setToolTip(tr("The chain's effect %1 on or off: heard while the effect's switch is on, after the one before it").arg(i + 2));
		on->setCheckable(true);
		snurra_show_on(on);
		m_link_on[i] = on;
		snurra_choice *kind = new snurra_choice(this);
		kind->setObjectName(QStringLiteral("snurra-fx-link-kind-%1").arg(i + 2));
		kind->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
		kind->setMinimumContentsLength(4);
		kind->setAccessibleName(tr("Chained effect %1").arg(i + 2));
		kind->setToolTip(tr("The chain's effect %1, fed what the one before it made").arg(i + 2));
		fill(kind);
		kind->setCurrentIndex(kind->findData(int(USUAL_LINKS[i])));
		m_link_kind[i] = kind;
		snurra_knob *amount = new snurra_knob(this);
		amount->setObjectName(QStringLiteral("snurra-fx-link-amount-%1").arg(i + 2));
		amount->setAccessibleName(tr("Chained effect %1 amount").arg(i + 2));
		amount->setToolTip(tr("How much of the chain's effect %1, under the effect's mix").arg(i + 2));
		amount->setRange(0, 100);
		amount->setValue(50);
		amount->set_home(50);
		amount->setFixedSize(line * 2, line * 2);
		snurra_say_percent(amount);
		m_link_amount[i] = amount;
		kind->set_opens_at(m_on);
	}
	connect(m_on, &QWidget::customContextMenuRequested, this, &snurra_fx_panel::switch_menu);
	m_unit_row = { m_on, m_kind, m_end, m_amount, m_param, m_extra, m_beats, m_open, m_chain, m_reset };
	for (int i = 0; i < snurra_fx::LINKS; ++i) m_unit_row << m_link_on[i] << m_link_kind[i] << m_link_amount[i];
	m_pads = new QWidget(this);
	m_pads->setMinimumWidth(1);
	show_pads(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(PADS_KEY, false).toBool());
	connect(m_open, &QToolButton::clicked, this, [this](bool shown) {
		QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
		if (shown) kept.setValue(PADS_KEY, true);
		else kept.remove(PADS_KEY);
		for (snurra_fx_panel *one : window()->findChildren<snurra_fx_panel *>()) one->show_pads(shown);
	});

	/* The pads: rolls and a gate while held, then the release effects. */
	auto pad = [this](const QString &text, const QString &name, const QString &tip) {
		QToolButton *one = new QToolButton(m_pads);
		one->setText(text);
		one->setAccessibleName(name);
		one->setToolTip(tip);
		/* Its words' width where there is room, narrower where not. */
		one->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
		one->setMinimumWidth(1);
		m_roll_row << one;
		return one;
	};
	QLabel *rolls = new QLabel(tr("roll"), m_pads);
	rolls->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
	m_roll_row << rolls;
	for (const auto &one : ROLLS) {
		const QString fraction = one.first;
		const float beats = one.second;
		QToolButton *roll = pad(fraction, tr("Roll %1").arg(fraction),
		                        tr("Held, the last %1 of a beat again and again, the track playing on underneath; slid along the pads, shorter or longer").arg(fraction));
		m_rolls << roll;
		roll->installEventFilter(this);
		connect(roll, &QToolButton::pressed, this, [this, beats] { hold(snurra_fx::roll, beats, true); });
		connect(roll, &QToolButton::released, this, [this, beats] { hold(snurra_fx::roll, beats, false); });
	}
	QToolButton *reverse = pad(tr("rev"), tr("Reverse"), tr("Held, the sound played backwards from where it was pressed; the track plays on underneath"));
	connect(reverse, &QToolButton::pressed, this, [this] { hold(snurra_fx::reverse, 1, true); });
	connect(reverse, &QToolButton::released, this, [this] { hold(snurra_fx::reverse, 1, false); });
	QToolButton *gate = pad(tr("gate"), tr("Gate"), tr("Held, the sound cut on and off each eighth of a beat"));
	connect(gate, &QToolButton::pressed, this, [this] { hold(snurra_fx::gate, 0.125f, true); });
	connect(gate, &QToolButton::released, this, [this] { hold(snurra_fx::gate, 0.125f, false); });
	QToolButton *brake = pad(tr("brake"), tr("Brake"), tr("The record slowed to a stop over two beats, and the deck stopped"));
	connect(brake, &QToolButton::clicked, this, [this] { release(snurra_fx::brake); });
	QToolButton *spin = pad(tr("spin"), tr("Backspin"), tr("The record spun back over a beat, and the deck stopped"));
	connect(spin, &QToolButton::clicked, this, [this] { release(snurra_fx::backspin); });
	QToolButton *echo_out = pad(tr("echo"), tr("Echo out"), tr("The last beat echoed as the deck stops, ringing on after it"));
	connect(echo_out, &QToolButton::clicked, this, [this] { release(snurra_fx::echo); });

	/* Which parts of the sound the effects work on, the chosen one and
	 * the pads': an RMX-1000's isolate section, a DJM's "FX frequency". */
	QLabel *band_word = new QLabel(tr("on"), m_pads);
	band_word->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
	m_band_row << band_word;
	const QString parts[3][2] = { { tr("low"), tr("Effects on the lows") }, { tr("mid"), tr("Effects on the mids") }, { tr("high"), tr("Effects on the highs") } };
	for (int part = 0; part < 3; ++part) {
		snurra_knob *one = new snurra_knob(m_pads);
		one->setAccessibleName(parts[part][1]);
		one->setToolTip(tr("%1: how much of that part of the sound is worked on; none, it goes by as it is").arg(parts[part][1]));
		one->setRange(0, 100);
		one->setValue(100);
		one->set_home(100);
		one->set_caption(parts[part][0]);
		snurra_say_percent(one);
		connect(one, &QDial::valueChanged, this, &snurra_fx_panel::apply);
		m_bands[part] = one;
		m_band_row << one;
	}

	/* An RMX-1000's X-pad: each a hit as it is pressed, and again at the
	 * step chosen while it is held; with the loop on, they go round. */
	m_drums = new QFrame(m_pads);
	static_cast<QFrame *>(m_drums)->setFrameShape(QFrame::StyledPanel);
	m_drums->setMinimumWidth(1);
	QLabel *drum_word = new QLabel(tr("drum"), m_drums);
	drum_word->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
	m_drum_row << drum_word;
	const QList<QPair<snurra_fx::hit_t, QString>> hits{ { snurra_fx::kick, tr("Kick") },
		                                            { snurra_fx::snare, tr("Snare") },
		                                            { snurra_fx::clap, tr("Clap") },
		                                            { snurra_fx::hat, tr("Hat") } };
	for (const auto &one : hits) {
		QToolButton *drum = new QToolButton(m_drums);
		drum->setText(one.second.toLower());
		drum->setAccessibleName(one.second);
		drum->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
		drum->setMinimumWidth(1);
		const snurra_fx::hit_t sound = one.first;
		connect(drum, &QToolButton::pressed, this, [this, sound] {
			if (!m_unit) return;
			snurra_fx &unit = m_unit(1);
			if (m_drum_mute->isChecked()) {
				unit.mute(sound, !unit.muted(sound));
				show_mutes();
				return;
			}
			apply_drums();
			if (m_drum_rate->currentData().toFloat() > 0) unit.hold_hit(sound, true);
			else unit.hit(sound);
		});
		connect(drum, &QToolButton::released, this, [this, sound] {
			if (m_unit && m_made && m_made()) m_unit(1).hold_hit(sound, false);
		});
		drum->installEventFilter(this);
		m_drum_pads[sound] = drum;
		m_drum_row << drum;
	}
	m_drum_rate = new snurra_choice(m_drums);
	m_drum_rate->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	m_drum_rate->setMinimumContentsLength(4);
	m_drum_rate->setAccessibleName(tr("Drum repeat"));
	m_drum_rate->setToolTip(tr("How often a held drum pad strikes: once, or each so much of a beat"));
	m_drum_rate->addItem(tr("once"), 0.0f);
	for (auto one = ROLLS.crbegin(); one != ROLLS.crend(); ++one) m_drum_rate->addItem(one->first, one->second);
	m_drum_loop = new QToolButton(m_drums);
	m_drum_loop->setText(tr("loop"));
	m_drum_loop->setAccessibleName(tr("Drum loop"));
	m_drum_loop->setToolTip(tr("On, what is struck goes round every four beats, each pass over the last; off, it stops and is gone"));
	m_drum_loop->setCheckable(true);
	snurra_show_on(m_drum_loop);
	connect(m_drum_loop, &QToolButton::toggled, this, [this](bool on) {
		if (!m_unit || (!on && !(m_made && m_made()))) return;
		apply_drums();
		m_unit(1).set_loop(on);
		if (!on) m_drum_mute->setChecked(false);
		show_mutes();
	});
	m_drum_mute = new QToolButton(m_drums);
	m_drum_mute->setText(tr("mute"));
	m_drum_mute->setAccessibleName(tr("Drum mute"));
	m_drum_mute->setToolTip(tr("While on, a drum pad silences its sound in the loop, or brings it back, and strikes nothing"));
	m_drum_mute->setCheckable(true);
	for (QToolButton *one : { m_drum_loop, m_drum_mute }) {
		one->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
		one->setMinimumWidth(1);
	}
	auto dial = [this](const QString &name, const QString &tip, int low, int high, int home) {
		snurra_knob *one = new snurra_knob(m_drums);
		one->setAccessibleName(name);
		one->setToolTip(tip);
		one->setRange(low, high);
		one->setValue(home);
		one->set_home(home);
		connect(one, &QDial::valueChanged, this, [this] {
			if (m_unit && m_made && m_made()) apply_drums();
		});
		return one;
	};
	m_drum_level = dial(tr("Drum level"), tr("How loud the drums are"), 0, 100, 70);
	m_drum_pitch = dial(tr("Drum pitch"), tr("The drums' pitch, an octave either way"), -12, 12, 0);
	snurra_say_percent(m_drum_level);
	snurra_say_value(m_drum_pitch, [](int semitones) { return tr("%n semitone(s)", nullptr, semitones); });
	/* One's own sounds, as the X-pad plays those on its card: a line a
	 * pad, and one to take each back. */
	m_drum_sounds = new QToolButton(m_drums);
	m_drum_sounds->setText(tr("sounds"));
	m_drum_sounds->setAccessibleName(tr("Drum sounds"));
	m_drum_sounds->setToolTip(tr("A sound file of your own for a drum pad, on every deck"));
	m_drum_sounds->setPopupMode(QToolButton::InstantPopup);
	m_drum_sounds->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
	m_drum_sounds->setMinimumWidth(1);
	QMenu *sounds = new QMenu(m_drum_sounds);
	snurra_attach_menu(m_drum_sounds, sounds);
	connect(sounds, &QMenu::aboutToShow, this, [this, sounds] {
		snurra_drum_sounds &all = snurra_drum_sounds::all();
		sounds->clear();
		sounds->setStyleSheet(m_touch ? QStringLiteral("QMenu::item { padding: 10px 24px; }") : QString());
		for (int i = 0; i < snurra_fx::HITS; ++i) {
			const snurra_fx::hit_t sound = snurra_fx::hit_t(i);
			const QString pad = m_drum_pads[i]->accessibleName();
			/* A file's name as written: its "&" no key of the menu's. */
			const QString now = all.path(sound).isEmpty() ? tr("snurra's own") : qtkit_plain_caption(fontMetrics().elidedText(qtkit_picked_name(all.path(sound)), Qt::ElideMiddle, 200));
			connect(sounds->addAction(all.failed(sound) ? tr("%1: %2 (no sound in it)...").arg(pad, now) : tr("%1: %2...").arg(pad, now)),
			        &QAction::triggered, this, [this, sound, pad] {
				        const QString file = snurra_open_file_name(this, tr("A sound for %1").arg(pad.toLower()),
				                                                   QFileInfo(snurra_drum_sounds::all().path(sound)).path());
				        if (!file.isEmpty()) snurra_drum_sounds::all().choose(sound, file);
			        });
		}
		/* Or sampled from the deck, a bar or a beat ending where the
		 * last beat fell. */
		if (sample) {
			sounds->addSeparator();
			for (int i = 0; i < snurra_fx::HITS; ++i) {
				const snurra_fx::hit_t sound = snurra_fx::hit_t(i);
				const QString pad = m_drum_pads[i]->accessibleName();
				connect(sounds->addAction(tr("%1: the last bar played").arg(pad)), &QAction::triggered, this, [this, sound] { sample(sound, 4); });
				connect(sounds->addAction(tr("%1: the last beat played").arg(pad)), &QAction::triggered, this, [this, sound] { sample(sound, 1); });
			}
		}
		sounds->addSeparator();
		for (int i = 0; i < snurra_fx::HITS; ++i) {
			const snurra_fx::hit_t sound = snurra_fx::hit_t(i);
			if (all.path(sound).isEmpty()) continue;
			connect(sounds->addAction(tr("%1: snurra's own again").arg(m_drum_pads[i]->accessibleName())), &QAction::triggered, this,
			        [sound] { snurra_drum_sounds::all().choose(sound, QString()); });
		}
	});
	connect(&snurra_drum_sounds::all(), &snurra_drum_sounds::changed, this, [this] {
		if (m_unit && m_made && m_made()) apply_sounds();
		show_sounds();
	});
	show_sounds();
	m_drum_row << m_drum_rate << m_drum_loop << m_drum_mute << m_drum_level << m_drum_pitch << m_drum_sounds;
	arrange();

	m_release_end = new QTimer(this);
	m_release_end->setSingleShot(true);

	connect(m_kind, &QComboBox::currentIndexChanged, this, &snurra_fx_panel::apply);
	connect(m_on, &QToolButton::toggled, this, [this](bool on) {
		if (!on) release_effect();
		apply();
	});
	connect(m_amount, &QDial::valueChanged, this, &snurra_fx_panel::apply);
	connect(m_param, &QDial::valueChanged, this, &snurra_fx_panel::apply);
	connect(m_chain, &QToolButton::toggled, this, &snurra_fx_panel::show_chain);
	for (int i = 0; i < snurra_fx::LINKS; ++i) {
		connect(m_link_on[i], &QToolButton::toggled, this, &snurra_fx_panel::apply);
		connect(m_link_kind[i], &QComboBox::currentIndexChanged, this, &snurra_fx_panel::apply);
		connect(m_link_amount[i], &QDial::valueChanged, this, &snurra_fx_panel::apply);
		connect(m_link_amount[i], &QDial::valueChanged, this, &snurra_fx_panel::marks_again);
	}
	connect(m_extra, &QDial::valueChanged, this, &snurra_fx_panel::apply);
	auto show_extra = [this] {
		const snurra_fx::kind_t kind = snurra_fx::kind_t(m_kind->currentData().toInt());
		m_extra->set_caption(kind == snurra_fx::noise_up ? tr("noise") : snurra_fx::filters(kind) ? tr("peak") : tr("room"));
		m_extra->setVisible(snurra_fx::has_extra(kind));
	};
	connect(m_kind, &QComboBox::currentIndexChanged, this, show_extra);
	show_extra();
	connect(m_beats, &QComboBox::currentIndexChanged, this, &snurra_fx_panel::apply);
	for (snurra_knob *one : { m_amount, m_param, m_extra, m_bands[0], m_bands[1], m_bands[2] }) connect(one, &QDial::valueChanged, this, &snurra_fx_panel::marks_again);
	connect(m_beats, &QComboBox::currentIndexChanged, this, &snurra_fx_panel::marks_again);
	marks_again();
	/* What a hand sets, kept where the panel is given a place (keep_as). */
	for (QComboBox *one : { static_cast<QComboBox *>(m_kind), static_cast<QComboBox *>(m_end), static_cast<QComboBox *>(m_beats),
	                        static_cast<QComboBox *>(m_link_kind[0]), static_cast<QComboBox *>(m_link_kind[1]) })
		connect(one, &QComboBox::currentIndexChanged, this, &snurra_fx_panel::keep);
	for (snurra_knob *one : { m_amount, m_param, m_extra, m_bands[0], m_bands[1], m_bands[2], m_link_amount[0], m_link_amount[1] })
		connect(one, &QDial::valueChanged, this, &snurra_fx_panel::keep);
	for (QToolButton *one : { m_chain, m_link_on[0], m_link_on[1] }) connect(one, &QToolButton::toggled, this, &snurra_fx_panel::keep);
}

namespace {
/* The release's words in the settings, by snurra_fx::release_t. */
const char *const RELEASE_WORDS[] = { "rings", "brake", "backspin", "echo" };
const QString BAND_KEYS[3] = { QStringLiteral("low"), QStringLiteral("mid"), QStringLiteral("high") };
/* The usual of each: the kind first in the list, a beat, the middle. */
constexpr int USUAL_KNOB = 50, USUAL_BAND = 100;
}

void snurra_fx_panel::keep_as(const QString &group) {
	m_kept_group = group;
	if (group.isEmpty()) return;
	QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
	kept.beginGroup(group);
	const QStringList keys = kept.allKeys();
	if (keys.isEmpty()) return;
	m_reading_kept = true;
	auto kind_into = [&kept](const QString &key, snurra_choice *list) {
		if (!kept.contains(key)) return;
		const QString word = kept.value(key).toString();
		const snurra_fx::kind_t kind = snurra_fx::kind_named(word.toUtf8().constData());
		const int at = kind == snurra_fx::none ? -1 : list->findData(int(kind));
		if (at >= 0) list->setCurrentIndex(at);
		else qCInfo(fx_panel_log, "the kept effect \"%s\" under %s is none snurra has: the usual kept", qPrintable(word), qPrintable(key));
	};
	auto knob_into = [&kept](const QString &key, snurra_knob *knob) {
		if (kept.contains(key)) knob->setValue(kept.value(key).toInt());
	};
	kind_into(QStringLiteral("kind"), m_kind);
	knob_into(QStringLiteral("amount"), m_amount);
	knob_into(QStringLiteral("param"), m_param);
	knob_into(QStringLiteral("extra"), m_extra);
	for (int part = 0; part < 3; ++part) knob_into(BAND_KEYS[part], m_bands[part]);
	if (kept.contains(QStringLiteral("beats"))) {
		const int at = m_beats->findData(kept.value(QStringLiteral("beats")).toFloat());
		if (at >= 0) m_beats->setCurrentIndex(at);
	}
	if (kept.contains(QStringLiteral("release"))) {
		const QString word = kept.value(QStringLiteral("release")).toString();
		for (int how = 0; how < int(std::size(RELEASE_WORDS)); ++how)
			if (word == QLatin1String(RELEASE_WORDS[how])) m_end->setCurrentIndex(m_end->findData(how));
	}
	for (int i = 0; i < snurra_fx::LINKS; ++i) {
		const QString link = QStringLiteral("link%1/").arg(i + 2);
		kind_into(link + QStringLiteral("kind"), m_link_kind[i]);
		knob_into(link + QStringLiteral("amount"), m_link_amount[i]);
		if (kept.value(link + QStringLiteral("on"), false).toBool()) m_link_on[i]->setChecked(true);
	}
	if (kept.value(QStringLiteral("chain"), false).toBool()) show_chain(true);
	m_reading_kept = false;
	qCDebug(fx_panel_log, "the effect's settings read from %s: %lld set by a hand", qPrintable(group), (long long)keys.size());
}

/* What stands away from the usual written, what stands at it forgotten. */
void snurra_fx_panel::keep() {
	if (m_kept_group.isEmpty() || m_reading_kept) return;
	QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
	kept.beginGroup(m_kept_group);
	auto pin = [&kept](const QString &key, bool set, const QVariant &value) {
		if (set) kept.setValue(key, value);
		else kept.remove(key);
	};
	auto kind_of = [](snurra_choice *list) { return snurra_fx::kind_t(list->currentData().toInt()); };
	pin(QStringLiteral("kind"), m_kind->currentIndex() != 1, QString::fromUtf8(snurra_fx::word(kind_of(m_kind))));
	pin(QStringLiteral("amount"), m_amount->value() != USUAL_KNOB, m_amount->value());
	pin(QStringLiteral("param"), m_param->value() != USUAL_KNOB, m_param->value());
	pin(QStringLiteral("extra"), m_extra->value() != USUAL_KNOB, m_extra->value());
	for (int part = 0; part < 3; ++part) pin(BAND_KEYS[part], m_bands[part]->value() != USUAL_BAND, m_bands[part]->value());
	const float beats = m_beats->currentData().toFloat();
	pin(QStringLiteral("beats"), beats != 1.0f, beats);
	const int how = m_end->currentData().toInt();
	pin(QStringLiteral("release"), how != snurra_fx::release_none && how >= 0 && how < int(std::size(RELEASE_WORDS)),
	    QLatin1String(how >= 0 && how < int(std::size(RELEASE_WORDS)) ? RELEASE_WORDS[how] : RELEASE_WORDS[0]));
	pin(QStringLiteral("chain"), chain_shown(), true);
	for (int i = 0; i < snurra_fx::LINKS; ++i) {
		const QString link = QStringLiteral("link%1/").arg(i + 2);
		pin(link + QStringLiteral("kind"), kind_of(m_link_kind[i]) != USUAL_LINKS[i], QString::fromUtf8(snurra_fx::word(kind_of(m_link_kind[i]))));
		pin(link + QStringLiteral("amount"), m_link_amount[i]->value() != USUAL_KNOB, m_link_amount[i]->value());
		pin(link + QStringLiteral("on"), m_link_on[i]->isChecked(), true);
	}
}

void snurra_fx_panel::marks_again() {
	bool any = m_beats->currentData().toFloat() != 1.0f;
	for (snurra_knob *one : { m_amount, m_param, m_extra, m_bands[0], m_bands[1], m_bands[2], m_link_amount[0], m_link_amount[1] }) any = any || one->value() != one->home();
	m_reset->setEnabled(any);
}

bool snurra_fx_panel::reset() {
	if (!m_reset->isEnabled()) return false;
	qCDebug(fx_panel_log, "the effect's knobs, beats and parts reset");
	for (snurra_knob *one : { m_amount, m_param, m_extra, m_bands[0], m_bands[1], m_bands[2], m_link_amount[0], m_link_amount[1] }) {
		one->setValue(one->home());
		one->rest_value();
	}
	m_beats->setCurrentIndex(m_beats->findText(QStringLiteral("1")));
	return true;
}

void snurra_fx_panel::resizeEvent(QResizeEvent *event) {
	QWidget::resizeEvent(event);
	/* Lines as wide as it now is: placed again once the event is done,
	 * where the boxes break otherwise. */
	if (event->size().width() != event->oldSize().width()) QTimer::singleShot(0, this, [this] { flow(); });
}

/* A box: its frame, and inside, its widgets in the one order it has. */
static QWidget *box_of(QWidget *parent, const QList<QList<QWidget *>> &rows, QWidget *widest = nullptr) {
	QFrame *box = new QFrame(parent);
	box->setFrameShape(QFrame::StyledPanel);
	box->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
	box->setMinimumWidth(1);
	QVBoxLayout *inside = new QVBoxLayout(box);
	inside->setContentsMargins(2, 1, 2, 1);
	inside->setSpacing(1);
	for (const QList<QWidget *> &row : rows) {
		QHBoxLayout *line = new QHBoxLayout;
		line->setSpacing(2);
		for (QWidget *one : row) line->addWidget(one, one == widest ? 1 : 0);
		inside->addLayout(line);
	}
	return box;
}

/*
 * `boxes` on lines of `lines`, in order, as many to a line as fit whole in
 * `width`; one wider than a line has a line of its own -- but one marked
 * "snurra_follows" stays beside the box before it where it would not fit
 * whole even on its own line, cut there with it, as when they were one
 * box. Where they break is returned, and nothing is moved where it breaks
 * as `was` did unless `again`: a line laid out anew loses nothing, but a
 * resize must not relay itself for ever.
 */
QList<int> snurra_fx_panel::place_boxes(QVBoxLayout *lines, const QList<QWidget *> &boxes, int width, const QList<int> &was, bool again) {
	QList<int> breaks;
	const int gap = lines->spacing();
	int used = 0;
	for (int i = 0; i < boxes.size(); ++i) {
		if (boxes[i]->isHidden()) continue;
		const int wide = boxes[i]->sizeHint().width();
		const bool follows = boxes[i]->property("snurra_follows").toBool() && wide > width;
		if (used > 0 && used + gap + wide > width && !follows) {
			breaks << i;
			used = 0;
		}
		used += (used > 0 ? gap : 0) + wide;
	}
	if (breaks == was && !again) return breaks;
	while (QLayoutItem *item = lines->takeAt(0)) {
		if (QLayout *line = item->layout())
			while (QLayoutItem *one = line->takeAt(0)) delete one;
		delete item;
	}
	QHBoxLayout *line = nullptr;
	for (int i = 0; i < boxes.size(); ++i) {
		if (!line || breaks.contains(i)) {
			if (line) line->addStretch(1);
			line = new QHBoxLayout;
			line->setSpacing(gap);
			lines->addLayout(line);
		}
		line->addWidget(boxes[i]);
	}
	if (line) line->addStretch(1);
	return breaks;
}

/* The boxes on lines for the width it has; `again` lays them out anew. */
void snurra_fx_panel::flow(bool again) {
	const int width = std::max(1, this->width() > 1 ? this->width() : sizeHint().width());
	QList<QWidget *> units{ m_effect_box, m_knob_box, m_tool_box };
	const bool chained = chain_shown() && !m_touch;
	for (QWidget *box : m_link_box) {
		box->setVisible(chained);
		if (chained) units << box;
	}
	const QList<int> unit = place_boxes(m_unit_lines, units, width, m_unit_breaks, again);
	QList<QWidget *> pads{ m_roll_box, m_hold_box, m_band_box };
	if (!m_lent) pads << m_drums;
	const QList<int> pad = place_boxes(m_pad_lines, pads, width, m_pad_breaks, again);
	if (unit == m_unit_breaks && pad == m_pad_breaks && !again) return;
	m_unit_breaks = unit;
	m_pad_breaks = pad;
	updateGeometry();
	/* Taller or shorter: what holds it may fit itself again. */
	if (on_pads) on_pads();
}

/* Its boxes made once, and the size of what is in them for a desk or
 * for a finger: their arrangement is the same for both. */
void snurra_fx_panel::arrange() {
	if (!m_effect_box) {
		m_effect_box = box_of(this, { { m_on, m_kind, m_end } }, m_kind);
		m_effect_box->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
		m_knob_box = box_of(this, { { m_amount, m_param, m_extra, m_beats } });
		m_tool_box = box_of(this, { { m_open, m_chain, m_reset } });
		/* Apart only where that gives them their room: on a line too
		 * narrow even for them a phone's sections, measured by the
		 * panel as a desk's before it is a finger's, narrowed and
		 * wrapped, the buttons on a line of their own (2026-12-25). */
		m_tool_box->setProperty("snurra_follows", true);
		for (int i = 0; i < snurra_fx::LINKS; ++i) m_link_box[i] = box_of(this, { { m_link_on[i], m_link_kind[i], m_link_amount[i] } }, m_link_kind[i]);
		/* The rolls with their word, the pads -- reverse and gate held,
		 * brake, backspin and echo out to end -- and the parts the
		 * effects work on: each its own. */
		m_roll_box = box_of(m_pads, { m_roll_row.mid(0, 1 + int(m_rolls.size())) });
		m_hold_box = box_of(m_pads, { m_roll_row.mid(1 + int(m_rolls.size())) });
		m_band_box = box_of(m_pads, { m_band_row });
		/* The drums: their pads with their word, then how they go. */
		QVBoxLayout *inside = new QVBoxLayout(m_drums);
		inside->setContentsMargins(2, 1, 2, 1);
		inside->setSpacing(1);
		QHBoxLayout *hits = new QHBoxLayout;
		hits->setSpacing(2);
		for (int i = 0; i <= snurra_fx::HITS; ++i) hits->addWidget(m_drum_row[i]);
		m_drum_how = new QHBoxLayout;
		m_drum_how->setSpacing(2);
		m_drum_how_too = new QHBoxLayout;
		m_drum_how_too->setSpacing(2);
		for (int i = snurra_fx::HITS + 1; i < m_drum_row.size(); ++i) m_drum_how->addWidget(m_drum_row[i]);
		inside->addLayout(hits);
		inside->addLayout(m_drum_how);
		inside->addLayout(m_drum_how_too);
		m_drums->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
		m_unit_lines = new QVBoxLayout;
		m_unit_lines->setSpacing(4);
		m_rows->addLayout(m_unit_lines);
		m_rows->addWidget(m_pads);
		m_pad_lines = new QVBoxLayout(m_pads);
		m_pad_lines->setContentsMargins(0, 0, 0, 0);
		m_pad_lines->setSpacing(4);
	}
	/* On a deck's section of a phone, half its width, how they go takes two
	 * lines: on one, loop, mute and sounds were a pixel wide each. */
	const bool two = m_touch && m_lent && !m_wide;
	if (two) {
		for (QWidget *one : QList<QWidget *>{ m_drum_rate, m_drum_level, m_drum_pitch }) m_drum_how->addWidget(one);
		for (QWidget *one : QList<QWidget *>{ m_drum_loop, m_drum_mute, m_drum_sounds }) m_drum_how_too->addWidget(one, 1);
	} else {
		for (QWidget *one : QList<QWidget *>{ m_drum_rate, m_drum_loop, m_drum_mute, m_drum_level, m_drum_pitch, m_drum_sounds }) m_drum_how->addWidget(one);
	}
	for (QToolButton *one : { m_drum_loop, m_drum_mute, m_drum_sounds }) one->setMinimumWidth(m_touch ? snurra_tile::TOUCH * 3 / 4 : 1);
	if (m_touch) m_drum_sounds->setMinimumWidth(snurra_tile::TOUCH);   /* with its menu's mark */
	for (QVBoxLayout *one : { m_unit_lines, m_pad_lines }) one->setSpacing(m_touch ? 2 : 4);
	for (QWidget *one : { m_roll_box, m_hold_box }) one->setSizePolicy(m_touch ? QSizePolicy::Preferred : QSizePolicy::Maximum, QSizePolicy::Fixed);
	/* For a finger: taller, and the pads' words a little smaller. */
	const int high = !m_touch ? 0 : m_wide ? snurra_tile::TOUCH * 6 / 7 : snurra_tile::TOUCH;
	for (const QList<QWidget *> &line : { m_unit_row, m_roll_row, m_band_row, m_drum_row })
		for (QWidget *one : line) {
			if (qobject_cast<QToolButton *>(one) || qobject_cast<QComboBox *>(one)) one->setMinimumHeight(high);
			/* A pad held, a knob turned, with the other hand at something
			 * else; a list is opened by one. */
			if (qobject_cast<QToolButton *>(one) || qobject_cast<QDial *>(one)) snurra_take_fingers(one, m_touch);
			if (line != m_unit_row) {
				QFont words = font();
				if (m_touch) snurra_scale_font(words, m_wide ? 0.76 : 0.82);
				one->setFont(words);
			}
		}
	/* The rolls and the pads beside them share their line for a finger: by
	 * their words alone "1" had 13 pixels where "1/16" had 33. */
	for (QWidget *one : m_roll_row)
		if (qobject_cast<QToolButton *>(one)) {
			/* Their words and a pixel either side at the least: alike, "brake"
			 * lost its middle on a cover screen's half. */
			one->setMinimumWidth(m_touch ? std::max(22, one->fontMetrics().horizontalAdvance(static_cast<QToolButton *>(one)->text()) + 5) : 1);
			one->setSizePolicy(m_touch ? QSizePolicy::Expanding : QSizePolicy::Preferred, QSizePolicy::Fixed);
		}
	for (snurra_choice *one : { m_kind, m_end, m_beats, m_drum_rate, m_link_kind[0], m_link_kind[1] }) one->set_touch(m_touch);
	show_mutes();
	const int knob = m_touch ? high : fontMetrics().height() * 2;
	/* Their names on them, for a finger and a mouse alike. */
	m_amount->set_caption(tr("mix"));
	m_param->set_caption(tr("tone"));
	for (snurra_knob *one : m_link_amount) {
		/* "amount" did not fit a knob this small: "mix", as the unit's. */
		one->set_caption(tr("mix"));
		one->setFixedSize(knob, knob);
		one->set_shows_value(true);
	}
	/* "level", the one word for it in every panel; it was "vol". */
	m_drum_level->set_caption(tr("level"));
	m_drum_pitch->set_caption(tr("pitch"));
	for (snurra_knob *one : { m_amount, m_param, m_extra, m_drum_level, m_drum_pitch, m_bands[0], m_bands[1], m_bands[2] }) {
		one->setFixedSize(knob, knob);
		/* Its value on its face while turned, lit while away from home,
		 * as a follower's knobs. */
		one->set_shows_value(true);
	}
	/* The pads are always there for a finger: the section is the drawer.
	 * A finger's reset is a knob tapped twice: a phone's row has no room
	 * for one more button. */
	m_open->setVisible(!m_touch);
	m_reset->setVisible(!m_touch);
	/* Nor for the release's choice: beside the effect it put the master's
	 * section a line over a 360 by 640 phone's height. Nor for the chain:
	 * its two boxes are two lines more of a phone's. Both are on the
	 * switch's menu, held. */
	m_end->setVisible(!m_touch);
	m_chain->setVisible(!m_touch);
	m_on->setContextMenuPolicy(m_touch ? Qt::CustomContextMenu : Qt::DefaultContextMenu);
	snurra_menu_on_hold(m_on, m_on, m_touch);
	/* And so no frame of theirs, empty. */
	m_tool_box->setVisible(!m_touch);
	show_word();
	flow(true);
}

void snurra_fx_panel::show_chain(bool shown) {
	if (m_chain->isChecked() != shown) {
		m_chain->setChecked(shown);   /* back here by its signal */
		return;
	}
	qCDebug(fx_panel_log, "the effect's chain %s", shown ? "shown, its links heard where on" : "folded away, its links off");
	flow(true);
	show_word();
	apply();
}

/* A chain heard and not seen, a finger's, is told by a sign on the switch. */
void snurra_fx_panel::show_word() {
	const bool more = m_touch && chain_shown() && (m_link_on[0]->isChecked() || m_link_on[1]->isChecked());
	m_on->setText(more ? m_on_word + QLatin1Char('+') : m_on_word);
	m_on->setAccessibleDescription(more ? tr("Others are chained after it: held, its menu says which") : QString());
}

void snurra_fx_panel::switch_menu() {
	QMenu *menu = new QMenu(m_on);
	menu->setObjectName(QStringLiteral("snurra-fx-menu"));
	menu->setAttribute(Qt::WA_DeleteOnClose);
	menu->setStyleSheet(QStringLiteral("QMenu::item { padding: 7px 24px; }"));
	menu->addAction(tr("When turned off"))->setEnabled(false);
	QActionGroup *ends = new QActionGroup(menu);
	for (int i = 0; i < m_end->count(); ++i) {
		QAction *one = menu->addAction(m_end->itemText(i));
		one->setCheckable(true);
		one->setChecked(i == m_end->currentIndex());
		ends->addAction(one);
		connect(one, &QAction::triggered, this, [this, i] { m_end->setCurrentIndex(i); });
	}
	menu->addAction(tr("After it"))->setEnabled(false);
	for (int i = 0; i < snurra_fx::LINKS; ++i) {
		const bool on = chain_shown() && m_link_on[i]->isChecked();
		QAction *one = menu->addAction(on ? tr("FX %1: %2").arg(i + 2).arg(m_link_kind[i]->currentText().trimmed()) : tr("FX %1: none").arg(i + 2));
		one->setCheckable(true);
		one->setChecked(on);
		connect(one, &QAction::triggered, this, [this, i] { QTimer::singleShot(0, this, [this, i] { link_menu(i); }); });
	}
	snurra_popup_menu(menu, m_on, m_on->mapToGlobal(QPoint(0, m_on->height())));
}

/* The amounts a finger is offered: a quarter to all of it. A knob set
 * between them on a desk is ticked at none and stays. */
void snurra_fx_panel::link_menu(int link) {
	QMenu *menu = new QMenu(m_on);
	menu->setObjectName(QStringLiteral("snurra-fx-link-menu"));
	menu->setAttribute(Qt::WA_DeleteOnClose);
	menu->setStyleSheet(QStringLiteral("QMenu::item { padding: 7px 24px; }"));
	const bool on = chain_shown() && m_link_on[link]->isChecked();
	auto turn = [this, link](bool wanted) {
		m_link_on[link]->setChecked(wanted);
		show_chain(m_link_on[0]->isChecked() || m_link_on[1]->isChecked());
		show_word();
	};
	/* A link left on under a chain folded away on a desk is not on. */
	auto alone = [this, link] {
		if (!chain_shown()) m_link_on[1 - link]->setChecked(false);
	};
	QAction *heard = menu->addAction(tr("FX %1: %2").arg(link + 2).arg(m_link_kind[link]->currentText().trimmed()));
	heard->setCheckable(true);
	heard->setChecked(on);
	connect(heard, &QAction::triggered, this, [turn, alone](bool wanted) {
		alone();
		turn(wanted);
	});
	connect(menu->addAction(tr("Another effect...")), &QAction::triggered, this, [this, link, turn, alone] {
		alone();
		turn(true);
		m_link_kind[link]->showPopup();
	});
	menu->addAction(tr("How much of it"))->setEnabled(false);
	QActionGroup *amounts = new QActionGroup(menu);
	for (const int amount : { 25, 50, 75, 100 }) {
		QAction *one = menu->addAction(tr("%1 %").arg(amount));
		one->setCheckable(true);
		one->setChecked(m_link_amount[link]->value() == amount);
		amounts->addAction(one);
		connect(one, &QAction::triggered, this, [this, link, amount] { m_link_amount[link]->setValue(amount); });
	}
	snurra_popup_menu(menu, m_on, m_on->mapToGlobal(QPoint(0, m_on->height())));
}

bool snurra_fx_panel::chain_shown() const {
	return m_chain && m_chain->isChecked();
}

/* The chain's links onto the unit's: made at the first one turned on, and
 * from then told everything, so one turned off rings out as the unit's
 * own does. Each heard as much as its knob says under the unit's mix. */
void snurra_fx_panel::apply_links(snurra_fx &fx) {
	const float mix = float(m_amount->value()) / 100.0f;
	for (int i = 0; i < snurra_fx::LINKS; ++i) {
		const bool wanted = chain_shown() && m_link_on[i]->isChecked();
		if (!wanted && !fx.linked(i)) continue;
		snurra_fx &link = fx.link(i);
		link.set_kind(snurra_fx::kind_t(m_link_kind[i]->currentData().toInt()));
		link.set_amount(float(m_link_amount[i]->value()) / 100.0f * mix);
		link.set_beats(m_beats->currentData().toFloat());
		for (int part = 0; part < 3; ++part) link.set_share(part, fx.share(part));
		link.set_on(wanted && m_on->isChecked());
	}
}

void snurra_fx_panel::lend_drums(QBoxLayout *to) {
	if (to == nullptr && !m_lent) return;
	m_lent = to != nullptr;
	if (to) to->addWidget(m_drums);
	else m_drums->setParent(m_pads);
	m_drums->show();
	arrange();
	flow(true);
}

void snurra_fx_panel::apply_sounds() {
	for (int i = 0; i < snurra_fx::HITS; ++i) m_unit(1).set_sample(snurra_fx::hit_t(i), snurra_drum_sounds::all().sound(snurra_fx::hit_t(i)));
}

/* What each pad plays, said over it. */
void snurra_fx_panel::show_sounds() {
	const snurra_drum_sounds &all = snurra_drum_sounds::all();
	for (int i = 0; i < snurra_fx::HITS; ++i) {
		const snurra_fx::hit_t sound = snurra_fx::hit_t(i);
		const bool own = all.sound(sound) == nullptr;
		m_drum_pads[i]->setToolTip(tr("%1, as a drum machine's pad; held, again and again at the step chosen")
		                                   .arg(own ? tr("A %1").arg(m_drum_pads[i]->accessibleName().toLower()) : QFileInfo(all.path(sound)).fileName()));
	}
}

/* What is set of the drums, onto the pads' unit. */
void snurra_fx_panel::apply_drums() {
	apply_sounds();
	snurra_fx &unit = m_unit(1);
	unit.set_hit_level(float(m_drum_level->value()) / 70.0f);
	unit.set_hit_pitch(float(std::pow(2.0, m_drum_pitch->value() / 12.0)));
	const float every = m_drum_rate->currentData().toFloat();
	if (every > 0) unit.set_hold_beats(every);
}

/* A sound muted in the loop, its pad's word struck through. */
void snurra_fx_panel::show_mutes() {
	const bool made = m_unit && m_made && m_made();
	for (int sound = 0; sound < snurra_fx::HITS; ++sound) {
		QFont words = m_drum_pads[sound]->font();
		words.setStrikeOut(made && m_unit(1).muted(snurra_fx::hit_t(sound)));
		m_drum_pads[sound]->setFont(words);
	}
}

void snurra_fx_panel::set_touch(bool touch, bool wide) {
	if (touch == m_touch && wide == m_wide) return;
	m_touch = touch;
	m_wide = wide;
	arrange();
	show_pads(m_open->isChecked());
	/* Reckoned now, hidden or not: shown later, it would ask for the old
	 * sizes' height first. */
	for (QLayout *one : { m_pads->layout(), layout() }) {
		one->invalidate();
		one->activate();
	}
	updateGeometry();
}

void snurra_fx_panel::show_pads(bool shown) {
	m_open->setChecked(shown);
	const bool was = !m_pads->isHidden();
	m_pads->setVisible(shown || m_touch);
	if (was != !m_pads->isHidden() && on_pads) on_pads();
}

bool snurra_fx_panel::pads_shown() const {
	return !m_pads->isHidden();
}

bool snurra_fx_panel::effect_going() const { return m_on->isChecked() || (m_unit && m_made && m_made() && m_unit(1).on()); }

bool snurra_fx_panel::drums_going() const { return m_drum_loop->isChecked(); }

void snurra_fx_panel::bind(snurra_deck *deck) {
	if (deck) bind([deck](int unit) -> snurra_fx & { return deck->fx(unit); }, [deck] { return deck->has_fx(); });
	else bind(nullptr, nullptr);
}

void snurra_fx_panel::bind(std::function<snurra_fx &(int unit)> unit, std::function<bool()> made) {
	m_release_end->stop();
	m_release_end->disconnect();
	/* The drums' loop goes round on, whatever the deck takes next: off
	 * the unit that goes, and onto the one that comes. */
	if (m_unit && m_made && m_made() && m_unit(1).loop()) {
		snurra_fx &old = m_unit(1);
		for (int sound = 0; sound < snurra_fx::HITS; ++sound) {
			m_kept_steps[sound] = old.steps(snurra_fx::hit_t(sound));
			m_kept_mutes[sound] = old.muted(snurra_fx::hit_t(sound));
		}
		old.set_loop(false);
	}
	m_unit = std::move(unit);
	m_made = std::move(made);
	++m_binding;
	apply();
	if (m_unit && m_drum_loop->isChecked()) {
		apply_drums();
		snurra_fx &now = m_unit(1);
		now.set_loop(true);
		for (int sound = 0; sound < snurra_fx::HITS; ++sound) {
			now.set_steps(snurra_fx::hit_t(sound), m_kept_steps[sound]);
			now.mute(snurra_fx::hit_t(sound), m_kept_mutes[sound]);
		}
	}
	show_mutes();
}

/* What is set, onto the deck's first unit -- made only once an effect is
 * first turned on, so a deck never touched pays nothing. */
void snurra_fx_panel::apply() {
	if (!m_unit || (!m_on->isChecked() && !(m_made && m_made()))) return;
	snurra_fx &fx = m_unit(0);
	fx.set_kind(snurra_fx::kind_t(m_kind->currentData().toInt()));
	fx.set_amount(float(m_amount->value()) / 100.0f);
	fx.set_param(float(m_param->value()) / 100.0f);
	fx.set_beats(m_beats->currentData().toFloat());
	fx.set_extra(float(m_extra->value()) / 100.0f);
	for (int part = 0; part < 3; ++part) {
		const float share = float(m_bands[part]->value()) / 100.0f;
		fx.set_share(part, share);
		m_unit(1).set_share(part, share);
	}
	fx.set_on(m_on->isChecked());
	apply_links(fx);
}

/*
 * The effect turned off, ended as chosen: a release asked of the unit
 * before its switch goes off, over the effect's beats, a beat at least.
 */
void snurra_fx_panel::release_effect() {
	const auto how = snurra_fx::release_t(m_end->currentData().toInt());
	if (how == snurra_fx::release_none || !m_unit || !(m_made && m_made())) return;
	snurra_fx &fx = m_unit(0);
	if (!fx.on()) return;
	const float beats = std::clamp(m_beats->currentData().toFloat(), 1.0f, 4.0f);
	qCDebug(fx_panel_log, "the effect %s turned off, released by %s over %g beats", snurra_fx::word(fx.kind()), qPrintable(m_end->currentText()), double(beats));
	fx.release(how, beats);
}

/*
 * An RMX-1000's X-pad is a strip: a finger on it repeats, and slides along
 * it to a shorter or a longer step. Here the pads are the strip. A roll
 * held is slid over the others, which light as it comes to them; a drum
 * held is slid to either side, right for shorter, from the step chosen,
 * which is the one again once it is let go.
 */
bool snurra_fx_panel::eventFilter(QObject *watched, QEvent *event) {
	QToolButton *pad = qobject_cast<QToolButton *>(watched);
	const QEvent::Type type = event->type();
	const bool ours = type == QEvent::MouseButtonPress || type == QEvent::MouseButtonDblClick || type == QEvent::MouseMove || type == QEvent::MouseButtonRelease;
	if (!pad || !m_unit || !ours) return QWidget::eventFilter(watched, event);
	const bool roll = m_rolls.contains(pad);
	const QMouseEvent *mouse = static_cast<QMouseEvent *>(event);
	if (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseButtonDblClick) {
		if (mouse->button() != Qt::LeftButton || m_slid || (!roll && m_drum_mute->isChecked())) return QWidget::eventFilter(watched, event);
		m_slid = pad;
		m_slid_from = mouse->position().x();
		m_slid_to = -1;
	} else if (event->type() == QEvent::MouseMove && pad == m_slid && (mouse->buttons() & Qt::LeftButton)) {
		if (roll) {
			/* The one it is over, or the end one past an end. */
			int over = 0;
			double nearest = 1e9;
			for (int i = 0; i < m_rolls.size(); ++i) {
				const double middle = m_rolls[i]->mapTo(m_pads, m_rolls[i]->rect().center()).x();
				const double away = std::abs(pad->mapTo(m_pads, mouse->position()).x() - middle);
				if (away < nearest) nearest = away, over = i;
			}
			if (over != (m_slid_to < 0 ? int(m_rolls.indexOf(pad)) : m_slid_to)) {
				m_slid_to = over;
				for (QToolButton *one : m_rolls) one->setDown(one == m_rolls[over]);
				hold(snurra_fx::roll, ROLLS[over].second, true);
			}
			return true;   /* the pad itself is not left */
		}
		const double step = std::max(16.0, pad->width() * 0.6);
		const int steps = int(std::trunc((mouse->position().x() - m_slid_from) / step));
		const int to = std::clamp(m_drum_rate->currentIndex() + steps, 0, m_drum_rate->count() - 1);
		if (to != (m_slid_to < 0 ? m_drum_rate->currentIndex() : m_slid_to)) {
			m_slid_to = to;
			const float every = m_drum_rate->itemData(to).toFloat();
			for (int sound = 0; sound < snurra_fx::HITS; ++sound) {
				if (m_drum_pads[sound] != pad) continue;
				if (every > 0) m_unit(1).set_hold_beats(every);
				m_unit(1).hold_hit(snurra_fx::hit_t(sound), every > 0);
			}
		}
		return true;
	} else if (event->type() == QEvent::MouseButtonRelease && pad == m_slid && mouse->button() == Qt::LeftButton) {
		const bool slid = m_slid_to >= 0;
		m_slid = nullptr;
		m_slid_to = -1;
		if (slid) {
			for (QToolButton *one : m_rolls) one->setDown(false);
			pad->setDown(false);
			emit pad->released();   /* whatever it holds, let go as ever */
			if (!roll) apply_drums();
			return true;
		}
	}
	return QWidget::eventFilter(watched, event);
}

void snurra_fx_panel::hold(snurra_fx::kind_t kind, float beats, bool on) {
	if (!m_unit) return;
	m_release_end->stop();
	snurra_fx &pads = m_unit(1);
	apply();
	if (on) {
		pads.set_kind(kind);
		pads.set_beats(beats);
		pads.set_amount(1);
		pads.set_param(0.5f);
	}
	pads.set_on(on);
}

/*
 * A release effect: on now, and after its beats the deck stopped and the
 * effect let go -- a brake's or a backspin's silence ends with the deck
 * stopped, an echo out's repeats ring on after it.
 */
void snurra_fx_panel::release(snurra_fx::kind_t kind) {
	if (!m_unit) return;
	const float beats = kind == snurra_fx::brake ? 2.0f : 1.0f;
	snurra_fx &pads = m_unit(1);
	apply();   /* the parts of the sound it is on */
	pads.set_kind(kind);
	pads.set_beats(beats);
	pads.set_amount(1);
	pads.set_param(kind == snurra_fx::echo ? 0.7f : 0.5f);
	pads.set_on(true);
	const double seconds = beat_seconds ? beat_seconds() : 0.5;
	m_release_end->stop();
	m_release_end->disconnect();
	connect(m_release_end, &QTimer::timeout, this, [this] {
		/* The deck stopped first, the pad let go once it is silent: the
		 * other way round, the track glided back in for the 10 ms the pad
		 * takes to go. */
		if (on_stop) on_stop();
		const int binding = m_binding;
		QTimer::singleShot(60, this, [this, binding] {
			if (m_binding == binding && m_unit) m_unit(1).set_on(false);
		});
	});
	m_release_end->start(int(1000 * beats * (seconds > 0 ? seconds : 0.5)));
}
