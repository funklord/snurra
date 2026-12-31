#include "snurra/output.h"

#include <QCoreApplication>
#include <QDir>
#include <QLoggingCategory>
#include <QSettings>

#include <pthread.h>
#include <sched.h>
#include <sys/mman.h>
#include <sys/resource.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <iterator>
#include <mutex>
#include <chrono>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <thread>
#include <vector>

#include "snurra/clock.h"
#include "snurra/app_state.h"

Q_LOGGING_CATEGORY(snurra_output_log, "snurra.output", QtInfoMsg)

namespace {

/*
 * An output with no device: a thread that renders a period each time the
 * clock reaches it, as a sound card's interrupt would. With a capture file
 * it writes each block -- in the render thread, which a real device must
 * never do; this is a test's instrument, not a device.
 */
class clocked_output : public snurra_output {
public:
	explicit clocked_output(const QString &capture) : m_capture(capture) {
		const int asked = snurra_asked_period().frames;
		if (asked > 0) {
			m_period = asked;
			qCDebug(snurra_output_log, "%s: %d frames a period, as asked", qUtf8Printable(name()), m_period);
		}
	}
	~clocked_output() override { stop(); }

	bool start(render_t render) override {
		if (!m_capture.isEmpty()) {
			QDir().mkpath(m_capture);
			const QString path = QDir(m_capture).filePath(
			        QStringLiteral("%1.capture").arg(QCoreApplication::applicationPid()));
			m_file = std::fopen(QFile::encodeName(path).constData(), "wb");
			if (!m_file) return false;
		}
		m_running.store(true);
		m_thread = std::thread([this, render] { snurra_name_thread("snurra sound"); run(render); });
		return true;
	}

	void stop() override {
		{
			std::lock_guard<std::mutex> lock(m_rest_lock);
			m_running.store(false);
		}
		m_rest_ended.notify_all();
		if (m_thread.joinable()) m_thread.join();
		if (m_file) std::fclose(m_file);
		m_file = nullptr;
	}

	int rate() const override { return RATE; }
	int period() const override { return m_period; }
	int64_t latency_us() const override { return int64_t(m_period) * 1000000 / RATE; }
	QString name() const override { return m_capture.isEmpty() ? QStringLiteral("null") : QStringLiteral("capture"); }
	int underruns() const override { return m_underruns.load(std::memory_order_relaxed); }
	int64_t worst_render_us() const override { return m_worst_render.load(std::memory_order_relaxed); }

	/* Its thread asleep until woken, as a device's stream paused; never
	 * a capture's, which a test reads as one unbroken run. */
	void rest(bool resting) override {
		if (!m_capture.isEmpty()) return;
		{
			std::lock_guard<std::mutex> lock(m_rest_lock);
			m_resting.store(resting);
		}
		if (!resting) m_rest_ended.notify_all();
	}

private:
	static constexpr int RATE = 48000;
	static constexpr int PERIOD = 480;   /* 10 ms, unless asked */
	static constexpr long CAPTURE_LIMIT = 32L * 1024 * 1024;

