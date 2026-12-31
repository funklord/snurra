#include "embed_test.h"

void embed_test::a_file_that_is_no_set_is_said_and_changes_nothing() {
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("x.snurraset"));
	auto put = [&path](const QByteArray &bytes) {
		QFile file(path);
		return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
	};
	std::vector<snurra_tile_state> states;
	snurra_master_settings master;
	QByteArray deep = "{\"source\":\"tone:440\"}";
	for (int i = 0; i < 40; ++i) deep = "{\"source\":\"x\",\"tracks\":[" + deep + "]}";
	for (const QByteArray &bad : { QByteArray(), QByteArray("not it"), QByteArray("{}"), QByteArray("{\"snurra_set\":1}"), QByteArray("{\"snurra_set\":1,\"tracks\":[{}]}"),
		                           QByteArray("{\"snurra_set\":2,\"tracks\":[{\"source\":\"tone:440\"}]}"), QByteArray("{\"snurra_set\":1,\"tracks\":[" + deep + "]}") }) {
		QVERIFY(put(bad));
		QString why;
		QVERIFY2(!snurra_read_set(path, states, master, nullptr, &why), bad.left(60).constData());
		QVERIFY(states.empty() && !why.isEmpty());
	}
	/* Values no knob gives are brought inside what one can. */
	QVERIFY(put("{\"snurra_set\":1,\"tracks\":[{\"source\":\"tone:440\",\"tempo\":0,\"level\":1e300,\"lane\":-5,\"from_us\":-1e300,\"stems\":[9,\"x\"],\"envelope\":[[5,2],[1,0.5],[\"a\"]],\"eq\":{\"db\":[99]}}],\"master\":{\"level\":50}}"));
	QVERIFY(snurra_read_set(path, states, master));
	QCOMPARE(states[0].tempo, 0.25f);
	QCOMPARE(states[0].level, 100);
	QCOMPARE(states[0].row, 0);
	QCOMPARE(states[0].from_us, qint64(0));
	QCOMPARE(states[0].eq.db[0], 6.0f);
	QCOMPARE(states[0].envelope.size(), 1);
	QCOMPARE(states[0].envelope[0].second, 1.0f);
	QCOMPARE(master.level, 1.0f);
	/* A master's drawn EQ kept with the set, its knobs too; a set of
	 * before, its knobs alone. */
	snurra_master_settings drawn;
	drawn.eq.split(4, true);
	drawn.eq.set_band_level(2, -9);
	drawn.eq.set_part(2, 3);
	const QString written = dir.filePath(QStringLiteral("drawn.snurraset"));
	QVERIFY(snurra_write_set(written, states, drawn));
	snurra_master_settings back;
	QVERIFY(snurra_read_set(written, states, back));
	QVERIFY(back.eq == drawn.eq);
	QVERIFY(put("{\"snurra_set\":1,\"tracks\":[{\"source\":\"tone:440\"}],\"master\":{\"eq\":[-3,0,2]}}"));
	QVERIFY(snurra_read_set(path, states, back));
	QVERIFY(back.eq.part_db(0) == -3.0f && back.eq.part_db(2) == 2.0f && back.eq.splits == snurra_eq::THREE);
	/* In a window, said, and what is there stays. */
	snurra_node node;
	QVERIFY(node.listen());
	node.show();
	node.play_file(QStringLiteral("tone:440"));
	QVERIFY(put("junk"));
	QVERIFY(!node.open_set(path, true));
	QCOMPARE(node.set_states().size(), size_t(1));
	QMessageBox *box = node.findChild<QMessageBox *>(QStringLiteral("snurra-set-said"));
	QVERIFY(box);
	box->close();
	/* Nor is a set written where it cannot be, and it is said. */
	QVERIFY(!node.save_set(dir.filePath(QStringLiteral("no/such/folder/a.snurraset"))));
}

/*
 * A mix's tracks in Auto DJ's list are those tracks (project.md
 * #auto-dj-parts): each as long as it is in the mix, read from its place
 * there, and crossed into the next. The file's sound is its own second, a
 * level that says where it was read from.
 */
void embed_test::auto_dj_takes_one_track_out_of_a_mix() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("set.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 40, [](int i) { return 500 * (i / 48000); }));
		QFile cue(dir.filePath(QStringLiteral("set.cue")));
		QVERIFY(cue.open(QIODevice::WriteOnly));
		cue.write("FILE \"set.wav\" WAVE\n  TRACK 01 AUDIO\n    TITLE \"First\"\n    INDEX 01 00:00:00\n  TRACK 02 AUDIO\n    TITLE \"Second\"\n    INDEX 01 00:10:00\n"
		          "  TRACK 03 AUDIO\n    TITLE \"Third\"\n    INDEX 01 00:18:00\n  TRACK 04 AUDIO\n    TITLE \"Fourth\"\n    INDEX 01 00:30:00\n");
	}
	const QByteArray had = qgetenv("SNURRA_TRAIN_OVERLAP_MS");
	qputenv("SNURRA_TRAIN_OVERLAP_MS", "2000");
	auto after = qScopeGuard([had] { had.isNull() ? (void)qunsetenv("SNURRA_TRAIN_OVERLAP_MS") : (void)qputenv("SNURRA_TRAIN_OVERLAP_MS", had); });
	/* As a source, as a render and a deck read it: 8 s of the second, 10
	 * of the fourth, two across. */
	std::vector<snurra_tile_state> states(2);
	for (int i = 0; i < 2; ++i) {
		states[size_t(i)].source = path;
		states[size_t(i)].duration_us = 40000000;
		states[size_t(i)].column = i;
	}
	states[0].from_us = 10000000;
	states[0].to_us = states[0].end_us = 18000000;
	states[1].from_us = 30000000;
	const std::unique_ptr<snurra_source> source = snurra_open_timeline(states, 48000);
	QVERIFY(source);
	QCOMPARE(source->length(), int64_t(16 * 48000));
	std::vector<float> sound(2 * 48000);
	for (const auto &[second, said] : { std::pair{ 1, 11 }, std::pair{ 5, 15 }, std::pair{ 9, 33 }, std::pair{ 15, 39 } }) {
		source->seek(int64_t(second) * 48000);
		QVERIFY(source->read(sound.data(), 24000) > 12000);
		QVERIFY2(std::abs(sound[2 * 12000] * 32768 / 500 - float(said)) < 0.1f, qPrintable(QStringLiteral("at %1 s: second %2 of the file").arg(second).arg(double(sound[2 * 12000]) * 32768 / 500)));
	}
	/* Over the wire and back. */
	{
		QByteArray bytes;
		QDataStream out(&bytes, QIODevice::WriteOnly);
		out << states[0];
		QDataStream in(bytes);
		snurra_tile_state back;
		in >> back;
		QVERIFY(in.status() == QDataStream::Ok && in.atEnd());
		QCOMPARE(back.from_us, states[0].from_us);
		QCOMPARE(back.to_us, states[0].to_us);
	}
	/* Chosen in the browser and given to Auto DJ. */
	snurra_dj dj;
	dj.resize(1200, 800);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_library *browser = dj.findChild<snurra_library *>();
	browser->set_view(snurra_library::list_view);
	browser->set_folder(dir.path());
	QTreeView *list = qobject_cast<QTreeView *>(browser->list());
	QAbstractItemModel *rows = list->model();
	QTRY_VERIFY(rows->rowCount() == 1 && rows->rowCount(rows->index(0, 0)) == 4);
	list->expand(rows->index(0, 0));
	auto choose = [&](int row) {
		list->selectionModel()->select(rows->index(row, 0, rows->index(0, 0)), QItemSelectionModel::Select | QItemSelectionModel::Rows);
	};
	list->clearSelection();
	choose(1);
	choose(3);
	const QList<snurra_part> parts = browser->chosen_parts();
	QCOMPARE(parts.size(), 2);
	QCOMPARE(parts[0].from_us, qint64(10000000));
	QCOMPARE(parts[0].to_us, qint64(18000000));
	QCOMPARE(parts[1].from_us, qint64(30000000));
	dj.add_to_mix(parts);
	auto on = [&dj](const char *deck) { return dj.findChild<QWidget *>(QLatin1String(deck))->findChild<snurra_tile *>(); };
	QTRY_VERIFY_WITH_TIMEOUT(on("snurra-deck-a") && on("snurra-deck-a")->playing(), 10000);
	const qint64 first = on("snurra-deck-a")->state().position_us;
	QVERIFY2(first > 9900000 && first < 12500000, qPrintable(QString::number(first)));
	QCOMPARE(on("snurra-deck-a")->state().end_us, qint64(18000000));
	QTRY_VERIFY_WITH_TIMEOUT(on("snurra-deck-b") && on("snurra-deck-b")->playing(), 12000);
	/* Started ahead of its moment, it counts down to it. */
	QTRY_VERIFY_WITH_TIMEOUT(on("snurra-deck-b")->state().position_us > 30000000, 3000);
	const qint64 second = on("snurra-deck-b")->state().position_us;
	QVERIFY2(second > 29900000 && second < 32500000, qPrintable(QString::number(second)));
	const qint64 leaving = on("snurra-deck-a")->state().position_us;
	QVERIFY2(leaving > 15500000 && leaving < 18000000, qPrintable(QString::number(leaving)));
	/* Beside the whole mix its tracks are in it already. */
	list->clearSelection();
	list->selectionModel()->select(rows->index(0, 0), QItemSelectionModel::Select | QItemSelectionModel::Rows);
	choose(2);
	QCOMPARE(browser->chosen_parts().size(), 1);
	QCOMPARE(browser->chosen_parts().first().to_us, qint64(-1));
#endif
}

void embed_test::a_mix_opens_into_its_tracks_in_the_browser() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	QVERIFY(QDir().mkpath(dir.filePath("sets")));
	const QString path = dir.filePath(QStringLiteral("sets/set.wav"));
	for (const QString &name : { path, dir.filePath(QStringLiteral("plain.wav")) }) {
		QFile file(name);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 30, [](int i) { return int(6000 * std::sin(i * 0.05)); }));
	}
	{
		QFile cue(dir.filePath(QStringLiteral("sets/set.cue")));
		QVERIFY(cue.open(QIODevice::WriteOnly));
		cue.write("FILE \"set.wav\" WAVE\n  TRACK 01 AUDIO\n    TITLE \"First\"\n    INDEX 01 00:00:00\n  TRACK 02 AUDIO\n    TITLE \"Second\"\n    INDEX 01 00:10:00\n"
		          "  TRACK 03 AUDIO\n    TITLE \"Third\"\n    INDEX 01 00:22:00\n");
	}
	snurra_dj dj;
	dj.resize(1200, 800);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_library *browser = dj.findChild<snurra_library *>();
	browser->set_view(snurra_library::list_view);
	browser->set_folder(dir.path());
	QTreeView *list = qobject_cast<QTreeView *>(browser->list());
	QAbstractItemModel *rows = list->model();
	auto row_of = [&](const QString &name, const QModelIndex &under) {
		for (int row = 0; row < rows->rowCount(under); ++row)
			if (rows->index(row, 0, under).data().toString() == name) return rows->index(row, 0, under);
		return QModelIndex();
	};
	QTRY_VERIFY(row_of("set", {}).isValid() && rows->rowCount(row_of("set", {})) == 3);
	QCOMPARE(rows->rowCount(row_of("plain", {})), 0);
	QModelIndex mix = row_of("set", {});
	list->expand(mix);
	const QModelIndex second = row_of("2. Second", mix);
	QVERIFY(second.isValid() && second.parent() == mix && rows->rowCount(second) == 0);
	QVERIFY(second.data(Qt::ToolTipRole).toString().contains("0:10 to 0:22"));
	/* Sorted the other way, it is still open, and still that track's. */
	const QPersistentModelIndex kept(second);
	list->sortByColumn(0, Qt::DescendingOrder);
	QVERIFY(kept.isValid() && kept.data().toString() == "2. Second" && list->isExpanded(kept.parent()));
	browser->set_search("third");
	QCOMPARE(browser->shown(), QStringList{ path });
	browser->set_search(QString());
	/* Loaded, by the double click a person gives it. */
	mix = row_of("set", {});
	emit list->doubleClicked(row_of("2. Second", mix));
	snurra_tile *tile = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QTRY_VERIFY_WITH_TIMEOUT(tile && tile->deck()->length() > 0, 10000);
	QCOMPARE(tile->state().source, path);
	QTRY_VERIFY(std::abs(tile->state().position_us - 10000000) < 50000);
	QCOMPARE(tile->state().end_us, qint64(22000000));
	/* Chosen, the deck's load button takes that track too, and a drag of
	 * it dropped on a deck; a whole tune is dragged whole. */
	auto loaded_from = [&dj](const char *deck) {
		snurra_tile *on = dj.findChild<QWidget *>(QLatin1String(deck))->findChild<snurra_tile *>();
		return on ? on->state().position_us / 1000000 : -1;
	};
	list->selectionModel()->select(row_of("1. First", row_of("set", {})), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
	list->selectionModel()->select(row_of("2. Second", row_of("set", {})), QItemSelectionModel::Select | QItemSelectionModel::Rows);
	QCOMPARE(browser->chosen(), QStringList{ path });   /* two of its tracks: the one mix */
	list->setCurrentIndex(row_of("3. Third", row_of("set", {})));
	dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"))->findChild<QToolButton *>(QStringLiteral("snurra-deck-load"))->click();
	QTRY_COMPARE(loaded_from("snurra-deck-b"), qint64(22));
	{
		std::unique_ptr<QMimeData> mime(snurra_library::mime_for({ path }));
		qint64 from = 5, to = 6;
		QVERIFY(!snurra_dropped_part(mime.get(), from, to));
		QCOMPARE(from, qint64(5));
		mime->setData(QLatin1String(SNURRA_PART_MIME), "10000000\n22000000");
		QWidget *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"));
		QDragEnterEvent enter(QPoint(5, 5), Qt::CopyAction, mime.get(), Qt::LeftButton, {});
		QCoreApplication::sendEvent(deck, &enter);   /* as Qt asks, else the drop goes nowhere */
		QVERIFY(enter.isAccepted());
		QDropEvent drop(QPointF(5, 5), Qt::CopyAction, mime.get(), Qt::LeftButton, Qt::NoModifier);
		QCoreApplication::sendEvent(deck, &drop);
		QTRY_COMPARE(loaded_from("snurra-deck-b"), qint64(10));
	}
	/* Under folders too. */
	browser->set_view(snurra_library::tree_view);
	const QModelIndex folder = row_of("sets", {});
	QVERIFY(folder.isValid());
	mix = row_of("set", folder);
	QVERIFY(mix.isValid() && rows->rowCount(mix) == 3 && row_of("3. Third", mix).parent() == mix);
	QCOMPARE(browser->shown().size(), 2);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A track with stems whose drums are a loud cluster -- C#, F#, B, twice
 * the chords' level -- that hides the chords in the mix: the follower
 * reads them from the stem named "other", and its roots are the chords'.
 * Heard from the mix alone (the stem not called "other"), they are not.
 */
void embed_test::the_bass_follower_hears_the_chords_in_their_stem() {
#ifdef CONFIG_SNURRA_STEMS
#ifdef CONFIG_SNURRA_DJ
#ifdef CONFIG_SNURRA_FOLLOWERS
	if (QStandardPaths::findExecutable(QStringLiteral("ffmpeg")).isEmpty()) QSKIP("no ffmpeg");
	QTemporaryDir dir, captures;
	qputenv("SNURRA_OUTPUT", "capture:" + captures.path().toLocal8Bit());
	auto quiet = qScopeGuard([] { qputenv("SNURRA_OUTPUT", "null"); });
	/* The track, plain, and its stems kept where a separation of it
	 * would be (separate.h). */
	const QString path = dir.filePath(QStringLiteral("clustered.wav"));
	const int chords[4][3] = { { 57, 60, 64 }, { 53, 57, 60 }, { 60, 64, 67 }, { 55, 59, 62 } };
	/* The chords a bar each; the cluster always: five tracks, the mix
	 * first, written plainly and put into one file. */
	auto chord_at = [&chords](int i) {
		const int *chord = chords[(i / 96000) % 4];
		double v = 0;
		for (int n = 0; n < 3; ++n) v += std::sin(2 * M_PI * 440 * std::pow(2.0, (chord[n] - 69) / 12.0) * i / 48000.0);
		return 3000 * v;
	};
	auto cluster_at = [](int i) {
		double v = 0;
		for (int midi : { 61, 66, 71 }) v += std::sin(2 * M_PI * 440 * std::pow(2.0, (midi - 69) / 12.0) * i / 48000.0);
		return 6000 * v;
	};
	const std::function<int(int)> tracks[5] = {
		[&](int i) { return int(chord_at(i) + cluster_at(i)); },
		[&](int i) { return int(cluster_at(i)); },
		[](int) { return 0; },
		[&](int i) { return int(chord_at(i)); },
		[](int) { return 0; },
	};
	QStringList args{ "-nostdin", "-hide_banner", "-loglevel", "error", "-y" };
	for (int k = 0; k < 5; ++k) {
		const QString one = k ? dir.filePath(QStringLiteral("track%1.wav").arg(k)) : path;
		QFile file(one);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 32, tracks[k]));
		file.close();
		args << "-i" << one;
	}
	for (int k = 0; k < 5; ++k) args << "-map" << QString::number(k);
	const QStringList names{ "drums", "bass", "other", "vocals" };
	for (int k = 0; k < 4; ++k) args << QStringLiteral("-metadata:s:a:%1").arg(k + 1) << QStringLiteral("title=") + names[k];
	const QString kept = snurra_separation::kept_file(path);
	QVERIFY(QDir().mkpath(QFileInfo(kept).path()));
	args << "-c:a" << "flac" << "-f" << "matroska" << kept;
	QProcess encode;
	encode.start(QStandardPaths::findExecutable(QStringLiteral("ffmpeg")), args);
	QVERIFY(encode.waitForFinished(60000) && encode.exitCode() == 0);
	QCOMPARE(snurra_separation::kept(path), kept);
	QCOMPARE(snurra_stem_names(kept), names);
	snurra_beat_grid grid{ 24000, 0, 10, 48000 };
	snurra_cache_beats(path, -1, grid);
	snurra_dj dj;
	dj.show();
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	snurra_tile *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(deck);
	QTRY_VERIFY_WITH_TIMEOUT(deck->deck()->length() > 0 && deck->beats().valid(), 10000);
	QCOMPARE(snurra_tile::stems_for(deck->state()), kept);
	snurra_bass_follower *bass = dj.followers()->follower_as<snurra_bass_follower>("bass");
	snurra_bass_params asked;
	asked.follow = 1;
	asked.density = 0.2f;
	asked.push = 0;
	asked.motion = 0;
	asked.length = 0.8f;
	asked.sub = 0;
	asked.level = 1;
	bass->set_params(asked);
	bass->set_on(true);
	deck->set_playing(true);
	QTRY_VERIFY_WITH_TIMEOUT(bass->bar_now() >= 5, 16000);
	QTest::qWait(300);
	/* What it composed for the bars heard, against the chords. */
	int notes = 0, on_root = 0;
	QStringList said;
	for (int64_t bar = bass->bar_now() - 1; bar <= bass->bar_now(); ++bar) {
		snurra_bass_bar composed;
		QVERIFY(bass->notes_of(bar, composed));
		for (int s = 0; s < 16; ++s) {
			if (!composed[size_t(s)].on) continue;
			++notes;
			const int root = chords[bar % 4][0] % 12;
			on_root += composed[size_t(s)].pitch % 12 == root;
			said << QStringLiteral("%1/%2").arg(composed[size_t(s)].pitch % 12).arg(root);
		}
	}
	qInfo("composed under the cluster: %d of %d on the chord's root (%s)", on_root, notes, qPrintable(said.join(QLatin1Char(' '))));
	QVERIFY2(notes >= 6, qPrintable(said.join(QLatin1Char(' '))));
	QVERIFY2(on_root == notes, qPrintable(said.join(QLatin1Char(' '))));
#else
	QSKIP("built without the followers (CONFIG_SNURRA_FOLLOWERS)");
#endif
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
#else
	QSKIP("built without stems (CONFIG_SNURRA_STEMS)");
