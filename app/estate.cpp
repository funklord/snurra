#include "estate.h"

#include <QCoreApplication>
#include <QDir>
#include <QTemporaryFile>
#include <QElapsedTimer>
#include <QHash>
#include <QLoggingCategory>
#include <QPointer>
#include <QTimer>

#include <algorithm>
#include <cstring>
#include <thread>

#include "snurra/fingerprint.h"
#include "snurra/library.h"

Q_LOGGING_CATEGORY(estate_log, "snurra.estate", QtInfoMsg)

QByteArray snurra_estate_socket() {
	const QByteArray set = qgetenv("SNURRA_FUZZNET_SOCKET");
	return set.isEmpty() ? QByteArrayLiteral("default") : set;
}

QString snurra_estate_name(const uint8_t root[FZN_RPC_BLOB_HASH_LEN]) {
	return QStringLiteral("fuzznet:")
	       + QString::fromLatin1(QByteArray(reinterpret_cast<const char *>(root), FZN_RPC_BLOB_HASH_LEN).toHex());
}

bool snurra_estate_root(const QString &name, uint8_t root[FZN_RPC_BLOB_HASH_LEN]) {
	if (!name.startsWith(QLatin1String("fuzznet:"))) return false;
	const QByteArray hex = name.mid(8).toLatin1();
	if (hex.size() != 2 * FZN_RPC_BLOB_HASH_LEN) return false;
	for (char c : hex)
		if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
	const QByteArray bytes = QByteArray::fromHex(hex);
	memcpy(root, bytes.constData(), FZN_RPC_BLOB_HASH_LEN);
	return true;
}

std::vector<snurra_estate_file> snurra_estate_list(QString *error) {
	std::vector<snurra_estate_file> files;
	fzn_rpc_t call;
	fzn_rpc_init(&call);
	if (fzn_rpc_set_node_socket(&call, snurra_estate_socket().constData()) != 0) {
		if (error) *error = QStringLiteral("no socket for the node");
		return files;
	}
	fzn_rpc_library_list_all_t all{};
	const int asked = fzn_rpc_library_list(&call, &all);
	if (asked != FZN_RPC_OK && error) *error = QString::fromUtf8(call.error);
	for (size_t i = 0; i < all.count; ++i) {
		const fzn_rpc_library_list_entry_t &entry = all.entries[i];
		snurra_estate_file file;
		file.name = QString::fromUtf8(entry.name, int(entry.name_len));
		file.kind = QString::fromUtf8(entry.kind, int(entry.kind_len));
		file.root = QByteArray(reinterpret_cast<const char *>(entry.root), sizeof entry.root);
		file.size = qint64(entry.size);
		file.duration_ms = qint64(entry.duration_ms);
		file.holders = entry.holders;
		file.here = entry.held_here != 0;
		files.push_back(file);
	}
	fzn_rpc_library_list_release(&all);
	return files;
}

snurra_estate_bytes::snurra_estate_bytes(const uint8_t root[FZN_RPC_BLOB_HASH_LEN])
    : m_reply(std::make_unique<fzn_rpc_library_play_resp_t>()) {
	fzn_rpc_init(&m_call);
	(void)fzn_rpc_set_node_socket(&m_call, snurra_estate_socket().constData());
	memcpy(m_root, root, FZN_RPC_BLOB_HASH_LEN);
	/* The size, and how much is here, from a one-byte read: the status
	 * probe the node's own description names. */
	std::lock_guard<std::mutex> hold(m_lock);
	const int probed = fzn_rpc_library_play(&m_call, m_root, 0, 1, m_reply.get());
	if (probed == FZN_RPC_OK) {
		took(*m_reply);
		return;
	}
	/* None of it here yet: a file another host holds, which this node reads
	 * only once a fetch has begun. fuzznet says so with its own code since
	 * bbe14fc (it said "not in the library" before, 2026-11-14), and leaves
	 * beginning it to the player, a probe being what a listing makes of
	 * every row. Opened to be played, it is begun, from the start; the
	 * reader moves it where it seeks (want). Any other failure is left. */
	m_error = QString::fromUtf8(m_call.error);
	if (probed != FZN_RPC_ERR_NOT_FETCHED) return;
	if (fzn_rpc_blob_fetch_at(&m_call, m_root, 0) != FZN_RPC_OK) {
		m_error = QString::fromUtf8(m_call.error);
		return;
	}
	m_begun = true;
	if (fzn_rpc_library_play(&m_call, m_root, 0, 1, m_reply.get()) == FZN_RPC_OK) {
		took(*m_reply);
		m_error.clear();
	}
}

