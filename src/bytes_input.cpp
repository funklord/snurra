#include "snurra/bytes_input.h"

#include <algorithm>
#include <cstring>
#include <mutex>

#include <QFile>
#include <QLoggingCategory>
#ifdef Q_OS_ANDROID
#include <QJniEnvironment>
#include <QJniObject>
#include <QRandomGenerator>
#endif

#include "snurra/store.h"

extern "C" {
#include <libavformat/avformat.h>
}

Q_LOGGING_CATEGORY(bytes_log, "snurra.bytes", QtInfoMsg)

snurra_bytes_input::~snurra_bytes_input() {
	if (m_io) av_freep(&m_io->buffer);
	avio_context_free(&m_io);
}

AVFormatContext *snurra_bytes_input::open(std::shared_ptr<snurra_bytes> bytes, const QString &name,
                                          std::function<bool()> interrupted) {
	m_bytes = std::move(bytes);
	m_interrupted = std::move(interrupted);
	constexpr int BUFFER = 65536;
	uint8_t *buffer = static_cast<uint8_t *>(av_malloc(BUFFER));
	if (!buffer) return nullptr;
	m_io = avio_alloc_context(buffer, BUFFER, 0, this, &snurra_bytes_input::read, nullptr, &snurra_bytes_input::seek);
	if (!m_io) {
		av_free(buffer);
		return nullptr;
	}
	m_bytes->want(0);
	/*
	 * Bytes not all here are opened as a stream, unseekable: FFmpeg's WAV
	 * reader, given a seekable input, seeks past the audio to look for
	 * trailing chunks and waits there -- for the whole file, before playing
	 * any of it. A format that cannot open so (MP4 with its index at the
	 * end) is opened again seekable, and waits, which is honest: it cannot
	 * play before that index arrives. Seeking is turned on once open, for
	 * the seeks a person makes.
	 */
	const bool whole = m_bytes->size() > 0 && m_bytes->has(0, m_bytes->size());
	for (bool seekable : { whole, true }) {
		m_io->seekable = seekable ? AVIO_SEEKABLE_NORMAL : 0;
		m_position = 0;
		avio_seek(m_io, 0, SEEK_SET);
		m_io->eof_reached = 0;
		m_io->error = 0;
		AVFormatContext *format = avformat_alloc_context();
		if (!format) return nullptr;
		format->pb = m_io;
		format->flags |= AVFMT_FLAG_CUSTOM_IO;
		/* Not all here: the stream analysis reads up to five seconds of
		 * audio to estimate what headers already say, and would wait for
		 * them; a fifth of a second is enough to know the codec. */
		if (!whole) {
			format->max_analyze_duration = AV_TIME_BASE / 5;
			format->probesize = 65536;
		}
		if (snurra_avformat_open(&format, name) == 0
		    && avformat_find_stream_info(format, nullptr) >= 0) {
			m_io->seekable = AVIO_SEEKABLE_NORMAL;
			return format;
		}
		avformat_close_input(&format);
		if (seekable || (m_interrupted && m_interrupted())) return nullptr;
	}
	return nullptr;
}

int snurra_bytes_input::read(void *opaque, uint8_t *buffer, int size) {
	snurra_bytes_input *self = static_cast<snurra_bytes_input *>(opaque);
	for (;;) {
		const int64_t n = self->m_bytes->read(self->m_position, buffer, size);
		if (n > 0) {
			self->m_position += n;
			return int(n);
		}
		if (n < 0) return AVERROR_EOF;
		if (self->m_interrupted && self->m_interrupted()) return AVERROR_EXIT;
		/* Waiting, say where: FFmpeg reads through a short seek rather than
		 * seeking, so a seek alone does not tell the transport. */
		if (self->m_wanted != self->m_position) {
			self->m_wanted = self->m_position;
			self->m_bytes->want(self->m_position);
		}
		self->m_bytes->wait(20);
	}
}

int64_t snurra_bytes_input::seek(void *opaque, int64_t offset, int whence) {
	snurra_bytes_input *self = static_cast<snurra_bytes_input *>(opaque);
	const int64_t size = self->m_bytes->size();
	whence &= ~AVSEEK_FORCE;
	if (whence == AVSEEK_SIZE) return size >= 0 ? size : AVERROR(ENOSYS);
	int64_t to = offset;
	if (whence == SEEK_CUR) to = self->m_position + offset;
	else if (whence == SEEK_END) {
		if (size < 0) return AVERROR(ENOSYS);
		to = size + offset;
	} else if (whence != SEEK_SET) {
		return AVERROR(EINVAL);
	}
	if (to < 0) return AVERROR(EINVAL);
	self->m_position = to;
	self->m_wanted = to;
	self->m_bytes->want(to);
	return to;
}

