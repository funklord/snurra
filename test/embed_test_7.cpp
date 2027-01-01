#include "embed_test.h"

/*
 * The KP3's sampler, on a drum pad: a deck's last beat, by its grid of a
 * beat every 24000 frames, sampled into the kick -- a beat long, from a
 * beat's start (the tune steps up every 2400 frames, ten to a beat, from
 * none on the beat), kept as a file of the program's own. The deck's
 * effects panel offers it in its sounds menu.
 */
void embed_test::a_drum_pad_samples_the_last_beat_a_deck_played() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	QFile file(dir.filePath(QStringLiteral("steps.wav")));
	QVERIFY(file.open(QIODevice::WriteOnly));
	file.write(make_wav_of(48000 * 30, [](int i) { return ((i % 24000) / 2400) * 3000; }));
	file.close();
	/* Its grid kept before it is loaded, so the analysis hands back this one
	 * (a grid set after waiting it out was undone when it finished later). */
	snurra_cache_beats(file.fileName(), -1, snurra_beat_grid{ 24000, 0, 10, 48000 });
	snurra_dj dj;
	dj.resize(1400, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = file.fileName();
	QVERIFY(dj.load(0, media));
	snurra_tile *tile = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(tile);
	QTRY_VERIFY_WITH_TIMEOUT(tile->deck()->length() > 0, 3000);
	QTRY_COMPARE_WITH_TIMEOUT(tile->beats().period, 24000.0, 10000);
	tile->set_playing(true);
	QTest::qWait(2000);
	snurra_fx_panel *panel = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_fx_panel *>();
	QVERIFY(panel && panel->sample);
	snurra_drum_sounds &all = snurra_drum_sounds::all();
	const QString before = all.path(snurra_fx::kick);
	panel->sample(snurra_fx::kick, 1);
	QTRY_VERIFY_WITH_TIMEOUT(all.path(snurra_fx::kick) != before && all.sound(snurra_fx::kick), 3000);
	QVERIFY(all.path(snurra_fx::kick).startsWith(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)));
	const std::shared_ptr<const snurra_sample> got = all.sound(snurra_fx::kick);
	QCOMPARE(got->rate, 48000);
	QCOMPARE(int(got->frames.size()), 24000 * 2);
	/* Every frame the beat's own, from its first. */
	for (int frame = 0; frame < 24000; ++frame) {
		const float due = float((frame / 2400) * 3000) / 32768.0f;
		const float heard = got->frames[size_t(2 * frame)];
		if (std::abs(heard - due) > 1e-3f) QFAIL(qPrintable(QStringLiteral("frame %1: %2, not %3").arg(frame).arg(double(heard)).arg(double(due))));
	}
	tile->set_playing(false);
	all.choose(snurra_fx::kick, QString());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The touch pad from a controller: a knob learned on the pad's upper half
 * is its "up", a button learned on it its touch; "across" bound by hand.
 * A way moved touches the pad there, the effect on, and lets go a moment
 * after the last move; with the touch held it stays until let go.
 */
/*
 * A deck's stems (project.md sec 3e): a track separated before -- its
 * stems kept in the cache, separate.h -- loaded on a deck opens them
 * beside it, a button each named as the file names them; a button and a
 * learned controller pad turn one off and on, the deck following, and a
 * track with none shows no row.
 */
/*
 * Separate on load (the holder, 2026-12-12: "auto-separate on load as an
 * option"): off, a track loaded is not separated; on, it is, in the
 * background -- no progress window -- and the deck has its stems when
 * Demucs is done. A stand-in Demucs, as above.
 */
void embed_test::a_track_is_separated_on_its_load_when_asked() {
#ifdef CONFIG_SNURRA_STEMS
#ifdef CONFIG_SNURRA_DJ
	const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
	if (ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	auto encode = [&](const QStringList &args) {
		QProcess one;
		one.start(ffmpeg, QStringList{ "-nostdin", "-hide_banner", "-loglevel", "error", "-y" } + args);
		return one.waitForFinished(30000) && one.exitCode() == 0;
	};
	const QString left_alone = dir.filePath(QStringLiteral("left.flac"));
	const QString separated = dir.filePath(QStringLiteral("loaded.flac"));
	for (const QString &file : { left_alone, separated }) QVERIFY(encode({ "-f", "lavfi", "-i", "sine=f=440:d=20", "-c:a", "flac", file }));
	QVERIFY(QDir(dir.path()).mkpath(QStringLiteral("made")));
	for (const char *name : { "drums", "bass", "other", "vocals" })
		QVERIFY(encode({ "-f", "lavfi", "-i", "sine=f=440:d=20,volume=0.25", "-c:a", "flac", dir.filePath(QStringLiteral("made/%1.flac").arg(QLatin1String(name))) }));
	const QString demucs = dir.filePath(QStringLiteral("demucs"));
	{
		QFile script(demucs);
		QVERIFY(script.open(QIODevice::WriteOnly));
		script.write(QStringLiteral("#!/bin/sh\n"
		                            "out=\n"
		                            "while [ $# -gt 0 ]; do case \"$1\" in -o) out=$2; shift ;; esac; shift; done\n"
		                            "[ -n \"$out\" ] || exit 3\n"
		                            "mkdir -p \"$out/htdemucs\" && cp '%1'/*.flac \"$out/htdemucs/\"\n")
		                     .arg(dir.filePath(QStringLiteral("made")))
		                     .toUtf8());
		script.close();
		QVERIFY(script.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));
	}
	qputenv("SNURRA_DEMUCS", demucs.toUtf8());
	auto unset = qScopeGuard([] {
		qunsetenv("SNURRA_DEMUCS");
		QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("stems/separate_on_load"));
	});

	snurra_dj dj;
	dj.resize(1400, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QVERIFY(!dj.separate_on_load());
	snurra_media media;
	media.path = left_alone;
	QVERIFY(dj.load(0, media));
	QTest::qWait(1500);
	QVERIFY2(snurra_separation::kept(left_alone).isEmpty(), "separated on its load with the option off");

	/* Chosen from the browser's right-click, where it is kept. */
	dj.set_separate_on_load(true);
	QVERIFY(dj.separate_on_load());
	QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("stems/separate_on_load")).toBool(), true);
	media.path = separated;
	QVERIFY(dj.load(1, media));
	snurra_tile *tile = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"))->findChild<snurra_tile *>();
	QVERIFY(tile);
	QVERIFY2(!dj.findChild<QProgressDialog *>(QStringLiteral("snurra-separate-progress")), "a progress window for a load");
	QTRY_VERIFY_WITH_TIMEOUT(!snurra_separation::kept(separated).isEmpty(), 20000);
	QTRY_COMPARE_WITH_TIMEOUT(tile->deck()->stem_count(), 4, 5000);
	QVERIFY(!dj.findChild<QProgressDialog *>(QStringLiteral("snurra-separate-progress")));
	/* Off again: the setting gone, not written false. */
	dj.set_separate_on_load(false);
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("stems/separate_on_load")));
	QFile::remove(snurra_separation::kept(separated));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
#else
	QSKIP("built without stems (CONFIG_SNURRA_STEMS)");
#endif
}

/*
 * Separated while it plays (sec 3e): the deck goes on where it is, and
 * has its stems -- the row shown, a stem turned off -- once Demucs is
 * done, with no load again. A stand-in Demucs in its layout, as
 * video_test's.
 */
