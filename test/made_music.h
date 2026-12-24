/*
 * Music made here whose every answer is known -- the beats to the frame,
 * the key -- for the tests that read it back (beats_test.cpp) and for the
 * bench that counts how often they are read right (bench_test.cpp).
 */
#ifndef SNURRA_MADE_MUSIC_H
#define SNURRA_MADE_MUSIC_H

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>
#include <vector>

#include "snurra/source.h"

namespace {

constexpr int RATE = 48000;

/* Stereo frames held in memory, as a source. */
class memory_source : public snurra_source {
public:
	explicit memory_source(std::vector<float> mono) : m_mono(std::move(mono)) {}
	int read(float *out, int frames) override {
		const int n = int(std::min<int64_t>(frames, int64_t(m_mono.size()) - m_at));
		for (int i = 0; i < n; ++i) out[2 * i] = out[2 * i + 1] = m_mono[size_t(m_at + i)];
		m_at += std::max(0, n);
		return std::max(0, n);
	}
	bool at_end() const override { return m_at >= int64_t(m_mono.size()); }
	void seek(int64_t frame) override { m_at = std::clamp<int64_t>(frame, 0, int64_t(m_mono.size())); }
	int64_t position() const override { return m_at; }
	int64_t length() const override { return int64_t(m_mono.size()); }

private:
	std::vector<float> m_mono;
	int64_t m_at = 0;
};

/* A drum hit at `at` frames: a decaying 55 Hz thump and a click (kick), or
 * decaying noise (snare, or a short high hat). */
enum hit_t { KICK, SNARE, HAT };

void add_hit(std::vector<float> &out, double at, hit_t hit, std::mt19937 &noise) {
	std::uniform_real_distribution<float> white(-1, 1);
	const int length = hit == HAT ? RATE / 40 : RATE / 4;
	const int start = int(std::lround(at));
	float last = 0;
	for (int i = 0; i < length && start + i < int(out.size()); ++i) {
		if (start + i < 0) continue;
		const double t = double(i) / RATE;
		float v = 0;
		if (hit == KICK) v = float(0.7 * std::sin(2 * M_PI * 55 * t) * std::exp(-t / 0.09) + (i < 96 ? 0.3 * white(noise) : 0));
		if (hit == SNARE) v = float(0.4 * white(noise) * std::exp(-t / 0.07));
		if (hit == HAT) {
			const float n = white(noise);
			v = float(0.15 * (n - last) * std::exp(-t / 0.01));   /* differenced: high */
			last = n;
		}
		out[size_t(start + i)] += v;
	}
}

struct made_t {
	std::vector<float> mono;
	std::vector<double> beats;   /* every beat's frame */
};

/* `seconds` of a beat at `bpm`, the first at `first` seconds: a bare kick
 * on every beat, or kick, snare, kick, snare with eighth-note hats and a
 * held chord under it all. */
made_t beat(double bpm, double first, bool pattern, int seconds = 60) {
	made_t made;
	made.mono.assign(size_t(seconds) * RATE, 0.0f);
	std::mt19937 noise(7);
	const double period = 60.0 * RATE / bpm;
	if (pattern)
		for (size_t i = 0; i < made.mono.size(); ++i) {
			const double t = double(i) / RATE;
			made.mono[i] += float(0.08 * (std::sin(2 * M_PI * 220 * t) + std::sin(2 * M_PI * 277.2 * t) + std::sin(2 * M_PI * 329.6 * t)));
		}
	for (int k = 0;; ++k) {
		const double at = first * RATE + k * period;
		if (at >= double(made.mono.size())) break;
		made.beats.push_back(at);
		add_hit(made.mono, at, pattern && k % 2 ? SNARE : KICK, noise);
		if (pattern) {
			add_hit(made.mono, at, HAT, noise);
			add_hit(made.mono, at + period / 2, HAT, noise);
		}
	}
	return made;
}


/*
 * The key (beats.h): chords made here in a known key -- each note with
 * its harmonics, the root again an octave down as a bass -- two seconds
 * each, round and round for a minute; a major key's I IV V I, a minor
 * key's i iv v i (the natural minor, so the very notes of its relative
 * major, told apart only by where they lean). A drum loop and noise have
 * none.
 */
std::vector<float> chords(const std::vector<std::vector<int>> &progression, bool drums) {
	std::vector<float> mono = drums ? beat(124, 0.1, false).mono : std::vector<float>(size_t(60) * RATE, 0.0f);
	const size_t each = 2 * RATE;
	for (size_t i = 0; i < mono.size(); ++i) {
		const std::vector<int> &chord = progression[(i / each) % progression.size()];
		const double t = double(i) / RATE;
		double v = 0;
		for (size_t n = 0; n < chord.size(); ++n) {
			const double hz = 440 * std::pow(2.0, (chord[n] - 69) / 12.0);
			for (int h = 1; h <= 4; ++h) v += 0.05 / h * std::sin(2 * M_PI * hz * h * t);
		}
		const double bass = 440 * std::pow(2.0, (chord[0] - 12 - 69) / 12.0);
		v += 0.08 * std::sin(2 * M_PI * bass * t);
		mono[i] += float(v);
	}
	return mono;
}

}   // namespace

#endif
