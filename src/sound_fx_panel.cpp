/*
 * The sound effects' panel (sound_fx_panel.h).
 */
#include "snurra/sound_fx_panel.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include "snurra/file_dialog.h"
#include <QFileInfo>
#include <QMimeData>
#include <QScreen>
#include <QStandardPaths>
#include <QThreadPool>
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
#include "snurra/beats.h"
#include "snurra/drum_sounds.h"
#include "snurra/fx.h"
#include "snurra/source.h"
#include "snurra/motion.h"

#include "qtkit/qtkit_plain.h"
#include "qtkit/qtkit_picked.h"

Q_LOGGING_CATEGORY(sound_fx_panel_log, "snurra.sound_fx.panel", QtInfoMsg)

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

QString slot_key(int slot) {
	return QStringLiteral("sampler/slot%1").arg(slot + 1);
}

/* Where a picked file's copy is kept, a folder a slot. */
QString slot_folder(int slot) {
	return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/sampler/slot%1/").arg(slot + 1);
}

/* As much of a file as a slot holds: a loop of 16 bars at 120 a minute,
 * 12 MB. */
constexpr int SLOT_SECONDS = 32;
constexpr int SLOT_LEVEL = 100;
constexpr int PAGES_MOST = SNURRA_SAMPLER_SLOTS / 16;
/* Where a screen is large enough for 32 slots at once: a laptop's. */
constexpr int LARGE_WIDTH = 1200, LARGE_HEIGHT = 700;

/* A file's sound and its beat, read on another thread. */
struct slot_read_t {
	std::shared_ptr<const snurra_sample> sample;
	double beat = 0, first = 0;
};

slot_read_t read_slot(const QString &path, const std::shared_ptr<std::atomic<bool>> &stop) {
	slot_read_t read;
	read.sample = snurra_decode_sample(path, SLOT_SECONDS, stop);
	if (!read.sample || stop->load()) return read;
	/* Its beat: kept from a scan where the library has one, else heard. */
	const int rate = read.sample->rate;
	snurra_beat_grid grid;
	if (!snurra_cached_beats(path, 0, rate, grid)) {
		if (std::unique_ptr<snurra_source> source = snurra_open_source(path, rate, 0, [stop] { return stop->load(); }))
			grid = snurra_find_beats(*source, rate, [stop] { return stop->load(); });
	}
	const double length = double(read.sample->frames.size() / 2) / rate;
	if (grid.period > 0 && grid.rate > 0) {
		const double beat = grid.period / grid.rate;
		/* Two beats at least, or it is a hit, not a loop with a tempo. */
		if (length >= 2 * beat - 0.01) {
			read.beat = beat;
			read.first = std::fmod(std::max(0.0, grid.first / grid.rate), beat);
		}
	}
	return read;
}

