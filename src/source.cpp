#include "snurra/source.h"
#include "snurra/beats.h"
#include "snurra/name_order.h"
#include "snurra/live_input.h"
#include "snurra/moved.h"
#include "snurra/names.h"
#include "snurra/set_file.h"

#include "snurra/bytes_input.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QMimeData>
#include <QHash>
#include <QMutex>
#include <QMimeDatabase>
#include <QSet>
#include <QLoggingCategory>
#include <QRegularExpression>
#include <QUrl>

#include <algorithm>
#include <chrono>
#include <mutex>
#include <thread>
#include <numeric>
#include <cmath>
#include <vector>

#ifdef SNURRA_OPENMPT
#include <libopenmpt/libopenmpt.h>
#endif

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/intreadwrite.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
}

/* A container's chapters, in order, from the sound's zero. */
static std::vector<snurra_chapter> chapters_in(const AVFormatContext *format);

namespace {

Q_LOGGING_CATEGORY(source_log, "snurra.source", QtInfoMsg)

/* FFmpeg's words for a code; a stream's index, not being an error, is
 * the decoder for it failing to open. */
QString av_error(int code) {
	if (code >= 0) return QStringLiteral("stream %1's decoder did not open").arg(code);
	char text[AV_ERROR_MAX_STRING_SIZE] = {};
	av_strerror(code, text, sizeof text);
	return QString::fromUtf8(text);
}

/* What every generated source shares: a length, a position, and a sample
 * for each frame. */
class generated_source : public snurra_source {
public:
	explicit generated_source(int64_t length) : m_length(length) {}

	int read(float *out, int frames) override {
		const int n = int(std::min<int64_t>(frames, m_length - m_position));
		for (int i = 0; i < n; ++i) sample(m_position + i, out + 2 * i);
		m_position += n;
		return std::max(0, n);
	}
	bool at_end() const override { return m_position >= m_length; }
	void seek(int64_t frame) override { m_position = std::clamp<int64_t>(frame, 0, m_length); }
	int64_t position() const override { return m_position; }
	int64_t length() const override { return m_length; }
	void set_length(int64_t frames) override {
		m_length = std::max<int64_t>(0, frames);
		m_position = std::min(m_position, m_length);
	}

protected:
	virtual void sample(int64_t frame, float *lr) const = 0;

private:
	int64_t m_length;
	int64_t m_position = 0;
};

class silence : public generated_source {
public:
	using generated_source::generated_source;
	bool stand_in() const override { return true; }

protected:
	void sample(int64_t, float *lr) const override { lr[0] = lr[1] = 0; }
};

class tone : public generated_source {
public:
	tone(double hz, int rate, int64_t length) : generated_source(length), m_step(2 * M_PI * hz / rate) {}

protected:
	void sample(int64_t frame, float *lr) const override {
		/* The phase from the frame itself, so a seek lands in phase. */
		lr[0] = lr[1] = float(0.2 * std::sin(m_step * double(frame)));
	}

private:
	double m_step;
};

class wrapped_ramp : public generated_source {
public:
	using generated_source::generated_source;

protected:
	void sample(int64_t frame, float *lr) const override {
		/* At half scale: two at full scale summed in a dmix clip. */
		lr[0] = float(0.5 * double(frame % int64_t(SNURRA_WRAPPED_RAMP_SCALE)) / SNURRA_WRAPPED_RAMP_SCALE);
		lr[1] = 0.5f;
	}
};

class ramp : public generated_source {
public:
	using generated_source::generated_source;

protected:
	void sample(int64_t frame, float *lr) const override {
		lr[0] = float(double(frame) / SNURRA_RAMP_SCALE);
		lr[1] = 1.0f;
	}
};

/*
 * A file, through FFmpeg: demuxed, decoded and resampled to stereo float
 * at the engine's rate. A seek goes to the key frame before the target and
 * decodes forward, dropping what comes before it, so the next read starts
 * at the very frame asked for -- which a handover's taker relies on to
 * sound in step with the giver.
 */
class ffmpeg_source : public snurra_source {
public:
	ffmpeg_source(int rate) : m_rate(rate) {}

	~ffmpeg_source() override {
		swr_free(&m_swr);
		av_channel_layout_uninit(&m_swr_layout);
		avcodec_free_context(&m_codec);
		avformat_close_input(&m_format);
		av_packet_free(&m_packet);
		av_frame_free(&m_frame);
	}

	/* A file, or a URL; `interrupted` gives up a network wait -- in the
	 * opening as in every read after it -- for a close or a seek. */
	bool open(const QString &path, std::function<bool()> interrupted = nullptr) {
		m_interrupted = std::move(interrupted);
		m_format = avformat_alloc_context();
		if (!m_format) return false;
		m_format->interrupt_callback.opaque = this;
		m_format->interrupt_callback.callback = [](void *opaque) -> int {
			const ffmpeg_source *self = static_cast<const ffmpeg_source *>(opaque);
			return self->m_interrupted && self->m_interrupted() ? 1 : 0;
		};
		const int code = snurra_avformat_open(&m_format, path);
		if (code < 0) {
			qCWarning(source_log, "%s cannot be opened: %s", qPrintable(path), qPrintable(av_error(code)));
			return false;
		}
		return open_streams(true);
	}

	/*
	 * Over bytes that may still be arriving: FFmpeg reads through
	 * read_bytes() below, which waits for what is missing, so this blocks
	 * until the format is known -- the deferred start -- and the decoding
	 * after it stalls where the bytes stop.
	 */
	bool open(std::shared_ptr<snurra_bytes> bytes, const QString &name, std::function<bool()> interrupted) {
		m_interrupted = interrupted;
		m_format = m_input.open(std::move(bytes), name, std::move(interrupted));
		return m_format && open_streams(false);
	}

	void set_interrupt(std::function<bool()> interrupted) override { m_interrupted = std::move(interrupted); }
	std::vector<snurra_chapter> chapters() const override { return chapters_in(m_format); }

	/* The decoder and resampler for stream `index`, the one read from here
	 * on; what came before is closed. */
	bool open_codec(int index) {
		avcodec_free_context(&m_codec);
		swr_free(&m_swr);
		if (index < 0 || index >= int(m_format->nb_streams)) return false;
		const AVCodec *codec = avcodec_find_decoder(m_format->streams[index]->codecpar->codec_id);
		if (!codec) return false;
		m_stream = index;
		const AVStream *stream = m_format->streams[m_stream];
		/* A stem kept down so that the loudest of them fits (stem_sum.h):
		 * the mix, its first sound, is as it was. */
		const AVDictionaryEntry *level = !m_audio_streams.empty() && m_audio_streams[0] != index ? av_dict_get(m_format->metadata, "SNURRA_STEMS_LEVEL", nullptr, 0) : nullptr;
		m_level = level ? QByteArray(level->value).toFloat() : 1.0f;
		if (!(m_level > 0 && m_level < 16)) m_level = 1.0f;
		m_codec = avcodec_alloc_context3(codec);

		if (!m_codec || avcodec_parameters_to_context(m_codec, stream->codecpar) < 0) return false;
		if (avcodec_open2(m_codec, codec, nullptr) < 0) return false;
		if (!make_resampler()) return false;

		/*
		 * How far before a target a seek starts decoding. A lossy codec's
		 * frame overlaps the one before it (MDCT overlap-add), and MP3 also
		 * borrows bits from earlier frames, so a decoder restarted at the
		 * target gives different samples for a frame or two: the right
		 * place, the wrong sound -- a glitch on a cue, and two different
		 * signals summed in a handover's crossfade. So four codec frames
		 * before it, or the codec's own seek pre-roll where it states one
		 * (Opus: 80 ms); and a resampler's filter needs its history too.
		 * Played-through and seeked must give the same samples.
		 */
		{
			const AVCodecDescriptor *descriptor = avcodec_descriptor_get(m_codec->codec_id);
			const AVCodecParameters *parameters = stream->codecpar;
			int64_t preroll_in = 0;
			if (descriptor && (descriptor->props & AV_CODEC_PROP_LOSSY)) {
				const int64_t frame = parameters->frame_size > 0 ? parameters->frame_size : 2048;
				preroll_in = std::max<int64_t>(parameters->seek_preroll, 4 * frame);
			}
			if (m_codec->sample_rate != m_rate) preroll_in += 256;
			m_preroll = m_codec->sample_rate > 0 ? av_rescale(preroll_in, m_rate, m_codec->sample_rate) : 0;
		}
		return true;
	}

	QStringList audio_tracks() const override { return m_audio_streams.size() > 1 ? m_audio_names : QStringList(); }
	int audio_track() const override {
		for (size_t i = 0; i < m_audio_streams.size(); ++i)
			if (m_audio_streams[i] == m_stream) return int(i);
		return -1;
	}
	/* Takes effect from the next seek, which the deck makes at once. */
	bool choose_audio_track(int track) override {
		if (track < 0 || track >= int(m_audio_streams.size()) || m_audio_streams[size_t(track)] == m_stream) return false;
		const int was = m_stream;
		const bool opened = open_codec(m_audio_streams[size_t(track)]);
		if (!opened) open_codec(was);
		/* Its packets are of another length than those of the sound before:
		 * a stem's FLAC placed by its mix's AAC was up to 2 ms out of step
		 * after every seek. Learnt from the front, as at the opening. */
		m_packet_frames = 0;
		/* From before nought, where a codec's priming is. */
		const AVRational base = m_format->streams[m_stream]->time_base;
		if (may_learn() && av_seek_frame(m_format, m_stream, -av_rescale_q(1, AVRational{ 1, 1 }, base), AVSEEK_FLAG_BACKWARD) >= 0) learn_packets();
		return opened;
	}