	void run(const render_t &render) {
		/* As a device's thread is, where allowed, so that a run here
		 * says what one would do. */
		snurra_audio_thread_realtime(name());
		std::vector<float> buffer(2 * size_t(m_period));
		snurra_audio_lock(buffer.data(), buffer.size() * sizeof(float), name());
		/*
		 * Each period's time is counted from the start, not measured, so
		 * the frames' times are exactly what a device at this rate would
		 * play them at; a late wake-up is caught up, not drifted.
		 */
		int64_t origin = snurra_clock_us();
		const int64_t period_us = int64_t(m_period) * 1000000 / RATE;
		bool was_late = false;
		for (int64_t n = 0; m_running.load(std::memory_order_relaxed); ++n) {
			if (m_resting.load(std::memory_order_relaxed)) {
				std::unique_lock<std::mutex> lock(m_rest_lock);
				m_rest_ended.wait(lock, [this] { return !m_resting.load() || !m_running.load(); });
				if (!m_running.load()) break;
				/* Counted on from now, as a stream started again. */
				origin = snurra_clock_us() - n * m_period * 1000000 / RATE;
				was_late = false;
			}
			const int64_t due = origin + n * m_period * 1000000 / RATE;
			const int64_t wait = due - snurra_clock_us();
			if (wait > 0) std::this_thread::sleep_for(std::chrono::microseconds(wait));
			std::fill(buffer.begin(), buffer.end(), 0.0f);
			const int64_t present = due + latency_us();
			const int64_t began = snurra_clock_us();
			render(buffer.data(), m_period, present);
			const int64_t ended = snurra_clock_us();
			if (ended - began > m_worst_render.load(std::memory_order_relaxed)) m_worst_render.store(ended - began, std::memory_order_relaxed);
			/* Done after the next period was due: a device buffering two
			 * would have played its last and found nothing. Once for a
			 * run of such: this one catches up where a device would have
			 * restarted. */
			const bool late = ended > due + period_us;
			if (late && !was_late) m_underruns.fetch_add(1, std::memory_order_relaxed);
			was_late = late;
			if (m_file && m_written < CAPTURE_LIMIT) {
				const int32_t frames = m_period;
				std::fwrite(&present, sizeof present, 1, m_file);
				std::fwrite(&frames, sizeof frames, 1, m_file);
				std::fwrite(buffer.data(), sizeof(float), buffer.size(), m_file);
				std::fflush(m_file);   /* a test reads it while this runs */
				m_written += long(sizeof present + sizeof frames + sizeof(float) * buffer.size());
			}
		}
		munlock(buffer.data(), buffer.size() * sizeof(float));
	}

	QString m_capture;
	int m_period = PERIOD;
	std::FILE *m_file = nullptr;
	long m_written = 0;
	std::atomic<bool> m_running{ false };
	std::atomic<bool> m_resting{ false };
	std::mutex m_rest_lock;
	std::condition_variable m_rest_ended;
	std::atomic<int> m_underruns{ 0 };
	std::atomic<int64_t> m_worst_render{ 0 };
	std::thread m_thread;
};

}

namespace {

/* One setting: the environment's, else the settings', else 0; within
 * [low, high]. */
int asked_number(const char *variable, const QString &key, int low, int high) {
	QString said = qEnvironmentVariable(variable);
	QString from = QString::fromLatin1(variable);
	if (said.isEmpty()) {
		said = QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(key).toString();
		from = key;
	}
	if (said.isEmpty()) return 0;
	bool number = false;
	const int value = said.trimmed().toInt(&number);
	if (!number) {
		qCWarning(snurra_output_log, "%s is \"%s\", not a number: not asked", qUtf8Printable(from), qUtf8Printable(said));
		return 0;
	}
	if (value < low || value > high)
		qCWarning(snurra_output_log, "%s is %d, outside %d..%d: %d asked", qUtf8Printable(from), value, low, high, std::clamp(value, low, high));
	return std::clamp(value, low, high);
}

}

snurra_period_asked snurra_asked_period() {
	snurra_period_asked asked;
	asked.frames = asked_number("SNURRA_PERIOD_FRAMES", QStringLiteral("audio/period_frames"), 16, 4096);
	asked.count = asked_number("SNURRA_PERIODS", QStringLiteral("audio/periods"), 2, 16);
	return asked;
}