QString mode_name(snurra_sound::trigger_t mode) {
	switch (mode) {
	case snurra_sound::HOLD: return QCoreApplication::translate("snurra_sound_fx_panel", "Gated");
	case snurra_sound::LATCH: return QCoreApplication::translate("snurra_sound_fx_panel", "Looped");
	case snurra_sound::ONCE: break;
	}
	return QCoreApplication::translate("snurra_sound_fx_panel", "One shot");
}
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

	/* The sampler: a page of slots, the page's button and, for a finger,
	 * a button to set a slot rather than play it. */
	m_stop = std::make_shared<std::atomic<bool>>(false);
	m_slot_grid = new QGridLayout;
	m_slot_grid->setSpacing(3);
	m_sampler_name = new QLabel(tr("Sampler"), this);
	m_sampler_name->setObjectName(QStringLiteral("snurra-sampler-name"));
	{
		QFont small = m_sampler_name->font();
		snurra_scale_font(small, 0.8);
		m_sampler_name->setFont(small);
	}
	m_page_button = new QToolButton(this);
	m_page_button->setObjectName(QStringLiteral("snurra-sampler-page"));
	m_page_button->setToolTip(tr("The sampler's next page of slots"));
	connect(m_page_button, &QToolButton::clicked, this, [this] { show_page((m_page + 1) % (SNURRA_SAMPLER_SLOTS / slots_a_page())); });
	m_set = new QToolButton(this);
	m_set->setObjectName(QStringLiteral("snurra-sampler-set"));
	m_set->setText(tr("set"));
	m_set->setAccessibleName(tr("Set a sampler slot"));
	m_set->setToolTip(tr("On: a slot tapped opens its settings, a file to load among them, rather than playing"));
	m_set->setCheckable(true);
	snurra_show_on(m_set);
	for (int slot = 0; slot < SNURRA_SAMPLER_SLOTS; ++slot) {
		auto *button = new QPushButton(this);
		button->setObjectName(QStringLiteral("snurra-sampler-slot-%1").arg(slot + 1));
		button->setCheckable(true);   /* checked: sounding */
		snurra_show_on(button);
		button->setAcceptDrops(true);
		button->installEventFilter(this);
		button->setContextMenuPolicy(Qt::CustomContextMenu);
		m_slot_buttons[size_t(slot)] = button;
		connect(button, &QPushButton::pressed, this, [this, slot] { press_slot(slot); });
		connect(button, &QPushButton::released, this, [this, slot] { release_slot(slot); });
		connect(button, &QPushButton::clicked, this, [this, slot] {
			light();
			/* An empty slot clicked asks for its file. Tapped, its menu,
			 * whose first line asks: a sheet in the player's window, and
			 * how it plays chosen in the same go, where a file's dialog is
			 * a window of its own off Android (project.md #in-window). */
			if (m_set->isChecked() || !m_slots[size_t(slot)].path.isEmpty()) return;
			if (!m_touch) {
				pick_slot(slot);
				return;
			}
			choose_slot(slot);
			QPushButton *button = m_slot_buttons[size_t(slot)];
			snurra_popup_menu(slot_menu(slot), button, button->mapToGlobal(QPoint(0, button->height())));
		});
		connect(button, &QWidget::customContextMenuRequested, this, [this, slot, button](const QPoint &at) {
			choose_slot(slot);
			snurra_popup_menu(slot_menu(slot), button, button->mapToGlobal(at));
		});
	}
	column->addLayout(m_slot_grid);
	set_touch(false);

	/* What a finger does not need: below, to hide in one. */
	m_editing = new QWidget(this);
	auto *editing = new QVBoxLayout(m_editing);
	editing->setContentsMargins(0, 0, 0, 0);
	column->addWidget(m_editing);
	column->addStretch(1);

	/* The pad last played: its kind, its trigger, its settings. */
	m_pad_editing = new QWidget(m_editing);
	auto *pad_editing = new QVBoxLayout(m_pad_editing);
	pad_editing->setContentsMargins(0, 0, 0, 0);
	editing->addWidget(m_pad_editing);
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
	pad_editing->addLayout(chosen_row);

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
	pad_editing->addLayout(knobs);

	/* The slot last played or chosen: its file, how it plays, where to. */
	m_slot_editing = new QWidget(m_editing);
	m_slot_editing->setObjectName(QStringLiteral("snurra-sampler-editing"));
	auto *slot_row = new QHBoxLayout(m_slot_editing);
	slot_row->setContentsMargins(0, 0, 0, 0);
	m_slot_name = new QLabel(m_slot_editing);
	m_slot_name->setObjectName(QStringLiteral("snurra-sampler-chosen"));
	m_slot_name->setTextFormat(Qt::PlainText);
	m_slot_name->setMinimumWidth(1);
	m_slot_name->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	slot_row->addWidget(m_slot_name, 1);
	m_slot_load = new QPushButton(tr("Load..."), m_slot_editing);
	m_slot_load->setObjectName(QStringLiteral("snurra-sampler-load"));
	m_slot_load->setToolTip(tr("A sound file of your own for this slot; or drag one from the library onto it"));
	connect(m_slot_load, &QPushButton::clicked, this, [this] { if (m_chosen_slot >= 0) pick_slot(m_chosen_slot); });
	slot_row->addWidget(m_slot_load);
	m_slot_mode = new snurra_choice(m_slot_editing);
	m_slot_mode->setObjectName(QStringLiteral("snurra-sampler-mode"));
	m_slot_mode->setAccessibleName(tr("Slot plays"));
	m_slot_mode->setToolTip(tr("One shot: a press plays it through. Gated: it sounds while held. Looped: round and round until pressed again"));
	for (snurra_sound::trigger_t mode : { snurra_sound::ONCE, snurra_sound::HOLD, snurra_sound::LATCH }) m_slot_mode->addItem(mode_name(mode), int(mode));
	connect(m_slot_mode, &QComboBox::activated, this, [this](int index) {
		if (m_chosen_slot >= 0) set_slot_mode(m_chosen_slot, snurra_sound::trigger_t(m_slot_mode->itemData(index).toInt()));
	});
	slot_row->addWidget(m_slot_mode);
	m_slot_output = new snurra_choice(m_slot_editing);
	m_slot_output->setObjectName(QStringLiteral("snurra-sampler-output"));
	m_slot_output->setAccessibleName(tr("Slot heard on"));
	m_slot_output->setToolTip(tr("Where the slot is heard: the master, or only the headphones to hear it first"));
	m_slot_output->addItem(tr("Master"));
	m_slot_output->addItem(tr("Headphones"));
	connect(m_slot_output, &QComboBox::activated, this, [this](int index) {
		if (m_chosen_slot >= 0) set_slot_cue(m_chosen_slot, index == 1);
	});
	slot_row->addWidget(m_slot_output);
	m_slot_sync = new QPushButton(tr("Sync"), m_slot_editing);
	m_slot_sync->setObjectName(QStringLiteral("snurra-sampler-sync"));
	m_slot_sync->setAccessibleName(tr("Slot synced"));
	m_slot_sync->setToolTip(tr("Played faster or slower to the beat of the deck heard most, where the file has beats"));
	m_slot_sync->setCheckable(true);
	snurra_show_on(m_slot_sync);
	connect(m_slot_sync, &QPushButton::clicked, this, [this](bool on) {
		if (m_chosen_slot >= 0) set_slot_sync(m_chosen_slot, on);
	});
	slot_row->addWidget(m_slot_sync);
	m_slot_key_lock = new QPushButton(tr("Key"), m_slot_editing);
	m_slot_key_lock->setObjectName(QStringLiteral("snurra-sampler-key-lock"));
	m_slot_key_lock->setAccessibleName(tr("Slot key lock"));
	m_slot_key_lock->setToolTip(tr("Synced with its key kept, as a deck's key lock: its tempo moved, not its pitch"));
	m_slot_key_lock->setCheckable(true);
	snurra_show_on(m_slot_key_lock);
	connect(m_slot_key_lock, &QPushButton::clicked, this, [this](bool on) {
		if (m_chosen_slot >= 0) set_slot_key_lock(m_chosen_slot, on);
	});
	slot_row->addWidget(m_slot_key_lock);
	m_slot_level = new snurra_knob(m_slot_editing);
	m_slot_level->setObjectName(QStringLiteral("snurra-sampler-level"));
	m_slot_level->setAccessibleName(tr("Slot level"));
	m_slot_level->set_caption(tr("Level"));
	m_slot_level->setToolTip(tr("How loud this slot is"));
	m_slot_level->setRange(0, 100);
	m_slot_level->set_home(SLOT_LEVEL);
	/* As big as the echo's: in a row of words it was given their height. */
	m_slot_level->setFixedSize(52, 52);
	snurra_say_percent(m_slot_level);
	m_slot_level->set_shows_value(true);
	connect(m_slot_level, &QDial::valueChanged, this, [this](int value) {
		if (!m_showing && m_chosen_slot >= 0) set_slot_level(m_chosen_slot, value);
	});
	slot_row->addWidget(m_slot_level);
	m_slot_clear = new QPushButton(tr("Clear"), m_slot_editing);
	m_slot_clear->setObjectName(QStringLiteral("snurra-sampler-clear"));
	m_slot_clear->setToolTip(tr("Empty this slot, forgetting its file and settings"));
	connect(m_slot_clear, &QPushButton::clicked, this, [this] { if (m_chosen_slot >= 0) load_slot(m_chosen_slot, QString()); });
	slot_row->addWidget(m_slot_clear);
	editing->addWidget(m_slot_editing);
	m_slot_editing->hide();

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
	for (int slot = 0; slot < SNURRA_SAMPLER_SLOTS; ++slot) {
		slot_t &one = m_slots[size_t(slot)];
		const QString key = slot_key(slot);
		one.mode = snurra_sound::trigger_t(std::clamp(kept.value(key + QStringLiteral("/mode"), int(snurra_sound::ONCE)).toInt(), 0, 2));
		one.cue = kept.value(key + QStringLiteral("/output")).toString() == QLatin1String("headphones");
		one.sync = kept.value(key + QStringLiteral("/sync"), true).toBool();
		one.key_lock = kept.value(key + QStringLiteral("/key_lock"), false).toBool();
		one.level = std::clamp(kept.value(key + QStringLiteral("/level"), SLOT_LEVEL).toInt(), 0, 100);
		const QString path = kept.value(key + QStringLiteral("/file")).toString();
		if (!path.isEmpty()) {
			one.path = path;
			read_slot_file(slot);
		}
		show_slot(slot);
	}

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
		if (!m_fx && !cue_maker()) return;
		int64_t at_us = 0;
		double seconds = 0;
		if (m_beat) m_beat(at_us, seconds);
		for (snurra_sound_fx *fx : { m_fx, cue_maker() })
			if (fx) fx->set_beat(seconds > 0 ? at_us : 0, seconds);
	});
	m_tick->start();
	/* A pad lit while it sounds, and heard; the beat a deck's, playing
	 * (motion.h). */
	snurra_motion::shared().follow(m_tick);
	choose(0);
}

