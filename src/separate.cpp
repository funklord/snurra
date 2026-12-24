#include "snurra/separate.h"
#include "snurra/lyrics.h"

#include "snurra/beside.h"
#include "snurra/bytes_input.h"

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
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QThreadPool>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <vector>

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
		if (!version || QByteArray(version->value).toInt() != STEMS_VERSION) {
			qCInfo(separate_log, "%s: stems of another version (%s), made again when asked", qUtf8Printable(stems), version ? version->value : "none");
		} else if (said.size() != 3 || said[0].toLongLong() != track.size()) {
			qCInfo(separate_log, "%s: stems of a track of another size (%s, it is %lld now), made again when asked", qUtf8Printable(stems),
			       of ? of->value : "none said", track.size());
		} else if (said[1].toLongLong() == track_time) {
			fresh = true;
		} else if (said[2] == content_mark(path)) {
			qCInfo(separate_log, "%s: stems of the same track with another time, copied", qUtf8Printable(stems));
			fresh = true;
		} else {
			qCInfo(separate_log, "%s: stems of a track since changed (%s), made again when asked", qUtf8Printable(stems), of->value);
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
		if (whole == file || !QFileInfo::exists(whole)) return QString();
		file = whole;
	}
	if (!cache_is_current(file)) {
		qCInfo(separate_log, "%s: stems of an older version, made again when asked", qPrintable(file));
		return QString();
	}
	return file;
}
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
	const QString kept = look_for_stems(path);
	std::lock_guard<std::mutex> hold(answers_lock);
	if (forgotten.load() != before) return kept;
	if (answers().size() > 4000) answers().clear();
	answers().insert(path, answer_t{ kept, answers_clock().elapsed() });
	return kept;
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

/* On a writer's thread: beside the track first, where its folder takes
 * them; the cache where it does not, or where nothing is to be written
 * beside. */
void keep_all(snurra_stems_keeping &job) {
	if (snurra_stems_keeping_hook) snurra_stems_keeping_hook();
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
	QStringList arguments{ QStringLiteral("-n"), QStringLiteral("htdemucs"), QStringLiteral("--flac"), QStringLiteral("-o"),
		                   m_work->path(), QStringLiteral("--filename"), QStringLiteral("{stem}.{ext}"), m_path };
	if (on_cpu) arguments << QStringLiteral("-d") << QStringLiteral("cpu");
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
		const QString name = QString::fromLatin1(stem) + QStringLiteral(".flac");
		QDirIterator found(m_work->path(), { name }, QDir::Files, QDirIterator::Subdirectories);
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
