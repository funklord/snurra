#include "embed_test.h"

void embed_test::playlists_are_kept_in_folders_made_from_the_menu() {
	const QString gigs = QStringLiteral("snurra-test-gigs-%1").arg(QCoreApplication::applicationPid());
	const QString shows = QStringLiteral("snurra-test-shows-%1").arg(QCoreApplication::applicationPid());
	auto clean = qScopeGuard([&] {
		for (const QString &top : { gigs, shows }) {
			QDir made(snurra_library::crates_folder() + QLatin1Char('/') + top);
			if (!top.isEmpty() && made.exists()) made.removeRecursively();
		}
		QFile::remove(snurra_library::crate_file(QStringLiteral("Friday")));
		QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("library/folder"));
	});
	QTemporaryDir dir;
	for (const char *one : { "deep.wav", "pop.wav" }) {
		QFile out(dir.filePath(QLatin1String(one)));
		QVERIFY(out.open(QIODevice::WriteOnly));
		out.write(make_wav(4800));
	}
	const QString deep = dir.filePath(QStringLiteral("deep.wav"));
	snurra_library library(dir.path());
	library.set_view(snurra_library::list_view);
	library.resize(900, 500);
	library.show();
	QVERIFY(QTest::qWaitForWindowExposed(&library));
	QTRY_VERIFY_WITH_TIMEOUT(!library.loading() && library.shown().size() == 2, 5000);
	QVERIFY(library.make_playlist_folder(gigs));
	QVERIFY(!library.make_playlist_folder(gigs));   /* there already */
	QVERIFY(!library.make_playlist_folder(QStringLiteral("../out")));
	QVERIFY(library.make_playlist_folder(gigs + QStringLiteral("/2026")));
	QVERIFY(snurra_library::playlist_folders().contains(gigs + QStringLiteral("/2026")));
	const QString friday = gigs + QStringLiteral("/Friday");
	QVERIFY(library.add_to_crate(friday, { deep }));
	QVERIFY(QFileInfo(snurra_library::crates_folder() + QLatin1Char('/') + gigs + QStringLiteral("/Friday.m3u8")).isFile());
	QVERIFY(snurra_library::crates().contains(friday));

	/* Nested in the Playlists menu: the folder a menu, its playlist by
	 * its own name, the folder in it another menu. */
	QPushButton *button = library.findChild<QPushButton *>(QStringLiteral("snurra-crates"));
	QMenu *menu = button->findChild<QMenu *>();
	QMetaObject::invokeMethod(menu, "aboutToShow");
	QMenu *folder = menu->findChild<QMenu *>(QStringLiteral("snurra-playlist-folder-") + gigs);
	QVERIFY(folder);
	QVERIFY(folder->findChild<QMenu *>(QStringLiteral("snurra-playlist-folder-") + gigs + QStringLiteral("/2026")));
	QAction *line = folder->findChild<QAction *>(QStringLiteral("snurra-playlist-") + friday);
	QVERIFY(line);
	QCOMPARE(line->text(), QStringLiteral("Friday"));
	QVERIFY(!menu->findChild<QAction *>(QStringLiteral("snurra-playlist-") + friday, Qt::FindDirectChildrenOnly));
	line->trigger();
	QCOMPARE(library.crate(), friday);
	QTRY_COMPARE(library.shown(), QStringList{ deep });
	QLabel *where = library.findChild<QLabel *>(QStringLiteral("snurra-folder-where"));
	QVERIFY2(where->text() == gigs + QStringLiteral(" / Friday"), qPrintable(where->text()));

	/* Moved into the folder within, and out to the top from the menu: the
	 * one shown and the one to start in follow it. */
	QVERIFY(library.move_playlist(friday, gigs + QStringLiteral("/2026")));
	QCOMPARE(library.crate(), gigs + QStringLiteral("/2026/Friday"));
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	QCOMPARE(settings.value(QStringLiteral("library/folder")).toString(), snurra_library::crate_file(gigs + QStringLiteral("/2026/Friday")));
	QMetaObject::invokeMethod(menu, "aboutToShow");
	QAction *to_top = menu->findChild<QAction *>(QStringLiteral("snurra-move-playlist-to-"));
	QVERIFY(to_top);
	to_top->trigger();
	QCOMPARE(library.crate(), QStringLiteral("Friday"));
	QTRY_COMPARE(library.shown(), QStringList{ deep });
	QVERIFY(library.move_playlist(QStringLiteral("Friday"), gigs + QStringLiteral("/2026")));

	/* The folder renamed: what is in it with it. */
	QVERIFY(!library.rename_playlist_folder(gigs, QStringLiteral("a/b")));
	QVERIFY(library.rename_playlist_folder(gigs, shows));
	QCOMPARE(library.crate(), shows + QStringLiteral("/2026/Friday"));
	QVERIFY(!QFileInfo::exists(snurra_library::crates_folder() + QLatin1Char('/') + gigs));
	/* The folder within removed: its playlist goes up, still shown. */
	QVERIFY(library.remove_playlist_folder(shows + QStringLiteral("/2026")));
	QCOMPARE(library.crate(), shows + QStringLiteral("/Friday"));
	QTRY_COMPARE(library.shown(), QStringList{ deep });
	QVERIFY(!snurra_library::playlist_folders().contains(shows + QStringLiteral("/2026")));
	/* A playlist renamed stays in its folder. */
	QVERIFY(library.rename_playlist(shows + QStringLiteral("/Friday"), QStringLiteral("Saturday")));
	QCOMPARE(library.crate(), shows + QStringLiteral("/Saturday"));
	/* A smart one kept in a folder is listed in it. */
	QVERIFY(library.keep_search(shows + QStringLiteral("/Deep"), QStringLiteral("deep")));
	QMetaObject::invokeMethod(menu, "aboutToShow");
	folder = menu->findChild<QMenu *>(QStringLiteral("snurra-playlist-folder-") + shows);
	QVERIFY(folder && folder->findChild<QAction *>(QStringLiteral("snurra-smart-") + shows + QStringLiteral("/Deep")));
	/* And "Add to playlist" on the tunes' right-click has the folder. */
	QTreeView *view = library.findChild<QTreeView *>();
	library.set_folder(dir.path());
	QTRY_VERIFY_WITH_TIMEOUT(!library.loading() && library.shown().size() == 2, 5000);
	library.show_tune(dir.filePath(QStringLiteral("pop.wav")));
	bool seen = false;
	QTimer::singleShot(100, [&] {
		QMenu *open = qobject_cast<QMenu *>(QApplication::activePopupWidget());
		if (!open) return;
		seen = true;
		if (QMenu *into = open->findChild<QMenu *>(QStringLiteral("snurra-add-to-folder-") + shows))
			for (QAction *one : into->actions())
				if (one->text() == QLatin1String("Saturday")) one->trigger();
		open->close();
	});
	emit view->customContextMenuRequested(view->visualRect(view->currentIndex()).center());
	QTRY_VERIFY(seen);
	QCOMPARE(snurra_playlist(snurra_library::crate_file(shows + QStringLiteral("/Saturday")), 100), QStringList({ deep, dir.filePath(QStringLiteral("pop.wav")) }));
}

/*
 * The night's history as a tracklist (library.h, #history-export): each
 * tune kept with the time it came into the mix, which a playlist moved
 * about keeps, and written as text, CSV and an .m3u8 with those times and
 * its artist and title -- an ID3 chunk's TPE1 and TIT2 here.
 */
void embed_test::the_nights_history_is_written_as_a_tracklist_with_its_times() {
	auto tagged = [](const QByteArray &artist, const QByteArray &title) {
		auto synchsafe = [](quint32 n) {
			QByteArray out(4, '\0');
			for (int i = 0; i < 4; ++i) out[3 - i] = char((n >> (7 * i)) & 0x7f);
			return out;
		};
		auto frame = [&](const char *id, const QByteArray &text) {
			const QByteArray body = QByteArray(1, '\x03') + text;
			return QByteArray(id) + synchsafe(quint32(body.size())) + QByteArray(2, '\0') + body;
		};
		const QByteArray frames = frame("TPE1", artist) + frame("TIT2", title);
		const QByteArray id3 = QByteArray("ID3\x04\x00\x00", 6) + synchsafe(quint32(frames.size())) + frames;
		QByteArray wav = make_wav(4800);
		const quint32 size = quint32(id3.size());
		wav += "id3 ";
		wav.append(reinterpret_cast<const char *>(&size), 4);
		wav += id3;
		if (id3.size() % 2) wav += '\0';
		const quint32 riff = quint32(wav.size() - 8);
		std::memcpy(wav.data() + 4, &riff, 4);
		return wav;
	};
	const QString night = snurra_library::history_crate(QDateTime::currentDateTime());
	const QString file = snurra_library::crate_file(night);
	QByteArray had;
	const bool there = QFileInfo(file).isFile();
	if (there) {
		QFile in(file);
		QVERIFY(in.open(QIODevice::ReadOnly));
		had = in.readAll();
		in.close();
		QFile::remove(file);
	}
	QTemporaryDir dir;
	auto clean = qScopeGuard([&] {
		QFile::remove(file);
		if (there) {
			QFile out(file);
			if (out.open(QIODevice::WriteOnly)) out.write(had);
		}
	});
	const QString a = dir.filePath(QStringLiteral("a.wav")), b = dir.filePath(QStringLiteral("b.wav")), c = dir.filePath(QStringLiteral("c.wav"));
	for (const auto &[path, bytes] : { std::pair{ a, tagged("Daft Punk", "Da Funk") }, std::pair{ b, tagged("Moby", "Porcelain, live") }, std::pair{ c, make_wav(4800) } }) {
		QFile out(path);
		QVERIFY(out.open(QIODevice::WriteOnly));
		out.write(bytes);
	}
	const QDateTime first = QDateTime(QDate::currentDate(), QTime(QTime::currentTime().hour(), QTime::currentTime().minute(), QTime::currentTime().second())).addSecs(-600);
	QVERIFY(snurra_library::add_to_history(a, first));
	QVERIFY(snurra_library::add_to_history(b, first.addSecs(210)));
	QVERIFY(snurra_library::add_to_history(c, first.addSecs(3725)));
	QVERIFY(snurra_library::add_to_history(a, first.addSecs(5000)));   /* in it already: left, its time kept */
	QHash<QString, QDateTime> times = snurra_library::started_times(night);
	QCOMPARE(times.value(a), first);
	QCOMPARE(times.value(b), first.addSecs(210));
	QCOMPARE(snurra_playlist(file, 100), QStringList({ a, b, c }));
	/* Moved about in it, the times go with their tunes. */
	snurra_library library(dir.path());
	QVERIFY(library.put_in_crate(night, { b }, 0));
	QCOMPARE(snurra_playlist(file, 100), QStringList({ b, a, c }));
	times = snurra_library::started_times(night);
	QCOMPARE(times.value(a), first);
	QCOMPARE(times.value(b), first.addSecs(210));
	auto read = [](const QString &path) {
		QFile in(path);
		return in.open(QIODevice::ReadOnly) ? QString::fromUtf8(in.readAll()) : QString();
	};
	const QString text = dir.filePath(QStringLiteral("night.txt")), csv = dir.filePath(QStringLiteral("night.csv")), m3u8 = dir.filePath(QStringLiteral("night.m3u8"));
	QVERIFY(snurra_library::write_tracklist(night, text, snurra_library::tracklist_text));
	const QStringList said = read(text).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
	QCOMPARE(said.value(0), night);
	QCOMPARE(said.value(1), first.addSecs(210).toString(QStringLiteral("HH:mm:ss")) + QStringLiteral("  3:30  Moby - Porcelain, live"));
	QCOMPARE(said.value(2), first.toString(QStringLiteral("HH:mm:ss")) + QStringLiteral("  0:00  Daft Punk - Da Funk"));
	QCOMPARE(said.value(3), first.addSecs(3725).toString(QStringLiteral("HH:mm:ss")) + QStringLiteral("  1:02:05  c"));
	QVERIFY(snurra_library::write_tracklist(night, csv, snurra_library::tracklist_csv));
	const QStringList rows = read(csv).split(QStringLiteral("\r\n"), Qt::SkipEmptyParts);
	QCOMPARE(rows.value(0), QStringLiteral("Number,Started,From the start,Artist,Title,File"));
	QVERIFY2(rows.value(1).startsWith(QStringLiteral("1,") + first.addSecs(210).toOffsetFromUtc(first.offsetFromUtc()).toString(Qt::ISODate) + QStringLiteral(",3:30,Moby,\"Porcelain, live\",")),
	         qPrintable(rows.value(1)));
	QVERIFY(snurra_library::write_tracklist(night, m3u8, snurra_library::tracklist_m3u8));
	QVERIFY2(read(m3u8).contains(QStringLiteral("#EXTINF:0,Daft Punk - Da Funk\n#EXT-X-PROGRAM-DATE-TIME:")), qPrintable(read(m3u8)));
	QCOMPARE(snurra_playlist(m3u8, 100), QStringList({ b, a, c }));
	QVERIFY(!snurra_library::write_tracklist(QStringLiteral("snurra-test-no-such-list"), text, snurra_library::tracklist_text));

	/* Offered on the Playlists menu while it is shown. */
	library.set_view(snurra_library::list_view);
	library.set_folder(file);
	QPushButton *button = library.findChild<QPushButton *>(QStringLiteral("snurra-crates"));
	QMenu *menu = button->findChild<QMenu *>();
	QMetaObject::invokeMethod(menu, "aboutToShow");
	QMenu *write = menu->findChild<QMenu *>(QStringLiteral("snurra-write-tracklist"));
	QVERIFY(write);
	for (const char *one : { "snurra-tracklist-text", "snurra-tracklist-csv", "snurra-tracklist-m3u8" }) QVERIFY(write->findChild<QAction *>(QLatin1String(one)));
}

/*
 * The library's text size (library.h, #browser-zoom): Ctrl++ and Ctrl+-
 * scale the list's letters, its header's and its columns with them, and
 * keep the size; Ctrl+0 follows the desktop's again and keeps nothing.
 * A library never zoomed writes nothing.
 */
void embed_test::the_librarys_text_is_zoomed_by_the_keys_and_kept_once_chosen() {
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	const QVariant had = settings.value(QStringLiteral("library/zoom"));
	settings.remove(QStringLiteral("library/zoom"));
	auto clean = qScopeGuard([had] {
		QSettings back(QStringLiteral("snurra"), QStringLiteral("snurra"));
		if (had.isValid()) back.setValue(QStringLiteral("library/zoom"), had);
		else back.remove(QStringLiteral("library/zoom"));
	});
	QTemporaryDir dir;
	for (const char *one : { "a.wav", "b.wav" }) {
		QFile out(dir.filePath(QLatin1String(one)));
		QVERIFY(out.open(QIODevice::WriteOnly));
		out.write(make_wav(4800));
	}
	snurra_library library(dir.path());
	library.set_view(snurra_library::list_view);
	library.resize(1000, 500);
	library.show();
	QVERIFY(QTest::qWaitForWindowExposed(&library));
	QTRY_VERIFY_WITH_TIMEOUT(!library.loading() && library.shown().size() == 2, 5000);
	QTreeView *view = library.findChild<QTreeView *>();
	const double usual = library.font().pointSizeF();
	const int bpm_wide = view->header()->sectionSize(2);
	QCOMPARE(library.zoom(), 100);
	QVERIFY(!library.zoom_chosen());
	QCOMPARE(view->font().pointSizeF(), usual);
	settings.sync();
	QVERIFY(!settings.contains(QStringLiteral("library/zoom")));   /* untouched, nothing written */
	library.activateWindow();
	QVERIFY(QTest::qWaitForWindowActive(&library));
	view->setFocus();
	QTest::keyClick(view, Qt::Key_Plus, Qt::ControlModifier);
	QCOMPARE(library.zoom(), 110);
	QVERIFY(library.zoom_chosen());
	QVERIFY(std::abs(view->font().pointSizeF() - usual * 1.1) < 0.01);
	QVERIFY(std::abs(view->header()->font().pointSizeF() - usual * 1.1) < 0.01);
	settings.sync();
	QCOMPARE(settings.value(QStringLiteral("library/zoom")).toInt(), 110);
	QTest::keyClick(view, Qt::Key_Plus, Qt::ControlModifier);
	QTest::keyClick(view, Qt::Key_Plus, Qt::ControlModifier);
	QCOMPARE(library.zoom(), 150);
	QVERIFY2(view->header()->sectionSize(2) > bpm_wide, "the columns fitted to the larger letters");
	QTest::keyClick(view, Qt::Key_Minus, Qt::ControlModifier);
	QCOMPARE(library.zoom(), 125);
	/* From the header's menu too. */
	bool seen = false;
	QTimer::singleShot(100, [&] {
		QMenu *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
		if (!menu) return;
		seen = true;
		if (QAction *smaller = menu->findChild<QAction *>(QStringLiteral("snurra-text-smaller"))) smaller->trigger();
		menu->close();
	});
	emit view->header()->customContextMenuRequested(QPoint(5, 5));
	QTRY_VERIFY(seen);
	QCOMPARE(library.zoom(), 110);
	/* Kept for the next library. */
	{
		snurra_library again(dir.path());
		QCOMPARE(again.zoom(), 110);
		QVERIFY(std::abs(again.findChild<QTreeView *>()->font().pointSizeF() - again.font().pointSizeF() * 1.1) < 0.01);
	}
	/* Ctrl+0: the desktop's again, and nothing kept. */
	QTest::keyClick(view, Qt::Key_0, Qt::ControlModifier);
	QCOMPARE(library.zoom(), 100);
	QVERIFY(!library.zoom_chosen());
	QCOMPARE(view->font().pointSizeF(), usual);
	settings.sync();
	QVERIFY(!settings.contains(QStringLiteral("library/zoom")));
	QTRY_COMPARE(view->header()->sectionSize(2), bpm_wide);
}

/*
 * Many columns asked for (library.h): the name keeps room for 20 letters,
 * or two fifths of a narrower list, the others sharing what is left, each
 * not under its title where the titles fit -- it read "Ap..." beside a
 * list scrolled sideways (640 px, eight columns, 2026-12-25).
 */
void embed_test::the_name_keeps_its_room_beside_many_columns() {
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	const QVariant had = settings.value(QStringLiteral("library/fields"));
	settings.setValue(QStringLiteral("library/fields"), QStringLiteral("artist bpm key comment label remixer bitrate type"));
	auto clean = qScopeGuard([had] {
		QSettings back(QStringLiteral("snurra"), QStringLiteral("snurra"));
		if (had.isValid()) back.setValue(QStringLiteral("library/fields"), had);
		else back.remove(QStringLiteral("library/fields"));
	});
	QTemporaryDir dir;
	QFile out(dir.filePath(QStringLiteral("Aphex Twin - Xtal.wav")));
	QVERIFY(out.open(QIODevice::WriteOnly));
	out.write(make_wav(4800));
	out.close();
	for (const int wide : { 640, 412 }) {
		snurra_library library(dir.path());
		library.set_view(snurra_library::list_view);
		library.resize(wide, 500);
		library.show();
		QVERIFY(QTest::qWaitForWindowExposed(&library));
		QTRY_VERIFY_WITH_TIMEOUT(!library.loading() && library.shown().size() == 1, 5000);
		QTreeView *view = library.findChild<QTreeView *>();
		QHeaderView *header = view->header();
		const int letter = view->fontMetrics().horizontalAdvance(QLatin1Char('M'));
		const int port = view->viewport()->width();
		int shown = 0;
		for (int column = 0; column < header->count(); ++column) shown += header->isSectionHidden(column) ? 0 : header->sectionSize(column);
		QVERIFY2(shown <= port, qPrintable(QStringLiteral("%1 px of columns in %2").arg(shown).arg(port)));
		if (wide == 640) {
			QStringList sizes;
			for (int column = 0; column < header->count(); ++column)
				if (!header->isSectionHidden(column)) sizes << QStringLiteral("%1:%2").arg(column).arg(header->sectionSize(column));
			QVERIFY2(header->sectionSize(0) >= std::min(letter * 20, port * 2 / 5) - letter,
			         qPrintable(QStringLiteral("letter %1, port %2: %3").arg(letter).arg(port).arg(sizes.join(QLatin1Char(' ')))));
			/* Each under its title at least. */
			const int bitrate = header->fontMetrics().horizontalAdvance(QStringLiteral("Bitrate"));
			QVERIFY2(header->sectionSize(19) >= bitrate, qPrintable(QString::number(header->sectionSize(19))));
		}
	}
}

