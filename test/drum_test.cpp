/*
 * The drum follower's parts (drum_follower.h): what it hears in a beat of
 * audio, the bars it composes from what it heard and its parameters, and
 * its voice. The music heard is made by the voice itself, so a track's
 * kick is the kick the follower would play.
 */
#include <QComboBox>
#include <QDialog>
#include <QMenu>
#include <QSettings>
#include <QToolButton>
#include <QtTest>

#include <cmath>
#include <map>
#include <set>

#include "snurra/drum_follower.h"
#include "snurra/drum_panel.h"
#include "snurra/drum_steps.h"
#include "snurra/fill.h"
#include "snurra/arrange.h"
#include "snurra/fx.h"
#include "snurra/clock.h"
#include "test_bytes.h"
#include "follower_bars.h"

namespace {
constexpr int RATE = 48000;
constexpr int BEAT = 24000;   /* 120 BPM */
constexpr int SIXTEENTH = BEAT / 4;

/* A bar of a track's drums: each part's hits on the steps given. */
struct track_t {
	std::set<int> kick, snare, hat;
};

std::vector<float> audio_of(const track_t &track) {
	std::vector<float> out(size_t(2 * 4 * BEAT));
	snurra_drum_voice voice;
	snurra_drum_params sound;
	sound.level = 1;
	sound.clap = 0;
	for (int s = 0; s < 16; ++s) {
		if (track.kick.count(s)) voice.hit(SNURRA_DRUM_KICK, 1);
		if (track.snare.count(s)) voice.hit(SNURRA_DRUM_SNARE, 1);
		if (track.hat.count(s)) voice.hit(SNURRA_DRUM_HAT, 1);
		voice.render_add(out.data() + 2 * s * SIXTEENTH, SIXTEENTH, RATE, sound);
	}
	return out;
}

void heard_of(const track_t &track, snurra_drum_beat beats[4]) {
	const std::vector<float> audio = audio_of(track);
	for (int b = 0; b < 4; ++b) beats[b] = snurra_drum_hear(audio.data() + 2 * b * BEAT, BEAT, RATE);
}

std::set<int> steps_of(const snurra_drum_bar &bar, snurra_drum_part part, float above = 0) {
	std::set<int> got;
	for (int s = 0; s < 16; ++s)
		if (bar[size_t(s)].velocity[size_t(part)] > above) got.insert(s);
	return got;
}

QString said(const std::set<int> &steps) {
	QStringList words;
	for (int s : steps) words << QString::number(s);
	return words.join(QLatin1Char(' '));
}

/* A plain ask: nothing but what the test names moves the bar. */
snurra_drum_params plain() {
	snurra_drum_params asked;
	asked.follow = 0;
	asked.density = 3.0f / 7;   /* four kicks */
	asked.broken = 0;
	asked.space = 0;
	asked.ghost = 0;
	asked.fill = 0;
	asked.memory = 1;
	asked.phrase = 1;
	return asked;
}

/* The power near `hz` in a stretch of the voice's sound, by Goertzel. */
double power_at(const std::vector<float> &stereo, double hz) {
	const double c = 2 * std::cos(2 * M_PI * hz / RATE);
	double s1 = 0, s2 = 0;
	for (size_t i = 0; i < stereo.size() / 2; ++i) {
		const double s = stereo[2 * i] + c * s1 - s2;
		s2 = s1;
		s1 = s;
	}
	return s1 * s1 + s2 * s2 - c * s1 * s2;
}
}

class drum_test : public QObject {
	Q_OBJECT

private slots:
	void parts_begin_on_a_phrase_and_fills_lead_into_them();
	void it_hears_where_each_part_hits();
	void follow_takes_the_tracks_own_pattern();
	void density_is_the_hits_in_a_bar();
	void space_answers_where_the_tracks_drums_are_quiet();
	void broken_moves_the_kicks_off_the_beat();
	void a_groove_varied_comes_back_until_eight_bars_begin();
	void ghost_notes_are_quiet_snares_between();
	void a_fill_ends_the_phrase();
	void memory_keeps_a_pattern_or_renews_it();
	void the_voice_makes_each_part_and_lets_it_ring_out();
	void every_kit_makes_each_part_its_own_way();
	void the_follower_plays_with_a_deck_and_swings();
	void a_sound_of_ones_own_is_played_at_the_tone();
	void a_fill_starts_in_time_and_never_late();
	void every_fill_is_one_gesture_and_lands_together();
	void the_default_pattern_composes_as_before();
	void each_pattern_plays_its_own_places();
	void busy_takes_in_a_patterns_less_sure_steps();
	void a_pattern_is_kept_by_its_seed();
	void trap_rolls_its_hats_and_only_trap();
	void a_roll_strikes_the_hat_through_its_sixteenth();
	void a_preset_chooses_the_pattern_and_keeps_only_choices();
	void a_bar_written_by_hand_plays_as_written_in_time();
	void the_steps_are_written_by_a_click_a_drag_and_the_keys_and_kept();
	void what_is_struck_on_the_pads_is_heard_and_written_on_its_step();
};

/* A kick on the first beat's first sixteenth, a hat on its third, and a
 * snare on the second beat's second: each band loudest where its part
 * hit, and the snare, whose noise reaches above 8 kHz too, not taken
 * for a hat. (A hat a sixteenth after this snare is buried in its
 * ringing, twice the hat's level up there: not asked.) */
void drum_test::it_hears_where_each_part_hits() {
	track_t track;
	track.kick = { 0 };
	track.hat = { 2 };
	track.snare = { 5 };
	snurra_drum_beat beats[4];
	heard_of(track, beats);
	QVERIFY(beats[0].heard && beats[1].heard);
	QVERIFY(!beats[3].heard);
	auto loudest = [](const std::array<float, 4> &band) { return int(std::max_element(band.begin(), band.end()) - band.begin()); };
	QCOMPARE(loudest(beats[0].band[SNURRA_DRUM_KICK]), 0);
	QCOMPARE(loudest(beats[0].band[SNURRA_DRUM_HAT]), 2);
	QCOMPARE(loudest(beats[1].band[SNURRA_DRUM_SNARE]), 1);
	QVERIFY2(beats[1].band[SNURRA_DRUM_HAT][1] < beats[0].band[SNURRA_DRUM_HAT][2] / 4,
	         qPrintable(QStringLiteral("%1 %2").arg(beats[1].band[SNURRA_DRUM_HAT][1]).arg(beats[0].band[SNURRA_DRUM_HAT][2])));
	QVERIFY(beats[1].band[SNURRA_DRUM_KICK][1] < beats[0].band[SNURRA_DRUM_KICK][0] / 4);
}

/* A track's broken kick, 0 3 6 10: followed, the follower's four kicks
 * are those; not followed, four on the floor. */
void drum_test::follow_takes_the_tracks_own_pattern() {
	track_t track;
	track.kick = { 0, 3, 6, 10 };
	track.hat = { 2, 6, 10, 14 };
	snurra_drum_beat beats[4];
	heard_of(track, beats);
	snurra_drum_params asked = plain();
	asked.follow = 1;
	snurra_drum_composer composer;
	const std::set<int> followed = steps_of(composer.compose(beats, asked), SNURRA_DRUM_KICK);
	QVERIFY2(followed == (std::set<int>{ 0, 3, 6, 10 }), qPrintable(said(followed)));
	asked.follow = 0;
	const std::set<int> own = steps_of(composer.compose(beats, asked), SNURRA_DRUM_KICK);
	QVERIFY2(own == (std::set<int>{ 0, 4, 8, 12 }), qPrintable(said(own)));
}

