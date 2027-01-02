#include "snurra/separate.h"
#include "snurra/notes.h"
#include "snurra/beats.h"
#include "snurra/stem_sum.h"
#include "snurra/lyrics.h"

#include "snurra/beside.h"
#include "snurra/bytes_input.h"

#include <QByteArrayList>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QLoggingCategory>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QPointer>
#include <QProcess>
#include <QRandomGenerator>
#include <QSet>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QScopeGuard>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QThread>
#include <QThreadPool>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <vector>

#include <sys/resource.h>
#include <sys/stat.h>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
}

Q_LOGGING_CATEGORY(separate_log, "snurra.stems", QtInfoMsg)

namespace {
/* What Demucs makes, in the order a stem file holds them (Native
 * Instruments' order, sec 3e). */
const char *const STEMS[] = { "drums", "bass", "other", "vocals" };

QString cache_dir() {
	QString dir = qEnvironmentVariable("SNURRA_CACHE");
	if (dir.isEmpty()) dir = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/snurra");
	return dir + QStringLiteral("/stems");
}

QString av_said(int code) {
	char text[AV_ERROR_MAX_STRING_SIZE] = {};
	av_strerror(code, text, sizeof text);
	return QString::fromUtf8(text);
}
}

snurra_separation::snurra_separation(QObject *parent) : QObject(parent) {}

snurra_separation::~snurra_separation() {
	cancel();
}

QString snurra_separation::program() {
	const QString given = qEnvironmentVariable("SNURRA_DEMUCS");
	if (!given.isEmpty()) return QFileInfo(given).isExecutable() ? given : QString();
	QString found = QStandardPaths::findExecutable(QStringLiteral("demucs"));
	/* pip install --user puts it here, which a desktop's menu does not
	 * always have on the path. */
	if (found.isEmpty())
		found = QStandardPaths::findExecutable(QStringLiteral("demucs"), { QDir::homePath() + QStringLiteral("/.local/bin") });
	return found;
}

namespace {
/* A temporary file's name is the stem file's and this, 18 bytes: '.', 12
 * hex, ".part". */
constexpr int PART_SUFFIX_BYTES = 18;
/* The longest file name the filesystems a stick or a share has allow, in
 * bytes (ext4, NFS; FAT and SMB count UTF-16 units, never more). */
constexpr int NAME_MOST_BYTES = 255;

/* The stem file's name for a track: <its name>.stem.mka, where that with
 * a temporary suffix fits a file name; else its name cut short, by bytes
 * on a character's edge, and 8 hex of a hash of the whole of it, so two
 * long names alike to the cut keep one each. */
QString stem_file_name(const QFileInfo &track) {
	const QString base = track.completeBaseName();
	const QByteArray bytes = QFile::encodeName(base);
	const QLatin1String end(".stem.mka");
	constexpr int most = NAME_MOST_BYTES - 9 - PART_SUFFIX_BYTES;
	if (bytes.size() <= most) return base + end;
	int keep = most - 9;   /* '~' and 8 hex */
	while (keep > 0 && (uchar(bytes.at(keep)) & 0xC0) == 0x80) --keep;
	const QByteArray hash = QCryptographicHash::hash(bytes, QCryptographicHash::Sha1).toHex().left(8);
	return QFile::decodeName(bytes.left(keep)) + QLatin1Char('~') + QString::fromLatin1(hash) + end;
}
}

QString snurra_separation::kept_file(const QString &path) {
	/* Named for the track, so a lane's title says whose stem it is. */
	return cache_dir() + QLatin1Char('/') + snurra_track_key(path) + QLatin1Char('/') + stem_file_name(QFileInfo(path));
}

QString snurra_separation::beside_file(const QString &path) {
	/* A folder each by the whole file name, as the cache's by its key: a
	 * song.mp3 and a song.flac side by side keep a stem file each, and
	 * each is still named song.stem.mka, so a lane's title is "song". */
	const QFileInfo info(path);
	return info.absolutePath() + QLatin1Char('/') + QLatin1String(SNURRA_STEMS_BESIDE_NAME) + QLatin1Char('/') + info.fileName() + QLatin1Char('/')
	       + stem_file_name(info);
}

std::function<void()> snurra_stems_keeping_hook;

/* What Demucs made, being written off the separation's thread: given by
 * it, then filled in by the writer. */
struct snurra_stems_keeping {
	QString path;
	QStringList stems, names;
	QMap<QString, QString> tags;
	bool beside = true;   /* scan/beside, read on the separation's thread */
	std::unique_ptr<QTemporaryDir> work;   /* Demucs's, removed when written */
	QObject *relay = nullptr;   /* on the separation's thread, to come back by */
	QPointer<snurra_separation> owner;   /* read on that thread only */
	bool kept = false;
	QString to, why;
	static void come_back(const std::shared_ptr<snurra_stems_keeping> &job);
};

namespace {
/* The stems' own version, as each value worked out has one (beats.cpp):
 * raised when Demucs's model or how its stems are kept changes, so
 * older ones are made again. In the cache kept in a file of a few bytes
 * beside them, stems made before it had one being version 1; beside the
 * track in the file's own tags, as its track's stamp is. */
constexpr int STEMS_VERSION = 1;
const char *const TAG_VERSION = "SNURRA_STEMS_VERSION";
/* "<size> <time in ms> <mark>" of the track the stems were made of. */
const char *const TAG_OF = "SNURRA_STEMS_OF";
/* What the stems are to be turned up by as they are read, having been kept
 * down together so that the loudest fits (source.cpp); there, if only as
 * 1, in every file whose stems were seen to add up to their track. */
const char *const TAG_LEVEL = "SNURRA_STEMS_LEVEL";

QString version_file(const QString &stems) { return stems + QStringLiteral(".version"); }

/* The track's first and last 64 KiB with its size, hashed: what is still
 * the same of a track copied, where its time is not -- cp without -p, a
 * FAT stick's two-second times. */
QString content_mark(const QString &path) {
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly)) return QString();
	constexpr qint64 PART = 64 * 1024;
	QCryptographicHash hash(QCryptographicHash::Sha1);
	hash.addData(QByteArray::number(file.size()));
	hash.addData(file.read(PART));
	if (file.size() > PART && file.seek(qMax(PART, file.size() - PART))) hash.addData(file.read(PART));
	return QString::fromLatin1(hash.result().toHex().left(16));
}

QString stamp_of(const QString &path) {
	const QFileInfo info(path);
	return QStringLiteral("%1 %2 %3").arg(info.size()).arg(info.lastModified().toMSecsSinceEpoch()).arg(content_mark(path));
}

constexpr qint64 SOUND_BYTES = SNURRA_SOUND_KEY_BYTES;

struct sound_t {
	QString key;
	double length = -1;   /* seconds, as far as its packets go (real_length); below 0 where not known */
};

/* By the name, as snurra_stem_names knows one: their mix is the sound
 * played by default, where a track's is the one snurra_mux_stems copies. */
bool named_as_stems(const QString &file) {
	const QString name = QFileInfo(file).fileName().toLower();
	return name.endsWith(QLatin1String(".stem.mka")) || name.endsWith(QLatin1String(".stem.mp4")) || name.endsWith(QLatin1String(".stem.m4a"));
}

/* The same recording at both ends: their lengths within 2 s, or 2 %, of
 * each other, where both say one -- so a track cut from another without
 * a new encode, the same at its start, does not take its stems. */
bool lengths_agree(double one, double other) {
	if (one <= 0 || other <= 0) return true;
	return std::abs(one - other) <= std::max(2.0, 0.02 * std::max(one, other));
}

/* How long `stream` really goes, in seconds: by its packets' own times
 * at the file's end, not the length its header says -- FFmpeg's FLAC
 * muxer, cutting with -c copy, leaves STREAMINFO saying the whole. Read
 * from SOUND_BYTES before the file's end by bytes where the format can
 * seek so, else from 3 s before the end said; below 0 where neither
 * reaches the end within a few times SOUND_BYTES. An MP3 come to by bytes
 * does not know its time, and FFmpeg counts on from what was read before:
 * every whole one ended at some 11 s, 256 KB from its start, and did not
 * match its own stems (2027-01-01). Such a format is come to by time; one
 * cut with its old header left in it is then taken for whole. */
double real_length(AVFormatContext *format, int stream, double said) {
	AVPacket *packet = av_packet_alloc();
	if (!packet) return -1;
	double end = -1;
	const AVRational base = format->streams[stream]->time_base;
	auto read_to_end = [&] {
		qint64 read = 0;
		double reached = -1;
		while (av_read_frame(format, packet) >= 0) {
			read += packet->size;
			if (packet->stream_index == stream) {
				const int64_t from = packet->pts != AV_NOPTS_VALUE ? packet->pts : packet->dts;
				if (from != AV_NOPTS_VALUE) reached = std::max(reached, (from + std::max<int64_t>(0, packet->duration)) * av_q2d(base));
			}
			av_packet_unref(packet);
			if (read > 8 * SOUND_BYTES) return -1.0;   /* not near its end after all */
		}
		return reached;
	};
	const int64_t size = format->pb ? avio_size(format->pb) : -1;
	static const QByteArrayList timeless{ "mp3", "aac", "ac3", "eac3", "dts" };   /* their packets say no time */
	if (size > 0 && !(format->iformat->flags & AVFMT_NO_BYTE_SEEK) && !timeless.contains(format->iformat->name)
	    && av_seek_frame(format, stream, std::max<int64_t>(0, size - SOUND_BYTES), AVSEEK_FLAG_BYTE) >= 0)
		end = read_to_end();
	if (end < 0 && said > 0) {
		const int64_t at = int64_t((said - 3) * AV_TIME_BASE);
		if (at <= 0 || avformat_seek_file(format, -1, INT64_MIN, at, at, 0) >= 0) end = read_to_end();
	}
	av_packet_free(&packet);
	return end;
}

