#include "embed_test.h"

#include <QRandomGenerator>

#include "qtkit/qtkit_plain.h"
#include "snurra/controls.h"
#ifdef CONFIG_SNURRA_DJ
#include "snurra/headphones_dialog.h"
#endif
#include "snurra/own_sound.h"

/*
 * A player unfolded onto the decks while it plays: the deck that held it
 * hands over to the decks on one frame, the same samples from either, so
 * nothing is heard twice or not at all.
 */
void embed_test::a_player_unfolded_while_it_plays_stays_as_loud() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir runtime, captures;
	qputenv("SNURRA_RUNTIME_DIR", runtime.path().toLocal8Bit());
	qputenv("SNURRA_OUTPUT", "capture:" + captures.path().toLocal8Bit());
	auto as_it_was = qScopeGuard([] {
		qunsetenv("SNURRA_RUNTIME_DIR");
		qputenv("SNURRA_OUTPUT", "null");
	});
	snurra_dj dj;
	dj.resize(1400, 900);
	dj.show();
	QVERIFY(dj.listen());
	dj.set_unfold_on_arrival(false);
	snurra_wire::message offer;
	offer.type = snurra_wire::OFFER;
	offer.token = QStringLiteral("unfold");
	offer.deck = 0;
	for (int i = 0; i < 2; ++i) {
		snurra_tile_state tone;
		tone.source = QStringLiteral("tone:%1").arg(330 + 110 * i);
		tone.duration_us = 20000000;
		tone.column = i;
		tone.position_us = i ? 0 : 2000000;
		tone.playing = i == 0;
		tone.sampled_at_us = snurra_clock_us();
		offer.states << tone;
	}
	{
		QLocalSocket giver;
		giver.connectToServer(dj.socket_path());
		QVERIFY(giver.waitForConnected(2000));
		giver.write(snurra_wire::encode(offer));
		giver.flush();
		QTest::qWait(100);
	}
	QTRY_COMPARE_WITH_TIMEOUT(dj.loaded(0), QStringLiteral("2 tracks"), 3000);
	dj.set_crossfader(-1);   /* all of deck A, which holds it and then its first track */
	QTest::qWait(1000);
	const size_t asked = captured(captures.path()).size();
	QElapsedTimer took;
	took.start();
	QVERIFY(dj.unfold(0));
	qInfo("unfolded in %lld ms", (long long)took.elapsed());
	QTRY_VERIFY_WITH_TIMEOUT(captured(captures.path()).size() > asked + 2 * 24000, 10000);
	const std::vector<float> heard = captured(captures.path());
	/* By a turn of the tone and a half, its peak. */
	double least = 1, most = 0;
	for (size_t at = asked - 2 * 9600; at + 2 * 218 < asked + 2 * 24000; at += 2 * 218) {
		double peak = 0;
		for (size_t i = 0; i < 218; ++i) peak = std::max(peak, std::abs(double(heard[at + 2 * i])));
		least = std::min(least, peak);
		most = std::max(most, peak);
	}
	qInfo("the tone's peak from %.4f to %.4f over the handover", least, most);
	QVERIFY2(most < least * 1.05, qPrintable(QStringLiteral("%1 to %2").arg(least).arg(most)));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The record button (the holder, 2026-12-10: "add the record button for
 * the main output"): on the decks, a tune playing through a master turned
 * down, a roll held and drums hit while it records -- a hand's, in no
 * render. The file is the samples that went out from the press to the
 * next, to the 24 bits kept. Again at once, it is another file.
 */
void embed_test::a_recording_is_what_was_sent_out() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir, captures;
	qputenv("SNURRA_OUTPUT", "capture:" + captures.path().toLocal8Bit());
	auto quiet = qScopeGuard([] { qputenv("SNURRA_OUTPUT", "null"); });
	const QString into = dir.filePath(QStringLiteral("sets/recorded"));
	recording_into folder(into);
	snurra_media tune;
	tune.path = dir.filePath(QStringLiteral("tune.wav"));
	{
		QFile file(tune.path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(20 * 48000, [](int at) { return int(9000 * std::sin(at * (0.02 + at * 1e-7))); }));
	}
	snurra_dj dj;
	dj.resize(1400, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_record_button *record = dj.findChild<snurra_record_button *>();
	QVERIFY(record && record->isVisible() && !record->isChecked());
	QCOMPARE(record->text(), QStringLiteral("record"));
	const int wide = record->width();
	QVERIFY(dj.load(0, tune));
	snurra_tile *tile = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(tile);
	tile->set_playing(true);
	QToolButton *toggle = dj.findChild<QToolButton *>(QStringLiteral("snurra-master-toggle"));
	QVERIFY(toggle);
	toggle->click();
	dj.findChild<snurra_mixer *>(QStringLiteral("snurra-mixer"))->master().level->setValue(60);
	QTRY_VERIFY_WITH_TIMEOUT(tile->frame_now() > 9600, 5000);

	record->click();
	QVERIFY(record->isChecked());
	QTest::qWait(400);
	snurra_fx &pads = tile->deck()->fx(1);
	pads.set_kind(snurra_fx::roll);
	pads.set_beats(0.25f);
	pads.set_amount(1);
	pads.set_on(true);
	pads.hit(snurra_fx::kick);
	QTest::qWait(500);
	pads.set_on(false);
	QTest::qWait(400);
	QCOMPARE(record->text(), QStringLiteral("0:01"));
	QCOMPARE(record->width(), wide);
	record->click();
	QVERIFY(!record->isChecked());
	QCOMPARE(record->text(), QStringLiteral("record"));
	const QStringList one = QDir(into).entryList({ QStringLiteral("*.flac") });
	QCOMPARE(one.size(), 1);
	const std::vector<float> made = frames_of(QDir(into).filePath(one.first()));
	QVERIFY2(made.size() > 2 * 48000, qPrintable(QString::number(made.size() / 2)));
	/* What was sent is captured along the clock, its last part a moment
	 * after the recording has stopped: read at once on a loaded machine (the
	 * NAS, twice), it was shorter than the recording's end, which then fitted
	 * nowhere in it. It is given a while to catch up. */
	double worst = 1e9;
	size_t sent_frames = 0;
	QTRY_VERIFY2_WITH_TIMEOUT((worst = off_what_was_sent(made, [&] {
		                          const std::vector<float> sent = captured(captures.path());
		                          sent_frames = sent.size() / 2;
		                          return sent;
	                          }())) <= 1.0 / 8388608,
	                          qPrintable(QStringLiteral("at worst %1 from what was sent; %2 frames recorded, %3 captured").arg(worst).arg(made.size() / 2).arg(sent_frames)),
	                          5000);
	qInfo("%.3f s recorded, at worst %.3g from what was sent", double(made.size() / 2) / 48000, worst);
	float loudest = 0;
	for (float v : made) loudest = std::max(loudest, std::abs(v));
	QVERIFY(loudest > 0.1f);

	/* Two more within a second: files of their own. */
	for (int i = 0; i < 2; ++i) {
		record->click();
		QTest::qWait(100);
		record->click();
	}
	const QStringList all = QDir(into).entryList({ QStringLiteral("*.flac") });
	QCOMPARE(all.size(), 3);
	QCOMPARE(frames_of(QDir(into).filePath(one.first())).size(), made.size());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * What can go wrong with it: a folder that is not there is said at the
 * start; a disk with no room ends it, and says so; sound faster than it
 * can be written is counted as lost, the rest all there; and a file cut
 * off in the middle -- as the program killed would leave it -- plays to
 * where it was cut.
 */
void embed_test::a_recording_survives_what_cuts_it_off() {
	QTemporaryDir dir;
	snurra_recording recording(48000);
	QVERIFY(!recording.start(dir.filePath(QStringLiteral("none/there.flac"))));
	QVERIFY(!recording.going() && !recording.error().isEmpty());

	std::vector<float> noise(2 * 480);
	uint32_t seed = 1;
	auto next = [&noise, &seed] {
		for (float &v : noise) {
			seed = seed * 1664525 + 1013904223;
			v = float(int32_t(seed)) / 2147483648.0f * 0.5f;
		}
	};
	if (QFileInfo::exists(QStringLiteral("/dev/full"))) {
		QVERIFY2(recording.start(QStringLiteral("/dev/full")) || !recording.error().isEmpty(), "neither begun nor said");
		for (int i = 0; i < 100 && recording.going(); ++i) {
			next();
			recording.put(noise.data(), 480);
		}
		if (recording.going()) {
			QTRY_VERIFY_WITH_TIMEOUT(recording.failed(), 5000);
			QVERIFY(!recording.stop());
		}
		QVERIFY(!recording.error().isEmpty());
		qInfo("no room: %s", qPrintable(recording.error()));
	}

	const QString path = dir.filePath(QStringLiteral("long.flac"));
	QVERIFY(recording.start(path));
	QVERIFY(recording.error().isEmpty() && !recording.failed());
	for (int i = 0; i < 6000; ++i) {
		next();
		recording.put(noise.data(), 480);
	}
	QTest::qWait(1500);
	/* As it is on the disk now, its writer still going. */
	const QString cut = dir.filePath(QStringLiteral("cut.flac"));
	QVERIFY(QFile::copy(path, cut));
	QVERIFY(recording.stop());
	const int64_t whole = int64_t(frames_of(path).size() / 2), until = int64_t(frames_of(cut).size() / 2);
	qInfo("%lld frames put, %lld lost, %lld in the file, %lld where it was cut", 6000LL * 480, qlonglong(recording.lost()), qlonglong(whole), qlonglong(until));
	QCOMPARE(recording.frames() + recording.lost(), int64_t(6000) * 480);
	QVERIFY(recording.lost() > 0);
	QCOMPARE(whole, recording.frames());
	QVERIFY(whole >= 10 * 48000);
	QVERIFY2(until > whole - 3 * 4608 && until <= whole, qPrintable(QString::number(until)));
}

/* A player window has it on its bar, and one left recording as the window
 * closes is a whole file. */
void embed_test::a_windows_record_button_records_it() {
	QTemporaryDir dir;
	recording_into folder(dir.path());
	{
		snurra_node node;
		node.set_stays_open(true);
		node.show();
		snurra_tile_state tone;
		tone.source = QStringLiteral("tone:440");
		tone.duration_us = 60000000;
		tone.playing = true;
		tone.sampled_at_us = snurra_clock_us();
		node.add_tile(tone);
		snurra_record_button *record = node.findChild<snurra_record_button *>();
		QVERIFY(record && record->isVisible());
		record->click();
		QTest::qWait(700);
		QVERIFY(record->isChecked());
	}
	const QStringList made = QDir(dir.path()).entryList({ QStringLiteral("*.flac") });
	QCOMPARE(made.size(), 1);
	std::unique_ptr<snurra_source> file = snurra_open_source(dir.filePath(made.first()), 48000, 0);
	QVERIFY2(file && file->length() > 24000, "no length in its header: not finished");
	const std::vector<float> sound = frames_of(dir.filePath(made.first()));
	QCOMPARE(int64_t(sound.size() / 2), file->length());
	float loudest = 0;
	for (float v : sound) loudest = std::max(loudest, std::abs(v));
	QVERIFY(loudest > 0.1f);
}

/*
 * Marks (marks.h; the holder, 2026-12-07: "mark played tracks in the
 * browser -- small mark, we may need other types of marks too"). The
 * store: a kind set, read back, cleared; a name that is neither a file
 * nor lasting is not marked; "played" counts for twelve hours. Then on
 * the decks: two 3 s WAVs, A heard and B playing with its fader down;
 * once A has been heard for half its length it is marked played, and its
 * row in the browser beside them shows the mark -- a sign before the
 * name, "Played at" in its tooltip -- while B's shows none.
 */
void embed_test::a_track_heard_is_marked_played_in_the_browser() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	const QString a = dir.filePath(QStringLiteral("heard.wav"));
	const QString b = dir.filePath(QStringLiteral("down.wav"));
	for (const QString &path : { a, b }) {
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(3 * 48000, [](int i) { return (i / 60) % 2 ? 8000 : -8000; }));
	}
	snurra_set_mark(a, QStringLiteral("other"), QStringLiteral("x"));
	QCOMPARE(snurra_marks_of(a).value(QStringLiteral("other")), QStringLiteral("x"));
	snurra_clear_mark(a, QStringLiteral("other"));
	QVERIFY(snurra_marks_of(a).isEmpty());
	snurra_set_mark(QStringLiteral("tone:440"), QStringLiteral("played"), QStringLiteral("now"));
	QVERIFY(snurra_marks_of(QStringLiteral("tone:440")).isEmpty());
	const QDateTime now = QDateTime::currentDateTimeUtc();
	QVERIFY(snurra_played_lately(now.addSecs(-11 * 3600), now));
	QVERIFY(!snurra_played_lately(now.addSecs(-13 * 3600), now));
	QVERIFY(!snurra_played_lately(QDateTime(), now));

	snurra_dj dj;
	dj.resize(1200, 900);
	dj.set_browser_folder(dir.path());
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_library *browser = dj.findChild<snurra_library *>();
	QTRY_COMPARE_WITH_TIMEOUT(browser->shown().size(), 2, 5000);
	snurra_media media;
	media.path = a;
	QVERIFY(dj.load(0, media));
	media.path = b;
	QVERIFY(dj.load(1, media));
	snurra_tile *heard = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	snurra_tile *down = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"))->findChild<snurra_tile *>();
	QVERIFY(heard && down);
	down->set_level(0);
	heard->set_playing(true);
	down->set_playing(true);
	QTRY_VERIFY_WITH_TIMEOUT(snurra_played_lately(snurra_played_at(a)), 5000);
	QTest::qWait(1000);
	QVERIFY(!snurra_played_at(b).isValid());
	/* And into the night's history crate, B not. A set past midnight is
	 * still the evening's. */
	const QString history = snurra_library::crate_file(snurra_library::history_crate(QDateTime::currentDateTime()));
	QCOMPARE(snurra_playlist(history).filter(QStringLiteral("heard.wav")).size(), 1);
	QVERIFY(snurra_playlist(history).filter(QStringLiteral("down.wav")).isEmpty());
	QCOMPARE(snurra_library::history_crate(QDateTime(QDate(2026, 12, 13), QTime(2, 30))), QStringLiteral("History 2026-12-12"));
	QCOMPARE(snurra_library::history_crate(QDateTime(QDate(2026, 12, 12), QTime(20, 0))), QStringLiteral("History 2026-12-12"));
	QFile::remove(history);
	QAbstractItemModel *model = browser->findChild<QTreeView *>()->model();
	auto row_of = [&](const QString &name) {
		for (int row = 0; row < model->rowCount(); ++row)
			if (model->index(row, 0).data().toString() == name) return row;
		return -1;
	};
	/* The marks said by kind (UserRole + 4, library.cpp's), the sign a
	 * check where played and a blank of its size where not. */
	const int marks_role = Qt::UserRole + 4;
	QTRY_COMPARE_WITH_TIMEOUT(model->index(row_of(QStringLiteral("heard")), 0).data(marks_role).toString(), QStringLiteral("played"), 5000);
	QVERIFY(model->index(row_of(QStringLiteral("heard")), 0).data(Qt::ToolTipRole).toString().contains(QLatin1String("Played at")));
	QVERIFY(model->index(row_of(QStringLiteral("down")), 0).data(marks_role).toString().isEmpty());
	const QPixmap check = model->index(row_of(QStringLiteral("heard")), 0).data(Qt::DecorationRole).value<QPixmap>();
	const QPixmap blank = model->index(row_of(QStringLiteral("down")), 0).data(Qt::DecorationRole).value<QPixmap>();
	QVERIFY(!check.isNull() && check.size() == blank.size());
	QVERIFY(check.toImage() != blank.toImage());

	/* By hand, from the right-click on the chosen tunes: "Played" on for
	 * the one with its fader down, then off again for the one heard. */
	QTreeView *view = browser->findChild<QTreeView *>();
	auto right_click = [&](const QString &name) {
		view->selectionModel()->select(model->index(row_of(name), 0),
		                               QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
		QTimer::singleShot(100, [] {
			QMenu *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
			if (!menu) return;
			if (QAction *played = menu->findChild<QAction *>(QStringLiteral("snurra-mark-played"))) played->trigger();
			menu->close();
		});
		emit view->customContextMenuRequested(view->visualRect(model->index(row_of(name), 0)).center());
	};
	right_click(QStringLiteral("down"));
	QCOMPARE(model->index(row_of(QStringLiteral("down")), 0).data(marks_role).toString(), QStringLiteral("played"));
	right_click(QStringLiteral("heard"));
	QVERIFY(model->index(row_of(QStringLiteral("heard")), 0).data(marks_role).toString().isEmpty());
	QVERIFY(!snurra_played_at(a).isValid());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The deck view's layouts (layout.h; the holder, 2026-12-08: "at least
 * one of the layouts to look like traktor ... maybe the qt designer could
 * be used to create custom layouts?"). Every built-in places each of the
 * six slots once; a file that is not XML, or names a slot twice, is
 * refused, the view as it was. Switched to Traktor's, the waveforms, the
 * decks and the browser are in one splitter, the buttons above it, the
 * same widgets as before -- a deck loaded stays loaded -- and the choice
 * is kept for the next deck view; a layout of the person's own, here one
 * without the waveforms, hides them; Default writes nothing.
 */
void embed_test::the_decks_take_a_layout_from_a_designer_file() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/layout"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/layout")); });
	QHash<QString, QWidget *> named;
	QWidget scratch;
	for (const char *name : { "set", "waves", "decks", "buttons", "crossfader", "browser", "mixer", "folders", "lyrics" }) named.insert(QLatin1String(name), new QWidget(&scratch));
	for (const QString &builtin : snurra_dj::builtin_layouts()) {
		QString why;
		QStringList placed = snurra_layout::placed(snurra_dj::layout_file(builtin), named, &why);
		placed.sort();
		QStringList expected = builtin == QLatin1String("compact") ? QStringList{ "browser", "buttons", "crossfader", "decks", "set" }
		                             : builtin == QLatin1String("side")
		                                     ? QStringList{ "browser", "buttons", "crossfader", "decks", "mixer", "set", "waves" }
		                             : builtin == QLatin1String("phone-wide") ? QStringList{ "browser", "buttons", "crossfader", "decks" }
		                             : builtin == QLatin1String("phone")
		                                     ? QStringList{ "browser", "buttons", "crossfader", "decks", "waves" }
		                             : builtin == QLatin1String("traktor")
		                                     ? QStringList{ "browser", "buttons", "crossfader", "decks", "folders", "set", "waves" }
		                                     : QStringList{ "browser", "buttons", "crossfader", "decks", "set", "waves" };
		expected << QStringLiteral("lyrics");   /* the line sung, over every one's decks */
		expected.sort();
		QVERIFY2(placed == expected, qPrintable(builtin + QStringLiteral(": ") + placed.join(QLatin1Char(',')) + QLatin1Char(' ') + why));
	}
	/* And inside each one's decks, one deck: all its parts. */
	QHash<QString, QWidget *> parts;
	const QStringList every{ "bpm", "key", "tempo", "tile", "time", "title", "tools", "transport" };
	for (const QString &name : every) parts.insert(name, new QWidget(&scratch));
	for (const QString &row : snurra_tile::row_names()) parts.insert(row, new QWidget(&scratch));
	for (const QString &builtin : snurra_dj::builtin_layouts()) {
		QString why;
		QStringList placed = snurra_layout::placed(snurra_dj::layout_file(builtin), parts, &why, QStringLiteral("decks"));
		placed.sort();
		/* The tile's rows apart only in Traktor's: in the others, in the
		 * tile. */
		QStringList expected = every;
		if (builtin == QLatin1String("traktor"))
			expected << QStringLiteral("pads") << QStringLiteral("jump") << QStringLiteral("position") << QStringLiteral("waveform")
			         << QStringLiteral("bar");
		if (builtin == QLatin1String("compact")) expected << QStringLiteral("bar");
		/* A phone's has every row a place of its own, its tempo the
		 * tile's, and nothing left for the tile itself. */
		if (builtin.startsWith(QLatin1String("phone"))) {
			expected = QStringList{ "bpm", "key", "time", "title", "tools", "transport" };
			for (const QString &row : snurra_tile::row_names())
				if (row != QLatin1String("bar")) expected << row;
		}
		expected.sort();
		QVERIFY2(placed == expected, qPrintable(builtin + QStringLiteral(": ") + placed.join(QLatin1Char(',')) + QLatin1Char(' ') + why));
	}
	QString why;
	QVERIFY(snurra_layout::placed("<ui><widget", named, &why).isEmpty());
	QVERIFY2(why.contains(QLatin1String("not a .ui file")), qPrintable(why));
	const QByteArray twice = "<ui version=\"4.0\"><widget class=\"QWidget\" name=\"top\"><layout class=\"QVBoxLayout\">"
	                         "<item><widget class=\"QWidget\" name=\"waves\"/></item><item><widget class=\"QWidget\" name=\"waves\"/></item>"
	                         "</layout></widget></ui>";
	QVERIFY(snurra_layout::placed(twice, named, &why).isEmpty());
	QVERIFY2(why.contains(QLatin1String("placed twice")), qPrintable(why));

	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("deck.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000));
	}
	{
		snurra_dj dj;
		dj.resize(1200, 900);
		dj.show();
		QVERIFY(QTest::qWaitForWindowExposed(&dj));
		QCOMPARE(dj.layout_name(), QStringLiteral("snurra"));
		snurra_media media;
		media.path = path;
		QVERIFY(dj.load(0, media));
		snurra_deck_waves *waves = dj.findChild<snurra_deck_waves *>(QStringLiteral("snurra-deck-waves"));
		snurra_library *browser = dj.findChild<snurra_library *>();
		QWidget *decks = dj.findChild<QWidget *>(QStringLiteral("snurra-slot-decks"));
		QWidget *buttons = dj.findChild<QWidget *>(QStringLiteral("snurra-slot-buttons"));
		QVERIFY(waves && browser && decks && buttons);
		QVERIFY(!qobject_cast<QSplitter *>(waves->parentWidget()));

		/* A broken file: refused, the view as it was. */
		const QString broken = dir.filePath(QStringLiteral("broken.ui"));
		{
			QFile file(broken);
			QVERIFY(file.open(QIODevice::WriteOnly));
			file.write("<ui><widget");
		}
		QVERIFY(!dj.set_layout(broken, &why));
		QCOMPARE(dj.layout_name(), QStringLiteral("snurra"));
		QVERIFY(waves->isVisible());

		dj.choose_layout(QStringLiteral("traktor"));
		QCOMPARE(dj.layout_name(), QStringLiteral("traktor"));
		QSplitter *parts = qobject_cast<QSplitter *>(waves->parentWidget());
		QVERIFY(parts);
		QCOMPARE(parts->orientation(), Qt::Vertical);
		/* The browser with its folders, in a splitter of their own in it. */
		QSplitter *browsing = qobject_cast<QSplitter *>(browser->parentWidget());
		QVERIFY(browsing && browsing->orientation() == Qt::Horizontal);
		QCOMPARE(qobject_cast<QSplitter *>(browsing->parentWidget()), parts);
		QVERIFY(parts->isAncestorOf(decks));
		QVERIFY(!parts->isAncestorOf(buttons));
		QVERIFY(waves->isVisible() && browser->isVisible() && decks->isVisible() && buttons->isVisible());
		QVERIFY(buttons->mapTo(&dj, QPoint(0, 0)).y() < waves->mapTo(&dj, QPoint(0, 0)).y());
		QCOMPARE(dj.loaded(0), QStringLiteral("deck"));
		QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("decks/layout")).toString(),
		         QStringLiteral("traktor"));

		/* Traktor's folder tree beside the browser: shown there only,
		 * and a folder pressed is the browser's folder. */
		QTreeView *folders = dj.findChild<QTreeView *>(QStringLiteral("snurra-folders"));
		QVERIFY(folders);
		QTRY_VERIFY(folders->isVisible());
		QTRY_VERIFY(folders->mapTo(&dj, QPoint(0, 0)).x() < browser->mapTo(&dj, QPoint(0, 0)).x());
		/* Under the playlists, which stand level with the browser. */
		QWidget *places = dj.findChild<QWidget *>(QStringLiteral("snurra-places"));
		QVERIFY(places && places->isAncestorOf(folders));
		QCOMPARE(places->mapTo(&dj, QPoint(0, 0)).y(), browser->mapTo(&dj, QPoint(0, 0)).y());
		QTreeWidget *playlists = places->findChild<QTreeWidget *>(QStringLiteral("snurra-playlists-tree"));
		QVERIFY(playlists && playlists->isVisible());
		QVERIFY(playlists->mapTo(&dj, QPoint(0, 0)).y() < folders->mapTo(&dj, QPoint(0, 0)).y());
		const QString was = browser->folder();
		QFileSystemModel *files = qobject_cast<QFileSystemModel *>(folders->model());
		QVERIFY(files);
		QTRY_VERIFY(files->index(dir.path()).isValid());
		QTRY_COMPARE(files->filePath(folders->currentIndex()), was);
		/* Opened to it, in sight, not only chosen behind closed folders. */
		QTRY_VERIFY(folders->viewport()->rect().intersects(folders->visualRect(folders->currentIndex())));
		folders->scrollTo(files->index(dir.path()));
		QTRY_VERIFY(folders->visualRect(files->index(dir.path())).isValid());
		QTest::mouseClick(folders->viewport(), Qt::LeftButton, {}, folders->visualRect(files->index(dir.path())).center());
		QCOMPARE(browser->folder(), QDir(dir.path()).absolutePath());
		browser->set_folder(was);
		QTRY_COMPARE(files->filePath(folders->currentIndex()), was);
		/* The mixer apart (the "mixer" slot, 2026-12-08): out of the
		 * decks' grid, the decks closed up side by side; back between them
		 * in a layout that does not place it. */
		QWidget *mixer = dj.findChild<QWidget *>(QStringLiteral("snurra-mixer"));
		QVERIFY(mixer);
		QWidget *b = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"));
		auto column_of = [decks](QWidget *w) {
			QGridLayout *grid = qobject_cast<QGridLayout *>(decks->layout());
			const int at = grid ? grid->indexOf(w) : -1;
			if (at < 0) return -1;
			int row = 0, column = 0, rows = 0, columns = 0;
			grid->getItemPosition(at, &row, &column, &rows, &columns);
			return column;
		};
		QCOMPARE(column_of(mixer), 1);
		QCOMPARE(column_of(b), 2);
		dj.choose_layout(QStringLiteral("side"));
		QCOMPARE(column_of(mixer), -1);
		QVERIFY(!decks->isAncestorOf(mixer));
		QCOMPARE(column_of(b), 1);
		QVERIFY(mixer->isVisible());
		QVERIFY(mixer->mapTo(&dj, QPoint(0, 0)).x() > b->mapTo(&dj, QPoint(0, 0)).x());
		dj.choose_layout(QStringLiteral("traktor"));
		QCOMPARE(column_of(mixer), 1);
		QCOMPARE(column_of(b), 2);
		QVERIFY(mixer->isVisible());

		/* The person's own, saved from the built-in and edited: without
		 * the waveforms, which are hidden, not gone. */
		QByteArray own = snurra_dj::layout_file(QStringLiteral("snurra"));
		own.replace("<item>\n    <widget class=\"QWidget\" name=\"waves\" native=\"true\"/>\n   </item>\n", "");
		QVERIFY(!own.contains("name=\"waves\""));
		const QString mine = dir.filePath(QStringLiteral("mine.ui"));
		{
			QFile file(mine);
			QVERIFY(file.open(QIODevice::WriteOnly));
			file.write(own);
		}
		dj.choose_layout(mine);
		QCOMPARE(dj.layout_name(), mine);
		QVERIFY(!waves->isVisible());
		QVERIFY(dj.findChild<snurra_deck_waves *>(QStringLiteral("snurra-deck-waves")) == waves);
		QVERIFY(decks->isVisible() && browser->isVisible());
		/* Left out by the last layout is not hidden by choice: placed
		 * again, shown again (compact then snurra's kept them hidden). */
		dj.choose_layout(QStringLiteral("compact"));
		dj.choose_layout(QStringLiteral("snurra"));
		QVERIFY(waves->isVisible());
		QVERIFY(!folders->isVisible());

		/* A deck's own parts (the holder, 2026-12-08): laid out as the
		 * layout's "decks" holds one deck. snurra's: the transport in the
		 * head, above the tile; Traktor's: under it; compact's: the head
		 * one line. */
		QWidget *a = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
		auto part = [a](const char *name) { return a->findChild<QWidget *>(QStringLiteral("snurra-deck-") + QLatin1String(name)); };
		QWidget *transport = part("transport");
		QWidget *tile_part = part("tile");
		QWidget *title = part("title");
		QWidget *tools = part("tools");
		QWidget *fader = a->findChild<QWidget *>(QStringLiteral("snurra-deck-tempo"));
		QVERIFY(transport && tile_part && title && tools && fader);
		QVERIFY(tile_part->isAncestorOf(a->findChild<snurra_tile *>()));
		auto top = [&dj](QWidget *w) { return w->mapTo(&dj, QPoint(0, 0)).y(); };
		QTRY_VERIFY(transport->isVisible() && tile_part->isVisible());
		QTRY_VERIFY2(top(transport) < top(tile_part), qPrintable(QStringLiteral("%1 %2").arg(top(transport)).arg(top(tile_part))));
		/* The hot cue pads: in the tile in snurra's; in Traktor's, lent
		 * to the deck's "pads" part, under the tile and over the
		 * transport, and given back to the tile in snurra's again. */
		snurra_tile *held = a->findChild<snurra_tile *>();
		QWidget *pads_part = part("pads");
		QWidget *hot = a->findChild<QWidget *>(QStringLiteral("snurra-hot-cues"));
		QVERIFY(held && pads_part && hot);
		QVERIFY(held->isAncestorOf(hot));
		dj.choose_layout(QStringLiteral("traktor"));
		QVERIFY(!held->isAncestorOf(hot));
		QVERIFY(pads_part->isAncestorOf(hot));
		/* And its other rows Traktor's places: the jumps at the foot, the
		 * loop under the tile; the EQ, which it does not, in the tile. */
		QWidget *jumps = a->findChild<QWidget *>(QStringLiteral("snurra-back"));
		QWidget *loop = a->findChild<QWidget *>(QStringLiteral("snurra-loop"));
