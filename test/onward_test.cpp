/*
 * What comes after what plays: a folder played through and on into the next,
 * by the player and by a deck; a file dropped on a deck that plays, cut to on
 * the beat; a deck synced and started on another's beat; and the space bar,
 * which pauses all of it and plays it again (the holder, 2026-12-19).
 */
#include <QThreadPool>
#include <atomic>
#include <QScopeGuard>
#include <QThread>
#include <QtTest>

#include <cmath>
#include <functional>

#include "snurra/beats.h"
#include "snurra/clock.h"
#include "snurra/deck.h"
#include "snurra/embed.h"
#include "snurra/engine.h"
#include "snurra/library.h"
#include "snurra/node.h"
#include "snurra/recording.h"
#include "snurra/sound_ends.h"
#include "snurra/source.h"
#include "snurra/tile.h"
#ifdef CONFIG_SNURRA_DJ
#include "snurra/timeline.h"
#include "snurra/tone.h"
#include <QProgressDialog>
#endif

#include <QFileSystemModel>
#include <QLineEdit>
#include <QMimeData>
#include <QProgressBar>
#include <QToolButton>
#include <QTreeView>

namespace {
constexpr int RATE = 48000;

/* Mono, 16 bits, at 48 kHz. */
void write_wav(const QString &path, int frames, const std::function<int(int)> &sample) {
	QByteArray data;
	data.reserve(44 + 2 * frames);
	auto put = [&data](quint32 value, int bytes) {
		for (int i = 0; i < bytes; ++i) data.append(char(value >> (8 * i)));
	};
	data.append("RIFF");
	put(quint32(36 + 2 * frames), 4);
	data.append("WAVEfmt ");
	put(16, 4);
	put(1, 2);
	put(1, 2);
	put(RATE, 4);
	put(2 * RATE, 4);
	put(2, 2);
	put(16, 2);
	data.append("data");
	put(quint32(2 * frames), 4);
	for (int i = 0; i < frames; ++i) put(quint32(quint16(qint16(sample(i)))), 2);
	QVERIFY(QDir().mkpath(QFileInfo(path).path()));
	QFile file(path);
	QVERIFY(file.open(QIODevice::WriteOnly) && file.write(data) == data.size());
}

int tone(int i) { return int(8000 * std::sin(i * 0.05)); }

/* A drum at `bpm`, its first beat `first` frames in. */
void write_beat(const QString &path, double bpm, int first, int seconds) {
	const double period = RATE * 60.0 / bpm;
	write_wav(path, seconds * RATE, [=](int i) {
		const double into = std::fmod(i - first + 1000 * period, period);
		return i < first ? 0 : int(20000 * std::exp(-into / 1500) * std::sin(into * 0.012 * std::exp(-into / 4000)));
	});
}

void make_folders(const QDir &root, int frames) {
	for (const char *name : { "a/1.wav", "a/2.wav", "a/inside/1.wav", "b 2/1.wav", "b 10/deep/er/1.wav" }) write_wav(root.filePath(QLatin1String(name)), frames, tone);
	QVERIFY(root.mkpath(QStringLiteral("a/nothing")));
	QFile notes(root.filePath(QStringLiteral("a/nothing/notes.txt")));
	QVERIFY(notes.open(QIODevice::WriteOnly));
	QVERIFY(QFile::link(root.path(), root.filePath(QStringLiteral("a/inside/back up"))));
}
}

/* As a hand lets it go there: come over it first, or Qt gives no drop. */
static bool dropped(QWidget *on, const QPoint &at, const QMimeData *mime) {
	QDragEnterEvent enter(at, Qt::CopyAction, mime, Qt::LeftButton, Qt::NoModifier);
	QCoreApplication::sendEvent(on, &enter);
	if (!enter.isAccepted()) return false;
	QDropEvent event(QPointF(at), Qt::CopyAction, mime, Qt::LeftButton, Qt::NoModifier);
	QCoreApplication::sendEvent(on, &event);
	return event.isAccepted();
}

class onward_test : public QObject {
	Q_OBJECT

private slots:
	void folders_come_one_after_the_other();
	void the_player_plays_a_folder_and_on_into_the_next();
	void a_folder_plays_on_while_the_pool_is_busy();
	void a_deck_plays_on_into_the_next_folder();
	void sync_starts_a_deck_on_the_beat_data();
	void sync_starts_a_deck_on_the_beat();
	void sync_puts_half_a_tempo_on_the_beat();
	void a_sync_that_holds_follows_the_lead();
	void a_file_dropped_on_a_playing_deck_is_cut_to_on_the_beat();
	void space_pauses_everything_and_plays_it_again();
	void a_recording_held_leaves_the_pause_out();
	void a_dull_tune_is_brought_to_the_others_balance();
	void a_playlist_is_built_in_the_order_given();
	void a_deck_says_what_is_still_being_made_ready();
	void a_list_says_how_far_identify_has_got();
	void the_folder_tree_says_while_it_reads();

private:
#ifdef CONFIG_SNURRA_DJ
	static snurra_tile *on(snurra_dj &dj, const char *deck) {
		QWidget *place = dj.findChild<QWidget *>(QLatin1String(deck));
		return place ? place->findChild<snurra_tile *>() : nullptr;
	}
	static void put(snurra_dj &dj, int deck, const QString &path) {
		snurra_media media;
		media.path = path;
		QVERIFY(dj.load(deck, media));
	}
#endif
};

