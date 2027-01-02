/*
 * Beat detection (project.md sec 3b, step 6): signals made here, whose every
 * beat is known to the frame, read back through snurra_find_beats -- the
 * tempo, and the grid's error at every true beat across a minute, which a
 * tempo off by a little turns into a drift that grows to the end. And
 * signals with no beat at all, which must be given none.
 */
#include <QNetworkAccessManager>
#include <QAbstractItemModel>
#include <QItemSelectionModel>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QTreeView>
#include <QSettings>
#include <QInputDialog>
#include <QScopeGuard>
#include <QTcpServer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTcpSocket>
#include <QUrlQuery>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QProgressDialog>
#include <QtTest>

#include <memory>

#include <cmath>
#include <random>
#include <array>
#include <cstdio>
#include <vector>

#include "snurra/strikes.h"
#include "snurra/year.h"
#include "snurra/genre.h"
#include "snurra/meter.h"
#include "snurra/beat_map.h"
#include "snurra/beats.h"
#include "snurra/key_net.h"
#include "snurra/scan_steps.h"
#include "snurra/sections.h"
#include "snurra/deck.h"
#include "snurra/timeline.h"
#include "snurra/ride.h"
#include "snurra/render.h"
#include "snurra/tile_state.h"
#include "snurra/fingerprint.h"
#include "snurra/library.h"
#ifdef CONFIG_SNURRA_LRCLIB
#include "snurra/lrclib.h"
#endif
#include "snurra/lyric_fit.h"
#include "snurra/lyrics.h"
#include "snurra/node.h"
#include "snurra/tile.h"
#include "snurra/peaks.h"
#include "snurra/source.h"
#include "made_music.h"
#include "struck_tune.h"
#include "test_bytes.h"

class beats_test : public QObject {
	Q_OBJECT

private slots:
	void a_timeline_places_its_tiles();
	void channels_are_seated_so_none_overlaps();
	void a_player_sounds_as_its_tiles();
	void a_set_renders_to_flac_as_it_plays();
	void a_ride_is_the_last_hand_on_the_fader();
	void a_nested_tracks_eq_is_the_decks();
	void a_players_waveform_is_its_mix();
	void a_players_tracks_are_analysed_in_its_tile();
	void a_beat_is_found_to_the_frame_data();
	void a_beat_is_found_to_the_frame();
	void what_has_no_beat_is_given_none_data();
	void what_has_no_beat_is_given_none();
	void an_encoded_steady_tone_has_no_beat_data();
	void an_encoded_steady_tone_has_no_beat();
	void an_encoded_beat_is_still_found();
	void a_trains_overlap_brings_the_next_in_on_the_beat_data();
	void a_trains_overlap_brings_the_next_in_on_the_beat();
	void a_set_whose_phase_moves_has_its_tempo();
	void a_tune_whose_accents_move_has_its_tempo();
	void a_dotted_rhythm_is_not_taken_for_the_beat();
	void drum_and_bass_is_not_read_at_its_half_data();
	void drum_and_bass_is_not_read_at_its_half();
	void a_fingerprint_knows_a_tune_however_it_is_encoded();
	void a_house_beat_is_on_its_kicks_and_not_its_open_hats();
	void a_bands_moving_beat_is_followed_where_a_grid_is_not();
	void the_beats_of_files_named();
	void acoustid_is_asked_and_its_answer_read();
	void who_to_ask_lrclib_for_is_read_from_tags_and_names();
	void lrclibs_answer_is_the_same_recording_or_words_alone();
	void the_lyrics_button_fetches_keeps_and_says();
	void the_library_identifies_a_tune_and_keeps_its_id();
	void a_key_is_found_data();
	void a_key_is_found();
	void a_key_no_profile_reads_is_heard();
	void stretches_heard_apart_are_asked_together();
	void where_the_year_and_genre_move_within_a_track_are_found();
	void the_sound_parts_of_files_named();
	void where_the_key_moves_within_a_track_is_found_and_kept();
	void keys_are_named_on_the_camelot_wheel();
	void loudness_is_measured_as_ebu_r128_says_data();
	void loudness_is_measured_as_ebu_r128_says();
	void a_loud_tune_is_cut_and_a_quiet_one_boosted_to_its_peak();
	void a_song_whose_chorus_comes_back_is_catchier_than_chords_that_never_do();
	void the_catchiness_of_files_named();
	void a_voice_adds_where_there_is_one_and_off_the_beat_takes_away();
	void syncopation_is_heard_and_its_groove_adds();
	void the_loudness_meter_reads_as_ebu_r128_says();
	void a_genre_is_named_as_far_as_it_is_clear();
	void what_is_struck_on_each_beat_is_heard();
	void how_sharply_the_sound_moves_is_heard_with_a_beat_or_none();
	void the_genre_is_heard_as_it_was_taught();
	void the_heard_genres_of_files_named();
	void the_strikes_of_files_named();
	void the_voices_of_files_named();
	void a_voice_sung_out_of_tune_and_off_the_key_takes_catchiness_down();
	void the_genres_of_files_named();
	void the_tempos_and_keys_of_files_named();
	void a_tracks_parts_are_found_where_they_begin();
	void a_songs_pattern_is_found_then_named();
	void the_parts_of_files_named();
	void lyrics_are_judged_and_mended_by_the_voice();
	void the_lyrics_of_files_named_fit();
	void a_grid_set_by_hand_outlives_a_new_analysis();
	void each_value_kept_has_its_own_version();
};

/*
 * Step 6 (project.md sec 3b): where both tracks have a beat, the train's
 * overlap is whole bars of the first near the plain 5 s, moved so the
 * next one's first beat falls on a beat of the first -- at any tempo of
 * either, and within half of the shorter. Without both grids, 5 s.
 */
void beats_test::a_trains_overlap_brings_the_next_in_on_the_beat_data() {
	QTest::addColumn<double>("bpm");
	QTest::addColumn<double>("first");
	QTest::addColumn<double>("tempo");
	QTest::addColumn<double>("next_bpm");
	QTest::addColumn<double>("next_first");
	QTest::addColumn<double>("next_tempo");
	QTest::addColumn<double>("next_seconds");
	QTest::newRow("120 into 128") << 120.0 << 1000.0 << 1.0 << 128.0 << 7000.0 << 1.0 << 60.0;
	QTest::newRow("both at tempos") << 127.3 << 333.0 << 1.25 << 90.0 << 21000.0 << 0.8 << 60.0;
	QTest::newRow("a short next") << 174.0 << 50.0 << 1.0 << 140.0 << 400.0 << 1.0 << 5.0;
	QTest::newRow("a late first beat") << 100.0 << 9000.0 << 1.0 << 100.0 << 96000.0 << 1.0 << 60.0;
}

void beats_test::a_trains_overlap_brings_the_next_in_on_the_beat() {
	QFETCH(double, bpm);
	QFETCH(double, first);
	QFETCH(double, tempo);
	QFETCH(double, next_bpm);
	QFETCH(double, next_first);
	QFETCH(double, next_tempo);
	QFETCH(double, next_seconds);
	constexpr int RATE = 48000;
	const int64_t length = 60 * RATE + 1234;   /* frames out */
	const int64_t next_length = int64_t(next_seconds * RATE);
	snurra_beat_grid grid;
	grid.period = 60.0 * RATE / bpm;
	grid.first = first;
	grid.rate = RATE;
	snurra_beat_grid next_grid = grid;
	next_grid.period = 60.0 * RATE / next_bpm;
	next_grid.first = next_first;

	const int64_t plain = snurra_train_overlap(length, next_length, RATE);
	QCOMPARE(plain, std::min<int64_t>(5 * RATE, next_length / 2));
	snurra_beat_grid none;
	QCOMPARE(snurra_train_overlap(length, next_length, RATE, tempo, next_tempo, &none, &next_grid), plain);

	const int64_t overlap = snurra_train_overlap(length, next_length, RATE, tempo, next_tempo, &grid, &next_grid);
	QVERIFY(overlap > 0 && overlap <= std::min(length, next_length) / 2);
	/* The next one's first beat, as a frame of the first track. */
	const double at = (double(length - overlap) + next_first / next_tempo) * tempo;
	const double beats = (at - first) / grid.period;
	QVERIFY2(std::abs(beats - std::round(beats)) * grid.period < 1.0,
	         qPrintable(QStringLiteral("the next comes in %1 of a beat off").arg(beats - std::round(beats))));
	/* Near the plain overlap's whole bars, where they fit. */
	const double beat = grid.period / tempo;
	const double whole = std::max(1.0, std::round(double(plain) / (4 * beat))) * 4 * beat;
	if (whole <= double(next_length) / 2) QVERIFY(std::abs(double(overlap) - whole) <= beat / 2 + 1);

	/* Dragged to come in elsewhere: 11.3 s chosen is moved onto a beat --
	 * the next one's first beat on one of the first's, by less than half a
	 * beat -- and kept as it is by the train once chosen. */
	const int64_t chosen = std::min<int64_t>(int64_t(11.3 * RATE), std::min(length, next_length) / 2 - 1);
	const int64_t on_beat = snurra_overlap_on_beat(chosen, length, next_length, tempo, next_tempo, &grid, &next_grid);
	const double chosen_at = (double(length - on_beat) + next_first / next_tempo) * tempo;
	const double chosen_beats = (chosen_at - first) / grid.period;
	QVERIFY2(std::abs(chosen_beats - std::round(chosen_beats)) * grid.period < 1.0,
	         qPrintable(QStringLiteral("dragged, it comes in %1 of a beat off").arg(chosen_beats - std::round(chosen_beats))));
	QVERIFY2(std::abs(double(on_beat - chosen)) <= beat / 2 + 1 || on_beat == chosen,
	         qPrintable(QStringLiteral("moved %1 frames from where it was put, a beat %2").arg(on_beat - chosen).arg(beat)));
	QCOMPARE(snurra_train_overlap(length, next_length, RATE, tempo, next_tempo, &grid, &next_grid, on_beat), on_beat);
	/* No grid, as it was put. */
	QCOMPARE(snurra_overlap_on_beat(chosen, length, next_length, tempo, next_tempo, &none, &next_grid), chosen);
	/* The snap's grid a bar: the next one's first beat on a bar line of
	 * the first's, counted from its first beat (sec 3b, the snap's grid). */
	const int64_t on_bar = snurra_overlap_on_beat(chosen, length, next_length, tempo, next_tempo, &grid, &next_grid, 4);
	const double bar_beats = ((double(length - on_bar) + next_first / next_tempo) * tempo - first) / grid.period;
	QVERIFY2(std::abs(bar_beats / 4 - std::round(bar_beats / 4)) * 4 * grid.period < 1.0,
	         qPrintable(QStringLiteral("on a bar's grid, it comes in %1 beats past a bar").arg(bar_beats - 4 * std::round(bar_beats / 4))));
}

/*
 * The timeline as data (project.md sec 3f): a train of three -- 60 s at
 * tempo 1, 30 s at 1.5 (20 s out), 40 s -- each following the one before
 * over the plain 5 s, and a free track coming in at 10 s, nudged 2 s
 * ahead. Each follower comes in where the one before less the overlap
 * ends; a time inside an overlap is the next track's; before a late
 * track, it waits; past the end, nothing; and time_of undoes at.
 */
void beats_test::a_timeline_places_its_tiles() {
	snurra_timeline timeline(RATE);
	int previous = -1;
	for (const auto &spec : { std::pair<double, double>{ 60, 1 }, { 30, 1.5 }, { 40, 1 } }) {
		snurra_timeline_track one;
		one.length = int64_t(spec.first * RATE);
		one.tempo = spec.second;
		one.follows = previous;
		previous = int(timeline.tracks.size());
		timeline.tracks.push_back(one);
	}
	snurra_timeline_track late;
	late.length = 50 * RATE;
	late.offset = 2 * RATE;
	late.position = 10 * RATE;
	timeline.tracks.push_back(late);

	QCOMPARE(timeline.train(1), (std::vector<int>{ 0, 1, 2 }));
	QCOMPARE(timeline.train(3), (std::vector<int>{ 3 }));
	QCOMPARE(timeline.overlap(0), int64_t(5 * RATE));
	QCOMPARE(timeline.overlap(2), int64_t(0));
	QCOMPARE(timeline.start(0), int64_t(0));
	QCOMPARE(timeline.start(1), int64_t(55 * RATE));
	QCOMPARE(timeline.start(2), int64_t(70 * RATE));   /* 55 + 20 out - 5 */
	const std::vector<int> train = timeline.train(0);
	/* In the first overlap: the second track's, 1 s in out, 1.5 s of it. */
	const snurra_timeline::place crossing = timeline.at(train, 56 * RATE);
	QCOMPARE(crossing.track, 1);
	QCOMPARE(crossing.frame, int64_t(1.5 * RATE));
	QCOMPARE(timeline.time_of(crossing.track, crossing.frame), int64_t(56 * RATE));
	QCOMPARE(timeline.at(train, 54 * RATE).track, 0);
	QCOMPARE(timeline.at(train, 110 * RATE).track, -1);
	/* Before the late track: from its offset, after a wait. */
	const snurra_timeline::place before = timeline.at({ 3 }, 4 * RATE);
	QCOMPARE(before.track, 3);
	QCOMPARE(before.frame, int64_t(2 * RATE));
	QCOMPARE(before.wait, int64_t(6 * RATE));
	const snurra_timeline::place inside = timeline.at({ 3 }, 15 * RATE);
	QCOMPARE(inside.frame, int64_t(7 * RATE));
	QCOMPARE(timeline.time_of(3, inside.frame), int64_t(15 * RATE));
	QCOMPARE(timeline.at({}, 0).track, -1);
}

/*
 * Channels seated, not stored (project.md sec 3f): a train alternates
 * over two, its overlaps being at most half a track; a second train
 * connected after the first changes which channel it starts on so that
 * nothing ever sounds twice on one; trains at once take as many as sound together; a channel a
 * track was on is kept where free; a pin is kept and, where it collides,
 * named.
 */
void beats_test::channels_are_seated_so_none_overlaps() {
	auto add = [](snurra_timeline &timeline, int follows, int64_t position = 0) {
		snurra_timeline_track one;
		one.length = 60 * RATE;
		one.follows = follows;
		one.position = position;
		timeline.tracks.push_back(one);
		return int(timeline.tracks.size()) - 1;
	};
	auto overlapping = [](const snurra_timeline &timeline, const snurra_timeline::seating &seated) {
		for (size_t a = 0; a < timeline.tracks.size(); ++a)
			for (size_t b = a + 1; b < timeline.tracks.size(); ++b)
				if (seated.channel[a] == seated.channel[b] && timeline.start(int(a)) < timeline.end(int(b))
				    && timeline.start(int(b)) < timeline.end(int(a)))
					return true;
		return false;
	};
	/* One train of five: 0 1 0 1 0. */
	snurra_timeline one(RATE);
	int previous = -1;
	for (int i = 0; i < 5; ++i) previous = add(one, previous);
	snurra_timeline::seating seated = one.seat();
	QCOMPARE(seated.channel, (std::vector<int>{ 0, 1, 0, 1, 0 }));
	QCOMPARE(seated.channels, 2);

	/* A second train of three, on its own from 1000 s: it starts on 0.
	 * Connected after the first, whose last sits on 0, it comes in while
	 * that one still plays, so it starts on 1 and all of it flips. */
	const int second = add(one, -1, 1000 * RATE);
	add(one, second);
	add(one, second + 1);
	seated = one.seat();
	QCOMPARE(seated.channel[size_t(second)], 0);
	one.tracks[size_t(second)].follows = 4;
	seated = one.seat();
	QCOMPARE(std::vector<int>(seated.channel.begin() + second, seated.channel.end()), (std::vector<int>{ 1, 0, 1 }));
	QCOMPARE(seated.channels, 2);
	QVERIFY(!overlapping(one, seated));

	/* Two trains at once, the second 10 s behind: never more than three
	 * tracks sound together (at 65 s, the first's second and the
	 * second's first two), so three channels, none shared while sounding. */
	snurra_timeline both(RATE);
	previous = -1;
	for (int i = 0; i < 3; ++i) previous = add(both, previous);
	previous = add(both, -1, 10 * RATE);
	for (int i = 0; i < 2; ++i) previous = add(both, previous);
	seated = both.seat();
	QCOMPARE(seated.channels, 3);
	QVERIFY(!overlapping(both, seated));

	/* Where it was, kept while free -- a fourth channel taken for it rather
	 * than the lowest -- and a pin kept, its collision named. */
	both.tracks[3].was = 3;
	seated = both.seat();
	QCOMPARE(seated.channel[3], 3);
	QVERIFY(!overlapping(both, seated));
	both.tracks[1].pinned = 0;   /* on 0 while track 0 still plays there */
	seated = both.seat();
	QCOMPARE(seated.channel[1], 0);
	QCOMPARE(seated.conflicts, std::vector<int>{ 1 });
}

/*
 * A fader's moves over a track (ride.h): held between them, and a part
 * played again the hand's again from there, a step and not a slope from
 * what was before. Written into a track: over its envelope, the level
 * raised for what goes over it, and a long ride in the points a deck has.
 */
void beats_test::a_ride_is_the_last_hand_on_the_fader() {
	snurra_ride ride;
	QVERIFY(ride.empty() && !ride.played());
	for (int64_t frame = 0; frame <= 100000; frame += 1000) ride.at(frame, frame < 50000 ? 1.0 : 0.0);
	int64_t silent = -1;
	QVERIFY(ride.silent_from(silent));
	QCOMPARE(silent, int64_t(50000));
	QCOMPARE(ride.gain_at(49000), 1.0);
	QCOMPARE(ride.gain_at(200000), 0.0);
	/* Back to 20000, the fader at a half this time. */
	ride.at(20000, 0.5);
	ride.at(30000, 0.5);
	QVERIFY(!ride.silent_from(silent));
	QCOMPARE(ride.gain_at(19000), 1.0);
	QCOMPARE(ride.gain_at(20000), 0.5);
	QCOMPARE(ride.gain_at(60000), 0.5);

	snurra_tile_state track;
	track.level = 50;
	track.envelope << qMakePair(qint64(0), 1.0f) << qMakePair(qint64(1000000), 0.5f);
	snurra_shape_level(track, [](double frame) { return frame < 24000 ? 1.0 : 1.5; }, { 0, 23999, 24000 }, RATE);
	QCOMPARE(track.level, 57);   /* at its most 0.75 of 1.5 times 50 */
	auto heard = [&track](double us) {
		const auto &points = track.envelope;
		if (us >= double(points.last().first)) return track.level * double(points.last().second);
		int i = 0;
		while (double(points.at(i + 1).first) <= us) ++i;
		const double t = (us - double(points.at(i).first)) / double(points.at(i + 1).first - points.at(i).first);
		return track.level * (points.at(i).second + (points.at(i + 1).second - points.at(i).second) * t);
	};
	QVERIFY2(std::abs(heard(250000) - 50 * 0.875) < 0.2, qPrintable(QString::number(heard(250000))));
	QVERIFY2(std::abs(heard(750000) - 75 * 0.625) < 0.2, qPrintable(QString::number(heard(750000))));
	QVERIFY2(std::abs(heard(2000000) - 37.5) < 0.2, qPrintable(QString::number(heard(2000000))));

	snurra_ride shaken;
	for (int64_t i = 0; i < 2000; ++i) shaken.at(i * 960, 0.5 + 0.5 * std::sin(double(i) * 0.01));
	snurra_tile_state plain;
	snurra_shape_level(plain, [&shaken](double frame) { return shaken.gain_at(frame); }, shaken.frames(), RATE);
	QVERIFY(plain.envelope.size() > 4 && plain.envelope.size() <= snurra_deck::ENVELOPE_POINTS);
}

/*
 * A player's set rendered to FLAC (snurra_render_set; the holder,
 * 2026-12-07): the ramp train above, rendered and read back, is the
 * timeline's own samples to the 24 bits kept, every frame of it; through
 * a master at half level, half of them; and a render stopped by its
 * progress leaves no file.
 */
void beats_test::a_set_renders_to_flac_as_it_plays() {
	std::vector<snurra_tile_state> player(2);
	for (int i = 0; i < 2; ++i) {
		player[size_t(i)].source = QStringLiteral("snurra-test:ramp");
		player[size_t(i)].duration_us = 2000000;
		player[size_t(i)].column = i;
	}
	player[1].overlap_us = 500000;
	player[1].level = 50;
	player[1].tempo = 2;
	player[1].key_lock = false;
	std::unique_ptr<snurra_source> timeline = snurra_open_timeline(player, RATE);
	const int64_t length = timeline->length();
	std::vector<float> heard(size_t(2 * length));
	QCOMPARE(int64_t(timeline->read(heard.data(), int(length))), length);

	QTemporaryDir dir;
	auto rendered = [&](const snurra_master_settings &master, const QString &name) {
		const QString path = dir.filePath(name);
		QString error;
		double last = 0;
		const bool made = snurra_render_set(player, path, master, RATE, [&last](double done) {
			last = done;
			return true;
		}, &error);
		std::vector<float> back;
		if (!made) {
			qWarning("render: %s", qPrintable(error));
			return back;
		}
		[&] { QCOMPARE(last, 1.0); }();
		std::unique_ptr<snurra_source> file = snurra_open_source(path, RATE, 0);
		if (!file) return back;
		back.resize(size_t(2 * (length + RATE)));
		int64_t got = 0;
		for (int n; (n = file->read(back.data() + 2 * got, int(length + RATE - got))) > 0;) got += n;
		back.resize(size_t(2 * got));
		return back;
	};
	const double step = 1.0 / 8388608.0;
	/* The ramp's right channel is 1, so the crossing sums past full
	 * scale: unlimited and at half level, every sample is the timeline's
	 * halved; and the left, the ramp's index, is the timeline's at full. */
	snurra_master_settings open;
	open.limiter = false;
	const std::vector<float> plain = rendered(open, QStringLiteral("set.flac"));
	QCOMPARE(int64_t(plain.size() / 2), length);
	double worst = 0;
	for (size_t i = 0; i < plain.size(); i += 2) worst = std::max(worst, std::abs(double(plain[i]) - double(heard[i])));
	qInfo("rendered %lld frames, the left worst %.3g from the timeline (a 24-bit step is %.3g)", qlonglong(length), worst, step);
	QVERIFY(worst <= step);
	snurra_master_settings half = open;
	half.level = 0.5f;
	const std::vector<float> quiet = rendered(half, QStringLiteral("half.flac"));
	QCOMPARE(quiet.size(), plain.size());
	/* Past the level's 10 ms easing, half of every sample. */
	double off = 0;
	for (size_t i = size_t(2 * RATE / 50); i < quiet.size(); ++i) off = std::max(off, std::abs(double(quiet[i]) - 0.5 * double(heard[i])));
	QVERIFY2(off <= step, qPrintable(QString::number(off)));
	/* As the room hears it, the limiter on: never past full scale, where
	 * the timeline goes past it. */
	const std::vector<float> limited = rendered(snurra_master_settings{}, QStringLiteral("limited.flac"));
	float loudest = 0, timeline_loudest = 0;
	for (float v : limited) loudest = std::max(loudest, std::abs(v));
	for (float v : heard) timeline_loudest = std::max(timeline_loudest, std::abs(v));
	qInfo("loudest: the timeline %.3f, the render %.3f", double(timeline_loudest), double(loudest));
	QVERIFY(timeline_loudest > 1.05f);
	QVERIFY(loudest <= 1.0f);

	const QString stopped = dir.filePath(QStringLiteral("stopped.flac"));
	QString why;
	QVERIFY(!snurra_render_set(player, stopped, snurra_master_settings{}, RATE, [](double) { return false; }, &why));
	QCOMPARE(why, QStringLiteral("stopped"));
	QVERIFY(!QFileInfo::exists(stopped));
	/* A file already there -- a tune picked to render over -- is as it
	 * was after a render stopped, or with nothing in it, and nothing is
	 * left beside it; a whole render replaces it. */
	const QByteArray tune(1000, 't');
	{
		QFile there(stopped);
		QVERIFY(there.open(QIODevice::WriteOnly) && there.write(tune) == tune.size());
	}
	auto holds = [&stopped] {
		QFile there(stopped);
		return there.open(QIODevice::ReadOnly) ? there.readAll() : QByteArray();
	};
	QVERIFY(!snurra_render_set(player, stopped, snurra_master_settings{}, RATE, [](double) { return false; }, &why));
	QCOMPARE(holds(), tune);
	QVERIFY(!snurra_render_set({}, stopped, snurra_master_settings{}, RATE, nullptr, &why));
	QCOMPARE(holds(), tune);
	QCOMPARE(QDir(dir.path()).entryList({ QStringLiteral("stopped.flac*") }, QDir::Files | QDir::Hidden), QStringList{ QStringLiteral("stopped.flac") });
	QVERIFY2(snurra_render_set(player, stopped, snurra_master_settings{}, RATE, nullptr, &why), qPrintable(why));
	QVERIFY(holds().startsWith("fLaC"));

	/* A window's set is its tiles' states: the same two tracks added to a
	 * window render as the player they make. */
	snurra_node node;
	for (const snurra_tile_state &one : player) node.add_tile(one);
	const std::vector<snurra_tile_state> set = node.set_states();
	QCOMPARE(int(set.size()), 2);
	const QString window = dir.filePath(QStringLiteral("window.flac"));
	QVERIFY(snurra_render_set(set, window, open, RATE, nullptr, &why));
	std::unique_ptr<snurra_source> made = snurra_open_source(window, RATE, 0);
	QVERIFY(made);
	QCOMPARE(made->length(), snurra_open_timeline(set, RATE)->length());
	QCOMPARE(made->length(), length);

	/* And the window's own "Render the set to FLAC...", the file given
	 * rather than asked: the set rendered on its thread, the progress
	 * shown, then gone. */
	const QString chosen = dir.filePath(QStringLiteral("chosen.flac"));
	node.render_set(chosen);
	QVERIFY(node.findChild<QProgressDialog *>());
	QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(chosen) && !node.findChild<QProgressDialog *>(), 20000);
	std::unique_ptr<snurra_source> by_menu = snurra_open_source(chosen, RATE, 0);
	QVERIFY(by_menu);
	QCOMPARE(by_menu->length(), length);
	/* Each tile's knob with it, as the window plays it: the second's a
	 * high pass all the way up, the first as it was. */
	auto loud = [](const QString &file, double from) {
		std::unique_ptr<snurra_source> read = snurra_open_source(file, RATE, 0);
		if (!read) return -1.0;
		read->seek(int64_t(from * RATE));
		std::vector<float> sound(size_t(2 * (RATE / 5)), 0.0f);
		read->read(sound.data(), RATE / 5);
		double sum = 0;
		for (float v : sound) sum += double(v) * double(v);
		return std::sqrt(sum / double(sound.size()));
	};
	snurra_tile *second = nullptr;
	for (snurra_tile *tile : node.findChildren<snurra_tile *>())
		if (tile->state().column == 1) second = tile;
	QVERIFY(second);
	second->set_filter(1);
	const QString turned = dir.filePath(QStringLiteral("turned.flac"));
	node.render_set(turned);
	QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(turned) && !node.findChild<QProgressDialog *>(), 20000);
	const double late = double(length) / RATE - 0.25;
	qInfo("a window's knob rendered: the first track %.4f then %.4f, the second %.4f then %.4f", loud(chosen, 0.2), loud(turned, 0.2), loud(chosen, late), loud(turned, late));
	QVERIFY(loud(chosen, late) > 0.01 && loud(turned, late) < 0.1 * loud(chosen, late));
	QVERIFY(std::abs(loud(turned, 0.2) - loud(chosen, 0.2)) < 0.01 * loud(chosen, 0.2));
}

