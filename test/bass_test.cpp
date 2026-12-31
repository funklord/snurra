/*
 * The bass follower's parts (bass_follower.h): what it hears in a beat of
 * audio, the bars it composes from what it heard and its parameters, and
 * its voice.
 */
#include <QElapsedTimer>
#include <QThread>
#include <QtTest>

#include <cmath>
#include <map>
#include <set>

#include "snurra/bass_follower.h"
#include "snurra/beats.h"
#include "snurra/clock.h"
#include "snurra/drum_follower.h"
#include "test_bytes.h"
#include "follower_bars.h"

namespace {
constexpr int RATE = 48000;
constexpr int BEAT = 24000;   /* 120 BPM */

double hz(int midi) { return 440.0 * std::pow(2.0, (midi - 69) / 12.0); }

/* A beat of a chord's notes, sines, and a kick's thump of 50 Hz on the
 * sixteenths asked. */
std::vector<float> beat_of(const std::vector<int> &notes, const std::vector<int> &kicks = {}, float kick_level = 0.6f) {
	std::vector<float> out(size_t(2 * BEAT));
	for (int i = 0; i < BEAT; ++i) {
		double v = 0;
		for (int n : notes) v += 0.15 * std::sin(2 * M_PI * hz(n) * i / RATE);
		const int sixteenth = i / (BEAT / 4), into = i % (BEAT / 4);
		for (int k : kicks)
			if (k == sixteenth) v += kick_level * std::exp(-double(into) / 1500.0) * std::sin(2 * M_PI * 50 * i / RATE);
		out[size_t(2 * i)] = out[size_t(2 * i + 1)] = float(v);
	}
	return out;
}

snurra_bass_beat heard(const std::vector<int> &notes, const std::vector<int> &kicks = {}) {
	const std::vector<float> audio = beat_of(notes, kicks);
	return snurra_bass_hear(audio.data(), BEAT, RATE);
}

/* Four beats with the chords given (root MIDI, minor), a kick on each beat. */
void bar_of(snurra_bass_beat beats[4], const int roots[4], const bool minor[4]) {
	for (int b = 0; b < 4; ++b) beats[b] = heard({ roots[b], roots[b] + (minor[b] ? 3 : 4), roots[b] + 7 }, { 0 });
}

int notes_in(const snurra_bass_bar &bar) {
	int n = 0;
	for (const snurra_bass_step &step : bar) n += step.on;
	return n;
}

/* The loudest frequency near `around`, by a Goertzel sweep. */
double loudest_hz(const std::vector<float> &stereo, double from, double to) {
	double best = 0, most = -1;
	const int frames = int(stereo.size() / 2);
	for (double f = from; f <= to; f += 0.5) {
		const double c = 2 * std::cos(2 * M_PI * f / RATE);
		double s1 = 0, s2 = 0;
		for (int i = 0; i < frames; ++i) {
			const double s = stereo[size_t(2 * i)] + c * s1 - s2;
			s2 = s1;
			s1 = s;
		}
		const double p = s1 * s1 + s2 * s2 - c * s1 * s2;
		if (p > most) {
			most = p;
			best = f;
		}
	}
	return best;
}
}

class bass_test : public QObject {
	Q_OBJECT

private slots:
	void it_hears_a_chord_and_the_kick();
	void it_follows_the_chords_or_holds_the_key();
	void its_home_is_the_key_the_bars_are_in();
	void density_is_the_notes_in_a_bar();
	void funk_and_disco_touch_the_line();
	void swing_sounds_the_off_sixteenths_late();
	void push_puts_the_notes_between_the_kicks_or_on_them();
	void memory_keeps_a_riff_and_carries_it_through_the_chords();
	void a_phrase_of_two_bars_answers_its_first();
	void a_riff_varied_comes_back_until_eight_bars_begin();
	void tension_strays_from_the_chord_and_leads_into_the_next();
	void space_leaves_room_for_the_tracks_own_bass();
	void length_held_past_ninety_percent_ties_and_glides();
	void the_voice_sounds_the_note_and_lets_it_go();
	void every_instrument_plays_the_note_its_own_way();
	void one_moves_the_bars_to_the_beat_pressed();
	void the_bars_first_beat_is_heard_where_the_chords_change();
	void the_follower_finds_the_bars_when_the_grid_starts_mid_bar();
	void the_bass_and_the_drums_keep_one_bar_between_them();
	void the_default_pattern_composes_as_before();
	void each_pattern_plays_its_own_line();
	void walking_moves_each_beat_by_a_chord_tone_or_into_the_next();
	void acid_is_accented_and_slid_by_its_seed();
};

/*
 * A minor -- A3, C4, E4 -- with a kick on the beat: the chroma's three
 * loudest are A, C and E, the chord read is A minor, the low end loudest
 * on the first sixteenth, and much of the beat is bass. Without the kick,
 * little is.
 */
void bass_test::it_hears_a_chord_and_the_kick() {
	const snurra_bass_beat beat = heard({ 57, 60, 64 }, { 0 });
	QVERIFY(beat.heard);
	std::vector<int> order(12);
	for (int pc = 0; pc < 12; ++pc) order[size_t(pc)] = pc;
	std::sort(order.begin(), order.end(), [&beat](int a, int b) { return beat.chroma[size_t(a)] > beat.chroma[size_t(b)]; });
	QCOMPARE(std::set<int>(order.begin(), order.begin() + 3), (std::set<int>{ 9, 0, 4 }));
	const snurra_bass_chord chord = snurra_bass_chord_of(beat.chroma, -1, 1.0f, beat.chroma);
	QCOMPARE(chord.root, 9);
	QVERIFY(chord.minor);
	QVERIFY2(beat.low[0] == 1.0f && beat.low[1] < 0.5f && beat.low[3] < 0.5f,
	         qPrintable(QStringLiteral("low end %1 %2 %3 %4").arg(beat.low[0]).arg(beat.low[1]).arg(beat.low[2]).arg(beat.low[3])));
	QVERIFY2(beat.bass > 0.25f, qPrintable(QStringLiteral("bass %1").arg(beat.bass)));
	QVERIFY2(heard({ 57, 60, 64 }).bass < 0.1f, qPrintable(QStringLiteral("no kick: bass %1").arg(heard({ 57, 60, 64 }).bass)));
	/* Silence is heard as nothing pitched. */
	const std::vector<float> quiet(size_t(2 * BEAT), 0.0f);
	const snurra_bass_beat none = snurra_bass_hear(quiet.data(), BEAT, RATE);
	QVERIFY(std::all_of(none.chroma.begin(), none.chroma.end(), [](float v) { return v == 0; }));
}

