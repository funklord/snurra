/*
 * The chord follower's parts (chord_follower.h): the bars of chords it
 * composes from what it heard and its parameters, its voice, and the
 * follower reading a file a bar ahead.
 */
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include <cmath>
#include <cstdio>
#include <set>

#include "snurra/beats.h"
#include "snurra/chord_follower.h"
#include "snurra/guitar_follower.h"
#include "snurra/organ_follower.h"
#include "snurra/clock.h"
#include "test_bytes.h"
#include "follower_bars.h"

namespace {
constexpr int RATE = 48000;
constexpr int BEAT = 24000;   /* 120 BPM */

double hz(int midi) { return 440.0 * std::pow(2.0, (midi - 69) / 12.0); }

/* A beat of a chord's notes, sines, and a kick's thump on the sixteenths
 * asked. */
snurra_bass_beat heard(const std::vector<int> &notes, const std::vector<int> &kicks = {}) {
	std::vector<float> out(size_t(2 * BEAT));
	for (int i = 0; i < BEAT; ++i) {
		double v = 0;
		for (int n : notes) v += 0.15 * std::sin(2 * M_PI * hz(n) * i / RATE);
		const int sixteenth = i / (BEAT / 4), into = i % (BEAT / 4);
		for (int k : kicks)
			if (k == sixteenth) v += 0.6 * std::exp(-double(into) / 1500.0) * std::sin(2 * M_PI * 50 * i / RATE);
		out[size_t(2 * i)] = out[size_t(2 * i + 1)] = float(v);
	}
	return snurra_bass_hear(out.data(), BEAT, RATE);
}

/* Am, F, C, G, a beat each, a kick on each beat. */
const int ROOTS[4] = { 57, 53, 60, 55 };
const bool MINOR[4] = { true, false, false, false };
void progression(snurra_bass_beat beats[4]) {
	for (int b = 0; b < 4; ++b) beats[b] = heard({ ROOTS[b], ROOTS[b] + (MINOR[b] ? 3 : 4), ROOTS[b] + 7 }, { 0 });
}
void one_chord(snurra_bass_beat beats[4]) {
	for (int b = 0; b < 4; ++b) beats[b] = heard({ 57, 60, 64 }, { 0 });
}

uint16_t triad(int root, bool minor) {
	return uint16_t(1u << (root % 12) | 1u << ((root + (minor ? 3 : 4)) % 12) | 1u << ((root + 7) % 12));
}

std::set<int> onsets(const snurra_chord_bar &bar) {
	std::set<int> got;
	for (int s = 0; s < 16; ++s)
		if (bar[size_t(s)].on) got.insert(s);
	return got;
}

QString said(const std::set<int> &steps) {
	QStringList words;
	for (int s : steps) words << QString::number(s);
	return words.join(QLatin1Char(' '));
}

/* A plain ask: nothing but what the test names moves the bar. */
snurra_chord_params plain() {
	snurra_chord_params asked;
	asked.follow = 1;
	asked.density = 0;
	asked.push = 0;
	asked.colour = 0;
	asked.spread = 0;
	asked.smooth = 0;
	asked.space = 0;
	asked.memory = 1;
	return asked;
}

const std::array<float, 4> LOUD{ { 1, 1, 1, 1 } };
}

class chord_test : public QObject {
	Q_OBJECT

private slots:
	void it_follows_the_chords_or_holds_the_key();
	void busy_is_the_chords_in_a_bar();
	void push_puts_the_chords_between_the_beats_or_on_them();
	void colour_adds_the_seventh_and_the_ninth();
	void spread_opens_the_voicing();
	void smooth_moves_the_notes_least();
	void space_answers_where_the_tracks_harmony_is_quiet();
	void length_holds_each_chord_into_the_next();
	void memory_keeps_a_rhythm();
	void the_voice_sounds_the_chord_and_lets_it_go();
	void the_follower_plays_a_files_chords_a_bar_ahead();
	void the_guitar_scratches_disco_sixteenths_over_the_chords();
	void the_guitar_picks_an_arpeggio();
	void the_guitar_rings_and_a_muted_stroke_does_not();
	void the_guitars_strings_are_in_tune();
	void a_note_plucked_again_sounds_the_same();
	void a_picked_chord_rings_under_its_notes();
	void the_guitar_heard_in_files();
	void the_guitar_follower_plays_a_files_chords();
	void the_organ_sounds_its_drawbars_and_the_house_organ_dies();
	void the_organ_follower_plays_a_files_chords();
	void a_follower_plays_on_wherever_the_deck_jumps();
	void the_default_patterns_compose_as_before();
	void each_chord_pattern_plays_its_own_places();
	void each_guitar_pattern_plays_its_own_strokes();
};

/*
 * Am, F, C, G, a beat each: held, one chord on each beat, each the triad
 * heard, from its root. Following nothing, in A minor: one chord, A
 * minor's, the bar through.
 */
void chord_test::it_follows_the_chords_or_holds_the_key() {
	snurra_bass_beat beats[4];
	progression(beats);
	snurra_chord_params asked = plain();
	snurra_chord_composer composer;
	snurra_chord_bar bar = composer.compose(beats, LOUD, -1, asked);
	QCOMPARE(said(onsets(bar)), QStringLiteral("0 4 8 12"));
	for (int b = 0; b < 4; ++b) {
		const snurra_chord_step &step = bar[size_t(4 * b)];
		QCOMPARE(step.mask, triad(ROOTS[b], MINOR[b]));
		QCOMPARE(step.bottom % 12, ROOTS[b] % 12);
		QVERIFY2(step.bottom >= asked.lowest && step.bottom < asked.lowest + 12, qPrintable(QString::number(step.bottom)));
		QCOMPARE(int(step.notes().size()), 3);
	}
	asked.follow = 0;
	bar = composer.compose(beats, LOUD, 9 + 12, asked);
	QCOMPARE(said(onsets(bar)), QStringLiteral("0"));
	QCOMPARE(bar[0].mask, triad(57, true));
}

void chord_test::busy_is_the_chords_in_a_bar() {
	snurra_bass_beat beats[4];
	one_chord(beats);
	snurra_chord_composer composer;
	snurra_chord_params asked = plain();
	for (float density : { 0.0f, 0.2f, 0.5f, 1.0f }) {
		asked.density = density;
		QCOMPARE(int(onsets(composer.compose(beats, LOUD, -1, asked)).size()), 1 + int(std::lround(density * 15)));
	}
}

/* A kick on each beat: four chords pushed back are the off-beat eighths,
 * house's stabs; pushed forward, the beats. */