#ifdef CONFIG_SNURRA_EQ_LINE
		QWidget *eq = a->findChild<QWidget *>(QStringLiteral("snurra-eq"));
#else
		QWidget *eq = a->findChild<QWidget *>(QStringLiteral("snurra-eq-knobs"));   /* knobs only */
#endif
		QVERIFY(jumps && loop && eq);
		QVERIFY(part("jump")->isAncestorOf(jumps) && part("position")->isAncestorOf(loop) && held->isAncestorOf(eq));
		QTRY_VERIFY(jumps->isVisible() && loop->isVisible());
		QTRY_VERIFY(top(loop) >= top(tile_part) + tile_part->height() - 1 && top(loop) < top(hot));
		QTRY_COMPARE(top(jumps) + jumps->height() / 2 > top(transport), true);
		QTRY_VERIFY(hot->isVisible());
		QTRY_VERIFY(top(hot) > top(tile_part) + tile_part->height() - 1 && top(hot) < top(transport));
		/* Its waveform over the tile, under the deck's title; its own bar
		 * -- the name it is dragged by, and close -- at the foot. */
		auto waveform_of = [](QWidget *in) -> QWidget * {
			for (QWidget *one : in->findChildren<QWidget *>())
				if (one->accessibleName() == QLatin1String("Waveform")) return one;
			return nullptr;
		};
		QWidget *wave = waveform_of(a);
		QWidget *handle = a->findChild<QWidget *>(QStringLiteral("snurra-handle"));
		QVERIFY(wave && handle);
		QVERIFY(part("waveform")->isAncestorOf(wave) && part("bar")->isAncestorOf(handle));
		QVERIFY(!held->isAncestorOf(wave) && !held->isAncestorOf(handle));
		QTRY_VERIFY(wave->isVisible() && handle->isVisible());
		QTRY_VERIFY(top(wave) > top(title) && top(wave) < top(tile_part));
		QTRY_COMPARE(top(handle) + handle->height() / 2 > top(transport), true);
		/* Loaded again there: the old tile's pads go with it, the new
		 * one's take their place. */
		QVERIFY(dj.load(0, media));
		QTRY_COMPARE(a->findChildren<QWidget *>(QStringLiteral("snurra-hot-cues")).size(), 1);
		held = a->findChild<snurra_tile *>();
		hot = a->findChild<QWidget *>(QStringLiteral("snurra-hot-cues"));
		QVERIFY(pads_part->isAncestorOf(hot) && held);
		dj.choose_layout(QStringLiteral("snurra"));
		QVERIFY(held->isAncestorOf(hot));
		QTRY_VERIFY(hot->isVisible());
		/* Given back in their order: the jumps over the position, the
		 * position over the pads. */
		jumps = a->findChild<QWidget *>(QStringLiteral("snurra-back"));
		loop = a->findChild<QWidget *>(QStringLiteral("snurra-loop"));
		QVERIFY(held->isAncestorOf(jumps) && held->isAncestorOf(loop));
		QTRY_VERIFY(top(jumps) < top(loop) && top(loop) < top(hot));
		/* The bar over the waveform, the waveform over the controls. */
		wave = waveform_of(held);
		handle = held->findChild<QWidget *>(QStringLiteral("snurra-handle"));
		QVERIFY(wave && handle);
		QTRY_VERIFY(handle->isVisible() && wave->isVisible());
		QTRY_VERIFY(top(handle) < top(wave) && top(wave) < top(jumps));
		dj.choose_layout(QStringLiteral("traktor"));
		QTRY_VERIFY(transport->isVisible());
		QTRY_VERIFY2(top(transport) > top(tile_part), qPrintable(QStringLiteral("%1 %2").arg(top(transport)).arg(top(tile_part))));
		dj.choose_layout(QStringLiteral("compact"));
		QTRY_VERIFY(transport->isVisible());
		QTRY_VERIFY2(top(transport) + transport->height() / 2 > top(title) && top(transport) + transport->height() / 2 < top(title) + title->height(),
		             qPrintable(QStringLiteral("transport %1+%2, title %3+%4").arg(top(transport)).arg(transport->height()).arg(top(title)).arg(title->height())));
		/* The person's deck without its tools or its tempo fader: hidden,
		 * and the fader stays so with the mixer shown; a deck added later
		 * is laid out the same. */
		QByteArray bare = snurra_dj::layout_file(QStringLiteral("snurra"));
		for (const char *name : { "tools", "tempo" }) {
			const QByteArray line = QByteArray("<widget class=\"QWidget\" name=\"") + name + "\" native=\"true\"/>";
			QVERIFY(bare.contains(line));
			bare.replace(line, "<spacer/>");
		}
		const QString lean = dir.filePath(QStringLiteral("lean.ui"));
		{
			QFile file(lean);
			QVERIFY(file.open(QIODevice::WriteOnly));
			file.write(bare);
		}
		dj.choose_layout(lean);
		QCOMPARE(dj.layout_name(), lean);
		QVERIFY(!tools->isVisible() && !fader->isVisible());
		QVERIFY(transport->isVisible() && tile_part->isVisible());
		dj.set_deck_count(4);
		QWidget *d = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-d"));
		QVERIFY(d);
		QTRY_VERIFY(d->findChild<QWidget *>(QStringLiteral("snurra-deck-transport"))->isVisible());
		QVERIFY(!d->findChild<QWidget *>(QStringLiteral("snurra-deck-tools"))->isVisible());
		/* Back to snurra's: all of it again, the fader beside the mixer. */
		dj.choose_layout(QStringLiteral("snurra"));
		QVERIFY(tools->isVisible());
		QCOMPARE(fader->isVisible(), mixer->isVisible());
		dj.set_deck_count(2);
		/* A file whose decks hold nothing: snurra's deck. */
		dj.choose_layout(QStringLiteral("compact"));
		const QString plain = dir.filePath(QStringLiteral("plain.ui"));
		{
			QFile file(plain);
			QVERIFY(file.open(QIODevice::WriteOnly));
			file.write("<ui version=\"4.0\"><widget class=\"QWidget\" name=\"top\"><layout class=\"QVBoxLayout\">"
			           "<item><widget class=\"QWidget\" name=\"decks\"/></item></layout></widget></ui>");
		}
		dj.choose_layout(plain);
		QCOMPARE(dj.layout_name(), plain);
		QTRY_VERIFY(transport->isVisible() && tools->isVisible());
		QTRY_VERIFY(top(transport) < top(tile_part));
		dj.choose_layout(mine);
	}
	/* Opened in Traktor's at 1400 wide, the browser shows its folder:
	 * narrow while the view first laid itself out, it had kept the
	 * narrow columns, fitted at the browser's resize before its list
	 * followed (2026-12-08). */
	{
		const QString kept = QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("decks/layout")).toString();
		QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("decks/layout"), QStringLiteral("traktor"));
		snurra_dj wide;
		wide.resize(1400, 900);
		wide.show();
		QVERIFY(QTest::qWaitForWindowExposed(&wide));
		QTreeView *list = wide.findChild<snurra_library *>()->findChild<QTreeView *>();
		QTRY_VERIFY2(!list->header()->isSectionHidden(4), qPrintable(QString::number(list->viewport()->width())));
		QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("decks/layout"), kept);
	}
	/* Kept: the next deck view opens in it. */
	{
		snurra_dj again;
		QVERIFY(again.layout_name().endsWith(QLatin1String("mine.ui")));
		again.choose_layout(QString());
		QCOMPARE(again.layout_name(), QStringLiteral("snurra"));
		QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("decks/layout")));
	}
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The waveforms' layout (the holder, 2026-11-24: "waveforms horizontally
 * side by side or on top of each other or vertical"): stacked by default;
 * vertical chosen, the lanes need a reading's height and the choice is
 * kept, so the next deck view opens so; Default chosen again writes
 * nothing -- it follows the build's (a config file records choices).
 */
void embed_test::the_waveforms_layout_is_kept_as_chosen() {
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	settings.remove(QStringLiteral("decks/waveforms"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/waveforms")); });
	snurra_deck_waves waves;
	waves.set_deck_count(4);
	QCOMPARE(waves.layout(), snurra_deck_waves::stacked);
	QCOMPARE(waves.minimumHeight(), 4 * 26);   /* four lanes 26 each, that four decks fit 900 px */
	waves.choose_layout(QStringLiteral("vertical"));
	QCOMPARE(waves.layout(), snurra_deck_waves::vertical);
	QCOMPARE(waves.minimumHeight(), 240);
	QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("decks/waveforms")).toString(), QStringLiteral("vertical"));
	{
		snurra_deck_waves again;
		QCOMPARE(again.layout(), snurra_deck_waves::vertical);
	}
	/* Running up (2026-11-25, "like other players especially if its used
	 * on a long screen"): kept, and a point's place along its lane
	 * measured from the bottom. */
	waves.choose_layout(QStringLiteral("vertical up"));
	QCOMPARE(waves.layout(), snurra_deck_waves::vertical_up);
	QCOMPARE(waves.minimumHeight(), 240);
	{
		snurra_deck_waves again;
		QCOMPARE(again.layout(), snurra_deck_waves::vertical_up);
	}
	waves.resize(800, 300);
	double along = -1;
	QCOMPARE(waves.lane_at(QPointF(10, 290), along), 0);
	QCOMPARE(along, 10.0);
	waves.choose_layout(QStringLiteral("side by side"));
	QCOMPARE(waves.layout(), snurra_deck_waves::side_by_side);
	waves.choose_layout(QString());
	QCOMPARE(waves.layout(), snurra_deck_waves::stacked);
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("decks/waveforms")));
	/* And each lays out and paints without a deck to fill it. */
	for (const QString &layout : { QStringLiteral("stacked"), QStringLiteral("side by side"), QStringLiteral("vertical"), QStringLiteral("vertical up") }) {
		waves.choose_layout(layout);
		waves.resize(800, 300);
		QImage shot(waves.size(), QImage::Format_RGB32);
		waves.render(&shot);
	}
}

/*
 * The decks' waveforms (project.md sec 3f, the holder's trial of
 * 2026-11-24, Traktor's look): stacked full width above the decks, a row
 * a deck. A 4 s WAV on deck A is read at a hundred columns a second --
 * 400, kept under its own name beside the overview's -- and its row says
 * where the deck is as it plays; an empty deck's row is empty.
 */
void embed_test::the_decks_waveforms_scroll_stacked_above_them() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("four.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(4 * 48000, [](int i) { return (i / 2400) % 2 ? 12000 : 0; }));
	}
	snurra_dj dj;
	dj.resize(1200, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_deck_waves *waves = dj.findChild<snurra_deck_waves *>(QStringLiteral("snurra-deck-waves"));
	QVERIFY(waves && waves->isVisible());
	QCOMPARE(waves->deck_count(), 2);
	QVERIFY(waves->height() >= 2 * 48);
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	QTRY_COMPARE_WITH_TIMEOUT(waves->columns(0), 400, 5000);
	QCOMPARE(waves->columns(1), 0);
	/* Kept once it is whole, a moment after its last column is shown. */
	const QString fine = qEnvironmentVariable("SNURRA_CACHE") + QStringLiteral("/peaks/") + snurra_kept_key(path, -1) + QStringLiteral("-400b");
	QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(fine), 5000);
	snurra_deck_waves::deck where, empty;
	waves->fill(0, where);
	waves->fill(1, empty);
	QVERIFY(where.loaded);
	QVERIFY(!empty.loaded);
	snurra_tile *tile = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(tile);
	tile->set_playing(true);
	QTest::qWait(600);
	waves->fill(0, where);
	QVERIFY2(where.playing && where.seconds > 0.3 && where.seconds < 1.5, qPrintable(QStringLiteral("at %1 s").arg(where.seconds)));
	/* What the lane shows boxed on the deck's stripe, as Traktor's: two
	 * seconds of four around the playhead. Drawn with the lanes shown and
	 * again with them hidden, the two differ, and only there. */
	tile->set_playing(false);
	waves->set_span(2);
	QWidget *stripe = waveform_of(tile);
	QVERIFY(stripe);
	auto shot_of = [stripe] {
		QImage shot(stripe->size(), QImage::Format_ARGB32);
		shot.fill(Qt::black);
		stripe->render(&shot);
		return shot;
	};
	QTest::qWait(200);
	waves->fill(0, where);
	const double from = (where.seconds - 1) / 4, to = (where.seconds + 1) / 4;
	const QImage boxed = shot_of();
	waves->hide();
	const QImage bare = shot_of();
	waves->show();
	int first = -1, last = -1;
	for (int x = 0; x < boxed.width(); ++x)
		for (int y = 0; y < boxed.height(); ++y)
			if (boxed.pixel(x, y) != bare.pixel(x, y)) {
				if (first < 0) first = x;
				last = x;
			}
	const int w = stripe->width();
	QVERIFY2(first >= 0, "no box drawn");
	QVERIFY2(first >= int(std::max(0.0, from) * w) - 2 && last <= int(to * w) + 2 && last - first > w / 4,
	         qPrintable(QStringLiteral("box %1 to %2, the lane %3 to %4").arg(first).arg(last).arg(from * w).arg(to * w)));
	dj.set_deck_count(4);
	QCOMPARE(waves->deck_count(), 4);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A socket on a nested player's track (project.md sec 3f: "a nested
 * player inside a deck" is a tap), kept underneath since 2026-11-24 when
 * the decks stopped nesting on screen -- a player handed over unfolds,
 * unless it needs more than four decks at once. So this one does: four
 * tones from the start and a fifth, 880 Hz, coming in at 2.5 s, five at
 * once, handed onto deck A, whose fader is down. Plugged into the first
 * track the headphones hear 220 Hz alone; moved to the fifth before it
 * comes in, nothing; once it is in, 880 Hz, at full level.
 */