/*
 * Am, F, C, G, a beat each. Following (1), each note is its beat's root;
 * held (0) in A minor, every note is an A; held with no key, the bar's
 * own chord.
 */
void bass_test::it_follows_the_chords_or_holds_the_key() {
	const int roots[4] = { 57, 53, 60, 55 };
	const bool minor[4] = { true, false, false, false };
	snurra_bass_beat beats[4];
	bar_of(beats, roots, minor);
	snurra_bass_params asked;
	asked.density = 1;
	asked.motion = 0;
	asked.follow = 1;
	snurra_bass_composer composer;
	snurra_bass_bar bar = composer.compose(beats, -1, asked);
	QCOMPARE(notes_in(bar), 16);
	for (int s = 0; s < 16; ++s) QCOMPARE(bar[size_t(s)].pitch % 12, roots[s / 4] % 12);
	for (int s = 0; s < 16; ++s) QVERIFY(bar[size_t(s)].pitch >= asked.lowest && bar[size_t(s)].pitch < asked.lowest + 12);
	asked.follow = 0;
	bar = composer.compose(beats, 9 + 12, asked);
	for (int s = 0; s < 16; ++s) QCOMPARE(bar[size_t(s)].pitch % 12, 9);
	/* Half way, the key pulls a weak chord back but not a clear one. */
	asked.follow = 0.5f;
	bar = composer.compose(beats, 9 + 12, asked);
	QCOMPARE(bar[0].pitch % 12, 9);
}

/* Its insides, for a test: beats heard and the key a bar is in. */
class bass_probe : public snurra_bass_follower {
public:
	using snurra_bass_follower::hear;
	using snurra_follower::key_at;
};

/*
 * A follower's home is the key its bars are in, not the whole file's: a
 * song gone up to E major after eight bars of C major is in E there,
 * though the file is said to be C. Until four bars are heard, and where
 * the bars' key is no clearer than the file's, the file's.
 */
void bass_test::its_home_is_the_key_the_bars_are_in() {
	bass_probe probe;
	snurra_follower::lead_t lead;
	lead.grid = snurra_beat_grid{ double(BEAT), 0, 10, RATE };
	lead.grid.key = 0;   /* C major, for the whole */
	/* I, IV, V, I in C, then in E, a bar each, sixteen bars. */
	const int c_major[4][3] = { { 60, 64, 67 }, { 65, 69, 72 }, { 67, 71, 74 }, { 60, 64, 67 } };
	auto play = [&](int64_t bar, int up) {
		for (int b = 0; b < 4; ++b) {
			const int *chord = c_major[(bar + b) % 4];
			const std::vector<float> audio = beat_of({ chord[0] + up, chord[1] + up, chord[2] + up });
			probe.hear(4 * bar + b, audio.data(), BEAT, nullptr, 0, RATE);
		}
	};
	play(0, 0);
	play(1, 0);
	QCOMPARE(probe.key_at(1, lead), 0);   /* two bars: the file's */
	for (int64_t bar = 2; bar < 8; ++bar) play(bar, 0);
	QCOMPARE(probe.key_at(7, lead), 0);
	for (int64_t bar = 8; bar < 16; ++bar) play(bar, 4);
	QCOMPARE(probe.key_at(15, lead), 4);   /* E major */
	/* The file said nothing: the bars' own from the fourth bar heard. */
	lead.grid.key = -1;
	QCOMPARE(probe.key_at(15, lead), 4);
	QCOMPARE(probe.key_at(7, lead), 0);
	/* The file wrong, A minor, and the bars plainly C major: C major. */
	lead.grid.key = 9 + 12;
	QCOMPARE(probe.key_at(7, lead), 0);
	/* But where that is what the profile says of the whole file as well,
	 * these bars are in the file's key by another name: A minor, as the
	 * network has it. The bars gone up to E are in E still. */
	lead.grid.key_profile = 0;
	QCOMPARE(probe.key_at(7, lead), 9 + 12);
	QCOMPARE(probe.key_at(15, lead), 4);
	/* A part the scan has in E, where the bars are the file's again. */
	lead.grid.key_parts = { { 0, 4 } };
	QCOMPARE(probe.key_at(7, lead), 9 + 12);
	QCOMPARE(probe.key_at(15, lead), 4);
	lead.grid.key_parts.clear();
	lead.grid.key_profile = -1;
	/* A C E G held, Am7 or C6, as much the one as the other: whichever
	 * the file says, bar by bar. */
	bass_probe both;
	for (int64_t index = 0; index < 32; ++index) {
		const std::vector<float> audio = beat_of({ 57, 60, 64, 67 });
		both.hear(index, audio.data(), BEAT, nullptr, 0, RATE);
	}
	lead.grid.key = 0;
	QCOMPARE(both.key_at(7, lead), 0);
	lead.grid.key = 9 + 12;
	QCOMPARE(both.key_at(7, lead), 9 + 12);
	/* Nothing heard yet, and the scan found E from bar 10: the part's. */
	bass_probe fresh;
	lead.grid.key = 0;
	lead.grid.key_parts = { { 0, 0 }, { 40.0 * BEAT, 4 } };
	QCOMPARE(fresh.key_at(9, lead), 0);
	QCOMPARE(fresh.key_at(12, lead), 4);
}

void bass_test::density_is_the_notes_in_a_bar() {
	const int roots[4] = { 57, 57, 57, 57 };
	const bool minor[4] = { true, true, true, true };
	snurra_bass_beat beats[4];
	bar_of(beats, roots, minor);
	snurra_bass_composer composer;
	snurra_bass_params asked;
	for (float density : { 0.0f, 0.2f, 0.5f, 1.0f }) {
		asked.density = density;
		QCOMPARE(notes_in(composer.compose(beats, -1, asked)), 1 + int(std::lround(density * 15)));
	}
}

/*
 * Funk and disco (the holder 2026-12-15), over A minor, D minor, E minor,
 * A minor a beat each: octaves full, each off-beat eighth the beat's root
 * an octave up and the beat under it the root; the one full, the first
 * step the root and heavier, even where density gave it nothing; ghosts
 * full, quiet short notes on empty off sixteenths; early full, no note
 * left on beats 2 to 4 where the sixteenth before was free. All at 0, the
 * bar as it was before them.
 */
