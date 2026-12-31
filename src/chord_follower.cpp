#include "snurra/chord_follower.h"
#include "snurra/arrange.h"
#include "snurra/fill.h"

#include <algorithm>
#include <cmath>

/* ---- hearing (chord_follower.h) ----------------------------------------- */

float snurra_chord_level(const float *stereo, int64_t frames) {
	if (!stereo || frames <= 0) return 0;
	double all = 0;
	for (int64_t i = 0; i < frames; ++i) {
		const double mono = 0.5 * (double(stereo[2 * i]) + stereo[2 * i + 1]);
		all += mono * mono;
	}
	return float(std::sqrt(all / double(frames)));
}

/* ---- a chord's notes ----------------------------------------------------- */

std::vector<int> snurra_chord_step::notes() const {
	std::vector<int> got;
	if (!on || !mask) return got;
	/* Each class's first at or above the note before, from the bottom's
	 * own class round the octave. */
	const int first = ((bottom % 12) + 12) % 12;
	for (int i = 0; i < 12; ++i)
		if (mask & (1u << ((first + i) % 12))) got.push_back(bottom + i);
	/* Open: every other note above the lowest an octave up. */
	if (open) {
		for (size_t i = 1; i < got.size(); i += 2) got[i] += 12;
		std::sort(got.begin(), got.end());
	}
	if (got.size() > 6) got.resize(6);
	return got;
}

/* ---- the composer -------------------------------------------------------- */

namespace {
/* Where in a bar a chord is wanted, before anything is heard: the bar's
 * first beat most, the beats, the eighths' off-beats, the sixteenths. */
constexpr float METRIC[16] = { 1.0f, 0.3f, 0.5f, 0.3f, 0.8f, 0.3f, 0.5f, 0.3f, 0.9f, 0.3f, 0.5f, 0.3f, 0.8f, 0.3f, 0.5f, 0.3f };

/* A chord's pitch classes as `colour` asks: a triad, then its seventh
 * (minor's flat; major's flat where the music heard has it more than the
 * major seventh), then its ninth. */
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

/* How far one voicing is from another: each note's way to the nearest of
 * the other's, both ways. */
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
}

