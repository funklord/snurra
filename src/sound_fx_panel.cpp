/*
 * The sound effects' panel (sound_fx_panel.h).
 */
#include "snurra/sound_fx_panel.h"

#include <QComboBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLoggingCategory>
#include <QMenu>
#include <QToolButton>
#include <QPushButton>
#include <QSettings>
#include <QTimer>
#include <QVBoxLayout>

#include <cmath>
#include <memory>

#include "snurra/clock.h"
#include "snurra/controls.h"
#include "snurra/in_window.h"
#include "snurra/tile.h"
#include "snurra/engine.h"

Q_LOGGING_CATEGORY(sound_fx_panel_log, "snurra.sound_fx.panel")

namespace {
QSettings settings() {
	return QSettings(QStringLiteral("snurra"), QStringLiteral("snurra"));
}

QString pad_key(int kit, int pad) {
	return QStringLiteral("sounds/kit%1/pad%2").arg(kit).arg(pad);
}

/* The quantize's choices, in beats; 0 off. */
const float QUANTIZE[] = { 0, 0.25f, 0.5f, 1, 2, 4 };
const float ECHO_BEATS[] = { 0.25f, 0.5f, 0.75f, 1, 1.5f, 2 };
/* The echo time chosen where none is kept: three quarters of a beat, dub's
 * dotted eighth. */
constexpr int ECHO_USUAL = 2;

/* Out of the engine when the panel goes, once what still sounds and
 * echoes has died away. */
constexpr int64_t DYING_US = 2500000;
} // namespace