void embed_test::a_listener_hears_one_track_of_a_decks_player() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir runtime, captures;
	qputenv("SNURRA_RUNTIME_DIR", runtime.path().toLocal8Bit());
	auto no_runtime = qScopeGuard([] { qunsetenv("SNURRA_RUNTIME_DIR"); });
	snurra_dj dj;
	dj.resize(900, 600);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QVERIFY(dj.listen());
	snurra_wire::message offer;
	offer.type = snurra_wire::OFFER;
	offer.token = QStringLiteral("nested");
	offer.deck = 0;
	const qint64 now = snurra_clock_us();
	const int pitch[5] = { 220, 330, 550, 660, 880 };
	for (int i = 0; i < 5; ++i) {
		snurra_tile_state tone;
		tone.source = QStringLiteral("tone:%1").arg(pitch[i]);
		tone.duration_us = 6000000;
		tone.row = i;
		tone.column = 0;
		tone.lane_start_us = i == 4 ? 2500000 : 0;
		tone.playing = i == 0;
		tone.sampled_at_us = now;
		offer.states << tone;
	}
	{
		QLocalSocket giver;
		giver.connectToServer(dj.socket_path());
		QVERIFY(giver.waitForConnected(2000));
		giver.write(snurra_wire::encode(offer));
		giver.flush();
		QTest::qWait(100);
	}
	QTRY_COMPARE_WITH_TIMEOUT(dj.loaded(0), QStringLiteral("5 tracks"), 3000);
	QElapsedTimer since;
	since.start();
	snurra_tile *tile = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(tile);
	QCOMPARE(tile->player_tracks(), 5);
	tile->set_level(0);
	QVERIFY(dj.add_listener(QStringLiteral("capture:") + captures.path()) == 0);
	/* Too many at once to unfold: still one player on deck A. */
	QTest::qWait(300);
	QCOMPARE(dj.loaded(0), QStringLiteral("5 tracks"));

	const QString capture = QDir(captures.path()).filePath(QStringLiteral("%1.capture").arg(QCoreApplication::applicationPid()));
	auto heard = [&capture](double &hz, double &rms) {
		QFile file(capture);
		if (!file.open(QIODevice::ReadOnly)) return false;
		const QByteArray all = file.readAll();
		std::vector<float> left;
		for (qsizetype at = 0; at + 12 <= all.size();) {
			int32_t frames = 0;
			std::memcpy(&frames, all.constData() + at + 8, 4);
			const qsizetype size = 12 + qsizetype(frames) * 8;
			if (at + size > all.size()) break;
			const float *samples = reinterpret_cast<const float *>(all.constData() + at + 12);
			for (int i = 0; i < frames; ++i) left.push_back(samples[2 * i]);
			at += size;
		}
		const size_t span = 9600;
		if (left.size() < span) return false;
		int crossings = 0;
		double sum = 0;
		for (size_t i = left.size() - span; i < left.size(); ++i) {
			sum += double(left[i]) * left[i];
			if (i > left.size() - span && (left[i - 1] < 0) != (left[i] < 0)) ++crossings;
		}
		rms = std::sqrt(sum / double(span));
		hz = crossings / 2.0 / (double(span) / 48000);
		return true;
	};
	double hz = 0, rms = 0;
	dj.plug_track(0, 0, 0);
	QCOMPARE(dj.plugged(0), 0);
	QCOMPARE(dj.plugged_track(0), 0);
	QTest::qWait(600);
	QVERIFY(heard(hz, rms));
	QVERIFY2(rms > 0.1 && qAbs(hz - 220) < 20, qPrintable(QStringLiteral("the first track: %1 Hz at %2").arg(hz).arg(rms)));
	QVERIFY(since.elapsed() < 2000);
	dj.plug_track(0, 0, 4);
	QCOMPARE(dj.plugged_track(0), 4);
	QTest::qWait(400);
	QVERIFY(heard(hz, rms));
	QVERIFY2(since.elapsed() < 2400, "too slow to hear the second track before it comes in");
	QVERIFY2(rms < 0.01, qPrintable(QStringLiteral("the second track before it comes in: %1 Hz at %2").arg(hz).arg(rms)));
	QTest::qWait(int(std::max<qint64>(0, 3300 - since.elapsed())));
	QVERIFY(heard(hz, rms));
	QVERIFY2(rms > 0.1 && qAbs(hz - 880) < 40, qPrintable(QStringLiteral("the second track, in: %1 Hz at %2").arg(hz).arg(rms)));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * One stereo output and a splitter cable (project.md #split-cue): chosen
 * under PHONES, the room's mix is on the left and the deck listened to on
 * the right, each in mono, and what listens to the room -- a recording --
 * has no headphones in it. The two are heard at one moment, by noise played
 * on both; so is the room in the headphones, at the mix's right end. Taken
 * off, both sides are the mix again, and nothing of a split is kept.
 */
void embed_test::one_output_split_is_the_mix_on_one_side_and_the_headphones_on_the_other() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir captures, dir;
	qputenv("SNURRA_OUTPUT", "capture:" + captures.path().toLocal8Bit());
	auto quiet = qScopeGuard([] { qputenv("SNURRA_OUTPUT", "null"); });
	const QString noise = dir.filePath(QStringLiteral("noise.wav"));
	{
		QFile file(noise);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 60, [](int) { return QRandomGenerator::global()->bounded(16000) - 8000; }));
	}
	snurra_dj dj;
	dj.resize(1200, 800);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	auto put = [&dj](int deck, const QString &path) {
		snurra_media media;
		media.path = path;
		return dj.load(deck, media);
	};
	auto tile_of = [&dj](int deck) {
		QWidget *place = dj.findChild<QWidget *>(deck == 0 ? QStringLiteral("snurra-deck-a") : QStringLiteral("snurra-deck-b"));
		return place ? place->findChild<snurra_tile *>() : nullptr;
	};
	QVERIFY(put(0, QStringLiteral("tone:440")) && put(1, QStringLiteral("tone:1320")));
	tile_of(0)->set_level(0);
	dj.set_crossfader(1);
	tile_of(0)->set_playing(true);
	tile_of(1)->set_playing(true);
	/* The last of what went out, a side at a time. */
	const QString capture = QDir(captures.path()).filePath(QStringLiteral("%1.capture").arg(QCoreApplication::applicationPid()));
	auto last = [&capture](size_t span, std::vector<float> &left, std::vector<float> &right) {
		QFile file(capture);
		left.clear();
		right.clear();
		if (!file.open(QIODevice::ReadOnly)) return false;
		const QByteArray all = file.readAll();
		for (qsizetype at = 0; at + 12 <= all.size();) {
			int32_t frames = 0;
			std::memcpy(&frames, all.constData() + at + 8, 4);
			const qsizetype size = 12 + qsizetype(frames) * 8;
			if (at + size > all.size()) break;
			for (int i = 0; i < frames; ++i) {
				float both[2];
				std::memcpy(both, all.constData() + at + 12 + 8 * qsizetype(i), 8);
				left.push_back(both[0]);
				right.push_back(both[1]);
			}
			at += size;
		}
		if (left.size() < span) return false;
		left.erase(left.begin(), left.end() - std::ptrdiff_t(span));
		right.erase(right.begin(), right.end() - std::ptrdiff_t(span));
		return true;
	};
	auto power_at = [](const std::vector<float> &sound, double hz) {
		double re = 0, im = 0;
		for (size_t i = 0; i < sound.size(); ++i) {
			re += double(sound[i]) * std::cos(2 * M_PI * hz * double(i) / 48000);
			im += double(sound[i]) * std::sin(2 * M_PI * hz * double(i) / 48000);
		}
		return 2 * std::hypot(re, im) / double(sound.size());
	};
	std::vector<float> left, right;
	/* Whether each side has the deck's 440 Hz and the room's 1320. */
	auto heard = [&](bool left_440, bool left_1320, bool right_440, bool right_1320) {
		const bool so = QTest::qWaitFor(
		        [&] {
			        QTest::qWait(300);
			        if (!last(12000, left, right)) return false;
			        auto is = [&](const std::vector<float> &side, double hz, bool wanted) { return wanted ? power_at(side, hz) > 0.1 : power_at(side, hz) < 0.005; };
			        return is(left, 440, left_440) && is(left, 1320, left_1320) && is(right, 440, right_440) && is(right, 1320, right_1320);
		        },
		        6000);
		if (!left.empty())
			qInfo("left 440 at %.3f, 1320 at %.3f; right 440 at %.3f, 1320 at %.3f", power_at(left, 440), power_at(left, 1320), power_at(right, 440), power_at(right, 1320));
		return so;
	};
	QVERIFY(heard(false, true, false, true));

	/* Chosen under PHONES. */
	QToolButton *button = dj.findChild<QToolButton *>(QStringLiteral("snurra-headphones-button"));
	QVERIFY(button);
	button->click();
	QPointer<QWidget> dialog = dj.findChild<QWidget *>(QStringLiteral("snurra-headphones"));
	QVERIFY(dialog && dialog->isVisible());
	QComboBox *where = dialog->findChild<QComboBox *>(QStringLiteral("snurra-headphones-where"));
	QSlider *level = dialog->findChild<QSlider *>(QStringLiteral("snurra-headphones-level")), *mix = dialog->findChild<QSlider *>(QStringLiteral("snurra-headphones-mix"));
	QVERIFY(where && level && mix && !level->isEnabled());
	auto choose = [where](const QString &spec) {
		where->setCurrentIndex(where->findData(spec));
		emit where->activated(where->currentIndex());
	};
	choose(QStringLiteral("split:right"));

	QCOMPARE(dj.headphones(), QStringLiteral("split:right"));
	QVERIFY(level->isEnabled() && mix->isEnabled());
	snurra_own_sound &room = snurra_shared_engine()->own_sound();
	room.set_on(true);
	auto room_off = qScopeGuard([&room] { room.set_on(false); });
	QVERIFY(heard(false, true, false, false));   /* nothing listened to yet */
	dj.plug(0, 0);
	QVERIFY(heard(false, true, true, false));
	{
		std::vector<float> kept;
		for (int64_t at = room.newest() - 12000; at < room.newest(); ++at) kept.push_back(room.sample(at, 1));
		QVERIFY2(power_at(kept, 440) < 0.005 && power_at(kept, 1320) > 0.1, "the headphones are in what a recording takes");
	}
	level->setValue(0);
	QVERIFY(heard(false, true, false, false));
	level->setValue(100);
	mix->setValue(50);
	QVERIFY(heard(false, true, true, true));
	mix->setValue(0);
	choose(QStringLiteral("split:left"));
	QCOMPARE(dj.plugged(0), 0);   /* still where it was */
	QVERIFY(heard(true, false, false, true));

	/* At one moment: the same noise in the room and in the headphones, by
	 * how far one side has to be moved to be the other. */
	auto apart = [&]() -> int {
		if (!last(24000, left, right)) return 99999;
		int best = 99999;
		double most = 0;
		for (int lag = -4000; lag <= 4000; ++lag) {
			double sum = 0, a = 0, b = 0;
			for (int i = 4000; i < 20000; i += 3) {
				sum += double(left[size_t(i + lag)]) * double(right[size_t(i)]);
				a += double(left[size_t(i + lag)]) * double(left[size_t(i + lag)]);
				b += double(right[size_t(i)]) * double(right[size_t(i)]);
			}
			const double alike = sum / std::sqrt(a * b + 1e-12);
			if (alike > most) {
				most = alike;
				best = lag;
			}
		}
		return most > 0.8 ? best : 99999;
	};
	/* The tile before is there until the event loop deletes it. */
	auto play = [&](const QString &path) {
		return put(1, path) && QTest::qWaitFor([&] { return tile_of(1) && tile_of(1)->state().source == path; }, 5000) && (tile_of(1)->set_playing(true), true);
	};
	QVERIFY(play(noise));
	dj.plug(0, 1);
	int frames = 99999;
	QTRY_VERIFY2_WITH_TIMEOUT(std::abs(frames = apart()) <= 96, qPrintable(QStringLiteral("the deck %1 frames apart").arg(frames)), 10000);
	const int deck_apart = frames;
	dj.plug(0, 0);
	mix->setValue(100);
	QTest::qWait(700);
	QTRY_VERIFY2_WITH_TIMEOUT(std::abs(frames = apart()) <= 96, qPrintable(QStringLiteral("the room %1 frames apart").arg(frames)), 10000);
	qInfo("in the headphones the deck is %d frames from the room, the room itself %d", deck_apart, frames);

	/* Off again. */
	QVERIFY(play(QStringLiteral("tone:1320")));
	choose(QString());
	QVERIFY(dj.headphones().isEmpty() && !level->isEnabled());
	QVERIFY(heard(false, true, false, true));
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("decks/headphones")));
	/* Another output is kept, for the next start; one that does not open is
	 * said, and none is there. */
	QString why;
	QVERIFY(!dj.set_headphones(QStringLiteral("nowhere"), &why) && !why.isEmpty() && dj.headphones().isEmpty());
	QVERIFY(dj.set_headphones(QStringLiteral("null")));
	QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("decks/headphones")).toString(), QStringLiteral("null"));
	{
		snurra_dj next;
		next.take_headphones();
		QCOMPARE(next.headphones(), QStringLiteral("null"));
	}
	QVERIFY(dj.set_headphones(QString()));
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("decks/headphones")));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * Pre-listen as a plug (project.md sec 3f, step 7): deck A plays 440 Hz
 * with its fader down and the crossfader all the way to B, which plays
 * 1320 Hz. A listener on an output of its own -- a capture the test reads
 * -- plugged into A hears 440 Hz all the same, before the fader and the
 * crossfader; the plug moved to B, it hears 1320; unplugged, nothing.
 */
void embed_test::a_listener_hears_the_deck_its_plug_is_in() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir captures;
	snurra_dj dj;
	dj.resize(900, 600);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	for (int deck = 0; deck < 2; ++deck) {
		snurra_media media;
		media.path = deck == 0 ? QStringLiteral("tone:440") : QStringLiteral("tone:1320");
		QVERIFY(dj.load(deck, media));
	}
	auto tile_of = [&dj](int deck) {
		QWidget *place = dj.findChild<QWidget *>(deck == 0 ? QStringLiteral("snurra-deck-a") : QStringLiteral("snurra-deck-b"));
		return place ? place->findChild<snurra_tile *>() : nullptr;
	};
	tile_of(0)->set_level(0);
	/* The level match's trim on A, as an analysis would set it: heard in
	 * the headphones as in the room, before the fader. */
	tile_of(0)->deck()->set_trim(0.5f);
	dj.set_crossfader(1);
	tile_of(0)->set_playing(true);
	tile_of(1)->set_playing(true);
	const int listener = dj.add_listener(QStringLiteral("capture:") + captures.path());
	QCOMPARE(listener, 0);
	QToolButton *listen = nullptr;
	/* The deck's own socket, not its tile's (shown only in a window). */
	for (QToolButton *button : dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<QWidget *>(QStringLiteral("snurra-deck-tools"))->findChildren<QToolButton *>())
		if (button->accessibleName() == QLatin1String("Listen here")) listen = button;
	QVERIFY2(listen && listen->isVisible(), "no socket on deck A");

	const QString capture = QDir(captures.path()).filePath(QStringLiteral("%1.capture").arg(QCoreApplication::applicationPid()));
	/* The last quarter second heard: its loudness, and its pitch by how
	 * often it crosses zero. */
	auto heard = [&capture](double &hz, double &rms) {
		QFile file(capture);
		if (!file.open(QIODevice::ReadOnly)) return false;
		const QByteArray all = file.readAll();
		std::vector<float> left;
		for (qsizetype at = 0; at + 12 <= all.size();) {
			int32_t frames = 0;
			std::memcpy(&frames, all.constData() + at + 8, 4);
			const qsizetype size = 12 + qsizetype(frames) * 8;
			if (at + size > all.size()) break;
			const float *samples = reinterpret_cast<const float *>(all.constData() + at + 12);
			for (int i = 0; i < frames; ++i) left.push_back(samples[2 * i]);
			at += size;
		}
		const size_t span = 12000;
		if (left.size() < span) return false;
		int crossings = 0;
		double sum = 0;
		for (size_t i = left.size() - span; i < left.size(); ++i) {
			sum += double(left[i]) * left[i];
			if (i > left.size() - span && (left[i - 1] < 0) != (left[i] < 0)) ++crossings;
		}
		rms = std::sqrt(sum / double(span));
		hz = crossings / 2.0 / (double(span) / 48000);
		return true;
	};
	double hz = 0, rms = 0;
	listen->click();
	QCOMPARE(dj.plugged(0), 0);
	QTest::qWait(700);
	QVERIFY(heard(hz, rms));
	/* A tone of 0.2 is 0.141 rms; at the trim's half, 0.071. */
	QVERIFY2(qAbs(rms - 0.0707) < 0.01 && qAbs(hz - 440) < 20, qPrintable(QStringLiteral("plugged into A: %1 Hz at %2").arg(hz).arg(rms)));
	dj.plug(0, 1);
	QVERIFY(!listen->isChecked());
	QTest::qWait(700);
	QVERIFY(heard(hz, rms));
	QVERIFY2(rms > 0.1 && qAbs(hz - 1320) < 30, qPrintable(QStringLiteral("plugged into B: %1 Hz at %2").arg(hz).arg(rms)));
	dj.plug(0, -1);
	QTest::qWait(700);
	QVERIFY(heard(hz, rms));
	QVERIFY2(rms < 1e-4, qPrintable(QStringLiteral("unplugged: %1").arg(rms)));

	/* A second pair of headphones: chosen by the crossfader, the "listen"
	 * moves that one's plug and leaves the first's. */
	QComboBox *headphones = nullptr;
	for (QComboBox *box : dj.findChildren<QComboBox *>())
		if (box->accessibleName() == QLatin1String("Headphones")) headphones = box;
	QVERIFY(headphones && !headphones->isVisible());
	QCOMPARE(dj.add_listener(QStringLiteral("null")), 1);
	QVERIFY(headphones->isVisible());
	QCOMPARE(headphones->count(), 2);
	dj.plug(0, 1);
	headphones->setCurrentIndex(1);
	QVERIFY(!listen->isChecked());
	listen->click();
	QCOMPARE(dj.plugged(1), 0);
	QCOMPARE(dj.plugged(0), 1);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A plug in a window's tile (project.md sec 3f): a window and a deck view
 * with headphones, each on the wire. The window finds the deck view's
 * listener and shows its tile's socket; clicked, the headphones hear the
 * tile's 440 Hz, which the window plays to its own output; paused there,
 * they fall silent; the socket clicked again, the plug is out.
 */
void embed_test::a_listener_plugs_into_a_windows_tile() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir runtime, captures;
	qputenv("SNURRA_RUNTIME_DIR", runtime.path().toLocal8Bit());
	auto no_runtime = qScopeGuard([] { qunsetenv("SNURRA_RUNTIME_DIR"); });
	snurra_dj dj;
	dj.show();
	QVERIFY(dj.listen());
	QCOMPARE(dj.add_listener(QStringLiteral("capture:") + captures.path()), 0);
	snurra_node window;
	QVERIFY(window.listen());
	snurra_tile_state state;
	state.source = QStringLiteral("tone:440");
	state.duration_us = 60000000;
	state.controls = true;
	state.playing = true;
	state.sampled_at_us = snurra_clock_us();
	snurra_tile *tile = window.add_tile(state);
	window.show();
	QToolButton *socket = nullptr;
	for (QToolButton *button : tile->findChildren<QToolButton *>())
		if (button->accessibleName() == QLatin1String("Listen here")) socket = button;
	QVERIFY(socket);
	QTRY_VERIFY_WITH_TIMEOUT(socket->isVisible(), 4000);
	socket->click();
	const QString capture = QDir(captures.path()).filePath(QStringLiteral("%1.capture").arg(QCoreApplication::applicationPid()));
	auto heard = [&capture](double &hz, double &rms) {
		QFile file(capture);
		if (!file.open(QIODevice::ReadOnly)) return false;
		const QByteArray all = file.readAll();
		std::vector<float> left;
		for (qsizetype at = 0; at + 12 <= all.size();) {
			int32_t frames = 0;
			std::memcpy(&frames, all.constData() + at + 8, 4);
			const qsizetype size = 12 + qsizetype(frames) * 8;
			if (at + size > all.size()) break;
			const float *samples = reinterpret_cast<const float *>(all.constData() + at + 12);
			for (int i = 0; i < frames; ++i) left.push_back(samples[2 * i]);
			at += size;
		}
		const size_t span = 12000;
		if (left.size() < span) return false;
		int crossings = 0;
		double sum = 0;
		for (size_t i = left.size() - span; i < left.size(); ++i) {
			sum += double(left[i]) * left[i];
			if (i > left.size() - span && (left[i - 1] < 0) != (left[i] < 0)) ++crossings;
		}
		rms = std::sqrt(sum / double(span));
		hz = crossings / 2.0 / (double(span) / 48000);
		return true;
	};
	double hz = 0, rms = 0;
	QTRY_VERIFY_WITH_TIMEOUT(heard(hz, rms) && rms > 0.1 && qAbs(hz - 440) < 20, 3000);
	tile->set_playing(false);
	QTRY_VERIFY_WITH_TIMEOUT(heard(hz, rms) && rms < 1e-4, 3000);
	socket->click();
	QTRY_COMPARE_WITH_TIMEOUT(dj.plugged(0), -1, 2000);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A deck started by hand (project.md sec 3f, step 5): two tones of 6 s,
 * the second to come in at 5 s, crossing the first by 1 s, and cued on
 * deck B until the conductor starts it a lead before. Started by hand at
 * 3 s, it comes in then and plays from its start; folded, the player has
 * it there -- crossing the first by some 3 s, not 1.
 */
void embed_test::a_deck_started_by_hand_is_where_its_track_comes_in() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir runtime;
	qputenv("SNURRA_RUNTIME_DIR", runtime.path().toLocal8Bit());
	auto no_runtime = qScopeGuard([] { qunsetenv("SNURRA_RUNTIME_DIR"); });
	snurra_dj dj;
	dj.show();
	QVERIFY(dj.listen());
	/* Handed players kept whole until unfolded here: the machinery
	 * underneath, with no Unfold on screen (sec 3f, 2026-11-24). */
	dj.set_unfold_on_arrival(false);
	snurra_wire::message offer;
	offer.type = snurra_wire::OFFER;
	offer.token = QStringLiteral("by hand");
	offer.deck = 0;
	const qint64 now = snurra_clock_us();
	for (int i = 0; i < 2; ++i) {
		snurra_tile_state tone;
		tone.source = QStringLiteral("tone:%1").arg(330 + 110 * i);
		tone.duration_us = 6000000;
		tone.column = i;
		tone.overlap_us = i == 1 ? 1000000 : -1;
		tone.playing = i == 0;
		tone.sampled_at_us = now;
		offer.states << tone;
	}
	{
		QLocalSocket giver;
		giver.connectToServer(dj.socket_path());
		QVERIFY(giver.waitForConnected(2000));
		giver.write(snurra_wire::encode(offer));
		giver.flush();
		QTest::qWait(100);
	}
	QTRY_COMPARE_WITH_TIMEOUT(dj.loaded(0), QStringLiteral("2 tracks"), 3000);
	QElapsedTimer since;
	since.start();
	QVERIFY(dj.unfold(0));
	QVERIFY(!dj.start_now(0));   /* deck A's track has started already */
	QTest::qWait(int(std::max<qint64>(0, 3000 - since.elapsed())));
	QWidget *place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"));
	snurra_tile *b = place->findChild<snurra_tile *>();
	QVERIFY(b && !b->playing());
	/* Where the player stands: deck A's track began with it. */
	snurra_tile *a = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(a && a->playing());
	const qint64 player_at = a->state().position_now(snurra_clock_us());
	QVERIFY(dj.start_now(1));
	QVERIFY(!dj.start_now(1));   /* in now: nothing cued there */
	QTest::qWait(500);
	QVERIFY(b->playing());
	QVERIFY2(qAbs(b->state().position_us - 450000) < 250000, qPrintable(QStringLiteral("B at %1 us").arg(b->state().position_us)));
	QVERIFY(dj.fold());
	QWidget *a_place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
	QTest::qWait(300);
	snurra_tile *folded = a_place->findChild<snurra_tile *>();
	QVERIFY(folded && folded->state().player.size() == 2);
	const qint64 overlap = folded->state().player[1].overlap_us;
	/* Brought in a latency and 50 ms from the asking. */
	const qint64 meant = 6000000 - (player_at + 60000);
	QVERIFY2(qAbs(overlap - meant) < 250000, qPrintable(QStringLiteral("crossing %1 us, meant about %2").arg(overlap).arg(meant)));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * Moves on the decks written back (project.md sec 3f, step 5): a player
 * of two unfolded, deck A's fader held and pulled from 100 to 50 while it
 * plays. Let go, the ride is A's track's envelope -- ending at half --
 * and the fader is back at 100, so the automation plays the move.
 */
void embed_test::a_fader_ridden_is_written_into_the_track() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir runtime;
	qputenv("SNURRA_RUNTIME_DIR", runtime.path().toLocal8Bit());
	auto no_runtime = qScopeGuard([] { qunsetenv("SNURRA_RUNTIME_DIR"); });
	snurra_dj dj;
	dj.resize(900, 600);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QVERIFY(dj.listen());
	/* Handed players kept whole until unfolded here: the machinery
	 * underneath, with no Unfold on screen (sec 3f, 2026-11-24). */
	dj.set_unfold_on_arrival(false);
	snurra_wire::message offer;
	offer.type = snurra_wire::OFFER;
	offer.token = QStringLiteral("ride");
	offer.deck = 0;
	const qint64 now = snurra_clock_us();
	for (int i = 0; i < 2; ++i) {
		snurra_tile_state tone;
		tone.source = QStringLiteral("tone:%1").arg(330 + 110 * i);
		tone.duration_us = 6000000;
		tone.column = i;
		tone.playing = i == 0;
		tone.sampled_at_us = now;
		offer.states << tone;
	}
	{
		QLocalSocket giver;
		giver.connectToServer(dj.socket_path());
		QVERIFY(giver.waitForConnected(2000));
		giver.write(snurra_wire::encode(offer));
		giver.flush();
		QTest::qWait(100);
	}
	QTRY_COMPARE_WITH_TIMEOUT(dj.loaded(0), QStringLiteral("2 tracks"), 3000);
	QVERIFY(dj.unfold(0));
	/* After the tile that held the player has gone, which it does in the
	 * event loop: found before, it is the one found. */
	QTest::qWait(300);
	QWidget *place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
	snurra_tile *tile = place->findChild<snurra_tile *>();
	QVERIFY(tile && tile->playing());
	QCOMPARE(dj.loaded(0), QStringLiteral("tone:330"));
	QSlider *level = nullptr;
	for (QSlider *slider : place->findChildren<QSlider *>())
		if (slider->accessibleName() == QLatin1String("Level")) level = slider;
	QVERIFY(level);
	emit level->sliderPressed();
	for (int value = 100; value >= 50; value -= 5) {
		level->setValue(value);
		QTest::qWait(60);
	}
	QTest::qWait(100);
	emit level->sliderReleased();
	const QList<QPair<qint64, float>> envelope = tile->state().envelope;
	QVERIFY2(envelope.size() >= 4, qPrintable(QString::number(envelope.size())));
	QVERIFY2(envelope.size() <= snurra_deck::ENVELOPE_POINTS, qPrintable(QString::number(envelope.size())));
	/* The ride's last point at half, then back to what was there. */
	QVERIFY2(qAbs(envelope.at(envelope.size() - 2).second - 0.5f) < 0.06f, qPrintable(QString::number(envelope.at(envelope.size() - 2).second)));
	QCOMPARE(envelope.last().second, 1.0f);
	QCOMPARE(tile->level(), 100);
	for (int i = 1; i < envelope.size(); ++i) QVERIFY(envelope[i].first > envelope[i - 1].first);

	/* Folded back: deck A holds the player again, as edited -- the ride
	 * in its first track's envelope -- where it stood, and B is empty. */
	/* A move of the EQ by hand on the conducted deck is the track's too. */
	tile->set_eq(-6, 0, SNURRA_EQ_KILL);
	const qint64 before = tile->state().position_us;
	/* No Fold on screen since 2026-11-24 ("Into a window" gathers it
	 * back and hands it over); the call stays. */
	QVERIFY(dj.fold());
	QCOMPARE(dj.loaded(0), QStringLiteral("2 tracks"));
	QVERIFY(dj.loaded(1).isEmpty());
	QTest::qWait(300);
	snurra_tile *folded = place->findChild<snurra_tile *>();
	QVERIFY(folded && folded->playing());
	QCOMPARE(int(folded->state().player.size()), 2);
	QCOMPARE(folded->state().player[0].envelope, envelope);
	QCOMPARE(folded->state().player[0].eq.part_db(0), -6.0f);
	QCOMPARE(folded->state().player[0].eq.part_db(2), SNURRA_EQ_KILL);
	QVERIFY2(folded->state().position_us > before && folded->state().position_us < before + 1500000,
	         qPrintable(QStringLiteral("folded at %1 us, was at %2").arg(folded->state().position_us).arg(before)));
	QVERIFY(!dj.fold());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A player unfolded across the decks (project.md sec 3f, step 4): a train
 * of three tones, 3 s each crossing over 1 s, handed onto deck A whole
 * over the wire, then unfolded. Its tracks take decks A, B, A: the first
 * plays on A, the second waits cued on B and comes in at 2 s fading in
 * while A fades out, and once A's track has ended the third is cued there
 * and comes in at 4 s. A hand on B's fader takes B from the automation --
 * no fade on it while held -- and gives it back when let go.
 */
