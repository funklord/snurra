/*
 * The figures snurra is held to (project.md, "Measured against the
 * others"): output latency and how soon a play press sounds, start-up to
 * the first window, how fast the analysis runs, what a playing deck
 * costs, and how often the tempo and the key are read right on music made
 * here whose answers are known. Each figure is said on a line of its own,
 * "bench: NAME VALUE UNIT", and with $SNURRA_BENCH_OUT also written there
 * as NAME<tab>VALUE<tab>UNIT, so a run can be compared with the last.
 *
 * Not part of `make test`: `make bench` runs it (SNURRA_TEST_CLASS=bench),
 * which is meant for a machine whose processors are its own -- test-run
 * --guaranteed (project.md). A run on a loaded machine says what that
 * machine did, not what snurra does. Nothing it plays is heard: the
 * engine plays to the null output, and the suite's ALSA is null
 * (main.cpp). Its asserts are only that a figure was measured at all.
 */
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>
#include <numeric>
#include <random>
#include <thread>
#include <vector>

#include <time.h>

#include "snurra/beats.h"
#include "snurra/clock.h"
#include "snurra/deck.h"
#include "snurra/engine.h"
#include "snurra/output.h"
#include "snurra/scan.h"
#include "snurra/scan_steps.h"
#include "snurra/source.h"
#include "made_music.h"
#include "test_bytes.h"

namespace {

double process_cpu_s() {
	timespec at{};
	clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &at);
	return double(at.tv_sec) + double(at.tv_nsec) / 1e9;
}

double wall_s() { return double(snurra_clock_us()) / 1e6; }

double median(std::vector<double> v) {
	if (v.empty()) return 0;
	std::sort(v.begin(), v.end());
	return v.size() % 2 ? v[v.size() / 2] : (v[v.size() / 2 - 1] + v[v.size() / 2]) / 2;
}

double percentile(std::vector<double> v, double p) {
	if (v.empty()) return 0;
	std::sort(v.begin(), v.end());
	return v[std::min(v.size() - 1, size_t(p * double(v.size() - 1) + 0.5))];
}

/* Mono samples as a 48 kHz 16-bit stereo WAV. */
QByteArray wav_of(const std::vector<float> &mono) {
	QByteArray pcm(int(mono.size()) * 4, Qt::Uninitialized);
	for (size_t i = 0; i < mono.size(); ++i) {
		const qint16 v = qint16(std::lround(std::clamp(mono[i], -1.0f, 1.0f) * 32000));
		std::memcpy(pcm.data() + 4 * i, &v, 2);
		std::memcpy(pcm.data() + 4 * i + 2, &v, 2);
	}
	return wav_from(pcm);
}

/* A beat whose tempo moves from `from` to `to` BPM over `seconds`, as a band
 * playing live does; every beat's frame is known. */
made_t drifting_beat(double from, double to, int seconds) {
	made_t made;
	made.mono.assign(size_t(seconds) * RATE, 0.0f);
	std::mt19937 noise(11);
	double at = 0.2 * RATE;
	for (int k = 0; at < double(made.mono.size()); ++k) {
		made.beats.push_back(at);
		add_hit(made.mono, at, k % 2 ? SNARE : KICK, noise);
		add_hit(made.mono, at, HAT, noise);
		const double bpm = from + (to - from) * at / double(made.mono.size());
		const double period = 60.0 * RATE / bpm;
		add_hit(made.mono, at + period / 2, HAT, noise);
		at += period;
	}
	return made;
}

/* A steady beat whose every hit is up to `jitter_ms` early or late, as a
 * drummer's are. */
made_t loose_beat(double bpm, double jitter_ms, int seconds) {
	made_t made;
	made.mono.assign(size_t(seconds) * RATE, 0.0f);
	std::mt19937 noise(13);
	std::uniform_real_distribution<double> off(-jitter_ms, jitter_ms);
	const double period = 60.0 * RATE / bpm;
	for (int k = 0;; ++k) {
		const double at = 0.1 * RATE + k * period;
		if (at >= double(made.mono.size())) break;
		made.beats.push_back(at);
		const double played = at + off(noise) * RATE / 1000;
		add_hit(made.mono, played, k % 2 ? SNARE : KICK, noise);
		add_hit(made.mono, played, HAT, noise);
		add_hit(made.mono, played + period / 2 + off(noise) * RATE / 1000, HAT, noise);
	}
	return made;
}