snurra_sound_fx_panel::snurra_sound_fx_panel(std::function<snurra_engine *()> engine, std::function<void(int64_t &, double &)> beat,
                                             QWidget *parent)
        : QWidget(parent), m_engine(std::move(engine)), m_beat(std::move(beat)) {
	setObjectName(QStringLiteral("snurra-sounds"));
	auto *column = new QVBoxLayout(this);
	m_column = column;
	column->setContentsMargins(4, 4, 4, 4);

	/* How presses keep time. */
	m_top = new QWidget(this);
	auto *top = new QHBoxLayout(m_top);
	top->setContentsMargins(0, 0, 0, 0);
	top->addStretch(1);
	m_quantize = new snurra_choice(m_top);
	m_quantize->setObjectName(QStringLiteral("snurra-sounds-quantize"));
	m_quantize->setAccessibleName(tr("Quantize"));
	m_quantize->setToolTip(tr("A press waits for the next beat, or part of one, of the deck heard most; off, it plays at once"));
	m_quantize->addItem(tr("Quantize off"));
	m_quantize->addItem(tr("To 1/4 beat"));
	m_quantize->addItem(tr("To 1/2 beat"));
	m_quantize->addItem(tr("To the beat"));
	m_quantize->addItem(tr("To 2 beats"));
	m_quantize->addItem(tr("To the bar"));
	top->addWidget(m_quantize);
	column->addWidget(m_top);

	/* Every kit's pads on the one page, a group each: its big one, then
	 * four, as on the device. */
	auto *pads = new QGridLayout;
	m_pad_grid = pads;
	pads->setSpacing(3);
	for (int k = 0; k < SNURRA_SOUND_KITS; ++k) {
		auto *name = new QLabel(snurra_sound_kit_usual(k).name, this);
		name->setObjectName(QStringLiteral("snurra-sounds-group-%1").arg(k));
		QFont small = name->font();
		snurra_scale_font(small, 0.8);
		name->setFont(small);
		name->setWordWrap(true);
		m_group_names[size_t(k)] = name;
		for (int p = 0; p < SNURRA_SOUND_PADS; ++p) {
			const int pad = k * SNURRA_SOUND_PADS + p;
			auto *button = new QPushButton(this);
			button->setObjectName(QStringLiteral("snurra-sounds-pad-%1").arg(pad));
			button->setAccessibleName(tr("%1 sound pad %2").arg(snurra_sound_kit_usual(k).name).arg(p + 1));
			button->setCheckable(true);   /* checked: sounding, lit as an "on" */
			snurra_show_on(button);
			m_buttons[size_t(pad)] = button;
			connect(button, &QPushButton::pressed, this, [this, pad] { press(pad); });
			connect(button, &QPushButton::released, this, [this, pad] { release(pad); });
			/* Its own toggling is not its state: the sound is. */
			connect(button, &QPushButton::clicked, this, [this] { light(); });
		}
	}
	/* For a finger: the quantize in a menu at the end. */
	m_more = new QToolButton(this);
	m_more->setObjectName(QStringLiteral("snurra-sounds-more"));
	m_more->setText(tr("Q"));
	m_more->setAccessibleName(tr("Quantize"));
	/* A sheet over the window, as a phone's menus are (in_window.h). */
	connect(m_more, &QToolButton::clicked, this, [this] {
		auto *menu = new QMenu(m_more);
		menu->setAttribute(Qt::WA_DeleteOnClose);
		for (int q = 0; q < m_quantize->count(); ++q) {
			QAction *one = menu->addAction(m_quantize->itemText(q), this, [this, q] {
				m_quantize->setCurrentIndex(q);
				emit m_quantize->activated(q);
			});
			one->setCheckable(true);
			one->setChecked(q == m_quantize->currentIndex());
		}
		snurra_popup_menu(menu, m_more, m_more->mapToGlobal(QPoint(0, m_more->height())));
	});
	column->addLayout(pads);
	set_touch(false);

	/* What a finger does not need: below, to hide in one. */
	m_editing = new QWidget(this);
	auto *editing = new QVBoxLayout(m_editing);
	editing->setContentsMargins(0, 0, 0, 0);
	column->addWidget(m_editing);
	column->addStretch(1);

	/* The pad last played: its kind, its trigger, its settings. */
	auto *chosen_row = new QHBoxLayout;
	m_chosen_name = new QLabel(m_editing);
	chosen_row->addWidget(m_chosen_name);
	m_kind = new snurra_choice(this);
	m_kind->setObjectName(QStringLiteral("snurra-sounds-kind"));
	m_kind->setAccessibleName(tr("Sound"));
	m_kind->setToolTip(tr("What the pad plays, made as it plays: nothing is sampled"));
	for (int k = 0; k < SNURRA_SOUND_KINDS; ++k) m_kind->addItem(snurra_sound_name(snurra_sound_kind(k)));
	chosen_row->addWidget(m_kind, 1);
	m_trigger = new snurra_choice(this);
	m_trigger->setObjectName(QStringLiteral("snurra-sounds-trigger"));
	m_trigger->setAccessibleName(tr("Trigger"));
	m_trigger->setToolTip(tr("Held: sounds while pressed. Latched: one press on, the next off. Once: a press plays it through"));
	m_trigger->addItem(tr("Held"));
	m_trigger->addItem(tr("Latched"));
	m_trigger->addItem(tr("Once"));
	chosen_row->addWidget(m_trigger);
	m_usual = new QPushButton(tr("Usual"), this);
	m_usual->setObjectName(QStringLiteral("snurra-sounds-usual"));
	m_usual->setToolTip(tr("The pad as its group has it, forgetting what was changed"));
	chosen_row->addWidget(m_usual);
	editing->addLayout(chosen_row);

	auto *knobs = new QHBoxLayout;
	for (int i = 0; i < SNURRA_SOUND_PARAMS; ++i) {
		auto *knob = new snurra_knob(this);
		knob->setObjectName(QStringLiteral("snurra-sounds-param-%1").arg(i));
		knob->setRange(0, 100);
		knob->setMinimumSize(44, 44);
		knob->setMaximumSize(64, 64);
		snurra_say_percent(knob);
		/* Its value on its face while turned, lit while away from the
		 * kind's usual, as a follower's knobs. */
		knob->set_shows_value(true);
		m_params[size_t(i)] = knob;
		knobs->addWidget(knob);
		connect(knob, &QDial::valueChanged, this, [this, i](int value) {
			if (!m_showing) set_param(i, value / 100.0f);
		});
	}
	editing->addLayout(knobs);

	/* The echo over them all, and their level. */
	auto *bottom = new QHBoxLayout;
	m_echo_time = new snurra_choice(this);
	m_echo_time->setObjectName(QStringLiteral("snurra-sounds-echo-time"));
	m_echo_time->setAccessibleName(tr("Echo time"));
	m_echo_time->setToolTip(tr("How long the echo takes to come back, in beats of the deck heard most"));
	for (float beats : ECHO_BEATS) m_echo_time->addItem(tr("Echo %1 beat").arg(double(beats)));
	bottom->addWidget(m_echo_time);
	auto knob = [this, bottom](const QString &name, const QString &caption, const QString &tip, int home) {
		auto *made = new snurra_knob(this);
		made->setObjectName(name);
		made->setAccessibleName(caption);
		made->set_caption(caption);
		made->setToolTip(tip);
		made->setRange(0, 100);
		made->set_home(home);
		made->setMinimumSize(44, 44);
		made->setMaximumSize(64, 64);
		snurra_say_percent(made);
		made->set_shows_value(true);
		bottom->addWidget(made);
		return made;
	};
	m_echo_feedback = knob(QStringLiteral("snurra-sounds-echo-feedback"), tr("Repeats"), tr("How much of the echo comes back again"), 45);
	m_echo_mix = knob(QStringLiteral("snurra-sounds-echo-mix"), tr("Echo"), tr("How much of the echo is heard"), 35);
	m_level = knob(QStringLiteral("snurra-sounds-level"), tr("Level"), tr("How loud the sounds are over the mix"), 70);
	editing->addLayout(bottom);

	/* What was chosen before; where nothing was, the usual. */
	const QSettings kept = settings();
	m_quantize->setCurrentIndex(std::clamp(kept.value(QStringLiteral("sounds/quantize"), 0).toInt(), 0, int(std::size(QUANTIZE)) - 1));
	m_echo_time->setCurrentIndex(std::clamp(kept.value(QStringLiteral("sounds/echo_time"), ECHO_USUAL).toInt(), 0, int(std::size(ECHO_BEATS)) - 1));
	m_echo_feedback->setValue(kept.value(QStringLiteral("sounds/echo_feedback"), m_echo_feedback->home()).toInt());
	m_echo_mix->setValue(kept.value(QStringLiteral("sounds/echo_mix"), m_echo_mix->home()).toInt());
	m_level->setValue(kept.value(QStringLiteral("sounds/level"), m_level->home()).toInt());
	for (snurra_knob *one : { m_echo_feedback, m_echo_mix, m_level }) one->rest_value();   /* read, not turned */
	load_all();

	/* Each kept as it is changed by a hand, and only then. */
	connect(m_quantize, &QComboBox::activated, this, [this](int index) {
		QSettings kept = settings();
		if (index == 0) kept.remove(QStringLiteral("sounds/quantize"));
		else kept.setValue(QStringLiteral("sounds/quantize"), index);
		tell_settings();
	});
	connect(m_echo_time, &QComboBox::activated, this, [this](int index) {
		settings().setValue(QStringLiteral("sounds/echo_time"), index);
		tell_settings();
	});
	/* Kept at every change, the wheel's, the keys' and a double-click home
	 * too, not only a drag let go; and back home, forgotten, so the knob
	 * follows its home again rather than pinning it. Read above before
	 * these are connected: what was read is not written back. */
	const std::pair<snurra_knob *, QString> kept_knobs[] = { { m_echo_feedback, QStringLiteral("sounds/echo_feedback") },
		                                            { m_echo_mix, QStringLiteral("sounds/echo_mix") },
		                                            { m_level, QStringLiteral("sounds/level") } };
	for (const auto &[one, key] : kept_knobs)
		connect(one, &QDial::valueChanged, this, [this, one = one, key = key](int value) {
			QSettings kept = settings();
			if (value == one->home()) kept.remove(key);
			else kept.setValue(key, value);
			tell_settings();
		});
	connect(m_kind, &QComboBox::activated, this, [this](int index) {
		/* A new kind comes with its own settings and way of playing. */
		m_pads[size_t(m_chosen)] = snurra_sound_usual(snurra_sound_kind(index));
		keep_pad(m_chosen);
		show_chosen();
	});
	connect(m_trigger, &QComboBox::activated, this, [this](int index) {
		m_pads[size_t(m_chosen)].trigger = snurra_sound::trigger_t(index);
		keep_pad(m_chosen);
	});
	connect(m_usual, &QPushButton::clicked, this, [this] { forget_pad(m_chosen); });

	/* The pads lit while they sound; the beat told to the sounds. */
	m_tick = new QTimer(this);
	m_tick->setInterval(50);
	connect(m_tick, &QTimer::timeout, this, [this] {
		light();
		if (!m_fx) return;
		int64_t at_us = 0;
		double seconds = 0;
		if (m_beat) m_beat(at_us, seconds);
		m_fx->set_beat(seconds > 0 ? at_us : 0, seconds);
	});
	m_tick->start();
	choose(0);
}

