#include "snurra/store.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QMutex>
#include <QStandardPaths>
#include <QCoreApplication>

#include <atomic>

#include "snurra/source.h"

#ifdef SNURRA_STORE
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#endif

Q_LOGGING_CATEGORY(store_log, "snurra.store", QtInfoMsg)

namespace {

/* What is kept of a tune's tags: raised when the reading of them would
 * read more or otherwise, so all are read again. */
constexpr int TAGS_VERSION = 2;   /* 2: comment, label, remixer, bitrate */

/* The file as it is now: its size and time, and a cue sheet's beside it,
 * which gives a mix its chapters. */
QString stamp_of(const QString &path) {
	const QFileInfo file(path);
	if (!file.isFile()) return {};
	QString said = snurra_stamp_before(path, file.size(), file.lastModified().toMSecsSinceEpoch());
	const QFileInfo sheet(file.absolutePath() + QLatin1Char('/') + file.completeBaseName() + QStringLiteral(".cue"));
	if (sheet.exists()) said += QStringLiteral(" %1").arg(sheet.lastModified().toMSecsSinceEpoch());
	return said;
}

QString store_folder() {
	QString dir = qEnvironmentVariable("SNURRA_CACHE");
	if (dir.isEmpty()) dir = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/snurra");
	return dir;
}

QJsonObject json_of(const snurra_tags &tags) {
	QJsonArray chapters;
	for (const snurra_chapter &one : tags.chapters) chapters << QJsonArray{ double(one.start_us), one.title };
	return QJsonObject{ { "title", tags.title }, { "artist", tags.artist }, { "released", tags.released }, { "album", tags.album }, { "genre", tags.genre },
		                { "length_us", double(tags.length_us) }, { "chapters", chapters }, { "lyrics", tags.lyrics }, { "video", tags.video },
		                { "comment", tags.comment }, { "label", tags.label }, { "remixer", tags.remixer }, { "bitrate_kbps", tags.bitrate_kbps } };
}

snurra_tags tags_of(const QJsonObject &json) {
	snurra_tags tags;
	tags.title = json.value(QLatin1String("title")).toString();
	tags.artist = json.value(QLatin1String("artist")).toString();
	tags.released = json.value(QLatin1String("released")).toString();
	tags.album = json.value(QLatin1String("album")).toString();
	tags.genre = json.value(QLatin1String("genre")).toString();
	tags.length_us = qint64(json.value(QLatin1String("length_us")).toDouble());
	for (const QJsonValue &one : json.value(QLatin1String("chapters")).toArray()) {
		const QJsonArray pair = one.toArray();
		tags.chapters.push_back({ qint64(pair.at(0).toDouble()), pair.at(1).toString() });
	}
	tags.lyrics = json.value(QLatin1String("lyrics")).toString();
	tags.video = json.value(QLatin1String("video")).toInt(-1);
	tags.comment = json.value(QLatin1String("comment")).toString();
	tags.label = json.value(QLatin1String("label")).toString();
	tags.remixer = json.value(QLatin1String("remixer")).toString();
	tags.bitrate_kbps = json.value(QLatin1String("bitrate_kbps")).toInt();
	return tags;
}

/* What the list shows of it, its lyrics' text aside. */
QJsonObject row_of(const snurra_tags &tags) {
	QJsonObject row = json_of(tags);
	row.remove(QLatin1String("lyrics"));
	row.insert(QLatin1String("genre_by_hand"), tags.genre_by_hand);
	row.insert(QLatin1String("genre_heard"), tags.genre_heard);
	row.insert(QLatin1String("genre_heard_sure"), tags.genre_heard_sure);
	row.insert(QLatin1String("bpm"), tags.bpm);
	row.insert(QLatin1String("key"), tags.key);
	row.insert(QLatin1String("catchy"), tags.catchy);
	row.insert(QLatin1String("catchy_sure"), tags.catchy_sure);
	row.insert(QLatin1String("catchy_said"), tags.catchy_said);
	row.insert(QLatin1String("sounds_like"), tags.sounds_like);
	row.insert(QLatin1String("sounds_like_spread"), tags.sounds_like_spread);
	row.insert(QLatin1String("sounds_like_parts"), tags.sounds_like_parts);
	row.insert(QLatin1String("genre_heard_parts"), tags.genre_heard_parts);
	row.insert(QLatin1String("energy"), tags.energy);
	row.insert(QLatin1String("energy_said"), tags.energy_said);
	row.insert(QLatin1String("badges"), tags.badges);
	row.insert(QLatin1String("guessed"), tags.guessed);
	row.insert(QLatin1String("added_ms"), double(tags.added_ms));
	row.insert(QLatin1String("rating"), tags.rating);
	row.insert(QLatin1String("colour"), tags.colour);
	return row;
}

#ifdef SNURRA_STORE
/* Raised when a row would hold more, or otherwise. */
constexpr int ROWS_VERSION = 3;   /* 2: as TAGS_VERSION; 3: the energy */

snurra_tags tags_of_row(const QJsonObject &row) {
	snurra_tags tags = tags_of(row);
	tags.genre_by_hand = row.value(QLatin1String("genre_by_hand")).toString();
	tags.genre_heard = row.value(QLatin1String("genre_heard")).toString();
	tags.genre_heard_sure = row.value(QLatin1String("genre_heard_sure")).toDouble();
	tags.bpm = row.value(QLatin1String("bpm")).toDouble();
	tags.key = row.value(QLatin1String("key")).toInt(-1);
	tags.catchy = row.value(QLatin1String("catchy")).toInt(-1);
	tags.catchy_sure = row.value(QLatin1String("catchy_sure")).toBool();
	tags.catchy_said = row.value(QLatin1String("catchy_said")).toString();
	tags.sounds_like = row.value(QLatin1String("sounds_like")).toInt();
	tags.sounds_like_spread = row.value(QLatin1String("sounds_like_spread")).toInt();
	tags.sounds_like_parts = row.value(QLatin1String("sounds_like_parts")).toString();
	tags.genre_heard_parts = row.value(QLatin1String("genre_heard_parts")).toString();
	tags.energy = row.value(QLatin1String("energy")).toInt();
	tags.energy_said = row.value(QLatin1String("energy_said")).toString();
	tags.badges = row.value(QLatin1String("badges")).toInt();
	tags.guessed = row.value(QLatin1String("guessed")).toInt();
	tags.added_ms = qint64(row.value(QLatin1String("added_ms")).toDouble());
	tags.rating = row.value(QLatin1String("rating")).toInt();
	tags.colour = row.value(QLatin1String("colour")).toString();
	return tags;
}

QString store_file() {
	const QString dir = store_folder();
	/* Made once: asked for at each query, it was a good part of each. */
	static thread_local QString made;
	if (made != dir && QDir().mkpath(dir)) made = dir;
	return dir + QStringLiteral("/snurra.db");
}

/* This thread's connection, as Qt has a connection used only by the thread
 * that made it; open, with its tables, or not valid. */
struct held_t {
	const QString name = QStringLiteral("snurra-store-%1").arg(next.fetch_add(1));
	~held_t() {
		/* Not once Qt itself is being taken down, as the main thread's is. */
		if (QCoreApplication::instance() && QSqlDatabase::contains(name)) QSqlDatabase::removeDatabase(name);
	}
	static std::atomic<int> next;
};
std::atomic<int> held_t::next{ 0 };

QSqlDatabase connection() {
	/* By a number of its own and closed as the thread ends: by the thread's
	 * id, which is used again, a new thread took a dead one's. */
	static thread_local held_t held;
	const QString &name = held.name;
	if (QSqlDatabase::contains(name)) {
		QSqlDatabase known = QSqlDatabase::database(name, false);
		if (known.isOpen() && known.databaseName() == store_file()) return known;
		known.close();
		known = QSqlDatabase();
		QSqlDatabase::removeDatabase(name);
	}
	if (!QSqlDatabase::isDriverAvailable(QStringLiteral("QSQLITE"))) return {};
	QSqlDatabase made = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), name);
	made.setDatabaseName(store_file());
	/* Several threads at once: each waits for another's writing. */
	made.setConnectOptions(QStringLiteral("QSQLITE_BUSY_TIMEOUT=5000"));
	if (!made.open()) {
		qCWarning(store_log, "%s could not be opened, and nothing is kept: %s", qUtf8Printable(store_file()), qUtf8Printable(made.lastError().text()));
		return {};
	}
	QSqlQuery query(made);
	for (const char *said : { "PRAGMA journal_mode=WAL", "PRAGMA synchronous=NORMAL",
	                          "CREATE TABLE IF NOT EXISTS tags (path TEXT PRIMARY KEY, stamp TEXT NOT NULL, version INTEGER NOT NULL, data TEXT NOT NULL)",
	                          "CREATE TABLE IF NOT EXISTS scans (path TEXT PRIMARY KEY, stamp TEXT NOT NULL, data TEXT NOT NULL)",
	                          "CREATE TABLE IF NOT EXISTS shown (path TEXT PRIMARY KEY, version INTEGER NOT NULL, data TEXT NOT NULL)",
	                          "CREATE TABLE IF NOT EXISTS listings (folder TEXT PRIMARY KEY, data TEXT NOT NULL)",
	                          "CREATE TABLE IF NOT EXISTS moved (path TEXT PRIMARY KEY, now TEXT NOT NULL)",
	                          "CREATE TABLE IF NOT EXISTS notes (path TEXT PRIMARY KEY, stamp TEXT NOT NULL, data TEXT NOT NULL, news TEXT NOT NULL, due INTEGER NOT NULL)",
	                          "CREATE INDEX IF NOT EXISTS notes_due ON notes (due) WHERE news <> ''",
	                          "CREATE TABLE IF NOT EXISTS rewritten (path TEXT PRIMARY KEY, now TEXT NOT NULL, was TEXT NOT NULL)" })
		if (!query.exec(QLatin1String(said))) qCWarning(store_log, "%s: %s", said, qUtf8Printable(query.lastError().text()));
	return made;
}
#endif

}

