#include "snurra/scan.h"

#include "snurra/beside.h"
#include "snurra/store.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLoggingCategory>
#include <QSaveFile>
#include <QSet>

#include <algorithm>

#include "snurra/beats.h"

Q_LOGGING_CATEGORY(scan_log, "snurra.scan", QtInfoMsg)

namespace {
QString tier_word(snurra_scan_tier tier) { return tier == SNURRA_SCAN_FULL ? QStringLiteral("full") : QStringLiteral("quick"); }

int version_of(const snurra_scan_step::given_t &given, snurra_scan_tier tier) { return tier == SNURRA_SCAN_FULL ? given.full : given.quick; }
}

snurra_scan_pipeline::snurra_scan_pipeline(const std::vector<snurra_scan_step> &steps, QString *why) {
	std::vector<snurra_scan_step> left = steps;
	QSet<QString> given, coming;
	for (const snurra_scan_step &step : left)
		for (const auto &one : step.gives) coming.insert(one.name);
	/* Whichever waits for nothing still to come, over and over. What is
	 * only used and given by none is no reason to wait. */
	for (bool moved = true; moved && !left.empty();) {
		moved = false;
		for (size_t i = 0; i < left.size(); ++i) {
			const snurra_scan_step &step = left[i];
			const bool ready = std::all_of(step.needs.begin(), step.needs.end(), [&](const QString &name) { return given.contains(name); })
			                   && std::all_of(step.uses.begin(), step.uses.end(), [&](const QString &name) { return given.contains(name) || !coming.contains(name); });
			if (!ready) continue;
			for (const auto &one : step.gives) given.insert(one.name);
			m_steps.push_back(step);
			left.erase(left.begin() + std::ptrdiff_t(i));
			moved = true;
			break;
		}
	}
	if (left.empty()) return;
	QStringList out;
	for (const snurra_scan_step &step : left) out << step.name;
	const QString said = QStringLiteral("left out, waiting for what never comes or for each other: %1").arg(out.join(QStringLiteral(", ")));
	qCCritical(scan_log, "scan steps %s", qUtf8Printable(said));
	if (why) *why = said;
}

const snurra_scan_step *snurra_scan_pipeline::step_for(const QString &name) const {
	for (const snurra_scan_step &step : m_steps)
		for (const auto &one : step.gives)
			if (one.name == name) return &step;
	return nullptr;
}

QString snurra_scan_pipeline::stamp(const snurra_scan_step &step, const snurra_scans &known) {
	QStringList names = step.needs + step.uses;
	names.sort();
	QCryptographicHash hash(QCryptographicHash::Sha1);
	bool any = false;
	for (const QString &name : std::as_const(names)) {
		const snurra_scanned one = known.value(name);
		if (!one.known()) continue;
		any = true;
		hash.addData(QStringLiteral("%1 %2 %3 %4\n").arg(name).arg(int(one.tier)).arg(one.version).arg(one.from).toUtf8());
		/* And what it says: a grid set by hand is another grid. */
		hash.addData(QJsonDocument(one.value).toJson(QJsonDocument::Compact));
	}
	return any ? QString::fromLatin1(hash.result().toHex().left(16)) : QString();
}

bool snurra_scan_pipeline::fresh(const QString &name, const snurra_scans &known) const {
	const snurra_scan_step *step = step_for(name);
	const auto kept = known.constFind(name);
	if (!step || kept == known.constEnd() || kept->tier != SNURRA_SCAN_FULL) return false;
	for (const auto &one : step->gives)
		if (one.name == name) return kept->version == one.full && kept->from == stamp(*step, known);
	return false;
}

bool snurra_scan_pipeline::better(const snurra_scanned &made, const snurra_scanned &was) {
	if (!made.known()) return false;
	if (made.tier != was.tier) return made.tier > was.tier;
	return made.version >= was.version;
}

QJsonObject snurra_scan_pipeline::without(const QString &name, const QJsonObject &value) {
	if (name != QLatin1String("year")) return {};
	QJsonObject left;
	for (const char *kept : { "bands", "genre_parts" })
		if (value.contains(QLatin1String(kept))) left.insert(QLatin1String(kept), value.value(QLatin1String(kept)));
	return left;
}

bool snurra_scan_pipeline::refused_still(const QString &name, snurra_scanned &made, const snurra_scanned &was) {
	if (was.refused.isEmpty()) return false;
	const QJsonObject left = without(name, made.value);
	if (made.value != was.refused && made.value != left) return false;
	made.value = left;
	made.refused = was.refused;
	return true;
}

