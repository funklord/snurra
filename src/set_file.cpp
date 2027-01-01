#include "snurra/set_file.h"
#include "snurra/source.h"

#include "qtkit/qtkit_picked.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include "snurra/file_dialog.h"
#include "snurra/moved.h"
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>

#include <algorithm>
#include <cmath>

Q_LOGGING_CATEGORY(set_file_log, "snurra.set_file", QtInfoMsg)

namespace {

constexpr int FORMAT = 1;
constexpr qint64 MOST_BYTES = 32 << 20;
constexpr int MOST_TRACKS = 2000;
constexpr int MOST_POINTS = 100000;
/* Some 115 days: past any track, and far from where the sums overflow. */
constexpr double MOST_US = 1e13;

QString said(const char *text) { return QCoreApplication::translate("snurra_set_file", text); }

/* A file of this computer, else a name of source.h's or a URL. */
bool is_path(const QString &source) { return QDir::isAbsolutePath(source); }

QJsonArray floats(const float *values, int count) {
	QJsonArray array;
	for (int i = 0; i < count; ++i) array << double(values[i]);
	return array;
}

/* A curve's name in the file, by tile_state.h's number. */
const char *const CURVE_NAMES[SNURRA_AUTOMATIONS] = { "low", "mid", "high", "filter", "lane_level", "pan", "mute", "colour" };

QJsonObject written(const snurra_tile_state &state, const QDir &beside) {
	const snurra_tile_state plain;
	QJsonObject out;
	out["source"] = state.source;
	/* And from the set's own folder, so the two can be moved together. */
	if (is_path(state.source)) out["beside"] = beside.relativeFilePath(state.source);
	if (!state.sound.isEmpty()) {
		out["sound"] = state.sound;
		if (is_path(state.sound)) out["sound_beside"] = beside.relativeFilePath(state.sound);
	}
	out["lane"] = state.row;
	out["place"] = state.column;
	out["duration_us"] = state.duration_us;
	auto time = [&](const char *name, qint64 value, qint64 usual) {
		if (value != usual) out[QLatin1String(name)] = value;
	};
	time("lane_start_us", state.lane_start_us, plain.lane_start_us);
	time("offset_us", state.offset_us, plain.offset_us);
	time("overlap_us", state.overlap_us, plain.overlap_us);
	time("from_us", state.from_us, plain.from_us);
	time("to_us", state.to_us, plain.to_us);
	time("end_us", state.end_us, plain.end_us);
	time("cue_us", state.cue_us, plain.cue_us);
	if (state.level != plain.level) out["level"] = state.level;
	/* The lane's strip, on its first track: only what was set. */
	if (state.lane_level != plain.lane_level) out["lane_level"] = state.lane_level;
	if (state.lane_muted) out["lane_muted"] = true;
	if (state.lane_solo) out["lane_solo"] = true;
	if (state.lane_pan != plain.lane_pan) out["lane_pan"] = state.lane_pan;
	if (state.tempo != plain.tempo) out["tempo"] = double(state.tempo);
	if (state.key_lock != plain.key_lock) out["key_lock"] = state.key_lock;
	if (state.key_shift != plain.key_shift) out["key_shift"] = state.key_shift;
	if (state.audio_track != plain.audio_track) out["audio_track"] = state.audio_track;
	if (state.hand_faded) out["hand_faded"] = true;
	if (!(state.eq == plain.eq)) out["eq"] = QJsonObject{ { "splits", int(state.eq.splits) }, { "db", floats(state.eq.db, SNURRA_EQ_BANDS) }, { "knobs", floats(state.eq.part, 3) } };
	if (!state.stem_levels.isEmpty()) out["stems"] = floats(state.stem_levels.constData(), int(state.stem_levels.size()));
	if (!state.envelope.isEmpty()) {
		QJsonArray points;
		for (const auto &[at, gain] : state.envelope) points << QJsonArray{ at, double(gain) };
		out["envelope"] = points;
	}
	/* Its automation, each curve drawn; none drawn, no key. A kill is the
	 * word, JSON having no number below every other. */
	QJsonObject curves;
	for (int curve = 0; curve < SNURRA_AUTOMATIONS; ++curve) {
		if (state.automation[curve].isEmpty()) continue;
		QJsonArray points;
		for (const auto &[at, value] : state.automation[curve])
			points << QJsonArray{ at, value <= SNURRA_EQ_KILL ? QJsonValue(QStringLiteral("kill")) : QJsonValue(double(value)) };
		curves[QLatin1String(CURVE_NAMES[curve])] = points;
	}
	if (!curves.isEmpty()) out["automation"] = curves;
	if (!state.chapters.isEmpty()) {
		QJsonArray chapters;
		for (const auto &[at, title] : state.chapters) chapters << QJsonArray{ at, title };
		out["chapters"] = chapters;
	}
	if (!state.player.empty()) {
		QJsonArray inside;
		for (const snurra_tile_state &one : state.player) inside << written(one, beside);
		out["tracks"] = inside;
	}
	return out;
}

/* A number where there is one, inside its bounds whatever the file says. */
double number(const QJsonObject &in, const char *name, double usual, double least, double most) {
	const QJsonValue value = in.value(QLatin1String(name));
	return value.isDouble() ? std::clamp(value.toDouble(), least, most) : usual;
}

qint64 time_in(const QJsonObject &in, const char *name, qint64 usual, double least = 0) { return qint64(number(in, name, double(usual), least, MOST_US)); }

QString found(const QString &source, const QString &near, const QDir &beside, QStringList *missing) {
	if (!is_path(source) || QFileInfo::exists(source)) return source;
	if (!near.isEmpty())
		if (const QString moved = QDir::cleanPath(beside.absoluteFilePath(near)); QFileInfo::exists(moved)) return moved;
	if (const QString now = snurra_moved_to(source); now != source) return now;
	if (missing) *missing << source;
	return source;
}

bool read_tracks(const QJsonArray &tracks, const QDir &beside, std::vector<snurra_tile_state> &states, int &count, int depth, QStringList *missing) {
	if (depth > SNURRA_PLAYER_DEPTH) return false;
	for (const QJsonValue &value : tracks) {
		const QJsonObject in = value.toObject();
		snurra_tile_state state;
		state.source = in.value(QLatin1String("source")).toString();
		if (state.source.isEmpty() || ++count > MOST_TRACKS) return false;
		const QJsonArray inside = in.value(QLatin1String("tracks")).toArray();
		if (inside.isEmpty()) state.source = found(state.source, in.value(QLatin1String("beside")).toString(), beside, missing);
		else if (!read_tracks(inside, beside, state.player, count, depth + 1, missing)) return false;
		state.sound = in.value(QLatin1String("sound")).toString();
		if (!state.sound.isEmpty()) state.sound = found(state.sound, in.value(QLatin1String("sound_beside")).toString(), beside, missing);
		state.row = int(number(in, "lane", 0, 0, MOST_TRACKS));
		state.column = int(number(in, "place", 0, 0, MOST_TRACKS));
		state.duration_us = time_in(in, "duration_us", 180000000);
		state.lane_start_us = time_in(in, "lane_start_us", 0);
		state.offset_us = time_in(in, "offset_us", 0, -MOST_US);
		state.overlap_us = time_in(in, "overlap_us", -1, -1);
		state.from_us = time_in(in, "from_us", 0);
		state.to_us = time_in(in, "to_us", -1, -1);
		state.end_us = time_in(in, "end_us", -1, -1);
		state.cue_us = time_in(in, "cue_us", -1, -1);
		state.level = int(number(in, "level", 100, 0, 100));
		state.lane_level = int(number(in, "lane_level", 100, 0, 100));
		state.lane_muted = in.value(QLatin1String("lane_muted")).toBool();
		state.lane_solo = in.value(QLatin1String("lane_solo")).toBool();
		state.lane_pan = int(number(in, "lane_pan", 0, -100, 100));
		state.tempo = float(number(in, "tempo", 1, 0.25, 4));
		state.key_lock = in.value(QLatin1String("key_lock")).toBool(true);
		state.key_shift = int(number(in, "key_shift", 0, -24, 24));
		state.audio_track = int(number(in, "audio_track", -1, -1, 1000));
		state.hand_faded = in.value(QLatin1String("hand_faded")).toBool();
		if (const QJsonObject eq = in.value(QLatin1String("eq")).toObject(); !eq.isEmpty()) {
			state.eq.splits = quint16((quint16(number(eq, "splits", snurra_eq::THREE, 0, 65535)) | snurra_eq::THREE) & snurra_eq::TWELVE);
			const QJsonArray db = eq.value(QLatin1String("db")).toArray(), knobs = eq.value(QLatin1String("knobs")).toArray();
			for (int i = 0; i < SNURRA_EQ_BANDS; ++i) state.eq.db[i] = float(std::clamp(db.at(i).toDouble(), double(SNURRA_EQ_KILL), 6.0));
			for (int i = 0; i < 3; ++i) state.eq.part[i] = float(std::clamp(knobs.at(i).toDouble(), double(SNURRA_EQ_KILL), 6.0));
		}
		const QJsonArray stems = in.value(QLatin1String("stems")).toArray();
		for (int i = 0; i < std::min<int>(16, int(stems.size())); ++i) state.stem_levels << float(std::clamp(stems.at(i).toDouble(1), 0.0, 1.0));
		const QJsonArray points = in.value(QLatin1String("envelope")).toArray();
		for (int i = 0; i < std::min<int>(MOST_POINTS, int(points.size())); ++i) {
			const QJsonArray point = points.at(i).toArray();
			const qint64 at = qint64(std::clamp(point.at(0).toDouble(), 0.0, MOST_US));
			/* In order, as whatever plays it takes for given. */
			if (!state.envelope.isEmpty() && at < state.envelope.last().first) continue;
			state.envelope << qMakePair(at, float(std::clamp(point.at(1).toDouble(1), 0.0, 1.0)));
		}
		const QJsonObject curves = in.value(QLatin1String("automation")).toObject();
		for (int curve = 0; curve < SNURRA_AUTOMATIONS; ++curve) {
			const QJsonArray drawn = curves.value(QLatin1String(CURVE_NAMES[curve])).toArray();
			const bool in_db = snurra_automation_in_db(curve);
			for (int i = 0; i < std::min<int>(64, int(drawn.size())); ++i) {
				const QJsonArray point = drawn.at(i).toArray();
				const qint64 at = qint64(std::clamp(point.at(0).toDouble(), 0.0, MOST_US));
				if (!state.automation[curve].isEmpty() && at < state.automation[curve].last().first) continue;
				const QJsonValue said = point.at(1);
				float value = 0;
				if (said.toString() == QLatin1String("kill") && in_db) value = SNURRA_EQ_KILL;
				else if (in_db) value = float(std::clamp(said.toDouble(0), -24.0, 6.0));
				else value = snurra_automation_bounded(curve, float(said.toDouble(double(snurra_automation_neutral(curve)))));
				state.automation[curve] << qMakePair(at, value);
			}
		}
		for (const QJsonValue &one : in.value(QLatin1String("chapters")).toArray())
			state.chapters << qMakePair(qint64(std::clamp(one.toArray().at(0).toDouble(), 0.0, MOST_US)), one.toArray().at(1).toString());
		state.position_us = std::max<qint64>(0, state.from_us + state.offset_us);
		state.sampled_at_us = snurra_clock_us();
		state.controls = false;
		states.push_back(std::move(state));
	}
	return true;
}

}