void chord_test::push_puts_the_chords_between_the_beats_or_on_them() {
	snurra_bass_beat beats[4];
	one_chord(beats);
	snurra_chord_params asked = plain();
	asked.density = 0.2f;
	for (uint32_t seed = 1; seed <= 20; ++seed) {
		snurra_chord_composer composer(seed);
		asked.push = -1;
		QCOMPARE(said(onsets(composer.compose(beats, LOUD, -1, asked))), QStringLiteral("2 6 10 14"));
		asked.push = 1;
		QCOMPARE(said(onsets(composer.compose(beats, LOUD, -1, asked))), QStringLiteral("0 4 8 12"));
	}
}

/* A minor's seventh is G; C major's, with no B flat heard, B; and the
 * ninth on top of that. */
void chord_test::colour_adds_the_seventh_and_the_ninth() {
	snurra_bass_beat beats[4];
	progression(beats);
	snurra_chord_params asked = plain();
	snurra_chord_composer composer;
	asked.colour = 0.5f;
	snurra_chord_bar bar = composer.compose(beats, LOUD, -1, asked);
	QCOMPARE(bar[0].mask, uint16_t(triad(57, true) | 1u << 7));
	QCOMPARE(bar[8].mask, uint16_t(triad(60, false) | 1u << 11));
	asked.colour = 1;
	bar = composer.compose(beats, LOUD, -1, asked);
	QCOMPARE(bar[0].mask, uint16_t(triad(57, true) | 1u << 7 | 1u << 11));
	QCOMPARE(int(bar[0].notes().size()), 5);
}

void chord_test::spread_opens_the_voicing() {
	snurra_bass_beat beats[4];
	progression(beats);
	snurra_chord_params asked = plain();
	asked.colour = 0.5f;
	snurra_chord_composer composer;
	for (const float spread : { 0.0f, 1.0f }) {
		asked.spread = spread;
		const snurra_chord_bar bar = composer.compose(beats, LOUD, -1, asked);
		for (int s : onsets(bar)) {
			const std::vector<int> notes = bar[size_t(s)].notes();
			const int span = notes.back() - notes.front();
			if (spread == 0) QVERIFY2(span < 12, qPrintable(QString::number(span)));
			else QVERIFY2(span > 12, qPrintable(QString::number(span)));
		}
	}
}

/* Am F C G: voiced from each root, the notes move as a block, further
 * than voiced each nearest the one before. */
void chord_test::smooth_moves_the_notes_least() {
	snurra_bass_beat beats[4];
	progression(beats);
	snurra_chord_params asked = plain();
	auto moved = [&beats, &asked](float smooth) {
		asked.smooth = smooth;
		snurra_chord_composer composer;
		const snurra_chord_bar bar = composer.compose(beats, LOUD, -1, asked);
		int sum = 0;
		for (int b = 1; b < 4; ++b) {
			const std::vector<int> from = bar[size_t(4 * b - 4)].notes(), to = bar[size_t(4 * b)].notes();
			for (size_t i = 0; i < std::min(from.size(), to.size()); ++i) sum += std::abs(to[i] - from[i]);
		}
		return sum;
	};
	const int block = moved(0), led = moved(1);
	QVERIFY2(led * 2 < block, qPrintable(QStringLiteral("led %1, block %2").arg(led).arg(block)));
	/* And led, not every chord stands on its root. */
	asked.smooth = 1;
	snurra_chord_composer composer;
	const snurra_chord_bar bar = composer.compose(beats, LOUD, -1, asked);
	int on_root = 0;
	for (int b = 0; b < 4; ++b) on_root += bar[size_t(4 * b)].bottom % 12 == ROOTS[b] % 12;
	QVERIFY2(on_root < 4, qPrintable(QString::number(on_root)));
}

/* The track's harmony loud on beats 0 and 2: with space, the chords are
 * only on 1 and 3; without, everywhere. */
void chord_test::space_answers_where_the_tracks_harmony_is_quiet() {
	snurra_bass_beat beats[4];
	one_chord(beats);
	snurra_chord_params asked = plain();
	asked.density = 1;
	const std::array<float, 4> harmony{ { 1, 0.1f, 1, 0.1f } };
	snurra_chord_composer composer;
	QCOMPARE(int(onsets(composer.compose(beats, harmony, -1, asked)).size()), 16);
	asked.space = 1;
	for (int s : onsets(composer.compose(beats, harmony, -1, asked))) QVERIFY2(s / 4 == 1 || s / 4 == 3, qPrintable(QString::number(s)));
	QCOMPARE(int(onsets(composer.compose(beats, harmony, -1, asked)).size()), 8);
}

void chord_test::length_holds_each_chord_into_the_next() {
	snurra_bass_beat beats[4];
	progression(beats);
	snurra_chord_params asked = plain();
	snurra_chord_composer composer;
	asked.length = 1;
	snurra_chord_bar bar = composer.compose(beats, LOUD, -1, asked);
	QCOMPARE(bar[0].steps, 4.0f);
	QCOMPARE(bar[8].steps, 4.0f);
	QCOMPARE(bar[12].steps, 20.0f);
	asked.length = 0;
	bar = composer.compose(beats, LOUD, -1, asked);
	QVERIFY2(bar[0].steps < 1, qPrintable(QString::number(bar[0].steps)));
}

void chord_test::memory_keeps_a_rhythm() {
	snurra_bass_beat beats[4];
	one_chord(beats);
	snurra_chord_params asked = plain();
	asked.density = 0.6f;
	auto rhythms = [&beats, &asked](float memory) {
		asked.memory = memory;
		snurra_chord_composer composer(7);
		std::set<QString> seen;
		for (int bar = 0; bar < 8; ++bar) seen.insert(said(onsets(composer.compose(beats, LOUD, -1, asked, bar))));
		return int(seen.size());
	};
	QCOMPARE(rhythms(1), 1);
	QVERIFY2(rhythms(0) > 4, qPrintable(QString::number(rhythms(0))));
}

/*
 * A minor, A3 C4 E4, played: its three notes are what is heard most; a
 * slow swell is quieter in its first 50 ms than a quick one; let go, it
 * dies away. A chord after it sharing two notes keeps them sounding.
 */