#endif
}

/*
 * A player's window has the followers too: its right-click's "Bass
 * follower..." shows the panel, and on, the follower composes the roots
 * of the chords its lane plays -- Am, F, C, G, a bar each; its "Chord
 * follower..." likewise, each bar the lane's triad.
 */
void embed_test::a_players_window_has_the_bass_follower_too() {
#ifdef CONFIG_SNURRA_FOLLOWERS
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("chords.wav"));
	const int chords[4][3] = { { 57, 60, 64 }, { 53, 57, 60 }, { 60, 64, 67 }, { 55, 59, 62 } };
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 32, [&chords](int i) {
			const int *chord = chords[(i / 96000) % 4];
			double v = 0;
			for (int n = 0; n < 3; ++n) v += std::sin(2 * M_PI * 440 * std::pow(2.0, (chord[n] - 69) / 12.0) * i / 48000.0);
			return int(3000 * v);
		}));
	}
	snurra_cache_beats(path, -1, snurra_beat_grid{ 24000, 0, 10, 48000 });
	snurra_node node;
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	snurra_tile_state state;
	state.source = path;
	state.duration_us = 32000000;
	state.sampled_at_us = snurra_clock_us();
	node.add_tile(state);
	snurra_tile *tile = node.findChild<snurra_tile *>();
	QVERIFY(tile);
	QTRY_VERIFY_WITH_TIMEOUT(tile->deck()->length() > 0 && tile->beats().valid(), 10000);
	/* The menu's entry, its panel. */
	QTimer::singleShot(300, &node, [] {
		QMenu *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
		QAction *found = nullptr;
		if (menu)
			for (QAction *action : menu->actions())
				if (action->objectName() == QLatin1String("snurra-followers")) found = action;
		if (found) found->trigger();
		if (menu) menu->close();
	});
	QContextMenuEvent ask(QContextMenuEvent::Mouse, QPoint(5, 5), node.mapToGlobal(QPoint(5, 5)));
	QApplication::sendEvent(&node, &ask);
	QWidget *window = node.findChild<QWidget *>(QStringLiteral("snurra-followers-window"));
	QTRY_VERIFY(window && window->isVisible());
	QVERIFY(window->findChild<snurra_bass_panel *>());
	snurra_bass_follower *bass = node.followers()->follower_as<snurra_bass_follower>("bass");
	QVERIFY(bass);
	snurra_bass_params asked;
	asked.follow = 1;
	asked.density = 0.2f;
	asked.push = 0;
	asked.motion = 0;
	bass->set_params(asked);
	bass->set_on(true);
	tile->request_playing(true);
	QTRY_VERIFY_WITH_TIMEOUT(bass->bar_now() >= 2, 10000);
	QTest::qWait(300);
	int notes = 0, on_root = 0;
	for (int64_t bar = bass->bar_now(); bar <= bass->bar_now() + 1; ++bar) {
		snurra_bass_bar composed;
		QVERIFY(bass->notes_of(bar, composed));
		for (int s = 0; s < 16; ++s) {
			if (!composed[size_t(s)].on) continue;
			++notes;
			on_root += composed[size_t(s)].pitch % 12 == chords[bar % 4][0] % 12;
		}
	}
	QVERIFY2(notes >= 6 && on_root == notes, qPrintable(QStringLiteral("%1 of %2").arg(on_root).arg(notes)));
	/* And the chord follower, in the same rack: each bar the lane's triad. */
	QVERIFY(window->findChild<snurra_chord_panel *>());
	snurra_chord_follower *pad = node.followers()->follower_as<snurra_chord_follower>("chord");
	QVERIFY(pad);
	snurra_chord_params chord_asked;
	chord_asked.follow = 1;
	chord_asked.colour = 0;
	pad->set_params(chord_asked);
	pad->set_on(true);
	const int64_t from = bass->bar_now() + 2;
	QTRY_VERIFY_WITH_TIMEOUT(pad->bar_now() >= from, 10000);
	for (int64_t bar = from; bar <= from + 1; ++bar) {
		snurra_chord_bar composed;
		QTRY_VERIFY_WITH_TIMEOUT(pad->chords_of(bar, composed), 3000);
		const int *chord = chords[bar % 4];
		const uint16_t triad = uint16_t(1u << (chord[0] % 12) | 1u << (chord[1] % 12) | 1u << (chord[2] % 12));
		int sounding = 0;
		for (const snurra_chord_step &step : composed) {
			if (!step.on) continue;
			++sounding;
			QCOMPARE(step.mask, triad);
		}
		QVERIFY(sounding > 0);
	}
#else
	QSKIP("built without the followers (CONFIG_SNURRA_FOLLOWERS)");
#endif
}