bool snurra_is_set(const QString &path) { return path.endsWith(QLatin1String(".snurraset"), Qt::CaseInsensitive); }

bool snurra_write_set(const QString &path, const std::vector<snurra_tile_state> &states, const snurra_master_settings &master, QString *error,
                      const snurra_set_markers *markers, const snurra_set_lanes *lanes) {
	const QDir beside = QFileInfo(path).absoluteDir();
	QJsonArray tracks;
	for (const snurra_tile_state &state : states) tracks << written(state, beside);
	QJsonObject all{ { "snurra_set", FORMAT }, { "tracks", tracks },
		                   { "master", QJsonObject{ { "level", double(master.level) }, { "eq", floats(master.eq.part, 3) }, { "shape", QJsonObject{ { "splits", int(master.eq.splits) }, { "db", floats(master.eq.db, SNURRA_EQ_BANDS) } } }, { "limiter", master.limiter } } } };
	/* Its markers, where it has any: none is no key, as every value at its
	 * default is left out. */
	if (markers && !markers->isEmpty()) {
		QJsonArray named;
		for (const auto &[at, name] : *markers) named << QJsonArray{ at, name };
		all["markers"] = named;
	}
	/* Its lanes' heights and folds, only where a hand changed them: a lane
	 * as usual is no entry, and none no key. */
	if (lanes) {
		QJsonArray looks;
		for (const snurra_set_lane &one : *lanes) {
			if (one.height <= 0 && !one.folded) continue;
			QJsonObject look{ { "lane", one.row } };
			if (one.height > 0) look["height"] = one.height;
			if (one.folded) look["folded"] = true;
			looks << look;
		}
		if (!looks.isEmpty()) all["lanes"] = looks;
	}
	const QByteArray bytes = QJsonDocument(all).toJson();
	/* Whole or not at all, so a full disk leaves the one before. What
	 * Android hands out for a place is no path, and is written as it is. */
	auto wrong = [&](const QString &why) {
		qCWarning(set_file_log, "the set of %zu tracks could not be written to %s: %s", states.size(), qUtf8Printable(path), qUtf8Printable(why));
		if (error) *error = why;
		return false;
	};
	if (path.startsWith(QLatin1String("content:"))) {
		/* By qtkit's, which opens a name with brackets in it and
		 * empties a longer file written over: Qt's left its old end. */
		QFile out(path);
		if (!qtkit_open_picked(out, QIODevice::WriteOnly) || out.write(bytes) != bytes.size()) return wrong(out.errorString());
	} else {
		QSaveFile out(path);
		if (!out.open(QIODevice::WriteOnly) || out.write(bytes) != bytes.size() || !out.commit()) return wrong(out.errorString());
	}
	qCInfo(set_file_log, "a set of %zu tracks written to %s", states.size(), qUtf8Printable(path));
	return true;
}