	bool open_streams(bool find_info) {
		if (find_info) {
			const int code = avformat_find_stream_info(m_format, nullptr);
			if (code < 0) {
				qCWarning(source_log, "%s: its streams cannot be read: %s", m_format->url, qPrintable(av_error(code)));
				return false;
			}
		}
		/* Every sound track a decoder exists for, named by its language
		 * and title; FFmpeg's best (the default-marked, else the most
		 * channels) plays first. */
		for (unsigned i = 0; i < m_format->nb_streams; ++i) {
			const AVStream *in = m_format->streams[i];
			if (in->codecpar->codec_type != AVMEDIA_TYPE_AUDIO || !avcodec_find_decoder(in->codecpar->codec_id)) continue;
			QStringList said;
			if (const AVDictionaryEntry *language = av_dict_get(in->metadata, "language", nullptr, 0))
				said << QString::fromUtf8(language->value);
			if (const AVDictionaryEntry *title = av_dict_get(in->metadata, "title", nullptr, 0))
				said << QString::fromUtf8(title->value);
			if (said.isEmpty()) said << QStringLiteral("track %1").arg(m_audio_streams.size() + 1);
			m_audio_streams.push_back(int(i));
			m_audio_names << said.join(QStringLiteral(", "));
		}
		const int best = av_find_best_stream(m_format, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
		if (!open_codec(best)) {
			/* A film with no sound comes here too, and plays as silence. */
			qCInfo(source_log, "%s (%s): no sound stream this FFmpeg decodes (%s)", m_format->url,
			       m_format->iformat ? m_format->iformat->name : "?", qPrintable(av_error(best)));
			return false;
		}
		m_packet = av_packet_alloc();
		m_frame = av_frame_alloc();
		if (!m_packet || !m_frame) return false;
		const AVStream *stream = m_format->streams[m_stream];

		if (stream->duration > 0)
			m_length = av_rescale_q(stream->duration, stream->time_base, AVRational{ 1, m_rate });
		else if (m_format->duration > 0)
			m_length = av_rescale(m_format->duration, m_rate, AV_TIME_BASE);
		if (may_learn()) learn_packets();
		/* Only from bytes all here: read for its end, a file still
		 * arriving would wait for its last bytes before playing its first.
		 * All of them, not its last 256 KiB: an .m4a's index at its end is
		 * fetched first, and the ten seconds read back from there -- far
		 * more than that in a film -- were not, and opening waited. */
		snurra_bytes *bytes = m_input.bytes();
		if (!bytes || (bytes->size() > 0 && bytes->has(0, bytes->size()))) find_end();
		else qCDebug(source_log, "%s: still arriving, its end is not read for: the length is the container's", m_format->url);
		seek(0);
		qCDebug(source_log, "%s (%s): sound by %s at %d Hz, %lld frames at %d Hz", m_format->url,
		        m_format->iformat ? m_format->iformat->name : "?", m_codec->codec ? m_codec->codec->name : "?",
		        m_codec->sample_rate, static_cast<long long>(m_length), m_rate);
		return true;
	}

	int read(float *out, int frames) override {
		m_waiting = false;
		while (pending_frames() < size_t(frames) && !m_ended && !m_waiting) decode_some();
		int n = int(std::min(pending_frames(), size_t(frames)));
		/* Not past the end the packets say: a codec's padding is not audio. */
		if (m_exact_length) n = int(std::max<int64_t>(0, std::min<int64_t>(n, m_length - m_position)));
		std::copy(m_pending.begin() + 2 * m_pending_from, m_pending.begin() + 2 * (m_pending_from + n), out);
		if (m_level != 1.0f)
			for (int i = 0; i < 2 * n; ++i) out[i] *= m_level;
		m_pending_from += n;
		m_position += n;
		if (m_pending_from > 65536) {
			m_pending.erase(m_pending.begin(), m_pending.begin() + 2 * m_pending_from);
			m_pending_from = 0;
		}
		return n;
	}

	bool at_end() const override {
		return (m_ended && pending_frames() == 0) || (m_exact_length && m_position >= m_length);
	}

	void seek(int64_t frame) override {
		const AVStream *stream = m_format->streams[m_stream];
		/* From a pre-roll before the target, decoded and dropped, so the
		 * target's samples are the ones played-through gives (see m_preroll). */
		int64_t ts = av_rescale_q(std::max<int64_t>(0, frame - m_preroll), AVRational{ 1, m_rate }, stream->time_base);
		if (stream->start_time != AV_NOPTS_VALUE) ts += stream->start_time;
		/* A wait given up leaves the byte reader in error; a seek starts
		 * it afresh. */
		if (m_format->pb) {
			m_format->pb->error = 0;
			m_format->pb->eof_reached = 0;
		}
		av_seek_frame(m_format, m_stream, ts, AVSEEK_FLAG_BACKWARD);
		avcodec_flush_buffers(m_codec);
		make_resampler();
		m_pending.clear();
		m_pending_from = 0;
		m_ended = false;
		m_waiting = false;
		m_draining = false;
		m_position = frame;
		m_trim_to = frame;
		m_skip = 0;
		m_front_pts = AV_NOPTS_VALUE;
		m_place_next = true;
		m_untimed = 0;
	}

	int64_t position() const override { return m_position; }
	int64_t length() const override { return m_length; }

private:
	/* Its first packets here, so that reading them waits for nothing. */
	bool may_learn() const { return !m_input.bytes() || m_input.bytes()->has(0, std::min<int64_t>(m_input.bytes()->size(), 262144)); }

	/*
	 * Matroska, WebM and FLV write times in whole milliseconds, 48 samples
	 * at 48 kHz, so a packet's time says only about where it is; and a
	 * seek to the front of an Opus one has the decoder give the pre-skip it
	 * drops when played from opening. What YouTube hands out as .webm
	 * played 7.5 ms early after any seek against played through, 0.5 ms more
	 * or less from packet to packet (the holder's mixes, 2026-12-20). But
	 * the packets are all one length, so a time that is nearly right names
	 * its packet exactly, and the packet's number its place. Learnt from the
	 * first few, before anything has been sought: how long one is, and how
	 * far the written times are from the places. Where they do not agree --
	 * Vorbis, whose blocks are of two lengths -- the times stand as they are.
	 */
	/* Times fine enough to say each sample, and still whole milliseconds:
	 * an MP4 made of what was an FLV or a Matroska keeps their rounding, its
	 * 1024 samples said to be 1014 or 1058, and a seek in it was up to 18
	 * samples out. Its index says so, with nothing read. */
	bool uneven_times() {
		AVStream *const stream = m_format->streams[m_stream];
		const int64_t frames = stream->codecpar->frame_size;
		const int count = std::min(avformat_index_get_entries_count(stream), 64);
		if (frames <= 0 || count < 16) return false;
		const AVRational samples{ 1, m_codec->sample_rate };
		/* From the second: the first's time is often cut to nought. */
		const int64_t first = avformat_index_get_entry(stream, 1)->timestamp;
		for (int i = 2; i < count; ++i)
			if (std::llabs(av_rescale_q(avformat_index_get_entry(stream, i)->timestamp - first, stream->time_base, samples) - (i - 1) * frames) > 1) return true;
		return false;
	}

	void learn_packets() {
		const AVStream *stream = m_format->streams[m_stream];
		const AVCodecParameters *parameters = stream->codecpar;
		const int rate = m_codec->sample_rate;
		m_packet_frames = 0;
		if (rate <= 0 || !m_format->pb || !(m_format->pb->seekable & AVIO_SEEKABLE_NORMAL)
		    || (int64_t(stream->time_base.num) * rate <= stream->time_base.den && !uneven_times()))
			return;
		const bool opus = parameters->codec_id == AV_CODEC_ID_OPUS;
		const int64_t dropped = opus ? parameters->initial_padding : 0;
		int64_t frames = opus ? 0 : parameters->frame_size;
		/* FLAC says its own in its header: the least and the most samples
		 * a block has, one number where all are alike. */
		if (parameters->codec_id == AV_CODEC_ID_FLAC && parameters->extradata_size >= 4) {
			const uint8_t *const header = parameters->extradata;
			const int least = header[0] << 8 | header[1], most = header[2] << 8 | header[3];
			frames = least == most ? most : 0;
		}
		std::vector<int64_t> times;
		for (int packets = 0; packets < 400 && times.size() < 9 && av_read_frame(m_format, m_packet) >= 0; ++packets) {
			if (m_packet->stream_index == m_stream) {
				if (m_packet->pts == AV_NOPTS_VALUE) {
					av_packet_unref(m_packet);
					return;
				}
				if (opus && frames == 0) frames = av_rescale_q(m_packet->duration, stream->time_base, AVRational{ 1, rate });
				times.push_back(av_rescale_q(m_packet->pts, stream->time_base, AVRational{ 1, rate }));
			}
			av_packet_unref(m_packet);
		}
		if (times.size() < 9 || frames <= 0) return;
		/* The first is not asked: its time is often cut to nought. */
		std::vector<int64_t> off;
		for (size_t i = 1; i < times.size(); ++i) off.push_back(times[i] - (int64_t(i) * frames - dropped));
		std::sort(off.begin(), off.end());
		const int64_t tick = std::max<int64_t>(av_rescale_q(1, stream->time_base, AVRational{ 1, rate }), rate / 1000 + 1);
		if (off.back() - off.front() > 2 * tick) {
			qCDebug(source_log, "%s: packets not of one length (%lld apart); placed by their times",
			        m_format->url, static_cast<long long>(off.back() - off.front()));
			return;
		}
		m_packet_frames = frames;
		m_packet_tick = tick;
		m_packet_dropped = dropped;
		m_packet_off = off[off.size() / 2];
		qCDebug(source_log, "%s: packets of %lld samples, times %lld late, %lld dropped at the front", m_format->url,
		        static_cast<long long>(frames), static_cast<long long>(m_packet_off), static_cast<long long>(dropped));
	}

	/* Where a packet's first sample is, in the sound's own samples, by its
	 * written time: a whole number of packets where that is as near as the
	 * times can say, else -- after a gap -- what the time says. */
	int64_t packet_place(int64_t pts) const {
		const AVStream *stream = m_format->streams[m_stream];
		const AVRational samples{ 1, m_codec->sample_rate };
		const int64_t said = av_rescale_q(pts, stream->time_base, samples) - m_packet_off + m_packet_dropped;
		const int64_t whole = std::llround(double(said) / double(m_packet_frames)) * m_packet_frames;
		const bool near = std::llabs(whole - said) <= 2 * m_packet_tick;
		/* The first packet's own time may be further out than that. */
		return (near || said < m_packet_frames / 2 ? std::max<int64_t>(0, whole) : said) - m_packet_dropped;
	}

	/*
	 * The length, from the last packets rather than the stream's duration:
	 * Opus counts its pre-skip in the duration and MP3 its padding, and an
	 * AAC file in MP4 ends its last packet early -- 256 of 1024 samples --
	 * where the decoder still gives the whole frame. The end is the last
	 * packet's pts and duration, less what its side data says to discard
	 * -- unless the packet is already short by it: Ogg shortens the last
	 * packet's duration and names the discard too (Opus 312 + 648 = 960),
	 * MP3 keeps the full 1152 and names 47. So a last packet as long as the
	 * one before it still holds its padding, and a shorter one does not.
	 * The source plays to there and no further. Read from near the end, a
	 * bounded number of packets; a file that will not seek keeps the
	 * duration's guess.
	 */
	void find_end() {
		const AVStream *stream = m_format->streams[m_stream];
		const int64_t origin = stream->start_time != AV_NOPTS_VALUE ? stream->start_time : 0;
		int64_t guess = stream->duration > 0 ? stream->duration + origin
		                                     : av_rescale_q(m_format->duration, AV_TIME_BASE_Q, stream->time_base);
		if (guess <= 0) return;
		const int64_t back = av_rescale_q(10 * AV_TIME_BASE, AV_TIME_BASE_Q, stream->time_base);
		if (avformat_seek_file(m_format, m_stream, INT64_MIN, std::max<int64_t>(0, guess - back), INT64_MAX, 0) < 0)
			return;
		int64_t end = AV_NOPTS_VALUE;
		int64_t previous = 0;
		int64_t end_in = 0;   /* in the sound's own samples, where its packets are known */
		for (int packets = 0; packets < 100000 && av_read_frame(m_format, m_packet) >= 0; ++packets) {
			if (m_packet->stream_index == m_stream && m_packet->pts != AV_NOPTS_VALUE && m_packet->duration > 0) {
				int64_t here = m_packet->pts + m_packet->duration;
				size_t size = 0;
				const uint8_t *skip = av_packet_get_side_data(m_packet, AV_PKT_DATA_SKIP_SAMPLES, &size);
				const bool whole = m_packet->duration >= previous;
				previous = m_packet->duration;
				if (whole && skip && size >= 8 && m_codec->sample_rate > 0) {
					const int64_t trailing = int64_t(AV_RL32(skip + 4));
					here -= av_rescale_q(trailing, AVRational{ 1, m_codec->sample_rate }, stream->time_base);
					if (m_packet_frames > 0) end_in = std::max(end_in, packet_place(m_packet->pts) + m_packet_frames - trailing);
				} else if (m_packet_frames > 0) {
					end_in = std::max(end_in, packet_place(m_packet->pts) + m_packet_frames);
				}
				end = std::max(end, here);
			}
			av_packet_unref(m_packet);
		}
		if (end == AV_NOPTS_VALUE || end <= origin) return;
		if (m_packet_frames > 0)
			m_length = av_rescale(end_in, m_rate, m_codec->sample_rate);
		else
			m_length = av_rescale_q(end - origin, stream->time_base, AVRational{ 1, m_rate });
		m_exact_length = true;
	}

	size_t pending_frames() const { return m_pending.size() / 2 - m_pending_from; }

	/*
	 * The resampler for what is decoded: the decoder's word for it at
	 * first, and again from each frame where the frame says otherwise. On
	 * FFmpeg 9.0 (Android's release kit, 2026-11-13) an Opus frame's
	 * layout was not the decoder's, a resampler made for one read the
	 * other as planes it did not have, and the deck's reader died in
	 * swr_convert on a null plane.
	 */
	bool make_resampler(const AVChannelLayout *layout = nullptr, int format = -1, int rate = 0) {
		swr_free(&m_swr);
		if (!layout) layout = &m_codec->ch_layout;
		if (format < 0) format = m_codec->sample_fmt;
		if (rate <= 0) rate = m_codec->sample_rate;
		av_channel_layout_uninit(&m_swr_layout);
		av_channel_layout_copy(&m_swr_layout, layout);
		m_swr_format = format;
		m_swr_rate = rate;
		AVChannelLayout stereo = AV_CHANNEL_LAYOUT_STEREO;
		if (swr_alloc_set_opts2(&m_swr, &stereo, AV_SAMPLE_FMT_FLT, m_rate, layout, AVSampleFormat(format), rate, 0, nullptr) < 0)
			return false;
		/* Its filter longer than FFmpeg's own 32 frames, and open to 0.985
		 * of the way up: at 44.1 to 48 kHz that kept a tone of 20 kHz 25 dB
		 * over what it folded back to and took half a decibel off it, and
		 * so keeps 98 dB and all of it (project.md {#stretch-sound}). */
		av_opt_set_int(m_swr, "filter_size", 128, 0);
		av_opt_set_double(m_swr, "cutoff", 0.985, 0);
		return swr_init(m_swr) >= 0;
	}

	/* One more frame decoded and resampled onto the pending samples, or
	 * the end noted. */
	void decode_some() {
		const int got = avcodec_receive_frame(m_codec, m_frame);
		if (got == 0) {
			m_bad_frames = 0;
			append(m_frame);
			av_frame_unref(m_frame);
			return;
		}
		if (got == AVERROR_EOF) {
			append(nullptr);   /* what the resampler still holds */
			m_ended = true;
			return;
		}
		/* A frame that does not decode -- a damaged MP3's, an AAC's -- is
		 * passed over, as one sent that does not is: the tune goes on after
		 * it rather than ending there. Many in a row is no tune. */
		if (got != AVERROR(EAGAIN)) {
			constexpr int MOST_BAD = 64;
			if (++m_bad_frames <= MOST_BAD) {
				qCInfo(source_log, "%s: a frame does not decode (%s): passed over", m_format->url, qPrintable(av_error(got)));
				return;
			}
			qCWarning(source_log, "%s: %d frames in a row do not decode: taken as its end", m_format->url, MOST_BAD);
			m_ended = true;
			return;
		}
		if (m_draining) {
			m_ended = true;
			return;
		}
		/* The decoder wants input. */
		for (;;) {
			const int read = av_read_frame(m_format, m_packet);
			if (read < 0 && m_interrupted && m_interrupted()) {
				/* A wait for bytes given up: not the end, only a pause. */
				m_waiting = true;
				return;
			}
			if (read < 0) {
				avcodec_send_packet(m_codec, nullptr);
				m_draining = true;
				return;
			}
			/* A packet cut short by a wait given up comes back marked
			 * corrupt; decoded, it would put garbage in the stream. */
			if ((m_packet->flags & AV_PKT_FLAG_CORRUPT) && m_interrupted && m_interrupted()) {
				av_packet_unref(m_packet);
				m_waiting = true;
				return;
			}
			const bool ours = m_packet->stream_index == m_stream;
			if (ours && m_place_next && m_front_pts == AV_NOPTS_VALUE) {
				/* The first packet after a seek, to tell its first frame by. */
				m_front_pts = m_packet->pts;
				m_front_duration = m_packet->duration;
			}
			if (ours) avcodec_send_packet(m_codec, m_packet);
			av_packet_unref(m_packet);
			if (ours) return;
		}
	}

	void append(const AVFrame *frame) {
		if (frame
		    && (frame->format != m_swr_format || frame->sample_rate != m_swr_rate
		        || av_channel_layout_compare(&frame->ch_layout, &m_swr_layout) != 0)
		    && !make_resampler(&frame->ch_layout, frame->format, frame->sample_rate))
			return;
		if (!m_swr) return;
		int in = frame ? frame->nb_samples : 0;
		const uint8_t *planes[AV_NUM_DATA_POINTERS] = {};
		if (frame)
			for (int i = 0; i < AV_NUM_DATA_POINTERS && i < frame->ch_layout.nb_channels; ++i)
				planes[i] = frame->extended_data[i];
		/*
		 * A frame with no time cannot be placed: after an HLS seek the first
		 * AAC frame of the segment has none (2026-11-14), and placed as it
		 * was it played from the segment's start, 2 s before the target.
		 * So it is dropped, and the next frame with a time is placed --
		 * after a seek past the start only, and sixteen at most, so a
		 * stream with no times at all still plays as it did.
		 */
		if (m_place_next && frame && m_trim_to > 0 && frame->pts == AV_NOPTS_VALUE
		    && frame->best_effort_timestamp == AV_NOPTS_VALUE && m_untimed < 16) {
			++m_untimed;
			return;
		}
		if (m_place_next && frame) {
			m_place_next = false;
			const int skip = place(frame);
			if (skip > 0) {
				/* Into the frame: the resampler starts on its grid. */
				const int bytes = av_get_bytes_per_sample(AVSampleFormat(frame->format));
				const bool planar = av_sample_fmt_is_planar(AVSampleFormat(frame->format));
				const int channels = frame->ch_layout.nb_channels;
				for (int i = 0; i < (planar ? channels : 1) && i < AV_NUM_DATA_POINTERS; ++i)
					planes[i] += size_t(skip) * size_t(bytes) * size_t(planar ? 1 : channels);
				in -= skip;
			}
		}
		const int room = swr_get_out_samples(m_swr, in);
		if (room > 0) {
			const size_t at = m_pending.size();
			m_pending.resize(at + 2 * size_t(room));
			uint8_t *out = reinterpret_cast<uint8_t *>(m_pending.data() + at);
			const int made = swr_convert(m_swr, &out, room, frame ? planes : nullptr, in);
			m_pending.resize(at + 2 * size_t(std::max(0, made)));
		}
		/* The drop may span several decoded frames when the key frame is
		 * far before the target. */
		const size_t drop = size_t(std::min<int64_t>(m_skip, int64_t(pending_frames())));
		m_pending_from += drop;
		m_skip -= int64_t(drop);
	}

	/*
	 * The first frame decoded after a seek says where its samples really
	 * are. Its own pts, not best_effort_timestamp: when the decoder drops
	 * a codec's priming (MP3's encoder delay, AAC's, Opus's pre-skip) it
	 * moves the frame's pts past what it dropped, and the guessed
	 * timestamp does not follow -- read, it drops the priming twice.
	 *
	 * From there, two corrections, so a seek lands on the frame played
	 * through would have, to a fraction:
	 *  - resampling, input sample a maps to output frame a * out / in, a
	 *    whole frame only on a grid (every 147 input samples at 44.1 kHz
	 *    into 48); a resampler restarted off the grid plays up to half a
	 *    frame early or late, so it restarts on the next grid point;
	 *  - what lies before the target is dropped, and if the data starts
	 *    after it, silence fills the gap rather than the data being moved.
	 * Returns how many input samples to skip in this frame.
	 */
	int place(const AVFrame *frame) {
		const AVStream *stream = m_format->streams[m_stream];
		int64_t pts = frame->pts != AV_NOPTS_VALUE ? frame->pts : frame->best_effort_timestamp;
		if (pts == AV_NOPTS_VALUE) return 0;
		if (stream->start_time != AV_NOPTS_VALUE) pts -= stream->start_time;
		const int in_rate = frame->sample_rate > 0 ? frame->sample_rate : m_codec->sample_rate;
		int64_t first_in = av_rescale_q(pts, stream->time_base, AVRational{ 1, in_rate });
		/*
		 * The decoder dropped the priming from the front of the first frame
		 * without moving its pts past it -- FFmpeg 7.1 does so for MP3 (told
		 * by the packet's side data) and Opus (by its header's pre-skip),
		 * and shortens the frame's own duration for one and not the other.
		 * So the packet decides: a frame at the first packet's pts that is
		 * shorter than that packet had the difference dropped from its
		 * front; a frame whose pts was moved does not match.
		 */
		const int64_t origin = stream->start_time != AV_NOPTS_VALUE ? stream->start_time : 0;
		const AVRational base = stream->time_base;
		const bool first_packet = pts + origin == m_front_pts && m_front_duration > 0;
		if (first_packet && (int64_t(frame->nb_samples) * base.den) % (int64_t(in_rate) * base.num) != 0
		    && origin == 0 && m_front_pts % m_front_duration == 0) {
			/*
			 * A raw stream in a time base too coarse for its frames: AC3 at
			 * 44.1 kHz in 1/90000, 3134.69 ticks a frame, counted as 3134.
			 * Its timestamps are whole packet durations summed, so the pts
			 * a seek lands on lags by 0.69 ticks a frame -- 50 frames by
			 * the fifth second. The frame's index is exact, though, and so
			 * is the position it gives.
			 */
			first_in = m_front_pts / m_front_duration * frame->nb_samples;
		} else if (first_packet) {
			const int64_t whole = av_rescale_q(m_front_duration, base, AVRational{ 1, in_rate });
			if (whole > frame->nb_samples) first_in += whole - frame->nb_samples;
		}
		if (m_packet_frames > 0 && m_front_pts != AV_NOPTS_VALUE) {
			first_in = packet_place(m_front_pts);
			/* From opening the decoder drops the pre-skip itself; from a
			 * seek back to the front it does not, and it is dropped here,
			 * as lying before nought. */
			if (first_in < 0 && frame->nb_samples < m_packet_frames) first_in += m_packet_frames - frame->nb_samples;
		}

		const int64_t common = std::gcd(int64_t(in_rate), int64_t(m_rate));
		const int64_t per_in = in_rate / common;
		const int64_t per_out = m_rate / common;
		int64_t aligned_in = first_in;
		if (per_in > 1) {
			aligned_in = first_in >= 0 ? (first_in + per_in - 1) / per_in * per_in : -((-first_in) / per_in * per_in);
			if (aligned_in - first_in >= frame->nb_samples) aligned_in = first_in;   /* no grid point here */
		}
		const int skip = int(aligned_in - first_in);
		const int64_t first_out = aligned_in % per_in == 0 ? aligned_in / per_in * per_out
		                                                    : av_rescale(aligned_in, m_rate, in_rate);
		if (first_out > m_trim_to) {
			const size_t gap = size_t(first_out - m_trim_to);
			m_pending.insert(m_pending.begin() + 2 * m_pending_from, 2 * gap, 0.0f);
			m_skip = 0;
		} else {
			m_skip = m_trim_to - first_out;
		}
		return skip;
	}

	/* FFmpeg's reads, from bytes that may still be arriving: what is not
	 * here yet is waited for, and the wait given up when interrupted. */
	snurra_bytes_input m_input;   /* first, so it goes last: the format reads through it */
	std::function<bool()> m_interrupted;
	bool m_waiting = false;   /* the last read gave up a wait for bytes */

	int m_rate;
	AVFormatContext *m_format = nullptr;
	AVCodecContext *m_codec = nullptr;
	SwrContext *m_swr = nullptr;
	AVChannelLayout m_swr_layout{};   /* what m_swr was made for */
	int m_swr_format = -1;
	int m_swr_rate = 0;
	AVPacket *m_packet = nullptr;
	AVFrame *m_frame = nullptr;
	std::vector<int> m_audio_streams;   /* the sound tracks, by stream index */
	float m_level = 1;   /* what is read is turned up by */
	QStringList m_audio_names;
	int m_stream = -1;
	int64_t m_length = 0;
	bool m_exact_length = false;
	int64_t m_position = 0;
	std::vector<float> m_pending;
	size_t m_pending_from = 0;
	bool m_ended = false;
	bool m_draining = false;
	int m_bad_frames = 0;   /* in a row that did not decode */
	bool m_place_next = false;
	int m_untimed = 0;   /* frames with no time dropped before placing, since the seek */
	int64_t m_trim_to = 0;
	int64_t m_skip = 0;   /* frames still to drop to reach m_trim_to */
	/* For times too coarse to place by (learn_packets): how long each packet
	 * is, 0 where that is not so, the pre-skip and how late the times are. */
	int64_t m_packet_frames = 0;
	int64_t m_packet_tick = 0;   /* how far its time may be from its place, in samples */
	int64_t m_packet_dropped = 0;
	int64_t m_packet_off = 0;
	int64_t m_preroll = 0;   /* frames decoded and dropped before a seek's target */
	int64_t m_front_pts = AV_NOPTS_VALUE;   /* the first packet after a seek */
	int64_t m_front_duration = 0;
};

#ifdef SNURRA_OPENMPT
/*
 * A tracker module, rendered by libopenmpt where FFmpeg cannot open one:
 * the Android kit's FFmpeg is built without it (project.md, Android).
 * The module is read whole -- a few hundred kilobytes as a rule, refused
 * past MAX_BYTES -- and rendered at the engine's rate, played once
 * through, its loops not repeated.
 */
class module_source : public snurra_source {
public:
	static constexpr int64_t MAX_BYTES = 64 << 20;