void embed_test::a_deck_playing_a_track_has_its_stems_once_it_is_separated() {
#ifdef CONFIG_SNURRA_STEMS
#ifdef CONFIG_SNURRA_DJ
	const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
	if (ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	auto encode = [&](const QStringList &args) {
		QProcess one;
		one.start(ffmpeg, QStringList{ "-nostdin", "-hide_banner", "-loglevel", "error", "-y" } + args);
		return one.waitForFinished(30000) && one.exitCode() == 0;
	};
	const QString plain = dir.filePath(QStringLiteral("playing.flac"));
	QVERIFY(encode({ "-f", "lavfi", "-i", "sine=f=440:d=20", "-c:a", "flac", plain }));
	QVERIFY(QDir().mkpath(dir.filePath(QStringLiteral("made"))));
	const QStringList names{ "drums", "bass", "other", "vocals" };
	for (const QString &name : names)
		QVERIFY(encode({ "-f", "lavfi", "-i", "sine=f=440:d=20,volume=0.25", "-c:a", "flac", dir.filePath(QStringLiteral("made/%1.flac").arg(name)) }));
	const QString demucs = dir.filePath(QStringLiteral("demucs"));
	{
		QFile script(demucs);
		QVERIFY(script.open(QIODevice::WriteOnly));
		script.write(QStringLiteral("#!/bin/sh\n"
		                            "out=\n"
		                            "while [ $# -gt 0 ]; do case \"$1\" in -o) out=$2; shift ;; esac; shift; done\n"
		                            "[ -n \"$out\" ] || exit 3\n"
		                            "mkdir -p \"$out/htdemucs\" && cp '%1'/*.flac \"$out/htdemucs/\"\n")
		                     .arg(dir.filePath(QStringLiteral("made")))
		                     .toUtf8());
		script.close();
		QVERIFY(script.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));
	}
	qputenv("SNURRA_DEMUCS", demucs.toUtf8());
	auto unset = qScopeGuard([] { qunsetenv("SNURRA_DEMUCS"); });
	QVERIFY(snurra_separation::kept(plain).isEmpty());

	snurra_dj dj;
	dj.resize(1400, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = plain;
	QVERIFY(dj.load(0, media));
	snurra_tile *tile = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(tile);
	QTRY_VERIFY_WITH_TIMEOUT(tile->deck()->opened(), 5000);
	QCOMPARE(tile->deck()->stem_count(), 0);
	/* Where the stems will be, a button that makes them (the holder,
	 * 2026-12-14: "Still no idea how to control stems"). */
	QWidget *row = tile->findChild<QWidget *>(QStringLiteral("snurra-stems"));
	QToolButton *make = tile->findChild<QToolButton *>(QStringLiteral("snurra-make-stems"));
	QVERIFY(row && make);
	QTRY_VERIFY_WITH_TIMEOUT(make->isVisible(), 2000);
	QVERIFY(!row->isVisible());
	QCOMPARE(make->accessibleName(), QStringLiteral("Make stems"));
	tile->request_playing(true);
	QTRY_VERIFY_WITH_TIMEOUT(tile->deck()->position_at(snurra_clock_us()) > 0, 5000);

	make->click();
	QTRY_VERIFY_WITH_TIMEOUT(!snurra_separation::kept(plain).isEmpty(), 20000);
	/* The same deck, not a new one: it plays on from where it was. */
	QCOMPARE(dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>(), tile);
	QTRY_COMPARE_WITH_TIMEOUT(tile->deck()->stem_count(), 4, 5000);
	QVERIFY(tile->playing());
	QTRY_VERIFY_WITH_TIMEOUT(row->isVisible() && !make->isVisible(), 2000);
	QToolButton *drums = row->findChild<QToolButton *>(QStringLiteral("snurra-stem-1"));
	QVERIFY(drums && drums->isChecked() && drums->isVisible());
	drums->click();
	QCOMPARE(tile->deck()->stem_level(0), 0.0f);
	QFile::remove(snurra_separation::kept(plain));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
#else
	QSKIP("built without stems (CONFIG_SNURRA_STEMS)");
#endif
}

/*
 * A deck's waveform opened into its four stems (deck_waves.h): a row a
 * stem under its own, each stem's peaks read, its name, and its controls
 * working the deck -- heard or not, sent to the effects or not. Shut, no
 * more is read.
 */
void embed_test::a_decks_waveform_opens_into_its_stems() {
#if defined(CONFIG_SNURRA_STEMS) && defined(CONFIG_SNURRA_DJ)
	const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
	if (ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	QTemporaryDir dir;
	auto encode = [&](const QStringList &args) {
		QProcess one;
		one.start(ffmpeg, QStringList{ "-nostdin", "-hide_banner", "-loglevel", "error", "-y" } + args);
		return one.waitForFinished(30000) && one.exitCode() == 0;
	};
	const QString plain = dir.filePath(QStringLiteral("plain.flac"));
	QVERIFY(encode({ "-f", "lavfi", "-i", "sine=f=440:d=6", "-c:a", "flac", plain }));
	const QString kept = snurra_separation::kept_file(plain);
	QVERIFY(QDir().mkpath(QFileInfo(kept).path()));
	QStringList args{ "-i", plain };
	for (int k = 0; k < 4; ++k) args << "-f" << "lavfi" << "-i" << QStringLiteral("sine=f=%1:d=6").arg(220 * (k + 1));
	for (int k = 0; k < 5; ++k) args << "-map" << QString::number(k);
	const QStringList names{ "drums", "bass", "other", "vocals" };
	for (int k = 0; k < 4; ++k) args << QStringLiteral("-metadata:s:a:%1").arg(k + 1) << QStringLiteral("title=") + names[k];
	args << "-c:a" << "flac" << "-f" << "matroska" << kept;
	QVERIFY(encode(args));
	auto gone = qScopeGuard([kept] { QFile::remove(kept); });
	snurra_dj dj;
	dj.resize(1400, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = plain;
	QVERIFY(dj.load(0, media));
	snurra_tile *tile = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(tile);
	QTRY_VERIFY_WITH_TIMEOUT(tile->deck()->stem_count() == 4, 10000);
	auto *waves = dj.findChild<snurra_deck_waves *>();
	QVERIFY(waves && waves->isVisible());
	QVERIFY(waves->stem_row(0, 0).isEmpty());
	const int was = waves->maximumHeight();
	waves->set_stems_open(0, true);
	QVERIFY(waves->maximumHeight() > was);
	QTRY_VERIFY_WITH_TIMEOUT(waves->stem_peaks_read(0, 3) > 300, 10000);   /* 6 s, 100 a second */
	/* Its stems looked for once, not on each of the lanes' frames: that
	 * goes to the music's filesystem, where a mount stalled would stall
	 * the waveforms. Past kept()'s own while, which alone would not do. */
	const int looked = snurra_separation::looked();
	QTest::qWait(snurra_separation::KEPT_CHECKED_MS + 1000);
	QCOMPARE(snurra_separation::looked(), looked);
	for (int s = 0; s < 4; ++s) QVERIFY(!waves->stem_row(0, s).isEmpty());
	QVERIFY(waves->stem_row(0, 3).bottom() <= waves->stem_row(1, 0).top() || waves->stem_row(1, 0).isEmpty());
	/* Its controls: the bass off, the vocals sent. */
	QTRY_VERIFY(waves->stem_control(0, 1, 0).height() > 4);
	QTest::mouseClick(waves, Qt::LeftButton, {}, waves->stem_control(0, 1, 0).center().toPoint());
	QCOMPARE(tile->deck()->stem_level(1), 0.0f);
	QTest::mouseClick(waves, Qt::LeftButton, {}, waves->stem_control(0, 1, 0).center().toPoint());
	QCOMPARE(tile->deck()->stem_level(1), 1.0f);
	QTest::mouseClick(waves, Qt::LeftButton, {}, waves->stem_control(0, 3, 1).center().toPoint());
	QVERIFY(tile->deck()->stem_fx(3));
	/* Shut: nothing of them left, nor read. */
	waves->set_stems_open(0, false);
	QCOMPARE(waves->stem_peaks_read(0, 0), 0);
	QTest::qWait(300);
	QCOMPARE(waves->stem_peaks_read(0, 0), 0);
	QCOMPARE(waves->maximumHeight(), was);
#else
	QSKIP("built without stems or the decks view");
#endif
}

/*
 * A lane's readers queue their values to it (deck_waves.h): those of the
 * track before, still on their way as a new one is loaded, are dropped,
 * not written over the new track's -- nor do they stretch its lane to the
 * old track's length. Its stems' the same, with the lane open.
 */
void embed_test::a_lane_drops_the_peaks_of_the_track_before() {
	snurra_deck_waves waves;
	waves.set_deck_count(2);
	snurra_peak loud;
	loud.all = 0.9f;
	const int before = waves.peaks_of(0);
	waves.set_peaks(0, 0, std::vector<snurra_peak>(100, loud), before);
	QCOMPARE(waves.columns(0), 100);
	waves.clear_peaks(0);   /* a new track loaded */
	const int now = waves.peaks_of(0);
	QVERIFY(now != before);
	waves.set_peaks(0, 0, std::vector<snurra_peak>(50, loud), now);
	waves.set_peaks(0, 0, std::vector<snurra_peak>(300, loud), before);   /* the old reader's, late */
	QCOMPARE(waves.columns(0), 50);
	/* Unsaid, taken as it comes. */
	waves.set_peaks(1, 0, std::vector<snurra_peak>(20, loud));
	QCOMPARE(waves.columns(1), 20);
	waves.set_stems_open(0, true);
	const int stems_before = waves.stem_peaks_of(0);
	waves.set_stem_peaks(0, 1, 0, std::vector<snurra_peak>(80, loud), stems_before);
	QCOMPARE(waves.stem_peaks_read(0, 1), 80);
	waves.clear_stem_peaks(0);   /* the new track's stems */
	QVERIFY(waves.stems_open(0));
	waves.set_stem_peaks(0, 1, 0, std::vector<snurra_peak>(400, loud), stems_before);
	QCOMPARE(waves.stem_peaks_read(0, 1), 0);
	waves.set_stem_peaks(0, 1, 0, std::vector<snurra_peak>(40, loud), waves.stem_peaks_of(0));
	QCOMPARE(waves.stem_peaks_read(0, 1), 40);
}

void embed_test::a_deck_shows_its_tracks_stems_and_a_controller_turns_one_off() {
#ifdef CONFIG_SNURRA_STEMS
#ifdef CONFIG_SNURRA_DJ
	const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
	if (ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	auto encode = [&](const QStringList &args) {
		QProcess one;
		one.start(ffmpeg, QStringList{ "-nostdin", "-hide_banner", "-loglevel", "error", "-y" } + args);
		return one.waitForFinished(30000) && one.exitCode() == 0;
	};
	const QString plain = dir.filePath(QStringLiteral("plain.flac"));
	QVERIFY(encode({ "-f", "lavfi", "-i", "sine=f=440:d=3", "-c:a", "flac", plain }));
	/* Kept where a separation of it would be. */
	const QString kept = snurra_separation::kept_file(plain);
	QVERIFY(QDir().mkpath(QFileInfo(kept).path()));
	QStringList args{ "-i", plain };
	for (int k = 0; k < 4; ++k) args << "-f" << "lavfi" << "-i" << "sine=f=440:d=3";
	for (int k = 0; k < 5; ++k) args << "-map" << QString::number(k);
	const QStringList names{ "drums", "bass", "other", "vocals" };
	for (int k = 0; k < 4; ++k) args << QStringLiteral("-metadata:s:a:%1").arg(k + 1) << QStringLiteral("title=") + names[k];
	args << "-c:a" << "flac" << "-f" << "matroska" << kept;
	QVERIFY(encode(args));
	QCOMPARE(snurra_separation::kept(plain), kept);

	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers")); });
	{
		snurra_bindings bindings;
		bindings.bind(QStringLiteral("pads/ch1/note70"), QStringLiteral("ch_1_stem_2"), snurra_control_kind::button);
		bindings.bind(QStringLiteral("pads/ch1/note71"), QStringLiteral("ch_1_stem_3_fx"), snurra_control_kind::button);
		bindings.save();
	}
	snurra_dj dj;
	dj.resize(1400, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = plain;
	QVERIFY(dj.load(0, media));
	QVERIFY(dj.take_controllers());
	snurra_controller *controller = dj.findChild<snurra_controller *>();
	QVERIFY(controller);
	snurra_tile *tile = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(tile);
	QTRY_COMPARE_WITH_TIMEOUT(tile->deck()->stem_count(), 4, 5000);
	QWidget *row = tile->findChild<QWidget *>(QStringLiteral("snurra-stems"));
	QVERIFY(row);
	/* The stems' own buttons, and no "Make stems" beside them. */
	QTRY_VERIFY_WITH_TIMEOUT(row->isVisible() && row->findChild<QToolButton *>(QStringLiteral("snurra-stem-1"))->isVisible(), 2000);
	QVERIFY(!tile->findChild<QToolButton *>(QStringLiteral("snurra-make-stems"))->isVisible());
	const QStringList shown{ "Drums", "Bass", "Other", "Vocals" };
	for (int k = 0; k < 4; ++k) {
		QToolButton *one = row->findChild<QToolButton *>(QStringLiteral("snurra-stem-%1").arg(k + 1));
		QVERIFY(one && one->isVisible() && one->isChecked());
		QCOMPARE(one->text(), shown[k]);
		QCOMPARE(one->property("snurra_control").toString(), QStringLiteral("ch_1_stem_%1").arg(k + 1));
	}
	QToolButton *drums = row->findChild<QToolButton *>(QStringLiteral("snurra-stem-1"));
	drums->click();
	QCOMPARE(tile->deck()->stem_level(0), 0.0f);
	/* Kept with the track wherever it goes (tile_state.h): its state
	 * says the drums are off, across the wire's encoding, and a deck
	 * made from it has them off once its stems come. */
	{
		snurra_tile_state handed = tile->state();
		QCOMPARE(handed.stem_levels, (QList<float>{ 0.0f, 1.0f, 1.0f, 1.0f }));
		QByteArray bytes;
		{
			QDataStream out(&bytes, QIODevice::WriteOnly);
			out << handed;
		}
		snurra_tile_state taken;
		QDataStream in(bytes);
		in >> taken;
		QCOMPARE(in.status(), QDataStream::Ok);
		QCOMPARE(taken.stem_levels, handed.stem_levels);
		snurra_engine engine(QStringLiteral("null"), nullptr);
		snurra_deck *again = engine.add(snurra_tile::start_for(taken, engine.rate()));
		QVERIFY(again);
		auto *other = new snurra_tile(taken, again);
		QTRY_VERIFY_WITH_TIMEOUT(again->stem_count() == 4 && again->stem_level(0) == 0.0f, 5000);
		QCOMPARE(again->stem_level(1), 1.0f);
		engine.retire(again);
		delete other;
	}
	drums->click();
	QCOMPARE(tile->deck()->stem_level(0), 1.0f);
	QVERIFY(tile->state().stem_levels.isEmpty());   /* all up: nothing said */

	QToolButton *bass = row->findChild<QToolButton *>(QStringLiteral("snurra-stem-2"));
	auto press = [&] {
		for (auto kind : { snurra_midi_event::note_on, snurra_midi_event::note_off }) {
			snurra_midi_event made;
			made.port = QStringLiteral("pads");
			made.kind = kind;
			made.number = 70;
			made.value = kind == snurra_midi_event::note_on ? 127 : 0;
			made.at_us = snurra_clock_us();
			controller->take(made);
		}
	};
	press();
	QTRY_COMPARE_WITH_TIMEOUT(tile->deck()->stem_level(1), 0.0f, 2000);
	QVERIFY(!bass->isChecked());
	press();
	QTRY_COMPARE_WITH_TIMEOUT(tile->deck()->stem_level(1), 1.0f, 2000);
	QVERIFY(bass->isChecked());

	/* Each stem's "fx": it alone through the deck's effects, by a click
	 * or a controller's button learned as stem_N_fx. */
	for (int k = 0; k < 4; ++k) {
		QToolButton *fx = row->findChild<QToolButton *>(QStringLiteral("snurra-stem-fx-%1").arg(k + 1));
		QVERIFY(fx && fx->isVisible() && !fx->isChecked());
		QCOMPARE(fx->property("snurra_control").toString(), QStringLiteral("ch_1_stem_%1_fx").arg(k + 1));
	}
	QToolButton *vocals_fx = row->findChild<QToolButton *>(QStringLiteral("snurra-stem-fx-4"));
	vocals_fx->click();
	QVERIFY(tile->deck()->stem_fx(3));
	QCOMPARE(tile->deck()->stem_level(3), 1.0f);   /* still heard */
	vocals_fx->click();
	QVERIFY(!tile->deck()->stem_fx(3));
	for (auto kind : { snurra_midi_event::note_on, snurra_midi_event::note_off }) {
		snurra_midi_event made;
		made.port = QStringLiteral("pads");
		made.kind = kind;
		made.number = 71;
		made.value = kind == snurra_midi_event::note_on ? 127 : 0;
		made.at_us = snurra_clock_us();
		controller->take(made);
	}
	QTRY_VERIFY_WITH_TIMEOUT(tile->deck()->stem_fx(2), 2000);
	QVERIFY(row->findChild<QToolButton *>(QStringLiteral("snurra-stem-fx-3"))->isChecked());

	/* A track with none: no row. */
	snurra_media other;
	other.path = QStringLiteral("tone:440");
	QVERIFY(dj.load(0, other));
	QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);   /* the last tile */
	snurra_tile *now = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(now && now->state().source == QLatin1String("tone:440"));
	QTRY_VERIFY_WITH_TIMEOUT(now->deck()->opened(), 5000);
	QTest::qWait(100);
	QCOMPARE(now->deck()->stem_count(), 0);
	QWidget *none = now->findChild<QWidget *>(QStringLiteral("snurra-stems"));
	QVERIFY(none && !none->isVisible());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
#else
	QSKIP("built without stems (CONFIG_SNURRA_STEMS)");
#endif
}

/*
 * Harmonic mixing, as rekordbox's and Mixxx's browsers mark it: with deck
 * A playing an 8A tune at 120, the browser tints the keys that mix (8A,
 * its relative 8B, 9A a step round) and the tempos within 6 % or at half
 * or double (121, 60), and not 9B, 11A or 135. Its key pitched up two
 * semitones without key lock, the marks follow the key heard (10A).
 * Stopped, nothing is marked.
 */
void embed_test::the_browser_marks_what_mixes_with_the_deck_heard() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	struct tune {
		const char *name;
		int key;
		double bpm;
	};
	/* 8A Am 21, 8B C 0, 9A Em 16, 9B G 7, 11A F#m 18, 10A Bm 23. */
	const tune tunes[] = { { "deck", 21, 120 }, { "same", 21, 121 }, { "relative", 0, 60 }, { "step", 16, 135 },
		               { "across", 7, 240 }, { "far", 18, 100 }, { "higher", 23, 128 } };
	for (const tune &one : tunes) {
		const QString path = dir.filePath(QString::fromLatin1(one.name) + QStringLiteral(".wav"));
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000 * 8));
		file.close();
		snurra_beat_grid grid;
		grid.rate = 48000;
		grid.period = 48000 * 60.0 / one.bpm;
		grid.key = one.key;
		snurra_cache_beats(QFileInfo(path).absoluteFilePath(), -1, grid);
	}
	snurra_dj dj;
	dj.set_browser_folder(dir.path());
	dj.resize(1400, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_library *browser = dj.findChild<snurra_library *>();
	QTRY_COMPARE_WITH_TIMEOUT(browser->shown().size(), 7, 5000);
	auto row = [&](const char *name) {
		for (int i = 0; i < browser->shown().size(); ++i)
			if (QFileInfo(browser->shown().at(i)).completeBaseName() == QLatin1String(name)) return i;
		return -1;
	};
	snurra_media media;
	media.path = dir.filePath(QStringLiteral("deck.wav"));
	QVERIFY(dj.load(0, media));
	snurra_tile *tile = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(tile);
	QTRY_VERIFY_WITH_TIMEOUT(tile->beats().valid(), 5000);
	/* Stopped: nothing marked. */
	QTest::qWait(600);
	QVERIFY(!browser->key_matches(row("same")) && !browser->bpm_matches(row("same")));
	tile->request_playing(true);
	QTRY_VERIFY_WITH_TIMEOUT(browser->key_matches(row("same")), 3000);
	auto marks = [&](const char *name) {
		return QStringLiteral("%1%2").arg(browser->key_matches(row(name)) ? 'k' : '-').arg(browser->bpm_matches(row(name)) ? 'b' : '-');
	};
	QCOMPARE(marks("same"), QStringLiteral("kb"));
	QCOMPARE(marks("relative"), QStringLiteral("kb"));
	QCOMPARE(marks("step"), QStringLiteral("k-"));
	QCOMPARE(marks("across"), QStringLiteral("-b"));
	QCOMPARE(marks("far"), QStringLiteral("--"));
	QCOMPARE(marks("higher"), QStringLiteral("--"));
	QAbstractItemModel *model = browser->findChild<QTreeView *>()->model();
	QVERIFY(model->index(row("same"), 3).data(Qt::BackgroundRole).value<QColor>().isValid());
	QVERIFY(!model->index(row("far"), 3).data(Qt::BackgroundRole).isValid());
	QVERIFY2(model->index(row("same"), 3).data(Qt::ToolTipRole).toString().contains(QLatin1String("deck A")),
	         qPrintable(model->index(row("same"), 3).data(Qt::ToolTipRole).toString()));
	/* Two semitones up, as the tempo moves it without key lock: 10A heard. */
	tile->set_key_lock(false);
	tile->set_tempo(std::pow(2.0, 2.0 / 12));
	QTRY_VERIFY_WITH_TIMEOUT(browser->key_matches(row("higher")), 3000);
	QCOMPARE(marks("same").at(0), QLatin1Char('-'));
	tile->request_playing(false);
	QTRY_VERIFY_WITH_TIMEOUT(!browser->key_matches(row("higher")), 3000);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * Instant doubles (rekordbox's, Serato's): a track deck A plays, loaded
 * on deck B, starts where A is -- within a few milliseconds, as the
 * clock reads both -- at A's tempo, playing; loaded again with A
 * stopped, it waits where A waits. Another track starts at its start.
 */
void embed_test::a_track_loaded_twice_is_an_instant_double() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("twice.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(20 * 48000, [](int i) { return (i / 60) % 2 ? 8000 : -8000; }));
	}
	snurra_dj dj;
	dj.resize(1400, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	snurra_tile *a = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(a);
	a->set_tempo(1.05f);
	a->request_playing(true);
	QTRY_VERIFY_WITH_TIMEOUT(a->deck()->position_at(snurra_clock_us()) > 48000, 5000);
	QVERIFY(dj.load(1, media));
	snurra_tile *b = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"))->findChild<snurra_tile *>();
	QVERIFY(b);
	QVERIFY(b->playing());
	QCOMPARE(b->state().tempo, 1.05f);
	QTest::qWait(500);
	const qint64 now = snurra_clock_us();
	const int64_t apart = std::abs(a->deck()->position_at(now) - b->deck()->position_at(now));
	QVERIFY2(apart < 48000 / 50, qPrintable(QStringLiteral("%1 frames apart").arg(apart)));
	QVERIFY(b->deck()->position_at(now) > 48000);

	/* A stopped: the double waits where A waits. */
	a->request_playing(false);
	QTRY_VERIFY_WITH_TIMEOUT(!a->playing(), 2000);
	QTest::qWait(100);
	QVERIFY(dj.load(1, media));
	QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
	b = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"))->findChild<snurra_tile *>();
	QVERIFY(b && !b->playing());
	QTest::qWait(200);
	const qint64 later = snurra_clock_us();
	QVERIFY(std::abs(a->deck()->position_at(later) - b->deck()->position_at(later)) < 48000 / 50);

	/* Another track: from its start. */
	snurra_media other;
	other.path = QStringLiteral("tone:440");
	QVERIFY(dj.load(1, other));
	QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
	b = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"))->findChild<snurra_tile *>();
	QVERIFY(b && !b->playing());
	QCOMPARE(b->state().position_us, 0);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The browser's preview (rekordbox's, Serato's): with headphones -- a
 * listener on a capture the test reads -- a tune silent for its first
 * three seconds and 880 Hz after is heard at once, from a third in,
 * without a deck; previewed again, it stops; a controller's "preview"
 * starts the chosen tune; loading it on a deck stops it. Without
 * headphones it is refused, never sent to the room.
 */
/*
 * The bass follower under a deck (project.md sec 3g): a tune of chords
 * alone -- Am, F, C, G, a bar each at 120 BPM, nothing below 196 Hz --
 * its grid known. The follower on, four notes a bar on the beats, roots
 * only: in the main output, past its first bars, every half beat with a
 * bass in it has that bass on the root of the chord heard with it. Turned
 * off, the low end goes quiet.
 */

/*
 * The screen (screen.h): a deck playing a track with an LRC beside it,
 * the screen shown by SCREEN follows it -- the first line, its three
 * words lit as they are sung, then the second line. The choice of what is
 * behind is kept as a word, the default as nothing. With the lyrics not
 * read, or the deck's time not followed, it fails.
 */
void embed_test::the_screen_shows_the_line_sung_by_the_deck_heard_most() {
#ifdef CONFIG_SNURRA_LYRICS
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("song.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 30, [](int i) { return int(8000 * std::sin(2 * M_PI * 110 * i / 48000.0)); }));
		QFile lyrics(dir.filePath(QStringLiteral("song.lrc")));
		QVERIFY(lyrics.open(QIODevice::WriteOnly));
		lyrics.write("[ti:A test]\n[00:00.00]<00:00.00>one <00:00.80>two <00:01.60>three <00:02.40>\n[00:03.50]second line\n"
		             "[00:05.50]<00:05.50>hold <00:05.90>everybody <00:28.00>\n[bg:<00:05.70>ooh <00:06.10>yeah <00:28.00>]\n");
	}
	auto clean = qScopeGuard(forget_screens_looks);
	snurra_dj dj;
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	snurra_tile *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(deck);
	QTRY_VERIFY_WITH_TIMEOUT(deck->deck()->length() > 0, 10000);
	QToolButton *button = dj.findChild<QToolButton *>(QStringLiteral("snurra-screen-toggle"));
	QVERIFY(button);
	snurra_screen *screen = dj.dance_screen();
	QVERIFY(screen && !screen->isVisible());
	button->click();
	QTRY_VERIFY(screen->isVisible());
	QVERIFY(screen->line_shown().isEmpty());
	deck->set_playing(true);
	QTRY_COMPARE_WITH_TIMEOUT(screen->following(), path, 5000);
	QTRY_COMPARE_WITH_TIMEOUT(screen->line_shown(), QStringLiteral("one two three"), 5000);
	QTRY_COMPARE_WITH_TIMEOUT(screen->words_lit(), 3, 5000);
	QTRY_COMPARE_WITH_TIMEOUT(screen->line_shown(), QStringLiteral("second line"), 8000);
	/* The voices behind sing while the lead does (lyric_hits.h): both are
	 * there at once, the lead in the middle and they above it. */
	screen->set_behind(snurra_screen::black);
	QVERIFY(screen->words_hit());
	QImage seen;
	auto lit_between = [&](double from, double to) {
		int lit = 0;
		for (int y = int(from * seen.height()); y < int(to * seen.height()); y += 2)
			for (int x = 0; x < seen.width(); x += 2) lit += qGray(seen.pixel(x, y)) > 150;
		return lit;
	};
	if (const QString to = qEnvironmentVariable("SNURRA_TEST_PICTURES"); !to.isEmpty()) {
		QTRY_COMPARE_WITH_TIMEOUT(screen->line_shown(), QStringLiteral("hold everybody"), 5000);
		for (int i = 0; i < 30; ++i) {
			screen->look();
			QVERIFY(screen->grab().save(QStringLiteral("%1/hit-%2.png").arg(to).arg(i, 2, 10, QLatin1Char('0'))));
			QTest::qWait(40);
		}
	}
	QTRY_VERIFY_WITH_TIMEOUT((screen->look(), seen = screen->grab().toImage(), lit_between(0.1, 0.3) > 20 && lit_between(0.4, 0.6) > 100), 10000);
	QCOMPARE(screen->line_shown(), QStringLiteral("hold everybody"));

	/* Drawn over each background without fault. */
	for (snurra_screen::behind_t behind : { snurra_screen::moving, snurra_screen::black, snurra_screen::video_else_moving }) {
		screen->set_behind(behind);
		QVERIFY(!screen->grab().isNull());
	}
	screen->set_behind(snurra_screen::black);
	QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("screen/behind")).toString(), QStringLiteral("black"));
	screen->set_behind(snurra_screen::video_else_moving);
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("screen/behind")));
	screen->set_words_shown(false);
	screen->look();
	QVERIFY(screen->line_shown().isEmpty());
	screen->set_words_shown(true);
	/* Closed by its own window: the button off. */
	screen->close();
	QTRY_VERIFY(!button->isChecked());
#else
	QSKIP("built without the lyrics (CONFIG_SNURRA_LYRICS)");
#endif
}

/*
 * The screen is the decks' one picture (the holder, 2026-12-22): two
 * decks playing, a red film on the crossfader's left and a blue one on
 * its right, the crossfader in the middle -- the screen shows both, mixed
 * by how loud each is heard; to one side, that side's film alone.
 */