void bass_test::funk_and_disco_touch_the_line() {
	const int roots[4] = { 57, 50, 52, 57 };
	const bool minor[4] = { true, true, true, true };
	snurra_bass_beat beats[4];
	bar_of(beats, roots, minor);
	snurra_bass_params asked;
	asked.follow = 1;
	asked.density = 0.3f;
	asked.motion = 0;
	auto root_of = [&asked](int pc) { return asked.lowest + ((pc - asked.lowest % 12) % 12 + 12) % 12; };
	for (uint32_t seed = 1; seed <= 10; ++seed) {
		snurra_bass_composer plain(seed);
		snurra_bass_composer touched(seed);
		const snurra_bass_bar before = plain.compose(beats, -1, asked);
		snurra_bass_params none = asked;
		none.octaves = none.ghosts = none.first = none.early = none.swing = 0;
		const snurra_bass_bar same = touched.compose(beats, -1, none);
		for (int s = 0; s < 16; ++s) QVERIFY(same[size_t(s)].on == before[size_t(s)].on && same[size_t(s)].pitch == before[size_t(s)].pitch);

		snurra_bass_params disco = asked;
		disco.octaves = 1;
		disco.first = 1;
		snurra_bass_composer one(seed);
		const snurra_bass_bar bounced = one.compose(beats, -1, disco);
		QVERIFY(bounced[0].on && bounced[0].pitch == root_of(roots[0] % 12) && bounced[0].velocity >= 0.99f);
		for (int s = 2; s < 16; s += 4) {
			QVERIFY2(bounced[size_t(s)].on && bounced[size_t(s)].pitch == root_of(roots[s / 4] % 12) + 12, qPrintable(QString::number(s)));
			if (bounced[size_t(s - 2)].on) QCOMPARE(bounced[size_t(s - 2)].pitch, root_of(roots[s / 4] % 12));
		}

		snurra_bass_params funk = asked;
		funk.ghosts = 1;
		funk.early = 1;
		snurra_bass_composer two(seed);
		const snurra_bass_bar funky = two.compose(beats, -1, funk);
		int ghosts = 0;
		for (int s = 0; s < 16; ++s) {
			const snurra_bass_step &step = funky[size_t(s)];
			if (step.ghost) {
				++ghosts;
				QVERIFY(s % 2 == 1 && step.velocity < 0.5f && step.steps <= 0.25f);
			}
			if (s % 4 == 0 && s > 0 && step.on && !step.ghost) QVERIFY2(funky[size_t(s - 1)].on, qPrintable(QStringLiteral("beat %1 left on").arg(s / 4)));
		}
		QVERIFY(ghosts > 0);
	}
}

namespace {
/* The follower's steps, opened for a test. */
struct stepped_bass : snurra_bass_follower {
	using snurra_bass_follower::act;
	using snurra_bass_follower::begin_step;
	using snurra_bass_follower::sound;
};
}

/*
 * Swing on the bass: a note on an off sixteenth (step 5) sounds a third
 * of a sixteenth late at full swing -- not at its step, at 5.33 -- and at
 * once with none; one on the beat (step 4) at once either way.
 */
void bass_test::swing_sounds_the_off_sixteenths_late() {
	/* A2, full velocity, a sixteenth long, packed as the follower packs. */
	const uint32_t word = 1u | 45u << 1 | 255u << 9 | 16u << 17;
	auto heard = [](stepped_bass &bass) {
		std::vector<float> out(2 * 64, 0.0f);
		bass.sound(out.data(), 64, RATE);
		float most = 0;
		for (float v : out) most = std::max(most, std::abs(v));
		return most > 1e-4f;
	};
	for (float swing : { 0.0f, 1.0f }) {
		stepped_bass bass;
		snurra_bass_params asked;
		asked.swing = swing;
		bass.set_params(asked);
		bass.begin_step(4, word, RATE, 0);
		QVERIFY2(heard(bass), "the beat's note late");
		bass.act(4.99, RATE);
		bass.begin_step(5, word, RATE, 0);
		const double next = bass.act(5.1, RATE);
		if (swing > 0) {
			QVERIFY2(std::abs(next - (5 + 1.0 / 3)) < 1e-6, qPrintable(QString::number(next)));
			bass.act(5 + 1.0 / 3, RATE);
			QVERIFY2(std::abs(bass.act(5.4, RATE) - (5 + 1.0 / 3 + 1)) < 1e-6, "the swung note held for its own length");
		} else {
			QVERIFY2(std::abs(next - 6) < 1e-6, qPrintable(QString::number(next)));
		}
	}
}

/*
 * A kick on each beat. Four notes a bar pushed back (-1) are the four
 * off-beat eighths, none with the kick; pushed forward (1), the four
 * kicks.
 */
void bass_test::push_puts_the_notes_between_the_kicks_or_on_them() {
	const int roots[4] = { 57, 57, 57, 57 };
	const bool minor[4] = { true, true, true, true };
	snurra_bass_beat beats[4];
	bar_of(beats, roots, minor);
	snurra_bass_params asked;
	asked.density = 0.2f;   /* 4 */
	for (uint32_t seed = 1; seed <= 20; ++seed) {
		snurra_bass_composer composer(seed);
		asked.push = -1;
		snurra_bass_bar bar = composer.compose(beats, -1, asked);
		for (int s = 0; s < 16; ++s) QCOMPARE(bar[size_t(s)].on, s % 4 == 2);
		asked.push = 1;
		bar = composer.compose(beats, -1, asked);
		for (int s = 0; s < 16; ++s) QCOMPARE(bar[size_t(s)].on, s % 4 == 0);
	}
}

/*
 * Remembering wholly, bar after bar keeps one rhythm and one shape, moved
 * with the chords; remembering nothing, the rhythm changes.
 */
void bass_test::memory_keeps_a_riff_and_carries_it_through_the_chords() {
	const int am[4] = { 57, 57, 57, 57 }, f[4] = { 53, 53, 53, 53 };
	const bool minor[4] = { true, true, true, true };
	snurra_bass_beat in_am[4], in_f[4];
	bar_of(in_am, am, minor);
	bar_of(in_f, f, minor);
	snurra_bass_params asked;
	asked.density = 0.4f;
	asked.motion = 0.8f;
	asked.memory = 1;
	snurra_bass_composer composer(7);
	const snurra_bass_bar first = composer.compose(in_am, -1, asked);
	for (int i = 0; i < 6; ++i) {
		const snurra_bass_bar again = composer.compose(i % 2 ? in_am : in_f, -1, asked);
		/* F's root under A's: 53 % 12 = 5, 57 % 12 = 9 -- the riff moved
		 * by their distance, octaves aside, its fifths and octaves kept. */
		for (int s = 0; s < 16; ++s) {
			QCOMPARE(again[size_t(s)].on, first[size_t(s)].on);
			if (!first[size_t(s)].on) continue;
			const int interval_first = first[size_t(s)].pitch - (33 + 0);
			const int interval_again = again[size_t(s)].pitch - (33 + 0);
			if (i % 2) QCOMPARE(interval_again, interval_first);
			else QCOMPARE(((interval_again - interval_first) % 12 + 12) % 12, (5 - 9 + 12) % 12);
		}
	}
	asked.memory = 0;
	bool changed = false;
	for (int i = 0; i < 8 && !changed; ++i) {
		const snurra_bass_bar other = composer.compose(in_am, -1, asked);
		for (int s = 0; s < 16; ++s) changed = changed || other[size_t(s)].on != first[size_t(s)].on;
	}
	QVERIFY(changed);
}

