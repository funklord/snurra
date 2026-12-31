#include "snurra/mixer.h"
#include "snurra/in_window.h"
#include "snurra/eq_knobs.h"
#ifdef CONFIG_SNURRA_EQ_LINE
#include "snurra/eq_line.h"
#endif
#include "snurra/controls.h"

#include "snurra/deck_waves.h"
#include "snurra/eq.h"
#include "snurra/tile.h"
#include "snurra/engine.h"
#include "snurra/headroom_dialog.h"
#include "snurra/deck.h"
#include "snurra/motion.h"

#include <QProgressBar>

#include <QDial>
#include <QDateTime>
#include <QPainter>
#include <QSettings>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QResizeEvent>
#include <QSlider>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <cmath>
#include <complex>

static QLabel *loudness_label(QWidget *parent, const QString &name);
static void show_loudness(QLabel *label, const snurra_loudness &now);

namespace {

/* An EQ knob as a DJ mixer's: 0 dB at twelve o'clock, the left half
 * down to -24 dB and the kill at its end, the right half up to +6. */
int step_of(float db) {
	if (db <= SNURRA_EQ_KILL / 2) return snurra_mixer::KILL_STEP;
	if (db >= 0) return int(std::lround(std::min(db, 6.0f) / 6 * 100));
	return std::max(snurra_mixer::KILL_STEP + 1, int(std::lround(std::max(db, -24.0f) / 24 * 99)));
}

float db_of(int step) {
	if (step <= snurra_mixer::KILL_STEP) return SNURRA_EQ_KILL;
	return step >= 0 ? float(step) / 100 * 6 : float(step) / 99 * 24;
}

}


snurra_mixer::snurra_mixer(QWidget *parent) : QWidget(parent) {
	setObjectName(QStringLiteral("snurra-mixer"));
	setAccessibleName(tr("Mixer"));
	m_row = new QHBoxLayout(this);
	m_row->setContentsMargins(4, 0, 4, 0);
	m_row->setSpacing(2);
	setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
	QTimer *tick = new QTimer(this);
	tick->setInterval(100);
	connect(tick, &QTimer::timeout, this, [this] {
		if (isVisible()) refresh();
	});
	tick->start();
	/* Meters and faders seen move only while something does (motion.h). */
	snurra_motion::shared().follow(tick);
	m_spectrum_chosen = snurra_spectrum_chosen();
	m_spectrum_timer = new QTimer(this);
	m_spectrum_timer->setInterval(33);
	connect(m_spectrum_timer, &QTimer::timeout, this, [this] {
		if (isVisible()) spectrum_tick();
	});
	if (spectrum_shown() == QLatin1String("full")) m_spectrum_timer->start();
	snurra_motion::shared().follow(m_spectrum_timer);
	connect(&snurra_eq_view::changes(), &snurra_eq_view::changed, this, [this] {
		for (const strip &one : m_strips) show_eq(one);
		updateGeometry();
		if (m_room) take_room(m_room->width());
	});
	/* The view it was made in: its width says whether there is room,
	 * wherever a layout puts the mixer inside it (layout.h). */
	m_room = parent;
	if (parent) parent->installEventFilter(this);
}

