/*
 * The main output sent to an Icecast server (broadcast.h).
 */
#include "snurra/broadcast.h"

#include <QCoreApplication>
#include <QFile>
#include <QLoggingCategory>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSettings>
#include <QStringList>
#include <QUrl>
#include <QUrlQuery>

#ifdef Q_OS_ANDROID
#include <QJniEnvironment>
#include <QJniObject>
#include <QThreadPool>
#endif

#include <algorithm>
#include <chrono>
#include <cstring>

#include "snurra/app_state.h"
#include "snurra/clock.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/audio_fifo.h>
#include <libavutil/channel_layout.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
}

Q_LOGGING_CATEGORY(broadcast_log, "snurra.broadcast", QtInfoMsg)

namespace {

/* A call to the network is let take this long: Icecast itself lets go of a
 * source after ten seconds of nothing. */
constexpr int64_t NETWORK_US = 10000000;
constexpr int LONGEST_WAIT_MS = 30000;

struct format_t {
	const char *name, *encoder, *muxer, *type;
	bool whole_rates;   /* Opus: 48000 and no other */
};
const format_t FORMATS[] = {
	{ "mp3", "libmp3lame", "mp3", "audio/mpeg", false },
	{ "opus", "libopus", "ogg", "audio/ogg", true },
	{ "aac", "aac", "adts", "audio/aac", false },
	{ "flac", "flac", "ogg", "audio/ogg", false },
};

const format_t *format_of(const QString &name) {
	const format_t *first = nullptr;
	for (const format_t &one : FORMATS) {
		if (!avcodec_find_encoder_by_name(one.encoder) || !av_guess_format(one.muxer, nullptr, nullptr)) continue;
		if (name == QLatin1String(one.name)) return &one;
		if (!first) first = &one;
	}
	return first;
}

QString said_by_ffmpeg(int code) {
	char text[AV_ERROR_MAX_STRING_SIZE] = {};
	av_strerror(code, text, sizeof text);
	return QString::fromUtf8(text);
}

const QString GROUP = QStringLiteral("broadcast/");

}   // namespace

/* ---- where to ---- */

bool snurra_broadcast_to::set_address(const QString &typed) {
	QString text = typed.trimmed();
	if (text.isEmpty() || text.contains(QLatin1Char(' '))) return false;
	if (!text.contains(QLatin1String("://"))) text.prepend(tls ? QLatin1String("https://") : QLatin1String("http://"));
	const QUrl url(text, QUrl::StrictMode);
	if (!url.isValid() || url.host().isEmpty()) return false;
	const QString scheme = url.scheme().toLower();
	if (scheme != QLatin1String("http") && scheme != QLatin1String("https") && scheme != QLatin1String("icecast")) return false;
	host = url.host();
	tls = scheme == QLatin1String("https");
	port = url.port(8000);
	if (url.path().size() > 1) mount = url.path();
	if (!url.userName().isEmpty()) user = url.userName(QUrl::FullyDecoded);
	if (!url.password().isEmpty()) password = url.password(QUrl::FullyDecoded);
	return true;
}

QString snurra_broadcast_to::address() const {
	if (host.isEmpty()) return QString();
	QUrl url;
	url.setScheme(tls ? QStringLiteral("https") : QStringLiteral("http"));
	url.setHost(host);
	url.setPort(port);
	url.setPath(mount);
	if (user != snurra_broadcast_to().user) url.setUserName(user);
	const QString whole = url.toString();
	return tls ? whole : whole.mid(int(std::strlen("http://")));
}

snurra_broadcast_to snurra_broadcast_to::kept() {
	const QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	snurra_broadcast_to to;
	auto read = [&settings](const char *key, const auto &otherwise) { return settings.value(GROUP + QLatin1String(key), otherwise); };
	to.host = read("host", to.host).toString();
	to.port = std::clamp(read("port", to.port).toInt(), 1, 65535);
	to.mount = read("mount", to.mount).toString();
	to.user = read("user", to.user).toString();
	to.password = read("password", to.password).toString();
	to.tls = read("tls", to.tls).toBool();
	to.format = read("format", to.format).toString();
	to.kbps = std::clamp(read("kbps", to.kbps).toInt(), 32, 320);
	to.name = read("name", to.name).toString();
	to.genre = read("genre", to.genre).toString();
	to.titles = read("titles", to.titles).toBool();
	return to;
}