/* `wanted` and all it takes from, back to the file. */
QStringList snurra_scan_pipeline::reaching(const QStringList &wanted) const {
	QStringList all = wanted;
	for (qsizetype i = 0; i < all.size(); ++i)
		if (const snurra_scan_step *step = step_for(all.at(i)))
			for (const QString &name : step->needs)
				if (!all.contains(name)) all << name;
	return all;
}

bool snurra_scan_pipeline::run(const QString &path, snurra_scans &known, snurra_scan_tier tier, const QStringList &wanted,
                               const std::function<void(const QStringList &)> &told, const std::function<bool()> &stop,
                               const QStringList &anew) const {
	if (tier == SNURRA_SCAN_NONE) return false;
	const QStringList asked = reaching(wanted);
	bool any = false;
	for (const snurra_scan_step &step : m_steps) {
		if (stop && stop()) return any;
		const bool named = std::any_of(step.gives.begin(), step.gives.end(), [&](const auto &one) { return asked.contains(one.name); });
		if (wanted.isEmpty() ? step.asked_only : !named) continue;
		const auto &make = tier == SNURRA_SCAN_FULL ? step.full : step.quick;
		if (!make) continue;
		/* Wanted of it: in full what is not fresh, quickly what is not
		 * there at all or was made so before and of something else. */
		const QString from = stamp(step, known);
		QStringList lacking;
		for (const auto &one : step.gives) {
			if (version_of(one, tier) <= 0) continue;
			const snurra_scanned &was = known.value(one.name);
			const bool good = tier == SNURRA_SCAN_FULL ? fresh(one.name, known)
			                                           : was.tier == SNURRA_SCAN_FULL || (was.tier == SNURRA_SCAN_QUICK && was.version == one.quick && was.from == from);
			if (!good || anew.contains(one.name)) lacking << one.name;
		}
		if (lacking.isEmpty()) continue;
		const QString missing = [&] {
			if (tier == SNURRA_SCAN_QUICK && step.quick_alone) return QString();
			for (const QString &name : step.needs) {
				const snurra_scanned &had = known.value(name);
				if (!had.known() || had.value.isEmpty() || (tier == SNURRA_SCAN_FULL && !fresh(name, known))) return name;
			}
			return QString();
		}();
		if (!missing.isEmpty()) {
			qCDebug(scan_log, "%s: no %s %s yet, its %s not there %s", qUtf8Printable(path), qUtf8Printable(tier_word(tier)), qUtf8Printable(step.name),
			        qUtf8Printable(missing), tier == SNURRA_SCAN_FULL ? "in full" : "");
			continue;
		}
		QHash<QString, QJsonObject> made;
		const snurra_scan_input input{ path, known, stop, anew };
		const bool worked = make(input, made);
		if (stop && stop()) return any;
		if (!worked) qCInfo(scan_log, "%s: %s %s found nothing", qUtf8Printable(path), qUtf8Printable(tier_word(tier)), qUtf8Printable(step.name));
		const auto again = [&](const auto &one) { return anew.contains(one.name); };
		if (!worked && std::any_of(step.gives.begin(), step.gives.end(), again)) {
			qCWarning(scan_log, "%s: %s could not be made again: what was there is kept", qUtf8Printable(path), qUtf8Printable(step.name));
			continue;
		}
		QStringList news;
		for (const auto &one : step.gives) {
			if (!lacking.contains(one.name)) continue;
			snurra_scanned now;
			now.tier = tier;
			now.version = version_of(one, tier);
			now.from = from;
			now.value = made.value(one.name);   /* empty, where nothing was: so it is not looked for over and over */
			const snurra_scanned &was = known.value(one.name);
			if (!anew.contains(one.name) && refused_still(one.name, now, was)) {
				qCDebug(scan_log, "%s: the same %s found that was refused: left out again", qUtf8Printable(path), qUtf8Printable(one.name));
			}
			if (!better(now, was) && !again(one)) continue;
			known.insert(one.name, now);
			news << one.name;
		}
		if (news.isEmpty()) continue;
		any = true;
		qCDebug(scan_log, "%s: %s %s made: %s", qUtf8Printable(path), qUtf8Printable(tier_word(tier)), qUtf8Printable(step.name), qUtf8Printable(news.join(QLatin1Char(' '))));
		if (told) told(news);
	}
	return any;
}

