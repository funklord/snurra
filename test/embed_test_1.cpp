#include "embed_test.h"

void embed_test::initTestCase() {
	qputenv("SNURRA_OUTPUT", "null");   /* paced by the clock, no device */
}

/*
 * No button left held for the next test. QTest's mouseDClick on a widget
 * sends a press's double-click and never its release, so Qt takes the
 * left button as held from then on -- QGuiApplication::mouseButtons()
 * says so -- until the next press and release. A screen reader's choice
 * is told from a press by no button being held, so after any test ending
 * in a double-click, a_screen_reader_opens_a_folder_on_a_phone read its
 * taps as a finger's and opened nothing (2026-12-24).
 */
void embed_test::cleanup() {
	/* The effect panels' kept settings (fx_panel.h keep_as): one test's
	 * echo turned is not the next one's. */
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("effects"));
	const Qt::MouseButtons held = QGuiApplication::mouseButtons();
	if (held == Qt::NoButton) return;
	struct catcher : QWidget {
		void mouseReleaseEvent(QMouseEvent *event) override { event->accept(); }
	} away;
	for (const Qt::MouseButton button : { Qt::LeftButton, Qt::RightButton, Qt::MiddleButton, Qt::BackButton, Qt::ForwardButton })
		if (held & button) QTest::mouseRelease(&away, button);
	qInfo("buttons %#x left held by the test, let go", unsigned(held));
}

void embed_test::an_embedded_tile_plays_its_bytes_and_holds_where_they_stop() {
	auto bytes = std::make_shared<memory_bytes>(make_wav(48000 * 4));
	bytes->arrive(0, bytes->size() / 4);   /* about the first second */
	snurra_engine engine;
	std::unique_ptr<snurra_tile> tile(snurra_tile::embedded(engine, playing(QStringLiteral("song.wav")), bytes));

	/* It plays, then holds: the position stops short of the bytes' end. */
	qint64 last = -1;
	qint64 held = -1;
	for (int i = 0; i < 60 && held < 0; ++i) {
		QTest::qWait(100);
		const qint64 now = tile->state().position_now();
		if (now > 0 && now == last) held = now;
		last = now;
	}
	QVERIFY2(held > 500000 && held < 1100000,
	         qPrintable(QStringLiteral("held at %1 us, not where a quarter of the bytes ends").arg(held)));
	/* Counted, as a silence heard; waiting for its first bytes was none. */
	QVERIFY2(tile->deck()->ran_dry() >= 1, "it ran dry and did not count it");

	/* The rest comes, and it goes on from there. */
	bytes->arrive(0, bytes->size());
	QTRY_VERIFY_WITH_TIMEOUT(tile->state().position_now() > held + 500000, 5000);

	/* A jump waits for its first block too, and is no silence of a reader's. */
	const int dry = tile->deck()->ran_dry();
	tile->deck()->seek(48000);
	QTest::qWait(300);
	QCOMPARE(tile->deck()->ran_dry(), dry);
}

void embed_test::a_closed_embedded_tile_retires_its_deck() {
	auto bytes = std::make_shared<memory_bytes>(make_wav(48000 * 2));
	bytes->arrive(0, bytes->size());
	snurra_engine engine;
	snurra_tile *tile = snurra_tile::embedded(engine, playing(QStringLiteral("song.wav")), bytes);
	QTest::qWait(200);
	QVERIFY(!engine.busy());
	QSignalSpy idle(&engine, &snurra_engine::idle);
	delete tile;
	QVERIFY2(engine.busy(), "closing the tile retired nothing");
	QVERIFY2(idle.wait(2000), "the deck was never deleted");
	QVERIFY(!engine.busy());
}

void embed_test::an_engine_gone_first_leaves_the_tile_safe_to_close() {
	auto bytes = std::make_shared<memory_bytes>(make_wav(48000));
	bytes->arrive(0, bytes->size());
	auto engine = std::make_unique<snurra_engine>();
	snurra_tile *tile = snurra_tile::embedded(*engine, playing(QStringLiteral("song.wav")), bytes);
	QTest::qWait(100);
	engine.reset();   /* deletes its decks; the tile must not call it */
	delete tile;
}

/*
 * Step 5 (project.md sec 3b): with the envelope control on, a press on the
 * waveform adds a point where it was pressed, a drag moves it, and a drag
 * out of the waveform takes it away; off, a press seeks as before.
 */
void embed_test::an_envelope_is_drawn_on_the_waveform() {
	auto bytes = std::make_shared<memory_bytes>(make_wav(48000 * 4));
	bytes->arrive(0, bytes->size());
	snurra_engine engine;
	snurra_tile_state state = playing(QStringLiteral("song.wav"));
	state.playing = false;
	std::unique_ptr<snurra_tile> tile(snurra_tile::embedded(engine, state, bytes));
	tile->resize(400, 200);
	tile->show();
	QVERIFY(QTest::qWaitForWindowExposed(tile.get()));
	QTRY_COMPARE_WITH_TIMEOUT(tile->state().duration_us, qint64(4000000), 3000);
	QWidget *waveform = tile->findChild<QWidget *>(QString(), Qt::FindDirectChildrenOnly);
	for (QWidget *child : tile->findChildren<QWidget *>())
		if (child->accessibleName() == QLatin1String("Waveform")) waveform = child;
	QToolButton *shape = tile->findChild<QToolButton *>(QStringLiteral("snurra-envelope"));
	QVERIFY(waveform && shape);

	/* Off: a press seeks, and makes no point. */
	QTest::mouseClick(waveform, Qt::LeftButton, {}, QPoint(waveform->width() / 2, waveform->height() / 2));
	QTRY_VERIFY_WITH_TIMEOUT(qAbs(tile->state().position_us - 2000000) < 50000, 2000);
	QVERIFY(tile->envelope().isEmpty());

	/* On: a press at a quarter across and a quarter up is a point there. */
	shape->setChecked(true);
	const int w = waveform->width();
	const int h = waveform->height();
	const QPoint at(w / 4, (h - 1) * 3 / 4);
	QTest::mouseClick(waveform, Qt::LeftButton, {}, at);
	QCOMPARE(tile->envelope().size(), 1);
	QVERIFY2(qAbs(tile->envelope().at(0).first - 1000000) < 4000000 / w + 1, "the point is not a quarter across");
	QVERIFY2(qAbs(tile->envelope().at(0).second - 0.25f) < 2.0f / h, "the point is not a quarter up");

	/* Dragged down to the bottom: the same point, at silence. */
	QTest::mousePress(waveform, Qt::LeftButton, {}, at);
	QMouseEvent move(QEvent::MouseMove, QPointF(w / 4, h - 1), waveform->mapToGlobal(QPointF(w / 4, h - 1)),
	                 Qt::NoButton, Qt::LeftButton, {});
	QCoreApplication::sendEvent(waveform, &move);
	QTest::mouseRelease(waveform, Qt::LeftButton, {}, QPoint(w / 4, h - 1));
	QCOMPARE(tile->envelope().size(), 1);
	QCOMPARE(tile->envelope().at(0).second, 0.0f);

	/* Dragged out of the waveform, far below: gone. */
	QTest::mousePress(waveform, Qt::LeftButton, {}, QPoint(w / 4, h - 1));
	QMouseEvent out(QEvent::MouseMove, QPointF(w / 4, h + 200), waveform->mapToGlobal(QPointF(w / 4, h + 200)),
	                Qt::NoButton, Qt::LeftButton, {});
	QCoreApplication::sendEvent(waveform, &out);
	QTest::mouseRelease(waveform, Qt::LeftButton, {}, QPoint(w / 4, h + 200));
	QVERIFY(tile->envelope().isEmpty());
}

void embed_test::a_handover_carries_the_envelope() {
	snurra_tile_state state = playing(QStringLiteral("song.wav"));
	state.envelope = { { 0, 1.0f }, { 1500000, 0.25f } };
	QByteArray bytes;
	{
		QDataStream out(&bytes, QIODevice::WriteOnly);
		out << state;
	}
	snurra_tile_state back;
	QDataStream in(bytes);
	in >> back;
	QCOMPARE(back.envelope, state.envelope);
	QCOMPARE(back.source, state.source);
}

/*
 * The drawers (project.md sec 3b): A and B side by side, C below. A's
 * controls drawer opened, every waveform keeps its height, A's and B's
 * stay on one line, the drawer sits right under A at A's width, and C --
 * and the window -- move down by just the drawer. Closed, all as before.
 */
/*
 * One bar for the window (the holder, 2026-11-21): the tiles' own title
 * rows are hidden, each named on its waveform instead; the bar names the
 * tile last touched, its controls' handle pulls the controls out and in,
 * and its close takes every tile. A click on a waveform seeks when let
 * go -- a press alone does not, being maybe the start of a drag.
 */
/*
 * A tile dragged by its waveform to the bottom of another of its window
 * (the holder, 2026-11-21: "placed above or below in separate tracks,
 * the preview should show what is going to happen before the drop"):
 * while held, a faint copy of it shows where the new lane would be, and
 * nothing has moved yet; let go, it is a lane of its own below, coming in
 * when it came in before.
 */
void embed_test::a_tile_dragged_below_another_is_a_lane_of_its_own() {
	snurra_node node;
	snurra_tile *a = node.add_tile(placed(QStringLiteral("a"), 0, 0));
	snurra_tile *b = node.add_tile(placed(QStringLiteral("b"), 0, 1));
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTest::qWait(100);
	QCOMPARE(b->row(), 0);
	QVERIFY(b->column() > a->column());
	const qint64 came_in = b->state().lane_start_us;
	QWidget *wave = waveform_of(b);
	auto move_to = [&](QWidget *over, QPoint at) {
		const QPoint global = over->mapToGlobal(at);
		QMouseEvent moved(QEvent::MouseMove, wave->mapFromGlobal(global), global, Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
		QCoreApplication::sendEvent(wave, &moved);
	};
	QTest::mousePress(wave, Qt::LeftButton, Qt::NoModifier, QPoint(wave->width() / 2, wave->height() / 2));
	move_to(wave, QPoint(wave->width() / 2 + 20, wave->height() / 2));
	move_to(a, QPoint(a->width() / 2, a->height() - 3));
	move_to(a, QPoint(a->width() / 2, a->height() - 2));
	QWidget *ghost = node.findChild<QWidget *>(QStringLiteral("snurra-ghost"));
	QVERIFY2(ghost && ghost->isVisible(), "no preview while held");
	QVERIFY(ghost->geometry().center().y() > a->geometry().bottom() - a->height() / 2);
	QCOMPARE(b->row(), 0);   /* held: nothing moved yet */
	const QPoint let_go = a->mapToGlobal(QPoint(a->width() / 2, a->height() - 2));
	QTest::mouseRelease(wave, Qt::LeftButton, Qt::NoModifier, wave->mapFromGlobal(let_go));
	QVERIFY(!ghost->isVisible());
	QCOMPARE(a->row(), 0);
	QCOMPARE(b->row(), 1);
	QCOMPARE(b->column(), 0);
	/* It comes in where it did: after a, as the train had it. */
	QVERIFY2(b->state().lane_start_us > came_in, qPrintable(QString::number(b->state().lane_start_us)));
	QVERIFY(b->state().lane_start_us >= 2000000);
}

/*
 * A click on the position bar goes there, as a player's seek bar does,
 * not a second on and back again at the next tick.
 */
void embed_test::a_click_on_the_position_bar_goes_there() {
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("twenty.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000 * 20));
	}
	snurra_node node;
	snurra_tile_state state;
	state.source = path;
	state.duration_us = 180000000;
	state.controls = true;
	state.playing = false;
	snurra_tile *tile = node.add_tile(state);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_COMPARE_WITH_TIMEOUT(tile->state().duration_us, qint64(20000000), 5000);
	QSlider *position = nullptr;
	for (QSlider *slider : node.findChildren<QSlider *>())
		if (slider->accessibleName() == QLatin1String("Position")) position = slider;
	QVERIFY(position && position->isVisible());
	QTest::mouseClick(position, Qt::LeftButton, Qt::NoModifier, QPoint(position->width() * 3 / 4, position->height() / 2));
	QTRY_VERIFY_WITH_TIMEOUT(tile->state().position_us > 12000000, 2000);
	QTest::qWait(300);   /* and stays there over the next ticks */
	QVERIFY2(tile->state().position_us > 12000000 && tile->state().position_us < 18000000, qPrintable(QString::number(tile->state().position_us)));
	/* The wheel on it goes where it moves the bar, and stays there. */
	const qint64 before_wheel = tile->state().position_us;
	{
		const QPoint at(position->width() / 2, position->height() / 2);
		QWheelEvent wheel(QPointF(at), QPointF(position->mapToGlobal(at)), QPoint(), QPoint(0, -120), Qt::NoButton, Qt::NoModifier,
		                  Qt::NoScrollPhase, false);
		QCoreApplication::sendEvent(position, &wheel);
	}
	QTest::qWait(300);
	QVERIFY2(tile->state().position_us != before_wheel, "the wheel moved the bar and nothing was sought");
	/* Played, dragged to 6 s and held there a while before letting go: it
	 * plays on from there, not back to 6 s again as it is let go. */
	tile->request_playing(true);
	QTRY_VERIFY(tile->playing());
	const int y = position->height() / 2;
	QTest::mousePress(position, Qt::LeftButton, Qt::NoModifier, QPoint(position->width() / 5, y));
	QTest::mouseMove(position, QPoint(position->width() * 3 / 10, y));
	QTest::qWait(900);
	QTest::mouseRelease(position, Qt::LeftButton, Qt::NoModifier, QPoint(position->width() * 3 / 10, y));
	QTest::qWait(100);
	QVERIFY2(tile->state().position_now() > 6500000, qPrintable(QString::number(tile->state().position_now())));
}

/*
 * The player closed by the window system -- its close button, Alt+F4 --
 * while the library keeps the process: its tiles go, as with the bar's
 * close, not hidden and playing on with nothing to stop them.
 */
void embed_test::a_player_closed_by_the_window_system_stops() {
	snurra_node node;
	node.set_stays_open(true);
	snurra_tile_state state = placed(QStringLiteral("a"), 0, 0);
	state.playing = true;
	node.add_tile(state);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QCOMPARE(node.tile_count(), 1);
	QVERIFY(node.close());
	QCOMPARE(node.tile_count(), 0);
	QVERIFY(!node.isVisible());
}

/*
 * mplayer's m: muted, then the level moved by hand to 40, m mutes again
 * -- it does not go back to the 70 it stood at before.
 */
void embed_test::a_level_moved_by_hand_ends_the_mute() {
	snurra_node node;
	snurra_tile_state state = placed(QStringLiteral("a"), 0, 0);
	state.controls = true;
	snurra_tile *tile = node.add_tile(state);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QSlider *level = nullptr;
	for (QSlider *slider : node.findChildren<QSlider *>())
		if (slider->accessibleName() == QLatin1String("Level")) level = slider;
	QVERIFY(level);
	tile->set_level(70);
	tile->toggle_mute();
	QCOMPARE(tile->state().level, 0);
	level->setValue(40);   /* as dragged */
	QCOMPARE(tile->state().level, 40);
	tile->toggle_mute();
	QCOMPARE(tile->state().level, 0);
	tile->toggle_mute();
	QCOMPARE(tile->state().level, 40);
}

/*
 * A tile's state carried on from its sample goes at its tempo: a second
 * later at 1.5 it is a second and a half on in its track, as the deck is.
 */
void embed_test::a_state_goes_on_at_its_tempo() {
	snurra_tile_state state;
	state.playing = true;
	state.duration_us = 60000000;
	state.position_us = 1000000;
	state.sampled_at_us = 50000000;
	state.tempo = 1.5f;
	QCOMPARE(state.position_now(51000000), qint64(2500000));
	state.tempo = 1;
	QCOMPARE(state.position_now(51000000), qint64(2000000));
	state.playing = false;
	QCOMPARE(state.position_now(51000000), qint64(1000000));
}

/*
 * The output's clock (output.h): after an underrun's restart it reads
 * the device afresh. Readings of the old regime, all a few ms late, are
 * not in the median of the new one: exact readings after the restart
 * are taken as they are, not moved by what was before it.
 */
void embed_test::the_heard_clock_starts_afresh_after_a_restart() {
	snurra_heard_clock clock;
	const int frames = 512, rate = 48000;
	const double period = double(frames) * 1e6 / rate;
	for (int i = 0; i < 20; ++i) clock.next(int64_t(1000000 + i * period + (i ? 3000 : 0)), frames, rate);
	clock.restart();
	for (int i = 0; i < 12; ++i) {
		const int64_t exact = int64_t(std::llround(5000000 + i * period));
		const int64_t heard = clock.next(exact, frames, rate);
		QVERIFY2(std::abs(heard - exact) <= 1, qPrintable(QStringLiteral("reading %1 after the restart: %2 us off").arg(i).arg(heard - exact)));
	}
}

/*
 * A file dropped on a tile takes its place with its own track, nothing of
 * the last one's: not the film's sound file it came with, its chapters,
 * or the part of it played -- else the new picture played the old sound.
 */
void embed_test::a_file_dropped_on_a_tile_keeps_nothing_of_its_track() {
	QTemporaryDir dir;
	const QString fresh = dir.filePath(QStringLiteral("fresh.wav"));
	{
		QFile file(fresh);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000));
	}
	snurra_node node;
	snurra_tile_state state = placed(QStringLiteral("film"), 0, 0);
	state.sound = QStringLiteral("film-sound");
	state.chapters << qMakePair(qint64(1000000), QStringLiteral("one"));
	state.from_us = 1000000;
	state.to_us = 3000000;
	state.level = 60;
	snurra_tile *old = node.add_tile(state);
	node.resize(400, 200);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QMimeData mime;
	mime.setUrls({ QUrl::fromLocalFile(fresh) });
	const QPoint at = old->mapTo(&node, old->rect().center());
	QDragEnterEvent enter(at, Qt::CopyAction, &mime, Qt::LeftButton, {});
	QCoreApplication::sendEvent(&node, &enter);
	QDropEvent drop(QPointF(at), Qt::CopyAction, &mime, Qt::LeftButton, {});
	QCoreApplication::sendEvent(&node, &drop);
	QVERIFY(drop.isAccepted());
	QTRY_COMPARE_WITH_TIMEOUT(node.tile_count(), 1, 2000);
	snurra_tile *taken = nullptr;
	for (snurra_tile *tile : node.findChildren<snurra_tile *>())
		if (tile->state().source == fresh) taken = tile;
	QVERIFY(taken);
	QCOMPARE(taken->state().level, 60);
	QVERIFY2(taken->state().sound.isEmpty(), qPrintable(taken->state().sound));
	QVERIFY(taken->state().chapters.isEmpty());
	QCOMPARE(taken->state().from_us, qint64(0));
	QCOMPARE(taken->state().to_us, qint64(-1));
}

/*
 * A playlist of 15,000 tunes with long paths, 1.6 MB: read whole, where
 * the first megabyte was all, and a change to it wrote that back.
 */
void embed_test::a_long_playlist_is_read_whole() {
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("long.m3u"));
	QStringList written;
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		for (int i = 0; i < 15000; ++i) {
			written << dir.filePath(QStringLiteral("a folder with a long name/and another inside it/tune number %1.flac").arg(i, 5, 10, QLatin1Char('0')));
			file.write(written.last().toUtf8() + '\n');
		}
		QVERIFY(file.size() > (1 << 20));
	}
	const QStringList read = snurra_playlist(path, 100000);
	QCOMPARE(read.size(), written.size());
	QCOMPARE(read.last(), written.last());
}

/*
 * Genres given beside the tunes of one folder from four threads at once,
 * each writing at once as the library does: every one is kept. Two
 * writes laid over the same file as it was had lost one of them.
 */
void embed_test::what_is_written_beside_at_once_from_many_threads_is_all_kept() {
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	const QVariant beside = settings.value(QStringLiteral("scan/beside"));
	settings.setValue(QStringLiteral("scan/beside"), true);
	auto clean = qScopeGuard([beside] {
		QSettings back(QStringLiteral("snurra"), QStringLiteral("snurra"));
		if (beside.isValid()) back.setValue(QStringLiteral("scan/beside"), beside);
		else back.remove(QStringLiteral("scan/beside"));
	});
	QTemporaryDir dir;
	auto tune = [&](int i) { return dir.filePath(QStringLiteral("tune %1.wav").arg(i)); };
	for (int i = 0; i < 200; ++i) {
		QFile file(tune(i));
		QVERIFY(file.open(QIODevice::WriteOnly));
	}
	std::vector<std::thread> threads;
	for (int t = 0; t < 4; ++t)
		threads.emplace_back([&, t] {
			for (int i = t; i < 200; i += 4) {
				snurra_put_genre_beside(tune(i), QStringLiteral("genre %1").arg(i));
				snurra_write_beside_now();
			}
		});
	for (std::thread &one : threads) one.join();
	snurra_write_beside_now();
	int kept = 0;
	for (int i = 0; i < 200; ++i) kept += snurra_read_genre_beside(tune(i)) == QStringLiteral("genre %1").arg(i);
	QCOMPARE(kept, 200);
}

/*
 * The library opens with the search in hand; Down goes from it into the
 * list, the first tune chosen, and Down again the next, which Enter
 * plays -- as a file manager's search does. The arrows did nothing there.
 */
void embed_test::down_from_the_search_goes_into_the_list() {
	QTemporaryDir dir;
	for (const char *name : { "a.wav", "b.wav", "c.wav" }) {
		QFile file(dir.filePath(QLatin1String(name)));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(4800));
	}
	snurra_library library(dir.path());
	library.set_view(snurra_library::list_view);
	library.show();
	QVERIFY(QTest::qWaitForWindowExposed(&library));
	QTRY_VERIFY(!library.loading() && library.shown().size() == 3);
	QLineEdit *search = library.findChild<QLineEdit *>();
	QVERIFY(search);
	search->setFocus();
	QTest::keyClick(search, Qt::Key_Down);
	QTreeView *list = qobject_cast<QTreeView *>(library.list());
	QVERIFY(list && library.focusWidget() == list);   /* the window's focus, active or not */
	QCOMPARE(list->currentIndex().row(), 0);
	QTest::keyClick(list, Qt::Key_Down);
	QSignalSpy played(&library, &snurra_library::play_requested);
	QTest::keyClick(list, Qt::Key_Return);
	QCOMPARE(played.size(), 1);
	QCOMPARE(played.first().first().toString(), library.shown().value(1));
}

/*
 * Stems kept beside the tunes (separate.h), in a hidden folder of theirs:
 * not a folder of music in the library's tree, and their .stem.mka files
 * no tunes in its list -- they are the tune's, opened with it.
 */