/*
 * The library (project.md sec 3b), what snurra opens with no file: under
 * a folder, a/2.wav, a/10.wav and b/song.flac are listed -- 2 before 10 --
 * and a cover and a playlist are not. Every word typed must be found. A
 * double-click asks to play; a drag carries the snurra files type, which
 * a window takes as a drop and a desktop cannot copy; let go over nothing
 * it asks for a tile there. The window then plays a tune in place of its
 * one tile, and with several takes it as a lane of its own, paused.
 */
/*
 * The list sorted only when asked (library.h) is still in its order once
 * a search is cleared: the rows a search let back came back in the order
 * they were added -- a folder's own reading order -- which a NAS gave
 * otherwise than a local disk, and 10.wav stood before 2.wav there.
 */
void embed_test::a_search_cleared_leaves_the_list_in_its_order() {
	snurra_library library;
	library.set_view(snurra_library::list_view);
	library.show();
	std::vector<snurra_library_entry> entries;
	for (const char *name : { "delta", "charlie", "bravo", "alpha" }) {
		snurra_library_entry one;
		one.name = QStringLiteral("host:") + QLatin1String(name);
		one.title = QLatin1String(name);
		entries.push_back(one);
	}
	library.set_entries(QStringLiteral("host"), entries);
	library.findChild<QTreeView *>()->sortByColumn(0, Qt::AscendingOrder);
	const QStringList sorted{ "host:alpha", "host:bravo", "host:charlie", "host:delta" };
	QCOMPARE(library.shown(), sorted);
	library.set_search(QStringLiteral("charlie"));
	QCOMPARE(library.shown(), QStringList{ "host:charlie" });
	library.set_search(QString());
	QCOMPARE(library.shown(), sorted);
}

void embed_test::the_library_lists_finds_and_hands_out_tunes() {
	QTemporaryDir dir;
	const QStringList names{ QStringLiteral("a/2.wav"), QStringLiteral("a/10.wav"), QStringLiteral("b/song.flac"),
		                 QStringLiteral("a/cover.jpg"), QStringLiteral("a/list.m3u") };
	for (const QString &name : names) {
		QVERIFY(QDir(dir.path()).mkpath(QFileInfo(name).path()));
		QFile file(dir.filePath(name));
		QVERIFY(file.open(QIODevice::WriteOnly));
		/* Long enough to be playing still when looked at: a tenth of a
		 * second, under load it had ended by then (2026-12-24). */
		file.write(make_wav(48000 * 30));
	}
	const QStringList tunes{ dir.filePath(names[0]), dir.filePath(names[1]), dir.filePath(names[2]) };
	snurra_library library(dir.path());
	library.show();
	QVERIFY(QTest::qWaitForWindowExposed(&library));
	/* Their rows come with their tags, after the folder is looked through. */
	QTRY_VERIFY_WITH_TIMEOUT(!library.loading() && library.shown().size() == 3, 10000);
	QCOMPARE(library.shown(), tunes);
	library.set_search(QStringLiteral("A 10"));
	QCOMPARE(library.shown(), QStringList{ tunes[1] });
	library.set_search(QStringLiteral("song"));
	QCOMPARE(library.shown(), QStringList{ tunes[2] });
	library.set_search(QString());

	QString asked;
	connect(&library, &snurra_library::play_requested, this, [&asked](const QString &path) { asked = path; });
	QTreeView *view = library.findChild<QTreeView *>();
	QVERIFY(view);
	const QRect row = view->visualRect(view->model()->index(1, 0));
	auto rows_now = [&] {
		QStringList seen;
		for (int i = 0; i < view->model()->rowCount(); ++i) seen << view->model()->index(i, 0).data().toString();
		return seen.join(QLatin1Char(' '));
	};
	qInfo("before the click: %s", qPrintable(rows_now()));
	QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, row.center());
	QVERIFY2(asked.isEmpty(), "one click played");
	QTest::mouseDClick(view->viewport(), Qt::LeftButton, {}, row.center());
	qInfo("after it: %s, at %d %d of %d", qPrintable(rows_now()), row.center().x(), row.center().y(), view->viewport()->height());
	QCOMPARE(asked, tunes[1]);
	asked.clear();
	QTest::keyClick(view, Qt::Key_Return);
	QCOMPARE(asked, tunes[1]);

	std::unique_ptr<QMimeData> mime(snurra_library::mime_for({ tunes[0], tunes[2] }));
	QVERIFY(!mime->hasUrls());
	QVERIFY(snurra_drop_offers(mime.get()));
	QCOMPARE(snurra_dropped(mime.get()), (QStringList{ tunes[0], tunes[2] }));
	QStringList placed_out;
	library.on_dropped_nowhere = [&placed_out](const QStringList &paths, const QPoint &) { placed_out = paths; };
	library.dragged_out({ tunes[0] }, true, QPoint(-10000, -10000));
	QVERIFY2(placed_out.isEmpty(), "a drag a window took was placed as well");
	library.dragged_out({ tunes[0] }, false, library.mapToGlobal(library.rect().center()));
	QVERIFY2(placed_out.isEmpty(), "a drag let go over the library was placed");
	library.dragged_out({ tunes[0] }, false, QPoint(-10000, -10000));
	QCOMPARE(placed_out, QStringList{ tunes[0] });

	snurra_node node;
	node.play_file(tunes[0]);
	QCOMPARE(node.tile_count(), 1);
	node.play_file(tunes[1]);
	QCOMPARE(node.tile_count(), 1);
	snurra_tile *only = node.findChildren<snurra_tile *>().first();
	QTRY_COMPARE_WITH_TIMEOUT(node.findChildren<snurra_tile *>().size(), 1, 2000);
	only = node.findChildren<snurra_tile *>().first();
	QCOMPARE(only->state().source, tunes[1]);
	QVERIFY(only->playing());
	node.add_lanes({ tunes[0] }, 0);
	node.play_file(tunes[2]);
	QCOMPARE(node.tile_count(), 3);
	/* Into a window of several, a lane of its own below, coming in where
	 * the timeline ends -- "library play makes a lane" (2026-12-12). */
	for (snurra_tile *tile : node.findChildren<snurra_tile *>())
		if (tile->state().source == tunes[2]) {
			QCOMPARE(qMakePair(tile->row(), tile->column()), qMakePair(2, 0));
			QVERIFY(!tile->playing());
			QVERIFY(tile->lane_start_us() > 0);
		}
}

/*
 * A file dropped on a tile replaces it (the holder, 2026-11-13): A, B, C
 * in a train; a file dropped on B's middle is in B's place, between A and
 * C, at B's level, and B is gone. At the right edge it still joins the
 * train after C.
 */
void embed_test::a_file_dropped_on_a_tile_takes_its_place() {
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("new.wav"));
	QFile file(path);
	QVERIFY(file.open(QIODevice::WriteOnly));
	file.write(make_wav(4800));
	file.close();
	snurra_node node;
	node.add_tile(placed(QStringLiteral("a"), 0, 0));
	snurra_tile *b = node.add_tile(placed(QStringLiteral("b"), 0, 1));
	node.add_tile(placed(QStringLiteral("c"), 0, 2));
	b->set_level(40);
	node.resize(900, 200);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	auto drop_at = [&node, &path](const QPoint &at) {
		QMimeData mime;
		mime.setUrls({ QUrl::fromLocalFile(path) });
		QDragEnterEvent enter(at, Qt::CopyAction, &mime, Qt::LeftButton, {});
		QCoreApplication::sendEvent(&node, &enter);
		if (!enter.isAccepted()) return false;
		QDropEvent event(QPointF(at), Qt::CopyAction, &mime, Qt::LeftButton, {});
		QCoreApplication::sendEvent(&node, &event);
		return event.isAccepted();
	};
	const QPoint middle_of_b = b->geometry().center();
	QVERIFY(drop_at(middle_of_b));
	QTRY_COMPARE_WITH_TIMEOUT(node.findChildren<snurra_tile *>().size(), 3, 2000);
	QMap<int, snurra_tile *> train;
	for (snurra_tile *tile : node.findChildren<snurra_tile *>()) train.insert(tile->column(), tile);
	QCOMPARE(train.value(0)->state().source, QStringLiteral("a"));
	QCOMPARE(train.value(1)->state().source, path);
	QCOMPARE(train.value(1)->level(), 40);
	QCOMPARE(train.value(2)->state().source, QStringLiteral("c"));

	QVERIFY(drop_at(QPoint(node.width() - 2, node.height() / 3)));
	QTRY_COMPARE_WITH_TIMEOUT(node.tile_count(), 4, 2000);
}

/*
 * A track let go over the middle of another of its window goes to a lane
 * of its own below it, keeping its time (2026-12-23; until then the two
 * traded places, the lanes' begins staying with the places, which moved
 * the track not touched along the timeline): A and B in a train, C below
 * beginning 1 s late. A let go over C's middle: a lane of its own under
 * C, at its own time, C where it was. Then, as Wayland's drag and drop, B
 * dropped on A's middle: a lane under A's.
 */
void embed_test::a_tile_dropped_on_another_trades_places() {
	snurra_node node;
	snurra_tile *a = node.add_tile(placed(QStringLiteral("a"), 0, 0));
	snurra_tile *b = node.add_tile(placed(QStringLiteral("b"), 0, 1));
	snurra_tile *c = node.add_tile(placed(QStringLiteral("c"), 1, 0));
	c->set_lane_start_us(1000000);
	node.resize(600, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	const qint64 a_at = a->lane_start_us(), c_at = c->lane_start_us();
	const QPoint on_c = node.mapToGlobal(c->geometry().center());
	emit a->handle_moved(a, node.mapToGlobal(a->geometry().center()));
	emit a->handle_moved(a, on_c);
	emit a->handle_released(a, on_c);
	QCOMPARE(c->row(), 1);
	QCOMPARE(a->row(), 2);
	QCOMPARE(c->lane_start_us(), c_at);
	QCOMPARE(a->lane_start_us(), a_at);

	/* As Wayland's drag and drop: B, its window's second tile added. */
	QTRY_VERIFY_WITH_TIMEOUT(a->geometry().top() > c->geometry().top(), 2000);
	QMimeData mime;
	mime.setData(QStringLiteral("application/x-snurra-tile"), (node.socket_path() + QStringLiteral("\n1")).toUtf8());
	const QPoint on_a = a->geometry().center();
	QDragEnterEvent enter(on_a, Qt::MoveAction, &mime, Qt::LeftButton, {});
	QCoreApplication::sendEvent(&node, &enter);
	QVERIFY(enter.isAccepted());
	QDropEvent drop(QPointF(on_a), Qt::MoveAction, &mime, Qt::LeftButton, {});
	QCoreApplication::sendEvent(&node, &drop);
	QVERIFY(drop.isAccepted());
	QCOMPARE(b->row(), a->row() + 1);
	QCOMPARE(c->lane_start_us(), c_at);
}

void embed_test::the_tempo_reaches_16_and_snaps_to_the_middle() {
	snurra_node node;
	snurra_tile_state state = placed(QStringLiteral("a"), 0, 0);
	state.controls = true;
	snurra_tile *tile = node.add_tile(state);
	QSlider *tempo = node.findChild<QSlider *>(QStringLiteral("snurra-tempo"));
	QVERIFY(tempo);
	QCOMPARE(tempo->maximum(), 160);
	QCOMPARE(tempo->minimum(), -160);
	QVERIFY2(tile->key_lock(), "key lock is off by default");
	tempo->setSliderDown(true);
	tempo->setValue(4);
	QCOMPARE(tile->tempo(), 1.0f);
	tempo->setValue(-5);
	QCOMPARE(tile->tempo(), 1.0f);
	tempo->setValue(12);
	QVERIFY(qAbs(tile->tempo() - 1.012f) < 1e-5f);
	tempo->setValue(160);
	QVERIFY(qAbs(tile->tempo() - 1.16f) < 1e-5f);
	tempo->setSliderDown(false);
	tempo->setValue(3);
	QVERIFY(qAbs(tile->tempo() - 1.003f) < 1e-5f);
}

/*
 * A jump while playing is seamless (the holder, 2026-11-13: "the jump 4
 * bars isn't transparent"): the track goes on from exactly its step past
 * where it would have been -- not short by the time the switch takes to
 * be heard, which put a 4 bar jump off the beat.
 */
void embed_test::a_jump_while_playing_lands_exactly_its_step_on() {
#ifdef CONFIG_SNURRA_DJ
	snurra_node node;
	snurra_tile_state state = placed(QStringLiteral("a"), 0, 0);
	state.duration_us = 60000000;
	state.controls = true;
	snurra_tile *tile = node.add_tile(state);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	tile->request_playing(true);
	QTest::qWait(800);
	const int rate = tile->deck()->rate();
	const qint64 before_us = snurra_clock_us();
	const int64_t before = tile->frame_now();
	tile->jump(1, false);   /* 10 s, a track under ten minutes */
	QTest::qWait(800);
	const qint64 after_us = snurra_clock_us();
	const int64_t after = tile->frame_now();
	const int64_t expected = before + snurra_us_to_frames(after_us - before_us, rate) + snurra_us_to_frames(10000000, rate);
	const double off_ms = double(after - expected) * 1000 / rate;
	qInfo("after the jump: %.1f ms off where it would be", off_ms);
	QVERIFY2(std::abs(off_ms) < 5, qPrintable(QStringLiteral("%1 ms off its step").arg(off_ms)));

	/* A tile on its own, as a DJ player's deck: the same. */
	QTemporaryDir dir;
	QFile file(dir.filePath(QStringLiteral("deck.wav")));
	QVERIFY(file.open(QIODevice::WriteOnly));
	/* Steady, so no beat is found and the step is 10 s, not 4 bars:
	 * make_wav repeats each 65536 frames, which reads as one. */
	file.write(make_wav_of(48000 * 40, [](int) { return 1000; }));
	file.close();
	snurra_dj dj;
	snurra_media media;
	media.path = file.fileName();
	QVERIFY(dj.load(0, media));
	dj.show();
	snurra_tile *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(deck);
	QTRY_VERIFY_WITH_TIMEOUT(deck->deck()->length() > 0, 3000);
	deck->set_playing(true);
	QTest::qWait(800);
	const int deck_rate = deck->deck()->rate();
	const qint64 deck_before_us = snurra_clock_us();
	const int64_t deck_before = deck->frame_now();
	deck->jump(1, false);
	QTest::qWait(800);
	const int64_t deck_expected = deck_before + snurra_us_to_frames(snurra_clock_us() - deck_before_us, deck_rate)
	                              + snurra_us_to_frames(10000000, deck_rate);
	const double deck_off_ms = double(deck->frame_now() - deck_expected) * 1000 / deck_rate;
	qInfo("a deck after the jump: %.1f ms off where it would be", deck_off_ms);
	QVERIFY2(std::abs(deck_off_ms) < 5, qPrintable(QStringLiteral("a deck %1 ms off its step").arg(deck_off_ms)));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * Learning which control the hand moves (project.md sec 3f): a pot that
 * chatters untouched is set aside, the knob turned is bound and called
 * absolute; a note is a button; an encoder stepping about 64 relative; a
 * controller with its partner 32 above one fine control; two knobs at
 * once, or nothing, bind nothing and say so -- and only at the end.
 */
void embed_test::the_control_moved_is_told_from_the_noise() {
	qint64 now = 1000000000;
	auto event = [&now](int number, int value, snurra_midi_event::kind_t kind = snurra_midi_event::cc) {
		snurra_midi_event made;
		made.port = QStringLiteral("Controller:Port 1");
		made.number = number;
		made.value = value;
		made.kind = kind;
		made.at_us = (now += 10000);
		return made;
	};
	snurra_midi_learn learn;
	for (int i = 0; i < 30; ++i) learn.see(event(1, 40 + (i % 3) * 7));   /* a worn pot, untouched, wandering 14 */
	learn.start(now);
	QCOMPARE(learn.decide(false).state, snurra_midi_learn::verdict::waiting);
	for (int i = 0; i < 10; ++i) {
		learn.see(event(1, 40 + (i % 3) * 7));
		learn.see(event(7, i * 8));
	}
	snurra_midi_learn::verdict found = learn.decide(false);
	QCOMPARE(found.state, snurra_midi_learn::verdict::clear);
	QCOMPARE(found.control, QStringLiteral("Controller:Port 1/ch1/cc7"));
	QCOMPARE(found.kind, snurra_control_kind::absolute);
	learn.stop();

	learn.start(now);
	learn.see(event(36, 100, snurra_midi_event::note_on));
	found = learn.decide(false);
	QCOMPARE(found.kind, snurra_control_kind::button);
	QCOMPARE(found.control, QStringLiteral("Controller:Port 1/ch1/note36"));
	learn.stop();

	learn.start(now);
	for (int i = 0; i < 6; ++i) learn.see(event(20, i % 2 ? 65 : 63));
	QCOMPARE(learn.decide(false).kind, snurra_control_kind::relative);
	learn.stop();

	learn.start(now);
	for (int i = 0; i < 8; ++i) {
		learn.see(event(2, i * 15));
		learn.see(event(34, (i * 37) % 128));
	}
	found = learn.decide(false);
	QCOMPARE(found.kind, snurra_control_kind::fine);
	QCOMPARE(found.control, QStringLiteral("Controller:Port 1/ch1/cc2"));
	learn.stop();

	learn.start(now);
	for (int i = 0; i < 8; ++i) {
		learn.see(event(7, i * 15));
		learn.see(event(10, 127 - i * 15));
	}
	QCOMPARE(learn.decide(false).state, snurra_midi_learn::verdict::waiting);
	QCOMPARE(learn.decide(true).state, snurra_midi_learn::verdict::unsure);
	learn.stop();
	learn.start(now);
	QCOMPARE(learn.decide(true).state, snurra_midi_learn::verdict::unsure);
	learn.stop();

	/* The bindings as text, a name the person gave read back through it. */
	snurra_bindings bindings;
	bindings.set_alias(QStringLiteral("Controller:Port 1/ch1/cc7"), QStringLiteral("ch_a_gain"));
	bindings.bind(QStringLiteral("Controller:Port 1/ch1/cc7"), QStringLiteral("ch_1_level"), snurra_control_kind::absolute);
	bindings.bind(QStringLiteral("Controller:Port 1/ch1/note36"), QStringLiteral("ch_1_play"), snurra_control_kind::button);
	const QStringList text = bindings.lines();
	QVERIFY2(text.contains(QStringLiteral("ch_a_gain -> ch_1_level (absolute)")), qPrintable(text.join(QLatin1Char('|'))));
	snurra_bindings again;
	again.set_alias(QStringLiteral("Controller:Port 1/ch1/cc7"), QStringLiteral("ch_a_gain"));
	QVERIFY(again.read(text));
	snurra_control_kind kind = snurra_control_kind::absolute;
	QCOMPARE(again.control_for(QStringLiteral("Controller:Port 1/ch1/note36"), &kind), QStringLiteral("ch_1_play"));
	QCOMPARE(kind, snurra_control_kind::button);
	QCOMPARE(again.control_for(QStringLiteral("Controller:Port 1/ch1/cc7")), QStringLiteral("ch_1_level"));
	QVERIFY(!again.read({ QStringLiteral("not a binding") }));
	/* Both ends named (the holder: ch_a_gain -> ch_1_gain): written by the
	 * names, read back through them, kept in the settings. */
	again.set_control_name(QStringLiteral("ch_1_level"), QStringLiteral("deck_a_volume"));
	QVERIFY(again.lines().contains(QStringLiteral("ch_a_gain -> deck_a_volume (absolute)")));
	snurra_bindings named;
	named.set_alias(QStringLiteral("Controller:Port 1/ch1/cc7"), QStringLiteral("ch_a_gain"));
	named.set_control_name(QStringLiteral("ch_1_level"), QStringLiteral("deck_a_volume"));
	QVERIFY(named.read({ QStringLiteral("ch_a_gain -> deck_a_volume (absolute)") }));
	QCOMPARE(named.control_for(QStringLiteral("Controller:Port 1/ch1/cc7")), QStringLiteral("ch_1_level"));
	{
		QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
		named.save();
		snurra_bindings loaded;
		loaded.load();
		QCOMPARE(loaded.control_for(QStringLiteral("Controller:Port 1/ch1/cc7")), QStringLiteral("ch_1_level"));
		QCOMPARE(loaded.control_name(QStringLiteral("ch_1_level")), QStringLiteral("deck_a_volume"));
		QCOMPARE(loaded.name_of(QStringLiteral("Controller:Port 1/ch1/cc7")), QStringLiteral("ch_a_gain"));
		/* Nothing chosen writes nothing. */
		snurra_bindings().save();
		QVERIFY(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).childGroups().contains(QStringLiteral("controllers")) == false
		        || QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("controllers/bindings")).isNull());
	}
	/* A fine control: its two halves one value of 14 bits. */
	{
		QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
		QList<int> given;
		snurra_controller controller(
		        QString(), [&given](const QString &control, snurra_control_kind kind, const snurra_midi_event &moved) {
			        QCOMPARE(control, QStringLiteral("ch_1_tempo"));
			        QCOMPARE(kind, snurra_control_kind::fine);
			        QCOMPARE(moved.kind, snurra_midi_event::bend);
			        given << moved.value;
		        },
		        nullptr);
		controller.bindings().bind(QStringLiteral("Controller:Port 1/ch1/cc2"), QStringLiteral("ch_1_tempo"), snurra_control_kind::fine);
		controller.bindings().save();   /* it reads them again as events come */
		controller.take(event(2, 64));
		controller.take(event(34, 0));
		controller.take(event(34, 127));
		controller.take(event(2, 65));
		QCOMPARE(given, (QList<int>{ 64 * 128, 64 * 128, 64 * 128 + 127, 65 * 128 + 127 }));
		QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
	}
	/* Bound again elsewhere, a control leaves its old hardware control. */
	again.bind(QStringLiteral("Controller:Port 1/ch1/cc8"), QStringLiteral("ch_1_level"), snurra_control_kind::absolute);
	QVERIFY(again.control_for(QStringLiteral("Controller:Port 1/ch1/cc7")).isEmpty());
}

