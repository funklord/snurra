#include <thread>
/*
 * The scans (scan.h): the pipeline's rules on made steps that cost nothing
 * -- the order, what a better input makes stale, quick filling in and full
 * taking its place -- then snurra's own on tunes made here.
 */
#include <QFileDialog>
#include <csignal>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QXmlStreamReader>
#include <QtTest>

#include <atomic>
#include <cmath>
#include <random>

#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

#include "snurra/sexpr.h"
#include "snurra/notes.h"
#include "snurra/beat_map.h"
#include "snurra/app_state.h"
#include "snurra/file_dialog.h"
#include "snurra/hot_cues.h"
#include "snurra/library.h"
#include "snurra/scan.h"
#include "snurra/scan_export.h"
#include "snurra/scan_steps.h"
#include "snurra/balance.h"
#include "snurra/beats.h"
#include "snurra/beside.h"
#include "snurra/deck.h"
#include "snurra/lyrics.h"
#include "snurra/scanner.h"
#include "snurra/motion.h"
#include "snurra/separate.h"
#include "snurra/name_order.h"
#include "snurra/song_match.h"
#include "snurra/store.h"
#include "snurra/source.h"
#include "snurra/genre.h"
#include "snurra/strikes.h"
#include "snurra/year.h"
#include "snurra/energy.h"
#include "struck_tune.h"
#include "test_bytes.h"

namespace {
/* A step that says what it was made of: "quick a", "full b(full a)". */
snurra_scan_step step_of(const QString &name, const QStringList &needs, const QStringList &uses, int quick, int full, QStringList *ran) {
	snurra_scan_step step;
	step.name = name;
	step.gives = { { name, quick, full } };
	step.needs = needs;
	step.uses = uses;
	auto make = [=](const QString &tier) {
		return [=](const snurra_scan_input &input, QHash<QString, QJsonObject> &made) {
			QStringList of;
			for (const QString &one : needs + uses)
				if (input.known.contains(one)) of << input.value(one).value(QLatin1String("said")).toString();
			if (ran) *ran << tier + QLatin1Char(' ') + name;
			made.insert(name, { { QStringLiteral("said"), tier + QLatin1Char(' ') + name + (of.isEmpty() ? QString() : QLatin1Char('(') + of.join(QLatin1Char(',')) + QLatin1Char(')')) } });
			return true;
		};
	};
	if (quick) step.quick = make(QStringLiteral("quick"));
	if (full) step.full = make(QStringLiteral("full"));
	return step;
}

QString said(const snurra_scans &known, const char *name) { return known.value(QLatin1String(name)).value.value(QLatin1String("said")).toString(); }
}

class scan_test : public QObject {
	Q_OBJECT
private slots:
	/*
	 * Songs told by name (song_match.h, #song-list), each case one met in
	 * a real library and its names made up: any length of the original
	 * is the song, a remix is its own, and a word in common proves nothing.
	 */
	void a_song_is_told_by_its_name_and_its_version() {
		const QList<snurra_song_file> files{
			{ QStringLiteral("/m/a/03 - Velvet Harbour - Low Tide (Extended Mix).flac"), {}, {} },
			{ QStringLiteral("/m/a/Orrin_Vale_-_Don_t_Look_Now_Original_Mix_Quay_Records-[a1B2c3D4e5F].opus"), {}, {} },
			{ QStringLiteral("/m/a/Orrin Vale - Paper Moons (Tessa Quill Extended Remix).mp3"), {}, {} },
			{ QStringLiteral("/m/a/Mira_Holt_Otto_Penn_-_Me_You-[a1B2c3D4e5F].m4a"), {}, {} },
			{ QStringLiteral("/m/a/Nils Brandt - You Never Said.mp3"), {}, {} },
			{ QStringLiteral("/m/Brass Lantern/1994 - Harbour/07 - Undertow.flac"), {}, {} },
			{ QStringLiteral("/m/b/track07.flac"), QStringLiteral("S\u00f8ren \u00c6sk"), QStringLiteral("1998") },
			{ QStringLiteral("/m/b/The Cover Band - Low Tide.mp3"), {}, {} },
			{ QStringLiteral("/m/b/Sunshine.mp3"), {}, {} },
			{ QStringLiteral("/m/b/The Long Way Down To Sea.mp3"), {}, {} },
			{ QStringLiteral("/m/b/\u0416\u0430\u0440\u0430 - \u041c\u043e\u0440\u0435.mp3"), {}, {} },
			{ QStringLiteral("/m/b/Kosta - Ayva (Kosta '95 Mix).mp3"), {}, {} },
			{ QStringLiteral("/m/b/Pale_Kites_Slow_Rain-[a1B2c3D4e5F].opus"), {}, {} },
			{ QStringLiteral("/m/b/Juno_Reed_-_Ember_House_Music-[a1B2c3D4e5F].opus"), {}, {} },
		};
		const snurra_song_matcher among(files);
		const struct {
			const char *artist, *title;
			snurra_song_answer::have_t have;
			int file;
		} asked[] = {
			{ "Velvet Harbour", "Low Tide", snurra_song_answer::held, 0 },
			{ "Velvet Harbour", "Low Tide (Radio Edit)", snurra_song_answer::held, 0 },
			{ "The Velvet Harbor", "Low Tide - 2011 Remaster", snurra_song_answer::held, 0 },
			{ "Velvet Harbour", "Low Tide (Otto Penn Remix)", snurra_song_answer::other_version, 0 },
			{ "Orrin Vale", "Don't Look Now", snurra_song_answer::held, 1 },
			{ "Orrin Vale", "Paper Moons", snurra_song_answer::other_version, 2 },
			{ "Orrin Vale & Tessa Quill", "Paper Moons (Tessa Quill Remix) [Radio Edit]", snurra_song_answer::held, 2 },
			{ "Mira Holt & Otto Penn", "Me & You (feat. Juno Reed)", snurra_song_answer::held, 3 },
			{ "Nils Brandt", "You", snurra_song_answer::missing, -1 },
			{ "Nils Brandt", "Never Said You", snurra_song_answer::missing, -1 },
			{ "Brass Lantern", "Undertow", snurra_song_answer::held, 5 },
			{ "S\u00f8ren \u00c6sk", "1998", snurra_song_answer::held, 6 },
			{ "Soren Aesk", "1999", snurra_song_answer::missing, -1 },
			{ "Nobody", "Sunshine", snurra_song_answer::missing, -1 },
			{ "Nobody", "The Long Way Down to Sea", snurra_song_answer::unsure, 9 },
			{ "\u0416\u0430\u0440\u0430", "\u041c\u043e\u0440\u0435", snurra_song_answer::held, 10 },
			{ "\u0416\u0430\u0440\u0430", "\u041d\u0435\u0431\u043e", snurra_song_answer::missing, -1 },
			{ "Kosta", "Ayva", snurra_song_answer::other_version, 11 },
			{ "Pale Kites", "Slow Rain", snurra_song_answer::held, 12 },
			{ "Juno Reed", "Ember", snurra_song_answer::unsure, 13 },
			{ "Velvet Harbour", "", snurra_song_answer::missing, -1 },
			{ "", "", snurra_song_answer::missing, -1 },
			{ "((", "- (", snurra_song_answer::missing, -1 },
		};
		QStringList wrong;
		for (const auto &one : asked) {
			const snurra_song_answer got = among.find({ QString::fromUtf8(one.artist), QString::fromUtf8(one.title) });
			const QString path = one.file < 0 ? QString() : files.at(one.file).path;
			if (got.have != one.have || got.path != path)
				wrong << QStringLiteral("%1 - %2: %3 by %4").arg(QString::fromUtf8(one.artist), QString::fromUtf8(one.title)).arg(int(got.have)).arg(got.path);
		}
		QVERIFY2(wrong.isEmpty(), qPrintable(wrong.join(QLatin1Char('\n'))));
	}

	/* The lists people have (song_match.h): columns in any order, quoted,
	 * in UTF-16; a playlist's names; lines numbered or timed. */
	void a_list_of_songs_is_read_however_it_is_written() {
		QTemporaryDir dir;
		auto read = [&](const char *name, const QByteArray &bytes, int *passed = nullptr, QString *why = nullptr) {
			QFile out(dir.filePath(QLatin1String(name)));
			if (out.open(QIODevice::WriteOnly)) out.write(bytes);
			out.close();
			QStringList said;
			for (const snurra_song &one : snurra_read_songs(out.fileName(), why, passed)) said << one.artist + QLatin1Char('|') + one.title;
			return said;
		};
		const QStringList two{ QStringLiteral("Vale, Orrin|Say \"No\""), QStringLiteral("Kosta|Ayva") };
		QCOMPARE(read("a.csv", "\xef\xbb\xbfIndex,Title,Artist\r\n1,\"Say \"\"No\"\"\",\"Vale, Orrin\"\r\n\r\n2,Ayva,Kosta\r\n"), two);
		const QString table = QStringLiteral("#\tTrack Title\tArtist\r\n1\tAyva\tKosta\r\n");
		QByteArray wide("\xff\xfe", 2);
		for (const QChar one : table) wide += QByteArray(1, char(one.unicode() & 0xff)) + QByteArray(1, char(one.unicode() >> 8));
		QCOMPARE(read("b.txt", wide), QStringList({ QStringLiteral("Kosta|Ayva") }));
		QCOMPARE(read("c.m3u8", "#EXTM3U\n#EXTINF:200,Kosta - Ayva\n/x/1.mp3\n/x/03 Orrin_Vale_-_Dusk.mp3\n"),
		         QStringList({ QStringLiteral("Kosta|Ayva"), QStringLiteral("03 Orrin Vale|Dusk") }));
		int passed = 0;
		QCOMPARE(read("d.txt", "My night\n1. Kosta - Ayva\n21:04:10  0:00  Orrin Vale - Dusk\n[12:30] Mira \xe2\x80\x93 Low - High\n", &passed),
		         QStringList({ QStringLiteral("Kosta|Ayva"), QStringLiteral("Orrin Vale|Dusk"), QStringLiteral("Mira|Low - High") }));
		QCOMPARE(passed, 1);
		QString why;
		QVERIFY(read("e.csv", "Title,Artist\n", nullptr, &why).isEmpty() && !why.isEmpty());
		QVERIFY(read("f.csv", "\"never closed", nullptr, &why).isEmpty());
		QVERIFY(read("g.txt", "", nullptr, &why).isEmpty());
	}

	void names_go_as_people_look_for_them();
	void a_names_key_orders_it_as_compare_does();
	void a_thread_that_ends_takes_its_connection_along();
	void the_store_keeps_its_locks_while_its_folder_is_looked_into();
	void a_crash_says_where_it_stood();
	void steps_run_after_what_they_take_from();
	void a_ring_of_steps_is_left_out_and_said();
	void quick_fills_in_and_full_takes_its_place();
	void a_better_input_makes_what_was_made_of_it_again();
	void what_is_used_and_comes_late_makes_it_again();
	void a_newer_version_is_made_again_and_an_older_one_never_wins();
	void a_step_asked_only_waits_to_be_asked_with_all_it_needs();
	void what_is_refused_is_left_out_until_found_otherwise();
	void a_scan_asked_for_again_keeps_what_was_there_where_it_fails();
	void the_beats_refused_leave_the_decks_and_come_back();
	void what_is_kept_is_read_back_while_the_file_is_the_same();
	void a_glance_at_a_tune_is_the_full_hearings_beat();
	void a_grid_set_by_hand_moves_what_was_found_on_the_old_one();
	void the_year_is_told_by_the_sound_alone();
	void the_genre_is_made_from_the_bands_the_year_kept();
	void the_genre_hears_what_is_struck_on_each_beat();
	void where_the_year_and_genre_move_the_scan_keeps_their_parts();
	void a_quiet_pad_has_little_energy_and_a_full_beat_much();
	void where_the_energy_moves_the_scan_keeps_its_parts();
	void a_spectrum_out_of_balance_is_heard_and_mended();
	void the_ear_hears_what_goes_on_as_the_file();
	void the_balance_of_files_named();
	void the_energy_of_files_named();
	void the_scanner_glances_first_and_scans_in_full_behind();
	void a_library_is_scanned_ahead_and_its_lyrics_heard_last();
	void behind_with_nothing_playing_it_rests();
	void a_program_left_while_it_scans_ends();
	void what_is_found_is_written_beside_and_read_from_there();
	void what_is_known_of_a_tune_is_kept_in_its_own_file_data();
	void what_is_known_of_a_tune_is_kept_in_its_own_file();
	void a_form_reads_back_as_written_and_a_broken_one_not_at_all();
	void what_is_found_is_written_for_other_programs();
};

/* Where Qt's collator cannot: on Android (name_order.h). */
void scan_test::names_go_as_people_look_for_them() {
	QStringList names{ "Zebra", "tune 10", "apple", "Tune 2", "Bee", "ant", "01", "\u00c5se", "asb", "1 a", "tune 2 b" };
	std::sort(names.begin(), names.end(), [](const QString &a, const QString &b) { return snurra_plain_name_order(a, b) < 0; });
	QCOMPARE(names, QStringList({ "01", "1 a", "ant", "apple", "asb", "\u00c5se", "Bee", "Tune 2", "tune 2 b", "tune 10", "Zebra" }));
	QCOMPARE(snurra_plain_name_order("track 00000000000000000000002", "Track 2"), 0);
	QVERIFY(snurra_plain_name_order("99999999999999999999999998", "99999999999999999999999999") < 0);
}

/*
 * A name made ready for a sort (snurra_name_key) goes where comparing it
 * puts it, every pair -- in the locale here, and in C, where the
 * collator's own key tells the case apart and compare does not.
 */
void scan_test::a_names_key_orders_it_as_compare_does() {
	const QStringList names{ "Zebra", "tune 10", "apple", "Tune 2", "Bee", "ant", "01", "\u00c5se", "asb", "1 a", "tune 2 b", "", "a", "A", "Ab", "aB",
		                     "/m/2 - b.mp3", "/m/10 - a.mp3", "\u00e9t\u00e9", "ete" };
	for (const QLocale &locale : { QLocale(), QLocale::c(), QLocale(QLocale::Swedish) }) {
		const QLocale was;
		QLocale::setDefault(locale);
		const snurra_name_order order;
		QLocale::setDefault(was);
		for (const QString &a : names)
			for (const QString &b : names) {
				const int compared = order.compare(a, b), keyed = order.key(a).compare(order.key(b));
				QVERIFY2((compared < 0) == (keyed < 0) && (compared > 0) == (keyed > 0),
				         qPrintable(QStringLiteral("%1: \"%2\" against \"%3\", compared %4, by keys %5").arg(locale.name(), a, b).arg(compared).arg(keyed)));
			}
	}
}

/* A thread's id is used again once it has ended: the next one to have it
 * found the dead one's connection, which Qt refuses; and none was closed. */
void scan_test::a_thread_that_ends_takes_its_connection_along() {
	if (!snurra_store_ready()) QSKIP("no SQLite in this Qt");
	static std::atomic<int> refused{ 0 };
	static QtMessageHandler passed_to = nullptr;
	refused = 0;
	passed_to = qInstallMessageHandler([](QtMsgType type, const QMessageLogContext &context, const QString &text) {
		if (text.contains(QLatin1String("calling thread")) || text.contains(QLatin1String("still in use"))) ++refused;
		passed_to(type, context, text);
	});
	const int files = int(QDir(QStringLiteral("/proc/self/fd")).entryList(QDir::Files | QDir::System).size());
	int kept = 0;
	for (int i = 0; i < 100; ++i) {
		std::thread one([&kept, i] {
			const QString path = QStringLiteral("/thread/%1").arg(i);
			QString stamp;
			QByteArray json;
			snurra_store_scans(path, QStringLiteral("now"), "{}");
			kept += snurra_stored_scans(path, stamp, json);
		});
		one.join();
	}
	qInstallMessageHandler(passed_to);
	QCOMPARE(kept, 100);
	QCOMPARE(refused.load(), 0);
	const int left = int(QDir(QStringLiteral("/proc/self/fd")).entryList(QDir::Files | QDir::System).size());
	QVERIFY2(left <= files + 3, qPrintable(QStringLiteral("%1 files open, %2 before").arg(left).arg(files)));
}