void snurra_mixer::set_deck_count(int count) {
	while (int(m_strips.size()) > count) {
		delete m_strips.back().box;
		m_strips.pop_back();
	}
	while (int(m_strips.size()) < count) {
		const int deck = int(m_strips.size());
		const QString letter(QChar(QLatin1Char(char('A' + deck))));
		strip one;
		one.box = new QWidget(this);
		one.box->setObjectName(QStringLiteral("snurra-strip-%1").arg(letter.toLower()));
		QVBoxLayout *column = new QVBoxLayout(one.box);
		column->setContentsMargins(3, 0, 3, 0);   /* two strips' lines not one */
		column->setSpacing(0);
		QLabel *name = new QLabel(letter, one.box);
		QFont bold = name->font();
		bold.setBold(true);
		name->setFont(bold);
		name->setAlignment(Qt::AlignHCenter);
		name->setStyleSheet(QStringLiteral("color: %1;").arg(snurra_deck_waves::colour_of(deck).name()));
		column->addWidget(name);
		/* A knob a line and three quarters across: at two lines the strip's
		 * five knobs and fader asked 373 px, and at 768 px a deck view
		 * had none to spare for them (the audit, 2026-12-08). */
		const int size = fontMetrics().height() * 7 / 4;
		QLabel *named = nullptr;
		auto dial = [&](const QString &label, const QString &accessible, int from, int to) {
			QLabel *text = new QLabel(label, one.box);
			named = text;
			QFont small = text->font();
			snurra_scale_font(small, 0.8);
			text->setFont(small);
			text->setAlignment(Qt::AlignHCenter);
			column->addWidget(text);
			/* snurra's knob, held and moved up or down, never Qt's stock
			 * dial (the holder, 2026-11-25); a double-click to 0. */
			snurra_knob *knob = new snurra_knob(one.box);
			knob->setRange(from, to);
			knob->set_home(0);
			knob->setFixedSize(size, size);
			knob->setNotchesVisible(true);
			knob->setAccessibleName(tr("Deck %1 %2").arg(letter, accessible));
			column->addWidget(knob, 0, Qt::AlignHCenter);
			return knob;
		};
		one.gain = dial(tr("GAIN"), tr("gain"), -12, 12);
		snurra_say_db(one.gain);
		/* Made first, so everything after it is drawn over it: behind
		 * the EQ's knobs, low to high across them, as behind a tile's. */
#ifdef CONFIG_SNURRA_EQ_LINE
		one.spectrum = new snurra_spectrum(one.box);
		one.spectrum->setObjectName(QStringLiteral("snurra-spectrum-%1").arg(letter.toLower()));
		one.spectrum->setAccessibleName(tr("Deck %1 spectrum").arg(letter));
		one.spectrum->set_across(true);
#endif
		/* The EQ drawn, as a tile's (the holder, 2026-12-30: the line
		 * "everywhere instead (configurable back to knobs)"), its slopes
		 * and its bands past three; as high as the knobs' two rows were,
		 * so a hand has the travel. */
#ifdef CONFIG_SNURRA_EQ_LINE
		one.line = new snurra_eq_line(one.box);
		one.line->setObjectName(QStringLiteral("snurra-strip-eq-%1").arg(letter.toLower()));
		one.line->setAccessibleName(tr("Deck %1 EQ line").arg(letter));
		one.line->setToolTip(tr("EQ: pull a band up or down, or draw the line across; a double-click puts a band back"));
		one.line->setFixedHeight(fontMetrics().height() * 4);
		one.line->changed = [this, deck] {
			if (snurra_tile *tile = tile_of ? tile_of(deck) : nullptr) tile->set_eq(m_strips[size_t(deck)].line->eq());
		};
		one.line->more = [this, deck](QMenu &menu) {
			if (snurra_tile *tile = tile_of ? tile_of(deck) : nullptr) tile->add_mend_menu(menu);
		};
		column->addWidget(one.line);
#endif
		/* And as knobs, as a tile's and the master's (eq_knobs.h): the
		 * filter's and the kills always. */
		one.knobs = new snurra_eq_knobs(one.box, tr("Deck %1").arg(letter), true, size);
		column->addWidget(one.knobs, 0, Qt::AlignHCenter);
		one.high = one.knobs->high;
		one.high_name = one.knobs->high_name;
		one.mid = one.knobs->mid;
		one.low = one.knobs->low;
		one.filter = one.knobs->filter;
		one.filter_name = one.knobs->filter_name;
		/* The spectrum's choice, on what is behind and around it: a right
		 * click, or a finger held. */
		for (QLabel *label : { name, one.knobs->high_name, one.knobs->mid_name, one.knobs->low_name }) {
			label->setContextMenuPolicy(Qt::CustomContextMenu);
			snurra_menu_on_hold(label);
			connect(label, &QWidget::customContextMenuRequested, this, [this, label](const QPoint &at) { spectrum_menu(label, at); });
#ifndef CONFIG_SNURRA_EQ_LINE
			label->setContextMenuPolicy(Qt::NoContextMenu);   /* no spectrum to choose */
#endif
		}
		/* Its effect, a DJM's Sound Color FX, every deck's: on a
		 * right-click, as the switch above a DJM's knobs. */
		/* And on its name over it, where a finger held asks too: held on
		 * the knob, a finger turns it. */
		one.filter->setContextMenuPolicy(Qt::CustomContextMenu);
		one.filter_name->setContextMenuPolicy(Qt::CustomContextMenu);
		snurra_menu_on_hold(one.filter_name);
		connect(one.filter_name, &QWidget::customContextMenuRequested, this, [this, deck](const QPoint &at) {
			const strip &s = m_strips[size_t(deck)];
			emit s.filter->customContextMenuRequested(s.filter->mapFromGlobal(s.filter_name->mapToGlobal(at)));
		});
		connect(one.filter, &QWidget::customContextMenuRequested, this, [this, deck](const QPoint &at) {
			QMenu menu(this);
			menu.setObjectName(QStringLiteral("snurra-colour-menu"));
			const int chosen = snurra_tile::chosen_colour();
			auto add = [&](const QString &name, int colour) {
				QAction *one_colour = menu.addAction(name);
				one_colour->setCheckable(true);
				one_colour->setChecked(chosen == colour);
				connect(one_colour, &QAction::triggered, this, [this, colour] { choose_colour(colour); });
			};
			add(tr("Knob: default (%1)").arg(snurra_tile::colour_name(snurra_tile::colour_filter)), -1);
			for (int colour = 0; colour < snurra_tile::COLOURS; ++colour) add(snurra_tile::colour_name(colour), colour);
			snurra_exec_menu(&menu, this, m_strips[size_t(deck)].filter->mapToGlobal(at));
		});
		/* The drawn EQ -- every band, not three -- opened by hand: rarely
		 * wanted, so hidden until asked for, as Traktor's (2026-11-25). */
		one.eq = new QToolButton(one.box);
		one.eq->setText(tr("EQ"));
		one.eq->setCheckable(true);
		one.eq->setAutoRaise(true);
		one.eq->setAccessibleName(tr("Deck %1 EQ, drawn").arg(letter));
		one.eq->setToolTip(tr("The deck's EQ drawn as a line, every band: opened on the deck"));
		column->addWidget(one.eq, 0, Qt::AlignHCenter);
#ifndef CONFIG_SNURRA_EQ_LINE
		one.eq->setVisible(false);   /* no line to open */
		one.eq->setEnabled(false);
#endif
		/* A DJ fader, vertical and long, as a mixer's channel. */
		snurra_fader *fader = new snurra_fader(Qt::Vertical, one.box);
		fader->set_home(100);
		one.fader = fader;
		one.fader->setRange(0, 100);
		one.fader->setAccessibleName(tr("Deck %1 fader").arg(letter));
		snurra_say_percent(fader);
		one.fader->setMinimumHeight(size * 2);
		column->addWidget(one.fader, 1, Qt::AlignHCenter);
		one.cue = new QToolButton(one.box);
		one.cue->setText(tr("CUE"));
		one.cue->setCheckable(true);
		one.cue->setAccessibleName(tr("Deck %1 cue: the headphones here").arg(letter));
		column->addWidget(one.cue, 0, Qt::AlignHCenter);
		one.loudness = loudness_label(one.box, tr("Deck %1 loudness").arg(letter));
		column->addWidget(one.loudness, 0, Qt::AlignHCenter);
		/* By hand: to the tile, whose own state is what is read back. */
		auto eq = [this, deck] {
			snurra_tile *tile = tile_of ? tile_of(deck) : nullptr;
			if (!tile) return;
			const strip &s = m_strips[size_t(deck)];
			tile->set_eq(db_of(s.low->value()), db_of(s.mid->value()), db_of(s.high->value()));
		};
		for (QDial *knob : { one.high, one.mid, one.low }) connect(knob, &QDial::valueChanged, this, eq);
		connect(one.knobs, &snurra_eq_knobs::kill_toggled, this, [this, deck](int part, bool on) {
			if (snurra_tile *tile = tile_of ? tile_of(deck) : nullptr) tile->set_kill(part, on);
		});
		connect(one.filter, &QDial::valueChanged, this, [this, deck](int at) {
			if (snurra_tile *tile = tile_of ? tile_of(deck) : nullptr) tile->set_filter(float(at) / 100.0f);
		});
		connect(one.gain, &QDial::valueChanged, this, [this, deck](int db) {
			if (snurra_tile *tile = tile_of ? tile_of(deck) : nullptr) tile->set_gain_db(float(db));
		});
		connect(one.fader, &QSlider::valueChanged, this, [this, deck](int level) {
			if (snurra_tile *tile = tile_of ? tile_of(deck) : nullptr) tile->set_level(level);
		});
		connect(one.cue, &QToolButton::clicked, this, [this, deck](bool on) {
			if (on_cue) on_cue(deck, on);
		});
		connect(one.eq, &QToolButton::clicked, this, [this, deck](bool open) {
			if (on_eq) on_eq(deck, open);
		});
		m_row->addWidget(one.box);
		m_strips.push_back(one);
		show_eq(one);
	}
	set_handle(m_handle, m_handle_first);
	name_colours();
	if (m_room) spread(m_room->width());
	refresh();
}