void onward_test::folders_come_one_after_the_other() {
	QTemporaryDir dir;
	const QDir root(dir.path());
	make_folders(root, 480);
	QStringList order;
	QStringList now = snurra_sound_ends::first_in(dir.path(), nullptr);
	for (int i = 0; i < 20 && !now.isEmpty(); ++i) {
		for (const QString &one : std::as_const(now)) order << root.relativeFilePath(one);
		now = snurra_sound_ends::in_next_folder(QFileInfo(now.first()).path(), dir.path(), nullptr);
	}
	QCOMPARE(order, (QStringList{ "a/1.wav", "a/2.wav", "a/inside/1.wav", "b 2/1.wav", "b 10/deep/er/1.wav" }));
	QCOMPARE(snurra_sound_ends::in_next_folder(root.filePath(QStringLiteral("a/inside")), root.filePath(QStringLiteral("a")), nullptr), QStringList());
	QCOMPARE(snurra_sound_ends::root_for(root.filePath(QStringLiteral("a/inside/1.wav")), dir.path()), dir.path());
	QCOMPARE(snurra_sound_ends::root_for(root.filePath(QStringLiteral("a/1.wav")), QStringLiteral("/nowhere")), root.filePath(QStringLiteral("a")));
}

void onward_test::the_player_plays_a_folder_and_on_into_the_next() {
	QTemporaryDir dir;
	const QDir root(dir.path());
	make_folders(root, RATE * 3);
	snurra_node node;
	node.set_play_on(true, dir.path());
	node.show();
	node.play_file(root.filePath(QStringLiteral("a/1.wav")));
	auto playing = [&] {
		QStringList names;
		for (snurra_tile *tile : node.findChildren<snurra_tile *>())
			if (tile->playing()) names << root.relativeFilePath(tile->state().source);
		return names;
	};
	for (const char *name : { "a/1.wav", "a/2.wav", "a/inside/1.wav", "b 2/1.wav" }) {
		/* Said where it stops: on the NAS (2026-12-22) it stopped with
		 * nothing playing, run after every other class in one process. */
		/* In the failure's own words: the warnings of a test after 2000 of
		 * the process's are not printed, and in one process they had been. */
		const bool came = QTest::qWaitFor([&] { return playing() == QStringList{ QLatin1String(name) }; }, 10000);
		QStringList tiles;
		for (snurra_tile *tile : node.findChildren<snurra_tile *>())
			tiles << QStringLiteral("%1 %2 at %3 of %4").arg(root.relativeFilePath(tile->state().source), tile->playing() ? QStringLiteral("playing") : QStringLiteral("stopped"))
			                 .arg(tile->state().position_now() / 1000).arg(tile->deck()->length() * 1000 / RATE);
		QVERIFY2(came, qPrintable(QStringLiteral("waiting for %1, playing [%2]; tiles: %3; the global pool %4 of %5 busy")
		                                  .arg(QLatin1String(name), playing().join(QLatin1Char(',')), tiles.join(QStringLiteral("; ")))
		                                  .arg(QThreadPool::globalInstance()->activeThreadCount()).arg(QThreadPool::globalInstance()->maxThreadCount())));
		/* What has been played goes: the window does not grow. */
		QTRY_VERIFY_WITH_TIMEOUT(node.findChildren<snurra_tile *>().size() <= 2, 10000);
		if (!qstrcmp(name, "a/2.wav")) node.step(1);   /* > goes there at once */
	}
	QTRY_COMPARE_WITH_TIMEOUT(playing(), QStringList{ "b 10/deep/er/1.wav" }, 10000);
	QTRY_COMPARE_WITH_TIMEOUT(playing(), QStringList(), 10000);   /* the last of them */
	QTest::qWait(1000);
	QCOMPARE(playing(), QStringList());
}

/* Played on while every thread of Qt's global pool is busy -- as a scan, a
 * beat map and the lyrics' hearing keep them, and every class before this
 * one left them on the NAS: the next file is still found and played. */
void onward_test::a_folder_plays_on_while_the_pool_is_busy() {
	QTemporaryDir dir;
	const QDir root(dir.path());
	make_folders(root, RATE * 2);
	std::atomic<bool> done{ false };
	const int busy = QThreadPool::globalInstance()->maxThreadCount();
	for (int i = 0; i < busy; ++i)
		QThreadPool::globalInstance()->start([&done] {
			for (int waited = 0; waited < 300 && !done.load(); ++waited) QThread::msleep(100);
		});
	auto release = qScopeGuard([&done] {
		done = true;
		QThreadPool::globalInstance()->waitForDone(5000);
	});
	snurra_node node;
	node.set_play_on(true, dir.path());
	node.show();
	node.play_file(root.filePath(QStringLiteral("a/1.wav")));
	auto playing = [&] {
		QStringList names;
		for (snurra_tile *tile : node.findChildren<snurra_tile *>())
			if (tile->playing()) names << root.relativeFilePath(tile->state().source);
		return names;
	};
	QTRY_COMPARE_WITH_TIMEOUT(playing(), QStringList{ QStringLiteral("a/1.wav") }, 5000);
	QTRY_COMPARE_WITH_TIMEOUT(playing(), QStringList{ QStringLiteral("a/2.wav") }, 8000);
}