/*
 * A player's output as a source (project.md sec 3f, step 2), heard sample
 * by sample through the test ramp, whose left channel is the frame's own
 * index: a train of two 2 s tracks crossing over 0.5 s, the second at
 * half level and tempo 2. Before the crossfade, the first track's frames
 * as they are; in it, the two on a quarter circle; after it, every second
 * frame of the second at half. A seek lands on the very samples a read
 * through gives, and the same player inside a tile of another player
 * sounds the same.
 */
void beats_test::a_player_sounds_as_its_tiles() {
	std::vector<snurra_tile_state> player(2);
	for (int i = 0; i < 2; ++i) {
		player[size_t(i)].source = QStringLiteral("snurra-test:ramp");
		player[size_t(i)].duration_us = 2000000;
		player[size_t(i)].column = i;
	}
	player[1].overlap_us = 500000;
	player[1].level = 50;
	player[1].tempo = 2;   /* 1 s out */
	player[1].key_lock = false;   /* varispeed, every second frame (key lock is on by default) */
	std::unique_ptr<snurra_source> source = snurra_open_timeline(player, RATE);
	const int64_t second_starts = 2 * RATE - RATE / 2;
	QCOMPARE(source->length(), second_starts + RATE);
	std::vector<float> heard(size_t(2 * source->length()));
	QCOMPARE(int64_t(source->read(heard.data(), int(source->length()))), source->length());
	QVERIFY(source->at_end());
	const double frame = 1.0 / SNURRA_RAMP_SCALE;
	/* Not the last 32 frames: the ramp is cut there at its full height, and
	 * the frames read between it and the silence after are the sinc's. */
	for (int64_t t = 0; t < source->length() - 32; t += 97) {
		double left = 0, right = 0;
		if (t < second_starts + RATE / 2) {   /* the first, fading out over its last 0.5 s */
			const double out = t < second_starts ? 1 : std::cos(double(t - second_starts) / (RATE / 2) * M_PI_2);
			left += out * double(t) * frame;
			right += out;
		}
		if (t >= second_starts) {   /* the second, fading in, at half and twice the speed */
			const double in = t < second_starts + RATE / 2 ? std::sin(double(t - second_starts) / (RATE / 2) * M_PI_2) : 1;
			left += 0.5 * in * double(2 * (t - second_starts)) * frame;
			right += 0.5 * in;
		}
		QVERIFY2(std::abs(heard[size_t(2 * t)] - left) < 0.5 * frame && std::abs(heard[size_t(2 * t + 1)] - right) < 1e-5,
		         qPrintable(QStringLiteral("at %1: %2 %3, meant %4 %5").arg(t).arg(heard[size_t(2 * t)] / frame)
		                            .arg(heard[size_t(2 * t + 1)]).arg(left / frame).arg(right)));
	}
	/* Sought into the crossfade: the samples a read through gave. */
	const int64_t at = second_starts + 777;
	source->seek(at);
	std::vector<float> again(2 * 2000);
	QCOMPARE(source->read(again.data(), 2000), 2000);
	for (int i = 0; i < 2 * 2000; ++i) QCOMPARE(again[size_t(i)], heard[size_t(2 * at + i)]);

	/* Nested: the player as one tile of another, as long as it is. */
	std::vector<snurra_tile_state> outer(1);
	outer[0].source = QStringLiteral("a mix");
	outer[0].duration_us = snurra_frames_to_us(source->length(), RATE);
	outer[0].player = player;
	std::unique_ptr<snurra_source> nested = snurra_open_timeline(outer, RATE);
	QCOMPARE(nested->length(), source->length());
	std::vector<float> inside(heard.size());
	QCOMPARE(int64_t(nested->read(inside.data(), int(nested->length()))), nested->length());
	for (size_t i = 0; i < heard.size(); ++i)
		QVERIFY2(std::abs(inside[i] - heard[i]) < 0.5 * frame, qPrintable(QStringLiteral("nested, at %1").arg(i / 2)));
}

/*
 * A nested track's EQ (project.md sec 3f): an 8 kHz tone in a player, its
 * high band killed, comes out as the deck's own isolator makes it of the
 * same samples, frame for frame -- and far down, the kill being one.
 */
void beats_test::a_nested_tracks_eq_is_the_decks() {
	std::vector<snurra_tile_state> player(1);
	player[0].source = QStringLiteral("tone:8000");
	player[0].duration_us = 1000000;
	player[0].eq.set_part(2, SNURRA_EQ_KILL);
	std::unique_ptr<snurra_source> source = snurra_open_timeline(player, RATE);
	std::vector<float> heard(size_t(2 * RATE));
	QCOMPARE(source->read(heard.data(), RATE), RATE);
	snurra_isolator isolator;
	isolator.make(RATE);
	const float gain[3] = { 1, 1, 0 };
	double in = 0, out = 0;
	for (int n = 0; n < RATE; ++n) {
		const float x = float(0.2 * std::sin(2 * M_PI * 8000.0 / RATE * double(n)));
		const float left = isolator.run(x, 0, gain);
		const float right = isolator.run(x, 1, gain);
		QVERIFY2(heard[size_t(2 * n)] == left && heard[size_t(2 * n + 1)] == right, qPrintable(QStringLiteral("at %1").arg(n)));
		if (n >= RATE / 10) {
			in += double(x) * x;
			out += double(left) * left;
		}
	}
	const double db = 10 * std::log10(out / in);
	QVERIFY2(db < -40, qPrintable(QStringLiteral("the killed band at %1 dB").arg(db)));
}

/*
 * A player's waveform is its whole mix (project.md sec 3f): a tone that
 * comes in at 1 s on a player 2 s long gives silent columns before it
 * and its own height, 0.2, after -- read over the timeline, on a thread.
 */
void beats_test::a_players_waveform_is_its_mix() {
	std::vector<snurra_tile_state> player(2);
	player[0].source = QStringLiteral("snurra-test:silence-for-a-second");
	player[0].duration_us = 1000000;
	player[1].source = QStringLiteral("tone:440");
	player[1].duration_us = 1000000;
	player[1].row = 1;
	player[1].lane_start_us = 1000000;
	std::vector<float> columns(16, -1);
	std::atomic<int> filled{ 0 };
	{
		snurra_peaks peaks([&player](std::function<bool()> stopped) { return snurra_open_timeline(player, RATE, std::move(stopped)); },
		                   16, [&columns, &filled](int first, const std::vector<snurra_peak> &values) {
			                   for (size_t i = 0; i < values.size(); ++i) columns[size_t(first) + i] = values[i].all;
			                   filled += int(values.size());
		                   });
		QTRY_COMPARE_WITH_TIMEOUT(filled.load(), 16, 5000);
	}
	for (int c = 0; c < 8; ++c) QVERIFY2(columns[size_t(c)] < 1e-6f, qPrintable(QStringLiteral("column %1: %2").arg(c).arg(columns[size_t(c)])));
	for (int c = 9; c < 16; ++c)
		QVERIFY2(qAbs(columns[size_t(c)] - 0.2f) < 0.01f, qPrintable(QStringLiteral("column %1: %2").arg(c).arg(columns[size_t(c)])));
}

/*
 * A player's tracks never analysed (project.md sec 3f): two tunes fresh
 * from a folder, 120 and 128 BPM, as a player in a tile standing in the
 * second. The tile analyses them itself, keeps what it finds as a deck
 * would, and its beat becomes the second's -- so sync follows the mix.
 */
void beats_test::a_players_tracks_are_analysed_in_its_tile() {
	QTemporaryDir dir;
	std::vector<snurra_tile_state> player(2);
	const double bpm[2] = { 120, 128 };
	for (int i = 0; i < 2; ++i) {
		const made_t made = beat(bpm[i], 0.1, false, 20);
		QByteArray pcm;
		for (float v : made.mono) {
			const qint16 sample = qint16(std::clamp(v, -1.0f, 1.0f) * 30000);
			pcm.append(reinterpret_cast<const char *>(&sample), 2);
		}
		auto le32 = [](quint32 v) { return QByteArray(reinterpret_cast<const char *>(&v), 4); };
		auto le16 = [](quint16 v) { return QByteArray(reinterpret_cast<const char *>(&v), 2); };
		const QString path = dir.filePath(QStringLiteral("%1.wav").arg(i));
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write("RIFF" + le32(quint32(36 + pcm.size())) + "WAVEfmt " + le32(16) + le16(1) + le16(1) + le32(RATE)
		           + le32(RATE * 2) + le16(2) + le16(16) + "data" + le32(quint32(pcm.size())) + pcm);
		file.close();
		snurra_beat_grid none;
		QVERIFY(!snurra_cached_beats(path, -1, RATE, none));
		player[size_t(i)].source = path;
		player[size_t(i)].duration_us = 20000000;
		player[size_t(i)].column = i;
	}
	const snurra_timeline timeline = snurra_timeline_from(player, RATE);
	snurra_node node;
	snurra_tile_state state;
	state.source = QStringLiteral("2 tracks");
	state.player = player;
	state.duration_us = snurra_frames_to_us(timeline.end(1), RATE);
	state.position_us = snurra_frames_to_us(timeline.start(1) + 5 * RATE, RATE);
	state.sampled_at_us = snurra_clock_us();
	snurra_tile *tile = node.add_tile(state);
	const double period = 60.0 * RATE / 128;
	QTRY_VERIFY_WITH_TIMEOUT(tile->beats().valid() && qAbs(tile->beats().period - period) < 1, 30000);
	snurra_beat_grid kept;
	QVERIFY(snurra_cached_beats(player[1].source, -1, RATE, kept));
	QVERIFY(qAbs(kept.period - period) < 1);
}

void beats_test::a_beat_is_found_to_the_frame_data() {
	QTest::addColumn<double>("bpm");
	QTest::addColumn<double>("first");
	QTest::addColumn<bool>("pattern");
	QTest::newRow("kick, 120") << 120.0 << 0.0 << false;
	QTest::newRow("pattern, 128") << 128.0 << 0.137 << true;
	QTest::newRow("pattern, 87.5") << 87.5 << 0.5 << true;
	QTest::newRow("pattern, 140") << 140.0 << 0.31 << true;
	QTest::newRow("pattern, 127.3") << 127.3 << 0.05 << true;
	/* Breaks and drum and bass: kick and snare in turn at 164 and 172,
	 * once taken for half-time 82 and 86 ("Beats Of Burden"). */
	QTest::newRow("pattern, 164") << 164.0 << 0.2 << true;
	QTest::newRow("pattern, 172") << 172.0 << 0.0 << true;
}

void beats_test::a_beat_is_found_to_the_frame() {
	QFETCH(double, bpm);
	QFETCH(double, first);
	QFETCH(bool, pattern);
	made_t made = beat(bpm, first, pattern);
	memory_source source(made.mono);
	const snurra_beat_grid grid = snurra_find_beats(source, RATE);
	QVERIFY2(grid.valid(), qPrintable(QStringLiteral("no beat found (confidence %1)").arg(grid.confidence)));
	/* Every true beat against the nearest grid line: over a minute, a
	 * tempo off by 0.01 BPM at 128 drifts by 5 ms. */
	double worst = 0;
	double mean = 0;
	for (double at : made.beats) {
		const double k = std::round((at - grid.first) / grid.period);
		const double error = (grid.first + k * grid.period - at) / RATE * 1000;
		worst = std::max(worst, std::abs(error));
		mean += error;
	}
	mean /= double(made.beats.size());
	qInfo("%.2f BPM found as %.4f (confidence %.1f); every beat within %.2f ms, %.2f ms late on average",
	      bpm, grid.bpm(), grid.confidence, worst, mean);
	QVERIFY2(std::abs(grid.bpm() - bpm) < 0.02, qPrintable(QStringLiteral("%1 BPM, not %2").arg(grid.bpm()).arg(bpm)));
	QVERIFY2(worst < 10, qPrintable(QStringLiteral("a beat %1 ms off the grid").arg(worst)));
}

void beats_test::what_has_no_beat_is_given_none_data() {
	QTest::addColumn<int>("kind");
	QTest::newRow("white noise") << 0;
	QTest::newRow("a steady tone") << 1;
	QTest::newRow("hits at random times") << 2;
}

void beats_test::what_has_no_beat_is_given_none() {
	QFETCH(int, kind);
	std::vector<float> mono(size_t(60) * RATE, 0.0f);
	std::mt19937 noise(11);
	std::uniform_real_distribution<float> white(-0.3f, 0.3f);
	if (kind == 0)
		for (float &v : mono) v = white(noise);
	if (kind == 1)
		for (size_t i = 0; i < mono.size(); ++i) mono[i] = float(0.3 * std::sin(2 * M_PI * 440 * double(i) / RATE));
	if (kind == 2) {
		std::exponential_distribution<double> gap(2.0);   /* two a second, at random */
		for (double at = 0; at < double(mono.size()); at += gap(noise) * RATE) add_hit(mono, at, KICK, noise);
	}
	memory_source source(mono);
	const snurra_beat_grid grid = snurra_find_beats(source, RATE);
	qInfo("confidence %.2f", grid.confidence);
	QVERIFY2(!grid.valid(), qPrintable(QStringLiteral("a beat at %1 BPM was found").arg(grid.bpm())));
}

/*
 * A steady tone through a lossy codec: the codec's frames (AAC's 1024
 * samples, 21 ms) leave a faint ripple at their own period in the onsets,
 * which a fold can find. Seen in the player on a test video's 440 Hz
 * tone, shown as 4 bars and a waveform full of beats. No beat.
 */
void beats_test::an_encoded_steady_tone_has_no_beat_data() {
	QTest::addColumn<QString>("codec");
	QTest::newRow("aac") << QStringLiteral("aac");
	QTest::newRow("mp3") << QStringLiteral("libmp3lame");
	QTest::newRow("opus") << QStringLiteral("libopus");
}

void beats_test::an_encoded_steady_tone_has_no_beat() {
	QFETCH(QString, codec);
	const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
	if (ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("tone.mka"));
	QProcess make;
	make.start(ffmpeg, { QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y"), QStringLiteral("-f"),
	                     QStringLiteral("lavfi"), QStringLiteral("-i"), QStringLiteral("sine=f=440:d=30"),
	                     QStringLiteral("-c:a"), codec, path });
	QVERIFY(make.waitForFinished(60000) && make.exitCode() == 0);
	std::unique_ptr<snurra_source> source = snurra_open_source(path, RATE, 0);
	const snurra_beat_grid grid = snurra_find_beats(*source, RATE);
	qInfo("%s: confidence %.2f", qPrintable(codec), grid.confidence);
	QVERIFY2(!grid.valid(), qPrintable(QStringLiteral("a beat at %1 BPM was found").arg(grid.bpm())));
}

/* And the other way: a made pattern at 128 BPM through AAC is still
 * found, at its tempo, every beat on the grid. */