void chord_test::the_voice_sounds_the_chord_and_lets_it_go() {
	snurra_chord_params sound;
	sound.attack = 0;
	sound.bright = 0.7f;
	snurra_chord_voice voice;
	const int am[3] = { 57, 60, 64 };
	voice.chord(am, 3, 1);
	std::vector<float> held(size_t(2 * RATE / 2), 0.0f);
	voice.render_add(held.data(), RATE / 2, RATE, sound);
	const snurra_bass_beat beat = snurra_bass_hear(held.data(), RATE / 2, RATE);
	std::vector<int> order(12);
	for (int pc = 0; pc < 12; ++pc) order[size_t(pc)] = pc;
	std::sort(order.begin(), order.end(), [&beat](int a, int b) { return beat.chroma[size_t(a)] > beat.chroma[size_t(b)]; });
	QCOMPARE(std::set<int>(order.begin(), order.begin() + 3), (std::set<int>{ 9, 0, 4 }));
	float loudest = 0;
	for (float v : held) loudest = std::max(loudest, std::abs(v));
	QVERIFY2(loudest > 0.05f && loudest <= 1.0f, qPrintable(QString::number(loudest)));
	/* The swell. */
	auto first_50ms = [&am](float attack) {
		snurra_chord_params slow;
		slow.attack = attack;
		snurra_chord_voice fresh;
		fresh.chord(am, 3, 1);
		std::vector<float> out(size_t(2 * RATE / 20), 0.0f);
		fresh.render_add(out.data(), RATE / 20, RATE, slow);
		double power = 0;
		for (float v : out) power += double(v) * v;
		return power;
	};
	QVERIFY2(first_50ms(0.8f) * 4 < first_50ms(0), qPrintable(QStringLiteral("%1 %2").arg(first_50ms(0.8f)).arg(first_50ms(0))));
	/* A C F after it: A and C go on, E goes. */
	const int f[3] = { 57, 60, 65 };
	voice.chord(f, 3, 1);
	QVERIFY(voice.held());
	voice.release();
	QVERIFY(!voice.held());
	std::vector<float> after(size_t(2 * RATE * 4), 0.0f);
	voice.render_add(after.data(), RATE * 4, RATE, sound);
	float tail = 0;
	for (size_t i = after.size() - 200; i < after.size(); ++i) tail = std::max(tail, std::abs(after[i]));
	QVERIFY2(tail < 1e-3f, qPrintable(QString::number(tail)));
	QVERIFY(!voice.sounding());
}

/*
 * A file of Am, F, C, G, a bar each: the follower, told a deck plays it,
 * composes each bar's chord from the file itself, a bar ahead.
 */
void chord_test::the_follower_plays_a_files_chords_a_bar_ahead() {
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("chords.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(RATE * 40, [&](int i) {
			const int c = (i / (4 * BEAT)) % 4;
			double v = 0;
			for (int n : { ROOTS[c], ROOTS[c] + (MINOR[c] ? 3 : 4), ROOTS[c] + 7 }) v += std::sin(2 * M_PI * hz(n) * i / RATE);
			return int(3000 * v);
		}));
	}
	snurra_chord_follower follower;
	snurra_chord_params asked = plain();
	asked.density = 0.2f;
	follower.set_params(asked);
	snurra_follower::lead_t lead;
	lead.source = path;
	lead.grid = snurra_beat_grid{ double(BEAT), 0, 10, RATE };
	lead.at_us = snurra_clock_us();
	lead.frame = int64_t(4.5 * BEAT);
	lead.rate = RATE;
	lead.tempo = 0.001;
	lead.playing = true;
	follower.follow(lead);
	follower.set_on(true);
	QTRY_COMPARE_WITH_TIMEOUT(follower.bar_now(), int64_t(1), 3000);
	for (int bar = 1; bar <= 1; ++bar) {
		snurra_chord_bar chords;
		QTRY_VERIFY_WITH_TIMEOUT(follower.chords_of(bar, chords), 3000);
		QVERIFY(!onsets(chords).empty());
		for (int s : onsets(chords)) QCOMPARE(chords[size_t(s)].mask, triad(ROOTS[bar % 4], MINOR[bar % 4]));
	}
}

/*
 * The guitar follower (guitar_follower.h): disco's scratch over Am, F, C,
 * G a beat each -- every sixteenth a stroke, down on the even ones and up
 * on the odd; the off-beat eighths (push left) ringing, each beat's
 * chord's own notes, high on the neck; every other stroke but a chord's
 * first a muted scratch. Without mute, every one rings.
 */
void chord_test::the_guitar_scratches_disco_sixteenths_over_the_chords() {
	snurra_bass_beat beats[4];
	progression(beats);
	snurra_guitar_params asked;
	asked.follow = 1;
	asked.density = 1;
	asked.push = -0.5f;
	asked.mute = 1;
	asked.colour = 0;
	asked.position = 1;
	asked.memory = 1;
	snurra_guitar_composer composer;
	const snurra_guitar_bar bar = composer.compose(beats, LOUD, -1, asked);
	for (int s = 0; s < 16; ++s) {
		const snurra_guitar_step &step = bar[size_t(s)];
		const QString at = QStringLiteral("step %1").arg(s);
		QVERIFY2(step.on, qPrintable(at));
		QCOMPARE(step.up, s % 2 == 1);
		QCOMPARE(step.mask, triad(ROOTS[s / 4] % 12, MINOR[s / 4]));
		const bool rings = s % 4 == 2 || s % 4 == 0;   /* the accents, and each beat's new chord */
		QVERIFY2(step.dead == !rings, qPrintable(at));
		if (!step.dead)
			for (int n : step.notes()) QVERIFY2(n >= 59 && n <= 79, qPrintable(at + QStringLiteral(" note %1").arg(n)));
	}
	asked.mute = 0;
	snurra_guitar_composer open;
	const snurra_guitar_bar rung = open.compose(beats, LOUD, -1, asked);
	for (int s = 0; s < 16; ++s) QVERIFY(rung[size_t(s)].on && !rung[size_t(s)].dead);
}

/* Picked: a note a stroke, up the chord and down again. */
void chord_test::the_guitar_picks_an_arpeggio() {
	snurra_bass_beat beats[4];
	one_chord(beats);
	snurra_guitar_params asked;
	asked.follow = 1;
	asked.density = 1;
	asked.mute = 0;
	asked.colour = 0;
	asked.pick = 1;
	asked.memory = 1;
	snurra_guitar_composer composer;
	const snurra_guitar_bar bar = composer.compose(beats, LOUD, -1, asked);
	QStringList strings;
	for (int s = 0; s < 8; ++s) strings << QString::number(bar[size_t(s)].string);
	QCOMPARE(strings.join(QLatin1Char(' ')), QStringLiteral("0 1 2 1 0 1 2 1"));
}

/*
 * The voice: A minor strummed rings, its A loudest of the three notes'
 * neighbourhood and still sounding after half a second; a muted stroke
 * is gone within a tenth of a second.
 */
