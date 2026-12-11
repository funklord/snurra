#include "snurra/mixer.h"
#include "snurra/controls.h"

#include "snurra/deck_waves.h"
#include "snurra/eq.h"
#include "snurra/tile.h"
#include "snurra/engine.h"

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

namespace {
/* Read once, then as set: a tile asks ten times a second. */
QString &meter_cache() {
	static QString chosen = QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("mixer/vu_meter")).toString();
	return chosen;
}
}

snurra_vu::snurra_vu(QWidget *parent) : QWidget(parent) {
	setAttribute(Qt::WA_TransparentForMouseEvents);
	setFocusPolicy(Qt::NoFocus);
}

void snurra_vu::show_peak(float peak, bool smooth) {
	const float db = peak > 0 ? std::max(FLOOR_DB, 20 * std::log10(peak)) : FLOOR_DB;
	const qint64 now = QDateTime::currentMSecsSinceEpoch();
	const float was = m_db;
	const float held_was = m_held;
	if (!smooth) {
		m_db = db;
		m_held = FLOOR_DB;
	} else {
		const float fallen = m_last_ms < 0 ? FLOOR_DB : m_db - 24.0f * float(now - m_last_ms) / 1000.0f;
		m_db = std::max(db, std::max(FLOOR_DB, fallen));
		if (db >= m_held || now - m_held_ms > 1000) {
			m_held = db;
			m_held_ms = now;
		}
	}
	m_last_ms = now;
	/* A segment is 3 dB: only a change of one is painted. */
	if (int(std::floor((was - FLOOR_DB) / 3)) != int(std::floor((m_db - FLOOR_DB) / 3))
	    || int(std::floor((held_was - FLOOR_DB) / 3)) != int(std::floor((m_held - FLOOR_DB) / 3)))
		update();
}