void beats_test::an_encoded_beat_is_still_found() {
	const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
	if (ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	made_t made = beat(128, 0.2, true, 30);
	QTemporaryDir dir;
	const QString raw = dir.filePath(QStringLiteral("beat.f32"));
	QFile file(raw);
	QVERIFY(file.open(QIODevice::WriteOnly));
	file.write(reinterpret_cast<const char *>(made.mono.data()), qint64(made.mono.size() * sizeof(float)));
	file.close();
	const QString path = dir.filePath(QStringLiteral("beat.m4a"));
	QProcess make;
	make.start(ffmpeg, { QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y"), QStringLiteral("-f"),
	                     QStringLiteral("f32le"), QStringLiteral("-ar"), QStringLiteral("48000"), QStringLiteral("-ac"),
	                     QStringLiteral("1"), QStringLiteral("-i"), raw, QStringLiteral("-c:a"), QStringLiteral("aac"), path });
	QVERIFY(make.waitForFinished(60000) && make.exitCode() == 0);
	std::unique_ptr<snurra_source> source = snurra_open_source(path, RATE, 0);
	const snurra_beat_grid grid = snurra_find_beats(*source, RATE);
	QVERIFY2(grid.valid(), qPrintable(QStringLiteral("no beat (confidence %1)").arg(grid.confidence)));
	double worst = 0;
	for (double at : made.beats) {
		const double k = std::round((at - grid.first) / grid.period);
		worst = std::max(worst, std::abs(grid.first + k * grid.period - at) / RATE * 1000);
	}
	qInfo("through AAC: %.4f BPM, every beat within %.2f ms", grid.bpm(), worst);
	QVERIFY2(std::abs(grid.bpm() - 128) < 0.05, qPrintable(QStringLiteral("%1 BPM").arg(grid.bpm())));
	QVERIFY2(worst < 10, qPrintable(QStringLiteral("a beat %1 ms off").arg(worst)));
}

namespace {
/* Bars of chords over a beat at 120 BPM, a bar of two seconds each: the
 * notes and a bass under them, as chords() makes them. */
std::vector<float> song(const std::vector<std::array<int, 3>> &bars) {
	std::vector<float> mono = beat(120, 0, false, int(bars.size()) * 2).mono;
	const size_t each = 2 * RATE;
	for (size_t i = 0; i < mono.size() && i / each < bars.size(); ++i) {
		const std::array<int, 3> &chord = bars[i / each];
		const double t = double(i) / RATE;
		double v = 0;
		for (int note : chord) {
			const double hz = 440 * std::pow(2.0, (note - 69) / 12.0);
			for (int h = 1; h <= 4; ++h) v += 0.05 / h * std::sin(2 * M_PI * hz * h * t);
		}
		v += 0.08 * std::sin(2 * M_PI * 440 * std::pow(2.0, (chord[0] - 12 - 69) / 12.0) * t);
		mono[i] += float(v);
	}
	return mono;
}
}

/*
 * The catchiness meter's own parts (beats.h): a song of verse, chorus,
 * verse, chorus, bridge, chorus, chorus, verse -- four bars each -- against as
 * many bars of chords drawn at random, which never come back. The song's
 * bars come back, its chorus four times and so its hook full, first heard
 * at its first chorus or verse; the random one's do not, and its hook is
 * none. With the hook or the repeat not measured, it fails.
 */
void beats_test::a_song_whose_chorus_comes_back_is_catchier_than_chords_that_never_do() {
	const std::vector<std::array<int, 3>> verse{ { 57, 60, 64 }, { 53, 57, 60 }, { 60, 64, 67 }, { 55, 59, 62 } };
	const std::vector<std::array<int, 3>> chorus{ { 62, 66, 69 }, { 57, 61, 64 }, { 59, 62, 66 }, { 55, 59, 62 } };
	const std::vector<std::array<int, 3>> bridge{ { 64, 67, 71 }, { 60, 64, 67 }, { 62, 66, 69 }, { 59, 62, 66 } };
	std::vector<std::array<int, 3>> form;
	for (const auto *part : { &verse, &chorus, &verse, &chorus, &bridge, &chorus, &chorus, &verse }) form.insert(form.end(), part->begin(), part->end());
	std::mt19937 draw(11);
	std::vector<std::array<int, 3>> random;
	for (size_t b = 0; b < form.size(); ++b) {
		const int root = 48 + int(draw() % 24);
		const bool minor = draw() % 2;
		random.push_back({ root, root + (minor ? 3 : 4), root + 7 });
	}
	memory_source made(song(form));
	const snurra_beat_grid sung = snurra_find_beats(made, RATE);
	memory_source drawn(song(random));
	const snurra_beat_grid noise = snurra_find_beats(drawn, RATE);
	snurra_catchy_parts parts;
	const int catchy = snurra_catchiness(sung, -1, &parts);
	snurra_catchy_parts other;
	const int less = snurra_catchiness(noise, -1, &other);
	qInfo("song: %d (repeat %.2f hook %.2f pulse %.2f tonal %.2f at %.1f s); random: %d (repeat %.2f hook %.2f)", catchy, parts.repeat, parts.hook,
	      parts.pulse, parts.tonal, sung.hook_at / RATE, less, other.repeat, other.hook);
	QVERIFY(sung.valid());
	QVERIFY2(parts.repeat >= 0.6f, qPrintable(QString::number(parts.repeat)));
	QCOMPARE(parts.hook, 1.0f);
	QVERIFY2(other.repeat <= 0.2f, qPrintable(QString::number(other.repeat)));
	QVERIFY2(other.hook <= 0.34f, qPrintable(QString::number(other.hook)));
	QVERIFY2(catchy > less + 20, qPrintable(QStringLiteral("%1 %2").arg(catchy).arg(less)));
	/* The hook: the chorus, heard four times, at its first -- 8 s in --
	 * within a beat. */
	QVERIFY2(std::abs(sung.hook_at / RATE - 8) < 0.6, qPrintable(QString::number(sung.hook_at / RATE)));
	/* Kept and given back as found. */
	QTemporaryDir dir;
	const QByteArray was = qgetenv("SNURRA_CACHE");
	qputenv("SNURRA_CACHE", dir.path().toUtf8());
	auto put_back = qScopeGuard([was] { qputenv("SNURRA_CACHE", was); });
	const QString file = dir.filePath(QStringLiteral("song.wav"));
	{
		QFile out(file);
		QVERIFY(out.open(QIODevice::WriteOnly));
		out.write("stands for the file");
	}
	snurra_cache_beats(file, -1, sung);
	snurra_beat_grid back;
	QVERIFY(snurra_cached_beats(file, -1, RATE / 2, back));
	/* Kept to four figures. */
	QVERIFY(std::abs(back.repeat - sung.repeat) < 1e-3f && std::abs(back.hook - sung.hook) < 1e-3f && std::abs(back.pulse - sung.pulse) < 1e-2f);
	QVERIFY(std::abs(back.hook_at - sung.hook_at / 2) < 1);
	QCOMPARE(snurra_catchiness(back), catchy);
	/* With the words: a chorus sung again raises it. */
	QVERIFY(snurra_catchiness(sung, 1.0) > catchy);
}

/*
 * A measurement, not a check: the catchiness of each file in
 * $SNURRA_CATCHY_FILES (one path a line), with its parts -- how the meter
 * was set against the holder's collection (project.md sec 3i). Skipped
 * without it.
 */
/*
 * A voice moves the number only where there is one (the holder,
 * 2026-12-18: "Most dancefloor hits have no voice"): none, or Demucs's
 * leakage, the same as not known; one that stands out, toward the top.
 * Off the beat (a mix: rating.h) takes it down, to 60 at worst. And why
 * that is told by the decks and not heard: the beat's clarity, full from
 * 12, is as full for one deck as for two a sixteenth or an eighth apart.
 */
void beats_test::a_voice_adds_where_there_is_one_and_off_the_beat_takes_away() {
	const std::vector<std::array<int, 3>> verse{ { 57, 60, 64 }, { 53, 57, 60 }, { 60, 64, 67 }, { 55, 59, 62 } };
	std::vector<std::array<int, 3>> form;
	for (int i = 0; i < 6; ++i) form.insert(form.end(), verse.begin(), verse.end());
	const std::vector<float> one = song(form);
	memory_source made(one);
	snurra_beat_grid grid = snurra_find_beats(made, RATE);
	/* Less of it coming back than this loop, to leave room above. */
	grid.repeat = 0.4f;
	grid.hook = 0.5f;
	const int unknown = snurra_catchiness(grid);
	QVERIFY(unknown > 0 && unknown < 80);
	QCOMPARE(snurra_catchiness(grid, -1, nullptr, 0.0), unknown);
	QCOMPARE(snurra_catchiness(grid, -1, nullptr, 0.05), unknown);
	const int sung = snurra_catchiness(grid, -1, nullptr, 0.4);
	qInfo("without a voice %d, with one standing out %d", unknown, sung);
	QVERIFY(sung > unknown && sung <= 100);
	QCOMPARE(snurra_catchiness(grid, -1, nullptr, -1, 1.0), unknown);
	QVERIFY(std::abs(snurra_catchiness(grid, -1, nullptr, -1, 0.0) - unknown * 0.6) <= 1);

	auto mixed = [&one](double beats_late) {
		std::vector<float> out = one;
		const size_t late = size_t(beats_late * RATE / 2);   /* 120 BPM */
		for (size_t i = late; i < out.size(); ++i) out[i] = 0.5f * (one[i] + one[i - late]);
		return out;
	};
	for (const double late : { 0.25, 0.5 }) {
		memory_source apart(mixed(late));
		snurra_catchy_parts parts;
		snurra_catchiness(snurra_find_beats(apart, RATE), -1, &parts);
		qInfo("two a beat's %.2f apart: its clarity %.2f, as full as one", late, parts.pulse);
	}
}

/*
 * Kicks four on the floor against a 2-step's -- the first beat, and the
 * second's "and" with the third left empty -- with a hat on every "and":
 * the hats are no syncopation, the 2-step's kicks are. Its groove adds,
 * four on the floor's takes nothing away, and both are kept.
 */
void beats_test::syncopation_is_heard_and_its_groove_adds() {
	auto kicks = [](const std::vector<double> &places) {
		const int beat = RATE / 2;   /* 120 BPM */
		std::vector<float> mono(size_t(beat) * 4 * 24, 0.0f);
		for (size_t bar = 0; bar < 24; ++bar) {
			for (double place : places) {
				const size_t at = bar * 4 * size_t(beat) + size_t(place * beat);
				for (size_t i = 0; i < size_t(RATE / 8) && at + i < mono.size(); ++i)
					mono[at + i] += float(0.8 * std::sin(2 * M_PI * 55 * double(i) / RATE) * std::exp(-double(i) / (RATE / 30.0)));
			}
			for (int b = 0; b < 4; ++b) {
				const size_t at = bar * 4 * size_t(beat) + size_t((b + 0.5) * beat);
				for (size_t i = 0; i < size_t(RATE / 40) && at + i < mono.size(); ++i)
					mono[at + i] += float(0.2 * (((i * 7919) % 200) / 100.0 - 1) * std::exp(-double(i) / (RATE / 200.0)));
			}
		}
		return mono;
	};
	memory_source floor(kicks({ 0, 1, 2, 3 }));
	memory_source two_step(kicks({ 0, 1.5, 3 }));
	const snurra_beat_grid steady = snurra_find_beats(floor, RATE), broken = snurra_find_beats(two_step, RATE);
	qInfo("four on the floor: syncopation %.3f; a 2-step: %.3f", steady.syncopation, broken.syncopation);
	QVERIFY(steady.syncopation >= 0 && steady.syncopation < 0.12);
	QVERIFY(broken.syncopation > steady.syncopation + 0.1);
	snurra_catchy_parts parts;
	snurra_beat_grid plain = steady;
	plain.repeat = 0.5f;
	plain.hook = 0.5f;
	plain.syncopation = -1;
	const int without = snurra_catchiness(plain);
	plain.syncopation = steady.syncopation;
	QCOMPARE(snurra_catchiness(plain, -1, &parts), without);
	QCOMPARE(parts.groove, 0.0f);
	plain.syncopation = 0.27f;
	QVERIFY(snurra_catchiness(plain, -1, &parts) > without);
	QCOMPARE(parts.groove, 1.0f);
	/* Kept and given back. */
	QTemporaryDir dir;
	const QByteArray was = qgetenv("SNURRA_CACHE");
	qputenv("SNURRA_CACHE", dir.path().toUtf8());
	auto put_back = qScopeGuard([was] { qputenv("SNURRA_CACHE", was); });
	const QString file = dir.filePath(QStringLiteral("two_step.wav"));
	{
		QFile out(file);
		QVERIFY(out.open(QIODevice::WriteOnly));
		out.write("stands for the file");
	}
	snurra_cache_beats(file, -1, broken);
	snurra_beat_grid back;
	QVERIFY(snurra_cached_beats(file, -1, RATE, back));
	QVERIFY(back.complete);
	QVERIFY(std::abs(back.syncopation - broken.syncopation) < 1e-3f);
}

/*
 * The meters on what goes out (meter.h), against EBU Tech 3341's own
 * case: a 1 kHz sine at -23 dBFS on both channels is -23 LUFS, momentary,
 * short-term and integrated, within 0.1; its RMS 3 dB under its peak.
 * Then near silence, which the gate leaves out: the integrated stays.
 */
void beats_test::the_loudness_meter_reads_as_ebu_r128_says() {
	snurra_loudness_meter meter;
	constexpr int rate = 48000;
	const double amplitude = std::pow(10.0, -23.0 / 20);
	std::vector<float> block(2 * 480);
	auto play = [&](double level, double seconds, double &phase) {
		for (int b = 0; b < int(seconds * 100); ++b) {
			for (size_t i = 0; i < block.size() / 2; ++i) {
				const float x = float(level * std::sin(phase));
				phase += 2 * M_PI * 1000 / rate;
				block[2 * i] = block[2 * i + 1] = x;
			}
			meter.measure(block.data(), int(block.size() / 2), rate);
		}
	};
	double phase = 0;
	play(amplitude, 5, phase);
	snurra_loudness now = meter.read();
	qInfo("-23 dBFS: momentary %.2f, short-term %.2f, integrated %.2f LUFS; RMS %.2f dBFS", double(now.momentary), double(now.short_term),
	      double(now.integrated), double(now.rms_db));
	QVERIFY(std::abs(now.momentary + 23) < 0.1);
	QVERIFY(std::abs(now.short_term + 23) < 0.1);
	QVERIFY(std::abs(now.integrated + 23) < 0.1);
	QVERIFY(std::abs(now.rms_db + 26.01) < 0.1);
	play(amplitude * 1e-4, 5, phase);   /* -103 dBFS: under the gate */
	now = meter.read();
	QVERIFY(now.momentary < -90);
	/* The silence left out; the three blocks across the fall, partly
	 * loud, are over both gates and counted, as the spec has them. */
	qInfo("then near silence: integrated %.2f LUFS", double(now.integrated));
	QVERIFY(std::abs(now.integrated + 23) < 0.2);
	/* Reset: from now. */
	meter.reset();
	play(amplitude / 2, 3, phase);
	now = meter.read();
	qInfo("reset, then -29 dBFS: integrated %.2f LUFS", double(now.integrated));
	QVERIFY(std::abs(now.integrated + 29.02) < 0.3);
}

/*
 * Genres (genre.h): a file's tag however it is written finds its entry,
 * the most particular of several; a tune is named only as far as it is
 * clear -- drum and bass at its tempo is named, at half it not, being as
 * like hip hop there; a house tune's tag keeps it in house.
 */
void beats_test::a_genre_is_named_as_far_as_it_is_clear() {
	const auto &all = snurra_genres();
	auto name = [&all](int i) { return i < 0 ? QString() : QString::fromLatin1(all[size_t(i)].name); };
	QCOMPARE(name(snurra_genre_of_tag(QStringLiteral("Deep house"))), QStringLiteral("Deep House"));
	QCOMPARE(name(snurra_genre_of_tag(QStringLiteral("  deep   HOUSE "))), QStringLiteral("Deep House"));
	QCOMPARE(name(snurra_genre_of_tag(QStringLiteral("Minimal/tech house"))), QStringLiteral("Tech House"));
	QCOMPARE(name(snurra_genre_of_tag(QStringLiteral("House / Deep House"))), QStringLiteral("Deep House"));
	QCOMPARE(name(snurra_genre_of_tag(QStringLiteral("Drum & Bass"))), QStringLiteral("Drum and Bass"));
	QCOMPARE(snurra_genre_of_tag(QStringLiteral("Podcastish nonsense")), -1);
	/* Every alias names one entry only. */
	QSet<QString> seen;
	for (const snurra_genre &one : all) {
		for (const QString &alias : QString::fromLatin1(one.aliases).split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
			QVERIFY2(!seen.contains(alias), qPrintable(alias));
			seen.insert(alias);
		}
	}

	snurra_heard_traits dnb;
	dnb.bpm = 174;
	dnb.syncopation = 0.28;
	dnb.pulse = 11;
	snurra_genre_found got = snurra_find_genre(dnb);
	QCOMPARE(name(got.family), QStringLiteral("Drum and Bass"));
	/* At half that, a broken beat is hip hop's or trip hop's as well as
	 * drum and bass read at half: nothing heard here tells them apart,
	 * and none is named. */
	dnb.bpm = 87;
	QCOMPARE(snurra_find_genre(dnb).family, -1);
	snurra_heard_traits house;
	house.bpm = 123;
	house.syncopation = 0.08;
	house.pulse = 12;
	house.tag = QStringLiteral("House");
	got = snurra_find_genre(house);
	QCOMPARE(name(got.family), QStringLiteral("House"));
	/* Nothing heard, no tag: nothing said. */
	QCOMPARE(snurra_find_genre(snurra_heard_traits{}).genre, -1);
}

/*
 * What is struck on each beat (strikes.h): a kick on every beat lies below
 * 200 Hz on each and changes nothing from one to the next; a kick and a
 * snare in turn change by nearly all there is, and turn about each time, so
 * twice that. Heard as well where the beats are told 20 ms early, as a grid
 * is never quite on the strike; and of silence, or too few beats, nothing is
 * known. A part that begins at 30 s is of its own strikes.
 */
void beats_test::what_is_struck_on_each_beat_is_heard() {
	constexpr int AT = SNURRA_YEAR_RATE, BEAT = AT / 2, BEATS = 120;
	auto drums = [](int snares_from, int snares_to) {
		std::vector<float> mono(size_t(BEAT) * BEATS, 0.0f);
		uint32_t seed = 7;
		for (int beat = 0; beat < BEATS; ++beat)
			for (int i = 0; i < AT / 8; ++i) {
				const double t = double(i) / AT;
				seed = seed * 1664525u + 1013904223u;
				const bool snare = beat % 2 && beat >= snares_from && beat < snares_to;
				mono[size_t(beat) * BEAT + size_t(i)] = snare ? float(0.5 * double(int32_t(seed)) / 2147483648.0 * std::exp(-t / 0.04)) : float(0.8 * std::cos(2 * M_PI * 55 * t) * std::exp(-t / 0.06));
			}
		return mono;
	};
	constexpr size_t LOW = 0, CHANGE = 2 * SNURRA_STRIKE_BANDS, TURNING = 3 * SNURRA_STRIKE_BANDS;
	memory_source four(drums(0, 0)), turns(drums(0, BEATS)), both(drums(60, BEATS)), late(drums(0, BEATS));
	const snurra_strikes_heard floor = snurra_hear_strikes(four, AT, 0.5, 0.5)[0], broken = snurra_hear_strikes(turns, AT, 0.5, 0.5)[0], early = snurra_hear_strikes(late, AT, 0.48, 0.5)[0];
	QVERIFY(floor.known && broken.known && early.known);
	qInfo("below 200 Hz: a kick on each beat %.3f, changing by %.3f; kick and snare %.3f, by %.3f, turning by %.3f", double(floor.raw[LOW]), double(floor.raw[CHANGE]), double(broken.raw[LOW]),
	      double(broken.raw[CHANGE]), double(broken.raw[TURNING]));
	QVERIFY(floor.raw[LOW] > 0.95f && floor.raw[CHANGE] < 0.02f);
	QVERIFY(broken.raw[LOW] > 0.4f && broken.raw[LOW] < 0.6f && broken.raw[CHANGE] > 0.8f);
	QVERIFY(std::abs(broken.raw[TURNING] - 2 * broken.raw[CHANGE]) < 0.05f);
	for (size_t i = 0; i < 4 * SNURRA_STRIKE_BANDS; ++i) QVERIFY(std::abs(early.raw[i] - broken.raw[i]) < 0.03f);
	/* The snares from half a minute on. */
	const std::vector<snurra_strikes_heard> parts = snurra_hear_strikes(both, AT, 0.5, 0.5, { 0, 30 });
	QCOMPARE(int(parts.size()), 3);
	QVERIFY(parts[1].known && parts[2].known);
	QVERIFY2(parts[1].raw[CHANGE] < 0.02f && parts[2].raw[CHANGE] > 0.8f, qPrintable(QStringLiteral("%1, then %2").arg(double(parts[1].raw[CHANGE])).arg(double(parts[2].raw[CHANGE]))));
	QVERIFY(parts[0].raw[CHANGE] > 0.3f && parts[0].raw[CHANGE] < 0.7f);
	/* No sound, too few beats, no beat: not known. */
	memory_source silent(std::vector<float>(size_t(AT) * 40, 0.0f)), brief(std::vector<float>(size_t(AT) * 5, 0.1f));
	QVERIFY(!snurra_hear_strikes(silent, AT, 0.5, 0.5)[0].known);
	QVERIFY(!snurra_hear_strikes(brief, AT, 0.5, 0.5)[0].known);
	QVERIFY(!snurra_hear_strikes(four, AT, 0, 0)[0].known);
}

/*
 * How sharply a sound moves (strikes.h): a hum that holds and a hit twice a
 * second, a minute each. Things begin twice a second of the hits, four times
 * where they come so, and hardly ever of the hum; the low band of the hits
 * turns about by more than its mean, its loudest frame is some way over it, by
 * as much as Essentia finds, and the hum's lies still. Each part has its own; and it is all heard with
 * no beat to hear strikes on, though not of silence or a few seconds.
 */
void beats_test::how_sharply_the_sound_moves_is_heard_with_a_beat_or_none() {
	constexpr int AT = SNURRA_YEAR_RATE;
	auto hits = [](int apart, int from, int seconds) {
		std::vector<float> mono(size_t(AT) * size_t(seconds));
		for (int i = 0; i < int(mono.size()); ++i) {
			const double t = double(i % apart) / AT;
			mono[size_t(i)] = float(i < from ? 0.3 * std::cos(2 * M_PI * 75 * double(i) / AT) : 0.8 * std::cos(2 * M_PI * 75 * t) * std::exp(-t / 0.06));
		}
		return mono;
	};
	constexpr size_t LOW = 1, TURNING = 0, LOUDEST = 2 * SNURRA_SHARP_BANDS, BEGUN = 3 * SNURRA_SHARP_BANDS;   /* 50 to 100 Hz */
	memory_source hum(hits(AT / 2, 60 * AT, 60)), two(hits(AT / 2, 0, 60)), four(hits(AT / 4, 0, 60)), both(hits(AT / 2, 60 * AT, 120));
	const snurra_strikes_heard still = snurra_hear_strikes(hum, AT, 0, 0)[0], struck = snurra_hear_strikes(two, AT, 0, 0)[0], often = snurra_hear_strikes(four, AT, 0, 0)[0];
	QVERIFY(!still.known && !struck.known && !often.known);
	QVERIFY(still.sharp_known && struck.sharp_known && often.sharp_known);
	qInfo("begun a second: hum %.2f, hits %.2f and %.2f; its low band's turning %.2f and %.2f, loudest %.2f and %.2f", double(still.sharp[BEGUN]), double(struck.sharp[BEGUN]), double(often.sharp[BEGUN]),
	      double(still.sharp[TURNING + LOW]), double(struck.sharp[TURNING + LOW]), double(still.sharp[LOUDEST + LOW]), double(struck.sharp[LOUDEST + LOW]));
	QVERIFY(still.sharp[BEGUN] < 0.1f && std::abs(struck.sharp[BEGUN] - 2) < 0.1f && std::abs(often.sharp[BEGUN] - 4) < 0.2f);
	QVERIFY(still.sharp[TURNING + LOW] < -3 && struck.sharp[TURNING + LOW] > 0);
	QVERIFY(still.sharp[LOUDEST + LOW] < 0.1f);
	/* As Essentia measures the hits (its BarkBands, 2.1b6), of 50 to 100 Hz
	 * and of 300 to 400: the turning, its spread, the loudest frame. */
	const std::pair<size_t, std::array<double, 3>> essentia[] = { { LOW, { 0.226, 1.164, 2.424 } }, { 5, { 1.317, 2.416, 3.513 } } };
	for (const auto &[band, its] : essentia)
		for (size_t k = 0; k < 3; ++k)
			QVERIFY2(std::abs(double(struck.sharp[k * SNURRA_SHARP_BANDS + band]) - its[k]) < 0.03, qPrintable(QStringLiteral("%1 of band %2: %3, not %4").arg(k).arg(band).arg(double(struck.sharp[k * SNURRA_SHARP_BANDS + band])).arg(its[k])));
	/* The hits from a minute on. */
	const std::vector<snurra_strikes_heard> parts = snurra_hear_strikes(both, AT, 0.5, 0.5, { 0, 60 });
	QCOMPARE(int(parts.size()), 3);
	QVERIFY(parts[1].sharp_known && parts[2].sharp_known && parts[2].known);
	QVERIFY2(parts[1].sharp[BEGUN] < 0.1f && std::abs(parts[2].sharp[BEGUN] - 2) < 0.1f, qPrintable(QStringLiteral("%1, then %2").arg(double(parts[1].sharp[BEGUN])).arg(double(parts[2].sharp[BEGUN]))));
	QVERIFY(parts[1].sharp[TURNING + LOW] < -3 && parts[2].sharp[TURNING + LOW] > 0);
	memory_source silent(std::vector<float>(size_t(AT) * 40, 0.0f)), brief(hits(AT / 2, 0, 5));
	QVERIFY(!snurra_hear_strikes(silent, AT, 0.5, 0.5)[0].sharp_known);
	QVERIFY(!snurra_hear_strikes(brief, AT, 0.5, 0.5)[0].sharp_known);
}

/*
 * The genre's network in snurra gives what it was taught to give
 * (tool/genre_train.py): one recording of the dataset's validation half,
 * never taught on, its 135 Bark-band numbers here as genre_features.py
 * read them, heard as the family Python's reading of genre_weights.inc
 * finds, by as much, with and without a tempo; and another by what is
 * struck on its beats and how sharply it moves, with both, either and
 * neither. Taught again, this is made again with it.
 */
void beats_test::the_genre_is_heard_as_it_was_taught() {
	snurra_bands_heard heard;
	heard.known = true;
	heard.raw = {
		-10.7726f, -4.10249f, -3.22877f, -2.95595f, -1.6786f, -1.73562f, -2.36158f, -1.70586f,
		-2.29299f, -3.00975f, -3.37468f, -3.87614f, -3.94525f, -4.55978f, -4.83897f, -5.39549f,
		-5.78934f, -6.57831f, -7.20581f, -8.39648f, -9.75686f, -10.6036f, -12.182f, -13.7959f,
		-15.268f, -16.4532f, -16.4881f, 0.565599f, 1.40185f, 1.28463f, 1.07449f, 0.88106f,
		0.774927f, 0.81919f, 1.09793f, 0.886619f, 1.1098f, 0.941287f, 1.19075f, 1.0399f,
		0.943824f, 1.47278f, 1.18905f, 1.88659f, 1.91553f, 1.73411f, 1.65154f, 1.47241f,
		2.43658f, 2.07475f, 2.07062f, 2.21103f, 0.871538f, 0.356436f, -0.860974f, -3.29639f,
		-3.14834f, -2.58881f, -2.00997f, -1.5922f, -1.79544f, -2.21492f, -2.17779f, -2.40332f,
		-2.16016f, -2.46113f, -2.75673f, -2.63216f, -2.91087f, -3.17149f, -3.82528f, -4.37277f,
		-4.72923f, -4.57433f, -5.33175f, -5.45741f, -4.95343f, -3.56676f, -2.11817f, -0.797267f,
		-0.536414f, -0.250323f, -0.571281f, -0.749599f, -0.491798f, -0.828983f, -0.859942f, -1.02102f,
		-0.830264f, -0.894521f, -0.706489f, -0.724614f, -0.653376f, -0.773485f, -0.728811f, -0.699395f,
		-0.733027f, -0.518093f, -0.435477f, -0.558521f, -0.536321f, -0.692982f, -0.256573f, -0.262048f,
		-0.139021f, -0.110365f, -0.374871f, -0.502339f, 0.395053f, 0.989985f, 0.587174f, 0.74773f,
		0.326546f, 0.195659f, -0.0903524f, 0.47719f, 0.25908f, 0.680429f, 0.466935f, 0.802981f,
		0.544884f, 0.434439f, 0.97101f, 0.75514f, 1.71487f, 1.97098f, 1.56011f, 1.51178f,
		1.09076f, 2.58554f, 2.04278f, 2.19071f, 2.30881f, 0.935306f, 0.439238f,
	};
	/* Its tempo unknown, as the taught's mean; and at 80 BPM, which takes
	 * something off how sure it is. A wide kind of its own, by as much. */
	const snurra_genre_found found = snurra_genre_of_bands(heard), slow = snurra_genre_of_bands(heard, 80);
	QVERIFY(found.family >= 0 && slow.family == found.family);
	QCOMPARE(QString::fromLatin1(snurra_genres()[size_t(found.family)].name), QStringLiteral("Classical"));
	QVERIFY2(std::abs(found.sure - 0.9509) < 0.002, qPrintable(QString::number(found.sure)));
	QVERIFY2(std::abs(slow.sure - 0.8812) < 0.002, qPrintable(QString::number(slow.sure)));
	QCOMPARE(found.wide, QStringLiteral("Classical"));
	QVERIFY2(std::abs(found.wide_sure - 0.9484) < 0.002, qPrintable(QString::number(found.wide_sure)));
	/* Another of them, drum and bass by its labels: with what is struck on
	 * each of its beats (strikes.h) named so, and surer with how sharply it
	 * moves besides; by its bands and its tempo, with that alone or neither,
	 * electronic and no one family. Not known is the same as not given. */
	snurra_bands_heard second;
	second.known = true;
	std::copy(std::begin(STRUCK_BANDS), std::end(STRUCK_BANDS), second.raw.begin());
	snurra_strikes_heard strikes;
	std::copy(std::begin(STRUCK_STRIKES), std::end(STRUCK_STRIKES), strikes.raw.begin());
	std::copy(std::begin(STRUCK_SHARP), std::end(STRUCK_SHARP), strikes.sharp.begin());
	const snurra_genre_found wide = snurra_genre_of_bands(second, STRUCK_BPM);
	for (int known = 0; known < 3; ++known) {
		strikes.known = known == 1;
		strikes.sharp_known = known == 2;
		const snurra_genre_found found = snurra_genre_of_bands(second, STRUCK_BPM, &strikes);
		const double sure = known == 0 ? 0.7914 : known == 1 ? 0.9794 : 0.9503;
		QCOMPARE(found.wide, QStringLiteral("Electronic"));
		QVERIFY2(std::abs(found.wide_sure - sure) < 0.002, qPrintable(QStringLiteral("%1: %2").arg(known).arg(found.wide_sure)));
		if (known == 1) QCOMPARE(QString::fromLatin1(snurra_genres()[size_t(found.family)].name), QStringLiteral("Drum and Bass"));
		else QVERIFY(found.family == -1 && found.genre == -1 && found.likeliest >= 0);
		if (known == 0) QCOMPARE(found.wide_sure, wide.wide_sure);
	}
	strikes.known = strikes.sharp_known = true;
	const snurra_genre_found struck = snurra_genre_of_bands(second, STRUCK_BPM, &strikes);
	QVERIFY(struck.family >= 0);
	QCOMPARE(QString::fromLatin1(snurra_genres()[size_t(struck.family)].name), QStringLiteral("Drum and Bass"));
	QVERIFY2(std::abs(struck.sure - 0.7586) < 0.002, qPrintable(QString::number(struck.sure)));
	QVERIFY2(std::abs(struck.wide_sure - 0.9904) < 0.002, qPrintable(QString::number(struck.wide_sure)));
	/* A third, house to one of its sources: house and garage stand out
	 * together and neither over the other, so one of the two is said and no
	 * family settled. The one before is no such thing. */
	snurra_bands_heard third;
	third.known = true;
	third.raw = {
		-3.28584f, -0.488663f, -2.33024f, -3.10519f, -3.4159f, -3.7362f, -4.38499f, -4.85465f,
		-5.57524f, -5.48608f, -5.05149f, -4.81409f, -4.27104f, -4.77681f, -4.62433f, -5.86022f,
		-6.45699f, -5.90532f, -6.06342f, -5.09612f, -4.48637f, -4.14132f, -3.9754f, -4.78121f,
		-5.45781f, -6.78823f, -8.7546f, 0.350832f, 0.314284f, 1.23671f, 1.19213f, 0.94957f,
		0.840332f, 0.861347f, 1.06647f, 1.10584f, 0.938933f, 0.885814f, 0.629545f, 0.779421f,
		0.696195f, 1.206f, 0.870061f, 0.671806f, 0.630804f, 0.734445f, 0.857222f, 0.849185f,
		0.899384f, 0.937217f, 0.859949f, 0.910054f, 0.986121f, 0.992503f, -1.62866f, -1.98409f,
		-4.2436f, -3.43984f, -2.90253f, -1.96403f, -1.50194f, -2.50609f, -2.15416f, -1.69011f,
		-1.78153f, -1.85329f, -2.69084f, -1.56648f, -2.48857f, -1.41198f, -1.29031f, -1.72347f,
		-1.79826f, -2.9347f, -3.19144f, -3.38263f, -3.27764f, -2.61527f, -2.98203f, -4.35436f,
		-4.47188f, -0.963968f, -0.937338f, 0.197521f, 0.248156f, 0.0734044f, -0.504791f, -0.188862f,
		-0.256106f, -0.0349574f, -0.205558f, -0.132466f, -0.127098f, -0.0884187f, -0.211749f, 0.204958f,
		-0.12466f, -0.162318f, -0.0810563f, 0.00116845f, 0.222842f, 0.0874273f, 0.11273f, 0.00193362f,
		0.138049f, 0.210008f, 0.233478f, 0.413013f, -0.593604f, -0.290165f, 1.29475f, 1.42733f,
		1.08894f, 0.470198f, 0.899648f, 0.829585f, 1.14097f, 0.638641f, 0.654277f, 0.567926f,
		0.732007f, 0.629726f, 1.38672f, 0.755983f, 0.528899f, 0.523849f, 0.735062f, 0.904656f,
		0.765404f, 0.893389f, 0.797722f, 0.823676f, 0.947067f, 1.05393f, 1.17398f,
	};
	const snurra_genre_found two = snurra_genre_of_bands(third);
	QVERIFY(two.either >= 0 && two.or_else >= 0 && two.family == -1 && two.genre == -1);
	QCOMPARE(QString::fromLatin1(snurra_genres()[size_t(two.either)].name), QStringLiteral("House"));
	QCOMPARE(QString::fromLatin1(snurra_genres()[size_t(two.or_else)].name), QStringLiteral("UK Garage"));
	QCOMPARE(two.likeliest, two.either);
	QVERIFY2(std::abs(two.sure - 0.6510) < 0.002, qPrintable(QString::number(two.sure)));
	QCOMPARE(two.wide, QStringLiteral("Electronic"));
	QVERIFY(struck.either == -1 && struck.or_else == -1 && wide.either == -1);
	/* And nothing heard, nothing said. */
	QCOMPARE(snurra_genre_of_bands(snurra_bands_heard{}).family, -1);
	QVERIFY(snurra_genre_of_bands(snurra_bands_heard{}).wide.isEmpty());
	/* A subgenre is of its family's wide kind, one of none its own. */
	QCOMPARE(snurra_genre_wide(snurra_genre_of_tag(QStringLiteral("Deep House"))), QStringLiteral("Electronic"));
	QCOMPARE(snurra_genre_wide(snurra_genre_of_tag(QStringLiteral("Motown"))), QStringLiteral("Soul and Funk"));
	QCOMPARE(snurra_genre_wide(snurra_genre_of_tag(QStringLiteral("Bebop"))), QStringLiteral("Jazz"));
	QVERIFY(snurra_genre_wide(-1).isEmpty());
}

/*
 * How well the genre is found from what was heard alone, against the
 * files' own tags, with $SNURRA_GENRE_FILES a list of "path<TAB>tag": the
 * tag held back, the grids as kept. A measurement, not a pass or fail.
 */
void beats_test::the_genres_of_files_named() {
	const QString list = qEnvironmentVariable("SNURRA_GENRE_FILES");
	if (list.isEmpty()) QSKIP("no $SNURRA_GENRE_FILES");
	QFile names(list);
	QVERIFY(names.open(QIODevice::ReadOnly));
	/* The grids from a copy of a cache, named by $SNURRA_GENRE_CACHE: the
	 * suite's own is empty, and a real one is not written to. */
	const QByteArray was = qgetenv("SNURRA_CACHE");
	if (qEnvironmentVariableIsSet("SNURRA_GENRE_CACHE")) qputenv("SNURRA_CACHE", qgetenv("SNURRA_GENRE_CACHE"));
	auto put_back = qScopeGuard([was] { qputenv("SNURRA_CACHE", was); });
	const auto &all = snurra_genres();
	auto family_of = [&all](int i) { return QString::fromLatin1(all[size_t(i)].family); };
	int asked = 0, named = 0, family_right = 0, genre_right = 0, genre_named = 0, likeliest_right = 0;
	QMap<QString, int> wrong, chosen;
	while (!names.atEnd()) {
		const QStringList line = QString::fromUtf8(names.readLine()).trimmed().split(QLatin1Char('\t'));
		if (line.size() < 2) continue;
		const int truth = snurra_genre_of_tag(line[1]);
		if (truth < 0) continue;
		snurra_beat_grid grid;
		if (!snurra_cached_beats(line[0], -1, 48000, grid) || !grid.valid()) continue;
		snurra_heard_traits heard;
		heard.bpm = grid.bpm();
		heard.syncopation = grid.syncopation;
		heard.pulse = grid.pulse;   /* kept as the detector says it */
		heard.key_fit = grid.key_fit;
		++asked;
		const snurra_genre_found got = snurra_find_genre(heard);
		if (got.likeliest >= 0 && family_of(got.likeliest) == family_of(truth)) ++likeliest_right;
		if (got.likeliest >= 0) chosen[family_of(got.likeliest)]++;
		if (got.family < 0) continue;
		++named;
		if (family_of(got.family) == family_of(truth)) ++family_right;
		else wrong[family_of(truth) + QStringLiteral(" as ") + family_of(got.family)]++;
		if (got.genre != got.family && QString::fromLatin1(all[size_t(truth)].name) != family_of(truth)) {
			++genre_named;
			if (got.genre == truth) ++genre_right;
		}
	}
	std::printf("%d tunes with a tag it knows and a grid: %d named, the family right %d (%.0f%%); a subgenre said %d times where the tag has one, right %d;"
	            " the likeliest family, named or not, right %d (%.0f%%)\n",
	            asked, named, family_right, named ? 100.0 * family_right / named : 0, genre_named, genre_right, likeliest_right, asked ? 100.0 * likeliest_right / asked : 0);
	for (auto one = chosen.begin(); one != chosen.end(); ++one) std::printf("  likeliest %s: %d\n", qPrintable(one.key()), one.value());
	QList<QPair<int, QString>> worst;
	for (auto one = wrong.begin(); one != wrong.end(); ++one) worst << qMakePair(one.value(), one.key());
	std::sort(worst.begin(), worst.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
	for (int i = 0; i < std::min<int>(15, int(worst.size())); ++i) std::printf("  %4d  %s\n", worst[i].first, qPrintable(worst[i].second));
}

/*
 * The tempo and the key of real music against another detector's, with
 * $SNURRA_TEMPO_FILES a list of "path<TAB>bpm<TAB>key" (Mixxx's, read
 * from a copy of its library; the key as Mixxx writes it, "Dm", "D\u266d"
 * or empty): each file heard whole, as the full scan does, and nothing
 * kept. The other is a second detector, not the truth, so this says how
 * often the two agree -- the tempo within 0.5 BPM, or as its half,
 * double, two thirds or three halves; the key the same, its relative, a
 * fifth off or the other mode. A measurement, not a pass or fail.
 */
void beats_test::the_tempos_and_keys_of_files_named() {
	const QString list = qEnvironmentVariable("SNURRA_TEMPO_FILES");
	if (list.isEmpty()) QSKIP("no $SNURRA_TEMPO_FILES");
	QFile names(list);
	QVERIFY(names.open(QIODevice::ReadOnly));
	auto key_of_name = [](QString name) {
		name = name.section(QLatin1Char('/'), 0, 0);   /* "D#m/Ebm" */
		name.replace(QChar(0x266d), QLatin1Char('b')).replace(QChar(0x266f), QLatin1Char('#'));
		static const char *const sharps[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
		static const char *const flats[12] = { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };
		const bool minor = name.endsWith(QLatin1Char('m'));
		const QString tonic = minor ? name.chopped(1) : name;
		for (int i = 0; i < 12; ++i)
			if (tonic == QLatin1String(sharps[i]) || tonic == QLatin1String(flats[i])) return i + (minor ? 12 : 0);
		return -1;
	};
	int tempos = 0, tempo_same = 0, tempo_octave = 0, tempo_third = 0, keys = 0, key_same = 0, key_relative = 0, key_fifth = 0, key_parallel = 0;
	while (!names.atEnd()) {
		const QStringList line = QString::fromUtf8(names.readLine()).trimmed().split(QLatin1Char('\t'));
		if (line.size() < 2) continue;
		std::unique_ptr<snurra_source> source = snurra_open_source(line[0], RATE, 0);
		if (!source || source->stand_in()) continue;
		const snurra_beat_grid grid = snurra_find_beats(*source, RATE);
		const double other = line[1].toDouble(), bpm = grid.bpm();
		QString tempo_said = QStringLiteral("-");
		if (other > 0) {
			++tempos;
			if (std::abs(bpm - other) <= 0.5) ++tempo_same, tempo_said = QStringLiteral("same");
			else if (std::abs(bpm - 2 * other) <= 1 || std::abs(bpm - other / 2) <= 0.25) ++tempo_octave, tempo_said = QStringLiteral("octave");
			else if (std::abs(bpm - 1.5 * other) <= 0.75 || std::abs(bpm - other / 1.5) <= 0.5) ++tempo_third, tempo_said = QStringLiteral("3:2");
			else tempo_said = QStringLiteral("other");
		}
		const int truth = line.size() > 2 ? key_of_name(line[2]) : -1;
		QString key_said = QStringLiteral("-");
		if (truth >= 0) {
			++keys;
			const int k = grid.key, tp = truth % 12, kp = k % 12;
			const bool tm = truth >= 12, km = k >= 12;
			if (k == truth) ++key_same, key_said = QStringLiteral("same");
			else if (k >= 0 && tm != km && kp == (tm ? (tp + 3) % 12 : (tp + 9) % 12)) ++key_relative, key_said = QStringLiteral("relative");
			else if (k >= 0 && tm == km && ((kp - tp + 12) % 12 == 7 || (tp - kp + 12) % 12 == 7)) ++key_fifth, key_said = QStringLiteral("fifth");
			else if (k >= 0 && tm != km && kp == tp) ++key_parallel, key_said = QStringLiteral("parallel");
			else key_said = QStringLiteral("other");
		}
		std::printf("%7.2f %7.2f %-7s  %-8s %-8s %-9s  %s\n", other, bpm, qPrintable(tempo_said), qPrintable(line.value(2)), qPrintable(snurra_key_name(grid.key).section(QLatin1Char(' '), 1)),
		            qPrintable(key_said), qPrintable(QFileInfo(line[0]).fileName().left(60)));
		std::fflush(stdout);
	}
	std::printf("tempo: %d given, %d the same, %d an octave off, %d at 3:2; key: %d given, %d the same, %d its relative, %d a fifth off, %d the other mode\n", tempos, tempo_same,
	            tempo_octave, tempo_third, keys, key_same, key_relative, key_fifth, key_parallel);
}

/*
 * The network's genre (snurra_genre_of_bands) against the files' own tags,
 * with $SNURRA_GENRE_FILES as above: each file heard whole, as the full
 * scan does, every $SNURRA_GENRE_EVERY-th of the list (default 5) so a
 * long list is sampled across. The tags are weak -- the holder's
 * collection's are often wrong -- so this says how far the two agree,
 * not how often the network is right. A measurement, not a pass or fail;
 * it takes minutes, so QTEST_FUNCTION_TIMEOUT wants raising.
 */
void beats_test::the_heard_genres_of_files_named() {
	const QString list = qEnvironmentVariable("SNURRA_GENRE_FILES");
	if (list.isEmpty()) QSKIP("no $SNURRA_GENRE_FILES");
	QFile names(list);
	QVERIFY(names.open(QIODevice::ReadOnly));
	const int every = std::max(1, qEnvironmentVariableIntValue("SNURRA_GENRE_EVERY") ? qEnvironmentVariableIntValue("SNURRA_GENRE_EVERY") : 5);
	const auto &all = snurra_genres();
	auto family_of = [&all](int i) { return QString::fromLatin1(all[size_t(i)].family); };
	int line_number = 0, asked = 0, named = 0, family_right = 0, likeliest_right = 0, wide_named = 0, wide_right = 0;
	QMap<QString, int> wrong;
	/* With $SNURRA_GENRE_DUMP, each tune's tag and numbers written there,
	 * for tool/genre_train.py --collection to judge its networks by. */
	QFile dump(qEnvironmentVariable("SNURRA_GENRE_DUMP"));
	if (!dump.fileName().isEmpty()) QVERIFY(dump.open(QIODevice::WriteOnly | QIODevice::Truncate));
	const QByteArray was = qgetenv("SNURRA_CACHE");
	if (qEnvironmentVariableIsSet("SNURRA_GENRE_CACHE")) qputenv("SNURRA_CACHE", qgetenv("SNURRA_GENRE_CACHE"));
	auto put_back = qScopeGuard([was] { qputenv("SNURRA_CACHE", was); });
	while (!names.atEnd()) {
		const QStringList line = QString::fromUtf8(names.readLine()).trimmed().split(QLatin1Char('\t'));
		if (line.size() < 2 || line_number++ % every) continue;
		const int truth = snurra_genre_of_tag(line[1]);
		if (truth < 0) continue;
		std::unique_ptr<snurra_source> source = snurra_open_source(line[0], SNURRA_YEAR_RATE, 0);
		if (!source || source->stand_in()) continue;
		const snurra_bands_heard bands = snurra_hear_bands(*source, SNURRA_YEAR_RATE);
		/* The tempo from the beats kept for it, where they are (with
		 * $SNURRA_GENRE_CACHE, a copy of a cache); 0 where not. */
		snurra_beat_grid grid;
		const double bpm = snurra_cached_beats(line[0], -1, 48000, grid) && grid.valid() ? grid.bpm() : 0;
		const snurra_genre_found got = snurra_genre_of_bands(bands, bpm);
		++asked;
		if (dump.isOpen() && bands.known) {
			QByteArray row = line[1].toUtf8() + '\t' + QByteArray::number(bpm, 'f', 2) + '\t';
			for (float v : bands.raw) row += QByteArray::number(v, 'g', 7) + ' ';
			dump.write(row + '\n');
		}
		if (got.likeliest >= 0 && family_of(got.likeliest) == family_of(truth)) ++likeliest_right;
		if (!got.wide.isEmpty()) {
			++wide_named;
			if (got.wide == snurra_genre_wide(truth)) ++wide_right;
		}
		if (got.family >= 0) {
			++named;
			if (family_of(got.family) == family_of(truth)) ++family_right;
			else wrong[family_of(truth) + QStringLiteral(" as ") + family_of(got.family)]++;
		}
		std::printf("%-22s %-50s  %s\n", qPrintable(line[1].left(22)), qPrintable(got.why.left(50)), qPrintable(QFileInfo(line[0]).fileName().left(50)));
		std::fflush(stdout);
	}
	std::printf("%d tunes heard: %d given a wide kind, as the tag says %d (%.0f%%)\n", asked, wide_named, wide_right, wide_named ? 100.0 * wide_right / wide_named : 0);
	std::printf("%d tunes heard: %d named, the family as the tag says %d (%.0f%%); the likeliest family as the tag says %d (%.0f%%)\n", asked, named,
	            family_right, named ? 100.0 * family_right / named : 0, likeliest_right, asked ? 100.0 * likeliest_right / asked : 0);
	QList<QPair<int, QString>> worst;
	for (auto one = wrong.begin(); one != wrong.end(); ++one) worst << qMakePair(one.value(), one.key());
	std::sort(worst.begin(), worst.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
	for (int i = 0; i < std::min<int>(15, int(worst.size())); ++i) std::printf("  %4d  %s\n", worst[i].first, qPrintable(worst[i].second));
}

/*
 * What is struck on each beat and how sharply it moves (strikes.h) of the
 * files $SNURRA_STRIKE_FILES lists, "path<TAB>first beat<TAB>beat" in
 * seconds, the beat 0 where there is none, written to $SNURRA_STRIKE_DUMP a
 * line each, "path<TAB>strikes<TAB>sharp": to judge a network by, and to
 * hold beside Essentia's own. A measurement.
 */
void beats_test::the_strikes_of_files_named() {
	QFile names(qEnvironmentVariable("SNURRA_STRIKE_FILES")), dump(qEnvironmentVariable("SNURRA_STRIKE_DUMP"));
	if (names.fileName().isEmpty() || dump.fileName().isEmpty()) QSKIP("no $SNURRA_STRIKE_FILES or $SNURRA_STRIKE_DUMP");
	QVERIFY(names.open(QIODevice::ReadOnly));
	QVERIFY(dump.open(QIODevice::WriteOnly | QIODevice::Truncate));
	while (!names.atEnd()) {
		const QStringList line = QString::fromUtf8(names.readLine()).trimmed().split(QLatin1Char('\t'));
		if (line.size() < 3) continue;
		std::unique_ptr<snurra_source> source = snurra_open_source(line[0], SNURRA_YEAR_RATE, 0);
		if (!source || source->stand_in()) continue;
		const snurra_strikes_heard strikes = snurra_hear_strikes(*source, SNURRA_YEAR_RATE, line[1].toDouble(), line[2].toDouble())[0];
		if (!strikes.sharp_known) continue;
		QByteArray row = line[0].toUtf8() + '\t';
		if (strikes.known)
			for (float v : strikes.raw) row += QByteArray::number(double(v), 'g', 6) + ' ';
		row += '\t';
		for (float v : strikes.sharp) row += QByteArray::number(double(v), 'g', 6) + ' ';
		dump.write(row + '\n');
		dump.flush();
	}
}

/*
 * A voice judged (snurra_judge_voice): a stem file made, its vocals stem a
 * sung line of thirty-two notes of a third of a second, a harmonic tone
 * with a slight vibrato, on C major's scale and in tune; and the same line
 * sung badly -- every note up to 40 cents off either way, at random, and
 * every second one of the notes C major has not. (Notes alternately 30 cents sharp
 * and flat would read as 20 cents off a tuning a quarter-tone away, which
 * they are as much as anything.) The first well sung and the
 * second not, and the second takes a catchy tune's number down where its
 * voice stands out.
 */
void beats_test::a_voice_sung_out_of_tune_and_off_the_key_takes_catchiness_down() {
	const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
	if (ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	QTemporaryDir dir;
	constexpr int SUNG_RATE = 22050;
	const int scale[] = { 0, 2, 4, 5, 7, 9, 11, 12, 11, 9, 7, 5, 4, 2, 0, 4 }, off_scale[] = { 1, 3, 6, 8, 10 };
	std::vector<double> sung_off;   /* each bad note's semitones from the scale */
	auto make = [&](bool badly) {
		std::vector<float> line;
		std::mt19937 seed(7);
		std::uniform_real_distribution<double> scatter(-0.4, 0.4);
		for (int n = 0; n < 32; ++n) {
			/* From middle C, semitones; the note's frequency. */
			double semitone = scale[n % 16] - 9 + (badly ? scatter(seed) : 0);
			/* Every second note, badly, one of the five C major has not. */
			if (badly && n % 2) semitone = off_scale[n / 2 % 5] - 9 + scatter(seed);
			if (badly) sung_off.push_back(semitone - std::round(semitone));
			const double hz = 440 * std::pow(2.0, semitone / 12);
			double phase = 0;
			for (int i = 0; i < SUNG_RATE / 3; ++i) {
				/* A vibrato of 10 cents either way at 5 Hz, its phase summed. */
				const double t = double(i) / SUNG_RATE, swing = std::pow(2.0, 0.1 / 12 * std::sin(2 * M_PI * 5 * t));
				phase += 2 * M_PI * hz * swing / SUNG_RATE;
				double v = 0;
				for (int h = 1; h <= 4; ++h) v += std::sin(phase * h) / h;
				line.push_back(float(0.2 * v));
			}
		}
		const QString raw = dir.filePath(badly ? QStringLiteral("bad.f32") : QStringLiteral("good.f32"));
		QFile out(raw);
		if (!out.open(QIODevice::WriteOnly)) return QString();
		out.write(reinterpret_cast<const char *>(line.data()), qint64(line.size() * sizeof(float)));
		out.close();
		const QString path = dir.filePath(badly ? QStringLiteral("bad.stem.mka") : QStringLiteral("good.stem.mka"));
		QStringList args{ "-nostdin", "-hide_banner", "-loglevel", "error", "-y" };
		args << "-f" << "f32le" << "-ar" << QString::number(SUNG_RATE) << "-ac" << "1" << "-i" << raw;
		args << "-f" << "lavfi" << "-i" << QStringLiteral("anullsrc=r=%1:cl=mono").arg(SUNG_RATE);
		args << "-map" << "0" << "-map" << "1" << "-map" << "1" << "-map" << "1" << "-map" << "0" << "-shortest";
		const QStringList names{ "drums", "bass", "other", "vocals" };
		for (int k = 0; k < 4; ++k) args << QStringLiteral("-metadata:s:a:%1").arg(k + 1) << QStringLiteral("title=") + names[k];
		args << "-c:a" << "flac" << path;
		QProcess encode;
		encode.start(ffmpeg, args);
		return encode.waitForFinished(30000) && encode.exitCode() == 0 ? path : QString();
	};
	const QString good = make(false), bad = make(true);
	QVERIFY(!good.isEmpty() && !bad.isEmpty());
	snurra_beat_grid grid;
	grid.key = 0;   /* C major */
	const snurra_voice_judged well = snurra_judge_voice(good, grid), badly = snurra_judge_voice(bad, grid);
	qInfo("well: %d notes, %.1f cents, %.2f in key; badly: %d notes, %.1f cents, %.2f in key", well.notes, well.in_tune, well.in_key, badly.notes, badly.in_tune,
	      badly.in_key);
	QVERIFY(well.notes >= 28 && badly.notes >= 28);
	QVERIFY(well.in_tune < 5 && well.in_key > 0.95);
	/* What the made notes are, from their own best tuning, as the
	 * judgement reckons it: the median of their distances. */
	double c = 0, s = 0;
	for (double off : sung_off) {
		c += std::cos(2 * M_PI * off);
		s += std::sin(2 * M_PI * off);
	}
	const double tuning = std::atan2(s, c) / (2 * M_PI);
	std::vector<double> made_off;
	for (double off : sung_off) made_off.push_back(100 * std::abs(off - tuning - std::round(off - tuning)));
	std::sort(made_off.begin(), made_off.end());
	qInfo("the bad notes made %.1f cents from a semitone", made_off[made_off.size() / 2]);
	QVERIFY(std::abs(badly.in_tune - made_off[made_off.size() / 2]) < 3);
	QVERIFY(badly.in_key < 0.65);
	QVERIFY(snurra_sung(well) > 0.9);
	QVERIFY(snurra_sung(badly) < 0.45);
	/* Too few notes say nothing. */
	snurra_voice_judged few = well;
	few.notes = 5;
	QCOMPARE(snurra_sung(few), -1.0);

	snurra_beat_grid catchy;
	catchy.period = 24000;
	catchy.rate = 48000;
	catchy.repeat = 0.6f;
	catchy.hook = 0.6f;
	catchy.key_fit = 0.8;
	const int plain = snurra_catchiness(catchy, -1, nullptr, 0.35), sung_well = snurra_catchiness(catchy, -1, nullptr, 0.35, -1, snurra_sung(well)),
	          sung_badly = snurra_catchiness(catchy, -1, nullptr, 0.35, -1, snurra_sung(badly));
	qInfo("a voice standing out: %d not judged, %d sung well, %d sung badly", plain, sung_well, sung_badly);
	QVERIFY(sung_well >= plain - 1 && sung_badly < plain * 0.85);
	/* An instrumental's leakage is no voice, sung or not. */
	QCOMPARE(snurra_catchiness(catchy, -1, nullptr, 0.04, -1, 0.0), snurra_catchiness(catchy, -1, nullptr, 0.04));
}

/*
 * How well each stem file's voice is sung (snurra_judge_voice), its beats
 * and key from the file's own mix: $SNURRA_VOICE_FILES a list of stem
 * files. A measurement, not a pass or fail.
 */
void beats_test::the_voices_of_files_named() {
	const QString list = qEnvironmentVariable("SNURRA_VOICE_FILES");
	if (list.isEmpty()) QSKIP("no $SNURRA_VOICE_FILES");
	QFile names(list);
	QVERIFY(names.open(QIODevice::ReadOnly));
	for (const QByteArray &line : names.readAll().split('\n')) {
		const QString path = QString::fromUtf8(line).trimmed();
		if (path.isEmpty()) continue;
		std::unique_ptr<snurra_source> source = snurra_open_source(path, RATE, 0);
		if (!source || source->stand_in()) continue;
		const snurra_beat_grid grid = snurra_find_beats(*source, RATE);
		const snurra_voice_judged voice = snurra_judge_voice(path, grid);
		std::printf("%4d notes  %5.1f cents  %.2f in key  %.2f of a 16th  share %.2f  key %d  %s\n", voice.notes, voice.in_tune, voice.in_key, voice.in_time,
		            snurra_measure_voice(path), grid.key, qPrintable(QFileInfo(path).fileName().left(60)));
		std::fflush(stdout);
	}
}

void beats_test::the_catchiness_of_files_named() {
	const QString list = qEnvironmentVariable("SNURRA_CATCHY_FILES");
	if (list.isEmpty()) QSKIP("no $SNURRA_CATCHY_FILES");
	QFile names(list);
	QVERIFY(names.open(QIODevice::ReadOnly));
	for (const QByteArray &line : names.readAll().split('\n')) {
		const QString path = QString::fromUtf8(line).trimmed();
		if (path.isEmpty()) continue;
		std::unique_ptr<snurra_source> source = snurra_open_source(path, RATE, 0);
		if (!source || source->stand_in()) continue;
		const snurra_beat_grid grid = snurra_find_beats(*source, RATE);
		/* A stem file named: its voice heard too. */
		const double voice = snurra_stem_names(path).isEmpty() ? -1 : snurra_measure_voice(path);
		snurra_catchy_parts parts;
		const int catchy = snurra_catchiness(grid, -1, &parts, voice);
		std::printf("%3d  repeat %.2f hook %.2f pulse %.2f tonal %.2f voice %.2f (%.2f) syncopation %.3f  %.2f BPM  %s\n", catchy, parts.repeat, parts.hook,
		            parts.pulse, parts.tonal, parts.voice, voice, grid.syncopation, grid.bpm(), qPrintable(QFileInfo(path).fileName()));
		std::fflush(stdout);
	}
}

/*
 * A track's parts (sections.h): a made one at 125 BPM -- two seconds of
 * nothing, sixteen bars of a hat, sixteen full, eight with the bass gone,
 * sixteen full again with a bar's hole before the last eight, and eight of
 * hat -- each found on its beat, the hole taken for none. Full from end to
 * end, it has a first beat and nothing else; silent, nothing. Kept, they
 * are given for that grid and that version alone.
 */
void beats_test::a_tracks_parts_are_found_where_they_begin() {
	const double beat = 60.0 * RATE / 125;
	const double lead_in = 2 * RATE;
	struct part_t {
		int bars;
		bool bass, rest;
	};
	auto made = [&](const std::vector<part_t> &parts, const QString &path) {
		std::vector<std::pair<double, part_t>> from;
		double at = lead_in;
		for (const part_t &one : parts) {
			from.emplace_back(at, one);
			at += one.bars * 4 * beat;
		}
		QFile file(path);
		if (!file.open(QIODevice::WriteOnly)) return;
		file.write(make_wav_of(int(at), [&](int i) {
			const part_t *now = nullptr;
			for (const auto &one : from)
				if (i >= one.first) now = &one.second;
			if (!now) return 0;
			const double in_beat = std::fmod(i - lead_in, beat) / RATE;
			double v = 900 * std::sin(i * 1.9) * std::exp(-in_beat * 40);
			if (now->rest) v += 3500 * std::sin(2 * M_PI * 440 * i / RATE);
			if (now->bass) v += 11000 * std::sin(2 * M_PI * 55 * i / RATE) + 6000 * std::sin(2 * M_PI * 60 * i / RATE) * std::exp(-in_beat * 9);
			return int(v);
		}));
	};
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("parts.wav"));
	made({ { 16, false, false }, { 16, true, true }, { 8, false, true }, { 8, true, true }, { 1, false, true }, { 8, true, true }, { 8, false, false } }, path);
	const snurra_beat_grid grid{ beat, lead_in - 4 * beat, 10, RATE };
	std::unique_ptr<snurra_source> source = snurra_open_source(path, RATE, 0);
	const std::vector<snurra_section> found = snurra_find_sections(*source, RATE, grid);
	QStringList said;
	for (const snurra_section &one : found) said << QStringLiteral("%1 %2").arg(one.name()).arg((double(one.at_us) / 1e6 * RATE - lead_in) / (4 * beat), 0, 'f', 2);
	QCOMPARE(said.join(QStringLiteral(", ")),
	         QStringLiteral("first beat 0.00, drop 16.00, breakdown 32.00, drop 2 40.00, outro 57.00"));
	const QString full = dir.filePath(QStringLiteral("full.wav"));
	made({ { 40, true, true } }, full);
	source = snurra_open_source(full, RATE, 0);
	const std::vector<snurra_section> one = snurra_find_sections(*source, RATE, grid);
	QVERIFY2(one.size() == 1 && one[0].kind == SNURRA_FIRST_BEAT, qPrintable(QString::number(one.size())));
	const QString still = dir.filePath(QStringLiteral("still.wav"));
	made({ { 0, false, false } }, still);
	source = snurra_open_source(still, RATE, 0);
	QVERIFY(snurra_find_sections(*source, RATE, snurra_beat_grid()).empty());

	snurra_structure kept, structure;
	structure.made = SNURRA_TRACK_CLUB;
	structure.parts = found;
	structure.parts[1].like = 3;
	structure.parts[1].energy = 0.75f;
	QVERIFY(!snurra_cached_structure(path, -1, grid, kept));
	snurra_cache_structure(path, -1, grid, structure);
	QVERIFY(snurra_cached_structure(path, -1, grid, kept));
	QVERIFY(kept.made == SNURRA_TRACK_CLUB && kept.parts[1].like == 3 && kept.parts[1].energy == 0.75f);
	QCOMPARE(kept.parts.size(), found.size());
	for (size_t i = 0; i < found.size(); ++i) QVERIFY(kept.parts[i].at_us == found[i].at_us && kept.parts[i].name() == found[i].name());
	snurra_beat_grid other = grid;
	other.period *= 2;
	QVERIFY(!snurra_cached_structure(path, -1, other, kept));
	/* Words come since: found again. */
	QFile words(dir.filePath(QStringLiteral("parts.lrc")));
	QVERIFY(words.open(QIODevice::WriteOnly) && words.write("[00:01.00]one\n") > 0);
	words.close();
	QVERIFY(!snurra_cached_structure(path, -1, grid, kept));
}

/*
 * The way a track is made, found before its parts are named: eight bars of
 * one harmony and twelve of another, louder, in turn at 120 BPM. With words
 * sung, those of the second the same each time, they are verses and
 * choruses; with none known, a machine's beat and the bass never gone, its
 * own pattern in letters, and nothing called what it is not known to be.
 * The places are the bars' own. A track of the same all through is one part.
 */
void beats_test::a_songs_pattern_is_found_then_named() {
	constexpr int BEAT = RATE / 2, BAR = 4 * BEAT;
	const int lengths[] = { 8, 12, 8, 12, 8, 12 };
	std::vector<int> starts{ 0 };
	for (int one : lengths) starts.push_back(starts.back() + one);
	auto made = [&](bool changes, const QString &path) {
		QFile file(path);
		if (!file.open(QIODevice::WriteOnly)) return;
		const int verse[4][3] = { { 57, 60, 64 }, { 53, 57, 60 }, { 57, 60, 64 }, { 52, 56, 59 } };
		const int chorus[4][3] = { { 60, 64, 67 }, { 67, 71, 74 }, { 62, 66, 69 }, { 67, 71, 74 } };
		file.write(make_wav_of(starts.back() * BAR, [&](int i) {
			const int bar = i / BAR;
			const int part = int(std::upper_bound(starts.begin(), starts.end(), bar) - starts.begin()) - 1;
			const bool full = changes && part % 2 == 1;
			const double in_beat = double(i % BEAT) / RATE;
			double v = 0;
			for (int note : (full ? chorus : verse)[bar % 4]) v += (full ? 2600 : 1300) * std::sin(2 * M_PI * 440 * std::pow(2.0, (note - 69) / 12.0) * i / RATE);
			v += 7000 * std::sin(2 * M_PI * 60 * in_beat) * std::exp(-in_beat * 14);
			v += (full ? 2500 : 700) * std::sin(i * 1.9) * std::exp(-std::fmod(in_beat, 0.25) * 40);
			return int(v);
		}));
	};
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("song.wav"));
	made(true, path);
	const snurra_beat_grid grid{ double(BEAT), 0, 10, RATE };
	snurra_structure found = snurra_structure_of(path, -1, grid);
	QCOMPARE(int(found.made), int(SNURRA_TRACK_PARTS));
	QCOMPARE(found.pattern(), QStringLiteral("ABABAB"));
	QCOMPARE(found.parts[2].name(), QStringLiteral("part A 2"));
	for (size_t i = 0; i < found.parts.size(); ++i)
		QVERIFY2(std::abs(double(found.parts[i].at_us) / 1e6 - starts[i] * 2.0) <= 1.0, qPrintable(QString::number(double(found.parts[i].at_us) / 1e6)));
	QVERIFY(found.parts[1].energy > 0.99f && found.parts[0].energy < 0.8f);

	QByteArray words;
	const char *verses[] = { "morning on the empty harbour", "seven letters in a drawer", "paint is falling off the windows", "nobody remembers why",
		                     "evening trains and paper tickets", "every street a little longer", "someone left the kettle boiling", "rain against a yellow door",
		                     "winter came without a warning", "all the clocks were running slow", "bicycles below the bridges", "silver on a frozen lake" };
	const char *again[] = { "carry me home over the water", "carry me home before the light", "hold on hold on to me", "carry me home tonight" };
	auto line = [&words](double at, const char *said) { words += QStringLiteral("[%1:%2]%3\n").arg(int(at) / 60, 2, 10, QLatin1Char('0')).arg(std::fmod(at, 60), 5, 'f', 2, QLatin1Char('0')).arg(QLatin1String(said)).toUtf8(); };
	for (int part = 0; part < 6; ++part)
		for (int k = 0; k < (part % 2 ? 6 : 4); ++k) line(starts[size_t(part)] * 2.0 + 0.5 + 4 * k, part % 2 ? again[k % 4] : verses[(part / 2) * 4 + k]);
	QFile sung(dir.filePath(QStringLiteral("song.lrc")));
	QVERIFY(sung.open(QIODevice::WriteOnly) && sung.write(words) > 0);
	sung.close();
	found = snurra_structure_of(path, -1, grid);
	QCOMPARE(int(found.made), int(SNURRA_TRACK_SONG));
	QStringList named;
	for (const snurra_section &one : found.parts) named << one.name();
	qInfo("%s", qPrintable(named.join(QStringLiteral(", "))));
	QVERIFY2(named.contains(QStringLiteral("verse 2")) && named.contains(QStringLiteral("chorus 2")), qPrintable(named.join(QStringLiteral(", "))));
	for (size_t i = 0; i < found.parts.size(); ++i)
		if (found.parts[i].kind == SNURRA_CHORUS) QVERIFY(std::abs(double(found.parts[i].at_us) / 1e6 - 16) <= 1 || std::abs(double(found.parts[i].at_us) / 1e6 - 56) <= 1 || std::abs(double(found.parts[i].at_us) / 1e6 - 96) <= 1);
	QVERIFY(int(snurra_cues_of(found).size()) <= SNURRA_SECTIONS_MOST);

	const QString same = dir.filePath(QStringLiteral("same.wav"));
	made(false, same);
	found = snurra_structure_of(same, -1, grid);
	QCOMPARE(found.pattern(), QStringLiteral("A"));
}

/* The parts of the files named, a line each in $SNURRA_SECTIONS_FILES, to
 * be read beside the track: not a test. */
void beats_test::the_parts_of_files_named() {
	const QString list = qEnvironmentVariable("SNURRA_SECTIONS_FILES");
	if (list.isEmpty()) QSKIP("no $SNURRA_SECTIONS_FILES");
	QFile names(list);
	QVERIFY(names.open(QIODevice::ReadOnly));
	for (const QByteArray &line : names.readAll().split('\n')) {
		const QString path = QString::fromUtf8(line).trimmed();
		if (path.isEmpty()) continue;
		snurra_beat_grid grid;
		if (!snurra_cached_beats(path, -1, RATE, grid)) {
			std::unique_ptr<snurra_source> source = snurra_open_source(path, RATE, 0);
			if (!source || source->stand_in()) continue;
			grid = snurra_find_beats(*source, RATE);
		}
		QElapsedTimer took;
		took.start();
		const snurra_structure made = snurra_structure_of(path, -1, grid);
		QStringList said;
		for (const snurra_section &one : made.parts) said << QStringLiteral("%1 %2").arg(double(one.at_us) / 1e6, 0, 'f', 2).arg(one.name());
		std::printf("%s\t%d\t%s\t%lld\t%s\n", qPrintable(path), int(made.made), qPrintable(made.pattern()), (long long)took.elapsed(), qPrintable(said.join(QStringLiteral(" | "))));
		std::fflush(stdout);
	}
}

/*
 * "Twice the BPM" on a track snurra took at half its tempo (the holder,
 * 2026-12-15: "Beats Of Burden ... off by an even division"): kept by
 * hand, and laid over the analysis -- also over one made anew, as after
 * the analysis changes, which until then took the hand's grid with it.
 * The file changed, the hand's is forgotten with the rest.
 */
void beats_test::a_grid_set_by_hand_outlives_a_new_analysis() {
	QTemporaryDir dir;
	const QByteArray was = qgetenv("SNURRA_CACHE");
	qputenv("SNURRA_CACHE", dir.path().toUtf8());
	auto put_back = qScopeGuard([was] { qputenv("SNURRA_CACHE", was); });
	const QString file = dir.filePath(QStringLiteral("breaks.mp3"));
	{
		QFile out(file);
		QVERIFY(out.open(QIODevice::WriteOnly));
		out.write("stands for the file");
	}
	snurra_beat_grid found{ 60.0 * 48000 / 81.75, 1000, 9, 48000 };
	found.key = 5;
	snurra_cache_beats(file, -1, found);
	snurra_beat_grid hand = found;
	hand.period /= 2;
	hand.first = 1300;
	snurra_keep_hand_beats(file, -1, hand);
	snurra_beat_grid back;
	QVERIFY(snurra_cached_beats(file, -1, 24000, back));
	QVERIFY2(std::abs(back.bpm() - 163.5) < 0.01, qPrintable(QString::number(back.bpm())));
	QVERIFY(std::abs(back.first - 650) < 0.01);
	QCOMPARE(back.key, 5);   /* the analysis's own, the hand's laid over it */
	/* Found again, as after a change of the analysis: the hand's still. */
	snurra_cache_beats(file, -1, found);
	QVERIFY(snurra_cached_beats(file, -1, 48000, back));
	QVERIFY2(std::abs(back.bpm() - 163.5) < 0.01, qPrintable(QString::number(back.bpm())));
	snurra_beat_grid fresh = found;
	QVERIFY(snurra_hand_over(file, -1, fresh));
	QCOMPARE(fresh.period, hand.period);
	/* The file changed: nothing of it kept. */
	{
		QFile out(file);
		QVERIFY(out.open(QIODevice::Append));
		out.write("more");
	}
	fresh = found;
	QVERIFY(!snurra_hand_over(file, -1, fresh));
	QVERIFY(!snurra_cached_beats(file, -1, 48000, back));
}

/*
 * Each value worked out kept with a version of its own (the holder,
 * 2026-12-15): a line of the old one-number form is version 1 of each, its
 * tempo's since outdone (2026-12-17) and so not given; one whose catchiness is of another version given with its tempo,
 * key and loudness but no catchiness, and marked to be read again; one
 * whose tempo is, not given at all. The voice the same.
 */
void beats_test::each_value_kept_has_its_own_version() {
	QTemporaryDir dir;
	const QByteArray was = qgetenv("SNURRA_CACHE");
	qputenv("SNURRA_CACHE", dir.path().toUtf8());
	auto put_back = qScopeGuard([was] { qputenv("SNURRA_CACHE", was); });
	const QString file = dir.filePath(QStringLiteral("tune.flac"));
	{
		QFile out(file);
		QVERIFY(out.open(QIODevice::WriteOnly));
		out.write("stands for the file");
	}
	const QString stamp = snurra_kept_stamp(file);
	auto keep = [&](const QString &line) {
		QSettings(snurra_kept_file(), QSettings::IniFormat).setValue(snurra_kept_key(file, -1), stamp + QLatin1Char(' ') + line);
	};
	snurra_beat_grid grid;
	keep(QStringLiteral("a6 24000 100 12 48000 9 0.8 -9.5 0.9 0.7 1 96000 10"));
	QVERIFY(!snurra_cached_beats(file, -1, 48000, grid));
	keep(QStringLiteral("a5 24000 100 12 48000 9 0.8 -9.5 0.9"));
	QVERIFY(!snurra_cached_beats(file, -1, 48000, grid));
	/* A tempo of the version before: found again. */
	keep(QStringLiteral("t3 24000 100 12 48000 k1 9 0.8 l1 -9.5 0.9 c999 0.7 1 96000 10"));
	QVERIFY(!snurra_cached_beats(file, -1, 48000, grid));
	keep(QStringLiteral("t4 24000 100 12 48000 k1 9 0.8 l1 -9.5 0.9 c999 0.7 1 96000 10"));
	grid = snurra_beat_grid{};
	QVERIFY(snurra_cached_beats(file, -1, 48000, grid));
	QVERIFY(!grid.complete && grid.bpm() == 120 && grid.key == 9 && grid.loudness_known && grid.repeat < 0);
	keep(QStringLiteral("t999 24000 100 12 48000 k1 9 0.8 l1 -9.5 0.9 c1 0.7 1 96000 10"));
	QVERIFY(!snurra_cached_beats(file, -1, 48000, grid));
	/* Written now: every group at its version, read back whole. */
	snurra_beat_grid made{ 24000, 100, 12, 48000 };
	made.key = 3;
	made.repeat = 0.5f;
	made.hook = 1;
	made.pulse = 9;
	snurra_cache_beats(file, -1, made);
	grid = snurra_beat_grid{};
	QVERIFY(snurra_cached_beats(file, -1, 48000, grid));
	QVERIFY(grid.complete && grid.key == 3 && grid.repeat == 0.5f);
	/* The voice: the first form, without a version, is version 1, and
	 * older than how well it is sung (version 2), so heard again. */
	QSettings(snurra_kept_file(), QSettings::IniFormat).setValue(QStringLiteral("voice/") + snurra_kept_key(file, -1), stamp + QStringLiteral(" 0.4"));
	QCOMPARE(snurra_cached_voice(file), -1.0);
	QCOMPARE(snurra_cached_sung(file), -1.0);
	snurra_cache_voice(file, 0.4, 0.7);
	QCOMPARE(snurra_cached_voice(file), 0.4);
	QCOMPARE(snurra_cached_sung(file), 0.7);
	QSettings(snurra_kept_file(), QSettings::IniFormat).setValue(QStringLiteral("voice/") + snurra_kept_key(file, -1), stamp + QStringLiteral(" v999 0.4"));
	QCOMPARE(snurra_cached_voice(file), -1.0);
	snurra_cache_voice(file, 0.3);
	QCOMPARE(snurra_cached_voice(file), 0.3);
}

int run_beats_tests(int argc, char **argv) {
	beats_test test;
	return QTest::qExec(&test, argc, argv);
}


/*
 * A DJ set (the holder, 2026-11-13: no beat found in a 42 minute set): ten
 * minutes at 128 BPM whose beat moves 0.37 of a beat at each minute, as a
 * set's phase moves at each track's join. The whole does not fold clear;
 * its minutes do, and agree. Its grid is 128 BPM, on the first minute's
 * beats.
 */
/*
 * And a tune's (the holder's breakbeats, 2026-12-16: "Beats of Burden"'s
 * album had eight of nine with no grid): three minutes at 128 whose beat
 * moves 0.31 of itself every 25 seconds, too smeared over the whole for a
 * grid and clear in any piece -- its tempo given, as a set's is.
 */
void beats_test::a_tune_whose_accents_move_has_its_tempo() {
	std::vector<float> tune;
	const double period = 60.0 * RATE / 128;
	for (int piece = 0; piece < 7; ++piece) {
		const double shift = std::fmod(0.31 * piece, 1.0) * period / RATE;
		made_t part = beat(128, shift, true, 25);
		tune.insert(tune.end(), part.mono.begin(), part.mono.end());
	}
	memory_source source(tune);
	const snurra_beat_grid grid = snurra_find_beats(source, RATE);
	QVERIFY2(grid.valid(), qPrintable(QStringLiteral("no beat found (confidence %1)").arg(grid.confidence)));
	QVERIFY2(std::abs(grid.bpm() - 128) < 0.5, qPrintable(QStringLiteral("%1 BPM").arg(grid.bpm())));
}

void beats_test::a_set_whose_phase_moves_has_its_tempo() {
	std::vector<float> set;
	std::vector<double> first_minute;
	const double period = 60.0 * RATE / 128;
	for (int minute = 0; minute < 10; ++minute) {
		const double shift = std::fmod(0.37 * minute, 1.0) * period / RATE;
		made_t part = beat(128, shift, true, 60);
		if (minute == 0) first_minute = part.beats;
		set.insert(set.end(), part.mono.begin(), part.mono.end());
	}
	memory_source source(set);
	const snurra_beat_grid grid = snurra_find_beats(source, RATE);
	QVERIFY2(grid.valid(), qPrintable(QStringLiteral("no beat found (confidence %1)").arg(grid.confidence)));
	QVERIFY2(std::abs(grid.bpm() - 128) < 0.3, qPrintable(QStringLiteral("%1 BPM").arg(grid.bpm())));
	double worst = 0;
	for (double at : first_minute) {
		if (at > 30.0 * RATE) break;
		const double k = std::round((at - grid.first) / grid.period);
		worst = std::max(worst, std::abs(grid.first + k * grid.period - at));
	}
	QVERIFY2(worst < 0.02 * RATE, qPrintable(QStringLiteral("the first minute's beats are %1 ms off the grid").arg(worst * 1000 / RATE)));
}

#include "beats_test.moc"

/*
 * A track whose sound moves (year.h, the holder, 2026-12-23): two minutes
 * of a muffled swish then two of a bare kick are two parts
 * of the year, a decade apart, the second from within twenty seconds of
 * where it changes; and two of the genre, the second Techno and the first
 * not, each named over all of its part. What the first is called is not
 * asked: nothing like it was ever taught, and one network said Rock, the
 * next no family. Four minutes of a drum pattern under the chords,
 * through the radio's band, is none of either.
 */
void beats_test::where_the_year_and_genre_move_within_a_track_are_found() {
	const auto &all = snurra_genres();
	auto family = [&all](const snurra_bands_heard &bands) {
		const int f = snurra_genre_of_bands(bands).family;
		return f < 0 ? QStringLiteral("none") : QString::fromLatin1(all[size_t(f)].name);
	};
	auto said = [&](const snurra_bands_parts &parts) {
		QStringList years, genres;
		for (const snurra_year_part &part : parts.years) years << QStringLiteral("%1 from %2 s").arg(part.year.year).arg(part.from, 0, 'f', 0);
		for (const snurra_bands_part &part : parts.genres) genres << QStringLiteral("%1 from %2 s").arg(family(part.bands)).arg(part.from, 0, 'f', 0);
		return QStringLiteral("whole %1, %2; years: %3; genres: %4").arg(snurra_year_of(parts.whole).year).arg(family(parts.whole), years.join(QStringLiteral(", ")), genres.join(QStringLiteral(", ")));
	};
	const std::vector<float> d = chords({ { 60, 64, 67 }, { 65, 69, 72 }, { 67, 71, 74 }, { 60, 64, 67 } }, true);
	/* Through a radio's band: a little over 200 Hz to some 2.5 kHz. */
	auto radio = [](std::vector<float> v) {
		double a = 0, b = 0;
		for (float &x : v) {
			a += (x - a) * 0.3;
			b += (a - b) * 0.04;
			x = float(4 * (a - b));
		}
		return v;
	};
	auto minutes = [](const std::vector<float> &minute, int times) {
		std::vector<float> made;
		for (int i = 0; i < times; ++i) made.insert(made.end(), minute.begin(), minute.end());
		return made;
	};
	auto joined = [](std::vector<float> a, const std::vector<float> &b) {
		a.insert(a.end(), b.begin(), b.end());
		return a;
	};
	/* A muffled swish twice a second: of the made sounds tried on the
	 * network of 2027-01-01 the oldest, 1987, where the kick is 2012. */
	auto swishes = [] {
		std::vector<float> v(size_t(RATE) * 60);
		double wide = 0, low = 0;
		uint32_t seed = 1;
		for (size_t i = 0; i < v.size(); ++i) {
			seed = seed * 1664525u + 1013904223u;
			const double t = double(i) / RATE;
			wide += (double(int32_t(seed)) / 2147483648.0 - wide) * 0.1;
			low += (wide - low) * 0.02;
			v[i] = float(0.5 * (wide - low) * (std::fmod(t, 0.5) < 0.25 ? 1 : 0.05) * (1 + 0.3 * std::sin(t * 9)));
		}
		return v;
	};
	const std::vector<float> old = minutes(swishes(), 2), kick = minutes(beat(124, 0.1, false).mono, 2), drums = minutes(radio(d), 2);

	memory_source aging(joined(old, kick));
	const snurra_bands_parts moved = snurra_hear_band_parts(aging, RATE);
	qInfo("%s", qPrintable(said(moved)));
	QCOMPARE(int(moved.years.size()), 2);
	QCOMPARE(moved.years[0].from, 0.0);
	QVERIFY2(std::abs(moved.years[1].from - 120) <= 20, qPrintable(said(moved)));
	QVERIFY(moved.years[0].year.year + 10 <= moved.years[1].year.year);

	QCOMPARE(int(moved.genres.size()), 2);
	QVERIFY2(std::abs(moved.genres[1].from - 120) <= 20, qPrintable(said(moved)));
	QVERIFY2(family(moved.genres[0].bands) != QLatin1String("Techno"), qPrintable(said(moved)));
	QCOMPARE(family(moved.genres[1].bands), QStringLiteral("Techno"));

	memory_source same(joined(drums, drums));
	const snurra_bands_parts one = snurra_hear_band_parts(same, RATE);
	qInfo("%s", qPrintable(said(one)));
	QVERIFY(one.whole.known && one.years.empty() && one.genres.empty());
}

/*
 * Where the year and the genre move within files, with
 * $SNURRA_SOUND_PARTS_FILES a list of paths: each one's parts, and how many
 * of the files have any -- a tune of one character should have none, a
 * mix some. A measurement, not a pass or fail.
 */
void beats_test::the_sound_parts_of_files_named() {
	const QString list = qEnvironmentVariable("SNURRA_SOUND_PARTS_FILES");
	if (list.isEmpty()) QSKIP("no $SNURRA_SOUND_PARTS_FILES");
	QFile names(list);
	QVERIFY(names.open(QIODevice::ReadOnly));
	const auto &all = snurra_genres();
	auto family = [&all](const snurra_bands_heard &bands) {
		const int f = snurra_genre_of_bands(bands).family;
		return f < 0 ? QStringLiteral("none") : QString::fromLatin1(all[size_t(f)].name);
	};
	int heard = 0, with_years = 0, with_genres = 0;
	while (!names.atEnd()) {
		const QString path = QString::fromUtf8(names.readLine()).trimmed();
		if (path.isEmpty()) continue;
		std::unique_ptr<snurra_source> source = snurra_open_source(path, SNURRA_YEAR_RATE, 0);
		if (!source || source->stand_in()) continue;
		const snurra_bands_parts parts = snurra_hear_band_parts(*source, SNURRA_YEAR_RATE);
		if (!parts.whole.known) continue;
		++heard;
		with_years += parts.years.empty() ? 0 : 1;
		with_genres += parts.genres.empty() ? 0 : 1;
		QStringList years, genres;
		for (const snurra_year_part &part : parts.years) years << QStringLiteral("%1 from %2").arg(part.year.year).arg(part.from, 0, 'f', 0);
		for (const snurra_bands_part &part : parts.genres) genres << QStringLiteral("%1 from %2").arg(family(part.bands)).arg(part.from, 0, 'f', 0);
		qInfo("%4.0f s, %d %s%s%s%s: %s", double(source->length()) / SNURRA_YEAR_RATE, snurra_year_of(parts.whole).year, qPrintable(family(parts.whole)),
		      years.isEmpty() ? "" : "; years ", qPrintable(years.join(QStringLiteral(", "))), qPrintable((genres.isEmpty() ? QString() : QStringLiteral("; genres ")) + genres.join(QStringLiteral(", "))),
		      qPrintable(QFileInfo(path).fileName()));
	}
	qInfo("%d heard: %d with parts of the year, %d of the genre", heard, with_years, with_genres);
}

void beats_test::a_key_is_found_data() {
	QTest::addColumn<int>("kind");
	QTest::addColumn<int>("key");
	/* MIDI notes: 60 is middle C. */
	QTest::newRow("C major") << 0 << 0;
	QTest::newRow("A minor") << 1 << 21;
	QTest::newRow("Gb major, with drums") << 2 << 6;
	QTest::newRow("Eb minor") << 3 << 15;
	/* i VI III VII, its relative major's vi IV I V begun on vi: told by
	 * where it opens. */
	QTest::newRow("E minor, G major's chords") << 6 << 16;
	QTest::newRow("white noise") << 4 << -1;
	QTest::newRow("drums alone") << 5 << -1;
}

void beats_test::a_key_is_found() {
	QFETCH(int, kind);
	QFETCH(int, key);
	std::vector<float> mono;
	if (kind == 0) mono = chords({ { 60, 64, 67 }, { 65, 69, 72 }, { 67, 71, 74 }, { 60, 64, 67 } }, false);
	if (kind == 1) mono = chords({ { 57, 60, 64 }, { 62, 65, 69 }, { 64, 67, 71 }, { 57, 60, 64 } }, false);
	if (kind == 2) mono = chords({ { 66, 70, 73 }, { 71, 75, 78 }, { 73, 77, 80 }, { 66, 70, 73 } }, true);
	if (kind == 3) mono = chords({ { 63, 66, 70 }, { 68, 71, 75 }, { 70, 73, 77 }, { 63, 66, 70 } }, false);
	if (kind == 4) {
		mono.assign(size_t(60) * RATE, 0.0f);
		std::mt19937 noise(5);
		std::uniform_real_distribution<float> white(-0.3f, 0.3f);
		for (float &v : mono) v = white(noise);
	}
	if (kind == 5) mono = beat(124, 0.1, false).mono;
	if (kind == 6) mono = chords({ { 64, 67, 71 }, { 72, 76, 79 }, { 67, 71, 74 }, { 74, 78, 81 } }, false);
	memory_source source(mono);
	const snurra_beat_grid grid = snurra_find_beats(source, RATE);
	qInfo("found %d (%s), fit %.3f", grid.key, qPrintable(snurra_key_name(grid.key)), grid.key_fit);
	QCOMPARE(grid.key, key);
}

/*
 * Two chords, a minor key's own and the major a step under it, Am G: summed
 * they lean to G, as which every profile of a key's notes reads them, and
 * the bars about each place too. The network (key_net.h) hears where they
 * are at home, at all twelve pitches alike; and bars that read as the whole
 * does by the profile have not moved (key_parts_of).
 */
void beats_test::a_key_no_profile_reads_is_heard() {
	int read_so = 0;
	for (int up = 0; up < 12; ++up) {
		const int a = 57 + up, g = 55 + up;
		const std::vector<float> mono = chords({ { a, a + 3, a + 7 }, { g, g + 4, g + 7 } }, up % 2 == 1);
		memory_source source(mono);
		const snurra_beat_grid grid = snurra_find_beats(source, RATE);
		const int key = 12 + (9 + up) % 12;
		QVERIFY2(grid.key == key, qPrintable(QStringLiteral("%1 for %2").arg(snurra_key_name(grid.key), snurra_key_name(key))));
		QVERIFY2(grid.key_parts.empty(), qPrintable(QStringLiteral("%1 moves to %2").arg(snurra_key_name(key), grid.key_parts.empty() ? QString() : snurra_key_name(grid.key_parts.back().key))));
		/* What the profile says of the chords' own notes. */
		double notes[12] = {}, fit = 0;
		for (int note : { a, a + 3, a + 7, g, g + 4, g + 7 }) notes[note % 12] += 1;
		for (int root : { a, g }) notes[root % 12] += 1;
		read_so += snurra_key_of(notes, fit) == key;
	}
	/* Or the piece shows nothing of the network's. */
	QCOMPARE(read_so, 0);
}

/* A glance hears a tune in two places and asks once: the longer stretch
 * has the say, whichever was heard first; and nothing heard is no key. */
void beats_test::stretches_heard_apart_are_asked_together() {
	snurra_key_ear c(12000), f_sharp(12000), none(12000);
	const auto give = [](snurra_key_ear &ear, const std::vector<float> &mono, int seconds) {
		for (size_t i = 0; i < size_t(seconds) * RATE; i += 4) ear.add(mono[i]);
		ear.finish();
	};
	give(c, chords({ { 60, 64, 67 }, { 65, 69, 72 }, { 67, 71, 74 }, { 60, 64, 67 } }, false), 16);
	give(f_sharp, chords({ { 66, 70, 73 }, { 71, 75, 78 }, { 73, 77, 80 }, { 66, 70, 73 } }, false), 56);
	std::array<float, 24> keys;
	const auto best = [&keys] { return int(std::max_element(keys.begin(), keys.end()) - keys.begin()); };
	QVERIFY(!none.likely(keys));
	QVERIFY(c.likely(keys));
	QCOMPARE(best(), 0);
	QVERIFY(f_sharp.likely(keys));
	QCOMPARE(best(), 6);
	snurra_key_ear first = c, last = f_sharp;
	first.join(f_sharp);
	QVERIFY(first.likely(keys));
	QCOMPARE(best(), 6);
	QVERIFY2(keys[0] > 0.01f, qPrintable(QString::number(double(keys[0]))));   /* and the shorter is still heard */
	last.join(c);
	QVERIFY(last.likely(keys));
	QCOMPARE(best(), 6);
}

/*
 * A track whose key moves (the holder, 2026-12-23): forty seconds of I IV
 * V I in C major, then forty in E major, under a drum loop -- two parts,
 * the second from within a few seconds of where E begins; one key all
 * through has none. Kept with the grid and read back, from the cache and
 * from what a scan keeps, at another rate.
 */
void beats_test::where_the_key_moves_within_a_track_is_found_and_kept() {
	const std::vector<float> c = chords({ { 60, 64, 67 }, { 65, 69, 72 }, { 67, 71, 74 }, { 60, 64, 67 } }, true);
	const std::vector<float> e = chords({ { 64, 68, 71 }, { 69, 73, 76 }, { 71, 75, 78 }, { 64, 68, 71 } }, true);
	std::vector<float> both(c.begin(), c.begin() + 40 * RATE);
	both.insert(both.end(), e.begin(), e.begin() + 40 * RATE);
	memory_source moving(both);
	const snurra_beat_grid grid = snurra_find_beats(moving, RATE);
	QStringList said;
	for (const snurra_key_part &part : grid.key_parts) said << QStringLiteral("%1 from %2 s").arg(snurra_key_name(part.key)).arg(part.from / RATE, 0, 'f', 1);
	qInfo("the whole %s; %s", qPrintable(snurra_key_name(grid.key)), qPrintable(said.join(QStringLiteral(", "))));
	QVERIFY(grid.valid());
	QCOMPARE(int(grid.key_parts.size()), 2);
	QCOMPARE(grid.key_parts[0].key, 0);
	QCOMPARE(grid.key_parts[1].key, 4);
	QVERIFY2(std::abs(grid.key_parts[1].from / RATE - 40) < 6, qPrintable(said.join(QStringLiteral(", "))));
	QCOMPARE(grid.key_at(10.0 * RATE), 0);
	QCOMPARE(grid.key_at(70.0 * RATE), 4);

	memory_source still(c);
	QVERIFY(snurra_find_beats(still, RATE).key_parts.empty());

	/* Kept, and read at another rate. */
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("moving.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write("not read");
	}
	snurra_cache_beats(path, -1, grid);
	snurra_beat_grid kept;
	QVERIFY(snurra_cached_beats(path, -1, 2 * RATE, kept));
	QCOMPARE(int(kept.key_parts.size()), 2);
	QCOMPARE(kept.key_parts[1].key, 4);
	QVERIFY(std::abs(kept.key_parts[1].from - 2 * grid.key_parts[1].from) < 3);
	/* As a scan keeps it. */
	snurra_scans scans;
	snurra_scanned beats, key;
	beats.tier = key.tier = SNURRA_SCAN_FULL;
	beats.value = { { QStringLiteral("period"), grid.period }, { QStringLiteral("first"), grid.first }, { QStringLiteral("rate"), RATE } };
	QJsonArray parts;
	for (const snurra_key_part &part : grid.key_parts) parts.append(QJsonArray{ part.from, part.key });
	key.value = { { QStringLiteral("key"), grid.key }, { QStringLiteral("parts"), parts }, { QStringLiteral("rate"), RATE } };
	scans.insert(QStringLiteral("beats"), beats);
	scans.insert(QStringLiteral("key"), key);
	snurra_beat_grid read;
	QVERIFY(snurra_grid_of(scans, 2 * RATE, read));
	QCOMPARE(int(read.key_parts.size()), 2);
	QVERIFY(std::abs(read.key_parts[1].from - 2 * grid.key_parts[1].from) < 1);
	QCOMPARE(read.key_at(read.key_parts[1].from + 1), 4);
}

using loudness_parts = QList<QPair<double, double>>;   /* dBFS, seconds */

/* EBU Tech 3341's test signals: a 1 kHz sine in both channels, a level in
 * dBFS for so many seconds, one after another; the integrated loudness
 * must come out within 0.1 LU of what the document says. */
void beats_test::loudness_is_measured_as_ebu_r128_says_data() {
	QTest::addColumn<loudness_parts>("parts");
	QTest::addColumn<double>("lufs");
	QTest::addColumn<int>("rate");
	using parts = loudness_parts;
	QTest::newRow("case 1: -23 dBFS") << parts{ { -23, 20 } } << -23.0 << 48000;
	QTest::newRow("case 2: -33 dBFS") << parts{ { -33, 20 } } << -33.0 << 48000;
	/* The relative gate: the quiet ends are 13 LU down and gated out. */
	QTest::newRow("case 3: -36, -23, -36") << parts{ { -36, 10 }, { -23, 60 }, { -36, 10 } } << -23.0 << 48000;
	/* The absolute gate: -72 is below -70 and ignored. */
	QTest::newRow("case 4: -72, -36, -23, -36, -72")
	        << parts{ { -72, 10 }, { -36, 10 }, { -23, 60 }, { -36, 10 }, { -72, 10 } } << -23.0 << 48000;
	/* And the filter designed at another rate. */
	QTest::newRow("case 1 at 44.1 kHz") << parts{ { -23, 20 } } << -23.0 << 44100;
}

void beats_test::loudness_is_measured_as_ebu_r128_says() {
	QFETCH(loudness_parts, parts);
	QFETCH(double, lufs);
	QFETCH(int, rate);
	std::vector<float> mono;
	double highest = 0;
	for (const auto &part : parts) {
		const double amplitude = std::pow(10.0, part.first / 20);
		highest = std::max(highest, amplitude);
		const size_t from = mono.size();
		for (size_t i = 0; i < size_t(part.second * rate); ++i)
			mono.push_back(float(amplitude * std::sin(2 * M_PI * 1000 * double(from + i) / rate)));
	}
	memory_source source(mono);
	const snurra_beat_grid grid = snurra_find_beats(source, rate);
	QVERIFY(grid.loudness_known);
	QVERIFY2(std::abs(grid.loudness - lufs) <= 0.1, qPrintable(QStringLiteral("%1 LUFS, not %2").arg(grid.loudness).arg(lufs)));
	QVERIFY(std::abs(grid.peak - highest) < 0.001);

	/* Silence has none. */
	memory_source quiet(std::vector<float>(size_t(rate) * 5, 0.0f));
	QVERIFY(!snurra_find_beats(quiet, rate).loudness_known);
}

void beats_test::a_loud_tune_is_cut_and_a_quiet_one_boosted_to_its_peak() {
	snurra_beat_grid loud;
	loud.loudness_known = true;
	loud.loudness = -8;
	loud.peak = 1;
	QVERIFY(std::abs(20 * std::log10(snurra_loudness_gain(loud, -14)) + 6) < 0.01);
	/* -20 LUFS with its peak at -4 dBFS: 6 dB wanted, 4 dB of room. */
	snurra_beat_grid quiet;
	quiet.loudness_known = true;
	quiet.loudness = -20;
	quiet.peak = std::pow(10.0, -4.0 / 20);
	QVERIFY(std::abs(20 * std::log10(snurra_loudness_gain(quiet, -14)) - 4) < 0.01);
	/* No more than 12 dB, however much room. */
	quiet.loudness = -40;
	quiet.peak = 0.01;
	QVERIFY(std::abs(20 * std::log10(snurra_loudness_gain(quiet, -14)) - 12) < 0.01);
	QCOMPARE(snurra_loudness_gain(snurra_beat_grid{}, -14), 1.0f);
}

void beats_test::keys_are_named_on_the_camelot_wheel() {
	QCOMPARE(snurra_key_name(0), QStringLiteral("8B C"));
	QCOMPARE(snurra_key_name(21), QStringLiteral("8A Am"));
	QCOMPARE(snurra_key_name(7), QStringLiteral("9B G"));
	QCOMPARE(snurra_key_name(5), QStringLiteral("7B F"));
	QCOMPARE(snurra_key_name(6), QStringLiteral("2B Gb"));
	QCOMPARE(snurra_key_name(15), QStringLiteral("2A Ebm"));
	QCOMPARE(snurra_key_name(-1), QString());
	/* Two semitones up, B minor; one down from C, B major. */
	QCOMPARE(snurra_key_name(21, 2), QStringLiteral("10A Bm"));
	QCOMPARE(snurra_key_name(0, -1), QStringLiteral("1B B"));
	QVERIFY(snurra_key_order(21) < snurra_key_order(0));   /* 8A, then 8B */
	QVERIFY(snurra_key_order(0) < snurra_key_order(7));    /* 8B, then 9B */
	QVERIFY(snurra_key_order(-1) > snurra_key_order(4));   /* none, last */
	/* What mixes with 8A Am: itself, 8B C across, 7A Dm and 9A Em round;
	 * not 9B G (a step and across), 10A Bm, nor none. */
	QVERIFY(snurra_keys_mix(21, 21) && snurra_keys_mix(21, 0) && snurra_keys_mix(21, 14) && snurra_keys_mix(21, 16));
	QVERIFY(!snurra_keys_mix(21, 7) && !snurra_keys_mix(21, 23) && !snurra_keys_mix(21, -1));
	/* Round past 12: 12B E and 1B B. */
	QVERIFY(snurra_keys_mix(4, 11));
	/* And read back, as the estate's catalogue gives a key: every one,
	 * the wheel's part alone, and nothing for what is not a key. */
	for (int key = 0; key < 24; ++key) QCOMPARE(snurra_key_parse(snurra_key_name(key)), key);
	QCOMPARE(snurra_key_parse(QStringLiteral("8a")), 21);
	QCOMPARE(snurra_key_parse(QString()), -1);
	QCOMPARE(snurra_key_parse(QStringLiteral("13A Am")), -1);
	QCOMPARE(snurra_key_parse(QStringLiteral("Am")), -1);
}

/*
 * A beat under a dotted rhythm (the holder's tracks against Mixxx,
 * 2026-11-13: 132 found as 88, 138 as 92): a kick on every beat at 132
 * and an open hat over a soft chord every beat and a half, which the
 * autocorrelation alone took for the beat (88.00, before the dotted
 * check). The beat is 132, not the hats' 88.
 */
void beats_test::a_dotted_rhythm_is_not_taken_for_the_beat() {
	std::vector<float> mono(size_t(60) * RATE, 0.0f);
	std::mt19937 noise(3);
	std::uniform_real_distribution<float> white(-1, 1);
	const double period = 60.0 * RATE / 132;
	for (int k = 0;; ++k) {
		const double at = 0.05 * RATE + k * period;
		if (at >= double(mono.size())) break;
		add_hit(mono, at, KICK, noise);
	}
	for (int k = 0;; ++k) {
		const size_t at = size_t(std::lround(0.05 * RATE + k * 1.5 * period));
		if (at >= mono.size()) break;
		float last = 0;
		for (size_t i = 0; i < size_t(RATE / 8) && at + i < mono.size(); ++i) {
			const double t = double(i) / RATE;
			const float n = white(noise);
			const double chord = std::sin(2 * M_PI * 440 * t) + std::sin(2 * M_PI * 554 * t) + std::sin(2 * M_PI * 659 * t);
			mono[at + i] += float((0.7 * (n - last) + 0.1 * chord) * std::exp(-t / 0.05));
			last = n;
		}
	}
	memory_source source(mono);
	const snurra_beat_grid grid = snurra_find_beats(source, RATE);
	qInfo("a kick at 132 under hats at 88: %.2f BPM (confidence %.1f)", grid.bpm(), grid.confidence);
	QVERIFY2(std::abs(grid.bpm() - 132) < 0.1, qPrintable(QStringLiteral("%1 BPM").arg(grid.bpm())));
}

/*
 * Drum and bass's two-step (#tempo-octave): the snare on beats 2 and 4,
 * loud and with a body as low as the kick's, the kick on 1 and on the and
 * of 3, a hat every half beat. Folded at half the tempo the snare's is the
 * strongest line and the kick stands between only every other time: at
 * 174 it was read at 87, as six of the holder's drum and bass tracks were. The same
 * beat at 163.5 is a break the holder hears slow ("Beats Of Burden"), and
 * stays at its half.
 */
void beats_test::drum_and_bass_is_not_read_at_its_half_data() {
	QTest::addColumn<double>("bpm");
	QTest::addColumn<double>("heard");
	QTest::newRow("174") << 174.0 << 174.0;
	QTest::newRow("170") << 170.0 << 170.0;
	QTest::newRow("163.5, a break") << 163.5 << 81.75;
}

void beats_test::drum_and_bass_is_not_read_at_its_half() {
	QFETCH(double, bpm);
	QFETCH(double, heard);
	std::vector<float> mono(size_t(90) * RATE, 0.0f);
	std::mt19937 noise(7);
	const double period = 60.0 * RATE / bpm;
	for (int bar = 0;; ++bar) {
		const double at = 0.05 * RATE + 4 * bar * period;
		if (at + 4 * period >= double(mono.size())) break;
		for (const double beat : { 0.0, 2.5 }) add_hit(mono, at + beat * period, KICK, noise);
		for (const double beat : { 1.0, 3.0 }) {
			const size_t from = size_t(std::lround(at + beat * period));
			for (int twice = 0; twice < 2; ++twice) add_hit(mono, double(from), SNARE, noise);
			/* and a body as low as the kick's, as a real one's and the bass under it have */
			for (size_t i = 0; i < size_t(RATE / 4) && from + i < mono.size(); ++i) {
				const double t = double(i) / RATE;
				mono[from + i] += float(0.7 * std::sin(2 * M_PI * 70 * t) * std::exp(-t / 0.09));
			}
		}
		for (int half = 0; half < 8; ++half) add_hit(mono, at + half * period / 2, HAT, noise);
	}
	memory_source source(mono);
	const snurra_beat_grid grid = snurra_find_beats(source, RATE);
	qInfo("a two-step at %.2f: %.2f BPM (confidence %.1f)", bpm, grid.bpm(), grid.confidence);
	QVERIFY2(std::abs(grid.bpm() - heard) < 0.1, qPrintable(QStringLiteral("%1 BPM").arg(grid.bpm())));
}

/*
 * Fingerprints (fingerprint.h, the holder 2026-11-14): a tune made here --
 * notes of a seeded melody over a bass, half a second each -- written as a
 * WAV and as an MP3 of it, and a second tune from another seed. snurra's
 * fingerprint of the WAV is the ffmpeg program's own (its chromaprint
 * muxer, read separately), near; the MP3's is near; the other tune's is
 * as far as chance.
 */
namespace {

QByteArray melody_wav(unsigned seed, int seconds) {
	std::mt19937 notes(seed);
	std::uniform_int_distribution<int> pick(0, 11);
	QByteArray pcm;
	double phase[3] = { 0, 0, 0 };
	int note = 0;
	for (int i = 0; i < seconds * RATE; ++i) {
		if (i % (RATE / 2) == 0) note = pick(notes);
		const double hz[3] = { 220 * std::pow(2.0, note / 12.0), 440 * std::pow(2.0, (note + 4) / 12.0), 110 * std::pow(2.0, (note % 5) / 12.0) };
		double v = 0;
		for (int k = 0; k < 3; ++k) {
			phase[k] += 2 * M_PI * hz[k] / RATE;
			v += 0.2 * std::sin(phase[k]);
		}
		const qint16 sample = qint16(12000 * v);
		pcm.append(reinterpret_cast<const char *>(&sample), 2);
	}
	auto le32 = [](quint32 v) { return QByteArray(reinterpret_cast<const char *>(&v), 4); };
	auto le16 = [](quint16 v) { return QByteArray(reinterpret_cast<const char *>(&v), 2); };
	return "RIFF" + le32(quint32(36 + pcm.size())) + "WAVEfmt " + le32(16) + le16(1) + le16(1) + le32(RATE) + le32(RATE * 2)
	       + le16(2) + le16(16) + "data" + le32(quint32(pcm.size())) + pcm;
}

}   // namespace

void beats_test::a_fingerprint_knows_a_tune_however_it_is_encoded() {
	QVERIFY2(snurra_fingerprints_available(), "this FFmpeg has no chromaprint muxer");
	const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
	if (ffmpeg.isEmpty()) QSKIP("no ffmpeg program");
	QTemporaryDir dir;
	auto write = [&dir](const QString &name, const QByteArray &bytes) {
		QFile file(dir.filePath(name));
		file.open(QIODevice::WriteOnly);
		file.write(bytes);
		return file.fileName();
	};
	const QString tune = write(QStringLiteral("tune.wav"), melody_wav(1, 40));
	const QString other = write(QStringLiteral("other.wav"), melody_wav(2, 40));
	const QString mp3 = dir.filePath(QStringLiteral("tune.mp3"));
	QProcess encode;
	encode.start(ffmpeg, { QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y"), QStringLiteral("-i"), tune,
	                       QStringLiteral("-b:a"), QStringLiteral("128k"), mp3 });
	QVERIFY(encode.waitForFinished(60000) && encode.exitCode() == 0);
	/* The ffmpeg program's own, read apart from snurra. */
	QProcess theirs;
	theirs.start(ffmpeg, { QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-i"), tune, QStringLiteral("-f"),
	                       QStringLiteral("chromaprint"), QStringLiteral("-fp_format"), QStringLiteral("raw"), QStringLiteral("-") });
	QVERIFY(theirs.waitForFinished(60000) && theirs.exitCode() == 0);
	const QByteArray their_bytes = theirs.readAllStandardOutput();
	std::vector<uint32_t> their_raw(size_t(their_bytes.size()) / 4);
	memcpy(their_raw.data(), their_bytes.constData(), their_raw.size() * 4);

	const snurra_fingerprint a = snurra_fingerprint_of(tune);
	const snurra_fingerprint b = snurra_fingerprint_of(mp3);
	const snurra_fingerprint c = snurra_fingerprint_of(other);
	QVERIFY(a.valid() && b.valid() && c.valid());
	const double program = snurra_fingerprint_distance(a.raw, their_raw);
	const double encoded = snurra_fingerprint_distance(a.raw, b.raw);
	const double unlike = snurra_fingerprint_distance(a.raw, c.raw);
	qInfo("fingerprint: %zu values over %.1f s, \"%s...\"; from the ffmpeg program %.3f, as MP3 %.3f, another tune %.3f",
	      a.raw.size(), a.seconds, a.base64.left(12).constData(), program, encoded, unlike);
	QVERIFY(a.base64.startsWith("AQ"));
	QVERIFY(std::abs(a.seconds - 40) < 0.1);
	QVERIFY2(program < 0.05, qPrintable(QString::number(program)));
	QVERIFY2(encoded < 0.2, qPrintable(QString::number(encoded)));
	QVERIFY2(unlike > 0.35, qPrintable(QString::number(unlike)));
}

/*
 * AcoustID asked (fingerprint.h), of a server of the test's own standing in
 * for api.acoustid.org: it keeps the request and answers as told. With no
 * key nothing is sent and the reason given; with one, the key, the tune's
 * whole length and the fingerprint go, and the best-scoring recording of
 * the answer is taken, its artists joined; AcoustID's own refusal comes
 * back in its words; an answer naming no recording says so.
 */
namespace {

class acoustid_stand_in : public QTcpServer {
public:
	QByteArray answer;
	QByteArray asked;   /* the last request's body */
	QList<QByteArray> heads;
	int status = 200;
	QByteArray extra;   /* headers, each with its line's end */
	std::function<QByteArray(const QUrl &url, int &status, QByteArray &extra)> answers;
	int requests = 0;
	acoustid_stand_in() {
		connect(this, &QTcpServer::newConnection, this, [this] {
			while (QTcpSocket *socket = nextPendingConnection()) {
				connect(socket, &QTcpSocket::readyRead, socket, [this, socket] {
					m_in[socket] += socket->readAll();
					const QByteArray &in = m_in[socket];
					const qsizetype head = in.indexOf("\r\n\r\n");
					if (head < 0) return;
					qsizetype length = 0;
					for (const QByteArray &line : in.left(head).split('\n'))
						if (line.toLower().startsWith("content-length:")) length = line.mid(15).trimmed().toLongLong();
					if (in.size() < head + 4 + length) return;
					asked = in.mid(head + 4, length);
					heads << in.left(head);
					++requests;
					if (answers) answer = answers(QUrl::fromEncoded(in.left(in.indexOf('\n')).split(' ').value(1)), status, extra);
					socket->write("HTTP/1.1 " + QByteArray::number(status) + " said\r\n" + extra + "Content-Type: application/json\r\nContent-Length: "
					              + QByteArray::number(answer.size()) + "\r\nConnection: close\r\n\r\n" + answer);
					socket->disconnectFromHost();
				});
			}
		});
	}

private:
	QHash<QTcpSocket *, QByteArray> m_in;
};

}   // namespace

void beats_test::acoustid_is_asked_and_its_answer_read() {
	acoustid_stand_in service;
	QVERIFY(service.listen(QHostAddress::LocalHost));
	qputenv("SNURRA_ACOUSTID_URL", QStringLiteral("http://127.0.0.1:%1/v2/lookup").arg(service.serverPort()).toLatin1());
	snurra_fingerprint print;
	print.raw = { 1, 2, 3 };
	print.base64 = "AQAA_test-print";
	print.seconds = 40;
	QNetworkAccessManager network;
	snurra_identity got;
	QString error;
	bool told = false;
	auto ask = [&] {
		told = false;
		snurra_identify(&network, print, 214, [&](const snurra_identity &identity, const QString &why) {
			got = identity;
			error = why;
			told = true;
		});
		QTRY_VERIFY_WITH_TIMEOUT(told, 10000);
	};

	qunsetenv("SNURRA_ACOUSTID_KEY");
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("acoustid/key"));
	ask();
	QVERIFY2(error.contains(QLatin1String("no AcoustID key")), qPrintable(error));
	QCOMPARE(service.requests, 0);

	qputenv("SNURRA_ACOUSTID_KEY", "test-key");
	service.answer = R"({"status":"ok","results":[
		{"id":"a","score":0.51,"recordings":[{"id":"r1","title":"Wrong One","artists":[{"name":"Nobody"}]}]},
		{"id":"b","score":0.93,"recordings":[{"id":"r2","title":"Night Drive","artists":[{"name":"Somebody"},{"name":"Someone Else"}]}]},
		{"id":"c","score":0.99}]})";
	ask();
	QVERIFY2(error.isEmpty(), qPrintable(error));
	QCOMPARE(got.title, QStringLiteral("Night Drive"));
	QCOMPARE(got.artist, QStringLiteral("Somebody, Someone Else"));
	QCOMPARE(got.recording, QStringLiteral("r2"));
	QCOMPARE(got.score, 0.93);
	const QUrlQuery sent(QString::fromUtf8(service.asked));
	QCOMPARE(sent.queryItemValue(QStringLiteral("client")), QStringLiteral("test-key"));
	QCOMPARE(sent.queryItemValue(QStringLiteral("duration")), QStringLiteral("214"));
	QCOMPARE(sent.queryItemValue(QStringLiteral("fingerprint"), QUrl::FullyDecoded), QStringLiteral("AQAA_test-print"));

	service.answer = R"({"status":"error","error":{"code":4,"message":"invalid API key"}})";
	ask();
	QCOMPARE(error, QStringLiteral("AcoustID: invalid API key"));
	QVERIFY(!got.found());

	service.answer = R"({"status":"ok","results":[]})";
	ask();
	QVERIFY(error.contains(QLatin1String("no recording")));
	qunsetenv("SNURRA_ACOUSTID_KEY");
	qunsetenv("SNURRA_ACOUSTID_URL");
}

