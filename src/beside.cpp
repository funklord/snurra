#include "snurra/beside.h"
#include "snurra/app_state.h"
#include "snurra/beats.h"
#include "snurra/notes.h"
#include "snurra/store.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonDocument>
#include <QLoggingCategory>
#include <QSaveFile>
#include <QSet>
#include <QSettings>

#include <algorithm>
#include <chrono>
#include <iterator>
#include <limits>
#include <condition_variable>
#include <mutex>
#include <thread>

Q_LOGGING_CATEGORY(beside_log, "snurra.beside", QtInfoMsg)

namespace {

constexpr int FORMAT = 1;
/* After a source's name, its field: "discogs-genre". */
constexpr const char *SOURCE_GENRE = "-genre";
constexpr const char *BEAT_MAP = "beat-map", *BAR = "bar", *LYRICS = "lyrics";
constexpr auto EVERY = std::chrono::seconds(20);
/* A file a folder's tunes in it; past this it is no list of a folder. */
constexpr qint64 LARGEST = 64 << 20;

QString file_of(const QString &path) { return QFileInfo(path).absolutePath() + QLatin1Char('/') + QLatin1String(SNURRA_BESIDE_NAME); }

QJsonObject read_file_now(const QString &file) {
	QFile in(file);
	if (!in.open(QIODevice::ReadOnly) || in.size() > LARGEST) return {};
	const QJsonObject all = QJsonDocument::fromJson(in.readAll()).object();
	return all.value(QLatin1String("snurra_beside")).toInt() == FORMAT ? all.value(QLatin1String("tunes")).toObject() : QJsonObject();
}

/* A folder's file as last read, kept: a list of ten thousand reads its
 * genres a tune at a time. Dropped as it is written here. */
std::mutex read_lock;
QHash<QString, QJsonObject> &read_kept() {
	static QHash<QString, QJsonObject> kept;
	return kept;
}
QJsonObject read_file(const QString &file) {
	{
		std::lock_guard<std::mutex> hold(read_lock);
		if (auto found = read_kept().constFind(file); found != read_kept().constEnd()) return found.value();
	}
	const QJsonObject read = read_file_now(file);
	std::lock_guard<std::mutex> hold(read_lock);
	if (read_kept().size() > 4000) read_kept().clear();
	/* Not over one kept meanwhile: that is a write's, newer than this. */
	if (auto found = read_kept().constFind(file); found != read_kept().constEnd()) return found.value();
	read_kept().insert(file, read);
	return read;
}
void forget_read(const QString &file) {
	std::lock_guard<std::mutex> hold(read_lock);
	read_kept().remove(file);
}
/* As it now is on disk, once it is: a reader between dropping the old and
 * the new one's commit read the old from disk and kept it again. */
void keep_read(const QString &file, const QJsonObject &tunes) {
	std::lock_guard<std::mutex> hold(read_lock);
	read_kept().insert(file, tunes);
}

/* Only what holds: a glance's guesses are not written. */
QJsonObject full_of(const QJsonObject &scans) {
	QJsonObject kept;
	for (auto it = scans.constBegin(); it != scans.constEnd(); ++it)
		if (it.value().toObject().value(QLatin1String("tier")).toString() == QLatin1String("full")) kept.insert(it.key(), it.value());
	return kept;
}

/* What comes of a tune laid over what there is of it. */
void lay_over(QJsonObject &entry, const QJsonObject &one) {
	if (one.contains(QLatin1String("scans"))) {
		const QJsonObject full = full_of(one.value(QLatin1String("scans")).toObject());
		if (!full.isEmpty()) {
			entry.insert(QStringLiteral("stamp"), one.value(QLatin1String("stamp")));
			entry.insert(QStringLiteral("scans"), full);
		}
	}
	if (one.contains(QLatin1String("cues"))) entry.insert(QStringLiteral("cues"), one.value(QLatin1String("cues")));
	/* A person's own: none of it given, and it goes. */
	for (const char *field : { "genre", "colour" })
		if (one.contains(QLatin1String(field))) {
			if (one.value(QLatin1String(field)).toString().isEmpty()) entry.remove(QLatin1String(field));
			else entry.insert(QLatin1String(field), one.value(QLatin1String(field)));
		}
	for (auto field = one.constBegin(); field != one.constEnd(); ++field)
		if (field.key().endsWith(QLatin1String(SOURCE_GENRE))) {
			if (field.value().toObject().isEmpty()) entry.remove(field.key());
			else entry.insert(field.key(), field.value());
		}
	if (one.contains(QLatin1String("rating"))) {
		if (one.value(QLatin1String("rating")).toInt() <= 0) entry.remove(QStringLiteral("rating"));
		else entry.insert(QStringLiteral("rating"), one.value(QLatin1String("rating")));
	}
	for (const char *field : { BEAT_MAP, BAR, LYRICS })
		if (one.contains(QLatin1String(field))) {
			if (one.value(QLatin1String(field)).isNull()) entry.remove(QLatin1String(field));
			else entry.insert(QLatin1String(field), one.value(QLatin1String(field)));
		}
}

qint64 now_ms() { return QDateTime::currentMSecsSinceEpoch(); }

QJsonObject object_in(const QByteArray &json) { return json.isEmpty() ? QJsonObject() : QJsonDocument::fromJson(json).object(); }
QByteArray bytes_of(const QJsonObject &object) { return object.isEmpty() ? QByteArray() : QJsonDocument(object).toJson(QJsonDocument::Compact); }

/* The file the notes are in, and the one beside it: either changed, they
 * are read again. */
QString note_stamp(const QString &path) {
	QString said;
	for (const QString &file : { path, snurra_notes_file(path) })
		if (const QFileInfo info(file); info.isFile()) said += QStringLiteral("%1 %2 ").arg(info.size()).arg(info.lastModified().toMSecsSinceEpoch());
	return said;
}

QJsonObject folders_entry(const QString &path) { return read_file(file_of(path)).value(QFileInfo(path).fileName()).toObject(); }

/* What `path`'s own file says now; what its folder's did where it has never
 * had notes. */
QJsonObject entry_in_file(const QString &path, bool *later = nullptr) {
	const snurra_form notes = snurra_read_notes(path);
	if (later) *later = snurra_notes_later(notes);
	return notes.items.empty() ? folders_entry(path) : snurra_entry_of(notes);
}

/* Held over every read and change of a row of the store's notes, not over
 * the writing of a file. */
std::mutex notes_lock;

/* The row of `path`, read from its file where that is not as it was; of a
 * file that is gone, as it was last. The lock held. */
snurra_stored_note note_row(const QString &path) {
	snurra_stored_note row;
	const bool had = snurra_read_stored_note(path, row);
	const QString stamp = note_stamp(path);
	if (stamp.isEmpty() || (had && row.stamp == stamp)) return row;
	row.stamp = stamp;
	row.data = bytes_of(entry_in_file(path));
	snurra_store_note(path, row);
	return row;
}

QJsonObject entry_of(const QString &path);

class writer {
public:
	static writer &shared() {
		static writer one;
		return one;
	}
	~writer() {
		{
			std::lock_guard<std::mutex> hold(m_lock);
			m_stop = true;
		}
		m_wake.notify_all();
		if (m_thread.joinable()) m_thread.join();
		flush();
	}
	/* What comes of a tune, laid over what waits of it already. */
	void put(const QString &path, const QJsonObject &fields) {
		std::lock_guard<std::mutex> hold(m_lock);
		QJsonObject &folder = m_waiting[file_of(path)];
		QJsonObject one = folder.value(QFileInfo(path).fileName()).toObject();
		for (auto it = fields.constBegin(); it != fields.constEnd(); ++it) one.insert(it.key(), it.value());
		folder.insert(QFileInfo(path).fileName(), one);
		start();
	}
	/* The thread, its lock held; a store's notes may be waiting since the last time. */
	void start() {
		if (!m_thread.joinable()) m_thread = std::thread([this] { snurra_name_thread("snurra beside"); run(); });
	}
	void wake() {
		std::lock_guard<std::mutex> hold(m_lock);
		start();
	}
	/* Each tune's notes that are due by `by`, into its own file. */
	void write_notes(qint64 by) {
		std::lock_guard<std::mutex> writing(m_write_lock);
		if (!snurra_notes_in_files()) return;
		for (const QString &path : snurra_stored_notes_due(by)) {
			{
				std::lock_guard<std::mutex> hold(m_lock);
				if (m_stop) return;
			}
			write_note(path);
		}
	}
	void flush() {
		/* One at a time: the writer's thread and a write asked for now
		 * each laid theirs over the same file as it was, and one was lost. */
		std::lock_guard<std::mutex> writing(m_write_lock);
		QHash<QString, QJsonObject> waiting;
		{
			std::lock_guard<std::mutex> hold(m_lock);
			waiting.swap(m_waiting);
		}
		for (auto it = waiting.constBegin(); it != waiting.constEnd(); ++it) write(it.key(), it.value());
	}

private:
	void run() {
		std::unique_lock<std::mutex> hold(m_lock);
		while (!m_stop) {
			m_wake.wait_for(hold, EVERY, [this] { return m_stop; });
			if (m_stop) return;
			hold.unlock();
			flush();
			write_notes(now_ms());
			hold.lock();
		}
	}
	void write_note(const QString &path) {
		snurra_stored_note row;
		{
			std::lock_guard<std::mutex> hold(notes_lock);
			if (!snurra_read_stored_note(path, row) || row.news.isEmpty()) return;
		}
		auto later_then = [&](qint64 ms) {
			std::lock_guard<std::mutex> hold(notes_lock);
			snurra_stored_note now;
			if (!snurra_read_stored_note(path, now)) return;
			now.due = now_ms() + ms;
			snurra_store_note(path, now);
		};
		constexpr qint64 DAY = 24 * 3600 * 1000;
		const QFileInfo info(path);
		if (!info.isFile()) {   /* on a disk not there now, or gone */
			later_then(DAY);
			return;
		}
		/* A link's own place is not written over. */
		const QString file = info.canonicalFilePath();
		bool later = false;
		QJsonObject entry = entry_in_file(path, &later);
		if (later) {
			qCWarning(beside_log, "%s has notes of a later snurra, and they are left as they are", qUtf8Printable(path));
			later_then(DAY);
			return;
		}
		const QString before = snurra_kept_stamp(path);
		/* What a folder's file says was scanned is by the file's size and
		 * time; here, by its sound. */
		if (const QString stamp = entry.take(QLatin1String("stamp")).toString(); !stamp.isEmpty()) {
			if (stamp == before) entry.insert(QStringLiteral("sound"), snurra_sound_key(path));
			else entry.remove(QLatin1String("scans"));
		}
		const QJsonObject news = object_in(row.news);
		if (news.contains(QLatin1String("scans")) || news.contains(QLatin1String(BEAT_MAP)) || news.contains(QLatin1String(LYRICS))) {
			const QString sound = snurra_sound_key(path);
			if (entry.value(QLatin1String("sound")).toString() != sound) {
				entry.remove(QLatin1String("scans"));
				entry.remove(QLatin1String(BEAT_MAP));
				entry.remove(QLatin1String(LYRICS));
			}
			entry.insert(QStringLiteral("sound"), sound);
		}
		lay_over(entry, news);
		entry.remove(QLatin1String("stamp"));
		const bool in_tags = snurra_notes_go(path) == SNURRA_NOTES_IN_TAGS;
		/* Put in a copy, its birth is today's: when it came, as it says. */
		if (in_tags && !entry.contains(QLatin1String("added")))
			entry.insert(QStringLiteral("added"), (info.birthTime().isValid() ? info.birthTime() : info.lastModified()).toUTC().toString(Qt::ISODateWithMs));
		QString why;
		/* None left is said too where the folder's file would speak again. */
		snurra_form notes = snurra_notes_of(entry);
		if (notes.items.empty() && !folders_entry(path).isEmpty())
			notes = snurra_form::list({ snurra_form::symbol(QStringLiteral("snurra")), snurra_form::number(SNURRA_NOTES_FORMAT) });
		if (!snurra_write_notes(file, notes, why)) {
			qCWarning(beside_log, "what is known of %s could not be written in it, and is tried again tomorrow: %s", qUtf8Printable(path), qUtf8Printable(why));
			later_then(DAY);
			return;
		}
		if (in_tags && QFileInfo(file).lastModified() != info.lastModified()) {
			/* Its own time, by which tunes are sorted, and a second more, by
			 * which a copy of the library elsewhere is seen to be older. */
			QFile out(file);
			if (out.open(QIODevice::ReadWrite)) out.setFileTime(info.lastModified().addSecs(1), QFileDevice::FileModificationTime);
			out.close();
			snurra_store_rewritten(path, before);
		}
		qCDebug(beside_log, "%s: what is known of it written %s", qUtf8Printable(path), in_tags ? "in its tags" : "beside it");
		std::lock_guard<std::mutex> hold(notes_lock);
		snurra_stored_note now;
		if (!snurra_read_stored_note(path, now)) return;
		now.stamp = note_stamp(path);
		now.data = bytes_of(entry);
		if (now.news == row.news) now.news.clear();   /* else what came meanwhile is laid over it again */
		snurra_store_note(path, now);
	}
	void write(const QString &file, const QJsonObject &news) {
		if (m_refused.contains(QFileInfo(file).absolutePath())) return;
		QJsonObject tunes = read_file(file);
		bool changed = false;
		for (auto it = news.constBegin(); it != news.constEnd(); ++it) {
			const QJsonObject one = it.value().toObject();
			QJsonObject entry = tunes.value(it.key()).toObject();
			lay_over(entry, one);
			/* Nothing left of it -- a genre taken away, the last thing kept --
			 * and it goes from the file. */
			if (entry.isEmpty() && tunes.contains(it.key())) {
				tunes.remove(it.key());
				changed = true;
				continue;
			}
			if (entry.isEmpty() || tunes.value(it.key()).toObject() == entry) continue;
			tunes.insert(it.key(), entry);
			changed = true;
		}
		if (!changed) return;
		QSaveFile out(file);
		const QByteArray bytes = QJsonDocument(QJsonObject{ { "snurra_beside", FORMAT }, { "tunes", tunes } }).toJson(QJsonDocument::Compact);
		if (out.open(QIODevice::WriteOnly) && out.write(bytes) == bytes.size() && out.commit()) {
			keep_read(file, tunes);
			qCDebug(beside_log, "%d tunes' scans written beside them in %s", int(tunes.size()), qUtf8Printable(file));
			return;
		}
		forget_read(file);
		qCWarning(beside_log, "what was found of the tunes in %s could not be written beside them, and is not tried again: %s",
		          qUtf8Printable(QFileInfo(file).absolutePath()), qUtf8Printable(out.errorString()));
		m_refused.insert(QFileInfo(file).absolutePath());
	}

