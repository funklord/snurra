#include "snurra/mixer.h"
#include "snurra/controls.h"

#include "snurra/deck_waves.h"
#include "snurra/eq.h"
#include "snurra/tile.h"
#include "snurra/engine.h"
#include "snurra/deck.h"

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
/* Read once, then as set: a tile asks ten times a second. Kept as
 * mixer/spectrum; a choice made of the level meter it replaced
 * (mixer/vu_meter, 2026-12-11) was a choice about the same cost, and is
 * taken until one is made again. */
QString &spectrum_cache() {
	static QString chosen = [] {
		QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
		if (settings.contains(QStringLiteral("mixer/spectrum"))) return settings.value(QStringLiteral("mixer/spectrum")).toString();
		return settings.value(QStringLiteral("mixer/vu_meter")).toString();
	}();
	return chosen;
}

/* An FFT in place, radix 2; `n` a power of two. */
void fft(std::vector<std::complex<float>> &a) {
	const size_t n = a.size();
	for (size_t i = 1, j = 0; i < n; ++i) {
		size_t bit = n >> 1;
		for (; j & bit; bit >>= 1) j ^= bit;
		j ^= bit;
		if (i < j) std::swap(a[i], a[j]);
	}
	for (size_t len = 2; len <= n; len <<= 1) {
		const double turn = -2 * M_PI / double(len);
		const std::complex<float> step(float(std::cos(turn)), float(std::sin(turn)));
		for (size_t i = 0; i < n; i += len) {
			std::complex<float> w(1, 0);
			for (size_t k = 0; k < len / 2; ++k) {
				const std::complex<float> u = a[i + k], v = a[i + k + len / 2] * w;
				a[i + k] = u + v;
				a[i + k + len / 2] = u - v;
				w *= step;
			}
		}
	}
}

constexpr int BAR = 4;   /* px a bar, gap included */
}

snurra_spectrum::snurra_spectrum(QWidget *parent) : QWidget(parent) {
	setAttribute(Qt::WA_TransparentForMouseEvents);
	setFocusPolicy(Qt::NoFocus);
}

double snurra_spectrum::fraction_of(double hz) const {
	if (m_across) return snurra_eq_fraction_of(hz);
	/* A third each: LOW to 250 Hz, MID to 4 kHz, HI to 20 kHz. */
	hz = std::clamp(hz, 20.0, 20000.0);
	if (hz < 250) return std::log(hz / 20) / std::log(250.0 / 20) / 3;
	if (hz < 4000) return (1 + std::log(hz / 250) / std::log(4000.0 / 250)) / 3;
	return (2 + std::log(hz / 4000) / std::log(20000.0 / 4000)) / 3;
}

double snurra_spectrum::hz_at(double fraction) const {
	if (m_across) return snurra_eq_hz_at(fraction);
	fraction = std::clamp(fraction, 0.0, 1.0) * 3;
	if (fraction < 1) return 20 * std::pow(250.0 / 20, fraction);
	if (fraction < 2) return 250 * std::pow(4000.0 / 250, fraction - 1);
	return 4000 * std::pow(20000.0 / 4000, fraction - 2);
}

void snurra_spectrum::show_deck(const snurra_deck *deck, bool smooth) {
	const int bars = std::max(1, (m_across ? width() : height()) / BAR);
	std::vector<float> now(size_t(bars), FLOOR_DB);
	/* What the deck kept since the last look; nothing new is silence. */
	constexpr int N = snurra_deck::SCOPE;
	static thread_local std::vector<float> frames(N);
	const uint32_t at = deck ? deck->scope(frames.data(), N) : m_last_at;
	if (deck && at != m_last_at) {
		std::vector<std::complex<float>> bins(N);
		for (int i = 0; i < N; ++i) bins[size_t(i)] = frames[size_t(i)] * float(0.5 - 0.5 * std::cos(2 * M_PI * i / (N - 1)));
		fft(bins);
		const double rate = deck->rate() > 0 ? deck->rate() : 48000;
		for (int bar = 0; bar < bars; ++bar) {
			const double from = hz_at(double(bar) / bars), to = hz_at(double(bar + 1) / bars);
			/* The loudest bin in its stretch, or the nearest where the
			 * stretch is narrower than a bin. */
			int first = int(std::floor(from * N / rate)), last = int(std::ceil(to * N / rate));
			first = std::clamp(first, 1, N / 2 - 1);
			last = std::clamp(last, first, N / 2 - 1);
			float most = 0;
			for (int k = first; k <= last; ++k) most = std::max(most, std::abs(bins[size_t(k)]));
			/* A full-scale sine under a Hann window: N / 4. */
			const float db = most > 0 ? 20 * std::log10(most * 4 / N) : FLOOR_DB;
			now[size_t(bar)] = std::clamp(db, FLOOR_DB, 0.0f);
		}
	}
	m_last_at = at;
	const qint64 ms = QDateTime::currentMSecsSinceEpoch();
	const float fall = smooth && m_last_ms >= 0 ? 40.0f * float(ms - m_last_ms) / 1000.0f : 1000.0f;
	m_last_ms = ms;
	if (m_shown.size() != now.size()) m_shown.assign(now.size(), FLOOR_DB);
	bool moved = false;
	for (size_t bar = 0; bar < now.size(); ++bar) {
		const float shown = std::max(now[bar], m_shown[bar] - fall);
		moved = moved || std::abs(shown - m_shown[bar]) > 0.5f;
		m_shown[bar] = shown;
	}
	if (moved) update();
}