/*
 * Identify in the library: a made tune named as yt-dlp names a download,
 * "...-FYLJdKxTxJ0.wav", chosen and identified through the stand-in for
 * AcoustID -- shown as "Night Drive [FYLJdKxTxJ0]" by its artists, the
 * file not renamed, AcoustID asked with the tune's whole 40 s; and a
 * library opened again shows it at once from what was kept, asking
 * nothing.
 */
void beats_test::the_library_identifies_a_tune_and_keeps_its_id() {
	QCOMPARE(snurra_shown_title(QStringLiteral("/m/Song-FYLJdKxTxJ0.opus"), QStringLiteral("Night Drive")), QStringLiteral("Night Drive [FYLJdKxTxJ0]"));
	QCOMPARE(snurra_shown_title(QStringLiteral("/m/Song [FYLJdKxTxJ0].mp3"), QStringLiteral("Night Drive")), QStringLiteral("Night Drive [FYLJdKxTxJ0]"));
	QCOMPARE(snurra_shown_title(QStringLiteral("/m/Song.mp3"), QStringLiteral("Night Drive")), QStringLiteral("Night Drive"));
	acoustid_stand_in service;
	QVERIFY(service.listen(QHostAddress::LocalHost));
	qputenv("SNURRA_ACOUSTID_URL", QStringLiteral("http://127.0.0.1:%1/v2/lookup").arg(service.serverPort()).toLatin1());
	qputenv("SNURRA_ACOUSTID_KEY", "test-key");
	service.answer = R"({"status":"ok","results":[{"id":"b","score":0.93,"recordings":[{"id":"r2","title":"Night Drive",
		"artists":[{"name":"Somebody"},{"name":"Someone Else"}]}]}]})";
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("night thing-FYLJdKxTxJ0.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(melody_wav(3, 40));
	}
	{
		snurra_library library(dir.path());
		QTRY_VERIFY_WITH_TIMEOUT(!library.scanning(), 5000);
		QTreeView *view = library.findChild<QTreeView *>();
		QAbstractItemModel *model = view->model();
		QTRY_COMPARE_WITH_TIMEOUT(model->rowCount(), 1, 5000);
		view->selectionModel()->select(model->index(0, 0), QItemSelectionModel::Select | QItemSelectionModel::Rows);
		QCOMPARE(library.chosen(), QStringList{ path });
		library.findChild<QPushButton *>(QStringLiteral("snurra-identify"))->click();
		QVERIFY(library.identifying());
		QTRY_VERIFY_WITH_TIMEOUT(!library.identifying(), 30000);
		QCOMPARE(model->index(0, 0).data().toString(), QStringLiteral("Night Drive [FYLJdKxTxJ0]"));
		QCOMPARE(model->index(0, 1).data().toString(), QStringLiteral("Somebody, Someone Else"));
		QCOMPARE(QUrlQuery(QString::fromUtf8(service.asked)).queryItemValue(QStringLiteral("duration")), QStringLiteral("40"));
		QVERIFY(QFileInfo::exists(path));
	}
	/* With no key anywhere, Identify asks for one and keeps it, rather
	 * than naming a setting nothing in the program sets (2026-12-13). */
	{
		qunsetenv("SNURRA_ACOUSTID_KEY");
		QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
		const QVariant had = kept.value(QStringLiteral("acoustid/key"));
		kept.remove(QStringLiteral("acoustid/key"));
		kept.sync();
		auto put_back = qScopeGuard([had] {
			QSettings again(QStringLiteral("snurra"), QStringLiteral("snurra"));
			if (had.isValid()) again.setValue(QStringLiteral("acoustid/key"), had);
			else again.remove(QStringLiteral("acoustid/key"));
		});
		snurra_library asking(dir.path());
		QTRY_VERIFY_WITH_TIMEOUT(!asking.scanning(), 5000);
		bool offered = false;
		QTimer::singleShot(300, &asking, [&offered] {
			if (QInputDialog *dialog = qobject_cast<QInputDialog *>(QApplication::activeModalWidget())) {
				offered = true;
				dialog->setTextValue(QStringLiteral(" typed-key "));
				dialog->accept();
			}
		});
		asking.identify({ path });
		QTRY_VERIFY2(offered, "no key was asked for");
		QTRY_VERIFY(asking.identifying());
		QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("acoustid/key")).toString(),
		         QStringLiteral("typed-key"));
		QTRY_VERIFY_WITH_TIMEOUT(!asking.identifying(), 30000);
		QCOMPARE(QUrlQuery(QString::fromUtf8(service.asked)).queryItemValue(QStringLiteral("client")), QStringLiteral("typed-key"));
		qputenv("SNURRA_ACOUSTID_KEY", "test-key");
	}
	const int asked = service.requests;
	snurra_library again(dir.path());
	QTRY_COMPARE_WITH_TIMEOUT(again.findChild<QTreeView *>()->model()->index(0, 0).data().toString(),
	                          QStringLiteral("Night Drive [FYLJdKxTxJ0]"), 5000);
	QCOMPARE(service.requests, asked);
	qunsetenv("SNURRA_ACOUSTID_KEY");
	qunsetenv("SNURRA_ACOUSTID_URL");
}