void embed_test::stems_kept_beside_the_tunes_are_no_folder_or_tune_of_the_library() {
#ifdef CONFIG_SNURRA_STEMS
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("library/view")); });
	QTemporaryDir dir;
	QVERIFY(QDir(dir.path()).mkpath(QStringLiteral("b")));
	const QString stems = snurra_separation::beside_file(dir.filePath(QStringLiteral("a.wav")));
	QVERIFY(QDir().mkpath(QFileInfo(stems).path()));
	for (const QString &name : { dir.filePath(QStringLiteral("a.wav")), dir.filePath(QStringLiteral("b/c.wav")), stems }) {
		QFile file(name);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(4800));
	}
	QVERIFY(stems.contains(QLatin1String("/.snurra-stems/")));
	const QStringList tunes{ dir.filePath(QStringLiteral("a.wav")), dir.filePath(QStringLiteral("b/c.wav")) };
	snurra_library library(dir.path());
	library.set_view(snurra_library::list_view);
	library.show();
	QVERIFY(QTest::qWaitForWindowExposed(&library));
	QTRY_VERIFY_WITH_TIMEOUT(!library.loading() && !library.scanning() && library.shown().size() >= 2, 5000);
	QStringList seen = library.shown();
	seen.sort();
	QCOMPARE(seen, tunes);
	/* The tree: b and a.wav, no third. */
	library.set_view(snurra_library::tree_view);
	QTreeView *view = library.findChild<QTreeView *>();
	QAbstractItemModel *model = view->model();
	QTRY_VERIFY_WITH_TIMEOUT(!library.scanning() && model->rowCount(view->rootIndex()) >= 2, 5000);
	QCOMPARE(model->rowCount(view->rootIndex()), 2);
	for (int row = 0; row < 2; ++row) QVERIFY(!model->index(row, 0, view->rootIndex()).data().toString().contains(QLatin1String("snurra")));
	seen = library.shown();
	seen.sort();
	QCOMPARE(seen, tunes);
#else
	QSKIP("built without the stems (CONFIG_SNURRA_STEMS)");
#endif
}

/*
 * A tune played to its end and played again starts from its beginning, as
 * Winamp's play after the end does. Driven on a hidden screen, space at
 * the end did nothing: the time at the end still found the tune.
 */
void embed_test::a_tune_played_at_its_end_plays_from_the_start() {
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("short.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000));
	}
	snurra_node node;
	node.set_stays_open(true);
	snurra_tile_state state;
	state.source = path;
	state.duration_us = 180000000;
	state.controls = true;
	state.playing = true;
	state.sampled_at_us = snurra_clock_us();
	snurra_tile *tile = node.add_tile(state);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(tile->deck()->ended(), 5000);
	QTRY_VERIFY_WITH_TIMEOUT(!tile->playing(), 2000);
	tile->request_playing(true);
	QTRY_VERIFY_WITH_TIMEOUT(tile->playing(), 2000);
	QTest::qWait(200);
	QVERIFY2(tile->playing() && tile->state().position_now() < 600000, qPrintable(QStringLiteral("%1 at %2 us").arg(tile->playing() ? "playing" : "stopped").arg(tile->state().position_now())));
}

/*
 * Two files given, a train, started a little before the first one's end
 * -- inside the crossing to the next, as -ss into its last bars is: the
 * next comes in and plays on. Its moment gone, it never came, and the
 * window stopped at the first one's end.
 */
void embed_test::a_train_started_in_its_crossing_goes_on_to_the_next() {
	QTemporaryDir dir;
	QStringList paths;
	for (const char *name : { "first.wav", "second.wav" }) {
		paths << dir.filePath(QLatin1String(name));
		QFile file(paths.last());
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000 * 3));
	}
	snurra_node node;
	node.set_stays_open(true);
	snurra_tile *first = nullptr, *second = nullptr;
	for (int column = 0; column < 2; ++column) {
		snurra_tile_state state;
		state.source = paths[column];
		state.duration_us = 3000000;
		state.column = column;
		state.controls = column == 0;
		/* As main.cpp gives -ss: the head's own position, played. */
		if (column == 0) {
			state.position_us = 2800000;   /* 0.2 s before its end: in any crossing */
			state.playing = true;
			state.sampled_at_us = snurra_clock_us();
		}
		(column == 0 ? first : second) = node.add_tile(state);
	}
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(second->playing(), 2000);
	QTest::qWait(600);
	QVERIFY2(second->playing() && second->state().position_now() > 300000,
	         qPrintable(QStringLiteral("the second %1 at %2 us").arg(second->playing() ? "playing" : "stopped").arg(second->state().position_now())));
}

/*
 * mplayer's -loop 2: a tune played twice, then left at its end. Driven
 * on a hidden screen, a three-second file played once and stood there.
 */
void embed_test::a_loop_of_two_plays_a_tune_twice() {
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("short.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000));
	}
	snurra_node node;
	node.set_stays_open(true);
	snurra_tile_state state;
	state.source = path;
	state.duration_us = 180000000;
	state.controls = true;
	state.playing = true;
	state.sampled_at_us = snurra_clock_us();
	snurra_tile *tile = node.add_tile(state);
	/* Its ends counted, not a moment of the second play caught: under
	 * load the event loop was away for longer than the 0.7 s it was
	 * looked for in, 2 to 9 runs in 60 (dirigent snurra/41). */
	QElapsedTimer clock;
	clock.start();
	QList<qint64> ends;
	connect(tile, &snurra_tile::ended, this, [&ends, &clock] { ends.append(clock.elapsed()); });
	node.set_loop(2);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	/* Played again from its start, to its end: a second second of sound,
	 * not an end at once. */
	QTRY_COMPARE_WITH_TIMEOUT(ends.size(), 2, 12000);
	QVERIFY2(ends.at(1) - ends.at(0) >= 900, qPrintable(QStringLiteral("the second play ended %1 ms after the first").arg(ends.at(1) - ends.at(0))));
	QTest::qWait(300);
	QCOMPARE(ends.size(), 2);   /* and no third */
	QVERIFY(!tile->playing());
}

/*
 * The beats and bars along the top (the holder, 2026-11-21): under the
 * bar, over the lanes, on the lanes' own scale -- a 4 s track at 120 BPM
 * is two bars, so its bars lie half its width apart, the first where it
 * begins.
 */
void embed_test::a_ruler_marks_the_bars_on_the_lanes_scale() {
	snurra_node node;
	snurra_tile *a = node.add_tile(placed(QStringLiteral("a"), 0, 0));
	snurra_beat_grid grid;
	grid.rate = 48000;
	grid.period = 24000;   /* 120 BPM */
	grid.first = 0;
	a->set_beats(grid);
	node.resize(600, node.height());
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QWidget *ruler = node.findChild<QWidget *>(QStringLiteral("snurra-ruler"));
	QWidget *bar = node.findChild<QWidget *>(QStringLiteral("snurra-bar"));
	QVERIFY(ruler && ruler->isVisible() && bar);
	QVERIFY(ruler->geometry().top() > bar->geometry().top());
	QVERIFY(ruler->geometry().bottom() < a->geometry().top());
	ruler->repaint();
	const QVariantList bars = ruler->property("bars").toList();
	QVERIFY2(bars.size() >= 2, qPrintable(QString::number(bars.size())));
	const double left = a->x() - ruler->x();
	QVERIFY2(std::abs(bars[0].toDouble() - left) < 1.5, qPrintable(QStringLiteral("%1 against %2").arg(bars[0].toDouble()).arg(left)));
	const double apart = bars[1].toDouble() - bars[0].toDouble();
	QVERIFY2(std::abs(apart - a->width() / 2.0) < 2, qPrintable(QStringLiteral("%1 apart, tile %2 wide").arg(apart).arg(a->width())));
}

/*
 * A track taken out of a window by its menu (2026-11-21): its own title
 * row's close went with the row, so a right-click on a tile offers to
 * remove it -- that one, the rest left playing on.
 */
void embed_test::a_tracks_menu_removes_it_from_its_window() {
	snurra_node node;
	snurra_tile *a = node.add_tile(placed(QStringLiteral("a"), 0, 0));
	snurra_tile *b = node.add_tile(placed(QStringLiteral("b"), 0, 1));
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	const QPointer<snurra_tile> kept = a;
	const QPointer<snurra_tile> gone = b;
	QTimer::singleShot(200, [] {
		QMenu *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
		if (!menu) return;
		for (QAction *action : menu->actions())
			if (action->objectName() == QLatin1String("snurra-remove")) action->trigger();
		menu->close();
	});
	const QPoint at = b->geometry().center();
	QContextMenuEvent asked(QContextMenuEvent::Mouse, at, node.mapToGlobal(at));
	QCoreApplication::sendEvent(&node, &asked);
	QCOMPARE(node.tile_count(), 1);
	QTRY_VERIFY_WITH_TIMEOUT(!gone, 2000);
	QVERIFY(kept);
}

void embed_test::a_window_has_one_bar_for_its_tiles() {
	QTemporaryDir dir;
	QStringList paths;
	for (const QString &name : { QStringLiteral("a.wav"), QStringLiteral("b.wav") }) {
		QFile file(dir.filePath(name));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000 * 4));
		paths << file.fileName();
	}
	snurra_node node;
	snurra_tile *a = node.add_tile(placed(paths[0], 0, 0));
	snurra_tile *b = node.add_tile(placed(paths[1], 0, 1));
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QWidget *bar = node.findChild<QWidget *>(QStringLiteral("snurra-bar"));
	QVERIFY(bar && bar->isVisible());
	for (snurra_tile *tile : { a, b }) {
		QLabel *handle = tile->findChild<QLabel *>(QStringLiteral("snurra-handle"));
		QVERIFY(handle && !handle->isVisible());
		QVERIFY(bar->geometry().bottom() < tile->geometry().top());
		/* Its own title row gone with what was on it, not left a gap
		 * over the waveform; back while a listener's button is on it. */
		QWidget *row = tile->findChild<QWidget *>(QStringLiteral("snurra-row-bar"));
		QVERIFY(row && row->isHidden());
		tile->set_listen_available(true);
		QVERIFY(!row->isHidden());
		tile->set_listen_available(false);
		QVERIFY(row->isHidden());
	}
	QLabel *said = bar->findChild<QLabel *>(QStringLiteral("snurra-bar-title"));
	QVERIFY(said);
	QVERIFY2(said->text().startsWith(a->title()), qPrintable(said->text()));

	QWidget *wave = waveform_of(b);
	QTRY_VERIFY_WITH_TIMEOUT(b->deck()->length() > 0, 3000);
	const qint64 before = b->state().position_us;
	QTest::mousePress(wave, Qt::LeftButton, Qt::NoModifier, QPoint(wave->width() / 2, wave->height() / 2));
	QVERIFY2(said->text().startsWith(b->title()), qPrintable(said->text()));
	QCOMPARE(b->state().position_us, before);   /* pressed: not yet */
	QTest::mouseRelease(wave, Qt::LeftButton, Qt::NoModifier, QPoint(wave->width() / 2, wave->height() / 2));
	QTRY_VERIFY_WITH_TIMEOUT(b->state().position_us > before + 1000000, 2000);

	QToolButton *controls = bar->findChild<QToolButton *>(QStringLiteral("snurra-bar-controls"));
	QVERIFY(controls);
	const bool out = a->controls() || b->controls();
	QCOMPARE(controls->isChecked(), out);
	controls->click();
	QCOMPARE(a->controls() || b->controls(), !out);
	controls->click();
	QCOMPARE(a->controls() || b->controls(), out);

	QToolButton *close = bar->findChild<QToolButton *>(QStringLiteral("snurra-bar-close"));
	QVERIFY(close);
	close->click();
	QCOMPARE(node.tile_count(), 0);
}

void embed_test::a_drawer_adds_room_and_leaves_every_waveform_as_it_was() {
	snurra_node node;
	snurra_tile *a = node.add_tile(placed(QStringLiteral("a"), 0, 0));
	snurra_tile *b = node.add_tile(placed(QStringLiteral("b"), 0, 1));
	snurra_tile *c = node.add_tile(placed(QStringLiteral("c"), 1, 0));
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTest::qWait(50);
	auto top = [&node](snurra_tile *tile) { return waveform_of(tile)->mapTo(&node, QPoint(0, 0)).y(); };
	const int height = waveform_of(a)->height();
	const int c_top = top(c);
	const int window = node.height();

	a->set_controls(true);
	QTRY_VERIFY_WITH_TIMEOUT(node.height() > window, 2000);
	QWidget *drawer = a->drawer_below();
	QVERIFY(drawer->isVisible());
	for (snurra_tile *tile : { a, b, c }) QCOMPARE(waveform_of(tile)->height(), height);
	QCOMPARE(top(b), top(a));
	/* The window's one panel (2026-11-21): under every lane, as wide as
	 * the lanes, the lanes left where they were -- and, two lanes having
	 * their strips' column, under the strips too, from the window's left
	 * (f03f8d7, the_panel_is_the_windows_width_under_the_strips). */
	QCOMPARE(drawer->geometry().top(), c->geometry().bottom() + 1);
	{
		int left = a->mapTo(&node, QPoint()).x();
		for (QWidget *strip : node.findChildren<QWidget *>(QStringLiteral("snurra-lane-strip"), Qt::FindDirectChildrenOnly))
			if (strip->isVisible()) left = std::min(left, strip->geometry().left());
		const int drawer_left = drawer->mapTo(&node, QPoint()).x();
		QVERIFY2(std::abs(drawer_left - left) <= 2, qPrintable(QStringLiteral("the panel from %1, the lanes and their strips from %2").arg(drawer_left).arg(left)));
	}
	QCOMPARE(drawer->geometry().right(), b->geometry().right());
	QCOMPARE(top(c), c_top);
	QCOMPARE(node.height() - window, drawer->height());
	/* Touched, another tile takes the panel: one, never two. */
	QTest::mouseClick(waveform_of(c), Qt::LeftButton, Qt::NoModifier, QPoint(4, 4));
	QTRY_VERIFY_WITH_TIMEOUT(c->controls(), 2000);
	QVERIFY(!a->controls() && !b->controls());
	QTRY_VERIFY_WITH_TIMEOUT(c->drawer_below()->isVisible() && !drawer->isVisible(), 2000);
	QTRY_COMPARE_WITH_TIMEOUT(c->drawer_below()->geometry().top(), c->geometry().bottom() + 1, 2000);
	c->set_controls(false);
	a->set_controls(true);

	a->set_controls(false);
	QTRY_COMPARE_WITH_TIMEOUT(node.height(), window, 2000);
	QCOMPARE(top(c), c_top);
	for (snurra_tile *tile : { a, b, c }) QCOMPARE(waveform_of(tile)->height(), height);
}

void embed_test::the_look_is_drawers_or_square_as_asked() {
	qputenv("SNURRA_LAYOUT", "drawers");
	{
		snurra_node node;
		QVERIFY(node.drawers_look());
		QVERIFY(node.testAttribute(Qt::WA_TranslucentBackground));
	}
	/* Cut to what it holds (the holder, 2026-11-13: no large square
	 * window): A and B in a train, C a lane below under A alone, A's
	 * controls out -- the window's one panel, under every lane -- so the
	 * corner under B, beside C, is not the window's; the frame between A
	 * and B is, to move the window by. */
	{
		snurra_node node;
		snurra_tile_state a = placed(QStringLiteral("a"), 0, 0);
		a.controls = true;
		snurra_tile *first = node.add_tile(a);
		snurra_tile *second = node.add_tile(placed(QStringLiteral("b"), 0, 1));
		snurra_tile_state c = placed(QStringLiteral("c"), 1, 0);
		c.duration_us = 1000000;   /* short: under A's start alone */
		snurra_tile *third = node.add_tile(c);
		node.show();
		QVERIFY(QTest::qWaitForWindowExposed(&node));
		QWidget *drawer = first->drawer_below();
		QVERIFY(drawer && drawer->isVisible());
		QTRY_VERIFY_WITH_TIMEOUT(!node.mask().isEmpty(), 2000);
		QTest::qWait(50);
		const QRegion shape = node.mask();
		QVERIFY(shape.contains(first->geometry().center()));
		QVERIFY(shape.contains(second->geometry().center()));
		QVERIFY(shape.contains(drawer->geometry().center()));
		const QPoint between((first->geometry().right() + second->geometry().left()) / 2, first->geometry().center().y());
		QVERIFY2(shape.contains(between), "the frame between the tiles is cut away");
		const QPoint corner(second->geometry().center().x(), third->geometry().center().y());
		QVERIFY2(!shape.contains(corner), "the empty corner under B is still the window's");
	}
	/* Opened taller than its tile (--geometry 900x330): the grip at the
	 * corner of what is shown, not floating apart below it. */
	{
		snurra_node node;
		node.add_tile(placed(QStringLiteral("a"), 0, 0));
		node.show();
		QVERIFY(QTest::qWaitForWindowExposed(&node));
		node.resize(node.width(), node.height() + 200);
		QTest::qWait(100);
		QSizeGrip *grip = node.findChild<QSizeGrip *>();
		QVERIFY(grip && grip->isVisible());
		int lowest = 0;
		for (QWidget *one : node.findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly))
			if (one != grip && one->isVisible() && node.mask().contains(one->geometry().center())) lowest = std::max(lowest, one->geometry().bottom());
		QVERIFY2(node.height() - lowest > 150, qPrintable(QStringLiteral("window %1, lowest %2").arg(node.height()).arg(lowest)));
		QVERIFY2(grip->geometry().bottom() <= lowest + 3, qPrintable(QStringLiteral("grip at %1, lowest %2").arg(grip->geometry().bottom()).arg(lowest)));
	}
	qputenv("SNURRA_LAYOUT", "square");
	{
		snurra_node node;
		QVERIFY(!node.drawers_look());
		QVERIFY(!node.testAttribute(Qt::WA_TranslucentBackground));
	}
	/* Offscreen, nothing can say the window may have a shape: square. */
	qunsetenv("SNURRA_LAYOUT");
	snurra_node node;
	QVERIFY(!node.drawers_look());
}

/* The holder's steps (2026-11-12): under ten minutes 10 s and 60 s, from
 * ten minutes 5 % and 20 %, each said on the buttons. */
void embed_test::a_jump_is_the_tracks_step() {
	snurra_node node;
	snurra_tile_state song_state = placed(QStringLiteral("song"), 0, 0);
	song_state.duration_us = 3 * 60 * qint64(1000000);
	snurra_tile *song = node.add_tile(song_state);
	snurra_tile_state long_one = placed(QStringLiteral("film"), 1, 0);
	long_one.duration_us = 20 * 60 * qint64(1000000);
	snurra_tile *film = node.add_tile(long_one);
	QCOMPARE(song->jump_step(false), QStringLiteral("10 s"));
	QCOMPARE(song->jump_step(true), QStringLiteral("60 s"));
	QCOMPARE(film->jump_step(false), QStringLiteral("5 %"));
	QCOMPARE(film->jump_step(true), QStringLiteral("20 %"));
	QCOMPARE(jumped(song, 1, false), qint64(10000000));
	QCOMPARE(jumped(song, 1, true), qint64(70000000));
	QCOMPARE(jumped(song, -1, false), qint64(60000000));
	QCOMPARE(jumped(film, 1, false), qint64(60000000 + 60000000));   /* the group moved it to 60 s; 5 % is a minute */
	/* In a window the controls drawer is the window's to place: look there. */
	QToolButton *forward = song->drawer_below()->findChild<QToolButton *>(QStringLiteral("snurra-forward"));
	QVERIFY(forward);
	QVERIFY(forward->text().contains(QStringLiteral("10 s")));
}

/* A kick at 120 BPM: once its grid is found, the step is bars, and a jump
 * is exactly 16 beats -- 8 s, 384000 frames. */
void embed_test::a_jump_on_a_beat_is_whole_bars() {
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("kick.wav"));
	QFile file(path);
	QVERIFY(file.open(QIODevice::WriteOnly));
	file.write(make_wav_of(48000 * 30, [](int i) {
		const int in_beat = i % 24000;
		const double t = in_beat / 48000.0;
		return int(20000 * std::sin(2 * M_PI * 55 * t) * std::exp(-t / 0.09));
	}));
	file.close();
	snurra_node node;
	snurra_tile_state state = placed(path, 0, 0);
	state.duration_us = 30000000;
	snurra_tile *tile = node.add_tile(state);
	QTRY_VERIFY_WITH_TIMEOUT(tile->beats().valid(), 10000);
	qInfo("found %.3f BPM", tile->beats().bpm());
	QCOMPARE(tile->jump_step(false), QStringLiteral("4 bars"));
	QCOMPARE(tile->jump_step(true), QStringLiteral("16 bars"));
	QVERIFY2(qAbs(tile->beats().bpm() - 120) < 0.01, "not the tempo it was made at");
	const qint64 from = tile->state().position_us;
	const qint64 to = jumped(tile, 1, false);
	const double beats = 16 * tile->beats().period / 48000 * 1e6;
	QVERIFY2(qAbs(double(to - from) - beats) <= 21,
	         qPrintable(QStringLiteral("jumped %1 us, not 16 of its beats, %2").arg(to - from).arg(beats)));
}

/* Two lanes held at one time; the lower nudged forward goes 10 ms ahead
 * of the upper, and a seek of the group keeps it so. */
void embed_test::a_nudge_moves_one_lane_and_stays() {
	snurra_node node;
	snurra_tile_state a = placed(QStringLiteral("a"), 0, 0);
	snurra_tile_state b = placed(QStringLiteral("b"), 1, 0);
	a.duration_us = b.duration_us = 60000000;
	snurra_tile *upper = node.add_tile(a);
	snurra_tile *lower = node.add_tile(b);
	lower->nudge(1);
	QTest::qWait(100);
	QCOMPARE(lower->state().position_us - upper->state().position_us, qint64(10000));
	upper->jump(1, false);
	QTest::qWait(100);
	QCOMPARE(upper->state().position_us, qint64(10000000));
	QCOMPARE(lower->state().position_us, qint64(10010000));
}

/* Files a file manager drags onto a window (project.md sec 3b): dropped
 * by its right edge or its lower end, each a lane of its own, coming in
 * where the drop is along the timeline and, its beats known, on a beat.
 * Paused, controls in, as a launch's later files. */