void onward_test::a_deck_plays_on_into_the_next_folder() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	const QDir root(dir.path());
	make_folders(root, RATE * 2);
	snurra_dj dj;
	dj.resize(1200, 800);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	dj.set_browser_folder(dir.path());
	snurra_library *browser = dj.findChild<snurra_library *>();
	browser->set_view(snurra_library::folder_view);
	QTRY_VERIFY(!browser->loading());
	QTreeView *list = qobject_cast<QTreeView *>(browser->list());
	QTRY_VERIFY(list->model()->rowCount() > 0);
	emit list->doubleClicked(list->model()->index(0, 0, list->rootIndex()));   /* into "a" */
	QTRY_COMPARE(browser->shown().size(), 2);
	dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<QToolButton *>(QStringLiteral("snurra-deck-continuous"))->click();
	put(dj, 0, root.filePath(QStringLiteral("a/2.wav")));
	on(dj, "snurra-deck-a")->set_playing(true);
	auto name = [&] {
		snurra_tile *tile = on(dj, "snurra-deck-a");
		return tile ? root.relativeFilePath(tile->state().source) : QString();
	};
	QTRY_COMPARE_WITH_TIMEOUT(name(), QStringLiteral("a/inside/1.wav"), 10000);
	QTRY_COMPARE_WITH_TIMEOUT(name(), QStringLiteral("b 2/1.wav"), 10000);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

void onward_test::sync_starts_a_deck_on_the_beat_data() {
#ifdef CONFIG_SNURRA_DJ
	QTest::addColumn<int>("sync");
	QTest::newRow("both") << int(snurra_tile::sync_all);
	QTest::newRow("the tempo") << int(snurra_tile::sync_tempo);
	QTest::newRow("the place") << int(snurra_tile::sync_place);
#endif
}