/*
 * What a bar changes of the riff is that bar's alone, and past the middle
 * of memory another riff begins only where eight bars do: the rhythm
 * moves on no other bar, and most bars of eight are the riff itself. Each
 * change was kept once, and the riff wandered off.
 */
void bass_test::a_riff_varied_comes_back_until_eight_bars_begin() {
	const int am[4] = { 57, 57, 57, 57 };
	const bool minor[4] = { true, true, true, true };
	snurra_bass_beat beats[4];
	bar_of(beats, am, minor);
	snurra_bass_params asked;
	asked.motion = 0.8f;
	asked.memory = 0.8f;
	int moved = 0, lines = 0, itself = 0;
	for (uint32_t seed = 1; seed <= 10; ++seed) {
		snurra_bass_composer composer(seed);
		QString rhythm;
		std::map<QString, int> line;
		for (int64_t bar = 0; bar < 64; ++bar) {
			const snurra_bass_bar notes = composer.compose(beats, -1, asked, bar);
			QString on, all;
			for (const snurra_bass_step &step : notes) {
				on += step.on ? QLatin1Char('x') : QLatin1Char('.');
				all += step.on ? QString::number(step.pitch) + QLatin1Char(' ') : QStringLiteral(". ");
			}
			if (bar > 0 && on != rhythm) {
				++moved;
				QVERIFY2(bar % 8 == 0, qPrintable(QStringLiteral("another rhythm at bar %1").arg(bar)));
			}
			rhythm = on;
			++line[all];
			if (bar % 8 != 7) continue;
			++lines;
			itself += std::max_element(line.begin(), line.end(), [](const auto &a, const auto &b) { return a.second < b.second; })->second;
			line.clear();
		}
	}
	QVERIFY2(moved > 5, qPrintable(QStringLiteral("%1 new riffs in %2 lines").arg(moved).arg(lines)));
	qInfo("%d new riffs in %d lines of eight, %.1f bars of eight the riff itself", moved, lines, double(itself) / lines);
	QVERIFY2(itself > 4.5 * lines, qPrintable(QStringLiteral("%1 bars of eight the riff itself").arg(double(itself) / lines)));
}

/*
 * A phrase of two bars kept wholly: bars 0, 1, 2, 3 play A, B, A, B; B
 * opens as A does and ends its own way -- in some of twenty seeds, at
 * least, a second half that differs.
 */
void bass_test::a_phrase_of_two_bars_answers_its_first() {
	const int am[4] = { 57, 57, 57, 57 };
	const bool minor[4] = { true, true, true, true };
	snurra_bass_beat beats[4];
	bar_of(beats, am, minor);
	snurra_bass_params asked;
	asked.density = 0.5f;
	asked.motion = 0.8f;
	asked.memory = 1;
	asked.phrase = 2;
	int answered = 0;
	for (uint32_t seed = 1; seed <= 20; ++seed) {
		snurra_bass_composer composer(seed);
		snurra_bass_bar bars[4];
		for (int b = 0; b < 4; ++b) bars[b] = composer.compose(beats, -1, asked, b);
		for (int s = 0; s < 16; ++s) {
			QCOMPARE(bars[2][size_t(s)].on, bars[0][size_t(s)].on);
			QCOMPARE(bars[2][size_t(s)].pitch, bars[0][size_t(s)].pitch);
			QCOMPARE(bars[3][size_t(s)].on, bars[1][size_t(s)].on);
			QCOMPARE(bars[3][size_t(s)].pitch, bars[1][size_t(s)].pitch);
			if (s < 8) {
				QCOMPARE(bars[1][size_t(s)].on, bars[0][size_t(s)].on);
				QCOMPARE(bars[1][size_t(s)].pitch, bars[0][size_t(s)].pitch);
			}
		}
		bool differs = false;
		for (int s = 8; s < 16; ++s) differs = differs || bars[1][size_t(s)].on != bars[0][size_t(s)].on || bars[1][size_t(s)].pitch != bars[0][size_t(s)].pitch;
		answered += differs;
	}
	QVERIFY2(answered >= 5, qPrintable(QString::number(answered)));
}

/*
 * Moving freely but with no tension, every note is of its chord; with
 * full tension, over some bars, notes of the scale and approach notes a
 * semitone under the next beat's root appear -- the approach only on the
 * sixteenth before a beat.
 */
void bass_test::tension_strays_from_the_chord_and_leads_into_the_next() {
	const int roots[4] = { 57, 53, 60, 55 };
	const bool minor[4] = { true, false, false, false };
	snurra_bass_beat beats[4];
	bar_of(beats, roots, minor);
	snurra_bass_params asked;
	asked.follow = 0.8f;   /* each beat's own chord, which these are counted from */
	asked.density = 1;
	asked.motion = 1;
	asked.memory = 0;
	asked.tension = 0;
	snurra_bass_composer composer(3);
	for (int i = 0; i < 20; ++i) {
		const snurra_bass_bar bar = composer.compose(beats, -1, asked);
		for (int s = 0; s < 16; ++s) {
			const int root = roots[s / 4] % 12, pc = bar[size_t(s)].pitch % 12;
			QVERIFY2(pc == root || pc == (root + 7) % 12 || pc == (root + (minor[s / 4] ? 3 : 4)) % 12, qPrintable(QStringLiteral("step %1: %2 over %3").arg(s).arg(pc).arg(root)));
		}
	}
	asked.tension = 1;
	int strays = 0, approaches = 0;
	for (int i = 0; i < 20; ++i) {
		const snurra_bass_bar bar = composer.compose(beats, -1, asked);
		for (int s = 0; s < 16; ++s) {
			const int root = roots[s / 4] % 12, pc = bar[size_t(s)].pitch % 12;
			const bool chord = pc == root || pc == (root + 7) % 12 || pc == (root + (minor[s / 4] ? 3 : 4)) % 12;
			if (!chord) ++strays;
			if (s % 4 == 3 && s < 15 && pc == (roots[s / 4 + 1] % 12 + 11) % 12) ++approaches;
		}
	}
	QVERIFY2(strays > 10, qPrintable(QString::number(strays)));
	QVERIFY2(approaches > 3, qPrintable(QString::number(approaches)));
}

