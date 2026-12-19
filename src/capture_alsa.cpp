#include "snurra/capture.h"

#include <QCoreApplication>
#include <QFile>
#include <QLoggingCategory>

#include <alsa/asoundlib.h>
#include <pthread.h>

#include <algorithm>
#include <atomic>
#include <thread>
#include <vector>

#include "snurra/clock.h"
#include "snurra/output.h"

Q_LOGGING_CATEGORY(capture_alsa_log, "snurra.capture.alsa", QtInfoMsg)

namespace {
/*
 * ALSA's capture, output_alsa.cpp the other way round. `default` is shared
 * as the system is set up to; a card's own is asked for through plughw,
 * which makes float stereo of whatever it has, a microphone's one channel
 * in both. When the first frame read was captured is the device's own
 * timestamp less what waited then, filtered as every output's is.
 */
class alsa_capture : public snurra_capture {
public:
	explicit alsa_capture(const QString &device) : m_device(device) {}
	~alsa_capture() override {
		stop();
		if (m_pcm) snd_pcm_close(m_pcm);
	}

	bool open(QString *why) {
		auto refused = [this, why](int error) {
			const QString said = QString::fromLocal8Bit(snd_strerror(error));
			*why = error == -EBUSY ? QCoreApplication::translate("snurra_capture", "Another program has it")
			       : error == -ENOENT || error == -ENODEV ? QCoreApplication::translate("snurra_capture", "There is no input there")
			                                              : said;
			qCInfo(capture_alsa_log, "%s refused: %s", qUtf8Printable(m_device), qUtf8Printable(said));
			return false;
		};
		/* Opened without waiting: a device another holds says so at once. */
		int error = snd_pcm_open(&m_pcm, QFile::encodeName(m_device).constData(), SND_PCM_STREAM_CAPTURE, SND_PCM_NONBLOCK);
		if (error < 0) {
			m_pcm = nullptr;
			return refused(error);
		}
		/* 48 kHz where it can, else its nearest. */
		snd_pcm_hw_params_t *hw = nullptr;
		snd_pcm_hw_params_alloca(&hw);
		if ((error = snd_pcm_hw_params_any(m_pcm, hw)) < 0) return refused(error);
		unsigned rate = 48000;
		snd_pcm_uframes_t period = 480, buffer = 480 * 8;
		if ((error = snd_pcm_hw_params_set_access(m_pcm, hw, SND_PCM_ACCESS_RW_INTERLEAVED)) < 0
		    || (error = snd_pcm_hw_params_set_format(m_pcm, hw, SND_PCM_FORMAT_FLOAT)) < 0
		    || (error = snd_pcm_hw_params_set_channels(m_pcm, hw, 2)) < 0
		    || (error = snd_pcm_hw_params_set_rate_near(m_pcm, hw, &rate, nullptr)) < 0
		    || (error = snd_pcm_hw_params_set_period_size_near(m_pcm, hw, &period, nullptr)) < 0
		    || (error = snd_pcm_hw_params_set_buffer_size_near(m_pcm, hw, &buffer)) < 0 || (error = snd_pcm_hw_params(m_pcm, hw)) < 0)
			return refused(error);
		m_rate = int(rate);
		m_period = int(period);
		snd_pcm_sw_params_t *sw = nullptr;
		snd_pcm_sw_params_alloca(&sw);
		m_timestamps = snd_pcm_sw_params_current(m_pcm, sw) == 0 && snd_pcm_sw_params_set_tstamp_mode(m_pcm, sw, SND_PCM_TSTAMP_ENABLE) == 0
		               && snd_pcm_sw_params_set_tstamp_type(m_pcm, sw, SND_PCM_TSTAMP_TYPE_MONOTONIC) == 0 && snd_pcm_sw_params(m_pcm, sw) == 0;
		return true;
	}

	bool start(came_t came) override {
		if (!m_pcm || m_thread.joinable() || snd_pcm_start(m_pcm) < 0) return false;
		m_running = true;
		m_thread = std::thread([this, came = std::move(came)] { run(came); });
		return true;
	}

	void stop() override {
		m_running = false;
		if (m_thread.joinable()) m_thread.join();
		if (m_pcm) snd_pcm_drop(m_pcm);
		if (m_overruns) qCInfo(capture_alsa_log, "%s: %d times sound was lost before it was read", qUtf8Printable(m_device), m_overruns);
		m_overruns = 0;
	}

