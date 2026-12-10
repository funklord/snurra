#include "snurra/render.h"

#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QProgressDialog>
#include <QStandardPaths>
#include <QTimer>

#include <atomic>
#include <chrono>
#include <thread>

#include <algorithm>
#include <cmath>
#include <memory>

#include "snurra/source.h"
#include "snurra/timeline.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
}

namespace {
/* What FFmpeg says of a failure, in its words. */
QString said(int code) {
	char text[AV_ERROR_MAX_STRING_SIZE] = {};
	av_strerror(code, text, sizeof text);
	return QString::fromUtf8(text);
}

/* The encoder and the file, closed and freed however the render ends. */
struct encoding {
	AVFormatContext *format = nullptr;
	AVCodecContext *codec = nullptr;
	AVStream *stream = nullptr;
	AVFrame *frame = nullptr;
	AVPacket *packet = nullptr;
	bool opened = false;
	~encoding() {
		av_packet_free(&packet);
		av_frame_free(&frame);
		avcodec_free_context(&codec);
		if (format) {
			if (opened) avio_closep(&format->pb);
			avformat_free_context(format);
		}
	}
	/* Every packet the encoder has ready, into the file. */
	int drain() {
		for (;;) {
			const int got = avcodec_receive_packet(codec, packet);
			if (got == AVERROR(EAGAIN) || got == AVERROR_EOF) return 0;
			if (got < 0) return got;
			av_packet_rescale_ts(packet, codec->time_base, stream->time_base);
			packet->stream_index = stream->index;
			const int wrote = av_interleaved_write_frame(format, packet);
			if (wrote < 0) return wrote;
		}
	}
};
}   // namespace

bool snurra_render_set(const std::vector<snurra_tile_state> &states, const QString &path, const snurra_master_settings &master,
                       int rate, const std::function<bool(double done)> &progress, QString *error, const snurra_desk &desk) {
	auto fail = [&](const QString &why) {
		if (error) *error = why;
		QFile::remove(path);
		return false;
	};
	if (states.empty() || rate <= 0) return fail(QStringLiteral("nothing to render"));
	std::unique_ptr<snurra_source> source = snurra_open_timeline(states, rate, desk);
	if (!source || source->length() <= 0) return fail(QStringLiteral("the set has no length"));
	const int64_t length = source->length();

	encoding out;
	const QByteArray name = QFile::encodeName(path);
	int code = avformat_alloc_output_context2(&out.format, nullptr, "flac", name.constData());
	if (code < 0 || !out.format) return fail(QStringLiteral("no FLAC muxer: %1").arg(said(code)));
	const AVCodec *flac = avcodec_find_encoder(AV_CODEC_ID_FLAC);
	if (!flac) return fail(QStringLiteral("this FFmpeg has no FLAC encoder"));
	out.codec = avcodec_alloc_context3(flac);
	/* 24 bits, as a master is kept: FFmpeg's FLAC takes them as the top 24
	 * of 32. */
	out.codec->sample_fmt = AV_SAMPLE_FMT_S32;
	out.codec->bits_per_raw_sample = 24;
	out.codec->sample_rate = rate;
	av_channel_layout_default(&out.codec->ch_layout, 2);
	out.codec->time_base = AVRational{ 1, rate };
	if (out.format->oformat->flags & AVFMT_GLOBALHEADER) out.codec->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
	if ((code = avcodec_open2(out.codec, flac, nullptr)) < 0) return fail(QStringLiteral("the encoder: %1").arg(said(code)));
	out.stream = avformat_new_stream(out.format, nullptr);
	if (!out.stream) return fail(QStringLiteral("no stream"));
	out.stream->time_base = out.codec->time_base;
	if ((code = avcodec_parameters_from_context(out.stream->codecpar, out.codec)) < 0)
		return fail(QStringLiteral("the stream: %1").arg(said(code)));
	if ((code = avio_open(&out.format->pb, name.constData(), AVIO_FLAG_WRITE)) < 0)
		return fail(QStringLiteral("cannot write %1: %2").arg(path, said(code)));
	out.opened = true;
	if ((code = avformat_write_header(out.format, nullptr)) < 0) return fail(QStringLiteral("the header: %1").arg(said(code)));

	out.frame = av_frame_alloc();
	out.packet = av_packet_alloc();
	const int block = out.codec->frame_size > 0 ? out.codec->frame_size : 4096;
	out.frame->format = out.codec->sample_fmt;
	out.frame->sample_rate = rate;
	out.frame->nb_samples = block;
	av_channel_layout_copy(&out.frame->ch_layout, &out.codec->ch_layout);
	if ((code = av_frame_get_buffer(out.frame, 0)) < 0) return fail(QStringLiteral("a frame: %1").arg(said(code)));

	/* As it stood when the set was started: its level there, not easing. */
	snurra_master_stage stage;
	{
		std::vector<float> silence(size_t(2 * (rate / 50)), 0.0f);
		float peak = 0, least = 1;
		stage.run(silence.data(), int(silence.size() / 2), rate, master, peak, least);
	}
	std::vector<float> sound(size_t(2 * block));
	/* The encoder takes whole frames of `block` but the last, and a read
	 * may give fewer: what is read waits here until a frame is full. */
	std::vector<int32_t> waiting;
	int64_t read = 0, sent = 0;
	auto send = [&](int frames) {
		int code = av_frame_make_writable(out.frame);
		if (code < 0) return code;
		std::copy(waiting.begin(), waiting.begin() + 2 * frames, reinterpret_cast<int32_t *>(out.frame->data[0]));
		waiting.erase(waiting.begin(), waiting.begin() + 2 * frames);
		out.frame->nb_samples = frames;
		out.frame->pts = sent;
		sent += frames;
		if ((code = avcodec_send_frame(out.codec, out.frame)) < 0) return code;
		return out.drain();
	};
	for (;;) {
		const int n = source->read(sound.data(), block);
		if (n <= 0) {
			if (source->at_end() || read >= length) break;
			return fail(QStringLiteral("a track stopped short at %1 s").arg(double(read) / rate, 0, 'f', 1));
		}
		float peak = 0, least = 1;
		stage.run(sound.data(), n, rate, master, peak, least);
		for (int i = 0; i < 2 * n; ++i) {
			/* Rounded to the 24 bits kept, the top of 32. */
			const double v = std::clamp(double(sound[size_t(i)]), -1.0, 1.0 - 1.0 / 8388608.0);
			waiting.push_back(int32_t(std::lround(v * 8388608.0)) * 256);
		}
		read += n;
		while (int64_t(waiting.size()) >= 2 * int64_t(block))
			if ((code = send(block)) < 0) return fail(QStringLiteral("encoding: %1").arg(said(code)));
		if (progress && !progress(std::min(1.0, double(read) / double(length)))) return fail(QStringLiteral("stopped"));
	}
	if (!waiting.empty() && (code = send(int(waiting.size() / 2))) < 0) return fail(QStringLiteral("encoding: %1").arg(said(code)));
	if ((code = avcodec_send_frame(out.codec, nullptr)) < 0 || (code = out.drain()) < 0)
		return fail(QStringLiteral("encoding: %1").arg(said(code)));
	if ((code = av_write_trailer(out.format)) < 0) return fail(QStringLiteral("the trailer: %1").arg(said(code)));
	return true;
}