snurra_sound_fx_panel::~snurra_sound_fx_panel() {
	m_stop->store(true);
	if (m_fx && m_engine_used) m_engine_used->remove_generator(m_fx, snurra_clock_us() + DYING_US);
	if (m_cue_fx && m_cue_used) m_cue_used->remove_generator(m_cue_fx, snurra_clock_us() + DYING_US);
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
	arrange_slots();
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
	m_chosen_slot = -1;
	if (m_pad_editing) m_pad_editing->show();
	if (m_slot_editing) m_slot_editing->hide();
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
	for (snurra_sound_fx *fx : { m_fx, cue_maker() }) {
		if (!fx) continue;
		fx->set_quantize(QUANTIZE[std::clamp(m_quantize->currentIndex(), 0, int(std::size(QUANTIZE)) - 1)]);
		fx->set_echo(ECHO_BEATS[std::clamp(m_echo_time->currentIndex(), 0, int(std::size(ECHO_BEATS)) - 1)], m_echo_feedback->value() / 100.0f * 0.9f,
		             m_echo_mix->value() / 100.0f);
		fx->set_level(float(std::pow(m_level->value() / 100.0, 2)));
	}
}

/* The maker on the master, or on the headphones' engine; made at the first
 * press that needs it, and made again on headphones chosen anew. */