	explicit module_source(int rate) : m_rate(rate) {}
	~module_source() override {
		if (m_module) openmpt_module_destroy(m_module);
	}

	bool open(const QByteArray &data, const QString &name) {
		int error = 0;
		const char *said = nullptr;
		m_module = openmpt_module_create_from_memory2(data.constData(), size_t(data.size()), openmpt_log_func_silent,
		                                              nullptr, openmpt_error_func_ignore, nullptr, &error, &said, nullptr);
		if (!m_module) {
			qCInfo(source_log, "%s: not a module libopenmpt plays either (error %d: %s)", qPrintable(name), error,
			       said ? said : "?");
			openmpt_free_string(said);
			return false;
		}
		openmpt_free_string(said);
		m_length = std::llround(openmpt_module_get_duration_seconds(m_module) * m_rate);
		qCDebug(source_log, "%s: a module by libopenmpt, %lld frames at %d Hz", qPrintable(name),
		        static_cast<long long>(m_length), m_rate);
		return true;
	}

	int read(float *out, int frames) override {
		if (frames <= 0 || m_position >= m_length) return 0;
		const int wanted = int(std::min<int64_t>(frames, m_length - m_position));
		const int n = int(openmpt_module_read_interleaved_float_stereo(m_module, m_rate, size_t(wanted), out));
		if (n <= 0) m_length = m_position;   /* its end came early: the length was its guess */
		m_position += std::max(0, n);
		return std::max(0, n);
	}
	bool at_end() const override { return m_position >= m_length; }