void snurra_render_asked(QWidget *parent, const std::vector<snurra_tile_state> &states, const snurra_master_settings &master,
                         int rate, const QString &named, const snurra_desk &desk, const QString &to) {
	if (states.empty()) return;
	const QString folder = QStandardPaths::writableLocation(QStandardPaths::MusicLocation);
	const QString path = !to.isEmpty() ? to
	                                   : QFileDialog::getSaveFileName(parent, QObject::tr("Render the set to FLAC"),
	                                                                  QDir(folder).filePath(named + QStringLiteral(" (set).flac")),
	                                                                  QObject::tr("FLAC (*.flac)"));
	if (path.isEmpty()) return;
	/* On a thread of its own, told the share done and whether to stop,
	 * the dialog polling both: no call into the window from it. */
	struct shared {
		std::atomic<int> permille{ 0 };
		std::atomic<bool> stop{ false };
		std::atomic<bool> finished{ false };
		bool made = false;
		QString error;
	};
	auto run = std::make_shared<shared>();
	QProgressDialog *dialog = new QProgressDialog(QObject::tr("Rendering %1").arg(QFileInfo(path).fileName()), QObject::tr("Stop"), 0, 1000, parent);
	dialog->setAttribute(Qt::WA_DeleteOnClose);
	dialog->setWindowModality(Qt::WindowModal);
	dialog->setMinimumDuration(0);
	std::thread([run, states, path, master, rate, desk] {
		run->made = snurra_render_set(states, path, master, rate, [run](double done) {
			run->permille.store(int(done * 1000));
			return !run->stop.load();
		}, &run->error, desk);
		run->finished.store(true, std::memory_order_release);
	}).detach();
	QTimer *poll = new QTimer(dialog);
	QObject::connect(dialog, &QProgressDialog::canceled, dialog, [run] { run->stop.store(true); });
	/* The window going -- the process ending with it -- stops the render
	 * and waits for it to remove what it began: a block is some 0.1 s of
	 * the set, so the wait is short. */
	QObject::connect(dialog, &QObject::destroyed, [run] {
		run->stop.store(true);
		for (int waited = 0; !run->finished.load(std::memory_order_acquire) && waited < 5000; waited += 5)
			std::this_thread::sleep_for(std::chrono::milliseconds(5));
	});
	QObject::connect(poll, &QTimer::timeout, dialog, [parent, run, dialog, path] {
		if (!run->finished.load(std::memory_order_acquire)) {
			dialog->setValue(run->permille.load());
			return;
		}
		dialog->close();
		if (!run->made && run->error != QLatin1String("stopped"))
			QMessageBox::warning(parent, QObject::tr("Render the set to FLAC"), QObject::tr("%1 was not made: %2").arg(path, run->error));
	});
	poll->start(100);
}