	std::mutex m_lock;
	std::mutex m_write_lock;   /* held by a flush, the files and m_refused with it */
	std::condition_variable m_wake;
	QHash<QString, QJsonObject> m_waiting;   /* by the folder's file, each tune by its name */
	QSet<QString> m_refused;                 /* folders that could not be written to, the writer's own */
	bool m_stop = false;
	std::thread m_thread;
};

QJsonObject entry_of(const QString &path) {
	if (!snurra_notes_in_files()) return folders_entry(path);
	static std::once_flag waiting;
	std::call_once(waiting, [] { writer::shared().wake(); });
	std::lock_guard<std::mutex> hold(notes_lock);
	const snurra_stored_note row = note_row(path);
	QJsonObject entry = object_in(row.data);
	if (const QJsonObject news = object_in(row.news); !news.isEmpty()) lay_over(entry, news);
	return entry;
}

/* `fields` of `path`, to be written soon, and read so from now on. What a
 * person set at the next turn; what was worked out once it is quiet, as a
 * tune's scans come one by one and each writing writes all its file. */
void put(const QString &path, const QJsonObject &fields) {
	if (!snurra_notes_in_files()) {
		writer::shared().put(path, fields);
		return;
	}
	constexpr qint64 SOON = 15 * 1000, QUIET = 10 * 60 * 1000;
	{
		std::lock_guard<std::mutex> hold(notes_lock);
		snurra_stored_note row = note_row(path);
		const QJsonObject said = object_in(row.data);
		QJsonObject with = said, news = object_in(row.news);
		if (!news.isEmpty()) lay_over(with, news);
		QJsonObject after = with;
		lay_over(after, fields);
		if (after == with) return;
		for (auto it = fields.constBegin(); it != fields.constEnd(); ++it) news.insert(it.key(), it.value());
		bool person = false;
		for (const char *field : { "genre", "rating", "colour", "cues", BAR }) person = person || news.contains(QLatin1String(field));
		row.news = bytes_of(news);
		row.due = now_ms() + (person ? SOON : QUIET);
		snurra_store_note(path, row);
	}
	writer::shared().wake();
}

/* Whether what was scanned of `path`, as `entry` has it, is of it as it is. */
bool of_its_sound(const QString &path, const QJsonObject &entry, const QString &stamp) {
	if (entry.contains(QLatin1String("stamp"))) return entry.value(QLatin1String("stamp")).toString() == stamp;
	const QString sound = entry.value(QLatin1String("sound")).toString();
	return !sound.isEmpty() && sound == snurra_sound_key(path);
}

}

