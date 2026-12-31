//! @os android
/* Android alone, as snurra.pri's android {} block builds it: AAudio is
 * Android's. fmake reads the marker above. */

#include "snurra/output.h"

#include <QCoreApplication>
#include <QJniEnvironment>
#include <QJniObject>
#include <QtGlobal>

#include <aaudio/AAudio.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <ctime>
#include <thread>

#include "snurra/app_state.h"
#include "snurra/clock.h"

namespace {

/*
 * AAudio, Android's own audio path (project.md sec 3a): the engine is run
 * inside AAudio's data callback, on AAudio's real-time thread -- pull, as
 * ALSA's thread and every other backend here -- in low-latency mode,
 * shared by default and exclusive when asked (`aaudio:exclusive`), as sec
 * 3a has it: shared so other programs go on sounding, exclusive for the
 * lowest latency, by choice.
 *
 * Unlike QAudioSink this sees all the way down: AAudioStream_getTimestamp
 * gives the moment a known frame was presented, on CLOCK_MONOTONIC, which
 * is clock.h's clock, so the frames written after it are placed exactly
 * and through the same filter as ALSA's (snurra_heard_clock). AAudio's
 * own rules for the callback (AAudio.h): no allocation, no locks, no I/O;
 * AAudioStream_get*() is allowed, and is all this calls.
 *
 * A stream AAudio closes underneath -- headphones pulled, a route change,
 * the audio server restarting -- reports an error on another thread, which
 * may not close it either (AAudio.h); it is marked dead and the callback
 * stops calling the engine. A watcher of this output's own, outside every
 * AAudio callback, then closes it and opens a new one on whatever the
 * route now is, as Oboe does, and the engine goes on in it: the decks
 * never knew. The new stream is measured afresh (the heard clock
 * restarted), and must come at the same rate, the engine's; until one
 * opens, the watcher tries again every half second.
 */
class aaudio_output : public snurra_output {
public:
	aaudio_output(bool exclusive, int drop_ms, int device) : m_exclusive(exclusive), m_drop_ms(drop_ms), m_device(device) {}
	~aaudio_output() override {
		stop();
		if (m_stream) AAudioStream_close(m_stream);
	}

	bool open() {
		AAudioStreamBuilder *builder = nullptr;
		if (AAudio_createStreamBuilder(&builder) != AAUDIO_OK) return false;
		AAudioStreamBuilder_setDirection(builder, AAUDIO_DIRECTION_OUTPUT);
		if (m_device > 0) AAudioStreamBuilder_setDeviceId(builder, m_device);
		AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_FLOAT);
		AAudioStreamBuilder_setChannelCount(builder, 2);
		AAudioStreamBuilder_setSampleRate(builder, 48000);
		AAudioStreamBuilder_setPerformanceMode(builder, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
		AAudioStreamBuilder_setSharingMode(builder, m_exclusive ? AAUDIO_SHARING_MODE_EXCLUSIVE
		                                                        : AAUDIO_SHARING_MODE_SHARED);
		AAudioStreamBuilder_setDataCallback(builder, &aaudio_output::data, this);
		AAudioStreamBuilder_setErrorCallback(builder, &aaudio_output::error, this);
		const aaudio_result_t opened = AAudioStreamBuilder_openStream(builder, &m_stream);
		AAudioStreamBuilder_delete(builder);
		if (opened != AAUDIO_OK || !m_stream) {
			m_stream = nullptr;
			return false;
		}
		/* Headphones unplugged, and Android gives its default instead: what
		 * they were to hear alone is not for the room. Refused, and asked
		 * for again by the watcher until they are back. */
		if (m_device > 0 && AAudioStream_getDeviceId(m_stream) != m_device) {
			qWarning("snurra: aaudio gave device %d where %d was asked for: not used", int(AAudioStream_getDeviceId(m_stream)), m_device);
			AAudioStream_close(m_stream);
			m_stream = nullptr;
			return false;
		}
		/* What was granted, which need not be what was asked. */
		m_rate = AAudioStream_getSampleRate(m_stream);
		if (AAudioStream_getFormat(m_stream) != AAUDIO_FORMAT_PCM_FLOAT || AAudioStream_getChannelCount(m_stream) != 2
		    || m_rate <= 0)
			return false;
		/* The lowest latency that does not glitch: two bursts, the guide's
		 * starting point; AAudio clamps it to what it can do. */
		const int32_t burst = AAudioStream_getFramesPerBurst(m_stream);
		if (burst > 0) AAudioStream_setBufferSizeInFrames(m_stream, 2 * burst);
		m_period = std::max(1, int(burst));
		m_buffer = int(AAudioStream_getBufferSizeInFrames(m_stream));
		m_dry = 0;   /* a stream's own count */
		/* What was granted, said: exclusive asked for may come back shared. */
		const bool exclusive = AAudioStream_getSharingMode(m_stream) == AAUDIO_SHARING_MODE_EXCLUSIVE;
		qInfo("snurra: aaudio %s (%s asked), %d Hz, burst %d, buffer %d frames, %s",
		      exclusive ? "exclusive" : "shared", m_exclusive ? "exclusive" : "shared", m_rate,
		      int(burst), m_buffer.load(),
		      AAudioStream_getPerformanceMode(m_stream) == AAUDIO_PERFORMANCE_MODE_LOW_LATENCY ? "low latency"
		                                                                                       : "not low latency");
		return true;
	}