/* 100 BPM onto 128: the tempo moved by 28 %, with no limit in the way. */
void onward_test::sync_starts_a_deck_on_the_beat() {
#ifdef CONFIG_SNURRA_DJ
	QFETCH(int, sync);
	QTemporaryDir dir;
	write_beat(dir.filePath(QStringLiteral("a.wav")), 128, 5000, 40);
	write_beat(dir.filePath(QStringLiteral("b.wav")), 100, 20000, 40);
	snurra_tile::choose_sync(snurra_tile::sync_t(sync));
	const auto back = qScopeGuard([] { snurra_tile::choose_sync(snurra_tile::sync_all); });
	snurra_dj dj;
	dj.resize(1200, 800);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	put(dj, 0, dir.filePath(QStringLiteral("a.wav")));
	put(dj, 1, dir.filePath(QStringLiteral("b.wav")));
	snurra_tile *a = on(dj, "snurra-deck-a"), *b = on(dj, "snurra-deck-b");
	QTRY_VERIFY_WITH_TIMEOUT(a->beats().valid() && b->beats().valid(), 30000);
	a->set_playing(true);
	b->seek_by(3300000);
	QTest::qWait(1200);
	QVERIFY(!b->playing());
	b->request_sync();
	QTRY_VERIFY_WITH_TIMEOUT(b->playing(), 1000);
	const bool tempo = sync != snurra_tile::sync_place;
	QVERIFY2(std::abs(double(b->tempo()) - (tempo ? 1.28 : 1.0)) < 0.01, qPrintable(QString::number(b->tempo())));
	if (sync == snurra_tile::sync_tempo) return;
	/* As it begins: after that, at another tempo, they part. */
	QTRY_VERIFY_WITH_TIMEOUT(b->deck()->position_at(snurra_clock_us()) > 3300 * 48 + 480, 3000);
	const qint64 now = snurra_clock_us();
	double apart = a->beat_phase(now) - b->beat_phase(now);
	apart -= std::round(apart);
	QVERIFY2(std::abs(apart) < (tempo ? 0.03 : 0.12), qPrintable(QStringLiteral("%1 of a beat apart").arg(apart)));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * 87.5 BPM and 175 are one tempo, and SYNC takes them so: wherever the two
 * are as it is pressed, the slower's beats then fall on the faster's, each
 * second one of them, and the phase meter's way between them says so. Both
 * ways, playing, and started from standing.
 */
void onward_test::sync_puts_half_a_tempo_on_the_beat() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	const QString fast = dir.filePath(QStringLiteral("fast.wav")), slow = dir.filePath(QStringLiteral("slow.wav"));
	write_beat(fast, 175, 0, 60);
	write_beat(slow, 87, 9000, 60);
	auto grid = [](const QString &path, double bpm, double first) {
		snurra_beat_grid of;
		of.period = 48000 * 60 / bpm;
		of.first = first;
		of.confidence = 10;
		of.rate = 48000;
		snurra_cache_beats(path, -1, of);
	};
	grid(fast, 175, 0);
	grid(slow, 87, 9000);
	snurra_dj dj;
	dj.resize(1200, 800);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	put(dj, 0, fast);
	put(dj, 1, slow);
	snurra_tile *a = on(dj, "snurra-deck-a"), *b = on(dj, "snurra-deck-b");
	QTRY_VERIFY_WITH_TIMEOUT(a->beats().valid() && b->beats().valid(), 30000);
	/* By where each is, in beats of the slow one's, as the grids above have
	 * it: how far its beat is from one of the fast one's, in ms. */
	auto apart = [&] {
		const qint64 now = snurra_clock_us();
		const double at_fast = double(a->deck()->position_at(now)) / (48000 * 60 / 175.0), at_slow = (double(b->deck()->position_at(now)) - 9000) / (48000 * 60 / 87.0);
		const double off = 2 * at_slow - at_fast;
		return (off - std::round(off)) * 60000 / 175;
	};
	a->set_playing(true);
	QTest::qWait(700);
	for (int round = 0; round < 6; ++round) {
		snurra_tile *asking = round % 2 ? a : b;
		/* From standing, and then twice from wherever it plays. */
		if (round == 0) b->seek_by(3310000);
		else asking->deck()->bend(48 * (40 + 37 * round));
		if (round > 0) QTest::qWait(1900 + 130 * round);
		asking->request_sync();
		QTRY_VERIFY_WITH_TIMEOUT(a->playing() && b->playing(), 1000);
		QVERIFY2(std::abs(a->beats().bpm() * double(a->tempo()) / (b->beats().bpm() * double(b->tempo())) - 2) < 0.0002, qPrintable(QString::number(b->tempo())));
		if (round == 0) QTRY_VERIFY_WITH_TIMEOUT(b->deck()->position_at(snurra_clock_us()) > 3310 * 48 + 4800, 3000);
		QTRY_VERIFY2_WITH_TIMEOUT(std::abs(apart()) < 8, qPrintable(QStringLiteral("press %1: %2 ms apart").arg(round).arg(apart())), 4000);
		QTest::qWait(300);
		QVERIFY2(std::abs(apart()) < 8, qPrintable(QStringLiteral("press %1, after it: %2 ms apart").arg(round).arg(apart())));
		QVERIFY2(std::abs(b->beats_apart(a, snurra_clock_us())) < 0.03, qPrintable(QString::number(b->beats_apart(a, snurra_clock_us()))));
	}
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A sync that holds (its menu's last): the lead's tempo turned, the other
 * follows and is on its beat again; the lead, held too, follows nobody.
 * Pressed again, or its own tempo turned by hand, it is let go of. Not
 * chosen, it matches once, and is nobody's follower.
 */
void onward_test::a_sync_that_holds_follows_the_lead() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	const QString first = dir.filePath(QStringLiteral("a.wav")), second = dir.filePath(QStringLiteral("b.wav")), third = dir.filePath(QStringLiteral("c.wav"));
	write_beat(third, 130, 3000, 60);
	write_beat(first, 125, 0, 90);
	write_beat(second, 120, 7000, 90);
	for (const auto &[path, bpm, at] : { std::tuple(first, 125.0, 0.0), std::tuple(second, 120.0, 7000.0), std::tuple(third, 130.0, 3000.0) }) {
		snurra_beat_grid of;
		of.period = 48000 * 60 / bpm;
		of.first = at;
		of.confidence = 10;
		of.rate = 48000;
		snurra_cache_beats(path, -1, of);
	}
	const auto back = qScopeGuard([] { snurra_tile::set_sync_holds(false); });
	snurra_dj dj;
	dj.resize(1200, 800);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	put(dj, 0, first);
	put(dj, 1, second);
	snurra_tile *a = on(dj, "snurra-deck-a"), *b = on(dj, "snurra-deck-b");
	QTRY_VERIFY_WITH_TIMEOUT(a->beats().valid() && b->beats().valid(), 30000);
	a->set_playing(true);
	QTRY_COMPARE_WITH_TIMEOUT(dj.sync_lead(), 0, 3000);
	auto bpm = [](snurra_tile *tile) { return tile->beats().bpm() * double(tile->tempo()); };
	auto apart_ms = [&] { return b->beats_apart(a, snurra_clock_us()) * 60000 / bpm(a); };
	/* Once, as before. */
	QVERIFY(!snurra_tile::sync_holds());
	b->request_sync();
	QVERIFY(!b->sync_held());
	a->set_tempo(1.03f);
	QTest::qWait(900);
	QVERIFY2(std::abs(bpm(b) - 125) < 0.02, qPrintable(QString::number(bpm(b))));
	/* Held. */
	snurra_tile::set_sync_holds(true);
	b->request_sync();
	QVERIFY(b->sync_held() && b->playing());
	a->request_sync();
	QVERIFY(a->sync_held());
	/* A is a sync's lead by being heard first; locked, so that the two as
	 * loud as each other do not swap. */
	dj.lock_sync_lead(0);
	for (const float tempo : { 1.06f, 0.97f }) {
		a->set_tempo(tempo);
		QTest::qWait(2500);
		QVERIFY(a->sync_held() && std::abs(a->tempo() - tempo) < 1e-5f);
		QVERIFY2(std::abs(bpm(b) - bpm(a)) < 0.02, qPrintable(QStringLiteral("%1 and %2").arg(bpm(a)).arg(bpm(b))));
		QVERIFY2(std::abs(apart_ms()) < 5, qPrintable(QString::number(apart_ms())));
	}
	/* Pushed off the beat, it comes back. */
	b->deck()->bend(48 * 60);
	QTRY_VERIFY_WITH_TIMEOUT(std::abs(apart_ms()) > 15, 2000);
	QTRY_VERIFY2_WITH_TIMEOUT(std::abs(apart_ms()) < 5, qPrintable(QString::number(apart_ms())), 5000);
	/* Pressed again. */
	b->request_sync();
	QVERIFY(!b->sync_held() && b->playing());
	const float left = b->tempo();
	a->set_tempo(1);
	QTest::qWait(700);
	QCOMPARE(b->tempo(), left);
	/* And by the hand on its tempo. */
	b->request_sync();
	QVERIFY(b->sync_held());
	QTest::qWait(600);
	QVERIFY(b->sync_held());
	b->set_tempo(1.1f);
	QTRY_VERIFY_WITH_TIMEOUT(!b->sync_held(), 1500);
	QCOMPARE(b->tempo(), 1.1f);
	/* The deck holds, whichever tune is on it: the next is put in time as
	 * it plays. */
	b->request_sync();
	QVERIFY(b->sync_held());
	QPointer<snurra_tile> before = b;
	put(dj, 1, third);
	/* The one before is the deck's child until the event loop deletes it. */
	QTRY_VERIFY_WITH_TIMEOUT(on(dj, "snurra-deck-b") && on(dj, "snurra-deck-b") != before, 5000);
	b = on(dj, "snurra-deck-b");
	QTRY_VERIFY_WITH_TIMEOUT(b->beats().valid() && b->sync_held(), 10000);
	b->set_playing(true);
	QTRY_VERIFY2_WITH_TIMEOUT(std::abs(bpm(b) - bpm(a)) < 0.02 && std::abs(apart_ms()) < 5, qPrintable(QStringLiteral("%1, %2 ms").arg(bpm(b)).arg(apart_ms())), 6000);
	QVERIFY(b->sync_held());
	/* A choice kept only where it is made. */
	snurra_tile::set_sync_holds(false);
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("decks/sync_holds")));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