void embed_test::files_dropped_on_a_window_join_it() {
	QTemporaryDir dir;
	QStringList paths;
	for (const QString &name : { QStringLiteral("one.wav"), QStringLiteral("two.wav"), QStringLiteral("three.wav") }) {
		QFile file(dir.filePath(name));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000));
		paths << file.fileName();
	}
	snurra_node node;
	node.add_tile(placed(QStringLiteral("first"), 0, 0));
	/* Room for the lanes' strips beside a timeline the preview of a
	 * second-long file does not have to widen: widened under the pointer,
	 * the place it reads moves (by 4 px at 400, the strips in). And off the
	 * screen's left edge, so the strips' column grows the window there,
	 * the right edge -- where the drop is -- staying put. */
	node.resize(560, 200);
	node.move(500, 100);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	auto drop = [&node](const QStringList &files, const QPoint &at) {
		QMimeData mime;
		QList<QUrl> urls;
		for (const QString &file : files) urls << QUrl::fromLocalFile(file);
		mime.setUrls(urls);
		/* As a drag arrives: enter first -- Qt delivers a drop only to the
		 * widget that took the enter. */
		QDragEnterEvent enter(at, Qt::CopyAction, &mime, Qt::LeftButton, {});
		QCoreApplication::sendEvent(&node, &enter);
		if (!enter.isAccepted()) return false;
		QDropEvent event(QPointF(at), Qt::CopyAction, &mime, Qt::LeftButton, {});
		QCoreApplication::sendEvent(&node, &event);
		return event.isAccepted();
	};
	/* By the right edge, two: each a lane of its own, coming in where the
	 * drop is along the timeline -- tunes no longer follow each other
	 * (the holder, 2026-12-12). */
	const QPoint right(node.width() - 2, node.height() / 2);
	const qint64 right_at = qint64(snurra_frames_to_us(node.time_at_x(right.x()), 48000));
	QVERIFY(right_at > 0);
	QVERIFY(drop({ paths[0], paths[1] }, right));
	QTRY_COMPARE_WITH_TIMEOUT(node.tile_count(), 3, 2000);
	/* Their own lengths read, a second each, the timeline as it is. */
	auto lengths_known = [&] {
		for (snurra_tile *tile : node.findChildren<snurra_tile *>())
			if (tile->state().source.startsWith(dir.path()) && tile->state().duration_us != 1000000) return false;
		return true;
	};
	QTRY_VERIFY_WITH_TIMEOUT(lengths_known(), 5000);
	QTest::qWait(100);
	/* By the lower end, halfway along: a lane coming in halfway. */
	const QPoint lower(node.width() / 2, node.height() - 2);
	const int64_t lower_frame = node.time_at_x(lower.x());
	QVERIFY(lower_frame > 0 && snurra_frames_to_us(lower_frame, 48000) < right_at);
	/* The first's beats known before, so the one dropped has a beat to
	 * come in on however soon its own are read. */
	for (snurra_tile *tile : node.findChildren<snurra_tile *>())
		if (tile->state().source == QLatin1String("first")) tile->set_beats(snurra_beat_grid{ 24000, 0, 10, 48000 });
	QVERIFY(drop({ paths[2] }, lower));
	QTRY_COMPARE_WITH_TIMEOUT(node.tile_count(), 4, 2000);
	QMap<QString, snurra_tile *> by_file;
	for (snurra_tile *tile : node.findChildren<snurra_tile *>()) {
		if (tile->state().source.startsWith(dir.path())) {
			by_file.insert(QFileInfo(tile->state().source).fileName(), tile);
			QVERIFY(!tile->playing());
			QVERIFY(!tile->controls());
			QCOMPARE(tile->column(), 0);
		}
	}
	QCOMPARE(by_file.size(), 3);
	QCOMPARE(by_file.value(QStringLiteral("one.wav"))->row(), 1);
	QCOMPARE(by_file.value(QStringLiteral("two.wav"))->row(), 2);
	QCOMPARE(by_file.value(QStringLiteral("three.wav"))->row(), 3);
	QCOMPARE(by_file.value(QStringLiteral("one.wav"))->lane_start_us(), right_at);
	QCOMPARE(by_file.value(QStringLiteral("two.wav"))->lane_start_us(), right_at);
	snurra_tile *three = by_file.value(QStringLiteral("three.wav"));
	/* Where its preview stood as it was dragged there, which is where the
	 * pointer was over the layout then -- within a pixel's time. */
	const qint64 pixel_us = qint64(snurra_frames_to_us(node.time_at_x(lower.x() + 1) - lower_frame, 48000)) + 1;
	QVERIFY2(std::abs(three->lane_start_us() - qint64(snurra_frames_to_us(lower_frame, 48000))) <= 2 * pixel_us,
	         qPrintable(QStringLiteral("%1, not %2").arg(three->lane_start_us()).arg(snurra_frames_to_us(lower_frame, 48000))));
	/* Its beats known, it comes in on a beat of the lane sounding there:
	 * 120 a minute, a beat every 24000 frames from the first's start. */
	QTest::qWait(500);   /* the files' own reading of their beats, done */
	snurra_tile *first = nullptr;
	for (snurra_tile *tile : node.findChildren<snurra_tile *>())
		if (tile->state().source == QLatin1String("first")) first = tile;
	QVERIFY(first);
	first->set_beats(snurra_beat_grid{ 24000, 0, 10, 48000 });
	three->set_beats(snurra_beat_grid{ 24000, 0, 10, 48000 });
	const int64_t on_beat = std::llround(double(lower_frame) / 24000) * 24000;
	QTRY_COMPARE_WITH_TIMEOUT(three->lane_start_us(), qint64(snurra_frames_to_us(on_beat, 48000)), 3000);
	QVERIFY(std::abs(on_beat - lower_frame) <= 12000);
	/* Titled by what it plays: the first tile's name, and how many more. */
	QCOMPARE(node.windowTitle(), QStringLiteral("first +3"));
}

/*
 * A folder dropped is its tracks (project.md sec 3b): under it, in a
 * folder of its own too, 2.wav, 10.wav and a film, beside a cover, a
 * cue sheet and three playlists (.m3u, .pls and .asx, which
 * shared-mime-info types as audio/). They come as 2, 10, the film, a lane each --
 * counted, not spelled -- and the rest make no tile. A link from a browser stays a
 * URL, after them. A drag still moving never walks the folder.
 */
void embed_test::a_folder_or_a_link_dropped_joins_too() {
	QTemporaryDir dir;
	QVERIFY(QDir(dir.path()).mkpath(QStringLiteral("album/cd")));
	const QStringList names{ QStringLiteral("album/2.wav"), QStringLiteral("album/10.wav"), QStringLiteral("album/cd/film.mkv"),
		                 QStringLiteral("album/cover.jpg"), QStringLiteral("album/album.cue"),
		                 QStringLiteral("album/album.m3u"), QStringLiteral("album/radio.pls"), QStringLiteral("album/list.asx") };
	for (const QString &name : names) {
		QFile file(dir.filePath(name));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(4800));
	}
	const QString link = QStringLiteral("http://127.0.0.1:9/radio");
	QMimeData mime;
	mime.setUrls({ QUrl::fromLocalFile(dir.filePath(QStringLiteral("album"))), QUrl(link) });
	QCOMPARE(snurra_dropped(&mime),
	         (QStringList{ dir.filePath(names[0]), dir.filePath(names[1]), dir.filePath(names[2]), link }));
	QCOMPARE(snurra_dropped(&mime, 1), (QStringList{ dir.filePath(names[0]), link }));
	QMimeData text;
	text.setText(link + QLatin1Char('\n'));
	QVERIFY2(snurra_drop_offers(&text), "a link dragged as text is refused");
	QCOMPARE(snurra_dropped(&text), QStringList{ link });

	snurra_node node;
	node.add_tile(placed(QStringLiteral("first"), 0, 0));
	node.resize(400, 200);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	const QPoint at(node.width() - 2, node.height() / 2);
	QDragEnterEvent enter(at, Qt::CopyAction, &mime, Qt::LeftButton, {});
	QCoreApplication::sendEvent(&node, &enter);
	QVERIFY(enter.isAccepted());
	QDropEvent drop(QPointF(at), Qt::CopyAction, &mime, Qt::LeftButton, {});
	QCoreApplication::sendEvent(&node, &drop);
	QVERIFY(drop.isAccepted());
	QTRY_COMPARE_WITH_TIMEOUT(node.tile_count(), 5, 2000);
	/* Each a lane of its own, in the folder's order. */
	QMap<int, QString> lanes;
	for (snurra_tile *tile : node.findChildren<snurra_tile *>()) lanes.insert(tile->row(), tile->state().source);
	QCOMPARE(lanes.values(), (QStringList{ QStringLiteral("first"), dir.filePath(names[0]), dir.filePath(names[1]),
	                                       dir.filePath(names[2]), link }));
}

/*
 * A lane may start later than the timeline (project.md sec 3b): A and B
 * stacked, 4 s each. B's waveform dragged with Ctrl by half its width
 * moves B's lane to begin at 2 s. Paused, a seek to 1 s holds B at its
 * start and a seek to 3 s holds it 1 s in; played from 0, B waits silent
 * and comes in at 2 s. Then with beats -- A's every 0.5 s from 0, B's
 * first at 0.1 s -- a drag to 1.3 s snaps to 1.4 s, so B's first beat
 * lands on A's at 1.5 s; Shift held, it stays at 1.3 s.
 */
/*
 * Proportional (the holder, 2026-11-18): A of 40 s then B of 20 s in one
 * lane, C of 60 s below. B comes in 5 s before A ends, so A is drawn to
 * 35 s and B from there to 55, C the whole 60 -- one scale. C's lane
 * begun 10 s later is drawn a seventh of the way along a timeline of 70.
 * The window no wider than the screen.
 */
void embed_test::tiles_are_as_wide_as_their_time_on_the_timeline() {
	snurra_node node;
	auto timed = [](const QString &name, int row, int column, qint64 seconds) {
		snurra_tile_state state = placed(name, row, column);
		state.duration_us = seconds * 1000000;
		return state;
	};
	snurra_tile *a = node.add_tile(timed(QStringLiteral("a"), 0, 0, 40));
	snurra_tile *b = node.add_tile(timed(QStringLiteral("b"), 0, 1, 20));
	snurra_tile *c = node.add_tile(timed(QStringLiteral("c"), 1, 0, 60));
	/* Laid out by itself, no wider than the screen. */
	const QScreen *screen = node.screen();
	QVERIFY2(!screen || node.width() <= screen->availableGeometry().width(),
	         qPrintable(QStringLiteral("%1 on a screen of %2").arg(node.width()).arg(screen ? screen->availableGeometry().width() : 0)));
	node.resize(1200, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0 && b->length_frames() > 0 && c->length_frames() > 0, 3000);
	const int spacing = std::max(0, node.layout() ? 6 : 0);
	auto near = [](double got, double want, double within) { return std::abs(got - want) <= within; };
	auto check = [&](double a_to, double b_to, double total, double c_from, double c_to) {
		const double scale = double(c->x() + c->width() - std::min(a->x(), c->x())) / (std::max(c_to, b_to) - std::min(0.0, c_from));
		const double left = std::min(a->x(), c->x());
		return near(a->x() - left, 0, 2 + spacing) && near(a->width(), a_to * scale, 8 + spacing)
		       && near(b->x() - left, a_to * scale, 8 + spacing) && near(b->width(), (b_to - a_to) * scale, 8 + spacing)
		       && near(c->x() - left, c_from * scale, 8 + spacing) && near(c->width(), (c_to - c_from) * scale, 8 + spacing)
		       && total > 0;
	};
	auto said = [&] {
		return QStringLiteral("a %1+%2, b %3+%4, c %5+%6").arg(a->x()).arg(a->width()).arg(b->x()).arg(b->width()).arg(c->x()).arg(c->width());
	};
	QTRY_VERIFY2_WITH_TIMEOUT(check(35, 55, 60, 0, 60), qPrintable(said()), 3000);
	c->set_lane_start_us(10000000);
	QTRY_VERIFY2_WITH_TIMEOUT(check(35, 55, 70, 10, 70), qPrintable(said()), 3000);
}

/*
 * A file from a file manager, dragged over a player, is shown there as the
 * lane it would be, as a window dragged over is: below the lanes, from
 * where it is over, as long as it plays, its name in it; let go, its
 * track is where it was shown. Over a track it would take the place of,
 * that track is outlined and no lane is shown.
 */

/*
 * The panel under the lanes and their strips, the window's width (the
 * evaluation of 2026-12-24): beside the strips' column, a phone's panel
 * lost a third of its width to the empty room under the strips.
 */
void embed_test::the_panel_is_the_windows_width_under_the_strips() {
	snurra_node node;
	snurra_tile_state first = placed(QStringLiteral("a"), 0, 0);
	first.controls = true;
	snurra_tile *a = node.add_tile(first);
	node.add_tile(placed(QStringLiteral("b"), 1, 0));
	node.resize(700, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_COMPARE_WITH_TIMEOUT(lane_strips(&node).size(), 2, 3000);
	QWidget *panel = a->drawer_below();
	QTRY_VERIFY_WITH_TIMEOUT(panel->isVisible(), 2000);
	QWidget *bar = node.findChild<QWidget *>(QStringLiteral("snurra-bar"));
	QVERIFY(bar);
	QTest::qWait(50);
	const QWidget *strip = lane_strips(&node).first();
	const QRect place(panel->mapTo(&node, QPoint()), panel->size());
	QVERIFY2(place.left() <= strip->geometry().left() + 2,
	         qPrintable(QStringLiteral("the panel from %1, the strips from %2").arg(place.left()).arg(strip->geometry().left())));
	QVERIFY2(std::abs(place.right() - bar->geometry().right()) <= 2,
	         qPrintable(QStringLiteral("the panel to %1, the bar to %2").arg(place.right()).arg(bar->geometry().right())));
	QVERIFY(place.top() > strip->geometry().bottom());
}

/*
 * The ruler's numbers (the evaluation of 2026-12-24, Xvfb): a long set's
 * bars a few pixels apart, a number every second bar and a long mark at
 * every bar ran each mark through the number before it ("1|4"), and the
 * last number went under the set's clock. A long mark is now a number's,
 * and none is under another's number or the clock.
 */
void embed_test::the_rulers_numbers_run_through_no_mark() {
	snurra_node node;
	snurra_tile_state long_one = placed(QStringLiteral("a"), 0, 0);
	long_one.duration_us = 240000000;   /* 120 bars at 120 BPM */
	snurra_tile *a = node.add_tile(long_one);
	node.add_tile(placed(QStringLiteral("b"), 1, 0));
	snurra_beat_grid grid;
	grid.rate = 48000;
	grid.period = 24000;
	grid.first = 0;
	a->set_beats(grid);
	node.resize(600, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QWidget *ruler = node.findChild<QWidget *>(QStringLiteral("snurra-ruler"));
	QVERIFY(ruler);
	QTest::qWait(50);
	ruler->repaint();
	const QVariantList labels = ruler->property("labels").toList();
	const QVariantList marks = ruler->property("long_ticks").toList();
	const QString clock = ruler->property("clock").toString();
	QVERIFY2(labels.size() >= 3, qPrintable(QString::number(labels.size())));
	QVERIFY(!clock.isEmpty());
	QVERIFY2(ruler->property("bars").toList().size() > labels.size(), "fewer numbers than bars, at this zoom");
	const int clock_left = ruler->width() - (ruler->fontMetrics().horizontalAdvance(clock) + 8);
	for (const QVariant &one : labels) {
		const QPointF span = one.toPointF();
		QVERIFY2(span.y() <= clock_left, qPrintable(QStringLiteral("a number to %1, under the clock from %2").arg(span.y()).arg(clock_left)));
		for (const QVariant &mark : marks)
			QVERIFY2(mark.toDouble() <= span.x() - 1 || mark.toDouble() >= span.y() + 1,
			         qPrintable(QStringLiteral("a long mark at %1 through the number from %2 to %3").arg(mark.toDouble()).arg(span.x()).arg(span.y())));
	}
}

/*
 * A track's name and a lane's start ("+0:12.0") on the waveform, and the
 * fades' handles over both (the evaluation of 2026-12-24, Xvfb): the name's
 * box hid half the fade in's handle, and the start ran white on the bright
 * waveform under the fade out's.
 */
void embed_test::a_waveforms_name_and_note_leave_its_fade_handles_in_sight() {
	snurra_node node;
	node.add_tile(placed(QStringLiteral("a name long enough to say"), 0, 0));
	snurra_tile_state later = placed(QStringLiteral("b"), 1, 0);
	later.lane_start_us = 2000000;
	snurra_tile *b = node.add_tile(later);
	node.resize(700, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QWidget *wave = waveform_of(b);
	QVERIFY(wave);
	QTRY_VERIFY_WITH_TIMEOUT(wave->width() > 100, 2000);
	QTest::qWait(50);
	const QImage seen = wave->grab().toImage();
	const QRect name = wave->property("name_box").toRect(), note = wave->property("note_box").toRect();
	QVERIFY(!name.isEmpty() && !note.isEmpty());
	const QRect in_handle(0, 1, 7, 7), out_handle(wave->width() - 7, 1, 7, 7);
	QVERIFY2(!name.intersects(in_handle), qPrintable(QStringLiteral("the name from %1").arg(name.left())));
	QVERIFY2(!note.intersects(out_handle), qPrintable(QStringLiteral("the note to %1 of %2").arg(note.right()).arg(wave->width())));
	QVERIFY(!name.intersects(note));
	const QColor handle = wave->palette().color(QPalette::Link);
	const qreal ratio = seen.devicePixelRatio();
	for (const QPoint &centre : { in_handle.center(), out_handle.center() })
		QVERIFY2(seen.pixelColor(centre * ratio) == handle, qPrintable(seen.pixelColor(centre * ratio).name()));
}

/*
 * The EQ's knobs, the line not chosen (a player's own way): by their
 * name, as the rows above stand by theirs. The line's empty column put
 * them at the row's far end (the evaluation of 2026-12-24, Xvfb: "EQ" at
 * the left, the knobs 450 px away).
 */
void embed_test::the_eq_knobs_stand_by_their_name() {
	/* Chosen: the line, by default, runs from the name to the filter. */
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("eq/shown"), QStringLiteral("knobs"));
	const auto restore = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("eq/shown")); });
	snurra_tile_state state = placed(QStringLiteral("a"), 0, 0);
	state.controls = true;
	snurra_node node;
	snurra_tile *a = node.add_tile(state);
	node.resize(900, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	/* In the panel, the window's under the lanes. */
	QWidget *row = a->drawer_below()->findChild<QWidget *>(QStringLiteral("snurra-row-eq"));
	QWidget *filter = a->drawer_below()->findChild<QWidget *>(QStringLiteral("snurra-filter"));
	QVERIFY(row && filter);
	QTRY_VERIFY_WITH_TIMEOUT(row->isVisible() && row->width() > 600, 2000);
	QTest::qWait(50);
	QWidget *knobs = filter->parentWidget();
	const int from = knobs->mapTo(row, QPoint()).x();
	QVERIFY2(from < row->width() / 3, qPrintable(QStringLiteral("the knobs from %1 of a row %2 wide").arg(from).arg(row->width())));
}

/*
 * Undo and redo in the window's menu, with their keys beside them (the
 * evaluation of 2026-12-24): keys alone, a hand without a keyboard could
 * not take a lane's move back.
 */