/* This process's POSIX locks on a file, as the kernel lists them. */
int locks_on(const QString &path) {
	struct stat file;
	if (::stat(QFile::encodeName(path).constData(), &file) != 0) return -1;
	QFile listed(QStringLiteral("/proc/locks"));
	if (!listed.open(QIODevice::ReadOnly)) return -1;
	const QString own = QString::number(::getpid()), inode = QStringLiteral(":%1").arg(qulonglong(file.st_ino));
	int held = 0;
	for (const QByteArray &line : listed.readAll().split('\n')) {
		/* "1: POSIX  ADVISORY  READ 1234 fe:01:5678 128 128"; a waiter's
		 * line has "->" before its kind. */
		const QStringList fields = QString::fromLatin1(line).split(QLatin1Char(' '), Qt::SkipEmptyParts);
		if (fields.size() >= 8 && fields.at(1) == QLatin1String("POSIX") && fields.at(4) == own && fields.at(5).endsWith(inode)) ++held;
	}
	return held;
}

/* What another snurra sees of the store, opened and closed by it -- the
 * closing that deletes the WAL where it takes the store for unused. */
int another_sees(const QString &path) {
	QProcess child;
	QProcessEnvironment with = QProcessEnvironment::systemEnvironment();
	with.insert(QStringLiteral("SNURRA_TEST_STORE_SEES"), path);
	with.insert(QStringLiteral("SNURRA_TEST_STORE_IN"), qEnvironmentVariable("SNURRA_CACHE"));
	child.setProcessEnvironment(with);
	child.setProcessChannelMode(QProcess::ForwardedErrorChannel);
	child.start(QCoreApplication::applicationFilePath(), QStringList());
	if (!child.waitForStarted()) return -1;
	if (!child.waitForFinished(30000)) {
		child.kill();
		child.waitForFinished(5000);
		return -2;
	}
	return child.exitStatus() == QProcess::NormalExit ? child.exitCode() : -3;
}

/*
 * The store's files looked at as other files are -- in the folder tree,
 * in Qt's own file dialog, opened as a tune -- and its locks still held:
 * each opened and closed snurra.db, -wal and -shm, which ended every POSIX
 * lock this process held on them, and the next snurra to close the store
 * took it for unused, checkpointed it and deleted the WAL under this one,
 * whose writing went into a file no longer there: "file is not a database"
 * from then on (2026-12-25, found by the suite's full run).
 */
void scan_test::a_crash_says_where_it_stood() {
#if !defined(__GLIBC__) || defined(__SANITIZE_ADDRESS__)
	QSKIP("a crash's trace is glibc's");
#endif
	for (const auto &[how, number] : { std::pair{ QStringLiteral("write"), SIGSEGV }, std::pair{ QStringLiteral("abort"), SIGABRT } }) {
		QProcess crashes;
		QProcessEnvironment with = QProcessEnvironment::systemEnvironment();
		with.insert(QStringLiteral("SNURRA_TEST_CRASH"), how);
		crashes.setProcessEnvironment(with);
		/* No core beside the tests of a crash that is meant. */
		crashes.setChildProcessModifier([] {
			const rlimit none{ 0, 0 };
			setrlimit(RLIMIT_CORE, &none);
		});
		crashes.start(QCoreApplication::applicationFilePath(), {});
		QVERIFY(crashes.waitForFinished(20000));
		/* Ended by the signal still, as it would have been. */
		QCOMPARE(crashes.exitStatus(), QProcess::CrashExit);
		QCOMPARE(crashes.exitCode(), number);
		const QString said = QString::fromUtf8(crashes.readAllStandardError());
		QVERIFY2(said.contains(QStringLiteral("snurra.crash: snurra under test ")) && said.contains(QStringLiteral("ended by signal %1 in its thread").arg(number)), qPrintable(said));
		/* Its own frames, as the file and an offset addr2line takes. */
		static const QRegularExpression own(QStringLiteral("snurra-tests\\([^)]*\\+0x[0-9a-f]+\\)"));
		QVERIFY2(own.match(said).hasMatch(), qPrintable(said));
		QVERIFY2(said.contains(QStringLiteral("snurra.crash: that was all")), qPrintable(said));
	}
}

void scan_test::the_store_keeps_its_locks_while_its_folder_is_looked_into() {
	if (!snurra_store_ready()) QSKIP("no SQLite in this Qt");
	const QString cache = qEnvironmentVariable("SNURRA_CACHE"), db = cache + QStringLiteral("/snurra.db");
	QVERIFY(!cache.isEmpty());
	snurra_store_scans(QStringLiteral("/held/before"), QStringLiteral("now"), "{}");
	QVERIFY(QFileInfo::exists(db + QStringLiteral("-wal")));
	const int on_db = locks_on(db), on_shm = locks_on(db + QStringLiteral("-shm"));
	QVERIFY2(on_db > 0 || on_shm > 0, qPrintable(QStringLiteral("no locks held to begin with: %1 on the store, %2 on its -shm").arg(on_db).arg(on_shm)));
	/* The folder tree opened to a folder beside the store, which reads the
	 * store's folder on the way there. */
	const QString beside = cache + QStringLiteral("/beside");
	QVERIFY(QDir().mkpath(beside));
	{
		snurra_library library(beside);
		snurra_library_folders tree(&library);
		tree.resize(300, 400);
		tree.show();
		QElapsedTimer waited;
		for (waited.start(); waited.elapsed() < 2000 || (tree.loading() && waited.elapsed() < 20000);) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
		QVERIFY2(!tree.loading(), "the folder tree was still reading 20 s later");
	}
	/* Qt's own file dialog, with the icons snurra's dialogs give it. */
	{
		QFileDialog dialog(nullptr, QStringLiteral("store"), cache);
		dialog.setOption(QFileDialog::DontUseNativeDialog, true);
		dialog.setIconProvider(snurra_icons_by_name());
		dialog.show();
		QElapsedTimer waited;
		for (waited.start(); waited.elapsed() < 2000;) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
	}
	/* And as a tune, given by name or dropped: refused, so never opened. */
	for (const QString &one : { db, db + QStringLiteral("-wal"), db + QStringLiteral("-shm") })
		snurra_open_source(one, 48000, 48000, nullptr);
	QDir(beside).removeRecursively();
	QCOMPARE(locks_on(db), on_db);
	QCOMPARE(locks_on(db + QStringLiteral("-shm")), on_shm);
	/* Another closing the store leaves it to this one, and what this one
	 * keeps next is there for a third. */
	QCOMPARE(another_sees(QStringLiteral("/held/before")), 0);
	QVERIFY2(QFileInfo::exists(db + QStringLiteral("-wal")), "the WAL was deleted under this process's connection");
	snurra_store_scans(QStringLiteral("/held/after"), QStringLiteral("now"), "{}");
	QCOMPARE(another_sees(QStringLiteral("/held/after")), 0);
}

void scan_test::steps_run_after_what_they_take_from() {
	QStringList ran;
	/* Given in the worst order. */
	const snurra_scan_pipeline line({ step_of("cues", { "beats" }, { "hook" }, 0, 1, &ran), step_of("hook", { "beats" }, {}, 0, 1, &ran), step_of("beats", {}, {}, 1, 1, &ran) });
	snurra_scans known;
	QStringList told;
	QVERIFY(line.run("tune", known, SNURRA_SCAN_FULL, {}, [&told](const QStringList &names) { told += names; }));
	QCOMPARE(ran, (QStringList{ "full beats", "full hook", "full cues" }));
	QCOMPARE(told, (QStringList{ "beats", "hook", "cues" }));
	QCOMPARE(said(known, "cues"), QString("full cues(full beats,full hook(full beats))"));
	ran.clear();
	QVERIFY(!line.run("tune", known, SNURRA_SCAN_FULL));   /* all fresh: nothing */
	QVERIFY(ran.isEmpty());
}

void scan_test::a_ring_of_steps_is_left_out_and_said() {
	QString why;
	QTest::ignoreMessage(QtCriticalMsg, QRegularExpression("left out"));
	const snurra_scan_pipeline line({ step_of("a", { "b" }, {}, 0, 1, nullptr), step_of("b", { "a" }, {}, 0, 1, nullptr), step_of("c", { "never" }, {}, 0, 1, nullptr),
		                          step_of("d", {}, { "nobody's" }, 0, 1, nullptr) }, &why);
	QCOMPARE(int(line.steps().size()), 1);   /* only used, by none given: no reason to wait */
	QCOMPARE(line.steps()[0].name, QString("d"));
	QVERIFY2(why.contains("a") && why.contains("b") && why.contains("c"), qPrintable(why));
}

void scan_test::quick_fills_in_and_full_takes_its_place() {
	QStringList ran;
	const snurra_scan_pipeline line({ step_of("beats", {}, {}, 1, 1, &ran), step_of("rating", { "beats" }, {}, 1, 1, &ran), step_of("slow", { "beats" }, {}, 0, 1, &ran) });
	snurra_scans known;
	QVERIFY(line.run("tune", known, SNURRA_SCAN_QUICK));
	QCOMPARE(said(known, "rating"), QString("quick rating(quick beats)"));
	QVERIFY(!known.contains("slow") && !line.fresh("rating", known));
	QVERIFY(line.run("tune", known, SNURRA_SCAN_FULL));
	QCOMPARE(said(known, "rating"), QString("full rating(full beats)"));
	QCOMPARE(said(known, "slow"), QString("full slow(full beats)"));
	ran.clear();
	QVERIFY(!line.run("tune", known, SNURRA_SCAN_QUICK));   /* never back to quick */
	QVERIFY(ran.isEmpty());
}

/* Beats made anew by a better way: what stood on them is stale to the end
 * of the line, shown till then, and what did not is left alone. */
void scan_test::a_better_input_makes_what_was_made_of_it_again() {
	QStringList ran;
	const std::vector<snurra_scan_step> old{ step_of("beats", {}, {}, 0, 1, &ran), step_of("year", {}, {}, 0, 1, &ran), step_of("hook", { "beats" }, {}, 0, 1, &ran),
		                                 step_of("cues", { "hook" }, {}, 0, 1, &ran) };
	snurra_scans known;
	snurra_scan_pipeline(old).run("tune", known, SNURRA_SCAN_FULL);
	std::vector<snurra_scan_step> better = old;
	better[0] = step_of("beats", {}, {}, 0, 2, &ran);
	const snurra_scan_pipeline line(better);
	QVERIFY(!line.fresh("beats", known) && line.fresh("year", known) && known.value("cues").known());
	ran.clear();
	QVERIFY(line.run("tune", known, SNURRA_SCAN_FULL));
	QCOMPARE(ran, (QStringList{ "full beats", "full hook", "full cues" }));
	QVERIFY(line.fresh("cues", known));
}

void scan_test::what_is_used_and_comes_late_makes_it_again() {
	const snurra_scan_pipeline line({ step_of("stems", {}, {}, 0, 1, nullptr), step_of("rating", {}, { "stems" }, 0, 1, nullptr) });
	snurra_scans known;
	line.run("tune", known, SNURRA_SCAN_FULL, { "rating" });
	QCOMPARE(said(known, "rating"), QString("full rating"));   /* not asked for, nor waited for */
	line.run("tune", known, SNURRA_SCAN_FULL, { "stems" });
	QVERIFY(!line.fresh("rating", known));
	line.run("tune", known, SNURRA_SCAN_FULL);
	QCOMPARE(said(known, "rating"), QString("full rating(full stems)"));
}

void scan_test::a_newer_version_is_made_again_and_an_older_one_never_wins() {
	snurra_scanned quick3, full1, full2;
	quick3.tier = SNURRA_SCAN_QUICK, quick3.version = 3;
	full1.tier = full2.tier = SNURRA_SCAN_FULL, full1.version = 1, full2.version = 2;
	QVERIFY(snurra_scan_pipeline::better(quick3, {}) && snurra_scan_pipeline::better(full1, quick3) && snurra_scan_pipeline::better(full2, full1));
	QVERIFY(!snurra_scan_pipeline::better(quick3, full1) && !snurra_scan_pipeline::better(full1, full2) && !snurra_scan_pipeline::better({}, quick3));
	/* Read from a newer snurra's cache: kept, and not made worse. */
	QStringList ran;
	snurra_scans known{ { "beats", full2 } };
	known["beats"].value.insert("said", "newer");
	snurra_scan_pipeline({ step_of("beats", {}, {}, 0, 1, &ran) }).run("tune", known, SNURRA_SCAN_FULL);
	QCOMPARE(said(known, "beats"), QString("newer"));
}

void scan_test::a_step_asked_only_waits_to_be_asked_with_all_it_needs() {
	QStringList ran;
	snurra_scan_step stems = step_of("stems", {}, {}, 0, 1, &ran), lyrics = step_of("lyrics", { "stems" }, {}, 1, 1, &ran);
	stems.asked_only = lyrics.asked_only = lyrics.quick_alone = true;
	const snurra_scan_pipeline line({ lyrics, stems, step_of("voice", { "stems" }, {}, 0, 1, &ran), step_of("beats", {}, {}, 0, 1, &ran) });
	snurra_scans known;
	line.run("tune", known, SNURRA_SCAN_FULL);
	QCOMPARE(ran, QStringList{ "full beats" });
	ran.clear();
	line.run("tune", known, SNURRA_SCAN_QUICK, { "lyrics" });
	QCOMPARE(ran, QStringList{ "quick lyrics" });   /* of the file alone */
	ran.clear();
	line.run("tune", known, SNURRA_SCAN_FULL, { "lyrics" });
	QCOMPARE(ran, (QStringList{ "full stems", "full lyrics" }));
	ran.clear();
	line.run("tune", known, SNURRA_SCAN_FULL);
	QCOMPARE(ran, QStringList{ "full voice" });   /* the stems there now */
}

/* A value a person refused: not found again as it was, though its version
 * goes up; found otherwise, it stands. Asked for again by name, it stands
 * whatever it is. The mark is kept with the rest. */
void scan_test::what_is_refused_is_left_out_until_found_otherwise() {
	int answer = 1;
	auto line_of = [&](int version) {
		snurra_scan_step step;
		step.name = QStringLiteral("key");
		step.gives = { { QStringLiteral("key"), 0, version } };
		step.full = [&answer](const snurra_scan_input &, QHash<QString, QJsonObject> &made) {
			made.insert(QStringLiteral("key"), { { QStringLiteral("key"), answer } });
			return true;
		};
		return snurra_scan_pipeline({ step });
	};
	snurra_scans known;
	line_of(1).run("tune", known, SNURRA_SCAN_FULL);
	snurra_scanned &key = known[QStringLiteral("key")];
	key.refused = key.value;
	key.value = {};
	known = snurra_scans_from_json(snurra_scans_to_json(known));
	QCOMPARE(known.value("key").refused.value("key").toInt(), 1);
	line_of(2).run("tune", known, SNURRA_SCAN_FULL);
	QCOMPARE(known.value("key").version, 2);
	QVERIFY(known.value("key").value.isEmpty() && !known.value("key").refused.isEmpty());
	snurra_scans asked = known;
	line_of(2).run("tune", asked, SNURRA_SCAN_FULL, { "key" }, {}, {}, { "key" });
	QCOMPARE(asked.value("key").value.value("key").toInt(), 1);
	QVERIFY(asked.value("key").refused.isEmpty());
	answer = 7;
	line_of(3).run("tune", known, SNURRA_SCAN_FULL);
	QCOMPARE(known.value("key").value.value("key").toInt(), 7);
	QVERIFY(known.value("key").refused.isEmpty());
	/* The year goes, not the numbers the genre is told by. */
	const QJsonObject year{ { "year", 1994 }, { "spread", 3 }, { "bands", QJsonArray{ 1, 2 } } };
	QCOMPARE(snurra_scan_pipeline::without("year", year), (QJsonObject{ { "bands", QJsonArray{ 1, 2 } } }));
	QCOMPARE(snurra_scan_pipeline::without("genre", year), QJsonObject());
}