/*
 * Both views at once, a first step (sec 3f: "both show the one
 * timeline"): a player unfolded on the decks shows above them as its
 * timeline -- three tracks on two channels, the one sounding filled, the
 * playhead moving -- and folded back, the strip goes.
 */
void embed_test::the_decks_show_the_player_they_play() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir runtime;
	qputenv("SNURRA_RUNTIME_DIR", runtime.path().toLocal8Bit());
	auto no_runtime = qScopeGuard([] { qunsetenv("SNURRA_RUNTIME_DIR"); });
	snurra_dj dj;
	dj.resize(900, 600);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QVERIFY(dj.listen());
	/* Handed players kept whole until unfolded here: the machinery
	 * underneath, with no Unfold on screen (sec 3f, 2026-11-24). */
	dj.set_unfold_on_arrival(false);
	QWidget *view = dj.findChild<QWidget *>(QStringLiteral("snurra-set-view"));
	QVERIFY(view && !view->isVisible());
	snurra_wire::message offer;
	offer.type = snurra_wire::OFFER;
	offer.token = QStringLiteral("shown");
	offer.deck = 0;
	const qint64 now = snurra_clock_us();
	for (int i = 0; i < 3; ++i) {
		snurra_tile_state tone;
		tone.source = QStringLiteral("tone:%1").arg(220 + 110 * i);
		tone.duration_us = 3000000;
		tone.column = i;
		tone.overlap_us = i > 0 ? 1000000 : -1;
		tone.playing = i == 0;
		tone.sampled_at_us = now;
		offer.states << tone;
	}
	{
		QLocalSocket giver;
		giver.connectToServer(dj.socket_path());
		QVERIFY(giver.waitForConnected(2000));
		giver.write(snurra_wire::encode(offer));
		giver.flush();
		QTest::qWait(100);
	}
	QTRY_COMPARE_WITH_TIMEOUT(dj.loaded(0), QStringLiteral("3 tracks"), 3000);
	QVERIFY(!view->isVisible());
	QVERIFY(dj.unfold(0));
	QTRY_VERIFY_WITH_TIMEOUT(view->isVisible(), 2000);
	view->repaint();
	QCOMPARE(view->property("tracks").toInt(), 3);
	QVERIFY(view->height() >= 2 * view->fontMetrics().height());   /* two channels */
	const double first = view->property("now_x").toDouble();
	QTest::qWait(600);
	view->repaint();
	QVERIFY2(view->property("now_x").toDouble() > first, "the playhead stood still");
	/* Pressed near its end, the player goes there: the playhead drawn
	 * where it was pressed. */
	const int near_end = view->width() * 9 / 10;
	QTest::mouseClick(view, Qt::LeftButton, Qt::NoModifier, QPoint(near_end, 4));
	view->repaint();
	QVERIFY2(std::abs(view->property("now_x").toDouble() - near_end) < view->width() / 20.0,
	         qPrintable(QStringLiteral("playhead at %1, pressed at %2").arg(view->property("now_x").toDouble()).arg(near_end)));
	QVERIFY(dj.fold());
	QVERIFY(!view->isVisible());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * Both views open at once (sec 3f): a window following the player the
 * decks play holds its tracks as tiles, silent and in step with the
 * decks; an EQ turned on a deck shows on that track's tile, and one
 * turned in the window on the deck; a crossing moved in the window is the
 * decks'; a seek in the window moves the decks; folded, the window goes.
 */
void embed_test::a_window_follows_the_player_on_the_decks() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir runtime;
	qputenv("SNURRA_RUNTIME_DIR", runtime.path().toLocal8Bit());
	auto no_runtime = qScopeGuard([] { qunsetenv("SNURRA_RUNTIME_DIR"); });
	snurra_dj dj;
	dj.resize(900, 600);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QVERIFY(dj.listen());
	/* Handed players kept whole until unfolded here: the machinery
	 * underneath, with no Unfold on screen (sec 3f, 2026-11-24). */
	dj.set_unfold_on_arrival(false);
	snurra_wire::message offer;
	offer.type = snurra_wire::OFFER;
	offer.token = QStringLiteral("followed");
	offer.deck = 0;
	const qint64 now = snurra_clock_us();
	/* Long enough that the last track comes only by the seek. */
	for (int i = 0; i < 3; ++i) {
		snurra_tile_state tone;
		tone.source = QStringLiteral("tone:%1").arg(220 + 110 * i);
		tone.duration_us = 10000000;
		tone.column = i;
		tone.overlap_us = i > 0 ? 1000000 : -1;
		tone.playing = i == 0;
		tone.sampled_at_us = now;
		offer.states << tone;
	}
	{
		QLocalSocket giver;
		giver.connectToServer(dj.socket_path());
		QVERIFY(giver.waitForConnected(2000));
		giver.write(snurra_wire::encode(offer));
		giver.flush();
		QTest::qWait(100);
	}
	QTRY_COMPARE_WITH_TIMEOUT(dj.loaded(0), QStringLiteral("3 tracks"), 3000);
	QVERIFY(dj.unfold(0));
	/* "In a window too" off the screen: one player or its decks, not
	 * both (sec 3f, 2026-11-24); following stays underneath. */
	QWidget *also = dj.findChild<QWidget *>(QStringLiteral("snurra-set-window"));
	QTest::qWait(300);
	QVERIFY(also && !also->isVisible());

	snurra_node node;
	node.set_stays_open(true);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	node.follow(dj.socket_path());
	QTRY_COMPARE_WITH_TIMEOUT(node.tile_count(), 3, 3000);
	/* The way back (2026-11-25): the window in the background, the decks'
	 * "player" brings it forward. */
	/* Quiet while nothing of it is seen (the holder, 2026-11-25: "stop
	 * redrawing the player if it's behind the decks window or
	 * minimized"): its tiles draw nothing minimized, and again when
	 * brought back. */
	snurra_tile *shown = node.findChild<snurra_tile *>();
	QVERIFY(shown && !shown->quiet());
	node.showMinimized();
	QTRY_VERIFY_WITH_TIMEOUT(node.windowState() & Qt::WindowMinimized, 2000);
	QTRY_VERIFY_WITH_TIMEOUT(shown->quiet(), 2000);
	QToolButton *player = dj.findChild<QToolButton *>(QStringLiteral("snurra-player-view"));
	QVERIFY(player && player->isVisible());
	QTest::qWait(300);   /* asked to follow at least once */
	player->click();
	QTRY_VERIFY_WITH_TIMEOUT(!(node.windowState() & Qt::WindowMinimized), 2000);
	QTRY_VERIFY_WITH_TIMEOUT(!shown->quiet(), 2000);
	/* Behind the decks: they in front, wholly over it. */
	node.setGeometry(QRect(dj.geometry().topLeft() + QPoint(40, 40), QSize(300, 200)));
	dj.activateWindow();
	QTRY_VERIFY_WITH_TIMEOUT(dj.isActiveWindow(), 2000);
	QTRY_VERIFY_WITH_TIMEOUT(shown->quiet(), 3000);
	node.activateWindow();
	QTRY_VERIFY_WITH_TIMEOUT(!shown->quiet(), 3000);
	auto window_tile = [&](const QString &source) -> snurra_tile * {
		for (snurra_tile *tile : node.findChildren<snurra_tile *>())
			if (tile->isVisible() && tile->state().source == source) return tile;
		return nullptr;
	};
	auto deck_tile = [&](const QString &source) -> snurra_tile * {
		for (snurra_tile *tile : dj.findChildren<snurra_tile *>())
			if (tile->isVisible() && tile->state().source == source) return tile;
		return nullptr;
	};
	const QString first = QStringLiteral("tone:220"), last = QStringLiteral("tone:440");
	QTRY_VERIFY_WITH_TIMEOUT(window_tile(first) && window_tile(first)->playing(), 2000);
	/* Its tracks are the decks': no menu to remove one or take it into a
	 * window of its own (which would sound it twice), no "decks". */
	QWidget *to_decks = node.findChild<QWidget *>(QStringLiteral("snurra-bar-decks"));
	QVERIFY(to_decks && !to_decks->isVisible());
	bool menu_shown = false;
	QTimer::singleShot(200, [&menu_shown] {
		if (QWidget *menu = QApplication::activePopupWidget()) {
			menu_shown = true;
			menu->close();
		}
	});
	const QPoint over = window_tile(first)->geometry().center();
	QContextMenuEvent asked(QContextMenuEvent::Mouse, over, node.mapToGlobal(over));
	QCoreApplication::sendEvent(&node, &asked);
	QTest::qWait(300);
	QVERIFY2(!menu_shown, "a following window offered its tracks' menu");
	for (snurra_tile *tile : node.findChildren<snurra_tile *>()) QCOMPARE(tile->deck()->mix(), 0.0f);

	/* The deck's EQ, turned there, on the window's tile. */
	QTRY_VERIFY_WITH_TIMEOUT(deck_tile(first), 2000);
	snurra_eq eq = deck_tile(first)->state().eq;
	eq.set_part(0, -12);
	deck_tile(first)->set_eq(eq);
	QTRY_COMPARE_WITH_TIMEOUT(window_tile(first)->state().eq.part_db(0), -12.0f, 2000);

	/* And back (live both ways): the treble turned in the window is on
	 * the deck, the bass the deck's hand turned kept there. */
	snurra_eq mine = window_tile(first)->state().eq;
	mine.set_part(2, 4);
	window_tile(first)->set_eq(mine);
	QTRY_COMPARE_WITH_TIMEOUT(deck_tile(first)->state().eq.part_db(2), 4.0f, 2000);
	QCOMPARE(deck_tile(first)->state().eq.part_db(0), -12.0f);
	/* A crossing moved in the window is the decks' player's. */
	auto told = [&]() -> QList<snurra_tile_state> {
		QLocalSocket asking;
		asking.connectToServer(dj.socket_path());
		if (!asking.waitForConnected(1000)) return {};
		snurra_wire::message follow;
		follow.type = snurra_wire::FOLLOW;
		asking.write(snurra_wire::encode(follow));
		asking.flush();
		QByteArray buffer;
		QElapsedTimer waited;
		waited.start();
		while (waited.elapsed() < 1000) {
			QCoreApplication::processEvents();
			asking.waitForReadyRead(20);
			buffer += asking.readAll();
			const QList<snurra_wire::message> got = snurra_wire::decode(buffer);
			if (!got.isEmpty()) return got.first().states;
		}
		return {};
	};
	/* A level set in the window moves the deck's fader; the fader pulled
	 * on the deck is a ride in the window's envelope, its level kept. */
	window_tile(first)->set_level(60);
	QTRY_COMPARE_WITH_TIMEOUT(deck_tile(first)->level(), 60, 2000);
	QTest::qWait(300);
	QCOMPARE(told().at(0).level, 60);
	QVERIFY(told().at(0).envelope.isEmpty());
	deck_tile(first)->set_level(30);
	QTRY_VERIFY_WITH_TIMEOUT(!window_tile(first)->state().envelope.isEmpty(), 2000);
	QVERIFY2(std::abs(window_tile(first)->state().envelope.last().second - 0.5f) < 0.02f,
	         qPrintable(QString::number(window_tile(first)->state().envelope.last().second)));
	QCOMPARE(window_tile(first)->level(), 60);
	deck_tile(first)->set_level(60);
	window_tile(QStringLiteral("tone:330"))->set_overlap_us(3000000);
	QTRY_VERIFY_WITH_TIMEOUT(told().size() == 3 && told().at(1).overlap_us == 3000000, 3000);
	QCOMPARE(window_tile(QStringLiteral("tone:330"))->state().overlap_us, qint64(3000000));

	/* The window's seek, into the last track: the decks play it, and the
	 * window with them. */
	snurra_tile *third = window_tile(last);
	QVERIFY(third);
	emit third->seek_requested(third, 1000000);
	QTRY_VERIFY_WITH_TIMEOUT(deck_tile(last) && deck_tile(last)->playing(), 3000);
	QTRY_VERIFY_WITH_TIMEOUT(window_tile(last) && window_tile(last)->playing(), 3000);
	QVERIFY(!window_tile(first)->playing());

	/* A second window following, closed by the hand: it stops asking,
	 * so it can end -- not hidden and polling on. */
	snurra_node closed;
	closed.set_stays_open(true);
	closed.show();
	QVERIFY(QTest::qWaitForWindowExposed(&closed));
	closed.follow(dj.socket_path());
	QTRY_COMPARE_WITH_TIMEOUT(closed.tile_count(), 3, 3000);
	QTest::keyClick(&closed, Qt::Key_Escape);
	QCOMPARE(closed.tile_count(), 0);
	QVERIFY2(!closed.follows_decks(), "a following window closed by the hand followed on");

	/* A tune loaded by hand on a deck ends the decks' player: the window
	 * stays, its tracks its own again -- paused, heard, its decks button
	 * back -- not closed (the holder, 2026-12-12). ("Into a window", which
	 * gives the player to another window, still ends it: handover_test.) */
	QTemporaryDir tunes;
	QFile wav(tunes.filePath(QStringLiteral("by-hand.wav")));
	QVERIFY(wav.open(QIODevice::WriteOnly));
	wav.write(make_wav(48000));
	wav.close();
	snurra_media by_hand;
	by_hand.path = wav.fileName();
	QVERIFY(dj.load(1, by_hand));
	QTRY_VERIFY_WITH_TIMEOUT(!node.follows_decks(), 3000);
	QTest::qWait(300);
	QVERIFY(node.isVisible());
	QCOMPARE(node.tile_count(), 3);
	for (snurra_tile *tile : node.findChildren<snurra_tile *>()) {
		QVERIFY(!tile->playing());
		QCOMPARE(tile->deck()->mix(), 1.0f);
	}
	QVERIFY(bar_offers(node, QStringLiteral("snurra-bar-decks")));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A player of two lanes opened onto the decks (sec 3b, "A strip at each
 * lane's left"; sec 3f): its lane muted there is silent on its deck, the
 * deck's mix holding it apart from the deck's fader, which the rides
 * read; unmuted in the window following the decks, it sounds there.
 */
void embed_test::the_decks_take_the_lanes_strips_of_the_player_they_play() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir runtime;
	qputenv("SNURRA_RUNTIME_DIR", runtime.path().toLocal8Bit());
	auto no_runtime = qScopeGuard([] { qunsetenv("SNURRA_RUNTIME_DIR"); });
	snurra_dj dj;
	dj.resize(900, 600);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QVERIFY(dj.listen());
	dj.set_unfold_on_arrival(false);
	snurra_wire::message offer;
	offer.type = snurra_wire::OFFER;
	offer.token = QStringLiteral("lanes");
	offer.deck = 0;
	const qint64 now = snurra_clock_us();
	for (int i = 0; i < 2; ++i) {
		snurra_tile_state tone;
		tone.source = QStringLiteral("tone:%1").arg(220 + 110 * i);
		tone.duration_us = 10000000;
		tone.row = i;
		tone.playing = true;
		tone.sampled_at_us = now;
		tone.lane_muted = i == 1;
		tone.lane_pan = i == 0 ? -60 : 0;   /* the first lane to the left */
		offer.states << tone;
	}
	{
		QLocalSocket giver;
		giver.connectToServer(dj.socket_path());
		QVERIFY(giver.waitForConnected(2000));
		giver.write(snurra_wire::encode(offer));
		giver.flush();
		QTest::qWait(100);
	}
	QTRY_COMPARE_WITH_TIMEOUT(dj.loaded(0), QStringLiteral("2 tracks"), 3000);
	QVERIFY(dj.unfold(0));
	auto deck_tile = [&](const QString &source) -> snurra_tile * {
		for (snurra_tile *tile : dj.findChildren<snurra_tile *>())
			if (tile->isVisible() && tile->state().source == source) return tile;
		return nullptr;
	};
	const QString heard = QStringLiteral("tone:220"), muted = QStringLiteral("tone:330");
	QTRY_VERIFY_WITH_TIMEOUT(deck_tile(heard) && deck_tile(muted), 3000);
	QTRY_VERIFY_WITH_TIMEOUT(deck_tile(heard)->playing() && deck_tile(muted)->playing(), 3000);
	QCOMPARE(deck_tile(muted)->deck()->mix(), 0.0f);
	QVERIFY(deck_tile(heard)->deck()->mix() > 0.5f);
	/* The first lane panned left in the player: so on its deck. */
	QTRY_COMPARE_WITH_TIMEOUT(deck_tile(heard)->deck()->pan(), -0.6f, 3000);
	QCOMPARE(deck_tile(muted)->deck()->pan(), 0.0f);
	/* Its fader where the track's level has it: no hand on it to read. */
	QCOMPARE(deck_tile(muted)->level(), 100);
	QTRY_VERIFY_WITH_TIMEOUT(deck_tile(heard)->deck()->heard_gain() > 0.5f, 3000);
	QCOMPARE(deck_tile(muted)->deck()->heard_gain(), 0.0f);

	snurra_node node;
	node.set_stays_open(true);
	node.resize(700, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	node.follow(dj.socket_path());
	QTRY_COMPARE_WITH_TIMEOUT(node.tile_count(), 2, 3000);
	QTRY_COMPARE_WITH_TIMEOUT(lane_strips(&node).size(), 2, 3000);
	QToolButton *mute = lane_strips(&node).at(1)->findChild<QToolButton *>(QStringLiteral("snurra-lane-mute"));
	QVERIFY(mute && mute->isChecked());
	QTest::qWait(300);   /* asked to follow at least once */
	QTest::mouseClick(mute, Qt::LeftButton);
	QVERIFY(!mute->isChecked());
	QTRY_VERIFY_WITH_TIMEOUT(deck_tile(muted) && deck_tile(muted)->deck()->mix() > 0.5f, 3000);
	QTRY_VERIFY_WITH_TIMEOUT(deck_tile(muted)->deck()->heard_gain() > 0.5f, 3000);
	QCOMPARE(deck_tile(muted)->level(), 100);
	/* And soloed there, the other lane is left out on its deck. */
	QToolButton *solo = lane_strips(&node).at(1)->findChild<QToolButton *>(QStringLiteral("snurra-lane-solo"));
	QVERIFY(solo);
	QTest::mouseClick(solo, Qt::LeftButton);
	QTRY_COMPARE_WITH_TIMEOUT(deck_tile(heard)->deck()->mix(), 0.0f, 3000);
	QVERIFY(deck_tile(muted)->deck()->mix() > 0.5f);
	/* Panned right there, the second lane's deck is too. */
	QDial *pan = lane_strips(&node).at(1)->findChild<QDial *>(QStringLiteral("snurra-lane-pan"));
	QVERIFY(pan);
	pan->setValue(50);
	QTRY_COMPARE_WITH_TIMEOUT(deck_tile(muted)->deck()->pan(), 0.5f, 3000);
	QCOMPARE(deck_tile(heard)->deck()->pan(), -0.6f);
	/* The window itself stays silent: the decks are heard. */
	for (snurra_tile *tile : node.findChildren<snurra_tile *>()) QCOMPARE(tile->deck()->mix(), 0.0f);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

void embed_test::a_player_unfolds_across_the_decks() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir runtime;
	qputenv("SNURRA_RUNTIME_DIR", runtime.path().toLocal8Bit());
	auto no_runtime = qScopeGuard([] { qunsetenv("SNURRA_RUNTIME_DIR"); });
	snurra_dj dj;
	dj.resize(900, 600);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QVERIFY(dj.listen());
	/* Handed players kept whole until unfolded here: the machinery
	 * underneath, with no Unfold on screen (sec 3f, 2026-11-24). */
	dj.set_unfold_on_arrival(false);

	snurra_wire::message offer;
	offer.type = snurra_wire::OFFER;
	offer.token = QStringLiteral("unfold");
	offer.deck = 0;
	const qint64 now = snurra_clock_us();
	for (int i = 0; i < 3; ++i) {
		snurra_tile_state tone;
		tone.source = QStringLiteral("tone:%1").arg(220 + 110 * i);
		tone.duration_us = 3000000;
		tone.column = i;
		tone.overlap_us = i > 0 ? 1000000 : -1;
		tone.playing = i == 0;
		tone.sampled_at_us = now;
		offer.states << tone;
	}
	{
		/* Handed over and gone: the deck view fades it in on its own. */
		QLocalSocket giver;
		giver.connectToServer(dj.socket_path());
		QVERIFY(giver.waitForConnected(2000));
		giver.write(snurra_wire::encode(offer));
		giver.flush();
		QTest::qWait(100);
	}
	QTRY_COMPARE_WITH_TIMEOUT(dj.loaded(0), QStringLiteral("3 tracks"), 3000);
	/* No Unfold on screen (one player or its decks, sec 3f, 2026-11-24);
	 * the call underneath does it. */
	for (QToolButton *button : dj.findChildren<QToolButton *>())
		QVERIFY2(!(button->accessibleName() == QLatin1String("Unfold across the decks") && button->isVisible()), "an Unfold on screen");
	QElapsedTimer since;
	since.start();
	QVERIFY(dj.unfold(0));
	QCOMPARE(dj.loaded(0), QStringLiteral("tone:220"));
	QCOMPARE(dj.loaded(1), QStringLiteral("tone:330"));

	auto tile_of = [&dj](int deck) {
		const QString name = deck == 0 ? QStringLiteral("snurra-deck-a") : QStringLiteral("snurra-deck-b");
		QWidget *place = dj.findChild<QWidget *>(name);
		return place ? place->findChild<snurra_tile *>() : nullptr;
	};
	QVERIFY(tile_of(0)->playing());
	QVERIFY(!tile_of(1)->playing());
	/* At about 2.5 s: B in, half a second into its track, faded in; A on
	 * its way out. */
	QTest::qWait(int(std::max<qint64>(0, 2500 - since.elapsed())));
	QVERIFY(tile_of(1)->playing());
	QVERIFY2(qAbs(tile_of(1)->state().position_us - 500000) < 250000,
	         qPrintable(QStringLiteral("B at %1 us").arg(tile_of(1)->state().position_us)));
	QCOMPARE(tile_of(1)->deck()->fade_from(), 0.0f);
	QCOMPARE(tile_of(0)->deck()->fade_to(), 0.0f);
	/* And seen: each conducted deck's meter shows what is heard of it --
	 * B part of the way in, A part of the way out. */
	auto meter = [](snurra_tile *tile) {
		for (QProgressBar *bar : tile->window()->findChildren<QProgressBar *>())
			if (bar->accessibleName() == QLatin1String("Heard") && tile->isAncestorOf(bar) && bar->isVisible()) return bar->value();
		return -1;
	};
	QVERIFY2(meter(tile_of(1)) > 5 && meter(tile_of(1)) < 95, qPrintable(QStringLiteral("B heard at %1").arg(meter(tile_of(1)))));
	QVERIFY2(meter(tile_of(0)) > 5 && meter(tile_of(0)) < 95, qPrintable(QStringLiteral("A heard at %1").arg(meter(tile_of(0)))));

	/* A hand on B's fader: no automation while held, back when let go. */
	QSlider *level = nullptr;
	for (QSlider *slider : tile_of(1)->window()->findChildren<QSlider *>())
		if (slider->accessibleName() == QLatin1String("Level") && tile_of(1)->isAncestorOf(slider)) level = slider;
	if (!level)
		for (QSlider *slider : dj.findChildren<QSlider *>())
			if (slider->accessibleName() == QLatin1String("Level") && dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"))->isAncestorOf(slider))
				level = slider;
	QVERIFY(level);
	emit level->sliderPressed();
	QCOMPARE(tile_of(1)->deck()->fade_from(), 1.0f);
	QCOMPARE(tile_of(1)->deck()->fade_to(), 1.0f);
	emit level->sliderReleased();
	QVERIFY(tile_of(1)->deck()->fade_from() == 0.0f || tile_of(1)->deck()->fade_to() == 0.0f);

	/* A's track over at 3 s: the third cued there, in at 4 s -- started a
	 * lead ahead on the shared clock, as a train's next is, so standing
	 * at its first frame until then, half a second in at 4.5 s. */
	QTRY_COMPARE_WITH_TIMEOUT(dj.loaded(0), QStringLiteral("tone:440"), 2000);
	QVERIFY2(since.elapsed() < 3900, qPrintable(QString::number(since.elapsed())));
	QTest::qWait(int(std::max<qint64>(0, 3700 - since.elapsed())));
	QVERIFY2(tile_of(0)->state().position_us < 100000,
	         qPrintable(QStringLiteral("the third at %1 us at 3.7 s").arg(tile_of(0)->state().position_us)));
	QTest::qWait(int(std::max<qint64>(0, 4500 - since.elapsed())));
	QVERIFY2(qAbs(tile_of(0)->state().position_us - 500000) < 250000,
	         qPrintable(QStringLiteral("the third at %1 us at 4.5 s").arg(tile_of(0)->state().position_us)));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The DJ player (embed.h 3, the holder's simplified Traktor): two decks
 * and a browser. Loaded by a call, by a double-click in the browser --
 * onto the deck that is empty -- and by a drop on a deck; the crossfader
 * sends A alone, both at equal power, or B alone; sync puts one deck's
 * beat on the other's; a tune let go over nothing opens no player.
 */
/*
 * A folder chosen while the one before is still being listed: only the
 * new one's tunes. The first scan's pieces, handed over before it was
 * stopped and still queued, showed beside them (seen under load in
 * the_dj_player_loads_two_decks_and_crosses_them, 5 for 3).
 */
void embed_test::a_folder_chosen_while_another_lists_shows_only_its_own() {
	QTemporaryDir first, second;
	for (const QString &name : { QStringLiteral("a.wav"), QStringLiteral("b.wav") }) {
		QFile file(first.filePath(name));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(4800));
	}
	for (const QString &name : { QStringLiteral("c.wav"), QStringLiteral("d.wav"), QStringLiteral("e.wav") }) {
		QFile file(second.filePath(name));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(4800));
	}
	snurra_library library;
	library.set_folder(first.path());
	/* The first scan done and its list queued, not yet taken. */
	QThread::msleep(300);
	library.set_folder(second.path());
	QTRY_COMPARE_WITH_TIMEOUT(library.shown().size(), 3, 5000);
	QTest::qWait(300);
	QCOMPARE(library.shown().size(), 3);
	for (const QString &path : library.shown()) QVERIFY2(path.startsWith(second.path()), qPrintable(path));
}

void embed_test::the_dj_player_loads_two_decks_and_crosses_them() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	QStringList paths;
	for (const QString &name : { QStringLiteral("one.wav"), QStringLiteral("two.wav"), QStringLiteral("three.wav") }) {
		QFile file(dir.filePath(name));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000 * 4));
		paths << file.fileName();
	}
	snurra_dj dj;
	dj.set_browser_folder(dir.path());
	dj.resize(900, 600);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QVERIFY(dj.loaded(0).isEmpty() && dj.loaded(1).isEmpty());
	snurra_media media;
	media.path = paths[0];
	QVERIFY(dj.load(0, media));
	QCOMPARE(dj.loaded(0), QStringLiteral("one"));
	QVERIFY(!dj.load(2, media));

	snurra_library *browser = dj.findChild<snurra_library *>();
	QVERIFY(browser);
	QTRY_COMPARE_WITH_TIMEOUT(browser->shown().size(), 3, 5000);
	QTreeView *list = browser->findChild<QTreeView *>();
	const int row = int(browser->shown().indexOf(paths[2]));
	list->scrollTo(list->model()->index(row, 0));   /* the list may be two rows high */
	const QRect at = list->visualRect(list->model()->index(row, 0));
	QTest::mouseClick(list->viewport(), Qt::LeftButton, {}, at.center());
	QTest::mouseDClick(list->viewport(), Qt::LeftButton, {}, at.center());
	QCOMPARE(dj.loaded(1), QStringLiteral("three"));

	/* Dropped on deck A: in place of what it had. */
	QWidget *deck_a = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
	QVERIFY(deck_a);
	std::unique_ptr<QMimeData> mime(snurra_library::mime_for({ paths[1] }));
	const QPoint middle = deck_a->rect().center();
	QDragEnterEvent enter(middle, Qt::CopyAction, mime.get(), Qt::LeftButton, {});
	QCoreApplication::sendEvent(deck_a, &enter);
	QVERIFY(enter.isAccepted());
	QDropEvent drop(QPointF(middle), Qt::CopyAction, mime.get(), Qt::LeftButton, {});
	QCoreApplication::sendEvent(deck_a, &drop);
	QCOMPARE(dj.loaded(0), QStringLiteral("two"));

	/* The deck's tile shown: one replaced goes at the next turn of the loop. */
	auto shown_on = [](QWidget *deck) {
		for (snurra_tile *tile : deck->findChildren<snurra_tile *>())
			if (tile->isVisible()) return tile;
		return static_cast<snurra_tile *>(nullptr);
	};
	snurra_tile *a = shown_on(deck_a);
	snurra_tile *b = shown_on(dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b")));
	QCOMPARE(a->state().source, paths[1]);
	QVERIFY(a && b);
	/* With both decks in, it still fits a phone's portrait, 412 wide:
	 * each deck half of it, every control in its row. */
	qInfo("least width with two decks: %d", dj.minimumSizeHint().width());
	/* And at that width every button of a deck has the room it asks for:
	 * the key's three beside the tempo clipped their words (seen in this
	 * test, 2026-11-13: "in key" 28 wide of 47). */
	dj.resize(412, 915);
	QTest::qWait(50);
	a->set_beats(snurra_beat_grid{ 24000, 0, 10, 48000 });   /* the jumps' widest words, "4 bars" */
	QTest::qWait(50);
	/* The browser there gives the name half or more (it had 38 of 370:
	 * Folder hidden, Artist narrowed); wide, Folder is back. */
	QHeaderView *columns = list->header();
	qInfo("browser at 412: %d wide, Name %d, Artist %d", list->viewport()->width(), columns->sectionSize(0), columns->sectionSize(1));
	QVERIFY2(columns->sectionSize(0) * 2 >= list->viewport()->width(), qPrintable(QString::number(columns->sectionSize(0))));
	QVERIFY(columns->isSectionHidden(4));
	for (QToolButton *button : deck_a->findChildren<QToolButton *>())
		if (button->isVisibleTo(&dj) && button->objectName().startsWith(QLatin1String("snurra-"))) {
			/* The jumps make do with a shorter face where they must: that
			 * face whole, then. */
			const bool jump = button->objectName() == QLatin1String("snurra-back") || button->objectName() == QLatin1String("snurra-forward");
			auto wanted = [button, jump] { return jump ? button->fontMetrics().horizontalAdvance(button->text()) + button->iconSize().width() : button->sizeHint().width(); };
			/* A word just changed has its room at the layout after it:
			 * asked between the two, one run in seven said "loop 55 wide
			 * of 64" (2026-12-16). */
			QVERIFY2(QTest::qWaitFor([&] { return button->width() >= wanted(); }, 2000),
			         qPrintable(QStringLiteral("%1 %2 wide of %3").arg(button->objectName()).arg(button->width()).arg(wanted())));
		}
	/* The browser's buttons too, and the search keeps room to type in. */
	for (QPushButton *button : browser->findChildren<QPushButton *>())
		if (button->isVisibleTo(&dj))
			QVERIFY2(button->width() >= button->sizeHint().width(),
			         qPrintable(QStringLiteral("%1 %2 wide of %3").arg(button->text()).arg(button->width()).arg(button->sizeHint().width())));
	QLineEdit *search = browser->findChild<QLineEdit *>();
	qInfo("browser at 412: search %d wide", search->width());
	QVERIFY2(search->width() >= 80, qPrintable(QString::number(search->width())));
	/* A fold's cover screen, 317 wide: the crates go into "more" rather
	 * than leave the search "Sear..." (seen 2026-12-12). */
	dj.resize(317, 892);
	browser->setMaximumWidth(307);   /* as a phone's layout has it: this one's decks are wider */
	QTest::qWait(50);
	qInfo("browser at 317: search %d wide", search->width());
	QVERIFY2(search->width() >= 80, qPrintable(QString::number(search->width())));
	QPushButton *crates = browser->findChild<QPushButton *>(QStringLiteral("snurra-crates"));
	QVERIFY(crates && crates->isHidden());
	QMenu *more = browser->findChild<QPushButton *>(QStringLiteral("snurra-library-more"))->menu();
	emit more->aboutToShow();
	bool crates_offered = false;
	for (QAction *action : more->actions()) crates_offered = crates_offered || action->objectName() == QLatin1String("snurra-crates-line");
	QVERIFY(crates_offered);
	browser->setMaximumWidth(QWIDGETSIZE_MAX);
	dj.resize(1366, 600);
	QTest::qWait(50);
	/* At a 1366 x 768 laptop's width (900 until 2026-12-14, when the
	 * mixer's EQ became two knobs across and the decks narrower there
	 * folded their effects onto a second line): low enough under its
	 * panel and the
	 * window's title, where the desktop's fonts ask some 50 more than
	 * here: it asked 678 here, 726 there, the list then at three rows
	 * and the waveforms 48 a deck. */
	/* Once laid out at this width: just widened from 412, the decks'
	 * taller wrapping there can still be what the layout holds. */
	QTRY_VERIFY2_WITH_TIMEOUT(dj.minimumSizeHint().height() <= 655, qPrintable(QString::number(dj.minimumSizeHint().height())), 3000);
	QVERIFY(!columns->isSectionHidden(4));
	/* Auto DJ after the views' three, not between them. */
	{
		QWidget *tree = browser->findChild<QWidget *>(QStringLiteral("snurra-view-tree"));
		QPushButton *automatic = nullptr;
		for (QPushButton *one : browser->findChildren<QPushButton *>())
			if (one->text() == QLatin1String("Auto DJ")) automatic = one;
		QVERIFY(tree && tree->isVisible() && automatic && automatic->isVisible());
		QVERIFY2(automatic->x() > tree->x(), qPrintable(QStringLiteral("Auto DJ at %1, Tree at %2").arg(automatic->x()).arg(tree->x())));
	}
	QVERIFY2(dj.minimumSizeHint().width() <= 412, qPrintable(QString::number(dj.minimumSizeHint().width())));
	/* And its buttons' words whole there but for their edges: what has no
	 * room folded into "more", each still there by its name. */
	dj.resize(412, 892);
	QTest::qWait(50);
	QWidget *button_slot = dj.findChild<QWidget *>(QStringLiteral("snurra-slot-buttons"));
	QToolButton *folded = button_slot->findChild<QToolButton *>(QStringLiteral("snurra-buttons-more"));
	QVERIFY(folded);
	QTRY_VERIFY(folded->isVisible());
	for (QToolButton *button : button_slot->findChildren<QToolButton *>())
		if (button->isVisible())
			QVERIFY2(button->width() >= button->fontMetrics().horizontalAdvance(button->text()),
			         qPrintable(QStringLiteral("%1 %2 wide").arg(button->text()).arg(button->width())));
#ifdef CONFIG_SNURRA_FOLLOWERS
	{
		QToolButton *bass = button_slot->findChild<QToolButton *>(QStringLiteral("snurra-followers-toggle"));
		QVERIFY(bass && !bass->isVisible());
		QTimer::singleShot(300, this, [] {
			QMenu *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
			QAction *found = nullptr;
			if (menu)
				for (QAction *action : menu->actions())
					if (action->objectName() == QLatin1String("snurra-followers-toggle")) found = action;
			if (found) found->trigger();
			if (menu) menu->close();
		});
		folded->click();
		QTRY_VERIFY(bass->isChecked());
		QTRY_VERIFY(dj.findChild<QWidget *>(QStringLiteral("snurra-followers-window"))->isVisible());
		bass->click();
	}
#endif
	dj.resize(900, 600);
	dj.set_crossfader(-1);
	QCOMPARE(a->deck()->mix(), 1.0f);
	QVERIFY(b->deck()->mix() < 1e-6f);
	dj.set_crossfader(0);
	/* Each deck as loud in the middle as at its own end (#stretch-sound). */
	QCOMPARE(a->deck()->mix(), 1.0f);
	QCOMPARE(b->deck()->mix(), 1.0f);
	dj.set_crossfader(1);
	QVERIFY(a->deck()->mix() < 1e-6f);
	QCOMPARE(b->deck()->mix(), 1.0f);

	/* Sync: B's 126 onto A's 120, from either deck's button. */
	a->set_beats(snurra_beat_grid{ 24000, 0, 10, 48000 });
	b->set_beats(snurra_beat_grid{ 48000 * 60.0 / 126, 0, 10, 48000 });
	QToolButton *sync = nullptr;
	for (QToolButton *button : b->findChildren<QToolButton *>())
		if (button->text() == QLatin1String("sync")) sync = button;
	QVERIFY(sync && sync->isEnabled());
	sync->click();
	QVERIFY2(qAbs(b->tempo() - 120.0f / 126) < 1e-3f, qPrintable(QString::number(b->tempo())));

	/* Let go over nothing: no new player. */
	browser->dragged_out({ paths[0] }, false, QPoint(-10000, -10000));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A text file, a picture or a cue sheet dragged from a file manager is no
 * tune: a deck refuses it as it comes over and keeps what it has, and of
 * several it takes the first that is one (the holder, 2026-12-24: drags
 * "that should be refused"; in Xvfb a text file took deck B's place with
 * "snurra cannot play this").
 */
void embed_test::a_file_that_is_no_tune_dropped_on_a_deck_is_refused() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	QStringList paths;
	for (const char *name : { "one.wav", "two.wav", "notes.txt", "cover.jpg", "album.cue" }) {
		QFile file(dir.filePath(QLatin1String(name)));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(QByteArray(name).endsWith(".wav") ? make_wav(48000) : QByteArray("not sound\n"));
		paths << file.fileName();
	}
	snurra_dj dj;
	dj.resize(900, 600);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = paths[0];
	QVERIFY(dj.load(0, media));
	QWidget *deck_a = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
	QVERIFY(deck_a);
	for (int i = 2; i < 5; ++i) {
		QMimeData mime;
		mime.setUrls({ QUrl::fromLocalFile(paths[i]) });
		QVERIFY2(!snurra_drop_offers(&mime), qPrintable(paths[i]));
		QVERIFY2(snurra_dropped(&mime).isEmpty(), qPrintable(paths[i]));
		QCOMPARE(dropped_as(deck_a, deck_a->rect().center(), &mime), Qt::IgnoreAction);
		QCOMPARE(dj.loaded(0), QStringLiteral("one"));
	}
	QMimeData both;
	both.setUrls({ QUrl::fromLocalFile(paths[2]), QUrl::fromLocalFile(paths[1]) });
	QCOMPARE(snurra_dropped(&both), QStringList{ paths[1] });
	QVERIFY(dropped_as(deck_a, deck_a->rect().center(), &both) != Qt::IgnoreAction);
	QCOMPARE(dj.loaded(0), QStringLiteral("two"));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A playlist holds files: a link from a browser dropped on one is refused
 * as it comes over, and of a drop of both only the file goes in. Taken, it
 * was written as a path under the folder snurra ran in -- "https:" a
 * folder name -- and never listed (Xvfb, 2026-12-24).
 */
void embed_test::a_link_dropped_on_a_playlist_is_refused() {
	QTemporaryDir dir;
	const QString tune = dir.filePath(QStringLiteral("one.wav"));
	{
		QFile file(tune);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(4800));
	}
	const QString name = QStringLiteral("links refused"), file = snurra_library::crate_file(name);
	const auto gone = qScopeGuard([file] {
		QFile::remove(file);
		QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
		kept.remove(QStringLiteral("library/folder"));
		kept.remove(QStringLiteral("library/before_crate"));
	});
	snurra_library library(dir.path());
	library.resize(600, 400);
	library.show();
	QVERIFY(QTest::qWaitForWindowExposed(&library));
	QVERIFY(library.add_to_crate(name, {}));
	library.set_folder(file);
	QTRY_VERIFY(!library.loading());
	QTreeView *list = qobject_cast<QTreeView *>(library.list());
	const QString link = QStringLiteral("https://www.youtube.com/watch?v=dQw4w9WgXcQ");
	QMimeData text;
	text.setText(link);
	QCOMPARE(dropped_as(list->viewport(), QPoint(5, 5), &text), Qt::IgnoreAction);
	QCOMPARE(snurra_playlist(file), QStringList());
	QMimeData both;
	both.setUrls({ QUrl(link), QUrl::fromLocalFile(tune) });
	QVERIFY(dropped_as(list->viewport(), QPoint(5, 5), &both) != Qt::IgnoreAction);
	QCOMPARE(snurra_playlist(file), QStringList{ tune });
}