sound_t read_sound(const QString &file) {
	sound_t made;
	AVFormatContext *format = nullptr;
	if (const int code = snurra_avformat_open(&format, file); code < 0) {
		qCDebug(separate_log, "%s: not opened for its sound: %s", qUtf8Printable(file), qUtf8Printable(av_said(code)));
		return made;
	}
	auto done = qScopeGuard([&] { avformat_close_input(&format); });
	if (const int code = avformat_find_stream_info(format, nullptr); code < 0) {
		qCDebug(separate_log, "%s: no streams found for its sound: %s", qUtf8Printable(file), qUtf8Printable(av_said(code)));
		return made;
	}
	int stream = -1;
	if (named_as_stems(file)) {
		for (unsigned i = 0; i < format->nb_streams && stream < 0; ++i)
			if (format->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_AUDIO && (format->streams[i]->disposition & AV_DISPOSITION_DEFAULT)) stream = int(i);
	}
	if (stream < 0) stream = av_find_best_stream(format, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
	if (stream < 0) {
		qCDebug(separate_log, "%s: no sound in it to key", qUtf8Printable(file));
		return made;
	}
	made.key = snurra_sound_key(format, stream);
	if (made.key.isEmpty()) {
		qCDebug(separate_log, "%s: no packets of its sound read to key", qUtf8Printable(file));
		return made;
	}
	const double said_length = format->duration != AV_NOPTS_VALUE ? double(format->duration) / AV_TIME_BASE : -1;
	made.length = real_length(format, stream, said_length);
	if (made.length < 0) {
		qCDebug(separate_log, "%s: its sound's end not read; the length its header says taken, %.1f s", qUtf8Printable(file), said_length);
		made.length = said_length;
	} else if (said_length > 0 && !lengths_agree(made.length, said_length)) {
		qCInfo(separate_log, "%s: its sound ends at %.1f s where its header says %.1f s (cut without a new header?)", qUtf8Printable(file),
		       made.length, said_length);
	}
	return made;
}

/* read_sound()'s answers, by path, size and time: each file read once
 * while snurra runs, however often it is asked of. */
struct sound_kept_t {
	qint64 size, time;
	sound_t sound;
};
std::mutex sounds_lock;
QHash<QString, sound_kept_t> &sounds() {
	static QHash<QString, sound_kept_t> kept;
	return kept;
}

sound_t sound_of(const QString &file) {
	const QFileInfo info(file);
	if (!info.isFile()) return {};
	const qint64 size = info.size(), time = info.lastModified().toMSecsSinceEpoch();
	{
		std::lock_guard<std::mutex> hold(sounds_lock);
		const auto found = sounds().constFind(file);
		if (found != sounds().constEnd() && found->size == size && found->time == time) return found->sound;
	}
	const sound_t sound = read_sound(file);
	std::lock_guard<std::mutex> hold(sounds_lock);
	if (sounds().size() > 20000) sounds().clear();
	sounds().insert(file, sound_kept_t{ size, time, sound });
	return sound;
}


/* How far a stem file's sound really goes, in seconds, by its packets'
 * own times near its end -- not the length its header says, which a copy
 * cut short keeps whole. The shortest of its tracks; below 0 where it
 * could not be read there. */
double reach_of(AVFormatContext *format, double said) {
	const int64_t at = int64_t((said - 3) * AV_TIME_BASE);
	if (at > 0 && avformat_seek_file(format, -1, INT64_MIN, at, at, 0) < 0) return -1;
	std::vector<double> ends(format->nb_streams, -1);
	AVPacket *packet = av_packet_alloc();
	if (!packet) return -1;
	while (av_read_frame(format, packet) >= 0) {
		const AVStream *in = format->streams[packet->stream_index];
		const int64_t from = packet->pts != AV_NOPTS_VALUE ? packet->pts : packet->dts;
		if (from != AV_NOPTS_VALUE)
			ends[size_t(packet->stream_index)] =
			        std::max(ends[size_t(packet->stream_index)], (from + std::max<int64_t>(0, packet->duration)) * av_q2d(in->time_base));
		av_packet_unref(packet);
	}
	av_packet_free(&packet);
	double reach = -1;
	for (unsigned i = 0; i < format->nb_streams; ++i) {
		if (format->streams[i]->codecpar->codec_type != AVMEDIA_TYPE_AUDIO) continue;
		reach = reach < 0 ? ends[i] : std::min(reach, ends[i]);
	}
	return reach;
}

/* A track's length in seconds, as its file says it; below 0 where it
 * does not. */
double length_of(const QString &path) {
	AVFormatContext *format = nullptr;
	if (snurra_avformat_open(&format, path) < 0) return -1;
	if (format->duration == AV_NOPTS_VALUE) avformat_find_stream_info(format, nullptr);
	const double length = format->duration != AV_NOPTS_VALUE ? double(format->duration) / AV_TIME_BASE : -1;
	avformat_close_input(&format);
	return length;
}

/* Whether a stems file beside `path` is of it as it is now: its version,
 * and the track's size and its time -- or, the time changed, its mark --
 * and its sound as long as it says it is, so a copy cut short is not used.
 * Kept by both files' sizes and times, so a menu over a hundred tracks
 * opens each stem file once. */
struct verdict_t {
	qint64 stems_size, stems_time, track_size, track_time;
	bool fresh;
};
std::mutex verdicts_lock;
QHash<QString, verdict_t> &verdicts() {
	static QHash<QString, verdict_t> kept;
	return kept;
}

bool beside_is_of(const QString &stems, const QString &path) {
	const QFileInfo made(stems), track(path);
	const qint64 stems_time = made.lastModified().toMSecsSinceEpoch(), track_time = track.lastModified().toMSecsSinceEpoch();
	{
		std::lock_guard<std::mutex> hold(verdicts_lock);
		const auto found = verdicts().constFind(stems);
		if (found != verdicts().constEnd() && found->stems_size == made.size() && found->stems_time == stems_time
		    && found->track_size == track.size() && found->track_time == track_time)
			return found->fresh;
	}
	bool fresh = false;
	AVFormatContext *format = nullptr;
	if (snurra_avformat_open(&format, stems) < 0) {
		qCWarning(separate_log, "%s: the stems beside the track could not be opened, and are made again when asked", qUtf8Printable(stems));
	} else {
		const AVDictionaryEntry *version = av_dict_get(format->metadata, TAG_VERSION, nullptr, 0);
		const AVDictionaryEntry *of = av_dict_get(format->metadata, TAG_OF, nullptr, 0);
		const QStringList said = of ? QString::fromUtf8(of->value).split(QLatin1Char(' ')) : QStringList();
		/* The file changed, its sound perhaps not: retagged. */
		auto same_sound = [&] {
			const sound_t mine = sound_of(path), theirs = sound_of(stems);
			return !mine.key.isEmpty() && mine.key == theirs.key && lengths_agree(mine.length, theirs.length);
		};
		if (!version || QByteArray(version->value).toInt() != STEMS_VERSION) {
			qCInfo(separate_log, "%s: stems of another version (%s), made again when asked", qUtf8Printable(stems), version ? version->value : "none");
		} else if (said.size() == 3 && said[0].toLongLong() == track.size() && said[1].toLongLong() == track_time) {
			fresh = true;
		} else if (said.size() == 3 && said[0].toLongLong() == track.size() && said[2] == content_mark(path)) {
			qCInfo(separate_log, "%s: stems of the same track with another time, copied", qUtf8Printable(stems));
			fresh = true;
		} else if (same_sound()) {
			qCInfo(separate_log, "%s: stems of a track since changed (%s, it is %lld bytes now) but of the same sound, retagged: used",
			       qUtf8Printable(stems), of ? of->value : "none said", track.size());
			fresh = true;
		} else {
			qCInfo(separate_log, "%s: stems of a track since changed (%s, it is %lld bytes now), made again when asked", qUtf8Printable(stems),
			       of ? of->value : "none said", track.size());
		}
		if (fresh) {
			/* As long as the track: the length the stem file's header
			 * says, which is its mix's as muxed and which a copy cut short
			 * keeps; failing that the track's own, which FFmpeg only
			 * estimates for some MP3s. */
			const double length = format->duration != AV_NOPTS_VALUE ? double(format->duration) / AV_TIME_BASE : length_of(path);
			const double reach = length > 0 ? reach_of(format, length) : -1;
			if (length > 0 && reach < length - 1) {
				qCWarning(separate_log, "%s: stems of %.1f s that end at %.1f s, cut short (a copy not finished?): made again when asked",
				          qUtf8Printable(stems), length, reach);
				fresh = false;
			} else if (length <= 0) {
				qCDebug(separate_log, "%s: no length said, the stems' end not checked", qUtf8Printable(stems));
			}
		}
		avformat_close_input(&format);
	}
	std::lock_guard<std::mutex> hold(verdicts_lock);
	if (verdicts().size() > 4000) verdicts().clear();
	verdicts().insert(stems, verdict_t{ made.size(), stems_time, track.size(), track_time, fresh });
	return fresh;
}

/* A stem file in the cache of the version written now: its version file
 * says so, or there is none (made before it had one, version 1). */
bool cache_is_current(const QString &file) {
	QFile version(version_file(file));
	return !version.open(QIODevice::ReadOnly) || version.read(16).trimmed().toInt() == STEMS_VERSION;
}

/*
 * What a stem file of the cache is of, written beside it as `.of`: a line
 * of this file's own version, the track's path where it is known, its
 * sound's key and its length. The cache is snurra's own, so a file beside
 * costs nobody anything (beside the music the stem file's own tags say
 * it, project.md sec 3e). Stems made before it was written have none, and
 * are given one the first time the cache is looked through, their sound
 * read from their mix -- once.
 */
QString of_file(const QString &stems) { return stems + QStringLiteral(".of"); }

struct entry_t {
	QString file, source, sound;
	double length = -1;
	qint64 bytes = 0;
};

bool read_of(const QString &stems, entry_t &into) {
	QFile file(of_file(stems));
	if (!file.open(QIODevice::ReadOnly)) return false;
	const QStringList lines = QString::fromUtf8(file.read(64 * 1024)).split(QLatin1Char('\n'));
	if (lines.size() < 4 || lines[0] != QLatin1String("1") || lines[2].isEmpty()) {
		qCInfo(separate_log, "%s: what it says it is of could not be read, and is read from its sound again", qUtf8Printable(file.fileName()));
		return false;
	}
	into.source = lines[1];
	into.sound = lines[2];
	into.length = lines[3].toDouble();
	return true;
}

void write_of(const QString &stems, const QString &source, const QString &sound, double length) {
	QSaveFile file(of_file(stems));
	const QByteArray said = "1\n" + source.toUtf8() + '\n' + sound.toLatin1() + '\n' + QByteArray::number(length, 'f', 3) + '\n';
	if (!file.open(QIODevice::WriteOnly) || file.write(said) != said.size() || !file.commit())
		qCWarning(separate_log, "%s: what it is of not written down: %s", qUtf8Printable(file.fileName()), qUtf8Printable(file.errorString()));
}

/* A folder of the cache's stems is named by snurra_track_key: 16 hex. */
bool a_key(const QString &name) {
	static const QRegularExpression key(QStringLiteral("^[0-9a-f]{16}$"));
	return key.match(name).hasMatch();
}

/* The cache's stem files, by their folders' names alone; nothing opened. */
QStringList cached_files() {
	QStringList files;
	const QDir root(cache_dir());
	for (const QString &folder : root.entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden)) {
		if (!a_key(folder)) continue;
		const QDir in(root.filePath(folder));
		for (const QString &name : in.entryList({ QStringLiteral("*.stem.mka") }, QDir::Files | QDir::Hidden)) files << in.filePath(name);
	}
	return files;
}