void embed_test::the_screen_mixes_the_films_as_they_are_heard() {
#ifdef CONFIG_SNURRA_LYRICS
	const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
	if (ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	QTemporaryDir dir;
	QStringList films;
	for (const char *colour : { "red", "blue" }) {
		const QString path = dir.filePath(QStringLiteral("%1.mkv").arg(QLatin1String(colour)));
		QProcess encode;
		encode.start(ffmpeg, { "-nostdin", "-hide_banner", "-loglevel", "error", "-y", "-f", "lavfi", "-i",
		                       QStringLiteral("color=c=%1:s=320x240:r=25:d=20").arg(QLatin1String(colour)), "-f", "lavfi", "-i", "sine=f=220:d=20",
		                       "-c:v", "mpeg4", "-q:v", "3", "-c:a", "flac", path });
		QVERIFY(encode.waitForFinished(60000) && encode.exitCode() == 0);
		films << path;
	}
	auto clean = qScopeGuard(forget_screens_looks);
	snurra_dj dj;
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	std::vector<snurra_tile *> decks;
	for (int i = 0; i < 2; ++i) {
		snurra_media media;
		media.path = films[i];
		QVERIFY(dj.load(i, media));
		snurra_tile *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-%1").arg(QChar(QLatin1Char(char('a' + i)))))->findChild<snurra_tile *>();
		QVERIFY(deck);
		QTRY_VERIFY_WITH_TIMEOUT(deck->has_video() && deck->deck()->length() > 0, 10000);
		decks.push_back(deck);
	}
	snurra_screen *screen = dj.dance_screen();
	dj.findChild<QToolButton *>(QStringLiteral("snurra-screen-toggle"))->click();
	QTRY_VERIFY(screen->isVisible());
	dj.set_crossfader(0);
	for (snurra_tile *deck : decks) deck->set_playing(true);
	auto middle = [screen] {
		const QImage shown = screen->grab().toImage();
		return shown.pixelColor(shown.width() / 2, shown.height() / 2);
	};
	QTRY_COMPARE_WITH_TIMEOUT(screen->films_mixed(), 2, 8000);
	QTRY_VERIFY2_WITH_TIMEOUT(middle().red() > 60 && middle().blue() > 60, qPrintable(middle().name()), 4000);
	dj.set_crossfader(-1);
	QTRY_COMPARE_WITH_TIMEOUT(screen->films_mixed(), 1, 4000);
	QTRY_VERIFY2_WITH_TIMEOUT(middle().red() > 180 && middle().blue() < 60, qPrintable(middle().name()), 4000);
	dj.set_crossfader(1);
	QTRY_VERIFY2_WITH_TIMEOUT(middle().blue() > 180 && middle().red() < 60, qPrintable(middle().name()), 4000);
	for (snurra_tile *deck : decks) deck->set_playing(false);
#else
	QSKIP("built without the lyrics (CONFIG_SNURRA_LYRICS)");
#endif
}

/*
 * Four decks each playing a film, each picture open, and the screen
 * showing the one heard most (the holder, 2026-12-22: "mixing video from
 * up to 4 channels onto 1 output channel and they all need to play back
 * relatively smoothly"). Each view's frames are counted as shown: most of
 * a 25-a-second film's must come. $SNURRA_FOUR_DECKS_SIZE makes the films
 * larger, to measure (3840x2160); small, the suite's.
 */
void embed_test::four_decks_films_keep_their_pace() {
#ifdef CONFIG_SNURRA_LYRICS
	const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
	if (ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	const QString size = qEnvironmentVariableIsSet("SNURRA_FOUR_DECKS_SIZE") ? qEnvironmentVariable("SNURRA_FOUR_DECKS_SIZE") : QStringLiteral("640x360");
	const int seconds = qEnvironmentVariableIntValue("SNURRA_FOUR_DECKS_SECONDS") > 0 ? qEnvironmentVariableIntValue("SNURRA_FOUR_DECKS_SECONDS") : 4;
	QTemporaryDir dir;
	QStringList films;
	for (int i = 0; i < 4; ++i) {
		const QString path = dir.filePath(QStringLiteral("film%1.mp4").arg(i));
		QProcess encode;
		encode.start(ffmpeg, { QStringLiteral("-nostdin"), QStringLiteral("-loglevel"), QStringLiteral("error"), QStringLiteral("-y"), QStringLiteral("-f"),
		                       QStringLiteral("lavfi"), QStringLiteral("-i"), QStringLiteral("testsrc2=s=%1:r=25:d=%2").arg(size).arg(seconds + 4),
		                       QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"), QStringLiteral("sine=f=%1:d=%2").arg(220 + 110 * i).arg(seconds + 4),
		                       QStringLiteral("-c:v"), QStringLiteral("libx264"), QStringLiteral("-preset"), QStringLiteral("ultrafast"), QStringLiteral("-pix_fmt"),
		                       QStringLiteral("yuv420p"), QStringLiteral("-c:a"), QStringLiteral("aac"), path });
		QVERIFY(encode.waitForFinished(300000) && encode.exitCode() == 0);
		films << path;
	}
	snurra_dj dj;
	dj.set_deck_count(4);
	dj.resize(1600, 1000);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	std::vector<snurra_tile *> decks;
	for (int i = 0; i < 4; ++i) {
		snurra_media media;
		media.path = films[i];
		QVERIFY(dj.load(i, media));
		QWidget *holder = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-%1").arg(QChar(QLatin1Char(char('a' + i)))));
		QVERIFY(holder);
		snurra_tile *deck = holder->findChild<snurra_tile *>();
		QVERIFY(deck);
		decks.push_back(deck);
	}
	for (snurra_tile *deck : decks) QTRY_VERIFY_WITH_TIMEOUT(deck->has_video() && deck->deck()->length() > 0, 20000);
	for (snurra_tile *deck : decks) {
		deck->set_video_open(true);
		deck->set_playing(true);
	}
	snurra_screen *screen = dj.dance_screen();
	dj.findChild<QToolButton *>(QStringLiteral("snurra-screen-toggle"))->click();
	QTRY_VERIFY(screen->isVisible());
	auto view_of = [](snurra_tile *deck) {
		for (QWidget *w : deck->findChildren<QWidget *>())
			if (w->accessibleName() == QLatin1String("Video")) return w;
		return static_cast<QWidget *>(nullptr);
	};
	QTest::qWait(1000);   /* begun: the first frames and any seek behind */
	std::vector<std::set<qint64>> shown(4);
	std::set<qint64> on_screen;
	/* The whole process's processor time over the count, as a measure. */
	auto used_s = [] {
		timespec at{};
		clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &at);
		return double(at.tv_sec) + double(at.tv_nsec) / 1e9;
	};
	const double began_s = used_s();
	QElapsedTimer clock;
	clock.start();
	while (clock.elapsed() < seconds * 1000) {
		for (int i = 0; i < 4; ++i)
			if (QWidget *view = view_of(decks[size_t(i)])) shown[size_t(i)].insert(view->property("pts").toLongLong());
		const snurra_video_frame frame = screen->film_frame();
		if (frame.valid()) on_screen.insert(frame.pts_us);
		QTest::qWait(8);
	}
	/* Each deck's picture is the film, wherever it is drawn: not black. */
	for (int i = 0; i < 4; ++i) {
		QWidget *view = view_of(decks[size_t(i)]);
		QVERIFY(view);
		const QImage shown = view->grab().toImage();
		const QColor middle = shown.pixelColor(shown.width() / 2, shown.height() / 3);
		QVERIFY2(middle.red() + middle.green() + middle.blue() > 60,
		         qPrintable(QStringLiteral("deck %1's picture is %2%3").arg(i).arg(middle.name(), view->property("card").toBool() ? QStringLiteral(", on the card") : QString())));
	}
	const double wanted = 25.0 * double(clock.elapsed()) / 1000.0;
	QString said;
	bool smooth = true;
	for (int i = 0; i < 4; ++i) {
		said += QStringLiteral("deck %1: %2 of %3 frames; ").arg(i).arg(shown[size_t(i)].size()).arg(wanted, 0, 'f', 0);
		smooth = smooth && double(shown[size_t(i)].size()) > wanted * 0.8;
	}
	qInfo("%s the screen %zu; at %s, %.2f processors", qPrintable(said), on_screen.size(), qPrintable(size),
	      (used_s() - began_s) / (double(clock.elapsed()) / 1000.0));
	QVERIFY2(smooth, qPrintable(said));
	for (snurra_tile *deck : decks) deck->set_playing(false);
#else
	QSKIP("built without the screen for the room (CONFIG_SNURRA_LYRICS)");
#endif
}

/*
 * A film on a deck, its picture folded away as the decks do: the screen
 * shows it all the same, in colour, moving as the deck plays, and not
 * where black is chosen. The film's halves are red and blue, so the
 * picture is known to be the deck's and of its time.
 */
void embed_test::the_screen_shows_the_film_of_the_deck_heard_most() {
#ifdef CONFIG_SNURRA_LYRICS
	const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
	if (ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("film.mkv"));
	QProcess encode;
	encode.start(ffmpeg, { "-nostdin", "-hide_banner", "-loglevel", "error", "-y", "-f", "lavfi", "-i", "color=c=red:s=320x240:r=25:d=3", "-f", "lavfi",
	                       "-i", "color=c=blue:s=320x240:r=25:d=20", "-f", "lavfi", "-i", "sine=f=220:d=23", "-filter_complex",
	                       "[0:v][1:v]concat=n=2:v=1[v]", "-map", "[v]", "-map", "2:a", "-c:v", "mpeg4", "-q:v", "3", "-c:a", "flac", path });
	QVERIFY(encode.waitForFinished(60000) && encode.exitCode() == 0);
	auto clean = qScopeGuard(forget_screens_looks);
	snurra_dj dj;
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	snurra_tile *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(deck);
	QTRY_VERIFY_WITH_TIMEOUT(deck->has_video() && deck->deck()->length() > 0, 10000);
	QVERIFY2(!deck->video_open(), "the deck's own picture is open");
	snurra_screen *screen = dj.dance_screen();
	dj.findChild<QToolButton *>(QStringLiteral("snurra-screen-toggle"))->click();
	QTRY_VERIFY(screen->isVisible());
	deck->set_playing(true);
	auto middle = [screen] {
		const QImage shown = screen->grab().toImage();
		return shown.pixelColor(shown.width() / 2, shown.height() / 2);
	};
	/* On the graphics card, where there is one, from the frame's planes. */
	auto film_size = [screen] {
		const snurra_video_frame frame = screen->film_frame();
		return frame.planes ? frame.planes->shown : screen->film().size();
	};
	QTRY_COMPARE_WITH_TIMEOUT(film_size(), QSize(320, 240), 8000);
	QTRY_VERIFY2_WITH_TIMEOUT(middle().red() > 180 && middle().blue() < 80, qPrintable(middle().name()), 2500);
	QTRY_VERIFY2_WITH_TIMEOUT(middle().blue() > 180 && middle().red() < 80, qPrintable(middle().name()), 8000);
	screen->set_behind(snurra_screen::black);
	screen->look();
	QVERIFY(screen->film().isNull() && !screen->film_frame().planes);
#else
	QSKIP("built without the lyrics (CONFIG_SNURRA_LYRICS)");
#endif
}

/*
 * Lyrics made (lyrics_maker.h) for a track with no stems: a stand-in
 * Demucs separates it, ffmpeg takes the vocals -- the fourth stem -- out,
 * and a stand-in Whisper, given them, writes what the real one does. The
 * LRC kept in the cache has the line, timed, and the screen follows it.
 */
void embed_test::lyrics_are_made_from_the_vocals_whisper_hears() {
#ifdef CONFIG_SNURRA_LYRICS
	const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
	if (ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	QTemporaryDir dir, cache;
	const QByteArray was = qgetenv("SNURRA_CACHE");
	qputenv("SNURRA_CACHE", cache.path().toUtf8());
	auto encode = [&](const QStringList &args) {
		QProcess one;
		one.start(ffmpeg, QStringList{ "-nostdin", "-hide_banner", "-loglevel", "error", "-y" } + args);
		return one.waitForFinished(30000) && one.exitCode() == 0;
	};
	const QString track = dir.filePath(QStringLiteral("sung.flac"));
	QVERIFY(encode({ "-f", "lavfi", "-i", "sine=f=440:d=6", "-c:a", "flac", track }));
	QVERIFY(QDir(dir.path()).mkpath(QStringLiteral("made")));
	/* The vocals alone a different length, so the one taken out is known;
	 * the drums the rest of the tune, which the four have to add up to. */
	for (const auto &[name, part] : { std::pair("drums", "if(lt(t,3),0.48,0.98)"), std::pair("bass", "0.01"), std::pair("other", "0.01"), std::pair("vocals", "0.5") })
		QVERIFY(encode({ "-f", "lavfi", "-i", QStringLiteral("sine=f=440:d=%1,aeval=exprs=val(0)*%2").arg(qstrcmp(name, "vocals") == 0 ? 3 : 6).arg(QString::fromLatin1(part).replace(QLatin1Char(','), QLatin1String("\\,"))), "-c:a", "flac",
		                 dir.filePath(QStringLiteral("made/%1.flac").arg(QLatin1String(name))) }));
	auto script = [&](const QString &name, const QString &body) {
		const QString at = dir.filePath(name);
		QFile file(at);
		if (!file.open(QIODevice::WriteOnly)) return QString();
		file.write(body.toUtf8());
		file.close();
		file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
		return at;
	};
	/* Demucs finding the graphics card full until asked for the processor:
	 * it is asked again there. */
	const QString demucs = script(QStringLiteral("demucs"), QStringLiteral("#!/bin/sh\n"
	                                                                       "out=; device=\n"
	                                                                       "while [ $# -gt 0 ]; do case \"$1\" in -o) out=$2; shift ;; -d) device=$2; shift ;; esac; shift; done\n"
	                                                                       "[ \"$device\" = cpu ] || { echo 'torch.OutOfMemoryError: CUDA out of memory.'; exit 1; }\n"
	                                                                       "[ -n \"$out\" ] || exit 3\n"
	                                                                       "mkdir -p \"$out/htdemucs\" && cp '%1'/*.flac \"$out/htdemucs/\"\n")
	                                                                .arg(dir.filePath(QStringLiteral("made"))));
	/* Whisper: what it is given must be the vocals, three seconds. */
	const QString whisper = script(QStringLiteral("whisper"), QStringLiteral("#!/bin/sh\n"
	                                                                         "in=$1; out=\n"
	                                                                         "while [ $# -gt 0 ]; do case \"$1\" in --output_dir) out=$2; shift ;; esac; shift; done\n"
	                                                                         "len=$('%1' -v error -show_entries format=duration -of csv=p=0 \"$in\" | cut -d. -f1)\n"
	                                                                         "[ \"$len\" = 2 ] || [ \"$len\" = 3 ] || { echo \"given $len seconds\"; exit 4; }\n"
	                                                                         "printf ' 50%%|#####     | 1/2\\r'\n"
	                                                                         "cat > \"$out/vocals.json\" <<'JSON'\n"
	                                                                         "{\"language\": \"en\", \"segments\": [{\"start\": 0.5, \"end\": 2.0, \"text\": \" Hello there\","
	                                                                         " \"no_speech_prob\": 0.01, \"avg_logprob\": -0.2, \"compression_ratio\": 1.0,"
	                                                                         " \"words\": [{\"word\": \" Hello\", \"start\": 0.5, \"end\": 1.0}, {\"word\": \" there\", \"start\": 1.0, \"end\": 2.0}]}]}\n"
	                                                                         "JSON\n")
	                                                                  .arg(QStandardPaths::findExecutable(QStringLiteral("ffprobe"))));
	QVERIFY(!demucs.isEmpty() && !whisper.isEmpty());
	qputenv("SNURRA_DEMUCS", demucs.toUtf8());
	qputenv("SNURRA_WHISPER", whisper.toUtf8());
	auto unset = qScopeGuard([was] {
		qunsetenv("SNURRA_DEMUCS");
		qunsetenv("SNURRA_WHISPER");
		qputenv("SNURRA_CACHE", was);
	});
	QCOMPARE(snurra_lyrics_maker::program(), whisper);
	snurra_dj dj;
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QSignalSpy made(dj.dance_screen(), &snurra_screen::lyrics_made);
	dj.dance_screen()->make_lyrics({ track });
	QTRY_VERIFY_WITH_TIMEOUT(dj.findChild<QProgressDialog *>(QStringLiteral("snurra-lyrics-progress")) || !made.isEmpty(), 5000);
	QTRY_COMPARE_WITH_TIMEOUT(made.size(), 1, 60000);
	const QString kept = made.first().at(1).toString();
	QCOMPARE(kept, snurra_lyrics_kept_file(track));
	QCOMPARE(snurra_lyrics_file(track), kept);
	const snurra_lyrics lyrics = snurra_read_lyrics(kept);
	QCOMPARE(int(lyrics.lines.size()), 1);
	QCOMPARE(lyrics.lines[0].text, QStringLiteral("Hello there"));
	QCOMPARE(lyrics.lines[0].words[1].start_us, int64_t(1000000));
	QVERIFY(!snurra_separation::kept(track).isEmpty());
	QTRY_VERIFY(!dj.findChild<QProgressDialog *>(QStringLiteral("snurra-lyrics-progress")));
	/* Stems of another version are not given; lyrics written now say
	 * their version. */
	{
		const QString stems = snurra_separation::kept(track);
		QFile version(stems + QStringLiteral(".version"));
		QVERIFY(version.open(QIODevice::ReadOnly));
		QCOMPARE(version.readAll().trimmed(), QByteArray("1"));
		version.close();
		QVERIFY(version.open(QIODevice::WriteOnly));
		version.write("999\n");
		version.close();
		/* Once kept()'s answer, held two seconds, is asked again
		 * (KEPT_CHECKED_MS): a version changes between builds, not
		 * under a running one. */
		QTRY_VERIFY_WITH_TIMEOUT(snurra_separation::kept(track).isEmpty(), 5000);
		QVERIFY(version.open(QIODevice::WriteOnly));
		version.write("1\n");
	}
	{
		QFile lrc(kept);
		QVERIFY(lrc.open(QIODevice::ReadOnly));
		QCOMPARE(lrc.readLine().trimmed(), QByteArray("[re:snurra lyrics 2]"));
	}
	/* The catchiness meter's voice, heard in the stems made: the vocals
	 * half the tone for three seconds, the drums 0.48 of it then and 0.98
	 * for three more: 0.75 of 4.32 parts of the energy. */
	QTRY_VERIFY_WITH_TIMEOUT(snurra_cached_voice(track) >= 0, 10000);
	QVERIFY2(std::abs(snurra_cached_voice(track) - 0.75 / 4.32) < 0.02, qPrintable(QString::number(snurra_cached_voice(track))));
	snurra_beat_grid read{ 24000, 0, 12, 48000 };
	read.repeat = 0.5f;
	read.hook = 0.5f;
	QVERIFY(snurra_catchiness(read, -1, nullptr, 0.4) > snurra_catchiness(read, -1, nullptr, 0.05));
	/* Whisper given the wrong sound: said, and nothing kept. */
	QFile::remove(kept);
	qputenv("SNURRA_WHISPER", script(QStringLiteral("whisper2"), QStringLiteral("#!/bin/sh\necho 'given 9 seconds'\nexit 4\n")).toUtf8());
	snurra_lyrics_maker maker;
	QSignalSpy failed(&maker, &snurra_lyrics_maker::failed);
	QVERIFY(maker.start(track));
	QTRY_COMPARE_WITH_TIMEOUT(failed.size(), 1, 30000);
	QVERIFY2(failed.first().at(0).toString().contains(QLatin1String("given 9 seconds")), qPrintable(failed.first().at(0).toString()));
	QVERIFY(snurra_lyrics_file(track).isEmpty());
	/* The graphics card full: heard again on the processor. */
	qputenv("SNURRA_WHISPER", script(QStringLiteral("whisper3"), QStringLiteral("#!/bin/sh\n"
	                                                                          "out=; cpu=\n"
	                                                                          "while [ $# -gt 0 ]; do case \"$1\" in --output_dir) out=$2; shift ;; --device) cpu=$2; shift ;; esac; shift; done\n"
	                                                                          "[ \"$cpu\" = cpu ] || { echo 'torch.OutOfMemoryError: CUDA out of memory.'; exit 1; }\n"
	                                                                          "echo '{\"language\": \"en\", \"segments\": [{\"start\": 1, \"end\": 2, \"text\": \" On the processor\", \"words\": []}]}' > \"$out/vocals.json\"\n"))
	                                  .toUtf8());
	QSignalSpy done(&maker, &snurra_lyrics_maker::finished);
	QVERIFY(maker.start(track));
	QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 30000);
	QCOMPARE(snurra_read_lyrics(snurra_lyrics_file(track)).lines[0].text, QStringLiteral("On the processor"));
#else
	QSKIP("built without the lyrics (CONFIG_SNURRA_LYRICS)");
#endif
}

void embed_test::the_bass_follower_plays_the_chords_roots_under_a_deck() {
#ifdef CONFIG_SNURRA_DJ
#ifdef CONFIG_SNURRA_FOLLOWERS
	QTemporaryDir dir, captures;
	qputenv("SNURRA_OUTPUT", "capture:" + captures.path().toLocal8Bit());
	auto quiet = qScopeGuard([] { qputenv("SNURRA_OUTPUT", "null"); });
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
	snurra_beat_grid grid{ 24000, 0, 10, 48000 };
	grid.key = 9 + 12;
	snurra_cache_beats(path, -1, grid);
	snurra_dj dj;
	dj.show();
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	snurra_tile *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(deck);
	QTRY_VERIFY_WITH_TIMEOUT(deck->deck()->length() > 0 && deck->beats().valid(), 10000);
	snurra_bass_follower *bass = dj.followers()->follower_as<snurra_bass_follower>("bass");
	QVERIFY(bass);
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
	QTest::qWait(500);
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
	auto power_at = [](const std::vector<float> &x, size_t from, size_t n, double hz) {
		const double c = 2 * std::cos(2 * M_PI * hz / 48000);
		double s1 = 0, s2 = 0;
		for (size_t i = from; i < from + n; ++i) {
			const double v = x[i] + c * s1 - s2;
			s2 = s1;
			s1 = v;
		}
		return s1 * s1 + s2 * s2 - c * s1 * s2;
	};
	const std::vector<float> heard = captured();
	const size_t window = 12000;   /* half a beat */
	QVERIFY2(heard.size() > 4 * 96000, qPrintable(QString::number(heard.size())));
	int windows = 0, agreed = 0;
	QStringList said;
	/* The last three bars heard, a half beat at a time. */
	for (size_t from = heard.size() - 3 * 96000; from + window <= heard.size(); from += window) {
		/* The bass: the strongest of the notes E1 to B2, if any is there. */
		int bass_note = -1;
		double most = 0;
		for (int note = 28; note <= 47; ++note) {
			const double p = power_at(heard, from, window, 440 * std::pow(2.0, (note - 69) / 12.0));
			if (p > most) {
				most = p;
				bass_note = note;
			}
		}
		/* The chord: which of the four's roots, by their notes' power. */
		int chord = -1;
		double best = 0;
		for (int c = 0; c < 4; ++c) {
			double p = 0;
			for (int n = 0; n < 3; ++n) p += power_at(heard, from, window, 440 * std::pow(2.0, (chords[c][n] - 69) / 12.0));
			if (p > best) {
				best = p;
				chord = c;
			}
		}
		if (most < 1e3) continue;   /* no bass in this half beat */
		++windows;
		const bool agree = bass_note % 12 == chords[chord][0] % 12;
		agreed += agree;
		said << QStringLiteral("%1/%2").arg(bass_note % 12).arg(chords[chord][0] % 12);
	}
	qInfo("bass under the chords: %d of %d half beats on the root (%s)", agreed, windows, qPrintable(said.join(QLatin1Char(' '))));
	QVERIFY2(windows >= 8, qPrintable(said.join(QLatin1Char(' '))));
	QVERIFY2(agreed >= windows * 8 / 10, qPrintable(said.join(QLatin1Char(' '))));
	/* Off: the low end quiet within a beat. */
	bass->set_on(false);
	QTest::qWait(700);
	const std::vector<float> after = captured();
	double low = 0;
	for (int note = 28; note <= 47; ++note) low = std::max(low, power_at(after, after.size() - window, window, 440 * std::pow(2.0, (note - 69) / 12.0)));
	QVERIFY2(low < 1e3, qPrintable(QString::number(low)));
#else
	QSKIP("built without the followers (CONFIG_SNURRA_FOLLOWERS)");
#endif
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * Its panel: the BASS button shows it; its switch turns the follower on
 * with the knobs' parameters; a controller's knob learned as bass_density
 * turns that knob, and the follower hears it; bass_on, pressed, turns it
 * off. A knob turned is kept and comes back with the next decks; put back
 * at its default, nothing is kept.
 */
void embed_test::the_bass_followers_panel_and_controller_set_it() {
#ifdef CONFIG_SNURRA_DJ
#ifdef CONFIG_SNURRA_FOLLOWERS
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("bass"));
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
	auto clean = qScopeGuard([] {
		QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("bass"));
		QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
	});
	{
		snurra_bindings bindings;
		bindings.bind(QStringLiteral("pads/ch1/cc20"), QStringLiteral("bass_density"), snurra_control_kind::absolute);
		bindings.bind(QStringLiteral("pads/ch1/note81"), QStringLiteral("bass_on"), snurra_control_kind::button);
		bindings.save();
	}
	{
		snurra_dj dj;
		dj.show();
		QVERIFY(QTest::qWaitForWindowExposed(&dj));
		QToolButton *button = dj.findChild<QToolButton *>(QStringLiteral("snurra-followers-toggle"));
		QVERIFY(button);
		QWidget *window = dj.findChild<QWidget *>(QStringLiteral("snurra-followers-window"));
		QVERIFY(window && !window->isVisible());
		button->click();
		QTRY_VERIFY(window->isVisible());
		snurra_bass_panel *panel = window->findChild<snurra_bass_panel *>();
		QVERIFY(panel);
		/* Every knob's word whole (TENSION and MEMORY were cut when the
		 * cells were sized by the first, FOLLOW). */
		for (QLabel *word : panel->findChildren<QLabel *>())
			QVERIFY2(word->width() >= word->fontMetrics().horizontalAdvance(word->text()), qPrintable(QStringLiteral("%1 %2 wide").arg(word->text()).arg(word->width())));
		QToolButton *on = panel->findChild<QToolButton *>(QStringLiteral("snurra-bass-on"));
		on->click();
		snurra_bass_follower *bass = dj.followers()->follower_as<snurra_bass_follower>("bass");
		QVERIFY(bass && bass->on());
		QCOMPARE(bass->params().density, snurra_bass_params().density);
		QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("bass/density")));
		/* A controller's knob, three quarters up. */
		QVERIFY(dj.take_controllers());
		snurra_controller *controller = dj.findChild<snurra_controller *>();
		QVERIFY(controller);
		snurra_midi_event turn;
		turn.port = QStringLiteral("pads");
		turn.kind = snurra_midi_event::cc;
		turn.number = 20;
		turn.value = 95;
		turn.at_us = snurra_clock_us();
		controller->take(turn);
		QDial *density = panel->findChild<QDial *>(QStringLiteral("snurra-bass-density"));
		QVERIFY(density);
		QTRY_COMPARE(density->value(), 75);
		QTRY_COMPARE(bass->params().density, 0.75f);
		QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("bass/density")).toInt(), 75);
		/* The knob is learnable where it stands. */
		QCOMPARE(density->property("snurra_control").toString(), QStringLiteral("bass_density"));
		snurra_midi_event press;
		press.port = QStringLiteral("pads");
		press.kind = snurra_midi_event::note_on;
		press.number = 81;
		press.value = 127;
		press.at_us = snurra_clock_us();
		controller->take(press);
		QTRY_VERIFY(!bass->on());
		/* The knobs in their two groups, and the instrument's list beside
		 * "one": 808 chosen reaches the follower and is kept
		 * by its word. */
		QWidget *plays = panel->findChild<QWidget *>(QStringLiteral("snurra-bass-plays"));
		QWidget *sounds = panel->findChild<QWidget *>(QStringLiteral("snurra-bass-sounds"));
		QVERIFY(plays && sounds);
		QVERIFY(density->parentWidget()->parentWidget() == plays);
		QVERIFY(panel->findChild<QDial *>(QStringLiteral("snurra-bass-tone"))->parentWidget()->parentWidget() == sounds);
		QComboBox *voice = panel->findChild<QComboBox *>(QStringLiteral("snurra-bass-voice"));
		QVERIFY(voice && voice->count() == SNURRA_BASS_INSTRUMENTS);
		/* "?" on the decks' row: then a knob asked what it is says its
		 * tooltip, in a what's-this window. Without the filter answering
		 * for it, a knob has nothing to say and none opens. */
		QToolButton *help = dj.findChild<QToolButton *>(QStringLiteral("snurra-help"));
		QVERIFY(help);
		help->click();
		QVERIFY(QWhatsThis::inWhatsThisMode());
		QWhatsThis::leaveWhatsThisMode();
		{
			QHelpEvent asked(QEvent::WhatsThis, QPoint(5, 5), density->mapToGlobal(QPoint(5, 5)));
			QApplication::sendEvent(density, &asked);
			QVERIFY(asked.isAccepted());
			QWidget *said = nullptr;
			for (QWidget *one : QApplication::topLevelWidgets())
				if (one->inherits("QWhatsThat") && one->isVisible()) said = one;
			QVERIFY(said);
			said->close();
		}
		QCOMPARE(voice->property("snurra_control").toString(), QStringLiteral("bass_voice"));
		/* A style: its knobs and instrument set, each kept as a choice --
		 * and put back after, for what this test reads on. */
		QHash<QDial *, int> was;
		for (QDial *one : panel->findChildren<QDial *>()) was.insert(one, one->value());
		QToolButton *style = panel->findChild<QToolButton *>(QStringLiteral("snurra-bass-style"));
		QVERIFY(style && style->menu());
		QAction *disco = nullptr;
		for (QAction *one : style->menu()->actions())
			if (one->text() == QLatin1String("disco")) disco = one;
		QVERIFY(disco);
		disco->trigger();
		QCOMPARE(panel->findChild<QDial *>(QStringLiteral("snurra-bass-octaves"))->value(), 100);
		QCOMPARE(voice->currentIndex(), int(SNURRA_BASS_FINGER));
		QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("bass/octaves")).toInt(), 100);
		QCOMPARE(panel->params().octaves, 1.0f);
		for (auto it = was.begin(); it != was.end(); ++it) it.key()->setValue(it.value());
		voice->setCurrentIndex(SNURRA_BASS_808);
		on->click();
		QTRY_COMPARE(bass->params().voice, int(SNURRA_BASS_808));
		QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("bass/voice")).toString(), QStringLiteral("808"));
		on->click();
	}
	{
		snurra_dj again;
		QComboBox *voice = again.findChild<QComboBox *>(QStringLiteral("snurra-bass-voice"));
		QVERIFY(voice && voice->currentIndex() == SNURRA_BASS_808);
		voice->setCurrentIndex(0);
		QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("bass/voice")));
		QDial *density = again.findChild<QDial *>(QStringLiteral("snurra-bass-density"));
		QVERIFY(density);
		QCOMPARE(density->value(), 75);
		density->setValue(int(std::lround(snurra_bass_params().density * 100)));
		QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("bass/density")));
	}