/*
 * A file manager that proposes a move -- Shift held, or its default --
 * and is answered "moved" may delete the file it gave (XDND's move): a
 * deck and a playlist answer "copied", whatever is proposed. Both took the
 * proposed action, and in Xvfb a drag offering copy or move came back a
 * move.
 */
void embed_test::a_file_dropped_on_a_deck_or_playlist_is_copied_not_moved() {
	QTemporaryDir dir;
	const QString tune = dir.filePath(QStringLiteral("one.wav"));
	{
		QFile file(tune);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000));
	}
	QMimeData mime;
	mime.setUrls({ QUrl::fromLocalFile(tune) });
	/* With Shift held a move is what is proposed, as a file manager does. */
	const Qt::DropActions either = Qt::MoveAction | Qt::CopyAction;
	QCOMPARE(QDropEvent(QPointF(5, 5), either, &mime, Qt::LeftButton, Qt::ShiftModifier).proposedAction(), Qt::MoveAction);
	const QString name = QStringLiteral("copied not moved"), file = snurra_library::crate_file(name);
	const auto gone = qScopeGuard([file] {
		QFile::remove(file);
		QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
		kept.remove(QStringLiteral("library/folder"));
		kept.remove(QStringLiteral("library/before_crate"));
	});
	{
		snurra_library library(dir.path());
		library.resize(600, 400);
		library.show();
		QVERIFY(QTest::qWaitForWindowExposed(&library));
		QVERIFY(library.add_to_crate(name, {}));
		library.set_folder(file);
		QTRY_VERIFY(!library.loading());
		QWidget *list = library.list();
		QCOMPARE(dropped_as(qobject_cast<QTreeView *>(list)->viewport(), QPoint(5, 5), &mime, either, Qt::ShiftModifier), Qt::CopyAction);
		QCOMPARE(snurra_playlist(file), QStringList{ tune });
	}
#ifdef CONFIG_SNURRA_DJ
	snurra_dj dj;
	dj.resize(900, 600);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QWidget *deck_a = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
	QCOMPARE(dropped_as(deck_a, deck_a->rect().center(), &mime, either, Qt::ShiftModifier), Qt::CopyAction);
	QCOMPARE(dj.loaded(0), QStringLiteral("one"));
#endif
}

/*
 * The same for a player's window (2026-12-24): files proposed as a move
 * are taken as a copy, as a lane by the lower end and a track replaced
 * on a tile alike; and one of the window's own tiles dragged within it is
 * still taken as proposed, a move -- it is handed over, not copied.
 */
void embed_test::a_file_dropped_on_a_player_window_is_copied_not_moved() {
	QTemporaryDir dir;
	const QString tune = dir.filePath(QStringLiteral("one.wav")), other = dir.filePath(QStringLiteral("two.wav"));
	for (const QString &path : { tune, other }) {
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000));
	}
	const Qt::DropActions either = Qt::MoveAction | Qt::CopyAction;
	snurra_node node;
	QVERIFY(node.listen());
	snurra_tile *a = node.add_tile(placed(QStringLiteral("a"), 0, 0));
	node.resize(500, 200);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QMimeData mime;
	mime.setUrls({ QUrl::fromLocalFile(tune) });
	QCOMPARE(dropped_as(&node, QPoint(a->geometry().center().x(), node.height() - 3), &mime, either, Qt::ShiftModifier), Qt::CopyAction);
	QTRY_COMPARE_WITH_TIMEOUT(node.tile_count(), 2, 3000);
	QMimeData on_a;
	on_a.setUrls({ QUrl::fromLocalFile(other) });
	QTest::qWait(200);
	QCOMPARE(dropped_as(&node, a->geometry().center(), &on_a, either, Qt::ShiftModifier), Qt::CopyAction);
	QVERIFY(QFileInfo::exists(tune) && QFileInfo::exists(other));
	/* Its own tile, within it: a move, as proposed. */
	QMimeData own;
	own.setData(QLatin1String(snurra_wire::TILE_MIME), (node.socket_path() + QStringLiteral("\n0")).toUtf8());
	QTest::qWait(200);
	snurra_tile *first = node.findChildren<snurra_tile *>().first();
	QCOMPARE(dropped_as(&node, first->geometry().center(), &own, either, Qt::ShiftModifier), Qt::MoveAction);
}

/*
 * A window's tile dragged onto a deck is asked of its window over the
 * wire; a deck view not on it (listen() not called, or failed) refuses the
 * drag, as it can ask nothing. It took it, and the window was told its
 * tile was taken while nothing came.
 */
void embed_test::a_tile_dragged_to_decks_off_the_wire_is_refused() {
#ifdef CONFIG_SNURRA_DJ
	snurra_dj dj;
	dj.resize(900, 600);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QWidget *deck_a = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
	QMimeData mime;
	mime.setData(QLatin1String(snurra_wire::TILE_MIME), QByteArrayLiteral("/nowhere/a-window\n0"));
	QCOMPARE(dropped_as(deck_a, deck_a->rect().center(), &mime, Qt::MoveAction), Qt::IgnoreAction);
	QVERIFY(dj.listen());
	QCOMPARE(dropped_as(deck_a, deck_a->rect().center(), &mime, Qt::MoveAction), Qt::MoveAction);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * Refused is not let go over nothing: a tile's drag that a deck view off
 * the wire refused ended with nothing taking it, and the tile was torn out
 * of its window into one of its own at the pointer, on the decks. Over a
 * window of snurra's it stays; over nothing it is pulled out, as before.
 */
void embed_test::a_tiles_drag_refused_over_the_decks_leaves_it_where_it_was() {
#ifdef CONFIG_SNURRA_DJ
	snurra_node node;
	node.add_tile(placed(QStringLiteral("a"), 0, 0));
	node.add_tile(placed(QStringLiteral("b"), 1, 0));
	node.move(0, 0);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	snurra_dj dj;
	dj.resize(300, 250);
	dj.move(450, 300);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QWidget *deck_a = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
	QVERIFY(deck_a && deck_a->isVisible());
	const QPoint on_deck = deck_a->mapToGlobal(deck_a->rect().center());
	QVERIFY2(!node.drag_tears_out(nullptr, on_deck), qPrintable(QStringLiteral("torn out over the deck at %1,%2").arg(on_deck.x()).arg(on_deck.y())));
	QVERIFY(!node.drag_tears_out(nullptr, node.mapToGlobal(node.rect().center())));
	/* Over nothing: out. */
	const QPoint nowhere(dj.frameGeometry().right() + 20, 5);
	QVERIFY2(!QApplication::widgetAt(nowhere), "a window where nothing should be");
	QVERIFY(node.drag_tears_out(nullptr, nowhere));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A set dropped on a deck that plays is opened as "load" opens it, a
 * player on that deck, the other playing on: no tune to cut to, it was
 * handed to the cut's search for a next part, which said it could not be
 * played and left the deck as it was.
 */
void embed_test::a_set_dropped_on_a_playing_deck_opens_as_loaded() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	std::vector<snurra_tile_state> states;
	QStringList paths;
	for (int i = 0; i < 2; ++i) {
		paths << dir.filePath(QStringLiteral("%1.wav").arg(i));
		QFile file(paths.last());
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000 * 8));
		snurra_tile_state state;
		state.source = paths.last();
		state.duration_us = 8000000;
		state.row = i;
		states.push_back(state);
	}
	const QString set = dir.filePath(QStringLiteral("evening.snurraset"));
	QVERIFY(snurra_write_set(set, states, snurra_master_settings{}, nullptr));
	snurra_dj dj;
	dj.resize(1200, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = paths[0];
	QVERIFY(dj.load(0, media));
	QWidget *deck_a = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
	snurra_tile *one = deck_a->findChild<snurra_tile *>();
	QVERIFY(one);
	one->set_playing(true);
	QSignalSpy failed(&dj, &snurra_dj::failed);
	QMimeData mime;
	mime.setUrls({ QUrl::fromLocalFile(set) });
	QVERIFY(dropped_as(deck_a, deck_a->rect().center(), &mime) != Qt::IgnoreAction);
	for (QMessageBox *box : dj.findChildren<QMessageBox *>()) box->close();
	QTRY_VERIFY_WITH_TIMEOUT([&] {
		for (snurra_tile *tile : deck_a->findChildren<snurra_tile *>())
			if (tile != one && tile->state().player.size() == 2) return true;
		return false;
	}(), 5000);
	QCOMPARE(failed.count(), 0);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The cue, a DJ's (the holder's simplified Traktor): paused at 2 s, the
 * cue button sets it there; played on, the button goes back to 2 s and
 * stops; a handover keeps it.
 */
