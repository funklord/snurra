#include "snurra/discogs.h"
#include "snurra/beside.h"
#include "snurra/moved.h"

#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QMutex>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QStringList>

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

Q_LOGGING_CATEGORY(discogs_log, "snurra.discogs", QtInfoMsg)

namespace {
constexpr int SHARES_SHOWN = 4;
constexpr int LOOK_AGAIN_MS = 2000;

QString kept_file() {
	return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/discogs.jsonl");
}

/* As genre_discogs.py writes it, and as the field beside a tune has it. */
bool said_of_json(const QJsonObject &one, snurra_discogs_said &said) {
	const QString by = one.value(QLatin1String("by")).toString();
	said.by = by == QLatin1String("own") ? snurra_discogs_said::OWN : by == QLatin1String("other") ? snurra_discogs_said::OTHER : by == QLatin1String("compiled") ? snurra_discogs_said::COMPILED : snurra_discogs_said::NONE;
	if (said.by == snurra_discogs_said::NONE) return false;
	said.genre = one.value(QLatin1String("genre")).toString();
	said.year = one.value(QLatin1String("year")).toInt();
	said.family = one.value(QLatin1String("family")).toString();
	said.unsure.clear();
	for (const QJsonValue &other : one.value(QLatin1String("unsure")).toArray()) said.unsure << other.toString();
	std::vector<std::pair<double, QString>> styles;
	const QJsonObject shares = said.styles = one.value(QLatin1String("styles")).toObject();
	for (auto it = shares.begin(); it != shares.end(); ++it) styles.emplace_back(-it.value().toDouble(), it.key().section(QLatin1String("---"), -1));
	std::sort(styles.begin(), styles.end());
	QStringList words;
	for (const auto &[share, style] : styles) {
		if (words.size() == SHARES_SHOWN) break;
		words << QStringLiteral("%1 %2 %").arg(style).arg(int(std::lround(-100 * share)));
	}
	said.shares = words.join(QStringLiteral(", "));
	return true;
}

/* One line of it; false where it is none. */
bool said_of_line(const QByteArray &line, QString &path, snurra_discogs_said &said) {
	const QJsonObject one = QJsonDocument::fromJson(line).object();
	path = one.value(QLatin1String("path")).toString();
	return !path.isEmpty() && said_of_json(one, said);
}

const QString SOURCE = QStringLiteral("discogs");

QJsonObject json_of(const snurra_discogs_said &said) {
	if (said.by == snurra_discogs_said::NONE) return {};
	return QJsonObject{ { "genre", said.genre }, { "family", said.family }, { "unsure", QJsonArray::fromStringList(said.unsure) }, { "by", said.by == snurra_discogs_said::OWN ? "own" : said.by == snurra_discogs_said::OTHER ? "other" : "compiled" },
		                { "year", said.year }, { "styles", said.styles } };
}

struct kept_t {
	QMutex mutex;
	QString file;
	QDateTime changed;
	QElapsedTimer looked;
	QHash<QString, snurra_discogs_said> by_path;
	QHash<QString, QString> by_name;   /* a file's name to its path; empty where several have it */

	void look() {
		const QString now = kept_file();
		if (now == file && looked.isValid() && looked.elapsed() < LOOK_AGAIN_MS) return;
		looked.start();
		const QDateTime at = QFileInfo(now).lastModified();
		if (now == file && at == changed) return;
		file = now;
		changed = at;
		by_path.clear();
		by_name.clear();
		QFile in(now);
		if (!in.open(QIODevice::ReadOnly)) return;
		while (!in.atEnd()) {
			QString path;
			snurra_discogs_said said;
			if (!said_of_line(in.readLine(), path, said)) continue;
			by_path.insert(path, said);
			const QString name = path.section(QLatin1Char('/'), -1);
			by_name.insert(name, by_name.contains(name) ? QString() : path);
		}
		qCInfo(discogs_log, "what Discogs says of %d tunes read from %s", int(by_path.size()), qUtf8Printable(now));
	}
};

kept_t &kept() {
	static kept_t one;
	return one;
}
}

