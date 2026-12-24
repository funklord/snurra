#include "snurra/marks.h"

#include <algorithm>

#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>

#include "snurra/beats.h"
#include "snurra/source.h"

namespace {
bool markable(const QString &name) {
	return QFileInfo(name).isFile() || snurra_name_lasts(name);
}
}   // namespace

QString snurra_marks_file() {
	return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/snurra/marks.ini");
}

QMap<QString, QString> snurra_marks_of(const QString &name) {
	QMap<QString, QString> marks;
	if (!markable(name)) return marks;
	QSettings kept(snurra_marks_file(), QSettings::IniFormat);
	kept.beginGroup(snurra_kept_key(name, -1));
	for (const QString &kind : kept.childKeys()) marks.insert(kind, kept.value(kind).toString());
	return marks;
}

QHash<QString, QMap<QString, QString>> snurra_marks_by_key() {
	QHash<QString, QMap<QString, QString>> all;
	QSettings kept(snurra_marks_file(), QSettings::IniFormat);
	for (const QString &key : kept.childGroups()) {
		kept.beginGroup(key);
		QMap<QString, QString> &marks = all[key];
		for (const QString &kind : kept.childKeys()) marks.insert(kind, kept.value(kind).toString());
		kept.endGroup();
	}
	return all;
}

void snurra_set_mark(const QString &name, const QString &kind, const QString &value) {
	if (!markable(name) || kind.isEmpty()) return;
	QSettings kept(snurra_marks_file(), QSettings::IniFormat);
	kept.setValue(snurra_kept_key(name, -1) + QLatin1Char('/') + kind, value);
}

void snurra_clear_mark(const QString &name, const QString &kind) {
	if (!markable(name)) return;
	QSettings kept(snurra_marks_file(), QSettings::IniFormat);
	kept.remove(snurra_kept_key(name, -1) + QLatin1Char('/') + kind);
}

void snurra_mark_played(const QString &name, bool counted) {
	if (!markable(name)) return;
	QSettings kept(snurra_marks_file(), QSettings::IniFormat);
	kept.beginGroup(snurra_kept_key(name, -1));
	kept.setValue(QStringLiteral("played"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
	if (counted) kept.setValue(QStringLiteral("plays"), kept.value(QStringLiteral("plays")).toInt() + 1);
}

int snurra_plays_of(const QMap<QString, QString> &marks) {
	return std::max(0, marks.value(QStringLiteral("plays")).toInt());
}

QDateTime snurra_played_at(const QString &name) {
	return QDateTime::fromString(snurra_marks_of(name).value(QStringLiteral("played")), Qt::ISODate);
}

bool snurra_played_lately(const QDateTime &at, const QDateTime &now) {
	return at.isValid() && at <= now.addSecs(60) && at.secsTo(now) < 12 * 3600;
}