/* The lines as wide as the view has room for: four lines of text at the
 * least, seven at the most, which leaves the decks theirs. At 1000 px two
 * decks' lines of 100 px left a deck's title "T...". */
void snurra_mixer::spread(int width) {
#ifdef CONFIG_SNURRA_EQ_LINE
	const int line = fontMetrics().height();
	const int wide = std::clamp(width / (6 + 4 * std::max(1, int(m_strips.size()))), line * 4, line * 7);
	for (const strip &one : m_strips)
		if (one.line->minimumWidth() != wide) one.line->setMinimumWidth(wide);
#else
	(void)width;
#endif
}

void snurra_mixer::set_handle(QWidget *handle, bool first) {
	m_handle = handle;
	m_handle_first = first;
	if (!handle || m_row->indexOf(handle) == (first ? 0 : m_row->count() - 1)) return;
	m_row->removeWidget(handle);
	m_row->insertWidget(first ? 0 : -1, handle);
}

/* Every deck's knob to the colour chosen, -1 the default, kept. */
void snurra_mixer::choose_colour(int colour) {
	snurra_tile::choose_colour(colour);
	for (int deck = 0; deck < int(m_strips.size()); ++deck)
		if (snurra_tile *tile = tile_of ? tile_of(deck) : nullptr) tile->set_colour(colour);
	name_colours();
}