void chord_test::the_guitar_rings_and_a_muted_stroke_does_not() {
	snurra_guitar_params sound;
	sound.wah = 0;
	sound.level = 1;
	auto peak = [](const std::vector<float> &out, size_t from, size_t to) {
		float most = 0;
		for (size_t i = 2 * from; i < 2 * to && i < out.size(); ++i) most = std::max(most, std::abs(out[i]));
		return most;
	};
	const int chord[3] = { 57, 60, 64 };
	snurra_guitar_voice rings;
	rings.stroke(chord, 3, false, false, 1, RATE);
	std::vector<float> out(size_t(2 * RATE), 0.0f);
	rings.render_add(out.data(), RATE, RATE, sound);
	QVERIFY2(peak(out, 0, RATE / 10) > 0.05f, qPrintable(QString::number(peak(out, 0, RATE / 10))));
	QVERIFY2(peak(out, RATE / 2, RATE / 2 + RATE / 10) > 0.01f, qPrintable(QString::number(peak(out, RATE / 2, RATE / 2 + RATE / 10))));
	/* Its A at 220 Hz: more there than a semitone off. */
	double at = 0, off = 0;
	for (int i = 0; i < RATE / 2; ++i) {
		at += out[size_t(2 * i)] * std::sin(2 * M_PI * 220 * i / RATE);
		off += out[size_t(2 * i)] * std::sin(2 * M_PI * 233 * i / RATE);
	}
	QVERIFY2(std::abs(at) > 2 * std::abs(off), qPrintable(QStringLiteral("%1 %2").arg(at).arg(off)));
	snurra_guitar_voice muted;
	muted.stroke(chord, 3, false, true, 1, RATE);
	std::fill(out.begin(), out.end(), 0.0f);
	muted.render_add(out.data(), RATE, RATE, sound);
	QVERIFY2(peak(out, 0, RATE / 50) > 0.01f, "a scratch is heard");
	QVERIFY2(peak(out, RATE / 10, RATE) < 1e-3f, qPrintable(QString::number(peak(out, RATE / 10, RATE))));
}

/*
 * A note plucked again is the same note: its first three harmonics as loud
 * each time, within what a hand does. Plucks of noise alone were each of a
 * sound of its own.
 */
void chord_test::a_note_plucked_again_sounds_the_same() {
	snurra_guitar_params sound;
	sound.wah = 0;
	const int note = 52;
	const double hz = 440 * std::pow(2.0, (note - 69) / 12.0);
	snurra_guitar_voice voice;
	double least[3] = { 1e9, 1e9, 1e9 }, most[3] = {};
	for (int pluck = 0; pluck < 12; ++pluck) {
		voice.stroke(&note, 1, false, false, 1, RATE);
		std::vector<float> out(size_t(RATE), 0.0f);
		voice.render_add(out.data(), RATE / 2, RATE, sound);
		for (int harmonic = 0; harmonic < 3; ++harmonic) {
			double real = 0, other = 0;
			for (int i = 0; i < RATE / 2; ++i) {
				const double window = 0.5 - 0.5 * std::cos(4 * M_PI * i / RATE), turn = 2 * M_PI * hz * (harmonic + 1) * i / RATE;
				real += window * double(out[size_t(2 * i)]) * std::cos(turn);
				other += window * double(out[size_t(2 * i)]) * std::sin(turn);
			}
			least[harmonic] = std::min(least[harmonic], std::hypot(real, other));
			most[harmonic] = std::max(most[harmonic], std::hypot(real, other));
		}
	}
	qInfo("the loudest over the quietest of twelve: %.2f, %.2f, %.2f", most[0] / least[0], most[1] / least[1], most[2] / least[2]);
	for (int harmonic = 0; harmonic < 3; ++harmonic)
		QVERIFY2(most[harmonic] < 1.5 * least[harmonic], qPrintable(QStringLiteral("harmonic %1: %2 to %3").arg(harmonic + 1).arg(least[harmonic]).arg(most[harmonic])));
}

/*
 * Notes picked one after another ring together, as a held chord's do; one
 * that is no note of the next chord is let go as that is begun. Each was
 * played on the lowest string, and stopped the one before.
 */
void chord_test::a_picked_chord_rings_under_its_notes() {
	snurra_guitar_params sound;
	sound.wah = 0;
	const int minor[3] = { 57, 60, 64 }, next[3] = { 57, 62, 65 };
	snurra_guitar_voice voice;
	std::vector<float> out(size_t(2 * RATE), 0.0f);
	const auto loud = [&out](int note, int from) {
		const double hz = 440 * std::pow(2.0, (note - 69) / 12.0);
		double real = 0, other = 0;
		for (int i = 0; i < RATE / 4; ++i) {
			const double window = 0.5 - 0.5 * std::cos(2 * M_PI * i / (RATE / 4)), v = window * double(out[size_t(2 * (from + i))] + out[size_t(2 * (from + i) + 1)]);
			real += v * std::cos(2 * M_PI * hz * i / RATE);
			other += v * std::sin(2 * M_PI * hz * i / RATE);
		}
		return std::hypot(real, other) / RATE;
	};
	constexpr int APART = RATE / 8;
	int at = 0;
	for (int i = 0; i < 3; ++i) {
		voice.stroke(minor, 3, false, false, 1, RATE, i);
		voice.render_add(out.data() + 2 * at, APART, RATE, sound);
		at += APART;
	}
	voice.render_add(out.data() + 2 * at, 2 * APART, RATE, sound);
	const double least = loud(59, at);   /* between two of them: none */
	for (int note : minor) QVERIFY2(loud(note, at) > 5 * least, qPrintable(QStringLiteral("%1: %2, nothing is %3").arg(note).arg(loud(note, at)).arg(least)));
	at += 2 * APART;
	/* Another chord with the same A: that rings on, the C and E do not. */
	voice.stroke(next, 3, false, false, 1, RATE, 1);
	voice.render_add(out.data() + 2 * at, 3 * APART, RATE, sound);
	at += APART;
	QVERIFY2(loud(57, at) > 5 * loud(60, at) && loud(57, at) > 5 * loud(64, at),
	         qPrintable(QStringLiteral("A %1, C %2, E %3").arg(loud(57, at)).arg(loud(60, at)).arg(loud(64, at))));
}

/*
 * Each string in tune, all the way up the neck, dark or bright: the note
 * strongest within 2 cents of its own, and nothing standing under it. By
 * whole samples they were up to 18 cents out, each its own way.
 */