void embed_test::the_browser_previews_a_tune_in_the_headphones() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	QTemporaryDir captures;
	const QString path = dir.filePath(QStringLiteral("intro.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(9 * 48000, [](int i) { return i < 3 * 48000 ? 0 : int(8000 * std::sin(2 * M_PI * 880 * i / 48000.0)); }));
	}
	snurra_dj dj;
	dj.resize(900, 600);
	dj.set_browser_folder(dir.path());
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QVERIFY(!dj.preview(path));   /* no headphones: not heard */
	QVERIFY(dj.previewing().isEmpty());
	QCOMPARE(dj.add_listener(QStringLiteral("capture:") + captures.path()), 0);
	const QString capture = QDir(captures.path()).filePath(QStringLiteral("%1.capture").arg(QCoreApplication::applicationPid()));
	/* The last quarter second in the headphones: loudness and pitch. */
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
	QVERIFY(dj.preview(path));
	QCOMPARE(dj.previewing(), path);
	/* From a third in: the tone at once, not three seconds of intro. */
	QTest::qWait(800);
	QVERIFY(heard(hz, rms));
	QVERIFY2(rms > 0.1 && qAbs(hz - 880) < 30, qPrintable(QStringLiteral("previewed: %1 Hz at %2").arg(hz).arg(rms)));
	/* Seen under the list: the intro flat, the tone drawn; a click in the
	 * intro heard from there (silence), a click past it the tone again. */
	QWidget *strip = dj.findChild<QWidget *>(QStringLiteral("snurra-preview-strip"));
	QVERIFY(strip);
	QTRY_VERIFY(strip->isVisible());
	const int middle = strip->height() / 2;
	const QColor base = strip->palette().color(QPalette::Base);
	QTRY_VERIFY_WITH_TIMEOUT(strip->grab().toImage().pixelColor(strip->width() * 8 / 10, middle) != base, 5000);
	QCOMPARE(strip->grab().toImage().pixelColor(strip->width() / 10, middle), base);
	QTest::mouseClick(strip, Qt::LeftButton, {}, QPoint(strip->width() / 20, middle));
	QTest::qWait(700);
	QVERIFY(heard(hz, rms));
	QVERIFY2(rms < 1e-3, qPrintable(QStringLiteral("clicked into the intro: %1").arg(rms)));
	QTest::mouseClick(strip, Qt::LeftButton, {}, QPoint(strip->width() * 7 / 10, middle));
	QTest::qWait(700);
	QVERIFY(heard(hz, rms));
	QVERIFY2(rms > 0.1 && qAbs(hz - 880) < 30, qPrintable(QStringLiteral("clicked past it: %1 Hz at %2").arg(hz).arg(rms)));
	QVERIFY(dj.preview(path));   /* again: stopped */
	QVERIFY(dj.previewing().isEmpty());
	QVERIFY(!strip->isVisible());
	QTest::qWait(600);
	QVERIFY(heard(hz, rms));
	QVERIFY2(rms < 1e-4, qPrintable(QStringLiteral("stopped: %1").arg(rms)));

	/* From a controller, the tune chosen in the browser. */
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers")); });
	{
		snurra_bindings bindings;
		bindings.bind(QStringLiteral("pads/ch1/note80"), QStringLiteral("preview"), snurra_control_kind::button);
		bindings.save();
	}
	snurra_library *browser = dj.findChild<snurra_library *>();
	QTRY_COMPARE_WITH_TIMEOUT(browser->shown().size(), 1, 5000);
	browser->choose_row(0);
	QVERIFY(dj.take_controllers());
	snurra_controller *controller = dj.findChild<snurra_controller *>();
	QVERIFY(controller);
	snurra_midi_event press;
	press.port = QStringLiteral("pads");
	press.kind = snurra_midi_event::note_on;
	press.number = 80;
	press.value = 127;
	press.at_us = snurra_clock_us();
	controller->take(press);
	QTRY_COMPARE_WITH_TIMEOUT(dj.previewing(), path, 2000);
	/* Loaded on a deck: the preview is done. */
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	QVERIFY(dj.previewing().isEmpty());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A phase meter (Traktor's): A heard most, B the same 120 BPM track. As
 * an instant double B is in step -- its meter near 0 -- and moved an
 * eighth of a second on, a quarter of a beat ahead: +0.25. The leader's
 * own head shows none, nor does a deck stopped.
 */
void embed_test::a_phase_meter_shows_a_deck_against_the_one_heard() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	const QString path = QFileInfo(dir.filePath(QStringLiteral("beat.wav"))).absoluteFilePath();
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(30 * 48000, [](int i) { return (i % 24000) < 2400 ? ((i / 60) % 2 ? 8000 : -8000) : 0; }));
	}
	snurra_beat_grid grid;
	grid.rate = 48000;
	grid.period = 24000;
	grid.first = 0;
	snurra_cache_beats(path, -1, grid);
	snurra_dj dj;
	dj.resize(1400, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	snurra_tile *a = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(a);
	QTRY_VERIFY_WITH_TIMEOUT(a->beats().valid(), 5000);
	a->request_playing(true);
	QTRY_VERIFY_WITH_TIMEOUT(a->deck()->position_at(snurra_clock_us()) > 24000, 5000);
	QVERIFY(dj.load(1, media));
	snurra_tile *b = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"))->findChild<snurra_tile *>();
	QVERIFY(b && b->playing());
	b->set_level(50);   /* A is the one heard */
	snurra_deck_head *head_a = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_deck_head *>();
	snurra_deck_head *head_b = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"))->findChild<snurra_deck_head *>();
	QVERIFY(head_a && head_b);
	QTRY_VERIFY_WITH_TIMEOUT(!std::isnan(head_b->phase_apart()), 3000);
	QTRY_VERIFY2_WITH_TIMEOUT(std::abs(head_b->phase_apart()) < 0.03, qPrintable(QString::number(head_b->phase_apart())), 3000);
	QVERIFY(std::isnan(head_a->phase_apart()));
	/* An eighth of a second on: a quarter beat ahead. */
	b->seek_by(125000);
	QTRY_VERIFY2_WITH_TIMEOUT(std::abs(head_b->phase_apart() - 0.25) < 0.03, qPrintable(QString::number(head_b->phase_apart())), 3000);
	QWidget *meter = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"))->findChild<QWidget *>(QStringLiteral("snurra-phase"));
	QVERIFY(meter && meter->toolTip().contains(QLatin1String("ahead")));
	b->request_playing(false);
	QTRY_VERIFY_WITH_TIMEOUT(std::isnan(head_b->phase_apart()), 3000);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

void embed_test::a_controller_plays_the_touch_pad_across_up_and_by_its_touch() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers")); });
	{
		snurra_bindings bindings;
		bindings.bind(QStringLiteral("pads/ch1/cc31"), QStringLiteral("pad_across"), snurra_control_kind::absolute);
		bindings.save();
	}
	snurra_dj dj;
	dj.resize(1400, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = QStringLiteral("tone:440");
	QVERIFY(dj.load(0, media));
	QVERIFY(dj.take_controllers());
	snurra_controller *controller = dj.findChild<snurra_controller *>();
	snurra_touch_pad *pad = dj.findChild<snurra_touch_pad *>();
	QVERIFY(controller && pad);
	snurra_tile *tile = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(tile);
	QToolButton *toggle = dj.findChild<QToolButton *>(QStringLiteral("snurra-pad-toggle"));
	if (toggle && toggle->isVisible() && !pad->isVisible()) toggle->click();
	QTRY_VERIFY_WITH_TIMEOUT(pad->isVisible(), 2000);
	QWidget *surface = pad->surface_widget();
	QCOMPARE(surface->property("snurra_control").toString(), QStringLiteral("pad"));
	auto send = [&](snurra_midi_event::kind_t kind, int number, int value) {
		snurra_midi_event made;
		made.port = QStringLiteral("pads");
		made.kind = kind;
		made.number = number;
		made.value = value;
		made.at_us = snurra_clock_us();
		controller->take(made);
		QTest::qWait(10);
	};
	controller->set_learning(true);
	const QPoint upper(surface->width() / 2, surface->height() / 4);
	QTest::mousePress(surface, Qt::LeftButton, Qt::NoModifier, upper);
	for (int i = 0; i < 12; ++i) send(snurra_midi_event::cc, 30, 10 + i * 8);
	QTest::mouseRelease(surface, Qt::LeftButton, Qt::NoModifier, upper);
	const QPoint lower(surface->width() / 2, surface->height() * 3 / 4);
	QTest::mousePress(surface, Qt::LeftButton, Qt::NoModifier, lower);
	for (int i = 0; i < 3; ++i) {
		send(snurra_midi_event::note_on, 50, 127);
		send(snurra_midi_event::note_off, 50, 0);
	}
	QTest::mouseRelease(surface, Qt::LeftButton, Qt::NoModifier, lower);
	controller->set_learning(false);
	{
		snurra_bindings kept;
		kept.load();
		QVERIFY2(kept.control_for(QStringLiteral("pads/ch1/cc30")) == QLatin1String("pad_up"), qPrintable(kept.lines().join(QLatin1Char('|'))));
		QVERIFY2(kept.control_for(QStringLiteral("pads/ch1/note50")) == QLatin1String("pad_touch"), qPrintable(kept.lines().join(QLatin1Char('|'))));
	}
	/* Learning touched nothing. */
	QVERIFY(!pad->touched());

	snurra_fx &unit = tile->deck()->fx(2);
	send(snurra_midi_event::cc, 31, 127);
	QVERIFY(pad->touched());
	QVERIFY(unit.on());
	QCOMPARE(pad->place().x(), 1.0);
	QTRY_VERIFY_WITH_TIMEOUT(!pad->touched(), 2000);
	QVERIFY(!unit.on());

	send(snurra_midi_event::note_on, 50, 127);
	QVERIFY(pad->touched());
	send(snurra_midi_event::cc, 30, 0);
	QCOMPARE(pad->place().y(), 0.0);
	QTest::qWait(snurra_touch_pad::LET_GO_MS * 2);
	QVERIFY(pad->touched());
	QVERIFY(unit.on());
	send(snurra_midi_event::note_off, 50, 0);
	QVERIFY(!pad->touched());
	QVERIFY(!unit.on());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The loop length knob (the holder, 2026-12-11: "the loop length knob
 * effect"): a controller's encoder, learned on the loop as its length,
 * turned down a step at a time while the loop plays -- 4 beats, 2, 1,
 * 1/2 ... 1/32, a roll's build-up -- and back up. At every step the deck
 * keeps the loop itself and is heard inside it, from the same start.
 */
void embed_test::a_loops_length_knob_turns_it_down_to_a_32nd_as_it_plays() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers")); });
	{
		snurra_bindings bindings;
		bindings.bind(QStringLiteral("pads/ch1/cc21"), QStringLiteral("ch_1_loop_size"), snurra_control_kind::relative);
		bindings.bind(QStringLiteral("pads/ch1/note41"), QStringLiteral("ch_1_loop"), snurra_control_kind::button);
		bindings.save();
	}
	QTemporaryDir dir;
	QFile file(dir.filePath(QStringLiteral("deck.wav")));
	QVERIFY(file.open(QIODevice::WriteOnly));
	file.write(make_wav_of(48000 * 40, [](int) { return 1000; }));
	file.close();
	/* Its grid kept before it is loaded, so the analysis hands back this one
	 * (a grid set after waiting it out was undone when it finished later). */
	snurra_cache_beats(file.fileName(), -1, snurra_beat_grid{ 24000, 0, 10, 48000 });
	snurra_dj dj;
	snurra_media media;
	media.path = file.fileName();
	QVERIFY(dj.load(0, media));
	dj.show();
	QVERIFY(dj.take_controllers());
	snurra_controller *controller = dj.findChild<snurra_controller *>();
	snurra_tile *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(controller && deck);
	QTRY_VERIFY_WITH_TIMEOUT(deck->deck()->length() > 0, 3000);
	QTRY_COMPARE_WITH_TIMEOUT(deck->beats().period, 24000.0, 10000);
	deck->set_playing(true);
	QTest::qWait(1500);
	qint64 at = snurra_clock_us();
	auto send = [&](snurra_midi_event::kind_t kind, int number, int value) {
		snurra_midi_event made;
		made.port = QStringLiteral("pads");
		made.kind = kind;
		made.number = number;
		made.value = value;
		made.at_us = (at += 2000000);
		controller->take(made);
	};
	deck->set_loop_size(2);
	send(snurra_midi_event::note_on, 41, 127);   /* the loop's button: on, 4 beats */
	QVERIFY(deck->looping());
	const int64_t from = deck->loop_from();
	auto inside = [&](int size) -> QString {
		const int64_t length = std::llround(std::ldexp(24000.0, size));
		if (deck->loop_size() != size || deck->loop_to() - deck->loop_from() != length) return QStringLiteral("size %1, %2 long").arg(deck->loop_size()).arg(deck->loop_to() - deck->loop_from());
		if (deck->loop_from() != from) return QStringLiteral("from %1, not %2").arg(deck->loop_from()).arg(from);
		if (deck->deck()->kept_loop_to() != deck->loop_to()) return QStringLiteral("the deck keeps %1, not %2").arg(deck->deck()->kept_loop_to()).arg(deck->loop_to());
		for (int i = 0; i < 20; ++i) {
			QTest::qWait(10);
			const int64_t frame = deck->frame_now();
			if (frame < deck->loop_from() || frame >= deck->loop_to() + 480) {
				QStringList seen;
				for (int j = 0; j < 8; ++j) {
					QTest::qWait(3);
					seen << QString::number(deck->frame_now());
				}
				return QStringLiteral("heard at %1, outside [%2, %3); then %4").arg(frame).arg(deck->loop_from()).arg(deck->loop_to()).arg(seen.join(QLatin1Char(' ')));
			}
		}
		return QString();
	};
	QString fault = inside(2);
	QVERIFY2(fault.isEmpty(), qPrintable(fault));
	for (int size = 1; size >= snurra_tile::LOOP_SMALLEST; --size) {
		send(snurra_midi_event::cc, 21, 127);   /* one step down */
		fault = inside(size);
		QVERIFY2(fault.isEmpty(), qPrintable(QStringLiteral("down to %1: ").arg(size) + fault));
	}
	send(snurra_midi_event::cc, 21, 127);   /* past the smallest: stays */
	QCOMPARE(deck->loop_size(), snurra_tile::LOOP_SMALLEST);
	for (int size = snurra_tile::LOOP_SMALLEST + 1; size <= 2; ++size) {
		send(snurra_midi_event::cc, 21, 1);   /* one step up */
		fault = inside(size);
		QVERIFY2(fault.isEmpty(), qPrintable(QStringLiteral("up to %1: ").arg(size) + fault));
	}
	send(snurra_midi_event::note_on, 41, 127);   /* off: plays on */
	QVERIFY(!deck->looping());
	QCOMPARE(deck->deck()->kept_loop_to(), int64_t(0));
	QTRY_VERIFY_WITH_TIMEOUT(deck->frame_now() > from + 4 * 24000 + 4800, 4000);

	/* The touch pad's "Loop roll", the same on a finger: across its
	 * length, a 1/32 at the left and 4 beats at the right, the deck
	 * keeping each; slip on while it rolls, as it was once let go. */
	snurra_touch_pad *pad = dj.findChild<snurra_touch_pad *>();
	QVERIFY(pad);
	int roll = -1;
	for (int i = 0; i < snurra_touch_pad::programs(); ++i)
		if (snurra_touch_pad::program_name(i) == QLatin1String("Loop roll")) roll = i;
	QVERIFY(roll >= 0);
	pad->set_program(roll);
	pad->set_target(0);
	QVERIFY(!deck->slip());
	pad->touch(QPointF(0.01, 0.5));
	QVERIFY(deck->looping() && deck->slip());
	QCOMPARE(deck->loop_size(), snurra_tile::LOOP_SMALLEST);
	QCOMPARE(deck->deck()->kept_loop_to(), deck->loop_to());
	pad->touch(QPointF(0.99, 0.5));
	QCOMPARE(deck->loop_size(), 2);
	pad->lift();
	QVERIFY(!deck->looping());
	QVERIFY(!deck->slip());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * Slip (2026-12-11): a loop, a hand on the record and a hot cue held each
 * move what is heard while the track runs on beneath; let go, it plays
 * from where the track has got to, within 10 ms of an unbroken count.
 * Without slip the same loop let go plays on from inside it -- the
 * control, so the count is not met by the deck merely playing on.
 */
void embed_test::slip_plays_on_from_where_the_track_got_to() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	QFile file(dir.filePath(QStringLiteral("deck.wav")));
	QVERIFY(file.open(QIODevice::WriteOnly));
	file.write(make_wav_of(48000 * 60, [](int) { return 1000; }));
	file.close();
	/* Its grid kept before it is loaded, so the analysis hands back this
	 * one: a grid set after a 1.5 s wait was undone, under
	 * AddressSanitizer every time, by the analysis finishing later with
	 * no beat, and the loops were then a jump's length, not two beats. */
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
	QTest::qWait(300);
	/* Where an unbroken count from now says it is, in ms off. */
	const qint64 start_us = snurra_clock_us();
	const int64_t start = deck->deck()->position_at(start_us);
	auto off_ms = [&] {
		const qint64 now = snurra_clock_us();
		return double(deck->deck()->position_at(now) - start - snurra_us_to_frames(now - start_us, 48000)) * 1000 / 48000;
	};
	QVERIFY(!deck->findChild<QToolButton *>(QStringLiteral("snurra-loop"))->font().underline());
	deck->set_slip(true);
	QVERIFY(deck->slip());
	QVERIFY(deck->findChild<QToolButton *>(QStringLiteral("snurra-loop"))->font().underline());
	QCOMPARE(deck->slip_frame(), int64_t(-1));

	/* A loop of two beats, half a second, round twice and more, let go. */
	deck->set_loop_size(qEnvironmentVariableIntValue("SLIP_SIZE_PROBE") ? 0 : 1);
	deck->set_loop(true);
	QVERIFY(deck->looping());
	QTest::qWait(1500);
	QVERIFY2(off_ms() < -400, qPrintable(QStringLiteral("looping: %1 ms off, at %2 in [%3, %4)").arg(off_ms()).arg(deck->frame_now()).arg(deck->loop_from()).arg(deck->loop_to())));   /* the loop holds it back */
	QVERIFY(std::abs(double(deck->slip_frame() - start - snurra_us_to_frames(snurra_clock_us() - start_us, 48000))) < 480);
	deck->set_loop(false);
	QTest::qWait(400);
	QVERIFY2(std::abs(off_ms()) < 10, qPrintable(QStringLiteral("loop: %1 ms off").arg(off_ms())));
	QCOMPARE(deck->slip_frame(), int64_t(-1));

	/* A hand, a second back, let go. */
	deck->hold_by_hand(true);
	deck->deck()->set_hand(double(deck->frame_now() - 48000));
	QTest::qWait(600);
	deck->hold_by_hand(false);
	QTest::qWait(400);
	QVERIFY2(std::abs(off_ms()) < 10, qPrintable(QStringLiteral("hand: %1 ms off").arg(off_ms())));

	/* A hot cue some seconds back, held a second. */
	deck->move_hot_cue(0);
	QTest::qWait(2000);
	deck->hot_cue_pressed(0);
	QTest::qWait(1000);
	QVERIFY(off_ms() < -1000);
	deck->hot_cue_released();
	QTest::qWait(400);
	QVERIFY2(std::abs(off_ms()) < 10, qPrintable(QStringLiteral("hot cue: %1 ms off").arg(off_ms())));
	/* The same by its pad, held past the hold that opens its menu: the
	 * slip ends on letting go, not held for good by a menu that took the
	 * press. */
	QToolButton *pad = nullptr;
	for (QToolButton *one : deck->findChildren<QToolButton *>())
		if (one->accessibleName() == QLatin1String("Hot cue 1")) pad = one;
	QVERIFY(pad);
	deck->set_touch(true);   /* where a hold opens the pad's menu */
	QTest::mousePress(pad, Qt::LeftButton);
	QTest::qWait(1000);
	QVERIFY(pad->isDown());
	QVERIFY(off_ms() < -1000);
	QTest::mouseRelease(pad, Qt::LeftButton);
	QTest::qWait(400);
	QVERIFY2(std::abs(off_ms()) < 10, qPrintable(QStringLiteral("hot cue pad: %1 ms off").arg(off_ms())));
	deck->set_touch(false);

	/* The control: slip off, the loop let go plays on from inside it. */
	deck->set_slip(false);
	deck->set_loop(true);
	const int64_t loop_end = deck->loop_to();
	QTest::qWait(1200);
	deck->set_loop(false);
	QTest::qWait(400);
	QVERIFY2(deck->frame_now() < loop_end + 48000 / 2, qPrintable(QStringLiteral("no slip: at %1, the loop ended at %2").arg(deck->frame_now()).arg(loop_end)));
	QVERIFY2(off_ms() < -400, qPrintable(QStringLiteral("no slip: %1 ms off, at %2, the loop ended at %3").arg(off_ms()).arg(deck->frame_now()).arg(loop_end)));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A timed seek (start_at, as a jump and a loop's way back make one): asked
 * for a moment 400 ms on, the position reported never steps back before
 * that moment -- it is the old place, heard -- and is the target from
 * then on, while the plan is the target from the asking. It read the
 * target, then the old place, then the target, for some 100 ms before
 * every jump (2026-11-14).
 */
void embed_test::a_timed_seek_is_reported_where_it_is_heard() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	QFile file(dir.filePath(QStringLiteral("deck.wav")));
	QVERIFY(file.open(QIODevice::WriteOnly));
	file.write(make_wav_of(48000 * 40, [](int) { return 1000; }));
	file.close();
	snurra_dj dj;
	snurra_media media;
	media.path = file.fileName();
	QVERIFY(dj.load(0, media));
	dj.show();
	snurra_tile *tile = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(tile);
	QTRY_VERIFY_WITH_TIMEOUT(tile->deck()->length() > 0, 3000);
	tile->set_playing(true);
	QTest::qWait(800);
	snurra_deck *deck = tile->deck();
	const qint64 asked_at = snurra_clock_us();
	const qint64 moment = asked_at + 400000;
	const int64_t target = deck->position_at(asked_at) + 20 * 48000;
	deck->start_at(target, moment);
	int64_t last = -1;
	int backward = 0;
	int planned_wrong = 0;
	double worst_after_ms = 0;
	while (snurra_clock_us() < moment + 400000) {
		QTest::qWait(5);
		const qint64 now = snurra_clock_us();
		const int64_t heard = deck->position_at(now);
		if (now < moment - 20000) {
			if (heard < last) ++backward;
			if (heard >= target) ++backward;   /* the target before its moment */
			if (deck->planned_at(now) < target) ++planned_wrong;
			last = heard;
		} else if (now > moment + 100000) {
			const int64_t expected = target + snurra_us_to_frames(now - moment, 48000);
			worst_after_ms = std::max(worst_after_ms, std::abs(double(heard - expected)) * 1000 / 48000);
		}
	}
	qInfo("before the moment: %d steps back or early; plan off %d times; after it, %.1f ms off at worst", backward, planned_wrong, worst_after_ms);
	QCOMPARE(backward, 0);
	QCOMPARE(planned_wrong, 0);
	QVERIFY2(worst_after_ms < 5, qPrintable(QString::number(worst_after_ms)));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * Key sync (Traktor's): the leader in A minor, 8A. D minor (7A) goes down
 * five semitones to A minor; C major (8B, its relative) stays; at +6 %
 * without key lock D minor is heard as Eb minor (2A) and goes six up.
 * The leader's own shift counts: shifted two up, to B minor (10A), D
 * minor goes three down, to B minor too.
 */
void embed_test::key_sync_moves_a_tile_into_the_leaders_key() {
	snurra_node node;
	snurra_tile_state state = placed(QStringLiteral("a"), 0, 0);
	state.controls = true;
	snurra_tile *leader = node.add_tile(state);
	snurra_tile *mine = node.add_tile(placed(QStringLiteral("b"), 0, 1));
	snurra_beat_grid grid;
	grid.rate = 48000;
	grid.period = 24000;
	grid.key = 21;
	leader->set_beats(grid);
	QToolButton *button = node.findChild<QToolButton *>(QStringLiteral("snurra-key-sync"));
	QVERIFY(button && button->isEnabled());
	auto synced = [&](int key, float tempo, bool key_lock) {
		snurra_beat_grid ours = grid;
		ours.key = key;
		mine->set_beats(ours);
		mine->set_key_lock(key_lock);
		mine->set_tempo(tempo);
		mine->set_key_shift(0);
		if (!mine->match_key_of(leader)) return 99;
		return mine->state().key_shift;
	};
	QCOMPARE(synced(14, 1.0f, true), -5);
	QCOMPARE(snurra_key_name(mine->key_heard()), QStringLiteral("8A Am"));
	QCOMPARE(synced(0, 1.0f, true), 0);
	QCOMPARE(synced(14, 1.06f, false), 6);
	QCOMPARE(snurra_key_name(mine->key_heard()), QStringLiteral("8A Am"));
	leader->set_key_shift(2);
	QCOMPARE(synced(14, 1.0f, true), -3);
	QCOMPARE(snurra_key_name(mine->key_heard()), QStringLiteral("10A Bm"));
	snurra_beat_grid none = grid;
	none.key = -1;
	mine->set_beats(none);
	QVERIFY(!mine->match_key_of(leader));
}

/*
 * Find tempos (the library's button): a folder of a 120 kick, a 126 kick
 * and a steady tone. Listed, nothing is analysed, however long it waits;
 * asked, the kicks get their BPM and keep it (beats.h), and the tone,
 * with no beat, stays blank.
 */
void embed_test::the_library_finds_tempos_only_when_asked() {
	QTemporaryDir dir;
	const QString slow = kick_file(dir, QStringLiteral("a slow.wav"), 120, 0.1);
	const QString fast = kick_file(dir, QStringLiteral("b fast.wav"), 126, 0.2);
	QFile tone(dir.filePath(QStringLiteral("c tone.wav")));
	QVERIFY(tone.open(QIODevice::WriteOnly));
	tone.write(make_wav_of(48000 * 8, [](int i) { return int(8000 * std::sin(2 * M_PI * 440 * i / 48000.0)); }));
	tone.close();
	snurra_library library(dir.path());
	QTRY_VERIFY_WITH_TIMEOUT(!library.scanning(), 5000);
	QAbstractItemModel *model = library.findChild<QTreeView *>()->model();
	auto bpm_of = [&](const QString &path) { return model->index(int(library.shown().indexOf(path)), 2).data().toString(); };
	QTest::qWait(500);
	QVERIFY2(bpm_of(slow).isEmpty() && bpm_of(fast).isEmpty(), "a tempo was found without being asked for");
	snurra_beat_grid kept;
	QVERIFY(!snurra_cached_beats(slow, -1, 48000, kept));

	QPushButton *find = library.findChild<QPushButton *>(QStringLiteral("snurra-find-tempos"));
	QVERIFY(find);
	find->click();
	QVERIFY(library.finding_tempos());
	QTRY_VERIFY_WITH_TIMEOUT(!library.finding_tempos(), 20000);
	QCOMPARE(bpm_of(slow), QStringLiteral("120.0"));
	QCOMPARE(bpm_of(fast), QStringLiteral("126.0"));
	QVERIFY(bpm_of(dir.filePath(QStringLiteral("c tone.wav"))).isEmpty());
	QVERIFY(find->isEnabled());
	QVERIFY(snurra_cached_beats(slow, -1, 48000, kept) && qAbs(kept.bpm() - 120) < 0.1);

	/* Sorted by the column clicked: BPM by number, the tone with none
	 * last whichever way; Folder, the first order, by path. */
	QTreeView *view = library.findChild<QTreeView *>();
	const QString tone_path = dir.filePath(QStringLiteral("c tone.wav"));
	view->sortByColumn(2, Qt::DescendingOrder);
	QCOMPARE(library.shown(), (QStringList{ fast, slow, tone_path }));
	view->sortByColumn(2, Qt::AscendingOrder);
	QCOMPARE(library.shown(), (QStringList{ slow, fast, tone_path }));
	view->sortByColumn(0, Qt::DescendingOrder);
	QCOMPARE(library.shown(), (QStringList{ tone_path, fast, slow }));
	view->sortByColumn(4, Qt::AscendingOrder);
	QCOMPARE(library.shown(), (QStringList{ slow, fast, tone_path }));
}

/*
 * The scans as the browser shows them (the holder, 2026-12-17: "a realtime
 * very fast scanner that fills in when scans haven't been done yet.
 * Replaced by a slow scan when it completes"): a list never scanned has its
 * tempos by itself, dimmed; scanned, they are black, and the year the tune
 * sounds like is beside them where that column is shown.
 */
void embed_test::what_is_in_sight_fills_in_at_a_glance_and_then_for_good() {
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	settings.setValue(QStringLiteral("scan/quick"), true);
	settings.setValue(QStringLiteral("library/fields"), QStringLiteral("name bpm key like"));
	auto clean = qScopeGuard([] {
		QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
		kept.setValue(QStringLiteral("scan/quick"), false);
		kept.remove(QStringLiteral("library/fields"));
	});
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("tune.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 80, [](int i) {
			const int at = i % 24000;
			return int(15000 * std::exp(-at / 900.0) * std::sin(at * 0.015) + 1500 * std::sin(i * 2 * M_PI * 440 / 48000.0) + 1500 * std::sin(i * 2 * M_PI * 554.37 / 48000.0));
		}));
	}
	snurra_library library(dir.path());
	library.resize(900, 400);
	library.show();
	QAbstractItemModel *model = library.findChild<QTreeView *>()->model();
	auto cell = [&](const char *field, int role = Qt::DisplayRole) {
		for (int column = 0; column < model->columnCount(); ++column)
			if (model->headerData(column, Qt::Horizontal).toString() == QLatin1String(field)) return model->index(0, column).data(role);
		return QVariant();
	};
	QTRY_COMPARE_WITH_TIMEOUT(cell("BPM").toString(), QStringLiteral("120.0"), 60000);
	QVERIFY(cell("BPM", Qt::ForegroundRole).isValid() && cell("BPM", Qt::ToolTipRole).toString().contains("glance"));
	QTRY_VERIFY_WITH_TIMEOUT(cell("Sounds like").toString().toInt() > 1950, 60000);
	library.find_tempos();
	QVERIFY(library.finding_tempos());
	QTRY_VERIFY_WITH_TIMEOUT(!library.finding_tempos(), 200000);
	QCOMPARE(cell("BPM").toString(), QStringLiteral("120.0"));
	QVERIFY(!cell("BPM", Qt::ForegroundRole).isValid() && !cell("Sounds like", Qt::ForegroundRole).isValid());
	QVERIFY(cell("Sounds like", Qt::ToolTipRole).toString().contains("give or take"));
	library.find_tempos();   /* all there is to know: nothing to do */
	QVERIFY(!library.finding_tempos());
}

/*
 * A cue sheet beside a file, as hydra writes beside a saved mix: its
 * tracks are the file's chapters, from INDEX 01 at 75 frames a second,
 * titled "PERFORMER - TITLE" -- the sheet's performer where a track has
 * none -- INDEX 00 passed over. A sheet of two files gives each its own.
 */
void embed_test::a_cue_sheet_beside_a_file_is_its_tracklist() {
	QTemporaryDir dir;
	auto write = [&dir](const QString &name, const QByteArray &bytes) {
		QFile file(dir.filePath(name));
		return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
	};
	QVERIFY(write(QStringLiteral("mix.wav"), make_wav_of(48000 * 10, [](int) { return 0; })));
	QVERIFY(write(QStringLiteral("mix.cue"), "PERFORMER \"Sheet DJ\"\nTITLE \"The Mix\"\nFILE \"mix.wav\" WAVE\n"
	                                         "  TRACK 01 AUDIO\n    PERFORMER \"A\"\n    TITLE \"One\"\n    INDEX 01 00:00:00\n"
	                                         "  TRACK 02 AUDIO\n    TITLE \"Two\"\n    INDEX 01 00:03:00\n"
	                                         "  TRACK 03 AUDIO\n    PERFORMER \"C\"\n    TITLE \"Three\"\n"
	                                         "    INDEX 00 00:05:00\n    INDEX 01 00:06:37\n"));
	const std::vector<snurra_chapter> read = snurra_read_chapters(dir.filePath(QStringLiteral("mix.wav")));
	QCOMPARE(int(read.size()), 3);
	QCOMPARE(read[0].start_us, qint64(0));
	QCOMPARE(read[1].start_us, qint64(3000000));
	QCOMPARE(read[2].start_us, qint64(6000000 + 37 * 1000000 / 75));
	QCOMPARE(read[0].title, QStringLiteral("A - One"));
	QCOMPARE(read[1].title, QStringLiteral("Sheet DJ - Two"));
	QCOMPARE(read[2].title, QStringLiteral("C - Three"));

	QVERIFY(write(QStringLiteral("two.cue"), "FILE \"a.wav\" WAVE\n  TRACK 01 AUDIO\n    TITLE \"A1\"\n    INDEX 01 00:00:00\n"
	                                         "  TRACK 02 AUDIO\n    TITLE \"A2\"\n    INDEX 01 00:01:00\n"
	                                         "FILE \"b.wav\" WAVE\n  TRACK 03 AUDIO\n    TITLE \"B1\"\n    INDEX 01 00:00:00\n"));
	const std::vector<snurra_chapter> b = snurra_read_cue(dir.filePath(QStringLiteral("two.cue")), dir.filePath(QStringLiteral("b.wav")));
	QCOMPARE(int(b.size()), 1);
	QCOMPARE(b[0].title, QStringLiteral("B1"));
	QCOMPARE(int(snurra_read_cue(dir.filePath(QStringLiteral("two.cue")), dir.filePath(QStringLiteral("a.wav"))).size()), 2);
}

/*
 * A train's crossfade as curves (project.md sec 3b): A 10 s, B 4 s and C
 * 10 s in a lane, D 6 s alone below. The overlap is 5 s capped at half the
 * shorter, so 2 s each side of B: A fades out over its last fifth, B in
 * and out over a half each, C in over its first fifth; D, with no
 * neighbour, has none. Drawn: A's waveform is not what it is without.
 */
void embed_test::a_trains_crossfade_is_drawn_on_its_tiles() {
	snurra_node node;
	auto lasting = [](const QString &name, int row, int column, qint64 us) {
		snurra_tile_state state = placed(name, row, column);
		state.duration_us = us;
		return state;
	};
	snurra_tile *a = node.add_tile(lasting(QStringLiteral("a"), 0, 0, 10000000));
	snurra_tile *b = node.add_tile(lasting(QStringLiteral("b"), 0, 1, 4000000));
	snurra_tile *c = node.add_tile(lasting(QStringLiteral("c"), 0, 2, 10000000));
	snurra_tile *d = node.add_tile(lasting(QStringLiteral("d"), 1, 0, 6000000));
	node.resize(800, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	auto near = [](QPair<double, double> got, double in, double out) {
		return qAbs(got.first - in) < 1e-3 && qAbs(got.second - out) < 1e-3;
	};
	QTRY_VERIFY_WITH_TIMEOUT(near(a->crossfade(), 0, 0.2), 2000);
	QVERIFY2(near(b->crossfade(), 0.5, 0.5), "B does not cross both ways over half of it");
	QVERIFY2(near(c->crossfade(), 0.2, 0), "C does not fade in over its first fifth");
	QVERIFY2(near(d->crossfade(), 0, 0), "a lone lane has a crossfade");

	QWidget *waveform = waveform_of(a);
	QVERIFY(waveform);
	const QImage with = waveform->grab().toImage();
	a->set_crossfade(0, 0);
	const QImage without = waveform->grab().toImage();
	int differ = 0;
	for (int y = 0; y < with.height(); ++y)
		for (int x = 0; x < with.width(); ++x)
			if (with.pixel(x, y) != without.pixel(x, y)) {
				QVERIFY2(x >= with.width() * 0.8 - 2, "the fade out is drawn outside A's last fifth");
				++differ;
			}
	QVERIFY2(differ > with.width() / 10, "A's fade out is not drawn");
}

/*
 * A host's dark palette (hydra's, qtkit's, which BeerSSH and fuzzypickles
 * take): Mid darker than the window, as a style shades frames. The part
 * of the waveform still to come stands off the ground all the same --
 * drawn in Mid, it was 0.04 of luma from it, all but unseen.
 */
void embed_test::the_waveform_to_come_shows_on_a_hosts_dark_palette() {
	snurra_node node;
	QPalette dark;
	const QColor window(0x2b, 0x2b, 0x2e);
	dark.setColor(QPalette::Window, window);
	dark.setColor(QPalette::WindowText, QColor(0xe6, 0xe6, 0xe6));
	dark.setColor(QPalette::Text, QColor(0xe6, 0xe6, 0xe6));
	dark.setColor(QPalette::Base, QColor(0x1f, 0x1f, 0x22));
	dark.setColor(QPalette::Highlight, QColor(0x3d, 0x7e, 0xb8));
	dark.setColor(QPalette::Mid, window.darker(130));
	/* As a host gives it: the whole application's. */
	const QPalette was = QApplication::palette();
	QApplication::setPalette(dark);
	auto restore = qScopeGuard([was] { QApplication::setPalette(was); });
	snurra_tile_state tone = placed(QStringLiteral("tone:220"), 0, 0);
	tone.playing = false;
	snurra_tile *tile = node.add_tile(tone);
	node.resize(600, 200);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QWidget *waveform = waveform_of(tile);
	QVERIFY(waveform);
	auto luma = [](const QColor &c) { return 0.2126 * c.redF() + 0.7152 * c.greenF() + 0.0722 * c.blueF(); };
	auto seen = [&] {
		const QImage drawn = waveform->grab().toImage();
		int count = 0;
		for (int y = 0; y < drawn.height(); ++y)
			for (int x = 0; x < drawn.width(); ++x)
				if (luma(drawn.pixelColor(x, y)) - luma(window) > 0.12) ++count;
		/* More than the playhead's one column. */
		return count > 4 * drawn.height();
	};
	QTRY_VERIFY_WITH_TIMEOUT(seen(), 3000);
}

/*
 * About (the holder, 2026-11-23): in the window's right-click menu, as
 * the player sets it -- its version and copyright, the address escaped --
 * and not there in a host's window, which has its own; the waveforms'
 * look the same.
 */
void embed_test::about_is_in_the_right_click_menu() {
	snurra_node node;
	snurra_tile *tile = node.add_tile(placed(QStringLiteral("tone:220"), 0, 0));
	node.resize(600, 200);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	auto offered = [&]() -> QString {
		QString said;
		QTimer::singleShot(200, [&said] {
			QMenu *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
			if (!menu) return;
			bool colours = false;
			for (QAction *action : menu->actions()) {
				if (action->objectName() == QLatin1String("snurra-about")) said = action->text();
				/* The waveforms' look with it, the player's too. */
				if (action->menu() && action->text() == QLatin1String("Waveform colours")) colours = true;
			}
			if (colours) said += QStringLiteral(" + colours");
			menu->close();
		});
		const QPoint over = tile->geometry().center();
		QContextMenuEvent asked(QContextMenuEvent::Mouse, over, node.mapToGlobal(over));
		QCoreApplication::sendEvent(&node, &asked);
		QTest::qWait(300);
		return said;
	};
	QVERIFY2(offered().isEmpty(), "a host's window offers snurra's About");
	snurra_set_about(QStringLiteral("<p>snurra 9</p><p>%1</p>")
	                         .arg(QStringLiteral("Copyright (C) 2026 Nabeel Sowan <nabeel@vibes.se>").toHtmlEscaped()));
	auto unset = qScopeGuard([] { snurra_set_about(QString()); });
	QCOMPARE(offered(), QStringLiteral("About snurra + colours"));

	/* Chosen, the box says whose, the address shown rather than dropped. */
	QString shown;
	QTimer::singleShot(200, [&shown] {
		QMenu *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
		if (!menu) return;
		for (QAction *action : menu->actions())
			if (action->objectName() == QLatin1String("snurra-about")) {
				QTimer::singleShot(300, [&shown] {
					if (QMessageBox *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
						QTextDocument text;
						text.setHtml(box->text());
						shown = text.toPlainText();
						box->accept();
					}
				});
				action->trigger();
			}
		menu->close();
	});
	const QPoint over = tile->geometry().center();
	QContextMenuEvent asked(QContextMenuEvent::Mouse, over, node.mapToGlobal(over));
	QCoreApplication::sendEvent(&node, &asked);
	QTRY_VERIFY_WITH_TIMEOUT(!shown.isEmpty(), 3000);
	QVERIFY2(shown.contains(QLatin1String("Copyright (C) 2026 Nabeel Sowan <nabeel@vibes.se>")), qPrintable(shown));
}

/*
 * Sync (project.md sec 4): two kicks stacked and playing, 120 BPM and 126,
 * their beats apart. Sync on the 126: its tempo becomes 120/126, and once
 * the bend has played out its beats fall on the 120's, to a millisecond.
 */
void embed_test::sync_matches_a_beat_to_another() {
	QTemporaryDir dir;
	const QString slow = kick_file(dir, QStringLiteral("slow.wav"), 120, 0.1);
	const QString fast = kick_file(dir, QStringLiteral("fast.wav"), 126, 0.33);
	snurra_node node;
	snurra_tile_state a = placed(slow, 0, 0);
	snurra_tile_state b = placed(fast, 1, 0);
	a.duration_us = b.duration_us = 20000000;
	snurra_tile *leader = node.add_tile(a);
	snurra_tile *follower = node.add_tile(b);
	QTRY_VERIFY_WITH_TIMEOUT(leader->beats().valid() && follower->beats().valid(), 15000);
	leader->request_playing(true);
	QTest::qWait(500);
	QVERIFY(leader->playing() && follower->playing());
	QVERIFY(node.sync(follower));
	QVERIFY2(std::abs(follower->tempo() * follower->beats().bpm() - leader->tempo() * leader->beats().bpm()) < 0.01,
	         qPrintable(QStringLiteral("tempo %1 makes %2 BPM against %3")
	                            .arg(follower->tempo())
	                            .arg(follower->tempo() * follower->beats().bpm())
	                            .arg(leader->beats().bpm())));
	QTest::qWait(3500);   /* half a beat at most, bent at a tenth: under 2.5 s */
	auto phase_ms = [](snurra_tile *tile) {
		const snurra_beat_grid grid = tile->beats();
		const double beats = (double(tile->frame_now()) - grid.first) / grid.period;
		return (beats - std::floor(beats)) * grid.period / 48000 / tile->tempo() * 1000;
	};
	double apart = phase_ms(follower) - phase_ms(leader);
	const double beat_ms = 60000.0 / 120;
	if (apart > beat_ms / 2) apart -= beat_ms;
	if (apart < -beat_ms / 2) apart += beat_ms;
	qInfo("sync: tempo %.5f, beats %.2f ms apart", follower->tempo(), apart);
	/* Within 2 ms: the follower is off tempo 1 with key lock on (the
	 * default since 2026-11-25), so it is read through the vocoder, which moves
	 * in its own grains -- 1.2 ms measured where varispeed gave under 1.
	 * Two beats are heard as a flam from about 5 ms. */
	QVERIFY2(std::abs(apart) < 2, qPrintable(QStringLiteral("the beats %1 ms apart").arg(apart)));
}

/*
 * Tempo in a stack (project.md sec 4): the lower lane at +10 %. A seek of
 * the group to 10 s puts the upper at 10 s of its track and the lower at
 * 11 s; played on, the lower's track goes 1.1 times as fast.
 */
void embed_test::a_lane_at_a_tempo_keeps_the_groups_time() {
	snurra_node node;
	snurra_tile_state a = placed(QStringLiteral("a"), 0, 0);
	snurra_tile_state b = placed(QStringLiteral("b"), 1, 0);
	a.duration_us = b.duration_us = 60000000;
	snurra_tile *upper = node.add_tile(a);
	snurra_tile *lower = node.add_tile(b);
	lower->set_tempo(1.1f);
	upper->jump(1, false);   /* the group, paused, to 10 s */
	QTest::qWait(100);
	QCOMPARE(upper->state().position_us, qint64(10000000));
	QCOMPARE(lower->state().position_us, qint64(11000000));
	upper->request_playing(true);
	QTest::qWait(1200);
	const double up = double(upper->state().position_now() - 10000000);
	const double down = double(lower->state().position_now() - 11000000);
	qInfo("played: upper %.0f us, lower %.0f us, %.4f times", up, down, down / up);
	QVERIFY2(up > 500000, "the group did not play");
	QVERIFY2(std::abs(down / up - 1.1) < 0.01, qPrintable(QStringLiteral("the lower went %1 times as fast").arg(down / up)));
}

/*
 * The facade (embed.h), as BeerSSH uses it: a host's bytes, a quarter here,
 * play and hold where they stop; closing every tile says emptied. Names say
 * what snurra would try.
 */
void embed_test::a_player_plays_a_hosts_bytes_and_says_when_empty() {
#ifdef CONFIG_SNURRA_DJ
	QCOMPARE(SNURRA_EMBED_VERSION, 10);   /* 2: subtitles; 3: snurra_dj; 4: position, state, ended; 5: four decks, the wire; 6: a nested track's socket; 7: unfold on arrival; 8: show_player; 9: import_bindings; 10: a part, held, sent, said, compact */
	QVERIFY(snurra_player::can_play(QStringLiteral("set.FLAC")));
	QVERIFY(snurra_player::can_play(QStringLiteral("film.mkv")));
	QVERIFY(!snurra_player::can_play(QStringLiteral("notes.txt")));
	QVERIFY(!snurra_player::can_play(QStringLiteral("README")));
	/* The kinds the browser adds by extension, a host's player too. */
	for (const char *name : { "a.tta", "a.caf", "a.eac3", "a.VOB", "a.mpc" })
		QVERIFY2(snurra_player::can_play(QString::fromLatin1(name)), name);
	QCOMPARE(snurra_player::can_play(QStringLiteral("a.xm")), snurra_playable_by_name(QStringLiteral("a.xm")));

	auto bytes = std::make_shared<memory_bytes>(make_wav(48000 * 4));
	bytes->arrive(0, bytes->size() / 4);
	snurra_player player;
	QSignalSpy emptied(&player, &snurra_player::emptied);
	QVERIFY(!player.open(snurra_media{ QStringLiteral("nothing.wav"), QString(), nullptr }));
	QVERIFY(player.open(snurra_media{ QStringLiteral("song.wav"), QString(), bytes }));
	QCOMPARE(player.count(), 1);
	snurra_tile *tile = player.findChild<snurra_tile *>();
	QVERIFY(tile);
	qint64 held = -1;
	qint64 last = -2;
	for (int i = 0; i < 60 && held < 0; ++i) {
		QTest::qWait(100);
		const qint64 now = tile->state().position_now();
		if (now > 0 && now == last) held = now;
		last = now;
	}
	QVERIFY2(held > 500000 && held < 1100000, qPrintable(QStringLiteral("held at %1 us").arg(held)));
	player.close_all();
	QCOMPARE(emptied.count(), 1);
	QCOMPARE(player.count(), 0);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

void embed_test::a_player_says_where_each_tile_is_and_that_it_ended() {
	using state = snurra_player::play_state;
	auto bytes = std::make_shared<memory_bytes>(make_wav(48000 * 2));
	bytes->arrive(0, bytes->size() / 4);   /* about half a second */
	snurra_player player;
	QSignalSpy ended(&player, &snurra_player::ended);
	QCOMPARE(player.state_of(0), state::none);
	QCOMPARE(player.position_ms(0), qint64(-1));
	QVERIFY(player.open(snurra_media{ QStringLiteral("song.wav"), QString(), bytes }));
	QCOMPARE(player.state_of(1), state::none);

	/* It plays, then waits where the bytes stop -- asked to play, silent. */
	QTRY_COMPARE_WITH_TIMEOUT(player.state_of(0), state::playing, 3000);
	QTRY_COMPARE_WITH_TIMEOUT(player.state_of(0), state::waiting, 5000);
	const qint64 held = player.position_ms(0);
	QVERIFY2(held > 250 && held < 600, qPrintable(QStringLiteral("waiting at %1 ms").arg(held)));
	QTRY_COMPARE_WITH_TIMEOUT(player.length_ms(0), qint64(2000), 3000);
	QCOMPARE(ended.count(), 0);

	/* Paused by the person is paused, not waiting. */
	snurra_tile *tile = player.findChild<snurra_tile *>();
	QVERIFY(tile);
	tile->set_playing(false);
	QCOMPARE(player.state_of(0), state::paused);
	tile->set_playing(true);

	/* The rest comes: it plays on, to the end, and says so once. */
	bytes->arrive(0, bytes->size());
	QTRY_COMPARE_WITH_TIMEOUT(player.state_of(0), state::playing, 3000);
	QVERIFY(player.position_ms(0) >= held);
	QVERIFY2(ended.wait(5000), "no ended() at the end");
	QCOMPARE(ended.count(), 1);
	QCOMPARE(ended.first().at(0).toString(), QStringLiteral("song.wav"));
	QCOMPARE(player.state_of(0), state::ended);
	QVERIFY(player.position_ms(0) > 1900);
	QTest::qWait(300);
	QCOMPARE(ended.count(), 1);
	QCOMPARE(player.count(), 1);   /* the tile stays */
}

void embed_test::a_player_says_what_it_cannot_play() {
	auto bytes = std::make_shared<memory_bytes>(QByteArray(100000, 'x'));
	bytes->arrive(0, bytes->size());
	snurra_player player;
	QSignalSpy failed(&player, &snurra_player::failed);
	QVERIFY(player.open(snurra_media{ QStringLiteral("junk.mp3"), QString(), bytes }));
	QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 1, 5000);
	/* And the tile says so, where a person looks: across its waveform. */
	snurra_tile *tile = player.findChild<snurra_tile *>();
	QVERIFY(waveform_of(tile)->toolTip().contains(QStringLiteral("cannot play")));
	QCOMPARE(failed.first().at(0).toString(), QStringLiteral("junk.mp3"));
	QVERIFY(!failed.first().at(1).toString().isEmpty());
}

/* Bytes that count calls, and note any made once the host was told none
 * would come. */
class watched_bytes : public memory_bytes {
public:
	using memory_bytes::memory_bytes;
	int64_t read(int64_t offset, uint8_t *out, int64_t n) override {
		if (closed.load()) ++after;
		return memory_bytes::read(offset, out, n);
	}
	void wait(int ms) override {
		if (closed.load()) ++after;
		memory_bytes::wait(ms);
	}
	std::atomic<bool> closed{ false };
	std::atomic<int> after{ 0 };
};

/* Deleted while a reader waits on bytes not here: once the destructor has
 * returned, nothing calls the bytes again (embed.h). */
void embed_test::a_player_deleted_at_once_never_calls_the_bytes_again() {
	auto bytes = std::make_shared<watched_bytes>(make_wav(48000 * 4));
	bytes->arrive(0, bytes->size() / 8);
	/* Another player holds the engine, so its going does not join the
	 * readers for this one. */
	snurra_player other;
	auto held = std::make_shared<memory_bytes>(make_wav(48000));
	held->arrive(0, held->size());
	QVERIFY(other.open(snurra_media{ QStringLiteral("held.wav"), QString(), held }));
	auto player = std::make_unique<snurra_player>();
	QVERIFY(player->open(snurra_media{ QStringLiteral("song.wav"), QString(), bytes }));
	QTest::qWait(800);   /* playing, then waiting where the bytes stop */
	/* The control: a reader waiting on bytes not here does call them. */
	bytes->closed = true;
	std::this_thread::sleep_for(std::chrono::milliseconds(300));
	const int waiting = bytes->after.exchange(0);
	bytes->closed = false;
	qInfo("a waiting reader called the bytes %d times in 300 ms", waiting);
	QVERIFY2(waiting > 0, "the reader was not waiting on the bytes: nothing to prove");
	player.reset();
	bytes->closed = true;
	/* No event loop: nothing of snurra's can be swept up meanwhile, so a
	 * reader still alive would be calling. */
	std::this_thread::sleep_for(std::chrono::milliseconds(300));
	QCOMPARE(bytes->after.load(), 0);
	QTest::qWait(200);
	QCOMPARE(bytes->after.load(), 0);
}

int run_embed_tests(int argc, char **argv) {
	embed_test test;
	return QTest::qExec(&test, argc, argv);
}

/*
 * The drum follower under a deck (project.md sec 3g): a track of off-beat
 * hats alone, nothing below 150 Hz; the DRUMS button shows its panel,
 * whose switch turns it on with its knobs' parameters -- following little
 * of the track, four on the floor -- and its bars have kicks on 0 4 8 12,
 * heard in the main output as a low end the track does not have; off, it
 * is gone within a second. A controller's knob learned as drum_density
 * turns that knob and the follower hears it; the knob is kept. With the
 * deck view telling the drum follower nothing, it never composes and the
 * test fails.
 */
/*
 * Where the drum follower's kicks land against the deck's own beats, in
 * what goes out: a deck of 4 kHz clicks on its grid's beats and a kick
 * on each, their onsets within a few milliseconds -- at the deck's own
 * tempo, and 8 % faster with the key locked, read through the vocoder. Two
 * beats are heard as a flam from about 5 ms (the holder, 2026-12-23:
 * "the beat detection isn't perfect").
 */
void embed_test::the_drum_followers_kicks_land_on_the_decks_beats() {
#ifdef CONFIG_SNURRA_DJ
#ifdef CONFIG_SNURRA_FOLLOWERS
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("drum"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("drum")); });
	QTemporaryDir dir, captures;
	qputenv("SNURRA_OUTPUT", "capture:" + captures.path().toLocal8Bit());
	auto quiet = qScopeGuard([] { qputenv("SNURRA_OUTPUT", "null"); });
	const QString path = dir.filePath(QStringLiteral("clicks.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		/* 2 ms of 4 kHz at each beat, 120 BPM, nothing below. */
		file.write(make_wav_of(48000 * 40, [](int i) {
			const int into = i % 24000;
			return into < 96 ? int(26000 * std::sin(2 * M_PI * 4000 * into / 48000.0)) : 0;
		}));
	}
	snurra_cache_beats(path, -1, snurra_beat_grid{ 24000, 0, 10, 48000 });
	snurra_dj dj;
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	snurra_tile *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(deck);
	QTRY_VERIFY_WITH_TIMEOUT(deck->deck()->length() > 0 && deck->beats().valid(), 10000);
	snurra_drum_follower *drums = dj.followers()->follower_as<snurra_drum_follower>("drum");
	QVERIFY(drums);
	snurra_drum_params asked;
	asked.follow = 0;
	asked.ghost = 0;
	asked.fill = 0;
	asked.snare = 0;
	asked.hat = 0;
	asked.clap = 0;
	asked.kick = 0.9f;
	asked.level = 0.5f;
	drums->set_params(asked);
	drums->set_fill_every(0);
	drums->set_by_parts(false);
	drums->set_on(true);
	auto captured = [&captures] {
		QFile file(QDir(captures.path()).filePath(QStringLiteral("%1.capture").arg(QCoreApplication::applicationPid())));
		std::vector<float> left;
		if (!file.open(QIODevice::ReadOnly)) return left;
		const QByteArray all = file.readAll();
		for (qsizetype at = 0; at + 12 <= all.size();) {
			int32_t frames = 0;
			std::memcpy(&frames, all.constData() + at + 8, 4);
			const qsizetype size = 12 + qsizetype(frames) * 8;
			if (at + size > all.size()) break;
			const float *samples = reinterpret_cast<const float *>(all.constData() + at + 12);
			for (int i = 0; i < frames; ++i) left.push_back(samples[2 * i]);
			at += size;
		}
		return left;
	};
	/* Each click's onset (over 2 kHz) and the kick's after it (under 200 Hz),
	 * from `from` on: their distances in ms, the kick's later. */
	auto apart = [](const std::vector<float> &x, size_t from, double beat_frames) {
		const double rc_high = 1 / (2 * M_PI * 2000), rc_low = 1 / (2 * M_PI * 200), dt = 1 / 48000.0;
		const float a_high = float(rc_high / (rc_high + dt)), a_low = float(dt / (rc_low + dt));
		std::vector<float> high(x.size()), low(x.size());
		float h = 0, l1 = 0, l2 = 0, last = 0;
		for (size_t i = 0; i < x.size(); ++i) {
			h = a_high * (h + x[i] - last);
			last = x[i];
			l1 += a_low * (x[i] - l1);
			l2 += a_low * (l1 - l2);
			high[i] = std::abs(h);
			low[i] = std::abs(l2);
		}
		std::vector<double> ms;
		const size_t half = size_t(beat_frames / 2);
		for (size_t i = from; i + 2 * size_t(beat_frames) < x.size(); ++i) {
			if (high[i] < 0.2f) continue;
			/* A click: the kick within half a beat either side, its onset
			 * where its envelope (the loudest of the last 10 ms, a 50 Hz
			 * period's half and more) rises fastest over 5 ms -- the tail
			 * of the one before is still there. */
			const size_t a = i - std::min(i, half) + 720, b = i + half;
			double rise_most = 0;
			size_t at = 0;
			auto envelope = [&low](size_t k) {
				float most = 0;
				for (size_t j = k - 480; j <= k; ++j) most = std::max(most, low[j]);
				return most;
			};
			for (size_t k = a; k < b; k += 24) {
				const double rise = envelope(k) - envelope(k - 240);
				if (rise > rise_most) {
					rise_most = rise;
					at = k;
				}
			}
			if (rise_most > 0.02) ms.push_back((double(at) - double(i)) / 48.0);
			i += half;
		}
		return ms;
	};
	for (const float tempo : { 1.0f, 1.08f }) {
		deck->set_key_lock(true);
		deck->set_tempo(tempo);
		deck->set_playing(true);
		QTRY_VERIFY_WITH_TIMEOUT(drums->bar_now() >= 2, 16000);
		const size_t from = captured().size();
		QTest::qWait(4000);
		const std::vector<float> heard = captured();
		deck->set_playing(false);
		const std::vector<double> ms = apart(heard, from, 24000 / tempo);
		QStringList said;
		double worst = 0, mean = 0;
		for (double m : ms) {
			said << QString::number(m, 'f', 1);
			worst = std::max(worst, std::abs(m));
			mean += m / double(ms.size());
		}
		qInfo("tempo %.2f: the kicks %.1f ms after the deck's beats on average, at worst %.1f (%s)", double(tempo), mean, worst, qPrintable(said.join(QLatin1Char(' '))));
		QVERIFY2(ms.size() >= 5, qPrintable(said.join(QLatin1Char(' '))));
		QVERIFY2(worst < 5, qPrintable(QStringLiteral("tempo %1: %2").arg(tempo).arg(said.join(QLatin1Char(' ')))));
		QTest::qWait(300);
	}
#else
	QSKIP("built without the followers (CONFIG_SNURRA_FOLLOWERS)");
#endif
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

void embed_test::the_drum_follower_plays_under_a_deck_and_its_panel_sets_it() {
#ifdef CONFIG_SNURRA_DJ
#ifdef CONFIG_SNURRA_FOLLOWERS
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("drum"));
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
	auto clean = qScopeGuard([] {
		QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("drum"));
		QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
	});
	{
		snurra_bindings bindings;
		bindings.bind(QStringLiteral("pads/ch1/cc21"), QStringLiteral("drum_density"), snurra_control_kind::absolute);
		bindings.save();
	}
	QTemporaryDir dir, captures;
	qputenv("SNURRA_OUTPUT", "capture:" + captures.path().toLocal8Bit());
	auto quiet = qScopeGuard([] { qputenv("SNURRA_OUTPUT", "null"); });
	const QString path = dir.filePath(QStringLiteral("hats.wav"));
	{
		/* A bar of hats on the off beats, made by the follower's own voice. */
		std::vector<float> bar(size_t(2 * 96000));
		snurra_drum_voice voice;
		snurra_drum_params sound;
		sound.level = 1;
		for (int s = 0; s < 16; ++s) {
			if (s % 4 == 2) voice.hit(SNURRA_DRUM_HAT, 1);
			voice.render_add(bar.data() + 2 * s * 6000, 6000, 48000, sound);
		}
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 32, [&bar](int i) { return int(20000 * bar[size_t(2 * (i % 96000))]); }));
	}
	snurra_cache_beats(path, -1, snurra_beat_grid{ 24000, 0, 10, 48000 });
	snurra_dj dj;
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	snurra_tile *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(deck);
	QTRY_VERIFY_WITH_TIMEOUT(deck->deck()->length() > 0 && deck->beats().valid(), 10000);
	/* Its panel, by the FOLLOWERS button (or the row's "more", where it has
	 * folded there). */
	QToolButton *button = dj.findChild<QToolButton *>(QStringLiteral("snurra-followers-toggle"));
	QVERIFY(button);
	QWidget *window = dj.findChild<QWidget *>(QStringLiteral("snurra-followers-window"));
	QVERIFY(window && !window->isVisible());
	button->toggle();
	QTRY_VERIFY(window->isVisible());
	snurra_drum_panel *panel = window->findChild<snurra_drum_panel *>();
	QVERIFY(panel);
	for (QLabel *word : panel->findChildren<QLabel *>())
		QVERIFY2(word->width() >= word->fontMetrics().horizontalAdvance(word->text()), qPrintable(QStringLiteral("%1 %2 wide").arg(word->text()).arg(word->width())));
	panel->findChild<QDial *>(QStringLiteral("snurra-drum-follow"))->setValue(0);
	panel->findChild<QDial *>(QStringLiteral("snurra-drum-fill"))->setValue(0);
	panel->findChild<QDial *>(QStringLiteral("snurra-drum-memory"))->setValue(100);
	panel->findChild<QToolButton *>(QStringLiteral("snurra-drum-on"))->click();
	snurra_drum_follower *drums = dj.followers()->follower_as<snurra_drum_follower>("drum");
	QVERIFY(drums && drums->on());
	QCOMPARE(drums->params().follow, 0.0f);
	deck->set_playing(true);
	QTRY_VERIFY_WITH_TIMEOUT(drums->bar_now() >= 3, 16000);
	snurra_drum_bar hits;
	QVERIFY(drums->hits_of(drums->bar_now(), hits));
	std::set<int> kicks;
	for (int s = 0; s < 16; ++s)
		if (hits[size_t(s)].velocity[SNURRA_DRUM_KICK] > 0) kicks.insert(s);
	QVERIFY2(kicks == (std::set<int>{ 0, 4, 8, 12 }), qPrintable(QStringLiteral("%1 kicks").arg(kicks.size())));
	/* The view: what is coming is there before it is heard; a beat pressed
	 * is a bar's first, at once, and the next time the track is played. */
	{
		snurra_follower_view *view = panel->findChild<snurra_follower_view *>();
		QVERIFY(view && view->isVisible());
		double now = 0;
		QTRY_VERIFY_WITH_TIMEOUT(drums->heard_now(now, snurra_clock_us()), 10000);
		const int64_t next = int64_t(std::floor(now / 4)) + 2;
		snurra_follower::row_t kick;
		QTRY_VERIFY_WITH_TIMEOUT((drums->row(2, next, kick), kick.known), 4000);
		QVERIFY(kick.plays[0] > 0);
		QTest::qWait(100);
		const int was = drums->one();
		const double pressed = std::floor(view->beat_at(view->width() / 2.0) / 4) * 4 + 3;   /* a bar's last beat */
		QTest::mouseClick(view, Qt::LeftButton, {}, QPoint(int(std::lround(view->x_of(pressed))), view->height() / 2));
		QCOMPARE(drums->one(), (was + 3) % 4);
		QVERIFY(drums->one_pressed());
		const double kept = snurra_kept_one(path, deck->state().audio_track);
		QVERIFY2(kept >= 0 && std::abs(std::remainder(kept / 0.5 - drums->one(), 4)) < 0.05, qPrintable(QString::number(kept)));
		drums->find_one();
		QVERIFY(!drums->one_pressed() && snurra_kept_one(path, deck->state().audio_track) < 0);
	}
	/* The main output so far, its left channel. */
	auto captured = [&captures] {
		QFile file(QDir(captures.path()).filePath(QStringLiteral("%1.capture").arg(QCoreApplication::applicationPid())));
		std::vector<float> left;
		if (!file.open(QIODevice::ReadOnly)) return left;
		const QByteArray all = file.readAll();
		for (qsizetype at = 0; at + 12 <= all.size();) {
			int32_t frames = 0;
			std::memcpy(&frames, all.constData() + at + 8, 4);
			const qsizetype size = 12 + qsizetype(frames) * 8;
			if (at + size > all.size()) break;
			const float *samples = reinterpret_cast<const float *>(all.constData() + at + 12);
			for (int i = 0; i < frames; ++i) left.push_back(samples[2 * i]);
			at += size;
		}
		return left;
	};
	auto low_end = [](const std::vector<float> &x, size_t n) {
		/* The kick's 50 to 150 Hz, at its strongest. */
		double most = 0;
		for (double hz : { 50.0, 60.0, 80.0, 100.0 }) {
			const double c = 2 * std::cos(2 * M_PI * hz / 48000);
			double s1 = 0, s2 = 0;
			for (size_t i = x.size() - n; i < x.size(); ++i) {
				const double v = x[i] + c * s1 - s2;
				s2 = s1;
				s1 = v;
			}
			most = std::max(most, s1 * s1 + s2 * s2 - c * s1 * s2);
		}
		return most;
	};
	QTest::qWait(500);
	const double on_low = low_end(captured(), 48000);
	QVERIFY2(on_low > 1e4, qPrintable(QString::number(on_low)));
	/* A controller's knob, three quarters up: the follower hears it. */
	QVERIFY(dj.take_controllers());
	snurra_controller *controller = dj.findChild<snurra_controller *>();
	QVERIFY(controller);
	snurra_midi_event turn;
	turn.port = QStringLiteral("pads");
	turn.kind = snurra_midi_event::cc;
	turn.number = 21;
	turn.value = 95;
	turn.at_us = snurra_clock_us();
	controller->take(turn);
	QTRY_COMPARE(drums->params().density, 0.75f);
	QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("drum/density")).toInt(), 75);
	/* The pads' sound of one's own for the kick is the follower's too, and
	 * none again with none chosen. */
	const QString own = dir.filePath(QStringLiteral("own_kick.wav"));
	{
		QFile file(own);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(4800, [](int i) { return int(10000 * std::sin(2 * M_PI * 1000 * i / 48000.0)); }));
	}
	QCOMPARE(drums->sample(SNURRA_DRUM_KICK), static_cast<const snurra_sample *>(nullptr));
	snurra_drum_sounds::all().choose(snurra_fx::kick, own);
	QTRY_VERIFY_WITH_TIMEOUT(drums->sample(SNURRA_DRUM_KICK) != nullptr, 5000);
	QCOMPARE(drums->sample(SNURRA_DRUM_KICK), snurra_drum_sounds::all().sound(snurra_fx::kick).get());
	snurra_drum_sounds::all().choose(snurra_fx::kick, QString());
	QTRY_COMPARE(drums->sample(SNURRA_DRUM_KICK), static_cast<const snurra_sample *>(nullptr));
	/* Off: the low end gone within a second. */
	drums->set_on(false);
	QTest::qWait(1000);
	const double off_low = low_end(captured(), 12000);
	QVERIFY2(off_low < on_low / 1000, qPrintable(QStringLiteral("%1 against %2").arg(off_low).arg(on_low)));
	deck->set_playing(false);