snurra_sound_fx *snurra_sound_fx_panel::made(bool cue) {
	if (!cue) {
		if (m_fx) return m_fx;
		snurra_engine *engine = m_engine ? m_engine() : nullptr;
		if (!engine) return nullptr;
		m_fx = static_cast<snurra_sound_fx *>(engine->add_generator(std::make_unique<snurra_sound_fx>()));
		if (!m_fx) {
			qCWarning(sound_fx_panel_log, "the engine has no room for the sounds");
			return nullptr;
		}
		m_engine_used = engine;
		qCInfo(sound_fx_panel_log, "the sounds are made from now, on the master");
	} else {
		snurra_engine *engine = m_cue_engine ? m_cue_engine() : nullptr;
		if (engine && engine == m_cue_used) return m_cue_fx;
		if (m_cue_fx && m_cue_used) m_cue_used->remove_generator(m_cue_fx, snurra_clock_us() + DYING_US);
		m_cue_fx = nullptr;
		m_cue_used = nullptr;
		if (!engine) return nullptr;
		m_cue_fx = static_cast<snurra_sound_fx *>(engine->add_generator(std::make_unique<snurra_sound_fx>()));
		if (!m_cue_fx) {
			qCWarning(sound_fx_panel_log, "the headphones' engine has no room for the sampler");
			return nullptr;
		}
		m_cue_used = engine;
		qCInfo(sound_fx_panel_log, "the sampler's slots to the headphones are made from now");
	}
	tell_settings();
	int64_t at_us = 0;
	double seconds = 0;
	if (m_beat) m_beat(at_us, seconds);
	for (snurra_sound_fx *fx : { m_fx, cue_maker() })
		if (fx) fx->set_beat(seconds > 0 ? at_us : 0, seconds);
	return cue ? m_cue_fx : m_fx;
}

void snurra_sound_fx_panel::press(int pad) {
	if (pad < 0 || pad >= SNURRA_SOUND_ALL) return;
	if (!made(false)) {
		qCWarning(sound_fx_panel_log, "pad %d pressed with no engine to play it", pad);
		return;
	}
	m_fx->press(pad, m_pads[size_t(pad)]);
	if (pad != m_chosen) choose(pad);
	light();
}

void snurra_sound_fx_panel::release(int pad) {
	if (pad < 0 || pad >= SNURRA_SOUND_ALL || !m_fx) return;
	m_fx->release(pad);
}

bool snurra_sound_fx_panel::going() const {
	for (const snurra_sound_fx *fx : { m_fx, cue_maker() }) {
		for (int p = 0; fx && p < SNURRA_SOUND_PRESSABLE; ++p)
			if (fx->sounding(p)) return true;
	}
	return false;
}

void snurra_sound_fx_panel::light() {
	for (int slot = 0; slot < SNURRA_SAMPLER_SLOTS; ++slot) {
		QPushButton *button = m_slot_buttons[size_t(slot)];
		const int pad = SNURRA_SOUND_ALL + slot;
		const bool on = (m_fx && m_fx->sounding(pad)) || (cue_maker() && cue_maker()->sounding(pad));
		if (button->isChecked() != on) {
			const QSignalBlocker quiet(button);
			button->setChecked(on);
		}
	}
	for (int p = 0; p < SNURRA_SOUND_ALL; ++p) {
		QPushButton *button = m_buttons[size_t(p)];
		const bool on = m_fx && m_fx->sounding(p);
		if (button->isChecked() != on) {
			const QSignalBlocker quiet(button);
			button->setChecked(on);
		}
	}
}

/* ---- the sampler ---- */