/* Over silence, more hits as density rises, from a kick and a snare. */
void drum_test::density_is_the_hits_in_a_bar() {
	snurra_drum_beat beats[4];
	heard_of(track_t(), beats);
	snurra_drum_params asked = plain();
	int before = -1;
	for (float density : { 0.0f, 0.3f, 0.6f, 1.0f }) {
		asked.density = density;
		snurra_drum_composer composer;
		const snurra_drum_bar bar = composer.compose(beats, asked);
		int hits = 0;
		for (int part = 0; part < SNURRA_DRUM_PARTS; ++part) hits += int(steps_of(bar, snurra_drum_part(part)).size());
		if (density == 0.0f) {
			QCOMPARE(steps_of(bar, SNURRA_DRUM_KICK).size(), size_t(1));
			QCOMPARE(steps_of(bar, SNURRA_DRUM_SNARE).size(), size_t(1));
			QCOMPARE(steps_of(bar, SNURRA_DRUM_HAT).size(), size_t(0));
		}
		QVERIFY2(hits > before, qPrintable(QStringLiteral("%1 hits at %2").arg(hits).arg(density)));
		before = hits;
	}
	QCOMPARE(before, 8 + 4 + 16);
}

/* A track with four on the floor: with no space the follower's kicks are
 * on its kicks; with all of it, on none of them. */
void drum_test::space_answers_where_the_tracks_drums_are_quiet() {
	track_t track;
	track.kick = { 0, 4, 8, 12 };
	snurra_drum_beat beats[4];
	heard_of(track, beats);
	snurra_drum_params asked = plain();
	snurra_drum_composer composer;
	QCOMPARE(steps_of(composer.compose(beats, asked), SNURRA_DRUM_KICK), (std::set<int>{ 0, 4, 8, 12 }));
	asked.space = 1;
	const std::set<int> answer = steps_of(composer.compose(beats, asked), SNURRA_DRUM_KICK);
	for (int s : { 0, 4, 8, 12 }) QVERIFY2(!answer.count(s), qPrintable(said(answer)));
}

/* Broken, over silence: the kicks leave beats two and four for the
 * off-beat steps of a break. */
void drum_test::broken_moves_the_kicks_off_the_beat() {
	snurra_drum_beat beats[4];
	heard_of(track_t(), beats);
	snurra_drum_params asked = plain();
	asked.broken = 1;
	snurra_drum_composer composer;
	const std::set<int> kicks = steps_of(composer.compose(beats, asked), SNURRA_DRUM_KICK);
	QVERIFY2(kicks.count(0) && kicks.count(10) && kicks.count(7), qPrintable(said(kicks)));
	QVERIFY2(!kicks.count(4) && !kicks.count(12), qPrintable(said(kicks)));
}

/* Ghosts, over 20 patterns: quiet snares on off sixteenths, none beside a
 * backbeat's; with no ghost, none at all. */
void drum_test::ghost_notes_are_quiet_snares_between() {
	snurra_drum_beat beats[4];
	heard_of(track_t(), beats);
	snurra_drum_params asked = plain();
	int ghosts = 0;
	for (uint32_t seed = 1; seed <= 20; ++seed) {
		snurra_drum_composer composer(seed);
		asked.ghost = 1;
		const snurra_drum_bar bar = composer.compose(beats, asked);
		for (int s = 0; s < 16; ++s) {
			const float v = bar[size_t(s)].velocity[SNURRA_DRUM_SNARE];
			if (v > 0 && v < 0.5f) {
				++ghosts;
				QVERIFY2(s % 2 == 1 && s != 3 && s != 5 && s != 11 && s != 13, qPrintable(QString::number(s)));
			}
		}
		asked.ghost = 0;
		snurra_drum_composer none(seed);
		QCOMPARE(steps_of(none.compose(beats, asked), SNURRA_DRUM_SNARE), (std::set<int>{ 4, 12 }));
	}
	QVERIFY2(ghosts >= 20, qPrintable(QString::number(ghosts)));
}

/* A phrase of two bars and all the fill: the second bar's second half is
 * snares, rising, a kick where they start; the first bar has none. */
void drum_test::a_fill_ends_the_phrase() {
	snurra_drum_beat beats[4];
	heard_of(track_t(), beats);
	snurra_drum_params asked = plain();
	asked.phrase = 2;
	asked.fill = 1;
	snurra_drum_composer composer;
	const snurra_drum_bar first = composer.compose(beats, asked, 0);
	const snurra_drum_bar last = composer.compose(beats, asked, 1);
	QCOMPARE(steps_of(first, SNURRA_DRUM_SNARE), (std::set<int>{ 4, 12 }));
	for (int s = 8; s < 16; ++s) QVERIFY2(last[size_t(s)].velocity[SNURRA_DRUM_SNARE] > 0, qPrintable(QString::number(s)));
	QVERIFY(last[15].velocity[SNURRA_DRUM_SNARE] > last[8].velocity[SNURRA_DRUM_SNARE]);
	QVERIFY(last[8].velocity[SNURRA_DRUM_KICK] > 0);
}

/* Eight bars over the same music: kept, all alike; with no memory, the
 * hats -- where steps weigh alike -- move between them. */
void drum_test::memory_keeps_a_pattern_or_renews_it() {
	snurra_drum_beat beats[4];
	heard_of(track_t(), beats);
	snurra_drum_params asked = plain();
	asked.density = 5.0f / 16;   /* five hats: four off-beats and one of four */
	for (float memory : { 1.0f, 0.0f }) {
		asked.memory = memory;
		snurra_drum_composer composer;
		std::set<std::set<int>> hats;
		for (int64_t bar = 0; bar < 8; ++bar) hats.insert(steps_of(composer.compose(beats, asked, bar), SNURRA_DRUM_HAT));
		if (memory > 0) QCOMPARE(hats.size(), size_t(1));
		else QVERIFY2(hats.size() > 2, qPrintable(QString::number(hats.size())));
	}
}

/* The kick is low, the hat high, and each rings out within half a second. */
void drum_test::the_voice_makes_each_part_and_lets_it_ring_out() {
	snurra_drum_params sound;
	sound.level = 1;
	for (snurra_drum_part part : { SNURRA_DRUM_KICK, SNURRA_DRUM_HAT }) {
		snurra_drum_voice voice;
		voice.hit(part, 1);
		std::vector<float> out(size_t(2 * RATE / 10));
		voice.render_add(out.data(), RATE / 10, RATE, sound);
		const double low = power_at(out, 60), high = power_at(out, 10000);
		if (part == SNURRA_DRUM_KICK) QVERIFY2(low > 100 * high, qPrintable(QStringLiteral("%1 %2").arg(low).arg(high)));
		else QVERIFY2(high > 100 * low, qPrintable(QStringLiteral("%1 %2").arg(low).arg(high)));
		QVERIFY(voice.sounding());
		std::vector<float> rest(size_t(2 * RATE / 2));
		voice.render_add(rest.data(), RATE / 2, RATE, sound);
		QVERIFY(!voice.sounding());
	}
	snurra_drum_voice quiet;
	sound.level = 0;
	quiet.hit(SNURRA_DRUM_SNARE, 1);
	std::vector<float> out(size_t(2 * 1000));
	quiet.render_add(out.data(), 1000, RATE, sound);
	QVERIFY(std::all_of(out.begin(), out.end(), [](float v) { return v == 0; }));
}

/*
 * Each kit: its kick low, its hat high, nothing past full scale, each
 * part rung out within two seconds -- and each part sounding unlike the
 * same part of every other kit. With the kit ignored, every kit is the
 * pads' own and the last check fails.
 */