	bool start(render_t render) override {
		if (!m_stream) return false;
		m_render = std::move(render);
		if (AAudioStream_requestStart(m_stream) != AAUDIO_OK) return false;
		m_watching.store(true);
		m_watcher = std::thread([this] { snurra_name_thread("snurra aawatch"); watch(); });
		return true;
	}

	void stop() override {
		m_watching.store(false);
		if (m_watcher.joinable()) m_watcher.join();
		if (!m_stream) return;
		AAudioStream_requestStop(m_stream);
		/* After this the callback is not called again. */
		aaudio_stream_state_t now = AAUDIO_STREAM_STATE_UNINITIALIZED;
		AAudioStream_waitForStateChange(m_stream, AAUDIO_STREAM_STATE_STOPPING, &now, 1000000000LL);
	}

	/* Paused, not stopped: the stream kept, and its callbacks -- silence,
	 * 250 a second at a burst of 192 -- not asked for. The watcher looks
	 * less often meanwhile, and a stream it opens again stays paused. */
	void rest(bool resting) override {
		m_resting.store(resting);
		if (!m_stream || m_dead.load(std::memory_order_acquire)) return;
		if (resting) {
			const aaudio_result_t paused = AAudioStream_requestPause(m_stream);
			if (paused != AAUDIO_OK) qWarning("snurra: aaudio would not pause: %s", AAudio_convertResultToText(paused));
			return;
		}
		/* Its frames counted on from where it stopped, its clock anew. */
		m_clock.restart();
		const aaudio_result_t started = AAudioStream_requestStart(m_stream);
		if (started != AAUDIO_OK) {
			qWarning("snurra: aaudio would not start again: %s; opening it anew", AAudio_convertResultToText(started));
			m_error.store(started, std::memory_order_relaxed);
			m_dead.store(true, std::memory_order_release);
		}
	}

	int rate() const override { return m_rate; }
	int period() const override { return m_period; }
	int64_t latency_us() const override { return snurra_frames_to_us(m_buffer, m_rate); }
	int underruns() const override { return m_underruns.load(std::memory_order_relaxed); }
	QString name() const override {
		if (m_device > 0) return QStringLiteral("aaudio:device=%1").arg(m_device);
		return m_exclusive ? QStringLiteral("aaudio:exclusive") : QStringLiteral("aaudio");
	}

private:
	static aaudio_data_callback_result_t data(AAudioStream *stream, void *user, void *audio, int32_t frames) {
		aaudio_output *self = static_cast<aaudio_output *>(user);
		float *out = static_cast<float *>(audio);
		std::fill(out, out + 2 * frames, 0.0f);
		if (self->m_dead.load(std::memory_order_relaxed)) return AAUDIO_CALLBACK_RESULT_STOP;
		/* Run dry since: a burst deeper, up to a quarter of a second --
		 * the guide's own way, allowed in the callback. */
		const int32_t dry = AAudioStream_getXRunCount(stream);
		if (dry > self->m_dry) {
			self->m_underruns.fetch_add(dry - self->m_dry, std::memory_order_relaxed);
			if (const int deeper = self->m_buffer + self->m_period; deeper <= self->m_rate / 4) {
				const int32_t now = AAudioStream_setBufferSizeInFrames(stream, deeper);
				if (now > 0) self->m_buffer = now;
			}
		}
		self->m_dry = dry;
		self->m_render(out, frames, self->m_clock.next(self->measure(stream), frames, self->m_rate));
		return AAUDIO_CALLBACK_RESULT_CONTINUE;
	}

	static void error(AAudioStream *, void *user, aaudio_result_t error) {
		aaudio_output *self = static_cast<aaudio_output *>(user);
		self->m_error.store(error, std::memory_order_relaxed);
		self->m_dead.store(true, std::memory_order_release);
	}