/*
 * The whole way, through ALSA's sequencer (skipped without one): a
 * sender of the test's own, deck A's level held with Alt while a worn pot
 * chatters and a fader moves -- the fader is bound, and then moves the
 * level; the pot moves nothing. The binding is kept in the settings.
 */

/*
 * A display's timer runs only while its source moves (project.md
 * #front-still): a window of decks with nothing loaded and nothing
 * playing runs no repeating timer of snurra's own and draws nothing,
 * where some twenty looked at what had not moved, 2400 times in ten
 * seconds, and a blinking cursor had the window drawn twice a second.
 * Loaded, it is drawn; played, its waveforms move; stopped and read, it
 * is still again.
 */
void embed_test::an_idle_window_runs_no_timer_and_draws_nothing() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	snurra_motion &motion = snurra_motion::shared();
	/* The search's cursor stands after a moment, as after GTK's ten
	 * seconds without a key or a press. */
	motion.set_blink_for(300);
	auto blink_as_before = qScopeGuard([&motion] { motion.set_blink_for(10000); });
	snurra_dj dj;
	dj.resize(1400, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QTRY_VERIFY_WITH_TIMEOUT(motion.still(), 10000);
	QTest::qWait(400);
	{
		idle_watch watch;
		QTest::qWait(2000);
		QVERIFY2(watch.timers.isEmpty(), qPrintable(QStringLiteral("timers ran: ") + idle_watch::said(watch.timers)));
		QVERIFY2(watch.paints.isEmpty(), qPrintable(QStringLiteral("drawn: ") + idle_watch::said(watch.paints)));
	}
	/* Loaded: drawn, its displays going while it is read. */
	snurra_media media;
	media.path = dir.filePath(QStringLiteral("tune.wav"));
	{
		QFile file(media.path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(60 * 48000));
	}
	snurra_tile *tile = nullptr;
	{
		idle_watch watch;
		QVERIFY(dj.load(0, media));
		tile = deck_tile(dj, 0);
		QVERIFY(tile);
		QVERIFY(!motion.still());
		QTRY_VERIFY_WITH_TIMEOUT(tile->deck()->opened(), 5000);
		QTRY_VERIFY(!watch.paints.isEmpty());
		QVERIFY(!watch.timers.isEmpty());
	}
	/* Read and standing: still again, and nothing drawn. */
	QTRY_VERIFY_WITH_TIMEOUT(motion.still(), 15000);
	{
		idle_watch watch;
		QTest::qWait(1000);
		QVERIFY2(watch.timers.isEmpty(), qPrintable(QStringLiteral("timers ran, loaded: ") + idle_watch::said(watch.timers)));
		QVERIFY2(watch.paints.isEmpty(), qPrintable(QStringLiteral("drawn, loaded: ") + idle_watch::said(watch.paints)));
	}
	/* Played as a controller or the session's button would, with no
	 * hand on the window: the waveforms and its clock move. */
	{
		idle_watch watch;
		tile->set_playing(true);
		QTest::qWait(1500);
		QVERIFY(!motion.still());
		const qsizetype waves = watch.paints.count(QStringLiteral("snurra_deck_waves#snurra-deck-waves"));
		QVERIFY2(waves >= 5, qPrintable(QStringLiteral("the waveforms drawn %1 times in 1.5 s of play").arg(waves)));
		QVERIFY(watch.timers.contains(QStringLiteral("100 ms under snurra_tile#snurra-tile")));
	}
	tile->set_playing(false);
	/* Stopped: still once its sound has died away. */
	QTRY_VERIFY_WITH_TIMEOUT(motion.still(), 15000);
	{
		idle_watch watch;
		QTest::qWait(1000);
		QVERIFY2(watch.timers.isEmpty(), qPrintable(QStringLiteral("timers ran, stopped: ") + idle_watch::said(watch.timers)));
	}
	/* A press anywhere wakes it. */
	QTest::mouseClick(&dj, Qt::LeftButton, Qt::NoModifier, QPoint(2, 2));
	QVERIFY(!motion.still());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * An engine with nothing in it to sound holds its output, where it
 * rendered silence for nobody -- on a phone 250 AAudio callbacks a second
 * (project.md #front-still) -- and lets it go as a deck is added, long
 * before that deck plays; held again once its last deck is gone and its
 * sound has died away.
 */
void embed_test::an_engine_with_nothing_to_sound_holds_its_output() {
	snurra_engine engine(QStringLiteral("null"), nullptr);
	QTRY_VERIFY_WITH_TIMEOUT(engine.output_held(), 2000);
	snurra_deck::start_t start;
	start.source = QStringLiteral("tone:440");
	start.rate = engine.rate();
	start.fallback_length = int64_t(engine.rate()) * 60;
	snurra_deck *deck = engine.add(start);
	QVERIFY(deck);
	QVERIFY(!engine.output_held());
	deck->set_playing(true);
	QTRY_VERIFY_WITH_TIMEOUT(deck->position_at(snurra_clock_us()) > engine.rate() / 4, 3000);
	engine.retire(deck);
	QTest::qWait(500);
	QVERIFY(!engine.output_held());   /* its last sound still dying away */
	QTRY_VERIFY_WITH_TIMEOUT(engine.output_held(), 5000);
}

/*
 * The decks' keys (project.md sec 3f, "Keys"): Mixxx's map, deck 1 under
 * the left hand and deck 2 under the right; held, play does not repeat
 * and a tempo step does.
 */
void embed_test::the_decks_keys_play_the_deck_they_name() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("keys"));
	QTemporaryDir dir;
	snurra_dj dj;
	two_decks_loaded(dj, dir);
	snurra_tile *a = deck_tile(dj, 0);
	snurra_tile *b = deck_tile(dj, 1);
	/* Wherever in the view: on a button of its row, too. */
	QWidget *row = dj.findChild<QToolButton *>(QStringLiteral("snurra-keys-button"));
	QVERIFY(row);
	hold_key(row, Qt::Key_D, Qt::NoModifier, 5);
	QTRY_VERIFY(a->playing());
	QTest::qWait(50);
	QVERIFY(a->playing() && !b->playing());   /* once, held or not */
	QTest::keyClick(&dj, Qt::Key_L);
	QTRY_VERIFY(b->playing());
	QTest::keyClick(&dj, Qt::Key_D);
	QTRY_VERIFY(!a->playing());
	QVERIFY(b->playing());
	QTest::keyClick(&dj, Qt::Key_L);
	QTRY_VERIFY(!b->playing());
	/* The tempo, a per cent a press and held again; Shift a tenth. */
	hold_key(&dj, Qt::Key_F2, Qt::NoModifier, 2);
	QCOMPARE(std::lround(a->tempo() * 1000), 1030L);
	QCOMPARE(b->tempo(), 1.0f);
	hold_key(&dj, Qt::Key_F5, Qt::ShiftModifier, 0);
	QCOMPARE(std::lround(b->tempo() * 1000), 999L);
	/* Hot cues: Z deck 1's first, "," deck 2's second; Shift clears. */
	QCOMPARE(a->hot_cue_us(0), -1);
	QTest::keyClick(&dj, Qt::Key_Z);
	QVERIFY(a->hot_cue_us(0) >= 0);
	QTest::keyClick(&dj, Qt::Key_Comma);
	QVERIFY(b->hot_cue_us(1) >= 0 && b->hot_cue_us(0) < 0);
	QTest::keyClick(&dj, Qt::Key_Z, Qt::ShiftModifier);
	QCOMPARE(a->hot_cue_us(0), -1);
	/* A loop of 4 beats on Q, halved on W; off on 4. */
	QTest::keyClick(&dj, Qt::Key_Q);
	QVERIFY(a->looping() && !b->looping());
	QCOMPARE(a->loop_size(), 2);
	QTest::keyClick(&dj, Qt::Key_W);
	QCOMPARE(a->loop_size(), 1);
	QTest::keyClick(&dj, Qt::Key_4);
	QVERIFY(!a->looping());
	/* The crossfader: G a tenth of the way left, held further; Ctrl+G the
	 * middle; H right. */
	dj.set_crossfader(0);
	hold_key(&dj, Qt::Key_G, Qt::NoModifier, 1);
	QCOMPARE(std::lround(dj.crossfader() * 100), -40L);
	QTest::keyClick(&dj, Qt::Key_G, Qt::ControlModifier);
	QCOMPARE(dj.crossfader(), 0.0);
	QTest::keyClick(&dj, Qt::Key_H);
	QCOMPARE(std::lround(dj.crossfader() * 100), 20L);
	/* Deck 3's keys, Ctrl and deck 1's, reach no deck the view lacks:
	 * the key goes on as it would. */
	QCOMPARE(dj.deck_count(), 2);
	QTest::keyClick(&dj, Qt::Key_D, Qt::ControlModifier);
	QVERIFY(!a->playing() && !b->playing());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The arrows wind the mix and not a deck of it (project.md #wind): both
 * decks that play go by the same time, held as often as it repeats, their
 * places against each other kept; back, no further than the first of them
 * to come to its start. In a list, up and down are the list's.
 */
void embed_test::the_arrows_wind_every_deck_that_plays() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("keys"));
	QTemporaryDir dir;
	snurra_dj dj;
	two_decks_loaded(dj, dir);
	snurra_tile *a = deck_tile(dj, 0), *b = deck_tile(dj, 1);
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() == 60 * 48000 && b->length_frames() == 60 * 48000, 5000);
	const double rate = a->deck()->rate();
	/* Where each is going, in seconds, at one moment. */
	auto at = [&](snurra_tile *tile, qint64 us) { return double(tile->deck()->aimed_at(us)) / rate; };
	b->seek_to(4000000);
	a->set_playing(true);
	b->set_playing(true);
	QTRY_VERIFY_WITH_TIMEOUT(a->playing() && b->playing() && at(a, snurra_clock_us()) > 0.3, 5000);
	qint64 us = snurra_clock_us();
	const double apart = at(b, us) - at(a, us), was = at(a, us);
	/* No beat in it: 10 s a press, here three. */
	hold_key(&dj, Qt::Key_Right, Qt::NoModifier, 2);
	const qint64 then = snurra_clock_us();
	const double now = at(a, then);
	QVERIFY2(std::abs(now - was - 30 - double(then - us) / 1e6) < 0.1, qPrintable(QStringLiteral("from %1 s to %2 s").arg(was).arg(now)));
	QVERIFY2(std::abs(at(b, then) - now - apart) < 0.005, qPrintable(QStringLiteral("%1 s apart, was %2").arg(at(b, then) - now).arg(apart)));
	QTest::qWait(400);   /* heard */
	QVERIFY(a->playing() && b->playing());
	/* From a button too; and back past a's start, held there, b as far on. */
	QWidget *button = dj.findChild<QToolButton *>(QStringLiteral("snurra-keys-button"));
	QVERIFY(button);
	hold_key(button, Qt::Key_Down, Qt::NoModifier, 0);   /* 60 s */
	us = snurra_clock_us();
	QVERIFY2(at(a, us) < 0.5, qPrintable(QStringLiteral("at %1 s").arg(at(a, us))));
	QVERIFY2(std::abs(at(b, us) - at(a, us) - apart) < 0.005, qPrintable(QStringLiteral("%1 s apart, was %2").arg(at(b, us) - at(a, us)).arg(apart)));
	/* The browser's list: up and down its lines, left and right the mix. */
	snurra_library *browser = dj.findChild<snurra_library *>();
	QTreeView *list = browser->findChild<QTreeView *>();
	QVERIFY(list);
	QTest::qWait(400);
	hold_key(list, Qt::Key_Up, Qt::NoModifier, 0);
	QVERIFY(at(a, snurra_clock_us()) < 5);
	hold_key(list, Qt::Key_Right, Qt::NoModifier, 0);
	QVERIFY(at(a, snurra_clock_us()) > 9);
	/* Paused by Space, the same decks, and still paused. */
	QTest::keyClick(&dj, Qt::Key_Space);
	QTRY_VERIFY(!a->playing() && !b->playing());
	us = snurra_clock_us();
	const double held = at(a, us), held_apart = at(b, us) - held;
	hold_key(&dj, Qt::Key_Right, Qt::NoModifier, 0);
	QTest::qWait(200);
	us = snurra_clock_us();
	QVERIFY(!a->playing() && !b->playing());
	QVERIFY2(std::abs(at(a, us) - held - 10) < 0.05 && std::abs(at(b, us) - at(a, us) - held_apart) < 0.005,
	         qPrintable(QStringLiteral("a at %1 s, was %2; b %3 s on, was %4").arg(at(a, us)).arg(held).arg(at(b, us) - at(a, us)).arg(held_apart)));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/* A set unfolded on the decks: wound along its own time, into the track
 * that is on another deck by then, the one gone past silent. */