/*
 * The track's bass loud on each beat's first sixteenth: with all the
 * space given, no note lands there.
 */
void bass_test::space_leaves_room_for_the_tracks_own_bass() {
	const int roots[4] = { 57, 57, 57, 57 };
	const bool minor[4] = { true, true, true, true };
	snurra_bass_beat beats[4];
	bar_of(beats, roots, minor);
	for (const snurra_bass_beat &beat : beats) QVERIFY(beat.bass > 0.25f);
	snurra_bass_params asked;
	asked.density = 0.4f;
	asked.push = 0;
	asked.space = 1;
	for (uint32_t seed = 1; seed <= 20; ++seed) {
		snurra_bass_composer composer(seed);
		const snurra_bass_bar bar = composer.compose(beats, -1, asked);
		for (int s = 0; s < 16; s += 4) QVERIFY2(!bar[size_t(s)].on, qPrintable(QStringLiteral("seed %1, step %2").arg(seed).arg(s)));
	}
}

void bass_test::length_held_past_ninety_percent_ties_and_glides() {
	const int roots[4] = { 57, 53, 60, 55 };
	const bool minor[4] = { true, false, false, false };
	snurra_bass_beat beats[4];
	bar_of(beats, roots, minor);
	snurra_bass_params asked;
	asked.density = 0.2f;
	asked.push = 1;
	asked.length = 1;
	snurra_bass_composer composer;
	snurra_bass_bar bar = composer.compose(beats, -1, asked);
	for (int s : { 0, 4, 8 }) QCOMPARE(bar[size_t(s)].steps, 4.0f);
	for (int s : { 4, 8, 12 }) QVERIFY(bar[size_t(s)].glide);
	QVERIFY(!bar[0].glide);
	asked.length = 0.5f;
	bar = composer.compose(beats, -1, asked);
	for (int s : { 0, 4, 8, 12 }) {
		QCOMPARE(bar[size_t(s)].steps, 2.0f);
		QVERIFY(!bar[size_t(s)].glide);
	}
}

/*
 * A1 (55 Hz) held half a second: its fundamental is what is loudest
 * below 200 Hz; let go, it is silent within 0.3 s; a glide
 * to A2 passes through the notes between rather than jumping.
 */
void bass_test::the_voice_sounds_the_note_and_lets_it_go() {
	snurra_bass_voice voice;
	snurra_bass_params sound;
	sound.sub = 0;
	sound.glide = 0.5f;
	std::vector<float> held(size_t(2 * RATE / 2), 0.0f);
	voice.note_on(33, 1, false, RATE);
	voice.render_add(held.data(), RATE / 2, RATE, sound);
	const double found = loudest_hz(held, 30, 200);
	QVERIFY2(std::abs(found - 55) < 1.5, qPrintable(QString::number(found)));
	float loudest = 0;
	for (float v : held) loudest = std::max(loudest, std::abs(v));
	QVERIFY(loudest > 0.05f && loudest <= 1.0f);
	/* Glided up an octave: from 20 to 60 ms in, between the two. */
	std::vector<float> sliding(size_t(2 * RATE * 6 / 100), 0.0f);
	voice.note_on(45, 1, true, RATE);
	voice.render_add(sliding.data(), RATE * 6 / 100, RATE, sound);
	const double between = loudest_hz(std::vector<float>(sliding.begin() + 2 * RATE / 50, sliding.end()), 40, 140);
	QVERIFY2(between > 58 && between < 105, qPrintable(QString::number(between)));
	voice.note_off();
	std::vector<float> after(size_t(2 * RATE * 3 / 10), 0.0f);
	voice.render_add(after.data(), RATE * 3 / 10, RATE, sound);
	float tail = 0;
	for (size_t i = after.size() - 200; i < after.size(); ++i) tail = std::max(tail, std::abs(after[i]));
	QVERIFY2(tail < 1e-3f, qPrintable(QString::number(tail)));
	QVERIFY(!voice.sounding());
}

/*
 * Each instrument holding A1 half a second: its fundamental the loudest
 * below 200 Hz once an 808's drop is over, nothing past full scale,
 * silent half a second after it is let go -- and each unlike every other.
 * With the instrument ignored, all are the synth and the last check fails.
 */
void bass_test::every_instrument_plays_the_note_its_own_way() {
	std::vector<std::vector<float>> made;
	for (int voice_kind = 0; voice_kind < SNURRA_BASS_INSTRUMENTS; ++voice_kind) {
		snurra_bass_voice voice;
		snurra_bass_params sound;
		sound.sub = 0;
		sound.voice = voice_kind;
		const QString says = QStringLiteral("instrument %1").arg(voice_kind);
		std::vector<float> held(size_t(2 * RATE / 2), 0.0f);
		voice.note_on(33, 1, false, RATE);
		voice.render_add(held.data(), RATE / 2, RATE, sound);
		const double found = loudest_hz(std::vector<float>(held.begin() + held.size() / 2, held.end()), 30, 200);
		QVERIFY2(std::abs(found - 55) < 2, qPrintable(says + QStringLiteral(" at %1 Hz").arg(found)));
		float loudest = 0;
		for (float v : held) {
			QVERIFY2(std::isfinite(v), qPrintable(says));
			loudest = std::max(loudest, std::abs(v));
		}
		QVERIFY2(loudest > 0.05f && loudest <= 1.0f, qPrintable(says + QStringLiteral(" peak %1").arg(loudest)));
		made.push_back(held);
		voice.note_off();
		std::vector<float> after(size_t(2 * RATE / 2), 0.0f);
		voice.render_add(after.data(), RATE / 2, RATE, sound);
		float tail = 0;
		for (size_t i = after.size() - 200; i < after.size(); ++i) tail = std::max(tail, std::abs(after[i]));
		QVERIFY2(tail < 1e-3f, qPrintable(says + QStringLiteral(" tail %1").arg(tail)));
	}
	for (size_t a = 0; a < made.size(); ++a)
		for (size_t b = a + 1; b < made.size(); ++b) {
			double apart = 0, size = 0;
			for (size_t i = 0; i < made[a].size(); ++i) {
				apart += std::abs(made[a][i] - made[b][i]);
				size += std::abs(made[a][i]);
			}
			QVERIFY2(apart > 0.3 * size, qPrintable(QStringLiteral("instruments %1 and %2").arg(a).arg(b)));
		}
}

