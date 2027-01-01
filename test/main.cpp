/* Every suite in one binary, so `make test` builds and runs one thing. */
#include <cstdio>
#include <QFile>
#include <QApplication>
#include <QElapsedTimer>
#include <QFileInfo>

#include "crash_trace.h"
#include "qtkit/qtkit_finger.h"
#include "qtkit/qtkit_plain.h"
#include <QSettings>
#include <QDir>
#include <QTemporaryDir>

#include <algorithm>
#include <cstring>
#include <thread>
#include <vector>

#include <sys/resource.h>
#ifdef __GLIBC__
#include <csignal>
#include <execinfo.h>
#include <unistd.h>
#endif

#include "snurra/scanner.h"
#include "snurra/store.h"

int run_handover_tests(int argc, char **argv);
int run_codec_tests(int argc, char **argv);
int run_deck_tests(int argc, char **argv);
int run_bass_tests(int argc, char **argv);
int run_drum_tests(int argc, char **argv);
int run_known_tests(int argc, char **argv);
int run_sound_fx_tests(int argc, char **argv);
int run_broadcast_tests(int argc, char **argv);
int run_headroom_tests(int argc, char **argv);
int run_input_tests(int argc, char **argv);
int run_onward_tests(int argc, char **argv);
int run_chord_tests(int argc, char **argv);
int run_voice_tests(int argc, char **argv);
int run_pattern_tests(int argc, char **argv);
int run_scan_tests(int argc, char **argv);
int run_embed_tests(int argc, char **argv);
int run_video_tests(int argc, char **argv);
int run_beats_tests(int argc, char **argv);
int run_subtitles_tests(int argc, char **argv);
int run_estate_tests(int argc, char **argv);
int run_bench_tests(int argc, char **argv);

