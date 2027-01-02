/*
 * A deck over bytes that may still be arriving (project.md sec 1, the
 * library's centre), driven the way an output drives it -- a block
 * rendered, then which frames went out read back -- over a transport whose
 * arrived ranges the test sets. fuzzypickles' stall contract, held to the
 * sample: where the bytes stop, the deck is silent and holds its place;
 * when they come it goes on from the very next frame; a seek into what is
 * not here waits there and asks for it; and what began before any bytes
 * starts at the beginning, not where the clock had got to.
 */
#include <QDataStream>
#include <QElapsedTimer>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

#include <cmath>
#include <cstring>
#include <map>
#include <mutex>
#include <thread>
#include <vector>

#include "snurra/beats.h"
#include "snurra/clock.h"
#include "snurra/deck.h"
#include "snurra/engine.h"
#include "snurra/fx.h"
#include "snurra/peaks.h"
#include "snurra/source.h"
#include "snurra/stretch.h"
#include "snurra/tile_state.h"
#include "snurra/timeline.h"
#include "test_bytes.h"

namespace {

constexpr int RATE = 48000;
/* A cut's crossover, the deck's TAIL: 5 ms. */
constexpr size_t deck_test_tail() { return 240; }
/* An output's period: 480 frames, or $SNURRA_PERIOD_FRAMES, so the
 * decks are tried at dj-box's 128 too (project.md {#period}). From the
 * environment alone: this is read before the suite's settings are its
 * own. */
const int PERIOD = [] {
	const int asked = qEnvironmentVariableIntValue("SNURRA_PERIOD_FRAMES");
	return asked >= 16 && asked <= 4096 ? asked : 480;
}();


/* A count of blocks the tests were written in, 480-frame periods, as
 * many of PERIOD: the same stretch of time at any period. */
int blocks_of(int periods_of_480) {
	return int((int64_t(periods_of_480) * 480 + PERIOD - 1) / PERIOD);
}

/* What one rendered block sent out: which frames, when its first is
 * heard, and the samples. */
struct rendered_t {
	int64_t first = 0;
	int64_t advanced = 0;
	int64_t present = 0;
	std::vector<float> samples;
};

/* Plays `deck` a period, as an output would. Its time moves on by the
 * period exactly, as a device's does: a period of 128 frames is 2666.67
 * us, and whole microseconds added a period at a time drifted the
 * tests' clock a frame in 80 ms. The fraction is kept by the variable's
 * address -- within a microsecond whatever else it is used for. */
rendered_t render(snurra_deck &deck, int64_t &present) {
	static std::map<const int64_t *, double> fraction;
	rendered_t block;
	block.present = present;
	block.samples.assign(2 * PERIOD, 0.0f);
	deck.render_add(block.samples.data(), PERIOD, present);
	int64_t at = 0;
	deck.last_rendered(block.first, at, block.advanced);
	double &left = fraction[&present];
	const double step = double(PERIOD) * 1e6 / RATE + left;
	present += int64_t(step);
	left = step - double(int64_t(step));
	return block;
}


/* Every frame of `path`, decoded through snurra's own source. */
std::vector<float> decode_all(const QString &path) {
	std::vector<float> all;
	std::unique_ptr<snurra_source> source = snurra_open_source(path, RATE, 0);
	std::vector<float> block(2 * 4096);
	for (;;) {
		const int n = source->read(block.data(), 4096);
		if (n <= 0) break;
		all.insert(all.end(), block.begin(), block.begin() + 2 * n);
	}
	return all;
}

/* Renders until `done` says so, at most `limit` blocks, giving the reader
 * a moment between; returns what went out. */
template <typename stop_t>
std::vector<rendered_t> play(snurra_deck &deck, int64_t &present, int limit, stop_t done) {
	std::vector<rendered_t> blocks;
	for (int i = 0; i < blocks_of(limit); ++i) {
		blocks.push_back(render(deck, present));
		if (done(blocks)) break;
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	}
	return blocks;
}

/* Each block where the last left off, and what it played is the file. After
 * a seek made while sounding, the first `crossover` frames out are a cut's
 * crossover -- the old place's tail falling, the new place rising -- so
 * their samples are not the file's, and may sound while the new place
 * waits for its bytes; where each block begins is checked all the same. */
QString check_continuous(const std::vector<rendered_t> &blocks, const std::vector<float> &reference, int64_t from,
                         int64_t crossover = 0) {
	int64_t next = from;
	int64_t out = 0;   /* frames out so far */
	for (const rendered_t &block : blocks) {
		if (block.advanced == 0) {
			for (size_t i = 0; i < block.samples.size(); ++i)
				if (block.samples[i] != 0 && out + int64_t(i / 2) >= crossover)
					return QStringLiteral("sound while not moving, at frame %1").arg(block.first);
			if (block.first != next) return QStringLiteral("held at %1, not %2").arg(block.first).arg(next);
			out += int64_t(block.samples.size() / 2);
			continue;
		}
		if (block.first != next) return QStringLiteral("went on at frame %1, not %2").arg(block.first).arg(next);
		for (int64_t i = 0; i < block.advanced; ++i) {
			const size_t frame = size_t(block.first + i);
			if (2 * frame + 1 >= reference.size()) return QStringLiteral("played past the end");
			if (out + i < crossover) continue;
			if (block.samples[2 * size_t(i)] != reference[2 * frame]
			    || block.samples[2 * size_t(i) + 1] != reference[2 * frame + 1])
				return QStringLiteral("frame %1 is not the file's").arg(frame);
		}
		out += int64_t(block.samples.size() / 2);
		next = block.first + block.advanced;
	}
	return QString();
}

int64_t advanced_by(const std::vector<rendered_t> &blocks) {
	int64_t total = 0;
	for (const rendered_t &block : blocks) total += block.advanced;
	return total;
}

}

class deck_test : public QObject {
	Q_OBJECT

private slots:
	void initTestCase();
	void a_new_deck_starts_where_it_was_asked();
	void formats_data();
	void where_the_bytes_stop_the_deck_holds_and_goes_on_from_the_next_frame_data() { formats_data(); }
	void where_the_bytes_stop_the_deck_holds_and_goes_on_from_the_next_frame();
	void a_seek_into_bytes_not_here_waits_there_and_asks_for_them_data() { formats_data(); }
	void a_seek_into_bytes_not_here_waits_there_and_asks_for_them();
	void a_seek_in_bytes_all_here_lands_as_in_a_file_data() { formats_data(); }
	void a_seek_in_bytes_all_here_lands_as_in_a_file();
	void a_play_before_any_bytes_begins_at_the_beginning_data() { formats_data(); }
	void a_play_before_any_bytes_begins_at_the_beginning();
	void a_deck_started_at_a_time_sounds_its_frame_then();
	void a_deck_keeps_what_it_played_to_read_back();
	void a_hand_on_the_platter_scratches_and_lets_go();
	void a_stopped_decks_reader_rests_and_misses_nothing();
	void a_deck_keeps_a_loop_to_the_frame();
	void a_seek_just_after_a_pause_is_heard_as_nothing();
	void a_tempo_without_key_lock_reads_between_the_frames();
	void key_lock_keeps_the_pitch_as_the_tempo_moves();
	void a_stretch_changing_its_way_holds_no_frame();
	void a_tempo_asked_is_where_the_track_comes_to();
	void a_tempo_moved_keeps_what_the_track_holds();
	void the_limiter_bends_no_wave();
	void a_file_at_44100_keeps_its_top();
	void a_seconds_audio_is_made_within_its_budget();
	void the_eq_cuts_its_band_and_leaves_the_rest();
	void the_filter_sweeps_low_or_high_and_leaves_the_middle_exact();
	void the_eq_splits_into_more_bands_and_is_heard_as_drawn();
	void automation_moves_the_eq_and_filter_along_the_track_as_a_ramp();
	void automation_moves_the_lanes_strip_and_colour_along_the_track();
	void a_trim_is_there_from_the_start_and_eased_into_later();
	void a_nudge_bends_without_a_gap();
	void a_jump_while_playing_has_no_gap();
	void an_anchored_deck_keeps_step_at_its_tempo();
	void an_envelope_is_heard_on_the_tracks_own_frames();
	void an_equal_power_fade_keeps_its_quarter_circle();
	void the_waveform_shows_where_it_is_loud();
	void a_waveforms_bands_hear_low_mid_and_high();
	void the_effects_do_what_they_say();
	void the_channels_colour_knob_plays_each_colour_and_nothing_at_its_middle();
	void a_release_plays_the_effect_out_to_the_beat_line();
	void a_units_chain_plays_its_links_after_it_in_a_row();
	void a_decks_echo_rings_on_after_it_stops();
	void the_units_and_the_scenes_do_what_they_say();
	void an_effect_works_on_the_part_of_the_sound_it_is_asked_for();
	void drums_repeat_while_held_and_go_round_in_a_loop();
	void a_drum_pad_plays_a_sound_of_ones_own();
	void a_held_roll_is_slid_to_another_length();
	void a_scenes_last_knob_is_its_noise_and_its_room();
	void a_filter_stands_where_its_knob_says();
	void a_stem_turned_off_leaves_the_track_without_it();
	void a_stem_sent_to_the_effects_goes_through_them_alone();
	void a_waveform_closed_while_reading_stops_at_once();
	void a_waveform_from_bytes_fills_as_far_as_they_are_here();

private:
	snurra_deck::start_t start_for(std::shared_ptr<snurra_bytes> bytes, const QString &name) const;

	QTemporaryDir m_dir;
	bool m_ffmpeg = false;
};

void deck_test::initTestCase() {
	QVERIFY(m_dir.isValid());
	QFile wav(m_dir.filePath(QStringLiteral("deck.wav")));
	QVERIFY(wav.open(QIODevice::WriteOnly));
	wav.write(make_wav(RATE * 6));
	wav.close();
	const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
	if (ffmpeg.isEmpty()) return;
	m_ffmpeg = true;
	for (const QStringList &codec : { QStringList{ "flac", "flac" }, QStringList{ "mp3", "libmp3lame" } }) {
		QProcess encode;
		encode.start(ffmpeg, { "-nostdin", "-hide_banner", "-loglevel", "error", "-y", "-i", wav.fileName(), "-c:a",
		                       codec.at(1), m_dir.filePath(QStringLiteral("deck.") + codec.at(0)) });
		QVERIFY(encode.waitForFinished(30000) && encode.exitCode() == 0);
	}
}

void deck_test::formats_data() {
	QTest::addColumn<QString>("extension");
	QTest::newRow("wav") << QStringLiteral("wav");
	QTest::newRow("flac") << QStringLiteral("flac");
	QTest::newRow("mp3") << QStringLiteral("mp3");
}

snurra_deck::start_t deck_test::start_for(std::shared_ptr<snurra_bytes> bytes, const QString &name) const {
	snurra_deck::start_t start;
	start.source = name;
	start.bytes = std::move(bytes);
	start.rate = RATE;
	start.anchor_frame = 0;
	start.anchor_us = snurra_clock_us();
	start.playing = true;
	start.lead_us = 50000;
	return start;
}

void deck_test::a_new_deck_starts_where_it_was_asked() {
	/*
	 * A lone tile opened to play: its first frame heard is frame 0. Every
	 * playing deck was once anchored to the clock, so it skipped what
	 * passed while it opened -- the first lead's worth, 80 ms on ALSA.
	 */
	snurra_deck::start_t start = start_for(nullptr, QStringLiteral("snurra-test:ramp"));
	start.fallback_length = RATE * 10;
	snurra_deck deck(start);
	int64_t present = snurra_clock_us();
	const std::vector<rendered_t> blocks
	        = play(deck, present, 2000, [](const std::vector<rendered_t> &b) { return b.back().advanced > 0; });
	QVERIFY2(blocks.back().advanced > 0, "the deck never played");
	QCOMPARE(blocks.back().first, int64_t(0));
	QCOMPARE(double(blocks.back().samples[0]) * SNURRA_RAMP_SCALE, 0.0);
}

void deck_test::where_the_bytes_stop_the_deck_holds_and_goes_on_from_the_next_frame() {
	QFETCH(QString, extension);
	const QString path = m_dir.filePath(QStringLiteral("deck.") + extension);
	if (!QFile::exists(path)) QSKIP("no ffmpeg to make this format with");
	QFile file(path);
	QVERIFY(file.open(QIODevice::ReadOnly));
	auto bytes = std::make_shared<memory_bytes>(file.readAll());
	const std::vector<float> reference = decode_all(path);
	bytes->arrive(0, bytes->size() * 4 / 10);

	snurra_deck deck(start_for(bytes, QStringLiteral("deck.") + extension));
	int64_t present = snurra_clock_us();
	/* Until it has been still for 30 blocks: the bytes ran out. */
	std::vector<rendered_t> blocks = play(deck, present, 4000, [](const std::vector<rendered_t> &b) {
		if (b.size() < size_t(blocks_of(30))) return false;
		for (size_t i = b.size() - size_t(blocks_of(30)); i < b.size(); ++i)
			if (b[i].advanced != 0) return false;
		return advanced_by(b) > 0;
	});
	const int64_t held = blocks.back().first;
	QVERIFY2(held > 0 && 2 * size_t(held) < reference.size(),
	         qPrintable(QStringLiteral("held at frame %1 of %2").arg(held).arg(reference.size() / 2)));
	QVERIFY2(!deck.ended(), "a stall taken for the end");

	bytes->arrive(0, bytes->size());
	const int64_t before = advanced_by(blocks);
	std::vector<rendered_t> more = play(deck, present, 4000, [before](const std::vector<rendered_t> &b) {
		return advanced_by(b) > RATE * 2 || (before + advanced_by(b) > 0 && b.back().advanced == 0 && b.size() > size_t(blocks_of(1000)));
	});
	blocks.insert(blocks.end(), more.begin(), more.end());
	QVERIFY2(advanced_by(more) > RATE, "it did not go on once the bytes came");
	const QString fault = check_continuous(blocks, reference, 0);
	QVERIFY2(fault.isEmpty(), qPrintable(fault));
	qInfo("%s: held at frame %lld until the rest came, then went on from the next", qPrintable(extension),
	      (long long)held);
}

void deck_test::a_seek_into_bytes_not_here_waits_there_and_asks_for_them() {
	QFETCH(QString, extension);
	const QString path = m_dir.filePath(QStringLiteral("deck.") + extension);
	if (!QFile::exists(path)) QSKIP("no ffmpeg to make this format with");
	QFile file(path);
	QVERIFY(file.open(QIODevice::ReadOnly));
	auto bytes = std::make_shared<memory_bytes>(file.readAll());
	const std::vector<float> reference = decode_all(path);
	const int64_t here = bytes->size() / 5;
	bytes->arrive(0, here);

	snurra_deck deck(start_for(bytes, QStringLiteral("deck.") + extension));
	int64_t present = snurra_clock_us();
	play(deck, present, 2000, [](const std::vector<rendered_t> &b) { return advanced_by(b) > RATE / 4; });

	const int64_t target = int64_t(reference.size() / 2) * 7 / 10 + 13;   /* between packets */
	deck.seek(target);
	std::vector<rendered_t> waiting = play(deck, present, 200, [](const std::vector<rendered_t> &) { return false; });
	for (const rendered_t &block : waiting) {
		QCOMPARE(block.advanced, int64_t(0));
		QCOMPARE(block.first, target);
	}
	/*
	 * Asked for where it now needs bytes: the last offset told to the
	 * transport is at or past the edge of what is here. Not necessarily
	 * the target -- an exact MP3 seek reads forward from the last frame it
	 * knows (a CBR stream's byte positions are not exact), so it needs, and
	 * asks for, the bytes from that edge on.
	 */
	const std::vector<int64_t> wanted = bytes->wanted();
	const bool asked = !wanted.empty() && wanted.back() >= here;
	QStringList offsets;
	for (int64_t offset : wanted) offsets << QString::number(offset);
	qInfo("%s: here to %lld of %lld; asked for %s", qPrintable(extension), (long long)here, (long long)bytes->size(),
	      qPrintable(offsets.join(QLatin1Char(' '))));
	QVERIFY2(asked, "the reader never asked for the bytes the seek needs");

	bytes->arrive(0, bytes->size());
	std::vector<rendered_t> after
	        = play(deck, present, 4000, [](const std::vector<rendered_t> &b) { return advanced_by(b) > RATE; });
	QVERIFY2(advanced_by(after) > 0, "it did not play once the bytes came");
	const QString fault = check_continuous(after, reference, target, int64_t(deck_test_tail()));
	QVERIFY2(fault.isEmpty(), qPrintable(fault));
}

void deck_test::a_seek_in_bytes_all_here_lands_as_in_a_file() {
	/* The transport is not the timing: bytes all here seek as the file. */
	QFETCH(QString, extension);
	const QString path = m_dir.filePath(QStringLiteral("deck.") + extension);
	if (!QFile::exists(path)) QSKIP("no ffmpeg to make this format with");
	QFile file(path);
	QVERIFY(file.open(QIODevice::ReadOnly));
	auto bytes = std::make_shared<memory_bytes>(file.readAll());
	bytes->arrive(0, bytes->size());
	const std::vector<float> reference = decode_all(path);

	snurra_deck deck(start_for(bytes, QStringLiteral("deck.") + extension));
	int64_t present = snurra_clock_us();
	play(deck, present, 2000, [](const std::vector<rendered_t> &b) { return advanced_by(b) > RATE / 4; });
	const int64_t target = int64_t(reference.size() / 2) * 7 / 10 + 13;
	deck.seek(target);
	std::vector<rendered_t> after
	        = play(deck, present, 4000, [](const std::vector<rendered_t> &b) { return advanced_by(b) > RATE; });
	const QString fault = check_continuous(after, reference, target, int64_t(deck_test_tail()));
	QVERIFY2(fault.isEmpty(), qPrintable(fault));
}

void deck_test::a_play_before_any_bytes_begins_at_the_beginning() {
	QFETCH(QString, extension);
	const QString path = m_dir.filePath(QStringLiteral("deck.") + extension);
	if (!QFile::exists(path)) QSKIP("no ffmpeg to make this format with");
	QFile file(path);
	QVERIFY(file.open(QIODevice::ReadOnly));
	auto bytes = std::make_shared<memory_bytes>(file.readAll());
	const std::vector<float> reference = decode_all(path);

	snurra_deck deck(start_for(bytes, QStringLiteral("deck.") + extension));
	int64_t present = snurra_clock_us();
	std::vector<rendered_t> blocks = play(deck, present, 100, [](const std::vector<rendered_t> &) { return false; });
	QCOMPARE(advanced_by(blocks), int64_t(0));
	bytes->arrive(0, bytes->size());
	std::vector<rendered_t> more
	        = play(deck, present, 4000, [](const std::vector<rendered_t> &b) { return advanced_by(b) > RATE; });
	blocks.insert(blocks.end(), more.begin(), more.end());
	const QString fault = check_continuous(blocks, reference, 0);
	QVERIFY2(fault.isEmpty(), qPrintable(fault));
}

/*
 * A scratch's way backwards, step 1 (project.md sec 3f, c3): a deck made
 * with a second of history keeps what it played. The ramp played for two
 * seconds, read back from the newest frame to the oldest held, gives each
 * frame's own index; the second before that is gone; a seek begins the
 * history again from the new place. A deck made without history keeps
 * nothing.
 */
void deck_test::a_deck_keeps_what_it_played_to_read_back() {
	snurra_deck::start_t start = start_for(nullptr, QStringLiteral("snurra-test:ramp"));
	start.fallback_length = RATE * 10;
	start.playing = true;
	start.history_seconds = 1;
	snurra_deck deck(start);
	int64_t present = snurra_clock_us();
	play(deck, present, 2000, [](const std::vector<rendered_t> &b) { return advanced_by(b) >= 2 * RATE; });
	const int64_t end = deck.history_end();
	QVERIFY2(end >= 2 * RATE, qPrintable(QString::number(end)));
	QCOMPARE(end - deck.history_first(), int64_t(RATE));
	float left = 0, right = 0;
	for (int64_t frame = end - 1; frame >= deck.history_first(); frame -= 97) {
		QVERIFY(deck.history_frame(frame, left, right));
		QVERIFY2(qAbs(double(left) * SNURRA_RAMP_SCALE - double(frame)) < 0.5,
		         qPrintable(QStringLiteral("frame %1 read back as %2").arg(frame).arg(double(left) * SNURRA_RAMP_SCALE)));
	}
	QVERIFY(!deck.history_frame(deck.history_first() - 1, left, right));
	QVERIFY(!deck.history_frame(end, left, right));

	deck.seek(RATE * 5);
	play(deck, present, 2000, [](const std::vector<rendered_t> &b) { return advanced_by(b) >= RATE / 4; });
	QVERIFY2(deck.history_first() >= RATE * 5, qPrintable(QString::number(deck.history_first())));
	QVERIFY(!deck.history_frame(end - 1, left, right));

	snurra_deck::start_t plain = start_for(nullptr, QStringLiteral("snurra-test:ramp"));
	plain.fallback_length = RATE * 10;
	plain.playing = true;
	snurra_deck none(plain);
	int64_t later = snurra_clock_us();
	play(none, later, 200, [](const std::vector<rendered_t> &b) { return advanced_by(b) >= RATE / 4; });
	QVERIFY(!none.history_frame(none.history_end() - 1, left, right));
}

/*
 * A scratch, step 2 (project.md sec 3f, c3): the ramp played a second,
 * then a hand on the platter. Moved a quarter second back, the frames
 * heard run backwards and come to the hand; moved forward again past
 * where it began, they run forwards, through frames newly read; let go,
 * the deck plays on from where the hand left it, frame after frame, no
 * jump. Still under the hand, it is silent.
 */
/* Stopped and read ahead, a deck's reader looks ten times a second, where
 * it looked every 4 ms; and what comes then is met as before: a seek, play,
 * and a hand turning the stopped deck on past the two seconds read ahead. */
void deck_test::a_stopped_decks_reader_rests_and_misses_nothing() {
	snurra_deck::start_t start = start_for(nullptr, QStringLiteral("snurra-test:ramp"));
	start.fallback_length = RATE * 60;
	start.playing = false;
	start.history_seconds = 2;
	snurra_deck deck(start);
	int64_t present = snurra_clock_us();
	const auto some = [](size_t n) { return [n](const std::vector<rendered_t> &b) { return b.size() >= n; }; };
	play(deck, present, 400, some(size_t(blocks_of(50))));
	QTest::qWait(600);
	const int before = deck.reader_looks();
	QTest::qWait(1000);
	const int looks = deck.reader_looks() - before;
	QVERIFY2(looks >= 1 && looks <= 20, qPrintable(QStringLiteral("%1 looks in a second").arg(looks)));

	const auto value = [](const rendered_t &block) { return double(block.samples[2 * size_t(PERIOD) - 2]) / block.samples[2 * size_t(PERIOD) - 1] * SNURRA_RAMP_SCALE; };
	deck.seek(RATE * 20);
	QElapsedTimer since;
	since.start();
	while (deck.reader_looks() == before + looks && since.elapsed() < 90) QTest::qWait(1);
	deck.set_playing(true);
	const std::vector<rendered_t> on = play(deck, present, 400, [](const std::vector<rendered_t> &b) { return advanced_by(b) >= RATE / 10; });
	QVERIFY2(advanced_by(on) >= RATE / 10, "nothing played after the seek");
	QVERIFY2(qAbs(value(on.back()) - RATE * 20) < RATE, qPrintable(QString::number(value(on.back()))));

	deck.set_playing(false);
	play(deck, present, 400, some(size_t(blocks_of(50))));
	QTest::qWait(600);
	const double at = double(deck.history_end());
	deck.hold(true);
	double furthest = 0;
	for (int step = 1; step <= 60; ++step) {   /* three seconds on, in about one */
		deck.set_hand(at + step * RATE / 20.0);
		for (const rendered_t &block : play(deck, present, 400, some(2)))
			if (block.samples[2 * size_t(PERIOD) - 1] > 1e-3f) furthest = std::max(furthest, value(block));
		QTest::qWait(15);
	}
	QVERIFY2(furthest > at + 2.8 * RATE, qPrintable(QStringLiteral("turned to %1 s past where it stopped").arg((furthest - at) / RATE)));
}

