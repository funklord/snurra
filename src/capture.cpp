#include "snurra/capture.h"

#include <QCoreApplication>
#include <QLoggingCategory>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <thread>
#include <vector>

#include "snurra/clock.h"
#include "snurra/source.h"
#include "snurra/app_state.h"

Q_LOGGING_CATEGORY(capture_log, "snurra.capture", QtInfoMsg)

namespace {
/* A file as a device: a period each time the clock says one would have
 * been captured, each one's time counted from the start and not measured,
 * as clocked_output does it (output.cpp). */
class file_capture : public snurra_capture {
public:
	explicit file_capture(const QString &path) : m_path(path), m_source(snurra_open_source(path, RATE, 0)) {}
	~file_capture() override { stop(); }

	bool ready() const { return m_source && !m_source->stand_in(); }

	bool start(came_t came) override {
		if (!ready() || m_thread.joinable()) return false;
		m_running = true;
		m_thread = std::thread([this, came = std::move(came)] { snurra_name_thread("snurra input"); run(came); });
		return true;
	}

	void stop() override {
		m_running = false;
		if (m_thread.joinable()) m_thread.join();
	}

	int rate() const override { return RATE; }
	int period() const override { return PERIOD; }
	QString name() const override { return QStringLiteral("file:") + m_path; }

private:
	static constexpr int RATE = 48000;
	static constexpr int PERIOD = 480;

	void run(const came_t &came) {
		std::vector<float> block(2 * PERIOD);
		const int64_t origin = snurra_clock_us();
		for (int64_t n = 0; m_running; ++n) {
			const int64_t captured = origin + n * PERIOD * 1000000 / RATE;
			const int64_t wait = captured + int64_t(PERIOD) * 1000000 / RATE - snurra_clock_us();
			if (wait > 0) std::this_thread::sleep_for(std::chrono::microseconds(wait));
			int got = 0, empty = 0;
			while (got < PERIOD && empty < 2) {
				const int one = m_source->read(block.data() + 2 * got, PERIOD - got);
				if (one > 0) {
					got += one;
					empty = 0;
				} else {
					m_source->seek(0);
					++empty;
				}
			}
			std::fill(block.begin() + 2 * got, block.end(), 0.0f);
			came(block.data(), PERIOD, captured);
		}
	}

	QString m_path;
	std::unique_ptr<snurra_source> m_source;
	std::atomic<bool> m_running{ false };
	std::thread m_thread;
};
}

QString snurra_capture_default() {
	const QString named = qEnvironmentVariable("SNURRA_INPUT");
	if (!named.isEmpty()) return named;
#if SNURRA_AAUDIO
	return QStringLiteral("aaudio");
#else
	return QStringLiteral("alsa:default");
#endif
}

std::unique_ptr<snurra_capture> snurra_open_capture(const QString &spec, QString *why) {
	QString said;
	std::unique_ptr<snurra_capture> made;
	if (spec.startsWith(QLatin1String("file:"))) {
		auto file = std::make_unique<file_capture>(spec.mid(5));
		if (file->ready()) made = std::move(file);
		else said = QCoreApplication::translate("snurra_capture", "The file cannot be read");
#if SNURRA_ALSA
	} else if (spec.startsWith(QLatin1String("alsa:"))) {
		made = snurra_open_capture_alsa(spec.mid(5), &said);
	} else if (spec == QLatin1String("system") || spec.startsWith(QLatin1String("system:"))) {
		made = snurra_open_capture_system(spec.mid(7), &said);
#endif
#if SNURRA_AAUDIO
	} else if (spec == QLatin1String("aaudio") || spec.startsWith(QLatin1String("aaudio:"))) {
		made = snurra_open_capture_aaudio(spec.mid(7).toInt(), &said);
#endif
	} else {
		said = QCoreApplication::translate("snurra_capture", "There is no input of that kind here");
	}
	if (made) qCInfo(capture_log, "sound comes in from %s, %d Hz, %d frames at a time", qUtf8Printable(made->name()), made->rate(), made->period());
	else qCWarning(capture_log, "no sound comes in from %s: %s", qUtf8Printable(spec), qUtf8Printable(said));
	if (why) *why = said;
	return made;
}

QList<snurra_capture_device> snurra_capture_devices() {
	QList<snurra_capture_device> all{ { snurra_capture_default(), QCoreApplication::translate("snurra_capture", "Default input") } };
#if SNURRA_ALSA
	all << snurra_capture_device{ QStringLiteral("system"), QCoreApplication::translate("snurra_capture", "What this computer plays") };
	all += snurra_capture_devices_alsa();
#endif
#if SNURRA_AAUDIO
	all += snurra_capture_devices_aaudio();
#endif
	return all;
}