float snurra_spectrum::level_at(double hz) const {
	if (m_shown.empty()) return FLOOR_DB;
	const int bar = std::clamp(int(fraction_of(hz) * double(m_shown.size())), 0, int(m_shown.size()) - 1);
	return m_shown[size_t(bar)];
}

void snurra_spectrum::paintEvent(QPaintEvent *) {
	if (m_shown.empty()) return;
	QPainter paint(this);
	QColor colour = palette().color(QPalette::Highlight);
	colour.setAlpha(80);
	const int bars = int(m_shown.size());
	const int along = m_across ? width() : height(), deep = m_across ? height() : width();
	for (int bar = 0; bar < bars; ++bar) {
		const float db = m_shown[size_t(bar)];
		if (db <= FLOOR_DB) continue;
		const double reach = double(deep) * double(db - FLOOR_DB) / double(-FLOOR_DB);
		const double start = double(bar) * along / bars;
		const double size = std::max(1.0, double(along) / bars - 1);
		if (m_across) paint.fillRect(QRectF(start, height() - reach, size, reach), colour);
		else paint.fillRect(QRectF(0, height() - start - size, reach, size), colour);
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
	m_spectrum_chosen = spectrum_cache();
	m_spectrum_timer = new QTimer(this);
	m_spectrum_timer->setInterval(33);
	connect(m_spectrum_timer, &QTimer::timeout, this, [this] {
		if (isVisible()) spectrum_tick();
	});
	if (spectrum_shown() == QLatin1String("full")) m_spectrum_timer->start();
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
		/* Made first, so everything after it is drawn over it. */
		one.spectrum = new snurra_spectrum(one.box);
		one.spectrum->setObjectName(QStringLiteral("snurra-spectrum-%1").arg(letter.toLower()));
		one.spectrum->setAccessibleName(tr("Deck %1 spectrum").arg(letter));
		one.high = dial(tr("HI"), tr("high"), KILL_STEP, 100);
		one.high_name = named;
		QLabel *mid_name = nullptr;
		one.mid = dial(tr("MID"), tr("mid"), KILL_STEP, 100);
		mid_name = named;
		one.low = dial(tr("LOW"), tr("low"), KILL_STEP, 100);
		/* The spectrum's choice, on what is behind and around it: a right
		 * click, or a finger held. */
		for (QLabel *label : { name, one.high_name, mid_name, named }) {
			label->setContextMenuPolicy(Qt::CustomContextMenu);
			snurra_menu_on_hold(label);
			connect(label, &QWidget::customContextMenuRequested, this, [this, label](const QPoint &at) { spectrum_menu(label, at); });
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
		snurra_scale_font(small, 0.8);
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

QString snurra_spectrum_shown() {
	const QString &chosen = spectrum_cache();
	if (chosen == QLatin1String("light") || chosen == QLatin1String("off")) return chosen;
	return QStringLiteral("full");
}

QString snurra_mixer::spectrum_shown() const {
	return snurra_spectrum_shown();
}

void snurra_mixer::set_spectrum_mode(const QString &mode) {
	m_spectrum_chosen = mode == QLatin1String("full") || mode == QLatin1String("light") || mode == QLatin1String("off") ? mode : QString();
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	spectrum_cache() = m_spectrum_chosen;
	settings.remove(QStringLiteral("mixer/vu_meter"));
	if (m_spectrum_chosen.isEmpty()) settings.remove(QStringLiteral("mixer/spectrum"));
	else settings.setValue(QStringLiteral("mixer/spectrum"), m_spectrum_chosen);
	if (spectrum_shown() == QLatin1String("full")) m_spectrum_timer->start();
	else m_spectrum_timer->stop();
	for (const strip &one : m_strips) one.spectrum->show_deck(nullptr, false);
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
	menu.exec(on->mapToGlobal(at));
}

/* Behind HI's name down to LOW's knob, the strip's whole width. */
void snurra_mixer::place_spectrum(const strip &one) {
	const QRect area(0, one.high_name->geometry().top(), one.box->width(), one.low->geometry().bottom() - one.high_name->geometry().top() + 1);
	if (one.spectrum->geometry() != area) one.spectrum->setGeometry(area);
}

void snurra_mixer::spectrum_tick() {
	for (size_t deck = 0; deck < m_strips.size(); ++deck) {
		snurra_tile *tile = tile_of ? tile_of(int(deck)) : nullptr;
		m_strips[deck].spectrum->show_deck(tile ? tile->deck() : nullptr, true);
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
		const QString shown = spectrum_shown();
		one.spectrum->setVisible(shown != QLatin1String("off"));
		if (shown != QLatin1String("off")) place_spectrum(one);
		if (tile) tile->deck()->set_metered(shown != QLatin1String("off"));
		if (shown == QLatin1String("light")) one.spectrum->show_deck(tile ? tile->deck() : nullptr, false);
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
