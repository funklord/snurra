#include "snurra/bass_follower.h"
#include "snurra/arrange.h"
#include "snurra/fill.h"

#include <algorithm>
#include <chrono>
#include <cmath>

#include "snurra/clock.h"
#include "snurra/source.h"

/* ---- hearing (bass_follower.h) ------------------------------------------ */

namespace {
constexpr double TAU = 6.283185307179586;
/* The harmony is read from A2 to B5: above the bass, where a chord's
 * notes are, and below the cymbals. */
constexpr int HARMONY_LOWEST = 45, HARMONY_HIGHEST = 83;
/* The low end: below some 150 Hz. */
constexpr double LOW_HZ = 150;

double midi_hz(double note) { return 440.0 * std::pow(2.0, (note - 69.0) / 12.0); }
}

snurra_bass_beat snurra_bass_hear(const float *stereo, int64_t frames, int rate) {
	snurra_bass_beat beat;
	if (!stereo || frames < 64 || rate <= 0) return beat;
	const size_t count = size_t(frames);
	std::vector<float> mono(count), windowed(count);
	double all = 0;
	for (int64_t i = 0; i < frames; ++i) {
		mono[size_t(i)] = 0.5f * (stereo[2 * i] + stereo[2 * i + 1]);
		all += double(mono[size_t(i)]) * mono[size_t(i)];
		/* A Hann window, so a long read leaks little into the next note. */
		windowed[size_t(i)] = mono[size_t(i)] * float(0.5 - 0.5 * std::cos(TAU * double(i) / double(frames - 1)));
	}
	/* Each note by a Goertzel filter over the whole beat, folded into its
	 * pitch class. */
	for (int note = HARMONY_LOWEST; note <= HARMONY_HIGHEST; ++note) {
		const double w = TAU * midi_hz(note) / rate;
		const double c = 2 * std::cos(w);
		double s1 = 0, s2 = 0;
		for (int64_t i = 0; i < frames; ++i) {
			const double s = double(windowed[size_t(i)]) + c * s1 - s2;
			s2 = s1;
			s1 = s;
		}
		const double power = s1 * s1 + s2 * s2 - c * s1 * s2;
		beat.chroma[size_t(note % 12)] += float(std::sqrt(std::max(0.0, power)));
	}
	const float most = *std::max_element(beat.chroma.begin(), beat.chroma.end());
	/* Something pitched only where it stands out of silence: a whole beat
	 * at -60 dBFS, the sum's floor. */
	const double rms = std::sqrt(all / double(frames));
	if (most > 0 && rms > 1e-3)
		for (float &one : beat.chroma) one /= most;
	else
		beat.chroma.fill(0);
	/* The low end by a four-pole low pass -- a chord's A3 is some 20 dB
	 * down -- each sixteenth's level. */
	const double a = 1 - std::exp(-TAU * LOW_HZ / rate);
	double pole[4] = {}, low_all = 0;
	std::array<double, 4> quarter{};
	for (int64_t i = 0; i < frames; ++i) {
		double in = mono[size_t(i)];
		for (double &p : pole) in = p += a * (in - p);
		const double power = in * in;
		low_all += power;
		quarter[size_t(std::min<int64_t>(3, i * 4 / frames))] += power;
	}
	const double loudest = *std::max_element(quarter.begin(), quarter.end());
	if (loudest > 1e-9 && rms > 1e-3)
		for (int q = 0; q < 4; ++q) beat.low[size_t(q)] = float(std::sqrt(quarter[size_t(q)] / loudest));
	beat.bass = all > 0 && rms > 1e-3 ? float(std::clamp(std::sqrt(low_all / all), 0.0, 1.0)) : 0.0f;
	beat.heard = true;
	return beat;
}

/* ---- the chord ---------------------------------------------------------- */

namespace {
/* How well a triad fits: its root weighed most, notes outside it against. */
double triad_fit(const std::array<float, 12> &chroma, int root, bool minor) {
	const int third = (root + (minor ? 3 : 4)) % 12, fifth = (root + 7) % 12;
	double in = 1.2 * chroma[size_t(root)] + chroma[size_t(third)] + 0.8 * chroma[size_t(fifth)];
	double out = 0;
	for (int pc = 0; pc < 12; ++pc)
		if (pc != root && pc != third && pc != fifth) out += chroma[size_t(pc)];
	return in - 0.25 * out;
}

bool anything(const std::array<float, 12> &chroma) {
	return std::any_of(chroma.begin(), chroma.end(), [](float v) { return v > 0; });
}

snurra_bass_chord best_fit(const std::array<float, 12> &chroma) {
	snurra_bass_chord best;
	double most = -1e9;
	for (int root = 0; root < 12; ++root) {
		for (bool minor : { false, true }) {
			const double fit = triad_fit(chroma, root, minor);
			if (fit > most) {
				most = fit;
				best = { root, minor };
			}
		}
	}
	return best;
}
}