bool snurra_notes_in_files() {
	return snurra_notes_can_tag() && QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("scan/notes_in_files"), false).toBool() && snurra_store_ready();
}

void snurra_write_notes_now() {
	writer::shared().write_notes(std::numeric_limits<qint64>::max());
}

void snurra_put_beat_map_beside(const QString &path, const QJsonObject &map) {
	if (!QFileInfo(path).isFile() || !snurra_beside_on() || !snurra_notes_in_files()) return;
	put(path, QJsonObject{ { BEAT_MAP, map } });
}

QJsonObject snurra_read_beat_map_beside(const QString &path) {
	if (!snurra_notes_in_files()) return {};
	const QJsonObject entry = entry_of(path);
	const QJsonObject map = entry.value(QLatin1String(BEAT_MAP)).toObject();
	return map.isEmpty() || !of_its_sound(path, entry, snurra_kept_stamp(path)) ? QJsonObject() : map;
}

void snurra_put_bar_beside(const QString &path, double seconds) {
	if (!QFileInfo(path).isFile() || !snurra_beside_on() || !snurra_notes_in_files()) return;
	put(path, QJsonObject{ { BAR, seconds < 0 ? QJsonValue() : QJsonValue(seconds) } });
}

double snurra_read_bar_beside(const QString &path) {
	return snurra_notes_in_files() ? entry_of(path).value(QLatin1String(BAR)).toDouble(-1) : -1;
}