/* A key's chords, in MIDI notes, rooted between A3 and G#4: `kind` 0 and 1
 * the major's I IV V I and I V vi IV, 2 and 3 the minor's i iv v i and
 * i VI III VII. */
std::vector<std::vector<int>> progression(int pitch, int kind) {
	const int root = 57 + (pitch - 9 + 12) % 12;
	auto triad = [root](int degree, bool minor) { return std::vector<int>{ root + degree, root + degree + (minor ? 3 : 4), root + degree + 7 }; };
	if (kind == 0) return { triad(0, false), triad(5, false), triad(7, false), triad(0, false) };
	if (kind == 1) return { triad(0, false), triad(7, false), triad(9, true), triad(5, false) };
	if (kind == 2) return { triad(0, true), triad(5, true), triad(7, true), triad(0, true) };
	return { triad(0, true), triad(8, false), triad(3, false), triad(10, false) };
}

/* MIREX's weighting of a key found against the true one: 1 the same, 0.5
 * a fifth up or down in the same mode, 0.3 its relative, 0.2 its parallel,
 * 0 anything else. */
double mirex_score(int found, int truth) {
	if (found < 0) return 0;
	if (found == truth) return 1;
	const int fp = found % 12, tp = truth % 12;
	const bool fm = found >= 12, tm = truth >= 12;
	if (fm == tm && ((fp - tp + 12) % 12 == 7 || (tp - fp + 12) % 12 == 7)) return 0.5;
	if (!tm && fm && fp == (tp + 9) % 12) return 0.3;   /* C major's A minor */
	if (tm && !fm && fp == (tp + 3) % 12) return 0.3;   /* A minor's C major */
	if (fm != tm && fp == tp) return 0.2;
	return 0;
}

}   // namespace

class bench_test : public QObject {
	Q_OBJECT

private slots:
	void initTestCase();
	void output_latency();
	void a_play_press_sounds();
	void start_up();
	void analysis_speed();
	void cpu_per_deck();
	void underruns_of_four_decks();
	void tempo_accuracy();
	void key_accuracy();
	void cleanupTestCase();

private:
	void said(const QString &name, double value, const QString &unit);
	QString file_of(const QString &name, const std::vector<float> &mono);
	QString encoded(const QString &wav, const QString &name, const QStringList &codec);
	/* The MP3 the decks play (cpu_per_deck), made once. */
	QString deck_mp3();
	/* Waits `ms` with the event loop running, as a player's would. */
	static void wait(int ms) { QTest::qWait(ms); }

	QTemporaryDir m_dir;
	QString m_ffmpeg;
	QFile m_out;
	int64_t m_period_us = 10000;
	QString m_mp3;
};

void bench_test::said(const QString &name, double value, const QString &unit) {
	std::printf("bench: %s %.4g %s\n", qPrintable(name), value, qPrintable(unit));
	std::fflush(stdout);
	if (m_out.isOpen()) {
		m_out.write(QStringLiteral("%1\t%2\t%3\n").arg(name).arg(value, 0, 'g', 6).arg(unit).toUtf8());
		m_out.flush();
	}
}

QString bench_test::file_of(const QString &name, const std::vector<float> &mono) {
	const QString path = m_dir.filePath(name);
	QFile file(path);
	if (!file.open(QIODevice::WriteOnly) || file.write(wav_of(mono)) < 0) return QString();
	return path;
}

QString bench_test::encoded(const QString &wav, const QString &name, const QStringList &codec) {
	if (m_ffmpeg.isEmpty()) return QString();
	const QString path = m_dir.filePath(name);
	QProcess encode;
	encode.start(m_ffmpeg, QStringList{ "-nostdin", "-hide_banner", "-loglevel", "error", "-y", "-i", wav } + codec + QStringList{ path });
	if (!encode.waitForFinished(120000) || encode.exitCode() != 0) return QString();
	return path;
}

QString bench_test::deck_mp3() {
	if (!m_mp3.isEmpty() || m_ffmpeg.isEmpty()) return m_mp3;
	std::vector<float> mono = beat(124, 0.0, true, 40).mono;
	{
		const std::vector<float> harmony = chords(progression(0, 0), false);
		for (size_t i = 0; i < mono.size(); ++i) mono[i] += harmony[i % harmony.size()];
	}
	const QString wav = file_of(QStringLiteral("deck.wav"), mono);
	m_mp3 = encoded(wav, QStringLiteral("deck.mp3"), { "-c:a", "libmp3lame", "-b:a", "320k" });
	return m_mp3;
}