#ifdef CONFIG_SNURRA_LRCLIB
static QString wanted_said(const QList<snurra_lyrics_wanted> &wanted) {
	QStringList all;
	for (const snurra_lyrics_wanted &one : wanted) all << one.artist + QLatin1Char('|') + one.title;
	return all.join(QLatin1Char(';'));
}
#endif

void beats_test::who_to_ask_lrclib_for_is_read_from_tags_and_names() {
#ifdef CONFIG_SNURRA_LRCLIB
	auto of = [](const char *artist, const char *title, const char *file) {
		return wanted_said(snurra_lyrics_wanted_from(QString::fromUtf8(artist), QString::fromUtf8(title), QString::fromUtf8(file), 180));
	};
	QCOMPARE(of("Shakedown", "At Night", "05-Shakedown_-_At_Night.mp3"), QStringLiteral("Shakedown|At Night"));
	QCOMPARE(of("", "", "05-Shakedown_-_At_Night.mp3"), QStringLiteral("Shakedown|At Night"));
	/* A video: both in its title, and its channel for an artist. */
	QCOMPARE(of("DaftPunkVEVO", "Daft Punk - One More Time (Official Video)", "Daft Punk - One More Time (Official Video) [FGBhQbmPwH8].webm"),
	         QStringLiteral("Daft Punk|One More Time;DaftPunkVEVO|Daft Punk - One More Time"));
	/* A remix is another tune; who else is on it is not asked for. */
	QCOMPARE(of("Moloko feat. Somebody", "Sing It Back (Boris Dlugosch Mix) [Remastered 2009]", ""), QStringLiteral("Moloko|Sing It Back (Boris Dlugosch Mix)"));
	/* A name that begins with a number is not numbered. */
	QCOMPARE(of("", "", "2 Unlimited - No Limit.flac"), QStringLiteral("2 Unlimited|No Limit;Unlimited|No Limit"));
	QCOMPARE(of("", "", "07 Moloko - Sing It Back.flac"), QStringLiteral("Moloko|Sing It Back"));
	QCOMPARE(of("", "", "somewhere.wav"), QString());
#else
	QSKIP("built without the lyrics");
#endif
}

