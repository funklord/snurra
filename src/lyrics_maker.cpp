#include "snurra/lyrics_maker.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QProcess>
#include <QPointer>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QThreadPool>

#include "snurra/beats.h"
#include "snurra/lyrics.h"
#include "snurra/separate.h"
#include "snurra/source.h"

Q_LOGGING_CATEGORY(lyrics_maker_log, "snurra.lyrics.maker", QtInfoMsg)

namespace {
QString work_dir() {
	QString dir = qEnvironmentVariable("SNURRA_CACHE");
	if (dir.isEmpty()) dir = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/snurra");
	return dir + QStringLiteral("/lyrics");
}

/* A process's last line, as why it failed. */
QString last_line(const QByteArray &said) {
	const QStringList lines = QString::fromUtf8(said).split(QRegularExpression(QStringLiteral("[\r\n]")), Qt::SkipEmptyParts);
	return lines.isEmpty() ? QString() : lines.last().trimmed();
}
}

snurra_lyrics_maker::snurra_lyrics_maker(QObject *parent) : QObject(parent) {}

snurra_lyrics_maker::~snurra_lyrics_maker() {
	cancel();
}

QString snurra_lyrics_maker::program() {
	const QString given = qEnvironmentVariable("SNURRA_WHISPER");
	if (!given.isEmpty()) return QFileInfo(given).isExecutable() ? given : QString();
	QString found = QStandardPaths::findExecutable(QStringLiteral("whisper"));
	if (found.isEmpty())
		found = QStandardPaths::findExecutable(QStringLiteral("whisper"), { QDir::homePath() + QStringLiteral("/.local/bin") });
	/* Put into Demucs's own environment, beside it: Demucs on the path is
	 * often a link into that environment. */
	if (found.isEmpty() && !snurra_separation::program().isEmpty()) {
		const QString demucs = QFileInfo(snurra_separation::program()).canonicalFilePath();
		found = QStandardPaths::findExecutable(QStringLiteral("whisper"), { QFileInfo(demucs).absolutePath() });
	}
	return found;
}

QString snurra_lyrics_maker::model() {
	const QString given = qEnvironmentVariable("SNURRA_WHISPER_MODEL");
	return given.isEmpty() ? QStringLiteral("turbo") : given;
}

bool snurra_lyrics_maker::running() const { return m_process || m_separation || m_looking; }

bool snurra_lyrics_maker::start(const QString &track) {
	m_error.clear();
	if (running()) {
		m_error = tr("Already making the lyrics of %1").arg(QFileInfo(m_track).fileName());
		return false;
	}
	if (!QFileInfo(track).isFile()) {
		m_error = tr("Only a file on this computer can have its lyrics made");
		return false;
	}
	if (program().isEmpty()) {
		m_error = tr("Making lyrics needs Whisper (pip install openai-whisper)");
		return false;
	}
	if (QStandardPaths::findExecutable(QStringLiteral("ffmpeg")).isEmpty()) {
		m_error = tr("Making lyrics needs ffmpeg, which Whisper reads sound with");
		return false;
	}
	m_track = track;
	m_voice = {};
	QDir().mkpath(work_dir());
	m_work = new QTemporaryDir(work_dir() + QStringLiteral("/work-XXXXXX"));
	if (!m_work->isValid()) {
		m_error = tr("No room to work in %1").arg(work_dir());
		delete m_work;
		m_work = nullptr;
		return false;
	}
	/* The track a stem file itself, or its stems made already: straight
	 * to its vocals. */
	const QString stems = !snurra_stem_names(track).isEmpty() ? track : snurra_separation::kept(track);
	if (!stems.isEmpty()) {
		qCInfo(lyrics_maker_log, "Lyrics of %s: from the stems in %s", qPrintable(track), qPrintable(stems));
		from_stems(stems);
		return m_error.isEmpty();
	}
	if (snurra_separation::program().isEmpty()) {
		m_error = tr("Making lyrics needs the vocals alone, which Demucs separates (pip install demucs)");
		delete m_work;
		m_work = nullptr;
		return false;
	}
	if (m_vocals_only) {
		qCInfo(lyrics_maker_log, "Lyrics of %s: its vocals alone separated first, and not kept", qPrintable(track));
		separate_vocals();
		return m_error.isEmpty();
	}
	qCInfo(lyrics_maker_log, "Lyrics of %s: separating it first", qPrintable(track));
	m_separation = new snurra_separation(this);
	connect(m_separation, &snurra_separation::progress, this, [this](int percent) { emit progress(tr("Separating the vocals"), percent); });
	connect(m_separation, &snurra_separation::finished, this, [this](const QString &made) {
		/* The catchiness meter's voice, as the decks' separation does. */
		QThreadPool::globalInstance()->start([track = m_track, made] { snurra_hear_voice_of(track, made); });
		m_separation->deleteLater();
		m_separation = nullptr;
		from_stems(made);
	});
	connect(m_separation, &snurra_separation::failed, this, [this](const QString &why) {
		m_separation->deleteLater();
		m_separation = nullptr;
		fail(why);
	});
	if (!m_separation->start(track)) {
		m_error = m_separation->error();
		delete m_separation;
		m_separation = nullptr;
		delete m_work;
		m_work = nullptr;
		return false;
	}
	emit progress(tr("Separating the vocals"), 0);
	return true;
}