void embed_test::the_cue_is_set_paused_and_returned_to_playing() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	QFile file(dir.filePath(QStringLiteral("cue.wav")));
	QVERIFY(file.open(QIODevice::WriteOnly));
	file.write(make_wav_of(48000 * 20, [](int) { return 1000; }));
	file.close();
	snurra_dj dj;
	snurra_media media;
	media.path = file.fileName();
	QVERIFY(dj.load(0, media));
	dj.show();
	snurra_tile *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(deck);
	QTRY_COMPARE_WITH_TIMEOUT(deck->state().duration_us, qint64(20000000), 3000);
	QToolButton *cue = deck->findChild<QToolButton *>(QStringLiteral("snurra-cue"));
	QVERIFY(cue);
	QCOMPARE(deck->cue_us(), qint64(-1));
	deck->seek_by(2000000);
	QTRY_VERIFY_WITH_TIMEOUT(qAbs(deck->state().position_us - 2000000) < 20000, 2000);
	cue->click();
	QVERIFY2(qAbs(deck->cue_us() - 2000000) < 20000, qPrintable(QString::number(deck->cue_us())));
	deck->set_playing(true);
	QTest::qWait(700);
	QVERIFY(deck->state().position_us > 2400000);
	cue->click();
	QVERIFY2(!deck->playing(), "the cue did not stop it");
	QTRY_VERIFY_WITH_TIMEOUT(qAbs(deck->state().position_us - deck->cue_us()) < 20000, 2000);

#ifdef CONFIG_SNURRA_EQ_LINE
	/* The EQ's dials: the low one down to the kill, a step short of it
	 * -22 dB, kept by a handover, put back by a double-click. */
	QWidget *eq = deck->findChild<QWidget *>(QStringLiteral("snurra-eq"));
	QVERIFY(eq);
	/* The EQ line: a band pulled to the bottom is killed, to the top
	 * +6 dB; one stroke from the low band's bottom across to the high
	 * band's middle draws all three, the mid taking the height it was
	 * crossed at. */
	const int w = eq->width(), h = eq->height();
	auto at = [w, h](int band, int step) {   /* -12 the bottom, 12 the top */
		return QPoint(int((band + 0.5) * w / 3), int(std::lround(2.5 + (12 - step) / 24.0 * (h - 5))));
	};
	auto move_to = [eq](QPoint to) {
		QMouseEvent moved(QEvent::MouseMove, to, eq->mapToGlobal(to), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
		QCoreApplication::sendEvent(eq, &moved);
	};
	QCOMPARE(deck->state().eq.part_db(0), 0.0f);
	QTest::mousePress(eq, Qt::LeftButton, Qt::NoModifier, at(0, 12));
	QCOMPARE(deck->state().eq.part_db(0), 6.0f);
	QCOMPARE(deck->state().eq.part_db(1), 0.0f);   /* the others untouched */
	move_to(at(0, -12));
	QCOMPARE(deck->state().eq.part_db(0), SNURRA_EQ_KILL);
	move_to(at(2, 0));   /* across the mid, at the middle */
	QCOMPARE(deck->state().eq.part_db(1), 0.0f);
	QCOMPARE(deck->state().eq.part_db(2), 0.0f);
	move_to(at(2, -6));
	QCOMPARE(deck->state().eq.part_db(2), -12.0f);
	QTest::mouseRelease(eq, Qt::LeftButton, Qt::NoModifier, at(2, -6));
	move_to(at(2, 12));   /* not held: nothing */
	QCOMPARE(deck->state().eq.part_db(2), -12.0f);
	/* A stroke skips no band: low to high in one move, the mid too. */
	QTest::mousePress(eq, Qt::LeftButton, Qt::NoModifier, at(0, 6));
	move_to(at(2, 6));
	QCOMPARE(deck->state().eq.part_db(1), 3.0f);
	QCOMPARE(deck->state().eq.part_db(2), 3.0f);
	QTest::mouseRelease(eq, Qt::LeftButton, Qt::NoModifier, at(2, 6));
	/* Drawn band by band, each keeps its own height: low down, mid
	 * flat, high up -- moving on into the next does not take the last
	 * with it. */
	QTest::mousePress(eq, Qt::LeftButton, Qt::NoModifier, at(0, -4));
	move_to(at(1, 0));
	move_to(at(2, 4));
	QTest::mouseRelease(eq, Qt::LeftButton, Qt::NoModifier, at(2, 4));
	QCOMPARE(deck->state().eq.part_db(0), -8.0f);
	QCOMPARE(deck->state().eq.part_db(1), 0.0f);
	QCOMPARE(deck->state().eq.part_db(2), 2.0f);
	deck->set_eq(3, 3, 3);
	QTest::mouseDClick(eq, Qt::LeftButton, Qt::NoModifier, at(1, 6));
	QCOMPARE(deck->state().eq.part_db(1), 0.0f);
	QCOMPARE(deck->state().eq.part_db(0), 3.0f);
	QTest::mousePress(eq, Qt::LeftButton, Qt::NoModifier, at(0, -12));
	QTest::mouseRelease(eq, Qt::LeftButton, Qt::NoModifier, at(0, -12));
	QCOMPARE(deck->state().eq.part_db(0), SNURRA_EQ_KILL);
	/* And a step short of the bottom is -22 dB. */
	deck->set_eq(-22, 0, 0);
	QCOMPARE(deck->state().eq.part_db(0), -22.0f);
	deck->set_eq(SNURRA_EQ_KILL, 3, 3);

	QByteArray bytes;
	QDataStream out(&bytes, QIODevice::WriteOnly);
	out << deck->state();
	snurra_tile_state back;
	QDataStream in(bytes);
	in >> back;
	QCOMPARE(back.cue_us, deck->cue_us());
	QCOMPARE(back.eq.part_db(0), SNURRA_EQ_KILL);
	QTest::mouseDClick(eq, Qt::LeftButton, Qt::NoModifier, at(0, 0));
	QCOMPARE(deck->state().eq.part_db(0), 0.0f);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
#endif
}

/*
 * The EQ line split (project.md sec 4, The EQ): five bands set on the
 * tile, the sub killed, are drawn as the isolator does them -- the line
 * at the bottom under the sub, on the middle at 1 kHz, and partway down
 * on the slope at 125 Hz where they cross and just below it, not a step; a press sets the
 * band under it alone; a double-click on a split joins the two bands
 * there, the lower's height taken; the menu splits it into twelve; and a
 * slope drawn inside one band splits it.
 */
void embed_test::the_eq_line_draws_its_slopes_and_splits() {
#ifdef CONFIG_SNURRA_EQ_LINE
#ifdef CONFIG_SNURRA_DJ
	snurra_dj dj;
	snurra_media media;
	media.path = QStringLiteral("tone:440");
	QVERIFY(dj.load(0, media));
	dj.resize(900, 600);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_tile *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(deck);
	/* Beside the mixer the drawn EQ is opened by hand (2026-11-25). */
	deck->set_eq_open(true);
	QTest::qWait(50);
	QWidget *line = deck->findChild<QWidget *>(QStringLiteral("snurra-eq"));
	QVERIFY(line && line->width() > 100);
	snurra_eq five;
	five.set_layout(snurra_eq::FIVE);
	five.set_band(0, SNURRA_EQ_KILL);
	five.set_band(4, -6.0f);   /* above 8 kHz: not flat beside 4 to 8, so kept apart */
	deck->set_eq(five);
	QCOMPARE(deck->state().eq.bands(), 5);
	const int w = line->width(), h = line->height();
	auto x_of = [w](double hz) { return int(std::lround(snurra_eq_fraction_of(hz) * w)); };
	/* Where the line is drawn in a column: the rows in the highlight's
	 * colour, averaged; -1 for none. */
	const QImage drawn = line->grab().toImage();
	const QColor ink = line->palette().color(QPalette::Highlight);
	auto row_at = [&](int x) {
		double rows = 0;
		int found = 0;
		const qreal ratio = drawn.devicePixelRatio();
		for (int y = 0; y < drawn.height(); ++y) {
			const QColor at = drawn.pixelColor(int(x * ratio), y);
			if (std::abs(at.red() - ink.red()) + std::abs(at.green() - ink.green()) + std::abs(at.blue() - ink.blue()) < 60) {
				rows += y / ratio;
				++found;
			}
		}
		return found ? rows / found : -1.0;
	};
	const double sub = row_at(x_of(45)), crossing = row_at(x_of(125)), flat = row_at(x_of(1000));
	qInfo("the line at 45 Hz row %.1f, at 125 Hz %.1f, at 1 kHz %.1f, of %d", sub, crossing, flat, h);
	QVERIFY2(sub > h * 0.85, "the killed sub not drawn at the bottom");
	QVERIFY2(std::abs(flat - h / 2.0) < h * 0.1, "the flat band not drawn on the middle");
	QVERIFY2(crossing > flat + h * 0.05 && crossing < sub - h * 0.05, "no slope where the bands cross");
	/* Inside the sub, a sixth of an octave from its split: a step would
	 * be at the bottom already, the crossover's slope is not yet. */
	const double near = row_at(x_of(105));
	qInfo("at 105 Hz row %.1f", near);
	QVERIFY2(near < sub - h * 0.1, "drawn as a step, not the crossover's slope");

	/* A press at the top of the band from 125 to 250 Hz: that band +6
	 * dB, the sub still killed, the mid still flat. */
	QTest::mousePress(line, Qt::LeftButton, Qt::NoModifier, QPoint(x_of(175), 3));
	QTest::mouseRelease(line, Qt::LeftButton, Qt::NoModifier, QPoint(x_of(175), 3));
	QCOMPARE(deck->state().eq.band_level(1), 6.0f);
	QCOMPARE(deck->state().eq.band_level(0), SNURRA_EQ_KILL);
	QCOMPARE(deck->state().eq.band_level(2), 0.0f);
	/* Hovered, it says which band and how loud. */
	QHelpEvent hovered(QEvent::ToolTip, QPoint(x_of(175), h / 2), line->mapToGlobal(QPoint(x_of(175), h / 2)));
	QCoreApplication::sendEvent(line, &hovered);
	QVERIFY2(tip_shown().startsWith(QStringLiteral("125 Hz to 250 Hz: +6.0 dB")), qPrintable(tip_shown()));
	QHelpEvent below(QEvent::ToolTip, QPoint(x_of(45), h / 2), line->mapToGlobal(QPoint(x_of(45), h / 2)));
	QCoreApplication::sendEvent(line, &below);
	QVERIFY2(tip_shown().startsWith(QStringLiteral("below 125 Hz: killed")), qPrintable(tip_shown()));
	QToolTip::hideText();
	/* Joined at 125 Hz: four bands, the joined one killed as the sub was. */
	QTest::mouseDClick(line, Qt::LeftButton, Qt::NoModifier, QPoint(x_of(125), h / 2));
	QCOMPARE(deck->state().eq.bands(), 4);
	QCOMPARE(deck->state().eq.band_level(0), SNURRA_EQ_KILL);
	QCOMPARE(deck->state().eq.level(3), SNURRA_EQ_KILL);   /* up to 250 Hz */
	/* The parts' own splits are not joined: at 250 Hz, still four. */
	QTest::mouseDClick(line, Qt::LeftButton, Qt::NoModifier, QPoint(x_of(250), h / 2));
	QCOMPARE(deck->state().eq.bands(), 4);
	/* The menu: twelve bands. */
	QTimer::singleShot(200, [] {
		QMenu *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
		if (!menu) return;
		for (QAction *action : menu->actions())
			if (action->text().startsWith(QLatin1String("12"))) action->trigger();
		menu->close();
	});
	QContextMenuEvent asked(QContextMenuEvent::Mouse, QPoint(w / 2, h / 2), line->mapToGlobal(QPoint(w / 2, h / 2)));
	QCoreApplication::sendEvent(line, &asked);
	QCOMPARE(deck->state().eq.bands(), 12);
	QCOMPARE(deck->state().eq.level(0), SNURRA_EQ_KILL);   /* each band its middle's height */

	/* Drawn into more bands: three, and a stroke inside the mid from
	 * 400 Hz on the middle to 2.5 kHz at +4 dB splits it at 1 kHz, each
	 * half as drawn; on inside the upper half, from 1.2 kHz at +4 to 3.5
	 * kHz at -8, it splits again at 2 kHz. Pulled straight up, a band
	 * does not split. */
	deck->set_eq(snurra_eq{});
	QCOMPARE(deck->state().eq.bands(), 3);
	auto y_of = [h](int step) { return int(std::lround(2.5 + (12 - step) / 24.0 * (h - 5))); };
	auto move_to = [line](QPoint to) {
		QMouseEvent moved(QEvent::MouseMove, to, line->mapToGlobal(to), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
		QCoreApplication::sendEvent(line, &moved);
	};
	QTest::mousePress(line, Qt::LeftButton, Qt::NoModifier, QPoint(x_of(600), y_of(0)));
	move_to(QPoint(x_of(600), y_of(8)));
	QTest::mouseRelease(line, Qt::LeftButton, Qt::NoModifier, QPoint(x_of(600), y_of(8)));
	QCOMPARE(deck->state().eq.bands(), 3);
	QCOMPARE(deck->state().eq.band_level(1), 4.0f);
	QCOMPARE(deck->state().eq.part_db(1), 4.0f);   /* three bands: the knobs */
	QTest::mousePress(line, Qt::LeftButton, Qt::NoModifier, QPoint(x_of(400), y_of(0)));
	move_to(QPoint(x_of(2500), y_of(8)));
	QCOMPARE(deck->state().eq.bands(), 4);
	QCOMPARE(deck->state().eq.band_level(1), 0.0f);   /* 250 Hz to 1 kHz */
	QCOMPARE(deck->state().eq.band_level(2), 4.0f);   /* 1 to 4 kHz */
	move_to(QPoint(x_of(1200), y_of(8)));
	move_to(QPoint(x_of(3500), y_of(-4)));
	QTest::mouseRelease(line, Qt::LeftButton, Qt::NoModifier, QPoint(x_of(3500), y_of(-4)));
	QCOMPARE(deck->state().eq.bands(), 5);
	QCOMPARE(deck->state().eq.band_level(2), 4.0f);   /* 1 to 2 kHz */
	QCOMPARE(deck->state().eq.band_level(3), -8.0f);  /* 2 to 4 kHz */
	QCOMPARE(deck->state().eq.band_level(0), 0.0f);   /* the low untouched */

	/* The mid knob -- a controller's -- moves the mid's three bands
	 * whole: killed, all three; back to 0, the shape as it was. */
	deck->set_eq(0, SNURRA_EQ_KILL, 0);
	for (int band = 1; band <= 3; ++band) QCOMPARE(deck->state().eq.band_level(band), SNURRA_EQ_KILL);
	QCOMPARE(deck->state().eq.band_level(0), 0.0f);
	deck->set_eq(0, 0, 0);
	QCOMPARE(deck->state().eq.bands(), 5);
	QCOMPARE(deck->state().eq.band_level(1), -4.0f);
	QCOMPARE(deck->state().eq.band_level(2), 0.0f);
	QCOMPARE(deck->state().eq.band_level(3), -12.0f);
	deck->set_eq(0, 2, 0);   /* up 2 dB: each band up 2 */
	QCOMPARE(deck->state().eq.band_level(1), -2.0f);
	QCOMPARE(deck->state().eq.band_level(3), -10.0f);
	deck->set_eq(0, 0, 0);

	/* Drawn back near 0 dB, neighbours join when let go: 2 to 4 kHz to
	 * 0 beside 1 to 2 kHz at 0, one band; then 250 Hz to 1 kHz to +0.5,
	 * and the mid is one band again, its knob the height. */
	QTest::mousePress(line, Qt::LeftButton, Qt::NoModifier, QPoint(x_of(3000), y_of(0)));
	QCOMPARE(deck->state().eq.bands(), 5);   /* held: not yet */
	QTest::mouseRelease(line, Qt::LeftButton, Qt::NoModifier, QPoint(x_of(3000), y_of(0)));
	QCOMPARE(deck->state().eq.bands(), 4);
	QCOMPARE(deck->state().eq.band_level(1), -4.0f);
	QTest::mousePress(line, Qt::LeftButton, Qt::NoModifier, QPoint(x_of(500), y_of(1)));
	QTest::mouseRelease(line, Qt::LeftButton, Qt::NoModifier, QPoint(x_of(500), y_of(1)));
	QCOMPARE(deck->state().eq.bands(), 3);
	QVERIFY(std::abs(deck->state().eq.part_db(1) - 0.25f) < 0.01f);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
#else
	QSKIP("built without the drawn EQ (CONFIG_SNURRA_EQ_LINE)");
#endif
}

/*
 * The decks share the width alike (project.md sec 3f): on a phone's 412
 * wide, deck A loaded beside an empty deck B gets half, not what an empty
 * deck's words leave it -- seen on the API 36 emulator, a quarter, the EQ
 * line cut off after its low band.
 */
void embed_test::decks_share_a_phones_width() {
#ifdef CONFIG_SNURRA_DJ
	snurra_dj dj;
	snurra_media media;
	media.path = QStringLiteral("tone:440");
	QVERIFY(dj.load(0, media));
	dj.resize(412, 892);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QTest::qWait(100);
	QWidget *a = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
	QWidget *b = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"));
	QVERIFY(a && b);
	qInfo("deck A %d wide, deck B %d", a->width(), b->width());
	QVERIFY2(std::abs(a->width() - b->width()) <= 2, qPrintable(QStringLiteral("A %1, B %2").arg(a->width()).arg(b->width())));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * Beat grids kept (beats.h): a 120 BPM kick analysed once is kept in the
 * cache -- this run's own, $SNURRA_CACHE -- given again at once and at
 * another rate, shown as its BPM in the library, and found again only
 * when the file changes.
 */
void embed_test::a_beat_found_once_is_kept_and_shown() {
	QTemporaryDir dir;
	const QString path = kick_file(dir, QStringLiteral("kick.wav"), 120, 0.1);
	snurra_beat_grid kept;
	QVERIFY2(!snurra_cached_beats(path, -1, 48000, kept), "a grid kept before any was found");
	auto analyse = [&path](snurra_beat_grid &grid) {
		std::atomic<bool> done{ false };
		QElapsedTimer took;
		took.start();
		snurra_beats beats(path, 48000, [&](const snurra_beat_grid &found) {
			grid = found;
			done = true;
		});
		while (!done && took.elapsed() < 20000) QTest::qWait(1);
		return took.elapsed();
	};
	snurra_beat_grid first;
	const qint64 first_ms = analyse(first);
	QVERIFY(first.valid());
	QVERIFY(snurra_cached_beats(path, -1, 48000, kept));
	QCOMPARE(kept.period, first.period);
	QCOMPARE(kept.first, first.first);
	QVERIFY(first.loudness_known && kept.loudness_known);
	QVERIFY(std::abs(kept.loudness - first.loudness) < 0.01);
	QVERIFY(std::abs(kept.peak - first.peak) < 0.001);
	/* Kept, it is what is given, not found again: a grid kept on purpose
	 * unlike the file's own comes back as it was kept. */
	snurra_beat_grid planted = first;
	planted.period = first.period * 1.5;
	snurra_cache_beats(path, -1, planted);
	snurra_beat_grid again;
	const qint64 again_ms = analyse(again);
	qInfo("found in %lld ms, then kept in %lld ms", first_ms, again_ms);
	QVERIFY2(again.period == planted.period, "the kept grid was not used");
	snurra_cache_beats(path, -1, first);
	snurra_beat_grid slower;
	QVERIFY(snurra_cached_beats(path, -1, 44100, slower));
	QVERIFY(qAbs(slower.bpm() - first.bpm()) < 1e-6);
	/* Its tempo kept by an older version of the tempo's reading -- before
	 * the dotted check, which turned 88 into 132 -- it is not given, but
	 * found again. */
	{
		QSettings ini(qEnvironmentVariable("SNURRA_CACHE") + QStringLiteral("/beats.ini"), QSettings::IniFormat);
		int aged = 0;
		for (const QString &key : ini.allKeys()) {
			QString value = ini.value(key).toString();
			const QStringList fields = value.split(QLatin1Char(' '));
			if (fields.size() > 2 && fields.at(2).startsWith(QLatin1Char('t'))) {
				QStringList older = fields;
				older[2] = QStringLiteral("t%1").arg(fields.at(2).mid(1).toInt() + 1000);
				ini.setValue(key, older.join(QLatin1Char(' ')));
				++aged;
			}
		}
		ini.sync();
		QVERIFY(aged > 0);
	}
	QVERIFY2(!snurra_cached_beats(path, -1, 48000, kept), "a grid an older analysis kept was given");
	snurra_cache_beats(path, -1, first);

	snurra_library library(dir.path());
	QTRY_VERIFY_WITH_TIMEOUT(!library.scanning(), 5000);
	QAbstractItemModel *model = library.findChild<QTreeView *>()->model();
	QTRY_COMPARE_WITH_TIMEOUT(model->index(0, 2).data().toString(), QString::number(first.bpm(), 'f', 1), 5000);

	/* Changed, the file is found again. */
	QFile file(path);
	QVERIFY(file.open(QIODevice::Append));
	file.write(QByteArray(4, '\0'));
	file.close();
	QVERIFY2(!snurra_cached_beats(path, -1, 48000, kept), "a changed file's old grid was given");
}

/*
 * A list that stands there learns what a deck finds, with nothing scanned:
 * a phone scans only when asked, and its list never showed the tempo of the
 * tune playing under it. And one set by hand on the deck, as it is set.
 */
void embed_test::what_a_deck_finds_is_shown_in_the_list_at_once() {
	QTemporaryDir dir;
	const QString path = kick_file(dir, QStringLiteral("a kick.wav"), 120, 0.1);
	snurra_library library(dir.path());
	QTRY_VERIFY_WITH_TIMEOUT(!library.scanning() && library.findChild<QTreeView *>()->model()->rowCount() == 1, 5000);
	QAbstractItemModel *model = library.findChild<QTreeView *>()->model();
	auto shown = [model] { return model->index(0, 2).data().toString(); };
	QVERIFY(shown().isEmpty());
	snurra_engine engine(QStringLiteral("null"), nullptr);
	const snurra_tile_state state = placed(path, 0, 0);
	snurra_tile tile(state, engine.add(snurra_tile::start_for(state, engine.rate())));
	QTRY_VERIFY_WITH_TIMEOUT(tile.beats().valid() && tile.beats().complete, 20000);
	QTRY_COMPARE_WITH_TIMEOUT(shown(), QString::number(tile.beats().bpm(), 'f', 1), 2000);
	tile.set_grid_by_hand(0.1, 1.0);
	QTRY_COMPARE_WITH_TIMEOUT(shown(), QStringLiteral("60.0"), 2000);
}

/*
 * The key (beats.h) in the library: a held C major chord and a bare kick.
 * Asked, the chord gets 8B C and the kick, with no key, none; sorted by
 * Key, the one with none is last whichever way.
 */
void embed_test::the_library_shows_each_tunes_key() {
	QTemporaryDir dir;
	const QString kick = kick_file(dir, QStringLiteral("a kick.wav"), 120, 0.1);
	const QString chord = dir.filePath(QStringLiteral("b chord.wav"));
	QFile file(chord);
	QVERIFY(file.open(QIODevice::WriteOnly));
	file.write(make_wav_of(48000 * 12, [](int i) {
		double v = 0;
		for (int midi : { 48, 60, 64, 67 })
			v += std::sin(2 * M_PI * 440 * std::pow(2.0, (midi - 69) / 12.0) * i / 48000.0);
		return int(5000 * v);
	}));
	file.close();
	snurra_library library(dir.path());
	QTRY_VERIFY_WITH_TIMEOUT(!library.scanning(), 5000);
	QTreeView *view = library.findChild<QTreeView *>();
	QAbstractItemModel *model = view->model();
	QCOMPARE(model->headerData(3, Qt::Horizontal).toString(), QStringLiteral("Key"));
	auto key_of = [&](const QString &path) { return model->index(int(library.shown().indexOf(path)), 3).data().toString(); };
	QLabel *status = library.findChild<QLabel *>(QStringLiteral("snurra-library-status"));
	library.findChild<QPushButton *>(QStringLiteral("snurra-find-tempos"))->click();
	/* Said as it goes and when done: a press looked like nothing (2026-12-13). */
	QVERIFY2(status->text().contains(QLatin1String("Scanning 2 tune(s) in full")), qPrintable(status->text()));
	QTRY_VERIFY_WITH_TIMEOUT(!library.finding_tempos(), 20000);
	QCOMPARE(key_of(chord), QStringLiteral("8B C"));
	QVERIFY(key_of(kick).isEmpty());
	QVERIFY2(status->text().contains(QLatin1String("of 2 tune(s)")) && status->text().startsWith(QLatin1String("A tempo or key found for 2")),
	         qPrintable(status->text()));
	view->sortByColumn(3, Qt::AscendingOrder);
	QCOMPARE(library.shown(), (QStringList{ chord, kick }));
	view->sortByColumn(3, Qt::DescendingOrder);
	QCOMPARE(library.shown(), (QStringList{ chord, kick }));
}

/*
 * The catchiness meter (beats.h) in the library: two tunes whose readings
 * are kept -- one that comes back, its hook first at 0:08, a clear beat,
 * in a key, its words sung twice (an LRC beside it); one that does not.
 * The Catchy column has each's number, sorts by it, and says the parts
 * and the hook in its tooltip; a deck playing the first goes to its hook
 * from the jump menu's "To the hook".
 */
void embed_test::the_library_shows_how_catchy_and_a_deck_jumps_to_its_hook() {
	QTemporaryDir dir;
	const QString catchy = dir.filePath(QStringLiteral("a catchy.wav"));
	const QString plain = dir.filePath(QStringLiteral("b plain.wav"));
	for (const QString &path : { catchy, plain }) {
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 20, [](int i) { return int(4000 * std::sin(2 * M_PI * 220 * i / 48000.0)); }));
	}
	{
		QFile lyrics(dir.filePath(QStringLiteral("a catchy.lrc")));
		QVERIFY(lyrics.open(QIODevice::WriteOnly));
		lyrics.write("[00:01.00]Get up, stand up\n[00:04.00]a verse\n[00:08.00]get up stand up!\n");
	}
	snurra_beat_grid comes_back{ 24000, 0, 12, 48000 };
	comes_back.key = 0;
	comes_back.key_fit = 0.9;
	comes_back.repeat = 0.8f;
	comes_back.hook = 1;
	comes_back.hook_at = 8 * 48000;
	comes_back.pulse = 12;
	snurra_beat_grid does_not{ 24000, 0, 3, 48000 };
	does_not.repeat = 0.1f;
	does_not.hook = 0;
	does_not.pulse = 3;
	does_not.key = 0;
	does_not.key_fit = 0.3;
	snurra_cache_beats(catchy, -1, comes_back);
	snurra_cache_beats(plain, -1, does_not);
	snurra_cache_voice(catchy, 0.4);
	const int high = snurra_catchiness(comes_back, 2.0 / 3, nullptr, 0.4);
	const int low = snurra_catchiness(does_not);
	QVERIFY2(high > low, qPrintable(QStringLiteral("%1 %2").arg(high).arg(low)));
	snurra_library library(dir.path());
	QTRY_VERIFY_WITH_TIMEOUT(!library.scanning(), 5000);
	QTreeView *view = library.findChild<QTreeView *>();
	QAbstractItemModel *model = view->model();
	QCOMPARE(model->headerData(5, Qt::Horizontal).toString(), QStringLiteral("Catchy"));
	auto cell = [&](const QString &path) { return model->index(int(library.shown().indexOf(path)), 5); };
	/* The first's voice known, kept: a sure number; the second's not. */
	QTRY_COMPARE_WITH_TIMEOUT(cell(catchy).data().toString(), QString::number(high), 5000);
	QCOMPARE(cell(plain).data().toString(), QString::number(low) + QLatin1Char('?'));
	QVERIFY(cell(plain).data(Qt::ToolTipRole).toString().contains(QLatin1String("separated into stems")));
	const QString said = cell(catchy).data(Qt::ToolTipRole).toString();
	QVERIFY2(said.contains(QLatin1String("its words come back 67")) && said.contains(QLatin1String("the hook first at 0:08")), qPrintable(said));
	view->sortByColumn(5, Qt::DescendingOrder);
	QCOMPARE(library.shown(), (QStringList{ catchy, plain }));
	view->sortByColumn(5, Qt::AscendingOrder);
	QCOMPARE(library.shown(), (QStringList{ plain, catchy }));
	/* A deck playing it: its hook, and the jump menu's way there. */
	snurra_engine engine(QStringLiteral("null"), nullptr);
	snurra_tile_state state = placed(catchy, 0, 0);
	state.duration_us = 20000000;   /* placed()'s four seconds would bound the seek */
	snurra_deck *deck = engine.add(snurra_tile::start_for(state, engine.rate()));
	QVERIFY(deck);
	auto tile = std::make_unique<snurra_tile>(state, deck);
	tile->resize(600, 200);
	tile->show();
	QTRY_VERIFY_WITH_TIMEOUT(tile->beats().valid() && tile->deck()->length() > 0, 10000);
	QCOMPARE(tile->hook_us(), qint64(8000000));
	tile->to_hook();
	QTRY_VERIFY2_WITH_TIMEOUT(std::abs(double(tile->frame_now()) / tile->deck()->rate() - 8) < 0.1,
	                          qPrintable(QStringLiteral("at %1 s").arg(double(tile->frame_now()) / tile->deck()->rate())), 5000);
	tile.reset();
	engine.retire(deck);
}