int snurra_bass_downbeat(const std::vector<snurra_bass_beat> &beats) {
	/* How far each beat's harmony is from the one before: 1 - the cosine
	 * of their chromas, 0 where either heard nothing pitched. */
	std::array<double, 4> change{}, count{};
	for (size_t i = 1; i < beats.size(); ++i) {
		const std::array<float, 12> &a = beats[i - 1].chroma, &b = beats[i].chroma;
		double dot = 0, aa = 0, bb = 0;
		for (int pc = 0; pc < 12; ++pc) {
			dot += double(a[size_t(pc)]) * b[size_t(pc)];
			aa += double(a[size_t(pc)]) * a[size_t(pc)];
			bb += double(b[size_t(pc)]) * b[size_t(pc)];
		}
		if (aa <= 0 || bb <= 0) continue;
		change[i % 4] += 1 - dot / std::sqrt(aa * bb);
		count[i % 4] += 1;
	}
	/* Two bars' worth at each place at the least. */
	for (double n : count)
		if (n < 2) return -1;
	int best = 0;
	for (int p = 1; p < 4; ++p)
		if (change[size_t(p)] / count[size_t(p)] > change[size_t(best)] / count[size_t(best)]) best = p;
	double next = 0;
	for (int p = 0; p < 4; ++p)
		if (p != best) next = std::max(next, change[size_t(p)] / count[size_t(p)]);
	const double top = change[size_t(best)] / count[size_t(best)];
	/* Standing out: twice the next, and a change worth the name. */
	if (top < 0.05 || top < 2 * next) return -1;
	return best;
}

snurra_bass_chord snurra_bass_chord_of(const std::array<float, 12> &chroma, int key, float follow,
                                       const std::array<float, 12> &fallback) {
	/* The key's own chord: given, or heard over the whole bar. */
	snurra_bass_chord tonic;
	if (key >= 0 && key < 24) tonic = { key % 12, key >= 12 };
	else if (anything(fallback)) tonic = best_fit(fallback);
	else if (anything(chroma)) tonic = best_fit(chroma);
	follow = std::clamp(follow, 0.0f, 1.0f);
	if (!anything(chroma) || follow <= 0) return tonic;
	double top = 1e-9;
	for (int root = 0; root < 12; ++root)
		for (bool minor : { false, true }) top = std::max(top, triad_fit(chroma, root, minor));
	snurra_bass_chord best = tonic;
	double most = -1e9;
	for (int root = 0; root < 12; ++root) {
		for (bool minor : { false, true }) {
			const double score = follow * triad_fit(chroma, root, minor) / top + (1 - follow) * (root == tonic.root && minor == tonic.minor ? 1.0 : 0.0);
			if (score > most) {
				most = score;
				best = { root, minor };
			}
		}
	}
	return best;
}

/* ---- the composer ------------------------------------------------------- */

namespace {
/* Where in a bar a note is wanted, before anything is heard: the beats
 * most, then the eighths' off-beats, then the sixteenths. */
constexpr float METRIC[16] = { 1.0f, 0.3f, 0.5f, 0.3f, 0.8f, 0.3f, 0.5f, 0.3f, 0.9f, 0.3f, 0.5f, 0.3f, 0.8f, 0.3f, 0.5f, 0.3f };
}

namespace {
/* The patterns, each a line of sixteen leanings -- X sure, x likely, o
 * possible, . rare, - hardly -- and a line of the chord's parts its
 * notes play: r root, o octave, f fifth, t third, s a step of the scale,
 * a a semitone under the next beat's root, ? drawn (the acid's), w walked
 * (the walking's). Busy takes in X alone at none, X and x at the
 * default, everything but - at its most. */
struct pattern_t {
	const char *lean, *part;
};
constexpr pattern_t PATTERNS[SNURRA_BASS_PATTERNS] = {
	{ nullptr, nullptr },
	/* walking: a note each beat; at its busiest a skip before the next */
	{ "X--.X--.X--.X--.", "w--sw--sw--sw--s" },
	/* disco: root, octave, each eighth; the sixteenth before the beat */
	{ "X-X.X-X.X-X.X-X.", "r-oor-oor-oor-oo" },
	/* rolling */
	{ "-XxX-XxX-XxX-XxX", "-rrr-rrr-rrr-rro" },
	/* one drop */
	{ "X-----x-X-x---o-", "r-----t-r-f---a-" },
	/* acid */
	{ "XxoxXoxxXxoxXoxx", "r???????r???????" },
	/* dub */
	{ "X------x--o---.-", "r------f--o---a-" },
};

float leaning(char said) {
	switch (said) {
	case 'X': return 1.0f;
	case 'x': return 0.7f;
	case 'o': return 0.4f;
	case '.': return 0.15f;
	default: return 0.03f;
	}
}
}

float snurra_bass_leaning(int pattern, int step) {
	if (pattern <= SNURRA_BASS_OWN || pattern >= SNURRA_BASS_PATTERNS || step < 0 || step > 15) return 0;
	return leaning(PATTERNS[pattern].lean[step]);
}

