#include "snurra/fx_panel.h"
#include "snurra/tile.h"

#include <QComboBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QSettings>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include "snurra/controls.h"
#include "snurra/deck.h"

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
	}
	return QString();
}

const QString PADS_KEY = QStringLiteral("decks/effect_pads");

const QList<QPair<QString, float>> BEATS{ { QStringLiteral("1/16"), 0.0625f }, { QStringLiteral("1/8"), 0.125f },
	                                  { QStringLiteral("1/4"), 0.25f },    { QStringLiteral("1/2"), 0.5f },
	                                  { QStringLiteral("1"), 1.0f },       { QStringLiteral("2"), 2.0f },
	                                  { QStringLiteral("4"), 4.0f },       { QStringLiteral("8"), 8.0f } };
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
	m_kind = new QComboBox(this);
	m_kind->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	m_kind->setMinimumContentsLength(4);
	m_kind->setAccessibleName(tr("Effect"));
	m_kind->setToolTip(tr("The effect, after the deck's fader as a DJ mixer's beat effects"));
	for (int k = 1; k < snurra_fx::KINDS; ++k) {
		const snurra_fx::kind_t kind = snurra_fx::kind_t(k);
		/* Roll, brake and backspin are the pads' below. */
		if (snurra_fx::replaces(kind)) continue;
		m_kind->addItem(label_of(kind), k);
	}
	m_on = new QToolButton(this);
	m_on->setText(title.isEmpty() ? tr("FX") : title);
	m_on->setAccessibleName(tr("Effect on"));
	m_on->setToolTip(tr("The effect on or off; an echo or a reverb rings on when it is turned off"));
	m_on->setCheckable(true);
	m_amount = new snurra_knob(this);
	m_amount->setAccessibleName(tr("Effect amount"));
	m_amount->setToolTip(tr("How much of the effect: dry to wet, or its level"));
	m_amount->setRange(0, 100);
	m_amount->setValue(50);
	m_amount->set_home(50);
	m_param = new snurra_knob(this);
	m_param->setAccessibleName(tr("Effect knob"));
	m_param->setToolTip(tr("The effect's own knob: how long an echo rings, a room's size, a gate's opening, ..."));
	m_param->setRange(0, 100);
	m_param->setValue(50);
	m_param->set_home(50);
	for (snurra_knob *knob : { m_amount, m_param }) knob->setFixedSize(line * 2, line * 2);
	m_beats = new QComboBox(this);
	m_beats->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	m_beats->setMinimumContentsLength(3);
	m_beats->setAccessibleName(tr("Effect beats"));
	m_beats->setToolTip(tr("Its time in beats: an echo's, a sweep's, a gate's step"));
	for (const auto &beats : BEATS) m_beats->addItem(beats.first, beats.second);
	m_beats->setCurrentIndex(4);   /* a beat */
	m_open = new QToolButton(this);
	m_open->setText(tr("pads"));
	m_open->setAccessibleName(tr("Effect pads"));
	m_open->setToolTip(tr("The pads shown or folded away: rolls, reverse, gate, brake, backspin, echo out and drums"));
	m_open->setCheckable(true);
	m_unit_row = { m_on, m_kind, m_amount, m_param, m_beats, m_open };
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
	for (int b = 0; b <= 4; ++b) {
		const QString fraction = BEATS[b].first;
		const float beats = BEATS[b].second;
		QToolButton *roll = pad(fraction, tr("Roll %1").arg(fraction),
		                        tr("Held, the last %1 of a beat again and again; the track plays on underneath").arg(fraction));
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

	/* An RMX-1000's drum pads, each a hit as it is pressed. */
	QLabel *drum_word = new QLabel(tr("drum"), m_pads);
	drum_word->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
	m_drum_row << drum_word;
	const QList<QPair<snurra_fx::hit_t, QString>> hits{ { snurra_fx::kick, tr("Kick") },
		                                            { snurra_fx::snare, tr("Snare") },
		                                            { snurra_fx::clap, tr("Clap") },
		                                            { snurra_fx::hat, tr("Hat") } };
	for (const auto &one : hits) {
		QToolButton *drum = new QToolButton(m_pads);
		drum->setText(one.second.toLower());
		drum->setAccessibleName(one.second);
		drum->setToolTip(tr("A %1, as a drum machine's pad").arg(one.second.toLower()));
		drum->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
		drum->setMinimumWidth(1);
		const snurra_fx::hit_t sound = one.first;
		connect(drum, &QToolButton::pressed, this, [this, sound] {
			if (m_unit) m_unit(1).hit(sound);
		});
		m_drum_row << drum;
	}
	arrange();

	m_release_end = new QTimer(this);
	m_release_end->setSingleShot(true);

	connect(m_kind, &QComboBox::currentIndexChanged, this, &snurra_fx_panel::apply);
	connect(m_on, &QToolButton::toggled, this, &snurra_fx_panel::apply);
	connect(m_amount, &QDial::valueChanged, this, &snurra_fx_panel::apply);
	connect(m_param, &QDial::valueChanged, this, &snurra_fx_panel::apply);
	connect(m_beats, &QComboBox::currentIndexChanged, this, &snurra_fx_panel::apply);
}