void onward_test::a_file_dropped_on_a_playing_deck_is_cut_to_on_the_beat() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	write_beat(dir.filePath(QStringLiteral("one.wav")), 120, 0, 60);
	write_beat(dir.filePath(QStringLiteral("two.wav")), 100, 12000, 60);
	snurra_dj dj;
	dj.resize(1200, 800);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	put(dj, 0, dir.filePath(QStringLiteral("one.wav")));
	snurra_tile *one = on(dj, "snurra-deck-a");
	QTRY_VERIFY_WITH_TIMEOUT(one->beats().valid(), 30000);
	one->set_playing(true);
	QTRY_VERIFY(one->frame_now() > RATE / 2);
	const snurra_beat_grid grid = one->beats();
	QWidget *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
	auto drop = [&](const QString &name) {
		QMimeData mime;
		mime.setUrls({ QUrl::fromLocalFile(dir.filePath(name)) });
		return dropped(deck, QPoint(5, 5), &mime);
	};
	{
		QFile bad(dir.filePath(QStringLiteral("bad.wav")));
		QVERIFY(bad.open(QIODevice::WriteOnly) && bad.write("not a wave") > 0);
	}
	/* One that cannot be played changes nothing; the last dropped stands. */
	QSignalSpy failed(&dj, &snurra_dj::failed);
	QVERIFY(drop(QStringLiteral("bad.wav")));
	QTRY_COMPARE_WITH_TIMEOUT(failed.size(), 1, 10000);
	QVERIFY(one->playing() && one->state().end_us < 0);
	QVERIFY(drop(QStringLiteral("two.wav")));
	QCOMPARE(on(dj, "snurra-deck-a"), one);   /* still playing: the moment is to come */
	QVERIFY(one->playing());
	QTRY_VERIFY_WITH_TIMEOUT(one->state().end_us > 0, 20000);
	const double beats = (double(one->state().end_us) * 0.048 - grid.first) / grid.period;
	QVERIFY2(std::abs(beats - std::round(beats)) < 0.01 && int(std::lround(beats)) % 16 == 0, qPrintable(QStringLiteral("cut at beat %1").arg(beats)));
	QPointer<snurra_tile> was = one;
	QTRY_VERIFY_WITH_TIMEOUT(on(dj, "snurra-deck-a") && on(dj, "snurra-deck-a") != was && on(dj, "snurra-deck-a")->state().source.endsWith("two.wav"), 20000);
	snurra_tile *two = on(dj, "snurra-deck-a");
	QVERIFY(two->playing());
	QVERIFY2(std::abs(double(two->tempo()) - 1.2) < 0.01, qPrintable(QString::number(two->tempo())));
	QTest::qWait(1000);
	QVERIFY(two->playing() && two->frame_now() > 12000 + RATE / 2);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