QString snurra_estate_bytes::last_error() {
	std::lock_guard<std::mutex> hold(m_lock);
	return m_error;
}

void snurra_estate_bytes::took(const fzn_rpc_library_play_resp_t &reply) {
	if (reply.size > 0) m_size.store(int64_t(reply.size));
	m_playable.store(int64_t(reply.playable));
	m_complete.store(reply.complete != 0);
}

int64_t snurra_estate_bytes::read(int64_t offset, uint8_t *out, int64_t n) {
	if (offset < 0 || n <= 0) return 0;
	const int64_t size = m_size.load();
	if (size >= 0 && offset >= size) return -1;
	std::lock_guard<std::mutex> hold(m_lock);
	const uint16_t want = uint16_t(std::min<int64_t>(n, FZN_RPC_LIBRARY_PLAY_MAX_SLICE));
	if (fzn_rpc_library_play(&m_call, m_root, uint64_t(offset), want, m_reply.get()) != FZN_RPC_OK) {
		m_error = QString::fromUtf8(m_call.error);
		if (m_refused && m_asked.elapsed() > 1000) fetch_wanted();
		return 0;
	}
	m_error.clear();
	took(*m_reply);
	if (m_reply->underrun) return 0;        /* not here yet */
	if (m_reply->data_len == 0) return -1;  /* past the end */
	const int64_t got = std::min<int64_t>(int64_t(m_reply->data_len), n);
	memcpy(out, m_reply->data, size_t(got));
	return got;
}

bool snurra_estate_bytes::has(int64_t offset, int64_t n) const {
	if (m_complete.load()) return true;
	return offset >= 0 && offset + n <= m_playable.load();
}

void snurra_estate_bytes::want(int64_t offset) {
	if (offset >= 0) m_told++;
	if (m_complete.load() || offset < 0 || has(offset, 1)) return;
	m_missing++;
	std::lock_guard<std::mutex> hold(m_lock);
	if (offset == m_wanted) return;
	m_wanted = offset;
	fetch_wanted();
}

/* The fetch told to begin at m_wanted; under m_lock. Refused, it is asked
 * again as the reader comes back (read), which itself says what it wants
 * only once: a host just joined knows a tune's name a round, a minute,
 * before where its bytes are, and refuses until then. */
void snurra_estate_bytes::fetch_wanted() {
	m_asked.start();
	const bool had = m_refused;
	m_refused = fzn_rpc_blob_fetch_at(&m_call, m_root, uint64_t(m_wanted)) != FZN_RPC_OK;
	if (!m_refused) m_wants++;
	if (m_refused && !had) qCInfo(estate_log, "a tune cannot be fetched yet, and is asked for again: %s", m_call.error);
	else if (had && !m_refused) qCInfo(estate_log, "a tune asked for again is fetched");
}

QString snurra_estate_title(const QString &name) {
	uint8_t root[FZN_RPC_BLOB_HASH_LEN];
	if (!snurra_estate_root(name, root)) return QString();
	/* Asked once a name: a tile is titled on the UI thread. */
	static std::mutex lock;
	static QHash<QString, QString> known;
	{
		std::lock_guard<std::mutex> hold(lock);
		if (known.contains(name)) return known.value(name);
	}
	fzn_rpc_t call;
	fzn_rpc_init(&call);
	QString title;
	auto shown = std::make_unique<fzn_rpc_library_show_resp_t>();
	if (fzn_rpc_set_node_socket(&call, snurra_estate_socket().constData()) == 0
	    && fzn_rpc_library_show(&call, root, shown.get()) == FZN_RPC_OK)
		title = QString::fromUtf8(shown->name, int(shown->name_len));
	if (!title.isEmpty()) {
		std::lock_guard<std::mutex> hold(lock);
		known.insert(name, title);
	}
	return title;
}