QProcess *snurra_lyrics_maker::run(const QString &program, const QStringList &arguments) {
	m_said.clear();
	m_process = new QProcess(this);
	m_process->setProcessChannelMode(QProcess::MergedChannels);
	connect(m_process, &QProcess::readyRead, this, [this] {
		const QByteArray more = m_process->readAll();
		m_said += more;
		if (m_said.size() > 64 * 1024) m_said = m_said.right(16 * 1024);
		/* Whisper's tqdm bar: " 42%|####   | 8000/19821 [...]". */
		static const QRegularExpression bar(QStringLiteral("(\\d{1,3})%\\|"));
		int last = -1;
		for (auto it = bar.globalMatch(QString::fromUtf8(more)); it.hasNext();) last = it.next().captured(1).toInt();
		if (last >= 0) emit progress(tr("Hearing the words"), qBound(0, last, 100));
	});
	connect(m_process, &QProcess::errorOccurred, this, [this, program](QProcess::ProcessError error) {
		if (error == QProcess::FailedToStart) fail(tr("%1 did not start: %2").arg(QFileInfo(program).fileName(), m_process->errorString()));
	});
	qCDebug(lyrics_maker_log, "Running %s %s", qPrintable(program), qPrintable(arguments.join(QLatin1Char(' '))));
	snurra_step_back(m_process);
	m_process->start(program, arguments);
	return m_process;
}

/* Demucs's two stems, the vocals and the rest, in the scratch; the vocals
 * heard and both gone with it. */
void snurra_lyrics_maker::separate_vocals(bool on_cpu) {
	emit progress(tr("Separating the vocals"), 0);
	QStringList arguments{ QStringLiteral("-n"), QStringLiteral("htdemucs"), QStringLiteral("--two-stems"), QStringLiteral("vocals"), QStringLiteral("--mp3"),
		                   QStringLiteral("-o"), m_work->path(), QStringLiteral("--filename"), QStringLiteral("{stem}.{ext}"), m_track };
	if (on_cpu) arguments << QStringLiteral("-d") << QStringLiteral("cpu");
	QProcess *process = run(snurra_separation::program(), arguments);
	connect(process, &QProcess::finished, this, [this, process, on_cpu](int code, QProcess::ExitStatus status) {
		if (process != m_process) return;
		if (status != QProcess::NormalExit || code != 0) {
			if (!on_cpu && (m_said.contains("OutOfMemoryError") || m_said.contains("CUDA out of memory"))) {
				qCWarning(lyrics_maker_log, "Lyrics of %s: the graphics card has no room for Demucs, separating on the processor", qPrintable(m_track));
				m_process->deleteLater();
				m_process = nullptr;
				separate_vocals(true);
				return;
			}
			fail(tr("The vocals could not be separated: %1").arg(last_line(m_said)));
			return;
		}
		m_process->deleteLater();
		m_process = nullptr;
		/* Under a folder named for its model. */
		QDirIterator found(m_work->path(), { QStringLiteral("vocals.mp3") }, QDir::Files, QDirIterator::Subdirectories);
		const QString vocals = found.hasNext() ? found.next() : QString();
		if (vocals.isEmpty()) {
			fail(tr("Demucs wrote no vocals: %1").arg(last_line(m_said)));
			return;
		}
		look_for_voice(vocals);
	});
}

