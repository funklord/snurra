#include "snurra/separate.h"
#include "snurra/lyrics.h"

#include "snurra/bytes_input.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QLoggingCategory>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTemporaryDir>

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

namespace {
/* The stems' own version, as each value worked out has one (beats.cpp):
 * raised when Demucs's model or how its stems are kept changes, so
 * older ones are made again. Kept in a file of a few bytes beside them;
 * stems made before it had one are version 1. */
constexpr int STEMS_VERSION = 1;

QString version_file(const QString &stems) { return stems + QStringLiteral(".version"); }
}

QString snurra_separation::kept(const QString &path) {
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
	const QString to = kept_file(m_path);
	QDir().mkpath(QFileInfo(to).path());
	const QString part = to + QStringLiteral(".part");
	QString why;
	if (!snurra_mux_stems(m_path, stems, names, part, &why)) {
		QFile::remove(part);
		fail(tr("The stems were not kept: %1").arg(why));
		return;
	}
	QFile::remove(to);
	if (!QFile::rename(part, to)) {
		QFile::remove(part);
		fail(tr("The stems were not kept in %1").arg(QFileInfo(to).path()));
		return;
	}
	QFile version(version_file(to));
	if (version.open(QIODevice::WriteOnly)) version.write(QByteArray::number(STEMS_VERSION) + '\n');
	m_process->deleteLater();
	m_process = nullptr;
	delete m_work;
	m_work = nullptr;
	emit finished(to);
}

bool snurra_mux_stems(const QString &path, const QStringList &stems, const QStringList &names, const QString &to,
                      QString *why) {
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