void drum_test::every_kit_makes_each_part_its_own_way() {
	std::vector<std::vector<float>> made[SNURRA_DRUM_KITS];
	for (int kit = 0; kit < SNURRA_DRUM_KITS; ++kit) {
		snurra_drum_params sound;
		sound.level = 1;
		sound.kit = kit;
		for (snurra_drum_part part : { SNURRA_DRUM_KICK, SNURRA_DRUM_SNARE, SNURRA_DRUM_HAT }) {
			snurra_drum_voice voice;
			voice.hit(part, 1);
			std::vector<float> out(size_t(2 * RATE / 10));
			voice.render_add(out.data(), RATE / 10, RATE, sound);
			const QString says = QStringLiteral("kit %1 part %2").arg(kit).arg(int(part));
			float peak = 0;
			for (float v : out) {
				QVERIFY2(std::isfinite(v), qPrintable(says));
				peak = std::max(peak, std::abs(v));
			}
			QVERIFY2(peak > 0.05f && peak <= 1.0f, qPrintable(says + QStringLiteral(" peak %1").arg(peak)));
			const double low = power_at(out, 60), high = power_at(out, 10000);
			if (part == SNURRA_DRUM_KICK) QVERIFY2(low > 10 * high, qPrintable(says + QStringLiteral(" %1 %2").arg(low).arg(high)));
			if (part == SNURRA_DRUM_HAT) QVERIFY2(high > 10 * low, qPrintable(says + QStringLiteral(" %1 %2").arg(low).arg(high)));
			made[kit].push_back(out);
			std::vector<float> rest(size_t(2 * RATE * 2));
			voice.render_add(rest.data(), RATE * 2, RATE, sound);
			QVERIFY2(!voice.sounding(), qPrintable(says));
		}
	}
	for (int a = 0; a < SNURRA_DRUM_KITS; ++a)
		for (int b = a + 1; b < SNURRA_DRUM_KITS; ++b)
			for (size_t part = 0; part < made[a].size(); ++part) {
				double apart = 0, size = 0;
				for (size_t i = 0; i < made[a][part].size(); ++i) {
					apart += std::abs(made[a][part][i] - made[b][part][i]);
					size += std::abs(made[a][part][i]);
				}
				QVERIFY2(apart > 0.3 * size, qPrintable(QStringLiteral("kits %1 and %2, part %3").arg(a).arg(b).arg(part)));
			}
}

/*
 * Live: a deck playing a broken kick, 0 3 6 10 each bar, at 120 BPM. The
 * follower, following it, composes its kicks there, and its callback,
 * asked for bar 2 a sixteenth at a time, sounds each at its sixteenth's
 * start -- and with all the swing, the off one (3) a third of a sixteenth
 * late. With the swing ignored, it is on time and the test fails.
 */
void drum_test::the_follower_plays_with_a_deck_and_swings() {
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("broken.wav"));
	track_t track;
	track.kick = { 0, 3, 6, 10 };
	const std::vector<float> bar_audio = audio_of(track);
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(RATE * 40, [&bar_audio](int i) { return int(20000 * bar_audio[size_t(2 * (i % (4 * BEAT)))]); }));
	}
	for (float swing : { 0.0f, 1.0f }) {
		snurra_drum_follower follower;
		snurra_drum_params asked = plain();
		asked.follow = 1;
		asked.swing = swing;
		asked.snare = 0;
		asked.hat = 0;
		asked.level = 1;
		asked.kick = 1;
		follower.set_params(asked);
		snurra_follower::lead_t lead;
		lead.source = path;
		lead.grid = snurra_beat_grid{ double(BEAT), 0, 10, RATE };
		lead.at_us = snurra_clock_us();
		lead.frame = 0;
		lead.rate = RATE;
		lead.tempo = 1;
		lead.playing = true;
		follower.follow(lead);
		follower.set_on(true);
		snurra_drum_bar hits;
		QTRY_VERIFY_WITH_TIMEOUT(follower.hits_of(1, hits), 5000);
		QVERIFY2(steps_of(hits, SNURRA_DRUM_KICK) == (std::set<int>{ 0, 3, 6, 10 }), qPrintable(said(steps_of(hits, SNURRA_DRUM_KICK))));
		/* Bar 2 as the callback would ask for it, before it is due. */
		QTRY_VERIFY_WITH_TIMEOUT(follower.hits_of(2, hits), 5000);
		std::vector<float> out(size_t(2 * 16 * SIXTEENTH));
		for (int s = 0; s < 16; ++s)
			follower.render_add(out.data() + 2 * s * SIXTEENTH, SIXTEENTH, RATE, lead.at_us + int64_t((8 + s / 4.0) * 500000));
		/* Where each sixteenth's kick starts: its first frame past twice
		 * what the kick before was still ringing at. */
		std::set<int> sounded;
		for (int s = 0; s < 16; ++s) {
			float ringing = 0;
			for (int i = std::max(0, s * SIXTEENTH - 400); i < s * SIXTEENTH; ++i) ringing = std::max(ringing, std::abs(out[size_t(2 * i)]));
			int first = -1;
			for (int i = 0; i < SIXTEENTH && first < 0; ++i)
				if (std::abs(out[size_t(2 * (s * SIXTEENTH + i))]) > 2 * ringing + 0.05f) first = i;
			if (first < 0) continue;
			sounded.insert(s);
			const int late = s % 2 && swing > 0 ? SIXTEENTH / 3 : 0;
			QVERIFY2(std::abs(first - late) < 200, qPrintable(QStringLiteral("step %1 at %2, %3 asked").arg(s).arg(first).arg(late)));
		}
		QVERIFY2(sounded == (std::set<int>{ 0, 3, 6, 10 }), qPrintable(said(sounded)));
	}
}

/*
 * A sound of one's own for the kick, as a pad's: a tenth of a second of
 * 1 kHz recorded at 44.1 kHz, played at 48 kHz, is 1 kHz and not the
 * made kick's low end; at the tone an octave up, 2 kHz; done at its end.
 */
void drum_test::a_sound_of_ones_own_is_played_at_the_tone() {
	auto own = std::make_shared<snurra_sample>();
	own->rate = 44100;
	for (int i = 0; i < 4410; ++i) {
		const float v = float(0.5 * std::sin(2 * M_PI * 1000 * i / 44100.0));
		own->frames.push_back(v);
		own->frames.push_back(v);
	}
	for (float tone : { 1.0f, 2.0f }) {
		snurra_drum_voice voice;
		snurra_drum_params sound;
		sound.level = 1;
		sound.kick = 1;
		sound.tone = tone;
		voice.hit(SNURRA_DRUM_KICK, 1, own.get());
		std::vector<float> out(size_t(2 * RATE / 20));
		voice.render_add(out.data(), RATE / 20, RATE, sound);
		const double at = power_at(out, 1000 * tone), other = power_at(out, 1000 * (tone == 1 ? 2 : 1)), low = power_at(out, 60);
		QVERIFY2(at > 100 * other && at > 100 * low, qPrintable(QStringLiteral("%1 %2 %3").arg(at).arg(other).arg(low)));
		std::vector<float> rest(size_t(2 * RATE / 5));
		voice.render_add(rest.data(), RATE / 5, RATE, sound);
		QVERIFY(!voice.sounding());
	}
}

/* Wherever it is asked for, from a place still to come: the next beat,
 * any of the four, or at once the next sixteenth; to the end of a bar, and
 * the next bar whole where too little of this one is left. */
void drum_test::a_fill_starts_in_time_and_never_late() {
	for (const bool at_once : { false, true }) {
		for (int k = -320; k < 320; ++k) {
			const double beat = k / 20.0;
			snurra_fill fill;
			const int64_t bar = snurra_fill_at(beat, fill, at_once);
			QVERIFY(fill.from >= 0 && fill.from <= 14);
			if (!at_once) QCOMPARE(fill.from % 4, 0);
			const double starts = 4.0 * double(bar) + fill.from / 4.0;
			const QString said = QStringLiteral("asked at %1, started at %2").arg(beat).arg(starts);
			QVERIFY2(starts >= beat - 1e-9 && starts - beat <= (at_once ? 0.5 : 1.0) + 1e-9, qPrintable(said));
		}
	}
	/* In a bar's first beat: from its second; at once, the next sixteenth. */
	snurra_fill fill;
	QCOMPARE(snurra_fill_at(0.3, fill), int64_t(0));
	QCOMPARE(fill.from, 4);
	QCOMPARE(snurra_fill_at(0.3, fill, true), int64_t(0));
	QCOMPARE(fill.from, 2);
	/* In its last beat: the next bar, whole. */
	QCOMPARE(snurra_fill_at(3.3, fill), int64_t(1));
	QCOMPARE(fill.from, 0);
}