void scan_test::a_scan_asked_for_again_keeps_what_was_there_where_it_fails() {
	bool works = true;
	int ran = 0;
	snurra_scan_step step;
	step.name = QStringLiteral("lyrics");
	step.gives = { { QStringLiteral("lyrics"), 0, 1 } };
	step.full = [&](const snurra_scan_input &input, QHash<QString, QJsonObject> &made) {
		++ran;
		if (!works) return false;
		made.insert(QStringLiteral("lyrics"), { { QStringLiteral("again"), input.anew.contains(QStringLiteral("lyrics")) } });
		return true;
	};
	const snurra_scan_pipeline line({ step });
	snurra_scans known;
	line.run("tune", known, SNURRA_SCAN_FULL);
	line.run("tune", known, SNURRA_SCAN_FULL);
	QCOMPARE(ran, 1);   /* fresh */
	line.run("tune", known, SNURRA_SCAN_FULL, { "lyrics" }, {}, {}, { "lyrics" });
	QCOMPARE(ran, 2);
	QVERIFY(known.value("lyrics").value.value("again").toBool());
	works = false;
	line.run("tune", known, SNURRA_SCAN_FULL, { "lyrics" }, {}, {}, { "lyrics" });
	QCOMPARE(ran, 3);
	QVERIFY(known.value("lyrics").value.value("again").toBool());
}

/* The beats of a real file refused: the decks are given none, a full scan
 * leaves it so, the key stays; taken back, they are as they were; and set
 * by hand then asked for again, the found ones are back. */
void scan_test::the_beats_refused_leave_the_decks_and_come_back() {
	QTemporaryDir dir;
	const QString path = dir.filePath("beat.wav");
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 30, [](int i) { return i % 24000 < 1500 ? int(15000 * std::sin(i * 0.02)) : 0; }));
	}
	snurra_scanner &scanner = snurra_scanner::shared();
	QSignalSpy corrected(&scanner, &snurra_scanner::corrected);
	QVERIFY(!scanner.refuse(path, "beats", true));   /* nothing there yet */
	snurra_scans known = snurra_known_scans(path);
	snurra_scan_all().run(path, known, SNURRA_SCAN_FULL, { "beats", "loudness" });
	snurra_keep_scans(path, known);
	snurra_beat_grid was, now;
	QVERIFY(snurra_cached_beats(path, -1, 48000, was) && was.valid());
	QVERIFY(scanner.refuse(path, "beats", true));
	QVERIFY(!scanner.refuse(path, "beats", true));   /* once */
	QCOMPARE(corrected.count(), 1);
	QVERIFY(snurra_cached_beats(path, -1, 48000, now) && now.complete);
	QVERIFY(!now.valid());
	QCOMPARE(now.key, was.key);
	QCOMPARE(now.loudness, was.loudness);
	known = snurra_known_scans(path);
	snurra_scan_all().run(path, known, SNURRA_SCAN_FULL, { "beats" });
	QVERIFY(known.value("beats").value.isEmpty() && !known.value("beats").refused.isEmpty());
	QVERIFY(scanner.refuse(path, "beats", false));
	QVERIFY(snurra_cached_beats(path, -1, 48000, now));
	QCOMPARE(now.period, was.period);
	QCOMPARE(now.first, was.first);
	snurra_beat_grid hand = was;
	hand.first += 5000;
	snurra_keep_hand_beats(path, -1, hand);
	QVERIFY(!scanner.refuse(path, "beats", true));   /* a person's own */
	corrected.clear();
	scanner.again(path, "beats");
	QTRY_COMPARE_WITH_TIMEOUT(corrected.count(), 1, 60000);
	QVERIFY(snurra_cached_beats(path, -1, 48000, now));
	QCOMPARE(now.first, was.first);
	QVERIFY(!snurra_known_scans(path).value("beats").value.value("hand").toBool());
}

void scan_test::what_is_kept_is_read_back_while_the_file_is_the_same() {
	QTemporaryDir dir;
	const QString path = dir.filePath("tune.wav");
	auto write = [&path](int frames) {
		QFile file(path);
		return file.open(QIODevice::WriteOnly) && file.write(make_wav(frames)) > 0;
	};
	QVERIFY(write(4800));
	snurra_scans known;
	snurra_scan_pipeline({ step_of("beats", {}, {}, 0, 1, nullptr), step_of("cues", { "beats" }, {}, 0, 1, nullptr) }).run(path, known, SNURRA_SCAN_FULL);
	snurra_keep_scans(path, known);
	const snurra_scans back = snurra_kept_scans(path);
	QCOMPARE(back.size(), 2);
	QCOMPARE(snurra_scans_to_json(back), snurra_scans_to_json(known));
	QVERIFY(!back.value("cues").from.isEmpty());
	QVERIFY(write(9600));
	QVERIFY(snurra_kept_scans(path).isEmpty());
}

/* Two pieces of 24 s say the tempo of three minutes to within a few
 * thousandths of a beat at either end, in a fraction of the time. */
void scan_test::a_glance_at_a_tune_is_the_full_hearings_beat() {
	QTemporaryDir dir;
	const QString path = dir.filePath("long.wav");
	const double period = 48000 * 60 / 126.37, first = 9000;
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 180, [&](int i) {
			const double since = std::fmod(i - first + 100 * period, period) / 48000;
			const int beat = int(std::floor((i - first) / period + 100));
			const double kick = std::exp(-since / 0.08) * std::sin(2 * M_PI * (50 + 90 * std::exp(-since / 0.02)) * since);
			const double chord = std::sin(i * 2 * M_PI * 440 / 48000) + std::sin(i * 2 * M_PI * 523.25 / 48000) + std::sin(i * 2 * M_PI * 659.25 / 48000);
			return int(14000 * kick + (beat % 2 ? 5000 * std::exp(-since / 0.03) * ((int64_t(i) * 7919) % 200 - 100) / 100.0 : 0) + 900 * chord);
		}));
	}
	QElapsedTimer took;
	std::unique_ptr<snurra_source> source = snurra_open_source(path, 48000, 0);
	took.start();
	const snurra_beat_grid quick = snurra_glance_beats(*source, 48000);
	const qint64 glance = took.restart();
	const snurra_beat_grid full = snurra_find_beats(*source, 48000);
	qInfo("a glance %lld ms, all of it %lld ms: %.3f and %.3f BPM", (long long)glance, (long long)took.elapsed(), quick.bpm(), full.bpm());
	QVERIFY(quick.valid() && full.valid() && !quick.complete);
	QVERIFY2(std::abs(quick.bpm() - 126.37) < 0.02, qPrintable(QString::number(quick.bpm())));
	QCOMPARE(quick.key, full.key);
	QVERIFY(std::abs(quick.loudness - full.loudness) < 1);
	/* A beat of theirs at the end of it: the same one, a hundredth of a
	 * second apart at the most. */
	const double end = 48000.0 * 175, last = quick.first + std::floor((end - quick.first) / quick.period) * quick.period;
	const double beats = (last - full.first) / full.period, off = (beats - std::round(beats)) * full.period;
	QVERIFY2(std::abs(off) < 480, qPrintable(QString::number(off)));
}

void scan_test::a_grid_set_by_hand_moves_what_was_found_on_the_old_one() {
	QTemporaryDir dir;
	const QString path = dir.filePath("beat.wav");
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 40, [](int i) { return i % 24000 < 1500 ? int(15000 * std::sin(i * 0.02)) : 0; }));
	}
	const snurra_scan_pipeline &all = snurra_scan_all();
	snurra_scans known = snurra_known_scans(path);
	all.run(path, known, SNURRA_SCAN_FULL, { "sections", "catchy" });
	snurra_keep_scans(path, known);
	known = snurra_known_scans(path);
	QVERIFY(all.fresh("beats", known) && all.fresh("sections", known));
	snurra_beat_grid hand;
	hand.rate = 48000;
	hand.period = 24000;
	hand.first = 12345;
	snurra_keep_hand_beats(path, -1, hand);
	known = snurra_known_scans(path);
	QVERIFY(known.value("beats").value.value("hand").toBool());
	QVERIFY(all.fresh("beats", known) && !all.fresh("sections", known));   /* the hand's is as good as can be */
	all.run(path, known, SNURRA_SCAN_FULL, { "sections" });
	QVERIFY(all.fresh("sections", known));
	snurra_beat_grid grid;
	QVERIFY(snurra_grid_of(known, 48000, grid));
	QCOMPARE(grid.first, 12345.0);
}

/* How loud it is says nothing; what is too short says nothing too. And the
 * measurements are those it was taught on: a tilt an old record has, dark
 * and steady, is put earlier than bright, dense noise. */
void scan_test::the_year_is_told_by_the_sound_alone() {
	class made : public snurra_source {
	public:
		made(double dark, double level, int64_t frames) : m_dark(dark), m_level(level), m_frames(frames) {}
		int read(float *out, int frames) override {
			const int n = int(std::min<int64_t>(frames, m_frames - m_at));
			for (int i = 0; i < n; ++i, ++m_at) {
				m_seed = m_seed * 1664525u + 1013904223u;
				const double white = double(int32_t(m_seed)) / 2147483648.0;
				m_low += (white - m_low) * m_dark;
				const double swell = 0.6 + 0.4 * std::sin(double(m_at) * 2 * M_PI / 22050);
				out[2 * i] = out[2 * i + 1] = float(m_level * m_low * swell);
			}
			return std::max(0, n);
		}
		bool at_end() const override { return m_at >= m_frames; }
		void seek(int64_t frame) override { m_at = frame; }
		int64_t position() const override { return m_at; }
		int64_t length() const override { return m_frames; }

	private:
		double m_dark, m_level, m_low = 0;
		int64_t m_frames, m_at = 0;
		uint32_t m_seed = 1;
	};
	made dark(0.03, 0.5, 44100 * 30), bright(0.9, 0.5, 44100 * 30), quiet(0.9, 0.05, 44100 * 30), brief(0.9, 0.5, 44100 * 2);
	const snurra_year old = snurra_sounds_like(dark, 44100), young = snurra_sounds_like(bright, 44100), hushed = snurra_sounds_like(quiet, 44100);
	qInfo("dark %d +-%d, bright %d +-%d", old.year, old.spread, young.year, young.spread);
	QVERIFY(old.year >= 1955 && young.year <= 2020 && old.spread > 0);
	QCOMPARE(young.year, hushed.year);
	QCOMPARE(snurra_sounds_like(brief, 44100).year, 0);
}

namespace {
/*
 * Music made for the energy (energy.h), 48 kHz: a quiet pad, a held minor
 * chord swelling slowly and nothing struck; a groove at 90 BPM, a soft
 * kick and snare over the pad at a middling level; and a peak-time one at
 * 128, a kick on every beat with a bass between them, a clap on two and
 * four, sixteenth hats and an open one on the off-beat, the chord struck
 * on every eighth, near full scale.
 */
enum energy_made_t { QUIET_PAD, MIDDLE_GROOVE, FULL_BEAT };
int energy_made(energy_made_t kind, int i) {
	const double t = double(i) / 48000;
	double pad = 0;
	for (double hz : { 220.0, 261.63, 329.63 }) pad += std::sin(2 * M_PI * hz * t) + 0.3 * std::sin(2 * M_PI * 2 * hz * t);
	pad *= 0.5 + 0.5 * std::sin(2 * M_PI * t / 8);
	if (kind == QUIET_PAD) return int(500 * pad);
	const double bpm = kind == FULL_BEAT ? 128 : 90, beat = 60 / bpm, in = std::fmod(t, beat);
	const int which = int(t / beat);
	/* A noise of its own, the same each run. */
	auto noise = [](int at) { return double(int32_t(uint32_t(at) * 2654435761u)) / 2147483648.0; };
	const double kick = std::exp(-in / 0.12) * std::sin(2 * M_PI * (45 + 120 * std::exp(-in / 0.015)) * in);
	const double snare = which % 2 ? std::exp(-in / 0.06) * noise(i) : 0;
	if (kind == MIDDLE_GROOVE) return int(2500 * pad + 9000 * kick + 3000 * snare);
	const double sixteenth = beat / 4, in_sixteenth = std::fmod(t, sixteenth);
	const double hat = std::exp(-in_sixteenth / 0.012) * (noise(i) - noise(i - 1));
	const double off = std::fmod(t + beat / 2, beat), open = std::exp(-off / 0.08) * (noise(i + 7) - noise(i + 6));
	const double bass = off < beat / 2 ? std::tanh(3 * std::sin(2 * M_PI * 55 * t)) * std::exp(-off / 0.2) : 0;
	/* The chord struck on every eighth, not held: a stab. */
	const double stab = pad * std::exp(-std::fmod(t, beat / 2) / 0.05);
	return std::clamp(int(9000 * stab + 26000 * kick + 12000 * bass + 12000 * snare + 8000 * hat + 8000 * open), -32767, 32767);
}

QString write_energy_made(const QTemporaryDir &dir, energy_made_t kind, int seconds) {
	const QString path = dir.filePath(QStringLiteral("made %1.wav").arg(int(kind)));
	QFile file(path);
	if (!file.open(QIODevice::WriteOnly)) return QString();
	file.write(make_wav_of(48000 * seconds, [kind](int i) { return energy_made(kind, i); }));
	return path;
}

const snurra_scan_step *energy_step() {
	return snurra_scan_all().step_for(QStringLiteral("energy"));
}
}

/*
 * The energy step reads no sound: the year's bands, the hearing's
 * loudness and its beat. Scanned in full, a quiet pad is a warm-up's 1 to
 * 3, a full four-to-the-floor at 128 a peak's 7 and over, and a soft
 * groove at 90 between them; and a year kept without its bands, as
 * before they were kept, gives none.
 */
void scan_test::a_quiet_pad_has_little_energy_and_a_full_beat_much() {
	const snurra_scan_step *step = energy_step();
	QVERIFY(step);
	QVERIFY(step->needs.contains(QStringLiteral("year")) && step->needs.contains(QStringLiteral("loudness")) && step->uses.contains(QStringLiteral("beats")));
	QTemporaryDir dir;
	int levels[3] = {};
	for (energy_made_t kind : { QUIET_PAD, MIDDLE_GROOVE, FULL_BEAT }) {
		const QString path = write_energy_made(dir, kind, 60);
		QVERIFY(!path.isEmpty());
		snurra_scans known;
		QVERIFY(snurra_scan_all().run(path, known, SNURRA_SCAN_FULL, { QStringLiteral("energy") }));
		const snurra_scanned energy = known.value(QStringLiteral("energy"));
		QCOMPARE(energy.tier, SNURRA_SCAN_FULL);
		QCOMPARE(energy.version, SNURRA_ENERGY_VERSION);
		levels[kind] = energy.value.value(QLatin1String("level")).toInt();
		qInfo("%s: %s", kind == QUIET_PAD ? "the pad" : kind == MIDDLE_GROOVE ? "the groove" : "the beat", QJsonDocument(energy.value).toJson(QJsonDocument::Compact).constData());
	}
	QVERIFY2(levels[QUIET_PAD] >= 1 && levels[QUIET_PAD] <= 3, qPrintable(QString::number(levels[QUIET_PAD])));
	QVERIFY2(levels[FULL_BEAT] >= 7, qPrintable(QString::number(levels[FULL_BEAT])));
	QVERIFY2(levels[MIDDLE_GROOVE] > levels[QUIET_PAD] && levels[MIDDLE_GROOVE] < levels[FULL_BEAT], qPrintable(QString::number(levels[MIDDLE_GROOVE])));
	snurra_scans old;
	old.insert(QStringLiteral("year"), { SNURRA_SCAN_FULL, 1, QString(), { { QStringLiteral("year"), 1990 } } });
	QHash<QString, QJsonObject> made;
	QVERIFY(!step->full({ QStringLiteral("/nowhere.flac"), old, {} }, made));
	QVERIFY(made.isEmpty());
}