void embed_test::the_arrows_wind_a_set_unfolded_on_the_decks() {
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
	offer.token = QStringLiteral("wind");
	offer.deck = 0;
	for (int i = 0; i < 3; ++i) {
		snurra_tile_state tone;
		tone.source = QStringLiteral("tone:%1").arg(220 + 110 * i);
		tone.duration_us = 26000000;
		tone.column = i;
		tone.overlap_us = i > 0 ? 1000000 : -1;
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
	QTRY_COMPARE_WITH_TIMEOUT(dj.loaded(0), QStringLiteral("3 tracks"), 3000);
	QVERIFY(dj.unfold(0));
	QVERIFY(deck_tile(dj, 0)->playing() && !deck_tile(dj, 1)->playing());
	/* The second from 25 s: three presses at once are 30, some 5 in it. */
	hold_key(&dj, Qt::Key_Right, Qt::NoModifier, 2);
	QTRY_VERIFY_WITH_TIMEOUT(deck_tile(dj, 1) && deck_tile(dj, 1)->playing(), 2000);
	QTRY_VERIFY_WITH_TIMEOUT(!deck_tile(dj, 0) || !deck_tile(dj, 0)->playing(), 2000);
	const double in = double(deck_tile(dj, 1)->deck()->aimed_at(snurra_clock_us())) / deck_tile(dj, 1)->deck()->rate();
	QVERIFY2(in > 4.5 && in < 9, qPrintable(QStringLiteral("%1 s into the second").arg(in)));
	/* And back over the join, into the first. */
	QTest::qWait(1100);
	hold_key(&dj, Qt::Key_Left, Qt::NoModifier, 0);
	QTRY_VERIFY_WITH_TIMEOUT(deck_tile(dj, 0) && deck_tile(dj, 0)->playing() && !deck_tile(dj, 1)->playing(), 2000);
	QCOMPARE(dj.loaded(0), QStringLiteral("tone:220"));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/* Continuous play come to a second tune: back past its start is the end of
 * the first, playing; and forward from there it comes to the second again. */
void embed_test::the_arrows_wind_back_into_the_tune_before() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	auto noise = [](int64_t from, int count) {
		std::vector<int> made;
		for (int i = 0; i < count; ++i) made.push_back(noise_at(from + i) | 64);
		return made;
	};
	write_wav(dir.filePath(QStringLiteral("1.wav")), noise(0, 40 * 48000));
	write_wav(dir.filePath(QStringLiteral("2.wav")), noise(9000000, 40 * 48000));
	snurra_dj dj;
	dj.resize(1200, 800);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = dir.filePath(QStringLiteral("1.wav"));
	QVERIFY(dj.load(0, media));
	dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<QToolButton *>(QStringLiteral("snurra-deck-continuous"))->click();
	auto name = [&] { return deck_tile(dj, 0) ? QFileInfo(deck_tile(dj, 0)->state().source).fileName() : QString(); };
	auto at = [&] { return double(deck_tile(dj, 0)->deck()->aimed_at(snurra_clock_us())) / deck_tile(dj, 0)->deck()->rate(); };
	QTRY_VERIFY_WITH_TIMEOUT(deck_tile(dj, 0)->length_frames() == 40 * 48000, 5000);
	deck_tile(dj, 0)->set_playing(true);
	QTRY_VERIFY_WITH_TIMEOUT(at() > 0.2, 5000);
	/* Held on past its end: its last seconds, for the next to join. */
	const double step = double(deck_tile(dj, 0)->jump_us(false)) / 1e6;
	hold_key(&dj, Qt::Key_Right, Qt::NoModifier, int(60 / step));
	QVERIFY2(at() > 35 && at() < 38, qPrintable(QStringLiteral("at %1 s").arg(at())));
	QTRY_COMPARE_WITH_TIMEOUT(name(), QStringLiteral("2.wav"), 15000);
	QVERIFY(deck_tile(dj, 0)->playing());
	const double was = at(), back = double(deck_tile(dj, 0)->jump_us(false)) / 1e6;
	hold_key(&dj, Qt::Key_Left, Qt::NoModifier, 0);
	QTRY_COMPARE_WITH_TIMEOUT(name(), QStringLiteral("1.wav"), 500);
	QVERIFY2(std::abs(at() - (40 + was - back)) < 0.5, qPrintable(QStringLiteral("at %1 s, from %2 of the next, back %3").arg(at()).arg(was).arg(back)));
	QTRY_VERIFY_WITH_TIMEOUT(deck_tile(dj, 0)->playing(), 2000);
	QTRY_COMPARE_WITH_TIMEOUT(name(), QStringLiteral("2.wav"), 30000);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/* A window's set: across the join of two tracks, playing and paused, the
 * key held or not, and to its ends. */
void embed_test::the_arrows_wind_a_windows_set_across_its_tracks() {
	snurra_node node;
	QList<snurra_tile *> tiles;
	for (int i = 0; i < 2; ++i) {
		snurra_tile_state state = placed(QStringLiteral("t%1").arg(i), 0, i);
		state.source = QStringLiteral("tone:%1").arg(220 + 110 * i);
		state.duration_us = 20000000;   /* a tone's own */
		tiles << node.add_tile(state);
	}
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	const double rate = double(snurra_us_to_frames(1000000, tiles[0]->deck()->rate()));
	auto at = [&] { return double(node.playhead()) / rate; };
	hold_key(&node, Qt::Key_Right, Qt::NoModifier, 2);
	QVERIFY2(std::abs(at() - 30) < 0.05, qPrintable(QStringLiteral("paused, at %1 s").arg(at())));
	auto on = [&](int i) { return double(tiles[i]->deck()->position_at(snurra_clock_us())) / rate; };
	/* Where the second begins: before the first ends, by their crossfade. */
	const double join = at() - on(1);
	QVERIFY2(join > 10 && join <= 20, qPrintable(QString::number(join)));
	QTest::keyClick(&node, Qt::Key_Left);
	QVERIFY2(std::abs(at() - 20) < 0.05, qPrintable(QStringLiteral("back, at %1 s").arg(at())));
	QTest::keyClick(&node, Qt::Key_Left);
	QTest::keyClick(&node, Qt::Key_Space);
	QTRY_VERIFY2_WITH_TIMEOUT(at() > 10.3 && std::abs(on(0) - at()) < 0.3, qPrintable(QStringLiteral("at %1 s, the first at %2").arg(at()).arg(on(0))), 3000);
	hold_key(&node, Qt::Key_Right, Qt::NoModifier, 1);
	QTRY_VERIFY2_WITH_TIMEOUT(at() > 30 && at() < 34 && tiles[1]->playing() && std::abs(on(1) - (at() - join)) < 0.3,
	                          qPrintable(QStringLiteral("held, at %1 s, the second at %2").arg(at()).arg(on(1))), 3000);
	QTest::keyClick(&node, Qt::Key_Down);
	QTRY_VERIFY2_WITH_TIMEOUT(at() < 4 && std::abs(on(0) - at()) < 0.3, qPrintable(QStringLiteral("back, at %1 s, the first at %2").arg(at()).arg(on(0))), 3000);
}

/* A key typed into the browser's search is a letter of the search. */
void embed_test::a_key_typed_into_the_search_is_the_searchs() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("keys"));
	QTemporaryDir dir;
	snurra_dj dj;
	two_decks_loaded(dj, dir);
	snurra_library *browser = dj.findChild<snurra_library *>();
	QLineEdit *search = nullptr;
	for (QLineEdit *one : browser->findChildren<QLineEdit *>())
		if (one->isVisible() && !search) search = one;
	QVERIFY(search);
	search->setFocus();
	QTest::keyClicks(search, QStringLiteral("dl"));
	QCOMPARE(search->text(), QStringLiteral("dl"));
	QTest::qWait(50);
	QVERIFY(!deck_tile(dj, 0)->playing() && !deck_tile(dj, 1)->playing());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * Only a choice is written (the config rule, working-practice): the
 * keys' window opened and closed writes nothing; a key chosen there is
 * one line, and the key it had plays nothing more.
 */
void embed_test::a_deck_key_chosen_is_written_and_one_left_is_not() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("keys"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("keys")); });
	auto written = [] {
		QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
		kept.beginGroup(QStringLiteral("keys"));
		return kept.childKeys();
	};
	QTemporaryDir dir;
	snurra_dj dj;
	two_decks_loaded(dj, dir);
	QToolButton *button = dj.findChild<QToolButton *>(QStringLiteral("snurra-keys-button"));
	QVERIFY(button);
	button->click();
	snurra_key_dialog *dialog = dj.findChild<snurra_key_dialog *>();
	QVERIFY(dialog);
	QKeySequenceEdit *play = dialog->findChild<QKeySequenceEdit *>(QStringLiteral("snurra-key-ch_1_play"));
	QVERIFY(play);
	QCOMPARE(play->keySequence(), QKeySequence(QStringLiteral("D")));
	QTest::qWait(20);
	QVERIFY2(written().isEmpty(), qPrintable(written().join(QLatin1Char(' '))));
	/* Chosen: P, which no action had. */
	play->setKeySequence(QKeySequence(QStringLiteral("P")));
	QCOMPARE(written(), QStringList{ QStringLiteral("ch_1_play") });
	QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("keys/ch_1_play")).toString(), QStringLiteral("P"));
	dialog->reject();
	QTest::keyClick(&dj, Qt::Key_D);
	QTest::qWait(30);
	QVERIFY(!deck_tile(dj, 0)->playing());
	QTest::keyClick(&dj, Qt::Key_P);
	QTRY_VERIFY(deck_tile(dj, 0)->playing());
	QTest::keyClick(&dj, Qt::Key_P);
	QTRY_VERIFY(!deck_tile(dj, 0)->playing());
	/* A key another action has: that one has none, as chosen too. */
	snurra_key_map keys;
	QCOMPARE(keys.key_of(QStringLiteral("ch_1_play")), QKeySequence(QStringLiteral("P")));
	QCOMPARE(keys.choose(QStringLiteral("ch_1_play"), QKeySequence(QStringLiteral("F"))), QStringLiteral("ch_1_cue"));
	QCOMPARE(keys.key_of(QStringLiteral("ch_1_cue")), QKeySequence());
	QCOMPARE(written().size(), 2);
	/* Restore Defaults: nothing written, D plays again. */
	QTRY_VERIFY(!dj.findChild<snurra_key_dialog *>());   /* the first gone */
	button->click();
	dialog = dj.findChild<snurra_key_dialog *>();
	QVERIFY(dialog);
	dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::RestoreDefaults)->click();
	QVERIFY(written().isEmpty());
	dialog->reject();
	QTest::keyClick(&dj, Qt::Key_D);
	QTRY_VERIFY(deck_tile(dj, 0)->playing());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A key the build moves reaches whoever left that action alone; one
 * chosen stays, even chosen as the build's key was then.
 */
void embed_test::a_deck_key_the_build_moves_reaches_who_left_it() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("keys"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("keys")); });
	auto build = [](const char *play, const char *cue, const char *sync) {
		QList<snurra_key_action> all = snurra_key_map::built_in(2);
		for (snurra_key_action &one : all) {
			if (one.control == QLatin1String("ch_1_play")) one.key = QKeySequence(QLatin1String(play));
			if (one.control == QLatin1String("ch_1_cue")) one.key = QKeySequence(QLatin1String(cue));
			if (one.control == QLatin1String("ch_1_sync")) one.key = QKeySequence(QLatin1String(sync));
		}
		return all;
	};
	{
		snurra_key_map old_build(build("D", "F", "1"));
		/* Play chosen as the build had it; cue another; sync left. */
		old_build.choose(QStringLiteral("ch_1_play"), QKeySequence(QStringLiteral("D")));
		old_build.choose(QStringLiteral("ch_1_cue"), QKeySequence(QStringLiteral("Ctrl+P")));
	}
	snurra_key_map new_build(build("Shift+D", "Shift+F", "Shift+1"));
	QCOMPARE(new_build.key_of(QStringLiteral("ch_1_play")), QKeySequence(QStringLiteral("D")));
	QCOMPARE(new_build.key_of(QStringLiteral("ch_1_cue")), QKeySequence(QStringLiteral("Ctrl+P")));
	QCOMPARE(new_build.key_of(QStringLiteral("ch_1_sync")), QKeySequence(QStringLiteral("Shift+1")));
	QCOMPARE(new_build.control_for(QKeyCombination(Qt::ShiftModifier, Qt::Key_1)), QStringLiteral("ch_1_sync"));
	QVERIFY(!new_build.chosen(QStringLiteral("ch_1_sync")));
	/* Followed again: the new build's. */
	new_build.follow_build(QStringLiteral("ch_1_play"));
	QCOMPARE(new_build.key_of(QStringLiteral("ch_1_play")), QKeySequence(QStringLiteral("Shift+D")));
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("keys/ch_1_play")));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * As a controller's knob is learned (sec 3f): "learn" on, the pointer
 * held on a control, and a key pressed -- the key is that control's,
 * one the build gives no key too.
 */
void embed_test::a_key_pressed_while_learning_is_bound_to_the_control() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("keys"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("keys")); });
	QTemporaryDir dir;
	snurra_dj dj;
	two_decks_loaded(dj, dir);
	if (!dj.take_controllers()) QSKIP("no ALSA sequencer");
	snurra_controller *controller = dj.findChild<snurra_controller *>();
	QVERIFY(controller);
	snurra_tile *a = deck_tile(dj, 0);
	QAbstractButton *lock = nullptr;
	for (QAbstractButton *one : dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChildren<QAbstractButton *>())
		if (one->accessibleName() == QLatin1String("Key lock") && one->property("snurra_control").toString() == QLatin1String("ch_1_key_lock")) lock = one;
	QVERIFY(lock);
	const bool was = a->key_lock();
	controller->set_learning(true);
	QTest::mousePress(lock, Qt::LeftButton, Qt::NoModifier, lock->rect().center());
	QVERIFY(controller->learning_now());
	QTest::keyClick(&dj, Qt::Key_P);
	QVERIFY(!controller->learning_now());
	QTest::mouseRelease(lock, Qt::LeftButton, Qt::NoModifier, lock->rect().center());
	controller->set_learning(false);
	QCOMPARE(a->key_lock(), was);   /* a learn, not a press */
	QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("keys/ch_1_key_lock")).toString(), QStringLiteral("P"));
	QTest::keyClick(&dj, Qt::Key_P);
	QCOMPARE(a->key_lock(), !was);
	/* A fader: no key, since a key goes one way. */
	QSlider *level = nullptr;
	for (QSlider *slider : dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChildren<QSlider *>())
		if (slider->property("snurra_control").toString() == QLatin1String("ch_1_level")) level = slider;
	QVERIFY(level);
	controller->set_learning(true);
	QTest::mousePress(level, Qt::LeftButton, Qt::NoModifier, level->rect().center());
	QTest::keyClick(&dj, Qt::Key_K, Qt::ControlModifier | Qt::ShiftModifier);
	QTest::mouseRelease(level, Qt::LeftButton, Qt::NoModifier, level->rect().center());
	controller->set_learning(false);
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("keys/ch_1_level")));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

void embed_test::a_controller_learned_by_holding_moves_the_deck() {
#ifdef CONFIG_SNURRA_DJ
	snd_seq_t *sender = nullptr;
	if (snd_seq_open(&sender, "default", SND_SEQ_OPEN_OUTPUT, 0) < 0) QSKIP("no ALSA sequencer");
	auto close_sender = qScopeGuard([sender] { snd_seq_close(sender); });
	snd_seq_set_client_name(sender, "snurra test controller");
	/* Not exported: snurra connects to it only as told, so no event comes
	 * twice. */
	const int out = snd_seq_create_simple_port(sender, "fader", SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_NO_EXPORT,
	                                           SND_SEQ_PORT_TYPE_MIDI_GENERIC);
	QVERIFY(out >= 0);

	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
	snurra_dj dj;
	dj.resize(900, 600);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = QStringLiteral("tone:440");
	QVERIFY(dj.load(0, media));
	QVERIFY(dj.take_controllers());
	snurra_midi_in *in = dj.findChild<snurra_midi_in *>();
	QVERIFY(in);
	QVERIFY(snd_seq_connect_to(sender, out, in->client(), in->port()) >= 0);
	auto send = [sender, out](int number, int value) {
		snd_seq_event_t event;
		snd_seq_ev_clear(&event);
		snd_seq_ev_set_source(&event, out);
		snd_seq_ev_set_subs(&event);
		snd_seq_ev_set_direct(&event);
		snd_seq_ev_set_controller(&event, 0, number, value);
		snd_seq_event_output_direct(sender, &event);
		QTest::qWait(10);
	};
	QWidget *place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
	snurra_tile *tile = place->findChild<snurra_tile *>();
	QSlider *level = nullptr;
	for (QSlider *slider : place->findChildren<QSlider *>())
		if (slider->accessibleName() == QLatin1String("Level")) level = slider;
	QVERIFY(level);
	QCOMPARE(level->property("snurra_control").toString(), QStringLiteral("ch_1_level"));

	for (int i = 0; i < 20; ++i) send(1, 40 + (i % 3) * 7);   /* the worn pot, wandering 14 */
	/* Learned without Alt -- the Learn button on, as where the window
	 * manager takes Alt with the pointer -- the same as with it. */
	QToolButton *learn = nullptr;
	for (QToolButton *button : dj.findChildren<QToolButton *>())
		if (button->accessibleName() == QLatin1String("Learn controller bindings")) learn = button;
	/* On the row, or folded into its "more" where the row is full. */
	QVERIFY(learn && (learn->isVisible() || learn->property("snurra_folded").toBool()));
	learn->setChecked(true);
	QTest::mousePress(level, Qt::LeftButton, Qt::NoModifier, level->rect().center());
	for (int i = 0; i < 12; ++i) {
		send(1, 40 + (i % 3) * 7);
		send(7, 10 + i * 8);
	}
	QTest::mouseRelease(level, Qt::LeftButton, Qt::NoModifier, level->rect().center());
	learn->setChecked(false);
	snurra_bindings kept;
	kept.load();
	const QString fader = QStringLiteral("snurra test controller:fader/ch1/cc7");
	QVERIFY2(kept.control_for(fader) == QLatin1String("ch_1_level"), qPrintable(kept.lines().join(QLatin1Char('|'))));
	QVERIFY(kept.control_for(QStringLiteral("snurra test controller:fader/ch1/cc1")).isEmpty());

	send(7, 32);
	QTRY_COMPARE_WITH_TIMEOUT(tile->level(), 25, 2000);
	const int before = tile->level();
	send(1, 120);
	QTest::qWait(100);
	QCOMPARE(tile->level(), before);

	/* A cue button: a note learned onto deck A's socket plugs the
	 * listener in there, and out again. */
	QCOMPARE(dj.add_listener(QStringLiteral("null")), 0);
	QToolButton *socket = nullptr;
	for (QToolButton *button : place->findChild<QWidget *>(QStringLiteral("snurra-deck-tools"))->findChildren<QToolButton *>())
		if (button->accessibleName() == QLatin1String("Listen here")) socket = button;
	QVERIFY(socket && socket->isVisible());
	QCOMPARE(socket->property("snurra_control").toString(), QStringLiteral("ch_1_listen"));
	auto note = [sender, out](int number) {
		snd_seq_event_t event;
		snd_seq_ev_clear(&event);
		snd_seq_ev_set_source(&event, out);
		snd_seq_ev_set_subs(&event);
		snd_seq_ev_set_direct(&event);
		snd_seq_ev_set_noteon(&event, 0, number, 100);
		snd_seq_event_output_direct(sender, &event);
		snd_seq_ev_set_noteoff(&event, 0, number, 0);
		snd_seq_event_output_direct(sender, &event);
		QTest::qWait(30);
	};
	QTest::mousePress(socket, Qt::LeftButton, Qt::AltModifier, socket->rect().center());
	note(48);
	QTest::mouseRelease(socket, Qt::LeftButton, Qt::AltModifier, socket->rect().center());
	QCOMPARE(dj.plugged(0), -1);
	note(48);
	QTRY_COMPARE_WITH_TIMEOUT(dj.plugged(0), 0, 2000);
	note(48);
	QTRY_COMPARE_WITH_TIMEOUT(dj.plugged(0), -1, 2000);
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The level match inside a player (project.md sec 3f): a track whose
 * analysis is kept, with the match on, plays nested at the gain its deck
 * would give it -- here a tune kept as -20 LUFS, so +10 dB toward -10 --
 * and as it is with the match off. A tune mastered at the usual level is
 * left as it is, so that the total is not lowered (the holder, 2026-12-31),
 * and another level is the person's to set (loudness/to).
 */
void embed_test::a_nested_track_is_brought_to_the_level_its_deck_would_give() {
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("quiet.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000));
	}
	snurra_beat_grid grid;
	grid.rate = 48000;
	grid.loudness = -20;
	grid.loudness_known = true;
	grid.peak = 0.1;
	snurra_cache_beats(path, -1, grid);
	snurra_beat_grid kept;
	QVERIFY(snurra_cached_beats(path, -1, 48000, kept));
	const float gain = snurra_loudness_gain(kept, SNURRA_LOUDNESS_REFERENCE);
	QVERIFY2(gain > 1.5f, qPrintable(QString::number(gain)));

	std::vector<snurra_tile_state> player(1);
	player[0].source = path;
	player[0].duration_us = 1000000;
	auto rendered = [&player] {
		std::unique_ptr<snurra_source> source = snurra_open_timeline(player, 48000);
		std::vector<float> out(2 * 48000);
		source->read(out.data(), 48000);
		return out;
	};
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	settings.setValue(QStringLiteral("loudness/match"), false);
	const std::vector<float> plain = rendered();
	settings.setValue(QStringLiteral("loudness/match"), true);
	const std::vector<float> matched = rendered();
	snurra_beat_grid usual = kept;
	usual.loudness = -10;
	usual.peak = 1.2;
	QVERIFY2(std::abs(snurra_loudness_trim(usual) - 1) < 1e-6f, qPrintable(QString::number(double(snurra_loudness_trim(usual)))));
	settings.setValue(QStringLiteral("loudness/to"), -16);
	QVERIFY(std::abs(snurra_loudness_trim(usual) - std::pow(10.0f, -6 / 20.0f)) < 1e-6f);
	settings.remove(QStringLiteral("loudness/to"));
	settings.setValue(QStringLiteral("loudness/match"), false);   /* as the suite keeps it */
	QCOMPARE(snurra_loudness_trim(usual), 1.0f);
	int compared = 0;
	for (size_t i = 0; i < plain.size(); ++i) {
		if (std::abs(plain[i]) < 1e-3f) continue;
		QVERIFY2(std::abs(matched[i] / plain[i] - gain) < 1e-3f, qPrintable(QStringLiteral("at %1: %2").arg(i).arg(matched[i] / plain[i])));
		++compared;
	}
	QVERIFY(compared > 1000);
}

/*
 * A set through an effect plays on past its end until it has rung out,
 * its tracks closed by then. Sought back into it -- a click on its
 * waveform, play from the start -- it plays its tracks again, through
 * the effect again, where it read past the end of the closed ones.
 */
void embed_test::a_set_rung_out_plays_again_when_sought_back() {
#ifdef CONFIG_SNURRA_FX
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("short.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000 / 2));
	}
	std::vector<snurra_tile_state> player(1);
	player[0].source = path;
	player[0].duration_us = 500000;
	snurra_desk desk;
	desk.master.kind = snurra_fx::reverb;
	desk.master.on = true;
	std::unique_ptr<snurra_source> source = snurra_open_timeline(player, 48000, desk);
	QVERIFY(source);
	std::vector<float> out(2 * 1024);
	int64_t read = 0;
	while (!source->at_end() && read < int64_t(48000) * 400) read += source->read(out.data(), 1024);
	QVERIFY(source->at_end());
	QVERIFY2(read > source->length(), qPrintable(QString::number(read)));
	source->seek(0);
	QVERIFY(!source->at_end());
	float loudest = 0;
	int64_t again = 0;
	while (again < source->length()) {
		const int n = source->read(out.data(), 1024);
		QVERIFY(n > 0 && n <= 1024);
		for (int i = 0; i < 2 * n; ++i) loudest = std::max(loudest, std::abs(out[size_t(i)]));
		again += n;
	}
	QVERIFY2(loudest > 0.05f, qPrintable(QString::number(loudest)));
#else
	QSKIP("built without the effects (CONFIG_SNURRA_FX)");
#endif
}

/*
 * A unit's chain in a render (project.md #fx-chain): what a unit is set to
 * carries its links, made or not, on or off, and a set rendered through a
 * high pass chained to a crush sounds as the high pass's render crushed
 * after it, bit for bit -- the master's unit and a deck's alike. Until
 * 2026-12-25 the settings carried the unit's own effect alone, and the
 * chain heard live was not in the file.
 */
void embed_test::a_sets_render_plays_a_units_chain() {
#ifdef CONFIG_SNURRA_FX
	/* What a live unit is set to, its chain in it. */
	snurra_fx live(48000);
	live.set_kind(snurra_fx::high_pass);
	live.set_on(true);
	QVERIFY(!live.settings().links[0].on && !live.settings().chained());
	live.link(1).set_kind(snurra_fx::reverb);   /* made, and off */
	snurra_fx &crush = live.link(0);
	crush.set_kind(snurra_fx::crush);
	crush.set_amount(0.8f);
	crush.set_param(0.7f);
	crush.set_on(true);
	const snurra_fx_settings asked = live.settings();
	QVERIFY(asked.chained() && asked.heard());
	QCOMPARE(asked.links[0].kind, snurra_fx::crush);
	QCOMPARE(asked.links[0].amount, 0.8f);
	QCOMPARE(asked.links[0].param, 0.7f);
	QVERIFY(!asked.links[1].on && asked.links[1].kind == snurra_fx::reverb);
	snurra_fx again(48000);
	again.set(asked);
	QVERIFY(again.linked(0) && again.linked(0)->on() && again.linked(0)->kind() == snurra_fx::crush);
	QVERIFY2(!again.linked(1), "a link off is not made where none was");

	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("tone.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(2 * 48000, [](int at) { return int(8000 * std::sin(2 * M_PI * 220 * at / 48000.0) + 4000 * std::sin(2 * M_PI * 3100 * at / 48000.0)); }));
	}
	std::vector<snurra_tile_state> player(1);
	player[0].source = path;
	player[0].duration_us = 2000000;
	auto rendered = [&](const snurra_desk &desk) {
		std::unique_ptr<snurra_source> source = snurra_open_timeline(player, 48000, desk);
		std::vector<float> all, some(2 * 1024);
		while (int64_t(all.size() / 2) < 48000) {
			const int n = source ? source->read(some.data(), 1024) : 0;
			if (n <= 0) break;
			all.insert(all.end(), some.begin(), some.begin() + 2 * n);
		}
		all.resize(2 * 48000);
		return all;
	};
	snurra_fx_settings alone = asked;
	for (snurra_fx_settings::link_t &one : alone.links) one = snurra_fx_settings::link_t();
	for (const bool master : { true, false }) {
		snurra_desk plain, chained;
		if (master) {
			plain.master = alone;
			chained.master = asked;
		} else {
			plain.effects = { alone };
			chained.effects = { asked };
		}
		const std::vector<float> high = rendered(plain);
		const std::vector<float> made = rendered(chained);
		/* The high pass's render through a crush of its own, given its
		 * 20 ms of coming in first as the render's units are. */
		snurra_fx after(48000);
		after.set_kind(snurra_fx::crush);
		after.set_amount(0.8f);
		after.set_param(0.7f);
		after.set_on(true);
		std::vector<float> silence(2 * 960, 0.0f);
		after.process(silence.data(), 960, 0, -1);
		std::vector<float> wanted = high;
		for (int from = 0; from < 48000; from += 512) after.process(wanted.data() + 2 * from, std::min(512, 48000 - from), 0, -1);
		QVERIFY2(made != high, master ? "the master's chain is not in its render" : "a deck's chain is not in its render");
		double worst = 0;
		for (size_t i = 0; i < made.size(); ++i) worst = std::max(worst, double(std::abs(made[i] - wanted[i])));
		qInfo("%s: the chained render at worst %.3g from the high pass's crushed", master ? "master" : "deck", worst);
		QVERIFY2(worst < 1e-5, qPrintable(QString::number(worst)));
	}
#else
	QSKIP("built without the effects (CONFIG_SNURRA_FX)");
#endif
}

/*
 * Sync with a player in a deck (project.md sec 3f: "sync follows the beat
 * of whichever track sounds at that moment"): two tunes with kept grids,
 * 120 BPM and 128 BPM played at 1.25, as a player in a tile. Standing in
 * the first, the tile's beat is the first's; in the second, the second's,
 * where it falls in the player's time.
 */
void embed_test::a_player_in_a_tile_beats_with_the_track_it_sounds() {
	QTemporaryDir dir;
	std::vector<snurra_tile_state> player(2);
	const double periods[2] = { 24000, 22500 };
	const double firsts[2] = { 1000, 3000 };
	for (int i = 0; i < 2; ++i) {
		const QString path = dir.filePath(QStringLiteral("%1.wav").arg(i));
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(4 * 48000));
		file.close();
		snurra_beat_grid grid;
		grid.period = periods[i];
		grid.first = firsts[i];
		grid.confidence = 10;
		grid.rate = 48000;
		snurra_cache_beats(path, -1, grid);
		player[size_t(i)].source = path;
		player[size_t(i)].duration_us = 4000000;
		player[size_t(i)].column = i;
	}
	player[1].tempo = 1.25f;
	const snurra_timeline timeline = snurra_timeline_from(player, 48000);
	const int64_t second = timeline.start(1);
	for (int at = 0; at < 2; ++at) {
		snurra_node node;
		snurra_tile_state state;
		state.source = QStringLiteral("2 tracks");
		state.player = player;
		state.duration_us = snurra_frames_to_us(timeline.end(1), 48000);
		state.position_us = at == 0 ? 1000000 : snurra_frames_to_us(second + 48000, 48000);
		state.sampled_at_us = snurra_clock_us();
		snurra_tile *tile = node.add_tile(state);
		const double period = at == 0 ? 24000 : 22500 / 1.25;
		QTRY_VERIFY_WITH_TIMEOUT(qAbs(tile->beats().period - period) < 1e-6, 2000);
		const double first = at == 0 ? 1000 : double(second) + 3000 / 1.25;
		QVERIFY2(qAbs(tile->beats().first - first) < 1e-6, qPrintable(QStringLiteral("first beat at %1, meant %2").arg(tile->beats().first).arg(first)));
		QVERIFY(!tile->beats().loudness_known);
	}
}