void snurra_broadcast_to::keep() const {
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	/* A word is in it: for the person alone to read, before it is written
	 * and, where the file was not there, after. Qt leaves it to the umask,
	 * and keeps what the file had. */
	auto close = [this, &settings] {
		const QFile::Permissions mine = QFile::ReadOwner | QFile::WriteOwner;
		if (!password.isEmpty() && QFile::exists(settings.fileName()) && !QFile::setPermissions(settings.fileName(), mine))
			qCWarning(broadcast_log, "%s holds the server's password and others here may be able to read it", qUtf8Printable(settings.fileName()));
	};
	close();
	const snurra_broadcast_to made;
	auto write = [&settings](const char *key, const auto &value, const auto &otherwise) {
		if (value == otherwise) settings.remove(GROUP + QLatin1String(key));
		else settings.setValue(GROUP + QLatin1String(key), value);
	};
	write("host", host, made.host);
	write("port", port, made.port);
	write("mount", mount, made.mount);
	write("user", user, made.user);
	write("password", password, made.password);
	write("tls", tls, made.tls);
	write("format", format, made.format);
	write("kbps", kbps, made.kbps);
	write("name", name, made.name);
	write("genre", genre, made.genre);
	write("titles", titles, made.titles);
	settings.sync();
	close();
}

QStringList snurra_broadcast::formats() {
	QStringList all;
	for (const format_t &one : FORMATS)
		if (const format_t *found = format_of(QLatin1String(one.name)); found == &one) all << QLatin1String(one.name);
	return all;
}

/* ---- one connection: the encoder, and the server's end of it ---- */

struct snurra_broadcast::sender {
	AVFormatContext *format = nullptr;
	AVCodecContext *codec = nullptr;
	AVStream *stream = nullptr;
	AVFrame *frame = nullptr;
	AVPacket *packet = nullptr;
	SwrContext *swr = nullptr;
	AVAudioFifo *waiting = nullptr;
	std::vector<std::vector<uint8_t>> planes;
	int block = 0;
	int64_t made = 0;
	QString why;   /* what was being done as it failed */
#ifdef Q_OS_ANDROID
	QJniObject tls;   /* the phone's way to an https server (snurra_tls.java) */
#endif

	~sender() {
		av_audio_fifo_free(waiting);
		swr_free(&swr);
		av_packet_free(&packet);
		av_frame_free(&frame);
		avcodec_free_context(&codec);
		if (format) {
			avio_closep(&format->pb);
			avformat_free_context(format);
		}
#ifdef Q_OS_ANDROID
		if (tls.isValid()) tls.callMethod<void>("close");
#endif
	}

	int fail(const char *what, int code) {
		why = QString::fromLatin1(what);
		return code < 0 ? code : AVERROR(ENOMEM);
	}