/*
 * Where what it sounds like moves (the year step's genre_parts), each
 * part's energy by its own bands: a pad's two minutes then a full beat's,
 * as a mix that builds, kept as [from, level] -- the second part high and
 * the first low; and the same bands twice are one part, so none.
 */
void scan_test::where_the_energy_moves_the_scan_keeps_its_parts() {
	const snurra_scan_step *step = energy_step();
	QVERIFY(step);
	QTemporaryDir dir;
	auto bands_of = [&](energy_made_t kind) {
		std::unique_ptr<snurra_source> source = snurra_open_source(write_energy_made(dir, kind, 40), SNURRA_YEAR_RATE, 0);
		QJsonArray kept;
		if (!source) return kept;
		const snurra_bands_heard heard = snurra_hear_bands(*source, SNURRA_YEAR_RATE);
		if (heard.known)
			for (float v : heard.raw) kept.append(double(v));
		return kept;
	};
	const QJsonArray pad = bands_of(QUIET_PAD), beat = bands_of(FULL_BEAT);
	QCOMPARE(pad.size(), 135);
	QCOMPARE(beat.size(), 135);
	auto energy_of = [&](const QJsonArray &first, const QJsonArray &second) {
		const QJsonArray parts{ QJsonObject{ { QStringLiteral("from"), 0 }, { QStringLiteral("bands"), first } }, QJsonObject{ { QStringLiteral("from"), 120 }, { QStringLiteral("bands"), second } } };
		snurra_scans known;
		known.insert(QStringLiteral("year"), { SNURRA_SCAN_FULL, SNURRA_YEAR_VERSION, QString(), { { QStringLiteral("year"), 2010 }, { QStringLiteral("bands"), second }, { QStringLiteral("genre_parts"), parts } } });
		known.insert(QStringLiteral("loudness"), { SNURRA_SCAN_FULL, 1, QString(), { { QStringLiteral("lufs"), -9.0 }, { QStringLiteral("peak"), 0.9 } } });
		known.insert(QStringLiteral("beats"), { SNURRA_SCAN_FULL, 3, QString(), { { QStringLiteral("period"), 48000 * 60 / 128.0 }, { QStringLiteral("first"), 0 }, { QStringLiteral("rate"), 48000 }, { QStringLiteral("bpm"), 128 }, { QStringLiteral("confidence"), 10 } } });
		known.insert(QStringLiteral("repeats"), { SNURRA_SCAN_FULL, 1, QString(), { { QStringLiteral("pulse"), 10 }, { QStringLiteral("rate"), 48000 } } });
		QHash<QString, QJsonObject> made;
		return step->full({ QStringLiteral("/nowhere.flac"), known, {} }, made) ? made.value(QStringLiteral("energy")) : QJsonObject{};
	};
	const QJsonObject builds = energy_of(pad, beat), flat = energy_of(beat, beat);
	qInfo("a pad then a beat: %s", QJsonDocument(builds).toJson(QJsonDocument::Compact).constData());
	const QJsonArray parts = builds.value(QLatin1String("parts")).toArray();
	QCOMPARE(parts.size(), 2);
	QCOMPARE(parts[0].toArray().at(0).toDouble(), 0.0);
	QCOMPARE(parts[1].toArray().at(0).toDouble(), 120.0);
	QVERIFY(parts[0].toArray().at(1).toInt() < parts[1].toArray().at(1).toInt());
	QCOMPARE(parts[1].toArray().at(1).toInt(), builds.value(QLatin1String("level")).toInt());
	QVERIFY(!flat.isEmpty() && !flat.contains(QLatin1String("parts")));
}

namespace {
/* A recording like many: the middle of 60,000 released ones' Bark-band
 * numbers (AcousticBrainz, as the network was taught). */
snurra_bands_heard typical_bands() {
	snurra_bands_heard bands;
	bands.raw = {
		-5.19f, -1.68f, -2.37f, -2.86f, -2.31f, -2.79f, -3.08f, -3.28f, -3.18f,
		-3.51f, -3.85f, -3.88f, -4.06f, -4.17f, -4.28f, -4.47f, -4.52f, -4.76f,
		-4.84f, -5.12f, -5.43f, -5.65f, -5.88f, -6.07f, -6.50f, -7.34f, -9.09f,
		0.71f, 0.54f, 0.61f, 0.62f, 0.46f, 0.55f, 0.72f, 0.85f, 0.84f,
		0.91f, 0.97f, 0.92f, 0.91f, 0.88f, 0.83f, 0.80f, 0.71f, 0.68f,
		0.66f, 0.68f, 0.72f, 0.80f, 0.87f, 0.93f, 0.93f, 0.94f, 1.02f,
		-1.38f, -1.01f, -1.04f, -1.04f, -0.76f, -0.90f, -1.13f, -1.35f, -1.37f,
		-1.44f, -1.51f, -1.41f, -1.40f, -1.38f, -1.29f, -1.24f, -1.16f, -1.13f,
		-1.12f, -1.15f, -1.20f, -1.31f, -1.39f, -1.43f, -1.48f, -1.63f, -1.83f,
		-0.24f, -0.50f, -0.40f, -0.36f, -0.54f, -0.61f, -0.55f, -0.52f, -0.58f,
		-0.56f, -0.51f, -0.53f, -0.52f, -0.52f, -0.54f, -0.56f, -0.61f, -0.62f,
		-0.65f, -0.63f, -0.60f, -0.56f, -0.53f, -0.53f, -0.48f, -0.39f, -0.26f,
		0.49f, 0.23f, 0.38f, 0.38f, 0.15f, 0.11f, 0.30f, 0.43f, 0.37f,
		0.44f, 0.53f, 0.50f, 0.51f, 0.50f, 0.45f, 0.42f, 0.30f, 0.28f,
		0.25f, 0.28f, 0.36f, 0.46f, 0.54f, 0.60f, 0.64f, 0.71f, 0.87f,
	};
	bands.known = true;
	return bands;
}

/* An octave-wide bell's worth more of it around `hz`. */
void bend(snurra_bands_heard &bands, double hz, double db) {
	static const double edge[28] = { 0, 50, 100, 150, 200, 300, 400, 510, 630, 770, 920, 1080, 1270, 1480, 1720, 2000, 2320, 2700, 3150, 3700, 4400, 5300, 6400, 7700, 9500, 12000, 15500, 20500 };
	for (size_t b = 0; b < 27; ++b) {
		const double octaves = std::log2(std::sqrt(std::max(25.0, edge[b]) * edge[b + 1]) / hz);
		bands.raw[b] += float(db / 4.342944819 * std::exp(-0.5 * octaves * octaves));
	}
}
}

/*
 * The meter hears a spectrum spoiled by an EQ (project.md #balance; the
 * holder, 2026-12-31: it "isn't good enough to detect frequency problems in
 * music"), says it in an engineer's words, and mends it as one would: cuts
 * where there is too much, no more than 3 dB, and leaves alone what is
 * whole.
 */
void scan_test::a_spectrum_out_of_balance_is_heard_and_mended() {
	const snurra_balance whole = snurra_balance_of(typical_bands());
	QVERIFY(whole.known);
	QVERIFY2(whole.fault < SNURRA_BALANCE_LEAST, qPrintable(QString::number(double(whole.fault))));
	QCOMPARE(snurra_balance_part(whole), 1.0);
	QVERIFY(snurra_balance_said(whole).isEmpty());
	snurra_eq eq;
	eq.set_part(0, -3);
	QVERIFY(!snurra_balance_mend(whole, eq) && eq.flat());

	const struct {
		double hz, db;
		const char *said;
	} faults[] = { { 100, 9, "boomy" }, { 300, 9, "muddy" }, { 900, 9, "boxy" }, { 3000, 9, "harsh" }, { 9000, -12, "dull" }, { 90, -12, "thin" } };
	for (const auto &one : faults) {
		snurra_bands_heard bent = typical_bands();
		bend(bent, one.hz, one.db);
		const snurra_balance heard = snurra_balance_of(bent);
		const QString said = snurra_balance_said(heard);
		const QByteArray told = QStringLiteral("%1 dB at %2 Hz: %3 dB off, \"%4\"").arg(one.db).arg(one.hz).arg(double(heard.fault), 0, 'f', 1).arg(said).toUtf8();
		qInfo("%s", told.constData());
		QVERIFY2(heard.fault > SNURRA_BALANCE_LEAST && snurra_balance_part(heard) < 0.9, told);
		QVERIFY2(said.contains(QLatin1String(one.said)), told);
		QVERIFY2(snurra_balance_mend(heard, eq), told);
		/* The other way there, and never past an engineer's hand. */
		const int at = snurra_eq::fine_at(one.hz);
		float most = -100, least = 100;
		for (int fine = 0; fine < SNURRA_EQ_BANDS; ++fine) {
			most = std::max(most, eq.level(fine));
			least = std::min(least, eq.level(fine));
		}
		QVERIFY2(most <= SNURRA_MEND_RAISE && least >= -SNURRA_MEND_CUT, told);
		if (one.db > 0) QVERIFY2(eq.level(at) <= least + 0.5f && eq.level(at) <= -1.5f, told);
		else QVERIFY2(eq.level(at) >= most - 0.5f && most > least + 1, told);
		/* Mended, it reads nearer whole. */
		snurra_bands_heard after = bent;
		static const double middle[25] = { 35, 71, 122, 173, 245, 346, 452, 567, 696, 842, 997, 1171, 1371, 1595, 1855, 2154, 2503, 2916, 3414, 4035, 4829, 5824, 7020, 8553, 10677 };
		for (size_t b = 0; b < 25; ++b) after.raw[b] += eq.level(snurra_eq::fine_at(middle[b])) / 4.342944819f;
		QVERIFY2(snurra_balance_of(after).fault < heard.fault, told);
	}
	/* How loud it is says nothing; a tone, or nothing at all, is no mix. */
	snurra_bands_heard tone = typical_bands();
	tone.raw[20] = -20;
	QVERIFY(!snurra_balance_of(tone).known);
	QCOMPARE(snurra_balance_part(snurra_balance_of(snurra_bands_heard())), -1.0);
	QVERIFY(snurra_balance_said(snurra_balance()).isEmpty());

	/* And the meter's number falls by it, by two fifths at the most. */
	snurra_beat_grid grid;
	grid.repeat = 0.8f;
	grid.hook = 0.6f;
	grid.key_fit = 0.8;
	snurra_catchy_parts parts;
	const int unknown = snurra_catchiness(grid);
	QCOMPARE(snurra_catchiness(grid, -1, &parts, -1, -1, -1, 1.0), unknown);
	QCOMPARE(parts.balance, 1.0f);
	QVERIFY(std::abs(snurra_catchiness(grid, -1, nullptr, -1, -1, -1, 0.0) - unknown * 0.6) <= 1);
}

/* Put in as it comes, in blocks of any size, the numbers are the file's. */
void scan_test::the_ear_hears_what_goes_on_as_the_file() {
	QTemporaryDir dir;
	const int rate = 44100, frames = 20 * rate;
	std::mt19937 random(3);
	std::normal_distribution<float> noise(0, 0.1f);
	std::vector<float> mono(size_t(frames), 0.0f);
	float low = 0;
	for (float &one : mono) one = low = 0.95f * low + noise(random);
	class held : public snurra_source {
	public:
		explicit held(const std::vector<float> &mono) : m_mono(mono) {}
		int read(float *out, int frames) override {
			const int n = int(std::min<int64_t>(frames, int64_t(m_mono.size()) - m_at));
			for (int i = 0; i < n; ++i) out[2 * i] = out[2 * i + 1] = m_mono[size_t(m_at + i)];
			m_at += n;
			return n;
		}
		bool at_end() const override { return m_at >= int64_t(m_mono.size()); }
		void seek(int64_t frame) override { m_at = frame; }
		int64_t position() const override { return m_at; }
		int64_t length() const override { return int64_t(m_mono.size()); }

	private:
		const std::vector<float> &m_mono;
		int64_t m_at = 0;
	} file(mono);
	const snurra_bands_heard whole = snurra_hear_bands(file, rate);
	snurra_band_ear ear(rate, 30);
	for (size_t at = 0; at < mono.size();) {
		const size_t n = std::min(mono.size() - at, size_t(1 + random() % 9000));
		ear.put(mono.data() + at, n);
		at += n;
	}
	const snurra_bands_heard heard = ear.heard();
	QVERIFY(whole.known && heard.known);
	for (size_t i = 0; i < whole.raw.size(); ++i) QVERIFY2(std::abs(whole.raw[i] - heard.raw[i]) < 1e-3f, qPrintable(QString::number(i)));
	ear.forget();
	QVERIFY(!ear.heard().known);
}

/*
 * By hand: files named in SNURRA_BALANCE_FILES (one a line), each read
 * whole and through a deck's own EQ spoiled by 6 and 9 dB in the bass, the
 * middle and the treble: how far off each is read, and what the meter makes
 * of it.
 */
void scan_test::the_balance_of_files_named() {
	QFile list(qEnvironmentVariable("SNURRA_BALANCE_FILES"));
	if (list.fileName().isEmpty() || !list.open(QIODevice::ReadOnly)) QSKIP("SNURRA_BALANCE_FILES names no list of files");
	class spoiled : public snurra_source {
	public:
		spoiled(std::unique_ptr<snurra_source> file, int rate, int part, float db) : m_file(std::move(file)) {
			m_band.make(rate);
			for (float &one : m_gain) one = 1;
			if (part >= 0) m_gain[part] = std::pow(10.0f, db / 20);
		}
		int read(float *out, int frames) override {
			const int n = m_file->read(out, int(std::min<int64_t>(frames, 120 * 44100 - m_read)));
			for (int i = 0; i < 2 * std::max(0, n); ++i) out[i] = m_band.run(out[i], i & 1, m_gain);
			m_read += std::max(0, n);
			return n;
		}
		bool at_end() const override { return m_file->at_end(); }
		void seek(int64_t) override {
			m_file->seek(m_file->length() / 4);
			m_read = 0;
		}
		int64_t position() const override { return m_read; }
		int64_t length() const override { return m_file->length(); }

	private:
		std::unique_ptr<snurra_source> m_file;
		snurra_isolator m_band;
		float m_gain[SNURRA_EQ_BANDS] = {};
		int64_t m_read = 0;
	};
	int worse = 0, spoilt = 0;
	for (const QByteArray &line : list.readAll().split('\n')) {
		const QString path = QString::fromUtf8(line);
		if (path.isEmpty()) continue;
		QString said;
		double whole = 0;
		for (const auto &[part, db] : std::initializer_list<std::pair<int, float>>{ { -1, 0.0f }, { 0, 6.0f }, { 0, 9.0f }, { 0, -9.0f }, { 1, 6.0f }, { 1, 9.0f }, { 1, -9.0f }, { 2, 6.0f }, { 2, 9.0f }, { 2, -9.0f } }) {
			std::unique_ptr<snurra_source> file = snurra_open_source(path, SNURRA_YEAR_RATE, 0);
			if (!file || file->stand_in()) break;
			spoiled one(std::move(file), SNURRA_YEAR_RATE, part, db);
			const snurra_balance heard = snurra_balance_of(snurra_hear_bands(one, SNURRA_YEAR_RATE));
			if (part < 0) whole = double(heard.fault);
			else {
				++spoilt;
				worse += double(heard.fault) > whole;
			}
			said += QStringLiteral(" %1%2:%3/%4").arg(part < 0 ? QStringLiteral("whole") : QStringLiteral("BMT").mid(part, 1)).arg(double(db)).arg(double(heard.fault), 0, 'f', 1).arg(snurra_balance_part(heard), 0, 'f', 2);
		}
		qInfo("%s |%s", qUtf8Printable(QFileInfo(path).fileName().left(40)), qUtf8Printable(said));
	}
	qInfo("read worse than whole: %d of %d", worse, spoilt);
}