void beats_test::lrclibs_answer_is_the_same_recording_or_words_alone() {
#ifdef CONFIG_SNURRA_LRCLIB
	auto record = [](int id, const char *name, double seconds, const char *synced, const char *plain, bool instrumental = false) {
		return QJsonObject{ { "id", id }, { "trackName", QString::fromUtf8(name) }, { "artistName", QString::fromUtf8("Beyonc\xc3\xa9") }, { "duration", seconds }, { "instrumental", instrumental },
			                { "syncedLyrics", synced ? QJsonValue(QLatin1String(synced)) : QJsonValue() }, { "plainLyrics", plain ? QJsonValue(QLatin1String(plain)) : QJsonValue() } };
	};
	auto chosen = [](const QJsonArray &all, double seconds) {
		return snurra_lyrics_chosen(QJsonDocument(all).toJson(), { QStringLiteral("Beyonce"), QStringLiteral("Halo"), seconds });
	};
	const char *LRC = "[00:01.00]one\n[00:02.00]two";
	const QJsonObject longer = record(1, "Halo", 320, LRC, "one\ntwo"), same = record(2, "Halo (Album)", 262.4, LRC, "one\ntwo"), near = record(3, "Halo", 259, LRC, "one\ntwo");
	snurra_lyrics_found found = chosen({ longer, near, same }, 261.5);
	QCOMPARE(found.what, snurra_lyrics_found::timed);
	QCOMPARE(found.id, 2);   /* the nearest in length, not the first */
	/* None as long: the words, with no times to be wrong. */
	found = chosen({ longer }, 261.5);
	QCOMPARE(found.what, snurra_lyrics_found::words);
	QCOMPARE(found.text, QStringLiteral("one\ntwo"));
	found = chosen({ record(4, "Halo", 300, LRC, nullptr) }, 261.5);
	QCOMPARE(found.text, QStringLiteral("one\ntwo"));
	/* Its length not known, no times either. */
	QCOMPARE(chosen({ same }, 0).what, snurra_lyrics_found::words);
	/* "No words" is said of the same recording only, and gives way. */
	QCOMPARE(chosen({ record(5, "Halo", 261, nullptr, nullptr, true) }, 261.5).what, snurra_lyrics_found::instrumental);
	QCOMPARE(chosen({ record(5, "Halo", 100, nullptr, nullptr, true) }, 261.5).what, snurra_lyrics_found::nothing);
	QCOMPARE(chosen({ record(5, "Halo", 261, nullptr, nullptr, true), longer }, 261.5).what, snurra_lyrics_found::words);
	/* Another tune, whatever its length. */
	QCOMPARE(chosen({ record(6, "Hello", 261.5, LRC, "x") }, 261.5).what, snurra_lyrics_found::nothing);
	/* An hour named for it is a mix. */
	QCOMPARE(chosen({ same }, 3600).what, snurra_lyrics_found::nothing);
	for (const char *bad : { "", "{}", "[1, null, {}]", "[{\"trackName\": 5, \"duration\": \"x\"}]" })
		QCOMPARE(snurra_lyrics_chosen(bad, { QStringLiteral("a"), QStringLiteral("b"), 10 }).what, snurra_lyrics_found::nothing);
#else
	QSKIP("built without the lyrics");
#endif
}