bool snurra_store_keeps_out(const QString &path) {
	/* By its name first, which costs nothing; only then where it is. */
	const QString name = QFileInfo(path).fileName();
	if (name != QLatin1String("snurra.db") && name != QLatin1String("snurra.db-wal") && name != QLatin1String("snurra.db-shm")
	    && name != QLatin1String("snurra.db-journal"))
		return false;
	/* Both as the file system has them, a link or a second name for the
	 * folder included: only stat, nothing opened. */
	const QString folder = QFileInfo(QFileInfo(path).absolutePath()).canonicalFilePath();
	if (folder.isEmpty() || folder != QFileInfo(store_folder()).canonicalFilePath()) return false;
	qCWarning(store_log, "%s is the store's own file, and is not opened as anything else: closing it would end the store's locks", qUtf8Printable(path));
	return true;
}

bool snurra_store_ready() {
#ifdef SNURRA_STORE
	return connection().isOpen();
#else
	return false;
#endif
}

bool snurra_stored_tags(const QString &path, snurra_tags &tags) {
#ifdef SNURRA_STORE
	QSqlDatabase db = connection();
	if (!db.isOpen()) return false;
	QSqlQuery query(db);
	query.prepare(QStringLiteral("SELECT stamp, version, data FROM tags WHERE path = ?"));
	query.addBindValue(path);
	if (!query.exec() || !query.next()) return false;
	if (query.value(1).toInt() != TAGS_VERSION || query.value(0).toString() != stamp_of(path)) return false;
	tags = tags_of(QJsonDocument::fromJson(query.value(2).toByteArray()).object());
	return true;
#else
	(void)path;
	(void)tags;
	return false;
#endif
}