/*
 * The energy of each file listed in $SNURRA_ENERGY_FILES (one path a
 * line), scanned in full with what it is made from -- how the scale was
 * judged on a collection (project.md #energy). Nothing is written beside
 * them: the scan is kept nowhere but this run's cache.
 */
void scan_test::the_energy_of_files_named() {
	const QString list = qEnvironmentVariable("SNURRA_ENERGY_FILES");
	if (list.isEmpty()) QSKIP("no $SNURRA_ENERGY_FILES");
	QFile names(list);
	QVERIFY(names.open(QIODevice::ReadOnly));
	for (const QByteArray &line : names.readAll().split('\n')) {
		const QString path = QString::fromUtf8(line).trimmed();
		if (path.isEmpty()) continue;
		snurra_scans known;
		snurra_scan_all().run(path, known, SNURRA_SCAN_FULL, { QStringLiteral("energy") });
		const QJsonObject energy = known.value(QStringLiteral("energy")).value;
		const QJsonArray kept = known.value(QStringLiteral("year")).value.value(QLatin1String("bands")).toArray();
		snurra_bands_heard bands;
		if (kept.size() == 135) {
			for (int i = 0; i < 135; ++i) bands.raw[size_t(i)] = float(kept[i].toDouble());
			bands.known = true;
		}
		const snurra_energy_raw measured = snurra_energy_raw_of(bands);
		std::printf("%2d  score %.3f loud %.2f busy %.2f strike %.2f bright %.2f pace %.2f | lufs %.1f busy %.3f strike %.3f bright %.2f bpm %.1f pulse %.2f | %s | %s\n",
		            energy.value(QLatin1String("level")).toInt(), energy.value(QLatin1String("score")).toDouble(), energy.value(QLatin1String("loud")).toDouble(),
		            energy.value(QLatin1String("busy")).toDouble(), energy.value(QLatin1String("strike")).toDouble(), energy.value(QLatin1String("bright")).toDouble(),
		            energy.value(QLatin1String("pace")).toDouble(), known.value(QStringLiteral("loudness")).value.value(QLatin1String("lufs")).toDouble(-99), measured.busy,
		            measured.strike, measured.bright, known.value(QStringLiteral("beats")).value.value(QLatin1String("bpm")).toDouble(),
		            known.value(QStringLiteral("repeats")).value.value(QLatin1String("pulse")).toDouble(-1),
		            qPrintable(QJsonDocument(energy.value(QLatin1String("parts")).toArray()).toJson(QJsonDocument::Compact)), qPrintable(path));
		std::fflush(stdout);
	}
}

/* A list in sight, then scanned in full: quick values come first and are
 * taken over, each said, and kept. */
void scan_test::the_scanner_glances_first_and_scans_in_full_behind() {
	QTemporaryDir dir;
	QStringList paths;
	for (int t = 0; t < 3; ++t) {
		paths << dir.filePath(QStringLiteral("tune %1.wav").arg(t));
		QFile file(paths.last());
		QVERIFY(file.open(QIODevice::WriteOnly));
		const int beat = 22000 + 1000 * t;
		file.write(make_wav_of(48000 * 76, [beat](int i) { return i % beat < 2000 ? int(16000 * std::exp(-(i % beat) / 500.0) * std::sin((i % beat) * 0.02)) : 0; }));
	}
	snurra_scanner &scanner = snurra_scanner::shared();
	QHash<QString, QStringList> tiers;
	const auto seen = connect(&scanner, &snurra_scanner::made, this, [&](const QString &path, const QStringList &names) {
		if (names.contains("beats")) tiers[path] << (snurra_known_scans(path).value("beats").tier == SNURRA_SCAN_FULL ? "full" : "quick");
	});
	/* Let go however the test ends: a wait that failed returned past the
	 * disconnect at the foot, the shared scanner went on telling this
	 * lambda of its scans, and the next test's into a QHash gone from the
	 * stack -- std::bad_alloc in a_library_is_scanned_ahead_and_its_lyrics_
	 * heard_last, and the run aborted with every class after it unrun. */
	const auto let_go = qScopeGuard([seen] { QObject::disconnect(seen); });
	QSignalSpy scanned(&scanner, &snurra_scanner::scanned);
	scanner.glance(paths);
	QTRY_VERIFY_WITH_TIMEOUT(std::all_of(paths.begin(), paths.end(), [&](const QString &path) { return tiers.contains(path); }), 300000);
	for (const QString &path : std::as_const(paths)) QCOMPARE(tiers.value(path), QStringList{ "quick" });
	scanner.scan(paths);
	QTRY_COMPARE_WITH_TIMEOUT(scanned.size(), 3, 300000);
	QCOMPARE(scanned.last().at(1).toInt(), 0);
	QTRY_VERIFY(std::all_of(paths.begin(), paths.end(), [&](const QString &path) { return tiers.value(path).last() == QLatin1String("full"); }));
	for (int t = 0; t < 3; ++t) {
		snurra_beat_grid grid;
		const snurra_scans known = snurra_known_scans(paths[t]);
		QVERIFY(snurra_grid_of(known, 48000, grid) && std::abs(grid.period - (22000 + 1000 * t)) < 2);
		QVERIFY(snurra_scan_all().fresh("year", known) && snurra_scan_all().fresh("sections", known));
		QVERIFY(!known.contains("stems"));   /* long: asked for by name only */
	}
	tiers.clear();
	scanner.glance(paths);   /* nothing more to find quickly */
	QTest::qWait(500);
	QVERIFY(tiers.isEmpty());
}

void scan_test::what_is_found_is_written_for_other_programs() {
	QTemporaryDir dir;
	const QString path = dir.filePath("R&B \u00e5 <1>.wav"), untold = dir.filePath("untold.wav");
	for (const QString &one : { path, untold }) {
		QFile file(one);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 40, [](int i) { return i % 24000 < 1500 ? int(15000 * std::sin(i * 0.02)) : 0; }));
	}
	snurra_scans known = snurra_known_scans(path), guessed;
	snurra_scan_all().run(path, known, SNURRA_SCAN_FULL);
	snurra_scanned year;
	year.tier = SNURRA_SCAN_FULL, year.version = 1;
	year.value = { { "year", 1994 }, { "spread", 8 } };
	known.insert("year", year);
	snurra_keep_scans(path, known);
	snurra_scan_all().run(untold, guessed, SNURRA_SCAN_QUICK);
	snurra_keep_scans(untold, guessed);
	snurra_hot_cues cues;
	cues[2].at_us = 4000000, cues[2].name = "drop", cues[2].loop_us = 2000000;
	snurra_keep_hot_cues(path, -1, cues);

	QXmlStreamReader xml(snurra_rekordbox_xml({ path, untold }, "a list"));
	QList<QXmlStreamAttributes> tracks, tempos, marks;
	int in_list = 0;
	while (!xml.atEnd()) {
		if (xml.readNext() != QXmlStreamReader::StartElement) continue;
		if (xml.name() == QLatin1String("TRACK") && xml.attributes().hasAttribute("Key")) ++in_list;
		else if (xml.name() == QLatin1String("TRACK")) tracks << xml.attributes();
		else if (xml.name() == QLatin1String("TEMPO")) tempos << xml.attributes();
		else if (xml.name() == QLatin1String("POSITION_MARK")) marks << xml.attributes();
	}
	QVERIFY2(!xml.hasError(), qPrintable(xml.errorString()));
	QCOMPARE(tracks.size(), 2);
	QCOMPARE(in_list, 2);
	QCOMPARE(tracks[0].value("AverageBpm").toString(), QString("120.00"));
	QCOMPARE(tracks[0].value("Name").toString(), QString("R&B \u00e5 <1>"));
	QVERIFY(tracks[0].value("Location").toString().startsWith("file://localhost/") && tracks[0].value("Location").toString().endsWith("R%26B%20%C3%A5%20%3C1%3E.wav"));
	QVERIFY(tracks[0].value("Comments").toString().contains("sounds like 1994 +-8"));
	/* Its energy first, as Mixed In Key writes it there (#energy). */
	QVERIFY2(QRegularExpression("^Energy [0-9]+, ").match(tracks[0].value("Comments").toString()).hasMatch(), qPrintable(tracks[0].value("Comments").toString()));
	QVERIFY(!tracks[1].hasAttribute("AverageBpm"));   /* a guess is not given away */
	QCOMPARE(tempos.size(), 1);
	QCOMPARE(tempos[0].value("Bpm").toString(), QString("120.00"));
	QCOMPARE(marks.size(), 1);   /* the person's, and not the sections found beside them */
	QCOMPARE(marks[0].value("Name").toString(), QString("drop"));
	QCOMPARE(marks[0].value("Type").toString(), QString("4"));
	QCOMPARE(marks[0].value("Start").toDouble(), 4.0);
	QCOMPARE(marks[0].value("End").toDouble(), 6.0);
	const QJsonArray tunes = QJsonDocument::fromJson(snurra_scans_json({ path, untold })).object().value("tunes").toArray();
	QCOMPARE(tunes.size(), 2);
	QCOMPARE(tunes[0].toObject().value("scans").toObject().value("beats").toObject().value("tier").toString(), QString("full"));
	QVERIFY(tunes[1].toObject().value("scans").toObject().isEmpty());
}

int run_scan_tests(int argc, char **argv) {
	scan_test test;
	return QTest::qExec(&test, argc, argv);
}

/*
 * A library ahead (scanner.h; the holder, 2026-12-18: "we run the heavy one
 * on the library in advance", "Whisper probably should run last on every
 * track"): each tune in full, then each one's lyrics -- not while anything
 * plays, and from its vocals separated for that alone, no stems kept.
 * Stand-ins for Demucs and Whisper, which say what they were asked.
 */