void chord_test::the_guitars_strings_are_in_tune() {
	for (const float tone : { 0.0f, 0.5f, 1.0f }) {
		snurra_guitar_params sound;
		sound.wah = 0;
		sound.tone = tone;
		for (int note = 40; note <= 84; note += 3) {
			snurra_guitar_voice voice;
			voice.stroke(&note, 1, false, false, 1, RATE);
			std::vector<float> out(size_t(2 * RATE), 0.0f);
			voice.render_add(out.data(), RATE, RATE, sound);
			const double hz = 440 * std::pow(2.0, (note - 69) / 12.0);
			const auto at = [&](double asked) {
				double real = 0, other = 0;
				for (int i = 0; i < RATE; ++i) {
					const double window = 0.5 - 0.5 * std::cos(2 * M_PI * i / RATE);
					real += window * double(out[size_t(2 * i)]) * std::cos(2 * M_PI * asked * i / RATE);
					other += window * double(out[size_t(2 * i)]) * std::sin(2 * M_PI * asked * i / RATE);
				}
				return std::hypot(real, other);
			};
			double best = 0, cents_off = 0;
			for (double cents = -30; cents <= 30; cents += 0.5)
				if (const double here = at(hz * std::pow(2.0, cents / 1200)); here > best) {
					best = here;
					cents_off = cents;
				}
			QVERIFY2(std::abs(cents_off) <= 2, qPrintable(QStringLiteral("note %1 at tone %2 is %3 cents out").arg(note).arg(double(tone)).arg(cents_off)));
			QVERIFY2(at(0) < 0.05 * best, qPrintable(QStringLiteral("note %1 stands %2 of its own to one side").arg(note).arg(at(0) / best)));
		}
	}
}

/*
 * A listening, not a check: four bars of each of the guitar's styles over
 * Am, F, C, G a beat each at 120 BPM, with a kick under them, written as
 * WAV files into $SNURRA_GUITAR_HEARD (a folder) to be heard. Skipped
 * without it.
 */
void chord_test::the_guitar_heard_in_files() {
	const QString folder = qEnvironmentVariable("SNURRA_GUITAR_HEARD");
	if (folder.isEmpty()) QSKIP("no $SNURRA_GUITAR_HEARD");
	struct style_t {
		const char *name;
		float density, push, mute, colour, position, pick, length, swing, wah;
	};
	const style_t styles[] = { { "disco-scratch", 1.0f, -0.4f, 0.75f, 0.7f, 0.8f, 0, 0.2f, 0, 0.2f },
		                       { "funk-chops", 0.6f, 0.2f, 0.5f, 0.8f, 0.6f, 0, 0.15f, 0.3f, 0.6f },
		                       { "house-stabs", 0.2f, -1.0f, 0, 0.7f, 0.6f, 0, 0.35f, 0, 0.1f },
		                       { "arpeggio", 0.75f, 0, 0, 0.5f, 0.4f, 1, 0.9f, 0, 0 } };
	snurra_bass_beat beats[4];
	progression(beats);
	constexpr int SIXTEENTH = BEAT / 4;
	for (const style_t &style : styles) {
		snurra_guitar_params asked;
		asked.follow = 1;
		asked.density = style.density;
		asked.push = style.push;
		asked.mute = style.mute;
		asked.colour = style.colour;
		asked.position = style.position;
		asked.pick = style.pick;
		asked.length = style.length;
		asked.wah = style.wah;
		asked.level = 0.8f;
		snurra_guitar_composer composer;
		snurra_guitar_voice voice;
		std::vector<float> out(size_t(2 * 16 * SIXTEENTH * 4), 0.0f);
		/* As the follower plays them: each stroke at its sixteenth, an off
		 * one swung late, and let go when its length is up. */
		size_t ring_end = SIZE_MAX, made = 0;
		auto render_to = [&](size_t to) {
			while (made < to) {
				const size_t until = ring_end > made && ring_end < to ? ring_end : to;
				voice.render_add(out.data() + 2 * made, int(until - made), RATE, asked);
				made = until;
				if (made == ring_end) {
					voice.release();
					ring_end = SIZE_MAX;
				}
			}
		};
		for (int b = 0; b < 4; ++b) {
			const snurra_guitar_bar bar = composer.compose(beats, LOUD, -1, asked, b);
			for (int s = 0; s < 16; ++s) {
				const snurra_guitar_step &step = bar[size_t(s)];
				const size_t at = size_t((b * 16 + s) * SIXTEENTH) + (s % 2 ? size_t(style.swing / 3 * SIXTEENTH) : 0);
				render_to(at);
				if (!step.on) continue;
				std::vector<int> notes = step.notes();
				voice.stroke(notes.data(), int(notes.size()), step.up, step.dead, step.velocity, RATE, step.string);
				ring_end = at + size_t(step.steps * SIXTEENTH);
			}
		}
		render_to(out.size() / 2);
		/* A kick on each beat, so the pattern is heard against the beat. */
		for (size_t f = 0; f * 2 < out.size(); ++f) {
			const size_t into = f % size_t(BEAT);
			const double kick = 0.5 * std::exp(-double(into) / 3000.0) * std::sin(2 * M_PI * 55 * double(into) / RATE);
			out[2 * f] += float(kick);
		}
		QFile file(QDir(folder).filePath(QStringLiteral("guitar-%1.wav").arg(QLatin1String(style.name))));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(int(out.size() / 2), [&out](int i) { return int(std::lround(out[size_t(2 * i)] * 20000)); }));
		std::printf("%s\n", qPrintable(file.fileName()));
	}
}

/*
 * Live, as the chord follower's: the guitar following a file of chords a
 * bar each, its bar 1's ringing strokes the bar's chord.
 */
void chord_test::the_guitar_follower_plays_a_files_chords() {
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("chords.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(RATE * 40, [&](int i) {
			const int c = (i / (4 * BEAT)) % 4;
			double v = 0;
			for (int n : { ROOTS[c], ROOTS[c] + (MINOR[c] ? 3 : 4), ROOTS[c] + 7 }) v += std::sin(2 * M_PI * hz(n) * i / RATE);
			return int(3000 * v);
		}));
	}
	snurra_guitar_follower follower;
	snurra_guitar_params asked;
	asked.follow = 1;
	asked.colour = 0;
	asked.memory = 1;
	follower.set_params(asked);
	snurra_follower::lead_t lead;
	lead.source = path;
	lead.grid = snurra_beat_grid{ double(BEAT), 0, 10, RATE };
	lead.at_us = snurra_clock_us();
	lead.frame = int64_t(4.5 * BEAT);
	lead.rate = RATE;
	lead.tempo = 0.001;
	lead.playing = true;
	follower.follow(lead);
	follower.set_on(true);
	QTRY_COMPARE_WITH_TIMEOUT(follower.bar_now(), int64_t(1), 3000);
	snurra_guitar_bar strokes;
	QTRY_VERIFY_WITH_TIMEOUT(follower.strokes_of(1, strokes), 3000);
	int rung = 0;
	for (int s = 0; s < 16; ++s) {
		if (!strokes[size_t(s)].on || strokes[size_t(s)].dead) continue;
		++rung;
		QCOMPARE(strokes[size_t(s)].mask, triad(ROOTS[1], MINOR[1]));
	}
	QVERIFY(rung > 0);
}