/* Each gesture over a busy bar of each follower's: what is before it left
 * as it was, nothing held into it, the notes the chord's own or the bass's
 * walk home, the same silences for all where all are to be silent, and the
 * bar after struck by every one on its first sixteenth. */
void drum_test::every_fill_is_one_gesture_and_lands_together() {
	const uint16_t a_minor = 1u << 9 | 1u << 0 | 1u << 4;
	for (int kind = 0; kind < SNURRA_FILLS; ++kind) {
		for (int from = 0; from <= 14; ++from) {
			const snurra_fill fill{ from, kind };
			const QByteArray where = QStringLiteral("gesture %1 from %2").arg(kind).arg(from).toLatin1();
			snurra_drum_bar drums;
			snurra_bass_bar bass;
			snurra_chord_bar chords;
			snurra_guitar_bar guitar;
			for (size_t s = 0; s < 16; ++s) {
				drums[s].velocity = { 0.5f, 0.5f, 0.5f };
				if (s % 2) continue;
				bass[s] = { true, 33, 6, 0.5f, false, false };
				chords[s].on = guitar[s].on = true;
				chords[s].bottom = guitar[s].bottom = 57;
				chords[s].mask = guitar[s].mask = a_minor;
				chords[s].steps = guitar[s].steps = 9;
				chords[s].velocity = guitar[s].velocity = 0.5f;
			}
			const snurra_drum_bar was = drums;
			const snurra_chord_bar chords_before = chords;
			const snurra_guitar_bar guitar_before = guitar;
			snurra_fill_drums(drums, fill);
			snurra_fill_bass(bass, fill, 33, 29);   /* A to F */
			snurra_fill_chords(chords, fill);
			snurra_fill_guitar(guitar, fill);
			int struck = 0;
			float last = 0;
			for (int step = 0; step < 16; ++step) {
				const size_t s = size_t(step);
				if (step < from) {
					QVERIFY2(drums[s].velocity == was[s].velocity, where.constData());
					QVERIFY2(bass[s].on == (step % 2 == 0) && (!bass[s].on || step + bass[s].steps <= from), where.constData());
					QVERIFY2(!chords[s].on || step + chords[s].steps <= from, where.constData());
					QVERIFY2(!guitar[s].on || step + guitar[s].steps <= from, where.constData());
					continue;
				}
				struck += drums[s].any();
				if (drums[s].any()) last = std::max(drums[s].velocity[SNURRA_DRUM_SNARE], drums[s].velocity[SNURRA_DRUM_KICK]);
				QCOMPARE(drums[s].velocity[SNURRA_DRUM_HAT], 0.0f);
				if (bass[s].on) QVERIFY2(bass[s].pitch >= 28 && bass[s].pitch <= 57 && step + bass[s].steps <= 16, where.constData());
				for (const bool on : { chords[s].on, guitar[s].on })
					if (on) QVERIFY2(step + (chords[s].on ? chords[s].steps : guitar[s].steps) <= 16, where.constData());
				if (chords[s].on) QCOMPARE(chords[s].mask, a_minor);
				if (guitar[s].on) QCOMPARE(guitar[s].mask, a_minor);
				/* Hits together, and silences together. */
				if (kind == SNURRA_FILL_HITS) QVERIFY2(drums[s].any() == bass[s].on && bass[s].on == chords[s].on && chords[s].on == guitar[s].on, where.constData());
				if (kind == SNURRA_FILL_BREAK && step < 14) QVERIFY2(!drums[s].any() && !bass[s].on && !chords[s].on && !guitar[s].on, where.constData());
			}
			QVERIFY2(struck >= 2 && last >= 0.95f, where.constData());   /* full by its end */
			/* Into F from under it: its leading note, or its fifth. */
			const int home = bass[15].on ? bass[15].pitch : bass[14].pitch;
			QVERIFY2((bass[15].on && (home - 29 + 1) % 12 == 0) || (home - 29 + 5) % 12 == 0, qPrintable(QString::fromLatin1(where) + QStringLiteral(": %1").arg(home)));

			snurra_drum_bar next_drums;
			snurra_bass_bar next_bass;
			snurra_chord_bar next_chords;
			snurra_guitar_bar next_guitar;
			next_bass[6] = { true, 36, 1, 0.5f, true, false };
			next_chords[4] = chords_before[4];
			next_guitar[6] = guitar_before[6];
			next_guitar[6].dead = true;
			snurra_land_drums(next_drums);
			snurra_land_bass(next_bass, 29);
			snurra_land_chords(next_chords);
			snurra_land_guitar(next_guitar);
			QCOMPARE(next_drums[0].velocity[SNURRA_DRUM_KICK], 1.0f);
			QVERIFY(next_bass[0].on && next_bass[0].pitch == 29 && next_bass[0].velocity == 1 && next_bass[0].steps <= 6);
			QVERIFY(next_chords[0].on && next_chords[0].velocity == 1 && next_chords[0].steps <= 4);
			QVERIFY(next_guitar[0].on && !next_guitar[0].dead && next_guitar[0].velocity == 1);
		}
	}
	/* One with no chords in the bar stays silent rather than invent one. */
	snurra_chord_bar none;
	snurra_fill_chords(none, snurra_fill{ 8, SNURRA_FILL_HITS });
	snurra_land_chords(none);
	for (const snurra_chord_step &step : none) QVERIFY(!step.on);
}

/* Parts found a little off: each begun on its nearest bar, then on a
 * phrase from the one before; the fill in the bar before each, not one
 * early; a fill every 4 bars counted from its part's first, not from the
 * track's. A part's time here is its bar, in seconds. */
void drum_test::parts_begin_on_a_phrase_and_fills_lead_into_them() {
	snurra_structure structure;
	for (double bar : { 1.0, 8.6, 16.3, 23.2, 24.6 }) {
		snurra_section part;
		part.kind = SNURRA_PART;
		part.at_us = qint64(bar * 1e6);
		structure.parts.push_back(part);
	}
	structure.parts[1].energy = 0.1f;   /* a quiet one between */
	const std::vector<int64_t> starts = snurra_part_bars(structure, [](qint64 us) { return double(us) / 1e6; });
	/* 8.6 is 8 bars after 1 less a bar: 9. 16.3 is 7 after: 17. 23.2 is 6
	 * after, no phrase within a bar: 23. 24.6 is 2 after: 25. */
	QCOMPARE(starts, (std::vector<int64_t>{ 1, 9, 17, 23, 25 }));
	/* Down into the quiet part, from the bar before it, and not before. */
	QVERIFY(!snurra_place_in_bars(structure, starts, 7, 0).leads);
	snurra_place place = snurra_place_in_bars(structure, starts, 8, 0);
	QVERIFY(place.leads);
	QCOMPARE(place.fill.kind, int(SNURRA_FILL_BREAK));
	QCOMPARE(snurra_place_in_bars(structure, starts, 9, 0).playing, SNURRA_PLAY_THIN);
	/* Up out of it, a roll through half the bar. */
	place = snurra_place_in_bars(structure, starts, 16, 0);
	QVERIFY(place.leads);
	QCOMPARE(place.fill.from, 8);
	QCOMPARE(place.fill.kind, int(SNURRA_FILL_ROLL));
	/* A part of 2 bars leads into nothing. */
	QVERIFY(!snurra_place_in_bars(structure, starts, 24, 0).leads);
	/* Every 4 bars from where the part began, bar 1: bars 4 and 8 (8 leads
	 * anyway); from 17, bar 20 -- not 19, as counted from the track's. */
	QVERIFY(snurra_place_in_bars(structure, starts, 4, 4).leads);
	QVERIFY(!snurra_place_in_bars(structure, starts, 3, 4).leads);
	QVERIFY(snurra_place_in_bars(structure, starts, 20, 4).leads);
	QVERIFY(!snurra_place_in_bars(structure, starts, 19, 4).leads);
	/* None known: every 4 from the track's first bar, as before. */
	QVERIFY(snurra_place_in_bars(snurra_structure{}, {}, 3, 4).leads);
	QVERIFY(!snurra_place_in_bars(snurra_structure{}, {}, 4, 4).leads);
	QCOMPARE(snurra_place_in_bars(snurra_structure{}, {}, 4, 0).playing, SNURRA_PLAY_FULL);
}