#else
	QSKIP("built without the followers (CONFIG_SNURRA_FOLLOWERS)");
#endif
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The followers' rack (follower_rack.h): one of each at first; more of a
 * kind with knobs, settings and a controller's names of their own, each
 * playing a line of its own; seven on at once, where the engine held
 * four; one taken out leaves the engine once it has died away, and the
 * rack is as it was left in the next decks.
 */
void embed_test::the_rack_holds_as_many_followers_as_are_added() {
#ifdef CONFIG_SNURRA_DJ
#ifdef CONFIG_SNURRA_FOLLOWERS
	auto forget = [] {
		for (const char *group : { "followers", "bass", "bass2", "bass3", "drum2" }) QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QLatin1String(group));
	};
	forget();
	auto clean = qScopeGuard(forget);
	/* One chord a bar, so that two lines differ by their own drawing. */
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("chords.wav"));
	const int chords[4][3] = { { 57, 60, 64 }, { 53, 57, 60 }, { 48, 52, 55 }, { 55, 59, 62 } };
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 40, [&chords](int i) {
			const int *chord = chords[(i / 96000) % 4];
			double v = 0;
			for (int n = 0; n < 3; ++n) v += std::sin(2 * M_PI * 440 * std::pow(2.0, (chord[n] - 69) / 12.0) * i / 48000.0);
			return int(3000 * v);
		}));
	}
	snurra_cache_beats(path, -1, snurra_beat_grid{ 24000, 0, 10, 48000 });
	const std::shared_ptr<snurra_engine> engine = snurra_shared_engine();
	QTRY_COMPARE_WITH_TIMEOUT(engine->generators(), 0, 8000);   /* an earlier test's, dying away */
	const QStringList each{ "bass", "drum", "chord", "guitar", "organ", "voice" };
	{
		snurra_dj dj;
		dj.show();
		QVERIFY(QTest::qWaitForWindowExposed(&dj));
		snurra_media media;
		media.path = path;
		QVERIFY(dj.load(0, media));
		snurra_tile *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
		QTRY_VERIFY_WITH_TIMEOUT(deck->deck()->length() > 0 && deck->beats().valid(), 10000);
		snurra_follower_rack *rack = dj.followers();
		QCOMPARE(rack->devices(), each);
		QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("followers/devices")));
		/* By the menu as a person does. */
		for (const char *kind : { "bass", "drum" }) {
			QAction *add = rack->findChild<QAction *>(QStringLiteral("snurra-add-%1").arg(QLatin1String(kind)));
			QVERIFY(add);
			add->trigger();
		}
		QCOMPARE(rack->devices(), each + QStringList({ "bass2", "drum2" }));
		QVERIFY(rack->add(QStringLiteral("flute")).isEmpty());
		/* Its knobs its own, and a controller's by its own names. */
		snurra_bass_panel *second = qobject_cast<snurra_bass_panel *>(rack->panel(QStringLiteral("bass2")));
		snurra_bass_panel *first = qobject_cast<snurra_bass_panel *>(rack->panel(QStringLiteral("bass")));
		QVERIFY(first && second);
		const int was = first->value("density");
		QVERIFY(rack->take(QStringLiteral("bass2_density"), 1.0, 0, false, false));
		QCOMPARE(second->value("density"), 100);
		QCOMPARE(first->value("density"), was);
		QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("bass2/density")).toInt(), 100);
		QVERIFY(!rack->take(QStringLiteral("bass7_density"), 1.0, 0, false, false));
		/* Every one of them on, and sounding: set alike, the basses draw
		 * lines of their own. */
		for (snurra_bass_panel *one : { first, second }) {
			one->findChild<QDial *>(QStringLiteral("snurra-%1-density").arg(one->word()))->setValue(50);
			one->findChild<QDial *>(QStringLiteral("snurra-%1-motion").arg(one->word()))->setValue(80);
		}
		for (const QString &word : rack->devices()) {
			rack->panel(word)->set_on(true);
			snurra_follower *follower = rack->follower(word);
			QVERIFY2(follower && follower->on() && rack->panel(word)->on(), qPrintable(word));
		}
		QCOMPARE(engine->generators(), 8);
		snurra_bass_follower *one = rack->follower_as<snurra_bass_follower>("bass"), *two = rack->follower_as<snurra_bass_follower>("bass2");
		QVERIFY(one && two && one != two);
		/* On with nothing playing: the rack says what they wait for, and
		 * no more once something does; and so with its fader away. */
		QLabel *waiting = rack->findChild<QLabel *>(QStringLiteral("snurra-followers-waiting"));
		QVERIFY(waiting);
		QTRY_VERIFY(!waiting->isHidden() && waiting->text().contains(QLatin1String("nothing is playing")));
		deck->set_playing(true);
		QTRY_VERIFY_WITH_TIMEOUT(waiting->isHidden(), 3000);
		dj.set_crossfader(1);
		QTRY_VERIFY_WITH_TIMEOUT(!waiting->isHidden() && waiting->text().contains(QLatin1String("crossfader")), 3000);
		dj.set_crossfader(0);
		QTRY_VERIFY_WITH_TIMEOUT(waiting->isHidden(), 3000);
		QTRY_VERIFY_WITH_TIMEOUT(one->bar_now() >= 2 && two->bar_now() >= 2, 12000);
		int bars = 0, unlike = 0;
		for (int64_t bar = one->bar_now(); bar <= one->bar_now() + 1; ++bar) {
			snurra_bass_bar a, b;
			QTRY_VERIFY_WITH_TIMEOUT(one->notes_of(bar, a) && two->notes_of(bar, b), 3000);
			bool same = true;
			for (int s = 0; s < 16; ++s) same = same && a[size_t(s)].on == b[size_t(s)].on && (!a[size_t(s)].on || a[size_t(s)].pitch == b[size_t(s)].pitch);
			++bars;
			unlike += !same;
		}
		QVERIFY2(unlike == bars, qPrintable(QStringLiteral("%1 of %2 bars unlike").arg(unlike).arg(bars)));
		/* On ten bars and back nine, as a hand jumps: each plays on. */
		for (const int by : { 10, -9 }) {
			const int64_t from = two->bar_now();
			deck->seek_by(qint64(by) * 2000000);
			QTRY_VERIFY2_WITH_TIMEOUT(std::abs(two->bar_now() - (from + by)) <= 1, qPrintable(QStringLiteral("from %1 by %2 to %3").arg(from).arg(by).arg(two->bar_now())), 3000);
			for (snurra_bass_follower *bass : { one, two }) {
				snurra_bass_bar now;
				QTRY_VERIFY2_WITH_TIMEOUT(bass->notes_of(bass->bar_now(), now), qPrintable(QStringLiteral("silent after %1 bars").arg(by)), 1000);
			}
		}
		/* Moved, which stops none of them; and one taken out, by its
		 * button, the other playing on. */
		QVERIFY(rack->move(QStringLiteral("bass2"), -5));
		QCOMPARE(rack->devices(), QStringList({ "bass", "bass2", "drum", "chord", "guitar", "organ", "voice", "drum2" }));
		QVERIFY(!rack->move(QStringLiteral("bass"), -1));
		QVERIFY(one->on() && two->on());
		rack->findChild<QToolButton *>(QStringLiteral("snurra-bass-remove"))->click();
		QTRY_VERIFY(!rack->devices().contains(QStringLiteral("bass")));
		QCOMPARE(rack->follower_as<snurra_bass_follower>("bass2"), two);
		QVERIFY(two->on());
		QCOMPARE(engine->generators(), 8);   /* dying away */
		QTRY_COMPARE_WITH_TIMEOUT(engine->generators(), 7, 8000);
		/* The lowest number free: the first again, its knobs as they were. */
		QCOMPARE(rack->add(QStringLiteral("bass")), QStringLiteral("bass"));
		QCOMPARE(rack->panel(QStringLiteral("bass"))->value("density"), 50);
		QVERIFY(!rack->panel(QStringLiteral("bass"))->on());
		while (int(rack->devices().size()) < snurra_follower_rack::MOST) QVERIFY(!rack->add(QStringLiteral("drum")).isEmpty());
		QVERIFY(rack->add(QStringLiteral("drum")).isEmpty());
		QVERIFY(!rack->findChild<QToolButton *>(QStringLiteral("snurra-followers-add"))->isEnabled());
		for (int n = 3; rack->devices().contains(QStringLiteral("drum%1").arg(n)); ++n) QVERIFY(rack->remove(QStringLiteral("drum%1").arg(n)));
	}
	/* The decks gone, their followers leave the engine they shared. */
	QTRY_COMPARE_WITH_TIMEOUT(engine->generators(), 0, 8000);
	{
		snurra_dj again;
		QCOMPARE(again.followers()->devices(), QStringList({ "bass2", "drum", "chord", "guitar", "organ", "voice", "drum2", "bass" }));
		for (const QString &word : again.followers()->devices()) QVERIFY(again.followers()->remove(word));
	}
	{
		/* None is a choice too. */
		snurra_dj none;
		QCOMPARE(none.followers()->devices(), QStringList());
	}
	/* What the settings hold and cannot be: left out. */
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("followers/devices"), QStringLiteral("bass flute bass drum2 bass0"));
	{
		snurra_dj odd;
		QCOMPARE(odd.followers()->devices(), QStringList({ "bass", "drum2" }));
	}
#else
	QSKIP("built without the followers (CONFIG_SNURRA_FOLLOWERS)");
#endif
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The rack wider than tall is a row, taller than wide a stack, each
 * device whole across the other way and none over another; folded, a
 * device is its head, and stays so.
 */
void embed_test::the_rack_is_a_row_or_a_stack_and_folds() {
#ifdef CONFIG_SNURRA_FOLLOWERS
	auto forget = [] {
		for (const char *group : { "followers", "bass", "drum" }) QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QLatin1String(group));
	};
	forget();
	auto clean = qScopeGuard(forget);
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("followers/devices"), QStringLiteral("bass drum bass2"));
	snurra_follower_rack rack(nullptr, nullptr);
	rack.show();
	QVERIFY(QTest::qWaitForWindowExposed(&rack));
	auto device = [&rack](const char *word) { return rack.findChild<QWidget *>(QStringLiteral("snurra-%1-device").arg(QLatin1String(word))); };
	QScrollArea *pane = rack.findChild<QScrollArea *>(QStringLiteral("snurra-follower-devices"));
	QVERIFY(pane && device("bass") && device("drum") && device("bass2"));
	for (const QSize &size : { QSize(1000, 380), QSize(860, 220), QSize(412, 700), QSize(317, 600) }) {
		rack.resize(size);
		QTest::qWait(60);
		QCOMPARE(rack.size(), size);
		const bool row = size.width() > size.height();
		const QString at = QStringLiteral(" at %1 x %2").arg(size.width()).arg(size.height());
		/* Laid out again: the devices' new sizes are set at once, their
		 * places a posted layout later, which under load came past the
		 * 60 ms and found drum over bass (2026-12-24, one run in six on a
		 * shared core after other tests). */
		auto in_order = [&] {
			QRect before;
			for (const char *word : { "bass", "drum", "bass2" }) {
				const QRect here = device(word)->geometry();
				if (before.isValid() && !(row ? here.left() > before.right() : here.top() > before.bottom())) return false;
				before = here;
			}
			return true;
		};
		QTRY_VERIFY2_WITH_TIMEOUT(in_order(), qPrintable(QStringLiteral("not one after another") + at), 3000);
		for (const char *word : { "bass", "drum", "bass2" }) {
			const QRect here = device(word)->geometry();
			/* Whole the way the rack does not scroll. */
			if (row) QVERIFY2(here.height() <= pane->viewport()->height(), qPrintable(QLatin1String(word) + at));
			else QVERIFY2(here.width() <= pane->viewport()->width(), qPrintable(QLatin1String(word) + at));
			/* In a stack every knob is there without a scroll of its own. */
			QScrollArea *knobs = device(word)->findChild<QScrollArea *>(QStringLiteral("snurra-%1-knobs").arg(QLatin1String(word)));
			QVERIFY(knobs);
			/* Once the pane has taken its new height: a turn or two of the
			 * event loop after the rack's. */
			if (!row || size.height() >= 380) QTRY_VERIFY2(knobs->verticalScrollBar()->maximum() == 0, qPrintable(QStringLiteral("%1: %2 hidden%3").arg(QLatin1String(word)).arg(knobs->verticalScrollBar()->maximum()).arg(at)));
			for (QToolButton *one : device(word)->findChildren<QToolButton *>())
				QVERIFY2(device(word)->rect().contains(QRect(one->mapTo(device(word), QPoint()), one->size())), qPrintable(one->objectName() + at));
		}
	}
	/* Folded: shorter in the stack, its knobs away, its switch there. */
	const int high = device("bass")->height();
	QToolButton *fold = rack.findChild<QToolButton *>(QStringLiteral("snurra-bass-fold"));
	fold->click();
	QTRY_VERIFY(device("bass")->height() < high / 3);
	QVERIFY(!rack.findChild<QDial *>(QStringLiteral("snurra-bass-density"))->isVisible());
	QVERIFY(rack.findChild<QToolButton *>(QStringLiteral("snurra-bass-on"))->isVisible());
	{
		snurra_follower_rack again(nullptr, nullptr);
		QVERIFY(again.panel(QStringLiteral("bass"))->folded() && !again.panel(QStringLiteral("drum"))->folded());
	}
	fold->click();
	QTRY_COMPARE(device("bass")->height(), high);
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("bass/folded")));
	/* With no engine to play it, a follower does not say it is on. */
	rack.panel(QStringLiteral("bass"))->set_on(true);
	QVERIFY(!rack.panel(QStringLiteral("bass"))->on());
#else
	QSKIP("built without the followers (CONFIG_SNURRA_FOLLOWERS)");
#endif
}

/*
 * The overview (follower_overview.h): over the rack where there is the
 * height, a lane a device in the rack's order; a name pressed turns it on,
 * a lane pressed brings it into sight. Over a deck of Am F C G, each lane
 * that is on has what it will play, one off has none, and the chord over a
 * bar is the one the pad plays there.
 */
void embed_test::the_racks_overview_shows_every_follower_on_the_bars_to_come() {
#if defined(CONFIG_SNURRA_DJ) && defined(CONFIG_SNURRA_FOLLOWERS)
	QCOMPARE(snurra_chord_name(1u << 9 | 1u << 0 | 1u << 4), QStringLiteral("Am"));
	QCOMPARE(snurra_chord_name(1u << 5 | 1u << 9 | 1u << 0), QStringLiteral("F"));
	QCOMPARE(snurra_chord_name(1u << 7 | 1u << 11 | 1u << 2 | 1u << 5), QStringLiteral("G7"));
	QCOMPARE(snurra_chord_name(1u << 0 | 1u << 4 | 1u << 7 | 1u << 11), QStringLiteral("Cmaj7"));
	QCOMPARE(snurra_chord_name(0), QString());
	auto forget = [] {
		for (const char *group : { "followers", "bass", "drum", "chord", "guitar", "organ", "voice" }) QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QLatin1String(group));
	};
	forget();
	auto clean = qScopeGuard(forget);
	{
		/* Laid out: over the devices where a device's least fits under it. */
		snurra_follower_rack rack(nullptr, nullptr);
		rack.resize(1000, 540);
		rack.show();
		QVERIFY(QTest::qWaitForWindowExposed(&rack));
		snurra_follower_overview *overview = rack.findChild<snurra_follower_overview *>(QStringLiteral("snurra-followers-overview"));
		QVERIFY(overview);
		QTRY_VERIFY(overview->isVisible());
		QScrollArea *pane = rack.findChild<QScrollArea *>(QStringLiteral("snurra-follower-devices"));
		QVERIFY(overview->geometry().bottom() < pane->geometry().top());
		QCOMPARE(overview->height(), overview->sizeHint().height());
		const QStringList words = rack.devices();
		QCOMPARE(words.size(), 6);
		for (int i = 0; i < words.size(); ++i) QVERIFY(overview->rect().contains(overview->lane_rect(i)) && overview->rect().contains(overview->name_rect(i)));
		/* A lane pressed: its device in sight, the pane scrolled to it. */
		QCOMPARE(pane->horizontalScrollBar()->value(), 0);
		QTest::mouseClick(overview, Qt::LeftButton, Qt::NoModifier, overview->lane_rect(int(words.size()) - 1).center());
		QTRY_VERIFY(pane->horizontalScrollBar()->value() > 0);
		/* One more: a lane more, the same height for each. */
		const int high = overview->height();
		QVERIFY(!rack.add(QStringLiteral("bass")).isEmpty());
		QTRY_COMPARE(overview->height() - high, overview->lane_rect(1).top() - overview->lane_rect(0).top());
		/* With the devices' own views there too, as they were without it. */
		for (const QString &word : rack.devices()) QVERIFY2(rack.findChild<QWidget *>(QStringLiteral("snurra-%1-view").arg(word))->isVisible(), qPrintable(word));
		/* Where it would take their views away, it gives way; and too low
		 * for it and a device, the knobs come first. */
		rack.resize(1000, 380);
		QTRY_VERIFY(!overview->isVisible());
		QVERIFY(rack.findChild<QWidget *>(QStringLiteral("snurra-bass-view"))->isVisible());
		rack.resize(1000, 200);
		QTRY_VERIFY(!overview->isVisible());
	}
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("chords.wav"));
	const int played[4][3] = { { 69, 72, 76 }, { 72, 77, 81 }, { 72, 76, 79 }, { 74, 79, 83 } };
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
	snurra_follower_overview *overview = rack->overview();
	const QStringList words = rack->devices();
	/* Turned on by their names in the overview. */
	for (const char *word : { "bass", "drum", "chord" }) {
		const int lane = int(words.indexOf(QLatin1String(word)));
		QVERIFY(lane >= 0);
		QVERIFY(!rack->panel(QLatin1String(word))->on());
		QTest::mouseClick(overview, Qt::LeftButton, Qt::NoModifier, overview->name_rect(lane).center());
		QVERIFY2(rack->panel(QLatin1String(word))->on(), word);
	}
	deck->set_playing(true);
	snurra_chord_follower *chords = rack->follower_as<snurra_chord_follower>("chord");
	QTRY_VERIFY_WITH_TIMEOUT(chords->bar_now() >= 1, 16000);
	QTRY_VERIFY_WITH_TIMEOUT(overview->marks(QStringLiteral("bass")) > 0 && overview->marks(QStringLiteral("drum")) > 0 && overview->marks(QStringLiteral("chord")) > 0, 4000);
	QCOMPARE(overview->marks(QStringLiteral("guitar")), 0);
	QVERIFY(!rack->made(QStringLiteral("guitar")));   /* not made for a view */
	/* The chord over the next bar is the pad's, its root the one played. */
	const char *roots[4] = { "A", "F", "C", "G" };
	const int64_t next = chords->bar_now() + 1;
	snurra_chord_bar bar;
	QTRY_VERIFY_WITH_TIMEOUT(chords->chords_of(next, bar) && bar[0].on, 4000);
	const QString said = overview->chord_of(next, 0);
	QCOMPARE(said, snurra_chord_name(bar[0].mask));
	QVERIFY2(said.startsWith(QLatin1String(roots[next % 4])) && (said.size() == 1 || said[1] == QLatin1Char('m') || said[1].isDigit()), qPrintable(said));
	/* Off by its name again: its lane empty. */
	QTest::mouseClick(overview, Qt::LeftButton, Qt::NoModifier, overview->name_rect(int(words.indexOf(QStringLiteral("bass")))).center());
	QVERIFY(!rack->panel(QStringLiteral("bass"))->on());
	QCOMPARE(overview->marks(QStringLiteral("bass")), 0);