bool snurra_riff_renewed(std::mt19937 &random, int64_t bar, int phrase, float memory, float each) {
	constexpr int LINE = 8;
	phrase = std::max(1, phrase);
	if (bar % phrase != 0) return false;
	const bool lines = memory >= 0.5f;
	if (lines && bar % LINE != 0) return false;
	std::uniform_real_distribution<float> chance(0.0f, 1.0f);
	return chance(random) < (lines ? 1 - std::pow(1 - each, float(LINE) / float(phrase)) : each);
}

/* The riff's rhythm and parts from step `from` on, those before kept: a
 * whole bar, or the second half of an answering one. */
void snurra_bass_composer::make_rhythm(riff_t &riff, const snurra_bass_beat beats[4], const snurra_bass_params &asked, int from) {
	std::uniform_real_distribution<float> noise(0.75f, 1.25f);
	std::array<float, 16> want{};
	for (int s = 0; s < 16; ++s) {
		const snurra_bass_beat &beat = beats[s / 4];
		const float kick = beat.heard ? beat.low[size_t(s % 4)] : (s % 4 == 0 ? 1.0f : 0.0f);
		float w = METRIC[s];
		if (asked.push > 0) w *= 1 + 2 * asked.push * kick;
		if (asked.push < 0) {
			w *= std::max(0.03f, 1 + asked.push * kick);
			if (s % 4 == 2) w *= 1 - 1.5f * asked.push;
		}
		/* Room left where the track's own bass is: its low end on this
		 * sixteenth, as much of it as is bass. */
		w *= std::max(0.02f, 1 - asked.space * std::clamp(3 * beat.bass * kick, 0.0f, 1.0f));
		want[size_t(s)] = w * noise(m_random);
	}
	/* As many notes in the steps made as the density gives them. */
	const int notes = int(std::lround((1 + std::clamp(asked.density, 0.0f, 1.0f) * 15) * float(16 - from) / 16));
	std::array<int, 16> order{};
	for (int s = 0; s < 16; ++s) order[size_t(s)] = s;
	std::stable_sort(order.begin() + from, order.end(), [&want](int a, int b) { return want[size_t(a)] > want[size_t(b)]; });
	for (int s = from; s < 16; ++s) riff.on[size_t(s)] = false;
	for (int i = 0; i < std::max(from ? 0 : 1, notes); ++i) riff.on[size_t(order[size_t(from + i)])] = true;
	bool first = true;
	for (int s = 0; s < 16; ++s) {
		if (!riff.on[size_t(s)]) continue;
		if (s >= from) riff.role[size_t(s)] = first ? root : pick_role(s, asked);
		first = false;
	}
	std::uniform_real_distribution<float> die(0.0f, 1.0f);
	for (int s = from; s < 16; ++s) riff.dice[size_t(s)] = die(m_random);
	riff.density = asked.density;
	riff.push = asked.push;
	riff.space = asked.space;
	riff.made = true;
}

snurra_bass_bar snurra_bass_composer::patterned(const riff_t &riff, const snurra_bass_beat beats[4], const snurra_bass_params &asked, int lowest) const {
	const pattern_t &pattern = PATTERNS[asked.pattern];
	auto root_note = [lowest](int pc) { return lowest + ((pc - lowest % 12) % 12 + 12) % 12; };
	const float density = std::clamp(asked.density, 0.0f, 1.0f), space = std::clamp(asked.space, 0.0f, 1.0f);
	const float mark = std::max(0.1f, 0.85f - 0.9f * density);
	snurra_bass_bar bar;
	int last = -1;
	for (int s = 0; s < 16; ++s) {
		const float lean = leaning(pattern.lean[s]);
		if (lean < mark) continue;
		/* Room left where the track's own bass is, but never on a sure
		 * step: the pattern's own. */
		const snurra_bass_beat &beat = beats[s / 4];
		const float kick = beat.heard ? beat.low[size_t(s % 4)] : (s % 4 == 0 ? 1.0f : 0.0f);
		if (lean < 1 && space * std::clamp(3 * beat.bass * kick, 0.0f, 1.0f) > 0.5f) continue;
		const snurra_bass_chord &chord = m_chords[size_t(s / 4)];
		/* The next beat's chord; the bar's last beat leads to its first,
		 * the riff's own turn. */
		const snurra_bass_chord &next = m_chords[size_t((s / 4 + 1) % 4)];
		const int base = root_note(chord.root), third = base + (chord.minor ? 3 : 4);
		const float die = riff.dice[size_t(s)];
		int pitch = base;
		switch (pattern.part[s]) {
		case 'o': pitch = base + 12; break;
		case 'f': pitch = base + 7; break;
		case 't': pitch = third; break;
		case 's': {
			/* A step of the scale from the beat's note toward the next
			 * beat's root. */
			const int to = root_note(next.root);
			pitch = last < 0 ? base + 2 : last + (to >= last ? 2 : -2);
			if (pitch == last) pitch += 1;
			break;
		}
		case 'a': pitch = root_note(next.root) - 1; break;
		case '?': {
			/* The acid's: mostly the root, then its octave, the minor
			 * third, the flat seventh and the fifth. */
			const int steps[8] = { 0, 0, 0, 12, 12, 3, 10, 7 };
			pitch = base + steps[std::min(7, int(die * 8))];
			break;
		}
		case 'w': {
			/* Walked: the root where the chord comes in; then a chord
			 * tone; and where the next beat's chord is another, a step
			 * or a semitone into its root -- never the note before. */
			const bool arrives = s == 0 || chord.root != m_chords[size_t(s / 4 - 1)].root || chord.minor != m_chords[size_t(s / 4 - 1)].minor;
			const bool leaves = next.root != chord.root || next.minor != chord.minor;
			const int to = root_note(next.root);
			if (arrives) pitch = base;
			else if (leaves) pitch = to + (die < 0.5f ? -1 : die < 0.75f ? 1 : 2);
			else {
				const int tones[3] = { third, base + 7, base + 12 };
				pitch = tones[std::min(2, int(die * 3))];
			}
			if (pitch == last) pitch = pitch == base ? base + 7 : base;
			break;
		}
		default: break;
		}
		snurra_bass_step &step = bar[size_t(s)];
		step.on = true;
		step.pitch = pitch;
		step.velocity = 0.7f + 0.3f * lean;
		if (pattern.part[s] == '?') {
			/* The acid's accents, by a draw of their own. */
			const float accent = riff.dice[size_t((s + 5) % 16)];
			step.velocity = accent < 0.35f ? 1.0f : 0.7f;
		}
		last = pitch;
	}
	return bar;
}