namespace {
/* A row of the music catalogue as the player keeps it. */
snurra_estate_tune tune_of(const fzn_rpc_music_entry_t &entry) {
	/* Each field NUL-terminated by the call; read no further than its room. */
	auto text = [](const char *field, size_t room) { return QString::fromUtf8(field, int(qstrnlen(field, uint(room)))); };
	snurra_estate_tune tune;
	tune.name = snurra_estate_name(entry.root);
	tune.title = text(entry.title, sizeof entry.title);
	tune.artist = text(entry.artist, sizeof entry.artist);
	tune.bpm = text(entry.bpm, sizeof entry.bpm);
	tune.beat = text(entry.beat, sizeof entry.beat);
	tune.key = text(entry.key, sizeof entry.key);
	tune.loudness = text(entry.loudness, sizeof entry.loudness);
	tune.peak = text(entry.peak, sizeof entry.peak);
	tune.file_name = text(entry.name, sizeof entry.name);
	if (entry.has_tracklist) tune.tracklist = QByteArray(reinterpret_cast<const char *>(entry.tracklist), sizeof entry.tracklist);
	return tune;
}
}   // namespace

std::vector<snurra_estate_tune> snurra_estate_music(QString *error) {
	std::vector<snurra_estate_tune> tunes;
	fzn_rpc_t call;
	fzn_rpc_init(&call);
	if (fzn_rpc_set_node_socket(&call, snurra_estate_socket().constData()) != 0) {
		if (error) *error = QStringLiteral("no socket for the node");
		return tunes;
	}
	fzn_rpc_music_list_t all{};
	if (fzn_rpc_music_list(&call, &all) != FZN_RPC_OK && error) *error = QString::fromUtf8(call.error);
	for (size_t i = 0; i < all.count; ++i) tunes.push_back(tune_of(all.entries[i]));
	fzn_rpc_music_list_release(&all);
	return tunes;
}

int snurra_estate_music_one(const QString &name, snurra_estate_tune &tune, QString *error) {
	uint8_t root[FZN_RPC_BLOB_HASH_LEN];
	if (!snurra_estate_root(name, root)) return 0;
	fzn_rpc_t call;
	fzn_rpc_init(&call);
	if (fzn_rpc_set_node_socket(&call, snurra_estate_socket().constData()) != 0) {
		if (error) *error = QStringLiteral("no socket for the node");
		return -1;
	}
	fzn_rpc_music_list_t one{};
	const int asked = fzn_rpc_music_one(&call, root, &one);
	if (asked != FZN_RPC_OK) {
		if (error) *error = QString::fromUtf8(call.error);
		fzn_rpc_music_list_release(&one);
		return asked == FZN_RPC_ERR_MALFORMED ? -2 : -1;
	}
	const int found = one.count > 0 ? 1 : 0;
	if (found) tune = tune_of(one.entries[0]);
	fzn_rpc_music_list_release(&one);
	return found;
}

bool snurra_estate_grid(const snurra_estate_tune &tune, int rate, snurra_beat_grid &grid) {
	bool has_bpm = false, has_beat = false;
	const double bpm = tune.bpm.toDouble(&has_bpm);
	const double beat = tune.beat.toDouble(&has_beat);
	const int key = snurra_key_parse(tune.key);
	if (!(has_bpm && bpm > 0) && key < 0) return false;
	grid = snurra_beat_grid{};
	grid.rate = rate;
	/* fuzznet's message 20261126T0713Z: a beat is 60 * rate / bpm frames,
	 * from beat * rate. */
	if (has_bpm && bpm > 0) {
		grid.period = 60.0 * rate / bpm;
		grid.first = has_beat ? beat * rate : 0;
	}
	grid.key = key;
	grid.loudness = tune.loudness.toDouble(&grid.loudness_known);
	grid.peak = tune.peak.toDouble();
	return true;
}