#else
	QSKIP("built without the decks view or the followers");
#endif
}

/*
 * A follower's knobs: each one's value read where its word is while it is
 * turned, as a person reads it -- a note, bars, a side of the middle --
 * the word lit while it is turned from its default; reset puts every knob
 * and the instrument back, keeping nothing, and leaves the level.
 */
void embed_test::a_followers_knobs_say_their_values_and_reset() {
#ifdef CONFIG_SNURRA_FOLLOWERS
	auto forget = [] {
		for (const char *group : { "followers", "bass" }) QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QLatin1String(group));
	};
	forget();
	auto clean = qScopeGuard(forget);
	snurra_follower_rack rack(nullptr, nullptr);
	rack.resize(1000, 460);
	rack.show();
	QVERIFY(QTest::qWaitForWindowExposed(&rack));
	snurra_follower_panel *bass = rack.panel(QStringLiteral("bass"));
	QAbstractSlider *busy = rack.findChild<QAbstractSlider *>(QStringLiteral("snurra-bass-density"));
	QLabel *said = rack.findChild<QLabel *>(QStringLiteral("snurra-bass-density-said"));
	QToolButton *reset = bass->reset_button();
	QVERIFY(busy && said && reset && reset->objectName() == QStringLiteral("snurra-bass-reset"));
	/* As made: nothing to reset, nothing kept, the word as it is. */
	QVERIFY(!reset->isEnabled());
	QCOMPARE(said->text(), QStringLiteral("BUSY"));
	const QColor plain = said->palette().color(QPalette::WindowText);
	QVERIFY(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).childGroups().indexOf(QStringLiteral("bass")) < 0);
	const int home = busy->value();
	busy->setValue(home == 70 ? 71 : 70);
	const QString value = QString::number(busy->value());
	QCOMPARE(said->text(), value);
	QVERIFY(busy->toolTip().contains(value));
	QVERIFY(reset->isEnabled());
	QTRY_COMPARE_WITH_TIMEOUT(said->text(), QStringLiteral("BUSY"), 3000);
	QVERIFY(said->palette().color(QPalette::WindowText) != plain);
	/* Read as a person reads them. */
	rack.findChild<QAbstractSlider *>(QStringLiteral("snurra-bass-lowest"))->setValue(40);
	QCOMPARE(bass->value_text("lowest"), QStringLiteral("E2"));
	rack.findChild<QAbstractSlider *>(QStringLiteral("snurra-bass-push"))->setValue(-30);
	QCOMPARE(bass->value_text("push"), QStringLiteral("-30"));
	rack.findChild<QAbstractSlider *>(QStringLiteral("snurra-bass-phrase"))->setValue(2);
	QCOMPARE(bass->value_text("phrase"), QStringLiteral("4"));
	QComboBox *voice = rack.findChild<QComboBox *>(QStringLiteral("snurra-bass-voice"));
	voice->setCurrentIndex(2);
	QAbstractSlider *level = bass->slider("level");
	level->setValue(33);
	/* Reset: all back but the level, and nothing of them kept. */
	reset->click();
	QCOMPARE(busy->value(), home);
	QCOMPARE(voice->currentIndex(), 0);
	QCOMPARE(level->value(), 33);
	QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
	for (const char *key : { "bass/density", "bass/lowest", "bass/push", "bass/phrase", "bass/voice" }) QVERIFY2(!kept.contains(QLatin1String(key)), key);
	QCOMPARE(kept.value(QStringLiteral("bass/level")).toInt(), 33);
	QVERIFY(!reset->isEnabled());
	QCOMPARE(said->palette().color(QPalette::WindowText), plain);
	/* The level is the mix's: it alone leaves reset with nothing to do. */
	QVERIFY(!bass->reset());
#else
	QSKIP("built without the followers (CONFIG_SNURRA_FOLLOWERS)");
#endif
}

/*
 * A word lit over a turned knob, and the overview's names of followers
 * that are off, read on a light desktop as on a dark one: lit in the
 * highlight made lighter, a turned knob's word was a pale blue on pale
 * grey, and the names and a device's view's "Off" in the disabled text
 * all but white on white (seen on a virtual screen, 2026-12-24). Each at 3 to 1 at least, WCAG's for
 * large or bold text, so short of the 4.5 for body text a small word is
 * not held to.
 */
void embed_test::a_followers_words_read_on_a_light_and_a_dark_desktop() {
#ifdef CONFIG_SNURRA_FOLLOWERS
	auto forget = [] {
		for (const char *group : { "followers", "bass" }) QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QLatin1String(group));
	};
	forget();
	auto clean = qScopeGuard(forget);
	const QPalette was = QApplication::palette();
	auto restore = qScopeGuard([was] { QApplication::setPalette(was); });
	for (const bool dark : { false, true }) {
		QApplication::setPalette(dark ? qtkit_dark_palette() : QApplication::style()->standardPalette());
		snurra_follower_rack rack(nullptr, nullptr);
		rack.resize(1000, 700);
		rack.show();
		QVERIFY(QTest::qWaitForWindowExposed(&rack));
		QAbstractSlider *busy = rack.findChild<QAbstractSlider *>(QStringLiteral("snurra-bass-density"));
		QLabel *said = rack.findChild<QLabel *>(QStringLiteral("snurra-bass-density-said"));
		QVERIFY(busy && said);
		busy->setValue(busy->value() == 70 ? 71 : 70);
		const QColor lit = said->palette().color(QPalette::WindowText), ground = said->palette().color(QPalette::Window);
		QVERIFY2(contrast_of(lit, ground) >= 3, qPrintable(QStringLiteral("%1: a lit word %2 on %3, %4 to 1").arg(dark ? "dark" : "light", lit.name(), ground.name()).arg(contrast_of(lit, ground), 0, 'f', 2)));
		snurra_follower_overview *overview = rack.findChild<snurra_follower_overview *>();
		QVERIFY(overview && overview->isVisible());
		const QImage drawn = overview->grab().toImage();
		const QColor base = overview->palette().color(QPalette::Base);
		/* The name's own part, above the level's line under it. */
		const QColor name = most_off(drawn, overview->name_rect(0).adjusted(2, 1, -2, -4), base);
		QVERIFY2(contrast_of(name, base) >= 3, qPrintable(QStringLiteral("%1: a name off %2 on %3, %4 to 1").arg(dark ? "dark" : "light", name.name(), base.name()).arg(contrast_of(name, base), 0, 'f', 2)));
		/* And a device's own view saying it is off. */
		QWidget *view = rack.findChild<QWidget *>(QStringLiteral("snurra-bass-view"));
		QVERIFY(view && view->isVisible());
		const QColor off = most_off(view->grab().toImage(), view->rect(), base);
		QVERIFY2(contrast_of(off, base) >= 3, qPrintable(QStringLiteral("%1: \"Off\" %2 on %3, %4 to 1").arg(dark ? "dark" : "light", off.name(), base.name()).arg(contrast_of(off, base), 0, 'f', 2)));
	}
	forget();
#else
	QSKIP("built without the followers (CONFIG_SNURRA_FOLLOWERS)");
#endif
}

/*
 * The overview's names are lit while their followers are on: turned on by
 * its own switch with no deck playing, the bass was drawn off until a
 * deck played -- the overview drew itself again only while one did (seen
 * 2026-12-24). And a level moved shows on the line under its name.
 */
void embed_test::the_racks_overview_is_drawn_again_when_a_follower_is_turned_on() {
#ifdef CONFIG_SNURRA_FOLLOWERS
	auto forget = [] {
		for (const char *group : { "followers", "bass" }) QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QLatin1String(group));
	};
	forget();
	auto clean = qScopeGuard(forget);
	snurra_follower_rack rack(nullptr, nullptr);
	rack.resize(1000, 700);
	rack.show();
	QVERIFY(QTest::qWaitForWindowExposed(&rack));
	snurra_follower_overview *overview = rack.findChild<snurra_follower_overview *>();
	QVERIFY(overview && overview->isVisible());
	struct counter : QObject {
		int paints = 0;
		bool eventFilter(QObject *, QEvent *event) override {
			if (event->type() == QEvent::Paint) ++paints;
			return false;
		}
	} painted;
	overview->installEventFilter(&painted);
	QTest::qWait(150);
	painted.paints = 0;
	/* No engine: the switch goes back off, and is drawn so twice. */
	rack.panel(QStringLiteral("bass"))->on_button()->click();
	QTRY_VERIFY_WITH_TIMEOUT(painted.paints > 0, 1000);
	painted.paints = 0;
	rack.panel(QStringLiteral("bass"))->slider("level")->setValue(20);
	QTRY_VERIFY_WITH_TIMEOUT(painted.paints > 0, 1000);
#else
	QSKIP("built without the followers (CONFIG_SNURRA_FOLLOWERS)");
#endif
}

/*
 * A knob's name on its face reads on the face the style draws, on a dark
 * desktop as on a light one, and fits it: the decks' "mix" and "tone"
 * were white on the light grey face Fusion draws on a dark desktop, and
 * the sound pads' "Hardness" ran off its knob (seen 2026-12-24).
 */
void embed_test::a_knobs_caption_reads_on_its_face_and_fits_it() {
	const QPalette was = QApplication::palette();
	auto restore = qScopeGuard([was] { QApplication::setPalette(was); });
	for (const bool dark : { false, true }) {
		QApplication::setPalette(dark ? qtkit_dark_palette() : QApplication::style()->standardPalette());
		QWidget window;
		snurra_knob *knob = new snurra_knob(&window);
		knob->setFixedSize(44, 44);
		window.resize(60, 60);
		window.show();
		QVERIFY(QTest::qWaitForWindowExposed(&window));
		/* The face as drawn with no word on it. */
		const QColor face = knob->grab().toImage().pixelColor(22, 22);
		knob->set_caption(QStringLiteral("Hardness"));
		const QColor caption = knob->caption_colour();
		QVERIFY2(contrast_of(caption, face) >= 3, qPrintable(QStringLiteral("%1: the caption %2 on a face %3, %4 to 1").arg(dark ? "dark" : "light", caption.name(), face.name()).arg(contrast_of(caption, face), 0, 'f', 2)));
		const int wide = QFontMetrics(knob->caption_font()).horizontalAdvance(QStringLiteral("Hardness"));
		QVERIFY2(wide <= 44, qPrintable(QStringLiteral("\"Hardness\" %1 wide on a knob of 44").arg(wide)));
	}
}

/*
 * A deck's effect knobs say their values as the followers' do
 * (snurra_knob::set_shows_value): turned, the value on the face in place
 * of its word for a moment, the word lit while it stands away from where
 * it was made, drawn so on the face; the reset offered then, and only
 * then, puts every one back.
 */
void embed_test::an_effects_knobs_say_their_values_and_reset() {
#ifdef CONFIG_SNURRA_FX
	snurra_fx_panel panel;
	panel.resize(600, 200);
	panel.show();
	QVERIFY(QTest::qWaitForWindowExposed(&panel));
	snurra_knob *amount = nullptr, *low = nullptr;
	for (snurra_knob *one : panel.findChildren<snurra_knob *>()) {
		if (one->accessibleName() == QStringLiteral("Effect amount")) amount = one;
		if (one->accessibleName() == QStringLiteral("Effects on the lows")) low = one;
	}
	QToolButton *reset = panel.findChild<QToolButton *>(QStringLiteral("snurra-fx-reset"));
	QVERIFY(amount && low && reset);
	QVERIFY(amount->shows_value());
	QCOMPARE(amount->shown(), QStringLiteral("mix"));
	QVERIFY(!amount->lit());
	QVERIFY(!reset->isEnabled());
	const QImage plain = amount->grab().toImage();
	amount->setValue(75);
	QCOMPARE(amount->shown(), QStringLiteral("75"));
	QVERIFY(amount->lit());
	QVERIFY(reset->isEnabled());
	/* The moment over, its word again, lit -- and drawn otherwise than
	 * the plain word was. */
	QTRY_COMPARE_WITH_TIMEOUT(amount->shown(), QStringLiteral("mix"), 3000);
	QVERIFY(amount->lit());
	QVERIFY(amount->grab().toImage() != plain);
	low->setValue(40);
	QCOMPARE(low->shown(), QStringLiteral("40"));
	QVERIFY(panel.reset());
	QCOMPARE(amount->value(), 50);
	QCOMPARE(low->value(), 100);
	QVERIFY(!amount->lit() && !low->lit());
	QCOMPARE(amount->shown(), QStringLiteral("mix"));
	QVERIFY(!reset->isEnabled());
	QVERIFY(!panel.reset());
#else
	QSKIP("built without the effects (CONFIG_SNURRA_FX)");
#endif
}

/*
 * A deck's effect turned off ends as its release choice says
 * (snurra_fx::release): "rings", the default, as ever; "brake", played
 * out by the unit -- and not at all where it was not on.
 */
void embed_test::an_effect_turned_off_is_released_as_chosen() {
#ifdef CONFIG_SNURRA_FX
	snurra_fx chosen(48000), pads(48000);
	snurra_fx_panel panel;
	panel.bind([&chosen, &pads](int unit) -> snurra_fx & { return unit == 0 ? chosen : pads; }, [] { return true; });
	panel.show();
	QVERIFY(QTest::qWaitForWindowExposed(&panel));
	snurra_choice *end = panel.findChild<snurra_choice *>(QStringLiteral("snurra-fx-end"));
	QToolButton *on = nullptr;
	for (QToolButton *one : panel.findChildren<QToolButton *>())
		if (one->accessibleName() == QStringLiteral("Effect on")) on = one;
	QVERIFY(end && on && end->isVisible());
	QCOMPARE(end->currentText(), QStringLiteral("rings"));
	std::vector<float> frames(2 * 4096, 0.25f);
	auto play = [&chosen, &frames] { chosen.process(frames.data(), 4096, 24000, -1); };
	for (const bool brake : { false, true }) {
		end->setCurrentIndex(brake ? end->findText(QStringLiteral("brake")) : 0);
		on->click();
		QVERIFY(chosen.on());
		play();
		on->click();
		QVERIFY(!chosen.on());
		play();
		QCOMPARE(chosen.releasing(), brake);
	}
#else
	QSKIP("built without the effects (CONFIG_SNURRA_FX)");
#endif
}

/*
 * A deck's effect chained (project.md #fx-chain): two more effects after
 * it, shown by "chain", each on and turned of its own, the unit's switch
 * and mix over them; folded away, off. Nothing made of a link never
 * turned on.
 */
void embed_test::an_effects_chain_is_two_more_under_its_switch_and_mix() {
#ifdef CONFIG_SNURRA_FX
	snurra_fx chosen(48000), pads(48000);
	snurra_fx_panel panel;
	panel.bind([&chosen, &pads](int unit) -> snurra_fx & { return unit == 0 ? chosen : pads; }, [] { return true; });
	panel.resize(900, 200);
	panel.show();
	QVERIFY(QTest::qWaitForWindowExposed(&panel));
	QToolButton *on = nullptr;
	for (QToolButton *one : panel.findChildren<QToolButton *>())
		if (one->accessibleName() == QStringLiteral("Effect on")) on = one;
	QToolButton *chain = panel.findChild<QToolButton *>(QStringLiteral("snurra-fx-chain"));
	QToolButton *second = panel.findChild<QToolButton *>(QStringLiteral("snurra-fx-link-on-2"));
	QToolButton *third = panel.findChild<QToolButton *>(QStringLiteral("snurra-fx-link-on-3"));
	snurra_knob *amount = panel.findChild<snurra_knob *>(QStringLiteral("snurra-fx-link-amount-2"));
	snurra_choice *kind = panel.findChild<snurra_choice *>(QStringLiteral("snurra-fx-link-kind-3"));
	QVERIFY(on && chain && second && third && amount && kind);
	QVERIFY(chain->isVisible() && !second->isVisible() && !panel.chain_shown());
	on->click();
	QVERIFY(chosen.on());
	QVERIFY(!chosen.linked(0) && !chosen.linked(1));
	/* Shown: the two, an echo into a room into a low pass where nothing
	 * was chosen; the second on, as loud as its knob under the mix. */
	chain->click();
	QVERIFY(panel.chain_shown() && second->isVisible() && third->isVisible() && amount->isVisible());
	QVERIFY(!chosen.linked(0));
	second->click();
	QVERIFY(chosen.linked(0));
	QVERIFY(chosen.linked(0)->on());
	QCOMPARE(chosen.linked(0)->kind(), snurra_fx::reverb);
	QCOMPARE(chosen.linked(0)->amount(), 0.25f);
	QVERIFY(!chosen.linked(1));
	third->click();
	QCOMPARE(chosen.linked(1)->kind(), snurra_fx::low_pass);
	kind->setCurrentIndex(kind->findData(int(snurra_fx::crush)));
	QCOMPARE(chosen.linked(1)->kind(), snurra_fx::crush);
	amount->setValue(100);
	QCOMPARE(chosen.linked(0)->amount(), 0.5f);
	QVERIFY(amount->lit());
	QVERIFY(panel.reset());
	QCOMPARE(amount->value(), 50);
	/* The unit's switch over them all. */
	on->click();
	QVERIFY(!chosen.on() && !chosen.linked(0)->on() && !chosen.linked(1)->on());
	on->click();
	QVERIFY(chosen.linked(0)->on() && chosen.linked(1)->on());
	/* Folded away: off, out of sight. */
	chain->click();
	QVERIFY(!panel.chain_shown() && !second->isVisible());
	QVERIFY(!chosen.linked(0)->on() && !chosen.linked(1)->on());
	QVERIFY(chosen.on());
	/* Every control of it named, for a screen reader. */
	for (QWidget *one : { static_cast<QWidget *>(chain), static_cast<QWidget *>(second), static_cast<QWidget *>(amount), static_cast<QWidget *>(kind) })
		QVERIFY(!one->accessibleName().isEmpty());
	/* A finger's: its boxes would be a phone's two lines more, so it is on
	 * the switch's menu, held -- each effect of it, how much -- and so is
	 * how the effect ends. A sign on the switch says there is more. */
	panel.set_touch(true);
	QVERIFY(!chain->isVisible());
	QCOMPARE(on->text(), QStringLiteral("FX"));
	auto choose = [on](const QString &menu, const QString &begins) {
		QMenu *open = nullptr;
		if (!QTest::qWaitFor([&] { return (open = on->findChild<QMenu *>(menu)) != nullptr; }, 3000)) return false;
		for (QAction *one : open->actions()) {
			if (!one->text().startsWith(begins)) continue;
			one->trigger();
			open->close();
			return QTest::qWaitFor([&] { return on->findChild<QMenu *>(menu) == nullptr; }, 3000);
		}
		return false;
	};
	const bool sounding = on->isChecked();
	QTest::mousePress(on, Qt::LeftButton);
	QTRY_VERIFY_WITH_TIMEOUT(on->findChild<QMenu *>(QStringLiteral("snurra-fx-menu")), 3000);
	QTest::mouseRelease(on, Qt::LeftButton);
	QCOMPARE(on->isChecked(), sounding);   /* held for its menu, not switched */
	QVERIFY(choose(QStringLiteral("snurra-fx-menu"), QStringLiteral("FX 2: none")));
	QVERIFY(choose(QStringLiteral("snurra-fx-link-menu"), QStringLiteral("FX 2: ")));
	QVERIFY(panel.chain_shown() && !second->isVisible() && !amount->isVisible());
	QCOMPARE(on->text(), QStringLiteral("FX+"));
	QVERIFY(chosen.linked(0)->on() && !chosen.linked(1)->on());
	emit on->customContextMenuRequested(QPoint());
	QVERIFY(choose(QStringLiteral("snurra-fx-menu"), QStringLiteral("FX 2: ")));
	QVERIFY(choose(QStringLiteral("snurra-fx-link-menu"), QStringLiteral("100")));
	QCOMPARE(chosen.linked(0)->amount(), 0.5f);
	emit on->customContextMenuRequested(QPoint());
	QVERIFY(choose(QStringLiteral("snurra-fx-menu"), QStringLiteral("brake")));
	QCOMPARE(panel.findChild<snurra_choice *>(QStringLiteral("snurra-fx-end"))->currentText(), QStringLiteral("brake"));
	std::vector<float> frames(2 * 4096, 0.25f);
	chosen.process(frames.data(), 4096, 24000, -1);
	on->click();
	chosen.process(frames.data(), 4096, 24000, -1);
	QVERIFY(chosen.releasing());
	emit on->customContextMenuRequested(QPoint());
	QVERIFY(choose(QStringLiteral("snurra-fx-menu"), QStringLiteral("FX 2: ")));
	QVERIFY(choose(QStringLiteral("snurra-fx-link-menu"), QStringLiteral("FX 2: ")));
	QVERIFY(!panel.chain_shown());
	QCOMPARE(on->text(), QStringLiteral("FX"));
#else
	QSKIP("built without the effects (CONFIG_SNURRA_FX)");
#endif
}