#else
	QSKIP("built without the followers (CONFIG_SNURRA_FOLLOWERS)");
#endif
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/* FILL, over a deck of Am F C G with four followers on: the same bar of
 * each has the gesture, the bass led into the next bar's own root, and all
 * of them strike that bar's first sixteenth. A follower off is left off.
 * Then by itself every four bars, and kept. */
void embed_test::a_fill_is_played_by_every_follower_that_is_on() {
#if defined(CONFIG_SNURRA_DJ) && defined(CONFIG_SNURRA_FOLLOWERS)
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("followers")); });
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("chords.wav"));
	const int played[4][3] = { { 69, 72, 76 }, { 72, 77, 81 }, { 72, 76, 79 }, { 74, 79, 83 } };
	const int roots[4] = { 9, 5, 0, 7 };
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 48, [&](int i) {
			double v = 0;
			for (int n : played[(i / 96000) % 4]) v += std::sin(2 * M_PI * 440.0 * std::pow(2.0, (n - 69) / 12.0) * i / 48000);
			return int(4000 * v);
		}));
	}
	snurra_cache_beats(path, -1, snurra_beat_grid{ 24000, 0, 10, 48000 });
	snurra_dj dj;
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	snurra_tile *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QTRY_VERIFY_WITH_TIMEOUT(deck->deck()->length() > 0 && deck->beats().valid(), 10000);
	snurra_follower_rack *rack = dj.followers();
	QVERIFY(!rack->fill());   /* none on: nothing to fill */
	for (const char *word : { "bass", "drum", "chord", "guitar" }) rack->panel(QLatin1String(word))->on_button()->click();
	snurra_bass_follower *bass = rack->follower_as<snurra_bass_follower>("bass");
	snurra_drum_follower *drums = rack->follower_as<snurra_drum_follower>("drum");
	snurra_chord_follower *chords = rack->follower_as<snurra_chord_follower>("chord");
	snurra_guitar_follower *guitar = rack->follower_as<snurra_guitar_follower>("guitar");
	deck->set_playing(true);
	QTRY_VERIFY_WITH_TIMEOUT(bass->bar_now() >= 1 && drums->bar_now() >= 1 && chords->bar_now() >= 1 && guitar->bar_now() >= 1, 16000);
	QTest::mousePress(rack->fill_button(), Qt::LeftButton);
	QTest::mouseRelease(rack->fill_button(), Qt::LeftButton);
	QVERIFY(drums->filling() && bass->filling());
	/* Lit at once, and not asked of the bar it ends on, which may be past. */
	QTRY_VERIFY_WITH_TIMEOUT(snurra_shown_active(rack->fill_button()), 1000);
	/* The first gesture is the roll: its last four sixteenths, rising. */
	int64_t bar = -1;
	snurra_drum_bar hits;
	auto rolled = [&] {
		for (int64_t one = drums->bar_now(); one <= drums->bar_now() + 1; ++one)
			if (drums->hits_of(one, hits) && hits[15].velocity[SNURRA_DRUM_SNARE] > 0.99f && hits[13].velocity[SNURRA_DRUM_SNARE] > 0.8f && hits[13].velocity[SNURRA_DRUM_HAT] == 0) {
				bar = one;
				return true;
			}
		return false;
	};
	QTRY_VERIFY_WITH_TIMEOUT(rolled(), 2000);
	const int next = roots[(bar + 1) % 4];
	snurra_bass_bar notes;
	QTRY_VERIFY_WITH_TIMEOUT(bass->notes_of(bar, notes) && notes[15].on && notes[15].pitch % 12 == (next + 11) % 12, 4000);
	QCOMPARE(notes[12].pitch % 12, (next + 7) % 12);
	snurra_chord_bar chord_bar;
	QTRY_VERIFY_WITH_TIMEOUT(chords->chords_of(bar, chord_bar) && chord_bar[14].on && chord_bar[14].velocity > 0.9f, 4000);
	QCOMPARE(chord_bar[14].mask >> roots[bar % 4] & 1, 1);
	/* Landed on by all of them. */
	QTRY_VERIFY_WITH_TIMEOUT(drums->hits_of(bar + 1, hits) && hits[0].velocity[SNURRA_DRUM_KICK] == 1.0f, 4000);
	QTRY_VERIFY_WITH_TIMEOUT(bass->notes_of(bar + 1, notes) && notes[0].on && notes[0].pitch % 12 == next && notes[0].velocity == 1.0f, 4000);
	QTRY_VERIFY_WITH_TIMEOUT(chords->chords_of(bar + 1, chord_bar) && chord_bar[0].on && chord_bar[0].velocity == 1.0f, 4000);
	snurra_guitar_bar strokes;
	QTRY_VERIFY_WITH_TIMEOUT(guitar->strokes_of(bar + 1, strokes) && strokes[0].on && !strokes[0].dead, 4000);
	QTRY_VERIFY_WITH_TIMEOUT(!snurra_shown_active(rack->fill_button()), 8000);   /* over */
	QVERIFY(!rack->panel(QStringLiteral("organ"))->on());

	/* By itself, every four. */
	QComboBox *every = rack->findChild<QComboBox *>(QStringLiteral("snurra-followers-fill-every"));
	every->setCurrentIndex(every->findData(4));
	QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("followers/fill_every")).toInt(), 4);
	QTRY_VERIFY_WITH_TIMEOUT(drums->bar_now() % 4 == 2, 12000);
	const int64_t due = drums->bar_now() + 1;
	auto due_is_filled = [&] {   /* from the pass after it was asked */
		if (!drums->hits_of(due, hits)) return false;
		snurra_drum_bar expected = hits;
		snurra_fill_drums(expected, snurra_fill{ 8, int((due / 4) % SNURRA_FILLS) });
		for (size_t s = 8; s < 16; ++s)
			for (size_t part = 0; part < SNURRA_DRUM_PARTS; ++part)
				if (std::abs(hits[s].velocity[part] - expected[s].velocity[part]) >= 0.01f) return false;
		return true;
	};
	QTRY_VERIFY_WITH_TIMEOUT(due_is_filled(), 2000);
	every->setCurrentIndex(0);
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("followers/fill_every")));
#else
	QSKIP("built without the decks view or the followers");
