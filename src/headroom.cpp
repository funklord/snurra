/*
 * Headroom kept by turning things after snurra up (headroom.h).
 */
#include "snurra/headroom.h"

#include <QLoggingCategory>
#include <QProcess>
#include <QSettings>
#include <QTimer>

#include "snurra/engine.h"

#include <algorithm>
#include <cmath>

#ifdef SNURRA_ALSA
#include <alsa/asoundlib.h>
#endif

Q_LOGGING_CATEGORY(headroom_log, "snurra.headroom", QtInfoMsg)

namespace {
QSettings settings() {
	return QSettings(QStringLiteral("snurra"), QStringLiteral("snurra"));
}

double db_of(double gain) {
	return gain > 1e-9 ? 20 * std::log10(gain) : -180;
}

/* Heard first where a turn is not heard at once: a moment of quieter, never
 * of louder. */
constexpr double CAREFUL_S = 0.02;

#ifdef SNURRA_ALSA
class alsa_stage : public snurra_gain_stage {
public:
	alsa_stage(const QString &card, const QString &control, double db_per_percent)
	        : m_card(card), m_control(control), m_db_per_percent(db_per_percent) {}
	~alsa_stage() override {
		if (m_mixer) snd_mixer_close(m_mixer);
	}
	QString name() const override {
		return QStringLiteral("ALSA %1 %2").arg(m_card.isEmpty() ? QStringLiteral("default") : m_card, m_control);
	}
	bool ready() override {
		if (m_element) {
			snd_mixer_handle_events(m_mixer);
			return true;
		}
		const QByteArray device = m_card.isEmpty() ? QByteArrayLiteral("default") : ("hw:" + m_card.toUtf8());
		int err = snd_mixer_open(&m_mixer, 0);
		if (err >= 0) err = snd_mixer_attach(m_mixer, device.constData());
		if (err >= 0) err = snd_mixer_selem_register(m_mixer, nullptr, nullptr);
		if (err >= 0) err = snd_mixer_load(m_mixer);
		if (err < 0) {
			qCWarning(headroom_log, "could not open the mixer of %s: %s; %s is not turned", device.constData(), snd_strerror(err), qPrintable(name()));
			if (m_mixer) snd_mixer_close(m_mixer);
			m_mixer = nullptr;
			return false;
		}
		snd_mixer_selem_id_t *id;
		snd_mixer_selem_id_alloca(&id);
		snd_mixer_selem_id_set_index(id, 0);
		snd_mixer_selem_id_set_name(id, m_control.toUtf8().constData());
		m_element = snd_mixer_find_selem(m_mixer, id);
		if (!m_element || !snd_mixer_selem_has_playback_volume(m_element)) {
			qCWarning(headroom_log, "the mixer of %s has no playback volume named %s; it is not turned", device.constData(), qPrintable(m_control));
			snd_mixer_close(m_mixer);
			m_mixer = nullptr;
			m_element = nullptr;
			return false;
		}
		snd_mixer_selem_get_playback_volume_range(m_element, &m_low, &m_high);
		long low_db = 0, high_db = 0;
		m_in_db = snd_mixer_selem_get_playback_dB_range(m_element, &low_db, &high_db) == 0 && high_db > low_db;
		if (m_in_db) m_step_db = (high_db - low_db) / 100.0 / std::max(1L, m_high - m_low);
		else if (m_db_per_percent > 0) m_step_db = m_db_per_percent * 100.0 / std::max(1L, m_high - m_low);
		else {
			qCWarning(headroom_log, "%s says no dB and none was stated for its per cent (db_per_percent); it is not turned", qPrintable(name()));
			snd_mixer_close(m_mixer);
			m_mixer = nullptr;
			m_element = nullptr;
			return false;
		}
		qCInfo(headroom_log, "%s: steps of %.3f dB, %s", qPrintable(name()), m_step_db, m_in_db ? "in its own dB" : "in per cent as stated");
		return true;
	}
	double step_db() const override { return m_step_db; }
	double turn(double db) override {
		if (!ready()) return 0;
		long before = 0;
		snd_mixer_selem_get_playback_volume(m_element, SND_MIXER_SCHN_FRONT_LEFT, &before);
		const long steps = std::lround(db / m_step_db);
		const long after = std::clamp(before + steps, m_low, m_high);
		const int err = snd_mixer_selem_set_playback_volume_all(m_element, after);
		if (err < 0) {
			qCWarning(headroom_log, "%s could not be set from %ld to %ld: %s", qPrintable(name()), before, after, snd_strerror(err));
			return 0;
		}
		long now = after;
		snd_mixer_handle_events(m_mixer);
		snd_mixer_selem_get_playback_volume(m_element, SND_MIXER_SCHN_FRONT_LEFT, &now);
		const double turned = (now - before) * m_step_db;
		qCInfo(headroom_log, "%s turned from %ld to %ld (of %ld to %ld): %+.2f dB, %+.2f asked", qPrintable(name()), before, now, m_low, m_high, turned, db);
		return turned;
	}

private:
	QString m_card, m_control;
	double m_db_per_percent = 0;
	snd_mixer_t *m_mixer = nullptr;
	snd_mixer_elem_t *m_element = nullptr;
	long m_low = 0, m_high = 0;
	bool m_in_db = false;
	double m_step_db = 1;
};
#endif

class command_stage : public snurra_gain_stage {
public:
	command_stage(const QString &up, const QString &down, double step_db, double latency_s, double move_s)
	        : m_up(up), m_down(down), m_step_db(step_db), m_latency_s(latency_s), m_move_s(move_s) {}
	QString name() const override { return QStringLiteral("command %1").arg(m_up); }
	bool ready() override { return m_step_db > 0 && !m_up.isEmpty() && !m_down.isEmpty(); }
	double step_db() const override { return m_step_db; }
	double latency_s() const override { return m_latency_s; }
	double move_s() const override { return m_move_s; }
	double turn(double db) override {
		const long steps = std::lround(db / m_step_db);
		if (!ready() || steps == 0) return 0;
		QString line = steps > 0 ? m_up : m_down;
		line.replace(QStringLiteral("{steps}"), QString::number(std::labs(steps)));
		QStringList words = QProcess::splitCommand(line);
		if (words.isEmpty()) return 0;
		const QString program = words.takeFirst();
		if (!QProcess::startDetached(program, words)) {
			qCWarning(headroom_log, "could not start \"%s\" to turn by %ld steps; nothing was turned", qPrintable(line), steps);
			return 0;
		}
		qCInfo(headroom_log, "ran \"%s\": %+.2f dB", qPrintable(line), steps * m_step_db);
		return steps * m_step_db;
	}

private:
	QString m_up, m_down;
	double m_step_db, m_latency_s, m_move_s;
};
} // namespace