	int rate() const override { return m_rate; }
	int period() const override { return m_period; }
	QString name() const override { return QStringLiteral("alsa:") + m_device; }
	bool lost() const override { return m_lost; }

private:
	void run(const came_t &came) {
		sched_param param{};
		param.sched_priority = sched_get_priority_min(SCHED_FIFO) + 10;
		pthread_setschedparam(pthread_self(), SCHED_FIFO, &param);
		std::vector<float> block(2 * size_t(m_period));
		while (m_running) {
			/* Woken by the device, and to look whether to stop. */
			const int ready = snd_pcm_wait(m_pcm, 100);
			if (ready == 0) continue;
			const int64_t captured = ready > 0 ? measure() : 0;
			const snd_pcm_sframes_t got = ready > 0 ? snd_pcm_readi(m_pcm, block.data(), snd_pcm_uframes_t(m_period)) : ready;
			if (got == -EAGAIN) continue;
			if (got < 0) {
				++m_overruns;
				m_clock.restart();
				if (snd_pcm_recover(m_pcm, int(got), 1) < 0 || snd_pcm_start(m_pcm) < 0) {
					qCWarning(capture_alsa_log, "%s is gone: %s", qUtf8Printable(m_device), snd_strerror(int(got)));
					m_lost = true;
					return;
				}
				continue;
			}
			if (got > 0) came(block.data(), int(got), m_clock.next(captured, int(got), m_rate));
		}
	}

	/* When the first frame waiting was captured: one reading. */
	int64_t measure() {
		snd_pcm_uframes_t waiting = 0;
		snd_htimestamp_t at{};
		if (m_timestamps && snd_pcm_htimestamp(m_pcm, &waiting, &at) == 0 && (at.tv_sec || at.tv_nsec))
			return int64_t(at.tv_sec) * 1000000 + at.tv_nsec / 1000 - snurra_frames_to_us(int64_t(waiting), m_rate);
		snd_pcm_sframes_t delay = 0;
		if (snd_pcm_delay(m_pcm, &delay) < 0 || delay < 0) delay = 0;
		return snurra_clock_us() - snurra_frames_to_us(delay, m_rate);
	}

	QString m_device;
	snd_pcm_t *m_pcm = nullptr;
	int m_rate = 48000, m_period = 480, m_overruns = 0;
	bool m_timestamps = false;
	snurra_heard_clock m_clock;
	std::atomic<bool> m_running{ false }, m_lost{ false };
	std::thread m_thread;
};
}

std::unique_ptr<snurra_capture> snurra_open_capture_alsa(const QString &device, QString *why) {
	auto made = std::make_unique<alsa_capture>(device);
	if (!made->open(why)) return nullptr;
	return made;
}

/* Every card's capture devices, by the card's id, which stays when the
 * cards' order does not. */
QList<snurra_capture_device> snurra_capture_devices_alsa() {
	QList<snurra_capture_device> all;
	snd_ctl_card_info_t *card_info = nullptr;
	snd_pcm_info_t *pcm_info = nullptr;
	snd_ctl_card_info_alloca(&card_info);
	snd_pcm_info_alloca(&pcm_info);
	for (int card = -1; snd_card_next(&card) == 0 && card >= 0;) {
		snd_ctl_t *control = nullptr;
		if (snd_ctl_open(&control, QByteArray("hw:" + QByteArray::number(card)).constData(), 0) < 0) continue;
		if (snd_ctl_card_info(control, card_info) == 0)
			for (int device = -1; snd_ctl_pcm_next_device(control, &device) == 0 && device >= 0;) {
				snd_pcm_info_set_device(pcm_info, unsigned(device));
				snd_pcm_info_set_subdevice(pcm_info, 0);
				snd_pcm_info_set_stream(pcm_info, SND_PCM_STREAM_CAPTURE);
				if (snd_ctl_pcm_info(control, pcm_info) < 0) continue;
				all << snurra_capture_device{ QStringLiteral("alsa:plughw:CARD=%1,DEV=%2").arg(QString::fromUtf8(snd_ctl_card_info_get_id(card_info))).arg(device),
					                      QStringLiteral("%1: %2").arg(QString::fromUtf8(snd_ctl_card_info_get_name(card_info)),
					                                                  QString::fromUtf8(snd_pcm_info_get_name(pcm_info))) };
			}
		snd_ctl_close(control);
	}
	return all;
}