#endif
}

/* The followers by the track's parts (arrange.h): a track kept as a
 * breakdown to its ninth bar and a drop from there is played on with no
 * kick and one held bass note a half bar until then, rolled out of, landed
 * on and played in full after; PARTS let up, in full all through, and that
 * is kept. And what each part asks, by the rules alone. */
void embed_test::followers_play_by_the_tracks_parts() {
#if defined(CONFIG_SNURRA_DJ) && defined(CONFIG_SNURRA_FOLLOWERS)
	snurra_structure made;
	made.made = SNURRA_TRACK_CLUB;
	auto part = [&made](snurra_section_kind kind, qint64 at_us, float energy) {
		snurra_section one;
		one.kind = kind;
		one.at_us = at_us;
		one.energy = energy;
		made.parts.push_back(one);
	};
	constexpr qint64 BAR = 2000000;
	part(SNURRA_BREAKDOWN, 0, 0.2f);
	part(SNURRA_DROP, 8 * BAR, 1);
	part(SNURRA_VERSE, 16 * BAR, 0.7f);
	part(SNURRA_PART, 18 * BAR, 0.9f);
	part(SNURRA_PART, 30 * BAR, 0.4f);
	const std::vector<int64_t> starts = snurra_part_bars(made, [](qint64 us) { return double(us) / BAR; });
	auto place = [&made, &starts](int bar) { return snurra_place_in_bars(made, starts, bar, 0); };
	QCOMPARE(int(place(0).playing), int(SNURRA_PLAY_THIN));
	QVERIFY(!place(6).leads && place(7).leads && place(7).fill.kind == SNURRA_FILL_ROLL && place(7).fill.from == 8);
	QCOMPARE(int(place(8).playing), int(SNURRA_PLAY_FULL));
	QVERIFY(place(15).leads && place(15).fill.kind == SNURRA_FILL_BREAK && place(15).fill.from == 12);
	QVERIFY(place(16).playing == SNURRA_PLAY_HELD && !place(17).leads);   /* two bars: no part to lead out of */
	QVERIFY(place(20).playing == SNURRA_PLAY_FULL && place(31).playing == SNURRA_PLAY_HELD && !place(60).leads);
	QCOMPARE(int(snurra_place_in_bars(snurra_structure(), {}, 0, 0).playing), int(SNURRA_PLAY_FULL));

	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("followers")); });
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("parts.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 48, [](int i) {
			const double in_beat = std::fmod(i, 24000.0) / 48000;
			return int(5000 * std::sin(2 * M_PI * 220 * i / 48000.0) + 14000 * std::sin(2 * M_PI * 55 * in_beat) * std::exp(-in_beat * 12));
		}));
	}
	const snurra_beat_grid grid{ 24000, 0, 10, 48000 };
	snurra_cache_beats(path, -1, grid);
	made.parts.resize(2);
	snurra_cache_structure(path, -1, grid, made);
	snurra_dj dj;
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	snurra_tile *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QTRY_VERIFY_WITH_TIMEOUT(deck->deck()->length() > 0 && deck->beats().valid(), 10000);
	snurra_follower_rack *rack = dj.followers();
	QVERIFY(rack->by_parts() && rack->parts_button()->isChecked());
	for (const char *word : { "bass", "drum" }) rack->panel(QLatin1String(word))->on_button()->click();
	snurra_bass_follower *bass = rack->follower_as<snurra_bass_follower>("bass");
	snurra_drum_follower *drums = rack->follower_as<snurra_drum_follower>("drum");
	drums->set_one_at(0);   /* the bars where the parts are */
	deck->set_playing(true);
	auto kicks = [drums](int64_t bar) {
		snurra_drum_bar hits;
		if (!drums->hits_of(bar, hits)) return -1;
		return int(std::count_if(hits.begin(), hits.end(), [](const snurra_drum_step &one) { return one.velocity[SNURRA_DRUM_KICK] > 0; }));
	};
	QTRY_VERIFY_WITH_TIMEOUT(drums->bar_now() >= 1 && drums->bar_now() < 6, 20000);
	const int64_t early = drums->bar_now() + 1;
	QTRY_VERIFY_WITH_TIMEOUT(kicks(early) == 0, 4000);
	snurra_bass_bar notes;
	auto held = [&] {
		if (!bass->notes_of(early, notes)) return false;
		const int struck = int(std::count_if(notes.begin(), notes.end(), [](const snurra_bass_step &one) { return one.on; }));
		return struck >= 1 && struck <= 2;
	};
	QTRY_VERIFY_WITH_TIMEOUT(held(), 4000);
	deck->seek_by(6 * BAR - qint64(deck->deck()->position_at(snurra_clock_us()) * 1000000 / deck->deck()->rate()));
	snurra_drum_bar hits;
	QTRY_VERIFY_WITH_TIMEOUT(drums->hits_of(7, hits) && hits[15].velocity[SNURRA_DRUM_SNARE] > 0.99f && hits[13].velocity[SNURRA_DRUM_SNARE] > 0.8f, 8000);
	QTRY_VERIFY_WITH_TIMEOUT(drums->hits_of(8, hits) && hits[0].velocity[SNURRA_DRUM_KICK] == 1.0f, 8000);
	QTRY_VERIFY_WITH_TIMEOUT(kicks(9) > 1, 8000);
	/* Let up: in full where it was thin. */
	rack->parts_button()->click();
	QVERIFY(!rack->by_parts() && !drums->by_parts());
	QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("followers/by_parts")).toBool(), false);
	deck->seek_by(2 * BAR - qint64(deck->deck()->position_at(snurra_clock_us()) * 1000000 / deck->deck()->rate()));
	QTRY_VERIFY_WITH_TIMEOUT(kicks(4) > 1, 8000);
	rack->parts_button()->click();
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("followers/by_parts")));
#else
	QSKIP("built without the decks view or the followers");