/*
 * Each pattern, nothing heard and following nothing at the busyness of
 * four kicks, plays its own places: its sure and likely steps, and none
 * of what it holds possible or rare. And no two patterns' bars are alike.
 */
void drum_test::each_pattern_plays_its_own_places() {
	struct place_t {
		int pattern;
		const char *kick, *snare, *hat;
	};
	const place_t places[] = {
		{ SNURRA_DRUM_HOUSE, "0 4 8 12", "4 12", "2 6 10 14" },
		{ SNURRA_DRUM_BREAKBEAT, "0 2 10", "4 7 9 12", "0 2 4 6 8 10 12 14" },
		{ SNURRA_DRUM_GARAGE, "0 10", "4 12", "2 6 10 14" },
		{ SNURRA_DRUM_HALF_TIME, "0", "8", "0 2 4 6 8 10 12 14" },
		{ SNURRA_DRUM_TRAP, "0 7 10", "8", "0 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15" },
		{ SNURRA_DRUM_CLAVE, "0 8", "0 3 6 10 12", "0 2 4 6 8 10 12 14" },
		{ SNURRA_DRUM_DEMBOW, "0 4 8 12", "3 6 11 14", "" },
		{ SNURRA_DRUM_DNB, "0 10", "4 12", "0 2 4 6 8 10 12 14" },
		{ SNURRA_DRUM_ROCK, "0 8 10", "4 12", "0 2 4 6 8 10 12 14" },
	};
	snurra_drum_beat quiet[4];
	std::vector<snurra_drum_bar> bars;
	for (const place_t &place : places) {
		snurra_drum_params asked = plain();
		asked.pattern = place.pattern;
		snurra_drum_composer composer(3);
		const snurra_drum_bar bar = composer.compose(quiet, asked);
		QCOMPARE(said(steps_of(bar, SNURRA_DRUM_KICK)), QLatin1String(place.kick));
		QCOMPARE(said(steps_of(bar, SNURRA_DRUM_SNARE)), QLatin1String(place.snare));
		QCOMPARE(said(steps_of(bar, SNURRA_DRUM_HAT)), QLatin1String(place.hat));
		bars.push_back(bar);
	}
	/* The clave on the rim, lighter than a snare. */
	{
		snurra_drum_params asked = plain();
		asked.pattern = SNURRA_DRUM_CLAVE;
		snurra_drum_composer composer(3);
		QCOMPARE(composer.compose(quiet, asked)[3].velocity[SNURRA_DRUM_SNARE], 0.65f);
	}
	for (size_t a = 0; a < bars.size(); ++a)
		for (size_t b = a + 1; b < bars.size(); ++b) {
			bool same = true;
			for (int s = 0; s < 16; ++s)
				for (int part = 0; part < SNURRA_DRUM_PARTS; ++part)
					same = same && (bars[a][size_t(s)].velocity[size_t(part)] > 0) == (bars[b][size_t(s)].velocity[size_t(part)] > 0);
			QVERIFY2(!same, qPrintable(QStringLiteral("patterns %1 and %2 alike").arg(places[a].pattern).arg(places[b].pattern)));
		}
}

/* Busy at none plays a pattern's sure steps alone -- dembow's kicks and
 * snares and no hat, house's off-beat hats; at its most every step but
 * the hardly, the hats every sixteenth, house's rare kick before the
 * bar's last beat. A pattern's places are kept as it is turned. */
void drum_test::busy_takes_in_a_patterns_less_sure_steps() {
	snurra_drum_beat quiet[4];
	const auto bar_at = [&quiet](int pattern, float density) {
		snurra_drum_params asked = plain();
		asked.pattern = pattern;
		asked.density = density;
		snurra_drum_composer composer(3);
		return composer.compose(quiet, asked);
	};
	snurra_drum_bar bar = bar_at(SNURRA_DRUM_DEMBOW, 0);
	QCOMPARE(said(steps_of(bar, SNURRA_DRUM_KICK)), QStringLiteral("0 4 8 12"));
	QCOMPARE(said(steps_of(bar, SNURRA_DRUM_SNARE)), QStringLiteral("3 6 11 14"));
	QCOMPARE(said(steps_of(bar, SNURRA_DRUM_HAT)), QString());
	bar = bar_at(SNURRA_DRUM_DEMBOW, 1);
	QCOMPARE(said(steps_of(bar, SNURRA_DRUM_SNARE)), QStringLiteral("3 6 11 14"));
	QCOMPARE(int(steps_of(bar, SNURRA_DRUM_HAT).size()), 16);
	bar = bar_at(SNURRA_DRUM_HOUSE, 0);
	QCOMPARE(said(steps_of(bar, SNURRA_DRUM_KICK)), QStringLiteral("0 4 8 12"));
	QCOMPARE(said(steps_of(bar, SNURRA_DRUM_HAT)), QStringLiteral("2 6 10 14"));
	bar = bar_at(SNURRA_DRUM_HOUSE, 1);
	QCOMPARE(said(steps_of(bar, SNURRA_DRUM_KICK)), QStringLiteral("0 4 8 12 14"));
	QCOMPARE(said(steps_of(bar, SNURRA_DRUM_SNARE)), QStringLiteral("4 12 15"));
	QCOMPARE(int(steps_of(bar, SNURRA_DRUM_HAT).size()), 16);
	/* Between, the possible steps come in: half time's kick on three's and. */
	QVERIFY(!steps_of(bar_at(SNURRA_DRUM_HALF_TIME, 0.3f), SNURRA_DRUM_KICK).count(10));
	QVERIFY(steps_of(bar_at(SNURRA_DRUM_HALF_TIME, 0.6f), SNURRA_DRUM_KICK).count(10));
}

/* A pattern's bars are its seed's: two composers from one seed play the
 * same eight bars, renewed and varied as memory lets them; from another
 * seed the variations differ, the pattern's sure places kept. */