	int open(const snurra_broadcast_to &to, int rate, const AVIOInterruptCB &interrupt) {
		const format_t *as = format_of(to.format);
		if (!as) return fail("no format this FFmpeg can make", AVERROR_ENCODER_NOT_FOUND);
		int code = avformat_alloc_output_context2(&format, nullptr, as->muxer, nullptr);
		if (code < 0) return fail("the format", code);
		format->interrupt_callback = interrupt;
		format->flags |= AVFMT_FLAG_FLUSH_PACKETS;
		const AVCodec *encoder = avcodec_find_encoder_by_name(as->encoder);
		codec = avcodec_alloc_context3(encoder);
		if (!codec) return fail("the encoder", 0);
		codec->sample_fmt = AV_SAMPLE_FMT_FLTP;
		if (!std::strcmp(as->encoder, "libopus")) codec->sample_fmt = AV_SAMPLE_FMT_FLT;
		if (!std::strcmp(as->encoder, "flac")) codec->sample_fmt = AV_SAMPLE_FMT_S16;
		codec->sample_rate = !as->whole_rates && (rate == 44100 || rate == 48000) ? rate : 48000;
		codec->bit_rate = int64_t(to.kbps) * 1000;
		codec->time_base = AVRational{ 1, codec->sample_rate };
		av_channel_layout_default(&codec->ch_layout, 2);
		if (format->oformat->flags & AVFMT_GLOBALHEADER) codec->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
		if ((code = avcodec_open2(codec, encoder, nullptr)) < 0) return fail("the encoder", code);
		stream = avformat_new_stream(format, nullptr);
		if (!stream) return fail("the stream", 0);
		stream->time_base = codec->time_base;
		if ((code = avcodec_parameters_from_context(stream->codecpar, codec)) < 0) return fail("the stream", code);

		if ((code = swr_alloc_set_opts2(&swr, &codec->ch_layout, codec->sample_fmt, codec->sample_rate, &codec->ch_layout, AV_SAMPLE_FMT_FLT, rate, 0, nullptr)) < 0
		    || (code = swr_init(swr)) < 0)
			return fail("the rate", code);
		block = codec->frame_size > 0 ? codec->frame_size : 1024;
		waiting = av_audio_fifo_alloc(codec->sample_fmt, 2, 2 * block);
		frame = av_frame_alloc();
		packet = av_packet_alloc();
		if (!waiting || !frame || !packet) return fail("a frame", 0);
		frame->format = codec->sample_fmt;
		frame->sample_rate = codec->sample_rate;
		frame->nb_samples = block;
		av_channel_layout_copy(&frame->ch_layout, &codec->ch_layout);
		if ((code = av_frame_get_buffer(frame, 0)) < 0) return fail("a frame", code);

		/* Icecast's PUT, asked for over FFmpeg's http rather than its
		 * icecast: that one is the same request, and hands the connection no
		 * word of the interrupt, so a server saying nothing could not be let
		 * go of. The name and the word are unpacked there, percent and all. */
		QByteArray scheme = to.tls ? "https://" : "http://";
		QByteArray server = (to.host.contains(QLatin1Char(':')) ? "[" + to.host.toUtf8() + "]" : to.host.toUtf8()) + ":" + QByteArray::number(to.port);
		QByteArray named;
#ifdef Q_OS_ANDROID
		/* The kit's FFmpeg has no OpenSSL, and fails at every https server:
		 * over the phone's own TLS, from a port of this phone's. */
		if (to.tls) {
			tls = QJniObject("se/vibes/snurra/snurra_tls", "(Ljava/lang/String;II)V", QJniObject::fromString(to.host).object<jstring>(), jint(to.port), jint(NETWORK_US / 1000));
			if (QJniEnvironment().checkAndClearExceptions() || !tls.isValid()) return fail("the phone's own TLS", AVERROR(EIO));
			named = "Host: " + server + "\r\n";
			scheme = "http://";
			server = "127.0.0.1:" + QByteArray::number(tls.callMethod<jint>("port"));
			qCInfo(broadcast_log, "https over the phone's own TLS, by %s", server.constData());
		}
#endif
		const QByteArray url = scheme + QUrl::toPercentEncoding(to.user) + ":" + QUrl::toPercentEncoding(to.password) + "@" + server + QUrl::toPercentEncoding(to.mount, "/");
		/* One line each, whatever was written. */
		auto header = [](const char *name, const QString &value) { return value.isEmpty() ? QByteArray() : QByteArray(name) + ": " + value.simplified().toUtf8() + "\r\n"; };
		const QByteArray headers = named + header("Ice-Name", to.name) + header("Ice-Genre", to.genre) + "Ice-Public: 0\r\n";
		AVDictionary *options = nullptr;
		av_dict_set(&options, "method", "PUT", 0);
		av_dict_set(&options, "auth_type", "basic", 0);   /* told at once, not once asked */
		av_dict_set(&options, "send_expect_100", "1", 0);
		av_dict_set(&options, "chunked_post", "0", 0);
		av_dict_set(&options, "content_type", as->type, 0);
		av_dict_set(&options, "headers", headers.constData(), 0);
		av_dict_set(&options, "user_agent", "snurra", 0);
		if (to.tls) av_dict_set(&options, "tls_verify", "1", 0);
		code = avio_open2(&format->pb, url.constData(), AVIO_FLAG_WRITE, &format->interrupt_callback, &options);
		av_dict_free(&options);
		if (code < 0) {
			fail("the server", code);
#ifdef Q_OS_ANDROID
			/* The certificate refused, or nobody there: said by the phone. */
			if (const QString said = tls.isValid() ? tls.callMethod<QString>("why") : QString(); !said.isEmpty()) why += QStringLiteral(": ") + said;
#else
			/* FFmpeg says one thing for every TLS that fails, and why to its log alone. */
			if (to.tls && (code == AVERROR(EIO) || code == AVERROR_UNKNOWN))
				why = QCoreApplication::translate("snurra_broadcast", "no secure connection: the server's certificate is not trusted here or is for another name, or there is no https on port %1").arg(to.port);
#endif
			return code;
		}
		/* No frame at the head to be filled in at the end: there is no going back. */
		if (!std::strcmp(as->muxer, "mp3")) {
			av_dict_set(&options, "write_xing", "0", 0);
			av_dict_set(&options, "id3v2_version", "0", 0);
		}
		/* A quarter of a second to a page, not two: sent sooner. */
		if (!std::strcmp(as->muxer, "ogg")) av_dict_set(&options, "page_duration", "250000", 0);
		code = avformat_write_header(format, &options);
		av_dict_free(&options);
		return code < 0 ? fail("the first of it", code) : 0;
	}