void snurra_mixer::name_colours() {
	const int colour = std::max(0, snurra_tile::chosen_colour());
	for (strip &one : m_strips) {
		if (one.filter_name) one.filter_name->setText(snurra_tile::colour_name(colour).toUpper());
		if (one.filter)
			one.filter->setToolTip(colour == snurra_tile::colour_filter
			                               ? tr("Filter: left cuts the highs, right the lows; a double-click puts it back; a right-click, or a finger held, for another effect")
			                               : tr("%1: more of it either way from the middle; a double-click puts it back; a right-click, or a finger held, for another effect")
			                                         .arg(snurra_tile::colour_name(colour)));
	}
}

snurra_mixer::master_strip snurra_master_strip(QWidget *parent, snurra_engine *engine) {
	snurra_mixer::master_strip m_master;
	m_master.box = new QWidget(parent);
	m_master.box->setObjectName(QStringLiteral("snurra-master"));
	m_master.box->setAccessibleName(QObject::tr("Master"));
	/*
	 * One arrangement wherever it is (the holder, 2026-12-14: "do the EQ
	 * and master as one layout too") -- at the right of the decks' mixer,
	 * and in a player's drawer, where it was a column and a row: its name;
	 * its level beside the EQ's knobs, as a deck's sit (eq_knobs.h); then
	 * the limiter, what goes out and what the limiter takes.
	 */
	QVBoxLayout *column = new QVBoxLayout(m_master.box);
	column->setContentsMargins(6, 0, 0, 0);
	column->setSpacing(2);
	QLabel *name = new QLabel(QObject::tr("MASTER"), m_master.box);
	QFont bold = name->font();
	bold.setBold(true);
	name->setFont(bold);
	name->setAlignment(Qt::AlignHCenter);
	column->addWidget(name);
	const int size = parent->fontMetrics().height() * 7 / 4;
	QHBoxLayout *knobs = new QHBoxLayout;
	knobs->setSpacing(4);
	QVBoxLayout *level = new QVBoxLayout;
	level->setSpacing(0);
	QLabel *level_name = new QLabel(QObject::tr("LEVEL"), m_master.box);
	QFont small = level_name->font();
	snurra_scale_font(small, 0.8);
	level_name->setFont(small);
	level_name->setAlignment(Qt::AlignHCenter);
	level->addWidget(level_name);
	snurra_knob *level_knob = new snurra_knob(m_master.box);
	level_knob->setRange(0, 100);
	level_knob->set_home(100);
	level_knob->setValue(100);
	level_knob->setFixedSize(size, size);
	level_knob->setNotchesVisible(true);
	level_knob->setAccessibleName(QObject::tr("Master level"));
	snurra_say_percent(level_knob);
	level->addWidget(level_knob, 0, Qt::AlignHCenter);
	level->addStretch(1);
	m_master.level = level_knob;
	knobs->addLayout(level);
	snurra_eq_knobs *bands = new snurra_eq_knobs(m_master.box, QObject::tr("Master"), false, size);
	knobs->addWidget(bands, 0, Qt::AlignTop);
	knobs->addStretch(1);
	column->addLayout(knobs);
#ifdef CONFIG_SNURRA_EQ_LINE
	/* The master's EQ is drawn (the holder, 2026-12-18: "the main EQ is
	 * always a drawn EQ"): every band of it under the knobs, which move
	 * its parts as a channel's do; what goes out behind it, made first so
	 * the line is drawn over it. */
	m_master.spectrum = new snurra_spectrum(m_master.box);
	m_master.spectrum->setObjectName(QStringLiteral("snurra-master-spectrum"));
	m_master.spectrum->setAccessibleName(QObject::tr("Master spectrum"));
	m_master.spectrum->set_across(true);
	m_master.line = new snurra_eq_line(m_master.box);
	m_master.line->setObjectName(QStringLiteral("snurra-master-eq-line"));
	m_master.line->setAccessibleName(QObject::tr("Master EQ, drawn"));
	m_master.line->show_eq(engine ? engine->master_shape() : snurra_eq());
	m_master.line->changed = [line = m_master.line, engine] {
		if (engine) engine->set_master_eq(line->eq());
	};
	column->addWidget(m_master.line);
	auto as_chosen = [line = m_master.line, bands] {
		line->set_more_bands(snurra_eq_line_bands());
		bands->show_bands(snurra_eq_shown() != QLatin1String("line"));
	};
	as_chosen();
	QObject::connect(&snurra_eq_view::changes(), &snurra_eq_view::changed, m_master.box, as_chosen);
	/* As a deck's: its own 30 looks a second where full, and at the
	 * section's refresh where light. */
	QTimer *look = new QTimer(m_master.box);
	look->setInterval(33);
	QObject::connect(look, &QTimer::timeout, m_master.box, [strip = m_master, engine] {
		if (strip.box->isVisible() && snurra_spectrum_shown() == QLatin1String("full")) strip.spectrum->show_master(engine, true);
	});
	look->start();
	snurra_motion::shared().follow(look);
#endif
	m_master.high = bands->high;
	m_master.mid = bands->mid;
	m_master.low = bands->low;
	QHBoxLayout *out = new QHBoxLayout;
	out->setSpacing(4);
	m_master.limit = new QToolButton(m_master.box);
	m_master.limit->setText(QObject::tr("LIMIT"));
	m_master.limit->setCheckable(true);
	m_master.limit->setChecked(true);
	m_master.limit->setAccessibleName(QObject::tr("Master limiter"));
	m_master.limit->setToolTip(QObject::tr("The limiter: what would go over full scale is held under it"));
	out->addWidget(m_master.limit);
	/* What goes out, its peak in dB from -48 to 0. */
	m_master.meter = new QProgressBar(m_master.box);
	m_master.meter->setOrientation(Qt::Horizontal);
	m_master.meter->setRange(-48, 0);
	m_master.meter->setValue(-48);
	m_master.meter->setTextVisible(false);
	m_master.meter->setAccessibleName(QObject::tr("Master peak"));
	m_master.meter->setFixedHeight(parent->fontMetrics().height() / 2 + 2);
	m_master.meter->setMinimumWidth(size);
	out->addWidget(m_master.meter, 1, Qt::AlignVCenter);
	m_master.reduction = new QLabel(m_master.box);
	m_master.reduction->setAccessibleName(QObject::tr("Limiter's reduction"));
	m_master.reduction->setAlignment(Qt::AlignHCenter);
	/* Room for "-12.3" whether or not it says anything: a line that
	 * changes width each time the limiter takes some moved the meter. */
	m_master.reduction->setMinimumWidth(parent->fontMetrics().horizontalAdvance(QStringLiteral("-88.8")));
	out->addWidget(m_master.reduction);
	column->addLayout(out);
	m_master.loudness = loudness_label(m_master.box, QObject::tr("Master loudness"));
	column->addWidget(m_master.loudness, 0, Qt::AlignHCenter);
	column->addStretch(1);
	QObject::connect(m_master.level, &QDial::valueChanged, m_master.box, [engine](int level) {
		if (engine) engine->set_master_level(float(level) / 100);
	});
	auto eq = [&m_master, engine](int part, QDial *knob) {
		QObject::connect(knob, &QDial::valueChanged, m_master.box, [engine, part](int step) {
			if (engine) engine->set_master_eq(part, db_of(step));
		});
	};
	eq(0, m_master.low);
	eq(1, m_master.mid);
	eq(2, m_master.high);
	m_master.knobs = bands;
	QObject::connect(bands, &snurra_eq_knobs::kill_toggled, m_master.box, [engine](int part, bool on) {
		if (!engine) return;
		snurra_eq eq = engine->master_shape();
		eq.set_kill(part, on);
		engine->set_master_eq(eq);
	});
	QObject::connect(m_master.limit, &QToolButton::toggled, m_master.box, [engine](bool on) {
		if (engine) engine->set_limiter(on);
	});
	/* Its menu, by the right button or a held finger: the headroom kept by
	 * what comes after (headroom.h). */
	m_master.limit->setContextMenuPolicy(Qt::CustomContextMenu);
	snurra_menu_on_hold(m_master.limit);
	QToolButton *limit = m_master.limit;
	QObject::connect(limit, &QWidget::customContextMenuRequested, limit, [engine, limit](const QPoint &at) {
		auto *menu = new QMenu(limit);
		menu->setAttribute(Qt::WA_DeleteOnClose);
		menu->addAction(QObject::tr("Headroom..."), limit, [engine, limit] {
			auto *dialog = new snurra_headroom_dialog(engine, limit->window());
			dialog->setAttribute(Qt::WA_DeleteOnClose);
			snurra_show_over(dialog, true);
		});
		snurra_popup_menu(menu, limit, limit->mapToGlobal(at));
	});
	return m_master;
}