void drum_test::a_pattern_is_kept_by_its_seed() {
	const auto eight = [](uint32_t seed) {
		snurra_drum_params asked = plain();
		asked.pattern = SNURRA_DRUM_BREAKBEAT;
		asked.density = 0.7f;
		asked.memory = 0.2f;
		asked.ghost = 0.5f;
		snurra_drum_composer composer(seed);
		std::vector<snurra_drum_bar> bars;
		for (int64_t bar = 0; bar < 8; ++bar) {
			snurra_drum_beat beats[4];
			follower_bars::drums_of(bar, beats);
			bars.push_back(composer.compose(beats, asked, bar));
		}
		return bars;
	};
	const auto text = [](const std::vector<snurra_drum_bar> &bars) {
		QString all;
		for (const snurra_drum_bar &bar : bars)
			all += said(steps_of(bar, SNURRA_DRUM_KICK)) + '/' + said(steps_of(bar, SNURRA_DRUM_SNARE)) + '/' + said(steps_of(bar, SNURRA_DRUM_HAT)) + '\n';
		return all;
	};
	const std::vector<snurra_drum_bar> one = eight(11), again = eight(11), other = eight(12);
	QCOMPARE(text(again), text(one));
	QVERIFY(text(other) != text(one));
	for (const std::vector<snurra_drum_bar> *bars : { &one, &other })
		for (const snurra_drum_bar &bar : *bars) {
			const std::set<int> kicks = steps_of(bar, SNURRA_DRUM_KICK), snares = steps_of(bar, SNURRA_DRUM_SNARE);
			QVERIFY(kicks.count(0) && kicks.count(10));
			QVERIFY(snares.count(4) && snares.count(12));
		}
}

/* Trap rolls its hats -- on its off sixteenths and the bar's last beat,
 * two to four strokes -- more as it is busier; no other pattern rolls. */
void drum_test::trap_rolls_its_hats_and_only_trap() {
	const auto rolls = [](int pattern, float density) {
		std::map<int, int> got;
		for (uint32_t seed = 1; seed <= 8; ++seed) {
			snurra_drum_params asked = plain();
			asked.pattern = pattern;
			asked.density = density;
			asked.memory = 0;
			snurra_drum_composer composer(seed);
			for (int64_t bar = 0; bar < 8; ++bar) {
				snurra_drum_beat quiet[4];
				const snurra_drum_bar made = composer.compose(quiet, asked, bar);
				for (int s = 0; s < 16; ++s)
					if (made[size_t(s)].roll > 1) {
						got[s] += 1;
						if (made[size_t(s)].roll > 4 || made[size_t(s)].velocity[SNURRA_DRUM_HAT] <= 0) got[-1] += 1;
					}
			}
		}
		return got;
	};
	const std::map<int, int> busy = rolls(SNURRA_DRUM_TRAP, 0.8f), sparse = rolls(SNURRA_DRUM_TRAP, 0.2f);
	int many = 0, few = 0;
	for (const auto &[step, count] : busy) {
		QVERIFY2(step == 3 || step == 7 || step == 11 || step == 13 || step == 14 || step == 15, qPrintable(QString::number(step)));
		many += count;
	}
	for (const auto &[step, count] : sparse) few += count;
	QVERIFY2(many > few && few > 0, qPrintable(QStringLiteral("%1 rolls busy, %2 sparse").arg(many).arg(few)));
	for (int pattern = 0; pattern < SNURRA_DRUM_PATTERNS; ++pattern)
		if (pattern != SNURRA_DRUM_TRAP) QVERIFY2(rolls(pattern, 0.8f).empty(), qPrintable(QString::number(pattern)));
}

namespace {
/* The follower's playing of a step, without a deck. */
class drum_probe : public snurra_drum_follower {
public:
	using snurra_drum_follower::act;
	using snurra_drum_follower::begin_step;
};
}

/* A roll of three on the sixteenth at 5: the first hat at once, the next
 * two a third of a sixteenth apart, then nothing more due; swung, the
 * three in what the swing leaves of it. */
void drum_test::a_roll_strikes_the_hat_through_its_sixteenth() {
	const uint32_t rolled = 200u << (8 * SNURRA_DRUM_HAT) | 3u << 24;
	drum_probe drums;
	drums.begin_step(4, rolled, RATE, 0);
	QCOMPARE(drums.act(4.0, RATE), 4 + 1.0 / 3);
	QCOMPARE(drums.act(4.34, RATE), 4 + 2.0 / 3);
	QVERIFY(drums.act(4.67, RATE) > 1e9);
	/* Unrolled: nothing after the first. */
	drums.begin_step(6, 200u << (8 * SNURRA_DRUM_HAT), RATE, 0);
	QVERIFY(drums.act(6.0, RATE) > 1e9);
	/* Swung: the first a sixth late, the others through the rest. */
	snurra_drum_params asked = drums.params();
	asked.swing = 0.5f;
	drums.set_params(asked);
	drums.begin_step(5, rolled, RATE, 0);
	QCOMPARE(drums.act(5.0, RATE), 5 + 1.0 / 6);
	QCOMPARE(drums.act(5.17, RATE), 5 + 1.0 / 6 + (5.0 / 6) / 3);
}

/*
 * A preset on the panel: its pattern chosen in the list and its knobs
 * turned, each kept as the person's choice by its word; a preset naming
 * no pattern puts the list back on the follower's own, which keeps
 * nothing. The list moved by hand is kept by its word too.
 */
void drum_test::a_preset_chooses_the_pattern_and_keeps_only_choices() {
	QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
	kept.remove(QStringLiteral("drum"));
	auto forget = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("drum")); });
	snurra_drum_panel panel(nullptr);
	QComboBox *list = panel.findChild<QComboBox *>(QStringLiteral("snurra-drum-pattern"));
	QToolButton *preset = panel.findChild<QToolButton *>(QStringLiteral("snurra-drum-style"));
	QVERIFY(list && preset && preset->menu());
	QCOMPARE(list->count(), int(SNURRA_DRUM_PATTERNS));
	QCOMPARE(panel.params().pattern, int(SNURRA_DRUM_OWN));
	QVERIFY(kept.allKeys().filter(QStringLiteral("drum/")).isEmpty());
	const auto use = [preset](const char *caption) {
		for (QAction *one : preset->menu()->actions())
			if (one->text() == QLatin1String(caption)) {
				one->trigger();
				return true;
			}
		return false;
	};
	QVERIFY(use("reggaeton"));
	QCOMPARE(panel.params().pattern, int(SNURRA_DRUM_DEMBOW));
	QCOMPARE(panel.params().kit, int(SNURRA_DRUM_KIT_808));
	QCOMPARE(kept.value(QStringLiteral("drum/pattern")).toString(), QStringLiteral("dembow"));
	QCOMPARE(kept.value(QStringLiteral("drum/follow")).toInt(), 10);
	/* The default busyness the preset names keeps nothing. */
	QCOMPARE(panel.params().density, 0.4f);
	QVERIFY(!kept.contains(QStringLiteral("drum/density")));
	QVERIFY(use("funk"));
	QCOMPARE(panel.params().pattern, int(SNURRA_DRUM_OWN));
	QVERIFY(!kept.contains(QStringLiteral("drum/pattern")));
	list->setCurrentIndex(SNURRA_DRUM_CLAVE);
	QCOMPARE(kept.value(QStringLiteral("drum/pattern")).toString(), QStringLiteral("clave"));
	/* Kept: a panel made again takes it up. */
	snurra_drum_panel again(nullptr, nullptr, 1);
	QCOMPARE(again.params().pattern, int(SNURRA_DRUM_CLAVE));
}

/*
 * A bar written by hand (project.md #drum-steps): played as written, at
 * its velocities, on its steps in time with the deck, rather than what
 * the follower would compose from the track.
 */