	int send(const float *sound, int frames) {
		const int room = swr_get_out_samples(swr, frames);
		const bool planar = av_sample_fmt_is_planar(codec->sample_fmt);
		const size_t bytes = size_t(room) * size_t(av_get_bytes_per_sample(codec->sample_fmt)) * (planar ? 1 : 2);
		planes.resize(planar ? 2 : 1);
		uint8_t *into[2] = {};
		for (size_t i = 0; i < planes.size(); ++i) {
			planes[i].resize(bytes);
			into[i] = planes[i].data();
		}
		const uint8_t *from[1] = { reinterpret_cast<const uint8_t *>(sound) };
		int code = swr_convert(swr, into, room, from, frames);
		if (code < 0) return fail("the rate", code);
		if (av_audio_fifo_write(waiting, reinterpret_cast<void **>(into), code) < code) return fail("what waits", 0);
		while (av_audio_fifo_size(waiting) >= block) {
			if ((code = av_frame_make_writable(frame)) < 0) return fail("a frame", code);
			av_audio_fifo_read(waiting, reinterpret_cast<void **>(frame->data), block);
			frame->pts = made;
			made += block;
			if ((code = avcodec_send_frame(codec, frame)) < 0) return fail("the encoder", code);
			for (;;) {
				code = avcodec_receive_packet(codec, packet);
				if (code == AVERROR(EAGAIN)) break;
				if (code < 0) return fail("the encoder", code);
				av_packet_rescale_ts(packet, codec->time_base, stream->time_base);
				packet->stream_index = stream->index;
				if ((code = av_write_frame(format, packet)) < 0) return fail("sending", code);
				av_packet_unref(packet);
			}
			if (format->pb->error < 0) return fail("sending", format->pb->error);
		}
		return 0;
	}
};

/* ---- the broadcast ---- */

snurra_broadcast::snurra_broadcast(int rate) : m_rate(std::max(1, rate)), m_room(int64_t(m_rate) * 10) {}

snurra_broadcast::~snurra_broadcast() {
	stop();
}

QString snurra_broadcast::error() const {
	std::lock_guard<std::mutex> lock(m_error_mutex);
	return m_error;
}

void snurra_broadcast::say(state_t state, const QString &error) {
	{
		std::lock_guard<std::mutex> lock(m_error_mutex);
		m_error = error;
	}
	m_state.store(state, std::memory_order_release);
}

int snurra_broadcast::interrupted(void *self) {
	const snurra_broadcast *one = static_cast<const snurra_broadcast *>(self);
	return one->m_end.load(std::memory_order_acquire) || snurra_clock_us() > one->m_give_up_us.load(std::memory_order_relaxed);
}

