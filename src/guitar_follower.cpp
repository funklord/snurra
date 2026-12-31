#include "snurra/guitar_follower.h"
#include "snurra/arrange.h"
#include "snurra/fill.h"

#include <algorithm>
#include <cmath>
#include <numeric>

#include "snurra/chord_follower.h"

/* ---- a stroke's notes ---------------------------------------------------- */

std::vector<int> snurra_guitar_step::notes() const {
	std::vector<int> got;
	if (!on || !mask) return got;
	/* Each class's first at or above the note before, from the bottom's
	 * own class round the octave: a close voicing, as a small chord high
	 * on the neck is fingered. Four at most -- the strings a hand covers. */
	const int first = ((bottom % 12) + 12) % 12;
	for (int i = 0; i < 12 && got.size() < 4; ++i)
		if (mask & (1u << ((first + i) % 12))) got.push_back(bottom + i);
	return got;
}

/* ---- the composer -------------------------------------------------------- */

namespace {
/* Where in a bar a stroke is wanted: the beats, the off-beat eighths,
 * the sixteenths -- the hand's own weight as it goes down and up. */
constexpr float METRIC[16] = { 1.0f, 0.4f, 0.6f, 0.4f, 0.8f, 0.4f, 0.6f, 0.4f, 0.9f, 0.4f, 0.6f, 0.4f, 0.8f, 0.4f, 0.6f, 0.4f };

/* A chord's pitch classes as `colour` asks, as the chord follower's: a
 * triad, then a seventh, then a ninth. */
uint16_t mask_of(const snurra_bass_chord &chord, float colour, const std::array<float, 12> &heard) {
	const int root = chord.root;
	uint16_t mask = uint16_t(1u << root | 1u << ((root + (chord.minor ? 3 : 4)) % 12) | 1u << ((root + 7) % 12));
	if (colour > 1.0f / 3) {
		const bool flat = chord.minor || heard[size_t((root + 10) % 12)] > heard[size_t((root + 11) % 12)];
		mask |= uint16_t(1u << ((root + (flat ? 10 : 11)) % 12));
	}
	if (colour > 2.0f / 3) mask |= uint16_t(1u << ((root + 2) % 12));
	return mask;
}

int movement(const std::vector<int> &from, const std::vector<int> &to) {
	auto one_way = [](const std::vector<int> &a, const std::vector<int> &b) {
		int sum = 0;
		for (int n : a) {
			int nearest = 1000;
			for (int m : b) nearest = std::min(nearest, std::abs(n - m));
			sum += nearest;
		}
		return sum;
	};
	return one_way(from, to) + one_way(to, from);
}

/* The accented sixteenths, as push puts them: between the beats, even,
 * or on them. */
bool accented(int s, float push) {
	if (push < -0.2f) return s % 4 == 2;
	if (push > 0.2f) return s % 4 == 0;
	return s % 2 == 0;
}
}