void deck_test::a_hand_on_the_platter_scratches_and_lets_go() {
	snurra_deck::start_t start = start_for(nullptr, QStringLiteral("snurra-test:ramp"));
	start.fallback_length = RATE * 10;
	start.playing = true;
	start.history_seconds = 2;
	snurra_deck deck(start);
	int64_t present = snurra_clock_us();
	play(deck, present, 2000, [](const std::vector<rendered_t> &b) { return advanced_by(b) >= RATE; });
	const double at = double(deck.history_end());
	auto heard = [](const std::vector<rendered_t> &blocks) {
		std::vector<double> frames;
		for (const rendered_t &block : blocks)
			for (int i = 0; i < PERIOD; ++i)
				if (block.samples[2 * size_t(i) + 1] > 1e-3f)   /* sounding: the ramp's right is its gain */
					frames.push_back(double(block.samples[2 * size_t(i)]) / block.samples[2 * size_t(i) + 1] * SNURRA_RAMP_SCALE);
		return frames;
	};
	deck.hold(true);
	deck.set_hand(at - RATE / 4);
	const std::vector<double> back = heard(play(deck, present, 400, [](const std::vector<rendered_t> &b) { return b.size() >= size_t(blocks_of(40)); }));
	QVERIFY2(back.size() > 1000, qPrintable(QString::number(back.size())));
	QVERIFY2(back.back() < back.front() - RATE / 8, qPrintable(QStringLiteral("from %1 to %2").arg(back.front()).arg(back.back())));
	QVERIFY2(qAbs(back.back() - (at - RATE / 4)) < RATE / 50, qPrintable(QStringLiteral("at %1, the hand at %2").arg(back.back()).arg(at - RATE / 4)));
	/* Still: nothing heard. */
	const std::vector<double> still = heard(play(deck, present, 400, [](const std::vector<rendered_t> &b) { return b.size() >= size_t(blocks_of(20)); }));
	QVERIFY2(still.size() < size_t(PERIOD), qPrintable(QString::number(still.size())));
	deck.set_hand(at + RATE / 4);
	const std::vector<double> ahead = heard(play(deck, present, 400, [](const std::vector<rendered_t> &b) { return b.size() >= size_t(blocks_of(60)); }));
	QVERIFY2(ahead.back() > at + RATE / 8, qPrintable(QStringLiteral("forward to %1, from %2").arg(ahead.back()).arg(at)));
	const double left_at = ahead.back();
	deck.hold(false);
	const std::vector<rendered_t> on = play(deck, present, 400, [](const std::vector<rendered_t> &b) { return b.size() >= size_t(blocks_of(10)); });
	/* Every frame from the first sounds: the frames between the hand and
	 * the newest played come again from the history, not as a gap. */
	for (int i = 0; i < PERIOD; ++i)
		QVERIFY2(on.front().samples[2 * size_t(i) + 1] > 1e-3f, qPrintable(QStringLiteral("silent at %1 after letting go").arg(i)));
	const std::vector<double> after = heard(on);
	QVERIFY2(after.size() > 1000, qPrintable(QString::number(after.size())));
	QVERIFY2(qAbs(after.front() - left_at) < 4, qPrintable(QStringLiteral("let go at %1, on from %2").arg(left_at).arg(after.front())));
	for (size_t i = 1; i < after.size(); ++i)
		QVERIFY2(qAbs(after[i] - after[i - 1] - 1) < 0.5, qPrintable(QStringLiteral("%1 then %2").arg(after[i - 1]).arg(after[i])));

	/* Without a history there is nothing to hold it by: it plays on. */
	snurra_deck::start_t plain = start_for(nullptr, QStringLiteral("snurra-test:ramp"));
	plain.fallback_length = RATE * 10;
	plain.playing = true;
	snurra_deck none(plain);
	int64_t later = snurra_clock_us();
	none.hold(true);
	none.set_hand(0);
	QVERIFY(advanced_by(play(none, later, 200, [](const std::vector<rendered_t> &b) { return b.size() >= size_t(blocks_of(10)); })) > 0);
}

/*
 * A loop the deck keeps itself (2026-12-11, the holder: "the loop length
 * knob effect"): 750 frames, 1/32 of a beat at 120 BPM, behind where it
 * plays. Every frame heard is in it, each the one after the last or, from
 * its last, its first; halved as it plays, the same within the half; let
 * go, on frame by frame. And at a tempo moved (the stretch), still inside.
 */
void deck_test::a_deck_keeps_a_loop_to_the_frame() {
	snurra_deck::start_t start = start_for(nullptr, QStringLiteral("snurra-test:ramp"));
	start.fallback_length = RATE * 10;
	start.playing = true;
	start.history_seconds = 2;
	snurra_deck deck(start);
	int64_t present = snurra_clock_us();
	play(deck, present, 2000, [](const std::vector<rendered_t> &b) { return advanced_by(b) >= RATE; });
	auto heard = [](const std::vector<rendered_t> &blocks) {
		std::vector<int64_t> frames;
		for (const rendered_t &block : blocks)
			for (int i = 0; i < PERIOD; ++i)
				if (block.samples[2 * size_t(i) + 1] > 1e-4f)
					frames.push_back(std::llround(double(block.samples[2 * size_t(i)]) / block.samples[2 * size_t(i) + 1] * SNURRA_RAMP_SCALE));
		return frames;
	};
	/* Each frame heard as the ramp's place and level: where the turn is
	 * crossed, a place between the loop's last frames and those before its
	 * start, at a level that never dips. */
	auto heard_level = [](const std::vector<rendered_t> &blocks) {
		std::vector<std::pair<double, double>> frames;
		for (const rendered_t &block : blocks)
			for (int i = 0; i < PERIOD; ++i)
				if (block.samples[2 * size_t(i) + 1] > 1e-4f)
					frames.emplace_back(double(block.samples[2 * size_t(i)]) / block.samples[2 * size_t(i) + 1] * SNURRA_RAMP_SCALE,
					                    double(block.samples[2 * size_t(i) + 1]));
		return frames;
	};
	auto kept = [](const std::vector<std::pair<double, double>> &frames, int64_t from, int64_t to) -> QString {
		int turns = 0;
		int crossed = 0;
		const int64_t fade = std::min<int64_t>(snurra_deck::LOOP_FADE, (to - from) / 2);
		/* From the first frame heard twice in a row on its own. */
		size_t i = 1;
		while (i + 1 < frames.size()
		       && !(std::abs(frames[i].first - std::round(frames[i].first)) < 0.01 && std::abs(frames[i + 1].first - frames[i].first - 1) < 0.01))
			++i;
		int64_t expected = std::llround(frames[i].first);
		double level = frames[i].second;
		for (; i < frames.size(); ++i, ++expected) {
			if (expected >= to) {
				expected = from;
				++turns;
			}
			const double place = frames[i].first;
			if (std::abs(place - double(expected)) < 0.01) {
				if (expected < from) return QStringLiteral("frame %1 heard, outside [%2, %3)").arg(expected).arg(from).arg(to);
				if (to - expected > fade) level = frames[i].second;
				continue;
			}
			if (to - expected > fade || place >= double(expected) || place <= double(expected - (to - from)))
				return QStringLiteral("%1 heard where %2 was due").arg(place).arg(expected);
			/* Past the first turn: a loop halved as it plays turns at once,
			 * where there was no time to cross, and rises out of a dip. */
			if (turns > 0 && (frames[i].second < 0.98 * level || frames[i].second > 1.42 * level))
				return QStringLiteral("a level of %1 crossing the turn, from %2").arg(frames[i].second).arg(level);
			++crossed;
		}
		if (turns < 3) return QStringLiteral("turned %1 times").arg(turns);
		return crossed >= turns * (fade - 2) ? QString() : QStringLiteral("%1 frames crossed in %2 turns").arg(crossed).arg(turns);
	};
	const int64_t from = RATE / 2, to = RATE / 2 + 750;
	deck.set_loop(from, to);
	const auto looping = heard_level(play(deck, present, 400, [](const std::vector<rendered_t> &b) { return b.size() >= size_t(blocks_of(20)); }));
	QVERIFY2(looping.size() > 3000, qPrintable(QString::number(looping.size())));
	QString fault = kept(looping, from, to);
	QVERIFY2(fault.isEmpty(), qPrintable(fault));
	/* Halved as it plays: the first frame past the new end is its start. */
	deck.set_loop(from, from + 375);
	const auto half = heard_level(play(deck, present, 400, [](const std::vector<rendered_t> &b) { return b.size() >= size_t(blocks_of(20)); }));
	fault = kept(half, from, from + 375);
	QVERIFY2(fault.isEmpty(), qPrintable(fault));
	/* Let go: on from where it is, every frame the one after. */
	deck.set_loop(0, 0);
	const std::vector<int64_t> on = heard(play(deck, present, 400, [](const std::vector<rendered_t> &b) { return b.size() >= size_t(blocks_of(20)); }));
	QVERIFY(on.size() > 3000);
	for (size_t i = 2; i < on.size(); ++i)
		QVERIFY2(on[i] == on[i - 1] + 1, qPrintable(QStringLiteral("%1 then %2").arg(on[i - 1]).arg(on[i])));
	QVERIFY(on.back() > from + 375 + 2000);
	/* At +8 %: the stretch's frames, within the loop once it has turned. */
	deck.set_tempo(1.08f);
	const int64_t back = on.back() - RATE / 4;
	deck.set_loop(back, back + 1500);
	const std::vector<int64_t> stretched = heard(play(deck, present, 400, [](const std::vector<rendered_t> &b) { return b.size() >= size_t(blocks_of(30)); }));
	size_t inside = 0;
	for (size_t i = stretched.size() / 3; i < stretched.size(); ++i)
		if (stretched[i] >= back - snurra_deck::LOOP_FADE && stretched[i] < back + 1500 + 2) ++inside;
	QVERIFY2(inside == stretched.size() - stretched.size() / 3, qPrintable(QStringLiteral("%1 of %2 inside").arg(inside).arg(stretched.size() - stretched.size() / 3)));
}

void deck_test::a_deck_started_at_a_time_sounds_its_frame_then() {
	/*
	 * A train's next tile starts on the very frame and moment the one
	 * before it reaches its overlap. From the ramp: silent before the
	 * moment, frame 0 at it -- to half a frame -- and every frame after.
	 */
	snurra_deck::start_t start = start_for(nullptr, QStringLiteral("snurra-test:ramp"));
	start.fallback_length = RATE * 10;
	snurra_deck deck(start);
	int64_t present = snurra_clock_us();
	const int64_t at = present + 150000 + 7;   /* not on a block, nor a frame */
	deck.start_at(0, at);
	const std::vector<rendered_t> blocks
	        = play(deck, present, 2000, [](const std::vector<rendered_t> &b) { return advanced_by(b) > RATE / 2; });
	bool sounding = false;
	double expected = 0;
	for (const rendered_t &block : blocks) {
		for (int i = 0; i < PERIOD; ++i) {
			const double when = double(block.present) + i * 1e6 / RATE;
			const float gain = block.samples[2 * size_t(i) + 1];
			const double frame = double(block.samples[2 * size_t(i)]) * SNURRA_RAMP_SCALE;
			if (!sounding) {
				if (gain == 0) {
					QVERIFY2(when < double(at) + 1e6 / RATE,
					         qPrintable(QStringLiteral("silent %1 us after its moment").arg(when - double(at))));
					continue;
				}
				sounding = true;
				QVERIFY2(qAbs(when - double(at)) <= 0.5e6 / RATE,
				         qPrintable(QStringLiteral("began %1 us from its moment").arg(when - double(at))));
				QCOMPARE(frame, 0.0);
				expected = 0;
			}
			QCOMPARE(frame, expected);
			expected += 1;
		}
	}
	QVERIFY2(sounding, "it never began");
}

void deck_test::a_seek_just_after_a_pause_is_heard_as_nothing() {
	/*
	 * A stack's lanes are paused and then sought together, in less than a
	 * period (project.md sec 3b, step 4). The 5 ms slew down to silence
	 * belongs to the old position: the new one must neither sound nor move
	 * while paused, or each lane holds a different frame.
	 */
	snurra_deck::start_t start = start_for(nullptr, QStringLiteral("snurra-test:ramp"));
	start.fallback_length = RATE * 10;
	snurra_deck deck(start);
	int64_t present = snurra_clock_us();
	play(deck, present, 2000, [](const std::vector<rendered_t> &b) { return advanced_by(b) > RATE / 10; });
	deck.set_playing(false);
	deck.seek(RATE);
	const std::vector<rendered_t> blocks = play(deck, present, 50, [](const std::vector<rendered_t> &) { return false; });
	float loudest = 0;
	for (const rendered_t &block : blocks)
		for (float sample : block.samples) loudest = std::max(loudest, std::abs(sample));
	QCOMPARE(loudest, 0.0f);
	QCOMPARE(blocks.back().first, int64_t(RATE));
}

void deck_test::an_envelope_is_heard_on_the_tracks_own_frames() {
	/*
	 * An envelope (project.md sec 3b, step 5) down from 1 at frame 0 to 0
	 * at frame 48000, then up to 1 at 96000. The ramp's right channel is 1,
	 * so the capture reads the gain on each frame the left names: every
	 * one on the line, from the start and again after a seek into the
	 * middle -- the curve goes with the track, not with the clock.
	 */
	snurra_deck::start_t start = start_for(nullptr, QStringLiteral("snurra-test:ramp"));
	start.fallback_length = RATE * 10;
	snurra_deck deck(start);
	deck.set_envelope({ { 0, 1.0f }, { RATE, 0.0f }, { 2 * RATE, 1.0f } });
	auto expected = [](double frame) {
		if (frame <= RATE) return 1 - frame / RATE;
		if (frame <= 2 * RATE) return (frame - RATE) / RATE;
		return 1.0;
	};
	int64_t present = snurra_clock_us();
	double worst = 0;
	int64_t checked = 0;
	/* After the seek, the first `skip` frames out are the old place's
	 * tail crossing into the new: two places, one gain. A tail longer
	 * than a period runs into the block after, where the new place may
	 * already be sounding (at 128 frames; at 480 it ends in the first). */
	auto check = [&](const std::vector<rendered_t> &blocks, int64_t skip) {
		int64_t out = 0;
		for (const rendered_t &block : blocks)
			for (int64_t i = 0; i < PERIOD; ++i, ++out) {
				if (i >= block.advanced || out < skip) continue;
				const double gain = block.samples[size_t(2 * i + 1)];
				if (gain < 1e-3) continue;   /* the frame cannot be read back where it is silent */
				const double frame = double(block.samples[size_t(2 * i)]) / gain * SNURRA_RAMP_SCALE;
				worst = qMax(worst, qAbs(gain - expected(frame)));
				++checked;
			}
	};
	check(play(deck, present, 4000, [](const std::vector<rendered_t> &b) { return advanced_by(b) > RATE * 3 / 2; }), 0);
	deck.seek(RATE / 2);
	const std::vector<rendered_t> after
	        = play(deck, present, 4000, [](const std::vector<rendered_t> &b) { return advanced_by(b) > RATE / 4; });
	check(after, int64_t(deck_test_tail()));
	int64_t first = -1;
	for (const rendered_t &block : after)
		if (block.advanced > 0 && first < 0) first = block.first;
	qInfo("envelope: %lld frames checked, off the line by %.2g at worst", (long long)checked, worst);
	QCOMPARE(first, int64_t(RATE / 2));
	QVERIFY2(checked > RATE * 3 / 2, "too few frames were read back");
	QVERIFY2(worst < 1e-5, qPrintable(QStringLiteral("a gain off its line by %1").arg(worst)));
}

/*
 * Varispeed (project.md sec 4): on the ramp, whose left channel names its
 * frame, every frame out at tempo 1.05 is 1.05 frames on from the last --
 * a line read between frames exactly -- and a change of tempo is heard in
 * the very next period.
 */
void deck_test::a_tempo_without_key_lock_reads_between_the_frames() {
	snurra_deck::start_t start = start_for(nullptr, QStringLiteral("snurra-test:ramp"));
	start.fallback_length = RATE * 10;
	snurra_deck deck(start);
	int64_t present = snurra_clock_us();
	play(deck, present, 2000, [](const std::vector<rendered_t> &b) { return advanced_by(b) > RATE / 10; });
	deck.set_tempo(1.05f);
	std::vector<double> frames;
	auto collect = [&frames](const std::vector<rendered_t> &blocks) {
		for (const rendered_t &block : blocks)
			for (int64_t i = 0; i < block.advanced; ++i)
				frames.push_back(double(block.samples[size_t(2 * i)]) / block.samples[size_t(2 * i + 1)] * SNURRA_RAMP_SCALE);
	};
	collect(play(deck, present, 2000, [](const std::vector<rendered_t> &b) { return advanced_by(b) > RATE; }));
	const size_t at_105 = frames.size();
	deck.set_tempo(0.9f);
	collect({ render(deck, present) });
	double worst = 0;
	for (size_t i = 1; i < frames.size(); ++i) {
		const double step = i < at_105 ? 1.05 : 0.9;
		if (i == at_105) continue;   /* the change itself, between the two periods */
		worst = std::max(worst, std::abs(frames[i] - frames[i - 1] - step));
	}
	qInfo("varispeed: %zu frames out, each the tempo on from the last to %.2g", frames.size(), worst);
	QVERIFY2(frames.size() > size_t(RATE), "too few frames out");
	/* The ramp's own resolution: near frame 50000 its sample, a float about
	 * 0.003, is resolved to 2^-32, which is 0.004 of a frame. */
	QVERIFY2(worst < 5e-3, qPrintable(QStringLiteral("a step off the tempo by %1 frames").arg(worst)));
}

/* Frequency from upward zero crossings, between the first and the last. */
static double frequency(const std::vector<float> &mono) {
	int64_t first = -1;
	int64_t last = -1;
	int crossings = 0;
	for (size_t i = 1; i < mono.size(); ++i)
		if (mono[i - 1] < 0 && mono[i] >= 0) {
			const double at = double(i - 1) + mono[i - 1] / double(mono[i - 1] - mono[i]);
			if (first < 0) first = int64_t(at);
			last = int64_t(at);
			++crossings;
		}
	return crossings > 1 ? (crossings - 1) * double(RATE) / double(last - first) : 0;
}

/*
 * A DJ's EQ (the holder's simplified Traktor): a tone's level through a
 * deck, in dB against the tone's own, for each band at -24 dB. Untouched,
 * the level is the tone's; a band cut takes its own frequencies down and
 * leaves the far ones as they were.
 */
/*
 * The level match's trim (beats.h snurra_loudness_gain): set before the
 * first sound it is there from the first; set while playing it is eased
 * into at a unit of gain a second, never a step a period can hear.
 */
void deck_test::a_trim_is_there_from_the_start_and_eased_into_later() {
	snurra_deck::start_t start = start_for(nullptr, QStringLiteral("tone:1000"));
	start.fallback_length = RATE * 20;
	snurra_deck deck(start);
	const float half = std::pow(10.0f, -6.0f / 20);
	deck.set_trim(half);
	auto peak_of = [](const rendered_t &block) {
		float most = 0;
		for (int64_t i = 0; i < block.advanced; ++i) most = std::max(most, std::abs(block.samples[size_t(2 * i)]));
		return most;
	};
	int64_t present = snurra_clock_us();
	const std::vector<rendered_t> first = play(deck, present, 2000, [](const std::vector<rendered_t> &b) { return advanced_by(b) > RATE / 5; });
	float full = 0;
	for (const rendered_t &block : first) full = std::max(full, peak_of(block));
	QVERIFY2(std::abs(full - 0.2f * half) < 0.01f, qPrintable(QStringLiteral("first heard at %1, not %2").arg(full).arg(0.2f * half)));

	/* Back to 1 while playing: half a second to get there from 0.5, in
	 * small steps. */
	deck.set_trim(1);
	const std::vector<rendered_t> after = play(deck, present, 4000, [](const std::vector<rendered_t> &b) { return advanced_by(b) > RATE * 3 / 2; });
	float last = full;
	float biggest_step = 0;
	int64_t reached = -1;
	int64_t frames = 0;
	for (const rendered_t &block : after) {
		if (block.advanced < PERIOD) continue;
		const float now = peak_of(block);
		biggest_step = std::max(biggest_step, std::abs(now - last));
		if (reached < 0 && now > 0.199f) reached = frames;
		last = now;
		frames += block.advanced;
	}
	qInfo("trim eased in over %lld frames, biggest step a period %.4f", qlonglong(reached), double(biggest_step));
	QVERIFY2(reached > RATE * 2 / 5 && reached < RATE * 3 / 5, qPrintable(QStringLiteral("reached 1 after %1 frames").arg(reached)));
	QVERIFY(biggest_step < 0.01f);
}

void deck_test::the_eq_cuts_its_band_and_leaves_the_rest() {
	auto level = [this](int hz, float low, float mid, float high) {
		snurra_deck::start_t start = start_for(nullptr, QStringLiteral("tone:%1").arg(hz));
		start.fallback_length = RATE * 20;
		snurra_deck deck(start);
		deck.set_eq(low, mid, high);
		int64_t present = snurra_clock_us();
		play(deck, present, 2000, [](const std::vector<rendered_t> &b) { return advanced_by(b) > RATE / 5; });
		const std::vector<rendered_t> blocks = play(deck, present, 4000, [](const std::vector<rendered_t> &b) { return advanced_by(b) > RATE / 2; });
		double sum = 0;
		int64_t n = 0;
		for (const rendered_t &block : blocks)
			for (int64_t i = 0; i < block.advanced; ++i, ++n) sum += double(block.samples[size_t(2 * i)]) * block.samples[size_t(2 * i)];
		return 10 * std::log10(sum / double(n) / (0.2 * 0.2 / 2));
	};
	for (int hz : { 60, 1000, 8000 }) {
		const double flat = level(hz, 0, 0, 0);
		QVERIFY2(std::abs(flat) < 0.1, qPrintable(QStringLiteral("%1 Hz untouched at %2 dB").arg(hz).arg(flat)));
	}
	const double low_cut_low = level(60, -24, 0, 0);
	const double low_cut_high = level(8000, -24, 0, 0);
	const double high_cut_high = level(8000, 0, 0, -24);
	const double high_cut_low = level(60, 0, 0, -24);
	const double mid_cut_mid = level(1000, 0, -24, 0);
	qInfo("low cut: 60 Hz %.1f dB, 8 kHz %.1f dB; high cut: 8 kHz %.1f dB, 60 Hz %.1f dB; mid cut: 1 kHz %.1f dB",
	      low_cut_low, low_cut_high, high_cut_high, high_cut_low, mid_cut_mid);
	QVERIFY(low_cut_low < -18);
	QVERIFY(std::abs(low_cut_high) < 1);
	QVERIFY(high_cut_high < -18);
	QVERIFY(std::abs(high_cut_low) < 1);
	QVERIFY(std::abs(mid_cut_mid + 24) < 1);

	/* Killed, as an isolator's band: none of it, the far ones as they
	 * were; and in at all but at unity, the bands add back flat, at the
	 * crossovers themselves too. */
	const float K = SNURRA_EQ_KILL;
	const double low_kill_low = level(60, K, 0, 0);
	const double low_kill_high = level(8000, K, 0, 0);
	const double mid_kill_mid = level(1000, 0, K, 0);
	const double mid_kill_low = level(60, 0, K, 0);
	const double high_kill_high = level(8000, 0, 0, K);
	const double high_kill_low = level(60, 0, 0, K);
	qInfo("killed: low 60 Hz %.1f dB (8 kHz %.1f), mid 1 kHz %.1f dB (60 Hz %.1f), high 8 kHz %.1f dB (60 Hz %.1f)",
	      low_kill_low, low_kill_high, mid_kill_mid, mid_kill_low, high_kill_high, high_kill_low);
	QVERIFY(low_kill_low < -60);
	QVERIFY(std::abs(low_kill_high) < 0.2);
	QVERIFY(mid_kill_mid < -60);
	QVERIFY(std::abs(mid_kill_low) < 0.2);
	QVERIFY(high_kill_high < -40);
	QVERIFY(std::abs(high_kill_low) < 0.2);
	for (int hz : { 150, 250, 500, 1000, 4000 }) {
		const double in = level(hz, 0, 0, -0.001f);
		qInfo("%d Hz through the bands at unity: %.3f dB", hz, in);
		QVERIFY2(std::abs(in) < 0.01, qPrintable(QStringLiteral("%1 Hz through the bands at unity at %2 dB").arg(hz).arg(in)));
	}
}

