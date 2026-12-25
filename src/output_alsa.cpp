#include "snurra/output.h"

#include <QFile>
#include <QLoggingCategory>

#include <alsa/asoundlib.h>
#include <pthread.h>
#include <sys/mman.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <thread>
#include <vector>

#include "snurra/clock.h"

Q_DECLARE_LOGGING_CATEGORY(snurra_output_log)

namespace {

/*
 * ALSA, by device name (project.md sec 3a). `default` shares the card the
 * way the system is set up to -- dmix, PulseAudio or PipeWire behind it --
 * so other programs go on sounding; a `hw:` device is the card alone, for
 * the lowest latency, and refuses a second program. Either works at any
 * period the device grants: the engine is told the latency and places
 * every frame by it.
 *
 * The thread blocks in snd_pcm_writei until the device has room for a
 * period, renders that period, and writes it: the device's clock paces
 * the engine. Before each render it asks how much is queued ahead of the
 * speaker, which is when the new period will be heard -- and *when that
 * was true*: snd_pcm_htimestamp gives the queue together with the
 * monotonic time the device last moved, where snd_pcm_delay read at an
 * arbitrary moment is up to a period stale. Measured through snd-aloop and
 * a dmix, two processes placing frames by snd_pcm_delay were 48 to 110
 * frames apart; a DJ program cannot have its decks a period apart.
 */
class alsa_output : public snurra_output {
public:
	explicit alsa_output(const QString &device) : m_device(device) {}
	~alsa_output() override {
		stop();
		if (m_pcm) snd_pcm_close(m_pcm);
	}

	bool open() {
		if (snd_pcm_open(&m_pcm, QFile::encodeName(m_device).constData(), SND_PCM_STREAM_PLAYBACK, 0) < 0) {
			m_pcm = nullptr;
			return false;
		}
		const snurra_period_asked asked = snurra_asked_period();
		if (asked.frames > 0) {
			if (!open_by_period(asked)) return false;
		} else if (!open_by_latency()) {
			return false;
		}
		m_frame_bytes = size_t(m_channels) * size_t(snd_pcm_format_physical_width(m_format) / 8);

		/* Timestamps on the shared clock (clock.h is CLOCK_MONOTONIC). A
		 * device that will not give them falls back to snd_pcm_delay. And
		 * by a period asked, started once the buffer is full and woken
		 * when a period is free -- what snd_pcm_set_params sets itself. */
		snd_pcm_sw_params_t *sw = nullptr;
		snd_pcm_sw_params_alloca(&sw);
		if (snd_pcm_sw_params_current(m_pcm, sw) < 0) return true;
		if (asked.frames > 0
		    && (snd_pcm_sw_params_set_start_threshold(m_pcm, sw, snd_pcm_uframes_t(m_buffer)) < 0
		        || snd_pcm_sw_params_set_avail_min(m_pcm, sw, snd_pcm_uframes_t(m_period)) < 0 || snd_pcm_sw_params(m_pcm, sw) < 0)) {
			qCWarning(snurra_output_log, "%s: its start at a full buffer and wake-up at a free period were refused", qUtf8Printable(name()));
			return false;
		}
		if (snd_pcm_sw_params_set_tstamp_mode(m_pcm, sw, SND_PCM_TSTAMP_ENABLE) == 0
		    && snd_pcm_sw_params_set_tstamp_type(m_pcm, sw, SND_PCM_TSTAMP_TYPE_MONOTONIC) == 0 && snd_pcm_sw_params(m_pcm, sw) == 0)
			m_timestamps = true;
		else
			qCInfo(snurra_output_log, "%s: no timestamps on the monotonic clock; the queue is read by its delay", qUtf8Printable(name()));
		return true;
	}

