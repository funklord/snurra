#ifndef SNURRA_BYTES_INPUT_H
#define SNURRA_BYTES_INPUT_H

#include <QByteArray>
#include <QString>

#include <cstdint>
#include <functional>
#include <memory>

#include "snurra/source.h"

struct AVFormatContext;
struct AVIOContext;

/*
 * avformat_open_input for `name`, one thread at a time where it may be a
 * DASH manifest -- a URL, or a name ending .mpd. FFmpeg's DASH demuxer
 * calls libxml2's xmlCleanupParser after each manifest, which frees
 * process-wide state: a tile's sound and picture readers opening one DASH
 * URL at once freed it twice (AddressSanitizer, 2026-11-14, 3 runs in 10;
 * once a crash in the suite). A local file opens as before, unserialised.
 */
int snurra_avformat_open(AVFormatContext **format, const QString &name);

/*
 * The way to an https address where FFmpeg has no TLS of its own, as a
 * phone's kit has not: an http proxy on this machine (snurra_proxy.java)
 * that goes there over the system's. Every address FFmpeg opens for a name
 * goes by it, a playlist's pieces too. `secure` tells it which servers are
 * reached so, `word` is what it knows its own by. No port: none, and
 * FFmpeg's own TLS is used.
 */
struct snurra_https_way {
	int port = -1;
	QByteArray word;
	std::function<void(const QByteArray &authority)> secure;
};
/* Asked at each https address; null, the system's own: Android's, none
 * elsewhere. */
void snurra_set_https_way(std::function<snurra_https_way()> way);
/* `address` as it is asked of the proxy -- "https://host/path" as
 * "http://host:443/path", one wrapped in "crypto+" too -- and the server
 * it names, "host:443"; empty where it is no https one. */
QByteArray snurra_by_proxy(const QByteArray &address, QByteArray *authority);

/*
 * FFmpeg reading a snurra_bytes (source.h): the input a sound's reader and a
 * picture's reader both open the host's bytes through. A read of bytes not
 * here yet waits for them, telling the transport where (want), and gives
 * the wait up when `interrupted` says; the bytes are opened as a stream
 * first, unseekable, so a format that would seek to their end does not
 * wait for all of them before anything plays.
 */
class snurra_bytes_input {
public:
	snurra_bytes_input() = default;
	snurra_bytes_input(const snurra_bytes_input &) = delete;
	snurra_bytes_input &operator=(const snurra_bytes_input &) = delete;
	/* Close the format open() gave before this goes: it reads through here. */
	~snurra_bytes_input();

	/* The bytes opened as a format, streams found, or null. `name` hints
	 * at the kind. Blocks until the format is known, or interrupted. */
	AVFormatContext *open(std::shared_ptr<snurra_bytes> bytes, const QString &name, std::function<bool()> interrupted);

	snurra_bytes *bytes() const { return m_bytes.get(); }

private:
	static int read(void *opaque, uint8_t *buffer, int size);
	static int64_t seek(void *opaque, int64_t offset, int whence);

	std::shared_ptr<snurra_bytes> m_bytes;
	std::function<bool()> m_interrupted;
	AVIOContext *m_io = nullptr;
	int64_t m_position = 0;
	int64_t m_wanted = -1;   /* the last offset told to the transport */
};

#endif