void embed_test::the_windows_menu_undoes_and_redoes() {
	snurra_node node;
	node.add_tile(placed(QStringLiteral("a"), 0, 0));
	snurra_tile *b = node.add_tile(placed(QStringLiteral("b"), 1, 0));
	node.resize(900, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QWidget *wave = waveform_of(b);
	QVERIFY(wave);
	QTRY_VERIFY_WITH_TIMEOUT(wave->hasMouseTracking(), 2000);
	auto send = [&](QEvent::Type type, const QPointF &local) {
		QMouseEvent event(type, local, wave->mapToGlobal(local), Qt::LeftButton, type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,
		                  Qt::ControlModifier | Qt::ShiftModifier);
		QCoreApplication::sendEvent(wave, &event);
	};
	const QPointF middle(wave->width() / 2.0, wave->height() / 2.0);
	send(QEvent::MouseButtonPress, middle);
	send(QEvent::MouseMove, middle + QPointF(150, 0));
	send(QEvent::MouseButtonRelease, middle + QPointF(150, 0));
	const qint64 moved = b->lane_start_us();
	QVERIFY(moved > 0);
	/* The menu's entry by its name, and whether it could be chosen. */
	auto choose = [&](const char *name) {
		auto chosen = std::make_shared<int>(0);   /* 1 there, 2 there and taken */
		QTimer::singleShot(200, [chosen, name] {
			QMenu *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
			if (!menu) return;
			for (QAction *action : menu->actions())
				if (action->objectName() == QLatin1String(name)) {
					*chosen = action->isEnabled() ? 2 : 1;
					if (action->isEnabled()) action->trigger();
				}
			menu->close();
		});
		const QPoint at = b->geometry().center();
		QContextMenuEvent asked(QContextMenuEvent::Mouse, at, node.mapToGlobal(at));
		QCoreApplication::sendEvent(&node, &asked);
		return *chosen;
	};
	QCOMPARE(choose("snurra-redo"), 1);   /* there, and nothing undone yet */
	QCOMPARE(choose("snurra-undo"), 2);
	QCOMPARE(b->lane_start_us(), qint64(0));
	QCOMPARE(choose("snurra-undo"), 1);
	QCOMPARE(choose("snurra-redo"), 2);
	QCOMPARE(b->lane_start_us(), moved);
}

/*
 * Zoomed and playing, the view turns the page as the playhead leaves it
 * at the right (the evaluation of 2026-12-24: the set played on out of
 * sight) -- and a hand that scrolled away is left where it looked.
 */
void embed_test::a_zoomed_view_follows_the_playhead() {
	snurra_node node;
	snurra_tile_state a_state = placed(QStringLiteral("a"), 0, 0);
	a_state.duration_us = 60000000;
	snurra_tile *a = node.add_tile(a_state);
	node.move(0, 0);
	node.resize(700, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0, 3000);
	for (int i = 0; i < 3; ++i) QTest::keyClick(&node, Qt::Key_1, Qt::ControlModifier);
	QScrollBar *scroll = node.findChild<QScrollBar *>(QStringLiteral("snurra-timeline-scroll"));
	QVERIFY(scroll);
	QTRY_VERIFY_WITH_TIMEOUT(scroll->isVisible() && scroll->maximum() > 0, 2000);
	/* Sought to just short of the view's right edge, and played. */
	QWidget *wave = waveform_of(a);
	QVERIFY(wave);
	const QPoint near_end = wave->mapFrom(&node, QPoint(scroll->geometry().right() - 15, a->geometry().center().y()));
	QTest::mouseClick(wave, Qt::LeftButton, {}, near_end);
	const int before = scroll->value();
	QTest::keyClick(&node, Qt::Key_Space);
	QTRY_VERIFY_WITH_TIMEOUT(a->playing(), 2000);
	QTRY_VERIFY_WITH_TIMEOUT(scroll->value() > before + scroll->pageStep() / 2, 6000);
	/* Scrolled away by the hand: the view stays there. */
	scroll->setValue(0);
	QTest::qWait(1500);
	QCOMPARE(scroll->value(), 0);
	QTest::keyClick(&node, Qt::Key_Space);
}

/*
 * A press on the ruler goes there, as an arranger's timeline does (the
 * evaluation of 2026-12-24): paused, each lane held where the time falls
 * in it -- a lane coming in later at its start until then.
 */
void embed_test::a_press_on_the_ruler_seeks_there() {
	snurra_node node;
	snurra_tile_state a_state = placed(QStringLiteral("a"), 0, 0);
	a_state.duration_us = 20000000;
	snurra_tile_state b_state = placed(QStringLiteral("b"), 1, 0);
	b_state.duration_us = 10000000;
	b_state.lane_start_us = 10000000;
	snurra_tile *a = node.add_tile(a_state);
	snurra_tile *b = node.add_tile(b_state);
	node.resize(700, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0 && b->length_frames() > 0, 3000);
	QWidget *ruler = node.findChild<QWidget *>(QStringLiteral("snurra-ruler"));
	QVERIFY(ruler);
	/* Three fifths along: the clock and the buttons by it -- "loop" beside
	 * "snap" since 2026-12-27 -- take the ruler's right, no place on it. */
	const int x = a->geometry().left() + int(a->width() * 0.6);
	QTest::mouseClick(ruler, Qt::LeftButton, {}, QPoint(x - ruler->x(), ruler->height() / 2));
	QTRY_VERIFY2_WITH_TIMEOUT(std::abs(a->state().position_us - 12000000) < 300000, qPrintable(QStringLiteral("A at %1 us").arg(a->state().position_us)),
	                          2000);
	QVERIFY2(std::abs(b->state().position_us - 2000000) < 300000, qPrintable(QStringLiteral("B at %1 us").arg(b->state().position_us)));
	QVERIFY(!a->playing() && !b->playing());
}

/*
 * The set's clock in bars, beats and sixteenths as well as m:ss (the
 * evaluation of 2026-12-24: a DJ counts bars, the clock said only time):
 * from the grid the ruler's bars are drawn from, and nothing of it where
 * no lane has beats.
 */
void embed_test::the_set_clock_says_bars_and_beats_too() {
	const as_for_a_mouse mouse;
	snurra_node node;
	snurra_tile_state a_state = placed(QStringLiteral("a"), 0, 0);
	a_state.duration_us = 20000000;
	snurra_tile_state b_state = placed(QStringLiteral("b"), 1, 0);
	b_state.duration_us = 10000000;
	snurra_tile *a = node.add_tile(a_state);
	snurra_tile *b = node.add_tile(b_state);
	node.resize(700, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0 && b->length_frames() > 0, 3000);
	QWidget *ruler = node.findChild<QWidget *>(QStringLiteral("snurra-ruler"));
	QVERIFY(ruler);
	auto said = [ruler](const char *what) {
		ruler->repaint();
		return ruler->property(what).toString();
	};
	QCOMPARE(said("clock"), QStringLiteral("0:00 / 0:20"));
	QVERIFY(said("place").isEmpty());
	/* The second lane's track has the beats: 120 BPM, its first beat at
	 * 0.25 s, so the set's start is before bar 1. */
	snurra_beat_grid grid;
	grid.rate = 48000;
	grid.period = 24000;
	grid.first = 12000;
	b->set_beats(grid);
	QCOMPARE(said("place"), QStringLiteral("-1.4.3"));
	QVERIFY2(said("clock").startsWith(QStringLiteral("-1.4.3")) && said("clock").endsWith(QStringLiteral("0:00 / 0:20")), qPrintable(said("clock")));
	/* Pressed on the ruler three fifths along -- short of the clock and
	 * the buttons by it: the place is the beat the group stands at. */
	const int x = a->geometry().left() + int(a->width() * 0.6);
	QTest::mouseClick(ruler, Qt::LeftButton, {}, QPoint(x - ruler->x(), ruler->height() / 2));
	QTRY_VERIFY_WITH_TIMEOUT(std::abs(a->state().position_us - 12000000) < 300000, 2000);
	QTest::qWait(150);
	const double beats = (double(a->state().position_us) * 48000.0 / 1e6 - 12000.0) / 24000.0;
	const int whole = int(std::floor(beats));
	const QString wanted = QStringLiteral("%1.%2.%3").arg(whole / 4 + 1).arg(whole % 4 + 1).arg(int(std::floor((beats - whole) * 4)) + 1);
	QCOMPARE(said("place"), wanted);
}

/*
 * Snapping said and chosen (the evaluation of 2026-12-24: Shift held was
 * the only way to place a lane off the beat, and nothing said it snapped):
 * a button by the ruler and the window's menu, the choice kept only when
 * made -- off, the key; on again, none -- and Shift held through a drag
 * doing the other for that drag.
 */
void embed_test::snapping_is_a_choice_kept_and_shift_does_the_other() {
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("player/snap"));
	auto kept = [] { return QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("player/snap")); };
	snurra_beat_grid grid;
	grid.rate = 48000;
	grid.period = 24000;   /* half a second */
	grid.first = 0;
	auto off_beat = [](qint64 us) { return std::min(us % 500000, 500000 - us % 500000); };
	{
		snurra_node node;
		snurra_tile *a = node.add_tile(placed(QStringLiteral("a"), 0, 0));
		snurra_tile *b = node.add_tile(placed(QStringLiteral("b"), 1, 0));
		a->set_beats(grid);
		b->set_beats(grid);
		node.resize(900, 300);
		node.show();
		QVERIFY(QTest::qWaitForWindowExposed(&node));
		QWidget *wave = waveform_of(b);
		QVERIFY(wave);
		QTRY_VERIFY_WITH_TIMEOUT(wave->hasMouseTracking() && a->length_frames() > 0, 2000);
		QToolButton *button = node.findChild<QToolButton *>(QStringLiteral("snurra-snap-button"));
		QVERIFY(button && button->isVisible() && button->isChecked());
		QVERIFY(node.snaps());
		/* Dragged with Ctrl, and with Shift too, from where it is. */
		auto drag = [&](int by, Qt::KeyboardModifiers held) {
			auto send = [&](QEvent::Type type, const QPointF &local) {
				QMouseEvent event(type, local, wave->mapToGlobal(local), Qt::LeftButton, type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,
				                  Qt::ControlModifier | held);
				QCoreApplication::sendEvent(wave, &event);
			};
			const QPointF middle(wave->width() / 2.0, wave->height() / 2.0);
			send(QEvent::MouseButtonPress, middle);
			send(QEvent::MouseMove, middle + QPointF(by, 0));
			send(QEvent::MouseButtonRelease, middle + QPointF(by, 0));
			QTest::qWait(150);
			return b->lane_start_us();
		};
		qint64 at = drag(137, {});
		QVERIFY2(at > 0 && off_beat(at) == 0, qPrintable(QString::number(at)));
		at = drag(-31, Qt::ShiftModifier);
		QVERIFY2(off_beat(at) > 20000, qPrintable(QString::number(at)));
		QVERIFY(!kept().isValid());   /* nothing chosen, nothing kept */
		QTest::mouseClick(button, Qt::LeftButton);
		QVERIFY(!node.snaps() && !button->isChecked());
		QCOMPARE(kept(), QVariant(false));
		at = drag(53, {});
		QVERIFY2(off_beat(at) > 20000, qPrintable(QString::number(at)));
		at = drag(41, Qt::ShiftModifier);
		QVERIFY2(off_beat(at) == 0, qPrintable(QString::number(at)));
	}
	{
		/* The next window as chosen; the menu says so and turns it on. */
		snurra_node node;
		node.add_tile(placed(QStringLiteral("a"), 0, 0));
		snurra_tile *b = node.add_tile(placed(QStringLiteral("b"), 1, 0));
		node.resize(900, 300);
		node.show();
		QVERIFY(QTest::qWaitForWindowExposed(&node));
		QToolButton *button = node.findChild<QToolButton *>(QStringLiteral("snurra-snap-button"));
		QVERIFY(button && !button->isChecked() && !node.snaps());
		auto seen = std::make_shared<int>(0);   /* 1 there unchecked, 2 checked */
		QTimer::singleShot(200, [seen] {
			QMenu *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
			if (!menu) return;
			for (QAction *action : menu->actions())
				if (action->objectName() == QLatin1String("snurra-snap")) {
					*seen = action->isChecked() ? 2 : 1;
					action->trigger();
				}
			menu->close();
		});
		const QPoint where = b->geometry().center();
		QContextMenuEvent asked(QContextMenuEvent::Mouse, where, node.mapToGlobal(where));
		QCoreApplication::sendEvent(&node, &asked);
		QCOMPARE(*seen, 1);
		QVERIFY(node.snaps() && button->isChecked());
		QVERIFY(!kept().isValid());   /* on again: the default followed */
	}
}

/*
 * The snap's grid chosen (the evaluation of 2026-12-24: a beat was all
 * there was): a bar, a beat, half a beat or a sixteenth, from the window's
 * menu or the snap button's held one, a lane moved landing on that grid of
 * the lane under it. Kept as a choice: following the default writes no
 * key, a beat pinned writes "beat", and the next window reads it.
 */
void embed_test::the_snaps_grid_is_chosen_and_kept_as_a_choice() {
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("player/snap"));
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("player/snap_grid"));
	auto kept = [] { return QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("player/snap_grid")); };
	snurra_beat_grid grid;
	grid.rate = 48000;
	grid.period = 24000;   /* half a second: a bar is 2 s, a sixteenth 125 ms */
	grid.first = 0;
	{
		snurra_node node;
		snurra_tile_state a_state = placed(QStringLiteral("a"), 0, 0);
		a_state.duration_us = 40000000;
		snurra_tile_state b_state = placed(QStringLiteral("b"), 1, 0);
		b_state.duration_us = 8000000;
		snurra_tile *a = node.add_tile(a_state);
		snurra_tile *b = node.add_tile(b_state);
		a->set_beats(grid);
		b->set_beats(grid);
		node.resize(900, 300);
		node.show();
		QVERIFY(QTest::qWaitForWindowExposed(&node));
		QWidget *wave = waveform_of(b);
		QVERIFY(wave);
		QTRY_VERIFY_WITH_TIMEOUT(wave->hasMouseTracking() && a->length_frames() > 0 && b->length_frames() > 0, 2000);
		QCOMPARE(node.snap_grid_chosen(), snurra_node::snap_grid::follow);
		QCOMPARE(node.snap_beats(), 1.0);
		/* The lane moved by Ctrl and the pointer, `by` pixels from where
		 * it stands. */
		auto drag = [&](int by) {
			auto send = [&](QEvent::Type type, const QPointF &local) {
				QMouseEvent event(type, local, wave->mapToGlobal(local), Qt::LeftButton, type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,
				                  Qt::ControlModifier);
				QCoreApplication::sendEvent(wave, &event);
			};
			const QPointF middle(wave->width() / 2.0, wave->height() / 2.0);
			send(QEvent::MouseButtonPress, middle);
			send(QEvent::MouseMove, middle + QPointF(by, 0));
			send(QEvent::MouseButtonRelease, middle + QPointF(by, 0));
			QTest::qWait(150);
			return b->lane_start_us();
		};
		/* A bar, from the window's menu. */
		auto choose = [&](const char *object) {
			auto seen = std::make_shared<bool>(false);
			QTimer::singleShot(200, [seen, object] {
				QMenu *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
				if (!menu) return;
				for (QAction *action : menu->findChildren<QAction *>())
					if (action->objectName() == QLatin1String(object)) {
						*seen = true;
						action->trigger();
					}
				menu->close();
			});
			const QPoint where = a->geometry().center();
			QContextMenuEvent asked(QContextMenuEvent::Mouse, where, node.mapToGlobal(where));
			QCoreApplication::sendEvent(&node, &asked);
			return *seen;
		};
		QVERIFY(choose("snurra-snap-grid-bar"));
		QCOMPARE(node.snap_grid_chosen(), snurra_node::snap_grid::bar);
		QCOMPARE(kept(), QVariant(QStringLiteral("bar")));
		/* Every drag lands on a bar of A: 2 s apart. Some of them would be
		 * off a bar on a beat's grid. */
		for (int by : { 61, 37, 83, -29, 47 }) {
			const qint64 at = drag(by);
			QVERIFY2(at % 2000000 == 0, qPrintable(QStringLiteral("dragged %1 px on a bar's grid: %2 us").arg(by).arg(at)));
		}
		/* A sixteenth: on 125 ms, and not only on beats. */
		node.set_snap_grid(snurra_node::snap_grid::sixteenth, true);
		QCOMPARE(kept(), QVariant(QStringLiteral("sixteenth")));
		QToolButton *button = node.findChild<QToolButton *>(QStringLiteral("snurra-snap-button"));
		QVERIFY(button && button->text().contains(QStringLiteral("1/16")));
		int off_beat = 0;
		for (int by : { 7, 5, 9, 6, -11, 13 }) {
			const qint64 at = drag(by);
			QVERIFY2(at % 125000 == 0, qPrintable(QStringLiteral("dragged %1 px on a sixteenth's grid: %2 us").arg(by).arg(at)));
			off_beat += at % 500000 != 0;
		}
		QVERIFY2(off_beat > 0, "every drag on a sixteenth's grid landed on a beat: the grid was a beat's");
		/* A beat pinned is kept as one, apart from the default. */
		node.set_snap_grid(snurra_node::snap_grid::beat, true);
		QCOMPARE(kept(), QVariant(QStringLiteral("beat")));
		QCOMPARE(button->text(), QStringLiteral("snap"));
		/* The snap button's menu, held, holds the same choices. */
		QVERIFY(button->menu());
		emit button->menu()->aboutToShow();
		QAction *following = button->menu()->findChild<QAction *>(QStringLiteral("snurra-snap-grid-default"));
		QVERIFY(following && !following->isChecked());
		following->trigger();
		QVERIFY(!kept().isValid());   /* following again: no key */
		QCOMPARE(node.snap_grid_chosen(), snurra_node::snap_grid::follow);
	}
	{
		/* Nothing chosen, nothing written; a choice read by the next. */
		snurra_node untouched;
		QVERIFY(!kept().isValid());
		QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("player/snap_grid"), QStringLiteral("half"));
		snurra_node next;
		QCOMPARE(next.snap_grid_chosen(), snurra_node::snap_grid::half);
		QCOMPARE(next.snap_beats(), 0.5);
		QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("player/snap_grid"));
	}
}

/*
 * A time range (the evaluation of 2026-12-24: Audacity's and Ableton's
 * selection, rekordbox's edit mode): drawn along the ruler by a mouse or a
 * finger, or with Shift on a lane; a click on the ruler takes it away. With
 * looping on, the playhead in it goes round it -- never past its end.
 */
void embed_test::a_range_is_drawn_on_the_ruler_and_looped() {
	const as_for_a_mouse mouse;
	snurra_node node;
	snurra_tile_state a_state = placed(QStringLiteral("a"), 0, 0);
	a_state.duration_us = 20000000;
	snurra_tile_state b_state = placed(QStringLiteral("b"), 1, 0);
	b_state.duration_us = 10000000;
	snurra_tile *a = node.add_tile(a_state);
	node.add_tile(b_state);
	node.move(0, 0);
	node.resize(800, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0, 3000);
	QWidget *ruler = node.findChild<QWidget *>(QStringLiteral("snurra-ruler"));
	QToolButton *loop = node.findChild<QToolButton *>(QStringLiteral("snurra-loop-button"));
	QVERIFY(ruler && loop && loop->isVisible());
	const int rate = a->deck()->rate();
	/* Across the ruler, where a's time `s` is. */
	auto x_of = [&](double s) { return a->geometry().left() + int(a->width() * s / 20.0) - ruler->x(); };
	QTest::mousePress(ruler, Qt::LeftButton, {}, QPoint(x_of(5), ruler->height() / 2));
	QTest::mouseMove(ruler, QPoint(x_of(7), ruler->height() / 2));
	QTest::mouseMove(ruler, QPoint(x_of(9), ruler->height() / 2));
	QTest::mouseRelease(ruler, Qt::LeftButton, {}, QPoint(x_of(9), ruler->height() / 2));
	QVERIFY(node.has_range());
	QVERIFY2(std::abs(double(node.range_from()) / rate - 5) < 0.2 && std::abs(double(node.range_to()) / rate - 9) < 0.2,
	         qPrintable(QStringLiteral("%1 s to %2 s").arg(double(node.range_from()) / rate).arg(double(node.range_to()) / rate)));
	ruler->repaint();
	QVERIFY(ruler->property("range_x").isValid());
	QWidget *shade = node.findChild<QWidget *>(QStringLiteral("snurra-range-shade"));
	QVERIFY(shade && shade->isVisible());
	QVERIFY2(std::abs(shade->geometry().left() - (x_of(5) + ruler->x())) <= 3, qPrintable(QStringLiteral("shaded from %1").arg(shade->geometry().left())));
	/* A click: none. */
	QTest::mouseClick(ruler, Qt::LeftButton, {}, QPoint(x_of(12), ruler->height() / 2));
	QVERIFY(!node.has_range());
	QVERIFY(!shade->isVisible());
	/* Shift and a drag on a lane: the same, the other way round. */
	QWidget *wave = waveform_of(a);
	auto send = [&](QEvent::Type type, const QPointF &local) {
		QMouseEvent event(type, local, wave->mapToGlobal(local), Qt::LeftButton, type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,
		                  Qt::ShiftModifier);
		QCoreApplication::sendEvent(wave, &event);
	};
	const double y = wave->height() / 2.0;
	send(QEvent::MouseButtonPress, QPointF(wave->width() * 0.6, y));
	send(QEvent::MouseMove, QPointF(wave->width() * 0.5, y));
	send(QEvent::MouseButtonRelease, QPointF(wave->width() * 0.4, y));
	QVERIFY2(node.has_range() && std::abs(double(node.range_from()) / rate - 8) < 0.2 && std::abs(double(node.range_to()) / rate - 12) < 0.2,
	         qPrintable(QStringLiteral("%1 s to %2 s").arg(double(node.range_from()) / rate).arg(double(node.range_to()) / rate)));
	QCOMPARE(a->lane_start_us(), qint64(0));   /* the track not moved */
	/* By a finger along the ruler, as the screen sends it. */
	node.set_range(-1, -1);
	static QPointingDevice *finger = QTest::createTouchDevice();
	QWindow *window = node.windowHandle();
	auto there = [&](double s) { return ruler->mapTo(&node, QPoint(x_of(s), ruler->height() / 2)); };
	QTest::touchEvent(window, finger).press(0, there(2));
	QTest::touchEvent(window, finger).move(0, there(3));
	QTest::touchEvent(window, finger).move(0, there(4));
	QTest::touchEvent(window, finger).release(0, there(4));
	QCoreApplication::processEvents();
	QTRY_VERIFY_WITH_TIMEOUT(node.has_range(), 1000);
	QVERIFY2(std::abs(double(node.range_from()) / rate - 2) < 0.2 && std::abs(double(node.range_to()) / rate - 4) < 0.2,
	         qPrintable(QStringLiteral("by a finger, %1 s to %2 s").arg(double(node.range_from()) / rate).arg(double(node.range_to()) / rate)));
	/* Looped: 1 s to 2 s, played from 0.5 s; round it, never past it. */
	node.set_range(rate, 2 * rate);
	QTest::mouseClick(loop, Qt::LeftButton);
	QVERIFY(node.looping());
	QTest::mouseClick(ruler, Qt::LeftButton, {}, QPoint(x_of(0.5), ruler->height() / 2));
	node.set_range(rate, 2 * rate);   /* the click took it away */
	QTest::keyClick(&node, Qt::Key_Space);
	QTRY_VERIFY_WITH_TIMEOUT(a->playing(), 2000);
	int64_t most = 0;
	int rounds = 0;
	int64_t last = 0;
	QElapsedTimer clock;
	clock.start();
	while (clock.elapsed() < 3500) {
		QTest::qWait(20);
		const int64_t now = node.playhead();
		if (now < last - rate / 4) ++rounds;
		last = now;
		if (clock.elapsed() > 600) most = std::max(most, now);
	}
	QTest::keyClick(&node, Qt::Key_Space);
	QVERIFY2(rounds >= 2, qPrintable(QStringLiteral("went round %1 times in 3.5 s").arg(rounds)));
	QVERIFY2(most <= 2 * rate + rate / 10, qPrintable(QStringLiteral("played to %1 s, past the range's end").arg(double(most) / rate)));
	node.set_looping(false);
	QVERIFY(!loop->isChecked());
}

/*
 * A track split at the playhead and trimmed by its handles (the evaluation
 * of 2026-12-24: Ableton's split, Audacity's and rekordbox's edit mode, and
 * every arranger's clip edges): two tiles, each with its part of the
 * envelope and its own fade, heard where the one was; the start's handle
 * at a lower corner pulls the start in with what is heard left where it
 * was, the end's the end -- by a mouse and by a finger -- and each is
 * undone and redone, the split's second taken away and made again.
 */