QString snurra_mixer::spectrum_shown() const {
	return snurra_spectrum_shown();
}

void snurra_mixer::set_spectrum_mode(const QString &mode) {
	snurra_spectrum_choose(mode);
	m_spectrum_chosen = snurra_spectrum_chosen();
	if (spectrum_shown() == QLatin1String("full")) m_spectrum_timer->start();
	else m_spectrum_timer->stop();
#ifdef CONFIG_SNURRA_EQ_LINE
	for (const strip &one : m_strips) one.spectrum->show_deck(nullptr, false);
#endif
	refresh();
}

void snurra_mixer::spectrum_menu(QWidget *on, const QPoint &at) {
	QMenu menu(this);
	menu.setObjectName(QStringLiteral("snurra-spectrum-menu"));
	auto add = [&](const QString &name, const QString &mode) {
		QAction *one = menu.addAction(name);
		one->setCheckable(true);
		one->setChecked(m_spectrum_chosen == mode);
		connect(one, &QAction::triggered, this, [this, mode] { set_spectrum_mode(mode); });
	};
	add(tr("Spectrum: default (full)"), QString());
	add(tr("Spectrum full"), QStringLiteral("full"));
	add(tr("Spectrum light, for a slow machine"), QStringLiteral("light"));
	add(tr("Spectrum off"), QStringLiteral("off"));
	menu.addSeparator();
	snurra_add_eq_menu(&menu);
	snurra_exec_menu(&menu, this, on->mapToGlobal(at));
}