/*
 * A unit and its chain kept across a start (project.md #fx-chain): a
 * panel untouched keeps nothing; what a hand sets away from the usual is
 * kept and comes back in the next panel of that place, heard as it was
 * once its switch is on; set back, it is forgotten. The switch is never
 * kept. And the decks' and the master's panels each keep their own.
 */
void embed_test::an_effects_chain_is_kept_across_a_start_only_where_set() {
#ifdef CONFIG_SNURRA_FX
	const QString group = QStringLiteral("effects/test_deck");
	auto kept_keys = [&group] {
		QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
		kept.beginGroup(group);
		return kept.allKeys();
	};
	auto find = [](snurra_fx_panel &panel) {
		struct found_t {
			QToolButton *on = nullptr, *chain, *second, *third;
			snurra_choice *kind = nullptr, *third_kind, *beats = nullptr;
			snurra_knob *amount = nullptr, *second_amount;
		} f;
		for (QToolButton *one : panel.findChildren<QToolButton *>())
			if (one->accessibleName() == QStringLiteral("Effect on")) f.on = one;
		for (snurra_choice *one : panel.findChildren<snurra_choice *>()) {
			if (one->accessibleName() == QStringLiteral("Effect")) f.kind = one;
			if (one->accessibleName() == QStringLiteral("Effect beats")) f.beats = one;
		}
		for (snurra_knob *one : panel.findChildren<snurra_knob *>())
			if (one->accessibleName() == QStringLiteral("Effect amount")) f.amount = one;
		f.chain = panel.findChild<QToolButton *>(QStringLiteral("snurra-fx-chain"));
		f.second = panel.findChild<QToolButton *>(QStringLiteral("snurra-fx-link-on-2"));
		f.third = panel.findChild<QToolButton *>(QStringLiteral("snurra-fx-link-on-3"));
		f.third_kind = panel.findChild<snurra_choice *>(QStringLiteral("snurra-fx-link-kind-3"));
		f.second_amount = panel.findChild<snurra_knob *>(QStringLiteral("snurra-fx-link-amount-2"));
		return f;
	};
	{
		snurra_fx_panel panel;
		panel.keep_as(group);
		const auto f = find(panel);
		QVERIFY(f.on && f.chain && f.second && f.third && f.third_kind && f.second_amount && f.kind && f.beats && f.amount);
		/* Its switch alone, and what is at the usual: nothing kept. */
		f.on->click();
		f.on->click();
		QVERIFY2(kept_keys().isEmpty(), qPrintable(kept_keys().join(QLatin1Char(' '))));
		f.kind->setCurrentIndex(f.kind->findData(int(snurra_fx::high_pass)));
		f.amount->setValue(80);
		f.beats->setCurrentIndex(f.beats->findText(QStringLiteral("1/2")));
		f.chain->click();
		f.second->click();
		f.second_amount->setValue(70);
		f.third->click();
		f.third_kind->setCurrentIndex(f.third_kind->findData(int(snurra_fx::crush)));
		f.on->click();   /* on as it goes: on is not kept */
	}
	QStringList keys = kept_keys();
	keys.sort();
	QCOMPARE(keys.join(QLatin1Char(' ')), QStringLiteral("amount beats chain kind link2/amount link2/on link3/kind link3/on"));
	{
		snurra_fx chosen(48000), pads(48000);
		snurra_fx_panel panel;
		panel.keep_as(group);
		panel.bind([&chosen, &pads](int unit) -> snurra_fx & { return unit == 0 ? chosen : pads; }, [] { return false; });
		const auto f = find(panel);
		QVERIFY(!f.on->isChecked() && !chosen.on());
		QVERIFY(panel.chain_shown() && f.second->isChecked() && f.third->isChecked());
		f.on->click();
		QCOMPARE(chosen.kind(), snurra_fx::high_pass);
		QCOMPARE(chosen.amount(), 0.8f);
		QCOMPARE(chosen.beats(), 0.5f);
		QVERIFY(chosen.linked(0) && chosen.linked(0)->on() && chosen.linked(1) && chosen.linked(1)->on());
		QCOMPARE(chosen.linked(0)->kind(), snurra_fx::reverb);
		QCOMPARE(chosen.linked(0)->amount(), 0.7f * 0.8f);
		QCOMPARE(chosen.linked(1)->kind(), snurra_fx::crush);
		/* Set back, forgotten: the reset's knobs and beats, the chain's
		 * effect, the chain folded away. */
		QVERIFY(panel.reset());
		f.third_kind->setCurrentIndex(f.third_kind->findData(int(snurra_fx::low_pass)));
		f.chain->click();
		f.second->click();
		f.third->click();
		f.kind->setCurrentIndex(1);
		QVERIFY2(kept_keys().isEmpty(), qPrintable(kept_keys().join(QLatin1Char(' '))));
	}
#ifdef CONFIG_SNURRA_DJ
	/* The decks' and the master's, each in a place of its own. */
	QTemporaryDir runtime;
	qputenv("SNURRA_RUNTIME_DIR", runtime.path().toLocal8Bit());
	auto as_it_was = qScopeGuard([] { qunsetenv("SNURRA_RUNTIME_DIR"); });
	auto panels = [](snurra_dj &dj) {
		return std::pair{ static_cast<snurra_fx_panel *>(dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"))->findChild<snurra_fx_panel *>()),
			          dj.findChild<snurra_fx_panel *>(QStringLiteral("snurra-master-fx")) };
	};
	{
		snurra_dj dj;
		dj.resize(1400, 900);
		auto [deck, master] = panels(dj);
		QVERIFY(deck && master);
		find(*deck).kind->setCurrentIndex(find(*deck).kind->findData(int(snurra_fx::reverb)));
		find(*master).chain->click();
		find(*master).second->click();
	}
	{
		snurra_dj dj;
		dj.resize(1400, 900);
		auto [deck, master] = panels(dj);
		QVERIFY(deck && master);
		QCOMPARE(snurra_fx::kind_t(find(*deck).kind->currentData().toInt()), snurra_fx::reverb);
		QVERIFY(!deck->chain_shown());
		QVERIFY(master->chain_shown() && find(*master).second->isChecked());
		QCOMPARE(snurra_fx::kind_t(find(*master).kind->currentData().toInt()), snurra_fx::echo);
		snurra_fx_panel *a = static_cast<snurra_fx_panel *>(dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_fx_panel *>());
		QCOMPARE(snurra_fx::kind_t(find(*a).kind->currentData().toInt()), snurra_fx::echo);
	}
#endif
#else
	QSKIP("built without the effects (CONFIG_SNURRA_FX)");
#endif
}

/*
 * The X-Y surface's eighths show on a dark desktop: drawn in the palette's
 * Mid, which a dark palette makes as dark as the ground, they were not
 * there at all (seen 2026-12-24).
 */
void embed_test::the_touch_pads_eighths_show_on_a_dark_desktop() {
#ifdef CONFIG_SNURRA_DJ
	const QPalette was = QApplication::palette();
	auto restore = qScopeGuard([was] { QApplication::setPalette(was); });
	for (const bool dark : { false, true }) {
		QApplication::setPalette(dark ? qtkit_dark_palette() : QApplication::style()->standardPalette());
		snurra_touch_pad pad;
		pad.resize(400, 340);
		pad.show();
		QVERIFY(QTest::qWaitForWindowExposed(&pad));
		QWidget *surface = pad.surface_widget();
		const QImage drawn = surface->grab().toImage();
		const QColor base = surface->palette().color(QPalette::Base);
		/* An eighth's line, away from the cross where the finger last was. */
		const int x = surface->width() / 8, y = surface->height() / 8 + 5;
		const QColor line = most_off(drawn, QRect(x - 1, y, 3, 1), base);
		QVERIFY2(contrast_of(line, base) >= 1.4, qPrintable(QStringLiteral("%1: the eighths %2 on %3, %4 to 1").arg(dark ? "dark" : "light", line.name(), base.name()).arg(contrast_of(line, base), 0, 'f', 2)));
	}
#endif
}

/*
 * The drawer (follower_drawer.h): pulled out by its handle over the decks
 * beside the mixer, in line with the channels' faders; its strips are the
 * rack's own controls, either moving the other; a device added has a
 * strip, and one taken out none; away with the mixer on a phone.
 */
void embed_test::the_followers_levels_pull_out_beside_the_mixer() {
#if defined(CONFIG_SNURRA_DJ) && defined(CONFIG_SNURRA_FOLLOWERS)
	auto forget = [] {
		for (const char *group : { "followers", "bass", "bass2" }) QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QLatin1String(group));
	};
	forget();
	auto clean = qScopeGuard(forget);
	{
		snurra_dj dj;
		dj.resize(1200, 760);
		dj.show();
		QVERIFY(QTest::qWaitForWindowExposed(&dj));
		QWidget *mixer = dj.findChild<QWidget *>(QStringLiteral("snurra-mixer"));
		QToolButton *handle = dj.findChild<QToolButton *>(QStringLiteral("snurra-follower-drawer-handle"));
		QWidget *drawer = dj.findChild<QWidget *>(QStringLiteral("snurra-follower-drawer"));
		QVERIFY(mixer && handle && drawer);
		QTRY_VERIFY(handle->isVisible() && !drawer->isVisible());
		handle->click();
		QTRY_VERIFY(drawer->isVisible());
		QTest::qWait(60);
		const QRect beside(mixer->mapTo(&dj, QPoint()), mixer->size()), out = drawer->geometry();
		QVERIFY2(out.left() == beside.right() + 1 || out.right() == beside.left() - 1, qPrintable(QStringLiteral("%1..%2 beside %3..%4").arg(out.left()).arg(out.right()).arg(beside.left()).arg(beside.right())));
		QVERIFY(out.left() > beside.right() && handle->mapTo(&dj, QPoint()).x() > beside.center().x());
		QVERIFY(out.top() == beside.top() && out.height() == beside.height() && dj.rect().contains(out));
		auto named = [&dj](const char *name) { return dj.findChild<QAbstractSlider *>(QString::fromLatin1(name)); };
		QAbstractSlider *strip = named("snurra-bass-strip-level"), *level = named("snurra-bass-level");
		QVERIFY(strip && level && strip->value() == level->value());
		/* Long: more than half the drawer. */
		QVERIFY2(strip->height() > out.height() / 2, qPrintable(QString::number(strip->height())));
		strip->setValue(33);
		QCOMPARE(level->value(), 33);
		level->setValue(44);
		QCOMPARE(strip->value(), 44);
		QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("bass/level")).toInt(), 44);
		named("snurra-bass-strip-dynamics")->setValue(70);
		QCOMPARE(named("snurra-bass-dynamics")->value(), 70);
		/* On there is on in the rack, and heard so. */
		QToolButton *on = dj.findChild<QToolButton *>(QStringLiteral("snurra-bass-strip-on"));
		on->click();
		QVERIFY(dj.followers()->panel(QStringLiteral("bass"))->on());
		QCOMPARE(dj.followers()->follower(QStringLiteral("bass"))->dynamics(), 0.7f);
		dj.followers()->panel(QStringLiteral("bass"))->set_on(false);
		QVERIFY(!on->isChecked());
		QVERIFY(!dj.followers()->add(QStringLiteral("bass")).isEmpty());
		QVERIFY(named("snurra-bass2-strip-level"));
		QVERIFY(dj.followers()->remove(QStringLiteral("bass2")));
		QTRY_VERIFY(!named("snurra-bass2-strip-level"));
		/* The window made narrow enough for a phone: away with the mixer. */
		dj.resize(412, 760);
		QTRY_VERIFY(!mixer->isVisible() && !drawer->isVisible());
		dj.resize(1200, 760);
		QTRY_VERIFY(mixer->isVisible() && drawer->isVisible());
	}
	snurra_dj again;
	QVERIFY(again.findChild<QToolButton *>(QStringLiteral("snurra-follower-drawer-handle"))->isChecked());
#else
	QSKIP("built without the decks view or the followers");
#endif
}

/*
 * "Dynamics" (follower.h): with the music at its usual loudness a
 * follower sounds as it does without; with the music 20 dB down, at 1 it
 * is 20 dB down with it, at a half 10, at 0 as it was; with none, gone.
 */
void embed_test::dynamics_takes_a_follower_down_with_the_music() {
#ifdef CONFIG_SNURRA_FOLLOWERS
	struct steady : snurra_follower {
		steady() : snurra_follower("other", true) {}
		~steady() override { stop(); }
		void take_asked() override {}
		void forget() override {}
		void hear(int64_t, const float *, int64_t, const float *, int64_t, int) override {}
		bool heard(int64_t) const override { return true; }
		void forget_before(int64_t) override {}
		void fill_in(int64_t, const lead_t &, const snurra_fill &, const std::array<uint32_t, 16> *, std::array<uint32_t, 16> &) override {}
		void land(int64_t, const lead_t &, std::array<uint32_t, 16> &) override {}
		void arrange(snurra_playing, std::array<uint32_t, 16> &) override {}
		std::array<uint32_t, 16> compose(int64_t, const lead_t &) override { return {}; }
		void begin_step(int64_t, uint32_t, int, int) override {}
		double act(double, int) override { return NEVER; }
		void let_go() override {}
		void sound(float *out, int frames, int) override {
			for (int i = 0; i < 2 * frames; ++i) out[i] += 0.5f;
		}
	};
	auto heard = [](float dynamics, float power) {
		steady one;
		one.set_dynamics(dynamics);
		std::vector<float> out(2 * 3000);
		for (int block = 0; block < 100; ++block) {
			std::fill(out.begin(), out.end(), 0.0f);
			one.music(power, 3000, 48000);
			one.render_add(out.data(), 3000, 48000, block * 62500);
		}
		return out.back();
	};
	const float usual = 0.117f;
	QCOMPARE(heard(0, usual), 0.5f);
	QCOMPARE(heard(0, 0), 0.5f);
	QVERIFY2(std::abs(heard(1, usual) - 0.5f) < 0.01f, qPrintable(QString::number(heard(1, usual))));
	QVERIFY2(std::abs(heard(1, usual / 100) - 0.05f) < 0.005f, qPrintable(QString::number(heard(1, usual / 100))));
	QVERIFY2(std::abs(heard(0.5f, usual / 100) - 0.158f) < 0.01f, qPrintable(QString::number(heard(0.5f, usual / 100))));
	QVERIFY(heard(1, 0) < 1e-4f);
	QVERIFY(heard(1, usual * 100) < 1.01f);
#else
	QSKIP("built without the followers (CONFIG_SNURRA_FOLLOWERS)");
#endif
}

/*
 * The search over a library of the holder's size, under folders, where a
 * letter held the window for 30 s (2026-12-16): the tree was remade for
 * each run of rows the search took out. Each within a second, on a
 * machine much slower than it needs to be.
 */
void embed_test::a_letter_typed_over_ten_thousand_tunes_is_quick() {
	QTemporaryDir dir;
	const QStringList words{ "love", "night", "groove", "remix", "house", "live", "Bob", "funk", "sun", "baby", "disco", "original", "mix", "dub", "soul" };
	int with_love = 0;
	for (int i = 0; i < 10000; ++i) {
		const QString folder = dir.path() + QStringLiteral("/%1").arg(i / 12);
		if (i % 12 == 0) QVERIFY(QDir().mkpath(folder));
		const QString name = QStringLiteral("%1 - %2 %3.mp3").arg(i).arg(words[i * 7 % 15], words[i * 3 % 13]);
		with_love += name.contains(QLatin1String("love"));
		QFile file(folder + QLatin1Char('/') + name);
		QVERIFY(file.open(QIODevice::WriteOnly));
	}
	snurra_library library(dir.path());
	library.show();
	QTRY_VERIFY_WITH_TIMEOUT(!library.scanning(), 30000);
	for (snurra_library::view_t view : { snurra_library::list_view, snurra_library::tree_view, snurra_library::folder_view }) {
		library.set_view(view);
		for (const char *typed : { "l", "love", "", "bob sun", "" }) {
			QElapsedTimer took;
			took.start();
			library.set_search(QString::fromLatin1(typed));
			QCoreApplication::processEvents();
			QVERIFY2(took.elapsed() < 1000, qPrintable(QStringLiteral("\"%1\" took %2 ms in view %3").arg(QLatin1String(typed)).arg(took.elapsed()).arg(view)));
			if (view != snurra_library::folder_view && qstrcmp(typed, "love") == 0) QCOMPARE(int(library.shown().size()), with_love);
		}
	}
}

/*
 * A tune's tags coming in while a search is shown: that row looked at
 * again, and no other -- each batch was every row matched again, 100 to
 * 200 ms of ten thousand, several times a second while a folder was read.
 * One that comes to match is shown, and one that stops, hidden.
 */