void bench_test::initTestCase() {
	QVERIFY(m_dir.isValid());
	m_ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
	const QString out = qEnvironmentVariable("SNURRA_BENCH_OUT");
	if (!out.isEmpty()) {
		m_out.setFileName(out);
		QVERIFY2(m_out.open(QIODevice::WriteOnly | QIODevice::Truncate), qPrintable(out));
	}
	QCOMPARE(qEnvironmentVariable("SNURRA_OUTPUT"), QStringLiteral("null"));
}

/*
 * What the engine says its latency is -- the time from a period rendered
 * to its first frame heard -- on the null output, and through ALSA as it
 * opens by default (40 ms asked, never fewer than three of the device's
 * periods), here on ALSA's null device, which grants what is asked; a
 * dmix of fixed 1024-frame periods grants three, 64 ms.
 */
void bench_test::output_latency() {
	{
		snurra_engine engine(QStringLiteral("null"), nullptr);
		said("latency.null.period", double(engine.period()) * 1000 / engine.rate(), "ms");
		said("latency.null.output", double(engine.latency_us()) / 1000, "ms");
		m_period_us = int64_t(engine.period()) * 1000000 / engine.rate();
	}
	qunsetenv("SNURRA_LATENCY_MS");
	std::unique_ptr<snurra_output> alsa = snurra_open_output(QStringLiteral("alsa:default"));
	if (!alsa) {
		qInfo("no ALSA output in this build, or no null device: its figure not measured");
		return;
	}
	said("latency.alsa_default.period", double(alsa->period()) * 1000 / alsa->rate(), "ms");
	said("latency.alsa_default.output", double(alsa->latency_us()) / 1000, "ms");
}

/*
 * A play press to its first frame: the deck loaded and paused, then played,
 * 60 times at random moments; when the callback that first advanced it ran
 * (its frames' moment less the output's latency), and when that is heard.
 * And a tune loaded and played at once, to its first frame.
 */
void bench_test::a_play_press_sounds() {
	made_t made = beat(124, 0.0, true, 30);
	const QString path = file_of(QStringLiteral("press.wav"), made.mono);
	QVERIFY(!path.isEmpty());
	snurra_engine engine(QStringLiteral("null"), nullptr);
	const int64_t latency = engine.latency_us();
	std::vector<double> rendered, heard, loaded;
	std::mt19937 when(3);
	std::uniform_int_distribution<int> pause(30, 90);
	for (int turn = 0; turn < 5; ++turn) {
		snurra_deck::start_t start;
		start.source = path;
		start.playing = true;
		const int64_t asked = snurra_clock_us();
		snurra_deck *deck = engine.add(start);
		int64_t frame = 0, us = 0, advanced = 0;
		for (int i = 0; i < 5000; ++i) {
			deck->last_rendered(frame, us, advanced);
			if (advanced > 0) break;
			std::this_thread::sleep_for(std::chrono::microseconds(200));
		}
		QVERIFY(advanced > 0);
		loaded.push_back(double(us - latency - asked) / 1000);
		if (turn == 0) {
			for (int press = 0; press < 60; ++press) {
				deck->set_playing(false);
				wait(pause(when));
				const int64_t pressed = snurra_clock_us();
				deck->set_playing(true);
				advanced = 0;
				for (int i = 0; i < 2500; ++i) {
					deck->last_rendered(frame, us, advanced);
					if (advanced > 0 && us - latency >= pressed - m_period_us) break;
					advanced = 0;
					std::this_thread::sleep_for(std::chrono::microseconds(100));
				}
				QVERIFY(advanced > 0);
				rendered.push_back(double(us - latency - pressed) / 1000);
				heard.push_back(double(us - pressed) / 1000);
			}
		}
		engine.retire(deck);
		QTRY_VERIFY_WITH_TIMEOUT(!engine.busy(), 3000);
	}
	said("press.rendered.median", median(rendered), "ms");
	said("press.rendered.p95", percentile(rendered, 0.95), "ms");
	said("press.rendered.max", percentile(rendered, 1), "ms");
	said("press.heard.median", median(heard), "ms");
	said("press.heard.max", percentile(heard, 1), "ms");
	said("load_and_play.rendered.median", median(loaded), "ms");
	said("load_and_play.rendered.max", percentile(loaded, 1), "ms");
}