/*
 * Lyrics against the voice (lyric_fit.h), on a stem file whose voice is a
 * tone that comes and goes as two dozen lines are sung. Right ones beside
 * the track stay; a second and more off, they are moved, the file itself
 * untouched; fetched ones of another song are shown no more, and another
 * copy offered, of a recording eight seconds longer, is taken and moved;
 * and words with no times have them from what was heard, misheard here and
 * there. Each once, until its files change.
 */
void beats_test::lyrics_are_judged_and_mended_by_the_voice() {
#ifdef CONFIG_SNURRA_STEMS
	const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
	if (ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	QTemporaryDir dir;
	const QByteArray was = qgetenv("SNURRA_CACHE");
	qputenv("SNURRA_CACHE", dir.path().toUtf8());
	auto put_back = qScopeGuard([was] { was.isNull() ? qunsetenv("SNURRA_CACHE") : qputenv("SNURRA_CACHE", was); });
	/* Lines from one to eight words, gaps of no one length. */
	std::vector<std::pair<double, int>> sung;
	uint32_t seed = 7;
	auto next = [&seed](int below) { return int((seed = seed * 1103515245u + 12345u) >> 16) % below; };
	double at = 6.3;
	while (at < 100) {
		const int words = 2 + next(7);
		sung.emplace_back(at, words);
		at += 0.32 * words + 0.9 + next(40) / 10.0 + (sung.size() % 6 == 0 ? 5 : 0);
	}
	const int lasts = int(at) + 6;
	auto said = [](size_t line, int words) {
		QStringList all;
		for (int w = 0; w < words; ++w) all << QStringLiteral("w%1x%2").arg(line).arg(w);
		return all.join(QLatin1Char(' '));
	};
	auto lrc = [&](double later, double stretched = 1) {
		QByteArray out;
		for (size_t i = 0; i < sung.size(); ++i) {
			const double from = std::max(0.0, sung[i].first * stretched + later);
			out += QStringLiteral("[%1:%2]%3\n").arg(int(from) / 60, 2, 10, QLatin1Char('0')).arg(std::fmod(from, 60), 5, 'f', 2, QLatin1Char('0')).arg(said(i, sung[i].second)).toUtf8();
		}
		return out;
	};
	const QString voice = dir.filePath(QStringLiteral("voice.wav")), track = dir.filePath(QStringLiteral("song.stem.mp4"));
	auto put = [](const QString &path, const QByteArray &bytes) {
		QDir().mkpath(QFileInfo(path).absolutePath());
		QFile file(path);
		return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
	};
	QVERIFY(put(voice, make_wav_of(lasts * 48000, [&](int i) {
		const double t = i / 48000.0;
		for (const auto &[from, words] : sung)
			if (t >= from && t < from + 0.32 * words) return int(9000 * std::sin(2 * M_PI * 300 * t));
		return 0;
	})));
	QStringList args{ QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y"), QStringLiteral("-i"), voice, QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"), QStringLiteral("sine=110:d=%1").arg(lasts) };
	for (const char *map : { "0", "1", "1", "1", "0" }) args << QStringLiteral("-map") << QLatin1String(map);
	QCOMPARE(QProcess::execute(ffmpeg, args << QStringLiteral("-c:a") << QStringLiteral("aac") << track), 0);
	QVERIFY(snurra_stem_names(track).contains(QStringLiteral("vocals")));
	auto off = [&] {   /* the most any line of what is shown is off, 99 with none */
		const snurra_lyrics shown = snurra_lyrics_of(track);
		if (shown.lines.size() != sung.size()) return 99.0;
		double most = 0;
		for (size_t i = 0; i < sung.size(); ++i) most = std::max(most, std::abs(double(shown.lines[i].start_us) / 1e6 - sung[i].first));
		return most;
	};

	const QString beside = dir.filePath(QStringLiteral("song.stem.lrc"));
	QVERIFY(put(beside, lrc(0)));
	QVERIFY(snurra_lyrics_unjudged(track));
	QVERIFY(!snurra_judge_lyrics(track));
	QCOMPARE(snurra_lyrics_judged_now(track), SNURRA_LYRICS_KEPT);
	QVERIFY(!snurra_lyrics_unjudged(track));
	QCOMPARE(snurra_lyrics_file(track), beside);

	QVERIFY(put(beside, lrc(-1.4)));
	QVERIFY(snurra_lyrics_unjudged(track));   /* another file now */
	QVERIFY(snurra_judge_lyrics(track));
	QCOMPARE(snurra_lyrics_judged_now(track), SNURRA_LYRICS_MENDED);
	QVERIFY2(off() < 0.2, qPrintable(QString::number(off())));
	QFile untouched(beside);
	QVERIFY(untouched.open(QIODevice::ReadOnly));
	QCOMPARE(untouched.readAll(), lrc(-1.4));
	/* Another song's, but put there by a person: theirs. */
	QVERIFY(put(beside, lrc(3, 0.77)));
	snurra_judge_lyrics(track);
	QCOMPARE(snurra_lyrics_file(track), beside);
	QVERIFY(QFile::remove(beside));

	QVERIFY(put(snurra_lyrics_fetched_file(track, true), lrc(3, 0.77)));
	QVERIFY(!snurra_lyrics_of(track).empty());
	QVERIFY(snurra_judge_lyrics(track));
	QCOMPARE(snurra_lyrics_judged_now(track), SNURRA_LYRICS_WRONG);
	QVERIFY(snurra_lyrics_of(track).empty() && snurra_lyrics_file(track).isEmpty());
	QVERIFY(snurra_keep_offers(track, { { 1, double(lasts), QString::fromUtf8(lrc(3, 0.8)) }, { 2, lasts + 8.0, QString::fromUtf8(lrc(7.5)) } }));
	QVERIFY(snurra_judge_lyrics(track));
	QCOMPARE(snurra_lyrics_judged_now(track), SNURRA_LYRICS_MENDED);
	QVERIFY2(off() < 0.2, qPrintable(QString::number(off())));
	snurra_forget_fetched(track);
	QVERIFY(snurra_lyrics_of(track).empty() && snurra_lyrics_offers(track).isEmpty());

	/* The words alone, and Whisper's with every fifth misheard and two
	 * lines not heard at all. */
	QByteArray words;
	snurra_lyrics heard;
	int count = 0;
	for (size_t i = 0; i < sung.size(); ++i) {
		words += said(i, sung[i].second).toUtf8() + '\n';
		if (i == 5 || i == 11) continue;
		snurra_lyric_line line;
		for (int w = 0; w < sung[i].second; ++w) {
			const int64_t start = std::llround((sung[i].first + 0.32 * w) * 1e6);
			line.words.push_back({ start, start + 300000, ++count % 5 ? QStringLiteral("w%1x%2").arg(i).arg(w) : QStringLiteral("hm") });
		}
		line.start_us = line.words.front().start_us;
		heard.lines.push_back(line);
	}
	QVERIFY(put(snurra_lyrics_fetched_file(track, false), words));
	QVERIFY(put(snurra_lyrics_kept_file(track), snurra_write_lrc(heard)));
	QVERIFY(snurra_judge_lyrics(track));
	const snurra_lyrics timed = snurra_lyrics_of(track);
	QCOMPARE(timed.lines.size(), sung.size());
	for (size_t i = 0; i < sung.size(); ++i) {
		QCOMPARE(timed.lines[i].text, said(i, sung[i].second));
		if (i != 5 && i != 11) QVERIFY2(std::abs(double(timed.lines[i].start_us) / 1e6 - sung[i].first) < 0.5, qPrintable(QString::number(i)));
	}
	/* Nothing of what was heard in them: no times made up. */
	QVERIFY(snurra_time_words({ QStringLiteral("other words"), QStringLiteral("than these") }, heard).empty());
#else
	QSKIP("built without stems");
#endif
}

