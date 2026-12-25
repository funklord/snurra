#include "snurra/scan_export.h"

#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLoggingCategory>
#include <QUrl>
#include <QXmlStreamWriter>

#include <algorithm>

#include "snurra/hot_cues.h"
#include "snurra/scan_steps.h"
#include "snurra/source.h"

Q_LOGGING_CATEGORY(export_log, "snurra.scan.export", QtInfoMsg)

namespace {
/* Those made in full alone. */
snurra_scans in_full(const QString &path) {
	snurra_scans known = snurra_known_scans(path);
	for (auto it = known.begin(); it != known.end();) it = it->tier == SNURRA_SCAN_FULL ? std::next(it) : known.erase(it);
	return known;
}

QString seconds(double s) { return QString::number(s, 'f', 3); }
}

QByteArray snurra_rekordbox_xml(const QStringList &paths, const QString &name) {
	QByteArray out;
	QXmlStreamWriter xml(&out);
	xml.setAutoFormatting(true);
	xml.setAutoFormattingIndent(1);
	xml.writeStartDocument();
	xml.writeStartElement(QStringLiteral("DJ_PLAYLISTS"));
	xml.writeAttribute(QStringLiteral("Version"), QStringLiteral("1.0.0"));
	xml.writeEmptyElement(QStringLiteral("PRODUCT"));
	xml.writeAttribute(QStringLiteral("Name"), QStringLiteral("snurra"));
	xml.writeAttribute(QStringLiteral("Version"), QStringLiteral("1"));   /* of what it writes here */
	xml.writeAttribute(QStringLiteral("Company"), QString());
	xml.writeStartElement(QStringLiteral("COLLECTION"));
	xml.writeAttribute(QStringLiteral("Entries"), QString::number(paths.size()));
	int id = 0;
	for (const QString &path : paths) {
		const snurra_tags tags = snurra_read_tags(path);
		const snurra_scans known = in_full(path);
		snurra_beat_grid grid;
		const bool beats = snurra_grid_of(known, 48000, grid) && grid.valid();
		const QFileInfo file(path);
		xml.writeStartElement(QStringLiteral("TRACK"));
		auto say = [&xml](const char *key, const QString &value) {
			if (!value.isEmpty()) xml.writeAttribute(QLatin1String(key), value);
		};
		say("TrackID", QString::number(++id));
		say("Name", tags.title.isEmpty() ? file.completeBaseName() : tags.title);
		say("Artist", tags.artist);
		say("Album", tags.album);
		say("Genre", tags.genre);
		say("Kind", file.suffix().toUpper() + QStringLiteral(" File"));
		say("Size", QString::number(file.size()));
		if (tags.length_us > 0) say("TotalTime", QString::number(tags.length_us / 1000000));
		say("Year", tags.released.left(4));
		if (beats) say("AverageBpm", QString::number(grid.bpm(), 'f', 2));
		/* "8A": as rekordbox, set to Camelot, and every reader of it. */
		if (known.contains(QStringLiteral("key"))) say("Tonality", known.value(QStringLiteral("key")).value.value(QLatin1String("name")).toString().section(QLatin1Char(' '), 0, 0));
		QStringList notes;
		if (const int score = known.value(QStringLiteral("catchy")).value.value(QLatin1String("score")).toInt(-1); score >= 0) notes << QStringLiteral("catchy %1").arg(score);
		if (const QJsonObject year = known.value(QStringLiteral("year")).value; !year.isEmpty())
			notes << QStringLiteral("sounds like %1 +-%2").arg(year.value(QLatin1String("year")).toInt()).arg(year.value(QLatin1String("spread")).toInt());
		/* "Energy 7", as Mixed In Key writes it into a comment, which
		 * rekordbox and the rest then search and sort by. */
		if (const int energy = known.value(QStringLiteral("energy")).value.value(QLatin1String("level")).toInt(); energy > 0) notes.prepend(QStringLiteral("Energy %1").arg(energy));
		say("Comments", notes.join(QStringLiteral(", ")));
		say("Location", QStringLiteral("file://localhost") + QString::fromLatin1(QUrl::toPercentEncoding(file.absoluteFilePath(), "/")));
		if (beats) {
			xml.writeEmptyElement(QStringLiteral("TEMPO"));
			say("Inizio", seconds(grid.first / grid.rate));
			say("Bpm", QString::number(grid.bpm(), 'f', 2));
			say("Metro", QStringLiteral("4/4"));
			say("Battito", QStringLiteral("1"));
		}
		/* The pads a person set; where there are none, the sections. */
		snurra_hot_cues cues = snurra_kept_hot_cues(path, -1);
		if (std::all_of(cues.begin(), cues.end(), [](const snurra_hot_cue_t &one) { return one.at_us < 0; })) {
			size_t pad = 0;
			const QJsonArray found = known.value(QStringLiteral("sections")).value.value(QLatin1String("cues")).toArray();
			for (const QJsonValue &one : found) {
				if (pad >= cues.size()) break;
				cues[pad].at_us = qint64(one.toObject().value(QLatin1String("at_us")).toDouble());
				cues[pad++].name = one.toObject().value(QLatin1String("name")).toString();
			}
		}
		for (size_t pad = 0; pad < cues.size(); ++pad) {
			if (cues[pad].at_us < 0) continue;
			xml.writeEmptyElement(QStringLiteral("POSITION_MARK"));
			xml.writeAttribute(QStringLiteral("Name"), cues[pad].name);
			say("Type", cues[pad].loop_us > 0 ? QStringLiteral("4") : QStringLiteral("0"));   /* 4 a loop, 0 a cue */
			say("Start", seconds(double(cues[pad].at_us) / 1e6));
			if (cues[pad].loop_us > 0) say("End", seconds(double(cues[pad].at_us + cues[pad].loop_us) / 1e6));
			say("Num", QString::number(pad));
		}
		xml.writeEndElement();
	}
	xml.writeEndElement();
	xml.writeStartElement(QStringLiteral("PLAYLISTS"));
	xml.writeStartElement(QStringLiteral("NODE"));
	xml.writeAttribute(QStringLiteral("Type"), QStringLiteral("0"));
	xml.writeAttribute(QStringLiteral("Name"), QStringLiteral("ROOT"));
	xml.writeAttribute(QStringLiteral("Count"), QStringLiteral("1"));
	xml.writeStartElement(QStringLiteral("NODE"));
	xml.writeAttribute(QStringLiteral("Name"), name);
	xml.writeAttribute(QStringLiteral("Type"), QStringLiteral("1"));
	xml.writeAttribute(QStringLiteral("KeyType"), QStringLiteral("0"));
	xml.writeAttribute(QStringLiteral("Entries"), QString::number(paths.size()));
	for (int key = 1; key <= id; ++key) {
		xml.writeEmptyElement(QStringLiteral("TRACK"));
		xml.writeAttribute(QStringLiteral("Key"), QString::number(key));
	}
	xml.writeEndDocument();
	qCInfo(export_log, "%d tunes written as rekordbox's XML, %lld bytes", id, qlonglong(out.size()));
	return out;
}

QByteArray snurra_scans_json(const QStringList &paths) {
	QJsonArray all;
	for (const QString &path : paths) {
		const snurra_tags tags = snurra_read_tags(path);
		QJsonObject said;
		for (const auto &one : { std::pair{ "title", tags.title }, { "artist", tags.artist }, { "album", tags.album }, { "genre", tags.genre }, { "released", tags.released } })
			if (!one.second.isEmpty()) said.insert(QLatin1String(one.first), one.second);
		all.append(QJsonObject{ { QStringLiteral("path"), QFileInfo(path).absoluteFilePath() }, { QStringLiteral("tags"), said }, { QStringLiteral("scans"), snurra_scans_to_json(in_full(path)) } });
	}
	return QJsonDocument(QJsonObject{ { QStringLiteral("format"), 1 }, { QStringLiteral("tunes"), all } }).toJson();
}