QString snurra_store_stamp(const QString &path) {
	return stamp_of(path);
}

bool snurra_read_stored_note(const QString &path, snurra_stored_note &note) {
#ifdef SNURRA_STORE
	QSqlDatabase db = connection();
	if (!db.isOpen()) return false;
	QSqlQuery query(db);
	query.prepare(QStringLiteral("SELECT stamp, data, news, due FROM notes WHERE path = ?"));
	query.addBindValue(path);
	if (!query.exec() || !query.next()) return false;
	note = { query.value(0).toString(), query.value(1).toByteArray(), query.value(2).toByteArray(), query.value(3).toLongLong() };
	return true;
#else
	(void)path;
	(void)note;
	return false;
#endif
}

void snurra_store_note(const QString &path, const snurra_stored_note &note) {
#ifdef SNURRA_STORE
	QSqlDatabase db = connection();
	if (!db.isOpen()) return;
	/* Empty and not null, which the table refuses. */
	auto text = [](const QByteArray &bytes) { return bytes.isEmpty() ? QStringLiteral("") : QString::fromUtf8(bytes); };
	QSqlQuery query(db);
	query.prepare(QStringLiteral("INSERT OR REPLACE INTO notes (path, stamp, data, news, due) VALUES (?, ?, ?, ?, ?)"));
	query.addBindValue(path);
	query.addBindValue(note.stamp.isEmpty() ? QStringLiteral("") : note.stamp);
	query.addBindValue(text(note.data));
	query.addBindValue(text(note.news));
	query.addBindValue(note.due);
	if (!query.exec()) qCWarning(store_log, "the notes of %s were not kept: %s", qUtf8Printable(path), qUtf8Printable(query.lastError().text()));
#else
	(void)path;
	(void)note;
#endif
}