snurra_bass_composer::role_t snurra_bass_composer::pick_role(int step, const snurra_bass_params &asked) {
	const float motion = std::clamp(asked.motion, 0.0f, 1.0f), tension = std::clamp(asked.tension, 0.0f, 1.0f);
	const float weights[6] = {
		1.0f,                                                              /* root */
		0.8f * motion,                                                     /* octave */
		0.8f * motion,                                                     /* fifth */
		0.6f * motion * motion,                                            /* third */
		tension > 0.25f ? 1.2f * motion * tension : 0.0f,                  /* scale */
		step % 4 == 3 && tension > 0.6f ? 5.0f * (tension - 0.6f) : 0.0f,  /* approach */
	};
	std::discrete_distribution<int> pick(std::begin(weights), std::end(weights));
	return role_t(pick(m_random));
}

snurra_bass_bar snurra_bass_composer::compose(const snurra_bass_beat beats[4], int key, const snurra_bass_params &asked, int64_t number) {
	std::array<float, 12> whole{};
	for (int b = 0; b < 4; ++b)
		for (int pc = 0; pc < 12; ++pc) whole[size_t(pc)] += beats[b].chroma[size_t(pc)];
	for (int b = 0; b < 4; ++b) m_chords[size_t(b)] = snurra_bass_chord_of(beats[b].chroma, key, asked.follow, whole);
	/* A new riff when asked for one, or when what makes its rhythm has
	 * moved; otherwise the riff kept, a little of it changed. */
	const float memory = std::clamp(asked.memory, 0.0f, 1.0f);
	std::uniform_real_distribution<float> chance(0.0f, 1.0f);
	const int phrase = asked.phrase >= 4 ? 4 : asked.phrase >= 2 ? 2 : 1;
	const int place = int(((number % phrase) + phrase) % phrase);
	riff_t &first_bar = m_riffs[0];
	const bool moved = !first_bar.made || std::abs(asked.density - first_bar.density) > 0.04f || std::abs(asked.push - first_bar.push) > 0.1f ||
	                   std::abs(asked.space - first_bar.space) > 0.1f;
	/* Renewed whole when memory lets go, and at once when what makes its
	 * rhythm has moved. */
	if (snurra_riff_renewed(m_random, number, phrase, memory, (1 - memory) * (1 - memory)) || moved)
		for (riff_t &one : m_riffs) one.made = false;
	riff_t &kept = m_riffs[size_t(place)];
	if (!m_riffs[0].made) make_rhythm(m_riffs[0], beats, asked);
	const bool own = asked.pattern <= SNURRA_BASS_OWN || asked.pattern >= SNURRA_BASS_PATTERNS;
	if (!kept.made) {
		/* An answer: the first bar's first half, a second half its own. */
		kept = m_riffs[0];
		make_rhythm(kept, beats, asked, 8);
	}
	/* Varied for this bar alone, and back to it: each change kept, the
	 * riff wandered off and never came back. */
	riff_t riff = kept;
	bool opening = true;
	for (int s = 0; s < 16; ++s) {
		if (!riff.on[size_t(s)]) continue;
		if (!opening && chance(m_random) < 0.5f * (1 - memory)) riff.role[size_t(s)] = pick_role(s, asked);
		opening = false;
	}
	/* A pattern's draws varied as memory lets them, bar by bar. */
	if (!own)
		for (float &die : riff.dice)
			if (chance(m_random) < 0.3f * (1 - memory)) die = chance(m_random);
	/* The riff onto this bar's chords. */
	const int lowest = std::clamp(asked.lowest, 28, 45);
	auto root_note = [lowest](int pc) { return lowest + ((pc - lowest % 12) % 12 + 12) % 12; };
	snurra_bass_bar bar;
	if (!own) bar = patterned(riff, beats, asked, lowest);
	for (int s = 0; s < 16 && own; ++s) {
		if (!riff.on[size_t(s)]) continue;
		const snurra_bass_chord &chord = m_chords[size_t(s / 4)];
		const int base = root_note(chord.root);
		int pitch = base;
		switch (riff.role[size_t(s)]) {
		case root: break;
		case octave: pitch = base + 12; break;
		case fifth: pitch = base + 7; break;
		case third: pitch = base + (chord.minor ? 3 : 4); break;
		case scale: {
			const int steps[3] = { 2, chord.minor ? 10 : 9, chord.minor ? 8 : 11 };
			pitch = base + steps[s % 3];
			break;
		}
		case approach: {
			/* A semitone under the next beat's root, leading into it. */
			const snurra_bass_chord &next = m_chords[size_t(std::min(3, s / 4 + 1))];
			pitch = root_note(next.root) - 1;
			break;
		}
		}
		snurra_bass_step &step = bar[size_t(s)];
		step.on = true;
		step.pitch = pitch;
		step.velocity = 0.75f + 0.25f * METRIC[s];
	}
	/* Funk and disco, each by the riff's own draws, so what memory keeps
	 * keeps them too. The one first: the bar's first sixteenth sure, the
	 * root, heavier. */
	const float first = std::clamp(asked.first, 0.0f, 1.0f), octaves = std::clamp(asked.octaves, 0.0f, 1.0f);
	const float early = std::clamp(asked.early, 0.0f, 1.0f), ghosts = std::clamp(asked.ghosts, 0.0f, 1.0f);
	if (first > 0 && (bar[0].on || riff.dice[0] < first)) {
		bar[0].on = true;
		bar[0].pitch = root_note(m_chords[0].root);
		bar[0].velocity = std::min(1.0f, 0.85f + 0.15f * first);
	}
	/* Disco's octaves: each off-beat eighth, as far as asked, the beat's
	 * root an octave up; the beats under them on the root. */
	if (octaves > 0)
		for (int s = 2; s < 16; s += 4) {
			if (riff.dice[size_t(s)] >= octaves) continue;
			const int base = root_note(m_chords[size_t(s / 4)].root);
			bar[size_t(s)] = { true, base + 12, 1, 0.8f, false, false };
			if (bar[size_t(s - 2)].on) bar[size_t(s - 2)].pitch = base;
		}
	/* Funk's anticipation: a beat's note a sixteenth early, its chord. */
	if (early > 0)
		for (int s = 4; s < 16; s += 4)
			if (bar[size_t(s)].on && !bar[size_t(s - 1)].on && riff.dice[size_t(s - 1)] < early) {
				bar[size_t(s - 1)] = bar[size_t(s)];
				bar[size_t(s)].on = false;
			}
	/* Ghosts: muted notes on the empty off sixteenths, the last pitch. */
	if (ghosts > 0) {
		int last = root_note(m_chords[0].root);
		for (int s = 0; s < 16; ++s) {
			if (bar[size_t(s)].on) {
				last = bar[size_t(s)].pitch;
				continue;
			}
			if (s % 2 == 1 && riff.dice[size_t(s)] < 0.7f * ghosts) bar[size_t(s)] = { true, last, 0.25f, 0.3f, false, true };
		}
	}
	/* How long each is held: its share of the gap to the next. The acid
	 * slides, by its draws, a note tied into the next. */
	const float length = std::clamp(asked.length, 0.0f, 1.0f);
	for (int s = 0; s < 16; ++s) {
		if (!bar[size_t(s)].on || bar[size_t(s)].ghost) continue;
		int next = s + 1;
		while (next < 16 && !bar[size_t(next)].on) ++next;
		const int gap = next - s;
		const bool slide = !own && asked.pattern == SNURRA_BASS_ACID_LINE && next < 16 && riff.dice[size_t((s + 11) % 16)] < 0.3f;
		if ((length > 0.9f || slide) && next < 16) {
			bar[size_t(s)].steps = float(gap);
			bar[size_t(next)].glide = true;
		} else {
			bar[size_t(s)].steps = std::max(0.25f, float(gap) * std::max(0.1f, length));
		}
	}
	return bar;
}