	/* libopenmpt's seek is to a row, near the time asked; from a row at
	 * or before the frame, what lies between is rendered and dropped, so
	 * the next read starts at the frame exactly. */
	void seek(int64_t frame) override {
		frame = std::clamp<int64_t>(frame, 0, m_length);
		double seconds = std::max(0.0, double(frame) / m_rate - 0.5);
		int64_t at = std::llround(openmpt_module_set_position_seconds(m_module, seconds) * m_rate);
		if (at > frame) at = std::llround(openmpt_module_set_position_seconds(m_module, 0.0) * m_rate);
		std::vector<float> dropped(2 * 4096);
		while (at < frame) {
			const size_t n = openmpt_module_read_interleaved_float_stereo(
			        m_module, m_rate, size_t(std::min<int64_t>(4096, frame - at)), dropped.data());
			if (n == 0) break;
			at += int64_t(n);
		}
		m_position = frame;
	}
	int64_t position() const override { return m_position; }
	int64_t length() const override { return m_length; }

private:
	int m_rate;
	openmpt_module *m_module = nullptr;
	int64_t m_length = 0;
	int64_t m_position = 0;
};

/* Tried after FFmpeg by the name alone, so that a broken MP3 is not read
 * whole a second time. */
bool module_name(const QString &name) {
	static const QSet<QString> kinds{ QStringLiteral("xm"), QStringLiteral("s3m"), QStringLiteral("it"),
		                          QStringLiteral("mod"), QStringLiteral("mptm") };
	return kinds.contains(QFileInfo(name).suffix().toLower());
}

std::unique_ptr<snurra_source> open_module(const QByteArray &data, const QString &name, int rate) {
	auto module = std::make_unique<module_source>(rate);
	if (!module->open(data, name)) return nullptr;
	return module;
}

std::unique_ptr<snurra_source> open_module_file(const QString &path, int rate) {
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly) || file.size() > module_source::MAX_BYTES) return nullptr;
	return open_module(file.readAll(), path, rate);
}

