//! @os android
/* Android alone, as snurra.pri's android {} block builds it. */

#include "snurra/capture.h"

#include <QCoreApplication>
#include <QJniEnvironment>
#include <QJniObject>
#include <QLoggingCategory>

#include <aaudio/AAudio.h>

#include <algorithm>
#include <atomic>
#include <ctime>
#include <vector>

#include "snurra/clock.h"
#include "snurra/output.h"

Q_LOGGING_CATEGORY(capture_aaudio_log, "snurra.capture.aaudio", QtInfoMsg)

namespace {
/*
 * AAudio's input stream, its data callback on AAudio's own thread. Its
 * preset is left as AAudio has it, voice recognition: the one Android's
 * compatibility rules hold to a flat response with no noise suppression
 * and no automatic gain, so music comes in as it is in the room. Opened
 * stereo, which AAudio makes of a microphone's one channel.
 */
class aaudio_capture : public snurra_capture {
public:
	explicit aaudio_capture(int device) : m_device(device) {}
	~aaudio_capture() override {
		stop();
		if (m_stream) AAudioStream_close(m_stream);
	}

	bool open(QString *why) {
		AAudioStreamBuilder *builder = nullptr;
		if (AAudio_createStreamBuilder(&builder) != AAUDIO_OK) return false;
		AAudioStreamBuilder_setDirection(builder, AAUDIO_DIRECTION_INPUT);
		if (m_device > 0) AAudioStreamBuilder_setDeviceId(builder, m_device);
		AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_FLOAT);
		AAudioStreamBuilder_setChannelCount(builder, 2);
		AAudioStreamBuilder_setSampleRate(builder, 48000);
		AAudioStreamBuilder_setPerformanceMode(builder, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
		AAudioStreamBuilder_setSharingMode(builder, AAUDIO_SHARING_MODE_SHARED);
		AAudioStreamBuilder_setDataCallback(builder, &aaudio_capture::data, this);
		AAudioStreamBuilder_setErrorCallback(builder, &aaudio_capture::error, this);
		const aaudio_result_t opened = AAudioStreamBuilder_openStream(builder, &m_stream);
		AAudioStreamBuilder_delete(builder);
		if (opened != AAUDIO_OK || !m_stream) {
			m_stream = nullptr;
			*why = QString::fromLatin1(AAudio_convertResultToText(opened));
			return false;
		}
		m_rate = AAudioStream_getSampleRate(m_stream);
		m_period = std::max(1, int(AAudioStream_getFramesPerBurst(m_stream)));
		m_channels = AAudioStream_getChannelCount(m_stream);
		if (AAudioStream_getFormat(m_stream) != AAUDIO_FORMAT_PCM_FLOAT || m_rate <= 0 || m_channels < 1 || m_channels > 2) {
			*why = QCoreApplication::translate("snurra_capture", "Android gave a kind of sound snurra does not take");
			return false;
		}
		/* For a one-channel stream's frames in both, off the callback. */
		m_both.resize(2 * size_t(std::max(8192, AAudioStream_getBufferCapacityInFrames(m_stream))));
		return true;
	}

	bool start(came_t came) override {
		if (!m_stream || m_came) return false;
		m_came = std::move(came);
		return AAudioStream_requestStart(m_stream) == AAUDIO_OK;
	}

	void stop() override {
		if (!m_stream || !m_came) return;
		AAudioStream_requestStop(m_stream);
		aaudio_stream_state_t now = AAUDIO_STREAM_STATE_UNINITIALIZED;
		AAudioStream_waitForStateChange(m_stream, AAUDIO_STREAM_STATE_STOPPING, &now, 1000000000LL);
		/* No callback once it is closed, whatever state it was in. */
		AAudioStream_close(m_stream);
		m_stream = nullptr;
		m_came = nullptr;
	}