/*
 * A DJ mixer's filter (snurra_deck::set_filter): left of the middle a low
 * pass, right a high pass, second-order Butterworth -- a tone at the
 * corner 3 dB down, an octave past it some 12 dB, one far on the passed
 * side untouched; the middle's dead zone leaves the deck bit for bit as
 * with no filter; and turned across the middle while playing, it never
 * steps more than a period's ramp would.
 */
void deck_test::the_filter_sweeps_low_or_high_and_leaves_the_middle_exact() {
	auto level = [this](int hz, float position) {
		snurra_deck::start_t start = start_for(nullptr, QStringLiteral("tone:%1").arg(hz));
		start.fallback_length = RATE * 20;
		snurra_deck deck(start);
		deck.set_filter(position);
		int64_t present = snurra_clock_us();
		play(deck, present, 2000, [](const std::vector<rendered_t> &b) { return advanced_by(b) > RATE / 5; });
		const std::vector<rendered_t> blocks = play(deck, present, 4000, [](const std::vector<rendered_t> &b) { return advanced_by(b) > RATE / 2; });
		double sum = 0;
		int64_t n = 0;
		for (const rendered_t &block : blocks)
			for (int64_t i = 0; i < block.advanced; ++i, ++n) sum += double(block.samples[size_t(2 * i)]) * block.samples[size_t(2 * i)];
		return 10 * std::log10(sum / double(n) / (0.2 * 0.2 / 2));
	};
	/* A knob's position for a corner, by the deck's own sweep. */
	auto position_for = [](double hz, bool high) {
		float lo = high ? 0.02f : -1.0f, hi = high ? 1.0f : -0.02f;
		for (int i = 0; i < 60; ++i) {
			const float mid = (lo + hi) / 2;
			const bool past = high ? snurra_deck::filter_corner(mid) > hz : snurra_deck::filter_corner(mid) < hz;
			(past == high ? hi : lo) = mid;
		}
		return (lo + hi) / 2;
	};
	QCOMPARE(snurra_deck::filter_corner(0.01f), 0.0);
	QVERIFY(std::abs(snurra_deck::filter_corner(-1) - 80) < 0.01);
	QVERIFY(std::abs(snurra_deck::filter_corner(1) - 8000) < 0.01);
	const float low_1k = position_for(1000, false), high_1k = position_for(1000, true);
	const double low_at = level(1000, low_1k), low_octave = level(2000, low_1k), low_passed = level(100, low_1k);
	const double high_at = level(1000, high_1k), high_octave = level(500, high_1k), high_passed = level(8000, high_1k);
	qInfo("low pass at 1 kHz: 1 kHz %.2f dB, 2 kHz %.1f dB, 100 Hz %.2f dB; high pass at 1 kHz: 1 kHz %.2f dB, 500 Hz %.1f dB, 8 kHz %.2f dB",
	      low_at, low_octave, low_passed, high_at, high_octave, high_passed);
	QVERIFY(std::abs(low_at + 3.01) < 0.3);
	QVERIFY(std::abs(low_octave + 12.3) < 1);
	QVERIFY(std::abs(low_passed) < 0.1);
	QVERIFY(std::abs(high_at + 3.01) < 0.3);
	QVERIFY(std::abs(high_octave + 12.3) < 1);
	QVERIFY(std::abs(high_passed) < 0.1);

	/* The dead zone: the very samples a deck with no filter gives. */
	auto samples = [this](float position) {
		snurra_deck::start_t start = start_for(nullptr, QStringLiteral("tone:440"));
		start.fallback_length = RATE * 20;
		snurra_deck deck(start);
		deck.set_filter(position);
		int64_t present = snurra_clock_us();
		std::vector<float> all;
		for (const rendered_t &block : play(deck, present, 2000, [](const std::vector<rendered_t> &b) { return advanced_by(b) > RATE / 4; }))
			all.insert(all.end(), block.samples.begin(), block.samples.begin() + 2 * block.advanced);
		return all;
	};
	const std::vector<float> none = samples(0), dead = samples(0.015f);
	QCOMPARE(dead.size(), none.size());
	QVERIFY(dead == none);

	/* Turned across the middle while playing: from a low pass at 200 Hz
	 * to a high pass at 2 kHz on a tone near 1 kHz, every frame's step
	 * small. Not 1 kHz itself, whose cycles fill a period exactly, so a
	 * switch at a period's start would always meet a zero crossing. */
	snurra_deck::start_t start = start_for(nullptr, QStringLiteral("tone:1030"));
	start.fallback_length = RATE * 20;
	snurra_deck deck(start);
	deck.set_filter(position_for(200, false));
	int64_t present = snurra_clock_us();
	std::vector<float> heard;
	auto take = [&](int64_t frames) {
		for (const rendered_t &block : play(deck, present, 2000, [frames](const std::vector<rendered_t> &b) { return advanced_by(b) > frames; }))
			for (int64_t i = 0; i < block.advanced; ++i) heard.push_back(block.samples[size_t(2 * i)]);
	};
	take(RATE / 5);
	deck.set_filter(position_for(2000, true));
	take(RATE / 5);
	float biggest = 0;
	for (size_t i = 1; i < heard.size(); ++i) biggest = std::max(biggest, std::abs(heard[i] - heard[i - 1]));
	/* The tone at 0.2 moves at most 2 pi 1030 / 48000 0.2 a frame. */
	const float tone_step = float(2 * M_PI * 1030 / RATE * 0.2);
	qInfo("across the middle: biggest step a frame %.4f, the tone's own %.4f", double(biggest), double(tone_step));
	QVERIFY(biggest < tone_step * 1.5f);
}

/*
 * Automation along the lane (project.md sec 3b, "Automation"): a low
 * part's curve from 0 dB at 1 s to -24 dB at 2 s takes a 60 Hz tone down
 * over that second and holds it there, every tenth no louder than the one
 * before, and every frame's step no larger than the tone's own -- a ramp,
 * not steps; a filter's curve from the middle to a high pass at 2 kHz
 * takes a 1 kHz tone down some 12 dB the same way; and a render of a set
 * (snurra_open_timeline) hears the low curve as the deck does.
 */
void deck_test::automation_moves_the_eq_and_filter_along_the_track_as_a_ramp() {
	auto tenths = [this](snurra_deck &deck, std::vector<float> &heard) {
		int64_t present = snurra_clock_us();
		for (const rendered_t &block : play(deck, present, 8000, [](const std::vector<rendered_t> &b) { return advanced_by(b) > RATE * 3; }))
			for (int64_t i = 0; i < block.advanced; ++i) heard.push_back(block.samples[size_t(2 * i)]);
		std::vector<double> db;
		for (size_t from = 0; from + RATE / 10 <= heard.size(); from += RATE / 10) {
			double sum = 0;
			for (size_t i = from; i < from + RATE / 10; ++i) sum += double(heard[i]) * heard[i];
			db.push_back(10 * std::log10(std::max(1e-12, sum / (RATE / 10) / (0.2 * 0.2 / 2))));
		}
		return db;
	};
	auto biggest_step = [](const std::vector<float> &heard) {
		float most = 0;
		for (size_t i = 1; i < heard.size(); ++i) most = std::max(most, std::abs(heard[i] - heard[i - 1]));
		return most;
	};
	{
		snurra_deck::start_t start = start_for(nullptr, QStringLiteral("tone:60"));
		start.fallback_length = RATE * 20;
		snurra_deck deck(start);
		deck.set_automation(snurra_deck::AUTO_LOW, { { RATE, 0.0f }, { 2 * RATE, -24.0f } });
		std::vector<float> heard;
		const std::vector<double> db = tenths(deck, heard);
		QVERIFY(db.size() >= 28);
		qInfo("a low curve: %.1f dB at 0.5 s, %.1f at 1.5 s, %.1f at 2.5 s", db[5], db[15], db[25]);
		QVERIFY2(std::abs(db[5]) < 0.5, qPrintable(QString::number(db[5])));
		QVERIFY2(db[15] < -6 && db[15] > -18, qPrintable(QString::number(db[15])));
		QVERIFY2(db[25] < -20, qPrintable(QString::number(db[25])));
		for (size_t i = 11; i < 20; ++i) QVERIFY2(db[i] <= db[i - 1] + 0.3, qPrintable(QStringLiteral("tenth %1 at %2 dB after %3").arg(i).arg(db[i]).arg(db[i - 1])));
		const float tone_step = float(2 * M_PI * 60 / RATE * 0.2);
		qInfo("biggest step a frame %.5f, the tone's own %.5f", double(biggest_step(heard)), double(tone_step));
		QVERIFY(biggest_step(heard) < tone_step * 1.5f);
	}
	{
		auto position_for = [](double hz) {
			float lo = 0.02f, hi = 1.0f;
			for (int i = 0; i < 60; ++i) {
				const float mid = (lo + hi) / 2;
				(snurra_deck::filter_corner(mid) > hz ? hi : lo) = mid;
			}
			return (lo + hi) / 2;
		};
		snurra_deck::start_t start = start_for(nullptr, QStringLiteral("tone:1030"));
		start.fallback_length = RATE * 20;
		snurra_deck deck(start);
		deck.set_automation(snurra_deck::AUTO_FILTER, { { RATE, 0.0f }, { 2 * RATE, position_for(2000) } });
		std::vector<float> heard;
		const std::vector<double> db = tenths(deck, heard);
		qInfo("a filter curve: %.1f dB at 0.5 s, %.1f at 2.5 s", db[5], db[25]);
		QVERIFY(std::abs(db[5]) < 0.2);
		QVERIFY2(db[25] < -9 && db[25] > -15, qPrintable(QString::number(db[25])));
		const float tone_step = float(2 * M_PI * 1030 / RATE * 0.2);
		qInfo("biggest step a frame %.4f, the tone's own %.4f", double(biggest_step(heard)), double(tone_step));
		QVERIFY(biggest_step(heard) < tone_step * 1.5f);
	}
	{
		snurra_tile_state state;
		state.source = QStringLiteral("tone:60");
		state.duration_us = 3000000;
		state.automation[SNURRA_AUTO_LOW] = { { 1000000, 0.0f }, { 2000000, -24.0f } };
		std::unique_ptr<snurra_source> timeline = snurra_open_timeline({ state }, RATE);
		std::vector<float> heard(size_t(2 * RATE * 3));
		QVERIFY(timeline->read(heard.data(), RATE * 3) > RATE * 2);
		auto db_at = [&](double s) {
			double sum = 0;
			const int from = int(s * RATE);
			for (int i = from; i < from + RATE / 10; ++i) sum += double(heard[size_t(2 * i)]) * heard[size_t(2 * i)];
			return 10 * std::log10(std::max(1e-12, sum / (RATE / 10) / (0.2 * 0.2 / 2)));
		};
		qInfo("rendered: %.1f dB at 0.5 s, %.1f at 2.5 s", db_at(0.5), db_at(2.5));
		QVERIFY(std::abs(db_at(0.5)) < 0.5);
		QVERIFY2(db_at(2.5) < -20, qPrintable(QString::number(db_at(2.5))));
	}
}

/*
 * The lane's strip and the knob's colour automated (project.md sec 3b,
 * "Automation", the register's (1) of 2026-12-28): a lane level's curve
 * from the whole at 1 s to a quarter at 2 s takes a tone down 12 dB over
 * that second, every tenth no louder than the one before and no frame's
 * step larger than the tone's own; a pan's curve to the left takes the
 * right side away and leaves the left; a mute's points at 1 s and 2 s
 * silence that second and no other, slewed in and out without a click; a
 * render of a set hears the level and the mute as the deck does; and a
 * colour's curve plays the knob's colour effect once it leaves the middle.
 */
void deck_test::automation_moves_the_lanes_strip_and_colour_along_the_track() {
	auto take = [this](snurra_deck &deck, std::vector<float> &left, std::vector<float> &right) {
		int64_t present = snurra_clock_us();
		for (const rendered_t &block : play(deck, present, 8000, [](const std::vector<rendered_t> &b) { return advanced_by(b) > RATE * 3; }))
			for (int64_t i = 0; i < block.advanced; ++i) {
				left.push_back(block.samples[size_t(2 * i)]);
				right.push_back(block.samples[size_t(2 * i + 1)]);
			}
	};
	/* A tenth of a second's level from `s` on, in dB of the tone's own. */
	auto db_at = [](const std::vector<float> &heard, double s) {
		double sum = 0;
		const size_t from = size_t(s * RATE);
		for (size_t i = from; i < from + RATE / 10 && i < heard.size(); ++i) sum += double(heard[i]) * heard[i];
		return 10 * std::log10(std::max(1e-12, sum / (RATE / 10) / (0.2 * 0.2 / 2)));
	};
	auto biggest_step = [](const std::vector<float> &heard) {
		float most = 0;
		for (size_t i = 1; i < heard.size(); ++i) most = std::max(most, std::abs(heard[i] - heard[i - 1]));
		return most;
	};
	const float tone_step = float(2 * M_PI * 60 / RATE * 0.2);
	auto tone = [this] {
		snurra_deck::start_t start = start_for(nullptr, QStringLiteral("tone:60"));
		start.fallback_length = RATE * 20;
		return start;
	};
	{
		snurra_deck deck(tone());
		deck.set_automation(snurra_deck::AUTO_LANE_LEVEL, { { RATE, 1.0f }, { 2 * RATE, 0.25f } });
		std::vector<float> left, right;
		take(deck, left, right);
		QVERIFY(left.size() >= size_t(RATE * 3));
		qInfo("a lane level's curve: %.1f dB at 0.5 s, %.1f at 1.45 s, %.1f at 2.5 s", db_at(left, 0.5), db_at(left, 1.45), db_at(left, 2.5));
		QVERIFY2(std::abs(db_at(left, 0.5)) < 0.3, qPrintable(QString::number(db_at(left, 0.5))));
		QVERIFY2(db_at(left, 1.45) < -2 && db_at(left, 1.45) > -10, qPrintable(QString::number(db_at(left, 1.45))));
		QVERIFY2(std::abs(db_at(left, 2.5) + 12.04) < 0.5, qPrintable(QString::number(db_at(left, 2.5))));
		for (double s = 1.1; s < 1.95; s += 0.1) QVERIFY2(db_at(left, s) <= db_at(left, s - 0.1) + 0.1, qPrintable(QStringLiteral("%1 s").arg(s)));
		qInfo("biggest step a frame %.5f, the tone's own %.5f", double(biggest_step(left)), double(tone_step));
		QVERIFY(biggest_step(left) < tone_step * 1.5f);
	}
	{
		snurra_deck deck(tone());
		deck.set_automation(snurra_deck::AUTO_PAN, { { RATE, 0.0f }, { 2 * RATE, -1.0f } });
		std::vector<float> left, right;
		take(deck, left, right);
		qInfo("a pan's curve: right %.1f dB at 0.5 s, %.1f at 2.5 s; left %.1f at 2.5 s", db_at(right, 0.5), db_at(right, 2.5), db_at(left, 2.5));
		QVERIFY(std::abs(db_at(right, 0.5)) < 0.3);
		QVERIFY2(db_at(right, 2.5) < -60, qPrintable(QString::number(db_at(right, 2.5))));
		QVERIFY(std::abs(db_at(left, 2.5)) < 0.3);
		QVERIFY(biggest_step(right) < tone_step * 1.5f);
	}
	{
		snurra_deck deck(tone());
		deck.set_automation(snurra_deck::AUTO_MUTE, { { RATE, 1.0f }, { 2 * RATE, 0.0f } });
		std::vector<float> left, right;
		take(deck, left, right);
		qInfo("a mute's curve: %.1f dB at 0.5 s, %.1f at 1.45 s, %.1f at 2.5 s", db_at(left, 0.5), db_at(left, 1.45), db_at(left, 2.5));
		QVERIFY(std::abs(db_at(left, 0.5)) < 0.3);
		QVERIFY2(db_at(left, 1.45) < -90, qPrintable(QString::number(db_at(left, 1.45))));
		QVERIFY(std::abs(db_at(left, 2.5)) < 0.3);
		/* Slewed: 5 ms down and up, no frame's step past the tone's own and
		 * the slew's together. */
		const float slew = 0.2f / (0.005f * float(RATE));
		qInfo("biggest step a frame %.5f, the tone's and the slew's %.5f", double(biggest_step(left)), double(tone_step + slew));
		QVERIFY(biggest_step(left) < (tone_step + slew) * 1.2f);
	}
	{
		snurra_tile_state state;
		state.source = QStringLiteral("tone:60");
		state.duration_us = 3000000;
		state.automation[SNURRA_AUTO_LANE_LEVEL] = { { 0, 0.5f } };
		state.automation[SNURRA_AUTO_MUTE] = { { 1000000, 1.0f }, { 2000000, 0.0f } };
		std::unique_ptr<snurra_source> timeline = snurra_open_timeline({ state }, RATE);
		std::vector<float> heard(size_t(2 * RATE * 3));
		QVERIFY(timeline->read(heard.data(), RATE * 3) > RATE * 2);
		std::vector<float> left;
		for (size_t i = 0; i < heard.size(); i += 2) left.push_back(heard[i]);
		qInfo("rendered: %.1f dB at 0.5 s, %.1f at 1.45 s, %.1f at 2.5 s", db_at(left, 0.5), db_at(left, 1.45), db_at(left, 2.5));
		QVERIFY2(std::abs(db_at(left, 0.5) + 6.02) < 0.5, qPrintable(QString::number(db_at(left, 0.5))));
		QVERIFY2(db_at(left, 1.45) < -90, qPrintable(QString::number(db_at(left, 1.45))));
		QVERIFY(std::abs(db_at(left, 2.5) + 6.02) < 0.5);
	}
#ifdef CONFIG_SNURRA_FX
	{
		/* The knob at the middle under a colour, its curve rising past
		 * the middle at 1 s: the colour's unit off before, played after. */
		snurra_deck deck(tone());
		snurra_fx &unit = deck.fx(snurra_deck::COLOUR_UNIT);
		deck.set_colour_knob(1 /* space */, 0.0f);
		deck.set_automation(snurra_deck::AUTO_COLOUR, { { RATE, 0.0f }, { RATE + RATE / 10, 0.8f } });
		int64_t present = snurra_clock_us();
		play(deck, present, 4000, [](const std::vector<rendered_t> &b) { return advanced_by(b) > RATE / 2; });
		QVERIFY(!unit.on());
		play(deck, present, 4000, [](const std::vector<rendered_t> &b) { return advanced_by(b) > RATE; });
		qInfo("a colour's curve: the unit %s, kind %d", unit.on() ? "on" : "off", int(unit.kind()));
		QVERIFY(unit.on());
		QCOMPARE(unit.kind(), snurra_fx::reverb_up);
	}
	{
		/* Rendered: pitch, its curve rising to the knob's end at 1 s, a
		 * 440 Hz tone an octave up from there; the sound as it was before.
		 * And a knob standing there is the colour, not the filter, which
		 * took a 60 Hz tone away. */
		auto crossings = [](const std::vector<float> &heard, double s) {
			int n = 0;
			for (size_t i = size_t(s * RATE); i < size_t((s + 0.5) * RATE); ++i) n += heard[2 * i] <= 0 && heard[2 * i + 2] > 0;
			return 2.0 * n;
		};
		snurra_tile_state state;
		state.source = QStringLiteral("tone:440");
		state.duration_us = 3000000;
		state.automation[SNURRA_AUTO_COLOUR] = { { 1000000, 0.0f }, { 1100000, 1.0f } };
		auto read = [](const snurra_tile_state &of, const snurra_desk &desk) {
			std::unique_ptr<snurra_source> timeline = snurra_open_timeline({ of }, RATE, desk);
			std::vector<float> heard(size_t(2 * RATE * 3)), some(2 * 4096);
			for (size_t at = 0; at < heard.size();) {
				const int n = timeline->read(some.data(), int(std::min<size_t>(4096, (heard.size() - at) / 2)));
				if (n <= 0) break;
				std::copy(some.begin(), some.begin() + 2 * n, heard.begin() + long(at));
				at += size_t(2 * n);
			}
			return heard;
		};
		snurra_desk desk;
		desk.colour = snurra_fx::colour_pitch;
		const std::vector<float> curved = read(state, desk);
		qInfo("a colour's curve rendered: %.0f Hz at 0.3 s, %.0f at 2 s", crossings(curved, 0.3), crossings(curved, 2));
		QVERIFY(std::abs(crossings(curved, 0.3) - 440) < 5);
		QVERIFY(std::abs(crossings(curved, 2) - 880) < 20);
		const std::vector<float> filtered = read(state, {});
		QVERIFY(std::abs(crossings(filtered, 2) - 440) < 5);
		snurra_tile_state low;
		low.source = QStringLiteral("tone:60");
		low.duration_us = 3000000;
		snurra_desk turned;
		turned.colour = snurra_fx::colour_space;
		turned.tracks.resize(1);
		turned.tracks[0].filter = 0.5f;
		const std::vector<float> roomy = read(low, turned);
		double sum = 0;
		for (size_t i = 2 * RATE; i < 4 * RATE; i += 2) sum += double(roomy[i]) * roomy[i];
		const double db = 10 * std::log10(std::max(1e-12, sum / RATE / (0.2 * 0.2 / 2)));
		qInfo("a knob at a half under space, rendered: %.1f dB of 60 Hz", db);
		QVERIFY(std::abs(db) < 6);
	}
#endif
}

/*
 * The EQ split further (project.md sec 4, The EQ): twelve bands at unity
 * add back flat, at their crossovers too; five bands' sub band, below
 * 125 Hz, killed takes 60 Hz and leaves 400 Hz; a layout changed while
 * playing is heard; and what a tone measures through seven bands set
 * unevenly is what the isolator's response says -- the line the EQ is
 * drawn as is the sound.
 */