QStringList snurra_stored_notes_due(qint64 now_ms) {
	QStringList paths;
#ifdef SNURRA_STORE
	QSqlDatabase db = connection();
	if (!db.isOpen()) return paths;
	QSqlQuery query(db);
	query.setForwardOnly(true);
	query.prepare(QStringLiteral("SELECT path FROM notes WHERE news <> '' AND due <= ? ORDER BY due"));
	query.addBindValue(now_ms);
	if (!query.exec()) qCWarning(store_log, "the notes to be written could not be read: %s", qUtf8Printable(query.lastError().text()));
	while (query.next()) paths << query.value(0).toString();
#else
	(void)now_ms;
#endif
	return paths;
}

namespace {
/* What snurra_store_rewritten was told, all of it read once: asked for
 * each tune of a library several times over. */
struct rewritten_t {
	QMutex mutex;
	QString of;   /* the store it was read from */
	QHash<QString, std::pair<QString, QString>> files;   /* now, was */
};
rewritten_t &rewritten() {
	static rewritten_t one;
	return one;
}
/* Its mutex held. */
void read_rewritten(rewritten_t &all) {
	const QString file = store_folder() + QStringLiteral("/snurra.db");
	if (all.of == file) return;
	all.files.clear();
#ifdef SNURRA_STORE
	/* No store made for the asking; looked for again the next time. */
	if (!QFileInfo::exists(file)) return;
	QSqlDatabase db = connection();
	QSqlQuery query(db);
	query.setForwardOnly(true);
	if (!db.isOpen() || !query.exec(QStringLiteral("SELECT path, now, was FROM rewritten"))) return;
	while (query.next()) all.files.insert(query.value(0).toString(), { query.value(1).toString(), query.value(2).toString() });
#endif
	all.of = file;
}
void keep_rewritten(const QString &path, const std::pair<QString, QString> &stamps) {
	rewritten_t &all = rewritten();
	const QMutexLocker lock(&all.mutex);
	read_rewritten(all);
	all.files.insert(path, stamps);
#ifdef SNURRA_STORE
	QSqlDatabase db = connection();
	if (!db.isOpen()) return;
	QSqlQuery query(db);
	query.prepare(QStringLiteral("INSERT OR REPLACE INTO rewritten (path, now, was) VALUES (?, ?, ?)"));
	query.addBindValue(path);
	query.addBindValue(stamps.first);
	query.addBindValue(stamps.second);
	if (!query.exec()) qCWarning(store_log, "that %s was written here was not kept, and it is scanned again: %s", qUtf8Printable(path), qUtf8Printable(query.lastError().text()));
#endif
}
}