/*
 * The organ (organ_follower.h): A3 held on the gospel organ sounds its
 * 16' an octave down (110 Hz), its 8' (220) and its 4' (440), and not
 * the jazz organ's missing 4' there; the house organ dies to a third
 * while held, the gospel's does not; the rotor, at speed, moves the sound
 * between left and right, still it does not.
 */
void chord_test::the_organ_sounds_its_drawbars_and_the_house_organ_dies() {
	auto at = [](const std::vector<float> &out, double hz, size_t from, size_t frames) {
		double c = 0, s = 0;
		for (size_t i = 0; i < frames; ++i) {
			const double x = out[2 * (from + i)];
			c += x * std::cos(2 * M_PI * hz * double(i) / RATE);
			s += x * std::sin(2 * M_PI * hz * double(i) / RATE);
		}
		return 2 * std::sqrt(c * c + s * s) / double(frames);
	};
	const int note[1] = { 57 };
	auto play = [&](int organ, float rotor, float seconds) {
		snurra_organ_params sound;
		sound.organ = organ;
		sound.rotor = rotor;
		sound.percussion = 0;
		sound.click = 0;
		sound.drive = 0;
		sound.level = 1;
		snurra_organ_voice voice;
		voice.chord(note, 1, 1);
		std::vector<float> out(size_t(2 * RATE * seconds), 0.0f);
		voice.render_add(out.data(), int(RATE * seconds), RATE, sound);
		return out;
	};
	const std::vector<float> gospel = play(SNURRA_ORGAN_GOSPEL, 0, 2);
	const double g110 = at(gospel, 110, RATE / 2, RATE / 2), g220 = at(gospel, 220, RATE / 2, RATE / 2), g440 = at(gospel, 440, RATE / 2, RATE / 2);
	QVERIFY2(g110 > 0.01 && g220 > 0.01 && g440 > 0.01, qPrintable(QStringLiteral("%1 %2 %3").arg(g110).arg(g220).arg(g440)));
	const std::vector<float> jazz = play(SNURRA_ORGAN_JAZZ, 0, 1);
	QVERIFY2(at(jazz, 440, RATE / 2, RATE / 2) < 0.1 * at(jazz, 220, RATE / 2, RATE / 2), "the jazz organ's 4' out");
	const double gospel_late = at(gospel, 220, size_t(1.5 * RATE), RATE / 4), gospel_early = at(gospel, 220, RATE / 10, RATE / 4);
	QVERIFY2(std::abs(gospel_late / gospel_early - 1) < 0.05, qPrintable(QString::number(gospel_late / gospel_early)));
	const std::vector<float> house = play(SNURRA_ORGAN_HOUSE, 0, 2);
	const double house_late = at(house, 220, size_t(1.5 * RATE), RATE / 4), house_early = at(house, 220, RATE / 50, RATE / 10);
	QVERIFY2(house_late < 0.6 * house_early, qPrintable(QString::number(house_late / house_early)));
	/* Left against right, over a second once the rotor is up to speed. */
	auto sway = [](const std::vector<float> &out) {
		double most = 0;
		for (size_t i = size_t(RATE); i + 1 < out.size() / 2; i += RATE / 200) most = std::max(most, std::abs(double(out[2 * i]) - out[2 * i + 1]));
		return most;
	};
	QVERIFY2(sway(play(SNURRA_ORGAN_GOSPEL, 0, 2)) < 1e-6, "still, it sways");
	QVERIFY2(sway(play(SNURRA_ORGAN_GOSPEL, 1, 2)) > 0.01, "at speed, it does not sway");
}

/* Live: the organ following a file of chords, its bar 1 the bar's chord. */
void chord_test::the_organ_follower_plays_a_files_chords() {
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("chords.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(RATE * 40, [&](int i) {
			const int c = (i / (4 * BEAT)) % 4;
			double v = 0;
			for (int n : { ROOTS[c], ROOTS[c] + (MINOR[c] ? 3 : 4), ROOTS[c] + 7 }) v += std::sin(2 * M_PI * hz(n) * i / RATE);
			return int(3000 * v);
		}));
	}
	snurra_organ_follower follower;
	snurra_organ_params asked;
	asked.chords = plain();
	asked.chords.density = 0.2f;
	follower.set_params(asked);
	snurra_follower::lead_t lead;
	lead.source = path;
	lead.grid = snurra_beat_grid{ double(BEAT), 0, 10, RATE };
	lead.at_us = snurra_clock_us();
	lead.frame = int64_t(4.5 * BEAT);
	lead.rate = RATE;
	lead.tempo = 0.001;
	lead.playing = true;
	follower.follow(lead);
	follower.set_on(true);
	QTRY_COMPARE_WITH_TIMEOUT(follower.bar_now(), int64_t(1), 3000);
	snurra_chord_bar chords;
	QTRY_VERIFY_WITH_TIMEOUT(follower.chords_of(1, chords), 3000);
	QVERIFY(!onsets(chords).empty());
	for (int s : onsets(chords)) QCOMPARE(chords[size_t(s)].mask, triad(ROOTS[1], MINOR[1]));
}

/*
 * The deck jumped back, round a loop and into a held chord's middle (the
 * holder, 2026-12-16: "when the followers are on and I jump they often
 * switch off"): the bar it lands in is composed, or still held, and the
 * chord that would be sounding there sounds. Before, nothing was composed
 * until the deck came up to where it had been.
 */