void embed_test::a_tune_tagged_under_a_search_is_looked_at_alone() {
	const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
	if (ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	const QVariant beside = settings.value(QStringLiteral("scan/beside"));
	settings.setValue(QStringLiteral("scan/beside"), true);
	auto clean = qScopeGuard([beside] {
		QSettings back(QStringLiteral("snurra"), QStringLiteral("snurra"));
		if (beside.isValid()) back.setValue(QStringLiteral("scan/beside"), beside);
		else back.remove(QStringLiteral("scan/beside"));
	});
	QTemporaryDir dir;
	const int tunes = 2000;
	for (int i = 2; i < tunes; ++i) {
		QFile file(dir.filePath(QStringLiteral("%1 - tune.mp3").arg(i)));
		QVERIFY(file.open(QIODevice::WriteOnly));
	}
	/* Two with tags of their own: a genre by hand is shown where a tune
	 * has something to show. */
	const QString one = dir.filePath(QStringLiteral("0 - tune.mp3")), other = dir.filePath(QStringLiteral("1 - tune.mp3"));
	for (const QString &path : { one, other })
		QCOMPARE(QProcess::execute(ffmpeg, { "-v", "error", "-y", "-f", "lavfi", "-i", "sine=440:d=0.2", "-metadata", "title=tune", path }), 0);
	snurra_library library(dir.path());
	library.set_view(snurra_library::list_view);
	library.show();
	QTRY_VERIFY_WITH_TIMEOUT(!library.loading(), 30000);
	library.set_search(QStringLiteral("deep"));
	QCOMPARE(library.shown().size(), 0);
	const qint64 before = library.rows_searched();
	library.set_genre({ one }, QStringLiteral("Deep House"));
	QCOMPARE(library.shown(), QStringList{ one });
	library.set_genre({ other }, QStringLiteral("Pop"));
	QCOMPARE(library.shown(), QStringList{ one });
	library.set_genre({ one }, QString());
	QCOMPARE(library.shown().size(), 0);
	const qint64 looked = library.rows_searched() - before;
	QVERIFY2(looked <= 3 * 2, qPrintable(QStringLiteral("%1 rows looked at again for three tunes tagged, of %2").arg(looked).arg(tunes)));
	/* New words, every row. */
	library.set_search(QStringLiteral("tune"));
	QCOMPARE(library.shown().size(), tunes);
	QVERIFY(library.rows_searched() - before - looked >= tunes);
}

/*
 * A tune put into the folder while it is shown is listed, in a folder new
 * too, with its name searched by; one deleted, gone; the one chosen still
 * chosen; and a folder that cannot be reached leaves the list as it was.
 */
void embed_test::the_browser_sees_what_comes_and_goes() {
	QTemporaryDir dir;
	const QString top = dir.path() + QStringLiteral("/music");
	QVERIFY(QDir().mkpath(top + QStringLiteral("/old")));
	auto put = [&top](const QString &name) {
		QFile file(top + QLatin1Char('/') + name);
		return file.open(QIODevice::WriteOnly) && file.write(make_wav_of(4800, [](int) { return 0; })) > 0;
	};
	QVERIFY(put(QStringLiteral("old/first.wav")) && put(QStringLiteral("old/second.wav")));
	snurra_library library(top);
	library.show();
	QTRY_VERIFY(!library.scanning() && library.shown().size() == 2);
	library.choose_row(1);
	QCOMPARE(library.current(), top + QStringLiteral("/old/second.wav"));
	QTest::qWait(30);   /* a folder's time is to the millisecond */
	QVERIFY(put(QStringLiteral("old/third.wav")));
	QVERIFY(QDir().mkpath(top + QStringLiteral("/new/deep")) && put(QStringLiteral("new/deep/fourth.wav")) && put(QStringLiteral("notes.txt")));
	library.look_again();
	QTRY_COMPARE(library.shown().size(), 4);
	QVERIFY(library.shown().contains(top + QStringLiteral("/new/deep/fourth.wav")));
	QCOMPARE(library.current(), top + QStringLiteral("/old/second.wav"));
	library.set_search(QStringLiteral("fourth"));
	QCOMPARE(library.shown().size(), 1);
	library.set_search(QString());
	QVERIFY(QFile::remove(top + QStringLiteral("/old/first.wav")) && QDir(top + QStringLiteral("/new")).removeRecursively());
	QTRY_VERIFY2(([&] {
		library.look_again();
		QTest::qWait(50);
		return library.shown().size() == 2;
	}()), qPrintable(library.shown().join(QLatin1Char(' '))));
	/* The whole of it out of reach, and back. */
	QVERIFY(QDir().rename(top, dir.path() + QStringLiteral("/away")));
	library.look_again();
	QTest::qWait(300);
	QCOMPARE(library.shown().size(), 2);
	QVERIFY(QDir().rename(dir.path() + QStringLiteral("/away"), top));
	QVERIFY(put(QStringLiteral("old/fifth.wav")));
	QTRY_VERIFY(([&] {
		library.look_again();
		QTest::qWait(50);
		return library.shown().size() == 3;
	}()));
	/* Come back to by its window, it looks by itself. */
	QTest::qWait(2100);
	QVERIFY(put(QStringLiteral("old/sixth.wav")));
	QEvent back(QEvent::WindowActivate);
	QCoreApplication::sendEvent(&library, &back);
	QTRY_COMPARE(library.shown().size(), 4);
}

/*
 * Music and films told apart by the sign before the name: by a file's
 * type at first, and by what it holds once read -- an .mp4 of sound alone
 * is music, and so is an .mp3 with a cover.
 */
void embed_test::the_browser_says_which_is_a_film() {
	const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
	if (ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	QTemporaryDir dir;
	auto made = [&](const QStringList &args) {
		QProcess encode;
		encode.start(ffmpeg, QStringList{ "-nostdin", "-hide_banner", "-loglevel", "error", "-y" } + args);
		return encode.waitForFinished(30000) && encode.exitCode() == 0;
	};
	const QStringList sound{ "-f", "lavfi", "-i", "sine=d=1" }, picture{ "-f", "lavfi", "-i", "testsrc2=s=160x120:r=10:d=1" };
	QVERIFY(made(sound + picture + QStringList{ "-map", "0", "-map", "1", "-c:v", "mpeg4", "-c:a", "aac", dir.filePath("film.mp4") }));
	QVERIFY(made(sound + QStringList{ "-c:a", "aac", dir.filePath("only sound.mp4") }));
	QVERIFY(made(sound + QStringList{ "-f", "lavfi", "-i", "color=s=64x64:d=0.1", "-map", "0", "-map", "1", "-frames:v", "1", "-c:v", "mjpeg", "-disposition:v:0",
	                                  "attached_pic", "-id3v2_version", "3", dir.filePath("cover.mp3") }));
	snurra_library library(dir.path());
	library.show();
	QTRY_COMPARE(library.shown().size(), 3);
	QTreeView *list = qobject_cast<QTreeView *>(library.list());
	QVERIFY(list);
	auto kind = [&](const QString &name) {
		for (int row = 0; row < list->model()->rowCount(); ++row) {
			const QModelIndex at = list->model()->index(row, 0);
			if (!at.data().toString().startsWith(name)) continue;
			if (at.data(Qt::DecorationRole).value<QPixmap>().isNull()) return QStringLiteral("no sign");
			return at.data(Qt::ToolTipRole).toString().section(QLatin1Char('\n'), 1, 1);
		}
		return QString();
	};
	QTRY_COMPARE(kind(QStringLiteral("only sound")), QStringLiteral("Music"));
	QCOMPARE(kind(QStringLiteral("film")), QStringLiteral("Video"));
	QCOMPARE(kind(QStringLiteral("cover")), QStringLiteral("Music"));
}

/*
 * Cues found by themselves (sections.h): a track with none lands on a
 * deck and has its first beat, drop, breakdown, second drop and outro on
 * its pads, named so, and nothing kept as the person's. One renamed, they
 * are the person's: the next deck has them as they were left. All
 * cleared, they stay away until asked for; and off, none are looked for.
 */
void embed_test::a_decks_cues_are_found_and_named_until_a_hand_takes_them() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("cues")); });
	const int part[] = { 8, 8, 8, 8, 8 };   /* bars: thin, full, no bass, full, thin */
	auto make = [&](const QString &name) {
		const QString path = dir.filePath(name);
		QFile file(path);
		if (!file.open(QIODevice::WriteOnly)) return QString();
		file.write(make_wav_of(40 * 4 * 24000, [&part](int i) {
			int bar = i / 96000, at = 0;
			while (at < 4 && bar >= part[at]) bar -= part[at++];
			const bool bass = at == 1 || at == 3, rest = at > 0 && at < 4;
			/* 6.9 kHz: parts are found from what is under 11. */
			return int(500 * std::sin(i * 0.9) + (rest ? 3000 * std::sin(2 * M_PI * 440 * i / 48000.0) : 0) + (bass ? 12000 * std::sin(2 * M_PI * 55 * i / 48000.0) : 0));
		}));
		file.close();
		snurra_cache_beats(path, -1, snurra_beat_grid{ 24000, 0, 10, 48000 });
		return path;
	};
	const QString path = make(QStringLiteral("parts.wav")), other = make(QStringLiteral("other.wav"));
	QVERIFY(!path.isEmpty() && !other.isEmpty());
	auto deck_with = [](snurra_dj &dj, const QString &track) {
		snurra_media media;
		media.path = track;
		dj.load(0, media);
		return dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	};
	auto said = [](const snurra_tile *tile) {
		QStringList all;
		for (int i = 0; i < snurra_tile::HOT_CUES; ++i)
			if (tile->hot_cue_us(i) >= 0) all << QStringLiteral("%1 %2 %3").arg(i + 1).arg(tile->hot_cue_name(i)).arg(tile->hot_cue_us(i) / 2000000);
		return all.join(QStringLiteral(", "));
	};
	const QString found = QStringLiteral("1 first beat 0, 2 drop 8, 3 breakdown 16, 4 drop 2 24, 5 outro 32");
	const QString key = snurra_kept_key(path, -1), file = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/snurra/hot-cues.ini");
	{
		snurra_dj dj;
		dj.show();
		snurra_tile *tile = deck_with(dj, path);
		QVERIFY(tile);
		QTRY_COMPARE_WITH_TIMEOUT(said(tile), found, 60000);
		QVERIFY(tile->hot_cues_found());
		QVERIFY(!QSettings(file, QSettings::IniFormat).contains(key));
		tile->set_hot_cue_name(1, QStringLiteral("hands up"));
		QVERIFY(!tile->hot_cues_found() && QSettings(file, QSettings::IniFormat).contains(key));
		/* A name like markup in its tooltip as it is written (qtkit_plain.h). */
		tile->set_hot_cue_name(2, QStringLiteral("<b>loud</b> & low"));
		bool told = false;
		for (QToolButton *pad : tile->findChildren<QToolButton *>())
			if (pad->accessibleName() == QLatin1String("Hot cue 3")) told = pad->toolTip().contains(QLatin1String("<b>loud</b> & low"));
		QVERIFY(told);
		tile->set_hot_cue_name(2, QStringLiteral("breakdown"));
	}
	const QString mine = QString(found).replace(QStringLiteral("2 drop 8"), QStringLiteral("2 hands up 8"));
	{
		snurra_dj dj;
		dj.show();
		snurra_tile *tile = deck_with(dj, path);
		QCOMPARE(said(tile), mine);
		QTest::qWait(300);
		QCOMPARE(said(tile), mine);
		/* One cleared and asked for: it alone comes back. */
		tile->clear_hot_cue(2);
		QTRY_VERIFY(tile->beats().valid());
		tile->find_hot_cues();
		QTRY_COMPARE_WITH_TIMEOUT(said(tile), mine, 10000);
		for (int i = 0; i < snurra_tile::HOT_CUES; ++i) tile->clear_hot_cue(i);
	}
	{
		snurra_dj dj;
		dj.show();
		snurra_tile *tile = deck_with(dj, path);
		QTRY_VERIFY(tile->beats().valid());
		QTest::qWait(300);
		/* Cleared by hand: none of them back by itself. */
		QVERIFY2(said(tile).isEmpty(), qPrintable(said(tile)));
		tile->find_hot_cues();
		QTRY_COMPARE_WITH_TIMEOUT(said(tile), found, 10000);
		snurra_tile::set_finds_hot_cues(false);
	}
	{
		snurra_dj dj;
		dj.show();
		snurra_tile *tile = deck_with(dj, other);
		QTRY_VERIFY(tile->beats().valid());
		QTest::qWait(500);
		QVERIFY(said(tile).isEmpty());
	}
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The catchiness meter over what goes out (rating.h), fed faster than it
 * plays: four chords coming round are rated over notes that never do, the
 * voice said makes the number sure, silence has none, and what comes
 * after it is rated by itself. On the decks, its button starts it on the
 * engine's own output, its window closed leaves it going, and pressed
 * again it ends.
 */
void embed_test::the_set_is_rated_as_it_plays() {
#ifdef CONFIG_SNURRA_DJ
	snurra_tap tap;
	snurra_rating rating(&tap, 48000);
	QSignalSpy changed(&rating, &snurra_rating::changed);
	int64_t at = 0;
	std::mt19937 random(5);
	std::array<int, 3> chord{ 57, 60, 64 };
	auto feed = [&](int seconds, int kind) {   /* 0 silence, 1 a loop, 2 never the same */
		std::vector<float> block(2 * 48000);
		for (int s = 0; s < seconds; ++s) {
			for (int i = 0; i < 48000; ++i, ++at) {
				const int64_t beat = at / 24000;
				if (at % 24000 == 0) {
					static const std::array<int, 3> loop[4] = { { 57, 60, 64 }, { 53, 57, 60 }, { 48, 52, 55 }, { 55, 59, 62 } };
					if (kind == 1) chord = loop[beat / 4 % 4];
					else
						for (int &note : chord) note = 48 + int(random() % 24);
				}
				double v = 0;
				for (int note : chord) v += 0.1 * std::sin(2 * M_PI * 440 * std::pow(2.0, (note - 69) / 12.0) * double(at) / 48000);
				const double in_beat = double(at % 24000) / 48000;
				v += 0.4 * std::sin(2 * M_PI * 55 * in_beat) * std::exp(-in_beat * 12);
				block[size_t(2 * i)] = block[size_t(2 * i + 1)] = kind ? float(v) : 0.0f;
			}
			tap.put(block.data(), 48000);
			/* The ring holds eight: taken before more is put, however
			 * slow the machine. */
			if (s % 4 == 3)
				while (tap.waiting() > 0) QTest::qWait(20);
		}
		while (tap.waiting() > 0) QTest::qWait(20);
	};
	feed(20, 1);
	QCOMPARE(rating.now(), -1);   /* too little to say */
	feed(80, 1);
	QTRY_VERIFY_WITH_TIMEOUT(rating.now() >= 0, 10000);
	QTest::qWait(1500);
	const int loop = rating.now();
	QVERIFY(!rating.rated().back().sure && rating.rated().back().parts.repeat > 0.9f);
	rating.set_voice(0.9);
	feed(8, 1);
	QTRY_VERIFY_WITH_TIMEOUT(rating.rated().back().sure, 10000);
	rating.set_voice(-1);
	feed(8, 0);
	QTRY_COMPARE_WITH_TIMEOUT(rating.now(), -1, 5000);
	const size_t before = rating.rated().size();
	feed(80, 2);
	QTRY_VERIFY_WITH_TIMEOUT(rating.rated().size() > before && rating.now() >= 0, 10000);
	QTest::qWait(1500);
	QVERIFY2(rating.now() < loop - 20, qPrintable(QStringLiteral("a loop %1, never the same %2").arg(loop).arg(rating.now())));
	QVERIFY(rating.best() >= 0 && rating.rated()[size_t(rating.best())].score >= loop && rating.average() < loop + 1);
	QVERIFY(changed.count() >= 4);

	snurra_dj dj;
	dj.show();
	QToolButton *button = dj.findChild<QToolButton *>(QStringLiteral("snurra-rating-toggle"));
	QDialog *window = dj.findChild<QDialog *>(QStringLiteral("snurra-rating-window"));
	QVERIFY(button && window && !window->isVisible());
	button->click();
	QTRY_VERIFY(window->isVisible());
	/* None of the panels a tool window, which X11's window managers take
	 * down while another program is in front (SNURRA_PANEL_WINDOW). */
	int panels = 0;
	for (QDialog *one : dj.findChildren<QDialog *>()) {
		if (!one->isWindow() || !one->objectName().endsWith(QLatin1String("-window"))) continue;
		QVERIFY2(one->windowType() == Qt::Dialog, qPrintable(one->objectName()));
		++panels;
	}
	QVERIFY2(panels >= 4, qPrintable(QString::number(panels)));
	window->close();
	QVERIFY(button->isChecked());
	button->click();
	QVERIFY(!window->isVisible() && !button->isChecked());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The beat lights (deck_waves.h): kicks at 120 BPM played on a deck are
 * heard on the beat by its lamp and by the output's, held against a grid
 * that is right; against one a quarter beat out the lamps say so -- they
 * come from the sound, not the grid.
 */
void embed_test::the_beat_lights_show_a_grid_that_is_wrong() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("kicks.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 40, [](int i) {
			const double t = double(i % 24000) / 48000;
			return int(16000 * std::sin(2 * M_PI * 55 * t) * std::exp(-t * 14) + 1500 * std::sin(2 * M_PI * 700 * i / 48000.0));
		}));
	}
	snurra_cache_beats(path, -1, snurra_beat_grid{ 24000, 0, 10, 48000 });
	snurra_dj dj;
	dj.resize(1200, 760);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	snurra_tile *tile = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QTRY_VERIFY_WITH_TIMEOUT(tile && tile->beats().valid() && tile->deck()->length() > 0, 10000);
	snurra_deck_waves *waves = dj.findChild<snurra_deck_waves *>();
	QVERIFY(waves && waves->fill && waves->fill_output);
	dj.set_crossfader(-1);
	tile->set_playing(true);
	/* How far the kicks seen over two seconds were from the beat, at the
	 * median, on the deck and on the output; and how many. */
	auto seen = [&](bool output, int &count) {
		std::vector<double> off;
		double before = 1e9;
		QElapsedTimer t;
		t.start();
		while (t.elapsed() < 2200) {
			snurra_deck_waves::deck where;
			waves->fill(0, where);
			snurra_deck_waves::lights_t lights = where.lights;
			if (output) waves->fill_output(lights);
			if (lights.hit_ms >= 0 && lights.hit_ms < before) off.push_back(std::abs(lights.hit_off));
			before = lights.hit_ms;
			QTest::qWait(8);
		}
		count = int(off.size());
		std::sort(off.begin(), off.end());
		return off.empty() ? -1.0 : off[off.size() / 2];
	};
	QTest::qWait(800);
	int count = 0;
	for (const bool output : { false, true }) {
		const double off = seen(output, count);
		QVERIFY2(count >= 3 && count <= 6 && off < 0.06, qPrintable(QStringLiteral("%1 kicks, %2 off, output %3").arg(count).arg(off).arg(output)));
	}
	tile->set_beats(snurra_beat_grid{ 24000, 6000, 10, 48000 });
	for (const bool output : { false, true }) {
		const double off = seen(output, count);
		QVERIFY2(count >= 3 && off > 0.17, qPrintable(QStringLiteral("a quarter out: %1 kicks, %2 off, output %3").arg(count).arg(off).arg(output)));
	}
	/* Drawn: the deck's in its lane, the output's at the other end. */
	const QRectF lane = waves->lights_rect(0), all = waves->lights_rect(-1);
	QVERIFY(QRectF(waves->rect()).contains(lane) && QRectF(waves->rect()).contains(all) && !lane.intersects(all));
	tile->set_playing(false);
	QTest::qWait(300);
	snurra_deck_waves::deck where;
	waves->fill(0, where);
	QVERIFY(!where.lights.known && where.lights.hit_ms < 0);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A mix with a tracklist -- a cue sheet beside it -- on a deck: its
 * tracks are said under the pointer, each from where it starts to where
 * the next does, on the overview and on the scrolling waveform; the last
 * to the mix's end.
 */
void embed_test::a_mixs_tracks_are_marked_on_the_waveforms() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("set.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 60, [](int i) { return int(6000 * std::sin(i * 0.05)); }));
		QFile cue(dir.filePath(QStringLiteral("set.cue")));
		QVERIFY(cue.open(QIODevice::WriteOnly));
		cue.write("FILE \"set.wav\" WAVE\n  TRACK 01 AUDIO\n    TITLE \"First\"\n    INDEX 01 00:00:00\n  TRACK 02 AUDIO\n    TITLE \"Second\"\n    INDEX 01 00:20:00\n"
		          "  TRACK 03 AUDIO\n    TITLE \"Third\"\n    INDEX 01 00:45:00\n");
	}
	snurra_dj dj;
	dj.resize(1200, 760);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	snurra_tile *tile = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QTRY_VERIFY_WITH_TIMEOUT(tile && tile->deck()->length() > 0, 10000);
	QCOMPARE(tile->chapter_count(), 3);
	snurra_deck_waves *waves = dj.findChild<snurra_deck_waves *>();
	tile->seek_by(20000000);
	QTRY_VERIFY(tile->deck()->position_at(snurra_clock_us()) == 20 * 48000);
	QTest::qWait(60);
	const double y = waves->height() / 4.0, middle = waves->width() / 2.0;
	const double second = waves->width() / waves->span();
	QCOMPARE(waves->chapter_said(QPointF(middle - second, y)), QStringLiteral("1. First, 0:00 to 0:20"));
	QCOMPARE(waves->chapter_said(QPointF(middle + second, y)), QStringLiteral("2. Second, 0:20 to 0:45"));
	QVERIFY(waves->chapter_said(QPointF(middle, waves->height() * 0.75)).isEmpty());   /* an empty deck's lane */
	/* The overview's, asked as a pointer asks. */
	QWidget *overview = tile->findChild<QWidget *>(QStringLiteral("snurra-waveform"));
	QVERIFY(overview);
	const QPoint at(overview->width() * 9 / 10, overview->height() / 2);
	QHelpEvent asked(QEvent::ToolTip, at, overview->mapToGlobal(at));
	QApplication::sendEvent(overview, &asked);
	QCOMPARE(QToolTip::text(), QStringLiteral("3. Third, 0:45 to 1:00"));
	QToolTip::hideText();
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The browser's columns chosen, moved and kept: the date a tune came out,
 * its album, genre and length from its tags; the first release's date
 * before a remaster's; searched by and sorted by; and the usual ones back.
 */