std::unique_ptr<snurra_gain_stage> snurra_alsa_gain_stage(const QString &card, const QString &control, double db_per_percent) {
#ifdef SNURRA_ALSA
	return std::make_unique<alsa_stage>(card, control, db_per_percent);
#else
	qCWarning(headroom_log, "an ALSA stage (%s %s) asked for in a build without ALSA; none is made", qPrintable(card), qPrintable(control));
	(void)db_per_percent;
	return nullptr;
#endif
}

std::unique_ptr<snurra_gain_stage> snurra_command_gain_stage(const QString &up, const QString &down, double step_db, double latency_s,
                                                             double move_s) {
	return std::make_unique<command_stage>(up, down, step_db, latency_s, move_s);
}

QList<snurra_alsa_control> snurra_alsa_controls() {
	QList<snurra_alsa_control> found;
#ifdef SNURRA_ALSA
	for (int card = -1; snd_card_next(&card) == 0 && card >= 0;) {
		snd_ctl_t *ctl = nullptr;
		const QByteArray hw = "hw:" + QByteArray::number(card);
		if (snd_ctl_open(&ctl, hw.constData(), 0) < 0) continue;
		snd_ctl_card_info_t *info;
		snd_ctl_card_info_alloca(&info);
		QString id = hw;
		if (snd_ctl_card_info(ctl, info) == 0) id = QString::fromUtf8(snd_ctl_card_info_get_id(info));
		snd_ctl_close(ctl);
		snd_mixer_t *mixer = nullptr;
		if (snd_mixer_open(&mixer, 0) < 0) continue;
		if (snd_mixer_attach(mixer, hw.constData()) < 0 || snd_mixer_selem_register(mixer, nullptr, nullptr) < 0 || snd_mixer_load(mixer) < 0) {
			qCDebug(headroom_log, "the mixer of %s (%s) could not be read; its controls are not offered", hw.constData(), qPrintable(id));
			snd_mixer_close(mixer);
			continue;
		}
		for (snd_mixer_elem_t *element = snd_mixer_first_elem(mixer); element; element = snd_mixer_elem_next(element)) {
			if (!snd_mixer_selem_is_active(element) || !snd_mixer_selem_has_playback_volume(element)) continue;
			long low = 0, high = 0;
			snurra_alsa_control one;
			one.card = id;
			one.control = QString::fromUtf8(snd_mixer_selem_get_name(element));
			one.in_db = snd_mixer_selem_get_playback_dB_range(element, &low, &high) == 0 && high > low;
			found << one;
		}
		snd_mixer_close(mixer);
	}
#endif
	return found;
}