	/*
	 * By latency, as it always opened unless a period is asked: the
	 * device chooses the period. snd_pcm_set_params converts the format
	 * and the rate where the device has a plug in front of it.
	 */
	bool open_by_latency() {
		/* Asked for, not promised: a shared device may grant far more. */
		const QByteArray wanted = qgetenv("SNURRA_LATENCY_MS");
		const unsigned latency = wanted.isEmpty() ? 40000 : unsigned(wanted.toUInt() * 1000);
		if (snd_pcm_set_params(m_pcm, SND_PCM_FORMAT_FLOAT, SND_PCM_ACCESS_RW_INTERLEAVED, 2, RATE, 1, latency)
		    < 0)
			return false;
		snd_pcm_uframes_t buffer = 0;
		snd_pcm_uframes_t period = 0;
		if (snd_pcm_get_params(m_pcm, &buffer, &period) < 0 || period == 0) return false;
		/*
		 * Never fewer than three of the device's periods unless asked: a
		 * dmix fixes its period (1024 frames on the ml350's), and 40 ms of
		 * it is two -- the thread must then be back within one period,
		 * every period. Measured there, writing silence with no work at
		 * all (2026-12-14): two periods, 348 underruns a minute at load
		 * 14, and 136 even in real time; three, none in a minute at load
		 * 25, and four none at 30. Heard as the decks stuttering, and in
		 * the holder's session log as 9850 underruns.
		 */
		if (wanted.isEmpty() && buffer < 3 * period) {
			const unsigned three = unsigned((3 * uint64_t(period) * 1000000 + RATE - 1) / RATE);
			if (snd_pcm_set_params(m_pcm, SND_PCM_FORMAT_FLOAT, SND_PCM_ACCESS_RW_INTERLEAVED, 2, RATE, 1, three) < 0
			    || snd_pcm_get_params(m_pcm, &buffer, &period) < 0 || period == 0)
				return false;
		}
		m_period = int(period);
		m_buffer = int(buffer);
		qCInfo(snurra_output_log, "%s: %u ms asked; %d frames a period granted, %d buffered (%.1f ms)", qUtf8Printable(name()), latency / 1000,
		       m_period, m_buffer, double(m_buffer) * 1000 / m_rate);
		return true;
	}

	/*
	 * By the period asked (snurra_asked_period): its size and how many
	 * are buffered, three unless asked, asked of the device itself --
	 * dj-box's 128 frames and two, about 5 ms buffered, on its own card
	 * opened as hw:. Such a card takes what it plays in its own format
	 * and channels, not always stereo float: the nearest of float, 32,
	 * 24 in three bytes, or 16 bits is taken, and the mix converted in
	 * this thread, into a buffer made here; channels past two are
	 * silent. The rate is the card's nearest to 48 kHz, and the engine
	 * runs at it. What was asked and what was granted are said.
	 */
	bool open_by_period(const snurra_period_asked &asked) {
		snd_pcm_hw_params_t *hw = nullptr;
		snd_pcm_hw_params_alloca(&hw);
		auto refused = [this](const char *what, int error) {
			qCWarning(snurra_output_log, "%s: %s refused: %s", qUtf8Printable(name()), what, snd_strerror(error));
			return false;
		};
		int error = snd_pcm_hw_params_any(m_pcm, hw);
		if (error < 0) return refused("its parameters", error);
		snd_pcm_hw_params_set_rate_resample(m_pcm, hw, 1);
		if ((error = snd_pcm_hw_params_set_access(m_pcm, hw, SND_PCM_ACCESS_RW_INTERLEAVED)) < 0) return refused("interleaved writes", error);
		m_format = SND_PCM_FORMAT_UNKNOWN;
		for (const snd_pcm_format_t format : { SND_PCM_FORMAT_FLOAT, SND_PCM_FORMAT_S32, SND_PCM_FORMAT_S24_3LE, SND_PCM_FORMAT_S16 })
			if (snd_pcm_hw_params_test_format(m_pcm, hw, format) == 0) {
				m_format = format;
				break;
			}
		if (m_format == SND_PCM_FORMAT_UNKNOWN) return refused("every format snurra writes (float, 32, 24 and 16 bits)", -EINVAL);
		if ((error = snd_pcm_hw_params_set_format(m_pcm, hw, m_format)) < 0) return refused(snd_pcm_format_name(m_format), error);
		unsigned channels = 2;
		if ((error = snd_pcm_hw_params_set_channels_near(m_pcm, hw, &channels)) < 0) return refused("two channels", error);
		if (channels < 2) return refused("two channels (it has one)", -EINVAL);
		m_channels = int(channels);
		unsigned rate = RATE;
		if ((error = snd_pcm_hw_params_set_rate_near(m_pcm, hw, &rate, nullptr)) < 0) return refused("48000 Hz", error);
		m_rate = rate;
		snd_pcm_uframes_t period = snd_pcm_uframes_t(asked.frames);
		if ((error = snd_pcm_hw_params_set_period_size_near(m_pcm, hw, &period, nullptr)) < 0) return refused("the period's size", error);
		const unsigned count_asked = asked.count > 0 ? unsigned(asked.count) : 3;
		unsigned count = count_asked;
		if (snd_pcm_hw_params_set_periods_near(m_pcm, hw, &count, nullptr) < 0) {
			snd_pcm_uframes_t buffer = period * count_asked;
			if ((error = snd_pcm_hw_params_set_buffer_size_near(m_pcm, hw, &buffer)) < 0) return refused("the buffer's size", error);
		}
		if ((error = snd_pcm_hw_params(m_pcm, hw)) < 0) return refused("the parameters together", error);
		snd_pcm_uframes_t buffer = 0;
		if (snd_pcm_hw_params_get_period_size(hw, &period, nullptr) < 0 || snd_pcm_hw_params_get_buffer_size(hw, &buffer) < 0 || period == 0)
			return refused("reading what was granted", -EINVAL);
		m_period = int(period);
		m_buffer = int(buffer);
		qCInfo(snurra_output_log, "%s: %d frames a period and %u of them asked; %d and %.2f granted (%.1f ms buffered), %s, %d channels, %u Hz",
		       qUtf8Printable(name()), asked.frames, count_asked, m_period, double(m_buffer) / m_period, double(m_buffer) * 1000 / m_rate,
		       snd_pcm_format_name(m_format), m_channels, m_rate);
		return true;
	}

