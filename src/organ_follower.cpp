#include "snurra/organ_follower.h"
#include "snurra/arrange.h"
#include "snurra/fill.h"

#include <algorithm>
#include <cmath>

namespace {
constexpr double TAU = 6.283185307179586;
double midi_hz(double note) { return 440.0 * std::pow(2.0, (note - 69.0) / 12.0); }

/* The drawbars' footages as ratios to the note: 16', 5 1/3', 8', 4',
 * 2 2/3', 2', 1 3/5', 1 1/3', 1'. */
constexpr double RATIO[9] = { 0.5, 1.5, 1, 2, 3, 4, 5, 6, 8 };

/* One turn of a sine, read between its points: within 2e-6 of the real
 * one. Nine a note, 48000 times a second, std::sin took most of an organ's
 * time, and an organ ten times what the other followers take. */
class sine_t {
public:
	sine_t() {
		for (int i = 0; i <= POINTS; ++i) m_at[size_t(i)] = float(std::sin(TAU * i / POINTS));
	}
	/* `phase` from 0 to 1. */
	float operator()(double phase) const {
		const float at = float(phase) * POINTS;
		const int i = std::clamp(int(at), 0, POINTS - 1);
		return m_at[size_t(i)] + (at - float(i)) * (m_at[size_t(i + 1)] - m_at[size_t(i)]);
	}

private:
	static constexpr int POINTS = 2048;
	std::array<float, POINTS + 1> m_at;
};
const sine_t SINE;

struct organ_t {
	int bars[9];      /* 0 to 8, a drawbar's own scale */
	float decay_s;    /* a held note's dying: 0 none */
	float percussion; /* how much of it the organ takes */
};
/* In the order of snurra_organ_kind. */
constexpr organ_t ORGANS[SNURRA_ORGANS] = {
	{ { 8, 8, 8, 8, 0, 0, 0, 0, 0 }, 0, 0.6f },        /* gospel */
	{ { 8, 8, 8, 0, 0, 0, 0, 0, 0 }, 0, 1.0f },        /* jazz */
	{ { 0, 0, 8, 8, 0, 8, 0, 4, 8 }, 0.6f, 0.3f },     /* house: bright, dying */
	{ { 8, 8, 8, 8, 8, 8, 8, 8, 8 }, 0, 0.4f },        /* full */
};
}

/* ---- the voice ----------------------------------------------------------- */

void snurra_organ_voice::chord(const int *notes, int count, float velocity) {
	/* Notes it shares with what is held keep sounding, not struck again --
	 * an organist's fingers staying down -- the others let go. */
	for (voice_t &one : m_voices) {
		bool kept = false;
		for (int i = 0; i < count; ++i) kept = kept || one.note == notes[i];
		if (!kept) one.gate = false;
	}
	for (int i = 0; i < count; ++i) {
		voice_t *free = nullptr;
		for (voice_t &one : m_voices)
			if (one.gate && one.note == notes[i]) free = &one;
		if (free) continue;
		for (voice_t &one : m_voices)
			if (!one.gate && one.level < 1e-3f) free = &one;
		if (!free) free = &m_voices[size_t(i % VOICES)];
		free->note = notes[i];
		free->gate = true;
		free->velocity = std::clamp(velocity, 0.0f, 1.0f);
		free->struck = 1;
		free->age = 0;
	}
}

void snurra_organ_voice::release() {
	for (voice_t &one : m_voices) one.gate = false;
}

bool snurra_organ_voice::sounding() const {
	return std::any_of(m_voices.begin(), m_voices.end(), [](const voice_t &one) { return one.gate || one.level > 1e-4f; });
}

bool snurra_organ_voice::held() const {
	return std::any_of(m_voices.begin(), m_voices.end(), [](const voice_t &one) { return one.gate; });
}