qint64 bytes_of(const QString &stems) {
	qint64 bytes = 0;
	for (const QString &one : { stems, version_file(stems), of_file(stems) }) {
		const QFileInfo info(one);
		if (info.isFile()) bytes += info.size();
	}
	return bytes;
}

/* The cache's stem files with what each is of, for kept() to find one by
 * its sound: made the first time it is wanted, and again when the cache's
 * own folder has changed (another snurra wrote into it); kept up to date
 * by this one's writes and removals. */
std::mutex index_lock;
struct index_t {
	bool made = false;
	QString root;
	QDateTime changed;
	std::vector<entry_t> entries;
};
index_t &index() {
	static index_t kept;
	return kept;
}

entry_t entry_of(const QString &stems) {
	entry_t entry;
	entry.file = stems;
	if (!read_of(stems, entry)) {
		const sound_t sound = sound_of(stems);
		entry.sound = sound.key;
		entry.length = sound.length;
		if (!sound.key.isEmpty()) {
			write_of(stems, QString(), sound.key, sound.length);
			qCInfo(separate_log, "%s: made before its track was written down; its sound read from its mix and written down", qUtf8Printable(stems));
		} else {
			qCWarning(separate_log, "%s: no sound could be read from its mix", qUtf8Printable(stems));
		}
	}
	entry.bytes = bytes_of(stems);
	return entry;
}

/* With index_lock held. */
void make_index(bool again) {
	index_t &kept = index();
	const QString root = cache_dir();
	const QDateTime changed = QFileInfo(root).lastModified();
	if (kept.made && !again && root == kept.root && changed == kept.changed) return;
	QElapsedTimer took;
	took.start();
	kept.entries.clear();
	for (const QString &file : cached_files()) kept.entries.push_back(entry_of(file));
	kept.made = true;
	kept.root = root;
	kept.changed = changed;
	qCDebug(separate_log, "the cache's %d stem files looked through in %lld ms", int(kept.entries.size()), took.elapsed());
}

/* `path`'s stems in the cache by its sound, where its own key finds none:
 * a track moved, renamed or retagged keeps the stems made of it. */
QString by_sound(const QString &path) {
	{
		std::lock_guard<std::mutex> hold(index_lock);
		make_index(false);
		if (index().entries.empty()) return QString();
	}
	const sound_t sound = sound_of(path);
	if (sound.key.isEmpty()) return QString();
	std::lock_guard<std::mutex> hold(index_lock);
	for (entry_t &entry : index().entries) {
		if (entry.sound != sound.key) continue;
		if (!lengths_agree(entry.length, sound.length)) {
			/* Written down by a snurra that took an MP3's end for 11 s
			 * (real_length): the stems themselves asked, before they are
			 * refused. */
			const double theirs = sound_of(entry.file).length;
			if (theirs > 0 && lengths_agree(theirs, sound.length)) {
				qCInfo(separate_log, "%s: said to be %.1f s long and is %.1f s: written down anew", qUtf8Printable(entry.file), entry.length, theirs);
				entry.length = theirs;
				write_of(entry.file, entry.source, entry.sound, entry.length);
			}
		}
		if (!lengths_agree(entry.length, sound.length)) {
			qCInfo(separate_log, "%s: stems of the same start as %s but %.1f s long, where it is %.1f s: not taken", qUtf8Printable(entry.file),
			       qUtf8Printable(path), entry.length, sound.length);
			continue;
		}
		if (!QFileInfo::exists(entry.file) || !cache_is_current(entry.file)) continue;
		qCInfo(separate_log, "%s: its stems found in the cache by its sound, made of %s (moved, renamed or retagged)", qUtf8Printable(path),
		       entry.source.isEmpty() ? "a track not written down" : qUtf8Printable(entry.source));
		/* Where it was is gone: here it is now, for the next look and for
		 * what is removed at a press. */
		if (entry.source.isEmpty() || !QFileInfo(entry.source).isFile()) {
			entry.source = path;
			write_of(entry.file, path, entry.sound, entry.length);
		}
		return entry.file;
	}
	return QString();
}

/* What `stems` of the cache is of written down as `tune`, in the index too:
 * where its track went, so the next look is a stat. */
void note_source(const QString &stems, const QString &tune) {
	std::lock_guard<std::mutex> hold(index_lock);
	for (entry_t &entry : index().entries)
		if (entry.file == stems) {
			entry.source = tune;
			write_of(entry.file, tune, entry.sound, entry.length);
		}
}

/* A stem file of the cache: in a key's folder right under it. */
bool in_cache(const QString &file) {
	const QFileInfo info(file);
	const QString folder = info.absolutePath();
	return QFileInfo(folder).path() == QDir(cache_dir()).absolutePath() && a_key(QFileInfo(folder).fileName())
	       && info.fileName().endsWith(QLatin1String(".stem.mka"));
}

/* A stem file beside the music: .snurra-stems/<its track's name>/<name>.stem.mka. */
bool in_beside(const QString &file) {
	const QFileInfo info(file);
	return info.fileName().endsWith(QLatin1String(".stem.mka"))
	       && QFileInfo(QFileInfo(info.absolutePath()).path()).fileName() == QLatin1String(SNURRA_STEMS_BESIDE_NAME);
}

/* Folders whose stems could not be written beside their tracks: said once
 * and left, as beside.h does for its own. */
std::mutex refused_lock;
QSet<QString> &refused() {
	static QSet<QString> folders;
	return folders;
}

/* What the system said, of an error that is about the folder rather than
 * this one track: it cannot be written, or is full. A file name too long,
 * or a file FFmpeg could not read, is no reason to leave the folder. */
bool about_the_folder(int error) {
	return error == EACCES || error == EROFS || error == ENOSPC || error == EDQUOT || error == EPERM;
}

/* Temporary files of a write that never ended -- snurra killed, a stick
 * pulled -- left more than an hour: removed, as they are of nobody now.
 * Only snurra's own names. Each folder once while snurra runs where it is
 * found, and every time one is written. */
constexpr qint64 PART_LEFT_MS = 3600 * 1000;
std::mutex swept_lock;
QSet<QString> &swept() {
	static QSet<QString> folders;
	return folders;
}

void sweep_parts(const QString &folder) {
	const QDateTime before = QDateTime::currentDateTime().addMSecs(-PART_LEFT_MS);
	const QFileInfoList left =
	        QDir(folder).entryInfoList({ QStringLiteral("*.stem.mka.part"), QStringLiteral("*.stem.mka.*.part") }, QDir::Files | QDir::Hidden);
	for (const QFileInfo &one : left) {
		if (one.lastModified() > before) continue;
		if (QFile::remove(one.filePath()))
			qCInfo(separate_log, "%s: left by a write of stems that never ended, %s ago: removed", qUtf8Printable(one.filePath()),
			       qUtf8Printable(QStringLiteral("%1 min").arg(one.lastModified().secsTo(QDateTime::currentDateTime()) / 60)));
		else
			qCWarning(separate_log, "%s: left by a write of stems that never ended, and not removed", qUtf8Printable(one.filePath()));
	}
}