int main(int argc, char **argv) {
	/* This binary as a program that crashes, started by
	 * scan_test::a_crash_says_where_it_stood: a write to nowhere, or by abort(). */
	if (const QByteArray how = qgetenv("SNURRA_TEST_CRASH"); !how.isEmpty()) {
		snurra_trace_crashes("under test");
		if (how == "abort") abort();
		volatile int *volatile nowhere = nullptr;
		*nowhere = 1;
	}
	/*
	 * No debugger on a crash, set here rather than in the Makefile so it
	 * holds for whoever runs the binary directly -- which is who chases a
	 * crash. QtTest's handler attaches gdb; in this suite it re-faulted
	 * and re-attached 361 times in 281 s before an outer timeout ended it.
	 */
	qputenv("QTEST_DISABLE_STACK_DUMP", "1");
	/*
	 * No file this run or its children write -- the log its output is
	 * sent to included -- grows past 256 MB: SIGXFSZ ends it there. A
	 * sabotaged run hung in a destructor while printing, ignored the
	 * SIGTERM of the timeout around it, and wrote 4.3 GB into its log in
	 * three minutes, filling / for every session on the machine
	 * (2026-11-13). Here, so it holds for a run started by hand too.
	 */
	const struct rlimit cap { 256ul << 20, 256ul << 20 };
	setrlimit(RLIMIT_FSIZE, &cap);
	const struct rlimit no_core { 0, 0 };
	setrlimit(RLIMIT_CORE, &no_core);
	/* Widgets for the embedding tests, on no screen at all. */
	if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) qputenv("QT_QPA_PLATFORM", "offscreen");
	/* Beat grids are kept in the user's cache (beats.h); a run keeps its
	 * own, removed when it ends, and never touches the person's. Here, so
	 * the processes the tests start inherit it. */
	QTemporaryDir cache;
	/*
	 * In a folder of its own, not beside the music folder below: a folder
	 * tree opened to the music lists what is beside it, and Qt reads each
	 * file there for its icon -- the store's snurra.db and its -wal and
	 * -shm among them. Closing any descriptor of a file ends every POSIX
	 * lock the process holds on it, SQLite's included, so a snurra the
	 * tests started next found the store unused, checkpointed it and
	 * deleted its WAL under this process's connections: from then on
	 * "file is not a database", nothing kept, and four of scan_test's
	 * tests failed in the full run alone (2026-12-25; the layout test's
	 * Traktor folder tree, then video_test's MPRIS players).
	 */
	QDir(cache.path()).mkpath(QStringLiteral("cache"));
	qputenv("SNURRA_CACHE", (cache.path() + QStringLiteral("/cache")).toLocal8Bit());
	/* And a music folder of its own: a library with no folder chosen read
	 * the person's ~/Music, and a recording made with no folder went into
	 * ~/Music/snurra (2026-12-24, the library's UI pass). */
	QDir(cache.path()).mkpath(QStringLiteral("music"));
	qputenv("SNURRA_MUSIC", (cache.path() + QStringLiteral("/music")).toLocal8Bit());
	/*
	 * And no sound of its own, whatever a test forgets: two of them made an
	 * engine without naming an output and played half a second into the
	 * holder's amplifier at every run, which three seconds switch on
	 * (2026-12-17; the machine's own log of who opened the card found it).
	 * snurra's output is none unless a test names one, and ALSA's default
	 * is none for all that is started from here; a test that plays through
	 * the loopback card brings a configuration of its own.
	 */
	qputenv("SNURRA_OUTPUT", "null");
	/* Nor a microphone of the person's opened: none unless a test names it. */
	qputenv("SNURRA_INPUT", "none");
	{
		QFile silent(cache.path() + QStringLiteral("/silent-alsa.conf"));
		if (!silent.open(QIODevice::WriteOnly)
		    || silent.write("</usr/share/alsa/alsa.conf>\npcm.!default { type null }\npcm.!sysdefault { type null }\npcm.!dmix { type null }\n") < 0) {
			std::fprintf(stderr, "snurra-tests: no silent ALSA configuration could be written; not run\n");
			return 1;
		}
	}
	qputenv("ALSA_CONFIG_PATH", (cache.path() + QStringLiteral("/silent-alsa.conf")).toLocal8Bit());
	/* And its own settings, for the same reason: a test that sets or clears
	 * one -- the AcoustID key's absence, a library folder remembered --
	 * would otherwise write the person's ~/.config/snurra/snurra.conf.
	 * Through XDG_CONFIG_HOME, which the processes the tests start take too. */
	const QString settings = cache.path() + QStringLiteral("/config");
	QDir().mkpath(settings);
	qputenv("XDG_CONFIG_HOME", settings.toLocal8Bit());
	/* And the person's data -- hot cues (tile.h) -- in the same place. */
	qputenv("XDG_DATA_HOME", (cache.path() + QStringLiteral("/data")).toLocal8Bit());
	/* No session bus: a tile playing a film offscreen asks the portal to
	 * keep the screen on (tile.cpp), and a run on the person's desktop
	 * would hold their real one. The test that wants a bus starts its own. */
	qunsetenv("DBUS_SESSION_BUS_ADDRESS");
	QApplication app(argc, argv);
	/* As the player has it (main.cpp): labels and tooltips plain. */
	qtkit_show_words_as_written(app);
	/* And lists scrolled by a finger, as main.cpp's qtkit_start() has
	 * them: a mouse is left as it was, so only a finger's tests see it. */
	qtkit_scroll_lists_by_finger(app);
	/* Tunes left at their own levels: the trains' and stacks' tests
	 * measure exact levels on files that would otherwise be trimmed to
	 * -14 LUFS once analysed. The level match's own test turns it on. */
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("loudness/match"), false);
	/* Nor anything glanced at because it is in sight: its own test asks. */
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("scan/quick"), false);
	/* No lyrics made by themselves: where Demucs and Whisper are, every
	 * tune a test loads would start them. */
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("screen/make_on_load"), false);
	/* Nor a library scanned ahead, its lyrics by Demucs and Whisper on the
	 * graphics card of the machine that runs the suite. */
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("scan/ahead"), false);
	/* Nor what is found written beside the tunes: the test of it asks. */
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("scan/beside"), false);
	/*
	 * And no crash handler at all: a crash ends the run there. A double
	 * free in a reader thread (2026-11-14) set QtTest's handler printing
	 * "Received signal 6" 2.4 million times, until the 256 MB cap above
	 * ended it -- the cap held, and the handler was what wrote. Given to
	 * every class, as QtTest takes it, unless it was given already.
	 */