void onward_test::space_pauses_everything_and_plays_it_again() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	write_wav(dir.filePath(QStringLiteral("a.wav")), 60 * RATE, tone);
	write_wav(dir.filePath(QStringLiteral("b.wav")), 60 * RATE, tone);
	snurra_dj dj;
	dj.resize(1200, 800);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	dj.activateWindow();
	put(dj, 0, dir.filePath(QStringLiteral("a.wav")));
	put(dj, 1, dir.filePath(QStringLiteral("b.wav")));
	snurra_tile *a = on(dj, "snurra-deck-a"), *b = on(dj, "snurra-deck-b");
	QTRY_VERIFY(a->deck()->opened() && b->deck()->opened());
	b->seek_by(2000000);
	a->set_playing(true);
	b->set_playing(true);
	QTRY_VERIFY(a->frame_now() > RATE / 2 && b->frame_now() > 2 * RATE + RATE / 2);
	QTest::keyClick(&dj, Qt::Key_Space);
	QVERIFY(!a->playing() && !b->playing());
	QTest::qWait(400);
	const int64_t at_a = a->frame_now(), at_b = b->frame_now();
	QTest::qWait(300);
	QCOMPARE(a->frame_now(), at_a);
	/* Typed into the search, it is a space. */
	QLineEdit *search = dj.findChild<snurra_library *>()->findChild<QLineEdit *>();
	if (search && search->isVisible()) {
		search->setFocus();
		QTest::keyClicks(search, QStringLiteral("a b"));
		QCOMPARE(search->text(), QStringLiteral("a b"));
		QVERIFY(!a->playing());
		search->clear();
		dj.setFocus();
	}
	QTest::keyClick(&dj, Qt::Key_Space);
	QVERIFY(a->playing() && b->playing());
	QTRY_VERIFY(a->frame_now() > at_a + RATE / 4);
	/* In step as they were, to the frame the paused ones stood apart. */
	const qint64 now = snurra_clock_us();
	const int64_t apart = b->deck()->position_at(now) - a->deck()->position_at(now);
	QVERIFY2(std::abs(apart - (at_b - at_a)) <= 2, qPrintable(QStringLiteral("%1 frames apart, were %2").arg(apart).arg(at_b - at_a)));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

void onward_test::a_recording_held_leaves_the_pause_out() {
	QTemporaryDir dir;
	snurra_recording recording(RATE);
	QVERIFY(recording.start(dir.filePath(QStringLiteral("kept.flac"))));
	std::vector<float> sound(960, 0.25f), silence(960, 0.0f);
	for (int i = 0; i < 10; ++i) recording.put(sound.data(), 480);
	recording.put(silence.data(), 480);   /* a silence played is kept */
	recording.hold();
	for (int i = 0; i < 100; ++i) recording.put(silence.data(), 480);
	for (int i = 0; i < 10; ++i) recording.put(sound.data(), 480);
	recording.put(silence.data(), 480);
	QCOMPARE(recording.frames(), int64_t(22 * 480));
	QVERIFY(recording.stop());
}

/* The same noise, one of them dull: told apart by how much, and brought
 * back by as much, on the deck that asks for it alone. */