/*
 * A follower behind a deck playing a whole player (project.md sec 3g):
 * it reads ahead the track the player sounds now, in that track's own
 * frames and grid, at the deck's tempo times the track's and the track's
 * key moved as the player moves it. Two tunes as a player in a tile,
 * standing in the second, played at 1.25 and two semitones up: the lead
 * is the second's file where the second is, not nothing.
 */
void embed_test::a_follower_reads_the_track_a_players_deck_sounds() {
#ifdef CONFIG_SNURRA_FOLLOWERS
	QTemporaryDir dir;
	std::vector<snurra_tile_state> player(2);
	const double periods[2] = { 24000, 22500 };
	for (int i = 0; i < 2; ++i) {
		const QString path = dir.filePath(QStringLiteral("%1.wav").arg(i));
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(8 * 48000));
		file.close();
		snurra_cache_beats(path, -1, snurra_beat_grid{ periods[i], 1000.0 * (i + 1), 10, 48000 });
		player[size_t(i)].source = path;
		player[size_t(i)].duration_us = 8000000;
		player[size_t(i)].column = i;
	}
	player[1].tempo = 1.25f;
	player[1].key_shift = 2;
	const snurra_timeline timeline = snurra_timeline_from(player, 48000);
	const int64_t second = timeline.start(1);
	snurra_node node;
	snurra_tile_state state;
	state.source = QStringLiteral("2 tracks");
	state.player = player;
	state.duration_us = snurra_frames_to_us(timeline.end(1), 48000);
	state.position_us = snurra_frames_to_us(second + 48000, 48000);
	state.sampled_at_us = snurra_clock_us();
	snurra_tile *tile = node.add_tile(state);
	QTRY_VERIFY_WITH_TIMEOUT(qAbs(tile->beats().period - 22500 / 1.25) < 1e-6, 2000);
	tile->set_playing(true);
	QTRY_VERIFY_WITH_TIMEOUT(tile->playing() && tile->deck()->heard_gain() > 0, 3000);
	const snurra_follower::lead_t lead = snurra_follower_lead({ tile });
	QVERIFY2(lead.playing, "a deck playing a player leads nothing");
	QCOMPARE(lead.source, player[1].source);
	QCOMPARE(lead.grid.period, 22500.0);
	QCOMPARE(lead.grid.first, 2000.0);
	QVERIFY2(qAbs(lead.tempo - double(tile->deck()->tempo()) * 1.25) < 1e-6, qPrintable(QString::number(lead.tempo)));
	QCOMPARE(lead.semitones, tile->key_shift() + 2);
	/* Where the second track is: a second into the player's time past
	 * its start is 1.25 s of its own, and the deck has moved on since. */
	const double expected = (double(tile->deck()->position_at(lead.at_us)) - double(second)) * 1.25;
	QVERIFY2(qAbs(double(lead.frame) - expected) < 2, qPrintable(QStringLiteral("at %1, meant %2").arg(lead.frame).arg(expected)));
	QVERIFY2(lead.frame > 0 && lead.frame < 8 * 48000, qPrintable(QString::number(lead.frame)));
#endif
}

/*
 * Two decks heard alike -- a crossfader in the middle, a controller's
 * fader a step either way -- do not turn the followers from one to the
 * other and back: each turn opened the other file, forgot the bars and
 * sought the first beat again. The deck followed is held until another is
 * heard 3 dB over it, and a quiet one is passed over.
 */
void embed_test::the_followers_keep_to_their_deck_as_another_comes_level() {
#if defined(CONFIG_SNURRA_DJ) && defined(CONFIG_SNURRA_FOLLOWERS)
	QTemporaryDir dir;
	snurra_node node;
	snurra_tile *tiles[2] = {};
	for (int i = 0; i < 2; ++i) {
		const QString path = dir.filePath(QStringLiteral("tune%1.wav").arg(i));
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(20 * 48000));
		file.close();
		snurra_cache_beats(path, -1, snurra_beat_grid{ 24000, 0, 10, 48000 });
		snurra_tile_state state;
		state.source = path;
		state.duration_us = 20000000;
		state.sampled_at_us = snurra_clock_us();
		tiles[i] = node.add_tile(state);
		QTRY_VERIFY_WITH_TIMEOUT(tiles[i]->beats().valid(), 2000);
		tiles[i]->set_playing(true);
	}
	const QList<snurra_tile *> both{ tiles[0], tiles[1] };
	QTRY_VERIFY_WITH_TIMEOUT(tiles[0]->deck()->heard_gain() > 0 && tiles[1]->deck()->heard_gain() > 0, 3000);
	tiles[0]->set_level(80);
	tiles[1]->set_level(60);
	QTRY_VERIFY_WITH_TIMEOUT(tiles[1]->deck()->heard_gain() < tiles[0]->deck()->heard_gain(), 2000);
	snurra_tile *led = nullptr;
	QCOMPARE(snurra_follower_lead(both, nullptr, &led).source, tiles[0]->state().source);
	QCOMPARE(led, tiles[0]);
	/* B a step over A, then under, then over: still A. */
	int turns = 0;
	for (const int b : { 82, 78, 83, 79, 84 }) {
		tiles[1]->set_level(b);
		/* Heard so by the next callback's end. */
		QTest::qWait(80);
		QVERIFY2((tiles[1]->deck()->heard_gain() > tiles[0]->deck()->heard_gain()) == (b > 80), qPrintable(QString::number(b)));
		snurra_tile *now = nullptr;
		snurra_follower_lead(both, led, &now);
		turns += now != led;
		led = now ? now : led;
	}
	QCOMPARE(turns, 0);
	QCOMPARE(led, tiles[0]);
	/* Without the deck held, the loudest of the moment: B. */
	snurra_tile *free = nullptr;
	snurra_follower_lead(both, nullptr, &free);
	QCOMPARE(free, tiles[1]);
	/* A taken well down, B clearly over it: B. */
	tiles[0]->set_level(30);
	QTRY_VERIFY_WITH_TIMEOUT(tiles[0]->deck()->heard_gain() * SNURRA_FOLLOW_OVER < tiles[1]->deck()->heard_gain(), 2000);
	QCOMPARE(snurra_follower_lead(both, led, &led).source, tiles[1]->state().source);
	QCOMPARE(led, tiles[1]);
	/* The one held stopped: the other, however quiet. */
	tiles[1]->set_playing(false);
	QTRY_VERIFY_WITH_TIMEOUT(!tiles[1]->playing(), 2000);
	snurra_follower_lead(both, led, &led);
	QCOMPARE(led, tiles[0]);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A controller's browse knob and load buttons (project.md sec 3f): a
 * relative encoder bound to browse steps the browser's choice down and
 * up the list, and deck B's load puts the chosen tune on deck B.
 */
void embed_test::a_browse_knob_and_load_buttons_fill_the_decks() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	for (const QString &name : { QStringLiteral("a.wav"), QStringLiteral("b.wav"), QStringLiteral("c.wav") }) {
		QFile file(dir.filePath(name));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000));
	}
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers")); });
	{
		snurra_bindings bindings;
		bindings.bind(QStringLiteral("pads/ch1/cc20"), QStringLiteral("browse"), snurra_control_kind::relative);
		bindings.bind(QStringLiteral("pads/ch1/note40"), QStringLiteral("ch_2_load"), snurra_control_kind::button);
		bindings.save();
	}
	snurra_dj dj;
	dj.set_browser_folder(dir.path());
	dj.show();
	snurra_library *browser = dj.findChild<snurra_library *>();
	QTRY_COMPARE_WITH_TIMEOUT(browser->shown().size(), 3, 5000);
	QVERIFY(dj.take_controllers());
	snurra_controller *controller = dj.findChild<snurra_controller *>();
	QVERIFY(controller);
	qint64 at = snurra_clock_us();
	auto event = [&at](snurra_midi_event::kind_t kind, int number, int value) {
		snurra_midi_event made;
		made.port = QStringLiteral("pads");
		made.kind = kind;
		made.number = number;
		made.value = value;
		made.at_us = (at += 2000000);   /* each a second apart: the bindings read again */
		return made;
	};
	controller->take(event(snurra_midi_event::cc, 20, 1));   /* one step down: the first */
	controller->take(event(snurra_midi_event::cc, 20, 1));   /* the second */
	controller->take(event(snurra_midi_event::cc, 20, 1));   /* the third */
	controller->take(event(snurra_midi_event::cc, 20, 127)); /* one back up: the second */
	QCOMPARE(browser->chosen(), QStringList{ browser->shown().at(1) });
	controller->take(event(snurra_midi_event::note_on, 40, 100));
	QCOMPARE(dj.loaded(1), snurra_shown_name(browser->shown().at(1)));
	QVERIFY(dj.loaded(0).isEmpty());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * An encoder sending about 64 -- 65 up one, 63 down one, as many do --
 * steps the browser down three and back up one. Read as two's complement
 * only, 63 was 63 steps down, and the choice ran to the list's end.
 */
void embed_test::an_encoder_about_64_steps_both_ways() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	for (const QString &name : { QStringLiteral("a.wav"), QStringLiteral("b.wav"), QStringLiteral("c.wav"), QStringLiteral("d.wav") }) {
		QFile file(dir.filePath(name));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(4800));
	}
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers")); });
	{
		snurra_bindings bindings;
		bindings.bind(QStringLiteral("pads/ch1/cc20"), QStringLiteral("browse"), snurra_control_kind::relative);
		bindings.save();
	}
	snurra_dj dj;
	dj.set_browser_folder(dir.path());
	dj.show();
	snurra_library *browser = dj.findChild<snurra_library *>();
	QTRY_COMPARE_WITH_TIMEOUT(browser->shown().size(), 4, 5000);
	QVERIFY(dj.take_controllers());
	snurra_controller *controller = dj.findChild<snurra_controller *>();
	QVERIFY(controller);
	qint64 at = snurra_clock_us();
	for (int value : { 65, 65, 65, 63 }) {
		snurra_midi_event made;
		made.port = QStringLiteral("pads");
		made.number = 20;
		made.value = value;
		made.at_us = (at += 2000000);
		controller->take(made);
	}
	QCOMPARE(browser->chosen(), QStringList{ browser->shown().at(1) });
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A Mixxx mapping imported (project.md sec 3f; the holder, 2026-11-21:
 * plain mappings, no JavaScript): its plain bindings move the decks from
 * whatever port sends them; a script's control and one snurra has not
 * are skipped, saying so; a binding learned for a port wins over the
 * import, and a second import replaces the first's.
 */
void embed_test::a_mixxx_mappings_plain_bindings_move_the_decks() {
#ifdef CONFIG_SNURRA_DJ
	const QByteArray mapping = R"(<?xml version="1.0" encoding="utf-8"?>
<MixxxControllerPreset schemaVersion="1" mixxxVersion="2.5.0">
 <info><name>Test controller</name></info>
 <controller id="Test">
  <scriptfiles><file filename="Test-scripts.js" functionprefix="Test"/></scriptfiles>
  <controls>
   <control><group>[Channel1]</group><key>volume</key><status>0xB0</status><midino>0x07</midino><options><normal/></options></control>
   <control><group>[Channel2]</group><key>volume</key><status>0xB1</status><midino>0x07</midino><options><normal/></options></control>
   <control><group>[Channel2]</group><key>play</key><status>0x91</status><midino>0x3B</midino><options><normal/></options></control>
   <control><group>[Channel2]</group><key>play</key><status>0x81</status><midino>0x3B</midino><options><normal/></options></control>
   <control><group>[Channel1]</group><key>keylock</key><status>0x90</status><midino>0x40</midino><options><normal/></options></control>
   <control><group>[Master]</group><key>crossfader</key><status>0xB0</status><midino>0x08</midino><options><normal/></options></control>
   <control><group>[Channel1]</group><key>rate</key><status>0xB0</status><midino>0x09</midino><options><invert/></options></control>
   <control><group>[EqualizerRack1_[Channel1]_Effect1]</group><key>parameter1</key><status>0xB0</status><midino>16</midino></control>
   <control><group>[Channel1]</group><key>jog</key><status>0xB0</status><midino>0x20</midino><options><Script-Binding/></options></control>
   <control><group>[Channel2]</group><key>jog</key><status>0xB1</status><midino>0x13</midino><options><spread64/></options></control>
   <control><group>[QuickEffectRack1_[Channel1]]</group><key>super1</key><status>0xB0</status><midino>0x21</midino><options><normal/></options></control>
   <control><group>[Channel1]</group><key>hotcue_1_activate</key><status>0x90</status><midino>0x01</midino><options><normal/></options></control>
   <control><group>[Recording]</group><key>toggle_recording</key><status>0x90</status><midino>0x50</midino><options><normal/></options></control>
  </controls>
  <outputs>
   <output><group>[Channel2]</group><key>play_indicator</key><status>0x91</status><midino>0x3B</midino><minimum>0.5</minimum></output>
  </outputs>
 </controller>
</MixxxControllerPreset>
)";
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers")); });
	{
		snurra_bindings bindings;
		QCOMPARE(bindings.import_mixxx("<html><body/></html>"), -1);
		/* Learned for one port: deck B's level from its cc 7. */
		bindings.bind(QStringLiteral("pads/ch2/cc7"), QStringLiteral("ch_2_tempo"), snurra_control_kind::absolute);
		bindings.bind(QStringLiteral("*/ch16/cc1"), QStringLiteral("crossfader"), snurra_control_kind::absolute);
		QStringList skipped;
		QCOMPARE(bindings.import_mixxx(mapping, &skipped), 11);
		QVERIFY(bindings.lines().contains(QStringLiteral("*/ch1/cc9 -> ch_1_tempo (absolute, inverted)")));
		QVERIFY(skipped.contains(QStringLiteral("[Channel1] jog: a script's")));
		QCOMPARE(skipped.size(), 1);
		QCOMPARE(bindings.control_for(QStringLiteral("Test/ch1/note1")), QStringLiteral("ch_1_hotcue_1"));
		snurra_control_kind jog_kind = snurra_control_kind::absolute;
		QCOMPARE(bindings.control_for(QStringLiteral("Test/ch2/cc19"), &jog_kind), QStringLiteral("ch_2_jog"));
		QCOMPARE(jog_kind, snurra_control_kind::relative);
		QCOMPARE(bindings.control_for(QStringLiteral("Test/ch1/cc33")), QStringLiteral("ch_1_filter"));
		/* An earlier import's binding is gone, the learned one stays. */
		QVERIFY(bindings.control_for(QStringLiteral("any/ch16/cc1")).isEmpty());
		QCOMPARE(bindings.control_for(QStringLiteral("pads/ch2/cc7")), QStringLiteral("ch_2_tempo"));
		bindings.save();
	}
	snurra_dj dj;
	dj.resize(900, 600);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = QStringLiteral("tone:440");
	QVERIFY(dj.load(0, media));
	QVERIFY(dj.load(1, media));
	QVERIFY(dj.take_controllers());
	snurra_controller *controller = dj.findChild<snurra_controller *>();
	QVERIFY(controller);
	snurra_tile *a = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	snurra_tile *b = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"))->findChild<snurra_tile *>();
	QVERIFY(a && b);
	qint64 at = snurra_clock_us();
	auto send = [&](const QString &port, int channel, snurra_midi_event::kind_t kind, int number, int value) {
		snurra_midi_event made;
		made.port = port;
		made.channel = channel;
		made.kind = kind;
		made.number = number;
		made.value = value;
		made.at_us = (at += 2000000);
		controller->take(made);
	};
	send(QStringLiteral("Some Controller:MIDI 1"), 1, snurra_midi_event::cc, 7, 0);
	QCOMPARE(a->level(), 0);
	send(QStringLiteral("Some Controller:MIDI 1"), 1, snurra_midi_event::cc, 8, 127);
	QCOMPARE(dj.crossfader(), 1.0);
	send(QStringLiteral("Some Controller:MIDI 1"), 1, snurra_midi_event::cc, 16, 0);
	QVERIFY(a->state().eq.part_db(0) <= SNURRA_EQ_KILL);
	/* The tempo fader made the other way: at its top, the slowest. */
	send(QStringLiteral("Some Controller:MIDI 1"), 1, snurra_midi_event::cc, 9, 127);
	QCOMPARE(a->tempo(), float(1 - a->tempo_range()));
	const bool playing = b->playing();
	send(QStringLiteral("Some Controller:MIDI 1"), 2, snurra_midi_event::note_on, 0x3b, 127);
	QTRY_COMPARE_WITH_TIMEOUT(b->playing(), !playing, 2000);
	/* Key lock, pressed and released: turned over once. */
	const bool locked = a->key_lock();
	send(QStringLiteral("Some Controller:MIDI 1"), 1, snurra_midi_event::note_on, 0x40, 127);
	send(QStringLiteral("Some Controller:MIDI 1"), 1, snurra_midi_event::note_off, 0x40, 0);
	QCOMPARE(a->key_lock(), !locked);
	/* Its record button: on at a press, off at the next. */
	{
		QTemporaryDir recordings;
		recording_into folder(recordings.path());
		snurra_record_button *record = dj.findChild<snurra_record_button *>();
		QVERIFY(record);
		for (bool on : { true, false }) {
			send(QStringLiteral("Some Controller:MIDI 1"), 1, snurra_midi_event::note_on, 0x50, 127);
			send(QStringLiteral("Some Controller:MIDI 1"), 1, snurra_midi_event::note_off, 0x50, 0);
			QCOMPARE(record->isChecked(), on);
			QTest::qWait(60);
		}
		QCOMPARE(QDir(recordings.path()).entryList({ QStringLiteral("*.flac") }).size(), 1);
	}
	/* The port learned for moves what it was learned to, not the import's. */
	const int level = b->level();
	send(QStringLiteral("pads"), 2, snurra_midi_event::cc, 7, 0);
	QCOMPARE(b->level(), level);
	send(QStringLiteral("elsewhere"), 2, snurra_midi_event::cc, 7, 0);
	QCOMPARE(b->level(), 0);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The rest of a DJ controller's plain controls (2026-12-10), each on the
 * screen before and out of a controller's reach: a channel's gain, its
 * EQ's kills, the loop, the jumps of bars, a bend held, the master's
 * level. Bound by a Mixxx mapping's names; the knobs on the screen named
 * so that they can be learned.
 */