/*
 * The live follower on a file of chords changing on the grid's beats 0,
 * 4, 8, ... -- the bars as the grid has them. Told the deck is at beat
 * 5.4 and "one" pressed there: its bars start a beat later, so a bar's
 * last beat is the next chord's first, and its notes there that chord's
 * root. Before, a bar is one chord throughout.
 */
void bass_test::one_moves_the_bars_to_the_beat_pressed() {
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("chords.wav"));
	const int roots[4] = { 57, 53, 60, 55 };
	const bool minor[4] = { true, false, false, false };
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(RATE * 40, [&](int i) {
			const int c = (i / (4 * BEAT)) % 4;
			double v = 0;
			for (int n : { roots[c], roots[c] + (minor[c] ? 3 : 4), roots[c] + 7 }) v += std::sin(2 * M_PI * hz(n) * i / RATE);
			return int(3000 * v);
		}));
	}
	snurra_bass_follower follower;
	snurra_bass_params asked;
	asked.follow = 1;
	asked.density = 1;
	asked.motion = 0;
	follower.set_params(asked);
	snurra_bass_follower::lead_t lead;
	lead.source = path;
	lead.grid = snurra_beat_grid{ double(BEAT), 0, 10, RATE };
	lead.at_us = snurra_clock_us();
	lead.frame = int64_t(5.4 * BEAT);
	lead.rate = RATE;
	/* All but stopped, so the beat it is at stays 5.4 while it is asked. */
	lead.tempo = 0.001;
	lead.playing = true;
	follower.follow(lead);
	follower.set_on(true);
	QTRY_COMPARE_WITH_TIMEOUT(follower.bar_now(), int64_t(1), 3000);
	snurra_bass_bar notes;
	QTRY_VERIFY_WITH_TIMEOUT(follower.notes_of(1, notes), 3000);
	for (int s = 0; s < 16; ++s) QCOMPARE(notes[size_t(s)].pitch % 12, roots[1] % 12);
	follower.set_one();
	QTRY_COMPARE(follower.one(), 1);
	/* Bar 1 is now beats 5 to 8: F, F, F, then C. */
	QTRY_VERIFY_WITH_TIMEOUT(follower.notes_of(1, notes) && notes[15].pitch % 12 == roots[2] % 12, 3000);
	for (int s = 0; s < 12; ++s) QCOMPARE(notes[size_t(s)].pitch % 12, roots[1] % 12);
	for (int s = 12; s < 16; ++s) QCOMPARE(notes[size_t(s)].pitch % 12, roots[2] % 12);
}

/*
 * A bar's first beat, heard: the chords change every four beats starting
 * at the third beat heard, a kick on every beat -- so position 2 --
 * whatever the progression; with one chord throughout, or two bars only,
 * no answer.
 */
void bass_test::the_bars_first_beat_is_heard_where_the_chords_change() {
	const int roots[4] = { 57, 53, 60, 55 };
	for (int offset = 0; offset < 4; ++offset) {
		std::vector<snurra_bass_beat> beats;
		for (int i = 0; i < 32; ++i) {
			/* Bars begin at beats `offset`, offset + 4, ...; before the
			 * first the bar before it. */
			const int bar = (i - offset + 400) / 4;
			const int root = roots[bar % 4];
			beats.push_back(heard({ root, root + 4, root + 7 }, { 0 }));
		}
		QCOMPARE(snurra_bass_downbeat(beats), offset);
	}
	std::vector<snurra_bass_beat> drone;
	for (int i = 0; i < 32; ++i) drone.push_back(heard({ 57, 60, 64 }, { 0 }));
	QCOMPARE(snurra_bass_downbeat(drone), -1);
	std::vector<snurra_bass_beat> few;
	for (int i = 0; i < 6; ++i) few.push_back(heard({ roots[i / 4], roots[i / 4] + 4, roots[i / 4] + 7 }, { 0 }));
	QCOMPARE(snurra_bass_downbeat(few), -1);
}

/*
 * The grid's beat 0 a bar's second beat -- the chords change on grid
 * beats 3, 7, 11 ... -- and nothing pressed: the follower hears the bars
 * by itself, one() 3, and composes bar 1 on one chord throughout. With
 * the detection ignored, bar 1 straddles two chords and it fails.
 */
void bass_test::the_follower_finds_the_bars_when_the_grid_starts_mid_bar() {
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("late.wav"));
	const int roots[4] = { 57, 53, 60, 55 };
	const bool minor[4] = { true, false, false, false };
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(RATE * 40, [&](int i) {
			/* Bars from grid beat 3: beats 0-2 are the last bar's end. */
			const int c = ((i / BEAT + 1) / 4) % 4;
			double v = 0;
			for (int n : { roots[c], roots[c] + (minor[c] ? 3 : 4), roots[c] + 7 }) v += std::sin(2 * M_PI * hz(n) * i / RATE);
			return int(3000 * v);
		}));
	}
	snurra_bass_follower follower;
	snurra_bass_params asked;
	asked.follow = 1;
	asked.density = 1;
	asked.motion = 0;
	follower.set_params(asked);
	snurra_bass_follower::lead_t lead;
	lead.source = path;
	lead.grid = snurra_beat_grid{ double(BEAT), 0, 10, RATE };
	lead.at_us = snurra_clock_us();
	lead.frame = int64_t(5.4 * BEAT);
	lead.rate = RATE;
	lead.tempo = 0.001;
	lead.playing = true;
	follower.follow(lead);
	follower.set_on(true);
	QTRY_COMPARE_WITH_TIMEOUT(follower.one(), 3, 5000);
	/* Bar 1 is now grid beats 7 to 10: C throughout. */
	snurra_bass_bar notes;
	QTRY_VERIFY_WITH_TIMEOUT(follower.notes_of(1, notes) && notes[15].pitch % 12 == roots[2] % 12, 5000);
	for (int s = 0; s < 16; ++s) QCOMPARE(notes[size_t(s)].pitch % 12, roots[2] % 12);
	/* And "one" pressed is kept over what was heard: at beat 5.4, beat 5. */
	follower.set_one();
	QTRY_COMPARE(follower.one(), 1);
	QTest::qWait(300);
	QCOMPARE(follower.one(), 1);
}

/*
 * The bass and the drums on one file start their bars together (the
 * holder, 2026-12-14: "the bass and drum follower need to sync
 * automatically"): "one" pressed on the drums is the bass's when it
 * starts after them -- not what it would have heard for itself -- and
 * pressed on the bass, the drums'.
 */