void deck_test::the_eq_splits_into_more_bands_and_is_heard_as_drawn() {
	auto level = [this](int hz, const snurra_eq &eq, const snurra_eq *then = nullptr) {
		snurra_deck::start_t start = start_for(nullptr, QStringLiteral("tone:%1").arg(hz));
		start.fallback_length = RATE * 20;
		snurra_deck deck(start);
		deck.set_eq(eq);
		int64_t present = snurra_clock_us();
		play(deck, present, 2000, [](const std::vector<rendered_t> &b) { return advanced_by(b) > RATE / 5; });
		if (then) {
			deck.set_eq(*then);
			play(deck, present, 2000, [](const std::vector<rendered_t> &b) { return advanced_by(b) > RATE / 5; });
		}
		const std::vector<rendered_t> blocks = play(deck, present, 4000, [](const std::vector<rendered_t> &b) { return advanced_by(b) > RATE / 2; });
		std::vector<double> mono;
		for (const rendered_t &block : blocks)
			for (int64_t i = 0; i < block.advanced; ++i) mono.push_back(block.samples[size_t(2 * i)]);
		/* Over whole cycles: at 40 Hz half a second is twenty, and a
		 * part of one more moved the level by 0.02 dB. */
		const size_t n = size_t(std::floor(double(mono.size()) * hz / RATE) * RATE / hz);
		double sum = 0;
		for (size_t i = 0; i < n; ++i) sum += mono[i] * mono[i];
		return 10 * std::log10(sum / double(n) / (0.2 * 0.2 / 2));
	};
	snurra_eq twelve;
	twelve.set_layout(snurra_eq::TWELVE);
	QCOMPARE(twelve.bands(), 12);
	twelve.db[11] = -0.001f;   /* in, at unity */
	for (int hz : { 40, 64, 250, 700, 2000, 6000, 12000 }) {
		const double in = level(hz, twelve);
		qInfo("%d Hz through twelve bands at unity: %.3f dB", hz, in);
		QVERIFY2(std::abs(in) < 0.01, qPrintable(QStringLiteral("%1 Hz at %2 dB").arg(hz).arg(in)));
	}

	snurra_eq five;
	five.set_layout(snurra_eq::FIVE);
	QCOMPARE(five.bands(), 5);
	five.set_band(0, SNURRA_EQ_KILL);
	const double sub_60 = level(60, five), sub_400 = level(400, five);
	qInfo("five bands, the sub killed: 60 Hz %.1f dB, 400 Hz %.2f dB", sub_60, sub_400);
	QVERIFY(sub_60 < -40);
	QVERIFY(std::abs(sub_400) < 0.2);

	/* Three bands with the mid killed, then five with only the sub: 1
	 * kHz, killed at first, comes back as the new layout is heard. */
	snurra_eq three;
	three.set_band(1, SNURRA_EQ_KILL);
	const double before = level(1000, three), after = level(1000, three, &five);
	qInfo("1 kHz: the mid killed %.1f dB, then the sub alone %.2f dB", before, after);
	QVERIFY(before < -40);
	QVERIFY(std::abs(after) < 1);

	snurra_eq seven;
	seven.set_layout(snurra_eq::SEVEN);
	const float set[7] = { 3, -8, 0, -14, 5, -4, 2 };
	for (int band = 0; band < 7; ++band) seven.set_band(band, set[band]);
	snurra_isolator drawn;
	drawn.make(RATE, seven.splits);
	float gain[SNURRA_EQ_BANDS];
	drawn.gains(seven, gain);
	for (int hz : { 45, 90, 180, 600, 2500, 6000, 10000 }) {
		const double heard = level(hz, seven), said = 20 * std::log10(drawn.response(hz, RATE, gain));
		qInfo("%d Hz through seven bands: heard %.2f dB, drawn %.2f dB", hz, heard, said);
		QVERIFY2(std::abs(heard - said) < 0.1, qPrintable(QStringLiteral("%1 Hz heard %2, drawn %3").arg(hz).arg(heard).arg(said)));
	}
}

/*
 * Key lock (project.md sec 4): a 440 Hz tone at tempo 1.2 stays 440 Hz --
 * varispeed, the control, makes it 528 -- while the track goes 1.2 times as
 * fast, and its level holds through every join of segments: no dip, no
 * doubling.
 */
/*
 * The stretch switched from WSOLA to reading between the frames partway
 * through a segment -- key lock let go at a tempo, a key shift put back
 * -- goes on from where the sound is. Over a ramp, every frame out is
 * further along than the one before; no frame is held while the reading
 * catches up with what had been dropped.
 */
void deck_test::a_stretch_changing_its_way_holds_no_frame() {
	snurra_stretch stretch(48000, [at = int64_t(0)](float *frame) mutable {
		std::fill(frame, frame + snurra_stretch::CHANNELS, float(double(at++) * 1e-6));
		return true;
	});
	float frame[snurra_stretch::CHANNELS];
	for (int i = 0; i < 48000 / 3 + 700; ++i) QVERIFY(stretch.next(frame, 1.2, true));   /* mid-segment */
	float before = frame[0];
	int held = 0, most_held = 0;
	for (int i = 0; i < 4800; ++i) {
		QVERIFY(stretch.next(frame, 1.2, false));
		held = frame[0] <= before ? held + 1 : 0;
		most_held = std::max(most_held, held);
		before = frame[0];
	}
	QVERIFY2(most_held < 3, qPrintable(QStringLiteral("%1 frames held").arg(most_held)));
}

/*
 * With key lock a tempo asked is heard two to three hops late, and what
 * those came to is made up after: a bend of a tenth for half a second, a
 * tempo moved, a pitch of its own, and the track is where the tempos asked
 * put it. Where it was not, a sync left the beats 5 to 7 ms apart.
 */
void deck_test::a_tempo_asked_is_where_the_track_comes_to() {
	for (double pitch : { 1.0, 1.0595 }) {
		snurra_stretch stretch(RATE, [](float *frame) {
			std::fill(frame, frame + snurra_stretch::CHANNELS, 0.1f);
			return true;
		});
		float frame[snurra_stretch::CHANNELS];
		double asked = 0, most = 0;
		for (int i = 0; i < 3 * RATE; ++i) {
			const double tempo = i < RATE / 3 ? 0.952 : i < RATE / 3 + RATE / 2 ? 1.052 : i < 2 * RATE ? 0.952 : 1.08;
			QVERIFY(stretch.next(frame, tempo, true, pitch));
			asked += tempo;
			if (i > RATE + RATE / 5 && i < 2 * RATE) most = std::max(most, std::abs(stretch.position() - asked));
		}
		qInfo("pitch %.3f: after the bend %.2f frames apart at most, at the end %.2f", pitch, most, stretch.position() - asked);
		QVERIFY2(most < 5, qPrintable(QStringLiteral("%1 frames from where the tempos asked put it").arg(most)));
		QVERIFY(std::abs(stretch.position() - asked) < 5);
	}
}

/* What of `sound` is none of the tones at `hz`, in dB against it all: each
 * tone's best fit taken away, over the whole. */
static double rest_db(const std::vector<float> &sound, const std::vector<double> &hz) {
	const size_t waves = 2 * hz.size();
	std::vector<double> sums(waves * (waves + 1), 0.0), at(waves);
	double all = 0;
	auto waves_at = [&](size_t i) {
		for (size_t k = 0; k < hz.size(); ++k) {
			at[2 * k] = std::sin(2 * M_PI * hz[k] * double(i) / RATE);
			at[2 * k + 1] = std::cos(2 * M_PI * hz[k] * double(i) / RATE);
		}
	};
	for (size_t i = 0; i < sound.size(); ++i) {
		waves_at(i);
		all += double(sound[i]) * double(sound[i]);
		for (size_t r = 0; r < waves; ++r) {
			for (size_t c = 0; c < waves; ++c) sums[r * (waves + 1) + c] += at[r] * at[c];
			sums[r * (waves + 1) + waves] += at[r] * double(sound[i]);
		}
	}
	for (size_t p = 0; p < waves; ++p)
		for (size_t r = 0; r < waves; ++r) {
			if (r == p) continue;
			const double by = sums[r * (waves + 1) + p] / sums[p * (waves + 1) + p];
			for (size_t c = p; c <= waves; ++c) sums[r * (waves + 1) + c] -= by * sums[p * (waves + 1) + c];
		}
	double rest = 0;
	for (size_t i = 0; i < sound.size(); ++i) {
		waves_at(i);
		double left = double(sound[i]);
		for (size_t k = 0; k < waves; ++k) left -= at[k] * sums[k * (waves + 1) + waves] / sums[k * (waves + 1) + k];
		rest += left * left;
	}
	return 10 * std::log10(std::max(rest, 1e-30) / std::max(all, 1e-30));
}

/*
 * A deck off its tune's tempo sounds as the tune does (the holder,
 * 2026-12-31: "the sound quality in snurra is somehow worse than other
 * players now"). With key lock a 40 Hz bass and a chord come out as
 * themselves -- cut into segments matched within 15 ms, less than a wave
 * of that bass, what was not the bass was as loud as it -- and without, a
 * 10 kHz tone has nothing beside it, where a cubic left it 29 dB down.
 */
void deck_test::a_tempo_moved_keeps_what_the_track_holds() {
	auto through = [](const std::vector<double> &hz, double tempo, bool key_lock) {
		snurra_stretch stretch(RATE, [&hz, at = int64_t(0)](float *frame) mutable {
			double sum = 0;
			for (size_t k = 0; k < hz.size(); ++k) sum += 0.3 * std::sin(2 * M_PI * hz[k] * double(at) / RATE + double(k));
			++at;
			frame[0] = frame[1] = float(sum);
			frame[2] = frame[3] = 0;
			return true;
		});
		std::vector<float> out;
		float frame[snurra_stretch::CHANNELS];
		for (int i = 0; i < 2 * RATE; ++i) {
			if (!stretch.next(frame, tempo, key_lock)) break;
			if (i >= RATE / 2) out.push_back(frame[0]);
		}
		return out;
	};
	/* And a pad's file at a rate of its own. */
	std::vector<float> file, read;
	for (int i = 0; i < RATE; ++i) file.insert(file.end(), 2, float(0.5 * std::sin(2 * M_PI * 10000 * i / 44100.0)));
	for (int i = 100; i < RATE / 2; ++i) {
		float one[2];
		snurra_read_between(file.data(), file.size() / 2, i * 44100.0 / RATE, 44100.0 / RATE, one);
		read.push_back(one[1]);
	}
	const double pad = rest_db(read, { 10000 });
	QVERIFY2(pad < -90, qPrintable(QStringLiteral("a pad's file with %1 dB beside it").arg(pad)));
	const double bass = rest_db(through({ 40 }, 1.05, true), { 40 });
	const double chord = rest_db(through({ 220, 277.2, 329.6 }, 1.05, true), { 220, 277.2, 329.6 });
	const double high = rest_db(through({ 10000 }, 1.02, false), { 10200 });
	qInfo("beside a 40 Hz bass with key lock %.0f dB, beside a chord %.0f dB; beside 10 kHz without %.0f dB", bass, chord, high);
	QVERIFY2(bass < -35, qPrintable(QStringLiteral("a bass's rest at %1 dB").arg(bass)));
	QVERIFY2(chord < -40, qPrintable(QStringLiteral("a chord's rest at %1 dB").arg(chord)));
	QVERIFY2(high < -90, qPrintable(QStringLiteral("a high tone's rest at %1 dB").arg(high)));
}

/*
 * The limiter: what is under full scale comes out as it went in, to the
 * bit, a millisecond later; a bass 3 dB over it comes out at full scale
 * and a bass still, where a gain that jumped at each peak and let go
 * between turned its waves.
 */
void deck_test::the_limiter_bends_no_wave() {
	const int late = snurra_master_stage::held_back(RATE);
	auto through = [](double level) {
		snurra_master_stage stage;
		snurra_master_settings asked;
		asked.limiter = true;
		std::vector<float> out;
		for (int block = 0; block < 3 * RATE / PERIOD; ++block) {
			std::vector<float> one(size_t(2 * PERIOD));
			for (int i = 0; i < PERIOD; ++i)
				one[size_t(2 * i)] = one[size_t(2 * i + 1)] = float(level * std::sin(2 * M_PI * 50 * (block * PERIOD + i) / RATE));
			float peak = 0, least = 1;
			stage.run(one.data(), PERIOD, RATE, asked, peak, least);
			for (int i = 0; i < PERIOD; ++i) out.push_back(one[size_t(2 * i)]);
		}
		return out;
	};
	const std::vector<float> under = through(0.99);
	for (size_t i = size_t(late); i < under.size(); ++i)
		QCOMPARE(under[i], float(0.99 * std::sin(2 * M_PI * 50 * double(int(i) - late) / RATE)));
	std::vector<float> over = through(1.41);
	float peak = 0;
	for (float one : over) peak = std::max(peak, std::abs(one));
	over.erase(over.begin(), over.begin() + RATE);
	const double rest = rest_db(over, { 50 });
	qInfo("a bass 3 dB over full scale, limited: peak %.4f, %.0f dB beside it", double(peak), rest);
	QVERIFY(peak <= 1.0f && peak > 0.95f);
	QVERIFY2(rest < -30, qPrintable(QStringLiteral("%1 dB beside the bass").arg(rest)));
}

/* A file at 44100 Hz read at 48000 keeps what it holds up to 20 kHz, with
 * nothing folded back beside it: FFmpeg's own filter left that 25 dB
 * down. */
void deck_test::a_file_at_44100_keeps_its_top() {
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("top.wav"));
	{
		constexpr int FILE_RATE = 44100;
		QByteArray data;
		QDataStream to(&data, QIODevice::WriteOnly);
		to.setByteOrder(QDataStream::LittleEndian);
		to.setFloatingPointPrecision(QDataStream::SinglePrecision);
		const quint32 bytes = 2 * FILE_RATE * 4;
		to.writeRawData("RIFF", 4);
		to << quint32(36 + bytes);
		to.writeRawData("WAVEfmt ", 8);
		to << quint32(16) << quint16(3) << quint16(1) << quint32(FILE_RATE) << quint32(FILE_RATE * 4) << quint16(4) << quint16(32);
		to.writeRawData("data", 4);
		to << bytes;
		for (int i = 0; i < 2 * FILE_RATE; ++i) to << float(0.5 * std::sin(2 * M_PI * 20000 * i / FILE_RATE));
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		QCOMPARE(file.write(data), qint64(data.size()));
	}
	const std::unique_ptr<snurra_source> source = snurra_open_source(path, RATE, 0, {});
	QVERIFY(source);
	std::vector<float> read(size_t(4 * RATE)), left;
	int had = 0;
	while (had < 2 * RATE) {
		const int n = source->read(read.data() + 2 * had, 2 * RATE - had);
		if (n <= 0) break;
		had += n;
	}
	QVERIFY2(had > RATE, qPrintable(QString::number(had)));
	double sum = 0;
	for (int i = RATE / 4; i < RATE; ++i) {
		left.push_back(read[size_t(2 * i)]);
		sum += double(left.back()) * double(left.back());
	}
	const double rest = rest_db(left, { 20000 }), level = 10 * std::log10(sum / double(left.size()) / 0.125);
	qInfo("20 kHz from 44100 Hz: %.0f dB beside it, its level %.2f dB", rest, level);
	QVERIFY2(rest < -80, qPrintable(QStringLiteral("%1 dB beside it").arg(rest)));
	QVERIFY2(std::abs(level) < 0.1 || std::abs(level + 3.01) < 0.1, qPrintable(QStringLiteral("its level at %1 dB").arg(level)));
}

/*
 * What a deck's second of sound costs, held to a budget whatever else the
 * machine runs (the holder, 2026-12-22): its render, as the output thread
 * asks it, at 1.08 with the key kept -- the vocoder, the dearest
 * way -- and an echo on, counted in this thread's own processor time and
 * against a yardstick timed here, a multiply and an add a sample, as many.
 */
void deck_test::a_seconds_audio_is_made_within_its_budget() {
	snurra_deck::start_t start = start_for(nullptr, QStringLiteral("tone:440"));
	start.fallback_length = RATE * 30;
	snurra_deck deck(start);
	int64_t present = snurra_clock_us();
	play(deck, present, 2000, [](const std::vector<rendered_t> &b) { return advanced_by(b) > RATE / 10; });
	deck.set_key_lock(true);
	deck.set_tempo(1.08f);
#ifdef CONFIG_SNURRA_FX
	snurra_fx &echo = deck.fx(0);
	echo.set_kind(snurra_fx::echo);
	echo.set_amount(0.5f);
	echo.set_on(true);
#endif
	for (int i = 0; i < 20; ++i) render(deck, present);   /* in */
	int64_t spent = 0, made = 0;
	for (int block = 0; block < 5 * RATE / PERIOD; ++block) {
		std::vector<float> out(2 * PERIOD, 0.0f);
		const int64_t began = snurra_thread_cpu_ns();
		deck.render_add(out.data(), PERIOD, present);
		spent += snurra_thread_cpu_ns() - began;
		present += snurra_frames_to_us(PERIOD, RATE);
		int64_t first = 0, at = 0, advanced = 0;
		deck.last_rendered(first, at, advanced);
		made += advanced;
		/* Its reader a moment to keep ahead, as it has in a player. */
		if (block % 20 == 0) QTest::qWait(1);
	}
	QVERIFY2(made > 4 * RATE, qPrintable(QString::number(made)));
	std::vector<float> samples(2 * RATE, 0.25f);
	float sum = 0;
	int64_t yardstick = INT64_MAX;
	for (int turn = 0; turn < 5; ++turn) {
		const int64_t began = snurra_thread_cpu_ns();
		for (float &one : samples) {
			one = one * 0.999f + 0.0001f;
			sum += one;
		}
		yardstick = std::min(yardstick, snurra_thread_cpu_ns() - began);
	}
	const double second = double(spent) * RATE / double(made);
	const double ratio = second / double(std::max<int64_t>(1, yardstick));
	qInfo("a second of a deck at 1.08, key kept, an echo on: %.2f ms of processor time, %.0f times the yardstick's %.3f ms (%g)", second / 1e6,
	      ratio, double(yardstick) / 1e6, double(sum));
	/* Measured on the ml350, 2026-12-22: 102 to 106 times, three runs;
	 * the budget about twice it. */
	QVERIFY2(ratio < 200, qPrintable(QStringLiteral("%1 times the yardstick").arg(ratio, 0, 'f', 0)));
}

void deck_test::key_lock_keeps_the_pitch_as_the_tempo_moves() {
	auto run = [this](bool key_lock, double &hz, double &speed, double &level_low, double &level_high, float tempo = 1.2f,
	                  int shift = 0) {
		snurra_deck::start_t start = start_for(nullptr, QStringLiteral("tone:440"));
		start.fallback_length = RATE * 20;
		snurra_deck deck(start);
		int64_t present = snurra_clock_us();
		play(deck, present, 2000, [](const std::vector<rendered_t> &b) { return advanced_by(b) > RATE / 10; });
		deck.set_key_lock(key_lock);
		deck.set_tempo(tempo);
		deck.set_key_shift(shift);
		render(deck, present);   /* in */
		int64_t from_frame = 0, from_us = 0, ignored = 0;
		deck.last_rendered(from_frame, from_us, ignored);
		std::vector<float> mono;
		const std::vector<rendered_t> blocks = play(deck, present, 4000, [](const std::vector<rendered_t> &b) { return advanced_by(b) > 2 * RATE; });
		for (const rendered_t &block : blocks)
			for (int64_t i = 0; i < block.advanced; ++i) mono.push_back(block.samples[size_t(2 * i)]);
		int64_t to_frame = 0, to_us = 0;
		deck.last_rendered(to_frame, to_us, ignored);
		hz = frequency(mono);
		speed = double(to_frame - from_frame) / double(mono.size() - size_t(blocks.back().advanced));
		/* The level in 10 ms windows, against the tone's own: 0.2 peak. */
		level_low = 1e9;
		level_high = 0;
		const size_t window = RATE / 100;
		for (size_t w = 0; w + window <= mono.size(); w += window) {
			double sum = 0;
			for (size_t i = w; i < w + window; ++i) sum += double(mono[i]) * mono[i];
			const double db = 10 * std::log10(sum / double(window) / (0.2 * 0.2 / 2));
			level_low = std::min(level_low, db);
			level_high = std::max(level_high, db);
		}
	};
	double hz = 0, speed = 0, low = 0, high = 0;
	run(false, hz, speed, low, high);
	qInfo("varispeed 1.2: %.2f Hz, the track at %.4f, level %.2f to %.2f dB", hz, speed, low, high);
	QVERIFY2(std::abs(hz - 528) < 1, qPrintable(QStringLiteral("varispeed at %1 Hz, not 528").arg(hz)));
	run(true, hz, speed, low, high);
	qInfo("key lock 1.2: %.2f Hz, the track at %.4f, level %.2f to %.2f dB", hz, speed, low, high);
	QVERIFY2(std::abs(hz - 440) < 1, qPrintable(QStringLiteral("key lock at %1 Hz, not 440").arg(hz)));
	QVERIFY2(std::abs(speed - 1.2) < 0.01, qPrintable(QStringLiteral("the track went at %1, not 1.2").arg(speed)));
	QVERIFY2(low > -1 && high < 1, qPrintable(QStringLiteral("the level went from %1 to %2 dB").arg(low).arg(high)));

	/* The key moved on its own (a DJ's key shift): with key lock, 7
	 * semitones up at 1.2 is a fifth above 440 and the track still at
	 * 1.2; without, at 1.1, 7 semitones down is 1.1 times a fourth below;
	 * and an octave up at 1, the track at 1. The level holds through it. */
	struct shifted_t {
		bool key_lock;
		float tempo;
		int shift;
	};
	for (const shifted_t &asked : { shifted_t{ true, 1.2f, 7 }, shifted_t{ false, 1.1f, -7 }, shifted_t{ true, 1.0f, 12 } }) {
		run(asked.key_lock, hz, speed, low, high, asked.tempo, asked.shift);
		const double want = 440 * (asked.key_lock ? 1.0 : double(asked.tempo)) * std::pow(2.0, asked.shift / 12.0);
		qInfo("key lock %d, tempo %.1f, %+d semitones: %.2f Hz (%.2f asked), the track at %.4f, level %.2f to %.2f dB",
		      int(asked.key_lock), double(asked.tempo), asked.shift, hz, want, speed, low, high);
		QVERIFY2(std::abs(hz / want - 1) < 0.003, qPrintable(QStringLiteral("%1 Hz, not %2").arg(hz).arg(want)));
		QVERIFY2(std::abs(speed - double(asked.tempo)) < 0.01, qPrintable(QStringLiteral("the track went at %1, not %2").arg(speed).arg(asked.tempo)));
		QVERIFY2(low > -1.5 && high < 1.5, qPrintable(QStringLiteral("the level went from %1 to %2 dB").arg(low).arg(high)));
	}
}

/*
 * A nudge as a bend (project.md sec 4): 10 ms gained, playing, on the
 * ramp -- every frame out sounds (no gap), none steps more than a tenth
 * faster, and the track ends exactly 480 frames further on than the
 * frames out.
 */
void deck_test::a_nudge_bends_without_a_gap() {
	snurra_deck::start_t start = start_for(nullptr, QStringLiteral("snurra-test:ramp"));
	start.fallback_length = RATE * 10;
	snurra_deck deck(start);
	int64_t present = snurra_clock_us();
	play(deck, present, 2000, [](const std::vector<rendered_t> &b) { return advanced_by(b) > RATE / 10; });
	deck.bend(480);
	std::vector<double> frames;
	int silent = 0;
	const std::vector<rendered_t> blocks = play(deck, present, 2000, [](const std::vector<rendered_t> &b) { return advanced_by(b) > RATE / 2; });
	for (const rendered_t &block : blocks)
		for (int64_t i = 0; i < block.advanced; ++i) {
			const float gain = block.samples[size_t(2 * i + 1)];
			if (gain < 0.999f) {
				++silent;
				continue;
			}
			frames.push_back(double(block.samples[size_t(2 * i)]) / gain * SNURRA_RAMP_SCALE);
		}
	double fastest = 0;
	for (size_t i = 1; i < frames.size(); ++i) fastest = std::max(fastest, frames[i] - frames[i - 1]);
	const double gained = (frames.back() - frames.front()) - double(frames.size() - 1);
	qInfo("bend: %zu frames out, %d silent, fastest step %.4f, %.3f frames gained", frames.size(), silent, fastest, gained);
	QCOMPARE(silent, 0);
	QVERIFY2(fastest < 1.1 + 5e-3, qPrintable(QStringLiteral("a step of %1").arg(fastest)));
	QVERIFY2(std::abs(gained - 480) < 0.01, qPrintable(QStringLiteral("%1 frames gained, not 480").arg(gained)));
}