#ifdef __GLIBC__
	/* But where it was: a crash on the NAS, once in nine runs, left not a
	 * word (2026-12-31). Once, the signal then ending it as it would have;
	 * the addresses are for addr2line. */
	{
		void *warm[1];
		backtrace(warm, 1);   /* its library loaded here, not in the handler */
		struct sigaction where = {};
		where.sa_flags = SA_RESETHAND | SA_NODEFER;
		where.sa_handler = [](int number) {
			void *calls[60];
			const int count = backtrace(calls, 60);
			static const char said[] = "snurra-tests: crashed, called from:\n";
			if (write(STDERR_FILENO, said, sizeof said - 1) > 0) backtrace_symbols_fd(calls, count, STDERR_FILENO);
			raise(number);
		};
		for (int number : { SIGSEGV, SIGBUS, SIGFPE, SIGILL, SIGABRT }) sigaction(number, &where, nullptr);
	}
#endif
	std::vector<char *> given(argv, argv + argc);
	static char no_handler[] = "-nocrashhandler";
	if (std::none_of(given.begin(), given.end(), [](const char *a) { return std::strcmp(a, no_handler) == 0; }))
		given.insert(given.begin() + 1, no_handler);
	argc = int(given.size());
	given.push_back(nullptr);
	argv = given.data();
	/* One class alone, for a script that runs one test of it
	 * (test/estate_two_hosts.py): the others would fail its name. */
	if (qEnvironmentVariable("SNURRA_TEST_CLASS") == QLatin1String("estate")) return run_estate_tests(argc, argv);
	/* The figures (bench_test.cpp), only where asked for: `make bench`. */
	if (qEnvironmentVariable("SNURRA_TEST_CLASS") == QLatin1String("bench")) return run_bench_tests(argc, argv);
	/* Another snurra on the store: what it sees of one path, kept by
	 * scan_test::the_store_keeps_its_locks_while_its_folder_is_looked_into,
	 * on a thread whose ending closes its connection as a snurra's do --
	 * in the cache of the run that asked, not the one made above. */
	if (const QString kept = qEnvironmentVariable("SNURRA_TEST_STORE_SEES"); !kept.isEmpty()) {
		qputenv("SNURRA_CACHE", qgetenv("SNURRA_TEST_STORE_IN"));
		bool seen = false;
		std::thread([&seen, &kept] {
			QString stamp;
			QByteArray json;
			seen = snurra_stored_scans(kept, stamp, json);
		}).join();
		return seen ? 0 : 3;
	}
#ifdef CONFIG_SNURRA_FOLLOWERS
	/* Left while a tune is separated: what
	 * scan_test::a_program_left_while_it_scans_ends starts. */
	if (const QString tune = qEnvironmentVariable("SNURRA_TEST_LEAVING"); !tune.isEmpty()) {
		snurra_scanner::shared().scan({ tune }, { QStringLiteral("stems") });
		QElapsedTimer waited;
		for (waited.start(); !QFileInfo::exists(tune + QStringLiteral(".begun")) && waited.elapsed() < 20000;) app.processEvents(QEventLoop::AllEvents, 20);
		return QFileInfo::exists(tune + QStringLiteral(".begun")) ? 0 : 7;
	}
	if (qEnvironmentVariable("SNURRA_TEST_CLASS") == QLatin1String("handover")) return run_handover_tests(argc, argv);
	if (qEnvironmentVariable("SNURRA_TEST_CLASS") == QLatin1String("deck")) return run_deck_tests(argc, argv);
	if (qEnvironmentVariable("SNURRA_TEST_CLASS") == QLatin1String("codec")) return run_codec_tests(argc, argv);
	if (qEnvironmentVariable("SNURRA_TEST_CLASS") == QLatin1String("bass")) return run_bass_tests(argc, argv);
	if (qEnvironmentVariable("SNURRA_TEST_CLASS") == QLatin1String("drum")) return run_drum_tests(argc, argv);
	if (qEnvironmentVariable("SNURRA_TEST_CLASS") == QLatin1String("chord")) return run_chord_tests(argc, argv);
	if (qEnvironmentVariable("SNURRA_TEST_CLASS") == QLatin1String("voice")) return run_voice_tests(argc, argv);
	if (qEnvironmentVariable("SNURRA_TEST_CLASS") == QLatin1String("pattern")) return run_pattern_tests(argc, argv);
