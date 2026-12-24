#include "snurra/separate.h"
#include "snurra/lyrics.h"

#include "snurra/beside.h"
#include "snurra/bytes_input.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QLoggingCategory>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QProcess>
#include <QSet>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTemporaryDir>

#include <cstdio>
#include <mutex>
#include <vector>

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

QString snurra_separation::kept_file(const QString &path) {
	/* Named for the track, so a lane's title says whose stem it is. */
	return cache_dir() + QLatin1Char('/') + snurra_track_key(path) + QLatin1Char('/') + QFileInfo(path).completeBaseName() + QStringLiteral(".stem.mka");
}

QString snurra_separation::beside_file(const QString &path) {
	/* A folder each by the whole file name, as the cache's by its key: a
	 * song.mp3 and a song.flac side by side keep a stem file each, and
	 * each is still named song.stem.mka, so a lane's title is "song". */
	const QFileInfo info(path);
	return info.absolutePath() + QLatin1Char('/') + QLatin1String(SNURRA_STEMS_BESIDE_NAME) + QLatin1Char('/') + info.fileName() + QLatin1Char('/')
	       + info.completeBaseName() + QStringLiteral(".stem.mka");
}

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

/* Whether a stems file beside `path` is of it as it is now: its version,
 * and the track's size and its time -- or, the time changed, its mark.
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
			qCInfo(separate_log, "%s: stems of the same track with another time, copied: used", qUtf8Printable(stems));
			fresh = true;
		} else {
			qCInfo(separate_log, "%s: stems of a track since changed (%s), made again when asked", qUtf8Printable(stems), of->value);
		}
		avformat_close_input(&format);
	}
	std::lock_guard<std::mutex> hold(verdicts_lock);
	if (verdicts().size() > 4000) verdicts().clear();
	verdicts().insert(stems, verdict_t{ made.size(), stems_time, track.size(), track_time, fresh });
	return fresh;
}

/* Folders whose stems could not be written beside their tracks: said once
 * and left, as beside.h does for its own. */
std::mutex refused_lock;
QSet<QString> &refused() {
	static QSet<QString> folders;
	return folders;
}

/* `stems` muxed under `path` into `to`, through a name of its own in the
 * same folder and renamed over it, so nothing reads half a file. */
bool keep_stems(const QString &path, const QStringList &stems, const QStringList &names, const QString &to,
                const QMap<QString, QString> &tags, QString *why) {
	if (!QDir().mkpath(QFileInfo(to).path())) {
		*why = QStringLiteral("no folder %1").arg(QFileInfo(to).path());
		return false;
	}
	const QString part = to + QStringLiteral(".part");
	/* Nothing left of a failed try: on somebody's stick, not even the
	 * folders made for it, where they are empty. */
	auto leave = [&] {
		QFile::remove(part);
		QDir up(QFileInfo(to).path());
		if (up.rmdir(up.path()) && up.cdUp()) up.rmdir(up.path());
	};
	if (!snurra_mux_stems(path, stems, names, part, why, tags)) {
		leave();
		return false;
	}
	/* rename(2) puts it over an older one at once; a filesystem that will
	 * not, the old one goes first. */
	if (std::rename(QFile::encodeName(part).constData(), QFile::encodeName(to).constData()) != 0) {
		QFile::remove(to);
		if (!QFile::rename(part, to)) {
			leave();
			*why = QStringLiteral("not renamed into %1").arg(QFileInfo(to).path());
			return false;
		}
	}
	return true;
}
}

QString snurra_separation::kept(const QString &path) {
	const QString beside = beside_file(path);
	if (QFileInfo::exists(beside) && beside_is_of(beside, path)) return beside;
	const QString file = kept_file(path);
	if (!QFileInfo::exists(file)) return QString();
	QFile version(version_file(file));
	if (version.open(QIODevice::ReadOnly) && version.read(16).trimmed().toInt() != STEMS_VERSION) {
		qCInfo(separate_log, "%s: stems of an older version, made again when asked", qPrintable(file));
		return QString();
	}
	return file;
}

bool snurra_separation::start(const QString &path) {
	m_error.clear();
	if (m_process) {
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
	QStringList stems, names;
	for (const char *stem : STEMS) {
		const QString name = QString::fromLatin1(stem) + QStringLiteral(".flac");
		QDirIterator found(m_work->path(), { name }, QDir::Files, QDirIterator::Subdirectories);
		if (!found.hasNext()) {
			fail(tr("Demucs made no %1").arg(name));
			return;
		}
		stems << found.next();
		names << QString::fromLatin1(stem);
	}
	/* Beside the track first, where the folder takes them; the cache
	 * where it does not, or where nothing is to be written beside. */
	const QMap<QString, QString> tags{ { QString::fromLatin1(TAG_VERSION), QString::number(STEMS_VERSION) },
		                               { QString::fromLatin1(TAG_OF), stamp_of(m_path) } };
	const QString folder = QFileInfo(m_path).absolutePath();
	QString to, why;
	bool refused_before;
	{
		std::lock_guard<std::mutex> hold(refused_lock);
		refused_before = refused().contains(folder);
	}
	if (!snurra_beside_on()) {
		qCInfo(separate_log, "%s: stems kept in the cache, writing beside the tunes being turned off (scan/beside)", qUtf8Printable(m_path));
	} else if (refused_before) {
		qCDebug(separate_log, "%s: stems kept in the cache, its folder having refused them before", qUtf8Printable(m_path));
	} else if (keep_stems(m_path, stems, names, beside_file(m_path), tags, &why)) {
		to = beside_file(m_path);
		qCInfo(separate_log, "%s: stems kept beside it, in %s", qUtf8Printable(m_path), qUtf8Printable(to));
	} else {
		qCWarning(separate_log, "the stems of tracks in %s could not be kept beside them, and are kept in the cache; not tried there again: %s",
		          qUtf8Printable(folder), qUtf8Printable(why));
		std::lock_guard<std::mutex> hold(refused_lock);
		refused().insert(folder);
	}
	if (to.isEmpty()) {
		const QString cached = kept_file(m_path);
		if (!keep_stems(m_path, stems, names, cached, tags, &why)) {
			fail(tr("The stems were not kept: %1").arg(why));
			return;
		}
		QFile version(version_file(cached));
		if (version.open(QIODevice::WriteOnly)) version.write(QByteArray::number(STEMS_VERSION) + '\n');
		to = cached;
	}
	m_process->deleteLater();
	m_process = nullptr;
	delete m_work;
	m_work = nullptr;
	emit finished(to);
}

bool snurra_mux_stems(const QString &path, const QStringList &stems, const QStringList &names, const QString &to,
                      QString *why, const QMap<QString, QString> &tags) {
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
	auto failed = [&](const QString &what, int code) {
		if (why) *why = code ? QStringLiteral("%1: %2").arg(what, av_said(code)) : what;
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
	close();
	return true;
}