bool snurra_audio_thread_realtime(const QString &who, int above) {
	const QString said_now = qEnvironmentVariable("SNURRA_REALTIME");
	const bool asked = said_now.isEmpty() ? QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("audio/realtime")).toBool()
	                                      : said_now != QLatin1String("0");
	if (!asked) return false;
	sched_param param{};
	param.sched_priority = sched_get_priority_min(SCHED_FIFO) + above;
	const int refused = pthread_setschedparam(pthread_self(), SCHED_FIFO, &param);
	if (!refused) {
		qCInfo(snurra_output_log, "%s: the audio thread, as asked, at real-time priority (SCHED_FIFO %d)", qUtf8Printable(who), param.sched_priority);
		return true;
	}
	/* Said once a process: every output started after says the same. */
	static std::atomic<bool> said{ false };
	if (!said.exchange(true)) {
		rlimit limit{};
		getrlimit(RLIMIT_RTPRIO, &limit);
		qCInfo(snurra_output_log, "%s: real-time priority %d asked and not allowed (%s; RLIMIT_RTPRIO %lld): an ordinary thread",
		       qUtf8Printable(who), param.sched_priority, std::strerror(refused), (long long)limit.rlim_cur);
	}
	return false;
}

void snurra_audio_lock(const void *at, size_t bytes, const QString &who) {
	if (bytes == 0 || mlock(at, bytes) == 0) return;
	const int error = errno;
	static std::atomic<bool> said{ false };
	if (!said.exchange(true))
		qCInfo(snurra_output_log, "%s: %zu bytes of the audio buffers not locked in memory (%s): they may be paged out", qUtf8Printable(who), bytes,
		       std::strerror(error));
}

int64_t snurra_heard_clock::next(int64_t measured, int frames, int rate) {
	const double period_us = double(frames) * 1e6 / rate;
	if (m_predicted > 0) {
		const double error = double(measured) - m_predicted;
		if (std::abs(error) < 2 * period_us) {
			m_errors[m_next] = error;
			m_next = (m_next + 1) % ERRORS;
			m_count = std::min(m_count + 1, ERRORS);
			double sorted[ERRORS];
			std::copy(m_errors, m_errors + m_count, sorted);
			std::nth_element(sorted, sorted + m_count / 2, sorted + m_count);
			m_predicted += sorted[m_count / 2] / 8;
			m_worst = std::max(m_worst, std::abs(error));
		} else {
			m_predicted = double(measured);
			m_count = 0;
			m_next = 0;   /* the next error is the first the median reads */
		}
	} else {
		m_predicted = double(measured);
		m_count = 0;
		m_next = 0;   /* the next error is the first the median reads */
	}
	const int64_t heard = int64_t(std::llround(m_predicted));
	m_predicted += period_us;   /* the frames now being written */
	return heard;
}

std::unique_ptr<snurra_output> snurra_open_output(const QString &spec) {
	if (spec == QLatin1String("null")) return std::make_unique<clocked_output>(QString());
	if (spec.startsWith(QLatin1String("capture:"))) return std::make_unique<clocked_output>(spec.mid(8));
#if SNURRA_ALSA
	if (spec.startsWith(QLatin1String("alsa:"))) return snurra_open_output_alsa(spec.mid(5));
#endif
#if SNURRA_AAUDIO
	if (spec == QLatin1String("aaudio")) return snurra_open_output_aaudio(false);
	if (spec == QLatin1String("aaudio:exclusive")) return snurra_open_output_aaudio(true);
	if (spec.startsWith(QLatin1String("aaudio:device="))) return snurra_open_output_aaudio(false, 0, spec.mid(14).toInt());
	if (spec.startsWith(QLatin1String("aaudio:drop="))) return snurra_open_output_aaudio(false, spec.mid(12).toInt());
#endif
#if SNURRA_QT_AUDIO
	if (spec == QLatin1String("qt")) return snurra_open_output_qt(QString());
	if (spec.startsWith(QLatin1String("qt:"))) return snurra_open_output_qt(spec.mid(3));
#endif
	return nullptr;
}

QList<snurra_output_device> snurra_output_devices() {
#if SNURRA_ALSA
	return snurra_output_devices_alsa();
#elif SNURRA_AAUDIO
	return snurra_output_devices_aaudio();
#else
	return {};
#endif
}