QJsonObject snurra_scans_to_json(const snurra_scans &scans) {
	QJsonObject all;
	for (auto it = scans.constBegin(); it != scans.constEnd(); ++it) {
		if (!it->known()) continue;
		QJsonObject one{ { QStringLiteral("tier"), tier_word(it->tier) }, { QStringLiteral("version"), it->version }, { QStringLiteral("value"), it->value } };
		if (!it->from.isEmpty()) one.insert(QStringLiteral("from"), it->from);
		if (!it->refused.isEmpty()) one.insert(QStringLiteral("refused"), it->refused);
		all.insert(it.key(), one);
	}
	return all;
}

snurra_scans snurra_scans_from_json(const QJsonObject &json) {
	snurra_scans all;
	for (auto it = json.constBegin(); it != json.constEnd(); ++it) {
		const QJsonObject one = it.value().toObject();
		snurra_scanned read;
		const QString tier = one.value(QLatin1String("tier")).toString();
		read.tier = tier == QLatin1String("full") ? SNURRA_SCAN_FULL : tier == QLatin1String("quick") ? SNURRA_SCAN_QUICK : SNURRA_SCAN_NONE;
		read.version = one.value(QLatin1String("version")).toInt();
		read.from = one.value(QLatin1String("from")).toString();
		read.value = one.value(QLatin1String("value")).toObject();
		read.refused = one.value(QLatin1String("refused")).toObject();
		if (read.known() && read.version > 0) all.insert(it.key(), read);
	}
	return all;
}

namespace {
QString kept_in(const QString &path) {
	const QString folder = QFileInfo(snurra_kept_file()).absolutePath() + QStringLiteral("/scans/");
	/* 256 folders, so none holds a whole library. */
	const QString name = snurra_kept_key(path, -1);
	return folder + name.left(2) + QLatin1Char('/') + name.mid(2) + QStringLiteral(".json");
}
}

/* From the store; else the file it was kept in before the store, or the
 * one beside it, another machine's maybe -- each then put in the store. */
snurra_scans snurra_kept_scans(const QString &path) {
	const QString now = snurra_kept_stamp(path);
	QString stamp;
	QByteArray json;
	if (snurra_stored_scans(path, stamp, json)) {
		if (stamp == now) return snurra_scans_from_json(QJsonDocument::fromJson(json).object());
		qCDebug(scan_log, "%s has changed since it was scanned: what was kept of it is not used", qUtf8Printable(path));
	}
	QJsonObject found;
	if (QFile file(kept_in(path)); file.open(QIODevice::ReadOnly)) {
		const QJsonObject all = QJsonDocument::fromJson(file.readAll()).object();
		if (all.value(QLatin1String("stamp")).toString() == now) found = all.value(QLatin1String("scans")).toObject();
	}
	if (found.isEmpty() && QFileInfo(path).isFile()) found = snurra_read_beside(path, now);
	if (found.isEmpty()) return {};
	if (snurra_store_ready()) snurra_store_scans(path, now, QJsonDocument(found).toJson(QJsonDocument::Compact));
	return snurra_scans_from_json(found);
}

/*
 * Kept in the store (store.h), and written beside the tune (beside.h);
 * where Qt has no SQLite here, in a file of its own in the cache, as before
 * the store.
 */
void snurra_keep_scans(const QString &path, const snurra_scans &scans) {
	const QString stamp = snurra_kept_stamp(path);
	const QJsonObject json = snurra_scans_to_json(scans);
	snurra_put_beside(path, stamp, json);
	if (snurra_store_ready()) {
		snurra_store_scans(path, stamp, QJsonDocument(json).toJson(QJsonDocument::Compact));
		return;
	}
	const QString where = kept_in(path);
	QDir().mkpath(QFileInfo(where).absolutePath());
	QSaveFile file(where);   /* whole or not at all, two snurras at it or none */
	const QJsonObject all{ { QStringLiteral("format"), 1 }, { QStringLiteral("path"), QFileInfo(path).absoluteFilePath() },
		                   { QStringLiteral("stamp"), stamp }, { QStringLiteral("scans"), json } };
	if (!file.open(QIODevice::WriteOnly) || file.write(QJsonDocument(all).toJson(QJsonDocument::Compact)) < 0 || !file.commit())
		qCWarning(scan_log, "what was found of %s could not be kept in %s: %s", qUtf8Printable(path), qUtf8Printable(where), qUtf8Printable(file.errorString()));
}