/*
 * A jump while playing (project.md sec 4), as a window makes one: the new
 * place from a moment 100 ms ahead. Until then the old place plays on,
 * frame after frame; from then, the new one, on its frames -- crossed over
 * 5 ms, the old place's next frames falling as the new rise, so the cut
 * is not a click: halfway, half of each. The ramp's right channel, the
 * summed gain, stays whole throughout: never a silent frame, never a dip.
 */
void deck_test::a_jump_while_playing_has_no_gap() {
	snurra_deck::start_t start = start_for(nullptr, QStringLiteral("snurra-test:ramp"));
	start.fallback_length = RATE * 10;
	snurra_deck deck(start);
	int64_t present = snurra_clock_us();
	play(deck, present, 2000, [](const std::vector<rendered_t> &b) { return advanced_by(b) > RATE / 10; });
	const int64_t target = RATE * 5;
	const int64_t at = present + 100000 + 7;
	deck.start_at(target, at);
	std::vector<double> left;
	std::vector<double> gain;
	std::vector<double> times;
	const std::vector<rendered_t> blocks = play(deck, present, 2000, [](const std::vector<rendered_t> &b) { return advanced_by(b) > RATE / 2; });
	for (const rendered_t &block : blocks) {
		for (int i = 0; i < PERIOD; ++i) {
			left.push_back(double(block.samples[size_t(2 * i)]) * SNURRA_RAMP_SCALE);
			gain.push_back(block.samples[size_t(2 * i + 1)]);
			times.push_back(double(block.present) + i * 1e6 / RATE);
		}
	}
	/* The cut: read back from the new place's own frames, past any
	 * crossover -- frame target + k sounds k frames after it. */
	size_t settled = left.size() - 1;
	const size_t cut = settled - size_t(left[settled] - double(target));
	QVERIFY2(cut > 0 && cut < left.size(), "no cut");
	double worst_before = 0;
	for (size_t i = 1; i < cut; ++i) worst_before = std::max(worst_before, std::abs(left[i] - left[i - 1] - 1));
	const double old_next = left[cut - 1] + 1;
	double worst_gain = 0;
	for (double g : gain) worst_gain = std::max(worst_gain, std::abs(g - 1));
	/* The crossover's length is the old block's rest, 5 ms at most: find
	 * where the line is the new place's alone. */
	size_t alone = cut;
	while (alone < left.size() && std::abs(left[alone] - double(target + int64_t(alone - cut))) > 0.5) ++alone;
	const size_t length = alone - cut;
	double worst_after = 0;
	for (size_t i = alone; i < left.size(); ++i)
		worst_after = std::max(worst_after, std::abs(left[i] - double(target + int64_t(i - cut))));
	const size_t half = cut + length / 2;
	const double w = length > 0 ? double(half - cut) / double(length) : 1;
	const double expected_half = (1 - w) * (old_next + double(half - cut)) + w * double(target + int64_t(half - cut));
	qInfo("jump: cut %.1f us from its moment, a crossover of %zu frames, gain off by %.4f at worst, halfway %.1f against %.1f",
	      times[cut] - double(at), length, worst_gain, left[half], expected_half);
	QVERIFY2(worst_before < 1e-6, "the old place did not play on to the cut");
	QVERIFY2(std::abs(times[cut] - double(at)) <= 0.5e6 / RATE, "cut away from its moment");
	QVERIFY2(length > 0 && length <= deck_test_tail(), "no crossover, or one longer than 5 ms");
	QVERIFY2(worst_gain < 1e-3, "the summed gain dipped: a gap");
	QVERIFY2(worst_after < 1e-6, "after the crossover, not the new place's frames");
	QVERIFY2(length < 4 || std::abs(left[half] - expected_half) < 2, "no crossover: halfway is not half of each");
}

/*
 * A handover's taker of a tile at +5 % (project.md sec 4): anchored to the
 * giver's frame and moment, it must be where the giver is -- which moves
 * 1.05 frames a frame out -- not where a tempo of 1 would put it. On the
 * ramp: once sounding, the frame heard against the anchor's line, within
 * a frame.
 */
void deck_test::an_anchored_deck_keeps_step_at_its_tempo() {
	snurra_deck::start_t start = start_for(nullptr, QStringLiteral("snurra-test:ramp"));
	start.fallback_length = RATE * 20;
	int64_t present = snurra_clock_us();
	start.anchor_frame = RATE * 3;
	start.anchor_us = present;
	start.playing = true;
	start.anchored = true;
	start.lead_us = 100000;
	snurra_deck deck(start);
	deck.set_tempo(1.05f);
	const std::vector<rendered_t> blocks = play(deck, present, 4000, [](const std::vector<rendered_t> &b) { return advanced_by(b) > RATE / 2; });
	double worst = 0;
	int heard = 0;
	for (const rendered_t &block : blocks) {
		for (int i = 0; i < PERIOD; ++i) {
			const float gain = block.samples[size_t(2 * i + 1)];
			if (gain < 0.999f) continue;
			const double frame = double(block.samples[size_t(2 * i)]) / gain * SNURRA_RAMP_SCALE;
			const double when = double(block.present) + i * 1e6 / RATE;
			const double line = RATE * 3 + (when - double(start.anchor_us)) * RATE / 1e6 * 1.05;
			worst = std::max(worst, std::abs(frame - line));
			++heard;
		}
	}
	qInfo("anchored at 1.05: %d frames heard, off the giver's line by %.2f frames at worst", heard, worst);
	QVERIFY2(heard > RATE / 4, "too little was heard");
	QVERIFY2(worst < 2, qPrintable(QStringLiteral("off the giver's line by %1 frames").arg(worst)));
}

void deck_test::an_equal_power_fade_keeps_its_quarter_circle() {
	/* Falling as cos and rising as sin, so two different tracks crossed
	 * keep their summed power: from the ramp, the gain is its right. */
	snurra_deck::start_t start = start_for(nullptr, QStringLiteral("snurra-test:ramp"));
	start.fallback_length = RATE * 10;
	snurra_deck deck(start);
	int64_t present = snurra_clock_us();
	const int64_t from = present + 100000;
	const int64_t length = 200000;
	deck.fade(from, length, 1, 0, true);
	const std::vector<rendered_t> blocks
	        = play(deck, present, 2000, [](const std::vector<rendered_t> &b) { return advanced_by(b) > RATE / 2; });
	double worst = 0;
	int inside = 0;
	for (const rendered_t &block : blocks) {
		for (int64_t i = 0; i < block.advanced; ++i) {
			const double when = double(block.present) + double(i) * 1e6 / RATE;
			const double t = qBound(0.0, (when - double(from)) / double(length), 1.0);
			worst = qMax(worst, qAbs(double(block.samples[2 * size_t(i) + 1]) - std::cos(t * M_PI_2)));
			if (t > 0 && t < 1) ++inside;
		}
	}
	QVERIFY2(inside > RATE / 10, "too little of the fade was played");
	QVERIFY2(worst < 1e-4, qPrintable(QStringLiteral("off the quarter circle by %1").arg(worst)));
}

/* A WAV whose sample at `frame` is `level(frame)`, 16-bit, both channels. */
template <typename level_t>
static QByteArray wav_of(int frames, level_t level) {
	QByteArray pcm(frames * 4, Qt::Uninitialized);
	for (int i = 0; i < frames; ++i) {
		const qint16 v = qint16(level(i));
		std::memcpy(pcm.data() + 4 * i, &v, 2);
		std::memcpy(pcm.data() + 4 * i + 2, &v, 2);
	}
	QByteArray wav = make_wav(0);
	const quint32 riff = quint32(36 + pcm.size());
	const quint32 data = quint32(pcm.size());
	std::memcpy(wav.data() + 4, &riff, 4);
	std::memcpy(wav.data() + 40, &data, 4);
	return wav + pcm;
}

namespace {
std::vector<float> alls(const std::vector<snurra_peak> &peaks) {
	std::vector<float> made;
	for (const snurra_peak &one : peaks) made.push_back(one.all);
	return made;
}
}

void deck_test::the_waveform_shows_where_it_is_loud() {
	/*
	 * Silent, half scale, quarter scale, silent -- a second each, read as
	 * eight columns: exactly those, in order, in pieces that cover them.
	 */
	const QString path = m_dir.filePath(QStringLiteral("loud.wav"));
	QFile file(path);
	QVERIFY(file.open(QIODevice::WriteOnly));
	file.write(wav_of(RATE * 4, [](int i) {
		const int second = i / RATE;
		const int sign = (i / 50) % 2 ? 1 : -1;
		return second == 1 ? sign * 16384 : second == 2 ? sign * 8192 : 0;
	}));
	file.close();
	std::unique_ptr<snurra_source> source = snurra_open_source(path, RATE, 0);
	QCOMPARE(source->length(), int64_t(RATE * 4));
	int next = 0;
	const std::vector<snurra_peak> read
	        = snurra_peaks_of(*source, source->length(), 8, [&next](int first, const std::vector<snurra_peak> &values) {
		          if (first != next) return false;
		          next += int(values.size());
		          return true;
	          });
	QCOMPARE(next, 8);
	const std::vector<float> expected{ 0, 0, 0.5f, 0.5f, 0.25f, 0.25f, 0, 0 };
	QCOMPARE(alls(read), expected);

	/* A piece that says stop stops it. */
	std::unique_ptr<snurra_source> again = snurra_open_source(path, RATE, 0);
	const std::vector<snurra_peak> stopped
	        = snurra_peaks_of(*again, again->length(), 1024, [](int, const std::vector<snurra_peak> &) { return false; });
	QVERIFY2(stopped.size() < 1024, "a piece's stop was not heeded");
}

/*
 * The bands a waveform is coloured by (wave_style.h): a second of 80 Hz,
 * one of 1 kHz and one of 9 kHz, at the same level, each faded in and
 * out, read as three
 * columns -- each loudest in its own band, the EQ's (250 Hz and 4 kHz),
 * by far; and kept beside the file with them, the second read the same
 * as the first.
 */
void deck_test::a_waveforms_bands_hear_low_mid_and_high() {
	const QString path = m_dir.filePath(QStringLiteral("bands.wav"));
	QFile file(path);
	QVERIFY(file.open(QIODevice::WriteOnly));
	file.write(wav_of(RATE * 3, [](int i) {
		const int second = i / RATE;
		const double hz = second == 0 ? 80 : second == 1 ? 1000 : 9000;
		/* Faded in and out over its second: a tone stopped dead rings in
		 * the band of the next. */
		const double fade = std::sin(M_PI * double(i % RATE) / RATE);
		return int(12000 * fade * fade * std::sin(2 * M_PI * hz * i / RATE));
	}));
	file.close();
	std::unique_ptr<snurra_source> source = snurra_open_source(path, RATE, 0);
	const std::vector<snurra_peak> read = snurra_peaks_of(*source, source->length(), 3, [](int, const std::vector<snurra_peak> &) { return true; }, RATE);
	QCOMPARE(int(read.size()), 3);
	auto said = [](const snurra_peak &one) { return QStringLiteral("low %1 mid %2 high %3").arg(one.low).arg(one.mid).arg(one.high); };
	const uint8_t full = snurra_peak::band(12000.0f / 32768.0f);
	/* Each column's own band near the level, the others far under it --
	 * a byte being a square root, under a third is under a tenth. */
	const uint8_t own[3] = { read[0].low, read[1].mid, read[2].high };
	const uint8_t others[3] = { std::max(read[0].mid, read[0].high), std::max(read[1].low, read[1].high), std::max(read[2].low, read[2].mid) };
	for (int c = 0; c < 3; ++c) {
		QVERIFY2(qAbs(int(own[c]) - int(full)) < 12, qPrintable(QStringLiteral("column %1: %2, full %3").arg(c).arg(said(read[size_t(c)])).arg(full)));
		QVERIFY2(others[c] * 3 < own[c], qPrintable(QStringLiteral("column %1: %2").arg(c).arg(said(read[size_t(c)]))));
	}

	/* Kept, and read back whole. */
	auto through = [&path]() {
		std::vector<snurra_peak> columns(3);
		std::atomic<int> done{ 0 };
		{
			snurra_peaks reading(path, RATE, 3, [&](int first, const std::vector<snurra_peak> &values) {
				for (size_t i = 0; i < values.size(); ++i) columns[size_t(first) + i] = values[i];
				done += int(values.size());
			});
			QElapsedTimer waited;
			waited.start();
			while (done.load() < 3 && waited.elapsed() < 10000) QTest::qWait(10);
		}
		return columns;
	};
	const std::vector<snurra_peak> first = through();
	const QDir kept(QFileInfo(snurra_kept_file()).absolutePath() + QStringLiteral("/peaks"));
	QStringList files;
	for (const QString &name : kept.entryList(QDir::Files))
		if (name.endsWith(QStringLiteral("-3b"))) files << name;
	QVERIFY2(!files.isEmpty(), qPrintable(kept.entryList(QDir::Files).join(QLatin1Char(' '))));
	const std::vector<snurra_peak> again = through();
	QVERIFY(first == read);
	QVERIFY(again == read);
}

/*
 * The channel's colour knob (snurra_fx::play_colour), offline at 48 kHz
 * and 120 BPM: at its middle, and a step either side, each colour passes
 * the sound by bit for bit, before it is turned and again once what it
 * left ringing has ended; turned, each does what it is said to.
 */
void deck_test::the_channels_colour_knob_plays_each_colour_and_nothing_at_its_middle() {
#ifdef CONFIG_SNURRA_FX
	constexpr int R = 48000;
	constexpr double BEAT = 24000;
	/* No grid: the unit counts its own beats. */
	auto run = [](snurra_fx &fx, std::vector<float> in) {
		for (int from = 0; from < int(in.size() / 2); from += 256) fx.process(in.data() + 2 * from, std::min(256, int(in.size() / 2) - from), BEAT, -1);
		return in;
	};
	/* A tone and a pseudo-random hiss under it, differing between sides:
	 * every sample its own. */
	auto music = [](int frames, double hz) {
		std::vector<float> made(size_t(2 * frames));
		uint32_t x = 12345;
		for (int i = 0; i < frames; ++i)
			for (int side = 0; side < 2; ++side) {
				x ^= x << 13, x ^= x >> 17, x ^= x << 5;
				made[size_t(2 * i + side)] = 0.5f * float(std::sin(2 * M_PI * hz * i / R + side)) + 0.05f * (float(x % 2001) / 1000.0f - 1);
			}
		return made;
	};
	auto tone = [](int frames, double hz) {
		std::vector<float> made(size_t(2 * frames));
		for (int i = 0; i < frames; ++i) made[size_t(2 * i)] = made[size_t(2 * i + 1)] = 0.5f * float(std::sin(2 * M_PI * hz * i / R));
		return made;
	};
	auto rms = [](const std::vector<float> &v, int from, int to) {
		double sum = 0;
		for (int i = from; i < to; ++i) sum += double(v[size_t(2 * i)]) * v[size_t(2 * i)];
		return std::sqrt(sum / std::max(1, to - from));
	};
	auto apart = [&rms](const std::vector<float> &a, const std::vector<float> &b, int from, int to) {
		std::vector<float> d(a.size());
		for (size_t i = 0; i < a.size(); ++i) d[i] = a[i] - b[i];
		return rms(d, from, to);
	};
	auto crossings = [](const std::vector<float> &v, int from, int to) {
		int n = 0;
		for (int i = from + 1; i < to; ++i) n += (v[size_t(2 * i - 2)] < 0) != (v[size_t(2 * i)] < 0);
		return n;
	};
	const snurra_fx::colour_t colours[] = { snurra_fx::colour_space, snurra_fx::colour_dub_echo, snurra_fx::colour_noise, snurra_fx::colour_crush,
		                                snurra_fx::colour_sweep, snurra_fx::colour_pitch };
	QCOMPARE(int(std::size(colours)), snurra_fx::COLOURS - 1);
	for (const snurra_fx::colour_t colour : colours) {
		for (const float side : { -1.0f, 1.0f }) {
			const QString what = QStringLiteral("colour %1, %2").arg(int(colour)).arg(side < 0 ? "left" : "right");
			snurra_fx fx(R);
			/* The middle, and a step either side of it: untouched, every bit. */
			for (const float knob : { 0.0f, 0.015f * side }) {
				fx.play_colour(colour, knob);
				QVERIFY2(!fx.on(), qPrintable(what));
				const std::vector<float> in = music(R / 2, 330);
				QVERIFY2(run(fx, in) == in, qPrintable(what + QStringLiteral(" at %1").arg(double(knob))));
			}
			/* Turned: what it says. */
			fx.play_colour(colour, 0.8f * side);
			QVERIFY2(fx.on(), qPrintable(what));
			switch (colour) {
			case snurra_fx::colour_space:
			case snurra_fx::colour_dub_echo: {
				/* What was played rings on after it, a room or an echo. */
				const std::vector<float> in = music(R, 330);
				const std::vector<float> out = run(fx, in);
				QVERIFY2(apart(out, in, R / 4, R) > 0.02, qPrintable(what));
				const std::vector<float> after = run(fx, std::vector<float>(size_t(2 * R), 0.0f));
				QVERIFY2(rms(after, 0, R / 2) > 0.003, qPrintable(what + QStringLiteral(": %1 after").arg(rms(after, 0, R / 2))));
				break;
			}
			case snurra_fx::colour_noise: {
				/* Heard over silence. */
				const std::vector<float> out = run(fx, std::vector<float>(size_t(2 * R), 0.0f));
				QVERIFY2(rms(out, R / 4, R) > 0.005, qPrintable(what + QStringLiteral(": %1").arg(rms(out, R / 4, R))));
				break;
			}
			case snurra_fx::colour_crush: {
				/* Steps where a tone was smooth: samples held and levels
				 * few, so its second difference far rougher. */
				const std::vector<float> in = tone(R, 220);
				const std::vector<float> out = run(fx, in);
				auto rough = [](const std::vector<float> &v) {
					double sum = 0;
					for (int i = R / 2; i < R; ++i) sum += std::abs(double(v[size_t(2 * i)]) - 2 * v[size_t(2 * i - 2)] + v[size_t(2 * i - 4)]);
					return sum;
				};
				QVERIFY2(rough(out) > 20 * rough(in), qPrintable(what + QStringLiteral(": %1 against %2").arg(rough(out)).arg(rough(in))));
				break;
			}
			case snurra_fx::colour_sweep: {
				if (side < 0) {
					/* A steady tone cut on each sixteenth: silent stretches
					 * within each, then it again. */
					const std::vector<float> out = run(fx, tone(R, 1000));
					int quiet = 0, loud = 0;
					for (int i = R / 2; i < R; i += 240) {
						const double level = rms(out, i, i + 240);
						quiet += level < 0.05;
						loud += level > 0.25;
					}
					QVERIFY2(quiet >= 30 && loud >= 10, qPrintable(what + QStringLiteral(": %1 quiet, %2 loud of 100").arg(quiet).arg(loud)));
				} else {
					/* A band high up: the lows gone, the band's own through. */
					const double low = rms(run(fx, tone(R, 60)), R / 2, R);
					const double band = rms(run(fx, tone(R, 4000)), R / 2, R);
					QVERIFY2(low < 0.1 && band > 0.15, qPrintable(what + QStringLiteral(": 60 Hz %1, 4 kHz %2").arg(low).arg(band)));
				}
				break;
			}
			case snurra_fx::colour_pitch: {
				/* 0.8 is ten semitones: 440 Hz to 247 or 784. */
				const std::vector<float> out = run(fx, tone(R, 440));
				const double hz = crossings(out, R / 2, R) / 2.0 / 0.5;
				const double wanted = 440 * std::pow(2.0, side * 10 / 12.0);
				QVERIFY2(std::abs(hz - wanted) < wanted * 0.04, qPrintable(what + QStringLiteral(": %1 Hz, %2 wanted").arg(hz).arg(wanted)));
				break;
			}
			default:
				break;
			}
			/* Back to the middle: once what it left has rung out, untouched
			 * again, every bit. */
			fx.play_colour(colour, 0);
			for (int second = 0; second < 30 && fx.active(); ++second) run(fx, music(R, 330));
			QVERIFY2(!fx.active(), qPrintable(what + QStringLiteral(": still ringing")));
			const std::vector<float> in = music(R / 2, 330);
			QVERIFY2(run(fx, in) == in, qPrintable(what + QStringLiteral(": not untouched after")));
		}
	}
#else
	QSKIP("built without effects (CONFIG_SNURRA_FX)");
#endif
}

/*
 * A release (snurra_fx::release), offline at 48 kHz: an echo of a tone is
 * playing, and the release is pressed part way into a beat, the unit then
 * turned off. Whatever the tempo, the deck's own sound goes by untouched
 * from the press, the release is heard over it until the beat line its
 * beats after the one it was pressed on and not a frame later, and from
 * there the sound is untouched, every bit -- nothing of the echo left to
 * ring. A brake falls in pitch, an echo out each beat fainter, and a
 * unit not heard releases nothing.
 */
/*
 * A unit's chain (snurra_fx::link): each link fed what the one before it
 * made -- the chain sounds as the units would one after another, bit for
 * bit. A link made but off, or none asked for, and the unit alone.
 */
void deck_test::a_units_chain_plays_its_links_after_it_in_a_row() {
#ifdef CONFIG_SNURRA_FX
	constexpr int R = 48000;
	/* 60 Hz and 3 kHz together. */
	std::vector<float> in(size_t(2 * R));
	for (int i = 0; i < R; ++i)
		in[size_t(2 * i)] = in[size_t(2 * i + 1)] = 0.3f * float(std::sin(2 * M_PI * 60 * i / R) + std::sin(2 * M_PI * 3000 * i / R));
	/* Through each of `units` in turn, a block at a time. */
	auto run = [&](std::initializer_list<snurra_fx *> units) {
		std::vector<float> out = in;
		for (int from = 0; from < R; from += 256)
			for (snurra_fx *unit : units) unit->process(out.data() + 2 * from, std::min(256, R - from), R / 2.0, from / (R / 2.0));
		return out;
	};
	auto set = [](snurra_fx &fx, snurra_fx::kind_t kind) {
		fx.set_kind(kind);
		fx.set_amount(1);
		fx.set_param(0.5f);
		fx.set_on(true);
	};
	snurra_fx alone(R);
	set(alone, snurra_fx::high_pass);
	const std::vector<float> high = run({ &alone });
	QVERIFY(!alone.linked(0) && !alone.linked(1));
	/* A link made but off: the unit alone. */
	snurra_fx off(R);
	set(off, snurra_fx::high_pass);
	off.link(0).set_kind(snurra_fx::crush);
	QVERIFY(off.linked(0));
	QCOMPARE(run({ &off }), high);
	/* On: as a high pass and then a crush, each a unit of its own. */
	snurra_fx first(R), second(R), third(R);
	set(first, snurra_fx::high_pass);
	set(second, snurra_fx::crush);
	set(third, snurra_fx::low_pass);
	const std::vector<float> both = run({ &first, &second });
	QVERIFY(both != high);
	snurra_fx chained(R);
	set(chained, snurra_fx::high_pass);
	set(chained.link(0), snurra_fx::crush);
	QVERIFY(run({ &chained }) == both);
	QVERIFY(chained.active());
	/* The third after the second. */
	snurra_fx three(R), a(R), b(R), c(R);
	for (auto [unit, kind] : { std::pair{ &a, snurra_fx::high_pass }, std::pair{ &b, snurra_fx::crush }, std::pair{ &c, snurra_fx::low_pass } }) set(*unit, kind);
	set(three, snurra_fx::high_pass);
	set(three.link(0), snurra_fx::crush);
	set(three.link(1), snurra_fx::low_pass);
	const std::vector<float> all = run({ &a, &b, &c });
	QVERIFY(all != both);
	QVERIFY(run({ &three }) == all);
#endif
}