void snurra_headroom_remake(snurra_engine *engine) {
	if (!engine) return;
	qDeleteAll(engine->findChildren<snurra_headroom *>(Qt::FindDirectChildrenOnly));
	snurra_headroom::from_settings(
	        [engine] { return snurra_headroom::measure_t{ engine->take_headroom_peak(), engine->take_headroom_reduction() }; },
	        [engine](float gain) { engine->set_master_trim(gain); }, [engine] { return engine->latency_us() / 1e6; }, engine);
}

struct snurra_headroom::stage_t {
	QString id;
	std::unique_ptr<snurra_gain_stage> stage;
	double raised_db = 0;
};

snurra_headroom::snurra_headroom(std::function<measure_t()> measure, std::function<void(float)> trim, std::function<double()> latency_s,
                                 QObject *parent)
        : QObject(parent), m_measure(std::move(measure)), m_trim(std::move(trim)), m_latency_s(std::move(latency_s)) {
	m_timer = new QTimer(this);
	m_timer->setInterval(100);
	connect(m_timer, &QTimer::timeout, this, [this] { tick(0.1); });
}

snurra_headroom::~snurra_headroom() {
	give_all_back();
}

void snurra_headroom::add_stage(const QString &id, std::unique_ptr<snurra_gain_stage> stage) {
	if (!stage) return;
	auto one = std::make_unique<stage_t>();
	one->id = id;
	one->stage = std::move(stage);
	/* Left turned up by a keeper that never ended: down again first. */
	const QString key = QStringLiteral("headroom/raised/") + id;
	QSettings kept = settings();
	const double left = kept.value(key, 0.0).toDouble();
	if (left > 0) {
		qCWarning(headroom_log, "%s was left turned up %.2f dB by a run that did not end; turned back down", qPrintable(one->stage->name()), left);
		if (one->stage->ready()) one->stage->turn(-left);
		kept.remove(key);
	}
	qCInfo(headroom_log, "stage %d: %s, up to %.1f dB above where it was left", int(m_stages.size()), qPrintable(one->stage->name()),
	       one->stage->ceiling_db);
	m_stages.push_back(std::move(one));
	if (!m_timer->isActive() && m_measure) m_timer->start();
}

void snurra_headroom::set_levels(double trigger_db, double aim_db, double give_back_s) {
	m_trigger_db = trigger_db;
	m_aim_db = std::min(aim_db, trigger_db - 1);
	m_give_back_s = give_back_s;
}