void snurra_organ_voice::render_add(float *out, int frames, int rate, const snurra_organ_params &sound) {
	if (rate <= 0) return;
	const organ_t &organ = ORGANS[std::clamp(sound.organ, 0, SNURRA_ORGANS - 1)];
	float bars[BARS];
	float total = 0;
	for (int b = 0; b < BARS; ++b) total += (bars[b] = float(organ.bars[b]) / 8.0f);
	const float scale = 0.35f / std::max(1.0f, std::sqrt(total));
	/* A tonewheel's keys speak at once and stop at once: 3 ms and 20 ms. */
	const float attack = 1 - std::exp(-1.0f / (0.003f * float(rate)));
	const float release = std::exp(-1.0f / (0.02f * float(rate)));
	const float percussion = std::clamp(sound.percussion, 0.0f, 1.0f) * organ.percussion;
	const float perc_fall = std::exp(-1.0f / (0.2f * float(rate)));
	const float click = std::clamp(sound.click, 0.0f, 1.0f), drive = 1 + 6 * std::clamp(sound.drive, 0.0f, 1.0f);
	const float level = std::clamp(sound.level, 0.0f, 1.0f);
	/* The rotor: still at 0, then from 0.8 Hz (chorale) to 6.7 Hz
	 * (tremolo), getting there over a second as a real one does. */
	const float rotor = std::clamp(sound.rotor, 0.0f, 1.0f);
	const float wanted = rotor <= 0.01f ? 0.0f : 0.8f + 5.9f * rotor * rotor;
	const float speed_step = 1.0f / float(rate);
	const double second = 1.0 / rate;
	/* Each note's pitch, and how far a house organ's has died, once a
	 * block and stepped from there. */
	double turns[VOICES];
	float dying[VOICES];
	const float dies = organ.decay_s > 0 ? float(std::exp(-second / organ.decay_s)) : 1.0f;
	for (size_t n = 0; n < m_voices.size(); ++n) {
		turns[n] = midi_hz(m_voices[n].note) * second;
		dying[n] = organ.decay_s > 0 ? float(std::exp(-m_voices[n].age / organ.decay_s)) : 1.0f;
	}
	const float evened = level / std::tanh(drive);
	for (int i = 0; i < frames; ++i) {
		m_rotor_speed += (wanted - m_rotor_speed) * speed_step;
		m_rotor += m_rotor_speed * second;
		m_rotor -= std::floor(m_rotor);
		const float turn = SINE(m_rotor);
		/* Doppler: a little pitch as the horn comes and goes. */
		const double bend = 1 + 0.0025 * turn * std::min(1.0f, m_rotor_speed);
		float mono = 0;
		for (size_t n = 0; n < m_voices.size(); ++n) {
			voice_t &one = m_voices[n];
			if (!one.gate && one.level <= 1e-4f) continue;
			/* The house organ dies to a third while held, as its stab does. */
			const float held = organ.decay_s > 0 ? 0.3f + 0.7f * dying[n] : 1.0f;
			dying[n] *= dies;
			if (one.gate) one.level += (one.velocity * held - one.level) * attack;
			else one.level *= release;
			const double by = turns[n] * bend;
			float v = 0;
			for (int b = 0; b < BARS; ++b) {
				one.phase[size_t(b)] += by * RATIO[b];
				if (one.phase[size_t(b)] >= 1) one.phase[size_t(b)] -= std::floor(one.phase[size_t(b)]);
				if (bars[b] > 0) v += bars[b] * SINE(one.phase[size_t(b)]);
			}
			/* Percussion, the third harmonic struck and dying; and the
			 * key's click, a few milliseconds of noise. */
			v += percussion * one.struck * 1.5f * SINE(one.phase[4]);
			if (one.age < 0.004 && click > 0) {
				m_noise = m_noise * 1664525u + 1013904223u;
				v += click * 0.8f * float(int32_t(m_noise)) / 2147483648.0f;
			}
			one.struck *= perc_fall;
			one.age += second;
			mono += v * one.level;
		}
		mono = std::tanh(mono * scale * drive) * evened;
		/* The horn's turning: level, and place left to right. */
		const float depth = std::min(1.0f, m_rotor_speed);
		const float gain = 1 + 0.25f * depth * turn;
		out[2 * i] += mono * gain * (1 - 0.3f * depth * turn);
		out[2 * i + 1] += mono * gain * (1 + 0.3f * depth * turn);
	}
}

/* ---- the live follower --------------------------------------------------- */

snurra_organ_follower::snurra_organ_follower(uint32_t seed) : snurra_follower("other", true), m_composer(seed) {
	const snurra_organ_params made;
	m_organ.store(made.organ);
	m_rotor.store(made.rotor);
	m_percussion.store(made.percussion);
	m_click.store(made.click);
	m_drive.store(made.drive);
	m_level.store(made.level);
	start();
}

snurra_organ_follower::~snurra_organ_follower() {
	stop();
}