/* Read whole before a frame plays: bytes still arriving are waited for,
 * until `interrupted` gives the wait up. A has() that says no -- the
 * default -- is not taken for absence: the deck's own reader of a file
 * says so, and its module played three minutes of stand-in silence
 * (the emulator, 2026-12-15). */
std::unique_ptr<snurra_source> open_module_bytes(const std::shared_ptr<snurra_bytes> &bytes, const QString &name,
                                                 int rate, const std::function<bool()> &interrupted) {
	if (!bytes) return nullptr;
	int64_t size = bytes->size();
	while (size < 0 && !(interrupted && interrupted())) {
		bytes->wait(50);
		size = bytes->size();
	}
	if (size <= 0 || size > module_source::MAX_BYTES) {
		qCInfo(source_log, "%s: not read as a module, being %lld bytes", qPrintable(name), static_cast<long long>(size));
		return nullptr;
	}
	QByteArray data(int(size), Qt::Uninitialized);
	for (int64_t at = 0; at < size;) {
		const int64_t got = bytes->read(at, reinterpret_cast<uint8_t *>(data.data()) + at, size - at);
		if (got < 0) return nullptr;
		if (got == 0) {
			if (interrupted && interrupted()) return nullptr;
			bytes->want(at);
			bytes->wait(50);
			continue;
		}
		at += got;
	}
	return open_module(data, name, rate);
}
#endif

}

void snurra_bytes::wait(int ms) {
	std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}

std::unique_ptr<snurra_source> snurra_open_source(std::shared_ptr<snurra_bytes> bytes, const QString &name, int rate,
                                                  std::function<bool()> interrupted) {
	auto source = std::make_unique<ffmpeg_source>(rate);
	if (source->open(bytes, name, interrupted)) return source;
#ifdef SNURRA_OPENMPT
	if (module_name(name))
		if (std::unique_ptr<snurra_source> module = open_module_bytes(bytes, name, rate, interrupted)) return module;
#endif
	return nullptr;
}

QString snurra_music_folder() {
	const QString given = qEnvironmentVariable("SNURRA_MUSIC");
	return given.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::MusicLocation) : given;
}

bool snurra_is_url(const QString &name) {
	static const QRegularExpression url(QStringLiteral("^[A-Za-z][A-Za-z0-9+.-]+://"));
	return url.match(name).hasMatch();
}

/* Kinds FFmpeg plays that a type database may not know: Qt's own,
 * which Android uses, types WavPack, TTA, APE, E-AC-3, a DVD's VOB and
 * every tracker module but MOD as octet-stream, and the desktop's
 * shared-mime-info has no CAF (Qt 6.12, Debian, measured 2026-12-15).
 * Modules, MOD too, only where they play: FFmpeg built with libopenmpt,
 * or libopenmpt built into snurra, as its Android build does for the
 * kit's FFmpeg, which has not got it. */
int snurra_playable_by_extension(const QString &suffix) {
	static const QSet<QString> plain{ QStringLiteral("wv"), QStringLiteral("tta"), QStringLiteral("ape"),
		                          QStringLiteral("eac3"), QStringLiteral("vob"), QStringLiteral("dts"),
		                          QStringLiteral("mpc"), QStringLiteral("tak"), QStringLiteral("dsf"),
		                          QStringLiteral("caf"), QStringLiteral("ts") };
	/* Named as sound and not played: FFmpeg reads no MIDI, and a .mid
	 * taken said it could not be played. */
	static const QSet<QString> never{ QStringLiteral("mid"), QStringLiteral("midi") };
	if (never.contains(suffix.toLower())) return 0;
	static const QSet<QString> modules{ QStringLiteral("xm"), QStringLiteral("s3m"), QStringLiteral("it"),
		                            QStringLiteral("mod"), QStringLiteral("mptm") };
#ifdef SNURRA_OPENMPT
	static const bool openmpt = true;   /* libopenmpt built in: module_source */
#else
	static const bool openmpt = av_find_input_format("libopenmpt") != nullptr;
#endif
	const QString lower = suffix.toLower();
	if (modules.contains(lower)) return openmpt ? 1 : 0;
	return plain.contains(lower) ? 1 : -1;
}

/* A folder's own files are only those it plays: by the name's type, so a
 * cover or a cue sheet beside the tracks makes no tile. Nor a playlist,
 * though shared-mime-info files .m3u, .pls and .asx under audio/: the
 * first is known as text, and the other two are named, having no text
 * among their ancestors in Qt's database (measured, Qt 6.8). */
namespace {
/* A type is told by a name's ending, so once for each ending: asked of ten
 * thousand tunes, Qt opened the desktop's descriptions of types as often. */
bool told_by_ending(const QString &path, QHash<QString, bool> &known, QMutex &lock, bool (*ask)(const QString &)) {
	const QString ending = QFileInfo(path).suffix().toLower();
	if (ending.isEmpty()) return ask(path);
	{
		QMutexLocker hold(&lock);
		if (const auto found = known.constFind(ending); found != known.constEnd()) return found.value();
	}
	const bool is = ask(QStringLiteral("name.") + ending);
	QMutexLocker hold(&lock);
	if (known.size() > 4000) known.clear();
	known.insert(ending, is);
	return is;
}

bool playable_asked(const QString &path) {
	/* Asked by its ending first: Android's Qt knows no .m3u as text, and 96
	 * of them stood among a phone's tunes (the holder, 2026-12-19). */
	if (snurra_is_playlist(path)) return false;
	static const QMimeDatabase types;
	/* Asked by the ending before the type: .ts, an MPEG transport stream
	 * -- a recording off the air, a stream's segments -- is Qt Linguist's
	 * XML to the type database, and was left out of folders and refused
	 * as a drop (measured, Qt 6.8, 2026-12-24). */
	const int by_extension = snurra_playable_by_extension(QFileInfo(path).suffix().toLower());
	if (by_extension >= 0) return by_extension == 1;
	const QMimeType type = types.mimeTypeForFile(path, QMimeDatabase::MatchExtension);
	const QString name = type.name();
	if (type.inherits(QStringLiteral("text/plain")) || type.inherits(QStringLiteral("application/xml"))
	    || name == QLatin1String("audio/x-scpls") || name == QLatin1String("audio/x-ms-asx"))
		return false;
	return name.startsWith(QLatin1String("audio/")) || name.startsWith(QLatin1String("video/"))
	       || name == QLatin1String("application/ogg");
}
}

bool snurra_playable_by_name(const QString &path) {
	static QHash<QString, bool> known;
	static QMutex lock;
	return told_by_ending(path, known, lock, playable_asked);
}

bool snurra_video_by_name(const QString &path) {
	static QHash<QString, bool> known;
	static QMutex lock;
	return told_by_ending(path, known, lock, [](const QString &name) {
		static const QMimeDatabase types;
		return types.mimeTypeForFile(name, QMimeDatabase::MatchExtension).name().startsWith(QLatin1String("video/"));
	});
}