void embed_test::a_track_is_split_at_the_playhead_and_trimmed_by_its_handles() {
	struct reset {
		~reset() { qtkit_set_finger(-1); }
	} finger_back;
	qtkit_set_finger(0);
	snurra_node node;
	snurra_tile_state a_state = placed(QStringLiteral("a"), 0, 0);
	a_state.duration_us = 8000000;
	snurra_tile_state b_state = placed(QStringLiteral("b"), 1, 0);
	b_state.duration_us = 8000000;
	snurra_tile *a = node.add_tile(a_state);
	snurra_tile *b = node.add_tile(b_state);
	node.move(0, 0);
	node.resize(800, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0 && b->length_frames() > 0, 3000);
	QWidget *ruler = node.findChild<QWidget *>(QStringLiteral("snurra-ruler"));
	QVERIFY(ruler);
	a->set_fade(true, 1000000);
	a->set_fade(false, 1000000);
	const auto faded = a->envelope();
	/* Across the ruler, where the set's time `s` is: along the first lane,
	 * A and what is split off it. */
	auto x_of = [&](double s) {
		int right = a->geometry().right();
		for (snurra_tile *one : node.findChildren<snurra_tile *>())
			if (one->isVisible() && one->parentWidget() == &node && one->state().row == a->state().row) right = std::max(right, one->geometry().right());
		return a->geometry().left() + int((right - a->geometry().left()) * s / 8.0) - ruler->x();
	};
	/* A clicked at 3 s: the playhead there, and the keys on A. */
	QWidget *a_wave = waveform_of(a);
	QVERIFY(a_wave);
	QTest::mouseClick(a_wave, Qt::LeftButton, {}, QPoint(a_wave->width() * 3 / 8, a_wave->height() / 2));
	QTRY_VERIFY_WITH_TIMEOUT(std::abs(a->state().position_us - 3000000) < 200000, 2000);
	const qint64 cut = a->state().position_us;
	/* Ctrl+E on the track last touched: a split at the playhead. */
	node.setFocus();
	QTest::keyClick(&node, Qt::Key_E, Qt::ControlModifier);
	QCOMPARE(node.tile_count(), 3);
	snurra_tile *second = nullptr;
	for (snurra_tile *one : node.findChildren<snurra_tile *>())
		if (one != a && one != b && one->isVisible()) second = one;
	QVERIFY(second);
	QCOMPARE(second->state().row, a->state().row);
	QVERIFY2(std::abs(a->state().end_us - cut) < 30000 && second->from_us() == a->state().end_us,
	         qPrintable(QStringLiteral("cut at %1, the first ends at %2, the second from %3").arg(cut).arg(a->state().end_us).arg(second->from_us())));
	/* Each its own fade and its part of the envelope. */
	QVERIFY(a->fade_in_us() > 900000 && a->fade_out_us() == 0);
	QVERIFY(second->fade_out_us() > 900000 && second->fade_in_us() == 0);
	QVERIFY(a->envelope().last().first == a->state().end_us && second->envelope().first().first == second->from_us());
	/* Side by side, the second where the first ends: heard where it was. */
	QTRY_VERIFY_WITH_TIMEOUT(std::abs(second->geometry().left() - a->geometry().right()) <= 4, 2000);
	QTest::mouseClick(ruler, Qt::LeftButton, {}, QPoint(x_of(5), ruler->height() / 2));
	QTRY_VERIFY2_WITH_TIMEOUT(std::abs(second->state().position_us - 5000000) < 250000,
	                          qPrintable(QStringLiteral("the second at %1 us for the set's 5 s").arg(second->state().position_us)), 2000);
	/* Undone: one track, as it was; redone: two again. */
	QTest::keyClick(&node, Qt::Key_Z, Qt::ControlModifier);
	QTRY_COMPARE_WITH_TIMEOUT(node.tile_count(), 2, 2000);
	QCOMPARE(a->state().end_us, qint64(-1));
	QCOMPARE(a->envelope(), faded);
	QTest::keyClick(&node, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
	QTRY_COMPARE_WITH_TIMEOUT(node.tile_count(), 3, 2000);
	second = nullptr;
	for (snurra_tile *one : node.findChildren<snurra_tile *>())
		if (one != a && one != b && !one->isHidden() && one->parentWidget() == &node && one->state().row == a->state().row) second = one;
	QVERIFY(second);
	QVERIFY(std::abs(second->from_us() - cut) < 30000);
	QTRY_VERIFY_WITH_TIMEOUT(second->isVisible() && second->width() > 20, 2000);
	/* B's start pulled in by its handle, a second, by a mouse: what is
	 * heard stays where it was -- its lane begins a second later. */
	QWidget *wave = waveform_of(b);
	auto drag = [&](QWidget *on, const QPointF &from, double by) {
		auto send = [&](QEvent::Type type, const QPointF &local) {
			QMouseEvent event(type, local, on->mapToGlobal(local), Qt::LeftButton, type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,
			                  Qt::NoModifier);
			QCoreApplication::sendEvent(on, &event);
		};
		send(QEvent::MouseButtonPress, from);
		send(QEvent::MouseMove, from + QPointF(by / 2, 0));
		send(QEvent::MouseMove, from + QPointF(by, 0));
		send(QEvent::MouseButtonRelease, from + QPointF(by, 0));
		QTest::qWait(150);
	};
	const double second_px = b->width() / 8.0;
	drag(wave, QPointF(3, wave->height() - 4), second_px);
	QVERIFY2(std::abs(b->from_us() - 1000000) < 120000 && std::abs(b->lane_start_us() - b->from_us()) < 2000,
	         qPrintable(QStringLiteral("B from %1 us, its lane from %2").arg(b->from_us()).arg(b->lane_start_us())));
	QTest::mouseClick(ruler, Qt::LeftButton, {}, QPoint(x_of(4), ruler->height() / 2));
	QTRY_VERIFY2_WITH_TIMEOUT(std::abs(b->state().position_us - 4000000) < 250000, qPrintable(QStringLiteral("B at %1 us for 4 s").arg(b->state().position_us)),
	                          2000);
	/* The second's end by a finger: in by two seconds -- the top lane's,
	 * whose corner is not under the window's grip. */
	qtkit_set_finger(1);
	QWidget *second_wave = waveform_of(second);
	QVERIFY(second_wave);
	second_wave->update();
	static QPointingDevice *finger = QTest::createTouchDevice();
	QWindow *window = node.windowHandle();
	const QPoint corner = second_wave->mapTo(&node, QPoint(second_wave->width() - 10, second_wave->height() - 8));
	const int across = int(second->width() * 2.0 / 5.0);
	QTest::touchEvent(window, finger).press(0, corner);
	QTest::touchEvent(window, finger).move(0, corner - QPoint(across / 2, 0));
	QTest::touchEvent(window, finger).move(0, corner - QPoint(across, 0));
	QTest::touchEvent(window, finger).release(0, corner - QPoint(across, 0));
	QCoreApplication::processEvents();
	QTRY_VERIFY2_WITH_TIMEOUT(second->state().end_us > 0 && std::abs(second->state().end_us - 6000000) < 300000,
	                          qPrintable(QStringLiteral("the second ends at %1 us").arg(second->state().end_us)), 2000);
	QVERIFY(std::abs(second->from_us() - cut) < 30000);
	/* Both undone, in turn. */
	QTest::keyClick(&node, Qt::Key_Z, Qt::ControlModifier);
	QTRY_COMPARE_WITH_TIMEOUT(second->state().end_us, qint64(-1), 2000);
	QTest::keyClick(&node, Qt::Key_Z, Qt::ControlModifier);
	QTRY_COMPARE_WITH_TIMEOUT(b->from_us(), qint64(0), 2000);
	QCOMPARE(b->lane_start_us(), qint64(0));
}

/*
 * Named markers across the set (the evaluation of 2026-12-24: Ableton's
 * locators, rekordbox's memory cues): put at the playhead by Ctrl+M or the
 * menu, or where the ruler is pressed; named; dragged along the ruler by a
 * mouse or a finger, onto the snap's grid; clicked, the group goes there;
 * taken away -- each a step to undo -- and kept with the set's file.
 */
void embed_test::markers_are_put_named_moved_and_kept_with_the_set() {
	const as_for_a_mouse mouse;
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("player/snap"));
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	snurra_node node;
	snurra_tile_state a_state = placed(QStringLiteral("a"), 0, 0);
	a_state.duration_us = 20000000;
	snurra_tile_state b_state = placed(QStringLiteral("b"), 1, 0);
	b_state.duration_us = 10000000;
	snurra_tile *a = node.add_tile(a_state);
	node.add_tile(b_state);
	node.move(0, 0);
	node.resize(800, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0, 3000);
	QWidget *ruler = node.findChild<QWidget *>(QStringLiteral("snurra-ruler"));
	QVERIFY(ruler);
	auto x_of = [&](double s) { return a->geometry().left() + int(a->width() * s / 20.0) - ruler->x(); };
	auto seconds = [](const snurra_node::marker_t &one) { return double(one.at_us) / 1e6; };
	/* At the playhead, 5 s, by its key. */
	QTest::mouseClick(ruler, Qt::LeftButton, {}, QPoint(x_of(5), ruler->height() / 2));
	QTRY_VERIFY_WITH_TIMEOUT(std::abs(a->state().position_us - 5000000) < 250000, 2000);
	node.setFocus();
	QTest::keyClick(&node, Qt::Key_M, Qt::ControlModifier);
	QCOMPARE(node.markers().size(), 1);
	QVERIFY2(std::abs(seconds(node.markers().first()) - 5) < 0.25, qPrintable(QString::number(seconds(node.markers().first()))));
	QCOMPARE(node.markers().first().name, QStringLiteral("Marker 1"));
	ruler->repaint();
	QCOMPARE(ruler->property("marker_flags").toList().size(), 1);
	/* Where the ruler is pressed, from its menu. */
	auto choose = [&](const char *object, const QPoint &at) {
		auto seen = std::make_shared<bool>(false);
		QTimer::singleShot(200, [seen, object] {
			QMenu *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
			if (!menu) return;
			for (QAction *action : menu->findChildren<QAction *>())
				if (action->objectName() == QLatin1String(object) && !*seen) {
					*seen = true;
					action->trigger();
				}
			menu->close();
		});
		emit ruler->customContextMenuRequested(at);
		return *seen;
	};
	QVERIFY(choose("snurra-marker-add-here", QPoint(x_of(15), ruler->height() / 2)));
	QCOMPARE(node.markers().size(), 2);
	QVERIFY(std::abs(seconds(node.markers().last()) - 15) < 0.25);
	node.rename_marker(1, QStringLiteral("Drop"));
	QCOMPARE(node.markers().last().name, QStringLiteral("Drop"));
	/* Dragged along the ruler by its flag, a mouse's: to 12 s. */
	QTest::mousePress(ruler, Qt::LeftButton, {}, QPoint(x_of(15), ruler->height() / 2));
	QTest::mouseMove(ruler, QPoint(x_of(13.5), ruler->height() / 2));
	QTest::mouseMove(ruler, QPoint(x_of(12), ruler->height() / 2));
	QTest::mouseRelease(ruler, Qt::LeftButton, {}, QPoint(x_of(12), ruler->height() / 2));
	QVERIFY2(std::abs(seconds(node.markers().last()) - 12) < 0.25 && node.markers().last().name == QStringLiteral("Drop"),
	         qPrintable(QString::number(seconds(node.markers().last()))));
	QVERIFY(!node.has_range());   /* a marker moved, no range drawn */
	/* By a finger: to 3 s, past Marker 1, which it then comes before. */
	static QPointingDevice *finger = QTest::createTouchDevice();
	QWindow *window = node.windowHandle();
	auto there = [&](double s) { return ruler->mapTo(&node, QPoint(x_of(s), ruler->height() / 2)); };
	QTest::touchEvent(window, finger).press(0, there(12));
	QTest::touchEvent(window, finger).move(0, there(10));
	QTest::touchEvent(window, finger).move(0, there(3));
	QTest::touchEvent(window, finger).release(0, there(3));
	QCoreApplication::processEvents();
	QTRY_VERIFY_WITH_TIMEOUT(node.markers().first().name == QStringLiteral("Drop"), 1000);
	QVERIFY2(std::abs(seconds(node.markers().first()) - 3) < 0.25, qPrintable(QString::number(seconds(node.markers().first()))));
	/* Clicked: the group there. */
	QTest::mouseClick(ruler, Qt::LeftButton, {}, QPoint(x_of(5), ruler->height() / 2));   /* Marker 1's flag */
	QTRY_VERIFY_WITH_TIMEOUT(std::abs(a->state().position_us - node.markers().last().at_us) < 60000, 2000);
	/* Undone in turn: the finger's move, the mouse's, the name. */
	QTest::keyClick(&node, Qt::Key_Z, Qt::ControlModifier);
	QTRY_VERIFY_WITH_TIMEOUT(std::abs(seconds(node.markers().last()) - 12) < 0.25, 1000);
	QTest::keyClick(&node, Qt::Key_Z, Qt::ControlModifier);
	QVERIFY(std::abs(seconds(node.markers().last()) - 15) < 0.25);
	QTest::keyClick(&node, Qt::Key_Z, Qt::ControlModifier);
	QCOMPARE(node.markers().last().name, QStringLiteral("Marker 2"));
	QTest::keyClick(&node, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
	QCOMPARE(node.markers().last().name, QStringLiteral("Drop"));
	/* Taken away, and back. */
	node.remove_marker(0);
	QCOMPARE(node.markers().size(), 1);
	QTest::keyClick(&node, Qt::Key_Z, Qt::ControlModifier);
	QCOMPARE(node.markers().size(), 2);
	/* Kept with the set; none, no key. */
	const QString path = dir.filePath(QStringLiteral("marked.snurraset"));
	QVERIFY(node.save_set(path));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::ReadOnly));
		QVERIFY(QJsonDocument::fromJson(file.readAll()).object().contains(QStringLiteral("markers")));
	}
	snurra_node opened;
	QVERIFY(opened.open_set(path, false));
	QCOMPARE(opened.markers(), node.markers());
	snurra_node plain;
	plain.add_tile(placed(QStringLiteral("c"), 0, 0));
	const QString none = dir.filePath(QStringLiteral("plain.snurraset"));
	QVERIFY(plain.save_set(none));
	QFile file(none);
	QVERIFY(file.open(QIODevice::ReadOnly));
	QVERIFY(!QJsonDocument::fromJson(file.readAll()).object().contains(QStringLiteral("markers")));
}

/*
 * Lanes' heights (the evaluation of 2026-12-24: every lane one height, a
 * lane put aside a lane's room, and a screen's worth of lanes past the
 * screen): a lane's lower edge dragged makes it higher or lower, by its
 * strip or its waveform's foot; its strip folds it to a strip and back, a
 * finger's too; each undone; and lanes past a screen are scrolled, the
 * window no taller than the screen.
 */
void embed_test::lanes_are_sized_folded_and_scrolled_past_a_screen() {
	struct reset {
		~reset() { qtkit_set_finger(-1); }
	} finger_back;
	for (const bool finger : { false, true }) {
		qtkit_set_finger(finger ? 1 : 0);
		snurra_node node;
		snurra_tile *a = node.add_tile(placed(QStringLiteral("a"), 0, 0));
		snurra_tile *b = node.add_tile(placed(QStringLiteral("b"), 1, 0));
		node.add_tile(placed(QStringLiteral("c"), 2, 0));
		node.move(0, 0);
		node.resize(finger ? 380 : 700, 400);
		node.show();
		QVERIFY(QTest::qWaitForWindowExposed(&node));
		QTRY_COMPARE_WITH_TIMEOUT(lane_strips(&node).size(), 3, 3000);
		QTest::qWait(100);
		const int usual = a->wave_height();
		QCOMPARE(b->wave_height(), usual);
		/* A's strip's lower edge dragged 40 px down. */
		QWidget *strip = lane_strips(&node).first();
		const QPoint edge(strip->width() / 2, strip->height() - 2);
		if (finger) {
			static QPointingDevice *touch = QTest::createTouchDevice();
			const QPoint at = strip->mapTo(&node, edge);
			QTest::touchEvent(node.windowHandle(), touch).press(0, at);
			QTest::touchEvent(node.windowHandle(), touch).move(0, at + QPoint(0, 20));
			QTest::touchEvent(node.windowHandle(), touch).move(0, at + QPoint(0, 40));
			QTest::touchEvent(node.windowHandle(), touch).release(0, at + QPoint(0, 40));
			QCoreApplication::processEvents();
		} else {
			QTest::mousePress(strip, Qt::LeftButton, {}, edge);
			QTest::mouseMove(strip, edge + QPoint(0, 20));
			QTest::mouseMove(strip, edge + QPoint(0, 40));
			QTest::mouseRelease(strip, Qt::LeftButton, {}, edge + QPoint(0, 40));
		}
		QTRY_VERIFY2_WITH_TIMEOUT(std::abs(a->wave_height() - (usual + 40)) <= 2, qPrintable(QStringLiteral("A %1 px high, from %2").arg(a->wave_height()).arg(usual)), 2000);
		QCOMPARE(b->wave_height(), usual);
		QTRY_VERIFY_WITH_TIMEOUT(std::abs(lane_strips(&node).first()->height() - a->height()) <= 2, 2000);
		/* B folded by its strip's button, and its strip with it. */
		QToolButton *fold = lane_strips(&node).at(1)->findChild<QToolButton *>(QStringLiteral("snurra-lane-fold"));
		QVERIFY(fold && fold->isVisible());
		if (finger) {
			QVERIFY(fold->width() >= 32 && fold->height() >= 32);
			static QPointingDevice *touch = QTest::createTouchDevice();
			const QPoint at = fold->mapTo(&node, fold->rect().center());
			QTest::touchEvent(node.windowHandle(), touch).press(0, at);
			QTest::qWait(30);
			QTest::touchEvent(node.windowHandle(), touch).release(0, at);
			QCoreApplication::processEvents();
		} else {
			QTest::mouseClick(fold, Qt::LeftButton);
		}
		QTRY_VERIFY_WITH_TIMEOUT(b->lane_folded() && b->wave_height() == b->folded_height(), 2000);
		QTRY_VERIFY_WITH_TIMEOUT(b->wave_height() < usual, 2000);
		QWidget *folded = lane_strips(&node).at(1);
		QWidget *mute = folded->findChild<QWidget *>(QStringLiteral("snurra-lane-mute"));
		QVERIFY(mute && !mute->isVisible());
		QToolButton *back = folded->findChild<QToolButton *>(QStringLiteral("snurra-lane-fold"));
		QVERIFY(back && back->isVisible() && folded->visibleRegion().boundingRect().contains(back->geometry()));
		/* Undone: unfolded; again: A as it was. */
		QTest::keyClick(&node, Qt::Key_Z, Qt::ControlModifier);
		QTRY_VERIFY_WITH_TIMEOUT(!b->lane_folded() && b->wave_height() == usual, 2000);
		QTest::keyClick(&node, Qt::Key_Z, Qt::ControlModifier);
		QTRY_COMPARE_WITH_TIMEOUT(a->wave_height(), usual, 2000);
		/* A waveform's foot, a mouse's: C 15 px lower. */
		if (!finger) {
			snurra_tile *c = nullptr;
			for (snurra_tile *one : node.findChildren<snurra_tile *>())
				if (one->state().row == 2) c = one;
			QWidget *wave = waveform_of(c);
			const QPoint foot(wave->width() / 2, wave->height() - 1);
			QTest::mousePress(wave, Qt::LeftButton, {}, foot);
			QTest::mouseMove(wave, foot + QPoint(0, -15));
			QTest::mouseRelease(wave, Qt::LeftButton, {}, foot + QPoint(0, -15));
			QTRY_VERIFY2_WITH_TIMEOUT(std::abs(c->wave_height() - (usual - 15)) <= 2, qPrintable(QString::number(c->wave_height())), 2000);
		}
	}
	/* Past a screen: scrolled, the window no taller than the screen. */
	qtkit_set_finger(0);
	snurra_node node;
	QList<snurra_tile *> tiles;
	for (int i = 0; i < 24; ++i) tiles << node.add_tile(placed(QStringLiteral("lane %1").arg(i), i, 0));
	node.move(0, 0);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	const int screen = node.screen()->availableGeometry().height();
	QScrollBar *down = node.findChild<QScrollBar *>(QStringLiteral("snurra-lanes-scroll"));
	QVERIFY(down);
	QTRY_VERIFY2_WITH_TIMEOUT(down->isVisible() && node.height() <= screen,
	                          qPrintable(QStringLiteral("the window %1 px high on a screen of %2, scroll bar %3").arg(node.height()).arg(screen).arg(down->isVisible())), 3000);
	QVERIFY(down->maximum() > 0);
	const int top_before = tiles.first()->y();
	QWheelEvent wheel(QPointF(tiles.first()->geometry().center()), node.mapToGlobal(tiles.first()->geometry().center()), QPoint(), QPoint(0, -120),
	                  Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
	QCoreApplication::sendEvent(&node, &wheel);
	QTRY_VERIFY2_WITH_TIMEOUT(down->value() > 0 && tiles.first()->y() < top_before, qPrintable(QStringLiteral("scrolled to %1").arg(down->value())), 2000);
	down->setValue(down->maximum());
	QTRY_VERIFY_WITH_TIMEOUT(tiles.last()->geometry().bottom() <= down->geometry().bottom() + 2 && tiles.last()->geometry().top() >= down->geometry().top(), 2000);
}

/*
 * Automation of a lane's EQ and filter (the register of 2026-12-27, the
 * holder's (1)): its strip's chooser shows the low part's curve on the
 * lane's waveforms; a click puts a point where it is -- its height a dB,
 * the foot a kill -- a drag moves one between its neighbours, as the
 * level's envelope is drawn; each a step to undo; the filter's chosen from
 * the window's menu, the top a high pass; the level's envelope left as it
 * was.
 */
void embed_test::a_lanes_eq_and_filter_are_drawn_along_it_and_undone() {
	const as_for_a_mouse mouse;
	QTest::qWait(50);
	snurra_node node;
	snurra_tile_state a_state = placed(QStringLiteral("a"), 0, 0), b_state = placed(QStringLiteral("b"), 1, 0);
	a_state.duration_us = b_state.duration_us = 8000000;
	snurra_tile *a = node.add_tile(a_state);
	node.add_tile(b_state);
	node.move(0, 0);
	node.resize(800, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_COMPARE_WITH_TIMEOUT(lane_strips(&node).size(), 2, 3000);
	/* The low part's curve, from the strip's chooser. */
	QToolButton *chooser = lane_strips(&node).first()->findChild<QToolButton *>(QStringLiteral("snurra-lane-curve"));
	QVERIFY(chooser && chooser->isVisible() && chooser->menu());
	QAction *low = nullptr;
	for (QAction *one : chooser->menu()->actions())
		if (one->objectName() == QStringLiteral("snurra-lane-curve-%1").arg(SNURRA_AUTO_LOW + 2)) low = one;
	QVERIFY(low);
	low->trigger();
	QTRY_COMPARE_WITH_TIMEOUT(a->curve_shown(), int(SNURRA_AUTO_LOW), 2000);
	QCOMPARE(chooser->text(), QStringLiteral("Low"));
	QWidget *wave = waveform_of(a);
	QVERIFY(wave);
	const int h = wave->height();
	auto y_of = [&](int curve, float value) { return int(std::lround((1 - snurra_tile::curve_height(curve, value)) * (h - 1))); };
	auto seconds = [](const QList<QPair<qint64, float>> &points, int i) { return double(points.at(i).first) / 1e6; };
	/* A point at 2 s, -12 dB; another at 6 s, a kill. */
	QTest::mouseClick(wave, Qt::LeftButton, {}, QPoint(wave->width() / 4, y_of(SNURRA_AUTO_LOW, -12)));
	QTRY_COMPARE_WITH_TIMEOUT(a->automation(SNURRA_AUTO_LOW).size(), 1, 2000);
	QVERIFY2(std::abs(a->automation(SNURRA_AUTO_LOW).first().second + 12) < 1.5, qPrintable(QString::number(a->automation(SNURRA_AUTO_LOW).first().second)));
	QTest::mouseClick(wave, Qt::LeftButton, {}, QPoint(wave->width() * 3 / 4, h - 1));
	QTRY_COMPARE_WITH_TIMEOUT(a->automation(SNURRA_AUTO_LOW).size(), 2, 2000);
	QCOMPARE(a->automation(SNURRA_AUTO_LOW).last().second, SNURRA_EQ_KILL);
	QVERIFY(std::abs(seconds(a->automation(SNURRA_AUTO_LOW), 1) - 6) < 0.2);
	/* The first dragged to 4 s, 0 dB. */
	const QPoint from(wave->width() / 4, y_of(SNURRA_AUTO_LOW, -12)), to(wave->width() / 2, y_of(SNURRA_AUTO_LOW, 0));
	QTest::mousePress(wave, Qt::LeftButton, {}, from);
	QTest::mouseMove(wave, (from + to) / 2);
	QTest::mouseMove(wave, to);
	QTest::mouseRelease(wave, Qt::LeftButton, {}, to);
	QTRY_VERIFY2_WITH_TIMEOUT(std::abs(seconds(a->automation(SNURRA_AUTO_LOW), 0) - 4) < 0.2, qPrintable(QString::number(seconds(a->automation(SNURRA_AUTO_LOW), 0))), 2000);
	QVERIFY2(std::abs(a->automation(SNURRA_AUTO_LOW).first().second) < 1, qPrintable(QString::number(a->automation(SNURRA_AUTO_LOW).first().second)));
	QVERIFY(a->envelope().isEmpty());
	/* Undone in turn: the drag, the kill, the first point. */
	node.setFocus();
	QTest::keyClick(&node, Qt::Key_Z, Qt::ControlModifier);
	QTRY_VERIFY_WITH_TIMEOUT(std::abs(seconds(a->automation(SNURRA_AUTO_LOW), 0) - 2) < 0.2, 2000);
	QTest::keyClick(&node, Qt::Key_Z, Qt::ControlModifier);
	QTRY_COMPARE_WITH_TIMEOUT(a->automation(SNURRA_AUTO_LOW).size(), 1, 2000);
	QTest::keyClick(&node, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
	QTRY_COMPARE_WITH_TIMEOUT(a->automation(SNURRA_AUTO_LOW).size(), 2, 2000);
	/* The filter, from the window's menu over the track: the top a high pass. */
	auto seen = std::make_shared<bool>(false);
	QTimer::singleShot(200, [seen] {
		QMenu *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
		if (!menu) return;
		for (QAction *action : menu->findChildren<QAction *>())
			if (action->objectName() == QStringLiteral("snurra-curve-%1").arg(SNURRA_AUTO_FILTER + 2) && !*seen) {
				*seen = true;
				action->trigger();
			}
		menu->close();
	});
	const QPoint over = wave->mapTo(&node, QPoint(wave->width() / 2, h / 2));
	QContextMenuEvent asked(QContextMenuEvent::Mouse, over, node.mapToGlobal(over));
	QCoreApplication::sendEvent(&node, &asked);
	QVERIFY(*seen);
	QTRY_COMPARE_WITH_TIMEOUT(a->curve_shown(), int(SNURRA_AUTO_FILTER), 2000);
	QTest::mouseClick(wave, Qt::LeftButton, {}, QPoint(wave->width() / 2, 0));
	QTRY_COMPARE_WITH_TIMEOUT(a->automation(SNURRA_AUTO_FILTER).size(), 1, 2000);
	QVERIFY(a->automation(SNURRA_AUTO_FILTER).first().second > 0.95f);
	QCOMPARE(a->automation(SNURRA_AUTO_LOW).size(), 2);
	/* None: the waveform seeks again. */
	node.show_lane_curve(0, snurra_tile::CURVE_NONE);
	QCOMPARE(a->curve_shown(), int(snurra_tile::CURVE_NONE));
}

/*
 * A lane's automation kept with the set (the register of 2026-12-27): each
 * curve drawn is its track's "automation" in the file, a kill the word,
 * and comes back as it was; a set with none drawn has no key.
 */
void embed_test::a_lanes_automation_is_kept_with_the_set() {
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	snurra_node node;
	snurra_tile *a = node.add_tile(placed(QStringLiteral("a"), 0, 0));
	node.add_tile(placed(QStringLiteral("b"), 1, 0));
	const QList<QPair<qint64, float>> low{ { 500000, 0.0f }, { 1500000, -12.0f }, { 3000000, SNURRA_EQ_KILL } };
	const QList<QPair<qint64, float>> filter{ { 1000000, 0.0f }, { 2000000, -0.6f } };
	a->set_automation(SNURRA_AUTO_LOW, low);
	a->set_automation(SNURRA_AUTO_FILTER, filter);
	const QString path = dir.filePath(QStringLiteral("drawn.snurraset"));
	QVERIFY(node.save_set(path));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::ReadOnly));
		const QJsonArray tracks = QJsonDocument::fromJson(file.readAll()).object().value(QStringLiteral("tracks")).toArray();
		const QJsonObject curves = tracks.at(0).toObject().value(QStringLiteral("automation")).toObject();
		QCOMPARE(curves.keys(), QStringList({ QStringLiteral("filter"), QStringLiteral("low") }));
		QCOMPARE(curves.value(QStringLiteral("low")).toArray().at(2).toArray().at(1).toString(), QStringLiteral("kill"));
		QVERIFY(!tracks.at(1).toObject().contains(QStringLiteral("automation")));
	}
	snurra_node opened;
	QVERIFY(opened.open_set(path, false));
	snurra_tile *back = nullptr;
	for (snurra_tile *one : opened.findChildren<snurra_tile *>())
		if (one->state().row == 0) back = one;
	QVERIFY(back);
	QCOMPARE(back->automation(SNURRA_AUTO_LOW), low);
	QCOMPARE(back->automation(SNURRA_AUTO_FILTER), filter);
	QVERIFY(back->automation(SNURRA_AUTO_MID).isEmpty());
	/* And through the wire, as a handover carries it. */
	QByteArray bytes;
	{
		QDataStream out(&bytes, QIODevice::WriteOnly);
		out << back->state();
	}
	snurra_tile_state read;
	QDataStream in(bytes);
	in >> read;
	QCOMPARE(in.status(), QDataStream::Ok);
	QCOMPARE(read.automation[SNURRA_AUTO_LOW], low);
}