void snurra_store_rewritten(const QString &path, const QString &was) {
	const QFileInfo file(path);
	keep_rewritten(path, { QStringLiteral("%1 %2").arg(file.size()).arg(file.lastModified().toMSecsSinceEpoch()), was });
}

QString snurra_stamp_before(const QString &path, qint64 size, qint64 time_ms) {
	const QString now = QStringLiteral("%1 %2").arg(size).arg(time_ms);
	rewritten_t &all = rewritten();
	const QMutexLocker lock(&all.mutex);
	read_rewritten(all);
	const auto found = all.files.constFind(path);
	return found != all.files.constEnd() && found->first == now ? found->second : now;
}

void snurra_rewritten_moved(const QString &from, const QString &to) {
	std::pair<QString, QString> stamps;
	{
		rewritten_t &all = rewritten();
		const QMutexLocker lock(&all.mutex);
		read_rewritten(all);
		const auto found = all.files.constFind(from);
		if (found == all.files.constEnd()) return;
		stamps = *found;
	}
	keep_rewritten(to, stamps);
}

bool snurra_stored_listing(const QString &folder, QStringList &paths, QHash<QString, qint64> &folders) {
#ifdef SNURRA_STORE
	QSqlDatabase db = connection();
	if (!db.isOpen()) return false;
	QSqlQuery query(db);
	query.prepare(QStringLiteral("SELECT data FROM listings WHERE folder = ?"));
	query.addBindValue(folder);
	if (!query.exec() || !query.next()) return false;
	const QJsonObject kept = QJsonDocument::fromJson(query.value(0).toByteArray()).object();
	if (kept.value(QStringLiteral("version")).toInt() != 1) return false;
	paths.clear();
	for (const QJsonValue &one : kept.value(QStringLiteral("paths")).toArray()) paths << one.toString();
	folders.clear();
	const QJsonObject times = kept.value(QStringLiteral("folders")).toObject();
	for (auto one = times.begin(); one != times.end(); ++one) folders.insert(one.key(), qint64(one.value().toDouble()));
	return !folders.isEmpty();
#else
	(void)folder;
	(void)paths;
	(void)folders;
	return false;
#endif
}

void snurra_store_listing(const QString &folder, const QStringList &paths, const QHash<QString, qint64> &folders) {
#ifdef SNURRA_STORE
	QSqlDatabase db = connection();
	if (!db.isOpen()) return;
	QJsonObject kept;
	kept.insert(QStringLiteral("version"), 1);
	kept.insert(QStringLiteral("paths"), QJsonArray::fromStringList(paths));
	QJsonObject times;
	for (auto one = folders.begin(); one != folders.end(); ++one) times.insert(one.key(), double(one.value()));
	kept.insert(QStringLiteral("folders"), times);
	QSqlQuery query(db);
	query.prepare(QStringLiteral("INSERT OR REPLACE INTO listings (folder, data) VALUES (?, ?)"));
	query.addBindValue(folder);
	query.addBindValue(QJsonDocument(kept).toJson(QJsonDocument::Compact));
	if (!query.exec()) qCWarning(store_log, "the listing of %s could not be kept: %s", qUtf8Printable(folder), qUtf8Printable(query.lastError().text()));
	else qCDebug(store_log, "the listing of %s kept: %d tunes, %d folders", qUtf8Printable(folder), int(paths.size()), int(folders.size()));
#else
	(void)folder;
	(void)paths;
	(void)folders;
#endif
}

void snurra_store_tags(const QString &path, const snurra_tags &tags) {
#ifdef SNURRA_STORE
	const QString stamp = stamp_of(path);
	QSqlDatabase db = connection();
	if (!db.isOpen() || stamp.isEmpty()) return;
	QSqlQuery query(db);
	query.prepare(QStringLiteral("INSERT OR REPLACE INTO tags (path, stamp, version, data) VALUES (?, ?, ?, ?)"));
	query.addBindValue(path);
	query.addBindValue(stamp);
	query.addBindValue(TAGS_VERSION);
	query.addBindValue(QJsonDocument(json_of(tags)).toJson(QJsonDocument::Compact));
	if (!query.exec()) qCWarning(store_log, "the tags of %s were not kept: %s", qUtf8Printable(path), qUtf8Printable(query.lastError().text()));
#else
	(void)path;
	(void)tags;
#endif
}