#ifdef CONFIG_SNURRA_EQ_LINE
/* Behind the line, on its axis; with the knobs only, behind them, the
 * strip's whole width. */
void snurra_mixer::place_spectrum(const strip &one) {
	const QRect knobs = one.knobs->geometry();
	const QRect area = one.line->isHidden() ? QRect(0, knobs.top(), one.box->width(), knobs.height()) : one.line->geometry();
	if (one.spectrum->geometry() != area) one.spectrum->setGeometry(area);
}

void snurra_mixer::spectrum_tick() {
	for (size_t deck = 0; deck < m_strips.size(); ++deck) {
		snurra_tile *tile = tile_of ? tile_of(int(deck)) : nullptr;
		m_strips[deck].spectrum->show_deck(tile ? tile->deck() : nullptr, true);
	}
}

/* As chosen (eq_knobs.h, snurra_eq_shown). */
void snurra_mixer::show_eq(const strip &one) {
	const QString mode = snurra_eq_shown();
	one.line->setVisible(mode != QLatin1String("knobs"));
	one.line->set_more_bands(snurra_eq_line_bands());
	one.knobs->show_bands(mode != QLatin1String("line"));
}
#else
void snurra_mixer::show_eq(const strip &) {}
void snurra_mixer::place_spectrum(const strip &) {}
void snurra_mixer::spectrum_tick() {}
#endif