bool snurra_dropped_part(const QMimeData *mime, qint64 &from_us, qint64 &to_us) {
	if (!mime || !mime->hasFormat(QLatin1String(SNURRA_PART_MIME))) return false;
	const QList<QByteArray> said = mime->data(QLatin1String(SNURRA_PART_MIME)).split('\n');
	bool from_read = false, to_read = false;
	const qint64 from = said.value(0).toLongLong(&from_read), to = said.value(1).toLongLong(&to_read);
	if (!from_read || !to_read || from < 0 || (to >= 0 && to <= from)) return false;
	from_us = from;
	to_us = to;
	return true;
}

/*
 * A file dropped by itself is taken by the rule a folder's files are (the
 * holder, 2026-12-24: drops that "should be refused"): sound or video by
 * its name, or a set. A text file, a picture or a cue sheet dragged from a
 * file manager is no tune; taken, it replaced what a deck or a tile held
 * with "snurra cannot play this" (seen in Xvfb, 2026-12-24).
 */
static bool dropped_file_taken(const QString &path) {
	return snurra_playable_by_name(path) || snurra_is_set(path);
}

QStringList snurra_dropped(const QMimeData *mime, int folder_most) {
	QStringList found;
	if (!mime) return found;
	if (mime->hasFormat(QLatin1String(SNURRA_FILES_MIME)))
		return QString::fromUtf8(mime->data(QLatin1String(SNURRA_FILES_MIME))).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
	QList<QUrl> urls = mime->urls();
	/* Some programs drag a link as text alone. */
	if (urls.isEmpty() && snurra_is_url(mime->text().trimmed())) urls << QUrl(mime->text().trimmed());
	for (const QUrl &url : urls) {
		if (!url.isLocalFile()) {
			if (url.isValid() && snurra_is_url(url.toString())) found << url.toString();
			continue;
		}
		const QFileInfo info(url.toLocalFile());
		if (info.isFile() && snurra_is_playlist(info.absoluteFilePath())) {
			found << snurra_playlist(info.absoluteFilePath());
		} else if (info.isFile() && dropped_file_taken(info.absoluteFilePath())) {
			found << info.absoluteFilePath();
		} else if (info.isFile()) {
			qCInfo(source_log, "%s dropped and left out: by its name it is not sound, video, a playlist or a set", qUtf8Printable(info.absoluteFilePath()));
		} else if (info.isDir()) {
			/* A folder of albums, not a home: what is looked at is capped
			 * too, so a drop of / does not walk the disk on the UI thread. */
			constexpr int LOOKED_AT_MOST = 4096;
			int looked_at = 0;
			QStringList inside;
			QDirIterator it(info.absoluteFilePath(), QDir::Files | QDir::Readable, QDirIterator::Subdirectories);
			while (it.hasNext() && looked_at++ < LOOKED_AT_MOST) {
				const QString path = it.next();
				if (snurra_playable_by_name(path)) inside << path;
			}
			snurra_name_order counting;
			std::sort(inside.begin(), inside.end(),
			          [&counting](const QString &a, const QString &b) { return counting.compare(a, b) < 0; });
			found << inside.mid(0, folder_most);
		}
	}
	return found;
}

bool snurra_is_playlist(const QString &path) {
	const QString suffix = QFileInfo(path).suffix().toLower();
	return suffix == QLatin1String("m3u") || suffix == QLatin1String("m3u8") || suffix == QLatin1String("pls");
}

QStringList snurra_playlist(const QString &path, int most) {
	QStringList entries;
	if (!snurra_is_playlist(path)) return entries;
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly)) return entries;
	const QDir beside = QFileInfo(path).absoluteDir();
	/* Bounded, a file named so that is no list being all it might be; at
	 * 64 MiB, as many entries as anyone asks of one with long paths -- at
	 * 1 MiB a playlist of some 10,000 tunes was cut, and a change to it
	 * written back the cut one. A line the bound cuts is not an entry. */
	constexpr qint64 MOST_BYTES = qint64(64) << 20;
	QByteArray bytes = file.read(MOST_BYTES);
	if (!file.atEnd()) {
		bytes.truncate(bytes.lastIndexOf('\n') + 1);
		qCWarning(source_log, "%s is over %lld bytes: only its first are read as a list", qUtf8Printable(path), (long long)MOST_BYTES);
	}
	const QStringList lines = QString::fromUtf8(bytes).split(QLatin1Char('\n'));
	const bool pls = QFileInfo(path).suffix().compare(QLatin1String("pls"), Qt::CaseInsensitive) == 0;
	QMap<int, QString> numbered;   /* pls: FileN=, in N's order */
	static const QRegularExpression file_n(QStringLiteral("^File(\\d+)=(.*)$"), QRegularExpression::CaseInsensitiveOption);
	for (QString line : lines) {
		line = line.trimmed();
		if (line.isEmpty()) continue;
		if (pls) {
			const QRegularExpressionMatch match = file_n.match(line);
			if (match.hasMatch()) numbered.insert(match.captured(1).toInt(), match.captured(2).trimmed());
		} else if (!line.startsWith(QLatin1Char('#'))) {
			numbered.insert(int(numbered.size()), line);
		}
	}
	for (const QString &entry : numbered) {
		if (int(entries.size()) >= most) break;
		QString name = entry;
		if (name.startsWith(QLatin1String("file://"), Qt::CaseInsensitive)) name = snurra_moved_to(QUrl(name).toLocalFile());
		else if (!snurra_is_url(name)) name = snurra_moved_to(QDir::cleanPath(beside.absoluteFilePath(name)));
		if (!snurra_is_url(name) && snurra_is_playlist(name)) continue;
		/* The same file again straight after itself is one entry: hydra
		 * writes a saved mix's tracklist as the mix once a track, each
		 * with VLC's start-time (inbox 20261113T1442Z), which played as
		 * the whole mix once a track. Its tracks are its chapters, or the
		 * cue sheet hydra writes beside it. */
		if (!entries.isEmpty() && entries.last() == name) continue;
		entries << name;
	}
	return entries;
}

namespace {
/*
 * The payload of the box at `path` below the current position of `file`,
 * among the boxes between here and `end`; empty when there is none. An MP4
 * box is a 32-bit big-endian size (header included) and a four-letter
 * type; size 1 puts a 64-bit size after the type, size 0 runs to `end`.
 * A size that leaves its parent ends the walk, so a damaged file reads as
 * one with no manifest rather than past its end. moov, udta and stem are
 * plain boxes, with no version and flags (Mixxx reads them the same way).
 */
QByteArray mp4_box(QFile &file, qint64 end, const QList<QByteArray> &path, qint64 most) {
	qint64 at = file.pos();
	while (at + 8 <= end) {
		if (!file.seek(at)) return {};
		const QByteArray header = file.read(8);
		if (header.size() != 8) return {};
		qint64 size = qint64(quint32(AV_RB32(header.constData())));
		qint64 body = at + 8;
		if (size == 1) {
			const QByteArray wide = file.read(8);
			if (wide.size() != 8) return {};
			size = qint64(AV_RB64(wide.constData()));
			body = at + 16;
		} else if (size == 0) {
			size = end - at;
		}
		if (size < body - at || size > end - at) return {};
		if (header.mid(4, 4) == path.first()) {
			if (path.size() == 1) {
				if (at + size - body > most) return {};
				return file.read(at + size - body);
			}
			if (!file.seek(body)) return {};
			return mp4_box(file, at + size, path.mid(1), most);
		}
		at += size;
	}
	return {};
}
}

QStringList snurra_stem_names(const QString &path) {
	const QString name = QFileInfo(path).fileName();
	/* snurra's own, from a plain track (separate.h): Matroska, each stem
	 * a sound track after the mix, named by its title. */
	if (name.endsWith(QLatin1String(".stem.mka"), Qt::CaseInsensitive)) {
		AVFormatContext *format = nullptr;
		if (snurra_avformat_open(&format, path) < 0) return {};
		QStringList own;
		int sound = 0;
		for (unsigned i = 0; i < format->nb_streams && own.size() < 8; ++i) {
			const AVStream *in = format->streams[i];
			if (in->codecpar->codec_type != AVMEDIA_TYPE_AUDIO || !avcodec_find_decoder(in->codecpar->codec_id)) continue;
			if (sound++ == 0) continue;   /* the mix */
			const AVDictionaryEntry *title = av_dict_get(in->metadata, "title", nullptr, 0);
			own << (title && *title->value ? QString::fromUtf8(title->value) : QStringLiteral("stem %1").arg(sound - 1));
		}
		avformat_close_input(&format);
		return own;
	}
	if (!name.endsWith(QLatin1String(".stem.mp4"), Qt::CaseInsensitive)
	    && !name.endsWith(QLatin1String(".stem.m4a"), Qt::CaseInsensitive))
		return {};
	QStringList names{ QStringLiteral("drums"), QStringLiteral("bass"), QStringLiteral("other"), QStringLiteral("vocals") };
	/* The file's own names, from the JSON Native Instruments' tools write
	 * in moov/udta/stem: {"version": 1, "stems": [{"name": ..., "color":
	 * ...}, ...]}, one per track after the mix, in track order. A name
	 * missing keeps the usual one for that place; a manifest that is not
	 * this shape keeps them all. 64 KiB is far past any real one. */
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly)) return names;
	QByteArray manifest = mp4_box(file, file.size(), { "moov", "udta", "stem" }, 64 * 1024);
	while (manifest.endsWith('\0')) manifest.chop(1);   /* some carry trailing NULs */
	const QJsonObject root = QJsonDocument::fromJson(manifest).object();
	if (root.value(QLatin1String("version")).toInt(0) <= 0) return names;
	const QJsonArray stems = root.value(QLatin1String("stems")).toArray();
	if (stems.isEmpty()) return names;
	/* Four in every file the format's tools make; eight is room for a
	 * richer one, and keeps a damaged manifest from opening hundreds of
	 * lanes. */
	QStringList own;
	for (int i = 0; i < stems.size() && i < 8; ++i) {
		const QString given = stems.at(i).toObject().value(QLatin1String("name")).toString().trimmed();
		own << (!given.isEmpty() ? given : i < names.size() ? names.at(i) : QStringLiteral("stem %1").arg(i + 1));
	}
	return own;
}