/* `folder` and those above it made, as mkdir -p, the system's own reason
 * where it could not be. */
int make_folder(const QString &folder) {
	if (QFileInfo(folder).isDir()) return 0;
	const QString up = QFileInfo(folder).path();
	if (up != folder && !QFileInfo(up).isDir()) {
		if (const int error = make_folder(up)) return error;
	}
	if (::mkdir(QFile::encodeName(folder).constData(), 0777) == 0 || errno == EEXIST) return 0;
	return errno;
}

/* `stems` muxed under `path` into `to`, through a name of this write's own
 * in the same folder -- another snurra, or another machine on a share,
 * may be writing the same track's -- and renamed over it, so nothing reads
 * half a file. False with the reason in `why` and, where the system gave
 * one, its errno in `error`. */
bool keep_stems(const QString &path, const QStringList &stems, const QStringList &names, const QString &to,
                const QMap<QString, QString> &tags, bool beside, QString *why, int *error) {
	*error = 0;
	const QString folder = QFileInfo(to).path();
	if ((*error = make_folder(folder)) != 0) {
		*why = QStringLiteral("no folder %1: %2").arg(folder, QString::fromLocal8Bit(std::strerror(*error)));
		return false;
	}
	sweep_parts(folder);
	const QString part = to + QStringLiteral(".%1.part").arg(QRandomGenerator::global()->generate64() & 0xffffffffffffULL, 12, 16, QLatin1Char('0'));
	/* Nothing left of a failed try: on somebody's stick, not even the
	 * folders made for it, where they are empty. */
	auto leave = [&] {
		QFile::remove(part);
		QDir up(folder);
		if (up.rmdir(up.path()) && up.cdUp()) up.rmdir(up.path());
	};
	int code = 0;
	if (!snurra_mux_stems(path, stems, names, part, why, tags, &code)) {
		/* AVERROR(errno) is the errno negated; FFmpeg's own are far below. */
		if (code < 0 && code > -4096) *error = -code;
		leave();
		return false;
	}
	/* rename(2) puts it over an older one at once. */
	if (std::rename(QFile::encodeName(part).constData(), QFile::encodeName(to).constData()) == 0) return true;
	const int refused = errno;
	/* Another's write of the same that came first is as good as this
	 * one: kept, and this one dropped. */
	if (QFileInfo::exists(to) && (beside ? beside_is_of(to, path) : cache_is_current(to))) {
		qCInfo(separate_log, "%s: not renamed over (%s), and kept as it is, being of this track already", qUtf8Printable(to),
		       std::strerror(refused));
		QFile::remove(part);
		return true;
	}
	/* A filesystem that will not rename over a file -- some shares -- and
	 * the one there of something else: it goes first. */
	qCInfo(separate_log, "%s: not renamed over (%s); the stale one there removed first", qUtf8Printable(to), std::strerror(refused));
	QFile::remove(to);
	if (std::rename(QFile::encodeName(part).constData(), QFile::encodeName(to).constData()) == 0) return true;
	*error = errno;
	leave();
	*why = QStringLiteral("not renamed into %1: %2").arg(folder, QString::fromLocal8Bit(std::strerror(*error)));
	return false;
}

/* kept()'s answers, each until KEPT_CHECKED_MS after it was found. */
struct answer_t {
	QString kept;
	qint64 found_ms;
};
std::mutex answers_lock;
QHash<QString, answer_t> &answers() {
	static QHash<QString, answer_t> kept;
	return kept;
}
QElapsedTimer &answers_clock() {
	static QElapsedTimer clock = [] {
		QElapsedTimer started;
		started.start();
		return started;
	}();
	return clock;
}
std::atomic<int> looks{ 0 };
/* Counted up as answers are forgotten, so one found while its stems were
 * being written is not kept past them. */
std::atomic<int> forgotten{ 0 };

void forget_answer(const QString &path) {
	std::lock_guard<std::mutex> hold(answers_lock);
	++forgotten;
	answers().remove(path);
}

/* The files looked at for kept(). */
QString look_for_stems(const QString &path) {
	++looks;
	const QString beside = snurra_separation::beside_file(path);
	const QString folder = QFileInfo(beside).path();
	bool sweep;
	{
		std::lock_guard<std::mutex> hold(swept_lock);
		sweep = !swept().contains(folder);
		if (sweep) swept().insert(folder);
	}
	if (sweep) sweep_parts(folder);
	if (QFileInfo::exists(beside) && beside_is_of(beside, path)) return beside;
	QString file = snurra_separation::kept_file(path);
	if (!QFileInfo::exists(file)) {
		/* Kept before a long name was cut short (stem_file_name). */
		const QString whole = QFileInfo(file).path() + QLatin1Char('/') + QFileInfo(path).completeBaseName() + QStringLiteral(".stem.mka");
		if (whole == file || !QFileInfo::exists(whole)) return by_sound(path);
		file = whole;
	}
	if (!cache_is_current(file)) {
		qCInfo(separate_log, "%s: stems of an older version, made again when asked", qPrintable(file));
		return QString();
	}
	return file;
}
}

namespace {
QString refused_at(const QString &path) { return QStringLiteral("stems_refused/") + snurra_kept_key(path, -1); }
/* A stem file as it is now, so that one made over it is another. */
QString as_it_is(const QString &stems) {
	const QFileInfo info(stems);
	return QStringLiteral("%1 %2").arg(info.size()).arg(info.lastModified().toMSecsSinceEpoch());
}
}

void snurra_separation::refuse(const QString &path, bool wrong) {
	QSettings settings(snurra_kept_file(), QSettings::IniFormat);
	if (wrong) {
		const QString stems = kept(path);
		if (stems.isEmpty()) return;
		settings.setValue(refused_at(path), as_it_is(stems));
		qCInfo(separate_log, "%s: its stems in %s refused by a person: not used, and kept where they are", qUtf8Printable(path), qUtf8Printable(stems));
	} else {
		settings.remove(refused_at(path));
		qCInfo(separate_log, "%s: its stems, refused before, used again", qUtf8Printable(path));
	}
	forget_answer(path);
}

int snurra_separation::looked() {
	return looks.load();
}

QString snurra_separation::kept(const QString &path) {
	const qint64 now = answers_clock().elapsed();
	{
		std::lock_guard<std::mutex> hold(answers_lock);
		const auto found = answers().constFind(path);
		if (found != answers().constEnd() && now - found->found_ms < KEPT_CHECKED_MS) return found->kept;
	}
	const int before = forgotten.load();
	QString kept = look_for_stems(path);
	if (!kept.isEmpty())
		if (const QString refused = QSettings(snurra_kept_file(), QSettings::IniFormat).value(refused_at(path)).toString(); !refused.isEmpty() && refused == as_it_is(kept)) {
			qCDebug(separate_log, "%s: its stems in %s were refused: none given", qUtf8Printable(path), qUtf8Printable(kept));
			kept.clear();
		}
	std::lock_guard<std::mutex> hold(answers_lock);
	if (forgotten.load() != before) return kept;
	if (answers().size() > 4000) answers().clear();
	answers().insert(path, answer_t{ kept, answers_clock().elapsed() });
	return kept;
}

QString snurra_separation::sound_key(const QString &path) {
	return sound_of(path).key;
}

qint64 snurra_separation::cache_bytes(int *count) {
	const QStringList files = cached_files();
	qint64 bytes = 0;
	for (const QString &file : files) bytes += bytes_of(file);
	if (count) *count = int(files.size());
	return bytes;
}

QList<snurra_separation::cached_t> snurra_separation::cached() {
	std::lock_guard<std::mutex> hold(index_lock);
	make_index(true);
	QList<cached_t> all;
	for (const entry_t &entry : index().entries) all << cached_t{ entry.file, entry.source, entry.sound, entry.bytes };
	return all;
}

QList<snurra_separation::cached_t> snurra_separation::unanswered(const QStringList &tunes, const std::function<bool(int, int)> &going) {
	/* Those whose track is not where it was, or was never written down. */
	QList<cached_t> lost;
	for (const cached_t &one : cached())
		if (one.source.isEmpty() || !QFileInfo(one.source).isFile()) lost << one;
	if (lost.isEmpty()) {
		qCInfo(separate_log, "every stem file in the cache has its track where it was: none without a tune");
		return {};
	}
	/* Then each tune's sound, for those moved or renamed since. */
	QStringList every;
	QSet<QString> had;
	for (const QString &tune : tunes)
		if (!had.contains(tune)) {
			had.insert(tune);
			every << tune;
		}
	QHash<QString, QString> heard;   /* sound -> a tune of it */
	for (int i = 0; i < every.size(); ++i) {
		if (going && !going(i, int(every.size()))) {
			qCInfo(separate_log, "looking for stems no tune answers to: stopped at %d of %d tunes, nothing found", i, int(every.size()));
			return {};
		}
		const QString key = sound_of(every[i]).key;
		if (!key.isEmpty() && !heard.contains(key)) heard.insert(key, every[i]);
	}
	if (going) going(int(every.size()), int(every.size()));
	QList<cached_t> none;
	for (const cached_t &one : std::as_const(lost)) {
		const auto tune = one.sound.isEmpty() ? heard.constEnd() : heard.constFind(one.sound);
		if (tune == heard.constEnd()) {
			none << one;
			continue;
		}
		/* Moved: where it is now written down, so the next look is a stat. */
		qCInfo(separate_log, "%s: its track is not where it was (%s) but %s is of its sound: kept", qUtf8Printable(one.file),
		       one.source.isEmpty() ? "not written down" : qUtf8Printable(one.source), qUtf8Printable(*tune));
		note_source(one.file, *tune);
	}
	qint64 bytes = 0;
	for (const cached_t &one : std::as_const(none)) bytes += one.bytes;
	qCInfo(separate_log, "%d stem files of the cache, %lld bytes, have no tune of %d answering to them", int(none.size()), bytes, int(every.size()));
	return none;
}