void snurra_put_lyrics_beside(const QString &path, const QByteArray &form) {
	if (!QFileInfo(path).isFile() || !snurra_beside_on() || !snurra_notes_in_files()) return;
	put(path, QJsonObject{ { LYRICS, form.isEmpty() ? QJsonValue() : QJsonValue(QString::fromUtf8(form)) } });
}

QByteArray snurra_read_lyrics_beside(const QString &path) {
	if (!snurra_notes_in_files()) return {};
	const QJsonObject entry = entry_of(path);
	const QString form = entry.value(QLatin1String(LYRICS)).toString();
	return form.isEmpty() || !of_its_sound(path, entry, snurra_kept_stamp(path)) ? QByteArray() : form.toUtf8();
}

qint64 snurra_read_added_beside(const QString &path) {
	if (!snurra_notes_in_files()) return 0;
	const QDateTime added = QDateTime::fromString(entry_of(path).value(QLatin1String("added")).toString(), Qt::ISODateWithMs);
	return added.isValid() ? added.toMSecsSinceEpoch() : 0;
}

bool snurra_beside_on() { return QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("scan/beside"), true).toBool(); }

void snurra_put_beside(const QString &path, const QString &stamp, const QJsonObject &scans) {
	if (!QFileInfo(path).isFile() || full_of(scans).isEmpty() || !snurra_beside_on()) return;
	put(path, QJsonObject{ { "stamp", stamp }, { "scans", scans } });
}

