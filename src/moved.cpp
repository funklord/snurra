#include "snurra/moved.h"

#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QLoggingCategory>
#include <QMutex>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>

#include <utility>
#include <vector>

#include "snurra/beats.h"
#include "snurra/beside.h"
#include "snurra/lyrics.h"
#include "snurra/marks.h"
#include "snurra/store.h"

Q_LOGGING_CATEGORY(moved_log, "snurra.moved", QtInfoMsg)

namespace {
/* Another snurra's finds are seen after this long. */
constexpr int LOOK_AGAIN_MS = 5000;
/* Sound tracks of one file what is kept of each is looked for: a film's. */
constexpr int MOST_TRACKS = 16;

struct moves_t {
	QMutex mutex;
	QElapsedTimer looked;
	QHash<QString, QString> to, from;

	void look() {
		if (looked.isValid() && looked.elapsed() < LOOK_AGAIN_MS) return;
		to = snurra_stored_moves();
		from.clear();
		for (auto one = to.cbegin(); one != to.cend(); ++one) from.insert(one.value(), one.key());
		looked.start();
	}
};

moves_t &moves() {
	static moves_t one;
	return one;
}

struct move_t {
	QString from, to;
	bool back;   /* to where it had been before: what is there is older */
};

/* One value or group of a settings file from the old key to the new. */
bool carry(QSettings &kept, const QString &from, const QString &to, bool over) {
	bool any = false;
	if (kept.contains(from) && (over || !kept.contains(to))) {
		kept.setValue(to, kept.value(from));
		any = true;
	}
	kept.beginGroup(from);
	const QStringList words = kept.childKeys();
	kept.endGroup();
	for (const QString &word : words) {
		const QString name = to + QLatin1Char('/') + word;
		if (!over && kept.contains(name)) continue;
		kept.setValue(name, kept.value(from + QLatin1Char('/') + word));
		any = true;
	}
	return any;
}

/* A file copied with its time, by which others judge it. */
void carry_file(const QString &from, const QString &to, bool over) {
	const QFileInfo was(from);
	if (!was.isFile()) return;
	if (QFileInfo::exists(to)) {
		if (!over) return;
		QFile::remove(to);
	}
	if (!QDir().mkpath(QFileInfo(to).path()) || !QFile::copy(from, to)) {
		qCWarning(moved_log, "%s could not be copied to %s: made again when it is wanted", qUtf8Printable(from), qUtf8Printable(to));
		return;
	}
	QFile copy(to);
	if (copy.open(QIODevice::ReadWrite)) copy.setFileTime(was.lastModified(), QFileDevice::FileModificationTime);
}

/* What is kept beside the tune in its folder (beside.h), which stayed
 * there when the tune alone was moved. */
void carry_beside(const move_t &one) {
	if (const QJsonArray cues = snurra_read_cues_beside(one.from); !cues.isEmpty() && (one.back || snurra_read_cues_beside(one.to).isEmpty())) snurra_put_cues_beside(one.to, cues);
	if (const QString genre = snurra_read_genre_beside(one.from); !genre.isEmpty() && (one.back || snurra_read_genre_beside(one.to).isEmpty())) snurra_put_genre_beside(one.to, genre);
	if (const QJsonObject said = snurra_read_source_genre_beside(one.from, QStringLiteral("discogs")); !said.isEmpty() && (one.back || snurra_read_source_genre_beside(one.to, QStringLiteral("discogs")).isEmpty()))
		snurra_put_source_genre_beside(one.to, QStringLiteral("discogs"), said);
	if (const int stars = snurra_read_rating_beside(one.from); stars > 0 && (one.back || snurra_read_rating_beside(one.to) == 0)) snurra_put_rating_beside(one.to, stars);
	if (const QString colour = snurra_read_colour_beside(one.from); !colour.isEmpty() && (one.back || snurra_read_colour_beside(one.to).isEmpty())) snurra_put_colour_beside(one.to, colour);
}

void carry_lyrics(const move_t &one) {
	const QFileInfo was(snurra_lyrics_kept_file(one.from)), now(snurra_lyrics_kept_file(one.to));
	for (const QFileInfo &file : QDir(was.absolutePath()).entryInfoList(QDir::Files))
		carry_file(file.filePath(), now.absolutePath() + QLatin1Char('/') + (file.fileName() == was.fileName() ? now.fileName() : file.fileName()), one.back);
}

/* All at once, each settings file opened once and written once: a folder of
 * ten thousand given another name is ten thousand moves. */
void carry_kept(const std::vector<move_t> &all) {
	const QString own = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/snurra/");
	const QString cache = QFileInfo(snurra_kept_file()).absolutePath() + QLatin1Char('/');
	QSettings cues(own + QStringLiteral("hot-cues.ini"), QSettings::IniFormat), ones(own + QStringLiteral("bars.ini"), QSettings::IniFormat);
	QSettings marks(snurra_marks_file(), QSettings::IniFormat), beats(snurra_kept_file(), QSettings::IniFormat);
	for (const move_t &one : all) {
		for (int track = -1; track < MOST_TRACKS; ++track) {
			const QString from = snurra_kept_key(one.from, track), to = snurra_kept_key(one.to, track);
			carry(cues, from, to, one.back);
			carry(ones, from, to, one.back);
			for (const char *group : { "", "hand/", "voice/", "sections/", "identity/", "stems_refused/" }) carry(beats, QLatin1String(group) + from, QLatin1String(group) + to, one.back);
			carry_file(cache + QStringLiteral("beat-maps/") + from + QStringLiteral(".txt"), cache + QStringLiteral("beat-maps/") + to + QStringLiteral(".txt"), one.back);
		}
		const QString from = snurra_kept_key(one.from, -1), to = snurra_kept_key(one.to, -1);
		carry(marks, from, to, one.back);
		carry_file(cache + QStringLiteral("cues/") + from + QStringLiteral(".cue"), cache + QStringLiteral("cues/") + to + QStringLiteral(".cue"), one.back);
		carry_lyrics(one);
		carry_beside(one);
	}
	snurra_write_beside_now();   /* the list reads them next */
}
}