void snurra_lyrics_maker::from_stems(const QString &stems) {
	const int vocals = int(snurra_stem_names(stems).indexOf(QStringLiteral("vocals")));
	if (vocals < 0) {
		fail(tr("%1 has no stem named vocals").arg(QFileInfo(stems).fileName()));
		return;
	}
	emit progress(tr("Taking the vocals out"), 0);
	/* The mix is the first sound track, the stems after it. Mono at 16
	 * kHz, as Whisper hears. */
	const QString out = m_work->filePath(QStringLiteral("vocals.wav"));
	QProcess *process = run(QStandardPaths::findExecutable(QStringLiteral("ffmpeg")),
	                        { QStringLiteral("-nostdin"), QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-i"), stems,
	                          QStringLiteral("-map"), QStringLiteral("0:a:%1").arg(vocals + 1), QStringLiteral("-ac"), QStringLiteral("1"),
	                          QStringLiteral("-ar"), QStringLiteral("16000"), QStringLiteral("-y"), out });
	connect(process, &QProcess::finished, this, [this, process, out](int code, QProcess::ExitStatus status) {
		if (process != m_process) return;
		if (status != QProcess::NormalExit || code != 0) {
			fail(tr("The vocals could not be taken out: %1").arg(last_line(m_said)));
			return;
		}
		m_process->deleteLater();
		m_process = nullptr;
		look_for_voice(out);
	});
}

void snurra_lyrics_maker::look_for_voice(const QString &vocals) {
	emit progress(tr("Looking for a voice"), 0);
	const auto stop = m_looking = std::make_shared<std::atomic<bool>>(false);
	QPointer<snurra_lyrics_maker> self = this;
	QThreadPool::globalInstance()->start([self, stop, vocals, track = m_track, to = thread()] {
		constexpr int RATE = 22050;
		const auto stopped = [stop] { return stop->load(); };
		snurra_voice voice;
		const std::unique_ptr<snurra_source> sung = snurra_open_source(vocals, RATE, 0, stopped), whole = snurra_open_source(track, RATE, 0, stopped);
		if (sung && whole && !sung->stand_in() && !whole->stand_in()) voice = snurra_voice_in(*sung, *whole, RATE, stopped);
		/* Back on the maker's own thread, whichever that is, where it still is. */
		QObject *there = new QObject;
		there->moveToThread(to);
		QMetaObject::invokeMethod(there, [self, stop, vocals, voice, there] {
			there->deleteLater();
			if (!self || stop->load() || self->m_looking != stop) return;
			self->m_looking.reset();
			self->m_voice = voice;
			if (voice.known && !voice.sung()) {
				qCInfo(lyrics_maker_log, "Lyrics of %s: nobody sings in it, its vocals %.0f dB against the whole", qPrintable(self->m_track), voice.over_db);
				self->keep({}, QString());
				return;
			}
			self->hear(vocals);
		}, Qt::QueuedConnection);
	});
}