namespace {
/* The whole catalogue in one call, kept a minute: a tile asks for its
 * tunes one by one, and the node has no call for one tune's facts. Only
 * what a grid needs is kept, not the call's 2.6 KB a row. */
struct heard_tune {
	QString bpm, beat, key, loudness, peak;
	QString file_name;
	QByteArray tracklist;
	bool music = true;     /* false: asked, and the node has it as no tune */
	QElapsedTimer asked;   /* when the node last said */
};
std::mutex heard_lock;
QHash<QString, heard_tune> heard_known;

heard_tune heard_from(const snurra_estate_tune &tune) {
	heard_tune heard{ tune.bpm, tune.beat, tune.key, tune.loudness, tune.peak, tune.file_name, tune.tracklist, true, {} };
	heard.asked.start();
	return heard;
}

/* The whole catalogue, as the browser's listing has it. */
void remember(const std::vector<snurra_estate_tune> &tunes) {
	heard_known.clear();
	for (const snurra_estate_tune &tune : tunes) heard_known.insert(tune.name, heard_from(tune));
}

/* What the catalogue says of `name`, asked of the node -- that tune
 * alone, by its root (fuzznet d9773b5d, fzn_rpc_music_one) -- when not
 * asked yet, last asked a minute ago, or five seconds ago where it was no
 * tune or `lacking` something: a node hears a tune, and links its
 * companions, some seconds after it is stored. A node from before that
 * call is asked for the whole catalogue instead. Under heard_lock. */
bool heard_of(const QString &name, heard_tune &tune, const std::function<bool(const heard_tune &)> &lacking) {
	const auto had = heard_known.constFind(name);
	const bool stale = had == heard_known.constEnd() || had->asked.elapsed() > 60000
	                   || ((!had->music || lacking(*had)) && had->asked.elapsed() > 5000);
	if (stale) {
		QString error;
		snurra_estate_tune one;
		const int found = snurra_estate_music_one(name, one, &error);
		if (found == 1) heard_known.insert(name, heard_from(one));
		else if (found == 0 || found == -1) {
			/* No tune, or no answer: said so, and asked again later. */
			heard_tune none;
			none.music = false;
			none.asked.start();
			heard_known.insert(name, none);
		} else {
			remember(snurra_estate_music(&error));
		}
	}
	const auto found = heard_known.constFind(name);
	if (found == heard_known.constEnd() || !found->music) return false;
	tune = *found;
	return true;
}
}   // namespace

bool snurra_estate_heard(const QString &name, int rate, snurra_beat_grid &grid) {
	uint8_t root[FZN_RPC_BLOB_HASH_LEN];
	if (!snurra_estate_root(name, root)) return false;
	heard_tune heard;
	{
		std::lock_guard<std::mutex> hold(heard_lock);
		if (!heard_of(name, heard, [](const heard_tune &t) { return t.bpm.isEmpty() && t.key.isEmpty(); })) return false;
	}
	snurra_estate_tune tune;
	tune.bpm = heard.bpm;
	tune.beat = heard.beat;
	tune.key = heard.key;
	tune.loudness = heard.loudness;
	tune.peak = heard.peak;
	return snurra_estate_grid(tune, rate, grid);
}

std::vector<snurra_chapter> snurra_estate_tracklist(const QString &name, const std::function<bool()> &stop) {
	uint8_t root[FZN_RPC_BLOB_HASH_LEN];
	if (!snurra_estate_root(name, root)) return {};
	heard_tune tune;
	{
		std::lock_guard<std::mutex> hold(heard_lock);
		if (!heard_of(name, tune, [](const heard_tune &t) { return t.tracklist.isEmpty(); })
		    || tune.tracklist.size() != FZN_RPC_BLOB_HASH_LEN)
			return {};
	}
	/* Its bytes, whole: a sheet is a few kilobytes, fetched here if it is
	 * held elsewhere, as a tune's are when played. */
	snurra_estate_bytes bytes(reinterpret_cast<const uint8_t *>(tune.tracklist.constData()));
	constexpr int64_t MOST = 1024 * 1024;
	QByteArray text;
	QElapsedTimer waited;
	waited.start();
	for (int64_t at = 0;;) {
		const int64_t size = bytes.size();
		if (size > MOST) return {};
		if (size >= 0 && at >= size) break;
		uint8_t piece[4096];
		const int64_t got = bytes.read(at, piece, sizeof piece);
		if (got < 0) break;
		if (got > 0) {
			text.append(reinterpret_cast<const char *>(piece), qsizetype(got));
			at += got;
			if (at > MOST) return {};
			continue;
		}
		if ((stop && stop()) || waited.elapsed() > 20000) return {};
		bytes.want(at);
		bytes.wait(100);
	}
	/* Read as the file it is: FFmpeg's metadata by its first line, else a
	 * cue sheet, whose FILE names the tune as it was catalogued. */
	const bool ffmetadata = text.startsWith(";FFMETADATA");
	QTemporaryFile file(QDir::tempPath() + (ffmetadata ? QStringLiteral("/snurra-tracklist-XXXXXX.ffmetadata")
	                                                   : QStringLiteral("/snurra-tracklist-XXXXXX.cue")));
	if (!file.open() || file.write(text) != text.size() || !file.flush()) return {};
	return ffmetadata ? snurra_read_chapters(file.fileName()) : snurra_read_cue(file.fileName(), tune.file_name);
}