qint64 snurra_separation::remove_cached(const QList<cached_t> &which, int *removed) {
	const QString root = QDir(cache_dir()).absolutePath();
	qint64 bytes = 0;
	int count = 0;
	QSet<QString> gone;
	for (const cached_t &one : which) {
		/* The cache's own and nothing else: a stem file in a key's folder
		 * right under it. Never one beside the music. */
		const QString folder = QFileInfo(one.file).absolutePath();
		if (!in_cache(one.file)) {
			qCWarning(separate_log, "%s: not a stem file of the cache (%s), and not removed", qUtf8Printable(one.file), qUtf8Printable(root));
			continue;
		}
		qint64 freed = 0;
		bool whole = true;
		for (const QString &name : { one.file, version_file(one.file), of_file(one.file) }) {
			const QFileInfo info(name);
			if (!info.exists()) continue;
			const qint64 size = info.size();
			if (QFile::remove(name)) {
				freed += size;
			} else {
				whole = false;
				qCWarning(separate_log, "%s: not removed", qUtf8Printable(name));
			}
		}
		/* Its folder with it, where nothing else is left in it. */
		QDir().rmdir(folder);
		bytes += freed;
		if (whole) {
			++count;
			gone.insert(one.file);
		}
		qCDebug(separate_log, "%s: removed from the cache, %lld bytes (its track %s)", qUtf8Printable(one.file), freed,
		        one.source.isEmpty() ? "not written down" : qUtf8Printable(one.source));
	}
	{
		std::lock_guard<std::mutex> hold(index_lock);
		auto &entries = index().entries;
		entries.erase(std::remove_if(entries.begin(), entries.end(), [&](const entry_t &one) { return gone.contains(one.file); }), entries.end());
	}
	{
		std::lock_guard<std::mutex> hold(answers_lock);
		++forgotten;
		answers().clear();
	}
	qCInfo(separate_log, "%d stem files removed from the cache, %lld bytes freed, of %d asked", count, bytes, int(which.size()));
	if (removed) *removed = count;
	return bytes;
}

qint64 snurra_separation::remove_all_cached(int *removed) {
	/* By the names alone: nothing opened, and a separation's work folder,
	 * not a key's, left as it is. */
	QList<cached_t> all;
	for (const QString &file : cached_files()) all << cached_t{ file, QString(), QString(), bytes_of(file) };
	qCInfo(separate_log, "all %d stem files of the cache to be removed, as asked", int(all.size()));
	return remove_cached(all, removed);
}

int snurra_separation::version() {
	return STEMS_VERSION;
}

int snurra_separation::version_of(const QString &stems) {
	if (in_cache(stems)) {
		QFile version(version_file(stems));
		/* None: made before it had one, version 1. */
		return version.open(QIODevice::ReadOnly) ? version.read(16).trimmed().toInt() : 1;
	}
	AVFormatContext *format = nullptr;
	if (snurra_avformat_open(&format, stems) < 0) return 0;
	const AVDictionaryEntry *said = av_dict_get(format->metadata, TAG_VERSION, nullptr, 0);
	const int version = said ? QByteArray(said->value).toInt() : 0;
	avformat_close_input(&format);
	return version;
}

namespace {
/* Between one file and the next, the sweep's own throttle: a cache of a
 * thousand stem files is gone through in some seconds, never at a run. */
constexpr unsigned long SWEEP_PAUSE_MS = 5;

/* A write beside going on, or ended less than an hour ago: a part of it
 * there (keep_stems), which sweep_parts would leave too. */
bool writing_in(const QString &folder) {
	const QDateTime before = QDateTime::currentDateTime().addMSecs(-PART_LEFT_MS);
	for (const QFileInfo &one : QDir(folder).entryInfoList({ QStringLiteral("*.part") }, QDir::Files | QDir::Hidden))
		if (one.lastModified() > before) return true;
	return false;
}

/* A stem file beside the music removed, its folder and .snurra-stems with
 * it where they are left empty; the bytes freed, -1 where not removed. */
qint64 remove_beside(const QString &stems) {
	if (!in_beside(stems)) {
		qCWarning(separate_log, "%s: not a stem file beside the music, and not removed", qUtf8Printable(stems));
		return -1;
	}
	const qint64 bytes = QFileInfo(stems).size();
	if (!QFile::remove(stems)) {
		qCWarning(separate_log, "%s: not removed", qUtf8Printable(stems));
		return -1;
	}
	const QString folder = QFileInfo(stems).absolutePath();
	sweep_parts(folder);
	QDir().rmdir(folder);
	QDir().rmdir(QFileInfo(folder).path());
	return bytes;
}

/* Stems beside a track moved elsewhere, beside it where it is now: under a
 * name of its own until whole, and the old removed only then. False where
 * nothing may be written there, and they are where they were. */
bool move_beside(const QString &stems, const QString &tune) {
	const QString to = snurra_separation::beside_file(tune);
	if (!snurra_beside_on() || QFileInfo::exists(to) || make_folder(QFileInfo(to).path())) return false;
	const QString part = to + QStringLiteral(".%1.part").arg(QRandomGenerator::global()->generate64() & 0xffffffffffffULL, 12, 16, QLatin1Char('0'));
	if (!QFile::copy(stems, part) || QFileInfo(part).size() != QFileInfo(stems).size()
	    || std::rename(QFile::encodeName(part).constData(), QFile::encodeName(to).constData()) != 0) {
		QFile::remove(part);
		QDir up(QFileInfo(to).path());
		if (up.rmdir(up.path()) && up.cdUp()) up.rmdir(up.path());
		return false;
	}
	remove_beside(stems);
	forget_answer(tune);
	qCInfo(separate_log, "%s: its track gone from beside it, and %s of its sound: moved beside that, %s", qUtf8Printable(stems), qUtf8Printable(tune),
	       qUtf8Printable(to));
	return true;
}

/* The same into the cache, as if separated there, where its folder takes
 * nothing: renamed where the cache is on the same filesystem, else copied. */
bool move_into_cache(const QString &stems, const QString &tune) {
	const QString to = snurra_separation::kept_file(tune);
	if (const int error = make_folder(QFileInfo(to).path())) {
		qCWarning(separate_log, "%s: not moved into the cache for %s, no folder there: %s", qUtf8Printable(stems), qUtf8Printable(tune), std::strerror(error));
		return false;
	}
	QFile::remove(to);
	if (!QFile::rename(stems, to)) {
		if (!QFile::copy(stems, to)) {
			qCWarning(separate_log, "%s: not moved into the cache for %s, neither renamed nor copied", qUtf8Printable(stems), qUtf8Printable(tune));
			QFile::remove(to);
			return false;
		}
		remove_beside(stems);
	}
	/* Its folders, left empty, go with the sweep's look at them. */
	QFile version(version_file(to));
	if (version.open(QIODevice::WriteOnly)) version.write(QByteArray::number(STEMS_VERSION) + '\n');
	version.close();
	const sound_t sound = sound_of(tune);
	write_of(to, QFileInfo(tune).absoluteFilePath(), sound.key, sound.length);
	{
		std::lock_guard<std::mutex> hold(index_lock);
		if (index().made) {
			auto &entries = index().entries;
			entries.erase(std::remove_if(entries.begin(), entries.end(), [&](const entry_t &one) { return one.file == to; }), entries.end());
			entries.push_back(entry_of(to));
		}
	}
	forget_answer(tune);
	qCInfo(separate_log, "%s: its track gone from beside it, and %s of its sound: moved into the cache, %s", qUtf8Printable(stems), qUtf8Printable(tune),
	       qUtf8Printable(to));
	return true;
}
}