QJsonObject snurra_read_beside(const QString &path, const QString &stamp) {
	const QJsonObject one = entry_of(path);
	if (!one.contains(QLatin1String("scans")) || !of_its_sound(path, one, stamp)) return {};
	return one.value(QLatin1String("scans")).toObject();
}

void snurra_write_beside_now() { writer::shared().flush(); }

void snurra_put_cues_beside(const QString &path, const QJsonArray &cues) {
	if (!QFileInfo(path).isFile() || !snurra_beside_on()) return;
	put(path, QJsonObject{ { "cues", cues } });
}

void snurra_put_genre_beside(const QString &path, const QString &genre) {
	if (!QFileInfo(path).isFile() || !snurra_beside_on()) return;
	put(path, QJsonObject{ { "genre", genre.trimmed() } });
}

QString snurra_read_genre_beside(const QString &path) {
	return entry_of(path).value(QLatin1String("genre")).toString();
}

void snurra_put_source_genre_beside(const QString &path, const QString &source, const QJsonObject &said) {
	if (!QFileInfo(path).isFile() || !snurra_beside_on()) return;
	put(path, QJsonObject{ { source + QLatin1String(SOURCE_GENRE), said } });
}

QJsonObject snurra_read_source_genre_beside(const QString &path, const QString &source) {
	return entry_of(path).value(source + QLatin1String(SOURCE_GENRE)).toObject();
}