snurra_sound_fx_panel::~snurra_sound_fx_panel() {
	if (m_fx && m_engine_used) m_engine_used->remove_generator(m_fx, snurra_clock_us() + DYING_US);
}

void snurra_sound_fx_panel::set_touch(bool touch) {
	m_touch = touch;
	m_column->setContentsMargins(touch ? 0 : 4, touch ? 0 : 4, touch ? 0 : 4, touch ? 0 : 4);
	m_top->setVisible(!touch);
	m_pad_grid->removeWidget(m_more);
	if (touch) m_pad_grid->addWidget(m_more, 0, 1 + SNURRA_SOUND_PADS, SNURRA_SOUND_KITS, 1);
	m_more->setVisible(touch);
	m_more->setSizePolicy(QSizePolicy::Preferred, touch ? QSizePolicy::Expanding : QSizePolicy::Fixed);
	/* A row a group: its name, then its pads, the big one twice as wide;
	 * the same for a finger, a row each the finger's height. */
	for (int k = 0; k < SNURRA_SOUND_KITS; ++k) {
		QLabel *name = m_group_names[size_t(k)];
		m_pad_grid->removeWidget(name);
		m_pad_grid->addWidget(name, k, 0);
		name->setFixedWidth(touch ? fontMetrics().horizontalAdvance(QStringLiteral("Trance")) * 4 / 5 : fontMetrics().horizontalAdvance(QStringLiteral("Trance and")));
		for (int p = 0; p < SNURRA_SOUND_PADS; ++p) {
			QPushButton *button = m_buttons[size_t(k * SNURRA_SOUND_PADS + p)];
			m_pad_grid->removeWidget(button);
			/* A row shares the width, whatever the names. */
			button->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
			/* Three rows under the master's on a phone: a finger's least,
			 * 32, and a smaller letter, rather than a section of their own
			 * (project.md #sound-fx). */
			button->setFixedHeight(touch ? snurra_tile::TOUCH * 4 / 5 : 40);
			QFont letters = font();
			if (touch) snurra_scale_font(letters, 0.8);
			button->setFont(letters);
			m_pad_grid->addWidget(button, k, 1 + p);
		}
	}
	m_pad_grid->setColumnStretch(1, 2);
	for (int p = 1; p < SNURRA_SOUND_PADS; ++p) m_pad_grid->setColumnStretch(1 + p, 1);
	for (snurra_choice *one : { m_quantize, m_kind, m_trigger, m_echo_time }) {
		if (!one) continue;
		one->set_touch(touch);
		one->setMinimumHeight(touch ? snurra_tile::TOUCH : 0);
	}
	if (m_editing) m_editing->setVisible(!touch);
}