int snurra_find_moved(const QStringList &paths) {
	const QHash<QString, QString> known = snurra_stored_stamps();
	if (known.isEmpty()) return 0;
	QStringList strangers;
	for (const QString &path : paths)
		if (!known.contains(path)) strangers << path;
	if (strangers.isEmpty()) return 0;
	QElapsedTimer took;
	took.start();
	/* By size and time alone: a cue sheet's time, after them, may differ. */
	auto of_file = [](const QString &stamp) { return stamp.section(QLatin1Char(' '), 0, 1); };
	QHash<QString, QStringList> by_stamp;
	for (auto one = known.cbegin(); one != known.cend(); ++one) by_stamp[of_file(one.value())] << one.key();
	/* One finds at a time, and who asks where a tune is does not wait for
	 * it: ten thousand are seconds, and the window asks as it draws. */
	static QMutex finding;
	const QMutexLocker one_at_a_time(&finding);
	const QHash<QString, QString> before = snurra_stored_moves();
	std::vector<move_t> found;
	std::vector<std::pair<QString, QString>> pairs;
	QSet<QString> taken, placed;
	/* Of several as large and as old, copied in one go, by its name first;
	 * then those left, where only one can be meant. */
	for (const bool by_name : { true, false }) {
		for (const QString &path : std::as_const(strangers)) {
			const QString stamp = of_file(snurra_store_stamp(path));
			if (stamp.isEmpty() || !by_stamp.contains(stamp) || placed.contains(path)) continue;
			QStringList gone;
			for (const QString &was : by_stamp.value(stamp))
				if (!taken.contains(was) && (!by_name || QFileInfo(was).fileName() == QFileInfo(path).fileName()) && !QFileInfo::exists(was)) gone << was;
			if (gone.size() != 1) {
				if (!by_name && !gone.isEmpty())
					qCInfo(moved_log, "%s is as large and as old as %d tunes that are gone, and which of them it is cannot be told: taken as new", qUtf8Printable(path), int(gone.size()));
				continue;
			}
			const QString was = gone.first();
			snurra_rewritten_moved(was, path);   /* before its stamp is asked for */
			taken.insert(was);
			placed.insert(path);
			found.push_back({ was, path, before.contains(path) });
			pairs.emplace_back(was, path);
			qCDebug(moved_log, "%s was %s", qUtf8Printable(path), qUtf8Printable(was));
		}
	}
	if (found.empty()) return 0;
	carry_kept(found);
	snurra_store_moves(pairs);
	{
		const QMutexLocker lock(&moves().mutex);
		moves().looked.invalidate();
	}
	qCInfo(moved_log, "%d tunes never seen were %d of those gone from elsewhere: what is kept of them is theirs again, in %lld ms", int(strangers.size()), int(found.size()),
	       (long long)took.elapsed());
	return int(found.size());
}

QString snurra_moved_to(const QString &path) {
	moves_t &all = moves();
	const QMutexLocker lock(&all.mutex);
	all.look();
	if (!all.to.contains(path) || QFileInfo::exists(path)) return path;
	/* Moved again since, and again; round in a ring, no further. */
	QString now = path;
	for (int i = 0; i < 100; ++i) {
		const auto next = all.to.constFind(now);
		if (next == all.to.constEnd()) break;
		now = *next;
		if (QFileInfo::exists(now)) return now;
	}
	return path;
}

QString snurra_moved_from(const QString &path) {
	moves_t &all = moves();
	const QMutexLocker lock(&all.mutex);
	all.look();
	return all.from.value(path);
}