namespace {
/* The patterns, each a line of sixteen leanings: X sure, x likely, o
 * possible, . rare, - hardly. Busy takes in X alone at none, X and x
 * at a busyness of 0.4, all but - from 0.8 (the default). */
constexpr const char *PATTERNS[SNURRA_GUITAR_PATTERNS] = {
	nullptr,
	"--X--.X---X--.X-",   /* skank */
	"X-o-X-x-o-x-X-x-",   /* strum */
	"X.x.X.x.X.x.X.x.",   /* power */
	"X.o.o.X.o.X.o.o.",   /* funk */
	"X.x.X.x.X.x.X.x.",   /* arpeggio */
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

float snurra_guitar_leaning(int pattern, int step) {
	if (pattern <= SNURRA_GUITAR_OWN || pattern >= SNURRA_GUITAR_PATTERNS || step < 0 || step > 15) return 0;
	return leaning(PATTERNS[pattern][step]);
}

void snurra_guitar_composer::make_pattern(const snurra_bass_beat beats[4], const snurra_guitar_params &asked) {
	std::uniform_real_distribution<float> noise(0.9f, 1.1f), die(0.0f, 1.0f);
	const float push = std::clamp(asked.push, -1.0f, 1.0f);
	std::array<float, 16> want{};
	for (int s = 0; s < 16; ++s) {
		float w = METRIC[s];
		if (push < 0 && s % 4 == 2) w *= 1 - 2 * push;
		if (push < 0 && s % 4 == 0) w *= std::max(0.05f, 1 + push);
		if (push > 0 && s % 4 == 0) w *= 1 + 2 * push;
		(void)beats;
		want[size_t(s)] = w * noise(m_random);
		m_dice[size_t(s)] = die(m_random);
	}
	const int strokes = 1 + int(std::lround(std::clamp(asked.density, 0.0f, 1.0f) * 15));
	std::array<int, 16> order{};
	for (int s = 0; s < 16; ++s) order[size_t(s)] = s;
	std::stable_sort(order.begin(), order.end(), [&want](int a, int b) { return want[size_t(a)] > want[size_t(b)]; });
	m_on.fill(false);
	for (int i = 0; i < strokes; ++i) m_on[size_t(order[size_t(i)])] = true;
	m_density = asked.density;
	m_push = asked.push;
}

snurra_guitar_bar snurra_guitar_composer::compose(const snurra_bass_beat beats[4], const std::array<float, 4> &harmony, int key,
                                                  const snurra_guitar_params &asked, int64_t bar_number) {
	std::array<float, 12> whole{};
	for (int b = 0; b < 4; ++b)
		for (int pc = 0; pc < 12; ++pc) whole[size_t(pc)] += beats[b].chroma[size_t(pc)];
	for (int b = 0; b < 4; ++b) m_chords[size_t(b)] = snurra_bass_chord_of(beats[b].chroma, key, asked.follow, whole);
	const float memory = std::clamp(asked.memory, 0.0f, 1.0f);
	if (m_density < 0 || std::abs(asked.density - m_density) > 0.04f || std::abs(asked.push - m_push) > 0.1f ||
	    snurra_riff_renewed(m_random, bar_number, 1, memory, (1 - memory) * (1 - memory)))
		make_pattern(beats, asked);
	const int pattern = asked.pattern > SNURRA_GUITAR_OWN && asked.pattern < SNURRA_GUITAR_PATTERNS ? asked.pattern : int(SNURRA_GUITAR_OWN);
	std::array<bool, 16> on = m_on;
	if (pattern == SNURRA_GUITAR_OWN) {
		/* A chord that moves is sounded where it comes. */
		for (int b = 1; b < 4; ++b) {
			const bool moved = m_chords[size_t(b)].root != m_chords[size_t(b - 1)].root || m_chords[size_t(b)].minor != m_chords[size_t(b - 1)].minor;
			if (moved) on[size_t(4 * b)] = true;
		}
	} else {
		/* The pattern's places to the busyness's mark, its sure ones
		 * always, the others nudged by the pattern's draws as far as
		 * memory lets go. */
		const float mark = std::max(0.1f, 0.85f - 0.9f * std::clamp(asked.density, 0.0f, 1.0f));
		for (int s = 0; s < 16; ++s) {
			const float lean = snurra_guitar_leaning(pattern, s);
			on[size_t(s)] = lean >= 1 || lean + 0.3f * (m_dice[size_t((s + 7) % 16)] - 0.5f) * (1 - memory) >= mark;
		}
	}
	const float space = std::clamp(asked.space, 0.0f, 1.0f);
	for (int s = 0; s < 16; ++s)
		if (on[size_t(s)] && space * std::clamp(harmony[size_t(s / 4)], 0.0f, 1.0f) > 0.5f) on[size_t(s)] = false;

	const float colour = std::clamp(asked.colour, 0.0f, 1.0f), mute = std::clamp(asked.mute, 0.0f, 1.0f);
	const float push = std::clamp(asked.push, -1.0f, 1.0f);
	const bool picked = asked.pick >= 0.5f || pattern == SNURRA_GUITAR_ARPEGGIO;
	/* Power chords sit at the bottom of the neck, whatever the position. */
	const int low = pattern == SNURRA_GUITAR_POWER ? 40 + int(std::lround(std::clamp(asked.position, 0.0f, 1.0f) * 7))
	                                               : 52 + int(std::lround(std::clamp(asked.position, 0.0f, 1.0f) * 14));
	snurra_guitar_bar bar;
	int picks = 0;
	for (int s = 0; s < 16; ++s) {
		if (!on[size_t(s)]) continue;
		const snurra_bass_chord &chord = m_chords[size_t(s / 4)];
		snurra_guitar_step step;
		step.on = true;
		step.up = s % 2 == 1;
		step.mask = mask_of(chord, colour, whole);
		/* Eighths strummed: down on the beat's half, up between; power
		 * chords all down, the root and fifth alone. */
		if (pattern == SNURRA_GUITAR_SKANK || pattern == SNURRA_GUITAR_STRUM || pattern == SNURRA_GUITAR_ARPEGGIO) step.up = s % 4 == 2;
		if (pattern == SNURRA_GUITAR_POWER) {
			step.up = false;
			step.mask = uint16_t(1u << chord.root | 1u << ((chord.root + 7) % 12));
		}
		/* Voiced nearest the voicing before, its bottom near `low`. */
		int best = low;
		double least = 1e9;
		for (int bottom = low - 5; bottom <= low + 6; ++bottom) {
			if (!(step.mask & (1u << (((bottom % 12) + 12) % 12)))) continue;
			step.bottom = bottom;
			const double cost = (m_last.empty() ? 0.0 : movement(m_last, step.notes())) + 0.5 * std::abs(bottom - low);
			if (cost < least) {
				least = cost;
				best = bottom;
			}
		}
		step.bottom = best;
		m_last = step.notes();
		/* The scratch: strokes off the accents muted, as far as asked --
		 * by the pattern's own draws, so memory keeps them; a chord's
		 * first stroke where it moves always rings. */
		const bool accent = accented(s, push);
		const bool fresh = s == 0 || (s % 4 == 0 && !(chord.root == m_chords[size_t(s / 4 - 1)].root && chord.minor == m_chords[size_t(s / 4 - 1)].minor));
		step.dead = !accent && !fresh && m_dice[size_t(s)] < mute;
		step.velocity = step.dead ? 0.5f : accent ? 1.0f : 0.75f;
		if (pattern != SNURRA_GUITAR_OWN) {
			/* A pattern's sure and likely strokes ring -- the funk's sure
			 * ones alone -- the rest scratched as far as mute asks. */
			const float lean = snurra_guitar_leaning(pattern, s);
			step.dead = lean < (pattern == SNURRA_GUITAR_FUNK ? 1.0f : 0.7f) && m_dice[size_t(s)] < mute;
			step.velocity = step.dead ? 0.5f : lean >= 1 ? 1.0f : 0.8f;
		}
		/* Picked: a note a stroke, up the chord and down again. */
		if (picked && !step.dead) {
			const int count = int(m_last.size());
			const int round = std::max(1, 2 * count - 2);
			const int at = picks++ % round;
			step.string = at < count ? at : round - at;
		}
		bar[size_t(s)] = step;
	}
	/* How long each ringing stroke rings: its share of the gap to the next
	 * stroke, which a funk hand mutes it for. */
	const float length = std::clamp(asked.length, 0.0f, 1.0f);
	for (int s = 0; s < 16; ++s) {
		if (!bar[size_t(s)].on) continue;
		int next = s + 1;
		while (next < 16 && !bar[size_t(next)].on) ++next;
		const int gap = next - s;
		bar[size_t(s)].steps = bar[size_t(s)].dead ? 0.25f : std::max(0.25f, float(gap) * std::max(0.1f, length));
		/* A note picked rings on under the ones after it, the longer the
		 * further: an arpeggio is a chord, and not a line. */
		if (bar[size_t(s)].string >= 0) bar[size_t(s)].steps = float(gap) * (1 + 3 * length);
		/* A skank's chop and a palm-muted power chord are short. */
		if (pattern == SNURRA_GUITAR_SKANK || pattern == SNURRA_GUITAR_POWER) bar[size_t(s)].steps = std::min(bar[size_t(s)].steps, 0.75f);
	}
	return bar;
}

/* ---- the voice ----------------------------------------------------------- */

namespace {
constexpr double TAU = 6.283185307179586;
double midi_hz(double note) { return 440.0 * std::pow(2.0, (note - 69.0) / 12.0); }
/* How much of the next sample a string's low pass takes, round its loop. */
float blend_of(float bright) { return 0.5f - 0.15f * (1 - bright); }
}

snurra_guitar_voice::snurra_guitar_voice() {
	for (int i = 0; i < STRINGS; ++i) m_strings[size_t(i)].pan = -0.4f + 0.8f * float(i) / (STRINGS - 1);
}

void snurra_guitar_voice::excite(string_t &one, float velocity, bool dead, float bright, float attack) {
	const auto white = [this] {
		m_noise = m_noise * 1664525u + 1013904223u;
		return float(int32_t(m_noise)) / 2147483648.0f;
	};
	const float keep = 1 - (0.2f + 0.75f * bright);
	if (dead) {
		/* A scratch: noise, low passed by tone, a pick's edge over it. */
		float smooth = 0;
		for (int i = 0; i < one.length; ++i) {
			const float drawn = white();
			smooth = keep * smooth + (1 - keep) * drawn;
			one.line[size_t(i)] = 0.6f * velocity * (attack * drawn * 0.5f + (1 - attack * 0.5f) * smooth);
		}
	} else {
		/* A string drawn aside a sixth of the way along and let go, as its
		 * pickup hears it: a pulse that wide, whose harmonics fall off as a
		 * string's do and are the same at each pluck but for the hand,
		 * which is never at quite the same place. Of noise alone each
		 * pluck of a note had a sound of its own, some with next to
		 * nothing of the note itself. Then a pick's edge over it. */
		const float place = 0.17f + 0.02f * white();
		const int until = std::max(1, int(place * float(one.length)));
		float smooth = 0, power = 0;
		for (int round = 0; round < 2; ++round)   /* once for where the low pass stands as it comes round */
			for (int i = 0; i < one.length; ++i) {
				smooth = keep * smooth + (1 - keep) * (i < until ? 1 - place : -place);
				if (round > 0) one.line[size_t(i)] = smooth;
			}
		for (int i = 0; i < one.length; ++i) power += one.line[size_t(i)] * one.line[size_t(i)];
		const float loud = velocity * 0.35f / std::sqrt(power / float(one.length) + 1e-9f);
		for (int i = 0; i < one.length; ++i) one.line[size_t(i)] = loud * one.line[size_t(i)] + 0.2f * velocity * attack * white();
	}
	/* No string stands to one side of where it swings: what the pluck has
	 * of that would run round as long as the note does. What the loop holds
	 * is its line and what its low pass and its all pass have in hand. */
	one.at = 0;
	one.passed = one.given = one.line[size_t(one.length - 1)];
	const float held = std::accumulate(one.line.begin(), one.line.begin() + one.length, 0.0f) - blend_of(bright) * one.line[0] +
	                   (one.given - one.pass * one.passed) / (1 + one.pass);
	const float aside = held / one.period;
	for (int i = 0; i < one.length; ++i) one.line[size_t(i)] -= aside;
	one.passed -= aside;
	one.given -= aside;
	one.dead = dead;
	one.level = velocity;
}

void snurra_guitar_voice::stroke(const int *notes, int count, bool up, bool dead, float velocity, int rate, int only) {
	if (rate <= 0 || count <= 0) return;
	if (only >= count) only = -1;
	/* An upstroke catches the top strings: three at most. */
	const int from = up && only < 0 ? std::max(0, count - 3) : 0;
	const int strung = std::min(STRINGS, count - from);
	/* The strum: a string every 6 ms, low to high down, high to low up. */
	const int apart = int(0.006 * rate);
	for (int i = 0; i < strung; ++i) {
		string_t &one = m_strings[size_t(i)];
		const float period = std::clamp(float(rate / midi_hz(notes[from + i])), 3.0f, float(LONGEST - 2));
		if (only >= 0 && i != only) {
			/* Not picked: rings on, unless it is a note of the chord before. */
			if (std::abs(one.period - period) > 0.001f * period) one.loss = 0.9f;
			continue;
		}
		one.period = period;
		one.wait = only >= 0 ? 0 : (up ? strung - 1 - i : i) * apart;
		one.pluck = velocity;
		one.dead = dead;
	}
	/* The strings not in this chord let go. */
	for (int i = strung; i < STRINGS; ++i) m_strings[size_t(i)].loss = 0.9f;
	m_held = !dead;
	m_wah_env = 1;
}

void snurra_guitar_voice::release() {
	m_held = false;
	for (string_t &one : m_strings) one.loss = 0.9f;
}

bool snurra_guitar_voice::sounding() const {
	return std::any_of(m_strings.begin(), m_strings.end(), [](const string_t &one) { return one.wait >= 0 || one.level > 1e-4f; });
}

void snurra_guitar_voice::render_add(float *out, int frames, int rate, const snurra_guitar_params &sound) {
	if (rate <= 0 || !sounding()) return;
	const float bright = std::clamp(sound.tone, 0.0f, 1.0f), attack = std::clamp(sound.attack, 0.0f, 1.0f);
	const float wah = std::clamp(sound.wah, 0.0f, 1.0f), level = std::clamp(sound.level, 0.0f, 1.0f) * 0.6f;
	/* How much of a pass a ringing string keeps: some seconds of ring at
	 * the top of the neck; a muted one gone in a few periods. */
	const float ring = 0.9965f + 0.002f * bright;
	const float env_fall = std::exp(-1.0f / (0.12f * float(rate)));
	const float blend = blend_of(bright);
	for (int i = 0; i < frames; ++i) {
		float left = 0, right = 0, mono = 0;
		for (string_t &one : m_strings) {
			if (one.wait > 0) {
				--one.wait;
			} else if (one.wait == 0) {
				one.wait = -1;
				/* The low pass takes `blend` of a sample off the way round,
				 * and the rest of the period past whole samples is an all
				 * pass's: by whole samples alone the strings were up to 18
				 * cents out, each its own way, the higher the more. */
				one.length = int(one.period + blend - 0.1f);
				const float rest = one.period + blend - float(one.length);
				one.pass = (1 - rest) / (1 + rest);
				excite(one, one.pluck, one.dead, bright, attack);
				one.loss = one.dead ? 0.55f : ring;
			}
			if (one.length < 2 || one.level <= 1e-4f) continue;
			const int next = (one.at + 1) % one.length;
			const float y = one.line[size_t(one.at)];
			/* The low pass round the loop: brightness by how much of the
			 * next sample is taken. */
			const float low = (1 - blend) * y + blend * one.line[size_t(next)];
			one.passed = one.pass * (low - one.passed) + one.given;
			one.given = low;
			one.line[size_t(one.at)] = one.loss * one.passed;
			one.at = next;
			one.level = one.level * 0.9999f + 0.0001f * std::abs(y) * 20;
			left += y * (0.5f - 0.5f * one.pan);
			right += y * (0.5f + 0.5f * one.pan);
			mono += y;
		}
		/* The wah: a band pass swept up by each stroke, falling back. */
		m_wah_env *= env_fall;
		const float centre = 350.0f + 2200.0f * m_wah_env;
		const float f = 2 * std::sin(float(TAU / 2) * std::min(centre, float(rate) / 6) / float(rate));
		m_low += f * m_band;
		const float high = mono - m_low - 0.5f * m_band;
		m_band += f * high;
		const float swept = 1.5f * m_band;
		out[2 * i] += std::tanh(level * ((1 - wah) * left + wah * swept * 0.5f));
		out[2 * i + 1] += std::tanh(level * ((1 - wah) * right + wah * swept * 0.5f));
	}
}

/* ---- the live follower --------------------------------------------------- */

namespace {
/* A sixteenth in a word: sounding; the bottom note less 36 (six bits);
 * the pitch classes; up; dead; the string picked (7 all); the velocity in
 * four steps; the length in quarter sixteenths. */
uint32_t pack(const snurra_guitar_step &step) {
	if (!step.on) return 0;
	const uint32_t bottom = uint32_t(std::clamp(step.bottom - 36, 0, 63));
	const uint32_t string = step.string < 0 ? 7u : uint32_t(std::clamp(step.string, 0, 6));
	const uint32_t velocity = uint32_t(std::clamp(int(std::lround((step.velocity - 0.25f) / 0.25f)), 0, 3));
	const uint32_t steps = uint32_t(std::clamp<long>(std::lround(step.steps * 4), 1, 63));
	return 1u | bottom << 1 | uint32_t(step.mask & 0xfff) << 7 | (step.up ? 1u : 0u) << 19 | (step.dead ? 1u : 0u) << 20 | string << 21 |
	       velocity << 24 | steps << 26;
}

snurra_guitar_step unpack(uint32_t word) {
	snurra_guitar_step step;
	step.on = word & 1u;
	step.bottom = int(word >> 1 & 63u) + 36;
	step.mask = uint16_t(word >> 7 & 0xfffu);
	step.up = word >> 19 & 1u;
	step.dead = word >> 20 & 1u;
	const int string = int(word >> 21 & 7u);
	step.string = string == 7 ? -1 : string;
	step.velocity = 0.25f + 0.25f * float(word >> 24 & 3u);
	step.steps = float(word >> 26 & 63u) / 4.0f;
	return step;
}
}

snurra_guitar_follower::snurra_guitar_follower(uint32_t seed) : snurra_follower("other", true), m_composer(seed) {
	const snurra_guitar_params made;
	m_tone.store(made.tone);
	m_wah.store(made.wah);
	m_attack.store(made.attack);
	m_level.store(made.level);
	m_swing.store(made.swing);
	start();
}

snurra_guitar_follower::~snurra_guitar_follower() {
	stop();
}

void snurra_guitar_follower::set_params(const snurra_guitar_params &asked) {
	{
		std::lock_guard<std::mutex> hold(lock());
		m_params = asked;
		asked_again();
	}
	m_tone.store(asked.tone, std::memory_order_relaxed);
	m_wah.store(asked.wah, std::memory_order_relaxed);
	m_attack.store(asked.attack, std::memory_order_relaxed);
	m_level.store(asked.level, std::memory_order_relaxed);
	m_swing.store(asked.swing, std::memory_order_relaxed);
	wake();
}

snurra_guitar_params snurra_guitar_follower::params() const {
	std::lock_guard<std::mutex> hold(lock());
	return m_params;
}

void snurra_guitar_follower::take_asked() {
	m_asked = m_params;
}

bool snurra_guitar_follower::strokes_of(int64_t bar, snurra_guitar_bar &strokes) const {
	std::array<uint32_t, 16> words;
	if (!words_of(bar, words)) return false;
	for (int s = 0; s < 16; ++s) strokes[size_t(s)] = unpack(words[size_t(s)]);
	return true;
}

/* A beat's harmony and its level, from the "other" stem where there is
 * one, as the chord follower hears. */
void snurra_guitar_follower::hear(int64_t index, const float *mix, int64_t frames, const float *stem, int64_t stem_frames, int rate) {
	heard_t one;
	if (frames > 0) {
		one.beat = snurra_bass_hear(mix, frames, rate);
		one.level = snurra_chord_level(mix, frames);
	}
	if (frames > 0 && stem && stem_frames > 0) {
		const snurra_bass_beat chords = snurra_bass_hear(stem, stem_frames, rate);
		if (std::any_of(chords.chroma.begin(), chords.chroma.end(), [](float v) { return v > 0; })) one.beat.chroma = chords.chroma;
		one.level = snurra_chord_level(stem, stem_frames);
	}
	m_heard[index] = one;
	heard_notes(index, one.beat.chroma);
}

std::array<uint32_t, 16> snurra_guitar_follower::compose(int64_t bar, const lead_t &lead) {
	snurra_bass_beat beats[4];
	std::array<float, 4> levels{};
	for (int b = 0; b < 4; ++b) {
		auto known = m_heard.find(4 * bar + b);
		if (known == m_heard.end()) continue;
		beats[b] = known->second.beat;
		levels[size_t(b)] = known->second.level;
	}
	m_loudest *= 0.966f;
	for (float l : levels) m_loudest = std::max(m_loudest, l);
	const float up = std::clamp(lead.stem_level(QStringLiteral("other")), 0.0f, 1.0f);
	std::array<float, 4> harmony{};
	for (int b = 0; b < 4; ++b) harmony[size_t(b)] = m_loudest > 1e-4f ? levels[size_t(b)] / m_loudest * up : 0.0f;
	const snurra_guitar_bar strokes = m_composer.compose(beats, harmony, key_at(bar, lead), m_asked, bar);
	std::array<uint32_t, 16> words{};
	for (int s = 0; s < 16; ++s) words[size_t(s)] = pack(strokes[size_t(s)]);
	return words;
}

void snurra_guitar_follower::play(uint32_t word, int rate, int transpose, double at) {
	const snurra_guitar_step got = unpack(word);
	std::vector<int> notes = got.notes();
	int moved[6];
	int count = 0;
	for (int n : notes)
		if (count < 6) moved[count++] = n + transpose;
	m_voice.stroke(moved, count, got.up, got.dead, got.velocity, rate, got.string);
	m_ring_end = at + got.steps;
}

void snurra_guitar_follower::fill_in(int64_t, const lead_t &, const snurra_fill &fill, const std::array<uint32_t, 16> *, std::array<uint32_t, 16> &words) {
	snurra_guitar_bar bar;
	for (size_t s = 0; s < 16; ++s) bar[s] = unpack(words[s]);
	snurra_fill_guitar(bar, fill);
	for (size_t s = 0; s < 16; ++s) words[s] = pack(bar[s]);
}

void snurra_guitar_follower::land(int64_t, const lead_t &, std::array<uint32_t, 16> &words) {
	snurra_guitar_bar bar;
	for (size_t s = 0; s < 16; ++s) bar[s] = unpack(words[s]);
	snurra_land_guitar(bar);
	for (size_t s = 0; s < 16; ++s) words[s] = pack(bar[s]);
}

void snurra_guitar_follower::arrange(snurra_playing playing, std::array<uint32_t, 16> &words) {
	snurra_guitar_bar bar;
	for (size_t s = 0; s < 16; ++s) bar[s] = unpack(words[s]);
	snurra_arrange_guitar(bar, playing);
	for (size_t s = 0; s < 16; ++s) words[s] = pack(bar[s]);
}

void snurra_guitar_follower::begin_step(int64_t step, uint32_t word, int rate, int transpose) {
	m_pending = 0;
	if (!(word & 1u)) return;
	/* Swung: an off sixteenth's stroke a third of a sixteenth late at the
	 * most, as the drums' and the bass's. */
	const float swing = std::clamp(m_swing.load(std::memory_order_relaxed), 0.0f, 1.0f);
	if ((step & 1) && swing > 0) {
		m_pending = word;
		m_pending_transpose = transpose;
		m_due = double(step) + swing / 3.0;
		return;
	}
	play(word, rate, transpose, double(step));
}

double snurra_guitar_follower::act(double at, int rate) {
	if (at >= m_ring_end) m_voice.release();
	if (m_pending && at >= m_due) {
		const uint32_t word = m_pending;
		m_pending = 0;
		play(word, rate, m_pending_transpose, m_due);
	}
	double next = m_ring_end > at ? m_ring_end : NEVER;
	if (m_pending) next = std::min(next, m_due);
	return next;
}

void snurra_guitar_follower::sound(float *out, int frames, int rate) {
	snurra_guitar_params sound;
	sound.tone = m_tone.load(std::memory_order_relaxed);
	sound.wah = m_wah.load(std::memory_order_relaxed);
	sound.attack = m_attack.load(std::memory_order_relaxed);
	sound.level = m_level.load(std::memory_order_relaxed);
	m_voice.render_add(out, frames, rate, sound);
}