void snurra_put_rating_beside(const QString &path, int stars) {
	if (!QFileInfo(path).isFile() || !snurra_beside_on()) return;
	put(path, QJsonObject{ { "rating", std::clamp(stars, 0, 5) } });
}

int snurra_read_rating_beside(const QString &path) {
	return std::clamp(entry_of(path).value(QLatin1String("rating")).toInt(), 0, 5);
}

void snurra_put_colour_beside(const QString &path, const QString &colour) {
	if (!QFileInfo(path).isFile() || !snurra_beside_on()) return;
	put(path, QJsonObject{ { "colour", snurra_colour_place(colour) > 0 ? colour : QString() } });
}

QString snurra_read_colour_beside(const QString &path) {
	const QString word = entry_of(path).value(QLatin1String("colour")).toString();
	return snurra_colour_place(word) > 0 ? word : QString();
}

const snurra_colour *snurra_colours(int &count) {
	static const snurra_colour all[] = { { "pink", 0xe8559b }, { "red", 0xe53935 }, { "orange", 0xfb8c00 }, { "yellow", 0xfdd835 },
		                             { "green", 0x43a047 }, { "aqua", 0x00acc1 }, { "blue", 0x1e88e5 }, { "purple", 0x8e24aa } };
	count = int(std::size(all));
	return all;
}

int snurra_colour_place(const QString &word) {
	int count = 0;
	const snurra_colour *all = snurra_colours(count);
	for (int i = 0; i < count; ++i)
		if (word == QLatin1String(all[i].word)) return i + 1;
	return 0;
}

QJsonArray snurra_read_cues_beside(const QString &path) {
	return entry_of(path).value(QLatin1String("cues")).toArray();
}