void embed_test::the_browsers_fields_are_the_persons() {
	const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
	if (ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("library/fields")); });
	QTemporaryDir dir;
	auto made = [&](const QString &name, int seconds, const QStringList &tags) {
		QStringList args{ "-nostdin", "-hide_banner", "-loglevel", "error", "-y", "-f", "lavfi", "-i", QStringLiteral("sine=d=%1").arg(seconds) };
		for (const QString &tag : tags) args << "-metadata" << tag;
		QProcess encode;
		encode.start(ffmpeg, args << "-c:a" << "flac" << dir.filePath(name));
		return encode.waitForFinished(30000) && encode.exitCode() == 0;
	};
	QVERIFY(made("a.flac", 2, { "date=20170301", "album=Night", "genre=House" }));
	QVERIFY(made("b.flac", 65, { "date=2011", "originaldate=1996-05-20", "album=Day" }));
	QVERIFY(made("c.flac", 1, { "date=no idea" }));
	enum { RELEASED = 6, ALBUM, GENRE, LENGTH };
	{
		snurra_library library(dir.path());
		library.resize(1400, 400);
		library.show();
		QHeaderView *header = qobject_cast<QTreeView *>(library.list())->header();
		QAbstractItemModel *model = header->model();
		auto cell = [&](const QString &name, int column) {
			for (int row = 0; row < model->rowCount(); ++row)
				if (model->index(row, 0).data().toString() == name) return model->index(row, column).data().toString();
			return QStringLiteral("?");
		};
		QTRY_COMPARE(cell("b", LENGTH), QStringLiteral("1:05"));
		QCOMPARE(cell("b", RELEASED), QStringLiteral("1996-05-20"));
		QCOMPARE(cell("a", RELEASED), QStringLiteral("2017-03-01"));
		QCOMPARE(cell("a", GENRE), QStringLiteral("House"));
		QTRY_VERIFY(cell("c", LENGTH) == QLatin1String("0:01") && cell("c", RELEASED).isEmpty());
		QVERIFY(!header->isSectionHidden(RELEASED) && header->isSectionHidden(ALBUM) && header->isSectionHidden(LENGTH));
		library.set_search("1996");
		QCOMPARE(library.shown().size(), 1);
		library.set_search(QString());
		qobject_cast<QTreeView *>(library.list())->sortByColumn(RELEASED, Qt::AscendingOrder);
		QCOMPARE(model->index(0, 0).data().toString() + model->index(1, 0).data().toString() + model->index(2, 0).data().toString(), QStringLiteral("bac"));
		/* The header's menu, as a person uses it. */
		for (const char *field : { "snurra-field-album", "snurra-field-bpm" }) {
			QTimer::singleShot(200, &library, [field] {
				QMenu *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
				if (!menu) return;
				for (QAction *one : menu->actions())
					if (one->objectName() == QLatin1String(field)) one->trigger();
				menu->close();
			});
			emit header->customContextMenuRequested(QPoint(5, 5));
		}
		QVERIFY(!header->isSectionHidden(ALBUM) && header->isSectionHidden(2));
	}
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("library/fields"), QStringLiteral("name released flute length artist"));
	snurra_library again(dir.path());
	again.resize(500, 400);   /* narrow, and the person's all the same */
	again.show();
	QTest::qWait(50);
	QHeaderView *header = qobject_cast<QTreeView *>(again.list())->header();
	QStringList shown;
	for (int at = 0; at < header->count(); ++at)
		if (!header->isSectionHidden(header->logicalIndex(at))) shown << QString::number(header->logicalIndex(at));
	QCOMPARE(shown.join(QLatin1Char(' ')), QStringLiteral("0 6 9 1"));
}

/*
 * A mix with a tracklist in the browser: its tracks are rows under it, in
 * the list and under folders; found by a track's name; and one
 * double-clicked loads that stretch alone onto a deck, from its start to
 * its end. The mix itself still loads whole; a plain tune has no rows.
 */

/*
 * Continuous play (sec 3f): one recording cut into two files, then a tune
 * with silence at both ends, then another, on one deck: what goes out is
 * their sound end to end, to the sample, the silences left out. Counted as
 * people count: 10 after 2.
 */
void embed_test::a_deck_plays_on_into_the_next_tune_with_no_gap_data() {
	QTest::addColumn<double>("tempo");
	QTest::newRow("as recorded") << 1.0;
	QTest::newRow("6 % faster") << 1.06;   /* told from the silence: none is heard between them */
}

void embed_test::a_deck_plays_on_into_the_next_tune_with_no_gap() {
#ifdef CONFIG_SNURRA_DJ
	QFETCH(double, tempo);
	QTemporaryDir dir, captures;
	std::vector<int> expected;
	auto noise = [](int64_t from, int count, int quiet_before, int quiet_after) {
		std::vector<int> made(size_t(quiet_before), 0);
		for (int i = 0; i < count; ++i) made.push_back(noise_at(from + i) | 64);   /* never silent at its ends */
		made.insert(made.end(), size_t(quiet_after), 0);
		return made;
	};
	struct { const char *name; int64_t from; int count, before, after; } const files[] = {
		{ "part 1.wav", 0, 100001, 0, 0 }, { "part 2.wav", 100001, 77777, 0, 0 }, { "part 10.wav", 500000, 60000, 24000, 96000 }, { "part 11.wav", 900000, 48000, 0, 0 }
	};
	for (const auto &file : files) {
		write_wav(dir.filePath(QLatin1String(file.name)), noise(file.from, file.count, file.before, file.after));
		const std::vector<int> sound = noise(file.from, file.count, 0, 0);
		expected.insert(expected.end(), sound.begin(), sound.end());
	}
	/* One that cannot be played, between: passed over. */
	{
		QFile bad(dir.filePath(QStringLiteral("part 3.wav")));
		QVERIFY(bad.open(QIODevice::WriteOnly));
		bad.write("not a wave");
	}
	/* Their levels left as they are: main.cpp turns the match off. */
	qputenv("SNURRA_OUTPUT", "capture:" + captures.path().toLocal8Bit());
	auto after = qScopeGuard([] { qputenv("SNURRA_OUTPUT", "null"); });
	{
		snurra_dj dj;
		dj.resize(1200, 800);
		dj.show();
		QVERIFY(QTest::qWaitForWindowExposed(&dj));
		/* The browser elsewhere: the folder's own order is used. */
		QWidget *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
		QToolButton *onward = deck->findChild<QToolButton *>(QStringLiteral("snurra-deck-continuous"));
		QVERIFY(onward && !onward->isChecked());
		snurra_media media;
		media.path = dir.filePath(QStringLiteral("part 1.wav"));
		QVERIFY(dj.load(0, media));
		dj.set_crossfader(-1);   /* full on its side: in the middle it is 3 dB down */
		onward->click();
		snurra_tile *first = deck->findChild<snurra_tile *>();
		first->set_level(100);
		first->set_tempo(float(tempo));
		first->set_playing(true);
		auto on_deck = [&] {
			snurra_tile *tile = deck->findChild<snurra_tile *>();
			return tile ? QFileInfo(tile->state().source).fileName() : QString();
		};
		QTRY_COMPARE_WITH_TIMEOUT(on_deck(), QStringLiteral("part 2.wav"), 10000);
		QTRY_COMPARE_WITH_TIMEOUT(on_deck(), QStringLiteral("part 10.wav"), 10000);
		QTRY_COMPARE_WITH_TIMEOUT(on_deck(), QStringLiteral("part 11.wav"), 10000);
		/* The last: nothing after it, and the deck stops at its end. */
		QTRY_VERIFY_WITH_TIMEOUT(!deck->findChild<snurra_tile *>()->playing(), 10000);
		QCOMPARE(on_deck(), QStringLiteral("part 11.wav"));
		QCOMPARE(double(deck->findChild<snurra_tile *>()->tempo()), double(float(tempo)));
	}
	const std::vector<float> heard = captured(captures.path());
	if (tempo == 1.0) {
		QCOMPARE(parts_at(heard, expected), int64_t(-1));
		return;
	}
	int64_t from = 0, to = int64_t(heard.size() / 2), quiet = 0, most = 0;
	while (from < to && heard[size_t(2 * from)] == 0) ++from;
	while (to > from && heard[size_t(2 * to - 2)] == 0) --to;
	/* Up to 15 ms less at the very end: key lock plays from that far on
	 * in the track, and past the last one there is nothing (stretch.h). */
	const double over = double(to - from) - double(expected.size()) / tempo;
	QVERIFY2(over < 50 && over > -770,
	         qPrintable(QStringLiteral("%1 frames heard of %2").arg(to - from).arg(double(expected.size()) / tempo)));
	for (int64_t i = from; i < to; ++i) {
		quiet = heard[size_t(2 * i)] == 0 ? quiet + 1 : 0;
		most = std::max(most, quiet);
	}
	QVERIFY2(most < 3, qPrintable(QStringLiteral("%1 frames of silence between them").arg(most)));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A steady tone cut in two, its tempo 6 % up with the key locked: the
 * stretch goes on across the cut, so no sample is further from the one
 * before than the tone's own steepest, and no more or less of it is heard.
 */
void embed_test::a_recording_cut_in_two_is_whole_off_its_own_tempo() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir, captures;
	const double turn = 2 * M_PI * 220 / 48000;
	std::vector<int> whole;
	for (int i = 0; i < 150000; ++i) whole.push_back(int(std::lround(9000 * std::sin(i * turn))));
	const int cut = 80037;   /* not where the tone crosses zero */
	write_wav(dir.filePath(QStringLiteral("1.wav")), std::vector<int>(whole.begin(), whole.begin() + cut));
	write_wav(dir.filePath(QStringLiteral("2.wav")), std::vector<int>(whole.begin() + cut, whole.end()));
	qputenv("SNURRA_OUTPUT", "capture:" + captures.path().toLocal8Bit());
	auto after = qScopeGuard([] { qputenv("SNURRA_OUTPUT", "null"); });
	{
		snurra_dj dj;
		dj.resize(1200, 800);
		dj.show();
		QVERIFY(QTest::qWaitForWindowExposed(&dj));
		QWidget *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
		snurra_media media;
		media.path = dir.filePath(QStringLiteral("1.wav"));
		QVERIFY(dj.load(0, media));
		dj.set_crossfader(-1);
		deck->findChild<QToolButton *>(QStringLiteral("snurra-deck-continuous"))->click();
		snurra_tile *first = deck->findChild<snurra_tile *>();
		QVERIFY(first->key_lock());
		first->set_tempo(1.06f);
		first->set_playing(true);
		auto tile = [deck] { return deck->findChild<snurra_tile *>(); };
		QTRY_VERIFY_WITH_TIMEOUT(tile() && tile()->state().source.endsWith("2.wav"), 10000);
		QTRY_VERIFY_WITH_TIMEOUT(!tile()->playing(), 10000);
	}
	const std::vector<float> heard = captured(captures.path());
	int64_t from = 0, to = int64_t(heard.size() / 2);
	while (from < to && std::abs(heard[size_t(2 * from)]) < 0.001f) ++from;
	while (to > from && std::abs(heard[size_t(2 * to - 2)]) < 0.001f) --to;
	QVERIFY2(std::abs(double(to - from) - 150000 / 1.06) < 300, qPrintable(QStringLiteral("%1 frames heard of %2").arg(to - from).arg(150000 / 1.06)));
	double steepest = 0;
	int64_t where = 0;
	for (int64_t i = from + 480; i + 480 < to; ++i) {
		const double step = std::abs(double(heard[size_t(2 * i + 2)]) - double(heard[size_t(2 * i)]));
		if (step > steepest) where = i - from;
		steepest = std::max(steepest, step);
	}
	const double own = 9000.0 / 32768 * turn;
	QVERIFY2(steepest < 1.1 * own, qPrintable(QStringLiteral("a step of %1 of the tone's own, %2 frames in").arg(steepest / own).arg(where)));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/* And a mix's track, loaded alone: on into the mix's next, the same tile
 * and reader, then past the mix's end into the tune after it as the browser
 * lists them. Turned off, it ends where it did. */
void embed_test::a_mixs_track_plays_on_into_the_next_of_the_mix() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir, captures;
	std::vector<int> mix, other;
	for (int i = 0; i < 48000 * 5; ++i) mix.push_back(noise_at(i) | 64);
	for (int i = 0; i < 48000; ++i) other.push_back(noise_at(700000 + i) | 64);
	write_wav(dir.filePath(QStringLiteral("a set.wav")), mix);
	write_wav(dir.filePath(QStringLiteral("b tune.wav")), other);
	{
		QFile cue(dir.filePath(QStringLiteral("a set.cue")));
		QVERIFY(cue.open(QIODevice::WriteOnly));
		cue.write("FILE \"a set.wav\" WAVE\n  TRACK 01 AUDIO\n    TITLE \"First\"\n    INDEX 01 00:00:00\n  TRACK 02 AUDIO\n    TITLE \"Second\"\n    INDEX 01 00:02:00\n"
		          "  TRACK 03 AUDIO\n    TITLE \"Third\"\n    INDEX 01 00:03:00\n");
	}
	/* Their levels left as they are: main.cpp turns the match off. */
	qputenv("SNURRA_OUTPUT", "capture:" + captures.path().toLocal8Bit());
	auto after = qScopeGuard([] { qputenv("SNURRA_OUTPUT", "null"); });
	{
		snurra_dj dj;
		dj.resize(1200, 800);
		dj.show();
		QVERIFY(QTest::qWaitForWindowExposed(&dj));
		snurra_library *browser = dj.findChild<snurra_library *>();
		browser->set_folder(dir.path());
		QTRY_COMPARE(browser->shown().size(), 2);
		QWidget *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
		QToolButton *onward = deck->findChild<QToolButton *>(QStringLiteral("snurra-deck-continuous"));
		snurra_media media;
		media.path = dir.filePath(QStringLiteral("a set.wav"));
		media.from_us = 2000000;
		media.to_us = 3000000;
		QVERIFY(dj.load(0, media));
		dj.set_crossfader(-1);   /* full on its side: in the middle it is 3 dB down */
		onward->click();
		snurra_tile *tile = deck->findChild<snurra_tile *>();
		tile->set_playing(true);
		QTRY_COMPARE_WITH_TIMEOUT(tile->state().end_us, qint64(-1), 10000);
		QCOMPARE(deck->findChild<snurra_tile *>(), tile);
		QTRY_VERIFY_WITH_TIMEOUT(deck->findChild<snurra_tile *>() && deck->findChild<snurra_tile *>()->state().source.endsWith("b tune.wav"), 10000);
		QTRY_VERIFY_WITH_TIMEOUT(!deck->findChild<snurra_tile *>()->playing(), 10000);
		/* Off, the same track stops at its own end. */
		onward->click();
		QVERIFY(dj.load(0, media));
		QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);   /* the tile it took the place of */
		tile = deck->findChild<snurra_tile *>();
		tile->set_playing(true);
		QTRY_VERIFY_WITH_TIMEOUT(tile->deck()->ended(), 10000);
		QCOMPARE(tile->state().end_us, qint64(3000000));
	}
	std::vector<int> expected(mix.begin() + 2 * 48000, mix.end());
	expected.insert(expected.end(), other.begin(), other.end());
	QCOMPARE(parts_at(captured(captures.path()), expected), int64_t(-1));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A set kept as a file (project.md #set-files): opened again, every choice
 * made in it is as it was and it sounds the same; moved with its music it
 * finds it; with music gone, the rest stands where it stood.
 */
void embed_test::a_set_saved_opens_as_it_was() {
	QTemporaryDir dir;
	QVERIFY(QDir(dir.path()).mkpath(QStringLiteral("was/music")));
	const QString was = dir.filePath(QStringLiteral("was"));
	QStringList paths;
	for (int i = 0; i < 3; ++i) {
		paths << was + QStringLiteral("/music/%1.wav").arg(i);
		QFile file(paths.last());
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 12, [i](int at) { return int(5000 * std::sin(at * 0.02 * (i + 1))); }));
	}
	const QString kept = was + QStringLiteral("/evening.snurraset");
	std::vector<snurra_tile_state> made;
	{
		snurra_node node;
		QVERIFY(node.listen());
		for (int i = 0; i < 3; ++i) {
			snurra_tile_state state;
			state.source = paths[i];
			state.duration_us = 12000000;
			state.row = i == 2 ? 1 : 0;
			state.column = i == 1 ? 1 : 0;
			state.playing = false;
			state.controls = i == 0;
			if (i == 0) {
				state.level = 70;
				state.eq.part[0] = SNURRA_EQ_KILL;
				state.eq.db[7] = -3.7f;
				state.eq.splits = snurra_eq::SEVEN;
				state.envelope = { { 0, 1.0f }, { 2000000, 0.3f }, { 9000000, 0.9f } };
			} else if (i == 1) {
				state.overlap_us = 3000000;
				state.tempo = 1.0371f;
				state.from_us = 1000000;
				state.to_us = state.end_us = 9000000;
			} else {
				state.lane_start_us = 4321098;
				state.key_shift = -3;
				state.key_lock = false;
				state.offset_us = -12345;
				state.cue_us = 777;
				state.chapters = { { 0, QStringLiteral("\u00c5ngstr\u00f6m \"one\"") } };
			}
			node.add_tile(state);
		}
		made = node.set_states();
		QVERIFY(node.save_set(kept));
	}
	auto same = [&](const std::vector<snurra_tile_state> &now, const QString &folder) {
		if (now.size() != made.size()) return QStringLiteral("%1 tracks").arg(now.size());
		for (size_t i = 0; i < made.size(); ++i) {
			const snurra_tile_state &a = made[i], &b = now[i];
			if (QString(a.source).replace(was, folder) != b.source) return QStringLiteral("%1: source %2").arg(i).arg(b.source);
			if (a.row != b.row || a.column != b.column || a.level != b.level || a.tempo != b.tempo || a.key_lock != b.key_lock || a.key_shift != b.key_shift) return QStringLiteral("%1: its knobs").arg(i);
			if (!(a.eq == b.eq)) return QStringLiteral("%1: eq").arg(i);
			if (a.envelope != b.envelope || a.chapters != b.chapters) return QStringLiteral("%1: envelope or chapters").arg(i);
			if (a.lane_start_us != b.lane_start_us || a.overlap_us != b.overlap_us || a.offset_us != b.offset_us || a.from_us != b.from_us || a.to_us != b.to_us || a.end_us != b.end_us || a.cue_us != b.cue_us)
				return QStringLiteral("%1: its times").arg(i);
		}
		return QString();
	};
	std::vector<snurra_tile_state> read;
	snurra_master_settings master;
	QStringList missing;
	QVERIFY(snurra_read_set(kept, read, master, &missing));
	QCOMPARE(same(read, was), QString());
	QVERIFY(missing.isEmpty());
	/* And sounds so, to the sample. */
	{
		const auto a = snurra_open_timeline(made, 48000), b = snurra_open_timeline(read, 48000);
		QCOMPARE(a->length(), b->length());
		std::vector<float> first(2 * 4800), second(2 * 4800);
		float loudest = 0;
		for (int at = 0; at < 18; ++at) {
			a->seek(at * 48000);
			b->seek(at * 48000);
			QCOMPARE(a->read(first.data(), 4800), b->read(second.data(), 4800));
			QVERIFY2(first == second, qPrintable(QStringLiteral("other sound at %1 s").arg(at)));
			for (float one : first) loudest = std::max(loudest, std::abs(one));
		}
		QVERIFY(loudest > 0.05f);
	}
	/* Into a window, playing from its beginning. */
	{
		snurra_node node;
		QVERIFY(node.listen());
		node.show();
		QVERIFY(node.open_set(kept, true));
		QCOMPARE(same(node.set_states(), was), QString());
		QTRY_VERIFY_WITH_TIMEOUT(node.set_states()[0].playing && node.set_states()[0].position_now() > 200000, 5000);
		QVERIFY(node.set_states()[0].position_now() < 5000000);
		/* Into one with tiles, lanes below from a given place. */
		QVERIFY(node.open_set(kept, false, 2 * 48000));
		const std::vector<snurra_tile_state> both = node.set_states();
		QCOMPARE(both.size(), size_t(6));
		QCOMPARE(both[3].row, 2);
		QCOMPARE(both[5].row, 3);
		QCOMPARE(both[5].lane_start_us, qint64(6321098));
	}
	/* The folder moved, set and music together. */
	const QString now = dir.filePath(QStringLiteral("now"));
	QVERIFY(QDir().rename(was, now));
	QVERIFY(snurra_read_set(now + QStringLiteral("/evening.snurraset"), read, master, &missing));
	QCOMPARE(same(read, now), QString());
	/* One tune gone: said, and the rest where it was. */
	QVERIFY(QFile::remove(now + QStringLiteral("/music/1.wav")));
	{
		snurra_node node;
		QVERIFY(node.listen());
		node.show();
		QVERIFY(node.open_set(now + QStringLiteral("/evening.snurraset"), false));
		QMessageBox *box = node.findChild<QMessageBox *>(QStringLiteral("snurra-set-said"));
		QVERIFY(box && box->text().contains(QLatin1String("music/1.wav")) && !box->text().contains(QLatin1String("music/0.wav")));
		box->close();
		QCOMPARE(node.set_states().size(), size_t(3));
		QCOMPARE(node.set_states()[2].lane_start_us, made[2].lane_start_us);
	}
#ifdef CONFIG_SNURRA_DJ
	/* On the decks: across them, each track on one; saved from there, the
	 * same set; and on one deck alone while another plays. */
	{
		snurra_dj dj;
		dj.resize(1200, 900);
		dj.show();
		snurra_media media;
		media.path = now + QStringLiteral("/evening.snurraset");
		QVERIFY(dj.load(0, media));
		for (QMessageBox *box : dj.findChildren<QMessageBox *>()) box->close();
		QTRY_COMPARE(dj.mixed().size(), qsizetype(3));
		const QString again = dir.filePath(QStringLiteral("again.snurraset"));
		QVERIFY(dj.save_set(again));
		QVERIFY(snurra_read_set(again, read, master, &missing));
		QCOMPARE(read.size(), size_t(3));
		QCOMPARE(read[1].overlap_us, made[1].overlap_us);
		QVERIFY(read[0].eq == made[0].eq);
	}
	{
		snurra_dj dj;
		dj.resize(1200, 900);
		dj.show();
		snurra_media media;
		media.path = now + QStringLiteral("/music/0.wav");
		QVERIFY(dj.load(0, media));
		snurra_tile *one = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
		one->set_playing(true);
		media.path = now + QStringLiteral("/evening.snurraset");
		QVERIFY(dj.load(1, media));
		for (QMessageBox *box : dj.findChildren<QMessageBox *>()) box->close();
		QVERIFY(one->playing());
		snurra_tile *two = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"))->findChild<snurra_tile *>();
		QVERIFY(two);
		QCOMPARE(two->state().player.size(), size_t(3));
	}
#endif
}