	/* The watcher: a dead stream replaced, on no AAudio thread. */
	void watch() {
		snurra_name_thread("snurra aaudio");
		bool said = false;
		const auto started = std::chrono::steady_clock::now();
		while (m_watching.load()) {
			std::this_thread::sleep_for(std::chrono::milliseconds(m_resting.load() ? 1000 : m_stream ? 100 : 500));
			if (m_drop_ms > 0 && m_stream
			    && std::chrono::steady_clock::now() - started >= std::chrono::milliseconds(m_drop_ms)) {
				m_drop_ms = 0;
				qWarning("snurra: aaudio dropping the stream, as asked");
				error(m_stream, this, AAUDIO_ERROR_DISCONNECTED);
			}
			if (!m_dead.load(std::memory_order_acquire) || !m_watching.load()) continue;
			if (m_stream) {
				qWarning("snurra: aaudio stream lost (%s), reopening",
				         AAudio_convertResultToText(m_error.load(std::memory_order_relaxed)));
				AAudioStream_requestStop(m_stream);
				AAudioStream_close(m_stream);   /* no callback after this returns */
				m_stream = nullptr;
			}
			const int rate = m_rate;
			if (!open() || m_rate != rate) {
				if (m_stream) AAudioStream_close(m_stream);
				m_stream = nullptr;
				m_rate = rate;
				if (!said) qWarning("snurra: aaudio will not reopen at %d Hz yet; trying again", rate);
				said = true;
				continue;
			}
			said = false;
			m_clock.restart();
			m_dead.store(false, std::memory_order_release);
			if (m_resting.load()) qInfo("snurra: aaudio reopened, held until something plays");
			else if (AAudioStream_requestStart(m_stream) != AAUDIO_OK) m_dead.store(true, std::memory_order_release);
			else qInfo("snurra: aaudio reopened");
		}
	}

	/* When the first frame of this callback will be heard: frames written
	 * so far, against the frame AAudio last presented and when. */
	int64_t measure(AAudioStream *stream) const {
		const int64_t written = AAudioStream_getFramesWritten(stream);
		int64_t presented = 0;
		int64_t nanos = 0;
		if (AAudioStream_getTimestamp(stream, CLOCK_MONOTONIC, &presented, &nanos) == AAUDIO_OK)
			return nanos / 1000 + snurra_frames_to_us(written - presented, m_rate);
		/* Not yet started enough to say: what is queued, from now. */
		const int64_t read = AAudioStream_getFramesRead(stream);
		return snurra_clock_us() + snurra_frames_to_us(std::max<int64_t>(0, written - read), m_rate);
	}

	bool m_exclusive;
	int m_drop_ms;
	int m_device;   /* AudioDeviceInfo's id; 0 wherever Android routes to */
	AAudioStream *m_stream = nullptr;
	render_t m_render;
	snurra_heard_clock m_clock;
	int32_t m_dry = 0;   /* the stream's count of times it ran dry, last seen */
	std::atomic<int> m_underruns{ 0 };
	std::atomic<bool> m_dead{ false };
	std::atomic<aaudio_result_t> m_error{ AAUDIO_OK };
	std::atomic<bool> m_watching{ false };
	std::atomic<bool> m_resting{ false };
	std::thread m_watcher;
	int m_rate = 0;
	int m_period = 1;
	std::atomic<int> m_buffer{ 0 };   /* deeper from the callback, read by any */
};

}

std::unique_ptr<snurra_output> snurra_open_output_aaudio(bool exclusive, int drop_ms, int device) {
	auto output = std::make_unique<aaudio_output>(exclusive, drop_ms, device);
	if (!output->open()) return nullptr;
	return output;
}

/* What AudioManager lists as outputs, by Android's id, which holds until it
 * is unplugged; a call's earpiece and its kind left out. */
QList<snurra_output_device> snurra_output_devices_aaudio() {
	QList<snurra_output_device> all;
	const QJniObject context = QNativeInterface::QAndroidApplication::context();
	const QJniObject manager = context.callObjectMethod("getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;", QJniObject::fromString(QStringLiteral("audio")).object());
	if (!manager.isValid()) return all;
	constexpr jint OUTPUTS = 2;   /* AudioManager.GET_DEVICES_OUTPUTS */
	const QJniObject devices = manager.callObjectMethod("getDevices", "(I)[Landroid/media/AudioDeviceInfo;", OUTPUTS);
	if (!devices.isValid()) return all;
	QJniEnvironment env;
	const jobjectArray list = devices.object<jobjectArray>();
	for (jsize i = 0; i < env->GetArrayLength(list); ++i) {
		const QJniObject one = QJniObject::fromLocalRef(env->GetObjectArrayElement(list, i));
		const int id = one.callMethod<jint>("getId");
		QString kind;
		bool named = true;
		switch (one.callMethod<jint>("getType")) {   /* AudioDeviceInfo.TYPE_... */
		case 2: kind = QCoreApplication::translate("snurra_output", "Phone's speaker"); named = false; break;
		case 3: case 4: kind = QCoreApplication::translate("snurra_output", "Headphones"); named = false; break;
		case 5: case 6: kind = QCoreApplication::translate("snurra_output", "Line out"); break;
		case 8: case 26: case 27: kind = QCoreApplication::translate("snurra_output", "Bluetooth"); break;
		case 9: case 10: kind = QCoreApplication::translate("snurra_output", "HDMI"); break;
		case 11: case 12: case 22: kind = QCoreApplication::translate("snurra_output", "USB"); break;
		default: continue;
		}
		/* A phone's own bear the phone's name, which says nothing. */
		const QString product = named ? one.callObjectMethod("getProductName", "()Ljava/lang/CharSequence;").toString() : QString();
		all << snurra_output_device{ QStringLiteral("aaudio:device=%1").arg(id), product.isEmpty() ? kind : QStringLiteral("%1 (%2)").arg(kind, product) };
	}
	return all;
}