namespace {
/* What was taken in says, and nothing else. */
snurra_discogs_said taken_in(const QString &path) {
	kept_t &all = kept();
	const QMutexLocker lock(&all.mutex);
	all.look();
	if (const auto found = all.by_path.constFind(path); found != all.by_path.constEnd()) return *found;
	if (const QString was = snurra_moved_from(path); !was.isEmpty())
		if (const auto found = all.by_path.constFind(was); found != all.by_path.constEnd()) return *found;
	return all.by_path.value(all.by_name.value(path.section(QLatin1Char('/'), -1)));
}

snurra_discogs_said said_beside(const QString &path) {
	snurra_discogs_said said;
	if (!said_of_json(snurra_read_source_genre_beside(path, SOURCE), said)) return {};
	return said;
}
}

snurra_discogs_said snurra_discogs_of(const QString &path) {
	const snurra_discogs_said said = taken_in(path);
	return said.by != snurra_discogs_said::NONE ? said : said_beside(path);
}

snurra_discogs_said snurra_discogs_beside(const QString &path) {
	const snurra_discogs_said said = taken_in(path);
	if (said.by == snurra_discogs_said::NONE) return said_beside(path);
	if (const QJsonObject now = json_of(said); now != snurra_read_source_genre_beside(path, SOURCE)) {
		qCDebug(discogs_log, "%s: \"%s\" of Discogs written beside it", qUtf8Printable(path), qUtf8Printable(said.genre));
		snurra_put_source_genre_beside(path, SOURCE, now);
	}
	return said;
}

int snurra_import_discogs(const QString &file, QString &why) {
	QFile in(file);
	if (!in.open(QIODevice::ReadOnly)) {
		why = in.errorString();
		return -1;
	}
	const QString to = kept_file();
	QSaveFile out(to);
	if (!QDir().mkpath(QFileInfo(to).path()) || !out.open(QIODevice::WriteOnly)) {
		why = QStringLiteral("%1: %2").arg(to, out.errorString());
		return -1;
	}
	/* Those it no longer tells of lose their field. */
	QStringList dropped;
	{
		kept_t &all = kept();
		const QMutexLocker lock(&all.mutex);
		all.looked.invalidate();
		all.look();
		dropped = all.by_path.keys();
	}
	QSet<QString> told;
	int tunes = 0;
	while (!in.atEnd()) {
		const QByteArray line = in.readLine();
		QString path;
		snurra_discogs_said said;
		if (line.trimmed().isEmpty()) continue;
		if (!said_of_line(line, path, said)) {
			why = QStringLiteral("line %1 is not one of genre_discogs.py's").arg(tunes + 1);
			return -1;
		}
		out.write(line);
		told.insert(path);
		++tunes;
	}
	if (tunes == 0) {
		why = QStringLiteral("it tells of no tune");
		return -1;
	}
	if (!out.commit()) {
		why = QStringLiteral("%1: %2").arg(to, out.errorString());
		return -1;
	}
	{
		/* Read at the next asking, however lately the old was looked at. */
		kept_t &all = kept();
		const QMutexLocker lock(&all.mutex);
		all.looked.invalidate();
	}
	int fields = 0;
	for (const QString &path : std::as_const(dropped)) {
		if (told.contains(path) || snurra_read_source_genre_beside(path, SOURCE).isEmpty()) continue;
		snurra_put_source_genre_beside(path, SOURCE, {});
		++fields;
	}
	if (fields > 0) {
		snurra_write_beside_now();
		qCInfo(discogs_log, "%d tunes it no longer tells of lose what Discogs said, beside them too", fields);
	}
	qCInfo(discogs_log, "what Discogs says of %d tunes taken in from %s, kept in %s", tunes, qUtf8Printable(file), qUtf8Printable(to));
	return tunes;
}