/* A date as tags write them -- "1996", "1996-05-20", "19960520", "1996-05-
 * 20T00:00:00Z", "20/05/1996" -- as "1996" or "1996-05-20"; empty for
 * none. */
static QString date_of(const QString &said) {
	static const QRegularExpression iso(QStringLiteral("^((?:19|20)[0-9]{2})(?:-?(0[1-9]|1[0-2])(?:-?(0[1-9]|[12][0-9]|3[01]))?)?(?![0-9])"));
	static const QRegularExpression year(QStringLiteral("(?<![0-9])(?:19|20)[0-9]{2}(?![0-9])"));
	if (const QRegularExpressionMatch whole = iso.match(said); whole.hasMatch()) {
		QString date = whole.captured(1);
		for (int part = 2; part <= 3 && !whole.captured(part).isEmpty(); ++part) date += QLatin1Char('-') + whole.captured(part);
		return date;
	}
	const QRegularExpressionMatch only = year.match(said);
	return only.hasMatch() ? only.captured(0) : QString();
}

static std::vector<snurra_chapter> chapters_in(const AVFormatContext *format);

QString snurra_cue_beside(const QString &path) {
	const QFileInfo info(path);
	return info.dir().filePath(info.completeBaseName() + QStringLiteral(".cue"));
}

QString snurra_cue_kept(const QString &path) {
	return QFileInfo(snurra_kept_file()).absolutePath() + QStringLiteral("/cues/") + snurra_kept_key(path, -1) + QStringLiteral(".cue");
}

QString snurra_cue_of(const QString &path) {
	for (const QString &cue : { snurra_cue_beside(path), snurra_cue_kept(path) })
		if (QFileInfo(cue).isFile()) return cue;
	return QString();
}

/* The cue sheet of a file, where there is one. */
static std::vector<snurra_chapter> cue_beside(const QString &path) {
	const QString cue = snurra_cue_of(path);
	return cue.isEmpty() ? std::vector<snurra_chapter>() : snurra_read_cue(cue, path);
}

snurra_tags snurra_read_tags(const QString &path) {
	snurra_tags tags;
	AVFormatContext *format = nullptr;
	if (snurra_avformat_open(&format, path) < 0) return tags;
	auto take = [](const AVDictionary *from, const char *key) {
		const AVDictionaryEntry *entry = av_dict_get(from, key, nullptr, 0);
		return entry && entry->value ? QString::fromUtf8(entry->value).trimmed() : QString();
	};
	tags.title = take(format->metadata, "title");
	tags.artist = take(format->metadata, "artist");
	/* Under any of the names there are: lyrics, lyrics-eng, SYNCEDLYRICS,
	 * UNSYNCEDLYRICS; timed ones before plain. */
	auto lyrics_in = [&tags](const AVDictionary *from) {
		for (const AVDictionaryEntry *entry = nullptr; (entry = av_dict_iterate(from, entry));) {
			if (!QString::fromUtf8(entry->key).contains(QLatin1String("lyrics"), Qt::CaseInsensitive)) continue;
			const QString said = QString::fromUtf8(entry->value);
			static const QRegularExpression timed(QStringLiteral("\\[\\d+:\\d\\d"));
			if (tags.lyrics.isEmpty() || (said.contains(timed) && !tags.lyrics.contains(timed))) tags.lyrics = said;
		}
	};
	lyrics_in(format->metadata);
	for (unsigned i = 0; i < format->nb_streams; ++i) lyrics_in(format->streams[i]->metadata);
	/* Ogg and Opus keep theirs on the stream -- the sound's: an MP3's
	 * cover is a picture stream titled "Album cover", which every such
	 * file was then called, on a deck and in the library (seen in the
	 * deck view's heads, 2026-11-24). */
	for (unsigned i = 0; i < format->nb_streams && (tags.title.isEmpty() || tags.artist.isEmpty()); ++i) {
		if (format->streams[i]->codecpar->codec_type != AVMEDIA_TYPE_AUDIO) continue;
		if (tags.title.isEmpty()) tags.title = take(format->streams[i]->metadata, "title");
		if (tags.artist.isEmpty()) tags.artist = take(format->streams[i]->metadata, "artist");
	}
	/* The first release's before this one's: a remastered album's date is
	 * the remaster's. */
	for (const char *key : { "originaldate", "TDOR", "originalyear", "TORY", "date", "year" }) {
		tags.released = date_of(take(format->metadata, key));
		for (unsigned i = 0; i < format->nb_streams && tags.released.isEmpty(); ++i)
			if (format->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_AUDIO) tags.released = date_of(take(format->streams[i]->metadata, key));
		if (!tags.released.isEmpty()) break;
	}
	for (unsigned i = 0; i <= format->nb_streams; ++i) {
		if (i > 0 && format->streams[i - 1]->codecpar->codec_type != AVMEDIA_TYPE_AUDIO) continue;
		const AVDictionary *from = i == 0 ? format->metadata : format->streams[i - 1]->metadata;
		if (tags.album.isEmpty()) tags.album = take(from, "album");
		if (tags.genre.isEmpty()) tags.genre = take(from, "genre");
		/* FFmpeg's names where it maps a tag, the container's own where it
		 * does not (ID3's TPE4 stays TPE4); case aside, as av_dict_get. */
		for (const char *key : { "comment", "description" })
			if (tags.comment.isEmpty()) tags.comment = take(from, key);
		for (const char *key : { "label", "publisher", "organization" })
			if (tags.label.isEmpty()) tags.label = take(from, key);
		for (const char *key : { "remixer", "mixartist", "TPE4", "remixed_by" })
			if (tags.remixer.isEmpty()) tags.remixer = take(from, key);
	}
	/* The sound's own rate where its stream says it, else the file's
	 * (a film's would count its picture). */
	for (unsigned i = 0; i < format->nb_streams && tags.bitrate_kbps <= 0; ++i)
		if (format->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_AUDIO && format->streams[i]->codecpar->bit_rate > 0)
			tags.bitrate_kbps = int((format->streams[i]->codecpar->bit_rate + 500) / 1000);
	if (tags.bitrate_kbps <= 0 && format->bit_rate > 0) tags.bitrate_kbps = int((format->bit_rate + 500) / 1000);
	/* On the stream, as its header gives it: the container's own is worked
	 * out only by probing every stream, which a list does not wait for. */
	if (format->duration > 0) tags.length_us = format->duration;   /* AV_TIME_BASE: microseconds */
	for (unsigned i = 0; i < format->nb_streams && tags.length_us <= 0; ++i) {
		const AVStream *stream = format->streams[i];
		if (stream->codecpar->codec_type == AVMEDIA_TYPE_AUDIO && stream->duration > 0)
			tags.length_us = av_rescale_q(stream->duration, stream->time_base, AVRational{ 1, 1000000 });
	}
	/* A moving picture, not a cover: one attached, or a still kept as a
	 * stream of its own. */
	if (format->nb_streams > 0) tags.video = 0;
	for (unsigned i = 0; i < format->nb_streams; ++i) {
		const AVStream *stream = format->streams[i];
		const AVCodecID codec = stream->codecpar->codec_id;
		if (stream->codecpar->codec_type != AVMEDIA_TYPE_VIDEO || (stream->disposition & AV_DISPOSITION_ATTACHED_PIC)) continue;
		/* A codec stills are kept in is a film only with more than one --
		 * an old camera's AVI is motion JPEG. */
		const bool still = codec == AV_CODEC_ID_PNG || codec == AV_CODEC_ID_MJPEG || codec == AV_CODEC_ID_BMP || codec == AV_CODEC_ID_GIF;
		if (!still || stream->nb_frames > 1) tags.video = 1;
	}
	tags.chapters = chapters_in(format);
	avformat_close_input(&format);
	if (tags.chapters.empty()) tags.chapters = cue_beside(path);
	return tags;
}

QString snurra_chapter_said(int index, const QString &title, double from_s, double to_s) {
	auto clock = [](double seconds) {
		const int s = std::max(0, int(seconds));
		return s >= 3600 ? QStringLiteral("%1:%2:%3").arg(s / 3600).arg(s / 60 % 60, 2, 10, QLatin1Char('0')).arg(s % 60, 2, 10, QLatin1Char('0'))
		                 : QStringLiteral("%1:%2").arg(s / 60).arg(s % 60, 2, 10, QLatin1Char('0'));
	};
	const QString times = QObject::tr("%1 to %2").arg(clock(from_s), clock(to_s));
	return title.isEmpty() ? QStringLiteral("%1. %2").arg(index + 1).arg(times) : QStringLiteral("%1. %2, %3").arg(QString::number(index + 1), title, times);
}