void scan_test::a_library_is_scanned_ahead_and_its_lyrics_heard_last() {
#ifdef CONFIG_SNURRA_LYRICS
	const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
	if (ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	QTemporaryDir dir;
	QStringList paths;
	for (int t = 0; t < 3; ++t) {
		paths << dir.filePath(QStringLiteral("tune %1.wav").arg(t));
		QFile file(paths.last());
		QVERIFY(file.open(QIODevice::WriteOnly));
		const int beat = 22000 + 1000 * t;
		/* Of other lengths, so they are done one after another. */
		file.write(make_wav_of(48000 * (t == 0 ? 10 : t == 1 ? 40 : 80), [beat](int i) { return i % beat < 2000 ? int(16000 * std::exp(-(i % beat) / 500.0) * std::sin((i % beat) * 0.02)) : 0; }));
	}
	const QString vocals = dir.filePath(QStringLiteral("vocals.mp3"));
	QCOMPARE(QProcess::execute(ffmpeg, { QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"), QStringLiteral("sine=d=3"), vocals }), 0);
	auto script = [&](const QString &name, const QString &body) {
		const QString at = dir.filePath(name);
		QFile file(at);
		if (!file.open(QIODevice::WriteOnly)) return QString();
		file.write(body.toUtf8());
		file.close();
		file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
		return at;
	};
	const QString asked = dir.filePath(QStringLiteral("asked.log"));
	/* Asked for the vocals alone, or it fails. */
	const QString demucs = script(QStringLiteral("demucs"), QStringLiteral("#!/bin/sh\n"
	                                                                       "echo \"demucs $*\" >> '%2'\n"
	                                                                       "out=; two=\n"
	                                                                       "while [ $# -gt 0 ]; do case \"$1\" in -o) out=$2; shift ;; --two-stems) two=$2; shift ;; esac; shift; done\n"
	                                                                       "[ \"$two\" = vocals ] || exit 5\n"
	                                                                       "mkdir -p \"$out/htdemucs\" && cp '%1' \"$out/htdemucs/vocals.mp3\"\n")
	                                                                .arg(vocals, asked));
	const QString whisper = script(QStringLiteral("whisper"), QStringLiteral("#!/bin/sh\n"
	                                                                         "echo \"whisper $1\" >> '%1'\n"
	                                                                         "out=\n"
	                                                                         "while [ $# -gt 0 ]; do case \"$1\" in --output_dir) out=$2; shift ;; esac; shift; done\n"
	                                                                         "cat > \"$out/vocals.json\" <<'JSON'\n"
	                                                                         "{\"language\": \"en\", \"segments\": [{\"start\": 0.5, \"end\": 2.0, \"text\": \" Hello there\","
	                                                                         " \"no_speech_prob\": 0.01, \"avg_logprob\": -0.2, \"compression_ratio\": 1.0,"
	                                                                         " \"words\": [{\"word\": \" Hello\", \"start\": 0.5, \"end\": 1.0}, {\"word\": \" there\", \"start\": 1.0, \"end\": 2.0}]}]}\n"
	                                                                         "JSON\n")
	                                                                  .arg(asked));
	qputenv("SNURRA_DEMUCS", demucs.toUtf8());
	qputenv("SNURRA_WHISPER", whisper.toUtf8());
	std::atomic<bool> playing{ true };
	snurra_scanner &scanner = snurra_scanner::shared();
	scanner.set_quiet([&playing] { return !playing.load(); });
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	settings.setValue(QStringLiteral("scan/ahead"), true);
	auto back = qScopeGuard([&scanner] {
		qunsetenv("SNURRA_DEMUCS");
		qunsetenv("SNURRA_WHISPER");
		scanner.set_quiet({});
		QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("scan/ahead"), false);
	});
	QVERIFY(snurra_scanner::ahead_on() && snurra_scanner::lyrics_ahead_on());
	playing = false;
	scanner.ahead(paths);
	auto full = [&] {
		return std::all_of(paths.begin(), paths.end(), [](const QString &path) { return snurra_known_scans(path).value("beats").tier == SNURRA_SCAN_FULL; });
	};
	/* Last: quiet from the start, and not one lyric before every tune is
	 * scanned in full. */
	QElapsedTimer waited;
	waited.start();
	while (!full() && waited.elapsed() < 120000) {
		QVERIFY2(!QFileInfo::exists(asked), "lyrics before the library was scanned");
		QTest::qWait(20);
	}
	QVERIFY(full());
	auto heard = [&] {
		return std::all_of(paths.begin(), paths.end(), [](const QString &path) { return !snurra_lyrics_of(path).empty(); });
	};
	QTRY_VERIFY_WITH_TIMEOUT(heard(), 60000);
	QCOMPARE(snurra_lyrics_of(paths[0]).lines[0].text, QStringLiteral("Hello there"));
	for (const QString &path : std::as_const(paths)) QVERIFY(snurra_separation::kept(path).isEmpty());
	QFile log(asked);
	QVERIFY(log.open(QIODevice::ReadOnly));
	const QList<QByteArray> lines = log.readAll().trimmed().split('\n');
	QCOMPARE(lines.size(), 6);   /* a separation and a hearing a tune, no more */
	QTRY_COMPARE_WITH_TIMEOUT(scanner.lyrics_left(), 0, 5000);

	/* One more while something plays: scanned in full, and its words
	 * heard only once nothing is. */
	playing = true;
	const QString later = dir.filePath(QStringLiteral("later.wav"));
	QVERIFY(QFile::copy(paths[0], later));
	scanner.ahead({ later });
	QTRY_VERIFY_WITH_TIMEOUT(snurra_known_scans(later).value("beats").tier == SNURRA_SCAN_FULL, 60000);
	QTest::qWait(1500);
	QVERIFY(snurra_lyrics_of(later).empty());
	playing = false;
	QTRY_VERIFY_WITH_TIMEOUT(!snurra_lyrics_of(later).empty(), 60000);
#else
	QSKIP("built without the lyrics");
#endif
}

/*
 * Behind, with nothing playing, nothing is done for nobody (app_state.h):
 * Android ended snurra for the processor it took there, twenty times on
 * the Fold3 from 2026-12-19. The windows' repeating timers stop and the
 * analysis pauses -- a tune halfway given up and scanned again after --
 * and in front again all of it goes on; something playing keeps it awake
 * behind. Driven through the seam the real signal calls, as Qt has no
 * public way to change the application's state.
 */
void scan_test::behind_with_nothing_playing_it_rests() {
	QTemporaryDir dir;
	const QString tune = dir.filePath(QStringLiteral("tune.wav"));
	{
		QFile file(tune);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 60, [](int i) { return i % 24000 < 2000 ? int(16000 * std::exp(-(i % 24000) / 500.0) * std::sin((i % 24000) * 0.02)) : 0; }));
	}
	snurra_app_state &app = snurra_app_state::shared();
	snurra_scanner &scanner = snurra_scanner::shared();
	app.set_rest_after(300);
	auto back = qScopeGuard([&app] {
		snurra_app_state_changed(Qt::ApplicationActive);
		app.set_rest_after(5000);
	});
	/* Something playing keeps it awake behind, and its displays going in
	 * front (motion.h), which a library still in front stops itself. */
	static std::atomic<bool> playing{ true };
	static const bool asked = [] {
		snurra_app_state::shared().keep_awake_while([] { return playing.load(); });
		return true;
	}();
	Q_UNUSED(asked);
	playing = true;
	snurra_library library(dir.path());
	snurra_motion::shared().moves_while(&library, [] { return playing.load(); });
	snurra_motion::shared().wake("the test");
	library.show();
	auto running = [&library] {
		int n = 0;
		for (QTimer *timer : library.findChildren<QTimer *>()) n += timer->isActive() && !timer->isSingleShot();
		return n;
	};
	const int ticking = running();
	/* Its look for new files and its glances; the marks are watched. */
	QVERIFY2(ticking >= 2, "the library's timers did not run to begin with");

	snurra_app_state_changed(Qt::ApplicationSuspended);
	QVERIFY(app.behind());
	QTest::qWait(1500);
	QVERIFY(!app.resting());
	QCOMPARE(running(), ticking);

	/* Begun in full, then nothing plays: at rest, the tune given up. */
	QSignalSpy scanned(&scanner, &snurra_scanner::scanned);
	scanner.scan({ tune });
	QTest::qWait(200);
	playing = false;
	QTRY_VERIFY_WITH_TIMEOUT(app.resting(), 3000);
	QVERIFY(scanner.paused());
	QCOMPARE(running(), 0);
	QVERIFY(app.timers_stopped() >= ticking);
	/* And next to no processor: what Android measures. */
	const auto cpu_s = [] {
		rusage used{};
		getrusage(RUSAGE_SELF, &used);
		return double(used.ru_utime.tv_sec + used.ru_stime.tv_sec) + double(used.ru_utime.tv_usec + used.ru_stime.tv_usec) / 1e6;
	};
	const double cpu_before = cpu_s();
	QTest::qWait(3000);
	const double cpu_rested = cpu_s() - cpu_before;
	qInfo("%.3f s of processor in 3 s at rest", cpu_rested);
	QVERIFY2(cpu_rested < 0.3, qPrintable(QStringLiteral("%1 s of processor in 3 s at rest").arg(cpu_rested)));
	QCOMPARE(scanned.size(), 0);
	QVERIFY(snurra_known_scans(tune).value("beats").tier != SNURRA_SCAN_FULL);
	QCOMPARE(scanner.left(), 1);   /* put back, not lost */

	/* Played from the notification, behind: awake at once. */
	playing = true;
	QTRY_VERIFY_WITH_TIMEOUT(!app.resting(), 2000);
	QVERIFY(!scanner.paused());
	QCOMPARE(running(), ticking);
	playing = false;
	QTRY_VERIFY_WITH_TIMEOUT(app.resting(), 3000);

	/* In front: all of it goes on, the tune scanned in full. */
	snurra_app_state_changed(Qt::ApplicationActive);
	QVERIFY(!app.resting());
	QCOMPARE(running(), ticking);
	QTRY_COMPARE_WITH_TIMEOUT(scanned.size(), 1, 300000);   /* a loaded machine took 139 s */
	QCOMPARE(snurra_known_scans(tune).value("beats").tier, SNURRA_SCAN_FULL);
	/* Inactive is a desktop's window without the focus: no rest. */
	snurra_app_state_changed(Qt::ApplicationInactive);
	QTest::qWait(1500);
	QVERIFY(!app.resting());
}

/* Closed while Demucs was at work, snurra never ended (2026-12-20). */
void scan_test::a_program_left_while_it_scans_ends() {
#ifdef CONFIG_SNURRA_STEMS
	QTemporaryDir dir;
	const QString tune = dir.filePath(QStringLiteral("tune.wav")), demucs = dir.filePath(QStringLiteral("demucs"));
	QFile file(tune);
	QVERIFY(file.open(QIODevice::WriteOnly));
	file.write(make_wav_of(48000 * 2, [](int i) { return int(8000 * std::sin(i * 0.05)); }));
	file.close();
	QFile program(demucs);
	QVERIFY(program.open(QIODevice::WriteOnly));
	program.write(QStringLiteral("#!/bin/sh\n: > '%1.begun'\nexec sleep 40\n").arg(tune).toUtf8());
	program.close();
	program.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
	QProcess child;
	QProcessEnvironment with = QProcessEnvironment::systemEnvironment();
	with.insert(QStringLiteral("SNURRA_TEST_LEAVING"), tune);
	with.insert(QStringLiteral("SNURRA_DEMUCS"), demucs);
	with.insert(QStringLiteral("SNURRA_CACHE"), dir.filePath(QStringLiteral("cache")));
	child.setProcessEnvironment(with);
	child.setProcessChannelMode(QProcess::ForwardedErrorChannel);
	child.start(QCoreApplication::applicationFilePath(), QStringList());
	QVERIFY(child.waitForStarted());
	const bool ended = child.waitForFinished(30000);
	if (!ended) {
		child.kill();
		child.waitForFinished(5000);
	}
	QVERIFY2(ended, "still there 30 s later");
	QCOMPARE(child.exitStatus(), QProcess::NormalExit);
	QCOMPARE(child.exitCode(), 0);
#else
	QSKIP("built without the stems");
#endif
}

/*
 * What is known of a tune in its own file (notes.h, project.md #notes; the
 * holder, 2027-01-01: "the main authority of metadata should be around the
 * files themselves"): read back at once, written once it is due with the
 * sound as it was, and there for a snurra that has never seen it -- in the
 * tags where its format has any, else in one file beside it. The tune is
 * then not another one: what the store kept of it stays its.
 */
void scan_test::what_is_known_of_a_tune_is_kept_in_its_own_file_data() {
	QTest::addColumn<QStringList>("arguments");
	QTest::addColumn<QString>("ending");
	QTest::addColumn<bool>("in_tags");
	QTest::newRow("mp3") << QStringList{ "-c:a", "libmp3lame" } << "mp3" << true;
	QTest::newRow("mp3, its tags of the old kind") << QStringList{ "-c:a", "libmp3lame", "-write_id3v2", "0", "-write_id3v1", "1" } << "mp3" << true;
	QTest::newRow("flac") << QStringList{ "-c:a", "flac" } << "flac" << true;
	QTest::newRow("ogg") << QStringList{ "-c:a", "libvorbis" } << "ogg" << true;
	QTest::newRow("opus") << QStringList{ "-c:a", "libopus" } << "opus" << true;
	QTest::newRow("m4a") << QStringList{ "-c:a", "aac" } << "m4a" << true;
	QTest::newRow("wav") << QStringList{ "-c:a", "pcm_s16le" } << "wav" << true;
	QTest::newRow("webm") << QStringList{ "-c:a", "libopus" } << "webm" << false;
}

void scan_test::what_is_known_of_a_tune_is_kept_in_its_own_file() {
	QFETCH(QStringList, arguments);
	QFETCH(QString, ending);
	QFETCH(bool, in_tags);
	const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
	if (ffmpeg.isEmpty()) QSKIP("no ffmpeg program to encode the tunes with");
	if (!snurra_notes_can_tag()) QSKIP("built without TagLib (libtag-dev)");
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	settings.setValue(QStringLiteral("scan/beside"), true);
	settings.setValue(QStringLiteral("scan/notes_in_files"), true);
	settings.sync();
	QTemporaryDir dir, other_cache;
	const QByteArray was_cache = qgetenv("SNURRA_CACHE");
	auto off = qScopeGuard([was_cache] {
		if (was_cache.isEmpty()) qunsetenv("SNURRA_CACHE");
		else qputenv("SNURRA_CACHE", was_cache);
		QSettings back(QStringLiteral("snurra"), QStringLiteral("snurra"));
		back.setValue(QStringLiteral("scan/beside"), false);
		back.remove(QStringLiteral("scan/notes_in_files"));
	});
	const QString wav = dir.filePath(QStringLiteral("made.wav")), path = dir.filePath(QStringLiteral("tune.") + ending);
	{
		QFile file(wav);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 12, [](int i) { return i % 24000 < 1500 ? int(15000 * std::sin(i * 0.02)) : 0; }));
	}
	auto run = [&](const QStringList &asked) {
		QProcess process;
		process.start(ffmpeg, QStringList{ "-nostdin", "-hide_banner", "-loglevel", "error", "-y" } + asked);
		return process.waitForFinished(60000) && process.exitCode() == 0 ? process.readAllStandardOutput() : QByteArray("failed: ") + process.readAllStandardError();
	};
	QCOMPARE(run(QStringList{ "-i", wav, "-map_metadata", "-1", "-metadata", "title=Sm\u00f6rg\u00e5s", "-metadata", "artist=Someone" } + arguments + QStringList{ path }), QByteArray());
	/* Each packet of its sound, with its time; not what FFmpeg hands on
	 * beside an Ogg's first, which is its tags. */
	auto packets = [&] {
		QList<QByteArray> lines = run({ "-i", path, "-map", "0:a", "-c", "copy", "-f", "framemd5", "-" }).split('\n');
		for (QByteArray &line : lines)
			if (const qsizetype beside = line.indexOf(", S="); beside >= 0) line.truncate(beside);
		return lines.join('\n');
	};
	const QByteArray sound = packets(), bytes = [&] { QFile file(path); return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray(); }();
	QVERIFY(sound.size() > 1000);

	snurra_scans known;
	snurra_scanned beats;
	beats.tier = SNURRA_SCAN_FULL;
	beats.version = 3;
	beats.from = QStringLiteral("the mix");
	beats.value = QJsonObject{ { "bpm", 120.0 }, { "parts", QJsonArray{ 1.5, 2.25 } } };
	known.insert(QStringLiteral("beats"), beats);
	snurra_keep_scans(path, known);
	snurra_hot_cues cues;
	cues[3].at_us = 2500000;
	cues[3].name = QStringLiteral("the \"drop\" (one)");
	snurra_keep_hot_cues(path, -1, cues);
	snurra_put_genre_beside(path, QStringLiteral("Speed Garage"));
	snurra_put_source_genre_beside(path, QStringLiteral("discogs"), QJsonObject{ { "genre", "UK Garage" }, { "by", "own" } });
	snurra_put_rating_beside(path, 4);
	snurra_put_colour_beside(path, QStringLiteral("blue"));
	snurra_beat_grid grid;
	grid.period = 24000;
	grid.first = 480;
	grid.rate = 48000;
	snurra_beat_map map, read_map;
	map.one = 2;
	map.sure = 3.5;
	for (int i = 0; i < 24; ++i) map.at.push_back(0.01 + 0.5 * i + (i == 7 ? 0.0123 : 0));
	snurra_cache_beat_map(path, -1, grid, map);
	snurra_keep_one(path, -1, 1.0101);

	/* Read so from now on, and nothing written yet: the file is as it was. */
	QCOMPARE(snurra_read_rating_beside(path), 4);
	QCOMPARE(snurra_read_genre_beside(path), QStringLiteral("Speed Garage"));
	QFile now(path);
	QVERIFY(now.open(QIODevice::ReadOnly));
	QVERIFY(now.readAll() == bytes);
	now.close();
	const QString stamp = snurra_kept_stamp(path), key = snurra_track_key(path);
	const QDateTime time = QFileInfo(path).lastModified();
	snurra_write_notes_now();
	QCOMPARE(QFileInfo::exists(snurra_notes_file(path)), !in_tags);
	QVERIFY(!QFileInfo::exists(dir.filePath(QLatin1String(SNURRA_BESIDE_NAME))));
	QCOMPARE(packets(), sound);

	const snurra_tags tags = snurra_read_tags(path);
	QCOMPARE(tags.title, QStringLiteral("Sm\u00f6rg\u00e5s"));
	QCOMPARE(tags.artist, QStringLiteral("Someone"));
	/* Its size is another, and it is the same tune. */
	QCOMPARE(QFileInfo(path).lastModified(), in_tags ? time.addSecs(1) : time);
	QCOMPARE(snurra_kept_stamp(path), stamp);
	QCOMPARE(snurra_track_key(path), key);
	QCOMPARE(snurra_kept_scans(path).value(QStringLiteral("beats")).value, beats.value);

	/* Another machine's snurra: all of it from the file. */
	auto all_there = [&](const QString &file, bool same_sound) {
		QCOMPARE(snurra_read_rating_beside(file), 4);
		QCOMPARE(snurra_read_colour_beside(file), QStringLiteral("blue"));
		QCOMPARE(snurra_read_genre_beside(file), QStringLiteral("Speed Garage"));
		QCOMPARE(snurra_read_source_genre_beside(file, QStringLiteral("discogs")).value(QLatin1String("by")).toString(), QStringLiteral("own"));
		QCOMPARE(snurra_kept_hot_cues(file, -1)[3].name, cues[3].name);
		QCOMPARE(snurra_kept_hot_cues(file, -1)[3].at_us, qint64(2500000));
		QCOMPARE(snurra_kept_one(file, -1), 1.0101);
		QCOMPARE(snurra_kept_scans(file).contains(QStringLiteral("beats")), same_sound);
		QCOMPARE(snurra_cached_beat_map(file, -1, grid, read_map), same_sound);
		if (!same_sound) return;
		QCOMPARE(snurra_kept_scans(file).value(QStringLiteral("beats")).value, beats.value);
		QCOMPARE(read_map.one, 2);
		QCOMPARE(read_map.at.size(), map.at.size());
		for (size_t i = 0; i < map.at.size(); ++i) QVERIFY(std::abs(read_map.at[i] - map.at[i]) < 0.0001);
	};
	qputenv("SNURRA_CACHE", other_cache.path().toUtf8());
	const QString copy = dir.filePath(QStringLiteral("copy.") + ending);
	QVERIFY(QFile::copy(path, copy));
	if (!in_tags) QVERIFY(QFile::copy(snurra_notes_file(path), snurra_notes_file(copy)));
	all_there(copy, true);
	if (QTest::currentTestFailed()) return;

	/* Converted, its tags go along and its beats are not those: the cues
	 * and a person's words stay, what was scanned does not. */
	if (ending == QLatin1String("flac")) {
		const QString other = dir.filePath(QStringLiteral("converted.mp3"));
		QCOMPARE(run({ "-i", path, "-c:a", "libmp3lame", other }), QByteArray());
		all_there(other, false);
		if (QTest::currentTestFailed()) return;
	}

	/* Written by another meanwhile: what waits here is laid over that. */
	snurra_put_rating_beside(copy, 2);
	QJsonObject theirs = snurra_entry_of(snurra_read_notes(copy));
	theirs.insert(QStringLiteral("genre"), QStringLiteral("House"));
	QString why;
	QVERIFY2(snurra_write_notes(copy, snurra_notes_of(theirs), why), qPrintable(why));
	QCOMPARE(snurra_read_genre_beside(copy), QStringLiteral("House"));
	QCOMPARE(snurra_read_rating_beside(copy), 2);
	snurra_write_notes_now();
	theirs = snurra_entry_of(snurra_read_notes(copy));
	QCOMPARE(theirs.value(QLatin1String("genre")).toString(), QStringLiteral("House"));
	QCOMPARE(theirs.value(QLatin1String("rating")).toInt(), 2);

	/* A later snurra's are not written over. */
	snurra_form later;
	QVERIFY(snurra_read_form("(snurra 2 (rating (stars 5)))", later, why));
	QVERIFY2(snurra_write_notes(copy, later, why), qPrintable(why));
	snurra_put_rating_beside(copy, 1);
	snurra_write_notes_now();
	QCOMPARE(snurra_write_form(snurra_read_notes(copy)), QByteArray("(snurra 2 (rating (stars 5)))"));
}