void snurra_organ_follower::set_params(const snurra_organ_params &asked) {
	{
		std::lock_guard<std::mutex> hold(lock());
		m_params = asked;
		asked_again();
	}
	m_organ.store(std::clamp(asked.organ, 0, SNURRA_ORGANS - 1), std::memory_order_relaxed);
	m_rotor.store(asked.rotor, std::memory_order_relaxed);
	m_percussion.store(asked.percussion, std::memory_order_relaxed);
	m_click.store(asked.click, std::memory_order_relaxed);
	m_drive.store(asked.drive, std::memory_order_relaxed);
	m_level.store(asked.level, std::memory_order_relaxed);
	wake();
}

snurra_organ_params snurra_organ_follower::params() const {
	std::lock_guard<std::mutex> hold(lock());
	return m_params;
}

void snurra_organ_follower::take_asked() {
	m_asked = m_params;
}

bool snurra_organ_follower::chords_of(int64_t bar, snurra_chord_bar &chords) const {
	std::array<uint32_t, 16> words;
	if (!words_of(bar, words)) return false;
	for (int s = 0; s < 16; ++s) chords[size_t(s)] = snurra_chord_unpack(words[size_t(s)]);
	return true;
}

/* As the chord follower hears: the "other" stem's harmony where there is one. */
void snurra_organ_follower::hear(int64_t index, const float *mix, int64_t frames, const float *stem, int64_t stem_frames, int rate) {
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

std::array<uint32_t, 16> snurra_organ_follower::compose(int64_t bar, const lead_t &lead) {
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
	const snurra_chord_bar chords = m_composer.compose(beats, harmony, key_at(bar, lead), m_asked.chords, bar);
	std::array<uint32_t, 16> words{};
	for (int s = 0; s < 16; ++s) words[size_t(s)] = snurra_chord_pack(chords[size_t(s)]);
	return words;
}

void snurra_organ_follower::fill_in(int64_t, const lead_t &, const snurra_fill &fill, const std::array<uint32_t, 16> *, std::array<uint32_t, 16> &words) {
	snurra_chord_bar bar;
	for (size_t s = 0; s < 16; ++s) bar[s] = snurra_chord_unpack(words[s]);
	snurra_fill_chords(bar, fill);
	for (size_t s = 0; s < 16; ++s) words[s] = snurra_chord_pack(bar[s]);
}

void snurra_organ_follower::land(int64_t, const lead_t &, std::array<uint32_t, 16> &words) {
	snurra_chord_bar bar;
	for (size_t s = 0; s < 16; ++s) bar[s] = snurra_chord_unpack(words[s]);
	snurra_land_chords(bar);
	for (size_t s = 0; s < 16; ++s) words[s] = snurra_chord_pack(bar[s]);
}

void snurra_organ_follower::arrange(snurra_playing playing, std::array<uint32_t, 16> &words) {
	snurra_chord_bar bar;
	for (size_t s = 0; s < 16; ++s) bar[s] = snurra_chord_unpack(words[s]);
	snurra_arrange_chords(bar, playing);
	for (size_t s = 0; s < 16; ++s) words[s] = snurra_chord_pack(bar[s]);
}

void snurra_organ_follower::begin_step(int64_t step, uint32_t word, int, int transpose) {
	const snurra_chord_step got = snurra_chord_unpack(word);
	if (!got.on) return;
	int moved[6];
	int count = 0;
	for (int n : got.notes())
		if (count < 6) moved[count++] = n + transpose;
	m_voice.chord(moved, count, got.velocity);
	m_chord_end = double(step) + got.steps;
}

double snurra_organ_follower::act(double at, int) {
	if (m_voice.held() && at >= m_chord_end) m_voice.release();
	return m_voice.held() && m_chord_end > at ? m_chord_end : NEVER;
}

void snurra_organ_follower::sound(float *out, int frames, int rate) {
	snurra_organ_params sound;
	sound.organ = m_organ.load(std::memory_order_relaxed);
	sound.rotor = m_rotor.load(std::memory_order_relaxed);
	sound.percussion = m_percussion.load(std::memory_order_relaxed);
	sound.click = m_click.load(std::memory_order_relaxed);
	sound.drive = m_drive.load(std::memory_order_relaxed);
	sound.level = m_level.load(std::memory_order_relaxed);
	m_voice.render_add(out, frames, rate, sound);
}