double snurra_headroom::raised_db(int stage) const {
	if (stage < 0 || stage >= int(m_stages.size())) return 0;
	return m_stages[size_t(stage)]->raised_db;
}

void snurra_headroom::keep_raised(const stage_t &stage) {
	QSettings kept = settings();
	const QString key = QStringLiteral("headroom/raised/") + stage.id;
	if (stage.raised_db > 0.001) kept.setValue(key, stage.raised_db);
	else kept.remove(key);
}

void snurra_headroom::set_trim(double db) {
	m_trim_db = std::min(0.0, db);
	if (m_trim) m_trim(float(std::pow(10.0, m_trim_db / 20)));
	emit changed();
}

void snurra_headroom::tick(double seconds) {
	if (!m_measure) return;
	const measure_t heard = m_measure();
	/* What would have gone out without the limiter. */
	const double level = db_of(heard.peak) - db_of(std::max(1e-6f, heard.reduction));
	if (m_settle_s > 0) {
		m_settle_s -= seconds;
		return;
	}
	if (level > m_trigger_db) {
		m_quiet_s = 0;
		raise(level - m_aim_db);
		return;
	}
	if (level < m_aim_db - 6) m_quiet_s += seconds;
	else m_quiet_s = 0;
	if (m_quiet_s >= m_give_back_s) {
		m_quiet_s = 0;
		lower_one();
	}
}

/* The first stage with room, by whole steps: up by the need, or as far
 * as it may go; snurra's output down by what it went up. */
void snurra_headroom::raise(double need_db) {
	for (const std::unique_ptr<stage_t> &one : m_stages) {
		snurra_gain_stage &stage = *one->stage;
		const double room = stage.ceiling_db - one->raised_db;
		if (room < 1e-6 || !stage.ready()) continue;
		const double step = std::max(1e-3, stage.step_db());
		const double asked = std::min(std::ceil(need_db / step - 1e-6) * step, std::floor(room / step + 1e-6) * step);
		if (asked <= 0) continue;
		const double out_s = m_latency_s ? m_latency_s() : 0;
		const double planned = asked;
		/* Snurra's output is heard `out_s` after it is set, the stage
		 * `latency_s` after it: whichever is heard later goes first, and
		 * snurra's own a moment early. */
		const double stage_after = std::max(0.0, out_s - stage.latency_s()) + CAREFUL_S;
		qCInfo(headroom_log, "out of headroom (%.1f dB over the aim of %.1f dBFS): %s up %.2f dB, snurra's output down as much", need_db, m_aim_db,
		       qPrintable(stage.name()), planned);
		set_trim(m_trim_db - planned);
		one->raised_db += planned;
		keep_raised(*one);
		stage_t *raw = one.get();
		QTimer::singleShot(int(stage_after * 1000), this, [this, raw, planned] {
			const double turned = raw->stage->turn(planned);
			if (std::abs(turned - planned) > 1e-3) {
				qCInfo(headroom_log, "%s went up %.2f dB of %.2f asked; snurra's output follows", qPrintable(raw->stage->name()), turned, planned);
				raw->raised_db += turned - planned;
				keep_raised(*raw);
				set_trim(m_trim_db + (planned - turned));
			}
		});
		m_settle_s = stage_after + stage.latency_s() + stage.move_s() + 0.3;
		m_short_said = false;
		return;
	}
	if (!m_short_said) {
		qCWarning(headroom_log, "out of headroom (%.1f dB over the aim) and no stage has room left; the limiter holds it", need_db);
		m_short_said = true;
	}
}

/* The last stage turned up, down a few dB; snurra's output up by as much,
 * once the stage's turn is heard. */