/* Its controls laid out, for a desk or for a finger. */
void snurra_fx_panel::arrange() {
	delete m_pads->layout();
	while (QLayoutItem *item = m_rows->takeAt(0)) {
		if (QLayout *inner = item->layout())
			while (QLayoutItem *one = inner->takeAt(0)) delete one;
		delete item;
	}
	auto row_of = [this](const QList<QWidget *> &widgets, QWidget *widest) {
		QHBoxLayout *row = new QHBoxLayout;
		row->setSpacing(m_touch ? 6 : 4);
		for (QWidget *one : widgets) row->addWidget(one, one == widest ? 1 : 0);
		m_rows->addLayout(row);
	};
	if (m_touch && !m_wide) {
		row_of({ m_on, m_kind }, m_kind);
		row_of({ m_amount, m_param, m_beats }, m_beats);
	} else {
		row_of(m_unit_row, m_kind);
	}
	m_rows->addWidget(m_pads);
	QGridLayout *pads = new QGridLayout(m_pads);
	pads->setContentsMargins(0, 0, 0, 0);
	pads->setSpacing(2);
	int row = 0;
	for (const QList<QWidget *> &line : { m_roll_row, m_drum_row }) {
		if (!m_touch) {
			QHBoxLayout *one = new QHBoxLayout;
			one->setSpacing(2);
			for (QWidget *pad : line) one->addWidget(pad);
			pads->addLayout(one, row++, 0);
			continue;
		}
		/* The row's own word left out: the pads say it. */
		const int across = m_wide ? 10 : 5;
		for (int i = 1; i < line.size(); ++i) pads->addWidget(line[i], row + (i - 1) / across, (i - 1) % across);
		row += (int(line.size()) - 2) / across + 1;
		for (int i = 0; i < across; ++i) pads->setColumnStretch(i, 1);
	}
	const int high = m_touch ? snurra_tile::TOUCH : 0;
	for (const QList<QWidget *> &line : { m_unit_row, m_roll_row, m_drum_row })
		for (QWidget *one : line) {
			if (qobject_cast<QToolButton *>(one) || qobject_cast<QComboBox *>(one)) one->setMinimumHeight(high);
			if (line != m_unit_row && qobject_cast<QToolButton *>(one))
				one->setSizePolicy(m_touch ? QSizePolicy::Ignored : QSizePolicy::Preferred, QSizePolicy::Fixed);
			/* Five to half a phone, ten to it on its side: words a little smaller,
			 * or they are cut ("s...e"). */
			if (line != m_unit_row) {
				QFont words = font();
				if (m_touch) words.setPointSizeF(words.pointSizeF() * 0.82);
				one->setFont(words);
			}
		}
	const int knob = m_touch ? snurra_tile::TOUCH : fontMetrics().height() * 2;
	for (snurra_knob *one : { m_amount, m_param }) one->setFixedSize(knob, knob);
	for (const QList<QWidget *> &line : { m_roll_row, m_drum_row })
		if (!line.isEmpty()) line.first()->setVisible(!m_touch);
	m_open->setVisible(!m_touch);
}

void snurra_fx_panel::set_touch(bool touch, bool wide) {
	if (touch == m_touch && wide == m_wide) return;
	m_touch = touch;
	m_wide = wide;
	arrange();
	show_pads(m_open->isChecked());
	/* Reckoned now, hidden or not: shown later, it would ask for the old
	 * arrangement's height first. */
	for (QLayout *one : { m_pads->layout(), layout() }) {
		one->invalidate();
		one->activate();
	}
	updateGeometry();
}

void snurra_fx_panel::show_pads(bool shown) {
	m_open->setChecked(shown);
	m_pads->setVisible(shown || m_touch);
}

bool snurra_fx_panel::pads_shown() const {
	return !m_pads->isHidden();
}

void snurra_fx_panel::bind(snurra_deck *deck) {
	if (deck) bind([deck](int unit) -> snurra_fx & { return deck->fx(unit); }, [deck] { return deck->has_fx(); });
	else bind(nullptr, nullptr);
}

void snurra_fx_panel::bind(std::function<snurra_fx &(int unit)> unit, std::function<bool()> made) {
	m_release_end->stop();
	m_release_end->disconnect();
	m_unit = std::move(unit);
	m_made = std::move(made);
	++m_binding;
	apply();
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
	fx.set_on(m_on->isChecked());
}

void snurra_fx_panel::hold(snurra_fx::kind_t kind, float beats, bool on) {
	if (!m_unit) return;
	m_release_end->stop();
	snurra_fx &pads = m_unit(1);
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