QHash<QString, QString> snurra_stored_stamps() {
	QHash<QString, QString> stamps;
#ifdef SNURRA_STORE
	QSqlDatabase db = connection();
	if (!db.isOpen()) return stamps;
	QSqlQuery query(db);
	query.setForwardOnly(true);
	if (!query.exec(QStringLiteral("SELECT path, stamp FROM tags"))) {
		qCWarning(store_log, "the tunes seen before could not be read: %s", qUtf8Printable(query.lastError().text()));
		return stamps;
	}
	while (query.next()) stamps.insert(query.value(0).toString(), query.value(1).toString());
	/* As the files are, for one gone to be known by where it went. */
	rewritten_t &all = rewritten();
	const QMutexLocker lock(&all.mutex);
	read_rewritten(all);
	for (auto one = all.files.constBegin(); one != all.files.constEnd(); ++one)
		if (const auto kept = stamps.find(one.key()); kept != stamps.end() && kept->section(QLatin1Char(' '), 0, 1) == one->second)
			*kept = one->first + kept->mid(one->second.size());
#endif
	return stamps;
}

QHash<QString, QString> snurra_stored_moves() {
	QHash<QString, QString> moves;
#ifdef SNURRA_STORE
	/* A program that reads a playlist and keeps nothing gets no store for it. */
	if (!QFileInfo::exists(store_folder() + QStringLiteral("/snurra.db"))) return moves;
	QSqlDatabase db = connection();
	if (!db.isOpen()) return moves;
	QSqlQuery query(db);
	query.setForwardOnly(true);
	if (!query.exec(QStringLiteral("SELECT path, now FROM moved"))) {
		qCWarning(store_log, "the tunes that have moved could not be read: %s", qUtf8Printable(query.lastError().text()));
		return moves;
	}
	while (query.next()) moves.insert(query.value(0).toString(), query.value(1).toString());
#endif
	return moves;
}

void snurra_store_moves(const std::vector<std::pair<QString, QString>> &moves) {
#ifdef SNURRA_STORE
	QSqlDatabase db = connection();
	if (moves.empty() || !db.isOpen()) return;
	const bool together = db.transaction();
	/* Its tags go with it, as by them it is seen that one has gone; what
	 * was found and shown of it is copied, for one that comes back. */
	struct step_t {
		const char *said;
		bool was, now;
	};
	for (const auto &[was, now] : moves) {
		for (const step_t &step : { step_t{ "UPDATE OR REPLACE tags SET path = :now WHERE path = :was", true, true },
		                            step_t{ "INSERT OR REPLACE INTO scans (path, stamp, data) SELECT :now, stamp, data FROM scans WHERE path = :was", true, true },
		                            step_t{ "INSERT OR REPLACE INTO shown (path, version, data) SELECT :now, version, data FROM shown WHERE path = :was", true, true },
		                            step_t{ "INSERT OR REPLACE INTO notes (path, stamp, data, news, due) SELECT :now, stamp, data, news, due FROM notes WHERE path = :was", true, true },
		                            step_t{ "UPDATE notes SET news = '' WHERE path = :was", true, false },
		                            step_t{ "DELETE FROM moved WHERE path = :now", false, true },
		                            step_t{ "INSERT OR REPLACE INTO moved (path, now) VALUES (:was, :now)", true, true } }) {
			QSqlQuery query(db);
			query.prepare(QLatin1String(step.said));
			if (step.was) query.bindValue(QStringLiteral(":was"), was);
			if (step.now) query.bindValue(QStringLiteral(":now"), now);
			if (!query.exec()) qCWarning(store_log, "that %s is now %s was not kept: %s", qUtf8Printable(was), qUtf8Printable(now), qUtf8Printable(query.lastError().text()));
		}
	}
	if (together && !db.commit()) qCWarning(store_log, "where %zu tunes have moved was not kept: %s", moves.size(), qUtf8Printable(db.lastError().text()));
#else
	(void)moves;
#endif
}