/* A strip's loudness, small under it: its short-term LUFS, what a DJ
 * matches channels by; its tooltip the momentary, the integrated and the
 * RMS (meter.h). */
static QLabel *loudness_label(QWidget *parent, const QString &name) {
	auto *label = new QLabel(parent);
	label->setAccessibleName(name);
	QFont small = label->font();
	snurra_scale_font(small, 0.8);
	label->setFont(small);
	label->setAlignment(Qt::AlignHCenter);
	label->setMinimumWidth(label->fontMetrics().horizontalAdvance(QStringLiteral("-88.8")));
	return label;
}

static void show_loudness(QLabel *label, const snurra_loudness &now) {
	if (!label) return;
	auto said = [](float value) { return value > -199 ? QString::number(double(value), 'f', 1) : QStringLiteral("-"); };
	label->setText(now.short_term > -70 ? QString::number(double(now.short_term), 'f', 1) : QString());
	label->setToolTip(QObject::tr("Loudness: %1 LUFS over 3 s, %2 over 0.4 s, %3 since it began; RMS %4 dBFS over 0.3 s")
	                          .arg(said(now.short_term), said(now.momentary), said(now.integrated), said(now.rms_db)));
}

/* What the engine has now, onto the strip -- a knob held is left alone --
 * and the meter from what went out since the last look. */
void snurra_master_refresh(const snurra_mixer::master_strip &m_master, snurra_engine *m_engine) {
	if (!m_engine || !m_master.box) return;
	auto show = [](QAbstractSlider *control, int value) {
		if (control->isSliderDown() || control->value() == value) return;
		control->blockSignals(true);
		control->setValue(value);
		control->blockSignals(false);
	};
	show(m_master.level, int(std::lround(m_engine->master_level() * 100)));
	show(m_master.low, step_of(m_engine->master_eq(0)));
	show(m_master.mid, step_of(m_engine->master_eq(1)));
	show(m_master.high, step_of(m_engine->master_eq(2)));
	if (m_master.knobs) m_master.knobs->show_kills(m_engine->master_shape().kill);
#ifdef CONFIG_SNURRA_EQ_LINE
	if (m_master.line) m_master.line->show_eq(m_engine->master_shape());
	if (m_master.spectrum && m_master.line) {
		const QString shown = snurra_spectrum_shown();
		m_engine->set_master_metered(shown != QLatin1String("off"));
		m_master.spectrum->setVisible(shown != QLatin1String("off"));
		if (m_master.spectrum->geometry() != m_master.line->geometry()) m_master.spectrum->setGeometry(m_master.line->geometry());
		if (shown == QLatin1String("light")) m_master.spectrum->show_master(m_engine, false);
	}
#endif
	m_master.limit->blockSignals(true);
	m_master.limit->setChecked(m_engine->limiter());
	m_master.limit->blockSignals(false);
	const float peak = m_engine->take_master_peak();
	m_master.meter->setValue(peak > 0 ? std::clamp(int(std::lround(20 * std::log10(peak))), -48, 0) : -48);
	const float taken = m_engine->take_master_reduction();
	m_master.reduction->setText(taken < 0.999f ? QStringLiteral("%1").arg(20 * std::log10(taken), 0, 'f', 1) : QString());
	show_loudness(m_master.loudness, m_engine->master_loudness());
}

void snurra_mixer::set_master(snurra_engine *engine) {
	m_engine = engine;
	if (m_master.box) return;
	m_master = snurra_master_strip(this, engine);
	m_row->addWidget(m_master.box);
	set_handle(m_handle, m_handle_first);
	m_master.box->hide();
}



void snurra_mixer::set_master_open(bool open) {
	if (m_master.box) m_master.box->setVisible(open);
}

bool snurra_mixer::master_open() const {
	return m_master.box && !m_master.box->isHidden();
}

void snurra_mixer::set_order(const std::vector<int> &decks) {
	int at = 0;
	for (int deck : decks)
		if (deck >= 0 && deck < int(m_strips.size())) m_row->insertWidget(at++, m_strips[size_t(deck)].box);
	set_handle(m_handle, m_handle_first);
}