snurra_separation::swept_t snurra_separation::sweep(const QStringList &tunes, const QStringList &folders, const std::function<bool()> &going) {
	swept_t swept;
	QElapsedTimer took;
	took.start();
	auto go = [&] {
		if (going && !going()) return false;
		QThread::msleep(SWEEP_PAUSE_MS);
		return true;
	};
	auto stopped = [&] {
		qCInfo(separate_log, "the stems' upkeep stopped halfway, as asked (something plays, or snurra rests or ends): %d removed, %lld bytes, so far",
		       int(swept.removed.size()), swept.bytes);
		return swept;
	};
	QStringList every;
	QSet<QString> had;
	for (const QString &tune : tunes) {
		const QString whole = QFileInfo(tune).absoluteFilePath();
		if (had.contains(whole)) continue;
		had.insert(whole);
		every << whole;
	}
	/* Each tune's sound, read only once a stem file wants one: 1 a tune of
	 * `sound` in `tune`, 0 none, -1 stopped. */
	QHash<QString, QString> heard;
	bool heard_all = false;
	auto answering = [&](const QString &sound, QString *tune) -> int {
		if (!heard_all) {
			for (const QString &one : std::as_const(every)) {
				if (!go()) return -1;
				const QString key = sound_of(one).key;
				if (!key.isEmpty() && !heard.contains(key)) heard.insert(key, one);
			}
			heard_all = true;
		}
		const auto found = sound.isEmpty() ? heard.constEnd() : heard.constFind(sound);
		if (found == heard.constEnd()) return 0;
		*tune = *found;
		return 1;
	};
	auto removed = [&](const QString &file, qint64 bytes, const QString &why) {
		if (bytes < 0) return;
		swept.removed << swept_t::removed_t{ file, bytes, why };
		swept.bytes += bytes;
		qCInfo(separate_log, "%s: removed by the stems' upkeep, %lld bytes: %s", qUtf8Printable(file), bytes, qUtf8Printable(why));
	};
	auto remove_any = [&](const QString &file) -> qint64 {
		if (in_cache(file)) {
			int count = 0;
			const qint64 bytes = remove_cached({ cached_t{ file, QString(), QString(), bytes_of(file) } }, &count);
			return count ? bytes : -1;
		}
		return remove_beside(file);
	};
	/* Stems of `tune` no longer of it: gone now where it has current ones
	 * elsewhere, else made again, and they go once the new are kept. */
	auto stale = [&](const QString &tune, const QString &file, const QString &why) {
		const QString now = kept(tune);
		if (!now.isEmpty() && now != file) {
			removed(file, remove_any(file), why + QStringLiteral(", and %1 has current stems in %2").arg(tune, now));
			return;
		}
		for (swept_t::remake_t &one : swept.remake)
			if (one.tune == tune) {
				one.stale << file;
				return;
			}
		swept.remake << swept_t::remake_t{ tune, { file } };
		qCInfo(separate_log, "%s: %s; %s to be separated again, and these removed once the new are kept", qUtf8Printable(file), qUtf8Printable(why),
		       qUtf8Printable(tune));
	};

	/* The cache's. */
	for (const cached_t &one : cached()) {
		if (!go()) return stopped();
		const bool current = cache_is_current(one.file);
		const bool there = !one.source.isEmpty() && QFileInfo(one.source).isFile();
		const QString old = QStringLiteral("of version %1, where %2 is made now").arg(version_of(one.file)).arg(STEMS_VERSION);
		if (there) {
			const QString now = sound_of(one.source).key;
			/* A sound that cannot be read now is not judged changed. */
			if (current && (now.isEmpty() || now == one.sound)) continue;
			if (current && !one.sound.isEmpty()) {
				/* Its path another sound now; another tune of its own. */
				QString tune;
				const int answer = answering(one.sound, &tune);
				if (answer < 0) return stopped();
				if (answer > 0 && tune != one.source) {
					qCInfo(separate_log, "%s: %s is another sound now, %s of its own: kept for it", qUtf8Printable(one.file), qUtf8Printable(one.source),
					       qUtf8Printable(tune));
					note_source(one.file, tune);
					continue;
				}
			}
			stale(one.source, one.file, current ? QStringLiteral("its track's sound changed since") : old);
			continue;
		}
		QString tune;
		const int answer = one.sound.isEmpty() ? 0 : answering(one.sound, &tune);
		if (answer < 0) return stopped();
		if (answer == 0) {
			/* Never removed for that: a track may be on a share not mounted
			 * or a stick pulled out, and nothing here can tell. */
			qCDebug(separate_log, "%s: no tune found of its sound, its track %s: kept", qUtf8Printable(one.file),
			        one.source.isEmpty() ? "not written down" : qUtf8Printable(one.source));
			++swept.unfound;
			continue;
		}
		note_source(one.file, tune);
		if (!current) stale(tune, one.file, old);
		else qCInfo(separate_log, "%s: its track moved, to %s: kept", qUtf8Printable(one.file), qUtf8Printable(tune));
	}

	/* Beside the music. */
	QSet<QString> looked;
	for (const QString &given : folders) {
		const QString folder = QFileInfo(given).absoluteFilePath();
		if (looked.contains(folder)) continue;
		looked.insert(folder);
		const QDir beside(folder + QLatin1Char('/') + QLatin1String(SNURRA_STEMS_BESIDE_NAME));
		if (!beside.exists()) continue;
		for (const QString &name : beside.entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden)) {
			if (!go()) return stopped();
			const QString inner = beside.filePath(name);
			const QString track = folder + QLatin1Char('/') + name;
			if (writing_in(inner)) {
				qCInfo(separate_log, "%s: stems being written in it, or less than an hour ago: left as it is", qUtf8Printable(inner));
				continue;
			}
			const QStringList files = QDir(inner).entryList({ QStringLiteral("*.stem.mka") }, QDir::Files | QDir::Hidden);
			if (QFileInfo(track).isFile()) {
				for (const QString &file : files) {
					const QString stems = inner + QLatin1Char('/') + file;
					if (beside_is_of(stems, track)) continue;
					const int version = version_of(stems);
					stale(track, stems,
					      version != STEMS_VERSION ? QStringLiteral("of version %1, where %2 is made now").arg(version).arg(STEMS_VERSION)
					                               : QStringLiteral("of its track as it was before"));
				}
				continue;
			}
			for (const QString &file : files) {
				if (!go()) return stopped();
				const QString stems = inner + QLatin1Char('/') + file;
				QString tune;
				const QString sound = sound_of(stems).key;
				const int answer = sound.isEmpty() ? 0 : answering(sound, &tune);
				if (answer < 0) return stopped();
				if (answer == 0 || !kept(tune).isEmpty()) {
					qCDebug(separate_log, "%s: its track %s not beside it, and %s: kept", qUtf8Printable(stems), qUtf8Printable(track),
					        answer == 0 ? "no tune found of its sound" : "the tune of its sound has stems");
					++swept.unfound;
				} else if (beside_is_of(stems, tune)) {
					if (move_beside(stems, tune) || move_into_cache(stems, tune)) ++swept.moved;
				} else {
					stale(tune, stems, QStringLiteral("its track %1 moved to %2, and these not of it as it is").arg(track, tune));
				}
			}
			/* Left empty: its folder goes. */
			if (!QFileInfo(track).isFile()) {
				sweep_parts(inner);
				QDir().rmdir(inner);
			}
		}
		QDir().rmdir(beside.path());
	}
	{
		std::lock_guard<std::mutex> hold(answers_lock);
		++forgotten;
		answers().clear();
	}
	swept.finished = true;
	qCInfo(separate_log,
	       "the stems' upkeep done in %lld ms, over %d tunes and %d folders: %d stem files removed, %lld bytes freed; %d moved with their tracks; %d "
	       "kept whose track was not found; %d tunes to be separated again",
	       took.elapsed(), int(every.size()), int(looked.size()), int(swept.removed.size()), swept.bytes, swept.moved, swept.unfound, int(swept.remake.size()));
	return swept;
}

qint64 snurra_separation::remove_superseded(const QString &tune, const QStringList &stale, const QString &kept) {
	qint64 bytes = 0;
	for (const QString &file : stale) {
		if (file == kept || !QFileInfo::exists(file)) continue;
		qint64 freed = -1;
		if (in_cache(file)) {
			int count = 0;
			freed = remove_cached({ cached_t{ file, tune, QString(), bytes_of(file) } }, &count);
			if (!count) freed = -1;
		} else if (in_beside(file)) {
			freed = remove_beside(file);
		} else {
			qCWarning(separate_log, "%s: not a stem file of snurra's own, and not removed", qUtf8Printable(file));
		}
		if (freed < 0) continue;
		bytes += freed;
		qCInfo(separate_log, "%s: the out of date stems of %s removed, %lld bytes, its new ones kept in %s", qUtf8Printable(file), qUtf8Printable(tune),
		       freed, qUtf8Printable(kept));
	}
	forget_answer(tune);
	return bytes;
}