void embed_test::a_mappings_mixer_and_transport_reach_the_decks() {
#ifdef CONFIG_SNURRA_DJ
	auto control = [](const char *group, const char *key, int status, int number) {
		return QStringLiteral("<control><group>%1</group><key>%2</key><status>%3</status><midino>%4</midino></control>")
		        .arg(QLatin1String(group), QLatin1String(key)).arg(status).arg(number);
	};
	const QString mapping = QStringLiteral("<MixxxControllerPreset schemaVersion=\"1\"><controller id=\"T\"><controls>")
	                        + control("[Channel1]", "pregain", 0xB0, 10) + control("[Master]", "volume", 0xB0, 11)
	                        + control("[Channel1]", "filterLowKill", 0x90, 20) + control("[Channel1]", "reloop_exit", 0x90, 21)
	                        + control("[Channel1]", "beatjump_16_forward", 0x90, 22) + control("[Channel1]", "rate_temp_up", 0x90, 23)
	                        + control("[Channel1]", "beatloop_4_toggle", 0x90, 24) + control("[Channel1]", "beatloop_3_toggle", 0x90, 25)
	                        + control("[Channel1]", "loop_halve", 0x90, 26) + control("[Channel1]", "loop_in", 0x90, 27)
	                        + control("[Channel1]", "loop_out", 0x90, 28) + control("[Channel1]", "beatjump_size_double", 0x90, 29)
	                        + control("[Channel1]", "beatjump_1_backward", 0x90, 30) + control("[Channel1]", "slip_enabled", 0x90, 31)
	                        + control("[Channel1]", "beats_set_double", 0x90, 32)
	                        + QStringLiteral("</controls></controller></MixxxControllerPreset>");
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers")); });
	{
		snurra_bindings bindings;
		QStringList skipped;
		QCOMPARE(bindings.import_mixxx(mapping.toUtf8(), &skipped), 14);
		QCOMPARE(skipped.size(), 1);   /* a loop of a length no power of two */
		bindings.save();
	}
	QTemporaryDir dir;
	snurra_media media;
	media.path = dir.filePath(QStringLiteral("tune.wav"));
	{
		QFile file(media.path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(60 * 48000));
	}
	snurra_dj dj;
	dj.resize(1400, 900);
	dj.show();
	QVERIFY(dj.load(0, media));
	QVERIFY(dj.take_controllers());
	snurra_controller *controller = dj.findChild<snurra_controller *>();
	snurra_tile *a = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(controller && a);
	QTRY_VERIFY_WITH_TIMEOUT(a->deck()->opened() && a->deck()->length() == 60 * 48000, 5000);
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
	send(snurra_midi_event::cc, 10, 127);
	QCOMPARE(a->gain_db(), 12.0f);
	send(snurra_midi_event::cc, 10, 64);
	QCOMPARE(a->gain_db(), 0.0f);
	/* A kill, and back, its knob where it was all the while. */
	a->set_eq(-6, 0, 0);
	send(snurra_midi_event::note_on, 20, 127);
	send(snurra_midi_event::note_off, 20, 0);
	QVERIFY(a->state().eq.killed(0) && !a->state().eq.killed(1));
	QCOMPARE(a->state().eq.level(0), SNURRA_EQ_KILL);
	QCOMPARE(a->state().eq.part_db(0), -6.0f);
	send(snurra_midi_event::note_on, 20, 127);
	QVERIFY(!a->state().eq.killed(0));
	QCOMPARE(a->state().eq.level(0), -6.0f);
	a->set_eq(0, 0, 0);
	/* The jump is the tile's own step, 10 s where no beat is known. */
	const int64_t from = a->frame_now();
	send(snurra_midi_event::note_on, 22, 127);
	QTRY_VERIFY_WITH_TIMEOUT(std::abs(a->frame_now() - from - 10 * 48000) < 480, 2000);
	a->set_playing(true);
	send(snurra_midi_event::note_on, 21, 127);
	QVERIFY(a->looping());
	send(snurra_midi_event::note_off, 21, 0);
	QVERIFY(a->looping());
	send(snurra_midi_event::note_on, 21, 127);
	QVERIFY(!a->looping());
	/* A pad of 4 beats: with no beat known, a quarter of the jump's 10 s;
	 * halved; the pad again, back to its size; again, off. */
	send(snurra_midi_event::note_on, 24, 127);
	QVERIFY(a->looping());
	QCOMPARE(a->loop_size(), 2);
	QCOMPARE(a->loop_to() - a->loop_from(), int64_t(120000));
	send(snurra_midi_event::note_on, 26, 127);
	QCOMPARE(a->loop_size(), 1);
	QCOMPARE(a->loop_to() - a->loop_from(), int64_t(60000));
	send(snurra_midi_event::note_on, 24, 127);
	QVERIFY(a->looping());
	QCOMPARE(a->loop_to() - a->loop_from(), int64_t(120000));
	send(snurra_midi_event::note_on, 24, 127);
	QVERIFY(!a->looping());
	/* By hand: in, a moment, out -- from the in to where it was. */
	send(snurra_midi_event::note_on, 27, 127);
	const int64_t in = a->loop_in_frame();
	QVERIFY(in >= 0 && !a->looping());
	QTest::qWait(400);
	send(snurra_midi_event::note_on, 28, 127);
	QVERIFY(a->looping());
	QCOMPARE(a->loop_from(), in);
	QVERIFY2(a->loop_to() - in > 48000 / 4 && a->loop_to() - in < 48000, qPrintable(QString::number(a->loop_to() - in)));
	QCOMPARE(a->loop_in_frame(), int64_t(-1));
	send(snurra_midi_event::note_on, 21, 127);
	QVERIFY(!a->looping());
	/* The jump's size doubled; a jump of one beat back, whatever the
	 * size, once the deck's own reading has found its beat (it does in
	 * this tone, at some 88 BPM: the jump above went before it had). */
	send(snurra_midi_event::note_on, 29, 127);
	QCOMPARE(a->jump_size(), 5);
	QTRY_VERIFY_WITH_TIMEOUT(a->beats().valid(), 10000);
	const int64_t beat = std::llround(a->beats().period);
	const qint64 back_us = snurra_clock_us();
	const int64_t back_from = a->deck()->position_at(back_us);
	auto back_off = [&] {
		const qint64 now = snurra_clock_us();
		return a->deck()->position_at(now) - (back_from + snurra_us_to_frames(now - back_us, 48000) - beat);
	};
	send(snurra_midi_event::note_on, 30, 127);
	QTest::qWait(600);
	QVERIFY2(std::abs(back_off()) < 480, qPrintable(QStringLiteral("a beat back, %1 frames: %2 off").arg(beat).arg(back_off())));
	/* Its grid's BPM doubled by a mapping's beats_set_double. */
	send(snurra_midi_event::note_on, 32, 127);
	QVERIFY(std::abs(a->beats().period - double(beat) / 2) < 1);
	send(snurra_midi_event::note_on, 31, 127);
	QVERIFY(a->slip());
	send(snurra_midi_event::note_on, 31, 127);
	QVERIFY(!a->slip());
	/* Held for half a second, the deck gains some 20 ms on the clock, and
	 * nothing more once let go. */
	QTest::qWait(300);
	auto ahead = [a](int64_t frame, qint64 us) {
		const qint64 now = snurra_clock_us();
		return double(a->deck()->position_at(now) - frame) / 48 - double(now - us) / 1000;
	};
	int64_t frame = a->deck()->position_at(at = snurra_clock_us());
	qint64 since = at;
	send(snurra_midi_event::note_on, 23, 127);
	QTest::qWait(500);
	send(snurra_midi_event::note_off, 23, 0);
	QTest::qWait(150);
	const double gained = ahead(frame, since);
	QTest::qWait(400);
	const double later = ahead(frame, since);
	qInfo("half a second's bend: %.1f ms ahead, then %.1f", gained, later);
	QVERIFY2(gained > 14 && gained < 30, qPrintable(QString::number(gained)));
	QVERIFY2(std::abs(later - gained) < 2, qPrintable(QString::number(later)));
	QCOMPARE(a->tempo(), 1.0f);
	/* The master's level, moved with its section closed and shown when it
	 * is opened. */
	send(snurra_midi_event::cc, 11, 0);
	QToolButton *toggle = dj.findChild<QToolButton *>(QStringLiteral("snurra-master-toggle"));
	toggle->click();
	snurra_mixer *mixer = dj.findChild<snurra_mixer *>(QStringLiteral("snurra-mixer"));
	QTRY_COMPARE_WITH_TIMEOUT(mixer->master().level->value(), 0, 2000);
	send(snurra_midi_event::cc, 11, 127);
	QTRY_COMPARE_WITH_TIMEOUT(mixer->master().level->value(), 100, 2000);

	/* Learned as any other: turned by hand where no mapping says. */
	QDial *gain = mixer->strip_of(0).gain;
	QTest::mousePress(gain, Qt::LeftButton, Qt::AltModifier, gain->rect().center());
	for (int value = 10; value <= 120; value += 10) {
		at = snurra_clock_us() - 2000000;   /* now, as send() counts on */
		send(snurra_midi_event::cc, 33, value);
		QTest::qWait(20);
	}
	QTest::mouseRelease(gain, Qt::LeftButton, Qt::AltModifier, gain->rect().center());
	QTest::qWait(50);
	send(snurra_midi_event::cc, 33, 0);
	QTRY_COMPARE_WITH_TIMEOUT(a->gain_db(), -12.0f, 2000);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * dj-box's surface cannot know that snurra started again while its USB
 * stayed up: asked by controller 127 on channel 3 as snurra finds its
 * port, it says every fader and knob again (agreed with dj-box,
 * 2026-12-25). Another controller is not asked.
 */
void embed_test::a_dj_box_surface_is_asked_for_its_positions() {
#ifdef CONFIG_SNURRA_DJ
	auto open = [](const char *name, snd_seq_t **seq, int *port) {
		if (snd_seq_open(seq, "default", SND_SEQ_OPEN_DUPLEX, SND_SEQ_NONBLOCK) < 0) return false;
		snd_seq_set_client_name(*seq, name);
		/* Exported, as the board's and the virtual surface's are: snurra
		 * finds it by itself. */
		*port = snd_seq_create_simple_port(*seq, "surface",
		                                   SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_SUBS_READ | SND_SEQ_PORT_CAP_WRITE
		                                           | SND_SEQ_PORT_CAP_SUBS_WRITE,
		                                   SND_SEQ_PORT_TYPE_MIDI_GENERIC);
		return *port >= 0;
	};
	snd_seq_t *surface = nullptr, *other = nullptr;
	int surface_port = -1, other_port = -1;
	if (!open("dj-box surface (test)", &surface, &surface_port)) QSKIP("no ALSA sequencer");
	auto close_surface = qScopeGuard([surface] { snd_seq_close(surface); });
	QVERIFY(open("snurra test other controller", &other, &other_port));
	auto close_other = qScopeGuard([other] { snd_seq_close(other); });
	/* This process's asking alone: a snurra somebody has running finds the
	 * port too, and asks it as it should. */
	auto asked = [](snd_seq_t *seq) {
		int found = 0;
		snd_seq_event_t *event = nullptr;
		snd_seq_client_info_t *from;
		snd_seq_client_info_alloca(&from);
		while (snd_seq_event_input(seq, &event) >= 0 && event) {
			if (event->type != SND_SEQ_EVENT_CONTROLLER || event->data.control.channel != 2 || event->data.control.param != 127) continue;
			if (snd_seq_get_any_client_info(seq, event->source.client, from) >= 0 && snd_seq_client_info_get_pid(from) == getpid()) ++found;
		}
		return found;
	};
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
	snurra_dj dj;
	QVERIFY(dj.take_controllers());
	int surface_asked = 0;
	QTRY_VERIFY_WITH_TIMEOUT((surface_asked += asked(surface)) == 1, 3000);
	QTest::qWait(200);
	QCOMPARE(surface_asked + asked(surface), 1);
	QCOMPARE(asked(other), 0);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * snurra's own binding lines from a file (dj-box's surface, 2026-12-25):
 * what a Mixxx mapping cannot name -- a platter's touch, a stem's key,
 * the steps a turn of a platter is -- taken on top of what was learned,
 * lights among them, and what is not a line said. A platter of 4096
 * steps a turn moves the record one turn's 1.8 s for one turn, where the
 * count for every wheel (128) would move it 32 turns; and the slip, cue
 * and sync lights show their states.
 */
void embed_test::a_bindings_file_says_what_a_mapping_cannot() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers")); });
	const QStringList written{
		QStringLiteral("# dj-box's surface, the left deck"),
		QStringLiteral("*/ch1/note127 -> ch_1_jog_touch (button)"),
		QStringLiteral("*/ch1/cc96 -> ch_1_jog (relative, 4096)   # its platter"),
		QStringLiteral("*/ch1/note11 -> ch_1_stem_4 (button)"),
		QStringLiteral(""),
		QStringLiteral("ch_1_slip -> ch1/note10 127 0 0.5 1"),
		QStringLiteral("ch_1_cue -> ch1/note30 127 0 0.5 1"),
		QStringLiteral("ch_1_sync -> ch1/note23 127 0 0.5 1"),
		QStringLiteral("*/ch1/note29 -> ch_1_play (button, 64)"),
		QStringLiteral("ch_1_play on note 29"),
	};
	{
		snurra_bindings bindings;
		bindings.bind(QStringLiteral("pads:0/ch1/cc7"), QStringLiteral("ch_1_level"), snurra_control_kind::absolute);
		QStringList skipped;
		QCOMPARE(bindings.import_lines(written, &skipped), 6);
		QCOMPARE(skipped.size(), 2);
		QVERIFY2(skipped.at(0).contains(QLatin1String("only a relative control")), qPrintable(skipped.join(QLatin1Char('|'))));
		QVERIFY2(skipped.at(1).contains(QLatin1String("neither")), qPrintable(skipped.join(QLatin1Char('|'))));
		/* What was learned stays; the count goes into its line and back. */
		QCOMPARE(bindings.control_for(QStringLiteral("pads:0/ch1/cc7")), QStringLiteral("ch_1_level"));
		QVERIFY2(bindings.lines().contains(QStringLiteral("*/ch1/cc96 -> ch_1_jog (relative, 4096)")), qPrintable(bindings.lines().join(QLatin1Char('|'))));
		QCOMPARE(bindings.lights().size(), 3);
		bindings.save();
		snurra_bindings kept;
		kept.load();
		int turn = 0;
		snurra_control_kind kind = snurra_control_kind::absolute;
		QCOMPARE(kept.control_for(QStringLiteral("surface:0/ch1/cc96"), &kind, nullptr, &turn), QStringLiteral("ch_1_jog"));
		QCOMPARE(kind, snurra_control_kind::relative);
		QCOMPARE(turn, 4096);
		QCOMPARE(kept.control_for(QStringLiteral("surface:0/ch1/note127")), QStringLiteral("ch_1_jog_touch"));
		QCOMPARE(kept.control_for(QStringLiteral("surface:0/ch1/note11")), QStringLiteral("ch_1_stem_4"));
		QCOMPARE(kept.lights().size(), 3);
		/* Nothing a binding: nothing taken. */
		QCOMPARE(kept.import_lines({ QStringLiteral("hello"), QStringLiteral("# only words") }), -1);
	}
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));

	snd_seq_t *surface = nullptr;
	if (snd_seq_open(&surface, "default", SND_SEQ_OPEN_DUPLEX, SND_SEQ_NONBLOCK) < 0) QSKIP("no ALSA sequencer");
	auto close_surface = qScopeGuard([surface] { snd_seq_close(surface); });
	snd_seq_set_client_name(surface, "snurra test bindings file");
	const int port = snd_seq_create_simple_port(surface, "deck", SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_NO_EXPORT,
	                                            SND_SEQ_PORT_TYPE_MIDI_GENERIC);
	QVERIFY(port >= 0);
	auto send = [surface, port](bool note, int number, int value) {
		snd_seq_event_t event;
		snd_seq_ev_clear(&event);
		snd_seq_ev_set_source(&event, port);
		snd_seq_ev_set_subs(&event);
		snd_seq_ev_set_direct(&event);
		if (note) snd_seq_ev_set_noteon(&event, 0, number, value);
		else snd_seq_ev_set_controller(&event, 0, number, value);
		snd_seq_event_output_direct(surface, &event);
	};
	QMap<int, int> lit;   /* by note on channel 1, the last velocity sent */
	auto read_lights = [surface, &lit] {
		snd_seq_event_t *event = nullptr;
		while (snd_seq_event_input(surface, &event) >= 0 && event)
			if (event->type == SND_SEQ_EVENT_NOTEON && event->data.note.channel == 0) lit[event->data.note.note] = event->data.note.velocity;
	};
	auto light = [&](int note) {
		read_lights();
		return lit.value(note, -1);
	};

	QTemporaryDir dir;
	const QString tune = dir.filePath(QStringLiteral("platter.wav"));
	{
		QFile file(tune);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(8 * 48000, [](int i) { return (i / 2400) % 2 ? 12000 : 0; }));
	}
	const QString lines = dir.filePath(QStringLiteral("surface.bindings"));
	{
		QFile file(lines);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(written.join(QLatin1Char('\n')).toUtf8());
	}
	snurra_dj dj;
	dj.resize(1200, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	for (int deck = 0; deck < 2; ++deck) {
		snurra_media media;
		media.path = tune;
		QVERIFY(dj.load(deck, media));
	}
	QVERIFY(dj.take_controllers());
	QCOMPARE(dj.import_bindings(lines), 6);
	QMessageBox *said = dj.findChild<QMessageBox *>(QStringLiteral("snurra-bindings-said"));
	QVERIFY2(said && said->text().contains(QLatin1String("6")) && said->detailedText().contains(QLatin1String("note 29")), said ? qPrintable(said->detailedText()) : "nothing said");
	delete said;
	snurra_midi_in *in = dj.findChild<snurra_midi_in *>();
	QVERIFY(in);
	QVERIFY(snd_seq_connect_to(surface, port, in->client(), in->port()) >= 0);
	snurra_tile *a = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	snurra_tile *b = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"))->findChild<snurra_tile *>();
	QVERIFY(a && b);
	snurra_deck *sound = a->deck();
	QTRY_VERIFY_WITH_TIMEOUT(sound->opened() && b->deck()->opened(), 5000);
	const int rate = sound->rate();
	auto at = [sound, rate] { return double(sound->position_at(snurra_clock_us())) / rate; };

	/* One turn of the platter, paused, untouched: 4096 steps, 16 a
	 * message, the record 1.8 s on -- not 32 turns' worth to its end. */
	a->set_playing(false);
	QTest::qWait(200);
	const double before = at();
	for (int i = 0; i < 4096 / 16; ++i) send(false, 96, 16);
	QTest::qWait(600);
	QVERIFY2(std::abs(at() - before - 1.8) < 0.1, qPrintable(QStringLiteral("from %1 to %2").arg(before).arg(at())));

	/* The lights: heard from now, so sent. Slip off, then on. */
	QTRY_COMPARE_WITH_TIMEOUT(light(10), 0, 2000);
	a->set_slip(true);
	QTRY_COMPARE_WITH_TIMEOUT(light(10), 127, 2000);
	a->set_slip(false);
	QTRY_COMPARE_WITH_TIMEOUT(light(10), 0, 2000);
	/* The cue: lit paused on it, dark played away from it. */
	a->cue();
	QTRY_COMPARE_WITH_TIMEOUT(light(30), 127, 2000);
	a->set_playing(true);
	QTRY_COMPARE_WITH_TIMEOUT(light(30), 0, 2000);
	a->set_playing(false);
	/* Sync: lit while A's beat goes as B's, dark when its tempo moves. */
	a->set_grid_by_hand(0, 0.5);
	b->set_grid_by_hand(0.1, 0.5);
	a->set_tempo(1);
	b->set_tempo(1);
	QTRY_COMPARE_WITH_TIMEOUT(light(23), 127, 2000);
	a->set_tempo(1.04f);
	QTRY_COMPARE_WITH_TIMEOUT(light(23), 0, 2000);
	b->set_tempo(1.04f);
	QTRY_COMPARE_WITH_TIMEOUT(light(23), 127, 2000);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The surface's mixer and deck buttons that had no control (dj-box,
 * 2026-12-25): a deck out of the crossfader's reach and back, its tempo
 * range stepped, its effect chosen by the encoder, the browser's push
 * loading a tune and its back leaving a folder, the view's next section,
 * the microphone's level and on -- and the Mixxx names for them taken
 * from a mapping.
 */