/*
 * A lane's automation by a finger (the register of 2026-12-27): its
 * strip's chooser is a finger's size, a tap puts a point, and a finger's
 * drag a point's reach away takes it and moves it, as a mouse does.
 */
void embed_test::a_lanes_automation_is_drawn_by_a_finger() {
	struct reset {
		~reset() { qtkit_set_finger(-1); }
	} finger_back;
	qtkit_set_finger(1);
	QTest::qWait(50);
	snurra_node node;
	snurra_tile_state a_state = placed(QStringLiteral("a"), 0, 0), b_state = placed(QStringLiteral("b"), 1, 0);
	a_state.duration_us = b_state.duration_us = 8000000;
	snurra_tile *a = node.add_tile(a_state);
	node.add_tile(b_state);
	node.move(0, 0);
	node.resize(700, 400);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_COMPARE_WITH_TIMEOUT(lane_strips(&node).size(), 2, 3000);
	QTest::qWait(50);
	QToolButton *chooser = lane_strips(&node).first()->findChild<QToolButton *>(QStringLiteral("snurra-lane-curve"));
	QVERIFY(chooser && chooser->width() >= 32 && chooser->height() >= 32);
	node.show_lane_curve(0, SNURRA_AUTO_MID);
	QTest::qWait(50);
	QWidget *wave = waveform_of(a);
	QVERIFY(wave);
	const int h = wave->height();
	const int y = int(std::lround((1 - snurra_tile::curve_height(SNURRA_AUTO_MID, -6)) * (h - 1)));
	/* A tap at 2 s. */
	finger_along(wave, { QPoint(wave->width() / 4, y) });
	QTRY_COMPARE_WITH_TIMEOUT(a->automation(SNURRA_AUTO_MID).size(), 1, 2000);
	QVERIFY2(std::abs(a->automation(SNURRA_AUTO_MID).first().second + 6) < 2, qPrintable(QString::number(a->automation(SNURRA_AUTO_MID).first().second)));
	/* Taken 12 px off the point -- under a fingertip, past a mouse's reach
	 * -- and drawn to 4 s. */
	const QPoint near(wave->width() / 4 + 12, y);
	finger_along(wave, { near, near + QPoint(wave->width() / 8, 0), QPoint(wave->width() / 2, y) });
	QTRY_VERIFY2_WITH_TIMEOUT(a->automation(SNURRA_AUTO_MID).size() == 1 && std::abs(double(a->automation(SNURRA_AUTO_MID).first().first) / 1e6 - 4) < 0.3,
	                          qPrintable(QStringLiteral("%1 points, the first at %2 s").arg(a->automation(SNURRA_AUTO_MID).size())
	                                             .arg(double(a->automation(SNURRA_AUTO_MID).first().first) / 1e6)),
	                          2000);
}

/*
 * Automation of the lane's strip and the knob's colour (the register's (1)
 * of 2026-12-28): the strip's chooser has the lane level, the pan, the mute
 * and the colour beside the EQ's; by a mouse, the lane level's point is
 * its height's share of the strip's, the mute's a switch -- the lower half
 * muted, the upper heard -- and the pan's its height's place between the
 * sides; each a step to undo; kept with the set by their names; and by a
 * finger, a tap on the mute's lower half mutes from there.
 */
void embed_test::a_lanes_strip_and_colour_are_drawn_kept_and_undone() {
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	const QString path = dir.filePath(QStringLiteral("strip.snurraset"));
	{
		const as_for_a_mouse mouse;
		QTest::qWait(50);
		snurra_node node;
		snurra_tile_state a_state = placed(QStringLiteral("a"), 0, 0), b_state = placed(QStringLiteral("b"), 1, 0);
		a_state.duration_us = b_state.duration_us = 8000000;
		snurra_tile *a = node.add_tile(a_state);
		node.add_tile(b_state);
		node.move(0, 0);
		node.resize(800, 300);
		node.show();
		QVERIFY(QTest::qWaitForWindowExposed(&node));
		QTRY_COMPARE_WITH_TIMEOUT(lane_strips(&node).size(), 2, 3000);
		QToolButton *chooser = lane_strips(&node).first()->findChild<QToolButton *>(QStringLiteral("snurra-lane-curve"));
		QVERIFY(chooser && chooser->menu());
		QMap<int, QAction *> entries;
		for (QAction *one : chooser->menu()->actions())
			for (int which = SNURRA_AUTO_LANE_LEVEL; which < SNURRA_AUTOMATIONS; ++which)
				if (one->objectName() == QStringLiteral("snurra-lane-curve-%1").arg(which + 2)) entries[which] = one;
		QCOMPARE(entries.size(), int(SNURRA_AUTOMATIONS - SNURRA_AUTO_LANE_LEVEL));
		QCOMPARE(entries.value(SNURRA_AUTO_MUTE)->text(), QStringLiteral("Mute"));
		entries.value(SNURRA_AUTO_LANE_LEVEL)->trigger();
		QTRY_COMPARE_WITH_TIMEOUT(a->curve_shown(), int(SNURRA_AUTO_LANE_LEVEL), 2000);
		QCOMPARE(chooser->text(), QStringLiteral("Lane level"));
		QWidget *wave = waveform_of(a);
		QVERIFY(wave);
		const int h = wave->height();
		/* The lane level at half the strip's, 2 s in. */
		QTest::mouseClick(wave, Qt::LeftButton, {}, QPoint(wave->width() / 4, (h - 1) / 2));
		QTRY_COMPARE_WITH_TIMEOUT(a->automation(SNURRA_AUTO_LANE_LEVEL).size(), 1, 2000);
		QVERIFY2(std::abs(a->automation(SNURRA_AUTO_LANE_LEVEL).first().second - 0.5f) < 0.05f,
		         qPrintable(QString::number(a->automation(SNURRA_AUTO_LANE_LEVEL).first().second)));
		/* Muted at 4 s, the lower half; heard again at 6 s, the upper. */
		entries.value(SNURRA_AUTO_MUTE)->trigger();
		QTRY_COMPARE_WITH_TIMEOUT(a->curve_shown(), int(SNURRA_AUTO_MUTE), 2000);
		QTest::mouseClick(wave, Qt::LeftButton, {}, QPoint(wave->width() / 2, h * 3 / 4));
		QTRY_COMPARE_WITH_TIMEOUT(a->automation(SNURRA_AUTO_MUTE).size(), 1, 2000);
		QTest::mouseClick(wave, Qt::LeftButton, {}, QPoint(wave->width() * 3 / 4, h / 5));
		QTRY_COMPARE_WITH_TIMEOUT(a->automation(SNURRA_AUTO_MUTE).size(), 2, 2000);
		QCOMPARE(a->automation(SNURRA_AUTO_MUTE).first().second, 1.0f);
		QCOMPARE(a->automation(SNURRA_AUTO_MUTE).last().second, 0.0f);
		QVERIFY(std::abs(double(a->automation(SNURRA_AUTO_MUTE).first().first) / 1e6 - 4) < 0.2);
		/* The pan to the right at 6 s, from the window's own way in. */
		node.show_lane_curve(0, SNURRA_AUTO_PAN);
		QCOMPARE(chooser->text(), QStringLiteral("Pan"));
		QTest::mouseClick(wave, Qt::LeftButton, {}, QPoint(wave->width() * 3 / 4, 0));
		QTRY_COMPARE_WITH_TIMEOUT(a->automation(SNURRA_AUTO_PAN).size(), 1, 2000);
		QVERIFY(a->automation(SNURRA_AUTO_PAN).first().second > 0.95f);
		/* Undone: the pan, then the mute's second point. */
		node.setFocus();
		QTest::keyClick(&node, Qt::Key_Z, Qt::ControlModifier);
		QTRY_VERIFY_WITH_TIMEOUT(a->automation(SNURRA_AUTO_PAN).isEmpty(), 2000);
		QTest::keyClick(&node, Qt::Key_Z, Qt::ControlModifier);
		QTRY_COMPARE_WITH_TIMEOUT(a->automation(SNURRA_AUTO_MUTE).size(), 1, 2000);
		QTest::keyClick(&node, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
		QTRY_COMPARE_WITH_TIMEOUT(a->automation(SNURRA_AUTO_MUTE).size(), 2, 2000);
		a->set_automation(SNURRA_AUTO_COLOUR, { { 1000000, 0.0f }, { 2000000, -0.5f } });
		QVERIFY(node.save_set(path));
	}
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::ReadOnly));
		const QJsonArray tracks = QJsonDocument::fromJson(file.readAll()).object().value(QStringLiteral("tracks")).toArray();
		const QJsonObject curves = tracks.at(0).toObject().value(QStringLiteral("automation")).toObject();
		QCOMPARE(curves.keys(), QStringList({ QStringLiteral("colour"), QStringLiteral("lane_level"), QStringLiteral("mute") }));
	}
	snurra_node opened;
	QVERIFY(opened.open_set(path, false));
	snurra_tile *back = nullptr;
	for (snurra_tile *one : opened.findChildren<snurra_tile *>())
		if (one->state().row == 0) back = one;
	QVERIFY(back);
	QCOMPARE(back->automation(SNURRA_AUTO_MUTE).size(), 2);
	QCOMPARE(back->automation(SNURRA_AUTO_MUTE).first().second, 1.0f);
	QCOMPARE(back->automation(SNURRA_AUTO_COLOUR).last().second, -0.5f);
	QVERIFY(std::abs(back->automation(SNURRA_AUTO_LANE_LEVEL).first().second - 0.5f) < 0.05f);
	/* By a finger: a tap on the mute's lower half. */
	struct reset {
		~reset() { qtkit_set_finger(-1); }
	} finger_back;
	qtkit_set_finger(1);
	QTest::qWait(50);
	snurra_node node;
	snurra_tile_state a_state = placed(QStringLiteral("a"), 0, 0), b_state = placed(QStringLiteral("b"), 1, 0);
	a_state.duration_us = b_state.duration_us = 8000000;
	snurra_tile *a = node.add_tile(a_state);
	node.add_tile(b_state);
	node.move(0, 0);
	node.resize(700, 400);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_COMPARE_WITH_TIMEOUT(lane_strips(&node).size(), 2, 3000);
	QTest::qWait(50);
	node.show_lane_curve(0, SNURRA_AUTO_MUTE);
	QTest::qWait(50);
	QWidget *wave = waveform_of(a);
	QVERIFY(wave);
	finger_along(wave, { QPoint(wave->width() / 4, wave->height() * 3 / 4) });
	QTRY_COMPARE_WITH_TIMEOUT(a->automation(SNURRA_AUTO_MUTE).size(), 1, 2000);
	QCOMPARE(a->automation(SNURRA_AUTO_MUTE).first().second, 1.0f);
	QVERIFY(std::abs(double(a->automation(SNURRA_AUTO_MUTE).first().first) / 1e6 - 2) < 0.3);
}

/*
 * Automation onto the snap's grid, and a pencil (the register's (1) of
 * 2026-12-28): with snapping on and the grid a bar of 2 s, a point put at
 * 2.6 s lands on 2 s, and one moved to 5.3 s on 6 s; with Shift held, as a
 * lane's move, it stays where it is put. B takes the pencil -- the strip's
 * chooser says so -- and a drag along a straight line keeps its ends and
 * hardly more, along a V its three corners and hardly more, the curve's
 * points outside the way left as they were; with snapping on, every point
 * drawn is on the grid; a drag is one step to undo; and a finger draws as
 * the mouse does.
 */