void snurra_vu::paintEvent(QPaintEvent *) {
	const int segments = int(-FLOOR_DB / 3);
	const int lit = int(std::floor((m_db - FLOOR_DB) / 3));
	const int held = m_held > FLOOR_DB ? int(std::floor((m_held - FLOOR_DB) / 3)) : -1;
	if (lit <= 0 && held < 0) return;
	QPainter paint(this);
	const double step = double(m_across ? width() : height()) / segments;
	for (int segment = 0; segment < segments; ++segment) {
		const bool on = segment < lit;
		if (!on && segment != held - 1) continue;
		const float top_db = FLOOR_DB + 3.0f * float(segment + 1);
		QColor colour = top_db > -3 ? QColor(230, 40, 30) : top_db > -9 ? QColor(240, 170, 20) : QColor(40, 200, 60);
		colour.setAlpha(on ? 70 : 120);
		if (m_across) {
			paint.fillRect(QRectF(segment * step + 1, 1, step - 1, height() - 2), colour);
		} else {
			const double bottom = height() - segment * step;
			paint.fillRect(QRectF(1, bottom - step + 1, width() - 2, step - 1), colour);
		}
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
	m_meter_chosen = meter_cache();
	m_meter_timer = new QTimer(this);
	m_meter_timer->setInterval(33);
	connect(m_meter_timer, &QTimer::timeout, this, [this] {
		if (isVisible()) meter_tick();
	});
	if (meter_shown() == QLatin1String("full")) m_meter_timer->start();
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
		column->setContentsMargins(0, 0, 0, 0);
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
			small.setPointSizeF(small.pointSizeF() * 0.8);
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
		/* Made first, so everything after it is drawn over it. */
		one.meter = new snurra_vu(one.box);
		one.meter->setObjectName(QStringLiteral("snurra-vu-%1").arg(letter.toLower()));
		one.meter->setAccessibleName(tr("Deck %1 meter").arg(letter));
		one.high = dial(tr("HI"), tr("high"), KILL_STEP, 100);
		one.high_name = named;
		QLabel *mid_name = nullptr;
		one.mid = dial(tr("MID"), tr("mid"), KILL_STEP, 100);
		mid_name = named;
		one.low = dial(tr("LOW"), tr("low"), KILL_STEP, 100);
		/* The meter's choice, on what is behind and around it: a right
		 * click, or a finger held. */
		for (QLabel *label : { name, one.high_name, mid_name, named }) {
			label->setContextMenuPolicy(Qt::CustomContextMenu);
			snurra_menu_on_hold(label);
			connect(label, &QWidget::customContextMenuRequested, this, [this, label](const QPoint &at) { meter_menu(label, at); });
		}
		/* A DJ mixer's one-knob filter, under the EQ as Traktor's and
		 * Mixxx's: left a low pass, right a high pass, the middle none. */
		one.filter = dial(tr("FILTER"), tr("filter"), -100, 100);
		one.filter_name = named;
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
			menu.exec(m_strips[size_t(deck)].filter->mapToGlobal(at));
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
		/* A DJ fader, vertical and long, as a mixer's channel. */
		snurra_fader *fader = new snurra_fader(Qt::Vertical, one.box);
		fader->set_home(100);
		one.fader = fader;
		one.fader->setRange(0, 100);
		one.fader->setAccessibleName(tr("Deck %1 fader").arg(letter));
		one.fader->setMinimumHeight(size * 2);
		column->addWidget(one.fader, 1, Qt::AlignHCenter);
		one.cue = new QToolButton(one.box);
		one.cue->setText(tr("CUE"));
		one.cue->setCheckable(true);
		one.cue->setAccessibleName(tr("Deck %1 cue: the headphones here").arg(letter));
		column->addWidget(one.cue, 0, Qt::AlignHCenter);
		/* By hand: to the tile, whose own state is what is read back. */
		auto eq = [this, deck] {
			snurra_tile *tile = tile_of ? tile_of(deck) : nullptr;
			if (!tile) return;
			const strip &s = m_strips[size_t(deck)];
			tile->set_eq(db_of(s.low->value()), db_of(s.mid->value()), db_of(s.high->value()));
		};
		for (QDial *knob : { one.high, one.mid, one.low }) connect(knob, &QDial::valueChanged, this, eq);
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
	}
	name_colours();
	refresh();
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
			                               ? tr("Filter: left cuts the highs, right the lows; a double-click puts it back; a right-click for another effect")
			                               : tr("%1: more of it either way from the middle; a double-click puts it back; a right-click for another effect")
			                                         .arg(snurra_tile::colour_name(colour)));
	}
}