void embed_test::a_surfaces_mixer_and_deck_buttons_reach_snurra() {
#ifdef CONFIG_SNURRA_DJ
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	settings.remove(QStringLiteral("controllers"));
	settings.remove(QStringLiteral("decks/A/crossfader"));
	QTemporaryDir dir;
	settings.setValue(QStringLiteral("input/from"), QStringLiteral("file:") + dir.filePath(QStringLiteral("music/top.wav")));
	auto clean = qScopeGuard([] {
		QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
		for (const char *key : { "controllers", "decks/A/crossfader", "input" }) settings.remove(QLatin1String(key));
	});
	QVERIFY(QDir(dir.path()).mkpath(QStringLiteral("music/sub")));
	for (const char *name : { "music/top.wav", "music/sub/deep.wav" }) {
		QFile file(dir.filePath(QLatin1String(name)));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(10 * 48000));
	}
	/* The Mixxx names first: what dj-box's mapping says of them. */
	const QByteArray mapping = R"(<MixxxControllerPreset schemaVersion="1"><controller id="T"><controls>
<control><group>[Channel1]</group><key>reverse</key><status>0x90</status><midino>4</midino></control>
<control><group>[Library]</group><key>GoToItem</key><status>0x92</status><midino>0</midino></control>
<control><group>[Library]</group><key>MoveFocusBackward</key><status>0x92</status><midino>1</midino></control>
<control><group>[Master]</group><key>headMix</key><status>0xB2</status><midino>8</midino></control>
<control><group>[Master]</group><key>headVolume</key><status>0xB2</status><midino>11</midino></control>
<control><group>[Microphone]</group><key>pregain</key><status>0xB2</status><midino>14</midino></control>
<control><group>[Microphone]</group><key>talkover</key><status>0x92</status><midino>10</midino></control>
<control><group>[EffectRack1_EffectUnit1]</group><key>mix</key><status>0xB2</status><midino>17</midino></control>
</controls><outputs>
<output><group>[Channel1]</group><key>cue_indicator</key><status>0x90</status><midino>30</midino><minimum>0.5</minimum></output>
<output><group>[Channel1]</group><key>sync_enabled</key><status>0x90</status><midino>23</midino><minimum>0.5</minimum></output>
<output><group>[Channel1]</group><key>slip_enabled</key><status>0x90</status><midino>10</midino><minimum>0.5</minimum></output>
<output><group>[Microphone]</group><key>talkover</key><status>0x92</status><midino>10</midino><minimum>0.5</minimum></output>
</outputs></controller></MixxxControllerPreset>)";
	{
		snurra_bindings bindings;
		QStringList skipped;
		QCOMPARE(bindings.import_mixxx(mapping, &skipped), 8);
		QVERIFY2(skipped.isEmpty(), qPrintable(skipped.join(QLatin1Char('|'))));
		QCOMPARE(bindings.lights().size(), 4);
		QCOMPARE(bindings.control_for(QStringLiteral("x/ch1/note4")), QStringLiteral("ch_1_fx_reverse"));
		QCOMPARE(bindings.control_for(QStringLiteral("x/ch3/note0")), QStringLiteral("browse_open"));
		QCOMPARE(bindings.control_for(QStringLiteral("x/ch3/note1")), QStringLiteral("browse_back"));
		QCOMPARE(bindings.control_for(QStringLiteral("x/ch3/cc8")), QStringLiteral("phones_mix"));
		QCOMPARE(bindings.control_for(QStringLiteral("x/ch3/cc11")), QStringLiteral("phones_level"));
		QCOMPARE(bindings.control_for(QStringLiteral("x/ch3/cc14")), QStringLiteral("input_gain"));
		QCOMPARE(bindings.control_for(QStringLiteral("x/ch3/note10")), QStringLiteral("input_on"));
		QCOMPARE(bindings.control_for(QStringLiteral("x/ch3/cc17")), QStringLiteral("ch_1_fx_amount"));
		QStringList more;
		QCOMPARE(bindings.import_lines({ QStringLiteral("*/ch1/note8 -> ch_1_crossfader_assign (button)"), QStringLiteral("*/ch1/note1 -> ch_1_tempo_range (button)"),
		                                 QStringLiteral("*/ch3/cc65 -> ch_1_fx_select (relative)"), QStringLiteral("*/ch3/note2 -> view (button)"),
		                                 QStringLiteral("*/ch3/cc15 -> input_level (absolute)") },
		                               &more),
		         5);
		QVERIFY(more.isEmpty());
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
	snurra_tile *a = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(controller && a);
	qint64 now = snurra_clock_us();
	auto send = [&](int channel, snurra_midi_event::kind_t kind, int number, int value) {
		snurra_midi_event made;
		made.port = QStringLiteral("surface");
		made.channel = channel;
		made.kind = kind;
		made.number = number;
		made.value = value;
		made.at_us = (now += 2000000);
		controller->take(made);
	};
	auto press = [&](int channel, int number) {
		send(channel, snurra_midi_event::note_on, number, 127);
		send(channel, snurra_midi_event::note_off, number, 0);
	};

	/* Out of the crossfader's reach, and back to following the default. */
	press(1, 8);
	QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("decks/A/crossfader")).toString(), QStringLiteral("thru"));
	press(1, 8);
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("decks/A/crossfader")));
	/* The tempo's reach: +-16 %, then 50, then round to 6. */
	QCOMPARE(a->tempo_range(), 0.16);
	press(1, 1);
	QCOMPARE(a->tempo_range(), 0.5);
	press(1, 1);
	QCOMPARE(a->tempo_range(), 0.06);
	/* The effect chosen by the encoder, a step each way. */
	QComboBox *choice = nullptr;
	for (QComboBox *box : dj.findChildren<QComboBox *>())
		if (box->property("snurra_control").toString() == QLatin1String("ch_1_fx_select")) choice = box;
	QVERIFY2(choice && choice->count() > 2, "no effect to choose on deck A");
	const int was = choice->currentIndex();
	send(3, snurra_midi_event::cc, 65, 1);
	QCOMPARE(choice->currentIndex(), (was + 1) % choice->count());
	send(3, snurra_midi_event::cc, 65, 127);
	QCOMPARE(choice->currentIndex(), was);
	/* The browser's push loads the tune chosen on the free deck; its back
	 * leaves the folder entered. */
	snurra_library *browser = dj.findChild<snurra_library *>();
	QVERIFY(browser);
	browser->set_view(snurra_library::list_view);
	browser->set_folder(dir.filePath(QStringLiteral("music")));
	QTRY_VERIFY_WITH_TIMEOUT(!browser->loading() && browser->shown().size() == 2, 5000);
	browser->choose_row(int(browser->shown().indexOf(dir.filePath(QStringLiteral("music/top.wav")))));
	press(3, 0);
	QTRY_VERIFY_WITH_TIMEOUT(dj.loaded(1).contains(QLatin1String("top")), 3000);
	browser->set_view(snurra_library::folder_view);
	browser->enter_folder(QStringLiteral("sub"));
	QCOMPARE(browser->open_folder(), QStringLiteral("sub"));
	press(3, 1);
	QCOMPARE(browser->open_folder(), QString());
	/* The microphone: its level by the knob, and heard by its button --
	 * opened first, as it was not. */
	snurra_input_panel *input = dj.findChild<snurra_input_panel *>();
	QDial *level = input ? input->findChild<QDial *>(QStringLiteral("snurra-input-level")) : nullptr;
	QVERIFY(level);
	send(3, snurra_midi_event::cc, 15, 0);
	QCOMPARE(level->value(), 0);
	send(3, snurra_midi_event::cc, 15, 127);
	QCOMPARE(level->value(), 100);
	QVERIFY(!input->heard());
	press(3, 10);
	QVERIFY(input->listening());
	QVERIFY(input->heard());
	press(3, 10);
	QVERIFY(!input->heard());
	input->set_listening(false);
	/* A layer is the board's (project.md #surface-bindings): shift held,
	 * a pad sends a note of its own, learned as any button -- the shift's
	 * press before it no part of the learn. */
	QWidget *play = nullptr;
	for (QWidget *one : dj.findChildren<QWidget *>())
		if (one->property("snurra_control").toString() == QLatin1String("ch_1_play") && one->isVisible()) play = one;
	QVERIFY(play);
	auto live = [&](snurra_midi_event::kind_t kind, int number, int value) {
		now = snurra_clock_us();
		snurra_midi_event made;
		made.port = QStringLiteral("surface");
		made.kind = kind;
		made.number = number;
		made.value = value;
		made.at_us = now;
		controller->take(made);
	};
	live(snurra_midi_event::note_on, 24, 127);   /* shift, held */
	QTest::qWait(100);
	QTest::mousePress(play, Qt::LeftButton, Qt::AltModifier, play->rect().center());
	live(snurra_midi_event::note_on, 89, 127);   /* pad 8 shifted */
	live(snurra_midi_event::note_off, 89, 0);
	QTest::qWait(50);
	QTest::mouseRelease(play, Qt::LeftButton, Qt::AltModifier, play->rect().center());
	live(snurra_midi_event::note_off, 24, 0);
	{
		snurra_bindings kept;
		kept.load();
		QVERIFY2(kept.control_for(QStringLiteral("surface/ch1/note89")) == QLatin1String("ch_1_play") && kept.control_for(QStringLiteral("surface/ch1/note24")).isEmpty(),
		         qPrintable(kept.lines().join(QLatin1Char('|'))));
	}
	now += 4000000;
	/* The view's next section, in a layout of them. */
	dj.set_layout(QStringLiteral("phone"));
	QTRY_COMPARE_WITH_TIMEOUT(dj.layout_name(), QStringLiteral("phone"), 1000);
	auto shown_section = [&dj] {
		for (QToolButton *one : dj.findChildren<QToolButton *>())
			if (one->property("snurra_section").isValid() && one->isChecked()) return one->property("snurra_section").toString();
		return QString();
	};
	const QString first = shown_section();
	QVERIFY(!first.isEmpty());
	press(3, 2);
	QTRY_VERIFY_WITH_TIMEOUT(!shown_section().isEmpty() && shown_section() != first, 1000);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The room in the headphones (a DJ mixer's cue mix, cue level and master
 * cue; dj-box's knobs, 2026-12-25): deck A at 440 Hz plugged in with its
 * fader down, the room hearing deck B's 1320 Hz. The mix at its left the
 * plug alone, at its right the room alone; the master cue the room whole
 * beside the plug; the level all the way down, nothing.
 */
void embed_test::the_headphones_hear_the_room_by_the_cue_mix() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir captures;
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers")); });
	{
		snurra_bindings bindings;
		QCOMPARE(bindings.import_lines({ QStringLiteral("*/ch3/cc8 -> phones_mix (absolute)"), QStringLiteral("*/ch3/cc11 -> phones_level (absolute)"),
		                                 QStringLiteral("*/ch3/note11 -> phones_master (button)") }),
		         3);
		bindings.save();
	}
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
	dj.set_crossfader(1);
	tile_of(0)->set_playing(true);
	tile_of(1)->set_playing(true);
	QVERIFY(dj.take_controllers());
	snurra_controller *controller = dj.findChild<snurra_controller *>();
	QVERIFY(controller);
	QCOMPARE(dj.add_listener(QStringLiteral("capture:") + captures.path()), 0);
	dj.plug(0, 0);
	qint64 now = snurra_clock_us();
	auto send = [&](snurra_midi_event::kind_t kind, int number, int value) {
		snurra_midi_event made;
		made.port = QStringLiteral("surface");
		made.channel = 3;
		made.kind = kind;
		made.number = number;
		made.value = value;
		made.at_us = (now += 2000000);
		controller->take(made);
	};
	const QString capture = QDir(captures.path()).filePath(QStringLiteral("%1.capture").arg(QCoreApplication::applicationPid()));
	/* The last quarter second heard: its loudness, and how much of it is
	 * at 440 Hz and at 1320 (a correlation with each). */
	auto heard = [&capture](double &at_440, double &at_1320, double &rms) {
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
		double sum = 0;
		auto power_at = [&left, span](double hz) {
			double re = 0, im = 0;
			for (size_t i = left.size() - span; i < left.size(); ++i) {
				re += left[i] * std::cos(2 * M_PI * hz * double(i) / 48000);
				im += left[i] * std::sin(2 * M_PI * hz * double(i) / 48000);
			}
			return 2 * std::hypot(re, im) / double(span);
		};
		for (size_t i = left.size() - span; i < left.size(); ++i) sum += double(left[i]) * left[i];
		rms = std::sqrt(sum / double(span));
		at_440 = power_at(440);
		at_1320 = power_at(1320);
		return true;
	};
	/* What is heard, again until it is so: a machine loaded enough to
	 * starve a sound's thread drops out a moment of either, and a moment
	 * of silence is no answer to whether the room is heard. */
	auto hears = [&](const char *what, bool plug, bool room) {
		QTest::qWait(700);
		double low = 0, high = 0, rms = 0;
		const bool so = QTest::qWaitFor(
		        [&] {
			        if (!heard(low, high, rms)) return false;
			        return (plug ? low > 0.1 : low < 0.02) && (room ? high > 0.1 : high < 0.02);
		        },
		        4000);
		qInfo("%s: 440 Hz at %.3f, 1320 Hz at %.3f, rms %.3f", what, low, high, rms);
		return so;
	};
	QVERIFY(hears("the plug alone, as it was", true, false));
	send(snurra_midi_event::cc, 8, 127);
	QVERIFY(hears("the mix at the room", false, true));
	send(snurra_midi_event::cc, 8, 64);
	QVERIFY(hears("the mix in the middle", true, true));
	send(snurra_midi_event::cc, 8, 0);
	QVERIFY(hears("the mix at the plug", true, false));
	send(snurra_midi_event::note_on, 11, 127);
	QVERIFY(hears("the master cue", true, true));
	send(snurra_midi_event::note_on, 11, 127);
	QVERIFY(hears("the master cue off", true, false));
	send(snurra_midi_event::cc, 11, 0);
	QVERIFY(hears("the level down", false, false));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A mapping's <outputs> (project.md sec 3f): the controller's play light
 * follows deck A -- on when it plays, off when it pauses -- sent back to
 * the controller it came from, once it has been heard from; a light snurra
 * has no state for is skipped, saying so.
 */
void embed_test::a_mappings_lights_show_the_deck_playing() {
#ifdef CONFIG_SNURRA_DJ
	snd_seq_t *controller_seq = nullptr;
	if (snd_seq_open(&controller_seq, "default", SND_SEQ_OPEN_DUPLEX, SND_SEQ_NONBLOCK) < 0) QSKIP("no ALSA sequencer");
	auto close_controller = qScopeGuard([controller_seq] { snd_seq_close(controller_seq); });
	snd_seq_set_client_name(controller_seq, "snurra test lights");
	/* A controller's port: it sends and it takes, as hardware does. Not
	 * exported, so snurra connects to it only as told. */
	const int pad = snd_seq_create_simple_port(controller_seq, "pad",
	                                           SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_NO_EXPORT,
	                                           SND_SEQ_PORT_TYPE_MIDI_GENERIC);
	QVERIFY(pad >= 0);
	const QByteArray mapping = R"(<?xml version="1.0" encoding="utf-8"?>
<MixxxControllerPreset schemaVersion="1" mixxxVersion="2.5.0">
 <controller id="Test">
  <controls>
   <control><group>[Channel1]</group><key>volume</key><status>0xB0</status><midino>0x07</midino></control>
  </controls>
  <outputs>
   <output><group>[Channel1]</group><key>play_indicator</key><status>0x90</status><midino>0x3B</midino><on>0x7F</on><off>0x01</off><minimum>0.5</minimum></output>
   <output><group>[Channel1]</group><key>keylock</key><status>0x90</status><midino>0x3C</midino><off>0xFF</off><minimum>0.5</minimum></output>
   <output><group>[Channel1]</group><key>vu_meter</key><status>0xB0</status><midino>0x20</midino><minimum>0.1</minimum></output>
   <output><group>[Channel1]</group><key>hotcue_3_enabled</key><status>0x90</status><midino>0x3D</midino><on>0x7F</on><off>0x00</off><minimum>0.5</minimum></output>
   <output><group>[Recording]</group><key>status</key><status>0x90</status><midino>0x3E</midino><on>0x7F</on><off>0x00</off><minimum>0.5</minimum></output>
  </outputs>
 </controller>
</MixxxControllerPreset>
)";
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers")); });
	{
		snurra_bindings bindings;
		QStringList skipped;
		QCOMPARE(bindings.import_mixxx(mapping, &skipped), 1);
		QCOMPARE(skipped, QStringList{ QStringLiteral("[Channel1] vu_meter: a light snurra has no state for") });
		QCOMPARE(bindings.lights().size(), 4);
		bindings.save();
	}
	snurra_dj dj;
	dj.resize(900, 600);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = QStringLiteral("tone:440");
	QVERIFY(dj.load(0, media));
	QVERIFY(dj.take_controllers());
	snurra_midi_in *in = dj.findChild<snurra_midi_in *>();
	QVERIFY(in);
	QVERIFY(snd_seq_connect_to(controller_seq, pad, in->client(), in->port()) >= 0);
	snurra_tile *a = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(a);
	/* The last velocity the pad was sent for note 0x3B, -1 for none; and
	 * for the key lock's 0x3C, whose off sends nothing. */
	int light = -1, lock = -1, hot = -1, recorded = -1;
	auto read_lights = [&] {
		snd_seq_event_t *event = nullptr;
		while (snd_seq_event_input(controller_seq, &event) >= 0 && event)
			if (event->type == SND_SEQ_EVENT_NOTEON && event->data.note.channel == 0) {
				if (event->data.note.note == 0x3b) light = event->data.note.velocity;
				if (event->data.note.note == 0x3c) lock = event->data.note.velocity;
				if (event->data.note.note == 0x3d) hot = event->data.note.velocity;
				if (event->data.note.note == 0x3e) recorded = event->data.note.velocity;
			}
		return light;
	};
	a->request_playing(false);
	QTest::qWait(300);
	QCOMPARE(read_lights(), -1);   /* not heard from yet: nothing sent */
	snd_seq_event_t moved;
	snd_seq_ev_clear(&moved);
	snd_seq_ev_set_source(&moved, pad);
	snd_seq_ev_set_subs(&moved);
	snd_seq_ev_set_direct(&moved);
	snd_seq_ev_set_controller(&moved, 0, 7, 100);
	snd_seq_event_output_direct(controller_seq, &moved);
	QTRY_COMPARE_WITH_TIMEOUT(read_lights(), 1, 2000);   /* heard from: off, as the mapping says off */
	a->request_playing(true);
	QTRY_COMPARE_WITH_TIMEOUT(read_lights(), 0x7f, 2000);
	a->request_playing(false);
	QTRY_COMPARE_WITH_TIMEOUT(read_lights(), 1, 2000);
	/* Key lock on by default (2026-11-25): its light shows it from the
	 * start, no press needed. */
	QTRY_COMPARE_WITH_TIMEOUT((read_lights(), lock), 0x7f, 2000);
	/* A hot cue's pad: dark while unset, lit once set, dark cleared. */
	a->clear_hot_cue(2);
	QTRY_COMPARE_WITH_TIMEOUT((read_lights(), hot), 0, 2000);
	a->hot_cue(2);
	QTRY_COMPARE_WITH_TIMEOUT((read_lights(), hot), 0x7f, 2000);
	a->clear_hot_cue(2);
	QTRY_COMPARE_WITH_TIMEOUT((read_lights(), hot), 0, 2000);
	/* And the record button's. */
	QTemporaryDir recordings;
	recording_into folder(recordings.path());
	QTRY_COMPARE_WITH_TIMEOUT((read_lights(), recorded), 0, 2000);
	dj.findChild<snurra_record_button *>()->click();
	QTRY_COMPARE_WITH_TIMEOUT((read_lights(), recorded), 0x7f, 2000);
	dj.findChild<snurra_record_button *>()->click();
	QTRY_COMPARE_WITH_TIMEOUT((read_lights(), recorded), 0, 2000);

	/* Another mapping from the window while it runs: its light, at once;
	 * what is no mapping changes nothing and says so. */
	QTemporaryDir dir;
	for (const auto &[name, bytes] : { std::pair{ "other.midi.xml", QByteArray(mapping).replace("0x3B", "0x44") }, { "page.xml", QByteArray("<html/>") } }) {
		QFile out(dir.filePath(QLatin1String(name)));
		QVERIFY(out.open(QIODevice::WriteOnly));
		out.write(bytes);
	}
	auto said = [&dj] {
		QMessageBox *box = dj.findChild<QMessageBox *>(QStringLiteral("snurra-mapping-said"));
		const QString text = box ? box->text() : QString();
		delete box;
		return text;
	};
	QCOMPARE(dj.import_mapping(dir.filePath(QStringLiteral("other.midi.xml"))), 1);
	QVERIFY2(said().contains(QLatin1String("1")), "nothing said");
	int other = -1;
	QTRY_VERIFY_WITH_TIMEOUT(
	        [&] {
		        snd_seq_event_t *event = nullptr;
		        while (snd_seq_event_input(controller_seq, &event) >= 0 && event)
			        if (event->type == SND_SEQ_EVENT_NOTEON && event->data.note.note == 0x44) other = event->data.note.velocity;
		        return other >= 0;
	        }(),
	        2000);
	QCOMPARE(dj.import_mapping(dir.filePath(QStringLiteral("page.xml"))), -1);
	QVERIFY(said().contains(QLatin1String("page.xml")));
	snurra_bindings kept;
	kept.load();
	QCOMPARE(kept.lights().size(), 4);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * An emergency player (project.md sec 3f): a window of its own, named
 * "emergency", and the deck view, both taking controllers. A binding
 * naming the player reaches only it -- `emergency:play` plays the window
 * and not deck A, `ch_1_play` deck A and not the window -- and a note
 * learned on the window's play button replaces what played it.
 */
/* A pad of a controller bound to the main sound pad: the siren sounds
 * from its note on to its note off, and its learned name is the pad's. */
void embed_test::a_controllers_pad_plays_a_sound_while_held() {
#ifdef CONFIG_SNURRA_DJ
	snd_seq_t *sender = nullptr;
	if (snd_seq_open(&sender, "default", SND_SEQ_OPEN_OUTPUT, 0) < 0) QSKIP("no ALSA sequencer");
	auto close_sender = qScopeGuard([sender] { snd_seq_close(sender); });
	snd_seq_set_client_name(sender, "snurra test sound pads");
	const int out = snd_seq_create_simple_port(sender, "pads", SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_NO_EXPORT,
	                                           SND_SEQ_PORT_TYPE_MIDI_GENERIC);
	QVERIFY(out >= 0);
	{
		QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
		settings.remove(QStringLiteral("controllers"));
		settings.remove(QStringLiteral("sounds"));
		settings.setValue(QStringLiteral("controllers/bindings"),
		                  QStringList{ QStringLiteral("snurra test sound pads:pads/ch1/note60 -> sound_pad_1 (button)") });
	}
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers")); });
	snurra_dj dj;
	dj.show();
	QVERIFY(dj.take_controllers());
	snurra_midi_in *in = dj.findChild<snurra_midi_in *>();
	QVERIFY(in);
	QVERIFY(snd_seq_connect_to(sender, out, in->client(), in->port()) >= 0);
	auto *sounds = dj.findChild<snurra_sound_fx_panel *>();
	QVERIFY(sounds);
	QCOMPARE(sounds->pad_button(0)->property("snurra_control").toString(), QStringLiteral("sound_pad_1"));
	auto send = [sender, out](bool on) {
		snd_seq_event_t event;
		snd_seq_ev_clear(&event);
		snd_seq_ev_set_source(&event, out);
		snd_seq_ev_set_subs(&event);
		snd_seq_ev_set_direct(&event);
		if (on) snd_seq_ev_set_noteon(&event, 0, 60, 100);
		else snd_seq_ev_set_noteoff(&event, 0, 60, 0);
		snd_seq_event_output_direct(sender, &event);
	};
	send(true);
	QTRY_VERIFY_WITH_TIMEOUT(sounds->maker() && sounds->maker()->sounding(0), 2000);
	QTest::qWait(300);
	QVERIFY(sounds->maker()->sounding(0));   /* held: still */
	send(false);
	QTRY_VERIFY_WITH_TIMEOUT(!sounds->maker()->sounding(0), 2000);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

void embed_test::each_player_takes_the_bindings_named_for_it() {
#ifdef CONFIG_SNURRA_DJ
	snd_seq_t *sender = nullptr;
	if (snd_seq_open(&sender, "default", SND_SEQ_OPEN_OUTPUT, 0) < 0) QSKIP("no ALSA sequencer");
	auto close_sender = qScopeGuard([sender] { snd_seq_close(sender); });
	snd_seq_set_client_name(sender, "snurra test buttons");
	const int out = snd_seq_create_simple_port(sender, "pads", SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_NO_EXPORT,
	                                           SND_SEQ_PORT_TYPE_MIDI_GENERIC);
	QVERIFY(out >= 0);
	const QString pads = QStringLiteral("snurra test buttons:pads/ch1/");
	{
		QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
		settings.remove(QStringLiteral("controllers"));
		settings.setValue(QStringLiteral("controllers/bindings"),
		                  QStringList{ pads + QStringLiteral("note50 -> emergency:play (button)"),
		                               pads + QStringLiteral("note51 -> ch_1_play (button)") });
	}
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers")); });

	snurra_node emergency;
	snurra_tile_state state;
	state.source = QStringLiteral("tone:330");
	state.duration_us = 60000000;
	state.controls = true;
	state.sampled_at_us = snurra_clock_us();
	snurra_tile *mix = emergency.add_tile(state);
	emergency.show();
	QVERIFY(emergency.take_controllers(QStringLiteral("emergency")));
	/* A second named window with a play of its own: not reached. */
	snurra_node backup;
	snurra_tile *other = backup.add_tile(state);
	backup.show();
	QVERIFY(backup.take_controllers(QStringLiteral("backup")));
	snurra_dj dj;
	dj.show();
	snurra_media media;
	media.path = QStringLiteral("tone:440");
	QVERIFY(dj.load(0, media));
	QVERIFY(dj.take_controllers());
	snurra_tile *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	for (snurra_midi_in *in : { emergency.findChild<snurra_midi_in *>(), backup.findChild<snurra_midi_in *>(), dj.findChild<snurra_midi_in *>() }) {
		QVERIFY(in);
		QVERIFY(snd_seq_connect_to(sender, out, in->client(), in->port()) >= 0);
	}
	auto note = [sender, out](int number) {
		snd_seq_event_t event;
		snd_seq_ev_clear(&event);
		snd_seq_ev_set_source(&event, out);
		snd_seq_ev_set_subs(&event);
		snd_seq_ev_set_direct(&event);
		snd_seq_ev_set_noteon(&event, 0, number, 100);
		snd_seq_event_output_direct(sender, &event);
		snd_seq_ev_set_noteoff(&event, 0, number, 0);
		snd_seq_event_output_direct(sender, &event);
		QTest::qWait(30);
	};
	note(50);
	QTRY_VERIFY_WITH_TIMEOUT(mix->playing(), 2000);
	QTest::qWait(100);
	QVERIFY(!deck->playing());
	QVERIFY(!other->playing());
	note(51);
	QTRY_VERIFY_WITH_TIMEOUT(deck->playing(), 2000);
	QVERIFY(mix->playing());
	note(50);
	QTRY_VERIFY_WITH_TIMEOUT(!mix->playing(), 2000);
	QVERIFY(deck->playing());

	/* Learned on the window's play button: note 52 plays it now. */
	QWidget *play = mix->play_button();
	QVERIFY(play);
	QCOMPARE(play->property("snurra_control").toString(), QStringLiteral("play"));
	/* Without Alt -- Ctrl+L, as where the window manager takes Alt. */
	QTest::keyClick(&emergency, Qt::Key_L, Qt::ControlModifier);
	QTest::mousePress(play, Qt::LeftButton, Qt::NoModifier, play->rect().center());
	note(52);
	QTest::mouseRelease(play, Qt::LeftButton, Qt::NoModifier, play->rect().center());
	QTest::keyClick(&emergency, Qt::Key_L, Qt::ControlModifier);
	QVERIFY(!mix->playing());
	snurra_bindings kept;
	kept.load();
	QCOMPARE(kept.control_for(pads + QStringLiteral("note52")), QStringLiteral("emergency:play"));
	QVERIFY(kept.control_for(pads + QStringLiteral("note50")).isEmpty());
	QCOMPARE(kept.control_for(pads + QStringLiteral("note51")), QStringLiteral("ch_1_play"));
	QTest::qWait(1100);   /* the window reads the bindings again at most each second */
	note(52);
	QTRY_VERIFY_WITH_TIMEOUT(mix->playing(), 2000);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The crossfader's curve (2026-12-11), a DJM's switch: smooth, equal power
 * and -3 dB a side in the middle, the default and written nowhere;
 * constant, both full in the middle; sharp, a side full until the last
 * tenth. A choice is kept and read again; "default" forgets it.
 */
void embed_test::the_crossfaders_curve_is_chosen_and_kept() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("mixer"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("mixer")); });
	auto mix_of = [](snurra_dj &dj, int deck) {
		QWidget *place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-%1").arg(QChar(QLatin1Char(char('a' + deck)))));
		return double(place->findChild<snurra_tile *>()->deck()->mix());
	};
	auto near = [](double a, double b) { return std::abs(a - b) < 1e-3; };
	{
		snurra_dj dj;
		for (int deck = 0; deck < 2; ++deck) {
			snurra_media media;
			media.path = QStringLiteral("tone:%1").arg(220 * (deck + 1));
			QVERIFY(dj.load(deck, media));
		}
		QVERIFY(dj.crossfader_curve().isEmpty());
		dj.set_crossfader(0);
		/* The default: a deck alone as loud in the middle as at its end. */
		QVERIFY(near(mix_of(dj, 0), 1) && near(mix_of(dj, 1), 1));
		dj.set_crossfader(0.5);
		QVERIFY(near(mix_of(dj, 0), 0.5) && near(mix_of(dj, 1), 1));
		QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("mixer/crossfader_curve")));
		dj.set_crossfader_curve(QStringLiteral("smooth"));
		QVERIFY(near(mix_of(dj, 0), std::cos(0.375 * M_PI)) && near(mix_of(dj, 1), std::cos(0.125 * M_PI)));
		dj.set_crossfader(0);
		QVERIFY(near(mix_of(dj, 0), std::sqrt(0.5)) && near(mix_of(dj, 1), std::sqrt(0.5)));
		dj.set_crossfader(0.5);
		dj.set_crossfader_curve(QStringLiteral("constant"));
		QVERIFY(near(mix_of(dj, 0), 0.5) && near(mix_of(dj, 1), 1));
		dj.set_crossfader(0);
		QVERIFY(near(mix_of(dj, 0), 1) && near(mix_of(dj, 1), 1));
		dj.set_crossfader_curve(QStringLiteral("sharp"));
		dj.set_crossfader(0.5);
		QVERIFY(near(mix_of(dj, 0), 1) && near(mix_of(dj, 1), 1));
		dj.set_crossfader(0.95);
		QVERIFY(near(mix_of(dj, 0), 0.5) && near(mix_of(dj, 1), 1));
		dj.set_crossfader(-1);
		QVERIFY(near(mix_of(dj, 0), 1) && near(mix_of(dj, 1), 0));
	}
	QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("mixer/crossfader_curve")).toString(), QStringLiteral("sharp"));
	snurra_dj again;
	QCOMPARE(again.crossfader_curve(), QStringLiteral("sharp"));
	again.set_crossfader_curve(QString());
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("mixer/crossfader_curve")));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The tempo's range (2026-12-11), a CDJ's 6, 10, 16 and WIDE: +-16 % by
 * default and written nowhere; chosen, kept and read by a deck made
 * later; chosen on one deck, every deck's at once. A tempo beyond a
 * narrower range stays as it was.
 */