QHash<QString, snurra_tags> snurra_stored_rows(const QString &folder) {
	QHash<QString, snurra_tags> rows;
#ifdef SNURRA_STORE
	QSqlDatabase db = connection();
	if (!db.isOpen()) return rows;
	QSqlQuery query(db);
	query.setForwardOnly(true);
	/* All that begins with the folder's name and a slash: '0' is the next
	 * character after it. */
	const QString under = folder.endsWith(QLatin1Char('/')) ? folder.chopped(1) : folder;
	query.prepare(QStringLiteral("SELECT path, data FROM shown WHERE path >= ? AND path < ? AND version = ?"));
	query.addBindValue(under + QLatin1Char('/'));
	query.addBindValue(under + QLatin1Char('0'));
	query.addBindValue(ROWS_VERSION);
	if (!query.exec()) {
		qCWarning(store_log, "the rows shown last of %s could not be read: %s", qUtf8Printable(folder), qUtf8Printable(query.lastError().text()));
		return rows;
	}
	while (query.next()) rows.insert(query.value(0).toString(), tags_of_row(QJsonDocument::fromJson(query.value(1).toByteArray()).object()));
#else
	(void)folder;
#endif
	return rows;
}

void snurra_store_rows(const std::vector<std::pair<QString, snurra_tags>> &rows) {
#ifdef SNURRA_STORE
	QSqlDatabase db = connection();
	if (rows.empty() || !db.isOpen()) return;
	const bool together = db.transaction();
	QSqlQuery query(db);
	query.prepare(QStringLiteral("INSERT OR REPLACE INTO shown (path, version, data) VALUES (?, ?, ?)"));
	for (const auto &[path, tags] : rows) {
		query.addBindValue(path);
		query.addBindValue(ROWS_VERSION);
		query.addBindValue(QJsonDocument(row_of(tags)).toJson(QJsonDocument::Compact));
		if (query.exec()) continue;
		qCWarning(store_log, "how %s is shown was not kept: %s", qUtf8Printable(path), qUtf8Printable(query.lastError().text()));
		break;
	}
	if (together && !db.commit()) qCWarning(store_log, "how %zu tunes are shown was not kept: %s", rows.size(), qUtf8Printable(db.lastError().text()));
#else
	(void)rows;
#endif
}

bool snurra_same_row(const snurra_tags &a, const snurra_tags &b) {
	return row_of(a) == row_of(b);
}

bool snurra_stored_scans(const QString &path, QString &stamp, QByteArray &json) {
#ifdef SNURRA_STORE
	QSqlDatabase db = connection();
	if (!db.isOpen()) return false;
	QSqlQuery query(db);
	query.prepare(QStringLiteral("SELECT stamp, data FROM scans WHERE path = ?"));
	query.addBindValue(path);
	if (!query.exec() || !query.next()) return false;
	stamp = query.value(0).toString();
	json = query.value(1).toByteArray();
	return true;
#else
	(void)path;
	(void)stamp;
	(void)json;
	return false;
#endif
}

void snurra_store_scans(const QString &path, const QString &stamp, const QByteArray &json) {
#ifdef SNURRA_STORE
	QSqlDatabase db = connection();
	if (!db.isOpen()) return;
	QSqlQuery query(db);
	query.prepare(QStringLiteral("INSERT OR REPLACE INTO scans (path, stamp, data) VALUES (?, ?, ?)"));
	query.addBindValue(path);
	query.addBindValue(stamp);
	query.addBindValue(json);
	if (!query.exec()) qCWarning(store_log, "what was found of %s was not kept: %s", qUtf8Printable(path), qUtf8Printable(query.lastError().text()));
#else
	(void)path;
	(void)stamp;
	(void)json;
#endif
}