/* ---- the voice ---------------------------------------------------------- */

void snurra_bass_voice::note_on(int pitch, float velocity, bool glide, int rate) {
	(void)rate;
	m_target_hz = midi_hz(pitch);
	if (!glide || m_hz <= 0 || !m_gate) m_hz = m_target_hz;
	m_gate = true;
	m_velocity = std::clamp(velocity, 0.0f, 1.0f);
	if (!glide) {
		m_env = 1;
		m_drop = 1;
		m_pluck = 1;
	}
}

void snurra_bass_voice::note_off() { m_gate = false; }

namespace {
/* What an instrument makes of tone and bite, as numbers the voice runs
 * on: the filter's resting cutoff, how far the envelope opens it, how
 * fast that closes, its damping (low rings), and how a held note fades. */
struct instrument_t {
	float base, opens, closes_s, damp, fade_s;
};

instrument_t instrument_of(int voice, float tone, float bite) {
	switch (voice) {
	case SNURRA_BASS_FINGER:
		return { 60.0f * std::pow(2.0f, tone * 4), 1 + bite * 4, 0.04f + (1 - bite) * 0.08f, 1.2f, 0.6f + (1 - bite) * 1.6f };
	case SNURRA_BASS_REESE:
		return { 90.0f * std::pow(2.0f, tone * 4.5f), 1 + bite * 3, 0.1f + (1 - bite) * 0.4f, 1.1f, 0 };
	case SNURRA_BASS_ACID:
		return { 60.0f * std::pow(2.0f, tone * 4), 1 + bite * 12, 0.08f + (1 - bite) * 0.25f, 0.18f, 0 };
	case SNURRA_BASS_SLAP:
		/* The thumb's pop: the filter thrown wide open and shut in some
		 * 20 ms, a little ring, the note fading while held. */
		return { 120.0f * std::pow(2.0f, tone * 3), 4 + bite * 16, 0.015f + (1 - bite) * 0.03f, 0.7f, 0.5f + (1 - bite) * 0.8f };
	default:
		return { 70.0f * std::pow(2.0f, tone * 5), 1 + bite * 6, 0.05f + (1 - bite) * 0.3f, 1.4f - bite * 1.1f, 0 };
	}
}
}