void bass_test::the_bass_and_the_drums_keep_one_bar_between_them() {
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("shared.wav"));
	const int roots[4] = { 57, 53, 60, 55 };
	const bool minor[4] = { true, false, false, false };
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(RATE * 40, [&](int i) {
			/* Bars from grid beat 3, as heard by ear. */
			const int c = ((i / BEAT + 1) / 4) % 4;
			double v = 0;
			for (int n : { roots[c], roots[c] + (minor[c] ? 3 : 4), roots[c] + 7 }) v += std::sin(2 * M_PI * hz(n) * i / RATE);
			return int(3000 * v);
		}));
	}
	snurra_follower::lead_t lead;
	lead.source = path;
	lead.grid = snurra_beat_grid{ double(BEAT), 0, 10, RATE };
	lead.at_us = snurra_clock_us();
	lead.frame = int64_t(5.4 * BEAT);
	lead.rate = RATE;
	lead.tempo = 0.001;
	lead.playing = true;
	snurra_drum_follower drums;
	drums.follow(lead);
	drums.set_on(true);
	/* Pressed the moment the bars are found by ear -- before the clock
	 * is told again from them, which had "one" land a bar's three beats
	 * off -- at beat 5.4, beat 5: bars from beat 1. */
	QElapsedTimer waited;
	waited.start();
	while (drums.one() != 3 && waited.elapsed() < 5000) QThread::yieldCurrentThread();
	QCOMPARE(drums.one(), 3);
	drums.set_one();
	QTRY_COMPARE(drums.one(), 1);
	snurra_bass_follower bass;
	bass.follow(lead);
	bass.set_on(true);
	QTRY_VERIFY_WITH_TIMEOUT(bass.bar_now() >= 0, 5000);
	QTRY_COMPARE_WITH_TIMEOUT(bass.one(), 1, 5000);
	QTest::qWait(500);   /* and stays */
	QCOMPARE(bass.one(), 1);
	QCOMPARE(drums.one(), 1);
	/* Pressed on the bass a beat on: the drums' too. */
	lead.frame = int64_t(6.4 * BEAT);
	lead.at_us = snurra_clock_us();
	bass.follow(lead);
	drums.follow(lead);
	QTest::qWait(200);
	bass.set_one();
	QTRY_COMPARE(bass.one(), 2);
	QTRY_COMPARE_WITH_TIMEOUT(drums.one(), 2, 2000);
}

namespace {
/* Four beats with the chords given (pitch classes, minor), made by hand:
 * each its triad's chroma, a kick on the beat. */
void chords_of(snurra_bass_beat beats[4], const int roots[4], const bool minor[4]) {
	for (int b = 0; b < 4; ++b) {
		beats[b] = {};
		beats[b].chroma[size_t(roots[b])] = 1;
		beats[b].chroma[size_t((roots[b] + (minor[b] ? 3 : 4)) % 12)] = 0.8f;
		beats[b].chroma[size_t((roots[b] + 7) % 12)] = 0.7f;
		beats[b].low = { 1, 0.1f, 0.2f, 0.1f };
		beats[b].heard = true;
	}
}

std::set<int> onsets_of(const snurra_bass_bar &bar) {
	std::set<int> got;
	for (int s = 0; s < 16; ++s)
		if (bar[size_t(s)].on) got.insert(s);
	return got;
}

QString steps_said(const std::set<int> &steps) {
	QStringList words;
	for (int s : steps) words << QString::number(s);
	return words.join(QLatin1Char(' '));
}

snurra_bass_params patterned(int pattern) {
	snurra_bass_params asked;
	asked.follow = 1;
	asked.memory = 1;
	asked.pattern = pattern;
	return asked;
}

/* A minor two beats, F major two: A1 is 33, F2 41. */
const int AF_ROOTS[4] = { 9, 9, 5, 5 };
const bool AF_MINOR[4] = { true, true, false, false };
}

/*
 * Each pattern, at the default busyness over A minor and F a half bar
 * each, plays its places and its parts of the chords: disco the root on
 * each beat and its octave between; rolling the three sixteenths after
 * each kick, the root, an octave lead at the end; one drop the bar's
 * root, the third answering, F's root and fifth; dub the root and,
 * after a space, the fifth.
 */
void bass_test::each_pattern_plays_its_own_line() {
	snurra_bass_beat beats[4];
	chords_of(beats, AF_ROOTS, AF_MINOR);
	const auto bar_of_pattern = [&beats](int pattern) {
		snurra_bass_composer composer(3);
		return composer.compose(beats, -1, patterned(pattern));
	};
	snurra_bass_bar bar = bar_of_pattern(SNURRA_BASS_DISCO);
	QCOMPARE(steps_said(onsets_of(bar)), QStringLiteral("0 2 4 6 8 10 12 14"));
	for (int s = 0; s < 16; s += 2) QCOMPARE(bar[size_t(s)].pitch, (s < 8 ? 33 : 41) + (s % 4 == 2 ? 12 : 0));
	bar = bar_of_pattern(SNURRA_BASS_ROLLING);
	QCOMPARE(steps_said(onsets_of(bar)), QStringLiteral("1 2 3 5 6 7 9 10 11 13 14 15"));
	for (int s : onsets_of(bar)) QCOMPARE(bar[size_t(s)].pitch, (s < 8 ? 33 : 41) + (s == 15 ? 12 : 0));
	bar = bar_of_pattern(SNURRA_BASS_ONE_DROP);
	QCOMPARE(steps_said(onsets_of(bar)), QStringLiteral("0 6 8 10"));
	QCOMPARE(bar[0].pitch, 33);
	QCOMPARE(bar[6].pitch, 36);
	QCOMPARE(bar[8].pitch, 41);
	QCOMPARE(bar[10].pitch, 48);
	bar = bar_of_pattern(SNURRA_BASS_DUB);
	QCOMPARE(steps_said(onsets_of(bar)), QStringLiteral("0 7"));
	QCOMPARE(bar[7].pitch, 40);
	bar = bar_of_pattern(SNURRA_BASS_WALKING);
	QCOMPARE(steps_said(onsets_of(bar)), QStringLiteral("0 4 8 12"));
	bar = bar_of_pattern(SNURRA_BASS_ACID_LINE);
	QCOMPARE(steps_said(onsets_of(bar)), QStringLiteral("0 1 3 4 6 7 8 9 11 12 14 15"));
	/* Busier, the less sure come in: one drop's lead into the next bar. */
	snurra_bass_params busy = patterned(SNURRA_BASS_ONE_DROP);
	busy.density = 0.6f;
	snurra_bass_composer composer(3);
	bar = composer.compose(beats, -1, busy);
	QCOMPARE(steps_said(onsets_of(bar)), QStringLiteral("0 6 8 10 14"));
	QCOMPARE(bar[14].pitch, 32);   /* a semitone under A, the bar's first */
}