void snurra_headroom::lower_one() {
	for (auto it = m_stages.rbegin(); it != m_stages.rend(); ++it) {
		stage_t &one = **it;
		if (one.raised_db < 1e-6) continue;
		const double step = std::max(1e-3, one.stage->step_db());
		const double asked = std::min(one.raised_db, std::ceil(3.0 / step - 1e-6) * step);
		const double turned = -one.stage->turn(-asked);
		if (turned <= 0) return;
		one.raised_db = std::max(0.0, one.raised_db - turned);
		keep_raised(one);
		const double out_s = m_latency_s ? m_latency_s() : 0;
		const double trim_after = std::max(0.0, one.stage->latency_s() + one.stage->move_s() - out_s) + CAREFUL_S;
		qCInfo(headroom_log, "quiet for %.0f s: %s down %.2f dB, snurra's output up as much", m_give_back_s, qPrintable(one.stage->name()), turned);
		QTimer::singleShot(int(trim_after * 1000), this, [this, turned] { set_trim(m_trim_db + turned); });
		m_settle_s = trim_after + 0.3;
		return;
	}
}

void snurra_headroom::give_all_back() {
	bool any = false;
	for (const std::unique_ptr<stage_t> &one : m_stages) {
		if (one->raised_db < 1e-6) continue;
		any = true;
		const double turned = -one->stage->turn(-one->raised_db);
		qCInfo(headroom_log, "%s given back: down %.2f dB of %.2f raised", qPrintable(one->stage->name()), turned, one->raised_db);
		/* What could not be turned back stays kept, for the next start. */
		one->raised_db = std::max(0.0, one->raised_db - turned);
		keep_raised(*one);
	}
	if (any || m_trim_db < 0) set_trim(0);
}

snurra_headroom *snurra_headroom::from_settings(std::function<measure_t()> measure, std::function<void(float)> trim,
                                                std::function<double()> latency_s, QObject *parent) {
	QSettings kept = settings();
	if (!kept.value(QStringLiteral("headroom/on"), false).toBool()) return nullptr;
	auto *made = new snurra_headroom(std::move(measure), std::move(trim), std::move(latency_s), parent);
	made->set_levels(kept.value(QStringLiteral("headroom/trigger_db"), -1.0).toDouble(), kept.value(QStringLiteral("headroom/aim_db"), -4.0).toDouble(),
	                 kept.value(QStringLiteral("headroom/give_back_s"), 20.0).toDouble());
	const int count = kept.beginReadArray(QStringLiteral("headroom/stages"));
	for (int i = 0; i < count; ++i) {
		kept.setArrayIndex(i);
		const QString kind = kept.value(QStringLiteral("kind")).toString();
		std::unique_ptr<snurra_gain_stage> stage;
		if (kind == QLatin1String("alsa"))
			stage = snurra_alsa_gain_stage(kept.value(QStringLiteral("card")).toString(), kept.value(QStringLiteral("control"), QStringLiteral("Master")).toString(),
			                               kept.value(QStringLiteral("db_per_percent"), 0.0).toDouble());
		else if (kind == QLatin1String("command"))
			stage = snurra_command_gain_stage(kept.value(QStringLiteral("up")).toString(), kept.value(QStringLiteral("down")).toString(),
			                                  kept.value(QStringLiteral("step_db"), 0.0).toDouble(), kept.value(QStringLiteral("latency_s"), 0.0).toDouble(),
			                                  kept.value(QStringLiteral("move_s"), 0.0).toDouble());
		else qCWarning(headroom_log, "headroom stage %d is of kind \"%s\", which is none; it is left out", i + 1, qPrintable(kind));
		if (!stage) continue;
		stage->ceiling_db = std::max(0.0, kept.value(QStringLiteral("ceiling_db"), 6.0).toDouble());
		made->add_stage(kept.value(QStringLiteral("id"), QStringLiteral("%1%2").arg(kind).arg(i + 1)).toString(), std::move(stage));
	}
	kept.endArray();
	if (!made->stages()) qCWarning(headroom_log, "headroom/on is set but no stage is: nothing can be turned up");
	return made;
}