	bool start(render_t render) override {
		if (!m_pcm) return false;
		m_running.store(true);
		m_thread = std::thread([this, render] { run(render); });
		return true;
	}

	void stop() override {
		m_running.store(false);
		if (m_thread.joinable()) m_thread.join();
		if (m_pcm) snd_pcm_drop(m_pcm);
		/* Said, not counted silently: an underrun is a dropout heard. */
		if (const int n = m_underruns.load() - m_underruns_said) {
			std::fprintf(stderr, "snurra: %s: %d underrun(s)\n", qPrintable(name()), n);
			m_underruns_said += n;
		}
		if (m_trace) std::fprintf(stderr, "snurra[%d]: worst timing error taken %.0f us\n", int(getpid()), m_clock.worst_error());
	}

	int rate() const override { return int(m_rate); }
	int period() const override { return m_period; }
	int64_t latency_us() const override { return int64_t(m_buffer) * 1000000 / m_rate; }
	QString name() const override { return QStringLiteral("alsa:") + m_device; }
	int underruns() const override { return m_underruns.load(std::memory_order_relaxed); }

private:
	static constexpr unsigned RATE = 48000;

	void run(const render_t &render) {
		/* Real-time if the system allows it; on as an ordinary thread if
		 * not, with more risk of an underrun under load. */
		snurra_audio_thread_realtime(name());

		std::vector<float> buffer(2 * size_t(m_period));
		/* The card's own format, where it is not stereo float. */
		const bool converted = m_format != SND_PCM_FORMAT_FLOAT || m_channels != 2;
		std::vector<unsigned char> raw(converted ? m_frame_bytes * size_t(m_period) : 0);
		snurra_audio_lock(buffer.data(), buffer.size() * sizeof(float), name());
		snurra_audio_lock(raw.data(), raw.size(), name());
		while (m_running.load(std::memory_order_relaxed)) {
			const int64_t present = when_next_is_heard();
			std::fill(buffer.begin(), buffer.end(), 0.0f);
			render(buffer.data(), m_period, present);
			if (converted) convert(buffer.data(), raw.data());
			const unsigned char *at = converted ? raw.data() : reinterpret_cast<const unsigned char *>(buffer.data());
			snd_pcm_uframes_t left = snd_pcm_uframes_t(m_period);
			while (left > 0 && m_running.load(std::memory_order_relaxed)) {
				snd_pcm_sframes_t wrote = snd_pcm_writei(m_pcm, at, left);
				if (wrote < 0) {
					/* An underrun or a suspend: recovered, and the rest of
					 * this period dropped rather than played late. */
					m_underruns.fetch_add(1, std::memory_order_relaxed);
					m_clock.restart();   /* the device restarts: measure afresh */
					if (snd_pcm_recover(m_pcm, int(wrote), 1) < 0) m_running.store(false);
					break;
				}
				at += size_t(wrote) * m_frame_bytes;
				left -= snd_pcm_uframes_t(wrote);
			}
		}
		munlock(buffer.data(), buffer.size() * sizeof(float));
		if (!raw.empty()) munlock(raw.data(), raw.size());
	}

