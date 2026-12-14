/*
 * The chord follower's parts (chord_follower.h): the bars of chords it
 * composes from what it heard and its parameters, its voice, and the
 * follower reading a file a bar ahead.
 */
#include <QTemporaryDir>
#include <QtTest>

#include <cmath>
#include <set>

#include "snurra/beats.h"
#include "snurra/chord_follower.h"
#include "snurra/clock.h"
#include "test_bytes.h"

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

int run_chord_tests(int argc, char **argv) {
	chord_test test;
	return QTest::qExec(&test, argc, argv);
}

#include "chord_test.moc"
