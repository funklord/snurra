#include "snurra/ear.h"

#include <algorithm>
#include <cmath>
#include <complex>

#include "snurra/source.h"

namespace {

constexpr int RATE = SNURRA_EAR_RATE, HOP = SNURRA_EAR_HOP, WINDOW = 1024, BANDS = SNURRA_EAR_RISES;
constexpr double BAND_FROM[BANDS + 1] = { 20, 110, 250, 600, 1500, 3500, 7000, 11025 };
constexpr int NOTE_HOP = SNURRA_EAR_NOTE_HOP, NOTE_WINDOW = 4096;
constexpr double NOTE_BAND_FROM[SNURRA_EAR_BANDS + 1] = { 30, 60, 120, 200, 300, 450, 700, 1100, 1700, 2600, 4000, 6000, 9000, 11000 };

void fft(std::vector<std::complex<float>> &a) {
	const size_t n = a.size();
	for (size_t i = 1, j = 0; i < n; ++i) {
		size_t bit = n >> 1;
		for (; j & bit; bit >>= 1) j ^= bit;
		j ^= bit;
		if (i < j) std::swap(a[i], a[j]);
	}
	for (size_t length = 2; length <= n; length <<= 1) {
		std::vector<std::complex<float>> turns(length / 2);
		for (size_t k = 0; k < turns.size(); ++k) turns[k] = std::polar(1.0f, float(-2 * M_PI * double(k) / double(length)));
		for (size_t i = 0; i < n; i += length)
			for (size_t k = 0; k < length / 2; ++k) {
				const std::complex<float> b = a[i + k + length / 2], turn = turns[k];
				const std::complex<float> odd(b.real() * turn.real() - b.imag() * turn.imag(), b.real() * turn.imag() + b.imag() * turn.real());
				const std::complex<float> even = a[i + k];
				a[i + k] = even + odd;
				a[i + k + length / 2] = even - odd;
			}
	}
}

/* The sound once through; false where it was stopped. */
}

bool snurra_hear(snurra_source &source, snurra_heard &heard, const std::function<bool()> &stop) {
	std::vector<float> window(WINDOW), note_window(NOTE_WINDOW);
	for (int i = 0; i < WINDOW; ++i) window[size_t(i)] = float(0.5 - 0.5 * std::cos(2 * M_PI * i / (WINDOW - 1)));
	for (int i = 0; i < NOTE_WINDOW; ++i) note_window[size_t(i)] = float(0.5 - 0.5 * std::cos(2 * M_PI * i / (NOTE_WINDOW - 1)));
	std::array<int, BANDS + 1> from{};
	for (int b = 0; b <= BANDS; ++b) from[size_t(b)] = std::clamp(int(std::ceil(BAND_FROM[b] * WINDOW / RATE)), 1, WINDOW / 2 + 1);
	/* A bin's share in each note: near the note's own pitch, all; a
	 * quarter tone off, little. */
	struct share_t {
		int bin, note;
		float share;
	};
	std::vector<share_t> shares;
	for (int k = 1; k < NOTE_WINDOW / 2; ++k) {
		const double hz = double(k) * RATE / NOTE_WINDOW;
		if (hz <= 65 || hz >= 2100) continue;
		const double midi = 69 + 12 * std::log2(hz / 440);
		const int nearest = int(std::lround(midi));
		for (int note = nearest - 1; note <= nearest + 1; ++note) {
			const double off = (midi - note) / 0.3;
			shares.push_back({ k, ((note % 12) + 12) % 12, float(std::exp(-0.5 * off * off)) });
		}
	}
	std::array<int, SNURRA_EAR_BANDS + 1> band_from{};
	for (int b = 0; b <= SNURRA_EAR_BANDS; ++b) band_from[size_t(b)] = std::clamp(int(std::ceil(NOTE_BAND_FROM[b] * NOTE_WINDOW / RATE)), 1, NOTE_WINDOW / 2 + 1);
	/* Centred looks: half a window of silence before the start. */
	std::vector<float> mono(NOTE_WINDOW / 2, 0.0f);
	int64_t base = -NOTE_WINDOW / 2;   /* the frame mono[0] is */
	int64_t next = -WINDOW / 2, next_note = -NOTE_WINDOW / 2;
	std::vector<float> block(2 * 8192);
	std::vector<std::complex<float>> spectrum(WINDOW), note_spectrum(NOTE_WINDOW);
	source.seek(0);
	bool more = true;
	while (more) {
		if (stop && stop()) return false;
		const int n = source.read(block.data(), 8192);
		if (n > 0) {
			for (int i = 0; i < n; ++i) mono.push_back(0.5f * (block[size_t(2 * i)] + block[size_t(2 * i + 1)]));
		} else {
			more = false;
			mono.insert(mono.end(), NOTE_WINDOW, 0.0f);
		}
		const int64_t have = base + int64_t(mono.size());
		for (; next + WINDOW <= have; next += HOP) {
			const float *at = mono.data() + (next - base);
			for (int i = 0; i < WINDOW; ++i) spectrum[size_t(i)] = { at[i] * window[size_t(i)], 0 };
			fft(spectrum);
			for (int b = 0; b < BANDS; ++b) {
				float sum = 0;
				for (int k = from[size_t(b)]; k < from[size_t(b) + 1]; ++k) sum += std::norm(spectrum[size_t(k)]);
				heard.energy[size_t(b)].push_back(sum);
			}
		}
		for (; next_note + NOTE_WINDOW <= have; next_note += NOTE_HOP) {
			const float *at = mono.data() + (next_note - base);
			for (int i = 0; i < NOTE_WINDOW; ++i) note_spectrum[size_t(i)] = { at[i] * note_window[size_t(i)], 0 };
			fft(note_spectrum);
			std::array<float, 12> notes{};
			for (const share_t &one : shares) notes[size_t(one.note)] += one.share * std::sqrt(std::abs(note_spectrum[size_t(one.bin)]));
			std::array<float, SNURRA_EAR_BANDS> bands{};
			for (int b = 0; b < SNURRA_EAR_BANDS; ++b)
				for (int k = band_from[size_t(b)]; k < band_from[size_t(b) + 1]; ++k) bands[size_t(b)] += std::norm(note_spectrum[size_t(k)]);
			heard.notes.push_back(notes);
			heard.bands.push_back(bands);
		}
		const int64_t done = std::min(next, next_note) - base;
		if (done > 1 << 16) {
			mono.erase(mono.begin(), mono.begin() + std::ptrdiff_t(done));
			base += done;
		}
	}
	return true;
}