void deck_test::a_release_plays_the_effect_out_to_the_beat_line() {
#ifdef CONFIG_SNURRA_FX
	constexpr int R = 48000;
	auto tone = [](int frames, double hz) {
		std::vector<float> made(size_t(2 * frames));
		for (int i = 0; i < frames; ++i) made[size_t(2 * i)] = made[size_t(2 * i + 1)] = 0.4f * float(std::sin(2 * M_PI * hz * i / R));
		return made;
	};
	struct case_t {
		snurra_fx::release_t how;
		double bpm;
		float beats;
	};
	for (const case_t &one : { case_t{ snurra_fx::release_brake, 120, 1 }, case_t{ snurra_fx::release_brake, 90, 2 },
	                           case_t{ snurra_fx::release_backspin, 128, 1 }, case_t{ snurra_fx::release_echo, 120, 2 },
	                           case_t{ snurra_fx::release_echo, 100, 4 } }) {
		const QString what = QStringLiteral("release %1 at %2 BPM over %3").arg(int(one.how)).arg(one.bpm).arg(double(one.beats));
		const double beat = 60.0 * R / one.bpm;
		snurra_fx fx(R);
		fx.set_kind(snurra_fx::echo);
		fx.set_beats(0.5f);
		fx.set_amount(0.6f);
		fx.set_param(0.6f);
		fx.set_on(true);
		const std::vector<float> in = tone(16 * R, 440);
		std::vector<float> out = in;
		/* Pressed in the period where the fourth beat is 0.3 gone. */
		const int press = int(std::lround(3.3 * beat)) / 256 * 256;
		for (int from = 0; from < int(in.size() / 2); from += 256) {
			if (from == press) {
				fx.release(one.how, one.beats);
				fx.set_on(false);
			}
			fx.process(out.data() + 2 * from, std::min(256, int(in.size() / 2) - from), beat, from / beat);
		}
		/* The beat line the release ends on, in frames. */
		const double at = press / beat;
		const int end = int(std::lround((std::floor(at + 0.125) + one.beats) * beat));
		int last = -1;
		double heard = 0;
		for (int i = press; i < int(in.size() / 2); ++i) {
			const float added = out[size_t(2 * i)] - in[size_t(2 * i)];
			if (added != 0 || out[size_t(2 * i + 1)] != in[size_t(2 * i + 1)]) last = i;
			heard += double(added) * added;
		}
		QVERIFY2(last <= end + 1 && last > end - int(0.006 * R), qPrintable(what + QStringLiteral(": last heard at %1, the beat line at %2").arg(last).arg(end)));
		QVERIFY2(std::sqrt(heard / (end - press)) > 0.01, qPrintable(what + QStringLiteral(": %1 heard").arg(std::sqrt(heard / (end - press)))));
		QVERIFY2(!fx.releasing() && !fx.active(), qPrintable(what));
		if (one.how == snurra_fx::release_brake) {
			/* Falling: fewer crossings in its last quarter than its first. */
			auto crossings = [&](int from, int to) {
				int n = 0;
				for (int i = from + 1; i < to; ++i) n += ((out[size_t(2 * i - 2)] - in[size_t(2 * i - 2)]) < 0) != ((out[size_t(2 * i)] - in[size_t(2 * i)]) < 0);
				return n;
			};
			const int quarter = (end - press) / 4;
			QVERIFY2(crossings(end - quarter, end) * 2 < crossings(press, press + quarter), qPrintable(what + QStringLiteral(": %1 crossings first, %2 last").arg(crossings(press, press + quarter)).arg(crossings(end - quarter, end))));
		}
		if (one.how == snurra_fx::release_echo) {
			/* Each whole beat of it fainter than the one before. */
			auto level = [&](double from, double to) {
				double sum = 0;
				for (int i = int(from); i < int(to); ++i) sum += std::pow(double(out[size_t(2 * i)] - in[size_t(2 * i)]), 2);
				return std::sqrt(sum / std::max(1.0, to - from));
			};
			const double first = level(press, press + beat), second = level(press + beat, press + 2 * beat);
			QVERIFY2(second < first * 0.8 && second > first * 0.4, qPrintable(what + QStringLiteral(": %1 then %2").arg(first).arg(second)));
		}
	}
	/* Nothing heard of the unit: nothing released, the sound untouched. */
	{
		snurra_fx fx(R);
		fx.set_kind(snurra_fx::echo);
		fx.release(snurra_fx::release_brake, 1);
		const std::vector<float> in = tone(R, 440);
		std::vector<float> out = in;
		for (int from = 0; from < R; from += 256) fx.process(out.data() + 2 * from, std::min(256, R - from), 24000, from / 24000.0);
		QVERIFY(!fx.releasing());
		QVERIFY(out == in);
	}
#else
	QSKIP("built without effects (CONFIG_SNURRA_FX)");
#endif
}

/*
 * The effect unit (fx.h), offline: 48 kHz, 120 BPM -- a beat 24000
 * frames -- in periods of 256 frames, as a callback gives them. Each
 * effect does what its name says, measured; off, each passes the sound
 * by exactly.
 */
void deck_test::the_effects_do_what_they_say() {
#ifdef CONFIG_SNURRA_FX
	constexpr int R = 48000;
	constexpr double BEAT = 24000;
	/* `frames` of `in` through `fx`, its grid's phase counted from 0 at
	 * frame 0; `at` called before each period, to turn things. */
	auto run = [](snurra_fx &fx, std::vector<float> in, const std::function<void(int frame)> &at = {}) {
		for (int from = 0; from < int(in.size() / 2); from += 256) {
			if (at) at(from);
			const int n = std::min(256, int(in.size() / 2) - from);
			fx.process(in.data() + 2 * from, n, BEAT, from / BEAT);
		}
		return in;
	};
	auto tone = [](int frames, double hz, float level) {
		std::vector<float> made(size_t(2 * frames));
		for (int i = 0; i < frames; ++i) made[size_t(2 * i)] = made[size_t(2 * i + 1)] = level * float(std::sin(2 * M_PI * hz * i / R));
		return made;
	};
	auto crossings = [](const std::vector<float> &v, int from, int to) {
		int n = 0;
		for (int i = from + 1; i < to; ++i) n += (v[size_t(2 * i - 2)] < 0) != (v[size_t(2 * i)] < 0);
		return n;
	};

	/* Echo: a click half a beat on is heard again whole, then fainter;
	 * turned off after the first repeat, the repeats ring on. */
	{
		snurra_fx fx(R);
		fx.set_kind(snurra_fx::echo);
		fx.set_beats(0.5f);
		fx.set_amount(1);
		fx.set_param(0.5f);
		fx.set_on(true);
		std::vector<float> click(2 * 60000, 0.0f);
		click[2 * 2048] = click[2 * 2048 + 1] = 1;
		const std::vector<float> out = run(fx, click, [&fx](int frame) { fx.set_on(frame < 20000); });
		QVERIFY2(std::abs(out[2 * (2048 + 12000)] - 1) < 0.01f, qPrintable(QString::number(out[2 * (2048 + 12000)])));
		float second = 0;
		for (int i = 2048 + 24000 - 50; i < 2048 + 24000 + 50; ++i) second = std::max(second, std::abs(out[size_t(2 * i)]));
		QVERIFY2(second > 0.05f && second < 0.9f, qPrintable(QString::number(second)));
	}
	/* Let go within a beat of the click, an echo of two beats has not come
	 * back once: it does, a second of silence after. */
	{
		snurra_fx fx(R);
		fx.set_kind(snurra_fx::echo);
		fx.set_beats(2);
		fx.set_amount(1);
		fx.set_on(true);
		std::vector<float> click(2 * 2 * R, 0.0f);
		click[2 * 2048] = click[2 * 2048 + 1] = 1;
		const std::vector<float> out = run(fx, click, [&fx](int frame) { fx.set_on(frame < 4096); });
		QVERIFY2(std::abs(out[2 * (2048 + R)] - 1) < 0.01f, qPrintable(QString::number(out[2 * (2048 + R)])));
	}
	/* Reverb: a click becomes a tail, a fifth of a second on still heard,
	 * and nothing runs away. */
	{
		snurra_fx fx(R);
		fx.set_kind(snurra_fx::reverb);
		fx.set_amount(1);
		fx.set_on(true);
		std::vector<float> click(2 * R, 0.0f);
		click[2 * 2048] = click[2 * 2048 + 1] = 1;
		const std::vector<float> out = run(fx, click);
		float tail = 0, most = 0;
		for (int i = 2048 + R / 5; i < 2048 + R / 5 + 2000; ++i) tail = std::max(tail, std::abs(out[size_t(2 * i)]));
		for (float v : out) most = std::max(most, std::abs(v));
		QVERIFY2(tail > 1e-4f && most < 2, qPrintable(QStringLiteral("tail %1, most %2").arg(tail).arg(most)));
	}
	/* Gate: a quarter beat a step, open for the first half of each. */
	{
		snurra_fx fx(R);
		fx.set_kind(snurra_fx::gate);
		fx.set_beats(0.25f);
		fx.set_param(0.5f);
		fx.set_amount(1);
		fx.set_on(true);
		const std::vector<float> out = run(fx, std::vector<float>(2 * 48000, 0.5f));
		const int step = int(BEAT / 4);
		QVERIFY2(std::abs(out[size_t(2 * (4 * step + step / 4))] - 0.5f) < 0.01f, qPrintable(QString::number(out[size_t(2 * (4 * step + step / 4))])));
		QVERIFY2(std::abs(out[size_t(2 * (4 * step + 3 * step / 4))]) < 0.01f, qPrintable(QString::number(out[size_t(2 * (4 * step + 3 * step / 4))])));
	}
	/* Roll: held from the start of a quarter beat, that quarter again and
	 * again while the stream goes on. */
	{
		snurra_fx fx(R);
		fx.set_kind(snurra_fx::roll);
		fx.set_beats(0.25f);
		std::vector<float> ramp(2 * 48000);
		for (int i = 0; i < 48000; ++i) ramp[size_t(2 * i)] = ramp[size_t(2 * i + 1)] = float(i) / 48000;
		const int pressed = 12000;   /* a beat and a half in: on a step's start */
		const std::vector<float> out = run(fx, ramp, [&fx, pressed](int frame) { fx.set_on(frame >= pressed); });
		const int step = 6000;
		QVERIFY(out[size_t(2 * (pressed + step + 1000))] > 0.1f);   /* heard, not two silences alike */
		for (int k : { 1000, 3000, 5000 })
			QVERIFY2(std::abs(out[size_t(2 * (pressed + step + k))] - out[size_t(2 * (pressed + k))]) < 0.01f,
			         qPrintable(QStringLiteral("%1 against %2").arg(out[size_t(2 * (pressed + step + k))]).arg(out[size_t(2 * (pressed + k))])));
		QVERIFY2(std::abs(out[size_t(2 * (pressed + 3 * step + 2000))] - ramp[size_t(2 * (pressed + 2000))]) < 0.01f,
		         qPrintable(QStringLiteral("%1, the step's %2; before %3 %4").arg(out[size_t(2 * (pressed + 3 * step + 2000))]).arg(ramp[size_t(2 * (pressed + 2000))]).arg(out[size_t(2 * (pressed - 10))]).arg(out[size_t(2 * (pressed + 10))])));
	}
	/* Brake: a tone slows over the beat -- fewer crossings late than
	 * early -- and is gone after it. */
	{
		snurra_fx fx(R);
		fx.set_kind(snurra_fx::brake);
		fx.set_beats(1);
		fx.set_on(true);
		const std::vector<float> out = run(fx, tone(36000, 1000, 0.5f));
		const int early = crossings(out, 1000, 3000), late = crossings(out, 18000, 20000);
		QVERIFY2(late * 2 < early, qPrintable(QStringLiteral("early %1, late %2").arg(early).arg(late)));
		float after = 0;
		for (int i = 26000; i < 36000; ++i) after = std::max(after, std::abs(out[size_t(2 * i)]));
		QCOMPARE(after, 0.0f);
	}
	/* Backspin: heard, then gone after its beat. */
	{
		snurra_fx fx(R);
		fx.set_kind(snurra_fx::backspin);
		fx.set_beats(1);
		std::vector<float> in = tone(60000, 440, 0.5f);
		const std::vector<float> out = run(fx, in, [&fx](int frame) { fx.set_on(frame >= 24000); });
		float during = 0, after = 0;
		for (int i = 25000; i < 30000; ++i) during = std::max(during, std::abs(out[size_t(2 * i)]));
		for (int i = 50000; i < 60000; ++i) after = std::max(after, std::abs(out[size_t(2 * i)]));
		QVERIFY2(during > 0.1f && after == 0, qPrintable(QStringLiteral("during %1, after %2").arg(during).arg(after)));
	}
	/* Crush: at its hardest, four steps a unit. */
	{
		snurra_fx fx(R);
		fx.set_kind(snurra_fx::crush);
		fx.set_param(1);
		fx.set_amount(1);
		fx.set_on(true);
		const std::vector<float> out = run(fx, tone(12000, 220, 0.9f));
		std::vector<float> levels;
		for (int i = 2000; i < 12000; ++i) levels.push_back(out[size_t(2 * i)]);
		std::sort(levels.begin(), levels.end());
		levels.erase(std::unique(levels.begin(), levels.end()), levels.end());
		QVERIFY2(levels.size() <= 9, qPrintable(QString::number(levels.size())));
	}
	/* Noise and siren: heard over silence. Drive: never past full scale.
	 * The rest: the sound changed, and nothing runs away. */
	for (const snurra_fx::kind_t kind : { snurra_fx::noise, snurra_fx::siren }) {
		snurra_fx fx(R);
		fx.set_kind(kind);
		fx.set_amount(1);
		fx.set_on(true);
		const std::vector<float> out = run(fx, std::vector<float>(2 * 12000, 0.0f));
		double power = 0;
		for (int i = 4000; i < 12000; ++i) power += double(out[size_t(2 * i)]) * out[size_t(2 * i)];
		QVERIFY2(power / 8000 > 1e-4, snurra_fx::word(kind));
	}
	for (const snurra_fx::kind_t kind : { snurra_fx::drive, snurra_fx::flanger, snurra_fx::phaser, snurra_fx::filter, snurra_fx::ring,
	                                      snurra_fx::ping_pong, snurra_fx::spiral }) {
		snurra_fx fx(R);
		fx.set_kind(kind);
		fx.set_amount(1);
		fx.set_param(0.8f);
		fx.set_on(true);
		const std::vector<float> in = tone(48000, 300, kind == snurra_fx::drive ? 4.0f : 0.5f);
		const std::vector<float> out = run(fx, in);
		double differ = 0;
		float most = 0;
		for (int i = 2000; i < 48000; ++i) {
			differ += std::abs(out[size_t(2 * i)] - in[size_t(2 * i)]) + std::abs(out[size_t(2 * i + 1)] - in[size_t(2 * i + 1)]);
			most = std::max({ most, std::abs(out[size_t(2 * i)]), std::abs(out[size_t(2 * i + 1)]) });
		}
		QVERIFY2(differ / 46000 > 1e-3, snurra_fx::word(kind));
		QVERIFY2(most < (kind == snurra_fx::drive ? 1.0001f : 3.0f), qPrintable(QStringLiteral("%1: %2").arg(snurra_fx::word(kind)).arg(most)));
	}
	/* Reverse: held, the stream backwards from the press. */
	{
		snurra_fx fx(R);
		fx.set_kind(snurra_fx::reverse);
		std::vector<float> ramp(2 * 24000);
		for (int i = 0; i < 24000; ++i) ramp[size_t(2 * i)] = ramp[size_t(2 * i + 1)] = float(i) / 24000;
		const std::vector<float> out = run(fx, ramp, [&fx](int frame) { fx.set_on(frame >= 12032); });
		for (int k : { 1000, 5000 })
			QVERIFY2(std::abs(out[size_t(2 * (12032 + k))] - ramp[size_t(2 * (12032 - k))]) < 0.01f,
			         qPrintable(QStringLiteral("%1 against %2").arg(out[size_t(2 * (12032 + k))]).arg(ramp[size_t(2 * (12032 - k))])));
	}
	/* Freeze: a tone that stopped a second and a half ago still held, far
	 * louder than a reverb's tail of it. */
	{
		double held[2] = { 0, 0 };
		for (int which = 0; which < 2; ++which) {
			snurra_fx fx(R);
			fx.set_kind(which ? snurra_fx::freeze : snurra_fx::reverb);
			fx.set_amount(1);
			fx.set_on(true);
			std::vector<float> in = tone(2 * R, 440, 0.5f);
			std::fill(in.begin() + 2 * (R * 3 / 10), in.end(), 0.0f);
			const std::vector<float> out = run(fx, in);
			for (int i = R * 18 / 10; i < 2 * R; ++i) held[which] += double(out[size_t(2 * i)]) * out[size_t(2 * i)];
		}
		QVERIFY2(held[1] > 0.01 * (R / 5) * 0.0001 && held[1] > 10 * held[0], qPrintable(QStringLiteral("frozen %1, a reverb's %2").arg(held[1]).arg(held[0])));
	}
	/* Delay: once, half a beat on, and not again. */
	{
		snurra_fx fx(R);
		fx.set_kind(snurra_fx::delay);
		fx.set_beats(0.5f);
		fx.set_amount(1);
		fx.set_param(1);
		fx.set_on(true);
		std::vector<float> click(2 * 40000, 0.0f);
		click[2 * 2048] = click[2 * 2048 + 1] = 1;
		const std::vector<float> out = run(fx, click);
		QVERIFY2(std::abs(out[2 * (2048 + 12000)] - 1) < 0.01f, qPrintable(QString::number(out[2 * (2048 + 12000)])));
		float again = 0;
		for (int i = 2048 + 12100; i < 40000; ++i) again = std::max(again, std::abs(out[size_t(2 * i)]));
		QVERIFY2(again < 1e-3f, qPrintable(QString::number(again)));
	}
	/* Pitch: an octave up, down, and none, by a tone's crossings. */
	for (const auto &[param, hz] : { std::pair<float, double>{ 1.0f, 880 }, { 0.0f, 220 }, { 0.5f, 440 } }) {
		snurra_fx fx(R);
		fx.set_kind(snurra_fx::pitch);
		fx.set_amount(1);
		fx.set_param(param);
		fx.set_on(true);
		const std::vector<float> out = run(fx, tone(2 * R, 440, 0.5f));
		const double heard = crossings(out, R, 2 * R) / 2.0;
		QVERIFY2(std::abs(heard - hz) < hz * 0.05, qPrintable(QStringLiteral("at %1: %2 Hz of %3").arg(param).arg(heard).arg(hz)));
	}
	/* Build: a bass as it was at first, gone after its four beats, under
	 * the noise that has come. */
	{
		snurra_fx fx(R);
		fx.set_kind(snurra_fx::build);
		fx.set_beats(1);
		fx.set_amount(1);
		fx.set_on(true);
		const std::vector<float> out = run(fx, tone(3 * R, 80, 0.5f));
		float early = 0, late = 0;
		for (int i = 2000; i < 6000; ++i) early = std::max(early, std::abs(out[size_t(2 * i)]));
		for (int i = R * 5 / 2; i < 3 * R; ++i) late = std::max(late, std::abs(out[size_t(2 * i)]));
		QVERIFY2(early > 0.4f && late < 0.25f && late > 0.1f, qPrintable(QStringLiteral("early %1, late %2").arg(early).arg(late)));
		QVERIFY(crossings(out, R * 5 / 2, 3 * R) > 20 * crossings(out, 2000, 2000 + R / 10));
	}
	/* The drum pads: each heard over silence, a kick low and a hi-hat
	 * high by how often they cross, all gone in half a second. */
	{
		int crossed[snurra_fx::HITS] = {};
		for (int h = 0; h < snurra_fx::HITS; ++h) {
			snurra_fx fx(R);
			fx.hit(snurra_fx::hit_t(h));
			const std::vector<float> out = run(fx, std::vector<float>(2 * R, 0.0f));
			double power = 0;
			for (int i = 0; i < R / 10; ++i) power += double(out[size_t(2 * i)]) * out[size_t(2 * i)];
			QVERIFY2(power / (R / 10) > 1e-4, qPrintable(QStringLiteral("hit %1: %2").arg(h).arg(power)));
			crossed[h] = crossings(out, 0, R / 10);
			float after = 0;
			for (int i = R * 6 / 10; i < R; ++i) after = std::max(after, std::abs(out[size_t(2 * i)]));
			QCOMPARE(after, 0.0f);
			QVERIFY(!fx.active());
		}
		QVERIFY2(crossed[snurra_fx::kick] < 30 && crossed[snurra_fx::hat] > 300,
		         qPrintable(QStringLiteral("kick %1, hat %2").arg(crossed[snurra_fx::kick]).arg(crossed[snurra_fx::hat])));
	}
	/* Off: each kind, turned on and off again, then passes the sound by
	 * exactly once it has faded and its tail has gone. */
	for (int k = 1; k < snurra_fx::KINDS; ++k) {
		snurra_fx fx(R);
		fx.set_kind(snurra_fx::kind_t(k));
		fx.set_amount(1);
		/* A tail rings on until it is under hearing: seconds, for an
		 * echo feeding back at 0.6. */
		const int seconds = snurra_fx::trails(snurra_fx::kind_t(k)) ? 12 : 4;
		std::vector<float> in = tone(seconds * R, 330, 0.5f);
		const std::vector<float> out = run(fx, in, [&fx](int frame) { fx.set_on(frame >= 4800 && frame < 9600); });
		for (int i = (seconds - 1) * R; i < seconds * R; ++i)
			if (out[size_t(2 * i)] != in[size_t(2 * i)]) QFAIL(qPrintable(QStringLiteral("%1 still heard off at %2").arg(snurra_fx::word(snurra_fx::kind_t(k))).arg(i)));
		QVERIFY(!fx.active());
		QCOMPARE(snurra_fx::kind_named(snurra_fx::word(snurra_fx::kind_t(k))), snurra_fx::kind_t(k));
	}
#else
	QSKIP("built without effects (CONFIG_SNURRA_FX)");
#endif
}

/*
 * The unit after a deck's fader (deck.h), as a DJM's beat effects sit: a
 * tenth of a second of tone, the deck stopped just after it, and the
 * echo a quarter second on still heard -- where without it, silence.
 */
void deck_test::a_decks_echo_rings_on_after_it_stops() {
#ifdef CONFIG_SNURRA_FX
	const QByteArray wav = wav_of(RATE * 2, [](int i) { return i < RATE / 10 ? int(12000 * std::sin(2 * M_PI * 1000.0 * i / RATE)) : 0; });
	/* Without the echo and with it, the deck stopped; then both with a
	 * hand put on the record and held still, as a scratch begins. */
	float heard[4] = {};
	for (int way = 0; way < 4; ++way) {
		const bool with = way & 1, by_hand = way & 2;
		auto bytes = std::make_shared<memory_bytes>(wav);
		bytes->arrive(0, wav.size());
		snurra_deck::start_t start = start_for(bytes, QStringLiteral("burst.wav"));
		start.history_seconds = 5;
		snurra_deck deck(start);
		if (with) {
			deck.set_beat_grid(0, RATE / 2.0);   /* 120 BPM */
			snurra_fx &fx = deck.fx();
			fx.set_kind(snurra_fx::echo);
			fx.set_beats(0.5f);   /* a quarter second */
			fx.set_amount(1);
			fx.set_on(true);
		}
		int64_t present = snurra_clock_us();
		std::vector<rendered_t> blocks = play(deck, present, 2000, [](const std::vector<rendered_t> &b) { return b.back().advanced > 0; });
		QVERIFY2(blocks.back().advanced > 0, "the deck never played");
		/* From its first frame: stopped at 0.15 s, then a second more. */
		std::vector<float> after(blocks.back().samples);
		while (int(after.size() / 2) < RATE * 3 / 20) {
			const rendered_t block = render(deck, present);
			after.insert(after.end(), block.samples.begin(), block.samples.end());
		}
		if (by_hand) {
			deck.set_hand(RATE * 3 / 20);
			deck.hold(true);
		} else {
			deck.set_playing(false);
		}
		while (int(after.size() / 2) < RATE * 6 / 5) {
			const rendered_t block = render(deck, present);
			after.insert(after.end(), block.samples.begin(), block.samples.end());
		}
		for (int i = RATE * 27 / 100; i < RATE * 33 / 100; ++i) heard[way] = std::max(heard[way], std::abs(after[size_t(2 * i)]));
	}
	for (int way = 0; way < 4; way += 2) {
		QVERIFY2(heard[way] < 1e-4f, qPrintable(QStringLiteral("way %1 without: %2").arg(way).arg(heard[way])));
		QVERIFY2(heard[way + 1] > 0.1f, qPrintable(QStringLiteral("way %1 with the echo: %2").arg(way).arg(heard[way + 1])));
	}
#else
	QSKIP("built without effects (CONFIG_SNURRA_FX)");
#endif
}