/*
 * Process start to the first window painted (main.cpp, $SNURRA_SAY_SHOWN):
 * `snurra FILE`, and `snurra --dj DIR` over a folder of 40 tunes, each five
 * times, the first with nothing kept from before (cold) and the rest with
 * what the first kept. Offscreen, and on X through a private Xvfb where
 * $SNURRA_BENCH_DISPLAY names a display free for one (":91").
 */
void bench_test::start_up() {
	const QString bin = QStringLiteral(SNURRA_BIN);
	if (!QFileInfo(bin).isExecutable()) QSKIP("no player built");
	const QString music = m_dir.filePath(QStringLiteral("music"));
	QVERIFY(QDir().mkpath(music));
	{
		const std::vector<float> tune = beat(126, 0.0, true, 20).mono;
		const QByteArray bytes = wav_of(tune);
		for (int i = 0; i < 40; ++i) {
			QFile file(QDir(music).filePath(QStringLiteral("tune %1.wav").arg(i, 2, 10, QLatin1Char('0'))));
			QVERIFY(file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size());
		}
	}
	const QString one = QDir(music).filePath(QStringLiteral("tune 00.wav"));

	std::unique_ptr<QProcess> xvfb;
	QStringList platforms{ QStringLiteral("offscreen") };
	const QString display = qEnvironmentVariable("SNURRA_BENCH_DISPLAY");
	const QString xvfb_bin = QStandardPaths::findExecutable(QStringLiteral("Xvfb"));
	if (!display.isEmpty() && !xvfb_bin.isEmpty()) {
		xvfb = std::make_unique<QProcess>();
		xvfb->setProcessChannelMode(QProcess::MergedChannels);
		xvfb->start(xvfb_bin, { display, "-screen", "0", "1920x1080x24", "-nolisten", "tcp" });
		xvfb->waitForStarted(10000);
		const QString socket = QStringLiteral("/tmp/.X11-unix/X") + display.mid(1);
		QElapsedTimer up;
		for (up.start(); up.elapsed() < 10000 && xvfb->state() == QProcess::Running && !QFile::exists(socket);) wait(50);
		if (xvfb->state() == QProcess::Running && QFile::exists(socket))
			platforms << QStringLiteral("xcb");
		else
			qInfo("Xvfb did not start on %s: no figure on X (%s)", qPrintable(display), xvfb->readAll().constData());
	}

	struct way_t {
		QString name;
		QStringList args;
	};
	const std::vector<way_t> ways{ { QStringLiteral("file"), { one } }, { QStringLiteral("dj"), { QStringLiteral("--dj"), music } } };
	for (const QString &platform : platforms) {
		for (const way_t &way : ways) {
			QTemporaryDir home;
			QVERIFY(home.isValid());
			std::vector<double> warm;
			double cold = 0;
			for (int run = 0; run < 5; ++run) {
				QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
				env.insert("SNURRA_OUTPUT", "null");
				env.insert("SNURRA_SAY_SHOWN", "exit");
				env.insert("QT_QPA_PLATFORM", platform);
				if (platform == QLatin1String("xcb")) env.insert("DISPLAY", display);
				env.insert("XDG_CONFIG_HOME", home.filePath("config"));
				env.insert("XDG_DATA_HOME", home.filePath("data"));
				env.insert("XDG_CACHE_HOME", home.filePath("cache"));
				env.insert("SNURRA_CACHE", home.filePath("cache/snurra"));
				const QString runtime = home.filePath(QStringLiteral("run%1").arg(run));
				QDir().mkpath(runtime);
				QFile::setPermissions(runtime, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
				env.insert("XDG_RUNTIME_DIR", runtime);
				env.insert("SNURRA_RUNTIME_DIR", runtime);
				env.remove("DBUS_SESSION_BUS_ADDRESS");
				QProcess player;
				player.setProcessEnvironment(env);
				player.setProcessChannelMode(QProcess::SeparateChannels);
				const int64_t began = snurra_clock_us();
				player.start(bin, way.args);
				const bool ended = player.waitForFinished(30000);
				if (!ended) {
					player.kill();
					player.waitForFinished(5000);
				}
				const QByteArray err = player.readAllStandardError();
				const int at = err.indexOf("first window shown at ");
				/* Seen, if the program then hung on its way out. */
				QVERIFY2(at >= 0, err.constData());
				if (!ended) qInfo("%s did not end when asked, once shown", qPrintable(way.name));
				const int64_t shown = err.mid(at + 22).split(' ').value(0).toLongLong();
				const double ms = double(shown - began) / 1000;
				if (run == 0)
					cold = ms;
				else
					warm.push_back(ms);
			}
			said(QStringLiteral("startup.%1.%2.cold").arg(platform, way.name), cold, "ms");
			said(QStringLiteral("startup.%1.%2.warm").arg(platform, way.name), median(warm), "ms");
		}
	}
	if (xvfb) {
		xvfb->terminate();
		if (!xvfb->waitForFinished(5000)) xvfb->kill();
		xvfb->waitForFinished(5000);
	}
}

/*
 * Seconds of music analysed for each second of processor time, on four
 * minutes made here (a drum pattern at 126 BPM, chords in A minor over it):
 * the tempo alone at a glance and in full (snurra_glance_beats,
 * snurra_find_beats, from memory), and the scan's whole pipeline from the
 * file, quick and in full, step by step (beats, key, loudness and repeats
 * together; sections; catchiness; year; genre). Stems and lyrics are an
 * outside program's (Demucs, Whisper) and asked for by name: not here.
 */
void bench_test::analysis_speed() {
	constexpr int SECONDS = 240;
	std::vector<float> mono = beat(126, 0.13, true, SECONDS).mono;
	{
		const std::vector<float> harmony = chords(progression(9, 2), false);
		for (size_t i = 0; i < mono.size(); ++i) mono[i] += harmony[i % harmony.size()];
	}
	{
		memory_source source(mono);
		const double began = process_cpu_s();
		const snurra_beat_grid grid = snurra_glance_beats(source, RATE);
		const double spent = process_cpu_s() - began;
		QVERIFY(grid.valid());
		said("analysis.glance_beats.speed", SECONDS / spent, "x");
	}
	{
		memory_source source(mono);
		const double began = process_cpu_s();
		const snurra_beat_grid grid = snurra_find_beats(source, RATE);
		const double spent = process_cpu_s() - began;
		QVERIFY(grid.valid());
		said("analysis.find_beats.speed", SECONDS / spent, "x");
	}
	for (const snurra_scan_tier tier : { SNURRA_SCAN_QUICK, SNURRA_SCAN_FULL }) {
		const QString name = tier == SNURRA_SCAN_QUICK ? QStringLiteral("quick") : QStringLiteral("full");
		const QString path = file_of(QStringLiteral("scan-%1.wav").arg(name), mono);
		QVERIFY(!path.isEmpty());
		snurra_scans known;
		double last = process_cpu_s();
		const double began = last, began_wall = wall_s();
		snurra_scan_all().run(path, known, tier, {}, [&](const QStringList &names) {
			const double now = process_cpu_s();
			said(QStringLiteral("analysis.%1.%2.cpu").arg(name, names.join(QLatin1Char('+'))), now - last, "s");
			last = now;
		});
		const double spent = process_cpu_s() - began, took = wall_s() - began_wall;
		QVERIFY(known.contains(QStringLiteral("beats")) && known.contains(QStringLiteral("key")));
		said(QStringLiteral("analysis.%1.speed").arg(name), SECONDS / spent, "x");
		said(QStringLiteral("analysis.%1.wall_speed").arg(name), SECONDS / took, "x");
	}
}

/*
 * What a playing deck costs, the whole process's processor time over ten
 * seconds less that of the engine playing nothing, as per cent of one core
 * a deck: 1, 2 and 4 decks of an MP3 (320 kb/s) at its own tempo, at 1.08
 * without key lock and with it, and of a stem file (five FLAC streams, the
 * mix and four stems) with and without key lock.
 */
void bench_test::cpu_per_deck() {
	if (m_ffmpeg.isEmpty()) QSKIP("no ffmpeg to make the MP3 and the stem file with");
	std::vector<float> mono = beat(124, 0.0, true, 40).mono;
	{
		const std::vector<float> harmony = chords(progression(0, 0), false);
		for (size_t i = 0; i < mono.size(); ++i) mono[i] += harmony[i % harmony.size()];
	}
	const QString wav = file_of(QStringLiteral("deck.wav"), mono);
	const QString mp3 = deck_mp3();
	QVERIFY(!mp3.isEmpty());
	QString stems;
	{
		QStringList args{ "-i", wav, "-i", wav, "-i", wav, "-i", wav };
		for (int k = 0; k < 5; ++k) args << "-map" << QString::number(k);
		const QStringList names{ "drums", "bass", "other", "vocals" };
		for (int k = 0; k < 4; ++k) args << QStringLiteral("-metadata:s:a:%1").arg(k + 1) << QStringLiteral("title=") + names[k];
		args << "-c:a" << "flac";
		stems = encoded(wav, QStringLiteral("deck.stem.mka"), args);
		QVERIFY(!stems.isEmpty());
	}

	snurra_engine engine(QStringLiteral("null"), nullptr);
	constexpr double SPAN = 10;
	auto measure = [&](const std::function<void()> &during) {
		const double began = process_cpu_s(), began_wall = wall_s();
		QElapsedTimer clock;
		for (clock.start(); clock.elapsed() < SPAN * 1000;) {
			wait(50);
			if (during) during();
		}
		return (process_cpu_s() - began) / (wall_s() - began_wall);
	};
	const double idle = measure(nullptr);
	said("deck.engine_idle", idle * 100, "%core");

	struct way_t {
		QString name;
		QString file;
		bool stems;
		float tempo;
		bool key_lock;
	};
	const std::vector<way_t> ways{
		{ "mp3", mp3, false, 1.0f, false },
		{ "mp3_tempo", mp3, false, 1.08f, false },
		{ "mp3_key_lock", mp3, false, 1.08f, true },
		{ "stems", stems, true, 1.0f, false },
		{ "stems_key_lock", stems, true, 1.08f, true },
	};
	for (const way_t &way : ways) {
		for (int count : { 1, 2, 4 }) {
			std::vector<snurra_deck *> decks;
			for (int i = 0; i < count; ++i) {
				snurra_deck::start_t start;
				start.source = way.file;
				if (way.stems) start.stems = way.file;
				start.playing = true;
				snurra_deck *deck = engine.add(start);
				deck->set_tempo(way.tempo);
				deck->set_key_lock(way.key_lock);
				decks.push_back(deck);
			}
			for (snurra_deck *deck : decks) QTRY_VERIFY_WITH_TIMEOUT(deck->opened(), 10000);
			if (way.stems)
				for (snurra_deck *deck : decks) QTRY_COMPARE_WITH_TIMEOUT(deck->stem_count(), 4, 10000);
			wait(1000);   /* in, and read ahead */
			bool played = true;
			const double busy = measure([&] {
				for (snurra_deck *deck : decks) played = played && !deck->ended() && !deck->failed();
			});
			int64_t frame = 0, us = 0, advanced = 0;
			for (snurra_deck *deck : decks) {
				deck->last_rendered(frame, us, advanced);
				QVERIFY2(played && advanced > 0, qPrintable(way.name));
			}
			said(QStringLiteral("deck.%1.x%2").arg(way.name).arg(count), (busy - idle) * 100 / count, "%core/deck");
			for (snurra_deck *deck : decks) engine.retire(deck);
			QTRY_VERIFY_WITH_TIMEOUT(!engine.busy(), 5000);
		}
	}
}

/*
 * Dropouts at the period asked ($SNURRA_PERIOD_FRAMES; 480 frames
 * unless): four decks of the MP3 at 1.08 with key lock, the heaviest
 * ordinary load, for 60 s, as `snurra_output::underruns` counts them on
 * the null output -- a period rendered more than a period after it was
 * due, when a card buffering two would have run dry -- and the longest
 * render against the period's length. The figure dj-box's 128 frames
 * and two periods are held to (project.md {#period}).
 */
void bench_test::underruns_of_four_decks() {
	const QString mp3 = deck_mp3();
	if (mp3.isEmpty()) QSKIP("no ffmpeg to make the MP3 with");
	snurra_engine engine(QStringLiteral("null"), nullptr);
	std::vector<snurra_deck *> decks;
	for (int i = 0; i < 4; ++i) {
		snurra_deck::start_t start;
		start.source = mp3;
		start.playing = true;
		snurra_deck *deck = engine.add(start);
		deck->set_tempo(1.08f);
		deck->set_key_lock(true);
		decks.push_back(deck);
	}
	for (snurra_deck *deck : decks) QTRY_VERIFY_WITH_TIMEOUT(deck->opened(), 10000);
	wait(1000);   /* in, and read ahead */
	const int before = engine.underruns();
	const double began = process_cpu_s(), began_wall = wall_s();
	QElapsedTimer clock;
	bool played = true;
	/* The MP3 is 40 s; at 1.08 it ends in 37: played again from its start
	 * at 30, so the decks play throughout. */
	for (clock.start(); clock.elapsed() < 60000;) {
		wait(100);
		for (snurra_deck *deck : decks) {
			played = played && !deck->failed();
			int64_t frame = 0, us = 0, advanced = 0;
			deck->last_rendered(frame, us, advanced);
			if (frame > int64_t(30) * engine.rate()) deck->seek(0);
		}
	}
	const double busy = (process_cpu_s() - began) / (wall_s() - began_wall);
	const int underruns = engine.underruns() - before;
	QVERIFY(played);
	for (snurra_deck *deck : decks) QVERIFY(!deck->ended());
	const double period_ms = double(engine.period()) * 1000 / engine.rate();
	said("underruns.period", engine.period(), "frames");
	said("underruns.four_decks_key_lock.60s", underruns, "underruns");
	said("underruns.four_decks_key_lock.cpu", busy * 100, "%core");
	said("underruns.worst_render", double(engine.worst_render_us()) / 1000, "ms");
	said("underruns.worst_render_of_period", 100.0 * double(engine.worst_render_us()) / 1000 / period_ms, "%");
	for (snurra_deck *deck : decks) engine.retire(deck);
	QTRY_VERIFY_WITH_TIMEOUT(!engine.busy(), 5000);
}

/*
 * The tempo, in full and at a glance, on two minutes of a drum pattern at
 * every 5 BPM from 70 to 180 and at fractional tempos, each starting at a
 * moment of its own; a beat played loosely (every hit within 15 ms of its
 * place); and beats whose tempo drifts by 2 % over the track. Right is
 * within 0.05 BPM of the truth -- what a display of two decimals shows --
 * for a steady beat, and within 0.5 % of the drifting one's mean; a half
 * or a double is counted apart, and the mean error is of those read right.
 * And how far the full grid's lines are from the true beats, where its
 * tempo is right.
 */
void bench_test::tempo_accuracy() {
	std::mt19937 when(5);
	std::uniform_real_distribution<double> first(0.0, 0.9);
	std::vector<double> tempos;
	for (int t = 70; t <= 180; t += 5) tempos.push_back(t);
	for (double t : { 87.5, 93.3, 117.65, 123.4, 127.3, 132.7, 136.1, 143.9, 171.5, 174.2 }) tempos.push_back(t);
	QStringList missed;
	int steady_count = 0, full_right = 0, glance_right = 0, full_octave = 0, glance_octave = 0;
	double full_error_sum = 0, glance_error_sum = 0, worst_line = 0, line_sum = 0;
	int lines = 0;
	/* The error summed over the tempos read right: one read as its half
	 * is counted as an octave, not as 60 BPM off. */
	auto judge = [&](const snurra_beat_grid &grid, double truth, double tolerance, int &right, int &octave, double &error_sum) {
		const double found = grid.bpm();
		const double error = std::abs(found - truth);
		if (error <= tolerance) {
			++right;
			error_sum += error;
		} else if (std::abs(found - 2 * truth) <= 2 * tolerance || std::abs(found - truth / 2) <= tolerance / 2)
			++octave;
		return found;
	};
	for (double bpm : tempos) {
		made_t made = beat(bpm, first(when), true, 120);
		memory_source whole(made.mono), glanced(made.mono);
		const snurra_beat_grid full = snurra_find_beats(whole, RATE), glance = snurra_glance_beats(glanced, RATE);
		++steady_count;
		const double f = judge(full, bpm, 0.05, full_right, full_octave, full_error_sum);
		const double g = judge(glance, bpm, 0.05, glance_right, glance_octave, glance_error_sum);
		if (std::abs(f - bpm) > 0.05) missed << QString::number(bpm);
		if (full.valid() && std::abs(f - bpm) <= 0.05)
			for (double at : made.beats) {
				const double k = std::round((at - full.first) / full.period);
				const double ms = std::abs(full.first + k * full.period - at) / RATE * 1000;
				worst_line = std::max(worst_line, ms);
				line_sum += ms;
				++lines;
			}
		qInfo("%.2f BPM: full %.3f, glance %.3f", bpm, f, g);
	}
	said("tempo.steady.cases", steady_count, "");
	said("tempo.steady.full.right", 100.0 * full_right / steady_count, "%");
	said("tempo.steady.full.octave", 100.0 * full_octave / steady_count, "%");
	said("tempo.steady.full.mean_error", full_right ? full_error_sum / full_right : -1, "BPM");
	said("tempo.steady.glance.right", 100.0 * glance_right / steady_count, "%");
	said("tempo.steady.glance.octave", 100.0 * glance_octave / steady_count, "%");
	said("tempo.steady.glance.mean_error", glance_right ? glance_error_sum / glance_right : -1, "BPM");
	said("tempo.steady.full.beat_error.mean", lines ? line_sum / lines : -1, "ms");
	said("tempo.steady.full.beat_error.worst", worst_line, "ms");
	qInfo("read wrong in full: %s BPM", qPrintable(missed.join(QStringLiteral(", "))));

	int loose_right = 0, loose_count = 0, drift_right = 0, drift_count = 0, octave = 0;
	double loose_error = 0, drift_error = 0;
	for (double bpm : { 90.0, 110.0, 124.0, 140.0, 170.0 }) {
		made_t made = loose_beat(bpm, 15, 120);
		memory_source source(made.mono);
		const snurra_beat_grid grid = snurra_find_beats(source, RATE);
		++loose_count;
		const double f = judge(grid, bpm, 0.05, loose_right, octave, loose_error);
		qInfo("%.2f BPM played loosely: %.3f", bpm, f);
	}
	for (double bpm : { 90.0, 110.0, 124.0, 140.0, 170.0 }) {
		made_t made = drifting_beat(bpm * 0.99, bpm * 1.01, 120);
		memory_source source(made.mono);
		const snurra_beat_grid grid = snurra_find_beats(source, RATE);
		++drift_count;
		const double f = judge(grid, bpm, bpm * 0.005, drift_right, octave, drift_error);
		qInfo("%.2f BPM drifting 2 %%: %.3f", bpm, f);
	}
	said("tempo.loose.right", 100.0 * loose_right / loose_count, "%");
	said("tempo.loose.mean_error", loose_right ? loose_error / loose_right : -1, "BPM");
	said("tempo.drift.right", 100.0 * drift_right / drift_count, "%");
	said("tempo.drift.mean_error", drift_right ? drift_error / drift_right : -1, "BPM");
	QVERIFY(steady_count > 0);
}

/*
 * The key, in full and at a glance, of every major and minor key, two
 * progressions each, with and without a drum loop under them: per cent
 * exactly right, and MIREX's weighted score (a fifth off half right, the
 * relative 0.3, the parallel 0.2), which published comparisons use.
 */
void bench_test::key_accuracy() {
	int cases = 0, full_right = 0, glance_right = 0;
	int by_variant_cases[2] = {}, by_variant_right[2] = {};
	double full_score = 0, glance_score = 0;
	for (int key = 0; key < 24; ++key) {
		for (int variant = 0; variant < 2; ++variant) {
			for (bool drums : { false, true }) {
				const int pitch = key % 12;
				const bool minor = key >= 12;
				const std::vector<float> mono = chords(progression(pitch, (minor ? 2 : 0) + variant), drums);
				memory_source whole(mono), glanced(mono);
				const snurra_beat_grid full = snurra_find_beats(whole, RATE), glance = snurra_glance_beats(glanced, RATE);
				++cases;
				full_right += full.key == key;
				++by_variant_cases[variant];
				by_variant_right[variant] += full.key == key;
				glance_right += glance.key == key;
				full_score += mirex_score(full.key, key);
				glance_score += mirex_score(glance.key, key);
				if (full.key != key)
					qInfo("%s (%d%s): found %s", qPrintable(snurra_key_name(key)), variant, drums ? ", drums" : "", qPrintable(snurra_key_name(full.key)));
			}
		}
	}
	said("key.cases", cases, "");
	said("key.full.right", 100.0 * full_right / cases, "%");
	said("key.full.mirex", 100.0 * full_score / cases, "%");
	/* I IV V I and i iv v i; I V vi IV and i VI III VII, whose minor is its
	 * relative major's vi IV I V -- the same chords begun elsewhere. */
	said("key.full.right.cadence", 100.0 * by_variant_right[0] / by_variant_cases[0], "%");
	said("key.full.right.pop", 100.0 * by_variant_right[1] / by_variant_cases[1], "%");
	said("key.glance.right", 100.0 * glance_right / cases, "%");
	said("key.glance.mirex", 100.0 * glance_score / cases, "%");
}

void bench_test::cleanupTestCase() {
	if (m_out.isOpen()) m_out.close();
}

int run_bench_tests(int argc, char **argv) {
	bench_test test;
	return QTest::qExec(&test, argc, argv);
}

#include "bench_test.moc"