namespace {
#ifdef Q_OS_ANDROID
/* The app's own (snurra_proxy.java), begun at the first address. */
snurra_https_way systems_way() {
	constexpr jint TIMEOUT_MS = 10000;
	static const QByteArray word = QByteArray::number(QRandomGenerator::system()->generate64(), 16) + QByteArray::number(QRandomGenerator::system()->generate64(), 16);
	snurra_https_way way;
	way.port = QJniObject::callStaticMethod<jint>("se/vibes/snurra/snurra_proxy", "port", "(Ljava/lang/String;I)I",
	                                             QJniObject::fromString(QString::fromLatin1(word)).object<jstring>(), TIMEOUT_MS);
	if (QJniEnvironment().checkAndClearExceptions()) way.port = -1;
	way.word = word;
	way.secure = [](const QByteArray &authority) {
		QJniObject::callStaticMethod<void>("se/vibes/snurra/snurra_proxy", "secure", "(Ljava/lang/String;)V",
		                                   QJniObject::fromString(QString::fromUtf8(authority)).object<jstring>());
		QJniEnvironment().checkAndClearExceptions();
	};
	return way;
}
#else
snurra_https_way systems_way() {
	return {};
}
#endif

std::mutex way_lock;
std::function<snurra_https_way()> given_way;

/* FFmpeg's own, as every format begins with. */
decltype(AVFormatContext::io_open) open_as_made = nullptr;

int open_address(AVFormatContext *format, AVIOContext **io, const char *url, int flags, AVDictionary **options) {
	QByteArray address(url), authority;
	const QByteArray plain = (flags & AVIO_FLAG_WRITE) ? QByteArray() : snurra_by_proxy(address, &authority);
	/* A playlist's pieces said beside it are http ones here already, on a
	 * server it may have been sent on to: the proxy knows which are TLS. */
	const bool by_it = !plain.isEmpty() || (!(flags & AVIO_FLAG_WRITE) && address.startsWith("http://")
	                                        && (address.left(address.indexOf('/', 7)).endsWith(":443") || QByteArray(format->url).left(8).toLower() == "https://"));
	if (!by_it) return open_as_made(format, io, url, flags, options);
	std::function<snurra_https_way()> asked;
	{
		std::lock_guard<std::mutex> hold(way_lock);
		asked = given_way;
	}
	const snurra_https_way way = asked ? asked() : systems_way();
	if (way.port <= 0) {
		qCWarning(bytes_log, "no way to an https address here but FFmpeg's own");
		return open_as_made(format, io, url, flags, options);
	}
	if (!plain.isEmpty()) {
		if (way.secure) way.secure(authority);
		address = plain;
	}
	AVDictionary *own = nullptr;
	AVDictionary **to = options ? options : &own;
	av_dict_set(to, "http_proxy", ("http://127.0.0.1:" + QByteArray::number(way.port)).constData(), 0);
	const AVDictionaryEntry *had = av_dict_get(*to, "headers", nullptr, 0);
	if (const QByteArray word = "X-Snurra-Word: " + way.word + "\r\n"; !had || !std::strstr(had->value, word.constData())) av_dict_set(to, "headers", word.constData(), AV_DICT_APPEND);
	const int code = open_as_made(format, io, address.constData(), flags, to);
	av_dict_free(&own);
	/* Not the address, which may carry a key: the server alone. */
	if (code < 0) qCInfo(bytes_log, "https by the system's own TLS, port %d: not opened, %d", way.port, code);
	else qCDebug(bytes_log, "https by the system's own TLS, port %d", way.port);
	return code;
}
} // namespace

void snurra_set_https_way(std::function<snurra_https_way()> way) {
	std::lock_guard<std::mutex> hold(way_lock);
	given_way = std::move(way);
}

QByteArray snurra_by_proxy(const QByteArray &address, QByteArray *authority) {
	/* A piece under a key is opened through "crypto+" (HLS's AES). */
	QByteArray before;
	for (const char *wrap : { "crypto+", "crypto:" })
		if (address.startsWith(wrap)) before = wrap;
	const QByteArray inner = address.mid(before.size());
	if (inner.left(8).toLower() != "https://") return {};
	const QByteArray rest = inner.mid(8);
	qsizetype end = rest.size();
	for (const char mark : { '/', '?', '#' })
		if (const qsizetype at = rest.indexOf(mark); at >= 0) end = std::min(end, at);
	QByteArray server = rest.left(end);
	/* Its port said, past an IPv6 address's own colons. */
	const QByteArray host = server.mid(server.lastIndexOf('@') + 1);
	if (host.isEmpty()) return {};
	if (!host.mid(host.lastIndexOf(']') + 1).contains(':')) server += ":443";
	if (authority) *authority = server.mid(server.lastIndexOf('@') + 1).toLower();
	return before + "http://" + server + (end < rest.size() && rest.at(end) != '/' ? "/" : "") + rest.mid(end);
}

int snurra_avformat_open(AVFormatContext **format, const QString &name) {
	static std::mutex manifests;
	/* Every file FFmpeg reads comes through here: a tune, a film, a
	 * deck's peaks and tags, the stems -- and none is the store's. */
	if (!snurra_is_url(name) && snurra_store_keeps_out(name)) return AVERROR(EACCES);
	const QByteArray encoded = QFile::encodeName(name);
	if (!snurra_is_url(name) && !name.endsWith(QLatin1String(".mpd"), Qt::CaseInsensitive))
		return avformat_open_input(format, encoded.constData(), nullptr, nullptr);
	std::lock_guard<std::mutex> hold(manifests);
	{
		std::lock_guard<std::mutex> way(way_lock);
#ifdef Q_OS_ANDROID
		const bool by_proxy = true;
#else
		const bool by_proxy = bool(given_way);
#endif
		if (by_proxy) {
			if (!*format) *format = avformat_alloc_context();
			if (!*format) return AVERROR(ENOMEM);
			if (!open_as_made) open_as_made = (*format)->io_open;
			(*format)->io_open = open_address;
		}
	}
	return avformat_open_input(format, encoded.constData(), nullptr, nullptr);
}