void snurra_bass_voice::render_add(float *out, int frames, int rate, const snurra_bass_params &sound) {
	if (!sounding() || rate <= 0) return;
	const int voice = std::clamp(sound.voice, 0, SNURRA_BASS_INSTRUMENTS - 1);
	const double glide_s = 0.005 + std::clamp(sound.glide, 0.0f, 1.0f) * 0.15;
	const double glide = 1 - std::exp(-1.0 / (glide_s * rate));
	const float attack = 1 - std::exp(-1.0f / (0.003f * float(rate)));
	const float release = std::exp(-1.0f / ((voice == SNURRA_BASS_808 ? 0.06f : 0.025f) * float(rate)));
	const float bite = std::clamp(sound.bite, 0.0f, 1.0f), tone = std::clamp(sound.tone, 0.0f, 1.0f);
	const instrument_t made = instrument_of(voice, tone, bite);
	const float decay = std::exp(-1.0f / (made.closes_s * float(rate)));
	const float fade = made.fade_s > 0 ? std::exp(-1.0f / (made.fade_s * float(rate))) : 1.0f;
	/* The 808's drop: up to an octave above, gone in some 30 to 80 ms. */
	const float drop = std::exp(-1.0f / ((0.03f + bite * 0.05f) * float(rate)));
	const float drop_by = 0.15f + bite * 0.85f;
	const float drive = 1 + tone * 7;
	/* The reese's second saw, a third of a semitone and more above. */
	const double apart = 1.0 + 0.004 + 0.012 * tone;
	const float sub = std::clamp(sound.sub, 0.0f, 1.0f), level = std::clamp(sound.level, 0.0f, 1.0f) * 0.5f;
	for (int i = 0; i < frames; ++i) {
		m_hz += (m_target_hz - m_hz) * glide;
		const double hz = voice == SNURRA_BASS_808 ? m_hz * (1 + drop_by * m_drop) : m_hz;
		m_phase += hz / rate;
		m_phase -= std::floor(m_phase);
		m_sub_phase += 0.5 * m_hz / rate;
		m_sub_phase -= std::floor(m_sub_phase);
		if (m_gate) m_level += (m_velocity - m_level) * attack;
		else m_level *= release;
		m_env *= decay;
		m_drop *= drop;
		m_pluck *= fade;
		float body;
		if (voice == SNURRA_BASS_808) {
			/* No filter: a sine, rounded off into overtones by tone. */
			body = std::tanh(float(std::sin(TAU * m_phase)) * drive) / std::tanh(drive);
		} else {
			const float saw = float(2 * m_phase - 1), square = m_phase < 0.5 ? 1.0f : -1.0f;
			float wave;
			if (voice == SNURRA_BASS_REESE) {
				m_phase2 += m_hz * apart / rate;
				m_phase2 -= std::floor(m_phase2);
				wave = 0.6f * (saw + float(2 * m_phase2 - 1));
			} else if (voice == SNURRA_BASS_SLAP) {
				/* Bright -- the string slapped against the frets -- over a
				 * sine at the note, so the note stays the loudest, not its
				 * octave (110 Hz over 55, the saw's alone). */
				wave = saw * 0.45f + square * 0.15f + 0.9f * float(std::sin(TAU * m_phase));
			} else if (voice == SNURRA_BASS_FINGER) {
				/* A triangle with some saw: a string's few overtones. */
				const float triangle = float(m_phase < 0.5 ? 4 * m_phase - 1 : 3 - 4 * m_phase);
				wave = triangle * 0.7f + saw * 0.3f;
			} else {
				wave = saw * (1 - 0.4f * tone) + square * 0.4f * tone;
			}
			const float cutoff = std::min(made.base * (1 + (made.opens - 1) * m_env), float(rate) / 6);
			const float f = 2 * std::sin(float(TAU / 2) * cutoff / float(rate));
			m_low += f * m_band;
			const float high = wave - m_low - made.damp * m_band;
			m_band += f * high;
			body = voice == SNURRA_BASS_FINGER || voice == SNURRA_BASS_SLAP ? m_low * m_pluck : m_low;
		}
		const float y = std::tanh((body + sub * float(std::sin(TAU * m_sub_phase))) * m_level) * level;
		out[2 * i] += y;
		out[2 * i + 1] += y;
	}
}