#endif
}

/* A deck whose track slows down, from 120 to some 100 beats a minute (its
 * beats kept as found, beat_map.h): a loop, a hot cue and the phase are on
 * the beats where they are, though the grid is a straight one, and so is a
 * deck brought to it by SYNC. In a window the same track keeps its grid. */
void embed_test::a_deck_goes_by_a_moving_beat() {
#ifdef CONFIG_SNURRA_DJ
	snurra_tile::set_finds_hot_cues(false);
	auto finds = qScopeGuard([] { snurra_tile::set_finds_hot_cues(true); });
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("slowing.wav")), other = dir.filePath(QStringLiteral("other.wav"));
	for (const QString &one : { path, other }) {
		QFile file(one);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(60 * 48000, [](int i) { return (i / 2400) % 2 ? 9000 : 0; }));
	}
	const snurra_beat_grid grid{ 24000, 0, 10, 48000 };
	snurra_cache_beats(path, -1, grid);
	snurra_cache_beats(other, -1, grid);
	snurra_beat_map map;
	for (double at = 0.1, period = 0.5; at < 60; at += period, period += 0.001) map.at.push_back(at);
	snurra_cache_beat_map(path, -1, grid, map);
	auto near = [&map](double seconds) { return map.time_of(std::round(map.beat_of(seconds))); };
	snurra_dj dj;
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	for (int deck = 0; deck < 2; ++deck) {
		snurra_media media;
		media.path = deck ? other : path;
		QVERIFY(dj.load(deck, media));
	}
	snurra_tile *tile = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	snurra_tile *steady = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"))->findChild<snurra_tile *>();
	QTRY_VERIFY_WITH_TIMEOUT(tile->deck()->length() > 0 && tile->beats().valid() && steady->beats().valid(), 10000);
	tile->seek_by(40000000);
	QTRY_VERIFY_WITH_TIMEOUT(std::abs(tile->beats_here().bpm() - 60 / (map.time_of(map.beat_of(40) + 1) - 40)) < 0.5, 10000);
	QCOMPARE(tile->beats().bpm(), 120.0);
	const double rate = tile->deck()->rate();
	tile->set_loop_size(2);
	tile->set_loop(true);
	const double from = double(tile->loop_from()) / rate, to = double(tile->loop_to()) / rate;
	QVERIFY2(std::abs(from - near(from)) < 0.004 && std::abs(to - near(to)) < 0.004, qPrintable(QStringLiteral("%1 %2").arg(from - near(from)).arg(to - near(to))));
	QCOMPARE(std::round(map.beat_of(to) - map.beat_of(from)), 4.0);
	tile->set_loop(false);
	tile->seek_by(3170000);
	tile->move_hot_cue(0);
	const double cue = double(tile->hot_cue_us(0)) / 1e6;
	QVERIFY2(std::abs(cue - near(cue)) < 0.004 && std::abs(cue - 43.17) < 0.35, qPrintable(QString::number(cue)));
	/* Another deck matched to it: as fast as it is there. */
	steady->match_beat_of(tile);
	QVERIFY2(std::abs(steady->beats().bpm() * double(steady->tempo()) - tile->beats_here().bpm()) < 0.5, qPrintable(QString::number(double(steady->tempo()))));
	/* And that one, steady, goes by its grid to the frame. */
	QVERIFY(steady->beats_here().first == steady->beats().first && steady->beats_here().period == steady->beats().period);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/* The words over the decks, on a desktop and a phone, with no window of
 * their own asked for (the holder, 2026-12-17: "i still haven't seen any
 * lyrics"): from a file beside the tune, each word lit as it comes; from
 * the tune's own tags; and no room taken by a tune with none. */
void embed_test::the_line_sung_is_shown_over_the_decks() {
#if defined(CONFIG_SNURRA_DJ) && defined(CONFIG_SNURRA_LYRICS)
	QTemporaryDir dir;
	for (const char *name : { "sung.wav", "silent.wav" }) write_wav(dir.filePath(QLatin1String(name)), std::vector<int>(48000 * 12, 3000));
	{
		QFile lrc(dir.filePath(QStringLiteral("sung.lrc")));
		QVERIFY(lrc.open(QIODevice::WriteOnly));
		lrc.write("[00:00.50]<00:00.50>one <00:01.00>two <00:01.50>three\n[00:03.00]and the next of them\n[00:06.00]\n");
	}
	const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
	if (!ffmpeg.isEmpty())
		QCOMPARE(QProcess::execute(ffmpeg, { "-v", "error", "-i", dir.filePath("silent.wav"), "-metadata", "lyrics=[00:00.00]carried inside\n[00:05.00]", dir.filePath("tagged.flac") }), 0);
	snurra_dj dj;
	dj.resize(1200, 800);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_lyric_strip *strip = dj.findChild<snurra_lyric_strip *>();
	QVERIFY(strip);
	QTest::qWait(150);
	QVERIFY(strip->isHidden());
	auto put = [&dj, &dir](const char *name) {
		snurra_media media;
		media.path = dir.filePath(QLatin1String(name));
		return dj.load(0, media);
	};
	QVERIFY(put("sung.wav"));
	dj.set_crossfader(-1);
	QTRY_VERIFY(strip->isVisible() && strip->height() >= strip->fontMetrics().height());
	QCOMPARE(strip->next(), QStringLiteral("one two three"));   /* cued: what comes first */
	QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
	dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>()->set_playing(true);
	QTRY_VERIFY_WITH_TIMEOUT(strip->line() == QLatin1String("one two three") && strip->lit() == 1, 4000);
	QCOMPARE(strip->next(), QStringLiteral("and the next of them"));
	const QImage first = strip->grab().toImage();
	QTRY_COMPARE_WITH_TIMEOUT(strip->lit(), 3, 4000);
	QVERIFY(strip->grab().toImage() != first);
	QTRY_COMPARE_WITH_TIMEOUT(strip->line(), QStringLiteral("and the next of them"), 4000);
	if (!ffmpeg.isEmpty()) {
		QVERIFY(put("tagged.flac"));
		QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
		dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>()->set_playing(true);
		QTRY_COMPARE_WITH_TIMEOUT(strip->line(), QStringLiteral("carried inside"), 4000);
	}
	if (!ffmpeg.isEmpty()) {
		/* Words without times, as most tags have them: about where they
		 * are, marked as a guess, never as the line sung; all of them by a
		 * click. */
		QCOMPARE(QProcess::execute(ffmpeg, { "-v", "error", "-i", dir.filePath("silent.wav"), "-metadata", "lyrics=[Verse]\nrow one\n\nrow two\nrow three\nrow four", dir.filePath("plain.flac") }), 0);
		QVERIFY(put("plain.flac"));
		QTRY_COMPARE(strip->next(), QStringLiteral("~ row one"));
		QVERIFY(strip->isVisible() && strip->line().isEmpty());
		QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
		dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>()->hold_at(int64_t(11) * 48000);
		QTRY_COMPARE(strip->next(), QStringLiteral("~ row four"));
		QVERIFY(strip->line().isEmpty());
		QTest::mouseClick(strip, Qt::LeftButton);
		QPointer<QDialog> sheet = dj.findChild<QDialog *>(QStringLiteral("snurra-words"));
		QVERIFY(sheet && sheet->isVisible() && !sheet->isModal());
		QCOMPARE(sheet->findChild<QPlainTextEdit *>()->toPlainText(), QStringLiteral("row one\nrow two\nrow three\nrow four"));
		sheet->close();
		QTRY_VERIFY(!sheet);
	}
	/* Being made: said; then none, no room. */
	QVERIFY(put("silent.wav"));
	QTRY_VERIFY(strip->isHidden());
	strip->set_making(dir.filePath(QStringLiteral("silent.wav")), QStringLiteral("Making the lyrics: 40 %"));
	QTRY_VERIFY(strip->isVisible() && strip->next().contains("40 %"));
	strip->set_making(dir.filePath(QStringLiteral("silent.wav")), QString());
	QTRY_VERIFY(strip->isHidden());
	/* And in a plain player's window, the everyday one. */
	{
		snurra_node node;
		QVERIFY(node.listen());
		node.show();
		node.play_file(dir.filePath(QStringLiteral("sung.wav")));
		snurra_lyric_strip *own = node.findChild<snurra_lyric_strip *>();
		QVERIFY(own);
		QTRY_VERIFY_WITH_TIMEOUT(own->isVisible() && own->line() == QLatin1String("one two three"), 5000);
	}
	/* On a phone too. */
	dj.set_layout_by_screen(true);
	dj.resize(412, 683);
	QVERIFY(put("sung.wav"));
	QTRY_VERIFY(dj.layout_name() == QLatin1String("phone") && strip->isVisible() && strip->height() > 0);
	QVERIFY(dj.rect().contains(QRect(strip->mapTo(&dj, QPoint(0, 0)), strip->size())));
#else
	QSKIP("built without the decks view or the lyrics");
#endif
}

/* A button is lit while something it opens is going, though what it opens
 * is out of sight, and goes out with it (snurra_show_active): a phone's
 * sections and the desktop's row. */
void embed_test::a_button_is_lit_while_something_in_it_goes() {
#if defined(CONFIG_SNURRA_DJ) && defined(CONFIG_SNURRA_FOLLOWERS)
	QTemporaryDir dir;
	write_wav(dir.filePath(QStringLiteral("tune.wav")), std::vector<int>(48000 * 20, 3000));
	snurra_dj dj;
	snurra_library *browser = phone_browser(dj, dir.path(), QSize(412, 683));
	QVERIFY(browser);
	snurra_media media;
	media.path = dir.filePath(QStringLiteral("tune.wav"));
	QVERIFY(dj.load(0, media));
	auto section = [&dj](const char *name) -> QToolButton * {
		for (QToolButton *one : dj.findChild<QWidget *>(QStringLiteral("snurra-slot-sections"))->findChildren<QToolButton *>())
			if (one->text() == QLatin1String(name)) return one;
		return nullptr;
	};
	QTest::qWait(400);
	for (const char *name : { "music", "cues", "EQ", "FX", "drums", "pad", "followers", "master" })
		QVERIFY2(section(name) && !snurra_shown_active(section(name)), name);
	QWidget *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
	snurra_tile *tile = deck->findChild<snurra_tile *>();
	QAbstractButton *effect = nullptr, *loop = nullptr;
	for (QAbstractButton *one : deck->findChildren<QAbstractButton *>()) {
		if (one->accessibleName() == QLatin1String("Effect on")) effect = one;
		if (one->accessibleName() == QLatin1String("Drum loop")) loop = one;
	}
	QVERIFY(effect && loop);
	const struct {
		const char *name;
		std::function<void(bool)> set;
	} each[] = {
		{ "FX", [&](bool) { effect->click(); } },
		{ "drums", [&](bool) { loop->click(); } },
		{ "EQ", [&](bool on) { tile->set_eq(on ? SNURRA_EQ_KILL : 0, 0, 0); } },
		{ "cues", [&](bool on) { tile->set_slip(on); } },
		{ "followers", [&](bool) { dj.followers()->panel(QStringLiteral("bass"))->on_button()->click(); } },
	};
	for (const auto &one : each) {
		one.set(true);
		QTRY_VERIFY2_WITH_TIMEOUT(snurra_shown_active(section(one.name)), one.name, 2000);
		const QImage lit = section(one.name)->grab().toImage();
		for (const auto &other : each)
			if (&other != &one) QVERIFY2(!snurra_shown_active(section(other.name)), other.name);
		one.set(false);
		QTRY_VERIFY2_WITH_TIMEOUT(!snurra_shown_active(section(one.name)), one.name, 2000);
		QVERIFY2(section(one.name)->grab().toImage() != lit, one.name);
	}
	/* The desktop's row, its followers' button. */
	dj.set_layout_by_screen(false);
	QVERIFY(dj.set_layout(QStringLiteral("snurra")));
	QToolButton *followers = dj.findChild<QToolButton *>(QStringLiteral("snurra-followers-toggle"));
	QVERIFY(followers && !snurra_shown_active(followers));
	dj.followers()->panel(QStringLiteral("bass"))->on_button()->click();
	QTRY_VERIFY_WITH_TIMEOUT(snurra_shown_active(followers) && !followers->isChecked(), 2000);
	dj.followers()->panel(QStringLiteral("bass"))->on_button()->click();
#else
	QSKIP("built without the decks view or the followers");
#endif
}

/*
 * The chord follower under a deck (project.md sec 3g): a track of Am, F,
 * C and G, a bar each, its notes all A4 or above; the CHORDS button
 * shows its panel, whose switch turns it on with its knobs' parameters,
 * its lowest note set to C3 -- and each bar it composes is that bar's
 * triad, heard in the main output between 120 and 330 Hz, where the
 * track has nothing; off, gone within a second (a release turned short). A
 * controller's knob learned as chord_colour turns the knob, and the
 * follower hears it and keeps it. With the deck view telling the chord
 * follower nothing, it never composes and the test fails.
 */