/*
 * Walking, from eight seeds: a note on each beat, never the one before;
 * the root where a chord comes in, a step or a semitone into the next
 * chord's root on the beat before it -- the bar's last beat into its
 * first -- and over one chord the others its third, fifth or octave.
 */
void bass_test::walking_moves_each_beat_by_a_chord_tone_or_into_the_next() {
	for (uint32_t seed = 1; seed <= 8; ++seed) {
		snurra_bass_beat beats[4];
		chords_of(beats, AF_ROOTS, AF_MINOR);
		snurra_bass_composer composer(seed);
		snurra_bass_bar bar = composer.compose(beats, -1, patterned(SNURRA_BASS_WALKING));
		const QString at = QStringLiteral("seed %1: %2 %3 %4 %5").arg(seed).arg(bar[0].pitch).arg(bar[4].pitch).arg(bar[8].pitch).arg(bar[12].pitch);
		QVERIFY2(bar[0].pitch == 33 && bar[8].pitch == 41, qPrintable(at));
		QVERIFY2(bar[4].pitch == 40 || bar[4].pitch == 42 || bar[4].pitch == 43, qPrintable(at));
		QVERIFY2(bar[12].pitch == 32 || bar[12].pitch == 34 || bar[12].pitch == 35, qPrintable(at));
		const int roots[4] = { 9, 9, 9, 9 };
		const bool minor[4] = { true, true, true, true };
		chords_of(beats, roots, minor);
		snurra_bass_composer one(seed);
		bar = one.compose(beats, -1, patterned(SNURRA_BASS_WALKING));
		const QString over = QStringLiteral("seed %1 over A minor: %2 %3 %4 %5").arg(seed).arg(bar[0].pitch).arg(bar[4].pitch).arg(bar[8].pitch).arg(bar[12].pitch);
		QVERIFY2(bar[0].pitch == 33, qPrintable(over));
		for (int s = 4; s < 16; s += 4) {
			QVERIFY2(bar[size_t(s)].pitch != bar[size_t(s - 4)].pitch, qPrintable(over));
			const int p = bar[size_t(s)].pitch;
			QVERIFY2(p == 33 || p == 36 || p == 40 || p == 45, qPrintable(over));
		}
	}
}

/*
 * The acid's notes are the root, its octave, the minor third, the flat
 * seventh and the fifth; some accented and some not, some slid into, by
 * its draws -- the same from one seed, others from another.
 */
void bass_test::acid_is_accented_and_slid_by_its_seed() {
	const auto eight = [](uint32_t seed) {
		snurra_bass_params asked = patterned(SNURRA_BASS_ACID_LINE);
		asked.memory = 0.3f;
		snurra_bass_composer composer(seed);
		QString text;
		int accents = 0, plain = 0, glides = 0;
		for (int64_t bar = 0; bar < 8; ++bar) {
			snurra_bass_beat beats[4];
			follower_bars::harmony_of(bar, beats);
			const snurra_bass_bar notes = composer.compose(beats, -1, asked, bar);
			const std::array<snurra_bass_chord, 4> chords = composer.chords();
			for (int s = 0; s < 16; ++s) {
				const snurra_bass_step &step = notes[size_t(s)];
				if (!step.on) continue;
				const int from = ((step.pitch - chords[size_t(s / 4)].root) % 12 + 12) % 12;
				if (from != 0 && from != 3 && from != 7 && from != 10) text += QStringLiteral("off ");
				(step.velocity >= 1 ? accents : plain) += 1;
				glides += step.glide;
				text += QString::number(step.pitch) + (step.glide ? QStringLiteral("~ ") : QStringLiteral(" "));
			}
			text += QLatin1Char('\n');
		}
		return std::make_tuple(text, accents, plain, glides);
	};
	const auto [text, accents, plain, glides] = eight(4);
	QVERIFY2(!text.contains(QLatin1String("off")), qPrintable(text));
	QVERIFY2(accents > 0 && plain > 0 && glides > 0, qPrintable(QStringLiteral("%1 accents, %2 not, %3 glides").arg(accents).arg(plain).arg(glides)));
	QCOMPARE(std::get<0>(eight(4)), text);
	QVERIFY(std::get<0>(eight(5)) != text);
}

int run_bass_tests(int argc, char **argv) {
	bass_test test;
	return QTest::qExec(&test, argc, argv);
}


/*
 * The line as the default pattern composes it, bar by bar, held to what it
 * composed before there were patterns to choose from -- all of them again
 * since its riff returns and it follows less (2026-12-31): a person's settings
 * sound as they did. Three asks -- as made, funk's touches, a drone --
 * eight bars each from one seed, over a pattern of chords made by hand.
 */
void bass_test::the_default_pattern_composes_as_before() {
	const auto composed = [](snurra_bass_params asked) {
		snurra_bass_composer composer(5);
		QString text;
		for (int64_t bar = 0; bar < 8; ++bar) {
			snurra_bass_beat beats[4];
			follower_bars::harmony_of(bar, beats);
			const snurra_bass_bar notes = composer.compose(beats, bar < 4 ? -1 : 21, asked, bar);
			for (const snurra_bass_step &step : notes) {
				if (step.on) {
					text += QStringLiteral("%1,%2,%3,%4,%5 ").arg(step.pitch).arg(follower_bars::hundredths(step.steps), follower_bars::hundredths(step.velocity))
					                .arg(int(step.glide)).arg(int(step.ghost));
				} else {
					text += QStringLiteral(". ");
				}
			}
			text += QLatin1Char('\n');
		}
		return text;
	};
	snurra_bass_params funk;
	funk.octaves = 0.5f;
	funk.ghosts = 0.5f;
	funk.early = 0.5f;
	funk.first = 1;
	funk.memory = 0.4f;
	funk.phrase = 2;
	funk.density = 0.7f;
	funk.tension = 0.7f;
	funk.length = 0.95f;
	snurra_bass_params drone;
	drone.follow = 0;
	drone.density = 0.1f;
	drone.push = 0.5f;
	const QString made = composed(snurra_bass_params()), funky = composed(funk), droned = composed(drone);
	QCOMPARE(follower_bars::digest(made), QStringLiteral("3ba50b2c33d3437f"));
	QCOMPARE(follower_bars::digest(funky), QStringLiteral("c308ef52dc1a7203"));
	QCOMPARE(follower_bars::digest(droned), QStringLiteral("c0e1909cc1beb6c2"));
}
#include "bass_test.moc"
