#include "snurra/bass_follower.h"

#include <algorithm>
#include <cmath>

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

void snurra_bass_composer::make_rhythm(const snurra_bass_beat beats[4], const snurra_bass_params &asked) {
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
	const int notes = 1 + int(std::lround(std::clamp(asked.density, 0.0f, 1.0f) * 15));
	std::array<int, 16> order{};
	for (int s = 0; s < 16; ++s) order[size_t(s)] = s;
	std::stable_sort(order.begin(), order.end(), [&want](int a, int b) { return want[size_t(a)] > want[size_t(b)]; });
	m_riff.on.fill(false);
	for (int i = 0; i < notes; ++i) m_riff.on[size_t(order[size_t(i)])] = true;
	bool first = true;
	for (int s = 0; s < 16; ++s) {
		if (!m_riff.on[size_t(s)]) continue;
		m_riff.role[size_t(s)] = first ? root : pick_role(s, asked);
		first = false;
	}
	m_riff.density = asked.density;
	m_riff.push = asked.push;
	m_riff.space = asked.space;
	m_riff.made = true;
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

snurra_bass_bar snurra_bass_composer::compose(const snurra_bass_beat beats[4], int key, const snurra_bass_params &asked) {
	std::array<float, 12> whole{};
	for (int b = 0; b < 4; ++b)
		for (int pc = 0; pc < 12; ++pc) whole[size_t(pc)] += beats[b].chroma[size_t(pc)];
	for (int b = 0; b < 4; ++b) m_chords[size_t(b)] = snurra_bass_chord_of(beats[b].chroma, key, asked.follow, whole);
	/* A new riff when asked for one, or when what makes its rhythm has
	 * moved; otherwise the riff kept, a little of it changed. */
	const float memory = std::clamp(asked.memory, 0.0f, 1.0f);
	std::uniform_real_distribution<float> chance(0.0f, 1.0f);
	const bool moved = !m_riff.made || std::abs(asked.density - m_riff.density) > 0.04f || std::abs(asked.push - m_riff.push) > 0.1f ||
	                   std::abs(asked.space - m_riff.space) > 0.1f;
	if (moved || chance(m_random) < (1 - memory) * (1 - memory)) {
		make_rhythm(beats, asked);
	} else {
		bool first = true;
		for (int s = 0; s < 16; ++s) {
			if (!m_riff.on[size_t(s)]) continue;
			if (!first && chance(m_random) < 0.5f * (1 - memory)) m_riff.role[size_t(s)] = pick_role(s, asked);
			first = false;
		}
	}
	/* The riff onto this bar's chords. */
	const int lowest = std::clamp(asked.lowest, 28, 45);
	auto root_note = [lowest](int pc) { return lowest + ((pc - lowest % 12) % 12 + 12) % 12; };
	snurra_bass_bar bar;
	for (int s = 0; s < 16; ++s) {
		if (!m_riff.on[size_t(s)]) continue;
		const snurra_bass_chord &chord = m_chords[size_t(s / 4)];
		const int base = root_note(chord.root);
		int pitch = base;
		switch (m_riff.role[size_t(s)]) {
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