/* The notes' form (sexpr.h): what was written is read the same, whatever
 * the text, and what is cut short or is no form is nothing at all. */
void scan_test::a_form_reads_back_as_written_and_a_broken_one_not_at_all() {
	const QJsonObject entry{ { "genre", QStringLiteral("a \"b\" \\ (c) ; \u00f6\n\t") }, { "rating", 3 }, { "odd name", QJsonArray{ 1, "1", true, QJsonValue(), QJsonObject{ { "x", -0.000001 } } } } };
	const QByteArray written = snurra_write_form(snurra_notes_of(entry));
	snurra_form read;
	QString why;
	QVERIFY2(snurra_read_form(written, read, why), qPrintable(why));
	QCOMPARE(snurra_entry_of(read), entry);
	for (int cut = 0; cut < written.size(); ++cut) {
		snurra_form none;
		QVERIFY2(!snurra_read_form(written.left(cut), none, why), qPrintable(QStringLiteral("cut at %1 it was read").arg(cut)));
	}
	for (const QByteArray &broken : { QByteArray("(snurra 1))"), QByteArray("(snurra 1) (snurra 1)"), QByteArray(")"), QByteArray(100000, '('), QByteArray("(a \"\\") })
		QVERIFY2(!snurra_read_form(broken, read, why), broken.left(20).constData());
}

/*
 * What is found, kept in the store and written beside the tune (beside.h,
 * store.h; the holder, 2026-12-18: "Write everything into files next to
 * the files or into the files tags, we also cache all of this in an
 * sqlite db"): in full only, a folder's file for all its tunes; and read
 * from there where nothing else is kept -- another machine's cache -- but
 * not once the tune has changed.
 */
void scan_test::what_is_found_is_written_beside_and_read_from_there() {
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("scan/beside"), true);
	auto off = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("scan/beside"), false); });
	QTemporaryDir dir, other_cache;
	const QString path = dir.filePath(QStringLiteral("tune.wav")), second = dir.filePath(QStringLiteral("other.wav"));
	for (const QString &one : { path, second }) {
		QFile file(one);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 30, [](int i) { return i % 24000 < 1500 ? int(15000 * std::sin(i * 0.02)) : 0; }));
	}
	snurra_scans known = snurra_known_scans(path), guessed;
	snurra_scan_all().run(path, known, SNURRA_SCAN_FULL);
	snurra_keep_scans(path, known);
	snurra_scan_all().run(second, guessed, SNURRA_SCAN_QUICK);
	snurra_keep_scans(second, guessed);
	QVERIFY(snurra_store_ready());
	/* The cues a person set, and lyrics made here. */
	snurra_hot_cues cues;
	cues[3].at_us = 2500000;
	cues[3].name = QStringLiteral("drop");
	snurra_keep_hot_cues(path, -1, cues);
	QByteArray made = "[re:snurra lyrics 2]\n";
	for (int i = 0; i < 8; ++i) made += QStringLiteral("[00:%1.00]line %2\n").arg(i * 3 + 2, 2, 10, QLatin1Char('0')).arg(i).toUtf8();
	{
		QDir().mkpath(QFileInfo(snurra_lyrics_kept_file(path)).absolutePath());
		QFile file(snurra_lyrics_kept_file(path));
		QVERIFY(file.open(QIODevice::WriteOnly) && file.write(made) > 0);
	}
	snurra_put_lyrics_beside(path);
	const QString lrc = dir.filePath(QStringLiteral("tune.lrc"));
	QVERIFY(QFileInfo::exists(lrc));
	QVERIFY(snurra_lyrics_beside(path).isEmpty() && snurra_lyrics_ours_beside(path) == lrc);   /* snurra's own, no person's */
	snurra_write_beside_now();
	QFile beside(dir.filePath(QLatin1String(SNURRA_BESIDE_NAME)));
	QVERIFY(beside.open(QIODevice::ReadOnly));
	const QJsonObject tunes = QJsonDocument::fromJson(beside.readAll()).object().value(QLatin1String("tunes")).toObject();
	QCOMPARE(tunes.keys(), QStringList{ QStringLiteral("tune.wav") });   /* the glance's guesses are not written */
	QVERIFY(tunes.value(QLatin1String("tune.wav")).toObject().value(QLatin1String("scans")).toObject().contains(QLatin1String("beats")));
	QCOMPARE(tunes.value(QLatin1String("tune.wav")).toObject().value(QLatin1String("cues")).toArray().at(3).toObject().value(QLatin1String("name")).toString(), QStringLiteral("drop"));
	QCOMPARE(snurra_read_cues_beside(path).size(), SNURRA_HOT_CUES);
	/* Another cache, empty: read from beside it, and into that store. */
	const QByteArray was = qgetenv("SNURRA_CACHE");
	qputenv("SNURRA_CACHE", other_cache.path().toUtf8());
	auto back = qScopeGuard([was] { qputenv("SNURRA_CACHE", was); });
	const snurra_scans read = snurra_kept_scans(path);
	QCOMPARE(read.value(QStringLiteral("beats")).value, known.value(QStringLiteral("beats")).value);
	QVERIFY(QFileInfo::exists(other_cache.filePath(QStringLiteral("snurra.db"))));
	QCOMPARE(snurra_lyrics_file(path), lrc);
	QCOMPARE(snurra_lyrics_of(path).lines.size(), size_t(8));
	/* A person's own beside it is never written over. */
	{
		QFile own(lrc);
		QVERIFY(own.open(QIODevice::WriteOnly) && own.write("[00:01.00]mine\n") > 0);
	}
	snurra_put_lyrics_beside(path);
	QFile still(lrc);
	QVERIFY(still.open(QIODevice::ReadOnly));
	QCOMPARE(still.readAll(), QByteArray("[00:01.00]mine\n"));
	/* The tune changed: what is beside it is of another, and not taken. */
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::Append));
		file.write(QByteArray(4, '\0'));
	}
	QVERIFY(snurra_kept_scans(path).isEmpty());
}


/*
 * The scan's genre step reads no sound: the 135 numbers the year step
 * keeps beside the year, and the beats' tempo where there are beats --
 * one recording of the AcousticBrainz validation half, heard as Classical
 * (beats_test's the_genre_is_heard_as_it_was_taught). A year kept without
 * them, as before they were kept, gives nothing.
 */
void scan_test::the_genre_is_made_from_the_bands_the_year_kept() {
	const std::vector<snurra_scan_step> &steps = snurra_scan_all().steps();
	const auto genre = std::find_if(steps.begin(), steps.end(), [](const snurra_scan_step &step) { return step.name == QLatin1String("genre"); });
	QVERIFY(genre != steps.end());
	QVERIFY(genre->uses.contains(QStringLiteral("year")));
	const double heard[] = {
		-10.7726, -4.10249, -3.22877, -2.95595, -1.6786, -1.73562, -2.36158, -1.70586,
		-2.29299, -3.00975, -3.37468, -3.87614, -3.94525, -4.55978, -4.83897, -5.39549,
		-5.78934, -6.57831, -7.20581, -8.39648, -9.75686, -10.6036, -12.182, -13.7959,
		-15.268, -16.4532, -16.4881, 0.565599, 1.40185, 1.28463, 1.07449, 0.88106,
		0.774927, 0.81919, 1.09793, 0.886619, 1.1098, 0.941287, 1.19075, 1.0399,
		0.943824, 1.47278, 1.18905, 1.88659, 1.91553, 1.73411, 1.65154, 1.47241,
		2.43658, 2.07475, 2.07062, 2.21103, 0.871538, 0.356436, -0.860974, -3.29639,
		-3.14834, -2.58881, -2.00997, -1.5922, -1.79544, -2.21492, -2.17779, -2.40332,
		-2.16016, -2.46113, -2.75673, -2.63216, -2.91087, -3.17149, -3.82528, -4.37277,
		-4.72923, -4.57433, -5.33175, -5.45741, -4.95343, -3.56676, -2.11817, -0.797267,
		-0.536414, -0.250323, -0.571281, -0.749599, -0.491798, -0.828983, -0.859942, -1.02102,
		-0.830264, -0.894521, -0.706489, -0.724614, -0.653376, -0.773485, -0.728811, -0.699395,
		-0.733027, -0.518093, -0.435477, -0.558521, -0.536321, -0.692982, -0.256573, -0.262048,
		-0.139021, -0.110365, -0.374871, -0.502339, 0.395053, 0.989985, 0.587174, 0.74773,
		0.326546, 0.195659, -0.0903524, 0.47719, 0.25908, 0.680429, 0.466935, 0.802981,
		0.544884, 0.434439, 0.97101, 0.75514, 1.71487, 1.97098, 1.56011, 1.51178,
		1.09076, 2.58554, 2.04278, 2.19071, 2.30881, 0.935306, 0.439238,
	};
	QJsonArray bands;
	for (double v : heard) bands.append(v);
	snurra_scans known;
	known.insert(QStringLiteral("year"), { SNURRA_SCAN_FULL, SNURRA_YEAR_VERSION, QString(), { { QStringLiteral("year"), 1990 }, { QStringLiteral("bands"), bands } } });
	QHash<QString, QJsonObject> made;
	QVERIFY(genre->full({ QStringLiteral("/nowhere.flac"), known, {} }, made));
	QCOMPARE(made.value(QStringLiteral("genre")).value(QLatin1String("family")).toString(), QStringLiteral("Classical"));
	QCOMPARE(made.value(QStringLiteral("genre")).value(QLatin1String("wide")).toString(), QStringLiteral("Classical"));
	/* Where no family stands out, its wide kind is what a deck and the list
	 * are told, and how sure of that. */
	known.insert(QStringLiteral("genre"), { SNURRA_SCAN_FULL, SNURRA_GENRE_VERSION, QString(),
	                                        { { QStringLiteral("genre"), QString() }, { QStringLiteral("family"), QString() }, { QStringLiteral("likeliest"), QStringLiteral("House") }, { QStringLiteral("sure"), 0 }, { QStringLiteral("wide"), QStringLiteral("Electronic") }, { QStringLiteral("wide_sure"), 0.75 } } });
	QCOMPARE(snurra_sound_parts_of(known).genre, QStringLiteral("Electronic"));
	QCOMPARE(snurra_sound_parts_of(known).genre_sure, 0.75);
	snurra_scans old;
	old.insert(QStringLiteral("year"), { SNURRA_SCAN_FULL, 1, QString(), { { QStringLiteral("year"), 1990 } } });
	made.clear();
	QVERIFY(!genre->full({ QStringLiteral("/nowhere.flac"), old, {} }, made));
	QVERIFY(made.isEmpty());

	/* The year itself, where only its network has changed since: from those
	 * bands, the file not read -- there is none -- and all beside it kept;
	 * but heard where its parts moved, and where a person asks. */
	const auto year = std::find_if(steps.begin(), steps.end(), [](const snurra_scan_step &step) { return step.name == QLatin1String("year"); });
	QVERIFY(year != steps.end());
	QJsonObject before{ { QStringLiteral("year"), 1900 }, { QStringLiteral("bands"), bands }, { QStringLiteral("genre_parts"), QJsonArray{ 7 } } };
	known.insert(QStringLiteral("year"), { SNURRA_SCAN_FULL, SNURRA_YEAR_SAME_BANDS, QString(), before });
	QVERIFY(year->full({ QStringLiteral("/nowhere.flac"), known, {} }, made));
	const QJsonObject again = made.value(QStringLiteral("year"));
	QVERIFY(again.value(QLatin1String("year")).toInt() > 1950);
	QCOMPARE(again.value(QLatin1String("bands")).toArray(), bands);
	QCOMPARE(again.value(QLatin1String("genre_parts")).toArray(), (QJsonArray{ 7 }));
	made.clear();
	QVERIFY(!year->full({ QStringLiteral("/nowhere.flac"), known, {}, { QStringLiteral("year") } }, made));
	before.insert(QStringLiteral("parts"), QJsonArray{ QJsonArray{ 0, 1980, 5 }, QJsonArray{ 60, 2000, 5 } });
	known.insert(QStringLiteral("year"), { SNURRA_SCAN_FULL, SNURRA_YEAR_SAME_BANDS, QString(), before });
	QVERIFY(!year->full({ QStringLiteral("/nowhere.flac"), known, {} }, made));
	QVERIFY(made.isEmpty());
}

/*
 * What is struck on each beat, a step of its own (strikes.h): read at the
 * beats kept, of the whole and of each part the year step found, a kick on
 * each and then a kick and a snare in turn; and how sharply it moves, all
 * there is where there is no beat.
 * The genre step takes it, a part's by where the part begins, and is made
 * again once it comes: a tune scanned before it was heard is named without.
 */