bool snurra_read_set(const QString &path, std::vector<snurra_tile_state> &states, snurra_master_settings &master, QStringList *missing, QString *error,
                     snurra_set_markers *markers, snurra_set_lanes *lanes) {
	states.clear();
	if (markers) markers->clear();
	if (lanes) lanes->clear();
	auto wrong = [&](const QString &why) {
		qCWarning(set_file_log, "%s is not opened as a set: %s", qUtf8Printable(path), qUtf8Printable(why));
		if (error) *error = why;
		states.clear();
		return false;
	};
	/* As picked, which Android's dialog may have named "set (1).snurraset":
	 * Qt opened no such name. Read until there is no more, as a file in a
	 * cloud says no size. */
	QFile file(path);
	if (!qtkit_open_picked(file, QIODevice::ReadOnly)) return wrong(file.errorString());
	QByteArray bytes;
	while (bytes.size() <= MOST_BYTES) {
		const QByteArray piece = file.read(MOST_BYTES + 1 - bytes.size());
		if (piece.isEmpty()) break;
		bytes += piece;
	}
	if (bytes.size() > MOST_BYTES) return wrong(said("it is too large to be one"));
	const QJsonObject all = QJsonDocument::fromJson(bytes).object();
	const int format = all.value(QLatin1String("snurra_set")).toInt();
	if (format < 1) return wrong(said("it is not a set of snurra's"));
	if (format > FORMAT) return wrong(said("it is from a newer snurra"));
	int count = 0;
	QStringList gone;
	if (!read_tracks(all.value(QLatin1String("tracks")).toArray(), QFileInfo(path).absoluteDir(), states, count, 0, &gone) || states.empty())
		return wrong(said("what it holds cannot be read"));
	gone.removeDuplicates();
	for (const QString &one : std::as_const(gone)) qCWarning(set_file_log, "%s of the set %s is not there", qUtf8Printable(one), qUtf8Printable(path));
	if (missing) *missing = gone;
	const QJsonObject out = all.value(QLatin1String("master")).toObject();
	master = {};
	master.level = float(number(out, "level", 1, 0, 1));
	const QJsonArray db = out.value(QLatin1String("eq")).toArray();
	for (int i = 0; i < 3; ++i) master.eq.part[i] = float(std::clamp(db.at(i).toDouble(), double(SNURRA_EQ_KILL), 6.0));
	/* The line drawn, in sets since 2026-12-18; before, its three knobs. */
	if (const QJsonObject shape = out.value(QLatin1String("shape")).toObject(); !shape.isEmpty()) {
		master.eq.splits = quint16((quint16(number(shape, "splits", snurra_eq::THREE, 0, 65535)) | snurra_eq::THREE) & snurra_eq::TWELVE);
		const QJsonArray bands = shape.value(QLatin1String("db")).toArray();
		for (int i = 0; i < SNURRA_EQ_BANDS; ++i) master.eq.db[i] = float(std::clamp(bands.at(i).toDouble(), double(SNURRA_EQ_KILL), 6.0));
	}
	master.limiter = out.value(QLatin1String("limiter")).toBool(true);
	if (markers) {
		const QJsonArray named = all.value(QLatin1String("markers")).toArray();
		for (int i = 0; i < std::min<int>(MOST_POINTS, int(named.size())); ++i) {
			const QJsonArray one = named.at(i).toArray();
			if (one.size() < 2 || !one.at(0).isDouble()) continue;
			*markers << qMakePair(qint64(std::clamp(one.at(0).toDouble(), 0.0, MOST_US)), one.at(1).toString().left(200));
		}
		std::stable_sort(markers->begin(), markers->end(), [](const auto &a, const auto &b) { return a.first < b.first; });
	}
	if (lanes)
		for (const QJsonValue &value : all.value(QLatin1String("lanes")).toArray()) {
			const QJsonObject look = value.toObject();
			if (!look.value(QLatin1String("lane")).isDouble() || lanes->size() >= MOST_TRACKS) continue;
			snurra_set_lane one;
			one.row = int(number(look, "lane", 0, 0, MOST_TRACKS));
			/* Past any screen is no height a hand made: as usual. */
			one.height = int(number(look, "height", 0, 0, 4000));
			one.folded = look.value(QLatin1String("folded")).toBool();
			if (one.height > 0 || one.folded) *lanes << one;
		}
	return true;
}

QString snurra_ask_set_file(QWidget *parent, const QString &named) {
	QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
	const QString key = QStringLiteral("sets/folder");
	QString folder = kept.value(key).toString();
	if (folder.isEmpty() || !QFileInfo(folder).isDir()) folder = snurra_music_folder();
	QString path = snurra_save_file_name(parent, said("Save the set"), QDir(folder).filePath(named + QStringLiteral(".snurraset")), said("snurra's sets (*.snurraset)"));
	if (path.isEmpty() || path.startsWith(QLatin1String("content:"))) return path;
	if (!snurra_is_set(path)) path += QStringLiteral(".snurraset");
	kept.setValue(key, QFileInfo(path).absolutePath());
	return path;
}