/* ---- the live follower -------------------------------------------------- */

namespace {
/* A sixteenth in a word: sounding, its pitch, a glide, its velocity in
 * 255ths and its length in sixteenths of a sixteenth. */
uint32_t pack(const snurra_bass_step &step) {
	if (!step.on) return 0;
	const uint32_t pitch = uint32_t(std::clamp(step.pitch, 0, 127));
	const uint32_t velocity = uint32_t(std::lround(std::clamp(step.velocity, 0.0f, 1.0f) * 255));
	const uint32_t steps = uint32_t(std::clamp<long>(std::lround(step.steps * 16), 1, 511));
	return 1u | pitch << 1 | (step.glide ? 1u : 0u) << 8 | velocity << 9 | steps << 17;
}

snurra_bass_step unpack(uint32_t word) {
	snurra_bass_step step;
	step.on = word & 1u;
	step.pitch = int(word >> 1 & 127u);
	step.glide = word >> 8 & 1u;
	step.velocity = float(word >> 9 & 255u) / 255.0f;
	step.steps = float(word >> 17 & 511u) / 16.0f;
	return step;
}

}

snurra_bass_follower::snurra_bass_follower(uint32_t seed) : snurra_follower("other", true), m_composer(seed) {
	const snurra_bass_params made;
	m_tone.store(made.tone);
	m_bite.store(made.bite);
	m_glide.store(made.glide);
	m_sub.store(made.sub);
	m_level.store(made.level);
	start();
}

snurra_bass_follower::~snurra_bass_follower() {
	stop();
}

void snurra_bass_follower::set_params(const snurra_bass_params &asked) {
	{
		std::lock_guard<std::mutex> hold(lock());
		m_params = asked;
		asked_again();
	}
	m_tone.store(asked.tone, std::memory_order_relaxed);
	m_bite.store(asked.bite, std::memory_order_relaxed);
	m_glide.store(asked.glide, std::memory_order_relaxed);
	m_sub.store(asked.sub, std::memory_order_relaxed);
	m_level.store(asked.level, std::memory_order_relaxed);
	m_instrument.store(std::clamp(asked.voice, 0, SNURRA_BASS_INSTRUMENTS - 1), std::memory_order_relaxed);
	m_swing.store(asked.swing, std::memory_order_relaxed);
	wake();
}

snurra_bass_params snurra_bass_follower::params() const {
	std::lock_guard<std::mutex> hold(lock());
	return m_params;
}

void snurra_bass_follower::take_asked() {
	m_asked = m_params;
}

bool snurra_bass_follower::notes_of(int64_t bar, snurra_bass_bar &notes) const {
	std::array<uint32_t, 16> words;
	if (!words_of(bar, words)) return false;
	for (int s = 0; s < 16; ++s) notes[size_t(s)] = unpack(words[size_t(s)]);
	return true;
}

/* A beat's harmony from the "other" stem where there is one. */
void snurra_bass_follower::hear(int64_t index, const float *mix, int64_t frames, const float *stem, int64_t stem_frames, int rate) {
	snurra_bass_beat beat = frames > 0 ? snurra_bass_hear(mix, frames, rate) : snurra_bass_beat();
	if (frames > 0 && stem && stem_frames > 0) {
		const snurra_bass_beat chords = snurra_bass_hear(stem, stem_frames, rate);
		if (std::any_of(chords.chroma.begin(), chords.chroma.end(), [](float v) { return v > 0; })) beat.chroma = chords.chroma;
	}
	m_heard[index] = beat;
	heard_notes(index, beat.chroma);
}