void drum_test::a_bar_written_by_hand_plays_as_written_in_time() {
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("broken.wav"));
	track_t track;
	track.kick = { 0, 3, 6, 10 };
	const std::vector<float> bar_audio = audio_of(track);
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(RATE * 40, [&bar_audio](int i) { return int(20000 * bar_audio[size_t(2 * (i % (4 * BEAT)))]); }));
	}
	snurra_drum_follower follower;
	snurra_drum_params asked = plain();
	asked.follow = 1;
	asked.snare = 0;
	asked.hat = 0;
	asked.level = 1;
	asked.kick = 1;
	asked.fill = 0;
	asked.written = true;
	for (int s : { 0, 4, 8, 12 }) asked.steps[size_t(s)].velocity[SNURRA_DRUM_KICK] = s == 8 ? 0.5f : 0.9f;
	for (int s : { 4, 12 }) asked.steps[size_t(s)].velocity[SNURRA_DRUM_SNARE] = 0.6f;
	follower.set_params(asked);
	snurra_follower::lead_t lead;
	lead.source = path;
	lead.grid = snurra_beat_grid{ double(BEAT), 0, 10, RATE };
	lead.at_us = snurra_clock_us();
	lead.frame = 0;
	lead.rate = RATE;
	lead.tempo = 1;
	lead.playing = true;
	follower.follow(lead);
	follower.set_on(true);
	snurra_drum_bar hits;
	QTRY_VERIFY_WITH_TIMEOUT(follower.hits_of(1, hits), 5000);
	QVERIFY2(steps_of(hits, SNURRA_DRUM_KICK) == (std::set<int>{ 0, 4, 8, 12 }), qPrintable(said(steps_of(hits, SNURRA_DRUM_KICK))));
	QVERIFY2(steps_of(hits, SNURRA_DRUM_SNARE) == (std::set<int>{ 4, 12 }), qPrintable(said(steps_of(hits, SNURRA_DRUM_SNARE))));
	QVERIFY(steps_of(hits, SNURRA_DRUM_HAT).empty());
	QVERIFY(std::abs(hits[8].velocity[SNURRA_DRUM_KICK] - 0.5f) < 0.01f);
	QVERIFY(std::abs(hits[0].velocity[SNURRA_DRUM_KICK] - 0.9f) < 0.01f);
	/* Heard so: bar 2's kicks begin on their steps. */
	QTRY_VERIFY_WITH_TIMEOUT(follower.hits_of(2, hits), 5000);
	std::vector<float> out(size_t(2 * 16 * SIXTEENTH));
	for (int s = 0; s < 16; ++s) follower.render_add(out.data() + 2 * s * SIXTEENTH, SIXTEENTH, RATE, lead.at_us + int64_t((8 + s / 4.0) * 500000));
	std::set<int> sounded;
	for (int s = 0; s < 16; ++s) {
		float ringing = 0;
		for (int i = std::max(0, s * SIXTEENTH - 400); i < s * SIXTEENTH; ++i) ringing = std::max(ringing, std::abs(out[size_t(2 * i)]));
		for (int i = 0; i < 200; ++i)
			if (std::abs(out[size_t(2 * (s * SIXTEENTH + i))]) > 2 * ringing + 0.05f) {
				sounded.insert(s);
				break;
			}
	}
	QVERIFY2(sounded == (std::set<int>{ 0, 4, 8, 12 }), qPrintable(said(sounded)));
}

/*
 * The steps' editor and the panel's window: a click turns a step on and
 * off, a drag makes it louder or softer, the keys do as much; the bar is
 * kept once written, "as written" only while it is on.
 */
void drum_test::the_steps_are_written_by_a_click_a_drag_and_the_keys_and_kept() {
	QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
	kept.remove(QStringLiteral("drum"));
	auto forget = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("drum")); });
	{
		snurra_drum_panel panel(nullptr);
		QVERIFY(panel.steps_button() && panel.steps_editor() && panel.written_button());
		QVERIFY(!panel.params().written);
		panel.show();
		panel.steps_button()->click();
		QVERIFY(panel.steps_window()->isVisible());
		snurra_drum_steps *steps = panel.steps_editor();
		steps->resize(16 * 30 + 60, 120);
		QVERIFY(QTest::qWaitForWindowExposed(panel.steps_window()));
		steps->resize(16 * 30 + 60, 120);
		QCoreApplication::processEvents();
		/* A click: on, at 0.8; again: off. */
		QTest::mouseClick(steps, Qt::LeftButton, {}, steps->cell(SNURRA_DRUM_KICK, 0).center());
		QCOMPARE(steps->bar()[0].velocity[SNURRA_DRUM_KICK], 0.8f);
		QCOMPARE(panel.params().steps[0].velocity[SNURRA_DRUM_KICK], 0.8f);
		QVERIFY(kept.contains(QStringLiteral("drum/steps")));
		QVERIFY(!kept.contains(QStringLiteral("drum/written")));
		QTest::mouseClick(steps, Qt::LeftButton, {}, steps->cell(SNURRA_DRUM_KICK, 0).center());
		QCOMPARE(steps->bar()[0].velocity[SNURRA_DRUM_KICK], 0.0f);
		/* Pressed and drawn down: on, and softer than 0.8. */
		const QPoint at = steps->cell(SNURRA_DRUM_SNARE, 4).center();
		QTest::mousePress(steps, Qt::LeftButton, {}, at);
		QMouseEvent move(QEvent::MouseMove, QPointF(at + QPoint(0, 40)), steps->mapToGlobal(QPointF(at + QPoint(0, 40))), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
		QCoreApplication::sendEvent(steps, &move);
		QTest::mouseRelease(steps, Qt::LeftButton, {}, at + QPoint(0, 40));
		const float drawn = steps->bar()[4].velocity[SNURRA_DRUM_SNARE];
		QVERIFY2(drawn > 0.1f && drawn < 0.5f, qPrintable(QString::number(drawn)));
		/* The keys: the hat over the snare; Space on, Page Down softer. */
		QCOMPARE(steps->focus_part(), int(SNURRA_DRUM_SNARE));
		QTest::keyClick(steps, Qt::Key_Up);
		QTest::keyClick(steps, Qt::Key_Right);
		QCOMPARE(steps->focus_part(), int(SNURRA_DRUM_HAT));
		QCOMPARE(steps->focus_step(), 5);
		QTest::keyClick(steps, Qt::Key_Space);
		QCOMPARE(steps->bar()[5].velocity[SNURRA_DRUM_HAT], 0.8f);
		QTest::keyClick(steps, Qt::Key_PageDown);
		QVERIFY(std::abs(steps->bar()[5].velocity[SNURRA_DRUM_HAT] - 0.7f) < 0.001f);
		QVERIFY2(steps->accessibleDescription().contains(QStringLiteral("hat")) && steps->accessibleDescription().contains(QStringLiteral("70")),
		         qPrintable(steps->accessibleDescription()));
		QVERIFY(!steps->accessibleName().isEmpty());
		/* As written: played so, and kept while on, nothing when off. */
		panel.written_button()->click();
		QVERIFY(panel.params().written);
		QVERIFY(kept.value(QStringLiteral("drum/written")).toBool());
		panel.written_button()->click();
		QVERIFY(!kept.contains(QStringLiteral("drum/written")));
		panel.written_button()->click();
	}
	{
		/* Kept: a panel made again has the bar, played as written. */
		snurra_drum_panel again(nullptr);
		QVERIFY(again.params().written);
		QVERIFY(std::abs(again.params().steps[5].velocity[SNURRA_DRUM_HAT] - 0.7f) < 0.001f);
		QVERIFY(again.params().steps[4].velocity[SNURRA_DRUM_SNARE] > 0.1f);
		snurra_drum_bar read;
		QVERIFY(!snurra_drum_steps_read(QStringLiteral("1,2|3"), read));
	}
}

/*
 * The pads under the steps, at a quarter of 120 a minute, half a second a
 * sixteenth: struck, the kit is heard at once; recorded, a strike just
 * after a step is written on it at once, one just before a step on that
 * step, but not until it has gone by, or the drums would play it again on
 * the heels of the hand. Nothing while the drums are off; and a
 * controller presses all of it by name.
 */
