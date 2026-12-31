#ifndef SNURRA_ESTATE_H
#define SNURRA_ESTATE_H

#include <QByteArray>
#include <QElapsedTimer>
#include <QString>

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <vector>

#include "snurra/beats.h"
#include "snurra/source.h"

extern "C" {
#include "local/rpc.h"
#include "local/rpc_err.h"
}

/*
 * The estate's music (project.md sec 3b): the files this user's hosts and
 * contacts have catalogued, as fuzznet's node lists them, played from
 * whichever host holds them. The player is a client of the user's own node
 * over its local socket -- fuzznet's typed calls (local/rpc.h), so no verb
 * and no format is snurra's -- and the library, which other projects link,
 * knows none of it: the player alone builds this (app/fuzznet.pri).
 *
 * A file is named "fuzznet:ROOT", ROOT its 64 hex digits, and opened as
 * bytes through snurra_set_bytes_resolver, so every process the player
 * starts reads it the same way.
 */

/* Where the node answers: $SNURRA_FUZZNET_SOCKET, else fuzznet's own
 * default ("default", its sec 663). */
QByteArray snurra_estate_socket();

/* "fuzznet:ROOT" for a root, and back; false for any other name. */
QString snurra_estate_name(const uint8_t root[FZN_RPC_BLOB_HASH_LEN]);
bool snurra_estate_root(const QString &name, uint8_t root[FZN_RPC_BLOB_HASH_LEN]);

/* One file the catalogue names. */
struct snurra_estate_file {
	QString name;       /* as catalogued, the reference */
	QString kind;
	QByteArray root;    /* 32 bytes */
	qint64 size = 0;    /* 0 where none is known */
	qint64 duration_ms = 0;
	int holders = 0;    /* this user's hosts that hold it */
	bool here = false;  /* this host among them */
};

/* The whole catalogue, paged as the node gives it; empty with `error`
 * saying why where the node did not answer -- not running is the usual. */
std::vector<snurra_estate_file> snurra_estate_list(QString *error);

/*
 * One file's bytes as the node holds them, whole or still arriving, read at
 * an offset without blocking (snurra's source.h):
 *  - read: one slice at the offset (the node's 8 KiB at most); none while
 *    the bytes are not here yet, the end of file past the end;
 *  - has: from the playable prefix the last read saw, or yes when whole;
 *  - want: where the reader goes next; when that is not here, the node's
 *    fetch is moved there (fuzznet sec 998), once for each place asked.
 * A connection of its own: snurra reads from its decoding thread.
 * fuzzypickles carries the same (its fzp_library_bytes); this is the
 * player's, since snurra cannot depend on a project that depends on it.
 */
class snurra_estate_bytes : public snurra_bytes {
public:
	explicit snurra_estate_bytes(const uint8_t root[FZN_RPC_BLOB_HASH_LEN]);

	int64_t size() const override { return m_size.load(); }
	int64_t read(int64_t offset, uint8_t *out, int64_t n) override;
	bool has(int64_t offset, int64_t n) const override;
	void want(int64_t offset) override;

	/* For tests: how many times the fetch was moved, and how many times
	 * the reader said where it was at all -- which finds its bytes here
	 * already, and needs no move, when the fetch has outrun it. */
	int wants_asked() const { return m_wants.load(); }
	int wants_told() const { return m_told.load(); }
	int wants_missing() const { return m_missing.load(); }
	/* The node's words for the last call that failed; empty after one
	 * that did not. */
	QString last_error();
	/* Whether opening it began this node's fetch: held nowhere here. */
	bool begun() const { return m_begun; }

private:
	std::mutex m_lock;   /* the call and its reply: one request at a time */
	fzn_rpc_t m_call;
	uint8_t m_root[FZN_RPC_BLOB_HASH_LEN];
	std::unique_ptr<fzn_rpc_library_play_resp_t> m_reply;   /* 8 KiB and more: not on a stack */
	std::atomic<int64_t> m_size{ -1 };
	std::atomic<int64_t> m_playable{ 0 };
	std::atomic<bool> m_complete{ false };
	int64_t m_wanted = -1;
	bool m_refused = false;    /* the node would not fetch from there, yet */
	QElapsedTimer m_asked;     /* since it was told to */
	QString m_error;
	bool m_begun = false;
	std::atomic<int> m_wants{ 0 };
	std::atomic<int> m_told{ 0 };
	std::atomic<int> m_missing{ 0 };   /* told where bytes were not here */
	void took(const fzn_rpc_library_play_resp_t &reply);
	void fetch_wanted();
};

/* A "fuzznet:ROOT"'s catalogued name, asked of the node once; empty for
 * another name, or where the node does not say. */
QString snurra_estate_title(const QString &name);

/*
 * The estate's music (fuzznet's music catalogue, its secs 1449, 1457):
 * what each tune says of itself, and what the host holding it heard --
 * tempo, first beat, key, loudness, peak -- as text the way it was
 * asserted, empty where nothing was. Asked of the node in one call.
 */
struct snurra_estate_tune {
	QString name;       /* fuzznet:ROOT */
	QString file_name;  /* as catalogued: "set.mp3" */
	QString title, artist;
	QString bpm, beat, key, loudness, peak;
	QByteArray tracklist;   /* its tracklist's root (32 bytes), or empty */
};
std::vector<snurra_estate_tune> snurra_estate_music(QString *error);
/* One tune's row, by its fuzznet:ROOT name: 1 with it, 0 where the node
 * has it as no tune, -1 where the node could not be asked, -2 where the
 * node is from before the call (fuzznet d9773b5d) and only the whole
 * catalogue can say. */
int snurra_estate_music_one(const QString &name, snurra_estate_tune &tune, QString *error);
/* A tune's grid from what its host heard, at `rate`: false where it heard
 * neither a tempo nor a key. */
bool snurra_estate_grid(const snurra_estate_tune &tune, int rate, snurra_beat_grid &grid);
/* The grid for a fuzznet:ROOT from the catalogue, kept a minute a process
 * (snurra_set_heard_grids; installed by snurra_estate_install). */
bool snurra_estate_heard(const QString &name, int rate, snurra_beat_grid &grid);
/* A tune's tracklist from the file the catalogue names as its companion
 * (fuzznet's sec 1472: a .cue, or FFmpeg's metadata, beside it where its
 * bytes are), fetched here and read as chapters; waits for its bytes until
 * `stop` says or 20 s pass (snurra_set_chapters_resolver; installed by
 * snurra_estate_install). */
std::vector<snurra_chapter> snurra_estate_tracklist(const QString &name, const std::function<bool()> &stop);

/* Has snurra_open_source open "fuzznet:ROOT" names as snurra_estate_bytes,
 * and snurra_title_of call them by their catalogued names. */
/* `other`: asked for every name that is not the estate's. */
void snurra_estate_install(snurra_bytes_resolver other = nullptr);

/* The catalogue as rows of `library` (its set_entries, source "estate"):
 * listed off the UI thread now and each minute after, a file's name as
 * catalogued, where it is held in the Folder column. No node, no rows --
 * a player with no fuzznet looks as it did. What it returns lists them
 * again at once, for whoever knows there is more. */
class snurra_library;
std::function<void()> snurra_estate_offer(snurra_library *library);

#endif