namespace {
/* The writers of what Demucs made: two at most, a pool of their own, so
 * scan steps waiting on a separation in the global pool cannot hold its
 * write up. Waited for as snurra ends. */
QThreadPool &keepers() {
	static QThreadPool pool;
	static const bool sized = [] {
		pool.setMaxThreadCount(2);
		return true;
	}();
	(void)sized;
	return pool;
}

/* Stems put right and seen to add up to `tune` (stem_sum.h): the files to
 * be kept, in `folder` where they had to be written anew, and the level
 * they were kept down by in `tags`. Empty with why where they do not. */
QStringList put_right(const QString &tune, const std::vector<snurra_stem_sound> &stems, const QStringList &names, const QString &folder,
                      QMap<QString, QString> &tags, QString &why) {
	const snurra_stem_sum sum = snurra_weigh_stems(tune, stems);
	if (!sum.read) {
		why = sum.why;
		return {};
	}
	if (sum.right_db > SNURRA_STEMS_APART_DB) {
		why = snurra_separation::tr("the stems do not add up to the tune: %1 dB of it is left over").arg(sum.right_db, 0, 'f', 1);
		return {};
	}
	const bool whole = names.contains(QLatin1String(SNURRA_STEM_TAKES_REST));
	/* As Demucs wrote them, where that is right and in the form kept. */
	const bool as_made = sum.as_it_is() && (!whole || sum.left_db <= SNURRA_STEMS_WHOLE_DB) && std::all_of(stems.begin(), stems.end(), [](const snurra_stem_sound &one) { return one.track == 0 && one.level == 1 && one.file.endsWith(QLatin1String(".flac")); });
	QStringList files;
	double left = sum.left_db, kept_at = 1;
	if (as_made) {
		for (const snurra_stem_sound &one : stems) files << one.file;
	} else {
		files = snurra_right_stems(tune, stems, sum, names, folder, kept_at, why);
		if (files.isEmpty()) return {};
		std::vector<snurra_stem_sound> written;
		for (const QString &file : std::as_const(files)) written.push_back({ file, 0, 1 / kept_at });
		const snurra_stem_sum again = snurra_weigh_stems(tune, written);
		if (!again.read) {
			why = again.why;
			return {};
		}
		left = again.left_db;
	}
	if (left > (whole ? SNURRA_STEMS_WHOLE_DB : SNURRA_STEMS_APART_DB)) {
		why = snurra_separation::tr("the stems do not add up to the tune: %1 dB of it is left over").arg(left, 0, 'f', 1);
		return {};
	}
	tags.insert(QString::fromLatin1(TAG_LEVEL), QString::number(1 / kept_at, 'f', 6));
	qCInfo(separate_log, "%s: its stems add up to it but for %.1f dB, %.1f as Demucs made them, kept down by %.3f", qUtf8Printable(tune), left, sum.right_db, kept_at);
	return files;
}

/* On a writer's thread: beside the track first, where its folder takes
 * them; the cache where it does not, or where nothing is to be written
 * beside. */
void keep_all(snurra_stems_keeping &job) {
	if (snurra_stems_keeping_hook) snurra_stems_keeping_hook();
	{
		std::vector<snurra_stem_sound> made;
		for (const QString &file : std::as_const(job.stems)) made.push_back({ file, 0, 1 });
		QString wrong;
		job.stems = put_right(job.path, made, job.names, job.work->path(), job.tags, wrong);
		if (job.stems.isEmpty()) {
			qCWarning(separate_log, "%s: its stems are not kept: %s", qUtf8Printable(job.path), qUtf8Printable(wrong));
			job.why = snurra_separation::tr("The stems were not kept: %1").arg(wrong);
			job.work.reset();
			return;
		}
	}
	const QString folder = QFileInfo(job.path).absolutePath();
	const QString beside = snurra_separation::beside_file(job.path);
	QString why;
	int error = 0;
	bool refused_before;
	{
		std::lock_guard<std::mutex> hold(refused_lock);
		refused_before = refused().contains(folder);
	}
	if (!job.beside) {
		qCInfo(separate_log, "%s: stems kept in the cache, writing beside the tunes being turned off (scan/beside)", qUtf8Printable(job.path));
	} else if (refused_before) {
		qCDebug(separate_log, "%s: stems kept in the cache, its folder having refused them before", qUtf8Printable(job.path));
	} else if (keep_stems(job.path, job.stems, job.names, beside, job.tags, true, &why, &error)) {
		job.to = beside;
		qCInfo(separate_log, "%s: stems kept beside it, in %s", qUtf8Printable(job.path), qUtf8Printable(job.to));
	} else if (about_the_folder(error)) {
		qCWarning(separate_log, "the stems of tracks in %s could not be kept beside them, and are kept in the cache; not tried there again: %s",
		          qUtf8Printable(folder), qUtf8Printable(why));
		std::lock_guard<std::mutex> hold(refused_lock);
		refused().insert(folder);
	} else {
		/* Of this track, not its folder: the next is tried there. */
		qCWarning(separate_log, "%s: its stems could not be kept beside it, and are kept in the cache: %s", qUtf8Printable(job.path),
		          qUtf8Printable(why));
	}
	if (job.to.isEmpty()) {
		const QString cached = snurra_separation::kept_file(job.path);
		if (keep_stems(job.path, job.stems, job.names, cached, job.tags, false, &why, &error)) {
			QFile version(version_file(cached));
			if (version.open(QIODevice::WriteOnly)) version.write(QByteArray::number(STEMS_VERSION) + '\n');
			version.close();
			/* What it is of, so it is found again if the track moves, and
			 * kept at a press while a tune answers to it. */
			const sound_t sound = sound_of(job.path);
			write_of(cached, QFileInfo(job.path).absoluteFilePath(), sound.key, sound.length);
			{
				std::lock_guard<std::mutex> hold(index_lock);
				if (index().made) {
					auto &entries = index().entries;
					entries.erase(std::remove_if(entries.begin(), entries.end(), [&](const entry_t &one) { return one.file == cached; }), entries.end());
					entries.push_back(entry_of(cached));
				}
			}
			job.to = cached;
		} else {
			qCWarning(separate_log, "%s: its stems could not be kept in the cache either: %s", qUtf8Printable(job.path), qUtf8Printable(why));
			job.why = snurra_separation::tr("The stems were not kept: %1").arg(why);
		}
	}
	job.kept = !job.to.isEmpty();
	forget_answer(job.path);
	job.work.reset();
}
}

void snurra_step_back(QProcess *process) {
#ifdef Q_OS_UNIX
	/* In the child, before it is Demucs: only what may be called there. */
	process->setChildProcessModifier([] {
		constexpr int BEHIND = 10;
		if (getpriority(PRIO_PROCESS, 0) < BEHIND) setpriority(PRIO_PROCESS, 0, BEHIND);
	});
#else
	(void)process;
#endif
}

bool snurra_separation::start(const QString &path) {
	m_error.clear();
	if (running()) {
		m_error = tr("Already separating %1").arg(QFileInfo(m_path).fileName());
		return false;
	}
	if (!QFileInfo(path).isFile()) {
		m_error = tr("Only a file on this computer can be separated");
		return false;
	}
	const QString demucs = program();
	if (demucs.isEmpty()) {
		m_error = tr("Separating needs Demucs (pip install demucs)");
		return false;
	}
	QDir().mkpath(cache_dir());
	m_work = new QTemporaryDir(cache_dir() + QStringLiteral("/work-XXXXXX"));
	if (!m_work->isValid()) {
		m_error = tr("No room to work in %1").arg(cache_dir());
		delete m_work;
		m_work = nullptr;
		return false;
	}
	m_path = path;
	launch(false);
	return true;
}

/* Demucs on the graphics card, as it chooses, or on the processor. */
void snurra_separation::launch(bool on_cpu) {
	m_on_cpu = on_cpu;
	m_said.clear();
	m_process = new QProcess(this);
	m_process->setProcessChannelMode(QProcess::MergedChannels);
	connect(m_process, &QProcess::readyRead, this, [this] {
		/* tqdm's bar: " 42%|####      | 81.9/195.0 [...]", redrawn with
		 * \r; the last percentage said is how far it is. */
		const QByteArray more = m_process->readAll();
		m_said += more;
		if (m_said.size() > 64 * 1024) m_said = m_said.right(16 * 1024);
		static const QRegularExpression bar(QStringLiteral("(\\d{1,3})%\\|"));
		int last = -1;
		for (auto it = bar.globalMatch(QString::fromUtf8(more)); it.hasNext();) last = it.next().captured(1).toInt();
		if (last >= 0) emit progress(qBound(0, last, 100));
	});
	connect(m_process, &QProcess::finished, this, [this] { ended(); });
	connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
		if (error == QProcess::FailedToStart) fail(tr("Demucs did not start: %1").arg(m_process->errorString()));
	});
	/* In floats; each stem that would clip turned down by its own peak, as
	 * it does unasked, and turned up again by the tune (stem_sum.h). Told
	 * not to (--clip-mode none) it cuts the peaks off, floats too. */
	QStringList arguments{ QStringLiteral("-n"), QStringLiteral("htdemucs"), QStringLiteral("--float32"), QStringLiteral("-o"),
		                   m_work->path(), QStringLiteral("--filename"), QStringLiteral("{stem}.{ext}"), m_path };
	if (on_cpu) arguments << QStringLiteral("-d") << QStringLiteral("cpu");
	snurra_step_back(m_process);
	m_process->start(program(), arguments);
}

void snurra_separation::cancel() {
	/* Its stems being written go on being written, as they are good;
	 * only nothing is said of them (come_back). */
	if (m_keeping) qCInfo(separate_log, "%s: stopped while its stems were being written; they are kept, and nothing more is said", qUtf8Printable(m_path));
	m_keeping.reset();
	if (!m_process) return;
	QProcess *process = m_process;
	m_process = nullptr;
	process->disconnect(this);
	if (process->state() != QProcess::NotRunning) {
		process->kill();
		process->waitForFinished(5000);
	}
	/* Later: this may be in its own finished(), from ended(). */
	process->deleteLater();
	delete m_work;
	m_work = nullptr;
}

void snurra_separation::fail(const QString &why) {
	cancel();
	m_error = why;
	emit failed(why);
}

void snurra_separation::ended() {
	if (!m_process) return;
	if (m_process->exitStatus() != QProcess::NormalExit || m_process->exitCode() != 0) {
		/* The graphics card full -- another program's model on it -- is no
		 * reason to give up: the processor is slower (Whisper's the same,
		 * lyrics_maker.cpp). */
		if (!m_on_cpu && (m_said.contains("OutOfMemoryError") || m_said.contains("CUDA out of memory"))) {
			qCWarning(separate_log, "separating %s: the graphics card has no room for Demucs, separating on the processor", qPrintable(m_path));
			m_process->disconnect(this);
			m_process->deleteLater();
			m_process = nullptr;
			launch(true);
			return;
		}
		/* Its own last line says why. */
		const QStringList lines = QString::fromUtf8(m_said).split(QRegularExpression(QStringLiteral("[\r\n]")), Qt::SkipEmptyParts);
		fail(tr("Demucs failed: %1").arg(lines.isEmpty() ? tr("exit %1").arg(m_process->exitCode()) : lines.last().trimmed()));
		return;
	}
	auto job = std::make_shared<snurra_stems_keeping>();
	for (const char *stem : STEMS) {
		const QString name = QString::fromLatin1(stem);
		QDirIterator found(m_work->path(), { name + QStringLiteral(".wav"), name + QStringLiteral(".flac") }, QDir::Files, QDirIterator::Subdirectories);
		if (!found.hasNext()) {
			fail(tr("Demucs made no %1").arg(name));
			return;
		}
		job->stems << found.next();
		job->names << QString::fromLatin1(stem);
	}
	job->path = m_path;
	job->tags = { { QString::fromLatin1(TAG_VERSION), QString::number(STEMS_VERSION) }, { QString::fromLatin1(TAG_OF), stamp_of(m_path) } };
	job->beside = snurra_beside_on();
	job->work.reset(m_work);
	m_work = nullptr;
	job->owner = this;
	job->relay = new QObject;
	m_process->disconnect(this);
	m_process->deleteLater();
	m_process = nullptr;
	m_keeping = job;
	qCDebug(separate_log, "%s: separated, its stems written off this thread", qUtf8Printable(m_path));
	keepers().start([job] {
		keep_all(*job);
		QMetaObject::invokeMethod(job->relay, [job] { snurra_stems_keeping::come_back(job); }, Qt::QueuedConnection);
	});
}