void snurra_sound_fx_panel::read_slot_file(int slot) {
	slot_t &one = m_slots[size_t(slot)];
	const int asked = ++one.asked;
	one.sample = nullptr;
	one.failed = false;
	one.beat = one.first = 0;
	if (one.path.isEmpty()) return;
	QPointer<snurra_sound_fx_panel> self = this;
	QThreadPool::globalInstance()->start([self, slot, asked, path = one.path, stop = m_stop] {
		const slot_read_t read = read_slot(path, stop);
		if (stop->load()) return;
		QMetaObject::invokeMethod(
		        QCoreApplication::instance(),
		        [self, slot, asked, read] {
			        if (!self || self->m_slots[size_t(slot)].asked != asked) return;
			        slot_t &done = self->m_slots[size_t(slot)];
			        done.sample = read.sample;
			        done.beat = read.beat;
			        done.first = read.first;
			        done.failed = !read.sample;
			        if (done.failed)
				        qCWarning(sound_fx_panel_log, "sampler slot %d has %s, in which there is no sound to play", slot + 1, qPrintable(done.path));
			        else
				        qCInfo(sound_fx_panel_log, "sampler slot %d holds %.2f s of %s, %s", slot + 1,
				               double(done.sample->frames.size() / 2) / done.sample->rate, qPrintable(done.path),
				               done.beat > 0 ? qPrintable(QStringLiteral("%1 BPM").arg(60 / done.beat, 0, 'f', 1)) : "no beat heard");
			        self->show_slot(slot);
			        if (slot == self->m_chosen_slot) self->show_chosen_slot();
		        },
		        Qt::QueuedConnection);
	});
}

void snurra_sound_fx_panel::load_slot(int slot, const QString &path) {
	if (slot < 0 || slot >= SNURRA_SAMPLER_SLOTS) return;
	slot_t &one = m_slots[size_t(slot)];
	const QString chosen = path.isEmpty() ? QString() : snurra_keep_picked(path, slot_folder(slot), one.path);
	/* The copy it replaces is nobody else's. */
	if (one.path != chosen && one.path.startsWith(slot_folder(slot))) QFile::remove(one.path);
	QSettings kept = settings();
	if (chosen.isEmpty()) {
		/* Emptied: its settings go with its file. */
		kept.remove(slot_key(slot));
		const int asked = one.asked;
		one = slot_t{};
		one.asked = asked;
		qCInfo(sound_fx_panel_log, "sampler slot %d emptied", slot + 1);
	} else {
		kept.setValue(slot_key(slot) + QStringLiteral("/file"), chosen);
		qCInfo(sound_fx_panel_log, "sampler slot %d loads %s", slot + 1, qPrintable(chosen));
	}
	one.path = chosen;
	read_slot_file(slot);
	show_slot(slot);
	if (slot == m_chosen_slot) show_chosen_slot();
}

snurra_sound snurra_sound_fx_panel::slot_sound(int slot) const {
	snurra_sound sound;
	if (slot < 0 || slot >= SNURRA_SAMPLER_SLOTS) return sound;
	const slot_t &one = m_slots[size_t(slot)];
	sound.sample = one.sample.get();
	sound.trigger = one.mode;
	sound.level = float(std::pow(one.level / 100.0, 2));
	sound.beat = one.beat;
	sound.first = one.first;
	sound.sync = one.sync;
	sound.key_lock = one.key_lock;
	return sound;
}

/* A slot's settings kept as a hand set them, and only those: each back at
 * its usual is forgotten, so it follows the usual again. */
void snurra_sound_fx_panel::keep_slot(int slot) {
	const slot_t &one = m_slots[size_t(slot)];
	QSettings kept = settings();
	const QString key = slot_key(slot);
	auto keep = [&kept, &key](const char *name, bool usual, const QVariant &value) {
		if (usual) kept.remove(key + QLatin1Char('/') + QLatin1String(name));
		else kept.setValue(key + QLatin1Char('/') + QLatin1String(name), value);
	};
	keep("mode", one.mode == snurra_sound::ONCE, int(one.mode));
	keep("output", !one.cue, QStringLiteral("headphones"));
	keep("sync", one.sync, false);
	keep("key_lock", !one.key_lock, true);
	keep("level", one.level == SLOT_LEVEL, one.level);
	show_slot(slot);
	if (slot == m_chosen_slot) show_chosen_slot();
}