void chord_test::a_follower_plays_on_wherever_the_deck_jumps() {
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("chords.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(RATE * 60, [&](int i) {
			const int c = (i / (4 * BEAT)) % 4;
			double v = 0;
			for (int n : { ROOTS[c], ROOTS[c] + (MINOR[c] ? 3 : 4), ROOTS[c] + 7 }) v += std::sin(2 * M_PI * hz(n) * i / RATE);
			return int(3000 * v);
		}));
	}
	snurra_chord_follower follower;
	snurra_chord_params asked = plain();
	asked.density = 0;
	asked.length = 1;
	asked.attack = 0;
	asked.memory = 1;
	follower.set_params(asked);
	follower.set_on(true);
	snurra_follower::lead_t lead;
	lead.source = path;
	lead.grid = snurra_beat_grid{ double(BEAT), 0, 10, RATE };
	lead.rate = RATE;
	lead.tempo = 0.001;
	lead.playing = true;
	auto at_beat = [&](double beat) {
		lead.at_us = snurra_clock_us();
		lead.frame = int64_t(beat * BEAT);
		follower.follow(lead);
	};
	auto right = [&](int64_t bar) {
		snurra_chord_bar chords;
		if (!follower.chords_of(bar, chords) || onsets(chords).empty()) return false;
		for (int s : onsets(chords))
			if (chords[size_t(s)].mask != triad(ROOTS[bar % 4], MINOR[bar % 4])) return false;
		return true;
	};
	/* On to a bar far in, then back, and on again. */
	for (int64_t bar : { int64_t(8), int64_t(1), int64_t(5), int64_t(2), int64_t(0) }) {
		at_beat(4 * double(bar) + 0.5);
		QTRY_COMPARE_WITH_TIMEOUT(follower.bar_now(), bar, 3000);
		QTRY_VERIFY2_WITH_TIMEOUT(right(bar) && right(bar + 1), qPrintable(QStringLiteral("bar %1").arg(bar)), 2000);
	}
	/* Round a loop of four bars: at its last, the first is held still,
	 * for the moment the deck is back there. */
	for (int64_t bar = 0; bar < 4; ++bar) {
		at_beat(4 * double(bar) + 0.5);
		QTRY_VERIFY_WITH_TIMEOUT(follower.bar_now() == bar && right(bar + 1), 3000);
	}
	QVERIFY(right(0));
	/* Into the middle of a chord held through its bar: it sounds. */
	snurra_chord_bar held;
	QVERIFY(follower.chords_of(2, held));
	QCOMPARE(onsets(held), std::set<int>{ 0 });
	auto loudness = [&] {
		std::vector<float> out(size_t(2 * 4800), 0.0f);
		double sum = 0;
		for (int block = 0; block < 4; ++block) {
			std::fill(out.begin(), out.end(), 0.0f);
			follower.render_add(out.data(), 4800, RATE, snurra_clock_us());
		}
		for (float v : out) sum += double(v) * double(v);
		return std::sqrt(sum / double(out.size()));
	};
	at_beat(4 * 2 + 1.6);
	QTRY_COMPARE_WITH_TIMEOUT(follower.bar_now(), int64_t(2), 3000);
	QTest::qWait(100);
	QVERIFY2(loudness() > 0.01, qPrintable(QString::number(loudness())));
	/* Stopped, it lets go; off on again there, it is taken up too. */
	lead.playing = false;
	follower.follow(lead);
	QTRY_VERIFY_WITH_TIMEOUT(loudness() < 1e-3, 5000);
	lead.playing = true;
	at_beat(4 * 2 + 1.6);
	QTRY_VERIFY_WITH_TIMEOUT(loudness() > 0.01, 3000);
}

/*
 * Each of the chords' patterns, a little busy, over Am F C G: stabs on
 * the off-beat eighths, short; the skank on two and four and their ands;
 * comping on one, two's and and four's and; the arpeggio and the pump on
 * each eighth -- the arpeggio a note at a time, up its chord and down;
 * the pads one at each chord, held into the next, over one chord the bar
 * through and on.
 */
void chord_test::each_chord_pattern_plays_its_own_places() {
	snurra_bass_beat beats[4];
	progression(beats);
	const auto bar_of_pattern = [&beats](int pattern, float length = 0.95f) {
		snurra_chord_params asked = plain();
		asked.density = 0.2f;
		asked.pattern = pattern;
		asked.length = length;
		snurra_chord_composer composer(3);
		return composer.compose(beats, LOUD, -1, asked);
	};
	snurra_chord_bar bar = bar_of_pattern(SNURRA_CHORD_STABS, 0.3f);
	QCOMPARE(said(onsets(bar)), QStringLiteral("2 6 10 14"));
	for (int s : onsets(bar)) {
		QVERIFY(bar[size_t(s)].steps <= 0.3f);
		QCOMPARE(bar[size_t(s)].mask, triad(ROOTS[s / 4], MINOR[s / 4]));
	}
	QCOMPARE(said(onsets(bar_of_pattern(SNURRA_CHORD_SKANK))), QStringLiteral("4 6 12 14"));
	for (const snurra_chord_step &step : bar_of_pattern(SNURRA_CHORD_SKANK))
		if (step.on) QVERIFY(step.steps <= 0.95f);
	QCOMPARE(said(onsets(bar_of_pattern(SNURRA_CHORD_COMPING))), QStringLiteral("0 6 14"));
	QCOMPARE(said(onsets(bar_of_pattern(SNURRA_CHORD_PUMP))), QStringLiteral("0 2 4 6 8 10 12 14"));
	bar = bar_of_pattern(SNURRA_CHORD_PADS, 0.2f);
	QCOMPARE(said(onsets(bar)), QStringLiteral("0 4 8 12"));
	QCOMPARE(bar[0].steps, 4.0f);
	QCOMPARE(bar[12].steps, 20.0f);
	one_chord(beats);
	bar = bar_of_pattern(SNURRA_CHORD_PADS, 0.2f);
	QCOMPARE(said(onsets(bar)), QStringLiteral("0"));
	QCOMPARE(bar[0].steps, 32.0f);
	bar = bar_of_pattern(SNURRA_CHORD_ARPEGGIO);
	QCOMPARE(said(onsets(bar)), QStringLiteral("0 2 4 6 8 10 12 14"));
	std::vector<int> notes;
	for (int s : onsets(bar)) {
		QCOMPARE(int(bar[size_t(s)].notes().size()), 1);
		notes.push_back(bar[size_t(s)].bottom);
	}
	QVERIFY2(notes[0] < notes[1] && notes[1] < notes[2] && notes[3] == notes[1] && notes[4] == notes[0] && notes[5] == notes[1],
	         qPrintable(QStringLiteral("%1 %2 %3 %4 %5 %6").arg(notes[0]).arg(notes[1]).arg(notes[2]).arg(notes[3]).arg(notes[4]).arg(notes[5])));
	QCOMPARE(uint16_t(1u << (notes[0] % 12) | 1u << (notes[1] % 12) | 1u << (notes[2] % 12)), triad(57, true));
}

/*
 * Each of the guitar's patterns, over Am F C G: the skank an upstroke on
 * each off-beat eighth, ringing and short; the strum down, down-up,
 * up-down-up; power chords each eighth down, the root and fifth alone,
 * low; the funk's sixteenths, one and the ands of two and three ringing,
 * the rest scratched; the arpeggio a string at a stroke, though `pick`
 * says strum.
 */