void embed_test::the_chord_follower_plays_a_decks_chords_and_its_panel_sets_it() {
#ifdef CONFIG_SNURRA_DJ
#ifdef CONFIG_SNURRA_FOLLOWERS
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("chord"));
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
	auto clean = qScopeGuard([] {
		QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("chord"));
		QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
	});
	{
		snurra_bindings bindings;
		bindings.bind(QStringLiteral("pads/ch1/cc22"), QStringLiteral("chord_colour"), snurra_control_kind::absolute);
		bindings.save();
	}
	QTemporaryDir dir, captures;
	qputenv("SNURRA_OUTPUT", "capture:" + captures.path().toLocal8Bit());
	auto quiet = qScopeGuard([] { qputenv("SNURRA_OUTPUT", "null"); });
	const QString path = dir.filePath(QStringLiteral("chords.wav"));
	/* Am, F, C, G, between A4 and B5, where the harmony is heard. */
	const int roots[4] = { 69, 77, 72, 79 };
	const bool minor[4] = { true, false, false, false };
	const int played[4][3] = { { 69, 72, 76 }, { 72, 77, 81 }, { 72, 76, 79 }, { 74, 79, 83 } };
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 32, [&](int i) {
			const int c = (i / 96000) % 4;
			double v = 0;
			for (int n : played[c]) v += std::sin(2 * M_PI * 440.0 * std::pow(2.0, (n - 69) / 12.0) * i / 48000);
			return int(4000 * v);
		}));
	}
	snurra_cache_beats(path, -1, snurra_beat_grid{ 24000, 0, 10, 48000 });
	snurra_dj dj;
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	snurra_tile *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(deck);
	QTRY_VERIFY_WITH_TIMEOUT(deck->deck()->length() > 0 && deck->beats().valid(), 10000);
	QToolButton *button = dj.findChild<QToolButton *>(QStringLiteral("snurra-followers-toggle"));
	QVERIFY(button);
	QWidget *window = dj.findChild<QWidget *>(QStringLiteral("snurra-followers-window"));
	QVERIFY(window && !window->isVisible());
	button->toggle();
	QTRY_VERIFY(window->isVisible());
	snurra_chord_panel *panel = window->findChild<snurra_chord_panel *>();
	QVERIFY(panel);
	for (QLabel *word : panel->findChildren<QLabel *>())
		QVERIFY2(word->width() >= word->fontMetrics().horizontalAdvance(word->text()), qPrintable(QStringLiteral("%1 %2 wide").arg(word->text()).arg(word->width())));
	panel->findChild<QDial *>(QStringLiteral("snurra-chord-lowest"))->setValue(48);
	panel->findChild<QDial *>(QStringLiteral("snurra-chord-colour"))->setValue(0);
	panel->findChild<QDial *>(QStringLiteral("snurra-chord-follow"))->setValue(100);
	panel->findChild<QDial *>(QStringLiteral("snurra-chord-release"))->setValue(0);
	panel->findChild<QDial *>(QStringLiteral("snurra-chord-attack"))->setValue(0);
	panel->findChild<QToolButton *>(QStringLiteral("snurra-chord-on"))->click();
	snurra_chord_follower *chords = dj.followers()->follower_as<snurra_chord_follower>("chord");
	QVERIFY(chords && chords->on());
	QCOMPARE(chords->params().lowest, 48);
	deck->set_playing(true);
	QTRY_VERIFY_WITH_TIMEOUT(chords->bar_now() >= 2, 16000);
	for (int64_t bar = chords->bar_now(); bar <= chords->bar_now() + 1; ++bar) {
		snurra_chord_bar got;
		QTRY_VERIFY_WITH_TIMEOUT(chords->chords_of(bar, got), 4000);
		const int c = int(bar % 4);
		const uint16_t triad = uint16_t(1u << (roots[c] % 12) | 1u << ((roots[c] + (minor[c] ? 3 : 4)) % 12) | 1u << ((roots[c] + 7) % 12));
		int sounding = 0;
		for (const snurra_chord_step &step : got) {
			if (!step.on) continue;
			++sounding;
			QCOMPARE(step.mask, triad);
			for (int n : step.notes()) QVERIFY2(n >= 43 && n < 72, qPrintable(QString::number(n)));
		}
		QVERIFY(sounding > 0);
	}
	/* And the guitar with it, in the same rack: "disco scratch"
	 * sets it, and its ringing strokes are the bar's chord. */
	{
		auto forget = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("guitar")); });
		QWidget *window = dj.findChild<QWidget *>(QStringLiteral("snurra-followers-window"));
		QTRY_VERIFY(window && window->isVisible());
		snurra_guitar_panel *panel = window->findChild<snurra_guitar_panel *>();
		QVERIFY(panel);
		QToolButton *style = panel->findChild<QToolButton *>(QStringLiteral("snurra-guitar-style"));
		QVERIFY(style && style->menu() && !style->menu()->actions().isEmpty());
		style->menu()->actions().first()->trigger();
		panel->findChild<QToolButton *>(QStringLiteral("snurra-guitar-on"))->click();
		snurra_guitar_follower *guitar = dj.followers()->follower_as<snurra_guitar_follower>("guitar");
		QVERIFY(guitar && guitar->on());
		QCOMPARE(guitar->params().density, 1.0f);
		QTRY_VERIFY_WITH_TIMEOUT(guitar->bar_now() >= chords->bar_now() && guitar->bar_now() >= 2, 8000);
		const int64_t bar = guitar->bar_now() + 1;
		snurra_guitar_bar got;
		QTRY_VERIFY_WITH_TIMEOUT(guitar->strokes_of(bar, got), 4000);
		const int c = int(bar % 4);
		const uint16_t triad = uint16_t(1u << (roots[c] % 12) | 1u << ((roots[c] + (minor[c] ? 3 : 4)) % 12) | 1u << ((roots[c] + 7) % 12));
		int strokes = 0;
		for (const snurra_guitar_step &step : got) {
			if (!step.on) continue;
			++strokes;
			QCOMPARE(uint16_t(step.mask & triad), triad);
		}
		QCOMPARE(strokes, 16);
		guitar->set_on(false);
	}
	/* And the organ, a style choosing the house organ. */
	{
		auto forget = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("organ")); });
		QWidget *window = dj.findChild<QWidget *>(QStringLiteral("snurra-followers-window"));
		QTRY_VERIFY(window && window->isVisible());
		snurra_organ_panel *panel = window->findChild<snurra_organ_panel *>();
		QVERIFY(panel);
		QAction *house = nullptr;
		for (QAction *one : panel->findChild<QToolButton *>(QStringLiteral("snurra-organ-style"))->menu()->actions())
			if (one->text() == QLatin1String("house stabs")) house = one;
		QVERIFY(house);
		house->trigger();
		panel->findChild<QToolButton *>(QStringLiteral("snurra-organ-on"))->click();
		snurra_organ_follower *organ = dj.followers()->follower_as<snurra_organ_follower>("organ");
		QVERIFY(organ && organ->on());
		QCOMPARE(organ->params().organ, int(SNURRA_ORGAN_HOUSE));
		QCOMPARE(organ->params().chords.push, -1.0f);
		organ->set_on(false);
	}
	auto captured = [&captures] {
		QFile file(QDir(captures.path()).filePath(QStringLiteral("%1.capture").arg(QCoreApplication::applicationPid())));
		std::vector<float> left;
		if (!file.open(QIODevice::ReadOnly)) return left;
		const QByteArray all = file.readAll();
		for (qsizetype at = 0; at + 12 <= all.size();) {
			int32_t frames = 0;
			std::memcpy(&frames, all.constData() + at + 8, 4);
			const qsizetype size = 12 + qsizetype(frames) * 8;
			if (at + size > all.size()) break;
			const float *samples = reinterpret_cast<const float *>(all.constData() + at + 12);
			for (int i = 0; i < frames; ++i) left.push_back(samples[2 * i]);
			at += size;
		}
		return left;
	};
	auto pad_band = [](const std::vector<float> &x, size_t n) {
		/* 120 to 330 Hz, by semitones: the follower's, not the track's. */
		double sum = 0;
		if (x.size() < n) return sum;
		for (int note = 47; note <= 64; ++note) {
			const double c = 2 * std::cos(2 * M_PI * 440.0 * std::pow(2.0, (note - 69) / 12.0) / 48000);
			double s1 = 0, s2 = 0;
			for (size_t i = x.size() - n; i < x.size(); ++i) {
				const double v = x[i] + c * s1 - s2;
				s2 = s1;
				s1 = v;
			}
			sum += s1 * s1 + s2 * s2 - c * s1 * s2;
		}
		return sum;
	};
	QTest::qWait(500);
	const double on_band = pad_band(captured(), 24000);
	QVERIFY2(on_band > 1e4, qPrintable(QString::number(on_band)));
	/* A controller's knob, three quarters up: the follower hears it. */
	QVERIFY(dj.take_controllers());
	snurra_controller *controller = dj.findChild<snurra_controller *>();
	QVERIFY(controller);
	snurra_midi_event turn;
	turn.port = QStringLiteral("pads");
	turn.kind = snurra_midi_event::cc;
	turn.number = 22;
	turn.value = 95;
	turn.at_us = snurra_clock_us();
	controller->take(turn);
	QTRY_COMPARE(chords->params().colour, 0.75f);
	QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("chord/colour")).toInt(), 75);
	/* Off: gone within a second. */
	chords->set_on(false);
	QTest::qWait(1000);
	const double off_band = pad_band(captured(), 12000);
	QVERIFY2(off_band < on_band / 1000, qPrintable(QStringLiteral("%1 against %2").arg(off_band).arg(on_band)));
	deck->set_playing(false);
#else
	QSKIP("built without the followers (CONFIG_SNURRA_FOLLOWERS)");
#endif
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * Every control says what it is to a screen reader (the accessibility
 * pass, 2026-12-24; project.md #accessibility): in the library, the
 * player's window with its tracks' controls out, and the decks -- on a
 * desktop and in each of a phone's sections -- no button, knob, fader,
 * list or drawn part a person can reach is read as nothing.
 */
void embed_test::a_screen_reader_names_every_control() {
	QTemporaryDir dir;
	for (const char *name : { "one", "two" }) {
		QFile file(dir.filePath(QLatin1String(name) + ".wav"));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000 * 4));
	}
	QStringList wrong;
	{
		snurra_library library(dir.path());
		library.resize(1000, 700);
		library.show();
		QVERIFY(QTest::qWaitForWindowExposed(&library));
		QTRY_VERIFY_WITH_TIMEOUT(!library.loading() && library.shown().size() == 2, 10000);
		for (const QString &one : unnamed_controls(&library)) wrong << QStringLiteral("library: ") + one;
	}
	{
		snurra_node node;
		for (int i = 0; i < 2; ++i) {
			snurra_tile_state state;
			state.source = dir.filePath(i ? QStringLiteral("two.wav") : QStringLiteral("one.wav"));
			state.duration_us = 4000000;
			state.controls = true;
			state.row = 0;
			state.column = i;
			node.add_tile(state);
		}
		node.resize(1200, 800);
		node.show();
		QVERIFY(QTest::qWaitForWindowExposed(&node));
		QTest::qWait(500);
		for (const QString &one : unnamed_controls(&node)) wrong << QStringLiteral("window: ") + one;
	}
#ifdef CONFIG_SNURRA_DJ
	{
		snurra_dj dj;
		dj.resize(1400, 900);
		dj.show();
		QVERIFY(QTest::qWaitForWindowExposed(&dj));
		for (int deck = 0; deck < 2; ++deck) {
			snurra_media media;
			media.path = dir.filePath(deck ? QStringLiteral("two.wav") : QStringLiteral("one.wav"));
			QVERIFY(dj.load(deck, media));
		}
		QTest::qWait(500);
		for (const QString &one : unnamed_controls(&dj)) wrong << QStringLiteral("decks: ") + one;
		dj.set_layout_by_screen(true);
		dj.resize(412, 683);
		QTRY_VERIFY_WITH_TIMEOUT(dj.layout_name().startsWith(QLatin1String("phone")), 2000);
		for (QToolButton *section : dj.findChild<QWidget *>(QStringLiteral("snurra-slot-sections"))->findChildren<QToolButton *>()) {
			section->click();
			QTest::qWait(100);
			for (const QString &one : unnamed_controls(&dj)) wrong << QStringLiteral("phone, %1: %2").arg(section->text(), one);
		}
	}
#endif
	wrong.removeDuplicates();
	QVERIFY2(wrong.isEmpty(), qPrintable(QStringLiteral("%1 read as nothing:\n").arg(wrong.size()) + wrong.join(QLatin1Char('\n'))));
#ifdef CONFIG_SNURRA_DJ
	/* The decks' tempo faders and crossfader in words, a tempo as the
	 * tile's says it and the crossfader by its side. */
	snurra_dj dj;
	QAbstractSlider *tempo = dj.findChild<QAbstractSlider *>(QStringLiteral("snurra-deck-tempo"));
	QAbstractSlider *crossfader = dj.findChild<QAbstractSlider *>(QStringLiteral("snurra-crossfader"));
	QVERIFY(tempo && crossfader);
	tempo->setValue(-16);
	QCOMPARE(snurra_value_said(tempo), QStringLiteral("+1.6 %"));
	tempo->setValue(80);
	QCOMPARE(snurra_value_said(tempo), QStringLiteral("-8.0 %"));
	crossfader->setValue(0);
	QCOMPARE(snurra_value_said(crossfader), QStringLiteral("middle"));
	crossfader->setValue(-40);
	QCOMPARE(snurra_value_said(crossfader), QStringLiteral("40 % left"));
	crossfader->setValue(100);
	QCOMPARE(snurra_value_said(crossfader), QStringLiteral("all the way right"));
	/* And the waveforms over the decks say where each deck is. */
	QWidget *waves = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-waves"));
	QVERIFY(waves);
	QAccessibleInterface *heard = QAccessible::queryAccessibleInterface(waves);
	QVERIFY(heard && heard->isValid());
	QVERIFY2(heard->text(QAccessible::Value).contains(QLatin1String("deck A")), qPrintable(heard->text(QAccessible::Value)));
#endif
}

/*
 * The keyboard goes everywhere a hand can (the accessibility pass,
 * 2026-12-24; project.md #accessibility): Tab from the first control of
 * the library, the player's window and the decks comes round to it again
 * -- nothing keeps it -- having stopped at every control there is, each
 * drawn otherwise while it has the focus; and in the order things are
 * read: the library's search before its list, a deck's before the next.
 */
void embed_test::the_keyboard_reaches_every_control_and_shows_where_it_is() {
	QTemporaryDir dir;
	for (const char *name : { "one", "two" }) {
		QFile file(dir.filePath(QLatin1String(name) + ".wav"));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000 * 4));
	}
	QStringList wrong;
	auto walk = [&wrong](QWidget *top, const QString &which) {
		QStringList unseen;
		bool round = false;
		const QList<QWidget *> stops = tab_round(top, unseen, round);
		if (!round)
			wrong << QStringLiteral("%1: Tab does not come round, kept after %2 stops at %3").arg(which).arg(stops.size()).arg(QApplication::focusWidget() ? heard_as(QApplication::focusWidget()) : QStringLiteral("nothing"));
		for (QWidget *one : tab_reachable(top))
			if (!stops.contains(one)) wrong << QStringLiteral("%1: Tab never reaches %2").arg(which, heard_as(one));
		for (const QString &one : unseen) wrong << QStringLiteral("%1: the focus not shown on %2").arg(which, one);
		if (qEnvironmentVariableIsSet("SNURRA_HEARD"))
			for (QWidget *one : stops) {
				const QPoint at = one->mapTo(top, QPoint());
				qInfo("tab %s: %s at %d,%d", qPrintable(which), qPrintable(heard_as(one)), at.x(), at.y());
			}
		return stops;
	};
	{
		snurra_library library(dir.path());
		library.resize(1000, 700);
		library.show();
		QVERIFY(QTest::qWaitForWindowExposed(&library));
		QTRY_VERIFY_WITH_TIMEOUT(!library.loading() && library.shown().size() == 2, 10000);
		const QList<QWidget *> stops = walk(&library, QStringLiteral("library"));
		QLineEdit *search = library.findChild<QLineEdit *>();
		QTreeView *list = library.findChild<QTreeView *>();
		QVERIFY(search && list);
		QVERIFY2(stops.indexOf(search) >= 0 && stops.indexOf(search) < stops.indexOf(list), "the list before the search");
		/* The row above the list from left to right, then the list, then
		 * the related tunes under it. */
		QTableView *related = library.findChild<QTableView *>(QStringLiteral("snurra-related-list"));
		QVERIFY(related);
		int x = -1;
		for (QWidget *one : stops) {
			const QPoint at = one->mapTo(&library, QPoint());
			if (one == list) break;
			if (one == &library) continue;
			QVERIFY2(at.y() < list->mapTo(&library, QPoint()).y() && at.x() > x, qPrintable(QStringLiteral("%1 at %2,%3 after one at x %4").arg(heard_as(one)).arg(at.x()).arg(at.y()).arg(x)));
			x = at.x();
		}
		QVERIFY(stops.indexOf(list) < stops.indexOf(related));
	}
	{
		snurra_node node;
		for (int i = 0; i < 2; ++i) {
			snurra_tile_state state;
			state.source = dir.filePath(i ? QStringLiteral("two.wav") : QStringLiteral("one.wav"));
			state.duration_us = 4000000;
			state.controls = true;
			state.row = 0;
			state.column = i;
			node.add_tile(state);
		}
		node.resize(1200, 800);
		node.show();
		QVERIFY(QTest::qWaitForWindowExposed(&node));
		QTest::qWait(500);
		walk(&node, QStringLiteral("window"));
	}
#ifdef CONFIG_SNURRA_DJ
	{
		snurra_dj dj;
		dj.resize(1400, 900);
		dj.show();
		QVERIFY(QTest::qWaitForWindowExposed(&dj));
		for (int deck = 0; deck < 2; ++deck) {
			snurra_media media;
			media.path = dir.filePath(deck ? QStringLiteral("two.wav") : QStringLiteral("one.wav"));
			QVERIFY(dj.load(deck, media));
		}
		QTest::qWait(500);
		QList<QWidget *> stops = walk(&dj, QStringLiteral("decks"));
		/* Tab goes round, from wherever the focus is -- in the music's
		 * search, for typing -- so read from where the window's own
		 * order begins, its first control after the window. */
		for (QWidget *at = dj.nextInFocusChain(); at && at != &dj; at = at->nextInFocusChain())
			if (const qsizetype first = stops.indexOf(at); first >= 0) {
				stops = stops.mid(first) + stops.mid(0, first);
				break;
			}
		/* Deck A's controls, then deck B's: none of one between the
		 * other's. */
		QWidget *a = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a")), *b = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"));
		QVERIFY(a && b);
		int last_a = -1, first_b = int(stops.size()), last_b = -1;
		for (int i = 0; i < stops.size(); ++i) {
			if (a->isAncestorOf(stops[i])) last_a = i;
			if (b->isAncestorOf(stops[i])) {
				first_b = std::min(first_b, i);
				last_b = i;
			}
		}
		/* And the decks before the music under them. */
		QWidget *browser = dj.findChild<snurra_library *>();
		QVERIFY(browser);
		int first_music = int(stops.size());
		for (int i = 0; i < stops.size(); ++i)
			if (browser->isAncestorOf(stops[i])) first_music = std::min(first_music, i);
		/* The order across the decks, their heads and the mixer, as
		 * they are read: deck A's, then deck B's, then the row of
		 * buttons, then the music. */
		if (last_a > first_b) wrong << QStringLiteral("decks: deck B's %1 before deck A's %2").arg(heard_as(stops[first_b]), heard_as(stops[last_a]));
		if (first_music < first_b) wrong << QStringLiteral("decks: the music's %1 before the decks").arg(heard_as(stops[first_music]));
		QWidget *buttons = dj.findChild<QWidget *>(QStringLiteral("snurra-help"));
		if (buttons && stops.contains(buttons) && (stops.indexOf(buttons) < last_b || stops.indexOf(buttons) > first_music))
			wrong << QStringLiteral("decks: the buttons' %1 not between the decks and the music").arg(heard_as(buttons));
		wrong.removeDuplicates();
		QVERIFY2(wrong.isEmpty(), qPrintable(QStringLiteral("%1 wrong:\n").arg(wrong.size()) + wrong.join(QLatin1Char('\n'))));
		return;
	}
#endif
	wrong.removeDuplicates();
	QVERIFY2(wrong.isEmpty(), qPrintable(QStringLiteral("%1 wrong:\n").arg(wrong.size()) + wrong.join(QLatin1Char('\n'))));
}

/*
 * The words and the marks read on a light and a dark desktop (the
 * accessibility pass, 2026-12-24; project.md #accessibility), as WCAG AA
 * has it: 4.5 to 1 for words, 3 for a mark that has to be seen. The
 * palette's pairs snurra draws with; its own colours on the grounds they
 * are drawn on -- a lit button's word, a cue's number on its flag, a
 * waveform's part to come, a meter's -- whatever the palette.
 */