void snurra_lyrics_maker::hear(const QString &vocals, bool on_cpu) {
	emit progress(on_cpu ? tr("Hearing the words, on the processor") : tr("Hearing the words"), 0);
	QStringList arguments{ vocals, QStringLiteral("--model"), model(), QStringLiteral("--word_timestamps"), QStringLiteral("True"),
		                   /* Each passage by itself: told what it wrote last, it went on
		                    * writing that -- of "Ghost Town"'s 136 words it heard none and
		                    * "Thank you." ten times, and so 118 (2026-12-20). */
		                   QStringLiteral("--condition_on_previous_text"), QStringLiteral("False"),
		                   QStringLiteral("--hallucination_silence_threshold"), QStringLiteral("2"),
		                   QStringLiteral("--output_format"), QStringLiteral("json"), QStringLiteral("--output_dir"), m_work->path(),
		                   QStringLiteral("--verbose"), QStringLiteral("False") };
	if (on_cpu) arguments << QStringLiteral("--device") << QStringLiteral("cpu");
	QProcess *process = run(program(), arguments);
	connect(process, &QProcess::finished, this, [this, process, vocals, on_cpu](int code, QProcess::ExitStatus status) {
		if (process != m_process) return;
		if (status != QProcess::NormalExit || code != 0) {
			/* The graphics card full -- something else on it, a game, a
			 * model -- is no reason to give up: the processor is slower. */
			if (!on_cpu && (m_said.contains("OutOfMemoryError") || m_said.contains("CUDA out of memory"))) {
				qCWarning(lyrics_maker_log, "Lyrics of %s: the graphics card has no room for Whisper, hearing on the processor", qPrintable(m_track));
				m_process->deleteLater();
				m_process = nullptr;
				hear(vocals, true);
				return;
			}
			fail(tr("Whisper failed: %1").arg(last_line(m_said)));
			return;
		}
		heard();
	});
}

void snurra_lyrics_maker::heard() {
	QFile json(m_work->filePath(QStringLiteral("vocals.json")));
	if (!json.open(QIODevice::ReadOnly)) {
		fail(tr("Whisper wrote nothing: %1").arg(last_line(m_said)));
		return;
	}
	QString language;
	const snurra_lyrics lyrics = snurra_lyrics_sung(snurra_lyrics_from_whisper(json.readAll(), &language), m_voice);
	keep(lyrics, language);
}

void snurra_lyrics_maker::keep(const snurra_lyrics &lyrics, const QString &language) {
	if (lyrics.empty()) {
		/* Kept all the same, empty: an instrumental is not heard again. */
		qCInfo(lyrics_maker_log, "Lyrics of %s: Whisper heard no words", qPrintable(m_track));
	}
	const QString to = snurra_lyrics_kept_file(m_track);
	QDir().mkpath(QFileInfo(to).path());
	QFile out(to + QStringLiteral(".part"));
	if (!out.open(QIODevice::WriteOnly) || out.write(snurra_write_lrc(lyrics)) < 0 || !out.flush()) {
		fail(tr("The lyrics were not kept in %1: %2").arg(QFileInfo(to).path(), out.errorString()));
		out.remove();
		return;
	}
	out.close();
	QFile::remove(to);
	if (!QFile::rename(out.fileName(), to)) {
		QFile::remove(out.fileName());
		fail(tr("The lyrics were not kept in %1").arg(QFileInfo(to).path()));
		return;
	}
	qCInfo(lyrics_maker_log, "Lyrics of %s: %zu lines in %s, kept in %s", qPrintable(m_track), lyrics.lines.size(), qPrintable(language), qPrintable(to));
	if (m_process) m_process->deleteLater();
	m_process = nullptr;
	delete m_work;
	m_work = nullptr;
	emit finished(to);
}

void snurra_lyrics_maker::cancel() {
	if (m_looking) m_looking->store(true);
	m_looking.reset();
	if (m_separation) {
		m_separation->disconnect(this);
		m_separation->cancel();
		m_separation->deleteLater();
		m_separation = nullptr;
	}
	if (m_process) {
		QProcess *process = m_process;
		m_process = nullptr;
		process->disconnect(this);
		if (process->state() != QProcess::NotRunning) {
			process->kill();
			process->waitForFinished(5000);
		}
		process->deleteLater();
	}
	delete m_work;
	m_work = nullptr;
}

void snurra_lyrics_maker::fail(const QString &why) {
	qCWarning(lyrics_maker_log, "Lyrics of %s not made: %s", qPrintable(m_track), qPrintable(why));
	cancel();
	m_error = why;
	emit failed(why);
}