void snurra_estate_install(snurra_bytes_resolver other) {
	snurra_set_bytes_resolver([other](const QString &name) -> std::shared_ptr<snurra_bytes> {
		uint8_t root[FZN_RPC_BLOB_HASH_LEN];
		if (!snurra_estate_root(name, root)) return other ? other(name) : nullptr;
		return std::make_shared<snurra_estate_bytes>(root);
	});
	snurra_set_title_resolver(snurra_estate_title);
	/* A root names the file's bytes by their hash: what is kept of it,
	 * its beat and key, holds while the name does. */
	snurra_set_lasting_names([](const QString &name) {
		uint8_t root[FZN_RPC_BLOB_HASH_LEN];
		return snurra_estate_root(name, root);
	});
	/* What the host holding a tune heard, where nothing is kept here: the
	 * estate's one analysis rather than every player's (the holder in
	 * fuzznet's session, 2026-11-26: "Snurra should use our
	 * browser/catalog"). */
	snurra_set_heard_grids(snurra_estate_heard);
	/* And a tune's tracklist kept beside it, as its chapters. */
	snurra_set_chapters_resolver(snurra_estate_tracklist);
}

std::function<void()> snurra_estate_offer(snurra_library *library) {
	QPointer<snurra_library> to(library);
	auto list = [to] {
		/* Its own thread: a node that is busy answers late, and the window
		 * must not wait. Nothing it holds outlives the library but the
		 * pointer, asked on the UI thread. */
		std::thread([to] {
			QString error;
			const std::vector<snurra_estate_file> files = snurra_estate_list(&error);
			/* A tune's own title and artist, where its tags gave them. */
			QHash<QString, snurra_estate_tune> music;
			const std::vector<snurra_estate_tune> tunes = snurra_estate_music(nullptr);
			for (const snurra_estate_tune &tune : tunes) music.insert(tune.name, tune);
			/* And what each was heard as, so the rows' BPM and key, read
			 * on the UI thread, ask the node nothing more. */
			{
				std::lock_guard<std::mutex> hold(heard_lock);
				remember(tunes);
			}
			std::vector<snurra_library_entry> rows;
			for (const snurra_estate_file &file : files) {
				snurra_library_entry row;
				row.name = snurra_estate_name(reinterpret_cast<const uint8_t *>(file.root.constData()));
				const snurra_estate_tune tune = music.value(row.name);
				row.title = tune.title.isEmpty() ? file.name : snurra_shown_title(file.name, tune.title);
				row.artist = tune.artist;
				row.where = file.here ? QCoreApplication::translate("estate", "on this host")
				                      : QCoreApplication::translate("estate", "on %n other host(s)", nullptr, file.holders);
				rows.push_back(row);
			}
			QMetaObject::invokeMethod(qApp, [to, rows] {
				if (to) to->set_entries(QStringLiteral("estate"), rows);
			});
		}).detach();
	};
	list();
	QTimer *again = new QTimer(library);
	again->setInterval(60000);
	QObject::connect(again, &QTimer::timeout, library, list);
	again->start();
	return list;
}