/*
 * The energy (#energy) as the scan kept it: an Energy column, hidden
 * until asked for, with each tune's level and, in its tooltip, its parts
 * and where it moves; sorted by it; and a smart playlist "energy:>=7"
 * keeping the one at the peak.
 */
void embed_test::the_library_shows_each_tunes_energy_and_a_smart_playlist_keeps_by_it() {
	const QString peak_list = QStringLiteral("snurra-test-peak-%1").arg(QCoreApplication::applicationPid());
	QTemporaryDir dir;
	const QString peak = dir.filePath(QStringLiteral("a peak.wav")), calm = dir.filePath(QStringLiteral("b calm.wav"));
	auto clean = qScopeGuard([&] {
		QFile::remove(snurra_library::smart_file(peak_list));
		QSettings back(QStringLiteral("snurra"), QStringLiteral("snurra"));
		back.remove(QStringLiteral("library/folder"));
		back.remove(QStringLiteral("library/before_crate"));
	});
	for (const QString &one : { peak, calm }) {
		QFile file(one);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(4 * 48000));
		file.close();
		QJsonObject energy{ { QStringLiteral("level"), one == peak ? 8 : 2 }, { QStringLiteral("loud"), 0.9 }, { QStringLiteral("busy"), 0.5 }, { QStringLiteral("strike"), 0.7 },
			            { QStringLiteral("bright"), 0.6 }, { QStringLiteral("pace"), 0.8 } };
		if (one == peak) energy.insert(QStringLiteral("parts"), QJsonArray{ QJsonArray{ 0, 5 }, QJsonArray{ 70, 8 } });
		snurra_scans scans;
		scans.insert(QStringLiteral("energy"), { SNURRA_SCAN_FULL, SNURRA_ENERGY_VERSION, QString(), energy });
		snurra_keep_scans(one, scans);
	}
	snurra_library library(dir.path());
	library.set_view(snurra_library::list_view);
	library.resize(900, 500);
	library.show();
	QTRY_VERIFY_WITH_TIMEOUT(!library.loading() && library.shown().size() == 2, 5000);
	QTreeView *view = qobject_cast<QTreeView *>(library.list());
	QVERIFY(view);
	QAbstractItemModel *model = view->model();
	QCOMPARE(model->headerData(21, Qt::Horizontal).toString(), QStringLiteral("Energy"));
	QVERIFY(view->header()->isSectionHidden(21));
	auto cell = [&](const QString &path) { return model->index(int(library.shown().indexOf(path)), 21); };
	QTRY_COMPARE_WITH_TIMEOUT(cell(peak).data().toString(), QStringLiteral("8"), 5000);
	QCOMPARE(cell(calm).data().toString(), QStringLiteral("2"));
	const QString said = cell(peak).data(Qt::ToolTipRole).toString();
	QVERIFY2(said.contains(QLatin1String("Energy 8 of 10")) && said.contains(QLatin1String("loud 90")) && said.contains(QLatin1String("5 from 0:00, 8 from 1:10")), qPrintable(said));
	view->sortByColumn(21, Qt::DescendingOrder);
	QCOMPARE(library.shown(), (QStringList{ peak, calm }));
	view->sortByColumn(21, Qt::AscendingOrder);
	QCOMPARE(library.shown(), (QStringList{ calm, peak }));
	QVERIFY(library.keep_search(peak_list, QStringLiteral("energy:>=7")));
	library.set_folder(snurra_library::smart_file(peak_list), true);
	QTRY_COMPARE(library.shown(), QStringList{ peak });
}

/*
 * What was scanned of a tune, a sign each (#scan-badges): pressed, a menu
 * that says what was found and refuses it, after which its column is empty
 * and the sign struck through; and taken back.
 */
void embed_test::a_badge_pressed_refuses_what_was_scanned_and_takes_it_back() {
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("a tune.wav"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("library/folder")); });
	QFile file(path);
	QVERIFY(file.open(QIODevice::WriteOnly));
	file.write(make_wav(4 * 48000));
	file.close();
	snurra_scans scans;
	scans.insert(QStringLiteral("energy"), { SNURRA_SCAN_FULL, SNURRA_ENERGY_VERSION, QString(), { { QStringLiteral("level"), 8 } } });
	scans.insert(QStringLiteral("lyrics"), { SNURRA_SCAN_QUICK, 2, QString(), {} });
	snurra_keep_scans(path, scans);
	snurra_library library(dir.path());
	library.set_view(snurra_library::list_view);
	library.resize(1500, 500);
	library.show();
	QTRY_VERIFY_WITH_TIMEOUT(!library.loading() && library.shown().size() == 1, 5000);
	QTreeView *view = qobject_cast<QTreeView *>(library.list());
	QVERIFY(view);
	constexpr int ENERGY = 21, SCANNED = 22;
	QAbstractItemModel *model = view->model();
	QCOMPARE(model->headerData(SCANNED, Qt::Horizontal).toString(), QStringLiteral("Scanned"));
	QVERIFY(!view->header()->isSectionHidden(SCANNED));
	QTRY_COMPARE_WITH_TIMEOUT(model->index(0, ENERGY).data().toString(), QStringLiteral("8"), 5000);
	auto state = [&](int badge) { return snurra_badge_of(snurra_badges_of(snurra_known_scans(path)), badge); };
	QCOMPARE(state(SNURRA_BADGE_ENERGY), SNURRA_BADGE_FULL);
	QCOMPARE(state(SNURRA_BADGE_LYRICS), SNURRA_BADGE_NOTHING);
	QCOMPARE(state(SNURRA_BADGE_STEMS), SNURRA_BADGE_NONE);
	/* Pressed where it is drawn, the menu's line chosen. */
	auto press = [&](const char *line, const QString &says) {
		const QRect cell = view->visualRect(model->index(0, SCANNED));
		int x = cell.left();
		QStyleOptionViewItem option;
		option.rect = cell;
		option.fontMetrics = view->fontMetrics();
		const int size = snurra_badge_delegate::size_in(option);
		while (x < cell.right() && snurra_badge_at(cell.adjusted(3, 0, 0, 0), size, QPoint(x, cell.center().y())) != SNURRA_BADGE_ENERGY) ++x;
		if (x >= cell.right()) return false;
		QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, QPoint(x + size / 2, cell.center().y()));
		QMenu *menu = nullptr;
		if (!QTest::qWaitFor([&] { return (menu = view->findChild<QMenu *>(QStringLiteral("snurra-badge-menu"))) != nullptr; }, 3000)) return false;
		const QAction *about = menu->findChild<QAction *>(QStringLiteral("snurra-badge-about"));
		QAction *chosen = menu->findChild<QAction *>(QLatin1String(line));
		if (!about || !about->text().contains(says) || !chosen || !chosen->isEnabled()) return false;
		chosen->trigger();
		menu->close();
		return QTest::qWaitFor([&] { return !view->findChild<QMenu *>(QStringLiteral("snurra-badge-menu")); }, 3000);
	};
	QVERIFY(press("snurra-badge-wrong", QStringLiteral("8 of 10")));
	QCOMPARE(state(SNURRA_BADGE_ENERGY), SNURRA_BADGE_REFUSED);
	QTRY_COMPARE_WITH_TIMEOUT(model->index(0, ENERGY).data().toString(), QString(), 5000);
	QVERIFY(press("snurra-badge-wrong", QStringLiteral("wrong")));   /* right after all */
	QCOMPARE(state(SNURRA_BADGE_ENERGY), SNURRA_BADGE_FULL);
	QTRY_COMPARE_WITH_TIMEOUT(model->index(0, ENERGY).data().toString(), QStringLiteral("8"), 5000);
}

/*
 * A track whose key moves (beats.h, key_parts): a deck says the key where
 * it is -- C before ten seconds, E after -- and matches another's by it.
 */
/*
 * A track whose sound moves (scan_steps.h, snurra_sound_parts): a deck
 * tells the year and the genre the scan heard where it is -- 1975 and
 * Disco before ten seconds, 2005 and House after -- and the whole's where
 * the scan found it one throughout.
 */
void embed_test::a_tile_says_the_year_and_genre_of_the_part_it_plays() {
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("moving.wav")), still = dir.filePath(QStringLiteral("still.wav"));
	for (const QString &one : { path, still }) {
		QFile file(one);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(20 * 48000));
		file.close();
		snurra_beat_grid grid;
		grid.rate = 48000;
		grid.period = 24000;
		grid.complete = true;
		snurra_cache_beats(one, -1, grid);
		snurra_scans scans;
		QJsonObject year{ { QStringLiteral("year"), 1990 }, { QStringLiteral("spread"), 9 } }, genre{ { QStringLiteral("genre"), QStringLiteral("Funk") }, { QStringLiteral("sure"), 0.5 } };
		if (one == path) {
			year.insert(QStringLiteral("parts"), QJsonArray{ QJsonArray{ 0, 1975, 8 }, QJsonArray{ 10, 2005, 6 } });
			genre.insert(QStringLiteral("parts"), QJsonArray{ QJsonObject{ { QStringLiteral("from"), 0 }, { QStringLiteral("genre"), QStringLiteral("Disco") } },
			                                                  QJsonObject{ { QStringLiteral("from"), 10 }, { QStringLiteral("genre"), QStringLiteral("House") } } });
		}
		scans.insert(QStringLiteral("year"), { SNURRA_SCAN_FULL, SNURRA_YEAR_VERSION, QString(), year });
		scans.insert(QStringLiteral("genre"), { SNURRA_SCAN_FULL, SNURRA_GENRE_VERSION, QString(), genre });
		snurra_keep_scans(one, scans);
	}
	snurra_node nodes[3];
	snurra_tile *tiles[3] = {};
	for (int i = 0; i < 3; ++i) {
		snurra_tile_state state;
		state.source = i == 2 ? still : path;
		state.duration_us = 20000000;
		state.position_us = i == 0 ? 2000000 : 12000000;
		state.controls = true;
		state.sampled_at_us = snurra_clock_us();
		tiles[i] = nodes[i].add_tile(state);
		QTRY_VERIFY_WITH_TIMEOUT(tiles[i]->deck()->length() > 0 && tiles[i]->sound_parts().year > 0, 5000);
	}
	QCOMPARE(tiles[0]->year_here().year, 1975);
	QCOMPARE(tiles[0]->genre_here().genre, QStringLiteral("Disco"));
	QCOMPARE(tiles[1]->year_here().year, 2005);
	QCOMPARE(tiles[1]->genre_here().genre, QStringLiteral("House"));
	QCOMPARE(tiles[2]->year_here().year, 1990);
	QCOMPARE(tiles[2]->genre_here().genre, QStringLiteral("Funk"));
	QLabel *early = nodes[0].findChild<QLabel *>(QStringLiteral("snurra-beat")), *late = nodes[1].findChild<QLabel *>(QStringLiteral("snurra-beat")),
	       *whole = nodes[2].findChild<QLabel *>(QStringLiteral("snurra-beat"));
	QVERIFY(early && late && whole);
	QTRY_VERIFY2(early->toolTip().contains(QStringLiteral("Sounds like music of 1975 here")) && early->toolTip().contains(QStringLiteral("Sounds like Disco here")), qPrintable(early->toolTip()));
	QTRY_VERIFY2(late->toolTip().contains(QStringLiteral("Sounds like music of 2005 here")) && late->toolTip().contains(QStringLiteral("Sounds like House here")), qPrintable(late->toolTip()));
	QTRY_VERIFY2(whole->toolTip().contains(QStringLiteral("Sounds like music of 1990,")) && whole->toolTip().contains(QStringLiteral("Sounds like Funk (")), qPrintable(whole->toolTip()));
}

void embed_test::a_tile_says_the_key_of_the_part_it_plays() {
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("moving.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(20 * 48000));
	}
	snurra_beat_grid grid;
	grid.rate = 48000;
	grid.period = 24000;
	grid.key = 0;
	grid.key_parts = { { 0, 0 }, { 10.0 * 48000, 4 } };
	/* Kept for the file, so the deck finds it there and no other. */
	snurra_cache_beats(path, -1, grid);
	snurra_node nodes[2];
	snurra_tile *tiles[2] = {};
	for (int i = 0; i < 2; ++i) {
		snurra_tile_state state;
		state.source = path;
		state.duration_us = 20000000;
		state.position_us = i == 0 ? 2000000 : 12000000;
		state.controls = true;
		state.sampled_at_us = snurra_clock_us();
		tiles[i] = nodes[i].add_tile(state);
		QTRY_VERIFY_WITH_TIMEOUT(tiles[i]->deck()->length() > 0 && tiles[i]->beats().valid(), 5000);
		QCOMPARE(int(tiles[i]->beats().key_parts.size()), 2);
	}
	QLabel *early = nodes[0].findChild<QLabel *>(QStringLiteral("snurra-beat")), *late = nodes[1].findChild<QLabel *>(QStringLiteral("snurra-beat"));
	QVERIFY(early && late);
	QTRY_COMPARE(tiles[1]->key_here(), 4);
	QCOMPARE(tiles[0]->key_here(), 0);
	QCOMPARE(early->text(), QStringLiteral("120.0 BPM 8B"));
	QTRY_COMPARE(late->text(), QStringLiteral("120.0 BPM 12B"));
	/* Matched to the other where each is: E is four semitones over C. */
	QVERIFY(tiles[0]->match_key_of(tiles[1]));
	QCOMPARE(tiles[0]->key_heard(), 4);
}

/*
 * A tile's beat and key as heard (a DJ deck's head): 120 BPM in A minor,
 * at +6 % without key lock 127.2 BPM and a semitone up, Bb minor (3A);
 * with key lock the key stays 8A, and moves only by the key knob.
 */