	/* A period of stereo float into the card's format and channels. */
	void convert(const float *in, unsigned char *out) const {
		const size_t width = m_frame_bytes / size_t(m_channels);
		for (int i = 0; i < m_period; ++i)
			for (int c = 0; c < m_channels; ++c, out += width) {
				const float v = c < 2 ? std::clamp(in[2 * i + c], -1.0f, 1.0f) : 0.0f;
				switch (m_format) {
				case SND_PCM_FORMAT_S32: {
					const int32_t s = int32_t(std::lrint(double(v) * 2147483647.0));
					std::memcpy(out, &s, 4);
					break;
				}
				case SND_PCM_FORMAT_S24_3LE: {
					const int32_t s = int32_t(std::lrint(double(v) * 8388607.0));
					out[0] = (unsigned char)(s & 0xff);
					out[1] = (unsigned char)((s >> 8) & 0xff);
					out[2] = (unsigned char)((s >> 16) & 0xff);
					break;
				}
				case SND_PCM_FORMAT_S16: {
					const int16_t s = int16_t(std::lrint(double(v) * 32767.0));
					std::memcpy(out, &s, 2);
					break;
				}
				default:
					std::memcpy(out, &v, 4);
					break;
				}
			}
	}

	/* The shared-clock time the next frame written will be heard: one
	 * reading, filtered (snurra_heard_clock, output.h). */
	int64_t when_next_is_heard() { return m_clock.next(measure_next_heard(), m_period, int(m_rate)); }

	/* One reading, unfiltered. */
	int64_t measure_next_heard() {
		snd_pcm_uframes_t avail = 0;
		snd_htimestamp_t at{};
		if (m_timestamps && snd_pcm_state(m_pcm) == SND_PCM_STATE_RUNNING
		    && snd_pcm_htimestamp(m_pcm, &avail, &at) == 0 && (at.tv_sec || at.tv_nsec) && avail <= snd_pcm_uframes_t(m_buffer)) {
			const int64_t then = int64_t(at.tv_sec) * 1000000 + at.tv_nsec / 1000;
			return then + snurra_frames_to_us(int64_t(m_buffer) - int64_t(avail), int(m_rate));
		}
		snd_pcm_sframes_t queued = 0;
		if (snd_pcm_delay(m_pcm, &queued) < 0 || queued < 0) queued = 0;
		return snurra_clock_us() + snurra_frames_to_us(queued, int(m_rate));
	}

	QString m_device;
	bool m_timestamps = false;
	snurra_heard_clock m_clock;
	bool m_trace = qEnvironmentVariableIsSet("SNURRA_TRACE_TIMING");
	snd_pcm_t *m_pcm = nullptr;
	unsigned m_rate = RATE;
	snd_pcm_format_t m_format = SND_PCM_FORMAT_FLOAT;
	int m_channels = 2;
	size_t m_frame_bytes = 2 * sizeof(float);
	int m_period = 0;
	int m_buffer = 0;
	std::atomic<bool> m_running{ false };
	std::atomic<int> m_underruns{ 0 };
	int m_underruns_said = 0;   /* by stop, as it is called more than once */
	std::thread m_thread;
};

}

std::unique_ptr<snurra_output> snurra_open_output_alsa(const QString &device) {
	auto output = std::make_unique<alsa_output>(device);
	if (!output->open()) return nullptr;
	return output;
}