static std::vector<snurra_chapter> chapters_in(const AVFormatContext *format) {
	std::vector<snurra_chapter> chapters;
	if (!format) return chapters;
	/* The sound's zero, which a deck counts from. */
	int64_t origin_us = 0;
	for (unsigned i = 0; i < format->nb_streams; ++i) {
		const AVStream *stream = format->streams[i];
		if (stream->codecpar->codec_type == AVMEDIA_TYPE_AUDIO && stream->start_time != AV_NOPTS_VALUE) {
			origin_us = av_rescale_q(stream->start_time, stream->time_base, AVRational{ 1, 1000000 });
			break;
		}
	}
	for (unsigned i = 0; i < format->nb_chapters; ++i) {
		const AVChapter *chapter = format->chapters[i];
		snurra_chapter one;
		one.start_us = std::max<int64_t>(0, av_rescale_q(chapter->start, chapter->time_base, AVRational{ 1, 1000000 }) - origin_us);
		if (const AVDictionaryEntry *title = av_dict_get(chapter->metadata, "title", nullptr, 0)) one.title = QString::fromUtf8(title->value);
		chapters.push_back(one);
	}
	std::sort(chapters.begin(), chapters.end(), [](const snurra_chapter &a, const snurra_chapter &b) { return a.start_us < b.start_us; });
	return chapters;
}

std::vector<snurra_chapter> snurra_read_chapters(const QString &path) {
	AVFormatContext *format = nullptr;
	if (snurra_avformat_open(&format, path) < 0) return {};
	std::vector<snurra_chapter> chapters = chapters_in(format);
	avformat_close_input(&format);
	if (chapters.empty()) chapters = cue_beside(path);
	return chapters;
}

std::vector<snurra_chapter> snurra_read_cue(const QString &cue, const QString &audio) {
	QFile file(cue);
	if (!file.open(QIODevice::ReadOnly | QIODevice::Text) || file.size() > 1024 * 1024) return {};
	const QString audio_name = QFileInfo(audio).fileName();
	auto quoted = [](const QString &rest) {
		const QString text = rest.trimmed();
		return text.startsWith(QLatin1Char('"')) ? text.mid(1, text.lastIndexOf(QLatin1Char('"')) - 1) : text;
	};
	/* Each FILE's tracks, then the one for `audio`: the sheet's only FILE
	 * whatever it names (the file renamed since), else the one named so. */
	std::vector<std::vector<snurra_chapter>> per_file;
	int matching = -1;
	QString sheet_performer;
	QString performer;
	QString title;
	bool in_track = false;
	for (QString line : QString::fromUtf8(file.readAll()).split(QLatin1Char('\n'))) {
		line = line.trimmed();
		const QString word = line.section(QLatin1Char(' '), 0, 0).toUpper();
		const QString rest = line.section(QLatin1Char(' '), 1);
		if (word == QLatin1String("FILE")) {
			per_file.emplace_back();
			if (QFileInfo(quoted(rest.left(rest.lastIndexOf(QLatin1Char(' '))))).fileName() == audio_name)
				matching = int(per_file.size()) - 1;
			in_track = false;
		} else if (word == QLatin1String("TRACK")) {
			in_track = true;
			performer = sheet_performer;
			title.clear();
		} else if (word == QLatin1String("PERFORMER")) {
			(in_track ? performer : sheet_performer) = quoted(rest);
		} else if (word == QLatin1String("TITLE")) {
			if (in_track) title = quoted(rest);
		} else if (word == QLatin1String("INDEX") && in_track && !per_file.empty()
		           && rest.section(QLatin1Char(' '), 0, 0) == QLatin1String("01")) {
			const QStringList at = rest.section(QLatin1Char(' '), 1, 1).split(QLatin1Char(':'));
			if (at.size() != 3) continue;
			snurra_chapter one;
			one.start_us = (int64_t(at[0].toInt()) * 60 + at[1].toInt()) * 1000000 + int64_t(at[2].toInt()) * 1000000 / 75;
			one.title = performer.isEmpty() ? title : title.isEmpty() ? performer : performer + QStringLiteral(" - ") + title;
			per_file.back().push_back(one);
		}
	}
	if (per_file.size() == 1) return per_file.front();
	return matching >= 0 ? per_file[size_t(matching)] : std::vector<snurra_chapter>{};
}

bool snurra_drop_offers(const QMimeData *mime) {
	if (!mime) return false;
	if (mime->hasFormat(QLatin1String(SNURRA_FILES_MIME))) return true;
	if (!mime->hasUrls()) return snurra_is_url(mime->text().trimmed());
	for (const QUrl &url : mime->urls()) {
		if (!url.isLocalFile()) {
			if (url.isValid() && snurra_is_url(url.toString())) return true;
			continue;
		}
		const QFileInfo info(url.toLocalFile());
		if (info.isDir() || (info.isFile() && (snurra_is_playlist(info.absoluteFilePath()) || dropped_file_taken(info.absoluteFilePath()))))
			return true;
	}
	return false;
}

namespace {
std::mutex resolver_lock;
snurra_bytes_resolver resolver_set;
snurra_chapters_resolver chapters_set;
}   // namespace

void snurra_set_chapters_resolver(snurra_chapters_resolver resolver) {
	std::lock_guard<std::mutex> hold(resolver_lock);
	chapters_set = std::move(resolver);
}

std::vector<snurra_chapter> snurra_chapters_of_name(const QString &name, const std::function<bool()> &stop) {
	if (name.isEmpty() || QFileInfo(name).isFile() || snurra_is_url(name)) return {};
	snurra_chapters_resolver chapters;
	snurra_bytes_resolver resolver;
	{
		std::lock_guard<std::mutex> hold(resolver_lock);
		chapters = chapters_set;
		resolver = resolver_set;
	}
	if (chapters)
		if (std::vector<snurra_chapter> kept = chapters(name, stop); !kept.empty()) return kept;
	if (!resolver) return {};
	std::shared_ptr<snurra_bytes> bytes = resolver(name);
	if (!bytes) return {};
	/* Opened as a deck's would be, the rate being anything: only its
	 * container is asked. */
	std::unique_ptr<snurra_source> reader = snurra_open_source(std::move(bytes), name, 48000, stop);
	return reader ? reader->chapters() : std::vector<snurra_chapter>{};
}

QString snurra_source_of(const QString &name) {
	if (snurra_is_url(name)) return name;
	/* A scheme: two letters or more, then a colon -- a drive letter's one
	 * is a path -- and not a file of that name here. */
	static const QRegularExpression scheme(QStringLiteral("^[A-Za-z][A-Za-z0-9+.-]+:"));
	if (scheme.match(name).hasMatch() && !QFileInfo::exists(name)) return name;
	return QFileInfo(name).absoluteFilePath();
}

namespace {
snurra_title_resolver titler_set;
std::function<bool(const QString &)> lasting_set;
}   // namespace

void snurra_set_lasting_names(std::function<bool(const QString &name)> lasting) {
	std::lock_guard<std::mutex> hold(resolver_lock);
	lasting_set = std::move(lasting);
}

bool snurra_name_lasts(const QString &name) {
	std::function<bool(const QString &)> lasting;
	{
		std::lock_guard<std::mutex> hold(resolver_lock);
		lasting = lasting_set;
	}
	return lasting && lasting(name);
}

void snurra_set_title_resolver(snurra_title_resolver resolver) {
	std::lock_guard<std::mutex> hold(resolver_lock);
	titler_set = std::move(resolver);
}

QString snurra_title_of(const QString &name) {
	snurra_title_resolver titler;
	{
		std::lock_guard<std::mutex> hold(resolver_lock);
		titler = titler_set;
	}
	if (titler)
		if (const QString titled = titler(name); !titled.isEmpty()) return titled;
	/* Its file's name as names are shown (names.h). */
	const QString file = QFileInfo(name).fileName();
	return file.isEmpty() ? name : snurra_shown_name(file);
}

void snurra_set_bytes_resolver(snurra_bytes_resolver resolver) {
	std::lock_guard<std::mutex> hold(resolver_lock);
	resolver_set = std::move(resolver);
}

std::unique_ptr<snurra_source> snurra_open_source(const QString &name, int rate, int64_t fallback_length,
                                                  std::function<bool()> interrupted) {
	if (name == QLatin1String("snurra-test:ramp"))
		return std::make_unique<ramp>(std::min<int64_t>(fallback_length, int64_t(SNURRA_RAMP_SCALE) - 1));
	if (name == QLatin1String("snurra-test:wrapped-ramp")) return std::make_unique<wrapped_ramp>(fallback_length);
	if (name.startsWith(QLatin1String("tone:"))) {
		const double hz = name.mid(5).toDouble();
		if (hz > 0 && hz < rate / 2) return std::make_unique<tone>(hz, rate, fallback_length);
	}
	/* Sound coming in, as a follower reads it (live_input.h). */
	if (name.startsWith(QLatin1String("snurra-live:"))) {
		if (std::unique_ptr<snurra_source> live = snurra_live_input::open_source(name)) return live;
		return std::make_unique<silence>(fallback_length);
	}
	snurra_bytes_resolver resolver;
	{
		std::lock_guard<std::mutex> hold(resolver_lock);
		resolver = resolver_set;
	}
	if (resolver && !QFileInfo(name).isFile())
		if (std::shared_ptr<snurra_bytes> bytes = resolver(name)) {
			if (std::unique_ptr<snurra_source> found = snurra_open_source(bytes, name, rate, interrupted)) return found;
			return std::make_unique<silence>(fallback_length);
		}
	if (QFileInfo(name).isFile() || snurra_is_url(name)) {
		auto file = std::make_unique<ffmpeg_source>(rate);
		/* Only a URL's waits are given up: a file's reads are not waits. */
		if (file->open(name, snurra_is_url(name) ? std::move(interrupted) : nullptr)) return file;
#ifdef SNURRA_OPENMPT
		if (!snurra_is_url(name) && module_name(name))
			if (std::unique_ptr<snurra_source> module = open_module_file(name, rate)) return module;
#endif
	}
	return std::make_unique<silence>(fallback_length);
}
