#include "snurra/beside.h"
#include "snurra/app_state.h"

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
#include <condition_variable>
#include <mutex>
#include <thread>

Q_LOGGING_CATEGORY(beside_log, "snurra.beside", QtInfoMsg)

namespace {

constexpr int FORMAT = 1;
/* After a source's name, its field: "discogs-genre". */
constexpr const char *SOURCE_GENRE = "-genre";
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
		if (!m_thread.joinable()) m_thread = std::thread([this] { snurra_name_thread("snurra beside"); run(); });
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
			hold.lock();
		}
	}
	void write(const QString &file, const QJsonObject &news) {
		if (m_refused.contains(QFileInfo(file).absolutePath())) return;
		QJsonObject tunes = read_file(file);
		bool changed = false;
		for (auto it = news.constBegin(); it != news.constEnd(); ++it) {
			const QJsonObject one = it.value().toObject();
			QJsonObject entry = tunes.value(it.key()).toObject();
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

}

bool snurra_beside_on() { return QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("scan/beside"), true).toBool(); }

void snurra_put_beside(const QString &path, const QString &stamp, const QJsonObject &scans) {
	if (!QFileInfo(path).isFile() || full_of(scans).isEmpty() || !snurra_beside_on()) return;
	writer::shared().put(path, QJsonObject{ { "stamp", stamp }, { "scans", scans } });
}

QJsonObject snurra_read_beside(const QString &path, const QString &stamp) {
	const QJsonObject one = read_file(file_of(path)).value(QFileInfo(path).fileName()).toObject();
	if (one.value(QLatin1String("stamp")).toString() != stamp) return {};
	return one.value(QLatin1String("scans")).toObject();
}

void snurra_write_beside_now() { writer::shared().flush(); }

void snurra_put_cues_beside(const QString &path, const QJsonArray &cues) {
	if (!QFileInfo(path).isFile() || !snurra_beside_on()) return;
	writer::shared().put(path, QJsonObject{ { "cues", cues } });
}

void snurra_put_genre_beside(const QString &path, const QString &genre) {
	if (!QFileInfo(path).isFile() || !snurra_beside_on()) return;
	writer::shared().put(path, QJsonObject{ { "genre", genre.trimmed() } });
}

QString snurra_read_genre_beside(const QString &path) {
	return read_file(file_of(path)).value(QFileInfo(path).fileName()).toObject().value(QLatin1String("genre")).toString();
}

void snurra_put_source_genre_beside(const QString &path, const QString &source, const QJsonObject &said) {
	if (!QFileInfo(path).isFile() || !snurra_beside_on()) return;
	writer::shared().put(path, QJsonObject{ { source + QLatin1String(SOURCE_GENRE), said } });
}

QJsonObject snurra_read_source_genre_beside(const QString &path, const QString &source) {
	return read_file(file_of(path)).value(QFileInfo(path).fileName()).toObject().value(source + QLatin1String(SOURCE_GENRE)).toObject();
}

void snurra_put_rating_beside(const QString &path, int stars) {
	if (!QFileInfo(path).isFile() || !snurra_beside_on()) return;
	writer::shared().put(path, QJsonObject{ { "rating", std::clamp(stars, 0, 5) } });
}

int snurra_read_rating_beside(const QString &path) {
	return std::clamp(read_file(file_of(path)).value(QFileInfo(path).fileName()).toObject().value(QLatin1String("rating")).toInt(), 0, 5);
}

void snurra_put_colour_beside(const QString &path, const QString &colour) {
	if (!QFileInfo(path).isFile() || !snurra_beside_on()) return;
	writer::shared().put(path, QJsonObject{ { "colour", snurra_colour_place(colour) > 0 ? colour : QString() } });
}

QString snurra_read_colour_beside(const QString &path) {
	const QString word = read_file(file_of(path)).value(QFileInfo(path).fileName()).toObject().value(QLatin1String("colour")).toString();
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
	return read_file(file_of(path)).value(QFileInfo(path).fileName()).toObject().value(QLatin1String("cues")).toArray();
}