void embed_test::the_words_and_marks_read_on_a_light_and_a_dark_desktop() {
	const QPalette was = QApplication::palette();
	auto restore = qScopeGuard([was] { QApplication::setPalette(was); });
	QStringList wrong;
	auto need = [&wrong](const QString &what, const QColor &drawn, const QColor &ground, double least) {
		/* As seen, laid on its ground. */
		const double alpha = drawn.alphaF();
		const QColor one = QColor::fromRgbF(float(alpha * drawn.redF() + (1 - alpha) * ground.redF()), float(alpha * drawn.greenF() + (1 - alpha) * ground.greenF()),
		                                    float(alpha * drawn.blueF() + (1 - alpha) * ground.blueF()));
		const double has = contrast_of(one, ground);
		if (has < least) wrong << QStringLiteral("%1: %2 on %3, %4 to 1 of %5").arg(what, one.name(), ground.name()).arg(has, 0, 'f', 2).arg(least);
	};
	for (const bool dark : { false, true }) {
		const QString theme = dark ? QStringLiteral("dark") : QStringLiteral("light");
		/* As the player has it: the desktop's, made readable. */
		const QPalette palette = snurra_readable(dark ? qtkit_dark_palette() : QApplication::style()->standardPalette());
		QApplication::setPalette(palette);
		/* The pairs drawn as words. */
		const std::pair<QPalette::ColorRole, QPalette::ColorRole> words[] = {
			{ QPalette::WindowText, QPalette::Window }, { QPalette::Text, QPalette::Base },           { QPalette::Text, QPalette::AlternateBase },
			{ QPalette::ButtonText, QPalette::Button }, { QPalette::HighlightedText, QPalette::Highlight }, { QPalette::ToolTipText, QPalette::ToolTipBase },
			{ QPalette::Link, QPalette::Base },
		};
		for (const auto &[ink, ground] : words)
			need(QStringLiteral("%1 %2 on %3").arg(theme, QVariant::fromValue(ink).toString(), QVariant::fromValue(ground).toString()), palette.color(ink), palette.color(ground), 4.5);
		/* And as marks: the played waveform, a fader's line, the loading
		 * bar, on the window and on a list. */
		need(theme + QStringLiteral(" Highlight on Window"), palette.color(QPalette::Highlight), palette.color(QPalette::Window), 3);
		need(theme + QStringLiteral(" Highlight on Base"), palette.color(QPalette::Highlight), palette.color(QPalette::Base), 3);
		/* A quieter word, snurra_mute's. */
		{
			QLabel quiet(QStringLiteral("quiet"));
			snurra_mute(&quiet);
			need(theme + QStringLiteral(" a muted word"), quiet.palette().color(QPalette::WindowText), quiet.palette().color(QPalette::Window), 4.5);
		}
#ifdef CONFIG_SNURRA_DJ
		/* A deck's head: its quieter words, the artist under the title,
		 * the beats to the next cue and the tempo's range. */
		{
			QWidget holder;
			snurra_deck_head head(0, &holder);
			for (const char *name : { "snurra-deck-artist", "snurra-deck-ahead", "snurra-deck-range" }) {
				QLabel *quiet = holder.findChild<QLabel *>(QLatin1String(name));
				QVERIFY2(quiet, name);
				need(theme + QLatin1Char(' ') + QLatin1String(name), quiet->palette().color(quiet->foregroundRole()), quiet->parentWidget()->palette().color(QPalette::Window), 4.5);
			}
		}
#endif
		/* A word said in the placeholder's colour where it has to be read:
		 * a waveform's message. */
		need(theme + QStringLiteral(" a waveform's message"), snurra_mark_on(palette.color(QPalette::PlaceholderText), palette.color(QPalette::Window), 4.5),
		     palette.color(QPalette::Window), 4.5);
		need(theme + QStringLiteral(" PlaceholderText on Base"), palette.color(QPalette::PlaceholderText), palette.color(QPalette::Base), 4.5);
		/* Buttons lit in colours of snurra's own: their words on them. */
		auto lit_word = [&](QAbstractButton *button, const QString &what) {
			button->setText(QStringLiteral("WWW"));
			button->resize(button->sizeHint().expandedTo(QSize(60, 30)));
			const QImage drawn = button->grab().toImage();
			const QColor ground = drawn.pixelColor(drawn.width() / 2, 3);
			need(theme + QLatin1Char(' ') + what, most_off(drawn, drawn.rect().adjusted(4, 4, -4, -4), ground), ground, 4.5);
		};
		{
			QToolButton active;
			snurra_show_active(&active, true);
			lit_word(&active, QStringLiteral("a button lit as active"));
		}
		/* snurra's own colours of marks, on the window and on a list,
		 * once they are put on a ground. */
		const std::pair<const char *, QColor> marks[] = {
			{ "a hot cue's flag", QColor::fromRgb(snurra_tile::HOT_CUE_COLOUR) }, { "the cue", QColor(0xf0, 0xa0, 0x30) },
			{ "a loop's edge", QColor(0x40, 0xc0, 0x60) },                       { "a meter's green", QColor(0x27, 0xae, 0x60) },
			{ "a meter's yellow", QColor(0xd4, 0xac, 0x0d) },                    { "a meter's red", QColor(0xc0, 0x39, 0x2b) },
			{ "a red line", QColor(0xe0, 0x30, 0x30) },
		};
		for (const QPalette::ColorRole on : { QPalette::Window, QPalette::Base })
			for (const auto &[what, colour] : marks) {
				const QColor ground = palette.color(on);
				const QColor put = snurra_mark_on(colour, ground);
				need(QStringLiteral("%1 %2 on %3").arg(theme, QLatin1String(what), QVariant::fromValue(on).toString()), put, ground, 3);
				need(QStringLiteral("%1 %2's number").arg(theme, QLatin1String(what)), snurra_ink_on(put), put, 4.5);
			}
		/* A tile's waveform: what is to come stands off its ground. */
		{
			snurra_tile_state state;
			state.source = QStringLiteral("tone:440");
			state.duration_us = 4000000;
			snurra_node node;
			snurra_tile *tile = node.add_tile(state);
			node.resize(600, 300);
			node.show();
			QVERIFY(QTest::qWaitForWindowExposed(&node));
			QWidget *wave = waveform_of(tile);
			QVERIFY(wave);
			QTRY_VERIFY_WITH_TIMEOUT(tile->length_frames() > 0, 3000);
			QTest::qWait(400);
			const QImage drawn = wave->grab().toImage();
			const QColor ground = wave->palette().color(QPalette::Window);
			need(theme + QStringLiteral(" a waveform to come"), most_off(drawn, QRect(drawn.width() / 2, 0, drawn.width() / 2 - 2, drawn.height()), ground), ground, 3);
		}
	}
	QVERIFY2(wrong.isEmpty(), qPrintable(QStringLiteral("%1 short of WCAG AA:\n").arg(wrong.size()) + wrong.join(QLatin1Char('\n'))));
}

/*
 * Letters half again as large as the desktop's, as somebody who reads the
 * usual size poorly sets them (the accessibility pass, 2026-12-24;
 * project.md #accessibility): the library, the player's window and the
 * decks, at desktop sizes, show every word whole -- a label, a button, a
 * list to choose from -- and fit in their window.
 */
void embed_test::nothing_is_cut_with_letters_half_again_as_large_data() {
	QTest::addColumn<double>("larger");
	QTest::newRow("as the desktop's") << 1.0;
	QTest::newRow("15 % larger") << 1.15;
	QTest::newRow("half again") << 1.5;
}

void embed_test::nothing_is_cut_with_letters_half_again_as_large() {
	QFETCH(double, larger);
	QTemporaryDir dir;
	for (const char *name : { "A long name of a tune by somebody", "two" }) {
		QFile file(dir.filePath(QLatin1String(name) + ".wav"));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000 * 4));
	}
	const QFont usual = QApplication::font();
	auto put_back = qScopeGuard([usual] { QApplication::setFont(usual); });
	QFont font = usual;
	snurra_scale_font(font, larger);
	QApplication::setFont(font);
	QStringList wrong;
	/* The check sees a word cut where there is one. */
	{
		QWidget holder;
		QLabel *cut = new QLabel(QStringLiteral("a word too long for its place"), &holder);
		cut->setGeometry(0, 0, 20, 30);
		holder.resize(100, 40);
		holder.show();
		QVERIFY(QTest::qWaitForWindowExposed(&holder));
		QCOMPARE(cut_words(&holder).size(), 1);
	}
	auto fits = [&wrong](QWidget *top, const QString &which) {
		const QSize least = top->minimumSizeHint();
		if (least.width() > top->width() || least.height() > top->height())
			wrong << QStringLiteral("%1: asks %2 x %3 of %4 x %5").arg(which).arg(least.width()).arg(least.height()).arg(top->width()).arg(top->height());
		int looked = 0;
		/* A key just found is laid out a moment after it is written: what
		 * is still cut then is. */
		if (!cut_words(top).isEmpty()) QTest::qWait(400);
		for (const QString &one : cut_words(top, &looked)) wrong << which + QStringLiteral(": ") + one;
		qInfo("%s: %d words looked at, letters %.1f px high", qPrintable(which), looked, double(QFontMetricsF(top->font()).height()));
		/* Something was looked at: a window of no words passes as well. */
		if (looked < 7) wrong << QStringLiteral("%1: only %2 words to look at").arg(which).arg(looked);
	};
	{
		snurra_library library(dir.path());
		library.resize(1000, 700);
		library.show();
		QVERIFY(QTest::qWaitForWindowExposed(&library));
		QTRY_VERIFY_WITH_TIMEOUT(!library.loading() && library.shown().size() == 2, 10000);
		fits(&library, QStringLiteral("library"));
	}
	{
		snurra_node node;
		for (int i = 0; i < 2; ++i) {
			snurra_tile_state state;
			state.source = dir.filePath(i ? QStringLiteral("two.wav") : QStringLiteral("A long name of a tune by somebody.wav"));
			state.duration_us = 4000000;
			state.controls = true;
			state.row = 0;
			state.column = i;
			node.add_tile(state);
		}
		node.resize(1400, 900);
		node.show();
		QVERIFY(QTest::qWaitForWindowExposed(&node));
		QTest::qWait(500);
		fits(&node, QStringLiteral("window"));
	}
#ifdef CONFIG_SNURRA_DJ
	{
		snurra_dj dj;
		dj.resize(1600, 1000);
		dj.show();
		QVERIFY(QTest::qWaitForWindowExposed(&dj));
		for (int deck = 0; deck < 2; ++deck) {
			snurra_media media;
			media.path = dir.filePath(deck ? QStringLiteral("two.wav") : QStringLiteral("A long name of a tune by somebody.wav"));
			QVERIFY(dj.load(deck, media));
		}
		QTest::qWait(500);
		fits(&dj, QStringLiteral("decks"));
	}
#endif
	wrong.removeDuplicates();
	QVERIFY2(wrong.isEmpty(), qPrintable(QStringLiteral("letters x%1, %2 cut:\n").arg(larger).arg(wrong.size()) + wrong.join(QLatin1Char('\n'))));
}

/*
 * What a screen reader hears of a knob, a fader and what snurra draws:
 * the value in words, a knob "Deck A high" at "-8.0 dB", where Qt's own
 * says -33 (the accessibility pass, 2026-12-24; project.md
 * #accessibility); turned by a step from the reader's own gesture; and a
 * waveform the track and the time in it.
 */
void embed_test::a_screen_reader_hears_values_in_words() {
	snurra_eq_knobs knobs(nullptr, QStringLiteral("Deck A"), true, 40);
	knobs.high->setValue(snurra_eq_knobs::step_of(-8));
	QAccessibleInterface *high = QAccessible::queryAccessibleInterface(knobs.high);
	QVERIFY(high);
	QCOMPARE(high->role(), QAccessible::Dial);
	QCOMPARE(high->text(QAccessible::Name), QStringLiteral("Deck A high"));
	QCOMPARE(high->text(QAccessible::Value), QStringLiteral("-8.0 dB"));
	knobs.high->setValue(knobs.high->minimum());
	QCOMPARE(high->text(QAccessible::Value), QStringLiteral("killed"));
	knobs.filter->setValue(-40);
	QCOMPARE(QAccessible::queryAccessibleInterface(knobs.filter)->text(QAccessible::Value), QStringLiteral("low pass, 40 %"));
	/* A reader's swipe: up a step. */
	knobs.mid->setValue(0);
	QAccessibleInterface *mid = QAccessible::queryAccessibleInterface(knobs.mid);
	QVERIFY(mid->actionInterface());
	mid->actionInterface()->doAction(QAccessibleActionInterface::increaseAction());
	QCOMPARE(knobs.mid->value(), knobs.mid->singleStep());
	QVERIFY(mid->valueInterface());
	mid->valueInterface()->setCurrentValue(20);
	QCOMPARE(knobs.mid->value(), 20);
	QCOMPARE(mid->text(QAccessible::Value), QStringLiteral("1.2 dB"));
	/* A knob with no name of its own is read by its caption. */
	snurra_knob bare;
	bare.set_caption(QStringLiteral("mix"));
	QCOMPARE(QAccessible::queryAccessibleInterface(&bare)->text(QAccessible::Name), QStringLiteral("mix"));
	/* A tile: its level a share, its waveform the track and the time. */
	snurra_node node;
	snurra_tile_state state;
	state.source = QStringLiteral("tone:440");
	state.duration_us = 4000000;
	state.controls = true;
	snurra_tile *tile = node.add_tile(state);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QAbstractSlider *level = nullptr;
	for (QAbstractSlider *one : node.findChildren<QAbstractSlider *>())
		if (one->accessibleName() == QLatin1String("Level") && one->isVisible()) level = one;
	QVERIFY(level);
	level->setValue(75);
	QCOMPARE(QAccessible::queryAccessibleInterface(level)->text(QAccessible::Value), QStringLiteral("75 %"));
	QAccessibleInterface *wave = QAccessible::queryAccessibleInterface(waveform_of(tile));
	QVERIFY(wave);
	QCOMPARE(wave->text(QAccessible::Name), QStringLiteral("Waveform"));
	const QString where = wave->text(QAccessible::Value);
	QVERIFY2(where.startsWith(tile->title()) && where.endsWith(QStringLiteral("of 0:04")), qPrintable(where));
	QVERIFY2(wave->text(QAccessible::Description).startsWith(where), qPrintable(wave->text(QAccessible::Description)));
}

/* (10) Held and let go by index, as a MediaSession's pause and play do
 * (fuzzypickles, inbox 20261226); and what it reached into the tile for
 * before, still working. */
void embed_test::a_player_holds_and_lets_go_a_tile() {
	using state = snurra_player::play_state;
	auto bytes = std::make_shared<memory_bytes>(make_wav(48000 * 8));
	bytes->arrive(0, bytes->size());
	snurra_player player;
	QVERIFY(player.open(snurra_media{ QStringLiteral("song.wav"), QString(), bytes }));
	player.set_playing(1, false);   /* no such tile: nothing */
	player.set_playing(-1, false);
	QTRY_COMPARE_WITH_TIMEOUT(player.state_of(0), state::playing, 3000);
	player.set_playing(0, false);
	QCOMPARE(player.state_of(0), state::paused);
	const qint64 held = player.position_ms(0);
	QTest::qWait(300);
	QVERIFY2(std::abs(player.position_ms(0) - held) < 30, qPrintable(QStringLiteral("held at %1, now %2 ms").arg(held).arg(player.position_ms(0))));
	player.set_playing(0, true);
	QTRY_COMPARE_WITH_TIMEOUT(player.state_of(0), state::playing, 3000);
	QTRY_VERIFY_WITH_TIMEOUT(player.position_ms(0) > held + 100, 3000);

	/* The tile's own calls a host used until 10. */
	snurra_tile *tile = player.findChild<snurra_tile *>();
	QVERIFY(tile);
	QVERIFY(tile->playing());
	tile->set_controls(false);
	QVERIFY(!tile->playing());   /* pushed in, a tile alone stops */
	tile->request_playing(true);
	QVERIFY(tile->playing());
	const qint64 before = player.position_ms(0);
	tile->seek_by(2000000);
	QTRY_VERIFY_WITH_TIMEOUT(player.position_ms(0) >= before + 1900, 2000);
}

/* (10) Sent to a place in ms, held or playing; past its end, the end; and
 * sent back from there it plays again -- a lock screen's bar. */
void embed_test::a_player_sends_a_tile_to_a_place() {
	using state = snurra_player::play_state;
	auto bytes = std::make_shared<memory_bytes>(make_wav(48000 * 8));
	bytes->arrive(0, bytes->size());
	snurra_player player;
	QSignalSpy ended(&player, &snurra_player::ended);
	QVERIFY(player.open(snurra_media{ QStringLiteral("song.wav"), QString(), bytes }));
	QTRY_COMPARE_WITH_TIMEOUT(player.length_ms(0), qint64(8000), 3000);
	player.set_playing(0, false);
	player.seek_ms(0, 5000);
	QTRY_VERIFY2_WITH_TIMEOUT(std::abs(player.position_ms(0) - 5000) < 50, qPrintable(QStringLiteral("at %1 ms").arg(player.position_ms(0))), 2000);
	QCOMPARE(player.state_of(0), state::paused);
	player.seek_ms(3, 1000);   /* no such tile: nothing */
	QVERIFY(std::abs(player.position_ms(0) - 5000) < 50);

	player.set_playing(0, true);
	player.seek_ms(0, 1000);
	QTRY_VERIFY2_WITH_TIMEOUT(player.position_ms(0) >= 1000 && player.position_ms(0) < 1800,
	                          qPrintable(QStringLiteral("at %1 ms").arg(player.position_ms(0))), 2000);
	QTRY_COMPARE_WITH_TIMEOUT(player.state_of(0), state::playing, 3000);

	player.seek_ms(0, 60000);
	QVERIFY2(ended.wait(3000), "sent past its end, it did not end");
	QCOMPARE(player.state_of(0), state::ended);
	QVERIFY(player.position_ms(0) > 7900);
	player.seek_ms(0, 0);
	player.set_playing(0, true);
	QTRY_COMPARE_WITH_TIMEOUT(player.state_of(0), state::playing, 3000);
	QVERIFY2(player.position_ms(0) < 2000, qPrintable(QStringLiteral("at %1 ms").arg(player.position_ms(0))));
}

/* (10) A tile's play state said by index whenever it changes, by its own
 * button, its controls pushed in, the host, or its end -- and only then. */
void embed_test::a_player_says_when_a_tile_plays_or_stops() {
	auto a = std::make_shared<memory_bytes>(make_wav(48000 * 8));
	a->arrive(0, a->size());
	auto b = std::make_shared<memory_bytes>(make_wav(48000 * 8));
	b->arrive(0, b->size());
	snurra_player player;
	QSignalSpy changed(&player, &snurra_player::playing_changed);
	QSignalSpy ended(&player, &snurra_player::ended);
	QVERIFY(player.open(snurra_media{ QStringLiteral("a.wav"), QString(), a }));
	QVERIFY(player.open(snurra_media{ QStringLiteral("b.wav"), QString(), b }));
	const QList<snurra_tile *> tiles = player.findChildren<snurra_tile *>();
	QCOMPARE(tiles.size(), 2);
	QCOMPARE(changed.count(), 0);   /* opened playing: no change */
	auto said = [&changed](int at, int tile, bool playing) {
		return changed.size() > at && changed.at(at).at(0).toInt() == tile && changed.at(at).at(1).toBool() == playing;
	};

	QToolButton *second_play = tiles.at(1)->findChild<QToolButton *>(QStringLiteral("snurra-play"));
	QVERIFY(second_play);
	second_play->click();
	QCOMPARE(changed.count(), 1);
	QVERIFY(said(0, 1, false));
	second_play->click();
	QVERIFY(said(1, 1, true));
	tiles.at(0)->set_controls(false);
	QVERIFY(said(2, 0, false));
	player.set_playing(0, true);
	QVERIFY(said(3, 0, true));
	player.set_playing(0, true);   /* no change, nothing said */
	QCOMPARE(changed.count(), 4);

	QTRY_COMPARE_WITH_TIMEOUT(player.length_ms(1), qint64(8000), 3000);
	player.seek_ms(1, 60000);
	QVERIFY(ended.wait(3000));
	QCOMPARE(changed.count(), 5);
	QVERIFY(said(4, 1, false));

	player.close_all();
	QCOMPARE(changed.count(), 5);   /* none for a tile closing */
}

/* (10) Opened compact: the waveform and its title row with a play button
 * of its own, no deck's controls, playing; the controls pushed back in do
 * not stop it. */
void embed_test::a_compact_player_plays_with_a_button_of_its_own() {
	using state = snurra_player::play_state;
	auto bytes = std::make_shared<memory_bytes>(make_wav(48000 * 8));
	bytes->arrive(0, bytes->size());
	snurra_player player;
	player.resize(600, 200);
	player.show();
	snurra_media media{ QStringLiteral("song.wav"), QString(), bytes };
	media.compact = true;
	QVERIFY(player.open(media));
	snurra_tile *tile = player.findChild<snurra_tile *>();
	QVERIFY(tile);
	QVERIFY(!tile->controls());
	QVERIFY(!tile->findChild<QWidget *>(QStringLiteral("snurra-controls"))->isVisible());
	QTRY_COMPARE_WITH_TIMEOUT(player.state_of(0), state::playing, 3000);
	QToolButton *own = tile->findChild<QToolButton *>(QStringLiteral("snurra-bar-play"));
	QVERIFY2(own, "no play button of its own");
	QVERIFY(own->isVisible());
	QVERIFY(own->isChecked());
	own->click();
	QCOMPARE(player.state_of(0), state::paused);
	QVERIFY(!own->isChecked());
	own->click();
	QVERIFY(tile->playing());
	QTRY_COMPARE_WITH_TIMEOUT(player.state_of(0), state::playing, 3000);

	/* Pulled out, the controls' own button does it; pushed back in, it
	 * plays on, and its own is back. */
	tile->set_controls(true);
	QVERIFY(!own->isVisible());
	tile->set_controls(false);
	QVERIFY(own->isVisible());
	QVERIFY(tile->playing());

	/* Opened as before: no such button, the controls out. */
	QVERIFY(player.open(snurra_media{ QStringLiteral("other.wav"), QString(), bytes }));
	snurra_tile *plain = player.findChildren<snurra_tile *>().at(1);
	QVERIFY(plain->controls());
	QVERIFY(!plain->findChild<QToolButton *>(QStringLiteral("snurra-bar-play")));
}