void drum_test::what_is_struck_on_the_pads_is_heard_and_written_on_its_step() {
	auto forget = [] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("drum")); };
	forget();
	const auto after = qScopeGuard(forget);
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("quiet.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(RATE * 60, [](int) { return 0; }));
	}
	snurra_drum_follower follower;
	snurra_drum_panel panel([&follower] { return &follower; });
	panel.show();
	/* Off: no pad to press, and one a controller presses strikes nothing. */
	QVERIFY(!panel.pad(SNURRA_DRUM_KICK)->isEnabled() && !panel.record_button()->isEnabled());
	QVERIFY(panel.take(QStringLiteral("drum_strike_kick"), 1, 0, false, false));
	std::vector<float> out(2 * 2048);
	auto loudest = [&] {
		std::fill(out.begin(), out.end(), 0.0f);
		follower.render_add(out.data(), int(out.size() / 2), RATE, snurra_clock_us());
		float most = 0;
		for (float one : out) most = std::max(most, std::abs(one));
		return most;
	};
	QCOMPARE(loudest(), 0.0f);
	snurra_follower::lead_t lead;
	lead.source = path;
	lead.grid = snurra_beat_grid{ double(BEAT), 0, 10, RATE };
	lead.at_us = snurra_clock_us();
	lead.frame = 0;
	lead.rate = RATE;
	lead.tempo = 0.25;
	lead.playing = true;
	follower.follow(lead);
	panel.set_on(true);
	/* A controller's button opens the steps, and turns the recording on. */
	QVERIFY(panel.take(QStringLiteral("drum_steps"), 1, 0, false, false));
	QVERIFY(panel.take(QStringLiteral("drum_steps"), 0, 0, false, true));
	QVERIFY(panel.steps_window()->isVisible());
	QVERIFY(panel.pad(SNURRA_DRUM_KICK)->isEnabled());
	double beat = 0;
	QTRY_VERIFY_WITH_TIMEOUT(follower.heard_now(beat, snurra_clock_us()), 5000);
	/* Where in the bar's sixteenths it is now. */
	auto at = [&] {
		double now = 0;
		return follower.heard_now(now, snurra_clock_us()) ? std::fmod(now, 4.0) * 4 : -1.0;
	};
	/* Not recording, a strike is heard and nothing written. */
	QTest::mousePress(panel.pad(SNURRA_DRUM_KICK), Qt::LeftButton);
	QTest::mouseRelease(panel.pad(SNURRA_DRUM_KICK), Qt::LeftButton);
	QVERIFY(loudest() > 0.05f);
	QCOMPARE(snurra_drum_steps_text(panel.params().steps), snurra_drum_steps_text(snurra_drum_bar{}));
	QVERIFY(panel.take(QStringLiteral("drum_record"), 1, 0, false, false));
	QVERIFY(panel.record_button()->isChecked());
	QVERIFY(panel.params().written);
	/* Just after a step: on it, at once. */
	auto wait_for = [&](double from, double to) {
		for (int i = 0; i < 4000; ++i) {
			const double part = at() - std::floor(at());
			if (part >= from && part < to) return true;
			QThread::msleep(1);
		}
		return false;
	};
	QVERIFY(QTest::qWaitForWindowActive(panel.steps_window()));
	QVERIFY(wait_for(0.02, 0.1));
	int step = int(at());
	QTest::keyClick(panel.steps_window(), Qt::Key_1);
	QVERIFY2(at() < step + 0.45, "the machine stood still between the step and the strike");
	QCOMPARE(panel.params().steps[size_t(step)].velocity[SNURRA_DRUM_KICK], 0.8f);
	/* Just before one: on that, once it has gone by. */
	QVERIFY(wait_for(0.6, 0.7));
	step = (int(at()) + 1) % 16;
	QVERIFY(panel.take(QStringLiteral("drum_strike_hat"), 1, 0, false, false));
	QCOMPARE(panel.params().steps[size_t(step)].velocity[SNURRA_DRUM_HAT], 0.0f);
	QTRY_COMPARE_WITH_TIMEOUT(panel.params().steps[size_t(step)].velocity[SNURRA_DRUM_HAT], 0.8f, 3000);
	QVERIFY2(int(at()) == step, "written before its step, or long after");
	/* Closed, or the drums off, it records no more. */
	panel.steps_button()->click();
	QVERIFY(!panel.record_button()->isChecked());
	panel.steps_button()->click();
	panel.record_button()->click();
	panel.set_on(false);
	QTRY_VERIFY(!panel.record_button()->isChecked());
	QVERIFY(!panel.pad(SNURRA_DRUM_HAT)->isEnabled());
}

int run_drum_tests(int argc, char **argv) {
	drum_test test;
	return QTest::qExec(&test, argc, argv);
}


/*
 * As the bass's riff: a bar's own changes are gone with it, and another
 * groove begins only where eight bars do. Heard by the ghost notes, which
 * are the pattern's draws and nothing else.
 */
void drum_test::a_groove_varied_comes_back_until_eight_bars_begin() {
	snurra_drum_params asked;
	asked.memory = 0.5f;
	asked.phrase = 1;
	asked.fill = 0;
	asked.ghost = 0.6f;
	int itself = 0, lines = 0, anew = 0;
	for (uint32_t seed = 1; seed <= 10; ++seed) {
		snurra_drum_composer composer(seed);
		std::map<QString, int> line;
		QString before;
		for (int64_t bar = 0; bar < 64; ++bar) {
			snurra_drum_beat beats[4];
			follower_bars::drums_of(0, beats);
			QString all;
			for (const snurra_drum_step &step : composer.compose(beats, asked, bar)) all += QString::number(int(100 * step.velocity[SNURRA_DRUM_SNARE])) + QLatin1Char(' ');
			++line[all];
			if (bar % 8 != 7) continue;
			const auto most = std::max_element(line.begin(), line.end(), [](const auto &a, const auto &b) { return a.second < b.second; });
			itself += most->second;
			anew += !before.isEmpty() && most->first != before;
			before = most->first;
			++lines;
			line.clear();
		}
	}
	qInfo("%.1f bars of eight the groove itself, another %d times in %d lines", double(itself) / lines, anew, lines);
	QVERIFY2(anew > 5, qPrintable(QString::number(anew)));
	QVERIFY2(itself > 5.8 * lines, qPrintable(QStringLiteral("%1 bars of eight the groove itself").arg(double(itself) / lines)));
}

/*
 * The bars as the default pattern composes them, held to what it composed
 * before there were patterns to choose from: a person's settings sound as
 * they did -- both again since a bar's changes are its own
 * and a groove lasts to an eight-bar line (2026-12-31). Two asks -- as made, and busy, broken and following -- eight
 * bars each from one seed, over a track's drums made by hand.
 */
void drum_test::the_default_pattern_composes_as_before() {
	const auto composed = [](snurra_drum_params asked) {
		snurra_drum_composer composer(5);
		QString text;
		for (int64_t bar = 0; bar < 8; ++bar) {
			snurra_drum_beat beats[4];
			follower_bars::drums_of(bar, beats);
			const snurra_drum_bar hits = composer.compose(beats, asked, bar);
			for (const snurra_drum_step &step : hits)
				text += QStringLiteral("%1,%2,%3 ").arg(follower_bars::hundredths(step.velocity[0]), follower_bars::hundredths(step.velocity[1]),
				                                       follower_bars::hundredths(step.velocity[2]));
			text += QLatin1Char('\n');
		}
		return text;
	};
	snurra_drum_params busy;
	busy.density = 0.8f;
	busy.broken = 0.6f;
	busy.ghost = 0.6f;
	busy.fill = 0.8f;
	busy.memory = 0.3f;
	busy.phrase = 2;
	busy.follow = 0.7f;
	busy.space = 0.3f;
	QCOMPARE(follower_bars::digest(composed(snurra_drum_params())), QStringLiteral("46402d5fcebe59aa"));
	QCOMPARE(follower_bars::digest(composed(busy)), QStringLiteral("d5d64cd6ff00d195"));
}
#include "drum_test.moc"