void snurra_sound_fx_panel::load_all() {
	const QSettings kept = settings();
	for (int k = 0; k < SNURRA_SOUND_KITS; ++k) {
		const snurra_sound_kit usual = snurra_sound_kit_usual(k);
		for (int p = 0; p < SNURRA_SOUND_PADS; ++p) {
			snurra_sound sound = usual.pads[size_t(p)];
			const QString key = pad_key(k, p);
			if (kept.contains(key + QStringLiteral("/kind"))) {
				const int kind = kept.value(key + QStringLiteral("/kind")).toInt();
				if (kind >= 0 && kind < SNURRA_SOUND_KINDS) {
					sound = snurra_sound_usual(snurra_sound_kind(kind));
					sound.trigger = snurra_sound::trigger_t(std::clamp(kept.value(key + QStringLiteral("/trigger"), int(sound.trigger)).toInt(), 0, 2));
					for (int i = 0; i < SNURRA_SOUND_PARAMS; ++i)
						sound.param[size_t(i)] = std::clamp(kept.value(key + QStringLiteral("/param%1").arg(i), double(sound.param[size_t(i)])).toFloat(), 0.0f, 1.0f);
				} else {
					qCWarning(sound_fx_panel_log, "kit %d pad %d keeps kind %d, which is none; the kit's usual is played", k, p, kind);
				}
			}
			const int pad = k * SNURRA_SOUND_PADS + p;
			m_pads[size_t(pad)] = sound;
			m_buttons[size_t(pad)]->setText(snurra_sound_name(sound.kind));
		}
	}
}

void snurra_sound_fx_panel::choose(int pad) {
	m_chosen = std::clamp(pad, 0, SNURRA_SOUND_ALL - 1);
	show_chosen();
}

