#include "snurra/names.h"

#include <QAction>
#include <QFileInfo>
#include <QMenu>
#include <QRegularExpression>
#include <QSettings>

#include <mutex>

namespace {

struct choice_t {
	const char *key;
	bool snurra_name_rules::*rule;
};
const choice_t CHOICES[] = {
	{ "names/stamp", &snurra_name_rules::stamp },
	{ "names/spaces", &snurra_name_rules::spaces },
	{ "names/ending", &snurra_name_rules::ending },
	{ "names/id", &snurra_name_rules::id },
};

std::mutex rules_lock;
bool rules_read = false;
snurra_name_rules rules_kept;

QSettings kept_settings() {
	return QSettings(QStringLiteral("snurra"), QStringLiteral("snurra"));
}

/* A choice made, or with `follow` the default followed again. */
void choose(const char *key, bool value, bool follow, bool tell = true) {
	{
		QSettings kept = kept_settings();
		if (follow) kept.remove(QLatin1String(key));
		else kept.setValue(QLatin1String(key), value);
	}
	{
		std::lock_guard<std::mutex> hold(rules_lock);
		rules_read = false;
	}
	if (tell) emit snurra_names::changes().changed();
}

}

snurra_name_rules snurra_name_rules_chosen() {
	std::lock_guard<std::mutex> hold(rules_lock);
	if (!rules_read) {
		const QSettings kept = kept_settings();
		snurra_name_rules rules;
		for (const choice_t &one : CHOICES)
			if (kept.contains(QLatin1String(one.key))) rules.*one.rule = kept.value(QLatin1String(one.key)).toBool();
		rules_kept = rules;
		rules_read = true;
	}
	return rules_kept;
}

QString snurra_shown_name(const QString &name, const snurra_name_rules &rules) {
	const QFileInfo info(name);
	QString shown = rules.ending ? info.fileName() : info.completeBaseName();
	/* A stem file's ".stem" is its ending's: "song.stem.mka", "song". */
	if (!rules.ending && shown.endsWith(QLatin1String(".stem"), Qt::CaseInsensitive)) shown.chop(5);
	if (shown.isEmpty()) shown = info.fileName();
	if (shown.isEmpty()) return name;
	const QString whole = shown;
	if (rules.stamp) {
		/* A stamp the downloader put first: ISO 8601's basic form in UTC,
		 * "20261002T140010Z", or the extended one or a date alone, then a
		 * separator. */
		static const QRegularExpression stamp(QStringLiteral(
			"^(?:\\d{8}T\\d{4,6}Z?|\\d{8}[_-]\\d{4,6}|\\d{4}-\\d{2}-\\d{2}(?:[ _T]\\d{2}[.:-]?\\d{2}(?:[.:-]?\\d{2})?Z?)?|\\d{8})[ _.-]+"));
		shown.remove(stamp);
	}
	if (!rules.id) {
		/* yt-dlp's two ways: "Title-ID" and "Title [ID]", an ID eleven of
		 * letters, digits, - and _ -- before the ending where it is shown. */
		const QString ending = rules.ending && !info.suffix().isEmpty() ? QLatin1Char('.') + info.suffix() : QString();
		static const QRegularExpression id(QStringLiteral("(?:-|[ _]?\\[)[A-Za-z0-9_-]{11}\\]?$"));
		QString base = ending.isEmpty() ? shown : shown.chopped(int(ending.size()));
		base.remove(id);
		shown = base + ending;
	}
	if (rules.spaces) {
		shown.replace(QLatin1Char('_'), QLatin1Char(' '));
		shown = shown.trimmed();
	}
	return shown.isEmpty() ? whole : shown;
}

QString snurra_shown_name(const QString &name) {
	return snurra_shown_name(name, snurra_name_rules_chosen());
}

snurra_names &snurra_names::changes() {
	static snurra_names one;
	return one;
}

void snurra_add_names_menu(QMenu *into) {
	QMenu *menu = into->addMenu(QObject::tr("Names shown"));
	menu->setObjectName(QStringLiteral("snurra-names-menu"));
	menu->setToolTipsVisible(true);
	const snurra_name_rules now = snurra_name_rules_chosen();
	const snurra_name_rules given;
	const QString words[] = {
		QObject::tr("Leave out a download stamp before the name"),
		QObject::tr("Underscores as spaces"),
		QObject::tr("Show the file's ending"),
		QObject::tr("Keep a YouTube ID"),
	};
	const QString tips[] = {
		QObject::tr("\"20261002T140010Z_Song.webm\" shown as \"Song\": the date the downloader put first left out"),
		QObject::tr("\"Groovix_-_Disco\" shown as \"Groovix - Disco\""),
		QObject::tr("\".webm\", \".flac\" and the like shown after the name"),
		QObject::tr("\"Song [ftQQAvj74KI]\" kept whole; off, shown as \"Song\""),
	};
	bool pinned = false;
	{
		const QSettings kept = kept_settings();
		for (const choice_t &one : CHOICES) pinned = pinned || kept.contains(QLatin1String(one.key));
	}
	for (size_t i = 0; i < std::size(CHOICES); ++i) {
		const choice_t &one = CHOICES[i];
		const bool by_default = given.*one.rule;
		QAction *action = menu->addAction(QObject::tr("%1 (default %2)").arg(words[i], by_default ? QObject::tr("on") : QObject::tr("off")));
		action->setObjectName(QStringLiteral("snurra-names-") + QString::fromLatin1(one.key).section(QLatin1Char('/'), 1));
		action->setToolTip(tips[i]);
		action->setCheckable(true);
		action->setChecked(now.*one.rule);
		const char *key = one.key;
		QObject::connect(action, &QAction::triggered, menu, [key](bool on) { choose(key, on, false); });
	}
	menu->addSeparator();
	QAction *defaults = menu->addAction(QObject::tr("Names as by default"));
	defaults->setObjectName(QStringLiteral("snurra-names-default"));
	defaults->setToolTip(QObject::tr("Every choice above forgotten, so the defaults are followed, as they are now and as they may change"));
	defaults->setCheckable(true);
	defaults->setChecked(!pinned);
	QObject::connect(defaults, &QAction::triggered, menu, [] {
		for (const choice_t &one : CHOICES) choose(one.key, false, true, false);
		emit snurra_names::changes().changed();
	});
}
