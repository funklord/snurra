#include "snurra/flac_file.h"

#include <QFile>

#include <algorithm>
#include <cmath>
#include <vector>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
}

/* The encoder and the file, closed and freed however it ends. */
struct snurra_flac_encoding {
	AVFormatContext *format = nullptr;
	AVCodecContext *codec = nullptr;
	AVStream *stream = nullptr;
	AVFrame *frame = nullptr;
	AVPacket *packet = nullptr;
	bool opened = false;
	int block = 0;
	double step = 8388608.0;   /* full scale, in the steps of its bits */
	int64_t sent = 0;
	/* The encoder takes whole frames of `block` but the last: what is
	 * written waits here until one is full. */
	std::vector<int32_t> waiting;
	~snurra_flac_encoding() {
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

snurra_flac_file::snurra_flac_file() = default;
snurra_flac_file::~snurra_flac_file() = default;

/* `what` failed, and what FFmpeg says of it. */
bool snurra_flac_file::failed(const QString &what, int code) {
	char text[AV_ERROR_MAX_STRING_SIZE] = {};
	av_strerror(code, text, sizeof text);
	m_error = QStringLiteral("%1: %2").arg(what, QString::fromUtf8(text));
	m_out.reset();
	return false;
}

bool snurra_flac_file::open(const QString &path, int rate, bool as_it_comes, int bits) {
	m_out = std::make_unique<snurra_flac_encoding>();
	m_frames = 0;
	m_error.clear();
	snurra_flac_encoding &out = *m_out;
	const QByteArray name = QFile::encodeName(path);
	int code = avformat_alloc_output_context2(&out.format, nullptr, "flac", name.constData());
	if (code < 0 || !out.format) return failed(QStringLiteral("no FLAC muxer"), code);
	const AVCodec *flac = avcodec_find_encoder(AV_CODEC_ID_FLAC);
	if (!flac) return failed(QStringLiteral("this FFmpeg has no FLAC encoder"), AVERROR_ENCODER_NOT_FOUND);
	out.codec = avcodec_alloc_context3(flac);
	/* 24 bits, as a master is kept: FFmpeg's FLAC takes them as the top 24
	 * of 32; 16 as they are. */
	out.codec->sample_fmt = bits == 16 ? AV_SAMPLE_FMT_S16 : AV_SAMPLE_FMT_S32;
	out.codec->bits_per_raw_sample = bits;
	out.step = bits == 16 ? 32768.0 : 8388608.0;
	out.codec->sample_rate = rate;
	av_channel_layout_default(&out.codec->ch_layout, 2);
	out.codec->time_base = AVRational{ 1, rate };
	if (out.format->oformat->flags & AVFMT_GLOBALHEADER) out.codec->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
	if ((code = avcodec_open2(out.codec, flac, nullptr)) < 0) return failed(QStringLiteral("the encoder"), code);
	out.stream = avformat_new_stream(out.format, nullptr);
	if (!out.stream) return failed(QStringLiteral("no stream"), AVERROR(ENOMEM));
	out.stream->time_base = out.codec->time_base;
	if ((code = avcodec_parameters_from_context(out.stream->codecpar, out.codec)) < 0) return failed(QStringLiteral("the stream"), code);
	if ((code = avio_open(&out.format->pb, name.constData(), AVIO_FLAG_WRITE)) < 0) return failed(QStringLiteral("cannot write %1").arg(path), code);
	out.opened = true;
	if (as_it_comes) out.format->flags |= AVFMT_FLAG_FLUSH_PACKETS;
	if ((code = avformat_write_header(out.format, nullptr)) < 0) return failed(QStringLiteral("the header"), code);

	out.frame = av_frame_alloc();
	out.packet = av_packet_alloc();
	out.block = out.codec->frame_size > 0 ? out.codec->frame_size : 4096;
	out.frame->format = out.codec->sample_fmt;
	out.frame->sample_rate = rate;
	out.frame->nb_samples = out.block;
	av_channel_layout_copy(&out.frame->ch_layout, &out.codec->ch_layout);
	if ((code = av_frame_get_buffer(out.frame, 0)) < 0) return failed(QStringLiteral("a frame"), code);
	return true;
}

/* The first `frames` waiting, to the encoder. */
bool snurra_flac_file::send(int frames) {
	snurra_flac_encoding &out = *m_out;
	int code = av_frame_make_writable(out.frame);
	if (code < 0) return failed(QStringLiteral("encoding"), code);
	if (out.codec->sample_fmt == AV_SAMPLE_FMT_S16) {
		int16_t *const into = reinterpret_cast<int16_t *>(out.frame->data[0]);
		for (int i = 0; i < 2 * frames; ++i) into[i] = int16_t(out.waiting[size_t(i)]);
	} else {
		std::copy(out.waiting.begin(), out.waiting.begin() + 2 * frames, reinterpret_cast<int32_t *>(out.frame->data[0]));
	}
	out.waiting.erase(out.waiting.begin(), out.waiting.begin() + 2 * frames);
	out.frame->nb_samples = frames;
	out.frame->pts = out.sent;
	out.sent += frames;
	if ((code = avcodec_send_frame(out.codec, out.frame)) < 0 || (code = out.drain()) < 0) return failed(QStringLiteral("encoding"), code);
	return true;
}

bool snurra_flac_file::write(const float *sound, int frames) {
	if (!m_out) return false;
	const double step = m_out->step;
	const int32_t top = m_out->codec->sample_fmt == AV_SAMPLE_FMT_S16 ? 1 : 256;
	for (int i = 0; i < 2 * frames; ++i) {
		/* Rounded to the bits kept, 24 as the top of 32. */
		const double v = std::clamp(double(sound[i]), -1.0, 1.0 - 1.0 / step);
		m_out->waiting.push_back(int32_t(std::lround(v * step)) * top);
	}
	m_frames += frames;
	while (int(m_out->waiting.size()) >= 2 * m_out->block)
		if (!send(m_out->block)) return false;
	return true;
}

bool snurra_flac_file::finish() {
	if (!m_out) return false;
	if (!m_out->waiting.empty() && !send(int(m_out->waiting.size() / 2))) return false;
	int code = avcodec_send_frame(m_out->codec, nullptr);
	if (code < 0 || (code = m_out->drain()) < 0) return failed(QStringLiteral("encoding"), code);
	if ((code = av_write_trailer(m_out->format)) < 0) return failed(QStringLiteral("the trailer"), code);
	m_out->opened = false;
	if ((code = avio_closep(&m_out->format->pb)) < 0) return failed(QStringLiteral("the file"), code);
	m_out.reset();
	return true;
}