std::array<uint32_t, 16> snurra_bass_follower::compose(int64_t bar, const lead_t &lead) {
	snurra_bass_beat beats[4];
	for (int b = 0; b < 4; ++b) {
		auto known = m_heard.find(4 * bar + b);
		if (known != m_heard.end()) beats[b] = known->second;
		/* The track's bass as far as its stem is up. */
		beats[b].bass *= std::clamp(lead.stem_level(QStringLiteral("bass")), 0.0f, 1.0f);
	}
	const snurra_bass_bar notes = m_composer.compose(beats, key_at(bar, lead), m_asked, bar);
	std::array<uint32_t, 16> words{};
	for (int s = 0; s < 16; ++s) words[size_t(s)] = pack(notes[size_t(s)]);
	return words;
}

/* The root a beat is on, where the bass puts it. */
int snurra_bass_follower::root_at(int64_t beat, const lead_t &lead) const {
	std::array<float, 12> whole{};
	for (int64_t b = 4 * (beat >= 0 ? beat / 4 : 0); b < 4 * (beat >= 0 ? beat / 4 : 0) + 4; ++b)
		if (const auto known = m_heard.find(b); known != m_heard.end())
			for (size_t pc = 0; pc < 12; ++pc) whole[pc] += known->second.chroma[pc];
	const auto known = m_heard.find(beat);
	const int pc = snurra_bass_chord_of(known != m_heard.end() ? known->second.chroma : std::array<float, 12>{}, key_at(beat >= 0 ? beat / 4 : -1, lead), m_asked.follow, whole).root;
	const int lowest = std::clamp(m_asked.lowest, 28, 45);
	return lowest + ((pc - lowest % 12) % 12 + 12) % 12;
}

void snurra_bass_follower::fill_in(int64_t number, const lead_t &lead, const snurra_fill &fill, const std::array<uint32_t, 16> *next,
                                   std::array<uint32_t, 16> &words) {
	snurra_bass_bar bar;
	for (size_t s = 0; s < 16; ++s) bar[s] = unpack(words[s]);
	const int root = root_at(4 * number + fill.from / 4, lead);
	/* Into the next bar's chord once that is heard; till then, home to
	 * this bar's own. */
	snurra_fill_bass(bar, fill, root, root_at(next ? 4 * (number + 1) : 4 * number, lead));
	for (size_t s = 0; s < 16; ++s) words[s] = pack(bar[s]);
}

void snurra_bass_follower::land(int64_t number, const lead_t &lead, std::array<uint32_t, 16> &words) {
	snurra_bass_bar bar;
	for (size_t s = 0; s < 16; ++s) bar[s] = unpack(words[s]);
	snurra_land_bass(bar, root_at(4 * number, lead));
	for (size_t s = 0; s < 16; ++s) words[s] = pack(bar[s]);
}

void snurra_bass_follower::arrange(snurra_playing playing, std::array<uint32_t, 16> &words) {
	snurra_bass_bar bar;
	for (size_t s = 0; s < 16; ++s) bar[s] = unpack(words[s]);
	snurra_arrange_bass(bar, playing);
	for (size_t s = 0; s < 16; ++s) words[s] = pack(bar[s]);
}

void snurra_bass_follower::begin_step(int64_t step, uint32_t word, int rate, int transpose) {
	m_pending = 0;
	const snurra_bass_step got = unpack(word);
	if (!got.on) return;
	/* Swung: an off sixteenth's note a third of a sixteenth late at the
	 * most, as the drums' (drum_follower.cpp). */
	const float swing = std::clamp(m_swing.load(std::memory_order_relaxed), 0.0f, 1.0f);
	if ((step & 1) && swing > 0) {
		m_pending = word;
		m_pending_transpose = transpose;
		m_due = double(step) + swing / 3.0;
		return;
	}
	m_voice.note_on(got.pitch + transpose, got.velocity, got.glide, rate);
	m_note_end = double(step) + got.steps;
}

double snurra_bass_follower::lasts(uint32_t word) const { return double(unpack(word).steps); }

double snurra_bass_follower::act(double at, int rate) {
	if (m_voice.held() && at >= m_note_end) m_voice.note_off();
	if (m_pending && at >= m_due) {
		const snurra_bass_step got = unpack(m_pending);
		m_pending = 0;
		m_voice.note_on(got.pitch + m_pending_transpose, got.velocity, got.glide, rate);
		m_note_end = m_due + got.steps;
	}
	double next = m_voice.held() && m_note_end > at ? m_note_end : NEVER;
	if (m_pending) next = std::min(next, m_due);
	return next;
}

void snurra_bass_follower::sound(float *out, int frames, int rate) {
	snurra_bass_params sound;
	sound.tone = m_tone.load(std::memory_order_relaxed);
	sound.bite = m_bite.load(std::memory_order_relaxed);
	sound.glide = m_glide.load(std::memory_order_relaxed);
	sound.sub = m_sub.load(std::memory_order_relaxed);
	sound.level = m_level.load(std::memory_order_relaxed);
	sound.voice = m_instrument.load(std::memory_order_relaxed);
	m_voice.render_add(out, frames, rate, sound);
}