void snurra_broadcast::start(const snurra_broadcast_to &to) {
	stop();
	m_to = to;
	if (m_ring.empty()) m_ring.assign(size_t(2 * m_room), 0.0f);
	m_sent.store(0);
	m_lost.store(0);
	m_end.store(false);
	m_told.clear();
	say(CONNECTING);
	qCInfo(broadcast_log, "the main output to %s, as %s at %d kbit/s", qUtf8Printable(to.address()), qUtf8Printable(to.format.isEmpty() ? formats().value(0) : to.format), to.kbps);
	m_sender = std::thread([this, to] { snurra_name_thread("snurra on air"); send_on(to); });
}

void snurra_broadcast::stop() {
	m_open.store(false, std::memory_order_release);
	m_end.store(true, std::memory_order_release);
	const bool went = m_sender.joinable();
	if (went) m_sender.join();
	if (went && going()) {
		qCInfo(broadcast_log, "the broadcast to %s stopped after %lld s, %lld frames lost", qUtf8Printable(m_to.address()), qlonglong(frames() / m_rate), qlonglong(lost()));
		say(OFF);
	}
}

void snurra_broadcast::put(const float *sound, int frames) {
	if (!m_open.load(std::memory_order_acquire)) return;
	const int64_t put = m_put.load(std::memory_order_relaxed);
	if (put + frames - m_got.load(std::memory_order_acquire) > m_room) {
		m_lost.fetch_add(frames, std::memory_order_relaxed);
		return;
	}
	const int64_t at = put % m_room;
	const int64_t first = std::min<int64_t>(frames, m_room - at);
	std::copy(sound, sound + 2 * first, m_ring.data() + 2 * at);
	std::copy(sound + 2 * first, sound + 2 * frames, m_ring.data());
	m_put.store(put + frames, std::memory_order_release);
}

bool snurra_broadcast::wait_ms(int ms) {
	for (; ms > 0 && !m_end.load(std::memory_order_acquire); ms -= 20) std::this_thread::sleep_for(std::chrono::milliseconds(std::min(ms, 20)));
	return !m_end.load(std::memory_order_acquire);
}

/* The sender: connected, all there is a fiftieth of a second at a time; lost,
 * connected again after one second, two, four, up to half a minute. */
void snurra_broadcast::send_on(snurra_broadcast_to to) {
	const AVIOInterruptCB interrupt{ &snurra_broadcast::interrupted, this };
	auto patient = [this] { m_give_up_us.store(snurra_clock_us() + NETWORK_US, std::memory_order_relaxed); };
	bool been = false;
	int wait = 1000;
	while (!m_end.load(std::memory_order_acquire)) {
		sender out;
		patient();
		int code = out.open(to, m_rate, interrupt);
		if (code >= 0) {
			/* From now: what was played before it is nobody's to hear. */
			m_got.store(m_put.load(std::memory_order_acquire), std::memory_order_release);
			m_open.store(true, std::memory_order_release);
			been = true;
			m_connected.fetch_add(1, std::memory_order_release);
			qCInfo(broadcast_log, "on air at %s", qUtf8Printable(to.address()));
			say(ON_AIR);
		}
		const int64_t since = snurra_clock_us();
		while (code >= 0 && !m_end.load(std::memory_order_acquire)) {
			const int64_t put = m_put.load(std::memory_order_acquire);
			int64_t got = m_got.load(std::memory_order_relaxed);
			while (got < put && code >= 0 && !m_end.load(std::memory_order_acquire)) {
				const int64_t at = got % m_room;
				const int frames = int(std::min<int64_t>({ put - got, m_room - at, 4608 }));
				patient();
				code = out.send(m_ring.data() + 2 * at, frames);
				got += frames;
				m_got.store(got, std::memory_order_release);
				if (code >= 0) m_sent.fetch_add(frames, std::memory_order_relaxed);
			}
			if (code >= 0) std::this_thread::sleep_for(std::chrono::milliseconds(20));
		}
		m_open.store(false, std::memory_order_release);
		if (m_end.load(std::memory_order_acquire)) return;
		const QString why = QStringLiteral("%1: %2").arg(out.why, said_by_ffmpeg(code));
		/* Never on air, or the word refused since: nothing that waiting mends. */
		if (!been || code == AVERROR_HTTP_UNAUTHORIZED) {
			qCWarning(broadcast_log, "no broadcast to %s: %s", qUtf8Printable(to.address()), qUtf8Printable(why));
			say(FAILED, why);
			return;
		}
		/* On air for a while, it is a new fault and not the last one still. */
		if (out.made > 0 && snurra_clock_us() - since > 30000000) wait = 1000;
		qCWarning(broadcast_log, "the broadcast to %s was lost, tried again in %d s: %s", qUtf8Printable(to.address()), wait / 1000, qUtf8Printable(why));
		say(LOST, why);
		if (!wait_ms(wait)) return;
		wait = std::min(2 * wait, LONGEST_WAIT_MS);
	}
}