void snurra_sound_fx_panel::set_slot_mode(int slot, snurra_sound::trigger_t mode) {
	if (slot < 0 || slot >= SNURRA_SAMPLER_SLOTS) return;
	/* A loop going on is ended first: its press would not find it after. */
	if (m_slots[size_t(slot)].mode == snurra_sound::LATCH && mode != snurra_sound::LATCH) {
		for (snurra_sound_fx *fx : { m_fx, cue_maker() })
			if (fx && fx->sounding(SNURRA_SOUND_ALL + slot)) fx->press(SNURRA_SOUND_ALL + slot, slot_sound(slot));
	}
	m_slots[size_t(slot)].mode = mode;
	keep_slot(slot);
}

void snurra_sound_fx_panel::set_slot_cue(int slot, bool cue) {
	if (slot < 0 || slot >= SNURRA_SAMPLER_SLOTS) return;
	m_slots[size_t(slot)].cue = cue;
	keep_slot(slot);
}

void snurra_sound_fx_panel::set_slot_sync(int slot, bool sync) {
	if (slot < 0 || slot >= SNURRA_SAMPLER_SLOTS) return;
	m_slots[size_t(slot)].sync = sync;
	keep_slot(slot);
}

void snurra_sound_fx_panel::set_slot_key_lock(int slot, bool key_lock) {
	if (slot < 0 || slot >= SNURRA_SAMPLER_SLOTS) return;
	m_slots[size_t(slot)].key_lock = key_lock;
	keep_slot(slot);
}

void snurra_sound_fx_panel::set_slot_level(int slot, int percent) {
	if (slot < 0 || slot >= SNURRA_SAMPLER_SLOTS) return;
	m_slots[size_t(slot)].level = std::clamp(percent, 0, 100);
	keep_slot(slot);
}

void snurra_sound_fx_panel::press_slot(int slot) {
	if (m_set->isChecked()) {
		/* Set, not played: its menu, as a right click gives. */
		choose_slot(slot);
		QPushButton *button = m_slot_buttons[size_t(slot)];
		snurra_popup_menu(slot_menu(slot), button, button->mapToGlobal(QPoint(0, button->height())));
		return;
	}
	slot_t &one = m_slots[size_t(slot)];
	if (!one.sample) {
		if (!one.path.isEmpty())
			qCInfo(sound_fx_panel_log, "sampler slot %d pressed while %s", slot + 1, one.failed ? "its file has no sound" : "its file is still being read");
		return;
	}
	snurra_sound_fx *fx = made(one.cue);
	if (!fx) {
		qCWarning(sound_fx_panel_log, "sampler slot %d pressed with no %s to play it", slot + 1, one.cue ? "headphones" : "engine");
		return;
	}
	fx->keep(one.sample);
	fx->press(SNURRA_SOUND_ALL + slot, slot_sound(slot));
	if (slot != m_chosen_slot) choose_slot(slot);
	light();
}

void snurra_sound_fx_panel::release_slot(int slot) {
	for (snurra_sound_fx *fx : { m_fx, cue_maker() })
		if (fx) fx->release(SNURRA_SOUND_ALL + slot);
}

void snurra_sound_fx_panel::pick_slot(int slot) {
	const QString file = snurra_open_file_name(this, tr("A sound for sampler slot %1").arg(slot + 1), QFileInfo(m_slots[size_t(slot)].path).path());
	if (!file.isEmpty()) load_slot(slot, file);
}

QMenu *snurra_sound_fx_panel::slot_menu(int slot) {
	auto *menu = new QMenu(this);
	menu->setAttribute(Qt::WA_DeleteOnClose);
	menu->setObjectName(QStringLiteral("snurra-sampler-menu"));
	if (m_touch) menu->setStyleSheet(QStringLiteral("QMenu::item { padding: 10px 24px; }"));
	const slot_t &one = m_slots[size_t(slot)];
	menu->addAction(tr("Load a file..."), this, [this, slot] { pick_slot(slot); });
	menu->addSeparator();
	for (snurra_sound::trigger_t mode : { snurra_sound::ONCE, snurra_sound::HOLD, snurra_sound::LATCH }) {
		QAction *one_mode = menu->addAction(mode_name(mode), this, [this, slot, mode] { set_slot_mode(slot, mode); });
		one_mode->setCheckable(true);
		one_mode->setChecked(one.mode == mode);
	}
	menu->addSeparator();
	QAction *master = menu->addAction(tr("Heard on the master"), this, [this, slot] { set_slot_cue(slot, false); });
	master->setCheckable(true);
	master->setChecked(!one.cue);
	QAction *cue = menu->addAction(tr("Heard on the headphones"), this, [this, slot] { set_slot_cue(slot, true); });
	cue->setCheckable(true);
	cue->setChecked(one.cue);
	QAction *sync = menu->addAction(tr("Synced to the beat"), this, [this, slot](bool on) { set_slot_sync(slot, on); });
	sync->setCheckable(true);
	sync->setChecked(one.sync);
	QAction *key_lock = menu->addAction(tr("Its key kept"), this, [this, slot](bool on) { set_slot_key_lock(slot, on); });
	key_lock->setCheckable(true);
	key_lock->setChecked(one.key_lock);
	key_lock->setEnabled(one.sync);
	QMenu *level = menu->addMenu(tr("Level"));
	for (int percent : { 100, 80, 60, 40, 20 }) {
		QAction *at = level->addAction(tr("%1 %").arg(percent), this, [this, slot, percent] { set_slot_level(slot, percent); });
		at->setCheckable(true);
		at->setChecked(one.level == percent);
	}
	if (!one.path.isEmpty()) {
		menu->addSeparator();
		menu->addAction(tr("Clear the slot"), this, [this, slot] { load_slot(slot, QString()); });
	}
	return menu;
}