void onward_test::a_dull_tune_is_brought_to_the_others_balance() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	quint32 seed = 1;
	double low = 0;
	auto noise = [&seed](int) {
		seed = seed * 1664525 + 1013904223;
		return (int(seed >> 18) - 8192) / 2;
	};
	/* Under some 1 kHz let through whole, above it 6 dB an octave down. */
	auto dull = [&](int i) { return int(low += 0.13 * (2 * noise(i) - low)); };
	write_wav(dir.filePath(QStringLiteral("bright.wav")), 30 * RATE, noise);
	write_wav(dir.filePath(QStringLiteral("dull.wav")), 30 * RATE, dull);
	snurra_tone tones[2];
	const char *names[2] = { "bright.wav", "dull.wav" };
	for (int i = 0; i < 2; ++i) tones[i] = snurra_tone_of(*snurra_open_source(dir.filePath(QLatin1String(names[i])), RATE, 0), RATE);
	QVERIFY(tones[0].known && tones[1].known);
	QVERIFY2(tones[1].db[0] > tones[0].db[0] + 2 && tones[1].db[2] < tones[0].db[2] - 4, qPrintable(QStringLiteral("%1 %2").arg(tones[1].db[0] - tones[0].db[0]).arg(tones[1].db[2] - tones[0].db[2])));
	snurra_dj dj;
	dj.resize(1200, 800);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	put(dj, 0, dir.filePath(QStringLiteral("bright.wav")));
	put(dj, 1, dir.filePath(QStringLiteral("dull.wav")));
	QToolButton *even = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"))->findChild<QToolButton *>(QStringLiteral("snurra-deck-tone"));
	QVERIFY(even && !even->isChecked());
	on(dj, "snurra-deck-a")->set_playing(true);
	QTest::qWait(1500);
	snurra_deck *b = on(dj, "snurra-deck-b")->deck();
	QCOMPARE(b->tone(2), 0.0f);
	even->click();
	const auto off = qScopeGuard([even] { if (even->isChecked()) even->click(); });
	QTRY_VERIFY_WITH_TIMEOUT(b->tone(2) > 3.9f, 10000);
	QVERIFY(b->tone(0) < -1.9f && b->tone(2) <= 6.0f);
	QCOMPARE(on(dj, "snurra-deck-a")->deck()->tone(2), 0.0f);
	even->click();
	QCOMPARE(b->tone(2), 0.0f);
	/* And in a render of the two, one after the other (a render sounds as
	 * the decks do): the dull one not yet played, found as its deck would;
	 * left alone where no deck asks; and as it was given, where it was. */
	std::vector<snurra_tile_state> set(2);
	for (int i = 0; i < 2; ++i) {
		set[size_t(i)].source = dir.filePath(QLatin1String(names[i]));
		set[size_t(i)].duration_us = 30000000;
		set[size_t(i)].column = i;
	}
	set[1].overlap_us = 1000000;
	snurra_desk desk;
	desk.tracks.resize(2);
	auto treble = [&] {
		const std::unique_ptr<snurra_source> whole = snurra_open_timeline(set, RATE, desk);
		std::vector<float> sound(size_t(2 * RATE) * 20);
		whole->seek(34 * int64_t(RATE));
		int had = 0;
		while (had < 20 * RATE) {
			const int n = whole->read(sound.data() + 2 * had, 20 * RATE - had);
			if (n <= 0) break;
			had += n;
		}
		const QString cut = dir.filePath(QStringLiteral("cut.wav"));
		write_wav(cut, had, [&](int i) { return int(std::lround(double(sound[size_t(2 * i)]) * 32767)); });
		return snurra_tone_of(*snurra_open_source(cut, RATE, 0), RATE).db[2];
	};
	const double alone = treble();
	desk.tracks[1].even = true;
	const double evened = treble();
	desk.tracks[1].even = false;
	desk.tracks[1].tone[2] = 3;
	const double given = treble();
	qInfo("the dull one's treble in a render: %.1f dB alone, %.1f evened, %.1f given 3; the bright one's %.1f", alone, evened, given, tones[0].db[2]);
	QVERIFY(std::abs(alone - tones[1].db[2]) < 0.5);
	QVERIFY(evened > alone + 3 && given > alone + 1 && given < evened);
	/* The decks give it so: the same two unfolded on them by Auto DJ. */
	even->click();
	on(dj, "snurra-deck-a")->set_playing(false);
	dj.mix_list(QStringList{ set[0].source, set[1].source });
	QTRY_COMPARE_WITH_TIMEOUT(dj.mixed().size(), 2, 10000);
	const QString made = dir.filePath(QStringLiteral("evened.flac"));
	QTest::qWait(300);
	QVERIFY(dj.render_set(made));
	QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(made) && !dj.findChild<QProgressDialog *>(), 60000);
	const std::unique_ptr<snurra_source> file = snurra_open_source(made, RATE, 0);
	QVERIFY(file && file->length() > 50 * int64_t(RATE));
	std::vector<float> end(size_t(2 * RATE) * 20);
	file->seek(file->length() - 22 * int64_t(RATE));
	int had = 0;
	while (had < 20 * RATE) {
		const int n = file->read(end.data() + 2 * had, 20 * RATE - had);
		if (n <= 0) break;
		had += n;
	}
	const QString cut = dir.filePath(QStringLiteral("end.wav"));
	write_wav(cut, had, [&](int i) { return int(std::lround(double(end[size_t(2 * i)]) * 32767)); });
	const double heard = snurra_tone_of(*snurra_open_source(cut, RATE, 0), RATE).db[2];
	qInfo("and in the decks' own render: %.1f", heard);
	QVERIFY(heard > alone + 3);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

void onward_test::a_playlist_is_built_in_the_order_given() {
	QTemporaryDir dir;
	QStringList tunes;
	for (const char *name : { "a/one.wav", "b/two.wav", "c/three.wav", "d/four.wav" }) {
		tunes << dir.filePath(QLatin1String(name));
		write_wav(tunes.last(), 480, tone);
	}
	const QString name = QStringLiteral("onward test"), file = snurra_library::crate_file(name);
	const auto gone = qScopeGuard([file] { QFile::remove(file); });
	snurra_library library(dir.path());
	library.resize(600, 400);
	library.show();
	QVERIFY(QTest::qWaitForWindowExposed(&library));
	library.set_view(snurra_library::folder_view);
	QTRY_VERIFY(!library.loading());
	QVERIFY(library.add_to_crate(name, {}));
	library.set_folder(file);
	QTRY_VERIFY(!library.loading());
	QCOMPARE(library.shown(), QStringList());
	/* Dropped in the empty list, one after the other; then above the first. */
	QTreeView *list = qobject_cast<QTreeView *>(library.list());
	auto drop = [&](const QStringList &paths, const QPoint &at) {
		const std::unique_ptr<QMimeData> mime(snurra_library::mime_for(paths));
		QVERIFY(dropped(list->viewport(), at, mime.get()));
	};
	drop({ tunes[2] }, QPoint(5, 50));
	QTRY_COMPARE(library.shown(), QStringList{ tunes[2] });
	QTRY_VERIFY(!library.loading());
	drop({ tunes[0], tunes[3] }, QPoint(5, list->viewport()->height() - 5));
	QTRY_COMPARE(library.shown(), (QStringList{ tunes[2], tunes[0], tunes[3] }));
	QTRY_VERIFY(!library.loading());
	drop({ tunes[1] }, list->visualRect(list->model()->index(0, 0)).center());
	QTRY_COMPARE(library.shown(), (QStringList{ tunes[1], tunes[2], tunes[0], tunes[3] }));
	QTRY_VERIFY(!library.loading());
	library.move_in_crate({ tunes[3] }, -1);
	QCOMPARE(library.shown(), (QStringList{ tunes[1], tunes[2], tunes[3], tunes[0] }));
	library.move_in_crate({ tunes[1], tunes[2] }, 1);
	QCOMPARE(library.shown(), (QStringList{ tunes[3], tunes[1], tunes[2], tunes[0] }));
	library.move_in_crate({ tunes[0] }, 1);   /* the last: nowhere to */
	QCOMPARE(snurra_playlist(file), (QStringList{ tunes[3], tunes[1], tunes[2], tunes[0] }));
	/* Narrow, as a phone's or a deck view's: still in its own order, not
	 * by name, though the folders' column is hidden. */
	library.resize(280, 400);
	QTest::qWait(200);
	QCOMPARE(library.shown(), (QStringList{ tunes[3], tunes[1], tunes[2], tunes[0] }));
	/* Out of it, the folders as they were shown. */
	QVERIFY(library.go_back());
	QCOMPARE(library.view(), snurra_library::folder_view);
	QCOMPARE(library.folder(), QDir(dir.path()).absolutePath());
}