void snurra_broadcast::tell_title(const QString &title) {
	if (state() != ON_AIR || !m_to.titles || title.isEmpty()) return;
	const format_t *as = format_of(m_to.format);
	if (!as || !std::strcmp(as->muxer, "ogg")) return;   /* Icecast takes none for Ogg */
	const uint32_t connected = m_connected.load(std::memory_order_acquire);
	if (title == m_told && connected == m_told_at) return;
	m_told = title;
	m_told_at = connected;
	QUrl url;
	url.setScheme(m_to.tls ? QStringLiteral("https") : QStringLiteral("http"));
	url.setHost(m_to.host);
	url.setPort(m_to.port);
	url.setPath(QStringLiteral("/admin/metadata"));
	QUrlQuery query;
	auto add = [&query](const char *key, const QString &value) { query.addQueryItem(QLatin1String(key), QString::fromLatin1(QUrl::toPercentEncoding(value))); };
	add("mount", m_to.mount);
	add("mode", QStringLiteral("updinfo"));
	add("charset", QStringLiteral("UTF-8"));
	add("song", title);
	url.setQuery(query);
	const QByteArray word = "Basic " + QStringLiteral("%1:%2").arg(m_to.user, m_to.password).toUtf8().toBase64();
#ifdef Q_OS_ANDROID
	/* Qt's https wants the OpenSSL that FFmpeg's does: the phone's own
	 * (snurra_web.java), which waits, so on a thread of the pool. */
	if (m_to.tls) {
		QThreadPool::globalInstance()->start([address = QString::fromLatin1(url.toEncoded()), word] {
			QJniEnvironment env;
			const QJniObject answer = QJniObject::callStaticMethod<jobjectArray>(
			        "se/vibes/snurra/snurra_web", "get", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;II)[Ljava/lang/String;",
			        QJniObject::fromString(address).object<jstring>(), QJniObject::fromString(QStringLiteral("snurra")).object<jstring>(),
			        QJniObject::fromString(QString::fromLatin1(word)).object<jstring>(), jint(NETWORK_US / 1000), jint(65536));
			QStringList parts;
			if (answer.isValid()) {
				const jobjectArray array = answer.object<jobjectArray>();
				for (jsize i = 0; i < env->GetArrayLength(array); ++i) parts << QJniObject::fromLocalRef(env->GetObjectArrayElement(array, i)).toString();
			}
			env.checkAndClearExceptions();
			if (parts.value(0) != QLatin1String("200")) qCWarning(broadcast_log, "the server was not told what plays: %s %s", qUtf8Printable(parts.value(0)), qUtf8Printable(parts.value(3)));
			else qCDebug(broadcast_log, "the server told what plays");
		});
		return;
	}
#endif
	QNetworkRequest request(url);
	request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("snurra"));
	request.setRawHeader("Authorization", word);
	/* The word goes to the server named, and not where that one points. */
	request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
	request.setTransferTimeout(10000);
	if (!m_network) m_network = std::make_unique<QNetworkAccessManager>();
	QNetworkReply *reply = m_network->get(request);
	QObject::connect(reply, &QNetworkReply::finished, reply, [reply] {
		if (reply->error() != QNetworkReply::NoError) qCWarning(broadcast_log, "the server was not told what plays: %s", qUtf8Printable(reply->errorString()));
		else qCDebug(broadcast_log, "the server told what plays");
		reply->deleteLater();
	});
}