#endif
#ifdef CONFIG_SNURRA_FX
	if (qEnvironmentVariable("SNURRA_TEST_CLASS") == QLatin1String("sound_fx")) return run_sound_fx_tests(argc, argv);
#endif
#ifdef CONFIG_SNURRA_BROADCAST
	if (qEnvironmentVariable("SNURRA_TEST_CLASS") == QLatin1String("broadcast")) return run_broadcast_tests(argc, argv);
#endif
#ifdef CONFIG_SNURRA_KNOWN
	if (qEnvironmentVariable("SNURRA_TEST_CLASS") == QLatin1String("known")) return run_known_tests(argc, argv);
#endif
	if (qEnvironmentVariable("SNURRA_TEST_CLASS") == QLatin1String("headroom")) return run_headroom_tests(argc, argv);
	if (qEnvironmentVariable("SNURRA_TEST_CLASS") == QLatin1String("input")) return run_input_tests(argc, argv);
	if (qEnvironmentVariable("SNURRA_TEST_CLASS") == QLatin1String("subtitles")) return run_subtitles_tests(argc, argv);
	if (qEnvironmentVariable("SNURRA_TEST_CLASS") == QLatin1String("onward")) return run_onward_tests(argc, argv);
	if (qEnvironmentVariable("SNURRA_TEST_CLASS") == QLatin1String("beats")) return run_beats_tests(argc, argv);
	if (qEnvironmentVariable("SNURRA_TEST_CLASS") == QLatin1String("embed")) return run_embed_tests(argc, argv);
	if (qEnvironmentVariable("SNURRA_TEST_CLASS") == QLatin1String("scan")) return run_scan_tests(argc, argv);
	if (qEnvironmentVariable("SNURRA_TEST_CLASS") == QLatin1String("video")) return run_video_tests(argc, argv);
	const int handover = run_handover_tests(argc, argv);
	const int codec = run_codec_tests(argc, argv);
	const int deck = run_deck_tests(argc, argv);
	const int embed = run_embed_tests(argc, argv);
	const int video = run_video_tests(argc, argv);
	const int beats = run_beats_tests(argc, argv);
	const int scan = run_scan_tests(argc, argv);
	const int subtitles = run_subtitles_tests(argc, argv);
	const int estate = run_estate_tests(argc, argv);
	const int headroom = run_headroom_tests(argc, argv);
	const int input = run_input_tests(argc, argv);
	const int onward = run_onward_tests(argc, argv);
#ifdef CONFIG_SNURRA_FOLLOWERS
	const int bass = run_bass_tests(argc, argv);
	const int drum = run_drum_tests(argc, argv);
	const int chord = run_chord_tests(argc, argv);
	const int voice = run_voice_tests(argc, argv);
	const int pattern = run_pattern_tests(argc, argv);
#else
	const int bass = 0, drum = 0, chord = 0, voice = 0, pattern = 0;
#endif
#ifdef CONFIG_SNURRA_FX
	const int sound_fx = run_sound_fx_tests(argc, argv);
#else
	const int sound_fx = 0;
#endif
#ifdef CONFIG_SNURRA_KNOWN
	const int known = run_known_tests(argc, argv);
#else
	const int known = 0;
#endif
#ifdef CONFIG_SNURRA_BROADCAST
	const int broadcast = run_broadcast_tests(argc, argv);
#else
	const int broadcast = 0;
#endif
	return broadcast || known || handover || codec || deck || embed || video || beats || scan || subtitles || estate || bass || drum || chord || sound_fx || headroom || input || onward || voice || pattern ? 1 : 0;
}