void embed_test::a_tile_says_its_beat_and_key_as_heard() {
	snurra_node node;
	snurra_tile_state state = placed(QStringLiteral("a"), 0, 0);
	state.controls = true;
	snurra_tile *tile = node.add_tile(state);
	QLabel *said = node.findChild<QLabel *>(QStringLiteral("snurra-beat"));
	QVERIFY(said);
	snurra_beat_grid grid;
	grid.rate = 48000;
	grid.period = 24000;
	grid.key = 21;
	tile->set_beats(grid);
	QCOMPARE(said->text(), QStringLiteral("120.0 BPM 8A"));
	QCOMPARE(tile->deck()->trim(), 1.0f);   /* no loudness known: untouched */
	/* A tune mastered at -8 LUFS is cut 2 dB to -10 -- on by default, the
	 * key absent; with the match set off (as the test main sets it for the
	 * rest), left as it is. */
	{
		snurra_beat_grid loud = grid;
		loud.loudness_known = true;
		loud.loudness = -8;
		loud.peak = 1;
		QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
		const QVariant was = settings.value(QStringLiteral("loudness/match"));
		settings.remove(QStringLiteral("loudness/match"));
		tile->set_beats(loud);
		QVERIFY(std::abs(20 * std::log10(tile->deck()->trim()) + 2) < 0.01);
		settings.setValue(QStringLiteral("loudness/match"), false);
		tile->set_beats(loud);
		QCOMPARE(tile->deck()->trim(), 1.0f);
		if (was.isValid()) settings.setValue(QStringLiteral("loudness/match"), was);
		tile->set_beats(grid);
	}
	/* Without key lock -- on by default since 2026-11-25 -- the tempo
	 * carries the key. */
	tile->set_key_lock(false);
	tile->set_tempo(1.06f);
	QCOMPARE(said->text(), QStringLiteral("127.2 BPM 3A"));
	QCOMPARE(said->toolTip(), QStringLiteral("Key 3A Bbm as heard"));
	tile->set_key_lock(true);
	QCOMPARE(said->text(), QStringLiteral("127.2 BPM 8A"));

	/* The key knob: two semitones up is B minor, kept by a handover, put
	 * back by a double-click. */
	QDial *knob = node.findChild<QDial *>(QStringLiteral("snurra-key-shift"));
	QVERIFY(knob);
	knob->setValue(2);
	QCOMPARE(tile->state().key_shift, 2);
	QCOMPARE(said->text(), QStringLiteral("127.2 BPM 10A"));
	QByteArray bytes;
	QDataStream out(&bytes, QIODevice::WriteOnly);
	out << tile->state();
	snurra_tile_state back;
	QDataStream in(bytes);
	in >> back;
	QCOMPARE(back.key_shift, 2);
	QCOMPARE(back.eq.part_db(0), 0.0f);
	QTest::mouseDClick(knob, Qt::LeftButton);
	QCOMPARE(tile->state().key_shift, 0);
	QCOMPARE(said->text(), QStringLiteral("127.2 BPM 8A"));

	/* Turned as a mixer's knob on a screen: held, then up or down, a step
	 * every half line -- wherever the press began. A press at its left
	 * edge, where a dial's angle would read most of the way down, moves
	 * nothing; three steps up is 3, five down from there -2; after the
	 * release a move turns nothing. */
	const int step = std::max(4, knob->fontMetrics().height() / 2);
	const QPoint left(1, knob->height() / 2);
	QTest::mousePress(knob, Qt::LeftButton, Qt::NoModifier, left);
	QCOMPARE(tile->state().key_shift, 0);
	auto move_to = [knob](QPoint at) {
		QMouseEvent moved(QEvent::MouseMove, at, knob->mapToGlobal(at), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
		QCoreApplication::sendEvent(knob, &moved);
	};
	move_to(left - QPoint(0, 3 * step + 1));
	QCOMPARE(tile->state().key_shift, 3);
	move_to(left + QPoint(0, 2 * step + 1));
	QCOMPARE(tile->state().key_shift, -2);
	QTest::mouseRelease(knob, Qt::LeftButton, Qt::NoModifier, left + QPoint(0, 2 * step + 1));
	move_to(left - QPoint(0, 10 * step));
	QCOMPARE(tile->state().key_shift, -2);
	/* And it stops at its ends. */
	QTest::mousePress(knob, Qt::LeftButton, Qt::NoModifier, left);
	move_to(left - QPoint(0, 100 * step));
	QCOMPARE(tile->state().key_shift, 12);
	QTest::mouseRelease(knob, Qt::LeftButton, Qt::NoModifier, left - QPoint(0, 100 * step));
	QTest::mouseDClick(knob, Qt::LeftButton);
	QCOMPARE(tile->state().key_shift, 0);
}

/*
 * A beat loop (a DJ's): on a deck playing at 240 BPM, 4 bars are 4 s.
 * Looped from the beat just played, it never passes the loop's end, goes
 * round at least twice in 10 s, and stands where an unbroken count round
 * the loop says -- each way back seamless, as the jumps are. Off, it
 * plays on past the end. In a window it is not offered.
 */
void embed_test::a_beat_loop_plays_its_bars_again_seamlessly() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	QFile file(dir.filePath(QStringLiteral("deck.wav")));
	QVERIFY(file.open(QIODevice::WriteOnly));
	file.write(make_wav_of(48000 * 40, [](int) { return 1000; }));
	file.close();
	/* Its grid kept before it is loaded, so the analysis hands back this one
	 * (a grid set after waiting it out was undone when it finished later). */
	snurra_cache_beats(file.fileName(), -1, snurra_beat_grid{ 12000, 0, 10, 48000 });
	snurra_dj dj;
	snurra_media media;
	media.path = file.fileName();
	QVERIFY(dj.load(0, media));
	dj.show();
	snurra_tile *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(deck);
	QTRY_VERIFY_WITH_TIMEOUT(deck->deck()->length() > 0, 3000);
	QTRY_COMPARE_WITH_TIMEOUT(deck->beats().period, 12000.0, 10000);
	deck->set_playing(true);
	QTest::qWait(1500);
	const int rate = deck->deck()->rate();
	const qint64 in_us = snurra_clock_us();
	const int64_t in = deck->deck()->position_at(in_us);
	deck->set_loop(true);
	QVERIFY(deck->looping());
	const int64_t from = in / 12000 * 12000;
	QCOMPARE(deck->loop_from(), from);
	QCOMPARE(deck->loop_to(), from + 192000);
	int64_t lowest = INT64_MAX, highest = 0;
	int rounds = 0;
	qint64 counted_at = -2000;
	int64_t last = in;
	QElapsedTimer looped;
	looped.start();
	while (looped.elapsed() < 10000) {
		QTest::qWait(20);
		const int64_t at = deck->frame_now();
		lowest = std::min(lowest, at);
		highest = std::max(highest, at);
		/* Once a pass: a seek asked shows its target until the deck takes
		 * it, then the old place until it is heard (deck.h), so the way
		 * back can read twice in a moment. */
		if (at < last - 96000 && looped.elapsed() - counted_at > 1000) {
			++rounds;
			counted_at = looped.elapsed();
		}
		last = at;
	}
	const qint64 out_us = snurra_clock_us();
	const int64_t at = deck->deck()->position_at(out_us);
	const int64_t counted = from + (in - from + snurra_us_to_frames(out_us - in_us, rate)) % 192000;
	const double off_ms = double(at - counted) * 1000 / rate;
	qInfo("looped %d times, between %lld and %lld of [%lld, %lld); %.1f ms off the count", rounds, (long long)lowest,
	      (long long)highest, (long long)from, (long long)(from + 192000), off_ms);
	QVERIFY(rounds >= 2 && rounds <= 3);
	QVERIFY2(highest < from + 192000 + 480, qPrintable(QString::number(highest - from - 192000)));
	QVERIFY(lowest >= from);
	QVERIFY2(std::abs(off_ms) < 5, qPrintable(QStringLiteral("%1 ms off").arg(off_ms)));
	deck->set_loop(false);
	QTRY_VERIFY_WITH_TIMEOUT(deck->frame_now() > from + 192000 + 4800, 6000);

	/* Its size: 4 beats, halved, doubled twice, said on the button; a loop
	 * halved behind where it plays is played inside it. */
	QToolButton *button = deck->findChild<QToolButton *>(QStringLiteral("snurra-loop"));
	QVERIFY(button);
	QCOMPARE(button->text(), QStringLiteral("loop 16"));
	deck->set_loop_size(2);
	deck->set_loop(true);
	QCOMPARE(deck->loop_to() - deck->loop_from(), int64_t(48000));
	deck->change_loop(-1);
	QCOMPARE(deck->loop_to() - deck->loop_from(), int64_t(24000));
	QCOMPARE(button->text(), QStringLiteral("loop 2"));
	QTest::qWait(1500);
	QVERIFY2(deck->frame_now() < deck->loop_to() + 480, qPrintable(QString::number(deck->frame_now() - deck->loop_to())));
	deck->change_loop(1);
	deck->change_loop(1);
	QCOMPARE(deck->loop_to() - deck->loop_from(), int64_t(96000));
	QCOMPARE(deck->loop_size(), 3);
	QCOMPARE(button->text(), QStringLiteral("loop 8"));
	for (int i = 0; i < 12; ++i) deck->change_loop(-1);
	QCOMPARE(deck->loop_size(), snurra_tile::LOOP_SMALLEST);
	QCOMPARE(deck->loop_to() - deck->loop_from(), int64_t(12000 / 32));
	QCOMPARE(button->text(), QStringLiteral("loop 1/32"));
	QCOMPARE(deck->deck()->kept_loop_to(), deck->loop_to());   /* the deck keeps it */
	deck->set_loop(false);
	/* By hand: the in on the nearest beat, the out a whole number of
	 * beats on. */
	deck->loop_in();
	const int64_t in_beat = deck->loop_in_frame();
	QCOMPARE(in_beat % 12000, int64_t(0));
	QCOMPARE(button->text(), QStringLiteral("loop in"));
	QTest::qWait(600);
	deck->loop_out();
	QVERIFY(deck->looping());
	QCOMPARE(deck->loop_from(), in_beat);
	QVERIFY((deck->loop_to() - in_beat) % 12000 == 0 && deck->loop_to() > in_beat);
	deck->set_loop(false);
	/* The smallest, 1/32 of a beat at 120 BPM, 15.6 ms, held by the deck
	 * itself (a quarter beat got away from the tick's seeks, tile.h),
	 * before and after a jump -- after which the deck's history holds it
	 * only from where the jump landed, and the tile brings it back once. */
	deck->set_beats(snurra_beat_grid{ 24000, 0, 10, 48000 });
	deck->set_loop_size(snurra_tile::LOOP_SMALLEST);
	deck->set_loop(true);
	QCOMPARE(deck->loop_to() - deck->loop_from(), int64_t(750));
	QCOMPARE(button->text(), QStringLiteral("loop 1/32"));
	QCOMPARE(deck->deck()->kept_loop_to(), deck->loop_to());
	for (int pass = 0; pass < 2; ++pass) {
		int64_t past = INT64_MIN;
		QElapsedTimer held;
		held.start();
		while (held.elapsed() < 2000) {
			QTest::qWait(5);
			if (held.elapsed() > 400) past = std::max(past, deck->frame_now() - deck->loop_to());
		}
		QVERIFY2(past < 480, qPrintable(QStringLiteral("pass %1: %2 frames past its end").arg(pass).arg(past)));
		if (pass == 0) {
			/* A jump takes the loop along, 16 beats on. */
			const int64_t was = deck->loop_from();
			deck->jump(1, false);
			QCOMPARE(deck->deck()->kept_loop_to(), deck->loop_to());   /* still the deck's: not taken for a seek out */
			QVERIFY(std::abs(deck->loop_from() - was - 16 * 24000) <= 1);
			QCOMPARE(deck->loop_to() - deck->loop_from(), int64_t(750));
		}
	}
	/* Sought out of by hand, it plays on there, the loop still on. */
	const int64_t left_end = deck->loop_to();
	deck->seek_by(10000000);
	QTest::qWait(800);
	QVERIFY(deck->looping());
	QCOMPARE(deck->deck()->kept_loop_to(), int64_t(0));   /* let be */
	QVERIFY2(deck->frame_now() > left_end + 8 * 48000, qPrintable(QString::number(deck->frame_now() - left_end)));
	deck->set_loop(false);
	/* The jump's size: a bar, said on its face, four bars large; and so
	 * many beats whatever the size. */
	deck->set_playing(false);
	QCOMPARE(deck->jump_step(false), QStringLiteral("4 bars"));
	deck->set_jump_size(2);
	QCOMPARE(deck->jump_step(false), QStringLiteral("1 bar"));
	QCOMPARE(deck->jump_step(true), QStringLiteral("4 bars"));
	QCOMPARE(deck->findChild<QToolButton *>(QStringLiteral("snurra-forward"))->text(), QStringLiteral("1 bar"));
	int64_t before = deck->frame_now();
	deck->jump(1, false);
	QTRY_VERIFY(std::abs(deck->frame_now() - before - 4 * 24000) <= 1);
	before = deck->frame_now();
	deck->jump_beats(-1, 0);
	QTRY_VERIFY(std::abs(deck->frame_now() - before + 24000) <= 1);
	deck->set_jump_size(99);
	QCOMPARE(deck->jump_size(), snurra_tile::JUMP_LARGEST);
	QCOMPARE(deck->jump_step(false), QStringLiteral("16 bars"));
	/* The grid moved by hand (paused, so where it is holds still): a
	 * beat here, 10 ms later, twice the BPM about the beat nearest; kept
	 * for the file, as a deck made later reads it. The first beat is a
	 * bar's one, so it is kept within the first bar, not the first beat:
	 * the beat set here stays the one, and twice the beats keep it. */
	const int64_t here = deck->frame_now();
	deck->beat_here();
	QCOMPARE(deck->beats().first, double(here % 96000));
	deck->move_beats(10);
	QCOMPARE(deck->beats().first, double((here + 480) % 96000));
	deck->scale_beats(2);
	QCOMPARE(deck->beats().period, 12000.0);
	QCOMPARE(deck->beats().first, double((here + 480) % 48000));
	snurra_beat_grid kept;
	QVERIFY(snurra_cached_beats(file.fileName(), -1, 48000, kept));
	QCOMPARE(kept.period, 12000.0);
	QCOMPARE(kept.first, double((here + 480) % 48000));
	deck->scale_beats(0.5);
	QCOMPARE(deck->beats().period, 24000.0);

	snurra_node node;
	snurra_tile *windowed = node.add_tile(placed(QStringLiteral("a"), 0, 0));
	windowed->set_loop(true);
	QVERIFY(!windowed->looping());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A tune's balance mended by a deck's EQ (#balance): from the EQ's menu at
 * a press; or each tune as it is loaded, where chosen -- the next one
 * finding its own, one that is whole left flat, and an EQ set by hand
 * never written over.
 */
void embed_test::a_decks_eq_mends_a_tunes_balance() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	auto clean = qScopeGuard([] { snurra_tile::set_mends_each(false); });
	/* Falling as finished music does, so many dB more round 300 Hz. */
	auto make = [&](const QString &name, double mud, bool own_start) {
		const QString path = dir.filePath(name);
		QFile file(path);
		QByteArray sound = make_wav(8 * 48000);
		if (own_start) std::fill_n(sound.begin() + 44, 96000, '\0');   /* a tune, not the last one's recording going on */
		if (!file.open(QIODevice::WriteOnly) || file.write(sound) <= 0) return QString();
		file.close();
		static const double middle[27] = { 35, 71, 122, 173, 245, 346, 452, 567, 696, 842, 997, 1171, 1371, 1595, 1855, 2154, 2503, 2916, 3414, 4035, 4829, 5824, 7020, 8553, 10677, 13638, 17826 };
		static const double level[27] = { 1.6, 15.6, 10.4, 7.5, 8.5, 5.4, 3.7, 2.6, 2.8, 1.5, 0.4, 0.3, -0.4, -0.8, -1.2, -1.9, -2.2, -2.7, -2.7, -2.8, -3, -3, -3.1, -3.4, -4.6, -8.4, -20 };
		QJsonArray bands;
		for (int b = 0; b < 27; ++b) {
			const double octaves = std::log2(middle[b] / 300);
			bands.append((level[b] - 24 + mud * std::exp(-0.5 * octaves * octaves)) / 4.342944819);
		}
		/* How each band moves, as in most recordings. */
		for (const double ratio : { -0.1, -0.5, -0.4, -0.4 })
			for (int b = 0; b < 27; ++b) bands.append(ratio);
		snurra_scans scans;
		scans.insert(QStringLiteral("year"), { SNURRA_SCAN_FULL, SNURRA_YEAR_VERSION, QString(), { { QStringLiteral("year"), 1998 }, { QStringLiteral("bands"), bands } } });
		snurra_keep_scans(path, scans);
		return path;
	};
	const QString muddy = make(QStringLiteral("muddy.wav"), 12, true), rest = make(QStringLiteral("rest of it.wav"), 0, false),
	              whole = make(QStringLiteral("whole.wav"), 0, true);
	QVERIFY(!muddy.isEmpty() && !rest.isEmpty() && !whole.isEmpty());
	snurra_dj dj;
	dj.resize(1200, 800);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	auto deck = [&] { return dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>(); };
	/* Loaded, and the one before gone: deck() finds that one till then. */
	auto load = [&](const QString &path) {
		const QPointer<snurra_tile> before = deck();
		snurra_media media;
		media.path = path;
		return dj.load(0, media) && QTest::qWaitFor([&] { return !before; }, 5000);
	};
	QVERIFY(load(muddy));
	QTRY_VERIFY(deck() && deck()->state().sound_source() == muddy);
	QTest::qWait(1500);
	QVERIFY2(deck()->state().eq.flat(), "mended unasked");

	/* From the menu, which says what is wrong. */
	QMenu menu;
	deck()->add_mend_menu(menu);
	QAction *mend = menu.findChild<QAction *>(QStringLiteral("snurra-mend")), *each = menu.findChild<QAction *>(QStringLiteral("snurra-mend-each"));
	QVERIFY(mend && each && !each->isChecked());
	QVERIFY2(mend->isEnabled() && mend->text().contains(QLatin1String("muddy")), qPrintable(mend->text()));
	mend->trigger();
	const snurra_eq mended = deck()->state().eq;
	QVERIFY2(mended.level(snurra_eq::fine_at(300)) <= -1.5f, qPrintable(QString::number(double(mended.level(4)))));

	/* Each as it is loaded: the EQ there was set by hand, and stays. */
	each->trigger();
	QVERIFY(snurra_tile::mends_each());
	QTest::qWait(1500);
	QVERIFY(deck()->state().eq == mended);
	deck()->set_eq(snurra_eq());
	/* At once as it is loaded, and with nothing on the screen moving: it
	 * hung on a display's timer, which is stopped then (motion.h), and a
	 * deck left paused was mended or not as its ticks fell. */
	QVERIFY(load(whole));
	QVERIFY(deck()->state().sound_source() == whole && deck()->state().eq.flat() && !deck()->eq_by_itself());
	QVERIFY(load(muddy));
	QVERIFY(deck()->state().sound_source() == muddy && deck()->eq_by_itself());
	QVERIFY(deck()->state().eq == mended);
	QVERIFY(load(muddy));   /* the same again */
	QVERIFY(deck()->state().eq == mended);

	/* Played on: into the rest of one recording cut in two, mended as it
	 * was; into the next tune, the mend stays behind with its own. */
	QToolButton *onward = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<QToolButton *>(QStringLiteral("snurra-deck-continuous"));
	QVERIFY(onward);
	if (!onward->isChecked()) onward->click();
	const auto into = [&](const QString &next) {
		deck()->seek_to(6000000);
		deck()->set_playing(true);
		return QTest::qWaitFor([&] { return deck() && deck()->state().sound_source() == next; }, 15000);
	};
	QVERIFY(into(rest));
	QVERIFY(deck()->state().eq == mended);
	QVERIFY(into(whole));
	QVERIFY(deck()->state().eq.flat());

	/* One set by hand is the deck's: kept, and carried on as ever. */
	snurra_eq hand;
	hand.set_part(2, -6);
	QVERIFY(load(muddy));
	deck()->set_eq(hand);
	QVERIFY(!deck()->eq_by_itself());
	QTest::qWait(2500);
	QVERIFY(deck()->state().eq == hand);
	QVERIFY(into(rest));
	QVERIFY(deck()->state().eq == hand);
	QVERIFY(into(whole));
	QVERIFY(deck()->state().eq == hand);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A list's rows are a menu's for a finger, and what is picked there is said
 * as Qt's own list says it: activated(), which the headphones, the input's
 * source and the sound effects' lists wait for, and which was never sent.
 * The row stood there chosen, and nothing had heard. Then the real one: the
 * headphones' own window, by its menu.
 */
void embed_test::a_list_chosen_from_by_a_finger_says_so() {
	auto pick = [](snurra_choice *list, int row) {
		const QString words = list->itemText(row);
		list->showPopup();
		QMenu *menu = nullptr;
		if (!QTest::qWaitFor([&] { return (menu = list->findChild<QMenu *>()) != nullptr; }, 3000)) return false;
		for (QAction *one : menu->actions())
			if (one->text() == qtkit_plain_caption(words)) {
				one->trigger();
				menu->close();
				return QTest::qWaitFor([list] { return !list->findChild<QMenu *>(); }, 3000);
			}
		return false;
	};
	snurra_choice list;
	list.addItems({ QStringLiteral("one"), QStringLiteral("two"), QStringLiteral("three") });
	list.set_touch(true);
	list.show();
	QSignalSpy said(&list, &QComboBox::activated), words(&list, &QComboBox::textActivated);
	QVERIFY(pick(&list, 2));
	QCOMPARE(list.currentIndex(), 2);
	QCOMPARE(said.size(), 1);
	QCOMPARE(said.first().first().toInt(), 2);
	QCOMPARE(words.size(), 1);
	/* The one that stands there already is a choice as well, as Qt has it. */
	QVERIFY(pick(&list, 2));
	QCOMPARE(said.size(), 2);
	/* Set by the program, it is nobody's. */
	list.setCurrentIndex(0);
	QCOMPARE(said.size(), 2);
#ifdef CONFIG_SNURRA_DJ
	snurra_dj decks;
	snurra_headphones_dialog window(&decks, true);
	window.show();
	snurra_choice *where = window.findChild<snurra_choice *>(QStringLiteral("snurra-headphones-where"));
	QVERIFY(where);
	const int right = where->findData(QStringLiteral("split:right"));
	QVERIFY(right > 0 && decks.headphones().isEmpty());
	QVERIFY(pick(where, right));
	QCOMPARE(decks.headphones(), QStringLiteral("split:right"));
#endif
}

/*
 * Held for its menu, a button is not clicked as the finger lifts, wherever
 * it moved to on the button meanwhile: SYNC held to choose what it syncs
 * started a deck that stood. A press let go before is a click as ever, and
 * so is the next.
 */
void embed_test::a_button_held_for_its_menu_is_not_clicked() {
	QToolButton button;
	button.resize(80, 60);
	button.setContextMenuPolicy(Qt::CustomContextMenu);
	snurra_menu_on_hold(&button);
	button.show();
	QVERIFY(QTest::qWaitForWindowExposed(&button));
	QSignalSpy clicked(&button, &QToolButton::clicked), asked(&button, &QWidget::customContextMenuRequested);
	auto lift = [&button](const QPoint &at) {
		QMouseEvent move(QEvent::MouseMove, at, button.mapToGlobal(at), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
		QCoreApplication::sendEvent(&button, &move);
		QTest::mouseRelease(&button, Qt::LeftButton, {}, at);
	};
	QTest::mousePress(&button, Qt::LeftButton, {}, QPoint(40, 30));
	QTRY_COMPARE_WITH_TIMEOUT(asked.size(), 1, 3000);
	QVERIFY(!button.isDown());
	lift(QPoint(44, 33));
	QCOMPARE(clicked.size(), 0);
	QTest::mousePress(&button, Qt::LeftButton, {}, QPoint(40, 30));
	lift(QPoint(42, 30));
	QCOMPARE(clicked.size(), 1);
	QCOMPARE(asked.size(), 1);
}

/*
 * A phone's deck has no room for the key and the tempo moved: the key is
 * shown whole, not neither of them, as it was from three per cent on.
 */
void embed_test::a_phones_deck_shows_its_key_before_the_tempo_moved() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("tune.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000 * 90));
	}
	snurra_beat_grid grid{ 22500, 0, 10, 48000 };
	grid.key = 23;   /* 10A Bm, among the widest */
	snurra_cache_beats(path, -1, grid);
	snurra_dj dj;
	snurra_library *browser = phone_browser(dj, dir.path(), QSize(360, 760));
	QVERIFY(browser);
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	snurra_tile *tile = nullptr;
	QTRY_VERIFY_WITH_TIMEOUT((tile = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>()) != nullptr, 3000);
	QVERIFY(tile);
	QWidget *place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
	QLabel *key = nullptr, *moved = nullptr;
	for (QLabel *one : place->findChildren<QLabel *>()) {
		if (one->accessibleName() == QLatin1String("Key as heard")) key = one;
		if (one->accessibleName() == QLatin1String("Tempo moved")) moved = one;
	}
	QVERIFY(key && moved);
	auto whole = [](const QLabel *one) { return one->fontMetrics().horizontalAdvance(one->text()) <= one->contentsRect().width(); };
	QTRY_COMPARE_WITH_TIMEOUT(key->text(), snurra_key_name(23), 5000);
	tile->set_tempo(0.969f);
	QTRY_COMPARE_WITH_TIMEOUT(moved->text(), QStringLiteral("-3.1%"), 3000);
	QTest::qWait(300);
	const QByteArray widths = QStringLiteral("key %1 of %2, moved %3 of %4").arg(key->width()).arg(key->sizeHint().width()).arg(moved->width()).arg(moved->sizeHint().width()).toUtf8();
	QVERIFY2(whole(key), widths.constData());
	/* On the desk there is room for both. */
	dj.resize(1400, 900);
	QTRY_VERIFY_WITH_TIMEOUT(whole(key) && whole(moved), 3000);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A new playlist told a phone to choose another folder or to drop files,
 * in words cut off at its edge. An empty list says what fills it, and for
 * a finger what a finger can do, within a phone's width.
 */
void embed_test::an_empty_list_says_what_fills_it() {
	QTemporaryDir dir;
	const QString name = QStringLiteral("snurra test empty");
	const QString file = snurra_library::crate_file(name);
	auto clean = qScopeGuard([&] { QFile::remove(file); });
	QDir().mkpath(QFileInfo(file).path());
	{
		QFile empty(file);
		QVERIFY(empty.open(QIODevice::WriteOnly));
		empty.write("#EXTM3U\n");
	}
	snurra_library library;
	const QLabel *status = library.findChild<QLabel *>(QStringLiteral("snurra-library-status"));
	QVERIFY(status);
	library.set_folder(dir.path());
	QTRY_VERIFY(!library.scanning());
	QVERIFY2(status->text().contains(QLatin1String("drop files")), qPrintable(status->text()));
	library.set_folder(file);
	QTRY_VERIFY(!library.scanning());
	QVERIFY2(status->text().contains(QLatin1String("Add to playlist")) && !status->text().contains(QLatin1String("folder")), qPrintable(status->text()));
	library.set_touch(true);
	for (const QString &where : { file, dir.path() }) {
		library.set_folder(where);
		QTRY_VERIFY(!library.scanning());
		const QString said = status->text();
		QVERIFY2(said.contains(where == file ? QLatin1String("Add to playlist") : QLatin1String("under More")), qPrintable(said));
		QVERIFY2(!said.contains(QLatin1String("drop")) && status->fontMetrics().horizontalAdvance(said) <= 340, qPrintable(said));
	}
}

/*
 * A deck's tile let go of had every connection cut, Qt's own among them,
 * by which its styles are forgotten as it goes; Qt warned at each load.
 */
void embed_test::a_deck_loaded_again_leaves_qts_own_connections() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	snurra_media media;
	media.path = dir.filePath(QStringLiteral("tune.wav"));
	{
		QFile file(media.path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000 * 4));
	}
	snurra_dj dj;
	QPointer<snurra_tile> first;
	QVERIFY(dj.load(0, media));
	first = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(first);
	int gone = 0;
	connect(first, &QObject::destroyed, first, [&gone] { ++gone; });
	QVERIFY(dj.load(0, media));
	QTRY_VERIFY(!first);
	QCOMPARE(gone, 1);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}