void embed_test::a_lanes_points_snap_and_a_pencil_draws_through_many() {
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("player/snap"));
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("player/snap_grid"));
	snurra_beat_grid grid;
	grid.rate = 48000;
	grid.period = 24000;   /* half a second: a bar is 2 s */
	grid.first = 0;
	auto seconds = [](const QList<QPair<qint64, float>> &points, int i) { return double(points.at(i).first) / 1e6; };
	auto made = [&](snurra_node &node, int width) {
		snurra_tile_state a_state = placed(QStringLiteral("a"), 0, 0), b_state = placed(QStringLiteral("b"), 1, 0);
		a_state.duration_us = b_state.duration_us = 8000000;
		snurra_tile *a = node.add_tile(a_state);
		snurra_tile *b = node.add_tile(b_state);
		a->set_beats(grid);
		b->set_beats(grid);
		node.move(0, 0);
		node.resize(width, 400);
		node.show();
		return a;
	};
	{
		const as_for_a_mouse mouse;
		QTest::qWait(50);
		snurra_node node;
		snurra_tile *a = made(node, 900);
		QVERIFY(QTest::qWaitForWindowExposed(&node));
		QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0 && lane_strips(&node).size() == 2, 3000);
		node.set_snap_grid(snurra_node::snap_grid::bar);
		QVERIFY(node.snaps());
		node.show_lane_curve(0, SNURRA_AUTO_LOW);
		QWidget *wave = waveform_of(a);
		QVERIFY(wave);
		const int w = wave->width(), h = wave->height();
		auto x_at = [w](double s) { return int(std::lround(s / 8 * w)); };
		QTest::mouseClick(wave, Qt::LeftButton, {}, QPoint(x_at(2.6), h / 2));
		QTRY_COMPARE_WITH_TIMEOUT(a->automation(SNURRA_AUTO_LOW).size(), 1, 2000);
		QVERIFY2(std::abs(seconds(a->automation(SNURRA_AUTO_LOW), 0) - 2) < 0.01, qPrintable(QString::number(seconds(a->automation(SNURRA_AUTO_LOW), 0))));
		/* Dragged: onto the grid as it goes. */
		const QPoint from(x_at(2), h / 2), to(x_at(5.3), h / 3);
		QTest::mousePress(wave, Qt::LeftButton, {}, from);
		QTest::mouseMove(wave, (from + to) / 2);
		QTest::mouseMove(wave, to);
		QTest::mouseRelease(wave, Qt::LeftButton, {}, to);
		QTRY_VERIFY2_WITH_TIMEOUT(std::abs(seconds(a->automation(SNURRA_AUTO_LOW), 0) - 6) < 0.01, qPrintable(QString::number(seconds(a->automation(SNURRA_AUTO_LOW), 0))), 2000);
		/* Shift: where it is put. */
		QTest::mouseClick(wave, Qt::LeftButton, Qt::ShiftModifier, QPoint(x_at(3.3), h / 2));
		QTRY_COMPARE_WITH_TIMEOUT(a->automation(SNURRA_AUTO_LOW).size(), 2, 2000);
		QVERIFY2(std::abs(seconds(a->automation(SNURRA_AUTO_LOW), 0) - 3.3) < 0.1, qPrintable(QString::number(seconds(a->automation(SNURRA_AUTO_LOW), 0))));
		/* The pencil, by its key; the chooser says it is taken. */
		node.setFocus();
		QTest::keyClick(&node, Qt::Key_B);
		QVERIFY(node.pencil());
		QAction *pencil = lane_strips(&node).first()->findChild<QAction *>(QStringLiteral("snurra-lane-pencil"));
		QVERIFY(pencil);
		QTRY_VERIFY_WITH_TIMEOUT(pencil->isChecked(), 2000);
		node.set_snap(false);
		node.show_lane_curve(0, SNURRA_AUTO_LANE_LEVEL);
		a->set_automation(SNURRA_AUTO_LANE_LEVEL, { { 7800000, 0.25f } });
		auto draw = [&](const QList<QPoint> &way) {
			QTest::mousePress(wave, Qt::LeftButton, {}, way.first());
			for (int i = 1; i < way.size(); ++i) QTest::mouseMove(wave, way.at(i));
			QTest::mouseRelease(wave, Qt::LeftButton, {}, way.last());
		};
		/* A straight line from 1 s at the top to 5 s at the foot. */
		QList<QPoint> straight;
		for (int i = 0; i <= 40; ++i) straight << QPoint(x_at(1 + 4.0 * i / 40), int(std::lround((h - 1) * i / 40.0)));
		draw(straight);
		QTRY_VERIFY_WITH_TIMEOUT(a->automation(SNURRA_AUTO_LANE_LEVEL).size() >= 3, 2000);
		QList<QPair<qint64, float>> level = a->automation(SNURRA_AUTO_LANE_LEVEL);
		qInfo("a straight line of 41 points kept as %lld", (long long)level.size());
		QVERIFY2(level.size() <= 4, qPrintable(QString::number(level.size())));
		QVERIFY(std::abs(seconds(level, 0) - 1) < 0.1 && level.first().second > 0.97f);
		QVERIFY(std::abs(seconds(level, int(level.size()) - 2) - 5) < 0.1 && level.at(level.size() - 2).second < 0.03f);
		/* The point past the way, as it was. */
		QCOMPARE(level.last(), qMakePair(qint64(7800000), 0.25f));
		/* A V over the line's middle: its corners, and the line's ends
		 * outside the way kept. */
		QList<QPoint> vee;
		for (int i = 0; i <= 40; ++i) {
			const double along = 2 + 2.0 * i / 40;
			vee << QPoint(x_at(along), int(std::lround((h - 1) * (i <= 20 ? i / 20.0 : (40 - i) / 20.0))));
		}
		draw(vee);
		QTRY_VERIFY_WITH_TIMEOUT(a->automation(SNURRA_AUTO_LANE_LEVEL) != level, 2000);
		level = a->automation(SNURRA_AUTO_LANE_LEVEL);
		qInfo("a V of 41 points, over a line: %lld points", (long long)level.size());
		QVERIFY2(level.size() >= 5 && level.size() <= 8, qPrintable(QString::number(level.size())));
		QVERIFY(std::abs(seconds(level, 0) - 1) < 0.1);
		bool foot = false;
		for (const auto &point : level) foot = foot || (std::abs(double(point.first) / 1e6 - 3) < 0.15 && point.second < 0.05f);
		QVERIFY(foot);
		/* One step to undo: the line again. */
		QTest::keyClick(&node, Qt::Key_Z, Qt::ControlModifier);
		QTRY_VERIFY_WITH_TIMEOUT(a->automation(SNURRA_AUTO_LANE_LEVEL).size() <= 4, 2000);
		/* Snapping on: everything the pencil draws on the grid. */
		node.set_snap(true);
		node.show_lane_curve(0, SNURRA_AUTO_MID);
		QList<QPoint> wave_way;
		for (int i = 0; i <= 60; ++i) wave_way << QPoint(x_at(0.5 + 7.0 * i / 60), int(std::lround((h - 1) * (0.5 + 0.45 * std::sin(i / 6.0)))));
		draw(wave_way);
		QTRY_VERIFY_WITH_TIMEOUT(!a->automation(SNURRA_AUTO_MID).isEmpty(), 2000);
		for (const auto &point : a->automation(SNURRA_AUTO_MID)) {
			const double s = double(point.first) / 1e6;
			QVERIFY2(std::abs(s / 2 - std::round(s / 2)) < 0.01, qPrintable(QString::number(s)));
		}
		/* The pencil's shapes, from the chooser's menu: a square from 1 s
		 * to 7 s, a cycle to each bar of 2 s, on the grid at both ends. */
		QMenu *shapes = lane_strips(&node).first()->findChild<QMenu *>(QStringLiteral("snurra-pencil-shapes"));
		QVERIFY(shapes && shapes->actions().size() == snurra_tile::PENCIL_SHAPES);
		auto shape = [&](int which) {
			node.set_pencil(false);
			shapes->actions().at(which)->trigger();
			QVERIFY(node.pencil());   /* one chosen takes the pencil */
			QCOMPARE(node.pencil_shape(), which);
			a->set_automation(SNURRA_AUTO_LANE_LEVEL, {});
		};
		node.show_lane_curve(0, SNURRA_AUTO_LANE_LEVEL);
		auto pull = [&](double from_s, int from_y, double to_s, int to_y) {
			/* As wide as it is now: the strips have been laid out since. */
			auto x_now = [&](double s) { return int(std::lround(s / 8 * wave->width())); };
			draw({ QPoint(x_now(from_s), from_y), QPoint(x_now((from_s + to_s) / 2), (from_y + to_y) / 2), QPoint(x_now(to_s), to_y) });
			return a->automation(SNURRA_AUTO_LANE_LEVEL);
		};
		auto at = [&](double s) {
			const QList<QPair<qint64, float>> points = a->automation(SNURRA_AUTO_LANE_LEVEL);
			const double us = s * 1e6;
			for (int i = 1; i < points.size(); ++i) {
				const double left = double(points.at(i - 1).first), right = double(points.at(i).first);
				if (us < left || us > right || right <= left) continue;
				return points.at(i - 1).second + (us - left) / (right - left) * (points.at(i).second - points.at(i - 1).second);
			}
			return points.isEmpty() ? -1.0 : double(us < double(points.first().first) ? points.first().second : points.last().second);
		};
		shape(snurra_tile::PENCIL_SQUARE);
		level = pull(0.2, h - 1, 6.1, 0);
		qInfo("a square over three bars: %lld points", (long long)level.size());
		QCOMPARE(level.size(), 12);
		for (int bar = 0; bar < 3; ++bar) {
			QVERIFY2(at(bar * 2 + 0.5) < 0.03, qPrintable(QString::number(at(bar * 2 + 0.5))));
			QVERIFY2(at(bar * 2 + 1.5) > 0.97, qPrintable(QString::number(at(bar * 2 + 1.5))));
		}
		/* No edge within one sample, which would click: 5 ms each. */
		for (int i = 1; i < level.size(); ++i)
			QVERIFY2(level.at(i).second == level.at(i - 1).second || std::abs(level.at(i).first - level.at(i - 1).first - 5000) <= 2,
			         qPrintable(QStringLiteral("%1 us after %2").arg(level.at(i).first - level.at(i - 1).first).arg(level.at(i - 1).first)));
		shape(snurra_tile::PENCIL_SAW);
		level = pull(0.2, h - 1, 6.1, 0);
		QCOMPARE(level.size(), 6);
		for (int bar = 0; bar < 3; ++bar) QVERIFY2(std::abs(at(bar * 2 + 1) - 0.5) < 0.03, qPrintable(QString::number(at(bar * 2 + 1))));
		QVERIFY(at(1.95) > 0.9 && at(2.05) < 0.1);
		shape(snurra_tile::PENCIL_SINE);
		level = pull(0.2, h - 1, 6.1, 0);
		QCOMPARE(level.size(), 25);
		for (int i = 0; i <= 60; ++i) {
			const double s = i / 10.0, wanted = (1 - std::cos(M_PI * s)) / 2;
			QVERIFY2(std::abs(at(s) - wanted) < 0.07, qPrintable(QStringLiteral("%1 s: %2, a sine has %3").arg(s).arg(at(s)).arg(wanted)));
		}
		/* A ramp drawn leftwards is the same ramp: two points. */
		shape(snurra_tile::PENCIL_RAMP);
		level = pull(6.1, 0, 2.2, h - 1);
		QCOMPARE(level.size(), 2);
		QVERIFY(std::abs(seconds(level, 0) - 2) < 0.01 && std::abs(seconds(level, 1) - 6) < 0.01);
		QVERIFY(level.first().second < 0.03f && level.last().second > 0.97f);
		/* A sixteenth's step over the whole track would be 256 points:
		 * its cycles longer, no more than a curve holds. */
		node.set_snap_grid(snurra_node::snap_grid::sixteenth);
		shape(snurra_tile::PENCIL_SQUARE);
		level = pull(0, h - 1, 7.9, 0);
		qInfo("a square of sixteenths over 8 s: %lld points", (long long)level.size());
		QVERIFY2(level.size() > 20 && level.size() <= 64, qPrintable(QString::number(level.size())));
		shape(snurra_tile::PENCIL_HAND);
		node.set_pencil(false);
		QVERIFY(!pencil->isChecked() || !node.pencil());
	}
	/* By a finger: the pencil's line drawn as the mouse's. */
	struct reset {
		~reset() { qtkit_set_finger(-1); }
	} finger_back;
	qtkit_set_finger(1);
	QTest::qWait(50);
	snurra_node node;
	snurra_tile *a = made(node, 700);
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0 && lane_strips(&node).size() == 2, 3000);
	QTest::qWait(50);
	node.set_snap(false);
	node.set_pencil(true);
	node.show_lane_curve(0, SNURRA_AUTO_LANE_LEVEL);
	QTest::qWait(50);
	QWidget *wave = waveform_of(a);
	QVERIFY(wave);
	const int w = wave->width(), h = wave->height();
	QList<QPoint> way;
	for (int i = 0; i <= 20; ++i) way << QPoint(int(std::lround(w * (0.125 + 0.5 * i / 20))), int(std::lround((h - 1) * i / 20.0)));
	finger_along(wave, way);
	QTRY_VERIFY_WITH_TIMEOUT(a->automation(SNURRA_AUTO_LANE_LEVEL).size() >= 2, 2000);
	const QList<QPair<qint64, float>> level = a->automation(SNURRA_AUTO_LANE_LEVEL);
	qInfo("a finger's line of 21 points kept as %lld", (long long)level.size());
	QVERIFY2(level.size() <= 3, qPrintable(QString::number(level.size())));
	QVERIFY(level.first().second > 0.9f && level.last().second < 0.1f);
}

/*
 * The crossfade's other half a handle of its own (the register of
 * 2026-12-27; it followed the fade in until then): B's fade in over A's
 * lane makes A fall over the same five seconds, a diamond at its end on
 * A; pulled -- by a mouse, then a finger -- A falls over longer, B's fade
 * in as it was; undone, as before; and B's fade in moved keeps A's own.
 */
void embed_test::a_crossfades_other_half_has_a_handle_of_its_own() {
	struct reset {
		~reset() { qtkit_set_finger(-1); }
	} finger_back;
	qtkit_set_finger(0);
	QTest::qWait(50);
	snurra_node node;
	snurra_tile_state a_state = placed(QStringLiteral("a"), 0, 0);
	snurra_tile_state b_state = placed(QStringLiteral("b"), 1, 0);
	a_state.duration_us = 60000000;
	b_state.duration_us = 20000000;
	b_state.lane_start_us = 20000000;
	snurra_tile *a = node.add_tile(a_state);
	snurra_tile *b = node.add_tile(b_state);
	node.move(0, 0);
	node.resize(900, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0 && b->length_frames() > 0, 3000);
	QWidget *a_wave = waveform_of(a);
	QWidget *b_wave = waveform_of(b);
	QTRY_VERIFY_WITH_TIMEOUT(b_wave->hasMouseTracking(), 2000);
	auto gain_at = [](const QList<QPair<qint64, float>> &points, qint64 us) {
		if (points.isEmpty()) return 1.0;
		if (us <= points.first().first) return double(points.first().second);
		for (int i = 1; i < points.size(); ++i)
			if (us <= points.at(i).first) {
				const double t = double(us - points.at(i - 1).first) / double(std::max<qint64>(1, points.at(i).first - points.at(i - 1).first));
				return points.at(i - 1).second + t * (points.at(i).second - points.at(i - 1).second);
			}
		return double(points.last().second);
	};
	auto press = [&](QWidget *wave, QPointF from, double to_x) {
		node.windowHandle()->requestActivate();
		const QPoint at = wave->mapTo(&node, from.toPoint()), to = wave->mapTo(&node, QPoint(int(to_x), int(from.y())));
		QTest::mousePress(node.windowHandle(), Qt::LeftButton, {}, at);
		QTest::mouseMove(node.windowHandle(), (at + to) / 2);
		QTest::mouseMove(node.windowHandle(), to);
		QTest::mouseRelease(node.windowHandle(), Qt::LeftButton, {}, to);
		QCoreApplication::processEvents();
	};
	/* B's fade in, five seconds: A falls 20 to 25 s, its handle there. */
	press(b_wave, QPointF(3, 4), 0.25 * b_wave->width());
	QTRY_VERIFY_WITH_TIMEOUT(gain_at(a->envelope(), 25100000) < 0.01, 2000);
	QVERIFY(std::abs(a->cross_end_us() - 25000000) < 300000);
	QCOMPARE(b->cross_end_us(), qint64(-1));
	const auto b_faded = b->envelope();
	/* A's handle pulled by a mouse to 30 s: A falls over ten. */
	const double per_s = a_wave->width() / 60.0;
	press(a_wave, QPointF(25 * per_s, 4), 30 * per_s);
	QTRY_VERIFY2_WITH_TIMEOUT(std::abs(a->cross_end_us() - 30000000) < 400000, qPrintable(QString::number(a->cross_end_us())), 2000);
	QVERIFY2(std::abs(gain_at(a->envelope(), 25000000) - std::cos(M_PI / 4)) < 0.08, qPrintable(QString::number(gain_at(a->envelope(), 25000000))));
	QVERIFY(gain_at(a->envelope(), 30500000) < 0.01);
	QCOMPARE(b->envelope(), b_faded);
	/* Undone: as the fade in, again. */
	node.setFocus();
	QTest::keyClick(&node, Qt::Key_Z, Qt::ControlModifier);
	QTRY_VERIFY_WITH_TIMEOUT(std::abs(a->cross_end_us() - 25000000) < 300000, 2000);
	/* By a finger: to 35 s. */
	qtkit_set_finger(1);
	QTest::qWait(50);
	a_wave->update();
	b_wave->update();
	QTest::qWait(50);
	/* Measured again: the undo may fit the window anew. */
	const double now_per_s = a_wave->width() / 60.0;
	finger_along(a_wave, { QPoint(int(25 * now_per_s), 6), QPoint(int(28 * now_per_s), 6), QPoint(int(35 * now_per_s), 6) });
	QTRY_VERIFY2_WITH_TIMEOUT(std::abs(a->cross_end_us() - 35000000) < 500000, qPrintable(QString::number(a->cross_end_us())), 2000);
	QCOMPARE(b->envelope(), b_faded);
	/* B's fade in made longer: A keeps its own fifteen seconds. */
	qtkit_set_finger(0);
	QTest::qWait(50);
	b->set_fade(true, 8000000);
	emit b->fade_set(b, true, b->fade_in_us(), true);
	QTRY_VERIFY2_WITH_TIMEOUT(std::abs(a->cross_end_us() - 35000000) < 500000, qPrintable(QString::number(a->cross_end_us())), 2000);
}

/*
 * Markers through a handover (the register of 2026-12-27): a track pulled
 * out into a window of its own takes copies of the markers over its
 * stretch, where it now begins, the set it left keeping them; a whole
 * window merged into another brings every marker, beside the taker's own,
 * one already there kept once; a handover given up takes back what it
 * brought.
 */
void embed_test::markers_go_with_their_tracks_between_windows() {
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	QStringList paths;
	for (int i = 0; i < 3; ++i) {
		paths << dir.filePath(QStringLiteral("%1.wav").arg(i));
		QFile file(paths.last());
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000 * 8));
	}
	auto names = [](const snurra_node &node) {
		QStringList found;
		for (const snurra_node::marker_t &one : node.markers()) found << QStringLiteral("%1@%2").arg(one.name).arg(double(one.at_us) / 1e6, 0, 'f', 1);
		return found.join(QLatin1Char(' '));
	};
	snurra_node giver;
	QVERIFY(giver.listen());
	snurra_tile *a = giver.add_tile(placed(paths.at(0), 0, 0));
	snurra_tile_state b_state = placed(paths.at(1), 1, 0);
	b_state.lane_start_us = 4000000;
	snurra_tile *b = giver.add_tile(b_state);
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0 && b->length_frames() > 0, 3000);
	giver.add_marker(2000000, QStringLiteral("Intro"));
	giver.add_marker(6000000, QStringLiteral("Drop"));
	giver.add_marker(13000000, QStringLiteral("Out"));
	/* B, 4 to 12 s, pulled out: Drop with it, 2 s into it. */
	snurra_node alone;
	QVERIFY(alone.listen());
	giver.merge_into(alone.socket_path(), 1);   /* B, the second added */
	QTRY_VERIFY_WITH_TIMEOUT(alone.tile_count() == 1 && giver.tile_count() == 1, 5000);
	QCOMPARE(names(alone), QStringLiteral("Drop@2.0"));
	QCOMPARE(names(giver), QStringLiteral("Intro@2.0 Drop@6.0 Out@13.0"));
	/* The rest of the set merged into a window with markers of its own. */
	snurra_node taker;
	QVERIFY(taker.listen());
	taker.add_tile(placed(paths.at(2), 0, 0));
	taker.add_marker(1000000, QStringLiteral("Mine"));
	taker.add_marker(6000000, QStringLiteral("Drop"));
	giver.merge_into(taker.socket_path());
	QTRY_COMPARE_WITH_TIMEOUT(taker.tile_count(), 2, 5000);
	QCOMPARE(names(taker), QStringLiteral("Mine@1.0 Intro@2.0 Drop@6.0 Out@13.0"));
	/* An offer given up: what it brought goes with it. */
	snurra_tile_state late = placed(paths.at(0), 0, 0);
	late.sampled_at_us = snurra_clock_us();
	snurra_wire::message offer;
	offer.type = snurra_wire::OFFER;
	offer.token = QStringLiteral("given-up");
	offer.states << late;
	offer.markers << qMakePair(qint64(3000000), QStringLiteral("Gone"));
	QLocalSocket other;
	other.connectToServer(taker.socket_path());
	QVERIFY(other.waitForConnected(2000));
	other.write(snurra_wire::encode(offer));
	other.flush();
	QTRY_COMPARE_WITH_TIMEOUT(taker.tile_count(), 3, 3000);
	QVERIFY2(names(taker).contains(QStringLiteral("Gone@3.0")), qPrintable(names(taker)));
	snurra_wire::message abort;
	abort.type = snurra_wire::ABORT;
	abort.token = offer.token;
	other.write(snurra_wire::encode(abort));
	other.flush();
	QTRY_COMPARE_WITH_TIMEOUT(taker.tile_count(), 2, 3000);
	QCOMPARE(names(taker), QStringLiteral("Mine@1.0 Intro@2.0 Drop@6.0 Out@13.0"));
}

/*
 * The window's size grip and the bottom lane's last track (the register
 * of 2026-12-27: with the control panel closed the grip stood over that
 * track's end trim handle, which could not be taken there): the handle
 * is what is under the pointer at it, and is pulled in there by a mouse
 * and by a finger; the grip is still in the window's lower right. In the
 * drawers' look, a desktop's, the window cut to its tracks -- where it
 * was -- and the square one.
 */
void embed_test::the_size_grip_leaves_the_bottom_lanes_end_trim_handle() {
	struct reset {
		~reset() {
			qtkit_set_finger(-1);
			qunsetenv("SNURRA_LAYOUT");
		}
	} finger_back;
	for (const char *look : { "drawers", "square" })
		for (const bool by_finger : { false, true }) {
			qputenv("SNURRA_LAYOUT", look);
			qtkit_set_finger(by_finger ? 1 : 0);
			QTest::qWait(50);
			snurra_node node;
			snurra_tile_state a_state = placed(QStringLiteral("a"), 0, 0), b_state = placed(QStringLiteral("b"), 1, 0);
			a_state.duration_us = b_state.duration_us = 8000000;
			snurra_tile *a = node.add_tile(a_state);
			snurra_tile *b = node.add_tile(b_state);
			node.move(0, 0);
			node.resize(800, 300);
			node.show();
			QVERIFY(QTest::qWaitForWindowExposed(&node));
			QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0 && b->length_frames() > 0, 3000);
			QTest::qWait(100);
			QVERIFY(!a->controls() && !b->controls());
			QSizeGrip *grip = node.findChild<QSizeGrip *>(QString(), Qt::FindDirectChildrenOnly);
			QVERIFY(grip && grip->isVisible());
			QWidget *wave = waveform_of(b);
			QVERIFY(wave);
			/* Its end handle's corner, where a hand takes it. */
			const QPoint corner(wave->width() - (by_finger ? 7 : 3), wave->height() - (by_finger ? 7 : 3));
			const QPoint in_window = wave->mapTo(&node, corner);
			QTRY_VERIFY2_WITH_TIMEOUT(!grip->geometry().contains(in_window),
			                          qPrintable(QStringLiteral("%7: the grip %1,%2 %3x%4 over the handle at %5,%6")
			                                             .arg(grip->x()).arg(grip->y()).arg(grip->width()).arg(grip->height())
			                                             .arg(in_window.x()).arg(in_window.y()).arg(QLatin1String(look))),
			                          2000);
			QVERIFY(node.childAt(in_window) == wave || wave->isAncestorOf(node.childAt(in_window)));
			/* Still the lower right's grip. */
			QVERIFY(grip->geometry().center().x() > node.width() / 2 && grip->geometry().center().y() > node.height() / 2);
			/* Pulled in by two seconds, through the window as a hand would. */
			const int across = int(wave->width() * 2.0 / 8.0);
			if (by_finger) {
				finger_along(wave, { corner, corner - QPoint(across / 2, 0), corner - QPoint(across, 0) });
			} else {
				QWindow *window = node.windowHandle();
				QTest::mousePress(window, Qt::LeftButton, {}, in_window);
				QTest::mouseMove(window, in_window - QPoint(across / 2, 0));
				QTest::mouseMove(window, in_window - QPoint(across, 0));
				QTest::mouseRelease(window, Qt::LeftButton, {}, in_window - QPoint(across, 0));
			}
			QTRY_VERIFY2_WITH_TIMEOUT(b->state().end_us > 0 && std::abs(b->state().end_us - 6000000) < 400000,
			                          qPrintable(QStringLiteral("B ends at %1 us").arg(b->state().end_us)), 2000);
		}
}

/*
 * Lanes' heights and folds kept with the set (the register of 2026-12-27,
 * its (2)): a lane made higher and one folded come back so from the
 * set's file, below what is there where it joins; a lane as usual is no
 * entry, and a set of none has no key.
 */
void embed_test::lanes_heights_and_folds_are_kept_with_the_set() {
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	snurra_node node;
	snurra_tile *a = node.add_tile(placed(QStringLiteral("a"), 0, 0));
	snurra_tile *b = node.add_tile(placed(QStringLiteral("b"), 1, 0));
	node.add_tile(placed(QStringLiteral("b2"), 1, 1));
	node.add_tile(placed(QStringLiteral("c"), 2, 0));
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	const int usual = a->usual_wave_height();
	node.set_lane_height(0, usual + 30);
	node.fold_lane(1, true);
	QVERIFY(b->lane_folded());
	const QString path = dir.filePath(QStringLiteral("looks.snurraset"));
	QVERIFY(node.save_set(path));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::ReadOnly));
		const QJsonArray looks = QJsonDocument::fromJson(file.readAll()).object().value(QStringLiteral("lanes")).toArray();
		QCOMPARE(looks.size(), 2);   /* C, as usual, is none */
	}
	auto row_of = [](snurra_node &in, int row) {
		QList<snurra_tile *> found;
		for (snurra_tile *one : in.findChildren<snurra_tile *>())
			if (one->state().row == row) found << one;
		return found;
	};
	snurra_node opened;
	QVERIFY(opened.open_set(path, false));
	opened.show();
	QVERIFY(QTest::qWaitForWindowExposed(&opened));
	QTRY_COMPARE_WITH_TIMEOUT(row_of(opened, 0).first()->wave_height(), usual + 30, 2000);
	for (snurra_tile *one : row_of(opened, 1)) QVERIFY(one->lane_folded() && one->wave_height() == one->folded_height());
	QCOMPARE(row_of(opened, 2).first()->wave_height(), usual);
	QVERIFY(!row_of(opened, 2).first()->lane_folded());
	/* Joining a window of one lane: one lane further down. */
	snurra_node joined;
	joined.add_tile(placed(QStringLiteral("here"), 0, 0));
	joined.show();
	QVERIFY(QTest::qWaitForWindowExposed(&joined));
	QVERIFY(joined.open_set(path, false));
	QTRY_COMPARE_WITH_TIMEOUT(row_of(joined, 1).first()->wave_height(), usual + 30, 2000);
	QVERIFY(row_of(joined, 2).first()->lane_folded());
	QCOMPARE(row_of(joined, 0).first()->wave_height(), usual);
	/* None changed: no key. */
	snurra_node plain;
	plain.add_tile(placed(QStringLiteral("d"), 0, 0));
	const QString none = dir.filePath(QStringLiteral("plain.snurraset"));
	QVERIFY(plain.save_set(none));
	QFile file(none);
	QVERIFY(file.open(QIODevice::ReadOnly));
	QVERIFY(!QJsonDocument::fromJson(file.readAll()).object().contains(QStringLiteral("lanes")));
}