	int rate() const override { return m_rate; }
	int period() const override { return m_period; }
	QString name() const override { return m_device > 0 ? QStringLiteral("aaudio:%1").arg(m_device) : QStringLiteral("aaudio"); }
	bool lost() const override { return m_lost; }

private:
	static aaudio_data_callback_result_t data(AAudioStream *stream, void *user, void *audio, int32_t frames) {
		aaudio_capture *self = static_cast<aaudio_capture *>(user);
		const float *in = static_cast<const float *>(audio);
		/* When this block's first frame was captured: read so far, against
		 * the frame the device last captured and when. */
		const int64_t read = AAudioStream_getFramesRead(stream);
		int64_t frame = 0, nanos = 0;
		int64_t captured = snurra_clock_us() - snurra_frames_to_us(frames, self->m_rate);
		if (AAudioStream_getTimestamp(stream, CLOCK_MONOTONIC, &frame, &nanos) == AAUDIO_OK)
			captured = nanos / 1000 + snurra_frames_to_us(read - frame, self->m_rate);
		captured = self->m_clock.next(captured, frames, self->m_rate);
		if (self->m_channels == 2) {
			self->m_came(in, frames, captured);
			return AAUDIO_CALLBACK_RESULT_CONTINUE;
		}
		const int most = int(self->m_both.size() / 2);
		for (int from = 0; from < frames; from += most) {
			const int count = std::min(most, int(frames) - from);
			for (int i = 0; i < count; ++i) self->m_both[size_t(2 * i)] = self->m_both[size_t(2 * i + 1)] = in[from + i];
			self->m_came(self->m_both.data(), count, captured + snurra_frames_to_us(from, self->m_rate));
		}
		return AAUDIO_CALLBACK_RESULT_CONTINUE;
	}

	/* A headset pulled, another app's call: whoever holds this opens
	 * another, on what Android then routes to. */
	static void error(AAudioStream *, void *user, aaudio_result_t result) {
		qCWarning(capture_aaudio_log, "the input is gone: %s", AAudio_convertResultToText(result));
		static_cast<aaudio_capture *>(user)->m_lost = true;
	}

	int m_device;
	AAudioStream *m_stream = nullptr;
	came_t m_came;
	snurra_heard_clock m_clock;
	std::vector<float> m_both;
	int m_rate = 48000, m_period = 1, m_channels = 2;
	std::atomic<bool> m_lost{ false };
};
}

std::unique_ptr<snurra_capture> snurra_open_capture_aaudio(int device, QString *why) {
	auto made = std::make_unique<aaudio_capture>(device);
	if (!made->open(why)) return nullptr;
	return made;
}

/* What AudioManager lists as inputs, by Android's id, which holds until it
 * is unplugged. */
QList<snurra_capture_device> snurra_capture_devices_aaudio() {
	QList<snurra_capture_device> all;
	const QJniObject context = QNativeInterface::QAndroidApplication::context();
	const QJniObject manager = context.callObjectMethod("getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;", QJniObject::fromString(QStringLiteral("audio")).object());
	if (!manager.isValid()) return all;
	constexpr jint INPUTS = 1;   /* AudioManager.GET_DEVICES_INPUTS */
	const QJniObject devices = manager.callObjectMethod("getDevices", "(I)[Landroid/media/AudioDeviceInfo;", INPUTS);
	if (!devices.isValid()) return all;
	QJniEnvironment env;
	const jobjectArray list = devices.object<jobjectArray>();
	for (jsize i = 0; i < env->GetArrayLength(list); ++i) {
		const QJniObject one = QJniObject::fromLocalRef(env->GetObjectArrayElement(list, i));
		const int id = one.callMethod<jint>("getId"), type = one.callMethod<jint>("getType");
		QString kind;
		switch (type) {   /* AudioDeviceInfo.TYPE_... */
		case 15: kind = QCoreApplication::translate("snurra_capture", "Phone's microphone"); break;
		case 3: kind = QCoreApplication::translate("snurra_capture", "Headset's microphone"); break;
		case 7: kind = QCoreApplication::translate("snurra_capture", "Bluetooth microphone"); break;
		case 5: case 6: kind = QCoreApplication::translate("snurra_capture", "Line in"); break;
		case 11: case 12: case 22: kind = QCoreApplication::translate("snurra_capture", "USB"); break;
		default: continue;   /* a call's, the radio's, what it plays itself */
		}
		const QString product = one.callObjectMethod("getProductName", "()Ljava/lang/CharSequence;").toString();
		/* A phone has two or three of its own, told apart by where. */
		const QString where = type == 15 ? one.callObjectMethod("getAddress", "()Ljava/lang/String;").toString() : product;
		all << snurra_capture_device{ QStringLiteral("aaudio:%1").arg(id), where.isEmpty() ? kind : QStringLiteral("%1 (%2)").arg(kind, where) };
	}
	return all;
}