int snurra_mixer::place_of(int deck) const {
	return deck >= 0 && deck < int(m_strips.size()) ? m_row->indexOf(m_strips[size_t(deck)].box) : -1;
}

void snurra_mixer::refresh() {
	if (master_open()) snurra_master_refresh(m_master, m_engine);
	/* Chosen in another menu than the mixer's. */
	if (m_spectrum_chosen != snurra_spectrum_chosen()) set_spectrum_mode(snurra_spectrum_chosen());
	for (size_t deck = 0; deck < m_strips.size(); ++deck) {
		const strip &one = m_strips[deck];
		snurra_tile *tile = tile_of ? tile_of(int(deck)) : nullptr;
		for (QWidget *control : { static_cast<QWidget *>(one.gain), static_cast<QWidget *>(one.high), static_cast<QWidget *>(one.mid),
		                          static_cast<QWidget *>(one.low), static_cast<QWidget *>(one.filter), static_cast<QWidget *>(one.fader) })
			control->setEnabled(tile != nullptr);
		one.cue->setEnabled(tile != nullptr && has_headphones);
		auto show = [](QAbstractSlider *control, int value) {
			if (control->isSliderDown() || control->value() == value) return;
			control->blockSignals(true);
			control->setValue(value);
			control->blockSignals(false);
		};
		one.cue->blockSignals(true);
		one.cue->setChecked(cued && cued(int(deck)));
		one.cue->blockSignals(false);
		one.eq->setEnabled(tile != nullptr);
		one.eq->blockSignals(true);
		one.eq->setChecked(eq_opened && eq_opened(int(deck)));
		one.eq->blockSignals(false);
		const QString shown = spectrum_shown();
#ifdef CONFIG_SNURRA_EQ_LINE
		one.spectrum->setVisible(shown != QLatin1String("off"));
		if (shown != QLatin1String("off")) place_spectrum(one);
		if (shown == QLatin1String("light")) one.spectrum->show_deck(tile ? tile->deck() : nullptr, false);
#endif
		if (tile) tile->deck()->set_metered(shown != QLatin1String("off"));
#ifdef CONFIG_SNURRA_EQ_LINE
		one.line->setEnabled(tile != nullptr);
		if (!tile) {
			one.line->show_eq(snurra_eq());
			one.line->show_filter(0);
		}
#endif
		if (!tile) continue;
		const snurra_tile_state state = tile->state();
		show(one.gain, int(std::lround(tile->gain_db())));
		show(one.low, step_of(state.eq.part[0]));
		show(one.mid, step_of(state.eq.part[1]));
		show(one.high, step_of(state.eq.part[2]));
		one.knobs->show_kills(state.eq.kill);
#ifdef CONFIG_SNURRA_EQ_LINE
		one.line->show_eq(state.eq);
		one.line->show_filter(snurra_eq_line_filter() && tile->colour() == snurra_tile::colour_filter ? tile->filter() : 0);
#endif
		show(one.filter, int(std::lround(tile->filter() * 100)));
		show(one.fader, state.level);
		show_loudness(one.loudness, tile->deck()->loudness());
	}
}

bool snurra_mixer::eventFilter(QObject *watched, QEvent *event) {
	/* No room -- a phone upright -- no mixer at all, not even its margins:
	 * the tiles have the same controls, and two decks need every pixel of
	 * 412 (a deck's button was a pixel short with the strips hidden). Room
	 * is the strips and two decks of 300 beside them. */
	if (watched == m_room && event->type() == QEvent::Resize) take_room(static_cast<QResizeEvent *>(event)->size().width());
	return QWidget::eventFilter(watched, event);
}

void snurra_mixer::take_room(int width) {
	spread(width);
	const int strip = snurra_eq_shown() == QLatin1String("knobs") ? fontMetrics().height() * 2 + 4 : fontMetrics().height() * 5 + 8;
	const int needed = int(m_strips.size()) * strip + 8 + 2 * 300;
	const bool room = m_wanted && width >= needed;
	if (room == !isHidden()) return;
	setVisible(room);
	/* Its minimum height comes and goes with it (mixer.h): said, or
	 * the deck view keeps the layout it made without it, and the
	 * strip is squeezed under its knobs' height. */
	updateGeometry();
	if (on_shown) on_shown(room);
}

void snurra_mixer::set_wanted(bool wanted) {
	m_wanted = wanted;
	if (m_room) take_room(m_room->width());
}