snurra_mixer::master_strip snurra_master_strip(QWidget *parent, snurra_engine *engine, bool row) {
	snurra_mixer::master_strip m_master;
	m_master.box = new QWidget(parent);
	m_master.box->setObjectName(QStringLiteral("snurra-master"));
	m_master.box->setAccessibleName(QObject::tr("Master"));
	/* A column on the decks' mixer; a row where it opens downward from a
	 * player's panel (the holder, 2026-11-25: "the player should extend
	 * its tiles with different stuff downwards"). */
	QBoxLayout *column = row ? static_cast<QBoxLayout *>(new QHBoxLayout(m_master.box)) : new QVBoxLayout(m_master.box);
	column->setContentsMargins(6, 0, 0, 0);
	column->setSpacing(row ? 6 : 0);
	QLabel *name = new QLabel(QObject::tr("MASTER"), m_master.box);
	QFont bold = name->font();
	bold.setBold(true);
	name->setFont(bold);
	name->setAlignment(Qt::AlignHCenter);
	column->addWidget(name);
	const int size = parent->fontMetrics().height() * 2;
	auto dial = [&](const QString &label, const QString &accessible, int from, int to, int home) {
		QLabel *text = new QLabel(label, m_master.box);
		QFont small = text->font();
		small.setPointSizeF(small.pointSizeF() * 0.8);
		text->setFont(small);
		text->setAlignment(Qt::AlignHCenter);
		QBoxLayout *pair = column;
		if (row) {
			pair = new QVBoxLayout;
			pair->setSpacing(0);
			column->addLayout(pair);
		}
		pair->addWidget(text);
		snurra_knob *knob = new snurra_knob(m_master.box);
		knob->setRange(from, to);
		knob->set_home(home);
		knob->setValue(home);
		knob->setFixedSize(size, size);
		knob->setNotchesVisible(true);
		knob->setAccessibleName(QObject::tr("Master %1").arg(accessible));
		pair->addWidget(knob, 0, Qt::AlignHCenter);
		return knob;
	};
	m_master.level = dial(QObject::tr("LEVEL"), QObject::tr("level"), 0, 100, 100);
	m_master.high = dial(QObject::tr("HI"), QObject::tr("high"), snurra_mixer::KILL_STEP, 100, 0);
	m_master.mid = dial(QObject::tr("MID"), QObject::tr("mid"), snurra_mixer::KILL_STEP, 100, 0);
	m_master.low = dial(QObject::tr("LOW"), QObject::tr("low"), snurra_mixer::KILL_STEP, 100, 0);
	m_master.limit = new QToolButton(m_master.box);
	m_master.limit->setText(QObject::tr("LIMIT"));
	m_master.limit->setCheckable(true);
	m_master.limit->setChecked(true);
	m_master.limit->setAccessibleName(QObject::tr("Master limiter"));
	m_master.limit->setToolTip(QObject::tr("The limiter: what would go over full scale is held under it"));
	column->addWidget(m_master.limit, 0, Qt::AlignHCenter);
	/* What goes out, its peak in dB from -48 to 0. */
	m_master.meter = new QProgressBar(m_master.box);
	m_master.meter->setOrientation(row ? Qt::Horizontal : Qt::Vertical);
	m_master.meter->setRange(-48, 0);
	m_master.meter->setValue(-48);
	m_master.meter->setTextVisible(false);
	m_master.meter->setAccessibleName(QObject::tr("Master peak"));
	if (row) {
		m_master.meter->setFixedHeight(parent->fontMetrics().height() / 2 + 2);
		column->addWidget(m_master.meter, 1, Qt::AlignVCenter);
	} else {
		m_master.meter->setFixedWidth(parent->fontMetrics().height() / 2 + 2);
		column->addWidget(m_master.meter, 1, Qt::AlignHCenter);
	}
	m_master.reduction = new QLabel(m_master.box);
	m_master.reduction->setAccessibleName(QObject::tr("Limiter's reduction"));
	m_master.reduction->setAlignment(Qt::AlignHCenter);
	column->addWidget(m_master.reduction);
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
	QObject::connect(m_master.limit, &QToolButton::toggled, m_master.box, [engine](bool on) {
		if (engine) engine->set_limiter(on);
	});
	return m_master;
}

QString snurra_meter_shown() {
	const QString &chosen = meter_cache();
	if (chosen == QLatin1String("light") || chosen == QLatin1String("off")) return chosen;
	return QStringLiteral("full");
}

QString snurra_mixer::meter_shown() const {
	return snurra_meter_shown();
}

void snurra_mixer::set_meter_mode(const QString &mode) {
	m_meter_chosen = mode == QLatin1String("full") || mode == QLatin1String("light") || mode == QLatin1String("off") ? mode : QString();
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	meter_cache() = m_meter_chosen;
	if (m_meter_chosen.isEmpty()) settings.remove(QStringLiteral("mixer/vu_meter"));
	else settings.setValue(QStringLiteral("mixer/vu_meter"), m_meter_chosen);
	if (meter_shown() == QLatin1String("full")) m_meter_timer->start();
	else m_meter_timer->stop();
	for (const strip &one : m_strips) one.meter->show_peak(0, false);
	refresh();
}