void chord_test::each_guitar_pattern_plays_its_own_strokes() {
	snurra_bass_beat beats[4];
	progression(beats);
	const auto bar_of_pattern = [&beats](int pattern, float density, float mute) {
		snurra_guitar_params asked;
		asked.follow = 1;
		asked.memory = 1;
		asked.colour = 0;
		asked.pick = 0;
		asked.density = density;
		asked.mute = mute;
		asked.pattern = pattern;
		snurra_guitar_composer composer(3);
		return composer.compose(beats, LOUD, -1, asked);
	};
	const auto strokes = [](const snurra_guitar_bar &bar) {
		std::set<int> got;
		for (int s = 0; s < 16; ++s)
			if (bar[size_t(s)].on) got.insert(s);
		return got;
	};
	snurra_guitar_bar bar = bar_of_pattern(SNURRA_GUITAR_SKANK, 0.4f, 1);
	QCOMPARE(said(strokes(bar)), QStringLiteral("2 6 10 14"));
	for (int s : strokes(bar)) {
		QVERIFY(bar[size_t(s)].up && !bar[size_t(s)].dead && bar[size_t(s)].steps <= 0.75f);
		QCOMPARE(bar[size_t(s)].mask, triad(ROOTS[s / 4] % 12, MINOR[s / 4]));
	}
	bar = bar_of_pattern(SNURRA_GUITAR_STRUM, 0.4f, 1);
	QCOMPARE(said(strokes(bar)), QStringLiteral("0 4 6 10 12 14"));
	for (int s : strokes(bar)) QVERIFY2(bar[size_t(s)].up == (s % 4 == 2) && !bar[size_t(s)].dead, qPrintable(QString::number(s)));
	bar = bar_of_pattern(SNURRA_GUITAR_POWER, 0.4f, 0);
	QCOMPARE(said(strokes(bar)), QStringLiteral("0 2 4 6 8 10 12 14"));
	for (int s : strokes(bar)) {
		const snurra_guitar_step &step = bar[size_t(s)];
		QVERIFY(!step.up);
		QCOMPARE(step.mask, uint16_t(1u << (ROOTS[s / 4] % 12) | 1u << ((ROOTS[s / 4] + 7) % 12)));
		QVERIFY2(step.bottom < 52, qPrintable(QString::number(step.bottom)));
	}
	bar = bar_of_pattern(SNURRA_GUITAR_FUNK, 0.8f, 1);
	QCOMPARE(int(strokes(bar).size()), 16);
	for (int s = 0; s < 16; ++s) QVERIFY2(bar[size_t(s)].dead == !(s == 0 || s == 6 || s == 10), qPrintable(QString::number(s)));
	bar = bar_of_pattern(SNURRA_GUITAR_ARPEGGIO, 0.4f, 0);
	QCOMPARE(said(strokes(bar)), QStringLiteral("0 2 4 6 8 10 12 14"));
	for (int s : strokes(bar)) QVERIFY(bar[size_t(s)].string >= 0);
	/* The hand's own, as asked: pick at nothing, every string strummed. */
	for (const snurra_guitar_step &step : bar_of_pattern(SNURRA_GUITAR_OWN, 0.4f, 0))
		if (step.on) QCOMPARE(step.string, -1);
}

int run_chord_tests(int argc, char **argv) {
	chord_test test;
	return QTest::qExec(&test, argc, argv);
}


/*
 * The chords and the guitar's strokes as their default patterns compose
 * them, held to what they composed before there were patterns to choose
 * from: a person's settings sound as they did (the organ plays the chord
 * composer's). Two asks each, eight bars from one seed, over a pattern of
 * chords made by hand.
 */
void chord_test::the_default_patterns_compose_as_before() {
	const std::array<float, 4> harmony{ { 1, 0.5f, 1, 0.2f } };
	const auto chords = [&harmony](snurra_chord_params asked) {
		snurra_chord_composer composer(5);
		QString text;
		for (int64_t bar = 0; bar < 8; ++bar) {
			snurra_bass_beat beats[4];
			follower_bars::harmony_of(bar, beats);
			const snurra_chord_bar made = composer.compose(beats, harmony, bar < 4 ? -1 : 21, asked, bar);
			for (const snurra_chord_step &step : made) {
				if (step.on) {
					text += QStringLiteral("%1,%2,%3,%4,%5 ").arg(step.bottom).arg(step.mask).arg(int(step.open))
					                .arg(follower_bars::hundredths(step.velocity), follower_bars::hundredths(step.steps));
				} else {
					text += QStringLiteral(". ");
				}
			}
			text += QLatin1Char('\n');
		}
		return text;
	};
	const auto strokes = [&harmony](snurra_guitar_params asked) {
		snurra_guitar_composer composer(5);
		QString text;
		for (int64_t bar = 0; bar < 8; ++bar) {
			snurra_bass_beat beats[4];
			follower_bars::harmony_of(bar, beats);
			const snurra_guitar_bar made = composer.compose(beats, harmony, bar < 4 ? -1 : 21, asked, bar);
			for (const snurra_guitar_step &step : made) {
				if (step.on) {
					text += QStringLiteral("%1,%2,%3,%4,%5,%6,%7 ").arg(step.bottom).arg(step.mask).arg(int(step.up)).arg(int(step.dead)).arg(step.string)
					                .arg(follower_bars::hundredths(step.velocity), follower_bars::hundredths(step.steps));
				} else {
					text += QStringLiteral(". ");
				}
			}
			text += QLatin1Char('\n');
		}
		return text;
	};
	snurra_chord_params stabs;
	stabs.density = 0.7f;
	stabs.push = -0.8f;
	stabs.colour = 0.8f;
	stabs.spread = 0.8f;
	stabs.smooth = 0;
	stabs.memory = 0.3f;
	stabs.length = 0.4f;
	snurra_guitar_params picked;
	picked.pick = 1;
	picked.mute = 0.2f;
	picked.density = 0.5f;
	picked.push = 0.5f;
	picked.memory = 0.3f;
	QCOMPARE(follower_bars::digest(chords(snurra_chord_params())), QStringLiteral("87dfeea7dcd57cca"));
	QCOMPARE(follower_bars::digest(chords(stabs)), QStringLiteral("84f7c00592d15604"));
	QCOMPARE(follower_bars::digest(strokes(snurra_guitar_params())), QStringLiteral("02cbe8d55cb0139e"));
	QCOMPARE(follower_bars::digest(strokes(picked)), QStringLiteral("6cc479c928b0d94d"));
}
#include "chord_test.moc"