void scan_test::the_genre_hears_what_is_struck_on_each_beat() {
	const std::vector<snurra_scan_step> &steps = snurra_scan_all().steps();
	auto step_of = [&steps](const char *name) { return std::find_if(steps.begin(), steps.end(), [name](const snurra_scan_step &step) { return step.name == QLatin1String(name); }); };
	const auto strikes = step_of("strikes"), genre = step_of("genre");
	QVERIFY(strikes != steps.end() && genre != steps.end());
	QVERIFY(strikes->uses.contains(QStringLiteral("beats")) && strikes->uses.contains(QStringLiteral("year")) && genre->uses.contains(QStringLiteral("strikes")));
	/* A minute of a kick on each beat at 120, then one of kick and snare. */
	constexpr int RATE = 48000, BEAT = RATE / 2;
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("struck.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(240 * BEAT, [](int i) {
			const int beat = i / BEAT;
			const double t = double(i % BEAT) / RATE;
			if (beat >= 120 && beat % 2) return int(9000 * std::exp(-t / 0.04) * (double((uint32_t(i) * 2654435761u) >> 16) / 32768.0 - 1));
			return int(20000 * std::exp(-t / 0.06) * std::cos(2 * M_PI * 55 * t));
		}));
	}
	QJsonArray plain;
	for (int i = 0; i < 135; ++i) plain.append(i < 27 ? -3.3 : 0.0);
	const QJsonArray parts{ QJsonObject{ { QStringLiteral("from"), 0 }, { QStringLiteral("bands"), plain } }, QJsonObject{ { QStringLiteral("from"), 60 }, { QStringLiteral("bands"), plain } } };
	snurra_scans known;
	known.insert(QStringLiteral("year"), { SNURRA_SCAN_FULL, SNURRA_YEAR_VERSION, QString(), { { QStringLiteral("year"), 1990 }, { QStringLiteral("bands"), plain }, { QStringLiteral("genre_parts"), parts } } });
	QHash<QString, QJsonObject> made;
	QVERIFY(strikes->full({ path, known, {} }, made));
	const QJsonObject beatless = made.value(QStringLiteral("strikes"));
	QVERIFY(beatless.contains(QLatin1String("strikes")) && beatless.value(QLatin1String("strikes")).toArray().isEmpty());
	QCOMPARE(beatless.value(QLatin1String("sharp")).toArray().size(), 3 * SNURRA_SHARP_BANDS + 1);
	const QString before = snurra_scan_pipeline::stamp(*genre, known);
	known.insert(QStringLiteral("beats"), { SNURRA_SCAN_FULL, 1, QString(), { { QStringLiteral("period"), BEAT }, { QStringLiteral("first"), 0 }, { QStringLiteral("rate"), RATE }, { QStringLiteral("bpm"), 120 }, { QStringLiteral("confidence"), 10 } } });
	const QString beats_only = snurra_scan_pipeline::stamp(*genre, known);
	QVERIFY(strikes->full({ path, known, {} }, made));
	const QJsonObject struck = made.value(QStringLiteral("strikes"));
	const QJsonArray whole = struck.value(QLatin1String("strikes")).toArray(), its = struck.value(QLatin1String("parts")).toArray();
	QCOMPARE(whole.size(), 4 * SNURRA_STRIKE_BANDS + 4);
	QCOMPARE(its.size(), 2);
	QCOMPARE(struck.value(QLatin1String("sharp")), beatless.value(QLatin1String("sharp")));
	QCOMPARE(its[0].toObject().value(QLatin1String("sharp")).toArray().size(), 3 * SNURRA_SHARP_BANDS + 1);
	QVERIFY(its[0].toObject().value(QLatin1String("sharp")) != its[1].toObject().value(QLatin1String("sharp")));
	QCOMPARE(its[1].toObject().value(QLatin1String("from")).toDouble(), 60.0);
	/* How much the lowest band changes from one beat to the next. */
	auto change = [](const QJsonArray &numbers) { return numbers[2 * SNURRA_STRIKE_BANDS].toDouble(-1); };
	const double first = change(its[0].toObject().value(QLatin1String("strikes")).toArray()), second = change(its[1].toObject().value(QLatin1String("strikes")).toArray());
	QVERIFY2(first >= 0 && first < 0.05 && second > 0.8, qPrintable(QStringLiteral("%1, then %2").arg(first).arg(second)));
	known.insert(QStringLiteral("strikes"), { SNURRA_SCAN_FULL, SNURRA_STRIKES_VERSION, QString(), struck });
	QVERIFY(before != beats_only && snurra_scan_pipeline::stamp(*genre, known) != beats_only);
	/* A recording only this step tells for drum and bass, all it heard: named
	 * so with it, and of two parts of the same bands only the one that has
	 * it, taken by where the part begins. */
	QJsonArray bands, drums, sharp;
	for (float v : STRUCK_BANDS) bands.append(double(v));
	for (float v : STRUCK_STRIKES) drums.append(double(v));
	for (float v : STRUCK_SHARP) sharp.append(double(v));
	auto part = [](double from, const char *name, const QJsonArray &numbers) { return QJsonObject{ { QStringLiteral("from"), from }, { QLatin1String(name), numbers } }; };
	snurra_scans tune;
	tune.insert(QStringLiteral("year"), { SNURRA_SCAN_FULL, SNURRA_YEAR_VERSION, QString(),
	                                      { { QStringLiteral("year"), 1998 }, { QStringLiteral("bands"), bands }, { QStringLiteral("genre_parts"), QJsonArray{ part(0, "bands", bands), part(90, "bands", bands) } } } });
	tune.insert(QStringLiteral("beats"), { SNURRA_SCAN_FULL, 1, QString(), { { QStringLiteral("period"), 60 * RATE / STRUCK_BPM }, { QStringLiteral("first"), 0 }, { QStringLiteral("rate"), RATE }, { QStringLiteral("bpm"), STRUCK_BPM }, { QStringLiteral("confidence"), 10 } } });
	auto named = [&] {
		QHash<QString, QJsonObject> found;
		return genre->full({ path, tune, {} }, found) ? found.value(QStringLiteral("genre")) : QJsonObject{};
	};
	QJsonObject both = part(90, "strikes", drums);
	both.insert(QStringLiteral("sharp"), sharp);
	const QJsonObject without = named();
	QCOMPARE(without.value(QLatin1String("family")).toString(), QString());
	QCOMPARE(without.value(QLatin1String("wide")).toString(), QStringLiteral("Electronic"));
	tune.insert(QStringLiteral("strikes"), { SNURRA_SCAN_FULL, SNURRA_STRIKES_VERSION, QString(), { { QStringLiteral("strikes"), drums }, { QStringLiteral("sharp"), sharp }, { QStringLiteral("parts"), QJsonArray{ both } } } });
	const QJsonObject with = named();
	QCOMPARE(with.value(QLatin1String("family")).toString(), QStringLiteral("Drum and Bass"));
	const QJsonArray moved = with.value(QLatin1String("parts")).toArray();
	QCOMPARE(moved.size(), 2);
	QCOMPARE(moved[0].toObject().value(QLatin1String("family")).toString(), QString());
	QCOMPARE(moved[1].toObject().value(QLatin1String("family")).toString(), QStringLiteral("Drum and Bass"));
	QCOMPARE(moved[1].toObject().value(QLatin1String("from")).toDouble(), 90.0);
}

/*
 * A track whose sound moves (year.h, the holder, 2026-12-23), much as
 * beats_test's where_the_year_and_genre_move_within_a_track_are_found
 * makes it: two minutes of chords through a radio's band, then two of a
 * bare kick. The year step in full keeps what is heard of it: the parts of
 * the year, and two of the genre, the second from within twenty seconds of
 * where it changes, with its numbers; parts are read back as a deck and
 * the list take them. A glance keeps none, nor does the full step of four
 * minutes of the chords alone. The genre step
 * names each part whose bands the year step kept, and a part named as the
 * one before it is that one's: the Classical recording's numbers of
 * the_genre_is_made_from_the_bands_the_year_kept twice are one part, so
 * none.
 */
void scan_test::where_the_year_and_genre_move_the_scan_keeps_their_parts() {
	const std::vector<snurra_scan_step> &steps = snurra_scan_all().steps();
	const auto year = std::find_if(steps.begin(), steps.end(), [](const snurra_scan_step &step) { return step.name == QLatin1String("year"); });
	const auto genre = std::find_if(steps.begin(), steps.end(), [](const snurra_scan_step &step) { return step.name == QLatin1String("genre"); });
	QVERIFY(year != steps.end() && genre != steps.end());
	constexpr int RATE = 48000;
	/* I IV V I in C, two seconds a chord, through a radio's band. */
	auto radio_chords = [](int frames) {
		const int progression[4][3] = { { 60, 64, 67 }, { 65, 69, 72 }, { 67, 71, 74 }, { 60, 64, 67 } };
		std::vector<float> v(size_t(frames), 0.0f);
		double a = 0, b = 0;
		for (int i = 0; i < frames; ++i) {
			const int *chord = progression[(i / (2 * RATE)) % 4];
			const double t = double(i % (60 * RATE)) / RATE;
			double x = 0;
			for (int n = 0; n < 3; ++n) {
				const double hz = 440 * std::pow(2.0, (chord[n] - 69) / 12.0);
				for (int h = 1; h <= 4; ++h) x += 0.05 / h * std::sin(2 * M_PI * hz * h * t);
			}
			x += 0.08 * std::sin(2 * M_PI * 440 * std::pow(2.0, (chord[0] - 12 - 69) / 12.0) * t);
			a += (x - a) * 0.3;
			b += (a - b) * 0.04;
			v[size_t(i)] = float(4 * (a - b));
		}
		return v;
	};
	/* A kick on every beat at 124 BPM: a decaying 55 Hz thump and a click. */
	auto kick = [](int frames) {
		std::vector<float> v(size_t(frames), 0.0f);
		const double period = 60.0 * RATE / 124;
		uint32_t seed = 7;
		for (int i = 0; i < frames; ++i) {
			const double into = std::fmod(double(i) - 0.1 * RATE + 100 * period, period);
			const double t = into / RATE;
			seed = seed * 1664525u + 1013904223u;
			v[size_t(i)] = t < 0.25 ? float(0.7 * std::sin(2 * M_PI * 55 * t) * std::exp(-t / 0.09) + (into < 96 ? 0.3 * double(int32_t(seed)) / 2147483648.0 : 0)) : 0.0f;
		}
		return v;
	};
	QTemporaryDir dir;
	const QString moving = dir.filePath(QStringLiteral("moving.wav")), still = dir.filePath(QStringLiteral("still.wav"));
	{
		std::vector<float> both = radio_chords(120 * RATE);
		const std::vector<float> then = kick(120 * RATE);
		both.insert(both.end(), then.begin(), then.end());
		const std::vector<float> one = radio_chords(240 * RATE);
		for (const auto &[path, sound] : { std::pair<QString, const std::vector<float> *>{ moving, &both }, std::pair<QString, const std::vector<float> *>{ still, &one } }) {
			QFile file(path);
			QVERIFY(file.open(QIODevice::WriteOnly));
			const std::vector<float> *samples = sound;
			file.write(make_wav_of(int(samples->size()), [samples](int i) { return int(12000 * (*samples)[size_t(i)]); }));
		}
	}
	snurra_scans none;
	QHash<QString, QJsonObject> made;
	QVERIFY(year->full({ moving, none, {} }, made));
	const QJsonObject heard = made.value(QStringLiteral("year"));
	const QJsonArray parts = heard.value(QLatin1String("parts")).toArray(), genre_parts = heard.value(QLatin1String("genre_parts")).toArray();
	QStringList genre_from;
	for (const QJsonValue &one : genre_parts) genre_from << QString::number(one.toObject().value(QLatin1String("from")).toDouble());
	qInfo("the whole %d; parts %s; parts of its genre from %s", heard.value(QLatin1String("year")).toInt(), QJsonDocument(parts).toJson(QJsonDocument::Compact).constData(),
	      qPrintable(genre_from.join(QStringLiteral(", "))));
	/* What the year step keeps is what is heard. */
	{
		std::unique_ptr<snurra_source> source = snurra_open_source(moving, SNURRA_YEAR_RATE, 0);
		QVERIFY(source);
		const snurra_bands_parts found = snurra_hear_band_parts(*source, SNURRA_YEAR_RATE);
		QCOMPARE(parts.size(), int(found.years.size()));
		for (int i = 0; i < parts.size(); ++i) QCOMPARE(parts[i].toArray()[1].toInt(), found.years[size_t(i)].year.year);
		QCOMPARE(genre_parts.size(), int(found.genres.size()));
	}
	QCOMPARE(genre_parts.size(), 2);
	QCOMPARE(genre_parts[0].toObject().value(QLatin1String("from")).toDouble(), 0.0);
	QVERIFY2(std::abs(genre_parts[1].toObject().value(QLatin1String("from")).toDouble() - 120) <= 20, qPrintable(QString::number(genre_parts[1].toObject().value(QLatin1String("from")).toDouble())));
	QCOMPARE(genre_parts[1].toObject().value(QLatin1String("bands")).toArray().size(), 135);
	/* Read back as a deck and the list take them. */
	snurra_scans known;
	QJsonObject kept = heard;
	kept.insert(QStringLiteral("parts"), QJsonArray{ QJsonArray{ 0, 1975, 8 }, QJsonArray{ 130, 2005, 6 } });
	known.insert(QStringLiteral("year"), { SNURRA_SCAN_FULL, SNURRA_YEAR_VERSION, QString(), kept });
	const snurra_sound_parts sound = snurra_sound_parts_of(known);
	QCOMPARE(int(sound.years.size()), 2);
	QCOMPARE(sound.year_at(30).year, 1975);
	QCOMPARE(sound.year_at(200).year, 2005);
	QCOMPARE(sound.year_at(200).from, 130.0);
	QCOMPARE(sound.year, heard.value(QLatin1String("year")).toInt());

	made.clear();
	QVERIFY(year->quick({ moving, none, {} }, made));
	QVERIFY(!made.value(QStringLiteral("year")).contains(QLatin1String("parts")));
	made.clear();
	QVERIFY(year->full({ still, none, {} }, made));
	QVERIFY(!made.value(QStringLiteral("year")).contains(QLatin1String("parts")));
	QVERIFY(!made.value(QStringLiteral("year")).contains(QLatin1String("genre_parts")));

	/* The genre step: the parts' numbers named, one like the one before it
	 * that one's. */
	const QJsonArray whole_bands = made.value(QStringLiteral("year")).value(QLatin1String("bands")).toArray();
	QCOMPARE(whole_bands.size(), 135);
	QJsonArray classical;
	const double classical_numbers[] = {
		-10.7726, -4.10249, -3.22877, -2.95595, -1.6786, -1.73562, -2.36158, -1.70586,
		-2.29299, -3.00975, -3.37468, -3.87614, -3.94525, -4.55978, -4.83897, -5.39549,
		-5.78934, -6.57831, -7.20581, -8.39648, -9.75686, -10.6036, -12.182, -13.7959,
		-15.268, -16.4532, -16.4881, 0.565599, 1.40185, 1.28463, 1.07449, 0.88106,
		0.774927, 0.81919, 1.09793, 0.886619, 1.1098, 0.941287, 1.19075, 1.0399,
		0.943824, 1.47278, 1.18905, 1.88659, 1.91553, 1.73411, 1.65154, 1.47241,
		2.43658, 2.07475, 2.07062, 2.21103, 0.871538, 0.356436, -0.860974, -3.29639,
		-3.14834, -2.58881, -2.00997, -1.5922, -1.79544, -2.21492, -2.17779, -2.40332,
		-2.16016, -2.46113, -2.75673, -2.63216, -2.91087, -3.17149, -3.82528, -4.37277,
		-4.72923, -4.57433, -5.33175, -5.45741, -4.95343, -3.56676, -2.11817, -0.797267,
		-0.536414, -0.250323, -0.571281, -0.749599, -0.491798, -0.828983, -0.859942, -1.02102,
		-0.830264, -0.894521, -0.706489, -0.724614, -0.653376, -0.773485, -0.728811, -0.699395,
		-0.733027, -0.518093, -0.435477, -0.558521, -0.536321, -0.692982, -0.256573, -0.262048,
		-0.139021, -0.110365, -0.374871, -0.502339, 0.395053, 0.989985, 0.587174, 0.74773,
		0.326546, 0.195659, -0.0903524, 0.47719, 0.25908, 0.680429, 0.466935, 0.802981,
		0.544884, 0.434439, 0.97101, 0.75514, 1.71487, 1.97098, 1.56011, 1.51178,
		1.09076, 2.58554, 2.04278, 2.19071, 2.30881, 0.935306, 0.439238,
	};
	for (double v : classical_numbers) classical.append(v);
	auto genre_of = [&](const QJsonArray &first, const QJsonArray &second) {
		const QJsonArray its{ QJsonObject{ { QStringLiteral("from"), 0 }, { QStringLiteral("bands"), first } },
		                      QJsonObject{ { QStringLiteral("from"), 130 }, { QStringLiteral("bands"), second } } };
		const QJsonObject kept_year{ { QStringLiteral("year"), 1990 }, { QStringLiteral("bands"), first }, { QStringLiteral("genre_parts"), its } };
		snurra_scans with;
		with.insert(QStringLiteral("year"), { SNURRA_SCAN_FULL, SNURRA_YEAR_VERSION, QString(), kept_year });
		QHash<QString, QJsonObject> named;
		return genre->full({ QStringLiteral("/nowhere.flac"), with, {} }, named) ? named.value(QStringLiteral("genre")) : QJsonObject{};
	};
	const QJsonObject apart = genre_of(classical, whole_bands), alike = genre_of(classical, classical);
	qInfo("%s", QJsonDocument(apart).toJson(QJsonDocument::Compact).constData());
	QCOMPARE(apart.value(QLatin1String("family")).toString(), QStringLiteral("Classical"));
	const QJsonArray named = apart.value(QLatin1String("parts")).toArray();
	QCOMPARE(named.size(), 2);
	QCOMPARE(named[0].toObject().value(QLatin1String("family")).toString(), QStringLiteral("Classical"));
	QCOMPARE(named[1].toObject().value(QLatin1String("from")).toDouble(), 130.0);
	QVERIFY(named[1].toObject().value(QLatin1String("genre")).toString() != QStringLiteral("Classical"));
	QVERIFY(alike.value(QLatin1String("family")).toString() == QStringLiteral("Classical") && !alike.contains(QLatin1String("parts")));
	known.insert(QStringLiteral("genre"), { SNURRA_SCAN_FULL, SNURRA_GENRE_VERSION, QString(), apart });
	QCOMPARE(snurra_sound_parts_of(known).genre_at(140).genre, named[1].toObject().value(QLatin1String("genre")).toString());
	QCOMPARE(snurra_sound_parts_of(known).genre_at(10).genre, named[0].toObject().value(QLatin1String("genre")).toString());
}

#include "scan_test.moc"