void snurra_sound_fx_panel::choose_slot(int slot) {
	if (slot < 0 || slot >= SNURRA_SAMPLER_SLOTS) return;
	m_chosen_slot = slot;
	m_pad_editing->hide();
	m_slot_editing->show();
	show_chosen_slot();
}

void snurra_sound_fx_panel::show_chosen_slot() {
	if (m_chosen_slot < 0) return;
	const slot_t &one = m_slots[size_t(m_chosen_slot)];
	m_showing = true;
	const QString name = one.path.isEmpty() ? tr("empty") : qtkit_picked_name(one.path);
	QString said = tr("Slot %1: %2").arg(m_chosen_slot + 1).arg(name);
	if (one.failed) said = tr("Slot %1: %2, no sound in it").arg(m_chosen_slot + 1).arg(name);
	else if (one.beat > 0) said = tr("Slot %1: %2, %3 BPM").arg(m_chosen_slot + 1).arg(name).arg(60 / one.beat, 0, 'f', 1);
	m_slot_name->setText(said);
	m_slot_name->setToolTip(one.path);
	m_slot_mode->setCurrentIndex(m_slot_mode->findData(int(one.mode)));
	m_slot_output->setCurrentIndex(one.cue ? 1 : 0);
	m_slot_sync->setChecked(one.sync);
	m_slot_key_lock->setChecked(one.key_lock);
	m_slot_key_lock->setEnabled(one.sync);
	m_slot_level->setValue(one.level);
	m_slot_level->rest_value();
	m_slot_clear->setEnabled(!one.path.isEmpty());
	m_showing = false;
}

/* A slot's button: its file's name, or its number while empty; its name
 * for a screen reader says all of it. */
void snurra_sound_fx_panel::show_slot(int slot) {
	QPushButton *button = m_slot_buttons[size_t(slot)];
	const slot_t &one = m_slots[size_t(slot)];
	const QString name = one.path.isEmpty() ? QString() : QFileInfo(qtkit_picked_name(one.path)).completeBaseName();
	if (name.isEmpty()) {
		button->setText(QString::number(slot + 1));
		button->setAccessibleName(tr("Sampler slot %1, empty").arg(slot + 1));
		button->setToolTip(tr("Sampler slot %1: click to load a file, or drag one from the library onto it").arg(slot + 1));
		return;
	}
	const int room = std::max(16, button->width() - 8);
	button->setText(qtkit_plain_caption(button->fontMetrics().elidedText(name, Qt::ElideRight, room)));
	QString how = mode_name(one.mode).toLower();
	if (one.cue) how = tr("%1, on the headphones").arg(how);
	if (one.failed) how = tr("no sound in it");
	else if (!one.sample) how = tr("being read");
	button->setAccessibleName(tr("Sampler slot %1, %2, %3").arg(slot + 1).arg(name, how));
	button->setToolTip(tr("Sampler slot %1: %2 (%3). A right click, or set and a tap, for its settings").arg(slot + 1).arg(name, how));
}

void snurra_sound_fx_panel::set_large(bool large) {
	m_large_told = true;
	if (m_large == large) return;
	m_large = large;
	arrange_slots();
}

void snurra_sound_fx_panel::show_page(int page) {
	m_page = std::clamp(page, 0, SNURRA_SAMPLER_SLOTS / slots_a_page() - 1);
	arrange_slots();
}

/* The page's slots, eight a row, the page's button and the name before
 * them: a page of 16 on a small screen or for a finger, 32 on a large. */