void embed_test::the_tempos_range_is_chosen_and_kept() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks")); });
	auto tile_of = [](snurra_dj &dj, int deck) {
		return dj.findChild<QWidget *>(QStringLiteral("snurra-deck-%1").arg(QChar(QLatin1Char(char('a' + deck)))))->findChild<snurra_tile *>();
	};
	snurra_dj dj;
	for (int deck = 0; deck < 2; ++deck) {
		snurra_media media;
		media.path = QStringLiteral("tone:%1").arg(220 * (deck + 1));
		QVERIFY(dj.load(deck, media));
	}
	snurra_tile *a = tile_of(dj, 0), *b = tile_of(dj, 1);
	QCOMPARE(a->tempo_range(), 0.16);
	QSlider *slider = a->findChild<QSlider *>(QStringLiteral("snurra-tempo"));
	QCOMPARE(slider->maximum(), 160);
	a->set_tempo(1.1f);
	snurra_tile::choose_tempo_range(60);
	emit a->tempo_range_chosen(60);
	QCOMPARE(a->tempo_range(), 0.06);
	QCOMPARE(b->tempo_range(), 0.06);
	QCOMPARE(slider->maximum(), 60);
	QCOMPARE(slider->value(), 60);
	QCOMPARE(a->tempo(), 1.1f);
	QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("decks/tempo_range")).toInt(), 60);
	{
		snurra_dj again;
		snurra_media media;
		media.path = QStringLiteral("tone:330");
		QVERIFY(again.load(0, media));
		QCOMPARE(tile_of(again, 0)->tempo_range(), 0.06);
	}
	snurra_tile::choose_tempo_range(0);
	emit a->tempo_range_chosen(0);
	QCOMPARE(b->tempo_range(), 0.16);
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("decks/tempo_range")));
	/* Not one of the four, kept by hand: the default. */
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("decks/tempo_range"), 77);
	QCOMPARE(snurra_tile::chosen_tempo_range(), 0);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The channel's knob, a DJM's Sound Color FX (2026-12-11): the filter by
 * default and written nowhere; another chosen on the mixer is every
 * deck's at once, kept, said over the knob, and takes the knob where it
 * stands -- the filter let go -- either way from the middle, nothing at
 * the middle; the default again forgets it and gives the knob back to
 * the filter.
 */
void embed_test::the_channel_knob_plays_the_colour_chosen() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("mixer"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("mixer")); });
	auto tile_of = [](snurra_dj &dj, int deck) {
		return dj.findChild<QWidget *>(QStringLiteral("snurra-deck-%1").arg(QChar(QLatin1Char(char('a' + deck)))))->findChild<snurra_tile *>();
	};
	snurra_dj dj;
	for (int deck = 0; deck < 2; ++deck) {
		snurra_media media;
		media.path = QStringLiteral("tone:%1").arg(220 * (deck + 1));
		QVERIFY(dj.load(deck, media));
	}
	snurra_tile *a = tile_of(dj, 0), *b = tile_of(dj, 1);
	snurra_mixer *mixer = dj.findChild<snurra_mixer *>();
	QVERIFY(mixer);
	QCOMPARE(a->colour(), int(snurra_tile::colour_filter));
	QCOMPARE(mixer->strip_of(0).filter_name->text(), QStringLiteral("FILTER"));
	a->set_filter(0.5f);
	QCOMPARE(a->deck()->filter(), 0.5f);
	mixer->choose_colour(snurra_tile::colour_space);
	QCOMPARE(a->colour(), int(snurra_tile::colour_space));
	QCOMPARE(b->colour(), int(snurra_tile::colour_space));
	QCOMPARE(mixer->strip_of(1).filter_name->text(), QStringLiteral("SPACE"));
	QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("mixer/color_fx")).toString(), QStringLiteral("space"));
	QCOMPARE(a->deck()->filter(), 0.0f);
	snurra_fx &unit = a->deck()->fx(snurra_deck::COLOUR_UNIT);
	QVERIFY(unit.on());
	QCOMPARE(unit.kind(), snurra_fx::reverb_up);
	QCOMPARE(unit.amount(), 0.5f);
	a->set_filter(-0.25f);
	QCOMPARE(unit.kind(), snurra_fx::reverb_down);
	QCOMPARE(unit.amount(), 0.25f);
	a->set_filter(0.01f);
	QVERIFY(!unit.on());
	mixer->choose_colour(snurra_tile::colour_dub_echo);
	a->set_filter(-1);
	QCOMPARE(unit.kind(), snurra_fx::lpf_echo);
	QVERIFY(unit.on());
	mixer->choose_colour(-1);
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("mixer/color_fx")));
	QVERIFY(!unit.on());
	QCOMPARE(a->deck()->filter(), -1.0f);
	QCOMPARE(mixer->strip_of(0).filter_name->text(), QStringLiteral("FILTER"));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}