/* Opened, its waveform read, its beats found, and then nothing: never a
 * word left standing, a file that cannot be played included (the holder,
 * 2026-12-20: "a loading bar in each widget ... correctly set it at each
 * state"). */
void onward_test::a_deck_says_what_is_still_being_made_ready() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	write_beat(dir.filePath(QStringLiteral("long.wav")), 124, 0, 400);
	{
		QFile bad(dir.filePath(QStringLiteral("bad.wav")));
		QVERIFY(bad.open(QIODevice::WriteOnly) && bad.write("not a wave at all") > 0);
	}
	snurra_dj dj;
	dj.resize(1200, 800);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	put(dj, 0, dir.filePath(QStringLiteral("long.wav")));
	snurra_tile *tile = on(dj, "snurra-deck-a");
	QStringList said;
	double most = 0;
	QElapsedTimer waited;
	for (waited.start(); waited.elapsed() < 60000; QTest::qWait(5)) {
		const snurra_tile::loading_t now = tile->loading();
		if (now.doing.isEmpty() && !said.isEmpty()) break;
		if (now.doing.isEmpty()) continue;
		if (said.isEmpty() || said.last() != now.doing) {
			said << now.doing;
			most = 0;
		}
		QVERIFY(now.share <= 1 && (now.share < 0 || now.share >= most));   /* never back */
		most = std::max(most, now.share);
	}
	QVERIFY2(!said.isEmpty() && said.removeDuplicates() == 0, qPrintable(said.join(QLatin1String(", "))));
	QVERIFY(tile->loading().doing.isEmpty());
	QTRY_VERIFY(tile->beats().valid());   /* told, a turn of the loop after it was found */
	tile->set_separating(40);
	QCOMPARE(tile->loading().share, 0.4);
	QTRY_VERIFY(tile->loading().doing.isEmpty());   /* nothing is making them: taken away */
	put(dj, 1, dir.filePath(QStringLiteral("bad.wav")));
	QTRY_VERIFY(!on(dj, "snurra-deck-b") || on(dj, "snurra-deck-b")->loading().doing.isEmpty());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/* Identify asked of tunes (fingerprint.h): the list's bar counts them, and
 * goes when it is told to stop as when all are told. */
void onward_test::a_list_says_how_far_identify_has_got() {
	QTemporaryDir dir;
	QStringList tunes;
	for (int i = 0; i < 3; ++i) {
		tunes << dir.filePath(QStringLiteral("%1.wav").arg(i));
		write_wav(tunes.last(), RATE * 30, tone);
	}
	qputenv("SNURRA_ACOUSTID_KEY", "not-a-key");
	const auto back = qScopeGuard([] { qunsetenv("SNURRA_ACOUSTID_KEY"); });
	snurra_library library(dir.path());
	library.resize(600, 400);
	library.show();
	QVERIFY(QTest::qWaitForWindowExposed(&library));
	QTRY_VERIFY(!library.loading());
	QProgressBar *bar = library.findChild<QProgressBar *>(QStringLiteral("snurra-library-loading"));
	QVERIFY(bar);
	QTRY_VERIFY(bar->isHidden());
	library.identify(tunes);
	QVERIFY(!bar->isHidden());
	QCOMPARE(bar->maximum(), 3);
	library.stop_identify();
	QVERIFY(bar->isHidden());
}

/* The tree reads folders on a thread of its own: while one it waits for
 * is read, a bar runs along its top, gone once it is open there. */
void onward_test::the_folder_tree_says_while_it_reads() {
	QTemporaryDir dir;
	const QString deep = dir.filePath(QStringLiteral("a/b/c"));
	QVERIFY(QDir().mkpath(deep));
	snurra_library library(deep);
	snurra_library_folders tree(&library);
	tree.resize(300, 400);
	tree.show();
	QVERIFY(tree.loading());
	/* Well before the 20 s after which it gives up waiting. */
	QVERIFY(QTest::qWaitFor([&tree] { return !tree.loading(); }, 8000));
	QCOMPARE(tree.currentIndex().data(QFileSystemModel::FilePathRole).toString(), deep);
}

int run_onward_tests(int argc, char **argv) {
	onward_test tests;
	return QTest::qExec(&tests, argc, argv);
}

#include "onward_test.moc"