void snurra_sound_fx_panel::arrange_slots() {
	if (!m_slot_grid) return;
	const int a_page = slots_a_page();
	const int pages = SNURRA_SAMPLER_SLOTS / a_page;
	m_page = std::min(m_page, pages - 1);
	const int rows = a_page / SLOT_COLUMNS;
	for (QWidget *one : { static_cast<QWidget *>(m_sampler_name), static_cast<QWidget *>(m_page_button), static_cast<QWidget *>(m_set) })
		m_slot_grid->removeWidget(one);
	for (QPushButton *button : m_slot_buttons) m_slot_grid->removeWidget(button);
	const int height = m_touch ? snurra_tile::TOUCH * 4 / 5 : 32;
	const int first = m_page * a_page;
	for (int slot = 0; slot < SNURRA_SAMPLER_SLOTS; ++slot) {
		QPushButton *button = m_slot_buttons[size_t(slot)];
		const bool shown = slot >= first && slot < first + a_page;
		button->setVisible(shown);
		if (!shown) continue;
		button->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
		button->setFixedHeight(height);
		QFont letters = font();
		snurra_scale_font(letters, m_touch ? 0.8 : 0.9);
		button->setFont(letters);
		m_slot_grid->addWidget(button, (slot - first) / SLOT_COLUMNS, 1 + (slot - first) % SLOT_COLUMNS);
	}
	/* Before them, a column: the name (not for a finger: its room is the
	 * slots'), the page, and a finger's set. */
	int row = 0;
	m_sampler_name->setVisible(!m_touch);
	if (!m_touch) m_slot_grid->addWidget(m_sampler_name, row++, 0);
	m_page_button->setVisible(pages > 1);
	m_page_button->setText(QStringLiteral("%1/%2").arg(m_page + 1).arg(pages));
	m_page_button->setAccessibleName(tr("Sampler page %1 of %2").arg(m_page + 1).arg(pages));
	m_page_button->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
	m_page_button->setFixedHeight(height);
	m_slot_grid->addWidget(m_page_button, std::min(row++, rows - 1), 0);
	m_set->setVisible(m_touch);
	m_set->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
	m_set->setFixedHeight(height);
	if (m_touch) m_slot_grid->addWidget(m_set, std::min(row++, rows - 1), 0);
	m_sampler_name->setFixedWidth(fontMetrics().horizontalAdvance(QStringLiteral("Trance and")));
	m_page_button->setFixedWidth(m_touch ? fontMetrics().horizontalAdvance(QStringLiteral("Trance")) * 4 / 5 : fontMetrics().horizontalAdvance(QStringLiteral("Trance and")));
	m_set->setFixedWidth(m_page_button->width() > 0 ? m_page_button->maximumWidth() : 40);
	for (int c = 1; c <= SLOT_COLUMNS; ++c) m_slot_grid->setColumnStretch(c, 1);
	if (m_set->isChecked() && !m_touch) m_set->setChecked(false);
	for (int slot = first; slot < first + a_page; ++slot) show_slot(slot);
}

bool snurra_sound_fx_panel::eventFilter(QObject *watched, QEvent *event) {
	const int slot = int(std::find(m_slot_buttons.begin(), m_slot_buttons.end(), watched) - m_slot_buttons.begin());
	if (slot >= SNURRA_SAMPLER_SLOTS) return QWidget::eventFilter(watched, event);
	switch (event->type()) {
	case QEvent::DragEnter: {
		auto *enter = static_cast<QDragEnterEvent *>(event);
		if (snurra_drop_offers(enter->mimeData())) {
			enter->setDropAction(Qt::CopyAction);
			enter->accept();
		}
		return true;
	}
	case QEvent::Drop: {
		auto *drop = static_cast<QDropEvent *>(event);
		const QStringList files = snurra_dropped(drop->mimeData());
		if (files.isEmpty()) {
			qCInfo(sound_fx_panel_log, "a drop on sampler slot %d brought no file of sound", slot + 1);
			return true;
		}
		/* Copied, whatever the giver offers: a file manager told "moved"
		 * may delete what it gave (XDND's move). */
		if (drop->proposedAction() == Qt::MoveAction) qCInfo(sound_fx_panel_log, "%s dropped on sampler slot %d as a move, taken as a copy", qUtf8Printable(files.first()), slot + 1);
		drop->setDropAction(Qt::CopyAction);
		drop->accept();
		load_slot(slot, files.first());
		choose_slot(slot);
		return true;
	}
	case QEvent::Resize: show_slot(slot); break;
	default: break;
	}
	return QWidget::eventFilter(watched, event);
}

/* Shown on a screen: whether it is large enough for 32 slots at once,
 * unless that was told. */
void snurra_sound_fx_panel::showEvent(QShowEvent *event) {
	QWidget::showEvent(event);
	if (m_large_told || !screen()) return;
	const QSize room = screen()->availableGeometry().size();
	const bool large = room.width() >= LARGE_WIDTH && room.height() >= LARGE_HEIGHT;
	if (large != m_large) {
		m_large = large;
		qCDebug(sound_fx_panel_log, "the screen is %dx%d: %d sampler slots a page", room.width(), room.height(), slots_a_page());
		arrange_slots();
	}
}