/*
 * The rest of what DJ mixers and programs have, and an RMX-1000's scenes
 * (fx.h; the holder, 2026-12-10: "all the standard ones and RMX-1000
 * style features"), each by what it does to a signal made for it.
 */
void deck_test::the_units_and_the_scenes_do_what_they_say() {
#ifdef CONFIG_SNURRA_FX
	constexpr int R = 48000;
	constexpr double BEAT = 24000;
	auto run = [](snurra_fx &fx, std::vector<float> in, const std::function<void(int frame)> &at = {}) {
		for (int from = 0; from < int(in.size() / 2); from += 256) {
			if (at) at(from);
			const int n = std::min(256, int(in.size() / 2) - from);
			fx.process(in.data() + 2 * from, n, BEAT, from / BEAT);
		}
		return in;
	};
	auto tone = [](int frames, double hz, float level, int until = INT_MAX) {
		std::vector<float> made(size_t(2 * frames));
		for (int i = 0; i < frames && i < until; ++i) made[size_t(2 * i)] = made[size_t(2 * i + 1)] = level * float(std::sin(2 * M_PI * hz * i / R));
		return made;
	};
	auto crossings = [](const std::vector<float> &v, int from, int to) {
		int n = 0;
		for (int i = from + 1; i < to; ++i) n += (v[size_t(2 * i - 2)] < 0) != (v[size_t(2 * i)] < 0);
		return n;
	};
	/* How much of `hz` is in a side over [from, to). */
	auto part = [](const std::vector<float> &v, double hz, int from, int to, int side = 0) {
		double re = 0, im = 0;
		for (int i = from; i < to; ++i) {
			re += v[size_t(2 * i + side)] * std::cos(2 * M_PI * hz * i / R);
			im += v[size_t(2 * i + side)] * std::sin(2 * M_PI * hz * i / R);
		}
		return 2 * std::hypot(re, im) / (to - from);
	};
	auto unit = [](snurra_fx &fx, snurra_fx::kind_t kind, float amount, float beats, float param) {
		fx.set_kind(kind);
		fx.set_amount(amount);
		fx.set_beats(beats);
		fx.set_param(param);
		fx.set_on(true);
	};
	{
		/* Tremolo, a beat long: whole at its quarter, gone at three. */
		snurra_fx fx(R);
		unit(fx, snurra_fx::tremolo, 1, 1, 0);
		const std::vector<float> out = run(fx, tone(3 * R, 1000, 0.5f));
		const double up = part(out, 1000, 48000 + 5800, 48000 + 6200), down = part(out, 1000, 48000 + 17800, 48000 + 18200);
		QVERIFY2(std::abs(up - 0.5) < 0.02 && down < 0.02, qPrintable(QStringLiteral("tremolo %1, %2").arg(up).arg(down)));
	}
	{
		/* Auto-pan, all the way: to one side, then the other, as loud. */
		snurra_fx fx(R);
		unit(fx, snurra_fx::autopan, 1, 1, 1);
		const std::vector<float> out = run(fx, tone(3 * R, 1000, 0.5f));
		const double l1 = part(out, 1000, 53800, 54200), r1 = part(out, 1000, 53800, 54200, 1);
		const double l2 = part(out, 1000, 65800, 66200), r2 = part(out, 1000, 65800, 66200, 1);
		QVERIFY2(l1 < 0.02 && r1 > 0.6 && l2 > 0.6 && r2 < 0.02, qPrintable(QStringLiteral("pan %1 %2, %3 %4").arg(l1).arg(r1).arg(l2).arg(r2)));
	}
	{
		/* Slicer, backwards: a ramp's steps of a beat's quarter come four
		 * to one, the last first -- frames of the window before where
		 * the step has not been heard yet. */
		snurra_fx fx(R);
		unit(fx, snurra_fx::slicer, 1, 0.25f, 0.3f);
		std::vector<float> ramp(2 * 60000);
		for (int i = 0; i < 60000; ++i) ramp[size_t(2 * i)] = ramp[size_t(2 * i + 1)] = float(i) / 100000;
		const std::vector<float> out = run(fx, ramp);
		const int at = 24000;   /* the second window: steps of 6000 */
		const int expect[4] = { at + 3 * 6000 - 24000, at + 2 * 6000 - 24000, at + 1 * 6000, at };
		for (int step = 0; step < 4; ++step) {
			const int frame = at + step * 6000 + 3000;
			const double heard = out[size_t(2 * frame)] * 100000.0;
			QVERIFY2(std::abs(heard - (expect[step] + 3000)) < 3, qPrintable(QStringLiteral("step %1: frame %2, meant %3").arg(step).arg(heard).arg(expect[step] + 3000)));
		}
	}
	{
		/* Helix: what comes round is lower each time; a scene's spiral up,
		 * turned as it rings, higher, and down lower. */
		snurra_fx fx(R);
		unit(fx, snurra_fx::helix, 1, 1, 0.8f);
		std::vector<float> out = run(fx, tone(4 * R, 1000, 0.5f, 20000));
		const double heard = crossings(out, 30000, 40000) / 2.0 / 10000 * R;
		QVERIFY2(heard < 960 && heard > 700, qPrintable(QStringLiteral("helix %1 Hz").arg(heard)));
		for (const auto &[kind, up] : { std::pair{ snurra_fx::spiral_up, true }, { snurra_fx::spiral_down, false } }) {
			snurra_fx spiral(R);
			unit(spiral, kind, 0.5f, 0.5f, 1);
			out = run(spiral, tone(2 * R, 1000, 0.5f), [&spiral](int frame) { spiral.set_amount(std::min(1.0f, 0.5f + 0.5f * float(frame) / R)); });
			const double moved = part(out, 1000, R / 2, R), all = std::sqrt(2.0) * [&out] {
				double sum = 0;
				for (int i = R / 2; i < R; ++i) sum += double(out[size_t(2 * i)]) * out[size_t(2 * i)];
				return std::sqrt(sum / (R / 2));
			}();
			double above = 0, below = 0;
			for (double hz = 1020; hz < 1500; hz += 4) above = std::max(above, part(out, hz, R / 2, R));
			for (double hz = 980; hz > 500; hz -= 4) below = std::max(below, part(out, hz, R / 2, R));
			QVERIFY2(all > moved && (up ? above > 2 * below : below > 2 * above),
			         qPrintable(QStringLiteral("%1: above %2, below %3").arg(QLatin1String(snurra_fx::word(kind))).arg(above).arg(below)));
		}
	}
	{
		/* Mobius: a tone with no seam where its octaves hand over. */
		snurra_fx fx(R);
		unit(fx, snurra_fx::mobius, 1, 0.25f, 1);
		const std::vector<float> out = run(fx, std::vector<float>(size_t(2 * 4 * R), 0.0f));
		double bend = 0, power = 0;
		for (int i = R / 10; i < 4 * R; ++i) {
			bend = std::max(bend, std::abs(double(out[size_t(2 * i)]) - 2 * out[size_t(2 * i - 2)] + out[size_t(2 * i - 4)]));
			power += double(out[size_t(2 * i)]) * out[size_t(2 * i)];
		}
		QVERIFY2(power / (4 * R) > 1e-3 && bend < 0.06, qPrintable(QStringLiteral("power %1, sharpest bend %2").arg(power / (4 * R)).arg(bend)));
	}
	{
		/* Shimmer: a tail an octave above what went in, which a reverb's
		 * has nothing of. */
		double octave[2] = {};
		for (int which = 0; which < 2; ++which) {
			snurra_fx fx(R);
			unit(fx, which ? snurra_fx::shimmer : snurra_fx::reverb, 1, 1, 0.5f);
			const std::vector<float> out = run(fx, tone(2 * R, 500, 0.5f, R / 2));
			for (double hz = 960; hz < 1040; hz += 2) octave[which] = std::max(octave[which], part(out, hz, R * 6 / 10, R));
		}
		QVERIFY2(octave[1] > 10 * octave[0] && octave[1] > 1e-3, qPrintable(QStringLiteral("octave: reverb %1, shimmer %2").arg(octave[0]).arg(octave[1])));
	}
	{
		/* Noise gate at its middle, some -32 dB: a loud tone by, a quiet
		 * one not. */
		snurra_fx fx(R);
		unit(fx, snurra_fx::noise_gate, 1, 1, 0.5f);
		std::vector<float> in = tone(2 * R, 500, 0.5f);
		for (int i = R; i < 2 * R; ++i) in[size_t(2 * i)] = in[size_t(2 * i + 1)] *= 0.01f;
		const std::vector<float> out = run(fx, in);
		const double loud = part(out, 500, R / 2, R), quiet = part(out, 500, R * 3 / 2, 2 * R);
		QVERIFY2(loud > 0.49 && quiet < 1e-4, qPrintable(QStringLiteral("gate %1, %2").arg(loud).arg(quiet)));
	}
	/* Wah, vowel, chorus: another sound, and none running away. */
	for (const snurra_fx::kind_t kind : { snurra_fx::wah, snurra_fx::vowel, snurra_fx::chorus }) {
		snurra_fx fx(R);
		unit(fx, kind, 1, 2, 0.5f);
		std::vector<float> in(size_t(2 * 2 * R));
		for (int i = 0; i < 2 * R; ++i) in[size_t(2 * i)] = in[size_t(2 * i + 1)] = float(i % 400) / 400 - 0.5f;
		const std::vector<float> out = run(fx, in);
		double differ = 0, most = 0, power = 0;
		for (size_t i = size_t(R); i < out.size(); ++i) {
			differ += std::abs(out[i] - in[i]);
			most = std::max(most, double(std::abs(out[i])));
			power += double(out[i]) * out[i];
		}
		QVERIFY2(differ / out.size() > 0.02 && most < 1.6 && power / out.size() > 1e-3,
		         qPrintable(QStringLiteral("%1: %2, %3, %4").arg(QLatin1String(snurra_fx::word(kind))).arg(differ / out.size()).arg(most).arg(power / out.size())));
	}
	/*
	 * The scenes: none of the amount is the sound untouched, sample for
	 * sample; all of it is the scene whole; and turned off, the sound is
	 * itself again once what rang of it is gone.
	 */
	for (int k = snurra_fx::bpf_echo; k < snurra_fx::KINDS; ++k) {
		const snurra_fx::kind_t kind = snurra_fx::kind_t(k);
		const QString word = QLatin1String(snurra_fx::word(kind));
		std::vector<float> in = tone(2 * R, 60, 0.2f);
		const std::vector<float> treble = tone(2 * R, 8000, 0.2f);
		for (size_t i = 0; i < in.size(); ++i) in[i] += treble[i];
		{
			snurra_fx fx(R);
			unit(fx, kind, 0, 0.5f, 0.5f);
			const std::vector<float> out = run(fx, in);
			for (size_t i = 0; i < out.size(); ++i) QVERIFY2(std::abs(out[i] - in[i]) < 1e-6f, qPrintable(word));
		}
		snurra_fx fx(R);
		unit(fx, kind, 1, 0.5f, 0);
		std::vector<float> out = run(fx, in);
		const double low = part(out, 60, R, 2 * R) / 0.2, high = part(out, 8000, R, 2 * R) / 0.2;
		qInfo("%s: the lows %.2f, the highs %.2f", qPrintable(word), low, high);
		if (kind == snurra_fx::hpf_echo) QVERIFY2(low < 0.05 && high > 0.5, qPrintable(word));
		if (kind == snurra_fx::lpf_echo) QVERIFY2(high < 0.05 && low > 0.5, qPrintable(word));
		if (kind == snurra_fx::bpf_echo) QVERIFY2(low < 0.05, qPrintable(word));
		if (kind == snurra_fx::crush_echo) QVERIFY2(std::abs(high - 1) > 0.1, qPrintable(word));
		/* An echo alone at the end of its knob: what is played now is not
		 * heard until it comes round. */
		if (kind == snurra_fx::echo_up) {
			snurra_fx echo(R);
			unit(echo, kind, 1, 1, 0);
			std::vector<float> click(size_t(2 * 2 * R), 0.0f);
			click[2 * R / 2] = click[2 * R / 2 + 1] = 1;
			out = run(echo, click);
			QVERIFY2(std::abs(out[2 * R / 2]) < 0.05f, qPrintable(word));
			float back = 0;
			for (int i = R / 2 + 23900; i < R / 2 + 24100; ++i) back = std::max(back, std::abs(out[size_t(2 * i)]));
			QVERIFY2(back > 0.3f, qPrintable(QStringLiteral("%1 came back %2").arg(word).arg(back)));
		}
		for (float v : out) QVERIFY2(std::abs(v) < 4, qPrintable(word));
	}
#else
	QSKIP("built without effects (CONFIG_SNURRA_FX)");
#endif
}

/*
 * An effect on a part of the sound alone (an RMX-1000's isolate section, a
 * DJM's "FX frequency"): a gate on the highs over a bass left whole, and
 * a roll of it; all the parts asked for, or the effect off, the sound goes
 * by sample for sample.
 */
void deck_test::an_effect_works_on_the_part_of_the_sound_it_is_asked_for() {
#ifdef CONFIG_SNURRA_FX
	constexpr int R = 48000;
	constexpr double BEAT = 24000;
	std::vector<float> in(size_t(2 * 3 * R));
	for (int i = 0; i < 3 * R; ++i) in[size_t(2 * i)] = in[size_t(2 * i + 1)] = float(0.3 * std::sin(2 * M_PI * 60.0 * i / R) + 0.3 * std::sin(2 * M_PI * 9000.0 * i / R));
	auto part = [](const std::vector<float> &v, double hz, int from, int to) {
		double re = 0, im = 0;
		for (int i = from; i < to; ++i) {
			re += v[size_t(2 * i)] * std::cos(2 * M_PI * hz * i / R);
			im += v[size_t(2 * i)] * std::sin(2 * M_PI * hz * i / R);
		}
		return 2 * std::hypot(re, im) / (to - from);
	};
	auto run = [&](snurra_fx &fx, int off_at) {
		std::vector<float> out = in;
		for (int from = 0; from < 3 * R; from += 700) {   /* longer than it works on at once */
			if (from >= off_at) fx.set_on(false);
			const int n = std::min(700, 3 * R - from);
			fx.process(out.data() + 2 * from, n, BEAT, from / BEAT);
		}
		return out;
	};
	snurra_fx fx(R);
	fx.set_kind(snurra_fx::gate);
	fx.set_param(0.5f);
	fx.set_beats(1);
	fx.set_amount(1);
	fx.set_bands(snurra_fx::HIGH);
	fx.set_on(true);
	const std::vector<float> out = run(fx, 2 * R);
	/* The gate open its first half beat, shut its second. */
	const double open = part(out, 9000, R + 3000, R + 9000), shut = part(out, 9000, R + 15000, R + 21000);
	const double bass_open = part(out, 60, R + 1600, R + 10400), bass_shut = part(out, 60, R + 13600, R + 22400);
	QVERIFY2(open > 0.28 && shut < 0.01, qPrintable(QStringLiteral("highs %1, %2").arg(open).arg(shut)));
	QVERIFY2(std::abs(bass_open - 0.3) < 0.02 && std::abs(bass_shut - 0.3) < 0.02, qPrintable(QStringLiteral("bass %1, %2").arg(bass_open).arg(bass_shut)));
	/* Off: exactly itself within a tenth of a second, and no seam where
	 * the split came and went. */
	for (int i = 2 * R + R / 10; i < 3 * R; ++i) QCOMPARE(out[size_t(2 * i)], in[size_t(2 * i)]);
	double step = 0, own = 0;
	for (int i = 2 * R - 1000; i < 2 * R + 4000; ++i) {
		step = std::max(step, std::abs(double(out[size_t(2 * i + 2)]) - out[size_t(2 * i)]));
		own = std::max(own, std::abs(double(in[size_t(2 * i + 2)]) - in[size_t(2 * i)]));
	}
	QVERIFY2(step < own * 1.15, qPrintable(QStringLiteral("a step of %1, the sound's own %2").arg(step).arg(own)));
	/* Half of the highs given it: half of them cut, the bass as it was. */
	fx.set_share(2, 0.5f);
	fx.set_on(true);
	const std::vector<float> halved = run(fx, 2 * R);
	const double half = part(halved, 9000, R + 15000, R + 21000);
	QVERIFY2(std::abs(half - 0.15) < 0.015, qPrintable(QString::number(half)));
	fx.set_share(2, 1);
	/* A setting a render takes too. */
	QCOMPARE(fx.settings().shares[0], 0.0f);
	QCOMPARE(fx.settings().shares[2], 1.0f);
#else
	QSKIP("built without effects (CONFIG_SNURRA_FX)");
#endif
}

/*
 * A roll of a quarter held, slid to an eighth, then to a half beat: each
 * goes round from where the first began, the longer one's later part what
 * had been played meanwhile.
 */
void deck_test::a_held_roll_is_slid_to_another_length() {
#ifdef CONFIG_SNURRA_FX
	constexpr int R = 48000, BEAT = 24000, PIECE = 240;
	snurra_fx fx(R);
	fx.set_kind(snurra_fx::roll);
	fx.set_amount(1);
	fx.set_beats(0.25f);
	int at = 0;
	auto run = [&](int frames) {
		std::vector<float> out;
		for (const int until = at + frames; at < until; at += PIECE) {
			std::vector<float> io(PIECE * 2);
			for (int i = 0; i < PIECE * 2; ++i) io[size_t(i)] = float(at + i / 2) / 1e6f;   /* each frame its own number */
			fx.process(io.data(), PIECE, BEAT, double(at) / BEAT);
			out.insert(out.end(), io.begin(), io.end());
		}
		return out;
	};
	auto goes_round = [&](const std::vector<float> &out, int first, int length) {
		/* Past the glide in: which frame each is, and that they go round. */
		for (int i = 1000; i < int(out.size() / 2); ++i) {
			const int frame = int(std::lround(double(out[size_t(2 * i)]) * 1e6));
			const int want = first + (at - int(out.size() / 2) + i - first) % length;
			if (std::abs(frame - want) > 1) {
				qWarning("at %d frame %d, not %d", i, frame, want);
				return false;
			}
		}
		return true;
	};
	run(BEAT);
	fx.set_on(true);
	QVERIFY(goes_round(run(BEAT * 2), BEAT, BEAT / 4));
	fx.set_beats(0.125f);
	QVERIFY(goes_round(run(BEAT), BEAT, BEAT / 8));
	fx.set_beats(0.5f);
	QVERIFY(goes_round(run(BEAT * 2), BEAT, BEAT / 2));
#else
	QSKIP("built without effects (CONFIG_SNURRA_FX)");
#endif
}

/* A standing filter at its middle, some 632 Hz: far under it, at it and
 * far over it, with the peak a half and whole. */
/*
 * A deck's stems (project.md sec 3e): a stem file played as its mix, its
 * stems read beside it. Mix = a 440 Hz tone + a 1 kHz one; stem 1 the
 * first, stem 2 the second, 3 and 4 silent. All on, the mix as it is; stem
 * 1 off, the 440 gone -- taken from what plays now, not half a second of
 * read-ahead later -- and the 1 kHz as loud as before; on again, back.
 */
