/*
 * Sound coming in, on screen (input_panel.h).
 */
#include "snurra/input_panel.h"

#include <QCoreApplication>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLoggingCategory>
#include <QPointer>
#include <QProgressBar>
#include <QSettings>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#if QT_CONFIG(permissions)
#include <QPermissions>
#endif

#include <algorithm>
#include <cmath>

#include "snurra/beats.h"
#include "snurra/clock.h"
#include "snurra/own_sound.h"
#include "snurra/controls.h"
#include "snurra/eq_knobs.h"
#include "snurra/source.h"
#ifdef CONFIG_SNURRA_FX
#include "snurra/fx.h"
#endif
#include "snurra/tile.h"

Q_LOGGING_CATEGORY(input_panel_log, "snurra.input.panel", QtInfoMsg)

namespace {
QSettings settings() { return QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")); }
QString key_of(const char *key) { return QStringLiteral("input/") + QLatin1String(key); }

/* The knobs, each with its reach and where it rests. The gain is before
 * all that listens; the rest is of what is heard, but the offset: how much
 * later the room hears it than it comes in, for a long cable's other end. */
struct kind_t {
	const char *key, *caption, *says;
	int least, most, home;
};
const kind_t KNOBS[] = {
	{ "gain_db", QT_TRANSLATE_NOOP("snurra_input_panel", "GAIN"), QT_TRANSLATE_NOOP("snurra_input_panel", "How much it is turned up before anything hears it, in dB"), -24, 36, 0 },
	{ "level", QT_TRANSLATE_NOOP("snurra_input_panel", "LEVEL"), QT_TRANSLATE_NOOP("snurra_input_panel", "How loud it is in the mix"), 0, 100, 80 },
	{ "eq_high", QT_TRANSLATE_NOOP("snurra_input_panel", "HI"), QT_TRANSLATE_NOOP("snurra_input_panel", "Its treble in the mix; all the way down, none"), -100, 100, 0 },
	{ "eq_mid", QT_TRANSLATE_NOOP("snurra_input_panel", "MID"), QT_TRANSLATE_NOOP("snurra_input_panel", "Its middle in the mix; all the way down, none"), -100, 100, 0 },
	{ "eq_low", QT_TRANSLATE_NOOP("snurra_input_panel", "LOW"), QT_TRANSLATE_NOOP("snurra_input_panel", "Its bass in the mix; all the way down, none"), -100, 100, 0 },
	{ "echo", QT_TRANSLATE_NOOP("snurra_input_panel", "ECHO"), QT_TRANSLATE_NOOP("snurra_input_panel", "An echo on it, in time with what plays"), 0, 100, 0 },
	{ "talkover_db", QT_TRANSLATE_NOOP("snurra_input_panel", "TALKOVER"), QT_TRANSLATE_NOOP("snurra_input_panel", "How far the music goes down while somebody speaks into it, in dB"), 0, 24, 0 },
	{ "offset_ms", QT_TRANSLATE_NOOP("snurra_input_panel", "OFFSET"), QT_TRANSLATE_NOOP("snurra_input_panel", "How much later its beat is heard in the room than it comes in, in milliseconds: turned until what keeps to it is on it"), -200, 200, 0 },
};
constexpr int TICK_MS = 100;
}

snurra_input_panel::snurra_input_panel(std::function<std::shared_ptr<snurra_engine>()> engine, std::function<snurra_engine *()> phones, QWidget *parent)
        : QWidget(parent), m_engine_of(std::move(engine)), m_phones_of(std::move(phones)) {
	setObjectName(QStringLiteral("snurra-input"));
	auto *column = new QVBoxLayout(this);
	column->setContentsMargins(4, 4, 4, 4);
	column->setSpacing(4);

	auto *first = new QHBoxLayout;
	m_from = new snurra_choice(this);
	m_from->setObjectName(QStringLiteral("snurra-input-from"));
	m_from->setAccessibleName(tr("Input"));
	m_from->setToolTip(tr("Where the sound comes in: a microphone, a line input, or what this computer's other programs play"));
	m_from->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	m_from->setMinimumContentsLength(10);
	first->addWidget(m_from, 2);
	m_side = new snurra_choice(this);
	m_side->setObjectName(QStringLiteral("snurra-input-side"));
	m_side->setAccessibleName(tr("Input's sides"));
	m_side->setToolTip(tr("Both sides as they come, or one of them in both: a microphone plugged into one side of a line input"));
	m_side->addItem(tr("Stereo"));
	m_side->addItem(tr("Left"));
	m_side->addItem(tr("Right"));
	m_side->setCurrentIndex(std::clamp(settings().value(key_of("side"), 0).toInt(), 0, 2));
	first->addWidget(m_side);
	column->addLayout(first);

	auto *second = new QHBoxLayout;
	auto toggle = [this, second](const QString &name, const QString &text, const QString &accessible, const QString &says) {
		auto *one = new QToolButton(this);
		one->setObjectName(name);
		one->setText(text);
		one->setAccessibleName(accessible);
		one->setToolTip(says);
		one->setCheckable(true);
		one->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		snurra_show_on(one);
		second->addWidget(one);
		return one;
	};
	m_listen = toggle(QStringLiteral("snurra-input-listen"), tr("LISTEN"), tr("Listen to the input"),
	                  tr("The input opened and listened to: its beat and key found, its name where it is a tune of yours scanned in full, the followers and the rating taking it where no deck plays. It is not heard until HEAR is on"));
	m_hear = toggle(QStringLiteral("snurra-input-hear"), tr("HEAR"), tr("Hear the input"),
	                tr("The input in the mix, with its level, EQ and echo. A microphone near the speakers will howl"));
	m_phone = toggle(QStringLiteral("snurra-input-cue"), tr("CUE"), tr("The input in the headphones"), tr("The input in your headphones, whether or not it is in the mix"));
	m_lock = toggle(QStringLiteral("snurra-input-lock"), tr("SYNC DECKS"), tr("The decks keep to the input"),
	                tr("Every deck that plays is kept on the input's beat, its tempo and its place in it, for as long as this is on -- whether the input is heard or not"));
	column->addLayout(second);

	m_meter = new QProgressBar(this);
	m_meter->setObjectName(QStringLiteral("snurra-input-meter"));
	m_meter->setAccessibleName(tr("Input's level"));
	m_meter->setToolTip(tr("How loud it comes in, from -60 dB; near the end it is too loud, and its source or GAIN is to go down"));
	m_meter->setRange(0, 60);
	m_meter->setTextVisible(false);
	m_meter->setFixedHeight(std::max(6, fontMetrics().height() / 2));
	column->addWidget(m_meter);
	m_said = new QLabel(this);
	m_said->setObjectName(QStringLiteral("snurra-input-said"));
	m_said->setTextFormat(Qt::PlainText);
	m_said->setWordWrap(true);
	m_said->setMinimumHeight(fontMetrics().height());
	auto *line = new QHBoxLayout;
	line->addWidget(m_said, 1);
	m_show = new QToolButton(this);
	m_show->setObjectName(QStringLiteral("snurra-input-show"));
	m_show->setText(tr("SHOW"));
	m_show->setAccessibleName(tr("Show the tune heard in the browser"));
	m_show->setToolTip(tr("The tune it is, chosen in the browser: to be loaded, or played on from"));
	m_show->hide();
	connect(m_show, &QToolButton::clicked, this, [this] {
		if (!m_tune.isEmpty()) emit tune_asked(m_tune);
	});
	line->addWidget(m_show);
	column->addLayout(line);

	m_knob_grid = new QGridLayout;
	m_knob_grid->setSpacing(2);
	for (const kind_t &kind : KNOBS) {
#ifndef CONFIG_SNURRA_FX
		if (qstrcmp(kind.key, "echo") == 0) continue;
#endif
		knob_t one{ kind.key };
		one.name = new QLabel(tr(kind.caption), this);
		QFont small = font();
		snurra_scale_font(small, 0.75);
		one.name->setFont(small);
		one.name->setAlignment(Qt::AlignCenter);
		one.knob = new snurra_knob(this);
		one.knob->setObjectName(QStringLiteral("snurra-input-") + QString::fromLatin1(kind.key).replace(QLatin1Char('_'), QLatin1Char('-')));
		one.knob->setAccessibleName(tr("Input %1").arg(tr(kind.caption)));
		one.knob->setToolTip(tr(kind.says));
		one.knob->setRange(kind.least, kind.most);
		one.knob->set_home(kind.home);
		/* Said in its unit: dB, milliseconds, else a share. */
		const QByteArray key(kind.key);
		if (key.endsWith("_db")) snurra_say_db(one.knob);
		else if (key.endsWith("_ms")) snurra_say_value(one.knob, [](int ms) { return tr("%1 ms").arg(ms); });
		else if (kind.least < 0) snurra_say_value(one.knob, [](int value) { return tr("%1 %").arg(value > 0 ? QStringLiteral("+%1").arg(value) : QString::number(value)); });
		else snurra_say_percent(one.knob);
		one.knob->setValue(std::clamp(settings().value(key_of(kind.key), kind.home).toInt(), kind.least, kind.most));
		one.knob->setFixedSize(36, 36);
		/* Back where it rests follows the build again: nothing kept. */
		connect(one.knob, &QDial::valueChanged, this, [this, key = kind.key, home = kind.home](int value) {
			QSettings kept = settings();
			if (value == home) kept.remove(key_of(key));
			else kept.setValue(key_of(key), value);
			tell();
		});
		m_knobs.push_back(one);
	}
	column->addLayout(m_knob_grid);
	column->addStretch(1);

	connect(m_listen, &QToolButton::clicked, this, [this](bool on) { set_listening(on); });
	connect(m_hear, &QToolButton::toggled, this, [this] { tell(); });
	connect(m_phone, &QToolButton::toggled, this, [this] { tell(); });
	connect(m_lock, &QToolButton::toggled, this, [this](bool on) {
		qCInfo(input_panel_log, on ? "the decks keep to the input" : "the decks are left as they are");
		if (on && !listening()) set_listening(true);
	});
	connect(m_side, &QComboBox::activated, this, [this](int side) {
		QSettings kept = settings();
		if (side == 0) kept.remove(key_of("side"));
		else kept.setValue(key_of("side"), side);
		tell();
	});
	connect(m_from, &QComboBox::activated, this, [this] {
		/* The default is followed, not kept as whatever it is today. */
		QSettings kept = settings();
		if (m_from->currentIndex() == 0) kept.remove(key_of("from"));
		else kept.setValue(key_of("from"), spec());
		if (!m_wanted) return;
		close();
		open();
	});
	m_timer = new QTimer(this);
	m_timer->setInterval(TICK_MS);
	connect(m_timer, &QTimer::timeout, this, &snurra_input_panel::tick);
	fill_choices();
	arrange();
	tell();
	say(QString());
}

snurra_input_panel::~snurra_input_panel() { close(); }

/* What there is now; the one chosen kept in the list though it is not
 * plugged in, so that choosing is not undone by a cable. */
void snurra_input_panel::fill_choices() {
	const QString chosen = settings().value(key_of("from")).toString();
	const QSignalBlocker quiet(m_from);
	m_from->clear();
	const QList<snurra_capture_device> all = snurra_capture_devices();
	for (const snurra_capture_device &one : all) {
		/* The first is the default, whatever its name is today. */
		m_from->addItem(one.name, m_from->count() == 0 ? QString() : one.spec);
		if (!chosen.isEmpty() && one.spec == chosen) m_from->setCurrentIndex(m_from->count() - 1);
	}
	if (!chosen.isEmpty() && m_from->currentData().toString() != chosen) {
		m_from->addItem(tr("%1 (not there)").arg(chosen), chosen);
		m_from->setCurrentIndex(m_from->count() - 1);
	}
}

QString snurra_input_panel::spec() const {
	const QString chosen = m_from->currentData().toString();
	return chosen.isEmpty() ? snurra_capture_default() : chosen;
}

bool snurra_input_panel::plays_itself() const { return spec().startsWith(QLatin1String("system")); }

void snurra_input_panel::set_listening(bool on) {
	m_wanted = on;
	m_listen->setChecked(on);
	if (!on) {
		close();
		say(QString());
		return;
	}
#if QT_CONFIG(permissions)
	/* Android asks, the first time; a desktop has it already. */
	const QMicrophonePermission microphone;
	if (!plays_itself() && !spec().startsWith(QLatin1String("file:"))) {
		const Qt::PermissionStatus held = qApp->checkPermission(microphone);
		if (held == Qt::PermissionStatus::Undetermined) {
			say(tr("Waiting for leave to use the microphone"));
			qApp->requestPermission(microphone, this, [this](const QPermission &answer) {
				qCInfo(input_panel_log, "the microphone was %s", answer.status() == Qt::PermissionStatus::Granted ? "granted" : "refused");
				if (m_wanted && !m_input) set_listening(true);
			});
			return;
		}
		if (held == Qt::PermissionStatus::Denied) {
			m_wanted = false;
			m_listen->setChecked(false);
			m_lock->setChecked(false);
			say(tr("The microphone is not snurra's to use: allow it in the system's settings for snurra, under Permissions"));
			return;
		}
	}
#endif
	open();
}

void snurra_input_panel::open() {
	if (m_input) return;
	QString why;
	m_input = snurra_live_input::open(spec(), &why);
	m_lost_ticks = 0;
	if (!m_input) {
		m_wanted = false;
		m_listen->setChecked(false);
		m_lock->setChecked(false);
		say(tr("It does not open: %1").arg(why));
		fill_choices();
		return;
	}
	begin();
	m_timer->start();
	say(tr("Listening"));
	tell();
	emit changed();
}

/* An input just opened. What the computer plays has what snurra plays in
 * it, which is not what the decks are to keep to. */
void snurra_input_panel::begin() {
	m_ticks = 0;
	m_came = 0;
	m_dry = false;
	if (!plays_itself()) return;
	if (const std::shared_ptr<snurra_engine> engine = m_engine_of()) m_input->take_out(std::shared_ptr<snurra_own_sound>(engine, &engine->own_sound()));
}

void snurra_input_panel::leave(snurra_engine *&engine, snurra_input_channel *&channel) {
	if (engine && channel) {
		channel->set_on(false);
		/* Its fade and its echo's tail first. */
		engine->remove_generator(channel, snurra_clock_us() + 2000000);
	}
	channel = nullptr;
	engine = nullptr;
}

void snurra_input_panel::close() {
	m_timer->stop();
	leave(m_engine, m_channel);
	leave(m_phones, m_cue);
	m_meter->setValue(0);
	name(QString());
	m_named.clear();
	if (!m_input) return;
	m_input.reset();
	emit changed();
}

void snurra_input_panel::leave_phones() { leave(m_phones, m_cue); }

bool snurra_input_panel::heard() const { return m_input && m_hear->isChecked() && !plays_itself(); }
bool snurra_input_panel::leads_decks() const { return m_input && m_lock->isChecked(); }

int snurra_input_panel::value(const char *key) const {
	for (const knob_t &one : m_knobs)
		if (qstrcmp(one.key, key) == 0) return one.knob->value();
	return 0;
}

snurra_input_channel *snurra_input_panel::channel_in(snurra_engine *engine) {
	if (!engine) return nullptr;
	auto made = std::make_unique<snurra_input_channel>(m_input);
	snurra_input_channel *channel = made.get();
	if (!engine->add_generator(std::move(made))) {
		qCWarning(input_panel_log, "the mix has no room for the input");
		return nullptr;
	}
	return channel;
}

/* Every choice to what it is a choice of. */
void snurra_input_panel::tell() {
	/* What the computer plays is heard already: in the mix it would come
	 * in again, round and round. */
	const bool own = plays_itself();
	m_hear->setEnabled(!own);
	m_phone->setEnabled(!own);
	m_phone->setVisible(m_phones_of && m_phones_of());
	if (!m_input) return;
	m_input->set_gain_db(float(value("gain_db")));
	m_input->set_side(snurra_live_input::side_t(m_side->currentIndex()));
	if (heard() && !m_channel && (m_engine = m_engine_of().get())) m_channel = channel_in(m_engine);
	const bool cued = m_phone->isChecked() && !own && m_phones_of;
	if (cued && !m_cue && (m_phones = m_phones_of())) m_cue = channel_in(m_phones);
	if (m_cue) m_cue->set_on(cued);
	if (!m_channel) return;
	const float level = float(value("level")) / 100;
	m_channel->set_level(level * level * 1.5625f);   /* 80, where it rests, as it came */
	snurra_eq eq;
	eq.set_part(0, snurra_eq_knobs::db_of(value("eq_low")));
	eq.set_part(1, snurra_eq_knobs::db_of(value("eq_mid")));
	eq.set_part(2, snurra_eq_knobs::db_of(value("eq_high")));
	m_channel->set_eq(eq);
	m_channel->set_talkover_db(float(value("talkover_db")));
#ifdef CONFIG_SNURRA_FX
	const int echo = value("echo");
	if (echo > 0 || m_channel->has_fx()) {
		snurra_fx &unit = m_channel->fx(0, m_engine->rate());
		unit.set_kind(snurra_fx::echo);
		unit.set_beats(0.75f);
		unit.set_amount(float(echo) / 100);
		unit.set_on(echo > 0);
	}
#endif
	m_channel->set_on(heard());
}

void snurra_input_panel::name(const QString &tune) {
	m_tune = tune;
	m_show->setVisible(!tune.isEmpty());
}

/* Ten seconds on end before a tune is said to have been heard: the time
 * between two looks and as much again, so that one named by a look and gone
 * at the next is not put in anybody's list. */
void snurra_input_panel::note(const std::vector<snurra_live_input::heard_t::tune_t> &tunes) {
	constexpr int ENOUGH_S = 10;
	const QDateTime now = QDateTime::currentDateTime();
	QHash<QString, named_t> still;
	for (const auto &one : tunes) still.insert(one.path, m_named.value(one.path, { now, false }));
	m_named = still;
	for (auto it = m_named.begin(); it != m_named.end(); ++it) {
		if (it->told || it->since.secsTo(now) < ENOUGH_S) continue;
		it->told = true;
		emit tune_heard(it.key(), it->since);
	}
}

void snurra_input_panel::say(const QString &text) {
	m_said->setText(text.isEmpty() ? tr("LISTEN opens the input; nothing is heard of it until HEAR") : text);
}

void snurra_input_panel::tick() {
	if (!m_input) return;
	const float peak = m_input->take_peak();
	const int high = peak > 0 ? std::clamp(int(60 + 20 * std::log10(peak)), 0, 60) : 0;
	m_meter->setValue(std::max(high, m_meter->value() - 2));   /* 20 dB a second down */
	if (m_input->lost()) {
		/* Unplugged, or another rate: again, once a second, for as long
		 * as it is wanted. */
		if (m_lost_ticks++ % 10 != 0) return;
		QString why;
		std::shared_ptr<snurra_live_input> again = snurra_live_input::open(spec(), &why);
		if (!again) {
			say(tr("The input is gone: %1").arg(why));
			return;
		}
		leave(m_engine, m_channel);
		leave(m_phones, m_cue);
		m_input = std::move(again);
		m_lost_ticks = 0;
		begin();
		tell();
		emit changed();
		return;
	}
	if (++m_ticks % 5) return;
	const bool dry = m_input->newest() == m_came;
	m_came = m_input->newest();
	if (dry != m_dry) qCInfo(input_panel_log, dry ? "nothing at all comes from the input" : "sound comes from the input again");
	m_dry = dry;
	if (dry) {
		say(tr("The input is open and gives nothing at all"));
		return;
	}
	const snurra_live_input::heard_t now = m_input->heard();
	const snurra_loudness loud = m_input->loudness();
	QStringList said;
	name(now.tunes.empty() ? QString() : now.tunes.front().path);
	note(now.tunes);
	/* Those of the person's own, by name, and how far into them. */
	for (const snurra_live_input::heard_t::tune_t &one : now.tunes) {
		const int at = std::max(0, int(one.at_s + double(snurra_clock_us() - one.at_us) / 1e6 * one.tempo));
		said << tr("%1, %2:%3 into it").arg(snurra_title_of(one.path)).arg(at / 60).arg(at % 60, 2, 10, QLatin1Char('0'));
	}
	if (now.tunes.empty() && now.tunes_known == 0) {
		/* On the first start the library is still being learnt, and an
		 * input that names nothing would look broken. */
		said << tr("knows none of your tunes by ear yet");
	}
	if (now.beat) said << tr("%1 BPM").arg(now.bpm(), 0, 'f', 1);
	if (now.key >= 0) said << snurra_key_name(now.key);
	if (now.year > 0) said << tr("like %1").arg(now.year);
	QStringList tip;
	if (!now.genre.isEmpty()) tip << tr("Sounds like %1 (a guess, still being taught)").arg(now.genre);
	if (now.tunes_known >= 0) tip << tr("Knows %n of your tunes by ear: each is learnt when it is scanned in full", nullptr, now.tunes_known);
	m_said->setToolTip(tip.join(QLatin1Char('\n')));
	if (loud.short_term > -70) said << tr("%1 LUFS").arg(double(loud.short_term), 0, 'f', 0);
	if (loud.short_term <= -70) said << tr("Silence comes in");
	else if (!now.beat) said << (m_ticks < 120 ? tr("listening for a beat") : tr("no beat in it"));
	say(said.join(QStringLiteral("   ")));
#ifdef CONFIG_SNURRA_FX
	if (m_channel && m_channel->has_fx()) {
		int64_t at = 0;
		double seconds = 0;
		if (beat(at, seconds)) m_channel->set_beat(at, seconds);
		else m_channel->set_beat(0, 0.5);
	}
#endif
}

int64_t snurra_input_panel::later_us() const { return int64_t(value("offset_ms")) * 1000 + (heard() && m_channel ? m_channel->late_us() : 0); }

bool snurra_input_panel::beat(int64_t &at_us, double &seconds) const {
	if (!m_input) return false;
	const snurra_live_input::heard_t now = m_input->heard();
	if (!now.beat) return false;
	at_us = now.at_us + later_us();
	seconds = now.seconds;
	return true;
}

int snurra_input_panel::key() const { return m_input ? m_input->heard().key : -1; }

bool snurra_input_panel::lead(snurra_live_input::lead_t &lead) const {
	if (!m_input || !m_input->lead(lead)) return false;
	lead.at_us += later_us();
	return true;
}

QList<QPair<QString, QWidget *>> snurra_input_panel::controls() const {
	QList<QPair<QString, QWidget *>> all{ { QStringLiteral("input_listen"), m_listen }, { QStringLiteral("input_hear"), m_hear },
		                              { QStringLiteral("input_cue"), m_phone }, { QStringLiteral("input_sync"), m_lock } };
	for (const knob_t &one : m_knobs) all << qMakePair(QStringLiteral("input_") + QString::fromLatin1(one.key).remove(QStringLiteral("_db")).remove(QStringLiteral("_ms")), static_cast<QWidget *>(one.knob));
	return all;
}

void snurra_input_panel::set_touch(bool touch) {
	m_touch = touch;
	const int high = touch ? snurra_tile::TOUCH : 0;
	for (QToolButton *one : { m_listen, m_hear, m_phone, m_lock }) one->setMinimumHeight(high);
	for (snurra_choice *one : { m_from, m_side }) {
		one->set_touch(touch);
		one->setMinimumHeight(high);
	}
	for (const knob_t &one : m_knobs) {
		one.knob->setFixedSize(touch ? 44 : 36, touch ? 44 : 36);
		snurra_take_fingers(one.knob, touch);
	}
	m_columns = 0;
	arrange();
}

void snurra_input_panel::resizeEvent(QResizeEvent *event) {
	QWidget::resizeEvent(event);
	arrange();
}

/* The knobs on one line where they fit, else on two. */
void snurra_input_panel::arrange() {
	int widest = 0;
	for (const knob_t &one : m_knobs) widest = std::max({ widest, one.knob->width(), one.name->sizeHint().width() });
	const int count = int(m_knobs.size());
	const int columns = width() >= count * (widest + m_knob_grid->spacing()) ? count : (count + 1) / 2;
	if (columns == m_columns) return;
	m_columns = columns;
	for (int i = 0; i < count; ++i) {
		const knob_t &one = m_knobs[size_t(i)];
		m_knob_grid->removeWidget(one.name);
		m_knob_grid->removeWidget(one.knob);
		m_knob_grid->addWidget(one.name, i / columns * 2, i % columns, Qt::AlignCenter);
		m_knob_grid->addWidget(one.knob, i / columns * 2 + 1, i % columns, Qt::AlignCenter);
	}
}
