#include "snurra/bass_follower.h"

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
	riff.density = asked.density;
	riff.push = asked.push;
	riff.space = asked.space;
	riff.made = true;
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
	/* Renewed whole at a phrase's start when memory lets go, and at once
	 * when what makes its rhythm has moved. */
	if (moved || (place == 0 && chance(m_random) < (1 - memory) * (1 - memory)))
		for (riff_t &one : m_riffs) one.made = false;
	riff_t &riff = m_riffs[size_t(place)];
	if (!m_riffs[0].made) make_rhythm(m_riffs[0], beats, asked);
	if (!riff.made) {
		/* An answer: the first bar's first half, a second half its own. */
		riff = m_riffs[0];
		make_rhythm(riff, beats, asked, 8);
	} else {
		bool first = true;
		for (int s = 0; s < 16; ++s) {
			if (!riff.on[size_t(s)]) continue;
			if (!first && chance(m_random) < 0.5f * (1 - memory)) riff.role[size_t(s)] = pick_role(s, asked);
			first = false;
		}
	}
	/* The riff onto this bar's chords. */
	const int lowest = std::clamp(asked.lowest, 28, 45);
	auto root_note = [lowest](int pc) { return lowest + ((pc - lowest % 12) % 12 + 12) % 12; };
	snurra_bass_bar bar;
	for (int s = 0; s < 16; ++s) {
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
	/* How long each is held: its share of the gap to the next. */
	const float length = std::clamp(asked.length, 0.0f, 1.0f);
	for (int s = 0; s < 16; ++s) {
		if (!bar[size_t(s)].on) continue;
		int next = s + 1;
		while (next < 16 && !bar[size_t(next)].on) ++next;
		const int gap = next - s;
		if (length > 0.9f && next < 16) {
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
	if (!glide) m_env = 1;
}

void snurra_bass_voice::note_off() { m_gate = false; }

void snurra_bass_voice::render_add(float *out, int frames, int rate, const snurra_bass_params &sound) {
	if (!sounding() || rate <= 0) return;
	const double glide_s = 0.005 + std::clamp(sound.glide, 0.0f, 1.0f) * 0.15;
	const double glide = 1 - std::exp(-1.0 / (glide_s * rate));
	const float attack = 1 - std::exp(-1.0f / (0.003f * float(rate)));
	const float release = std::exp(-1.0f / (0.025f * float(rate)));
	const float bite = std::clamp(sound.bite, 0.0f, 1.0f), tone = std::clamp(sound.tone, 0.0f, 1.0f);
	const float decay = std::exp(-1.0f / ((0.05f + (1 - bite) * 0.3f) * float(rate)));
	const float base = 70.0f * std::pow(2.0f, tone * 5);
	const float damp = 1.4f - bite * 1.1f;
	const float sub = std::clamp(sound.sub, 0.0f, 1.0f), level = std::clamp(sound.level, 0.0f, 1.0f) * 0.5f;
	for (int i = 0; i < frames; ++i) {
		m_hz += (m_target_hz - m_hz) * glide;
		m_phase += m_hz / rate;
		m_phase -= std::floor(m_phase);
		m_sub_phase += 0.5 * m_hz / rate;
		m_sub_phase -= std::floor(m_sub_phase);
		const float saw = float(2 * m_phase - 1), square = m_phase < 0.5 ? 1.0f : -1.0f;
		const float wave = saw * (1 - 0.4f * tone) + square * 0.4f * tone;
		if (m_gate) m_level += (m_velocity - m_level) * attack;
		else m_level *= release;
		m_env *= decay;
		const float cutoff = std::min(base * (1 + bite * 6 * m_env), float(rate) / 6);
		const float f = 2 * std::sin(float(TAU / 2) * cutoff / float(rate));
		m_low += f * m_band;
		const float high = wave - m_low - damp * m_band;
		m_band += f * high;
		const float y = std::tanh((m_low + sub * float(std::sin(TAU * m_sub_phase))) * m_level) * level;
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

constexpr int64_t WRITING = INT64_MIN;

int64_t floor_div(int64_t a, int64_t b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }
size_t slot_of(int64_t bar) { return size_t(((bar % 4) + 4) % 4); }
}

snurra_bass_follower::snurra_bass_follower() {
	for (std::atomic<int64_t> &bar : m_slot_bar) bar.store(WRITING);
	const snurra_bass_params made;
	m_tone.store(made.tone);
	m_bite.store(made.bite);
	m_glide.store(made.glide);
	m_sub.store(made.sub);
	m_level.store(made.level);
	m_worker = std::thread([this] { work(); });
}

snurra_bass_follower::~snurra_bass_follower() {
	{
		std::lock_guard<std::mutex> hold(m_lock);
		m_stop = true;
	}
	m_wake.notify_all();
	m_worker.join();
}

void snurra_bass_follower::follow(const lead_t &lead) {
	std::lock_guard<std::mutex> hold(m_lock);
	m_lead = lead;
}

void snurra_bass_follower::set_on(bool on) {
	m_on.store(on, std::memory_order_relaxed);
	m_wake.notify_all();
}

void snurra_bass_follower::set_params(const snurra_bass_params &asked) {
	{
		std::lock_guard<std::mutex> hold(m_lock);
		m_params = asked;
		++m_params_version;
	}
	m_tone.store(asked.tone, std::memory_order_relaxed);
	m_bite.store(asked.bite, std::memory_order_relaxed);
	m_glide.store(asked.glide, std::memory_order_relaxed);
	m_sub.store(asked.sub, std::memory_order_relaxed);
	m_level.store(asked.level, std::memory_order_relaxed);
	m_wake.notify_all();
}

snurra_bass_params snurra_bass_follower::params() const {
	std::lock_guard<std::mutex> hold(m_lock);
	return m_params;
}

void snurra_bass_follower::set_one() {
	const double per_us = m_clock_rate.load(std::memory_order_relaxed);
	if (per_us <= 0) return;
	const double beat = m_clock_beat.load(std::memory_order_relaxed) + double(snurra_clock_us() - m_clock_us.load(std::memory_order_relaxed)) * per_us;
	/* The beat heard, counted from the grid's own 0. */
	const int64_t heard = int64_t(std::floor(beat + 0.5)) + m_one.load(std::memory_order_relaxed);
	m_one_pressed.store(true, std::memory_order_relaxed);
	m_one.store(int(((heard % 4) + 4) % 4), std::memory_order_relaxed);
	{
		std::lock_guard<std::mutex> hold(m_lock);
		++m_params_version;
	}
	m_wake.notify_all();
}

void snurra_bass_follower::publish(int64_t bar, const snurra_bass_bar &notes) {
	const size_t slot = slot_of(bar);
	m_slot_bar[slot].store(WRITING, std::memory_order_relaxed);
	std::atomic_thread_fence(std::memory_order_release);
	for (int s = 0; s < 16; ++s) m_slot_steps[slot][size_t(s)].store(pack(notes[size_t(s)]), std::memory_order_relaxed);
	m_slot_bar[slot].store(bar, std::memory_order_release);
}

bool snurra_bass_follower::step_of(int64_t bar, int step, snurra_bass_step &got) const {
	const size_t slot = slot_of(bar);
	if (m_slot_bar[slot].load(std::memory_order_acquire) != bar) return false;
	const uint32_t word = m_slot_steps[slot][size_t(step)].load(std::memory_order_relaxed);
	std::atomic_thread_fence(std::memory_order_acquire);
	if (m_slot_bar[slot].load(std::memory_order_relaxed) != bar) return false;
	got = unpack(word);
	return true;
}

bool snurra_bass_follower::notes_of(int64_t bar, snurra_bass_bar &notes) const {
	for (int s = 0; s < 16; ++s)
		if (!step_of(bar, s, notes[size_t(s)])) return false;
	return true;
}

void snurra_bass_follower::work() {
	std::vector<float> buffer;
	for (;;) {
		lead_t lead;
		snurra_bass_params asked;
		uint64_t version = 0;
		{
			std::unique_lock<std::mutex> hold(m_lock);
			m_wake.wait_for(hold, std::chrono::milliseconds(30), [this] { return m_stop; });
			if (m_stop) return;
			lead = m_lead;
			asked = m_params;
			version = m_params_version;
		}
		const snurra_beat_grid &grid = lead.grid;
		if (!on() || !lead.playing || !grid.valid() || lead.source.isEmpty() || lead.rate <= 0 || lead.tempo <= 0) {
			m_clock_rate.store(0, std::memory_order_relaxed);
			m_bar_now.store(-1, std::memory_order_relaxed);
			continue;
		}
		/* The grid in the deck's frames. */
		const double scale = grid.rate > 0 ? double(grid.rate) / double(lead.rate) : 1.0;
		const int one = m_one.load(std::memory_order_relaxed);
		/* Bars from the beat taken as the first, `one` after the grid's. */
		const double period = grid.period / scale, first = grid.first / scale + one * period;
		const double beat_at = (double(lead.frame) - first) / period;
		const double per_us = double(lead.rate) * lead.tempo / 1e6 / period;
		m_clock_version.fetch_add(1, std::memory_order_relaxed);
		std::atomic_thread_fence(std::memory_order_release);
		m_clock_us.store(lead.at_us, std::memory_order_relaxed);
		m_clock_beat.store(beat_at, std::memory_order_relaxed);
		m_clock_rate.store(per_us, std::memory_order_relaxed);
		m_clock_version.fetch_add(1, std::memory_order_release);
		m_semitones.store(lead.semitones, std::memory_order_relaxed);
		const double beat_now = beat_at + double(snurra_clock_us() - lead.at_us) * per_us;
		const int64_t bar_now = int64_t(std::floor(beat_now / 4));
		m_bar_now.store(bar_now, std::memory_order_relaxed);
		/* The file, opened again only when it changes. */
		if (!m_reader || lead.source != m_reader_of || lead.audio_track != m_reader_track || lead.rate != m_reader_rate) {
			m_reader = snurra_open_source(lead.source, lead.rate, 0);
			if (m_reader && lead.audio_track >= 0) m_reader->choose_audio_track(lead.audio_track);
			m_reader_of = lead.source;
			m_reader_track = lead.audio_track;
			m_reader_rate = lead.rate;
			m_heard.clear();
			m_composed_to = INT64_MIN;
			/* Another file: its own bars, found by ear (below) or
			 * pressed, from the next pass. */
			m_downbeat_sought = false;
			m_one_pressed.store(false, std::memory_order_relaxed);
			if (m_one.exchange(0) != 0) continue;
		}
		/* The beats heard are counted from the first: a new one, heard
		 * again. */
		if (one != m_heard_one) {
			m_heard_one = one;
			m_heard.clear();
		}
		if (!m_reader) continue;
		/* The chords from the stem without drums, bass or voice. */
		if (lead.stems != m_harmony_of) {
			m_harmony.reset();
			m_harmony_of = lead.stems;
			const int other = lead.stems.isEmpty() ? -1 : int(snurra_stem_names(lead.stems).indexOf(QStringLiteral("other")));
			if (other >= 0) {
				m_harmony = snurra_open_source(lead.stems, lead.rate, 0);
				if (m_harmony && !m_harmony->choose_audio_track(other + 1)) m_harmony.reset();
			}
			m_heard.clear();
			m_composed_to = std::min(m_composed_to, bar_now - 1);
		}
		/* Asked otherwise: this bar and the next composed again. */
		if (version != m_composed_version) {
			m_composed_version = version;
			m_composed_to = std::min(m_composed_to, bar_now - 1);
		}
		m_composed_to = std::max(m_composed_to, bar_now - 1);
		const int64_t frames = std::max<int64_t>(64, std::llround(period));
		/* One beat from `start`, its chords from the "other" stem where
		 * there is one. */
		auto hear = [&](int64_t start) {
			snurra_bass_beat beat;
			if (start < 0) return beat;
			buffer.assign(size_t(2 * frames), 0.0f);
			m_reader->seek(start);
			int64_t got = 0;
			while (got < frames) {
				const int n = m_reader->read(buffer.data() + 2 * got, int(std::min<int64_t>(frames - got, 8192)));
				if (n <= 0) break;
				got += n;
			}
			if (got > 0) beat = snurra_bass_hear(buffer.data(), got, lead.rate);
			if (got > 0 && m_harmony) {
				buffer.assign(size_t(2 * frames), 0.0f);
				m_harmony->seek(start);
				int64_t other = 0;
				while (other < frames) {
					const int n = m_harmony->read(buffer.data() + 2 * other, int(std::min<int64_t>(frames - other, 8192)));
					if (n <= 0) break;
					other += n;
				}
				const snurra_bass_beat chords = other > 0 ? snurra_bass_hear(buffer.data(), other, lead.rate) : snurra_bass_beat();
				if (std::any_of(chords.chroma.begin(), chords.chroma.end(), [](float v) { return v > 0; })) beat.chroma = chords.chroma;
			}
			return beat;
		};
		/*
		 * The bar's first beat, by ear, once a file: from where the
		 * chords change over the 32 beats from the one playing
		 * (snurra_bass_downbeat), for a grid whose beat 0 is not a bar's
		 * first. Some 16 s of sound read once, on this thread; "one"
		 * pressed is kept over it.
		 */
		if (!m_downbeat_sought) {
			m_downbeat_sought = true;
			const double grid_first = grid.first / scale;
			const int64_t from = std::max<int64_t>(0, int64_t(std::floor((double(lead.frame) - grid_first) / period)));
			std::vector<snurra_bass_beat> run;
			for (int64_t k = 0; k < 32 && !m_one_pressed.load(std::memory_order_relaxed); ++k)
				run.push_back(hear(std::llround(grid_first + double(from + k) * period)));
			const int found = snurra_bass_downbeat(run);
			if (found >= 0 && !m_one_pressed.load(std::memory_order_relaxed)) {
				const int heard_one = int(((from + found) % 4 + 4) % 4);
				if (heard_one != one) {
					m_one.store(heard_one, std::memory_order_relaxed);
					continue;
				}
			}
		}
		while (m_composed_to < bar_now + 1) {
			const int64_t bar = m_composed_to + 1;
			snurra_bass_beat beats[4];
			for (int b = 0; b < 4; ++b) {
				const int64_t index = 4 * bar + b;
				auto known = m_heard.find(index);
				if (known != m_heard.end()) {
					beats[b] = known->second;
					continue;
				}
				beats[b] = hear(std::llround(first + double(index) * period));
				m_heard[index] = beats[b];
			}
			/* The track's bass as far as its stem is up. */
			for (snurra_bass_beat &beat : beats) beat.bass *= std::clamp(lead.track_bass, 0.0f, 1.0f);
			publish(bar, m_composer.compose(beats, grid.key, asked, bar));
			m_composed_to = bar;
		}
		m_heard.erase(m_heard.begin(), m_heard.lower_bound(4 * (bar_now - 1)));
	}
}

void snurra_bass_follower::render_add(float *out, int frames, int rate, int64_t present_us) {
	snurra_bass_params sound;
	sound.tone = m_tone.load(std::memory_order_relaxed);
	sound.bite = m_bite.load(std::memory_order_relaxed);
	sound.glide = m_glide.load(std::memory_order_relaxed);
	sound.sub = m_sub.load(std::memory_order_relaxed);
	sound.level = m_level.load(std::memory_order_relaxed);
	/* The deck's beat clock, as last told; torn by a write, read again
	 * next time. */
	const uint32_t before = m_clock_version.load(std::memory_order_acquire);
	const int64_t clock_us = m_clock_us.load(std::memory_order_relaxed);
	const double clock_beat = m_clock_beat.load(std::memory_order_relaxed);
	const double per_us = m_clock_rate.load(std::memory_order_relaxed);
	std::atomic_thread_fence(std::memory_order_acquire);
	const bool whole = (before & 1u) == 0 && before == m_clock_version.load(std::memory_order_relaxed);
	if (!on() || per_us <= 0 || rate <= 0 || !whole) {
		if (m_voice.held() && (!on() || per_us <= 0)) m_voice.note_off();
		if (!on() || per_us <= 0) m_last_step = INT64_MIN;
		m_voice.render_add(out, frames, rate, sound);
		return;
	}
	int transpose = ((m_semitones.load(std::memory_order_relaxed) % 12) + 12) % 12;
	if (transpose > 6) transpose -= 12;
	const double per_frame = per_us * 4 * 1e6 / rate;   /* sixteenths */
	double at = (clock_beat + double(present_us - clock_us) * per_us) * 4;
	int i = 0;
	while (i < frames) {
		const int64_t step = int64_t(std::floor(at));
		if (step != m_last_step) {
			/* Back, or far on: what was sounding is let go. */
			if (m_last_step != INT64_MIN && (step < m_last_step || step > m_last_step + 2)) m_voice.note_off();
			m_last_step = step;
			const int64_t bar = floor_div(step, 16);
			snurra_bass_step got;
			if (step_of(bar, int(step - 16 * bar), got) && got.on) {
				m_voice.note_on(got.pitch + transpose, got.velocity, got.glide, rate);
				m_note_end = double(step) + got.steps;
			}
		}
		if (m_voice.held() && at >= m_note_end) m_voice.note_off();
		double next = std::floor(at) + 1;
		if (m_voice.held() && m_note_end > at && m_note_end < next) next = m_note_end;
		const int n = std::clamp(int(std::ceil((next - at) / per_frame)), 1, frames - i);
		m_voice.render_add(out + 2 * i, n, rate, sound);
		i += n;
		at += double(n) * per_frame;
	}
}