/*
 * A meter at each lane's strip, and a pan (the evaluation of 2026-12-24:
 * an arranger's track head has both): the meter reads what the lane adds
 * to the mix, as heard -- a lane muted reads nothing; the pan, kept on the
 * lane's first track as its level is, is heard by its decks, carried by a
 * handover and a set file, and heard by a render.
 */
void embed_test::a_lanes_strip_has_a_meter_and_a_pan() {
	const as_for_a_mouse mouse;
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	QStringList paths;
	for (int i = 0; i < 2; ++i) {
		paths << dir.filePath(QStringLiteral("%1.wav").arg(i));
		QFile file(paths.last());
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 6, [i](int at) { return int(8000 * std::sin(at * 0.02 * (i + 1))); }));
	}
	snurra_node node;
	QList<snurra_tile *> tiles;
	for (int i = 0; i < 2; ++i) tiles << node.add_tile(placed(paths.at(i), i, 0));
	node.resize(700, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_COMPARE_WITH_TIMEOUT(lane_strips(&node).size(), 2, 3000);
	QTRY_VERIFY_WITH_TIMEOUT(tiles.at(0)->length_frames() > 0 && tiles.at(1)->length_frames() > 0, 3000);
	const QList<QWidget *> strips = lane_strips(&node);
	QWidget *meter_a = strips.at(0)->findChild<QWidget *>(QStringLiteral("snurra-lane-meter"));
	QWidget *meter_b = strips.at(1)->findChild<QWidget *>(QStringLiteral("snurra-lane-meter"));
	QDial *pan_a = strips.at(0)->findChild<QDial *>(QStringLiteral("snurra-lane-pan"));
	QToolButton *mute_b = strips.at(1)->findChild<QToolButton *>(QStringLiteral("snurra-lane-mute"));
	QVERIFY(meter_a && meter_b && pan_a && mute_b);
	/* Shown once the strips are laid out, which a busy machine does a
	 * tick after they are made. */
	QTRY_VERIFY_WITH_TIMEOUT(meter_a->isVisible() && pan_a->isVisible(), 3000);
	/* Beside the strip's buttons, within it, and as high as it. */
	QVERIFY(meter_a->geometry().left() >= mute_b->geometry().right());
	QVERIFY(meter_a->height() >= strips.at(0)->height() - 6);
	if (qEnvironmentVariableIsSet("SNURRA_SHOTS")) node.grab().save(QStringLiteral("%1/meter-still.png").arg(qEnvironmentVariable("SNURRA_SHOTS")));
	QTest::mouseClick(mute_b, Qt::LeftButton);
	tiles.at(0)->request_playing(true);
	QTRY_VERIFY_WITH_TIMEOUT(tiles.at(0)->playing() && tiles.at(1)->playing(), 3000);
	/* 8000 of 32768 is some -12 dBFS. A meter not yet fed has no
	 * reading at all, which toDouble() takes for 0 dB: the wait passed at
	 * once and the hold was asked of nothing (the NAS, 2026-12-25). */
	QTRY_VERIFY_WITH_TIMEOUT(meter_a->property("level_db").isValid() && meter_a->property("level_db").toDouble() > -20, 3000);
	QVERIFY2(meter_a->property("hold_db").toDouble() > -20 && meter_a->property("hold_db").toDouble() < -6, qPrintable(meter_a->property("hold_db").toString()));
	QVERIFY2(meter_b->property("level_db").toDouble() <= -47.9, qPrintable(meter_b->property("level_db").toString()));
	if (qEnvironmentVariableIsSet("SNURRA_SHOTS")) node.grab().save(QStringLiteral("%1/meter-playing.png").arg(qEnvironmentVariable("SNURRA_SHOTS")));
	tiles.at(0)->request_playing(false);
	QTest::mouseClick(mute_b, Qt::LeftButton);
	/* All the way left: its decks' right side silent; a double-click puts
	 * it back in the middle. */
	pan_a->setValue(-100);
	QCOMPARE(tiles.at(0)->state().lane_pan, -100);
	QCOMPARE(tiles.at(0)->deck()->pan(), -1.0f);
	QCOMPARE(tiles.at(1)->deck()->pan(), 0.0f);
	QTest::mouseDClick(pan_a, Qt::LeftButton);
	QCOMPARE(pan_a->value(), 0);
	QCOMPARE(tiles.at(0)->deck()->pan(), 0.0f);
	pan_a->setValue(-100);
	/* Through a handover. */
	{
		QByteArray bytes;
		{
			QDataStream out(&bytes, QIODevice::WriteOnly);
			out << tiles.at(0)->state() << tiles.at(1)->state();
		}
		snurra_tile_state a, b;
		QDataStream in(bytes);
		in >> a >> b;
		QVERIFY(in.status() == QDataStream::Ok);
		QCOMPARE(a.lane_pan, -100);
		QCOMPARE(b.lane_pan, 0);
	}
	/* Kept in the set where it was moved, and only there. */
	const QString kept = dir.filePath(QStringLiteral("pan.snurraset"));
	QVERIFY(node.save_set(kept));
	{
		QFile file(kept);
		QVERIFY(file.open(QIODevice::ReadOnly));
		QCOMPARE(file.readAll().count("lane_pan"), 1);
		snurra_node again;
		QVERIFY(again.open_set(kept, false));
		const std::vector<snurra_tile_state> states = again.set_states();
		QCOMPARE(int(states.size()), 2);
		QCOMPARE(states[0].lane_pan, -100);
		QCOMPARE(states[1].lane_pan, 0);
	}
	/* A render hears it: lane A all left, lane B muted -- nothing right. */
	std::vector<snurra_tile_state> all = node.set_states();
	all[1].lane_muted = true;
	{
		const auto heard = snurra_open_timeline(all, 48000);
		std::vector<float> got(2 * 4800);
		heard->seek(48000);
		QCOMPARE(heard->read(got.data(), 4800), 4800);
		float left = 0, right = 0;
		for (int i = 0; i < 4800; ++i) {
			left = std::max(left, std::abs(got[size_t(2 * i)]));
			right = std::max(right, std::abs(got[size_t(2 * i + 1)]));
		}
		QVERIFY2(left > 0.05f && right == 0.0f, qPrintable(QStringLiteral("left %1, right %2").arg(left).arg(right)));
	}
}

/*
 * The whole set over the lanes while zoomed (the evaluation of
 * 2026-12-24: the scroll bar was all that said where the view was;
 * rekordbox's overview above its zoomed waveform): every lane's track in
 * it, the part in view, and a press there brings the view, centred.
 * Fitted, it is not there.
 */
void embed_test::a_zoomed_set_has_an_overview_that_brings_the_view() {
	snurra_node node;
	snurra_tile_state a_state = placed(QStringLiteral("a"), 0, 0);
	a_state.duration_us = 60000000;
	snurra_tile_state b_state = placed(QStringLiteral("b"), 1, 0);
	b_state.duration_us = 30000000;
	b_state.lane_start_us = 20000000;
	snurra_tile *a = node.add_tile(a_state);
	snurra_tile *b = node.add_tile(b_state);
	node.move(0, 0);
	node.resize(700, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0 && b->length_frames() > 0, 3000);
	QWidget *overview = node.findChild<QWidget *>(QStringLiteral("snurra-overview"));
	QVERIFY(overview);
	QVERIFY(!overview->isVisible());
	for (int i = 0; i < 3; ++i) QTest::keyClick(&node, Qt::Key_1, Qt::ControlModifier);
	QScrollBar *scroll = node.findChild<QScrollBar *>(QStringLiteral("snurra-timeline-scroll"));
	QVERIFY(scroll);
	QTRY_VERIFY_WITH_TIMEOUT(overview->isVisible() && scroll->maximum() > 0, 2000);
	QTest::qWait(100);
	auto view = [overview] {
		overview->repaint();
		return overview->property("view").toPointF();
	};
	/* Over the lanes, across the window, and the lanes not covered. */
	QVERIFY(overview->geometry().bottom() < a->geometry().top());
	QVERIFY(overview->width() >= node.width() - 8);
	if (qEnvironmentVariableIsSet("SNURRA_SHOTS")) node.grab().save(QStringLiteral("%1/overview.png").arg(qEnvironmentVariable("SNURRA_SHOTS")));
	QPointF seen = view();
	QCOMPARE(overview->property("spans").toList().size(), 2);
	QVERIFY2(seen.x() >= 0 && seen.y() > seen.x() && seen.y() - seen.x() < 0.7 && seen.y() <= 1.0,
	         qPrintable(QStringLiteral("%1 to %2").arg(seen.x()).arg(seen.y())));
	const double wide = seen.y() - seen.x();
	/* Pressed three quarters along: the view there, centred, as wide. */
	QTest::mouseClick(overview, Qt::LeftButton, {}, QPoint(int(overview->width() * 0.75), overview->height() / 2));
	seen = view();
	QVERIFY2(std::abs((seen.x() + seen.y()) / 2 - 0.75) < 0.03 && std::abs(seen.y() - seen.x() - wide) < 0.03,
	         qPrintable(QStringLiteral("%1 to %2, %3 wide before").arg(seen.x()).arg(seen.y()).arg(wide)));
	QVERIFY(scroll->value() > 0);
	/* Dragged to the start: as far left as it goes. */
	QTest::mousePress(overview, Qt::LeftButton, {}, QPoint(int(overview->width() * 0.5), overview->height() / 2));
	QMouseEvent move(QEvent::MouseMove, QPointF(2, overview->height() / 2.0), overview->mapToGlobal(QPointF(2, overview->height() / 2.0)), Qt::NoButton,
	                 Qt::LeftButton, {});
	QCoreApplication::sendEvent(overview, &move);
	QTest::mouseRelease(overview, Qt::LeftButton, {}, QPoint(2, overview->height() / 2));
	QTRY_COMPARE_WITH_TIMEOUT(scroll->value(), 0, 1000);
	QVERIFY(view().x() < 0.02);
	/* Fitted again, it goes. */
	QTest::keyClick(&node, Qt::Key_F, Qt::ControlModifier);
	QTRY_VERIFY_WITH_TIMEOUT(!overview->isVisible(), 2000);
}

/*
 * A lane muted, or left out by another's solo, looks it: its waveforms
 * dimmed, as an arranger greys a muted track's clips (the evaluation of
 * 2026-12-24: only the strip's M said so, the lane as bright as the rest).
 */
void embed_test::a_lane_its_strip_silences_is_drawn_dimmed() {
	snurra_node node;
	QList<snurra_tile *> tiles;
	for (int i = 0; i < 3; ++i) tiles << node.add_tile(placed(QStringLiteral("%1").arg(i), i, 0));
	node.resize(700, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_COMPARE_WITH_TIMEOUT(lane_strips(&node).size(), 3, 3000);
	const QList<QWidget *> strips = lane_strips(&node);
	auto button = [&](int lane, const char *name) { return strips.at(lane)->findChild<QToolButton *>(QLatin1String(name)); };
	QWidget *wave = waveform_of(tiles.at(1));
	QVERIFY(wave);
	const QImage clear = wave->grab().toImage();
	for (snurra_tile *tile : tiles) QVERIFY(!tile->lane_silenced());
	button(1, "snurra-lane-mute")->click();
	QVERIFY(tiles.at(1)->lane_silenced());
	QVERIFY(!tiles.at(0)->lane_silenced() && !tiles.at(2)->lane_silenced());
	QVERIFY(wave->grab().toImage() != clear);
	button(2, "snurra-lane-solo")->click();
	QVERIFY(tiles.at(0)->lane_silenced() && tiles.at(1)->lane_silenced());
	QVERIFY(!tiles.at(2)->lane_silenced());
	button(2, "snurra-lane-solo")->click();
	button(1, "snurra-lane-mute")->click();
	for (snurra_tile *tile : tiles) QVERIFY(!tile->lane_silenced());
	QCOMPARE(wave->grab().toImage(), clear);
}

/*
 * A lane let go after a Ctrl-drag while zoomed: the window as wide as it
 * was, and the lane where the hand left it. Its width not chosen -- the
 * window fitted itself -- the release took the zoom's width for overflow
 * and widened the window by it, every lane moving under the hand (seen
 * in the_timeline_zooms_about_the_pointer_and_scrolls, 2026-12-24: "B 355
 * px from A, was 182", 302 expected).
 */
void embed_test::a_lane_let_go_while_zoomed_leaves_the_window_as_wide() {
	snurra_node node;
	snurra_tile_state a_state = placed(QStringLiteral("a"), 0, 0);
	snurra_tile_state b_state = placed(QStringLiteral("b"), 1, 0);
	a_state.duration_us = 60000000;
	b_state.duration_us = 20000000;
	b_state.lane_start_us = 10000000;
	snurra_tile *a = node.add_tile(a_state);
	snurra_tile *b = node.add_tile(b_state);
	node.move(0, 0);
	node.show();   /* its width its own: never resized by a hand */
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0 && b->length_frames() > 0, 3000);
	QTest::qWait(100);
	for (int i = 0; i < 2; ++i) QTest::keyClick(&node, Qt::Key_1, Qt::ControlModifier);
	QTest::qWait(100);
	const int width = node.width();
	QWidget *wave = waveform_of(b);
	QVERIFY(wave);
	QTRY_VERIFY_WITH_TIMEOUT(wave->hasMouseTracking(), 2000);
	const int from_a = b->x() - a->x();
	const QPointF from(std::min(wave->width() / 2.0, 60.0), wave->height() / 2.0);
	/* On the screen, as the hand: the waveform moves under it. */
	const QPointF global_from = wave->mapToGlobal(from);
	auto send = [&](QEvent::Type type, double dx) {
		const QPointF global = global_from + QPointF(dx, 0);
		QMouseEvent event(type, wave->mapFromGlobal(global), global, Qt::LeftButton, type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,
		                  Qt::ControlModifier | Qt::ShiftModifier);
		QCoreApplication::sendEvent(wave, &event);
	};
	send(QEvent::MouseButtonPress, 0);
	for (int dx = 20; dx <= 60; dx += 20) {
		send(QEvent::MouseMove, dx);
		QTest::qWait(30);   /* laid out under the hand, the scale held */
	}
	send(QEvent::MouseButtonRelease, 60);
	QTest::qWait(300);
	QCOMPARE(node.width(), width);
	QVERIFY2(std::abs(b->x() - a->x() - from_a - 60) <= 3, qPrintable(QStringLiteral("B %1 px from A, was %2").arg(b->x() - a->x()).arg(from_a)));
}

/*
 * A tile's title row cuts a long title with an ellipsis, the whole in its
 * tooltip (2026-12-24: "The Very Long Named Orchestra of Unreasonabl", cut
 * at a letter's edge with nothing to say there was more).
 */
void embed_test::a_long_title_ends_in_an_ellipsis_the_whole_in_its_tooltip() {
	const QString name = QStringLiteral("The Very Long Named Orchestra of Unreasonable Length Plays Again");
	snurra_node node;
	snurra_tile *a = node.add_tile(placed(name, 0, 0));
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	/* No Q_OBJECT of its own: found as the label it is, then cast. */
	qtkit_elided_label *title = dynamic_cast<qtkit_elided_label *>(a->findChild<QLabel *>(QStringLiteral("snurra-handle")));
	QVERIFY(title);
	title->resize(title->fontMetrics().horizontalAdvance(name) / 3, title->height());
	QVERIFY2(title->shown().endsWith(QChar(0x2026)), qPrintable(title->shown()));
	QVERIFY(a->title_tip().contains(name));
}

/*
 * A strip at each lane's left (the evaluation of 2026-12-24): three lanes,
 * a strip beside each and left of every track -- outside the timeline,
 * whose scale it leaves alone. Muted, a lane's decks let nothing through;
 * soloed, only the lanes soloed are heard; its level scales it. Kept by
 * the lane's first track: in a set and through a handover, and a render
 * hears it as the window does. One lane alone, as it came: no strip.
 */
void embed_test::a_lanes_strip_mutes_solos_and_levels_it() {
	{
		snurra_node lone;
		lone.add_tile(placed(QStringLiteral("a"), 0, 0));
		lone.show();
		QVERIFY(QTest::qWaitForWindowExposed(&lone));
		QTest::qWait(50);
		QVERIFY(lane_strips(&lone).isEmpty());
	}
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	QStringList paths;
	for (int i = 0; i < 3; ++i) {
		paths << dir.filePath(QStringLiteral("%1.wav").arg(i));
		QFile file(paths.last());
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 4, [i](int at) { return int(6000 * std::sin(at * 0.01 * (i + 1))); }));
	}
	snurra_node node;
	QList<snurra_tile *> tiles;
	for (int i = 0; i < 3; ++i) {
		snurra_tile_state state = placed(paths.at(i), i, 0);
		tiles << node.add_tile(state);
	}
	node.resize(700, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_COMPARE_WITH_TIMEOUT(lane_strips(&node).size(), 3, 3000);
	const QList<QWidget *> strips = lane_strips(&node);
	QWidget *ruler = node.findChild<QWidget *>(QStringLiteral("snurra-ruler"));
	QVERIFY(ruler);
	for (int i = 0; i < 3; ++i) {
		/* Beside its lane, left of every track and of the ruler. */
		QTRY_VERIFY_WITH_TIMEOUT(std::abs(strips.at(i)->geometry().center().y() - tiles.at(i)->geometry().center().y()) <= 2, 2000);
		for (snurra_tile *tile : tiles) QVERIFY(strips.at(i)->geometry().right() < tile->geometry().left());
		QVERIFY(strips.at(i)->geometry().right() < ruler->geometry().left());
	}
	/* The timeline's scale is the tracks': three of one length, one width. */
	QCOMPARE(tiles.at(0)->width(), tiles.at(2)->width());
	auto mixes = [&] {
		QString said;
		for (snurra_tile *tile : tiles) said += QString::number(double(tile->deck()->mix()), 'f', 2) + QLatin1Char(' ');
		return said.trimmed();
	};
	QCOMPARE(mixes(), QStringLiteral("1.00 1.00 1.00"));
	QToolButton *mute_b = strips.at(1)->findChild<QToolButton *>(QStringLiteral("snurra-lane-mute"));
	QToolButton *solo_c = strips.at(2)->findChild<QToolButton *>(QStringLiteral("snurra-lane-solo"));
	QSlider *level_a = strips.at(0)->findChild<QSlider *>(QStringLiteral("snurra-lane-level"));
	QVERIFY(mute_b && solo_c && level_a);
	QTest::mouseClick(mute_b, Qt::LeftButton);
	QCOMPARE(mixes(), QStringLiteral("1.00 0.00 1.00"));
	QVERIFY(tiles.at(1)->state().lane_muted);
	QTest::mouseClick(solo_c, Qt::LeftButton);
	QCOMPARE(mixes(), QStringLiteral("0.00 0.00 1.00"));
	QTest::mouseClick(mute_b, Qt::LeftButton);   /* unmuted, still not soloed */
	QCOMPARE(mixes(), QStringLiteral("0.00 0.00 1.00"));
	QTest::mouseClick(solo_c, Qt::LeftButton);
	level_a->setValue(50);
	QCOMPARE(mixes(), QStringLiteral("0.50 1.00 1.00"));
	QCOMPARE(tiles.at(0)->state().lane_level, 50);
	QTest::mouseClick(mute_b, Qt::LeftButton);
	/* Through a handover, as the tile's state goes. */
	{
		QByteArray bytes;
		{
			QDataStream out(&bytes, QIODevice::WriteOnly);
			out << tiles.at(1)->state() << tiles.at(0)->state();
		}
		snurra_tile_state b, a;
		QDataStream in(bytes);
		in >> b >> a;
		QVERIFY(in.status() == QDataStream::Ok);
		QVERIFY(b.lane_muted && !b.lane_solo && b.lane_level == 100);
		QVERIFY(!a.lane_muted && a.lane_level == 50);
	}
	/* Kept in the set, and heard so again. */
	const QString kept = dir.filePath(QStringLiteral("strips.snurraset"));
	QVERIFY(node.save_set(kept));
	{
		snurra_node again;
		QVERIFY(again.open_set(kept, false));
		again.show();
		QVERIFY(QTest::qWaitForWindowExposed(&again));
		const std::vector<snurra_tile_state> states = again.set_states();
		QCOMPARE(int(states.size()), 3);
		QVERIFY(states[1].lane_muted && states[0].lane_level == 50 && !states[2].lane_muted);
		QTRY_COMPARE_WITH_TIMEOUT(lane_strips(&again).size(), 3, 3000);
		QToolButton *muted = lane_strips(&again).at(1)->findChild<QToolButton *>(QStringLiteral("snurra-lane-mute"));
		QVERIFY(muted && muted->isChecked());
	}
	/* A render hears what the window does: B muted is A and C alone. */
	std::vector<snurra_tile_state> all = node.set_states(), without_b = { all[0], all[2] };
	without_b[1].row = 1;
	without_b[1].lane_level = 100;
	without_b[0].lane_level = 50;
	{
		const auto with = snurra_open_timeline(all, 48000), plain = snurra_open_timeline(without_b, 48000);
		std::vector<float> first(2 * 4800), second(2 * 4800);
		with->seek(48000);
		plain->seek(48000);
		QCOMPARE(with->read(first.data(), 4800), plain->read(second.data(), 4800));
		QVERIFY(first == second);
		float loudest = 0;
		for (float one : first) loudest = std::max(loudest, std::abs(one));
		QVERIFY(loudest > 0.05f);
	}
}