/* Back on the separation's thread: said, unless it was stopped or gone
 * meanwhile. */
void snurra_stems_keeping::come_back(const std::shared_ptr<snurra_stems_keeping> &job) {
	job->relay->deleteLater();
	job->relay = nullptr;
	snurra_separation *owner = job->owner.data();
	if (!owner || owner->m_keeping != job) {
		qCInfo(separate_log, "%s: its stems written (%s), the separation stopped meanwhile: nothing more said", qUtf8Printable(job->path),
		       job->kept ? qUtf8Printable(job->to) : "not kept");
		return;
	}
	owner->kept_done(job);
}

void snurra_separation::kept_done(const std::shared_ptr<snurra_stems_keeping> &job) {
	m_keeping.reset();
	if (!job->kept) {
		m_error = job->why;
		emit failed(job->why);
		return;
	}
	emit finished(job->to);
}

bool snurra_mux_stems(const QString &path, const QStringList &stems, const QStringList &names, const QString &to,
                      QString *why, const QMap<QString, QString> &tags, int *error) {
	struct input {
		AVFormatContext *format = nullptr;
		int stream = -1;
		AVStream *out = nullptr;
		AVPacket *next = nullptr;
		bool done = false;
	};
	std::vector<input> inputs(size_t(stems.size()) + 1);
	AVFormatContext *output = nullptr;
	bool opened = false;
	auto close = [&] {
		for (input &one : inputs) {
			av_packet_free(&one.next);
			if (one.format) avformat_close_input(&one.format);
		}
		if (output) {
			if (opened) avio_closep(&output->pb);
			avformat_free_context(output);
			output = nullptr;
		}
	};
	if (error) *error = 0;
	auto failed = [&](const QString &what, int code) {
		if (why) *why = code ? QStringLiteral("%1: %2").arg(what, av_said(code)) : what;
		if (error) *error = code;
		close();
		return false;
	};
	const QByteArray name = QFile::encodeName(to);
	int code = avformat_alloc_output_context2(&output, nullptr, "matroska", name.constData());
	if (code < 0 || !output) return failed(QStringLiteral("no Matroska muxer"), code);
	for (size_t i = 0; i < inputs.size(); ++i) {
		input &one = inputs[i];
		const QString from = i == 0 ? path : stems.at(int(i) - 1);
		if ((code = snurra_avformat_open(&one.format, from)) < 0) return failed(QFileInfo(from).fileName(), code);
		if ((code = avformat_find_stream_info(one.format, nullptr)) < 0) return failed(QFileInfo(from).fileName(), code);
		one.stream = av_find_best_stream(one.format, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
		if (one.stream < 0) return failed(QStringLiteral("no sound in %1").arg(QFileInfo(from).fileName()), 0);
		const AVStream *in = one.format->streams[one.stream];
		one.out = avformat_new_stream(output, nullptr);
		if (!one.out || (code = avcodec_parameters_copy(one.out->codecpar, in->codecpar)) < 0)
			return failed(QStringLiteral("a track"), code ? code : AVERROR(ENOMEM));
		one.out->codecpar->codec_tag = 0;
		one.out->time_base = in->time_base;
		/* The track's own sound plays when the file is played as it is. */
		one.out->disposition = i == 0 ? AV_DISPOSITION_DEFAULT : 0;
		if (i > 0) av_dict_set(&one.out->metadata, "title", names.at(int(i) - 1).toUtf8().constData(), 0);
		one.next = av_packet_alloc();
	}
	/* Its title and artist, so the library and the decks name it as the
	 * track. */
	av_dict_copy(&output->metadata, inputs[0].format->metadata, 0);
	for (auto it = tags.constBegin(); it != tags.constEnd(); ++it)
		av_dict_set(&output->metadata, it.key().toUtf8().constData(), it.value().toUtf8().constData(), 0);
	if (!(output->oformat->flags & AVFMT_NOFILE)) {
		if ((code = avio_open(&output->pb, name.constData(), AVIO_FLAG_WRITE)) < 0) return failed(QStringLiteral("open"), code);
		opened = true;
	}
	if ((code = avformat_write_header(output, nullptr)) < 0) return failed(QStringLiteral("header"), code);
	/* The next packet of each, read ahead; the earliest of them written
	 * first, so the muxer holds little. */
	auto read = [](input &one) {
		for (;;) {
			av_packet_unref(one.next);
			if (av_read_frame(one.format, one.next) < 0) {
				one.done = true;
				return;
			}
			if (one.next->stream_index == one.stream) return;
		}
	};
	auto when = [](const input &one) {
		return one.next->dts != AV_NOPTS_VALUE ? one.next->dts : one.next->pts != AV_NOPTS_VALUE ? one.next->pts : 0;
	};
	for (input &one : inputs) read(one);
	for (;;) {
		input *first = nullptr;
		for (input &one : inputs) {
			if (one.done) continue;
			if (!first
			    || av_compare_ts(when(one), one.format->streams[one.stream]->time_base, when(*first),
			                     first->format->streams[first->stream]->time_base)
			               < 0)
				first = &one;
		}
		if (!first) break;
		AVPacket *packet = first->next;
		av_packet_rescale_ts(packet, first->format->streams[first->stream]->time_base, first->out->time_base);
		packet->stream_index = first->out->index;
		packet->pos = -1;
		/* Interleaved writing takes the packet's data and leaves it
		 * blank; read() fills it again. */
		if ((code = av_interleaved_write_frame(output, packet)) < 0) return failed(QStringLiteral("write"), code);
		read(*first);
	}
	if ((code = av_write_trailer(output)) < 0) return failed(QStringLiteral("trailer"), code);
	/* A share or a stick may say it is full only as the file is closed. */
	if (opened) {
		opened = false;
		if ((code = avio_closep(&output->pb)) < 0) return failed(QStringLiteral("close"), code);
	}
	close();
	return true;
}

namespace {
std::vector<snurra_stem_sound> sounds_in(const QString &stems) {
	std::vector<snurra_stem_sound> sounds;
	for (int k = 0; k < int(snurra_stem_names(stems).size()); ++k) sounds.push_back({ stems, k + 1, 1 });
	return sounds;
}

bool weighed(const QString &stems) {
	AVFormatContext *format = nullptr;
	if (snurra_avformat_open(&format, stems) < 0) return false;
	const bool is = av_dict_get(format->metadata, TAG_LEVEL, nullptr, 0);
	avformat_close_input(&format);
	return is;
}
}

bool snurra_separation::weigh_kept(const QString &tune, QString &said) {
	const QString stems = kept(tune);
	if (stems.isEmpty()) {
		said = tr("no stems kept");
		return false;
	}
	const snurra_stem_sum sum = snurra_weigh_stems(tune, sounds_in(stems));
	if (!sum.read) {
		said = sum.why;
		return false;
	}
	QStringList levels;
	for (const double level : sum.levels) levels << QString::number(level, 'f', 2);
	said = tr("%1 dB left over; put right, %2 dB (levels %3, %4 frames late)").arg(sum.left_db, 0, 'f', 1).arg(sum.right_db, 0, 'f', 1).arg(levels.join(QLatin1Char(' '))).arg(sum.late);
	return sum.left_db <= SNURRA_STEMS_RIGHT_DB;
}

bool snurra_separation::mend_kept(const QString &tune, QString &said) {
	const QString stems = kept(tune);
	if (stems.isEmpty()) {
		said = tr("no stems kept");
		return false;
	}
	/* Those of 0.63 had their levels put right, and not what was left over. */
	if (weighed(stems) && snurra_weigh_stems(tune, sounds_in(stems)).left_db <= SNURRA_STEMS_WHOLE_DB) {
		said = tr("right already");
		return true;
	}
	/* Beside the cache's own work and not in the music folder. */
	QDir().mkpath(cache_dir());
	const QTemporaryDir work(cache_dir() + QStringLiteral("/work-XXXXXX"));
	QMap<QString, QString> tags{ { QString::fromLatin1(TAG_VERSION), QString::number(STEMS_VERSION) }, { QString::fromLatin1(TAG_OF), stamp_of(tune) } };
	const QStringList names = snurra_stem_names(stems);
	QString why;
	if (!work.isValid()) {
		said = tr("No room to work in %1").arg(cache_dir());
		return false;
	}
	const QStringList files = put_right(tune, sounds_in(stems), names, work.path(), tags, why);
	int error = 0;
	if (files.isEmpty() || !keep_stems(tune, files, names, stems, tags, in_beside(stems), &why, &error)) {
		said = why;
		qCWarning(separate_log, "%s: its stems were not mended, and are as they were: %s", qUtf8Printable(tune), qUtf8Printable(why));
		return false;
	}
	forget_answer(tune);
	said = tr("mended, turned up by %1").arg(tags.value(QString::fromLatin1(TAG_LEVEL)));
	return true;
}