void snurra_mixer::meter_menu(QWidget *on, const QPoint &at) {
	QMenu menu(this);
	menu.setObjectName(QStringLiteral("snurra-meter-menu"));
	auto add = [&](const QString &name, const QString &mode) {
		QAction *one = menu.addAction(name);
		one->setCheckable(true);
		one->setChecked(m_meter_chosen == mode);
		connect(one, &QAction::triggered, this, [this, mode] { set_meter_mode(mode); });
	};
	add(tr("Meters: default (full)"), QString());
	add(tr("Meters full"), QStringLiteral("full"));
	add(tr("Meters light, for a slow machine"), QStringLiteral("light"));
	add(tr("Meters off"), QStringLiteral("off"));
	menu.exec(on->mapToGlobal(at));
}

/* Behind HI's name down to LOW's knob, the strip's whole width. */
void snurra_mixer::place_meter(const strip &one) {
	const QRect area(0, one.high_name->geometry().top(), one.box->width(), one.low->geometry().bottom() - one.high_name->geometry().top() + 1);
	if (one.meter->geometry() != area) one.meter->setGeometry(area);
}

void snurra_mixer::meter_tick() {
	for (size_t deck = 0; deck < m_strips.size(); ++deck) {
		snurra_tile *tile = tile_of ? tile_of(int(deck)) : nullptr;
		m_strips[deck].meter->show_peak(tile ? tile->deck()->take_peak() : 0.0f, true);
	}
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
	m_master.limit->blockSignals(true);
	m_master.limit->setChecked(m_engine->limiter());
	m_master.limit->blockSignals(false);
	const float peak = m_engine->take_master_peak();
	m_master.meter->setValue(peak > 0 ? std::clamp(int(std::lround(20 * std::log10(peak))), -48, 0) : -48);
	const float taken = m_engine->take_master_reduction();
	m_master.reduction->setText(taken < 0.999f ? QStringLiteral("%1").arg(20 * std::log10(taken), 0, 'f', 1) : QString());
}

void snurra_mixer::set_master(snurra_engine *engine) {
	m_engine = engine;
	if (m_master.box) return;
	m_master = snurra_master_strip(this, engine);
	m_row->addWidget(m_master.box);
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
}

int snurra_mixer::place_of(int deck) const {
	return deck >= 0 && deck < int(m_strips.size()) ? m_row->indexOf(m_strips[size_t(deck)].box) : -1;
}

void snurra_mixer::refresh() {
	if (master_open()) snurra_master_refresh(m_master, m_engine);
	for (size_t deck = 0; deck < m_strips.size(); ++deck) {
		const strip &one = m_strips[deck];
		snurra_tile *tile = tile_of ? tile_of(int(deck)) : nullptr;
		for (QWidget *control : { static_cast<QWidget *>(one.gain), static_cast<QWidget *>(one.high), static_cast<QWidget *>(one.mid),
		                          static_cast<QWidget *>(one.low), static_cast<QWidget *>(one.filter), static_cast<QWidget *>(one.fader) })
			control->setEnabled(tile != nullptr);
		one.cue->setEnabled(tile != nullptr && has_headphones && has_headphones());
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
		const QString meter = meter_shown();
		one.meter->setVisible(meter != QLatin1String("off"));
		if (meter != QLatin1String("off")) place_meter(one);
		if (tile) tile->deck()->set_metered(meter != QLatin1String("off"));
		if (meter == QLatin1String("light")) one.meter->show_peak(tile ? tile->deck()->take_peak() : 0.0f, false);
		if (!tile) continue;
		const snurra_tile_state state = tile->state();
		show(one.gain, int(std::lround(tile->gain_db())));
		show(one.low, step_of(state.eq.part[0]));
		show(one.mid, step_of(state.eq.part[1]));
		show(one.high, step_of(state.eq.part[2]));
		show(one.filter, int(std::lround(tile->filter() * 100)));
		show(one.fader, state.level);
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
	const int needed = int(m_strips.size()) * (fontMetrics().height() * 2 + 4) + 8 + 2 * 300;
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