namespace {
/* The patterns, each a line of sixteen leanings: X sure, x likely, o
 * possible, . rare, - hardly. Busy takes in X alone at none, X and x at
 * the default, all but - at its most. The pads have a rule instead. */
constexpr const char *PATTERNS[SNURRA_CHORD_PATTERNS] = {
	nullptr,
	"--X--.X---X--.X-",   /* stabs */
	"--.-X-x---.-X-x-",   /* skank */
	nullptr,              /* pads */
	"X-----X-o-----x-",   /* comping */
	"X.x.X.x.X.x.X.x.",   /* arpeggio */
	"x-X-x-X-x-X-x-X-",   /* pump */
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

float snurra_chord_leaning(int pattern, int step) {
	if (pattern <= SNURRA_CHORD_OWN || pattern >= SNURRA_CHORD_PATTERNS || !PATTERNS[pattern] || step < 0 || step > 15) return 0;
	return leaning(PATTERNS[pattern][step]);
}

void snurra_chord_composer::make_rhythm(const snurra_bass_beat beats[4], const snurra_chord_params &asked) {
	std::uniform_real_distribution<float> noise(0.92f, 1.08f);
	std::array<float, 16> want{};
	const float push = std::clamp(asked.push, -1.0f, 1.0f);
	for (int s = 0; s < 16; ++s) {
		const snurra_bass_beat &beat = beats[s / 4];
		const float kick = beat.heard ? beat.low[size_t(s % 4)] : (s % 4 == 0 ? 1.0f : 0.0f);
		float w = METRIC[s];
		if (push > 0) w *= 1 + 2 * push * kick;
		if (push < 0) {
			w *= std::max(0.03f, 1 + push * kick);
			if (s % 4 == 2) w *= 1 - 1.5f * push;
		}
		want[size_t(s)] = w * noise(m_random);
	}
	const int chords = 1 + int(std::lround(std::clamp(asked.density, 0.0f, 1.0f) * 15));
	std::array<int, 16> order{};
	for (int s = 0; s < 16; ++s) order[size_t(s)] = s;
	std::stable_sort(order.begin(), order.end(), [&want](int a, int b) { return want[size_t(a)] > want[size_t(b)]; });
	m_on.fill(false);
	for (int i = 0; i < chords; ++i) m_on[size_t(order[size_t(i)])] = true;
	m_density = asked.density;
	m_push = asked.push;
}

snurra_chord_bar snurra_chord_composer::compose(const snurra_bass_beat beats[4], const std::array<float, 4> &harmony, int key,
                                                const snurra_chord_params &asked, int64_t bar_number) {
	std::array<float, 12> whole{};
	for (int b = 0; b < 4; ++b)
		for (int pc = 0; pc < 12; ++pc) whole[size_t(pc)] += beats[b].chroma[size_t(pc)];
	for (int b = 0; b < 4; ++b) m_chords[size_t(b)] = snurra_bass_chord_of(beats[b].chroma, key, asked.follow, whole);
	/* The rhythm: renewed when what makes it has moved, or as memory lets
	 * go; otherwise kept. */
	const float memory = std::clamp(asked.memory, 0.0f, 1.0f);
	std::uniform_real_distribution<float> chance(0.0f, 1.0f);
	const int pattern = asked.pattern > SNURRA_CHORD_OWN && asked.pattern < SNURRA_CHORD_PATTERNS ? asked.pattern : int(SNURRA_CHORD_OWN);
	const bool renew = m_density < 0 || std::abs(asked.density - m_density) > 0.04f || std::abs(asked.push - m_push) > 0.1f ||
	                   snurra_riff_renewed(m_random, bar_number, 1, memory, (1 - memory) * (1 - memory));
	if (renew) make_rhythm(beats, asked);
	if (pattern != SNURRA_CHORD_OWN && (renew || !m_diced)) {
		for (float &die : m_dice) die = chance(m_random);
		m_diced = true;
	}
	std::array<bool, 16> on = m_on;
	if (pattern == SNURRA_CHORD_OWN) {
		/* Each chord heard sounds: a beat whose chord is not the one
		 * before and that has no chord of its own in the rhythm is given
		 * one. */
		for (int b = 0; b < 4; ++b) {
			const bool moved = b == 0 || m_chords[size_t(b)].root != m_chords[size_t(b - 1)].root || m_chords[size_t(b)].minor != m_chords[size_t(b - 1)].minor;
			const bool has = on[size_t(4 * b)] || on[size_t(4 * b + 1)] || on[size_t(4 * b + 2)] || on[size_t(4 * b + 3)];
			if (moved && !has) on[size_t(4 * b)] = true;
		}
	} else if (pattern == SNURRA_CHORD_PADS) {
		/* Held: where the bar starts and each time the harmony moves. */
		on.fill(false);
		for (int b = 0; b < 4; ++b)
			on[size_t(4 * b)] = b == 0 || m_chords[size_t(b)].root != m_chords[size_t(b - 1)].root || m_chords[size_t(b)].minor != m_chords[size_t(b - 1)].minor;
	} else {
		/* The pattern's places to the busyness's mark, its sure ones
		 * always; the others nudged by its draws as far as memory lets
		 * go, so a bar may gain or lose one. */
		const float mark = std::max(0.1f, 0.85f - 0.9f * std::clamp(asked.density, 0.0f, 1.0f));
		for (int s = 0; s < 16; ++s) {
			const float lean = snurra_chord_leaning(pattern, s);
			on[size_t(s)] = lean >= 1 || lean + 0.3f * (m_dice[size_t(s)] - 0.5f) * (1 - memory) >= mark;
		}
	}
	/* Room for the track's own harmony: none where it is loud. */
	const float space = std::clamp(asked.space, 0.0f, 1.0f);
	for (int s = 0; s < 16; ++s)
		if (on[size_t(s)] && space * std::clamp(harmony[size_t(s / 4)], 0.0f, 1.0f) > 0.5f) on[size_t(s)] = false;

	/* Each chord voiced: from its root at smooth 0, nearest the voicing
	 * before at 1. */
	const float colour = std::clamp(asked.colour, 0.0f, 1.0f), smooth = std::clamp(asked.smooth, 0.0f, 1.0f);
	const float spread = std::clamp(asked.spread, 0.0f, 1.0f);
	const int lowest = std::clamp(asked.lowest, 48, 72);
	snurra_chord_bar bar;
	int picked = 0;
	for (int s = 0; s < 16; ++s) {
		if (!on[size_t(s)]) continue;
		const snurra_bass_chord &chord = m_chords[size_t(s / 4)];
		snurra_chord_step step;
		step.on = true;
		step.mask = mask_of(chord, colour, whole);
		step.open = spread >= 0.5f;
		const int root_bottom = lowest + ((chord.root - lowest % 12) % 12 + 12) % 12;
		int best = root_bottom;
		double least = 1e9;
		for (int bottom = lowest - 5; bottom <= lowest + 11; ++bottom) {
			if (!(step.mask & (1u << (((bottom % 12) + 12) % 12)))) continue;
			step.bottom = bottom;
			const std::vector<int> notes = step.notes();
			const double moved = m_last.empty() ? std::abs(bottom - lowest) : movement(m_last, notes);
			const double cost = smooth * moved + (1 - smooth) * (8.0 * (bottom != root_bottom) + 0.5 * std::abs(bottom - root_bottom));
			if (cost < least) {
				least = cost;
				best = bottom;
			}
		}
		step.bottom = best;
		step.velocity = 0.7f + 0.3f * METRIC[s];
		m_last = step.notes();
		if (pattern != SNURRA_CHORD_OWN && pattern != SNURRA_CHORD_PADS) step.velocity = 0.6f + 0.35f * snurra_chord_leaning(pattern, s);
		if (pattern == SNURRA_CHORD_ARPEGGIO) {
			/* One of the voicing's notes, up it and down again; the
			 * voicing kept whole for the next to move from. */
			const int count = int(m_last.size());
			const int round = std::max(1, 2 * count - 2);
			const int at = picked++ % round;
			const int note = m_last[size_t(at < count ? at : round - at)];
			step.bottom = note;
			step.mask = uint16_t(1u << ((note % 12 + 12) % 12));
			step.open = false;
		}
		bar[size_t(s)] = step;
	}
	/* How long each is held: its share of the gap to the next; past 0.9
	 * into the next, and the bar's last on into the bar after, until a
	 * chord takes over. */
	const float length = std::clamp(asked.length, 0.0f, 1.0f);
	for (int s = 0; s < 16; ++s) {
		if (!bar[size_t(s)].on) continue;
		int next = s + 1;
		while (next < 16 && !bar[size_t(next)].on) ++next;
		const int gap = next - s;
		if (length > 0.9f || pattern == SNURRA_CHORD_PADS) bar[size_t(s)].steps = next < 16 ? float(gap) : float(gap + 16);
		else bar[size_t(s)].steps = std::max(0.25f, float(gap) * std::max(0.1f, length / 0.9f));
		/* A stab, a skank, a pump: short whatever the length, a
		 * sixteenth at the most. */
		if (pattern == SNURRA_CHORD_STABS || pattern == SNURRA_CHORD_SKANK || pattern == SNURRA_CHORD_PUMP)
			bar[size_t(s)].steps = std::min(bar[size_t(s)].steps, std::max(0.25f, length));
	}
	return bar;
}

/* ---- the voice ----------------------------------------------------------- */

namespace {
constexpr double TAU = 6.283185307179586;
double midi_hz(double note) { return 440.0 * std::pow(2.0, (note - 69.0) / 12.0); }
}

void snurra_chord_voice::chord(const int *notes, int count, float velocity) {
	velocity = std::clamp(velocity, 0.0f, 1.0f);
	/* What the new chord does not have, let go. */
	for (voice_t &v : m_voices) {
		if (!v.gate) continue;
		if (std::find(notes, notes + count, v.note) == notes + count) v.gate = false;
	}
	for (int i = 0; i < count; ++i) {
		const int note = notes[i];
		auto held = std::find_if(m_voices.begin(), m_voices.end(), [note](const voice_t &v) { return v.gate && v.note == note; });
		if (held != m_voices.end()) {
			held->velocity = velocity;
			continue;
		}
		/* A silent voice, else the quietest of those let go. */
		voice_t *take = nullptr;
		for (voice_t &v : m_voices) {
			if (v.gate) continue;
			if (!take || v.level < take->level) take = &v;
		}
		if (!take) break;
		if (take->level <= 0) {
			take->low = take->band = 0;
			take->level = 0;
		}
		take->note = note;
		take->gate = true;
		take->velocity = velocity;
		/* Spread across the field, alternately. */
		static constexpr float PANS[6] = { -0.3f, 0.3f, -0.8f, 0.8f, -0.55f, 0.55f };
		take->pan = PANS[m_next_pan++ % 6];
	}
}

void snurra_chord_voice::release() {
	for (voice_t &v : m_voices) v.gate = false;
}

bool snurra_chord_voice::sounding() const {
	return std::any_of(m_voices.begin(), m_voices.end(), [](const voice_t &v) { return v.gate || v.level > 0; });
}

bool snurra_chord_voice::held() const {
	return std::any_of(m_voices.begin(), m_voices.end(), [](const voice_t &v) { return v.gate; });
}

void snurra_chord_voice::render_add(float *out, int frames, int rate, const snurra_chord_params &sound) {
	if (rate <= 0 || !sounding()) return;
	const float a_s = 0.005f + std::pow(std::clamp(sound.attack, 0.0f, 1.0f), 2.0f) * 2.0f;
	const float r_s = 0.03f + std::pow(std::clamp(sound.release, 0.0f, 1.0f), 2.0f) * 3.0f;
	const float attack = 1 - std::exp(-1.0f / (a_s * float(rate)));
	const float release = std::exp(-1.0f / (r_s * float(rate)));
	const float width = std::clamp(sound.width, 0.0f, 1.0f);
	const double detune = 1 + 0.008 * width;
	const float cutoff = std::min(200.0f * std::pow(2.0f, std::clamp(sound.bright, 0.0f, 1.0f) * 6), float(rate) / 6);
	const float f = 2 * std::sin(float(TAU / 2) * cutoff / float(rate));
	const float damp = 1.2f;
	const float level = std::clamp(sound.level, 0.0f, 1.0f) * 0.22f;
	for (voice_t &v : m_voices) {
		if (!v.gate && v.level <= 0) continue;
		const double hz = midi_hz(v.note);
		const double step[2] = { hz * detune / rate, hz / detune / rate };
		const float left = level * (1 - 0.8f * width * v.pan), right = level * (1 + 0.8f * width * v.pan);
		for (int i = 0; i < frames; ++i) {
			if (v.gate) v.level += (v.velocity - v.level) * attack;
			else v.level *= release;
			float wave = 0;
			for (int o = 0; o < 2; ++o) {
				v.phase[o] += step[o];
				v.phase[o] -= std::floor(v.phase[o]);
				wave += float(2 * v.phase[o] - 1);
			}
			v.low += f * v.band;
			const float high = 0.5f * wave - v.low - damp * v.band;
			v.band += f * high;
			const float y = v.low * v.level;
			out[2 * i] += y * left;
			out[2 * i + 1] += y * right;
		}
		/* Let go and some 60 dB down: silent. */
		if (!v.gate && v.level < 1e-3f) v.level = 0;
	}
}

/* ---- the live follower --------------------------------------------------- */

/* A sixteenth in a word: sounding, the bottom note, the pitch classes,
 * open, the velocity in eighths and the length in quarter sixteenths. */
uint32_t snurra_chord_pack(const snurra_chord_step &step) {
	if (!step.on) return 0;
	const uint32_t bottom = uint32_t(std::clamp(step.bottom, 0, 127));
	const uint32_t velocity = uint32_t(std::lround(std::clamp(step.velocity, 0.0f, 1.0f) * 7));
	const uint32_t steps = uint32_t(std::clamp<long>(std::lround(step.steps * 4), 1, 127));
	return 1u | bottom << 1 | uint32_t(step.mask & 0xfff) << 8 | (step.open ? 1u : 0u) << 20 | velocity << 22 | steps << 25;
}

snurra_chord_step snurra_chord_unpack(uint32_t word) {
	snurra_chord_step step;
	step.on = word & 1u;
	step.bottom = int(word >> 1 & 127u);
	step.mask = uint16_t(word >> 8 & 0xfffu);
	step.open = word >> 20 & 1u;
	step.velocity = float(word >> 22 & 7u) / 7.0f;
	step.steps = float(word >> 25 & 127u) / 4.0f;
	return step;
}

snurra_chord_follower::snurra_chord_follower(uint32_t seed) : snurra_follower("other", true), m_composer(seed) {
	const snurra_chord_params made;
	m_attack.store(made.attack);
	m_release.store(made.release);
	m_bright.store(made.bright);
	m_width.store(made.width);
	m_level.store(made.level);
	start();
}

snurra_chord_follower::~snurra_chord_follower() {
	stop();
}

void snurra_chord_follower::set_params(const snurra_chord_params &asked) {
	{
		std::lock_guard<std::mutex> hold(lock());
		m_params = asked;
		asked_again();
	}
	m_attack.store(asked.attack, std::memory_order_relaxed);
	m_release.store(asked.release, std::memory_order_relaxed);
	m_bright.store(asked.bright, std::memory_order_relaxed);
	m_width.store(asked.width, std::memory_order_relaxed);
	m_level.store(asked.level, std::memory_order_relaxed);
	wake();
}

snurra_chord_params snurra_chord_follower::params() const {
	std::lock_guard<std::mutex> hold(lock());
	return m_params;
}

void snurra_chord_follower::take_asked() {
	m_asked = m_params;
}

bool snurra_chord_follower::chords_of(int64_t bar, snurra_chord_bar &chords) const {
	std::array<uint32_t, 16> words;
	if (!words_of(bar, words)) return false;
	for (int s = 0; s < 16; ++s) chords[size_t(s)] = snurra_chord_unpack(words[size_t(s)]);
	return true;
}

/* A beat's harmony, and how loud it is, from the "other" stem where
 * there is one; the kick from the mix. */
void snurra_chord_follower::hear(int64_t index, const float *mix, int64_t frames, const float *stem, int64_t stem_frames, int rate) {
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

std::array<uint32_t, 16> snurra_chord_follower::compose(int64_t bar, const lead_t &lead) {
	snurra_bass_beat beats[4];
	std::array<float, 4> levels{};
	for (int b = 0; b < 4; ++b) {
		auto known = m_heard.find(4 * bar + b);
		if (known == m_heard.end()) continue;
		beats[b] = known->second.beat;
		levels[size_t(b)] = known->second.level;
	}
	/* The loudest lately, falling by half in some twenty bars. */
	m_loudest *= 0.966f;
	for (float l : levels) m_loudest = std::max(m_loudest, l);
	/* The track's harmony as far as its stem is up. */
	const float up = std::clamp(lead.stem_level(QStringLiteral("other")), 0.0f, 1.0f);
	std::array<float, 4> harmony{};
	for (int b = 0; b < 4; ++b) harmony[size_t(b)] = m_loudest > 1e-4f ? levels[size_t(b)] / m_loudest * up : 0.0f;
	const snurra_chord_bar chords = m_composer.compose(beats, harmony, key_at(bar, lead), m_asked, bar);
	std::array<uint32_t, 16> words{};
	for (int s = 0; s < 16; ++s) words[size_t(s)] = snurra_chord_pack(chords[size_t(s)]);
	return words;
}

void snurra_chord_follower::fill_in(int64_t, const lead_t &, const snurra_fill &fill, const std::array<uint32_t, 16> *, std::array<uint32_t, 16> &words) {
	snurra_chord_bar bar;
	for (size_t s = 0; s < 16; ++s) bar[s] = snurra_chord_unpack(words[s]);
	snurra_fill_chords(bar, fill);
	for (size_t s = 0; s < 16; ++s) words[s] = snurra_chord_pack(bar[s]);
}

void snurra_chord_follower::land(int64_t, const lead_t &, std::array<uint32_t, 16> &words) {
	snurra_chord_bar bar;
	for (size_t s = 0; s < 16; ++s) bar[s] = snurra_chord_unpack(words[s]);
	snurra_land_chords(bar);
	for (size_t s = 0; s < 16; ++s) words[s] = snurra_chord_pack(bar[s]);
}

void snurra_chord_follower::arrange(snurra_playing playing, std::array<uint32_t, 16> &words) {
	snurra_chord_bar bar;
	for (size_t s = 0; s < 16; ++s) bar[s] = snurra_chord_unpack(words[s]);
	snurra_arrange_chords(bar, playing);
	for (size_t s = 0; s < 16; ++s) words[s] = snurra_chord_pack(bar[s]);
}

void snurra_chord_follower::begin_step(int64_t step, uint32_t word, int, int transpose) {
	const snurra_chord_step got = snurra_chord_unpack(word);
	if (!got.on) return;
	std::vector<int> notes = got.notes();
	int moved[6];
	int count = 0;
	for (int n : notes)
		if (count < 6) moved[count++] = n + transpose;
	m_voice.chord(moved, count, got.velocity);
	m_chord_end = double(step) + got.steps;
}

double snurra_chord_follower::act(double at, int) {
	if (m_voice.held() && at >= m_chord_end) m_voice.release();
	return m_voice.held() && m_chord_end > at ? m_chord_end : NEVER;
}

void snurra_chord_follower::sound(float *out, int frames, int rate) {
	snurra_chord_params sound;
	sound.attack = m_attack.load(std::memory_order_relaxed);
	sound.release = m_release.load(std::memory_order_relaxed);
	sound.bright = m_bright.load(std::memory_order_relaxed);
	sound.width = m_width.load(std::memory_order_relaxed);
	sound.level = m_level.load(std::memory_order_relaxed);
	m_voice.render_add(out, frames, rate, sound);
}