void deck_test::a_stem_turned_off_leaves_the_track_without_it() {
	if (!m_ffmpeg) QSKIP("no ffmpeg");
	const QString path = m_dir.filePath(QStringLiteral("two.stem.mka"));
	const QString a = QStringLiteral("0.3*sin(2*PI*440*t)"), b = QStringLiteral("0.3*sin(2*PI*1000*t)");
	/* And in the mix alone, as Demucs's stems never sum to it exactly:
	 * what no stem was given. */
	const QString none = QStringLiteral("0.2*sin(2*PI*2500*t)");
	QStringList args{ "-nostdin", "-hide_banner", "-loglevel", "error", "-y" };
	for (const QString &one : { a + QLatin1Char('+') + b + QLatin1Char('+') + none, a, b, QStringLiteral("0"), QStringLiteral("0") })
		args << "-f" << "lavfi" << "-i" << QStringLiteral("aevalsrc=%1|%1:s=48000:d=4").arg(one);
	for (int k = 0; k < 5; ++k) args << "-map" << QString::number(k);
	const QStringList names{ "drums", "bass", "other", "vocals" };
	for (int k = 0; k < 4; ++k) args << QStringLiteral("-metadata:s:a:%1").arg(k + 1) << QStringLiteral("title=") + names[k];
	args << "-c:a" << "flac" << path;
	QProcess encode;
	encode.start(QStandardPaths::findExecutable(QStringLiteral("ffmpeg")), args);
	QVERIFY(encode.waitForFinished(30000) && encode.exitCode() == 0);
	QCOMPARE(snurra_stem_names(path), names);

	snurra_deck::start_t start;
	start.source = path;
	start.stems = path;
	start.rate = RATE;
	start.playing = true;
	snurra_deck deck(start);
	QTRY_COMPARE_WITH_TIMEOUT(deck.stem_count(), 4, 5000);
	int64_t present = snurra_clock_us();
	/* The left channel of the next tenth of a second played, as much of
	 * each tone as is in it. */
	double rest = 0;
	auto tones = [&](double &low, double &high) {
		std::vector<float> left;
		play(deck, present, 400, [&](const std::vector<rendered_t> &blocks) {
			for (size_t i = 0; i < blocks.back().samples.size(); i += 2)
				if (blocks.back().advanced) left.push_back(blocks.back().samples[i]);
			return left.size() >= 4800;
		});
		auto goertzel = [&](double hz) {
			const double w = 2 * M_PI * hz / RATE, c = 2 * std::cos(w);
			double s1 = 0, s2 = 0;
			for (size_t i = 0; i < 4800 && i < left.size(); ++i) {
				const double s0 = left[i] + c * s1 - s2;
				s2 = s1;
				s1 = s0;
			}
			return 2 * std::sqrt(std::max(0.0, s1 * s1 + s2 * s2 - c * s1 * s2)) / 4800;
		};
		low = goertzel(440);
		high = goertzel(1000);
		rest = goertzel(2500);
	};
	double low = 0, high = 0;
	tones(low, high);   /* past the start's rise */
	tones(low, high);
	QVERIFY2(low > 0.25 && high > 0.25, qPrintable(QStringLiteral("all on: %1 %2").arg(low).arg(high)));
	const double was = high;
	deck.set_stem_level(0, 0);
	QCOMPARE(deck.stem_level(0), 0.0f);
	/* The 10 ms move, then a tenth of a second without it. */
	play(deck, present, 2, [](const std::vector<rendered_t> &) { return false; });
	tones(low, high);
	QVERIFY2(low < 0.01, qPrintable(QStringLiteral("440 Hz left at %1").arg(low)));
	QVERIFY2(std::abs(high - was) < 0.02, qPrintable(QStringLiteral("1 kHz at %1, was %2").arg(high).arg(was)));
	QVERIFY2(rest > 0.13, qPrintable(QStringLiteral("what no stem has went with one cut: %1").arg(rest)));
	/* Every one off: silence, what no stem has gone too (it played on:
	 * the holder, 2026-12-15, "there is still some left when switching
	 * off all 4"). */
	for (int k = 0; k < 4; ++k) deck.set_stem_level(k, 0);
	play(deck, present, 2, [](const std::vector<rendered_t> &) { return false; });
	tones(low, high);
	QVERIFY2(low < 0.01 && high < 0.01 && rest < 0.01, qPrintable(QStringLiteral("all off: %1 %2 %3").arg(low).arg(high).arg(rest)));
	/* One back alone: it, and a quarter of what no stem has. */
	deck.set_stem_level(1, 1);
	play(deck, present, 2, [](const std::vector<rendered_t> &) { return false; });
	tones(low, high);
	QVERIFY2(high > 0.25 && low < 0.01 && std::abs(rest - 0.05) < 0.01, qPrintable(QStringLiteral("1 kHz alone: %1 %2 %3").arg(high).arg(low).arg(rest)));
	for (int k = 0; k < 4; ++k) deck.set_stem_level(k, 1);
	play(deck, present, 2, [](const std::vector<rendered_t> &) { return false; });
	tones(low, high);
	QVERIFY2(low > 0.25, qPrintable(QStringLiteral("440 Hz back at only %1").arg(low)));

	/* No stems asked: none read. */
	snurra_deck::start_t plain = start;
	plain.stems.clear();
	snurra_deck without(plain);
	QTRY_VERIFY_WITH_TIMEOUT(without.opened(), 5000);
	QCOMPARE(without.stem_count(), 0);
	QVERIFY(!without.attach_stems(path));   /* no room kept for them */

	/* Given while it plays -- a track separated after it was loaded --
	 * from the next block read, the mix heard whole until then. */
	snurra_deck::start_t later = plain;
	later.stems_room = true;
	snurra_deck given(later);
	QTRY_VERIFY_WITH_TIMEOUT(given.opened(), 5000);
	present = snurra_clock_us();
	auto given_tones = [&](double &low, double &high) {
		std::vector<float> left;
		play(given, present, 400, [&](const std::vector<rendered_t> &blocks) {
			for (size_t i = 0; i < blocks.back().samples.size(); i += 2)
				if (blocks.back().advanced) left.push_back(blocks.back().samples[i]);
			return left.size() >= 4800;
		});
		auto goertzel = [&](double hz) {
			const double w = 2 * M_PI * hz / RATE, c = 2 * std::cos(w);
			double s1 = 0, s2 = 0;
			for (size_t i = 0; i < 4800 && i < left.size(); ++i) {
				const double s0 = left[i] + c * s1 - s2;
				s2 = s1;
				s1 = s0;
			}
			return 2 * std::sqrt(std::max(0.0, s1 * s1 + s2 * s2 - c * s1 * s2)) / 4800;
		};
		low = goertzel(440);
		high = goertzel(1000);
	};
	given_tones(low, high);
	given.set_stem_level(0, 0);   /* no stems yet: nothing to turn off */
	given_tones(low, high);
	QVERIFY2(low > 0.25, qPrintable(QStringLiteral("440 Hz before the stems at %1").arg(low)));
	QVERIFY(given.attach_stems(path));
	QTRY_COMPARE_WITH_TIMEOUT(given.stem_count(), 4, 5000);
	QVERIFY(!given.attach_stems(path));   /* has them */
	/* Read into what was read ahead already, two seconds of it: gone
	 * within half of one, the moment its reader needs besides. */
	for (int i = 0; i < 5; ++i) given_tones(low, high);
	QVERIFY2(low < 0.01, qPrintable(QStringLiteral("440 Hz left at %1 with its stem given and off").arg(low)));
	QVERIFY2(high > 0.25, qPrintable(QStringLiteral("1 kHz at %1").arg(high)));
}

/*
 * Serato's stem FX: a stem sent to the deck's effects goes through them,
 * the rest of the track by them dry. A high-pass at its top silences
 * whatever it is given: on the whole deck both tones go; with the 440 Hz
 * stem sent, that one alone; with the 1 kHz one, that one. Again off the
 * track's tempo with key lock, through the stretch, which carries the
 * sent part beside the whole.
 */
void deck_test::a_stem_sent_to_the_effects_goes_through_them_alone() {
#ifdef CONFIG_SNURRA_FX
	if (!m_ffmpeg) QSKIP("no ffmpeg");
	const QString path = m_dir.filePath(QStringLiteral("sent.stem.mka"));
	const QString a = QStringLiteral("0.3*sin(2*PI*440*t)"), b = QStringLiteral("0.3*sin(2*PI*1000*t)");
	QStringList args{ "-nostdin", "-hide_banner", "-loglevel", "error", "-y" };
	for (const QString &one : { a + QLatin1Char('+') + b, a, b, QStringLiteral("0"), QStringLiteral("0") })
		args << "-f" << "lavfi" << "-i" << QStringLiteral("aevalsrc=%1|%1:s=48000:d=8").arg(one);
	for (int k = 0; k < 5; ++k) args << "-map" << QString::number(k);
	const QStringList names{ "drums", "bass", "other", "vocals" };
	for (int k = 0; k < 4; ++k) args << QStringLiteral("-metadata:s:a:%1").arg(k + 1) << QStringLiteral("title=") + names[k];
	args << "-c:a" << "flac" << path;
	QProcess encode;
	encode.start(QStandardPaths::findExecutable(QStringLiteral("ffmpeg")), args);
	QVERIFY(encode.waitForFinished(30000) && encode.exitCode() == 0);

	snurra_deck::start_t start;
	start.source = path;
	start.stems = path;
	start.rate = RATE;
	start.playing = true;
	snurra_deck deck(start);
	QTRY_COMPARE_WITH_TIMEOUT(deck.stem_count(), 4, 5000);
	snurra_fx &filter = deck.fx(0);
	filter.set_kind(snurra_fx::high_pass);
	filter.set_amount(1);
	filter.set_param(1);
	filter.set_extra(0);
	int64_t present = snurra_clock_us();
	auto tones = [&](double &low, double &high) {
		std::vector<float> left;
		/* A fifth of a second for the moves to settle, then a tenth. */
		play(deck, present, 400, [&](const std::vector<rendered_t> &blocks) {
			for (size_t i = 0; i < blocks.back().samples.size(); i += 2)
				if (blocks.back().advanced) left.push_back(blocks.back().samples[i]);
			return left.size() >= 9600 + 4800;
		});
		auto goertzel = [&](double hz) {
			const double w = 2 * M_PI * hz / RATE, c = 2 * std::cos(w);
			double s1 = 0, s2 = 0;
			for (size_t i = 9600; i < 9600 + 4800 && i < left.size(); ++i) {
				const double s0 = left[i] + c * s1 - s2;
				s2 = s1;
				s1 = s0;
			}
			return 2 * std::sqrt(std::max(0.0, s1 * s1 + s2 * s2 - c * s1 * s2)) / 4800;
		};
		low = goertzel(440);
		high = goertzel(1000);
	};
	auto heard = [&] {
		double low = 0, high = 0;
		tones(low, high);
		return QStringLiteral("%1 %2").arg(low > 0.2 ? "440" : low < 0.03 ? "-" : "?").arg(high > 0.2 ? "1k" : high < 0.03 ? "-" : "?");
	};
	for (bool stretched : { false, true }) {
		if (stretched) {
			deck.set_key_lock(true);
			deck.set_tempo(1.06f);
		}
		filter.set_on(false);
		deck.set_stem_fx(0, false);
		deck.set_stem_fx(1, false);
		QCOMPARE(heard(), QStringLiteral("440 1k"));
		filter.set_on(true);
		QCOMPARE(heard(), QStringLiteral("- -"));   /* the whole deck through it */
		deck.set_stem_fx(0, true);
		QCOMPARE(heard(), QStringLiteral("- 1k"));  /* the 440 Hz stem alone */
		deck.set_stem_fx(0, false);
		deck.set_stem_fx(1, true);
		QCOMPARE(heard(), QStringLiteral("440 -"));
		/* Sent, but no effect on: the track whole. */
		filter.set_on(false);
		QCOMPARE(heard(), QStringLiteral("440 1k"));
	}
#else
	QSKIP("built without effects (CONFIG_SNURRA_FX)");
#endif
}

void deck_test::a_filter_stands_where_its_knob_says() {
#ifdef CONFIG_SNURRA_FX
	constexpr int R = 48000, PIECE = 480;
	auto heard = [](snurra_fx::kind_t kind, double hz, float peak) {
		snurra_fx fx(R);
		fx.set_kind(kind);
		fx.set_amount(1);
		fx.set_param(0.5f);
		fx.set_extra(peak);
		fx.set_on(true);
		double power = 0;
		for (int at = 0; at < R; at += PIECE) {
			std::vector<float> io(PIECE * 2);
			for (int i = 0; i < PIECE; ++i) io[size_t(2 * i)] = io[size_t(2 * i + 1)] = float(0.1 * std::sin(2 * M_PI * hz * (at + i) / R));
			fx.process(io.data(), PIECE, R / 2, -1);
			if (at < R / 2) continue;
			for (float one : io) power += double(one) * one;
		}
		return std::sqrt(power / R) / (0.1 * M_SQRT1_2);
	};
	const double under = 40, over = 10000, middle = 632.5;
	QVERIFY(std::abs(heard(snurra_fx::low_pass, under, 0.5f) - 1) < 0.05 && heard(snurra_fx::low_pass, over, 0.5f) < 0.02);
	QVERIFY(std::abs(heard(snurra_fx::high_pass, over, 0.5f) - 1) < 0.05 && heard(snurra_fx::high_pass, under, 0.5f) < 0.02);
	QVERIFY(heard(snurra_fx::band_pass, under, 0.5f) < 0.1 && heard(snurra_fx::band_pass, over, 0.5f) < 0.1);
	QVERIFY(std::abs(heard(snurra_fx::band_pass, middle, 0.5f) - 1) < 0.05);
	const double soft = heard(snurra_fx::low_pass, middle, 0), sharp = heard(snurra_fx::low_pass, middle, 1);
	QVERIFY2(soft < 0.7 && sharp > 4 && sharp < 6, qPrintable(QStringLiteral("%1 %2").arg(soft).arg(sharp)));
#else
	QSKIP("built without effects (CONFIG_SNURRA_FX)");
#endif
}

void deck_test::a_scenes_last_knob_is_its_noise_and_its_room() {
#ifdef CONFIG_SNURRA_FX
	constexpr int R = 48000, PIECE = 480;
	auto loud = [](snurra_fx::kind_t kind, float extra) {
		snurra_fx fx(R);
		fx.set_kind(kind);
		fx.set_amount(1);
		fx.set_extra(extra);
		fx.set_on(true);
		double power = 0;
		for (int at = 0; at < R * 2; at += PIECE) {
			std::vector<float> io(PIECE * 2);
			/* A click a half second, for the room; the noise needs none. */
			if (kind != snurra_fx::noise_up && at % (R / 2) == 0) io[0] = io[1] = 0.9f;
			fx.process(io.data(), PIECE, R / 2, -1);
			if (at < R || at % (R / 2) < PIECE * 2) continue;
			for (float one : io) power += double(one) * one;
		}
		return std::sqrt(power);
	};
	for (const snurra_fx::kind_t kind : { snurra_fx::noise_up, snurra_fx::reverb_up, snurra_fx::reverb_down }) {
		const double none = loud(kind, 0), made = loud(kind, 0.5f), all = loud(kind, 1);
		QVERIFY2(made > 0.01 && none < made * 0.2 && std::abs(all / made - 2) < 0.25,
		         qPrintable(QStringLiteral("%1: %2 %3 %4").arg(QLatin1String(snurra_fx::word(kind))).arg(none).arg(made).arg(all)));
		QVERIFY(snurra_fx::has_extra(kind));
	}
	QVERIFY(!snurra_fx::has_extra(snurra_fx::echo));
#else
	QSKIP("built without effects (CONFIG_SNURRA_FX)");
#endif
}

/*
 * A pad's own sound (2026-12-10): played sample for sample as it is, an
 * octave up in half the time; struck again in its middle, the one before
 * cut off without a click; a long one in the loop gone with the loop;
 * taken back, the pad's made sound again.
 */
void deck_test::a_drum_pad_plays_a_sound_of_ones_own() {
#ifdef CONFIG_SNURRA_FX
	constexpr int RATE = 48000, PIECE = 480;
	auto sample = std::make_shared<snurra_sample>();
	sample->rate = RATE;
	for (int i = 0; i < RATE; ++i) {
		const float v = 0.5f * float(std::cos(2 * M_PI * 100 * i / RATE));
		sample->frames.push_back(v);
		sample->frames.push_back(-v);
	}
	auto run = [](snurra_fx &fx, int frames) {
		std::vector<float> made(size_t(frames) * 2);
		for (int at = 0; at < frames; at += PIECE) fx.process(made.data() + 2 * at, PIECE, RATE / 2, -1);
		return made;
	};
	{
		snurra_fx fx(RATE);
		fx.set_sample(snurra_fx::clap, sample);
		fx.hit(snurra_fx::clap);
		const std::vector<float> made = run(fx, RATE + PIECE * 2);
		for (size_t i = 0; i < sample->frames.size(); ++i)
			if (std::abs(made[i] - sample->frames[i]) > 1e-6f) QFAIL(qPrintable(QStringLiteral("%1 is %2").arg(i).arg(double(made[i]))));
		for (size_t i = sample->frames.size(); i < made.size(); ++i) QCOMPARE(made[i], 0.0f);
		QVERIFY(!fx.active());
		/* An octave up: over in half the time. */
		fx.set_hit_pitch(2);
		fx.hit(snurra_fx::clap);
		const std::vector<float> high = run(fx, RATE);
		QVERIFY(std::abs(high[100 * 2] - sample->frames[200 * 2]) < 1e-4f);
		for (size_t i = size_t(RATE / 2 + 2) * 2; i < high.size(); ++i) QCOMPARE(high[i], 0.0f);
	}
	{
		/* Struck again where the first is at its trough: from -0.5 to
		 * 0.5 at once would be the click. */
		snurra_fx fx(RATE);
		fx.set_sample(snurra_fx::kick, sample);
		fx.hit(snurra_fx::kick);
		std::vector<float> made = run(fx, PIECE * 10);
		fx.hit(snurra_fx::kick);
		const std::vector<float> then = run(fx, PIECE * 10);
		made.insert(made.end(), then.begin(), then.end());
		/* The second's own start, a cosine's, is a step: what is measured
		 * is the first's end, so that start is taken away. */
		float most = 0;
		const size_t second = size_t(PIECE) * 10;
		for (size_t i = second - 4; i < second + 400; ++i) {
			auto left = [&](size_t frame) { return made[frame * 2] - (frame >= second ? sample->frames[(frame - second) * 2] : 0.0f); };
			most = std::max(most, std::abs(left(i + 1) - left(i)));
		}
		QVERIFY2(most < 0.03f, qPrintable(QString::number(double(most))));
	}
	{
		snurra_fx fx(RATE);
		fx.set_sample(snurra_fx::kick, sample);
		fx.set_loop(true);
		fx.hit(snurra_fx::kick);
		run(fx, RATE / 10);
		fx.set_loop(false);
		const std::vector<float> made = run(fx, RATE / 5);
		for (size_t i = size_t(RATE / 10) * 2; i < made.size(); ++i) QCOMPARE(made[i], 0.0f);
		/* Its own again. */
		fx.set_sample(snurra_fx::kick, nullptr);
		snurra_fx fresh(RATE);
		fx.hit(snurra_fx::kick);
		fresh.hit(snurra_fx::kick);
		QVERIFY(run(fx, RATE / 2) == run(fresh, RATE / 2));
	}
#else
	QSKIP("built without effects (CONFIG_SNURRA_FX)");
#endif
}

/*
 * The drums of an RMX-1000's X-pad: a pad held strikes at each step of
 * the beat, on its frame; with the loop on what is struck comes round
 * every four beats, on the nearest eighth of one, and is not heard twice
 * where that was still to come; a sound muted is silent and brought back;
 * the loop off, it is empty.
 */
void deck_test::drums_repeat_while_held_and_go_round_in_a_loop() {
#ifdef CONFIG_SNURRA_FX
	constexpr int R = 48000;
	constexpr double BEAT = 24000;
	/* A run of `beats` from where the last left off; the frames where a
	 * kick begins: up from silence by more than a hundredth within 1 ms of
	 * a quiet 30. */
	struct machine {
		snurra_fx fx{ R };
		int64_t at = 0;
		std::vector<float> all;
		void go(double beats) {
			for (int64_t end = at + int64_t(beats * BEAT); at < end;) {
				const int n = int(std::min<int64_t>(480, end - at));
				std::vector<float> block(size_t(2 * n), 0.0f);
				/* The grid says only where in the beat, as the master's does. */
				fx.process(block.data(), n, BEAT, std::fmod(double(at) / BEAT, 1.0));
				for (int i = 0; i < n; ++i) all.push_back(block[size_t(2 * i)]);
				at += n;
			}
		}
		/* How loud the first 4 ms after `frame` are. */
		float struck(double beat) const {
			const size_t from = size_t(std::llround(beat * BEAT));
			float most = 0;
			for (size_t i = from; i < from + 200 && i < all.size(); ++i) most = std::max(most, std::abs(all[i]));
			return most;
		}
		float before(double beat) const {
			const size_t from = size_t(std::llround(beat * BEAT));
			float most = 0;
			for (size_t i = from > 200 ? from - 200 : 0; i < from; ++i) most = std::max(most, std::abs(all[i]));
			return most;
		}
	};
	{
		machine m;
		m.go(0.6);
		m.fx.set_hold_beats(0.5f);
		m.fx.hold_hit(snurra_fx::hat, true);   /* between: at once, then on each half */
		m.go(1.5);
		m.fx.hold_hit(snurra_fx::hat, false);
		m.go(1);
		QVERIFY(m.struck(0.6) > 0.1f);
		for (double beat : { 1.0, 1.5, 2.0 }) {
			QVERIFY2(m.struck(beat) > 0.1f, qPrintable(QString::number(beat)));
			QVERIFY2(m.before(beat) < 0.02f, qPrintable(QStringLiteral("before %1: %2").arg(beat).arg(m.before(beat))));
		}
		QVERIFY2(m.struck(2.5) < 0.01f, "struck after it was let go");
	}
	machine m;
	m.fx.set_loop(true);
	m.go(1);
	m.fx.hit(snurra_fx::hat);   /* on the beat */
	m.go(1.45);
	m.fx.hit(snurra_fx::hat);   /* a little before 2.5: into it, and not again there */
	m.go(5.55);
	QCOMPARE(m.fx.steps(snurra_fx::hat), (1u << 8) | (1u << 20));
	QVERIFY(m.struck(1) > 0.1f && m.struck(2.45) > 0.1f);
	QVERIFY2(m.struck(2.5) < 0.8f * m.struck(2.45), "heard at its step as well");
	for (double beat : { 5.0, 6.5 }) {
		QVERIFY2(m.struck(beat) > 0.1f && m.before(beat) < 0.01f, qPrintable(QStringLiteral("%1: %2 after %3").arg(beat).arg(m.struck(beat)).arg(m.before(beat))));
	}
	for (double beat : { 4.0, 6.0, 7.0 }) QVERIFY2(m.struck(beat) < 0.01f, qPrintable(QString::number(beat)));
	m.fx.mute(snurra_fx::hat, true);
	m.go(4);   /* to 12 */
	QVERIFY(m.struck(9) < 1e-4f);
	m.fx.mute(snurra_fx::hat, false);
	m.go(4);   /* to 16 */
	QVERIFY(m.struck(13) > 0.1f);
	m.fx.set_loop(false);
	m.go(4);
	QVERIFY(m.struck(17) < 1e-4f);
	QCOMPARE(m.fx.steps(snurra_fx::hat), 0u);
	QVERIFY(!m.fx.active());
#else
	QSKIP("built without effects (CONFIG_SNURRA_FX)");
#endif
}

void deck_test::a_waveform_closed_while_reading_stops_at_once() {
	/* A tile closed while its waveform is read must not wait for the
	 * whole file: sixty seconds, closed at once. */
	const QString path = m_dir.filePath(QStringLiteral("long.wav"));
	QFile file(path);
	QVERIFY(file.open(QIODevice::WriteOnly));
	file.write(wav_of(RATE * 60, [](int i) { return (i % 100) * 300 - 15000; }));
	file.close();
	std::atomic<int> columns{ 0 };
	QElapsedTimer timer;
	{
		snurra_peaks reading(path, RATE, 1024,
		                     [&columns](int, const std::vector<snurra_peak> &values) { columns += int(values.size()); });
		QTRY_VERIFY_WITH_TIMEOUT(columns.load() > 0, 5000);
		timer.start();
	}
	const qint64 took = timer.elapsed();
	QVERIFY2(took < 500, qPrintable(QStringLiteral("closing took %1 ms").arg(took)));
	QVERIFY2(columns.load() < 1024, "it read the whole file before stopping");
}

void deck_test::a_waveform_from_bytes_fills_as_far_as_they_are_here() {
	/*
	 * fuzzypickles' waveform (inbox 20261112T0430Z): from a second
	 * snurra_bytes of the consumer's. The same four seconds as above, eight
	 * columns, with the first half here: the first three columns come --
	 * the fourth ends only with the first frame not here -- and the rest
	 * wait; when the rest arrives, all eight, exactly a file's.
	 * Closed while waiting, it stops at once.
	 */
	const QByteArray wav = wav_of(RATE * 4, [](int i) {
		const int second = i / RATE;
		const int sign = (i / 50) % 2 ? 1 : -1;
		return second == 1 ? sign * 16384 : second == 2 ? sign * 8192 : 0;
	});
	auto bytes = std::make_shared<memory_bytes>(wav);
	bytes->arrive(0, 44 + int64_t(RATE) * 2 * 4);
	std::mutex lock;
	std::vector<float> peaks(8, -1.0f);
	auto piece = [&](int first, const std::vector<snurra_peak> &values) {
		std::lock_guard<std::mutex> hold(lock);
		for (size_t i = 0; i < values.size(); ++i) peaks[size_t(first) + i] = values[i].all;
	};
	auto read = [&] {
		std::lock_guard<std::mutex> hold(lock);
		return peaks;
	};
	{
		snurra_peaks reading(bytes, QStringLiteral("loud.wav"), RATE, 8, piece);
		QTRY_VERIFY_WITH_TIMEOUT(read()[2] >= 0, 5000);
		QTest::qWait(300);
		const std::vector<float> half = read();
		QCOMPARE(std::vector<float>(half.begin(), half.begin() + 3), (std::vector<float>{ 0, 0, 0.5f }));
		QVERIFY2(half[3] < 0 && half[4] < 0, "a column was read past the bytes that are here");
		bytes->arrive(0, wav.size());
		QTRY_VERIFY_WITH_TIMEOUT(read()[7] >= 0, 5000);
		QCOMPARE(read(), (std::vector<float>{ 0, 0, 0.5f, 0.5f, 0.25f, 0.25f, 0, 0 }));
	}

	auto stalled = std::make_shared<memory_bytes>(wav);
	stalled->arrive(0, 44 + int64_t(RATE) * 4);
	QElapsedTimer timer;
	{
		snurra_peaks waiting(stalled, QStringLiteral("loud.wav"), RATE, 8, [](int, const std::vector<snurra_peak> &) {});
		QTest::qWait(300);
		timer.start();
	}
	QVERIFY2(timer.elapsed() < 500, qPrintable(QStringLiteral("closing took %1 ms").arg(timer.elapsed())));
}

int run_deck_tests(int argc, char **argv) {
	deck_test test;
	return QTest::qExec(&test, argc, argv);
}

#include "deck_test.moc"