void snurra_sound_fx_panel::show_chosen() {
	const snurra_sound &sound = m_pads[size_t(m_chosen)];
	m_showing = true;
	m_chosen_name->setText(tr("%1, pad %2:").arg(snurra_sound_kit_usual(m_chosen / SNURRA_SOUND_PADS).name).arg(m_chosen % SNURRA_SOUND_PADS + 1));
	m_kind->setCurrentIndex(int(sound.kind));
	m_trigger->setCurrentIndex(int(sound.trigger));
	for (int i = 0; i < SNURRA_SOUND_PARAMS; ++i) {
		snurra_knob *knob = m_params[size_t(i)];
		const bool used = i < snurra_sound_param_count(sound.kind);
		knob->setVisible(used);
		if (!used) continue;
		const QString name = snurra_sound_param_name(sound.kind, i);
		knob->set_caption(name);
		knob->setAccessibleName(name);
		knob->setToolTip(tr("%1 of the %2").arg(name, snurra_sound_name(sound.kind)));
		knob->setValue(int(std::lround(sound.param[size_t(i)] * 100)));
		knob->set_home(int(std::lround(snurra_sound_usual(sound.kind).param[size_t(i)] * 100)));
		knob->rest_value();   /* shown, not turned */
	}
	m_buttons[size_t(m_chosen)]->setText(snurra_sound_name(sound.kind));
	m_showing = false;
}

void snurra_sound_fx_panel::set_param(int index, float value) {
	snurra_sound &sound = m_pads[size_t(m_chosen)];
	if (index < 0 || index >= snurra_sound_param_count(sound.kind)) return;
	sound.param[size_t(index)] = value;
	keep_pad(m_chosen);
}

/* A pad changed by a hand is kept whole: its kind, trigger and settings
 * are one choice, which the kit's usual no longer moves. */
void snurra_sound_fx_panel::keep_pad(int pad) {
	const snurra_sound &sound = m_pads[size_t(pad)];
	QSettings kept = settings();
	const QString key = pad_key(pad / SNURRA_SOUND_PADS, pad % SNURRA_SOUND_PADS);
	kept.setValue(key + QStringLiteral("/kind"), int(sound.kind));
	kept.setValue(key + QStringLiteral("/trigger"), int(sound.trigger));
	for (int i = 0; i < SNURRA_SOUND_PARAMS; ++i) kept.setValue(key + QStringLiteral("/param%1").arg(i), double(sound.param[size_t(i)]));
}

void snurra_sound_fx_panel::forget_pad(int pad) {
	const int kit = pad / SNURRA_SOUND_PADS, in_kit = pad % SNURRA_SOUND_PADS;
	settings().remove(pad_key(kit, in_kit));
	qCDebug(sound_fx_panel_log, "kit %d pad %d back to the kit's usual", kit, in_kit);
	m_pads[size_t(pad)] = snurra_sound_kit_usual(kit).pads[size_t(in_kit)];
	show_chosen();
}

void snurra_sound_fx_panel::tell_settings() {
	if (!m_fx) return;
	m_fx->set_quantize(QUANTIZE[std::clamp(m_quantize->currentIndex(), 0, int(std::size(QUANTIZE)) - 1)]);
	m_fx->set_echo(ECHO_BEATS[std::clamp(m_echo_time->currentIndex(), 0, int(std::size(ECHO_BEATS)) - 1)], m_echo_feedback->value() / 100.0f * 0.9f,
	               m_echo_mix->value() / 100.0f);
	m_fx->set_level(float(std::pow(m_level->value() / 100.0, 2)));
}

void snurra_sound_fx_panel::press(int pad) {
	if (pad < 0 || pad >= SNURRA_SOUND_ALL) return;
	if (!m_fx) {
		snurra_engine *engine = m_engine ? m_engine() : nullptr;
		if (!engine) {
			qCWarning(sound_fx_panel_log, "pad %d pressed with no engine to play it", pad);
			return;
		}
		m_fx = static_cast<snurra_sound_fx *>(engine->add_generator(std::make_unique<snurra_sound_fx>()));
		if (!m_fx) {
			qCWarning(sound_fx_panel_log, "pad %d pressed but the engine has no room for the sounds", pad);
			return;
		}
		m_engine_used = engine;
		qCInfo(sound_fx_panel_log, "the sounds are made from now, at pad %d's press", pad);
		tell_settings();
		int64_t at_us = 0;
		double seconds = 0;
		if (m_beat) m_beat(at_us, seconds);
		m_fx->set_beat(seconds > 0 ? at_us : 0, seconds);
	}
	m_fx->press(pad, m_pads[size_t(pad)]);
	if (pad != m_chosen) choose(pad);
	light();
}

void snurra_sound_fx_panel::release(int pad) {
	if (pad < 0 || pad >= SNURRA_SOUND_ALL || !m_fx) return;
	m_fx->release(pad);
}

void snurra_sound_fx_panel::light() {
	for (int p = 0; p < SNURRA_SOUND_ALL; ++p) {
		QPushButton *button = m_buttons[size_t(p)];
		const bool on = m_fx && m_fx->sounding(p);
		if (button->isChecked() != on) {
			const QSignalBlocker quiet(button);
			button->setChecked(on);
		}
	}
}