/* How the lyrics of files named fit, a voice alone and an LRC file to a
 * line of $SNURRA_FIT_FILES with a tab between: not a test. */
void beats_test::the_lyrics_of_files_named_fit() {
	const QString list = qEnvironmentVariable("SNURRA_FIT_FILES");
	if (list.isEmpty()) QSKIP("no $SNURRA_FIT_FILES");
	QFile names(list);
	QVERIFY(names.open(QIODevice::ReadOnly));
	for (const QByteArray &line : names.readAll().split('\n')) {
		const QStringList two = QString::fromUtf8(line).split(QLatin1Char('\t'));
		if (two.size() < 2) continue;
		const std::unique_ptr<snurra_source> source = snurra_open_source(two[0], 22050, 0);
		const std::vector<float> voice = snurra_voice_level(*source, 22050);
		const snurra_lyric_fit fit = snurra_fit_lyrics(voice, snurra_read_lyrics(two[1])), wide = snurra_fit_lyrics(voice, snurra_read_lyrics(two[1]), 20);
		std::printf("FIT\t%s\t%.2f\t%.1f\t%.2f\t%.1f\n", qPrintable(two[1]), fit.move_s, fit.sure, wide.move_s, wide.sure);
	}
}

void beats_test::the_lyrics_button_fetches_keeps_and_says() {
#ifdef CONFIG_SNURRA_LRCLIB
	acoustid_stand_in service;
	QVERIFY(service.listen(QHostAddress::LocalHost));
	qputenv("SNURRA_LRCLIB_URL", QStringLiteral("http://127.0.0.1:%1").arg(service.serverPort()).toLatin1());
	auto after = qScopeGuard([] { qunsetenv("SNURRA_LRCLIB_URL"); });
	QTemporaryDir dir;
	for (const char *name : { "Somebody - Timed & Told.wav", "Somebody - Words.wav", "Somebody - Unknown.wav", "Somebody - Beside.wav", "nobody.wav" }) {
		QFile file(dir.filePath(QLatin1String(name)));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(melody_wav(3, 40));
	}
	{
		QFile beside(dir.filePath(QStringLiteral("Somebody - Beside.lrc")));
		QVERIFY(beside.open(QIODevice::WriteOnly));
		beside.write("[00:01.00]mine\n");
	}
	int busy = 1;
	service.answers = [&busy](const QUrl &url, int &status, QByteArray &extra) {
		status = 200;
		extra.clear();
		const QUrlQuery query(url);
		/* The first time it is busy, for a second. */
		if (busy-- > 0) {
			status = 429;
			extra = "Retry-After: 1\r\n";
			return QByteArray("{}");
		}
		/* The first is found only by the looser way of asking. */
		if (query.queryItemValue("q", QUrl::FullyDecoded) == QLatin1String("Somebody Timed & Told"))
			return QByteArray(R"([{"id":7,"trackName":"Timed & Told","artistName":"Somebody","duration":41.0,"instrumental":false,"plainLyrics":"la","syncedLyrics":"[00:01.00]la la\n[00:03.00]and la"}])");
		if (query.queryItemValue("track_name", QUrl::FullyDecoded) == QLatin1String("Words"))
			return QByteArray(R"([{"id":8,"trackName":"Words","artistName":"Somebody","duration":90.0,"instrumental":false,"plainLyrics":"row one\nrow two","syncedLyrics":"[00:01.00]row one\n[00:03.00]row two"}])");
		return QByteArray("[]");
	};
	snurra_library library(dir.path());
	library.resize(1000, 400);
	library.show();
	QTreeView *view = library.findChild<QTreeView *>();
	QTRY_COMPARE_WITH_TIMEOUT(view->model()->rowCount(), 5, 5000);
	QPushButton *button = library.findChild<QPushButton *>(QStringLiteral("snurra-fetch-lyrics"));
	QVERIFY(button);
	/* Nothing is asked of it until the button is pressed. */
	QTest::qWait(300);
	QCOMPARE(service.requests, 0);
	QSignalSpy told(&snurra_lrclib::shared(), &snurra_lrclib::told), fetched(&snurra_lrclib::shared(), &snurra_lrclib::fetched);
	auto press_for = [&](const char *name) {
		told.clear();
		fetched.clear();
		view->clearSelection();
		for (int row = 0; row < 5; ++row)
			if (view->model()->index(row, 0).data().toString().contains(QLatin1String(name)))
				view->selectionModel()->select(view->model()->index(row, 0), QItemSelectionModel::Select | QItemSelectionModel::Rows);
		const QString path = library.chosen().value(0);
		button->click();
		if (!QTest::qWaitFor([&] { return told.size() == 1; }, 15000)) return QString();
		return path;
	};
	const QString timed = press_for("Timed");
	QVERIFY(!timed.isEmpty());
	QCOMPARE(service.requests, 3);   /* busy, by field, and by its words */
	QCOMPARE(fetched.size(), 1);
	QVERIFY(service.heads.last().toLower().contains("user-agent: snurra"));
	const snurra_lyrics lyrics = snurra_lyrics_of(timed);
	QCOMPARE(lyrics.lines.size(), size_t(2));
	QCOMPARE(lyrics.lines[0].text, QStringLiteral("la la"));
	QCOMPARE(lyrics.lines[1].start_us, int64_t(3000000));
	QTRY_COMPARE(button->text(), QStringLiteral("Lyrics"));
	/* Told what is asked for and no more: no path, no length. */
	for (const QByteArray &head : std::as_const(service.heads)) {
		QVERIFY(!head.contains(dir.path().toUtf8()));
		QVERIFY(!head.contains("duration"));
	}
	/* Words of another length's recording: kept, without its times. */
	const QString words = press_for("Words");
	QVERIFY(snurra_lyrics_file(words).isEmpty() && snurra_lyrics_of(words).empty());
	QCOMPARE(snurra_words_of(words), (QStringList{ QStringLiteral("row one"), QStringLiteral("row two") }));
	/* Taken away again. */
	QVERIFY(snurra_lyrics_fetched(words));
	snurra_forget_fetched(words);
	QVERIFY(!snurra_lyrics_fetched(words) && snurra_words_of(words).isEmpty());
	/* None there; its own beside it, or nobody to ask for, not asked. */
	QVERIFY(!snurra_lyrics_fetched(press_for("Unknown")));
	QVERIFY2(told.first().at(1).toString().contains("Somebody - Unknown"), qPrintable(told.first().at(1).toString()));
	const int asked = service.requests;
	QVERIFY(!press_for("Beside").isEmpty());
	QVERIFY(told.first().at(1).toString().contains("Somebody - Beside.lrc"));
	QVERIFY(!press_for("nobody").isEmpty());
	QCOMPARE(service.requests, asked);
	/* Several, and stopped by another press. */
	QTRY_VERIFY(!snurra_lrclib::shared().going());
	service.answers = nullptr;
	service.answer = "[]";
	told.clear();
	view->selectAll();
	button->click();
	QVERIFY(snurra_lrclib::shared().going());
	QCOMPARE(button->text(), QStringLiteral("Stop"));
	/* The list's bar says how far it has got, and goes when it is over. */
	QProgressBar *bar = library.findChild<QProgressBar *>(QStringLiteral("snurra-library-loading"));
	QVERIFY(bar && !bar->isHidden());
	QCOMPARE(bar->maximum(), 5);
	QTRY_VERIFY(told.size() >= 1);
	QTRY_VERIFY(bar->value() >= 1);
	button->click();
	QVERIFY(!snurra_lrclib::shared().going());
	QCOMPARE(button->text(), QStringLiteral("Lyrics"));
	QVERIFY(bar->isHidden());
	const int then = int(told.size());
	QTest::qWait(900);
	QCOMPARE(int(told.size()), then);
	/* It cannot be reached: said, and nothing kept. */
	service.close();
	const QString none = press_for("Unknown");
	QVERIFY(!none.isEmpty() && !snurra_lyrics_fetched(none));
	QVERIFY2(told.first().at(1).toString().contains("could not be reached"), qPrintable(told.first().at(1).toString()));
#else
	QSKIP("built without the lyrics");
#endif
}

/*
 * Four on the floor with the open hat between the kicks louder, in what
 * rises over every high bin, than the kicks are: the grid stood on the
 * hats in some twenty of the holder's 55 club tracks (2026-12-17).
 */
void beats_test::a_house_beat_is_on_its_kicks_and_not_its_open_hats() {
	constexpr int RATE = 48000, BEAT = 23415;   /* 123 BPM */
	const int first = 5000, frames = 60 * RATE;
	std::vector<float> sound(size_t(2 * frames), 0.0f);
	std::mt19937 random(5);
	std::uniform_real_distribution<float> noise(-1, 1);
	float before = 0;
	for (int i = 0; i < frames; ++i) {
		const int kick = ((i - first) % BEAT + BEAT) % BEAT, hat = ((i - first - BEAT / 2) % BEAT + BEAT) % BEAT;
		const double t = double(kick) / RATE, h = double(hat) / RATE;
		const float hiss = noise(random), bright = hiss - before;   /* the highs of it */
		before = hiss;
		double v = 0.8 * std::exp(-t / 0.12) * std::sin(2 * M_PI * (50 * t + 4 * (1 - std::exp(-t / 0.03))));
		v += 0.12 * std::exp(-t / 0.02) * hiss;                      /* a clap on it, quiet */
		v += 0.35 * std::exp(-h / 0.06) * bright;
		sound[size_t(2 * i)] = sound[size_t(2 * i + 1)] = float(v);
	}
	class given : public snurra_source {
	public:
		explicit given(const std::vector<float> &sound) : m_sound(sound) {}
		int read(float *out, int wanted) override {
			const int n = int(std::min<int64_t>(wanted, length() - m_at));
			std::copy_n(m_sound.begin() + 2 * m_at, 2 * std::max(0, n), out);
			m_at += std::max(0, n);
			return std::max(0, n);
		}
		bool at_end() const override { return m_at >= length(); }
		void seek(int64_t frame) override { m_at = std::clamp<int64_t>(frame, 0, length()); }
		int64_t position() const override { return m_at; }
		int64_t length() const override { return int64_t(m_sound.size() / 2); }

	private:
		const std::vector<float> &m_sound;
		int64_t m_at = 0;
	} source(sound);
	const snurra_beat_grid grid = snurra_find_beats(source, RATE);
	QVERIFY(grid.valid());
	QVERIFY2(std::abs(grid.bpm() - 123) < 0.1, qPrintable(QString::number(grid.bpm())));
	const double off = std::remainder(grid.first - first, grid.period) / grid.period;
	QVERIFY2(std::abs(off) < 0.06, qPrintable(QStringLiteral("%1 of a beat off the kick").arg(off)));
}

/*
 * A band's tempo, from 100 to 108 and back over two minutes, is followed
 * to within 35 ms of every hit where one tempo is off by beats; a drum
 * machine's keeps the grid; and noise has no beat. The bar's first beat,
 * where the notes change and the kick is, is found. Kept, it is the same.
 */
void beats_test::a_bands_moving_beat_is_followed_where_a_grid_is_not() {
	constexpr int RATE = SNURRA_BEAT_MAP_RATE, SECONDS = 120;
	class given : public snurra_source {
	public:
		explicit given(std::vector<float> sound) : m_sound(std::move(sound)) {}
		int read(float *out, int wanted) override {
			const int n = int(std::clamp<int64_t>(length() - m_at, 0, wanted));
			std::copy_n(m_sound.begin() + 2 * m_at, 2 * n, out);
			m_at += n;
			return n;
		}
		bool at_end() const override { return m_at >= length(); }
		void seek(int64_t frame) override { m_at = std::clamp<int64_t>(frame, 0, length()); }
		int64_t position() const override { return m_at; }
		int64_t length() const override { return int64_t(m_sound.size() / 2); }

	private:
		std::vector<float> m_sound;
		int64_t m_at = 0;
	};
	/* Kick, snare, kick, snare, a chord a bar, from the second beat of one. */
	auto played = [](const std::vector<double> &beats, int first_one) {
		std::vector<float> sound(size_t(2 * SECONDS * RATE), 0.0f);
		std::mt19937 random(3);
		std::uniform_real_distribution<float> noise(-1, 1);
		const double roots[4] = { 220, 174.6, 130.8, 196 };
		for (size_t b = 0; b < beats.size(); ++b) {
			const int in_bar = int((b + 4 - size_t(first_one)) % 4), bar = int((b + 4 - size_t(first_one)) / 4);
			const int from = int(beats[b] * RATE);
			const double until = b + 1 < beats.size() ? beats[b + 1] : SECONDS;
			for (int i = from; i < std::min(int(until * RATE), SECONDS * RATE); ++i) {
				const double t = double(i - from) / RATE, root = roots[bar % 4];
				double v = 0.10 * (std::sin(2 * M_PI * root * i / RATE) + std::sin(2 * M_PI * root * 1.2599 * i / RATE) + std::sin(2 * M_PI * root * 1.4983 * i / RATE));
				v += in_bar % 2 == 0 ? 0.6 * std::exp(-t / 0.1) * std::sin(2 * M_PI * 60 * t) : 0.3 * std::exp(-t / 0.06) * noise(random);
				sound[size_t(2 * i)] = sound[size_t(2 * i + 1)] = float(v);
			}
		}
		return sound;
	};
	std::vector<double> moving, even;
	for (double at = 0.4; at < SECONDS - 0.7; at += 60 / (104 - 4 * std::cos(2 * M_PI * at / SECONDS))) moving.push_back(at);
	for (double at = 0.4; at < SECONDS - 0.7; at += 60 / 104.0) even.push_back(at);
	auto furthest = [](const snurra_beat_map &map, const std::vector<double> &beats) {
		double most = 0;
		for (size_t b = 4; b + 4 < beats.size(); ++b) {
			const double at = map.beat_of(beats[b]);
			most = std::max(most, std::abs(map.time_of(std::round(at)) - beats[b]));
		}
		return most;
	};
	{
		given source(played(moving, 1));
		const snurra_beat_map map = snurra_find_beat_map(source, snurra_beat_grid());
		QVERIFY(map.valid() && !map.steady);
		QVERIFY2(furthest(map, moving) < 0.035, qPrintable(QString::number(furthest(map, moving))));
		/* A grid at its middle tempo is told from it. */
		const snurra_beat_grid middle{ 60.0 / 104 * RATE, 0.4 * RATE, 10, RATE };
		QVERIFY(!snurra_find_beat_map(source, middle).steady);
		const int64_t one = std::llround(map.beat_of(moving[1]));
		QCOMPARE(int64_t(map.one), one % 4);
		QTemporaryDir dir;
		const QString path = dir.filePath(QStringLiteral("a.wav"));
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly) && file.write("x") == 1);
		file.close();
		snurra_cache_beat_map(path, -1, middle, map);
		snurra_beat_map back;
		QVERIFY(snurra_cached_beat_map(path, -1, middle, back));
		QCOMPARE(back.at.size(), map.at.size());
		QVERIFY(std::abs(back.at.back() - map.at.back()) < 1e-3 && back.one == map.one && back.steady == map.steady);
		QVERIFY(!snurra_cached_beat_map(path, -1, snurra_beat_grid(), back));
		/* There and back again, and on past either end. */
		for (double at : { -3.0, 0.0, 17.3, 200.0, 400.5 }) QVERIFY(std::abs(map.beat_of(map.time_of(at)) - at) < 1e-6);
	}
	{
		given source(played(even, 2));
		const snurra_beat_grid grid{ 60.0 / 104 * RATE, 0.4 * RATE, 10, RATE };
		const snurra_beat_map map = snurra_find_beat_map(source, grid);
		QVERIFY(map.steady);
		QVERIFY(furthest(map, even) < 0.001);
		QCOMPARE(map.one, 2);
	}
	{
		std::vector<float> sound(size_t(2 * 40 * RATE));
		std::mt19937 random(9);
		std::uniform_real_distribution<float> noise(-0.3f, 0.3f);
		for (float &one : sound) one = noise(random);
		given source(std::move(sound));
		QVERIFY(!snurra_find_beat_map(source, snurra_beat_grid()).valid());
	}
}

/* For a person: SNURRA_MAP_FILES names a list of files; each one's beats,
 * on a line of its own, to SNURRA_MAP_OUT. */
void beats_test::the_beats_of_files_named() {
	QFile list(qEnvironmentVariable("SNURRA_MAP_FILES")), out(qEnvironmentVariable("SNURRA_MAP_OUT"));
	if (!list.open(QIODevice::ReadOnly) || !out.open(QIODevice::WriteOnly)) QSKIP("no files named");
	for (const QByteArray &line : list.readAll().split('\n')) {
		if (line.isEmpty()) continue;
		const QString path = QString::fromUtf8(line);
		std::unique_ptr<snurra_source> whole = snurra_open_source(path, 48000, 0);
		const snurra_beat_grid grid = snurra_find_beats(*whole, 48000);
		std::unique_ptr<snurra_source> source = snurra_open_source(path, SNURRA_BEAT_MAP_RATE, 0);
		const snurra_beat_map map = snurra_find_beat_map(*source, grid);
		out.write(line + '\t' + (map.steady ? "steady" : "moving") + '\t' + QByteArray::number(map.one) + '\t' + QByteArray::number(map.sure) + '\t');
		for (double at : map.at) out.write(QByteArray::number(at, 'f', 3) + ' ');
		out.write("\n");
		out.flush();
	}
}
