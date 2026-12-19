#include "snurra/store.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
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
constexpr int TAGS_VERSION = 1;

/* The file as it is now: its size and time, and a cue sheet's beside it,
 * which gives a mix its chapters. */
QString stamp_of(const QString &path) {
	const QFileInfo file(path);
	if (!file.isFile()) return {};
	QString said = QStringLiteral("%1 %2").arg(file.size()).arg(file.lastModified().toMSecsSinceEpoch());
	const QFileInfo sheet(file.absolutePath() + QLatin1Char('/') + file.completeBaseName() + QStringLiteral(".cue"));
	if (sheet.exists()) said += QStringLiteral(" %1").arg(sheet.lastModified().toMSecsSinceEpoch());
	return said;
}

QJsonObject json_of(const snurra_tags &tags) {
	QJsonArray chapters;
	for (const snurra_chapter &one : tags.chapters) chapters << QJsonArray{ double(one.start_us), one.title };
	return QJsonObject{ { "title", tags.title }, { "artist", tags.artist }, { "released", tags.released }, { "album", tags.album }, { "genre", tags.genre },
		                { "length_us", double(tags.length_us) }, { "chapters", chapters }, { "lyrics", tags.lyrics }, { "video", tags.video } };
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
	return tags;
}

#ifdef SNURRA_STORE
QString store_file() {
	QString dir = qEnvironmentVariable("SNURRA_CACHE");
	if (dir.isEmpty()) dir = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/snurra");
	QDir().mkpath(dir);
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
	                          "CREATE TABLE IF NOT EXISTS listings (folder TEXT PRIMARY KEY, data TEXT NOT NULL)" })
		if (!query.exec(QLatin1String(said))) qCWarning(store_log, "%s: %s", said, qUtf8Printable(query.lastError().text()));
	return made;
}
#endif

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

bool snurra_stored_tags_as_kept(const QString &path, snurra_tags &tags, QString &stamp) {
#ifdef SNURRA_STORE
	QSqlDatabase db = connection();
	if (!db.isOpen()) return false;
	QSqlQuery query(db);
	query.prepare(QStringLiteral("SELECT stamp, version, data FROM tags WHERE path = ?"));
	query.addBindValue(path);
	if (!query.exec() || !query.next() || query.value(1).toInt() != TAGS_VERSION) return false;
	stamp = query.value(0).toString();
	tags = tags_of(QJsonDocument::fromJson(query.value(2).toByteArray()).object());
	return true;
#else
	(void)path;
	(void)tags;
	(void)stamp;
	return false;
#endif
}

QString snurra_store_stamp(const QString &path) {
	return stamp_of(path);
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

