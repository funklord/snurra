#include "snurra/key_net.h"

#include <QLoggingCategory>

#include <algorithm>
#include <cmath>
#include <cstring>

#include "snurra/beats.h"

Q_LOGGING_CATEGORY(key_net_log, "snurra.key", QtInfoMsg)

namespace {
/* KEY_NET_HEARS and KEY_NET_THINKS, the channels before and after the
 * octaves are laid together; the weights as whole numbers, a row of them
 * and its scale an answer. */
#include "key_weights.inc"

constexpr int WINDOW = 8192, STEP = WINDOW / 2;
constexpr int LOWEST = 28;   /* MIDI: E1, the first band's middle */
constexpr int NOTES = 72, OCTAVES = 6, THIRDS = 3, AROUND = 5;   /* a note's neighbours, two either side */
constexpr int H = KEY_NET_HEARS, K = KEY_NET_THINKS;
/* The frames answered together: two and two are averaged after the first
 * and the second sum, four and four of those after the third, so that each
 * sixteen are a stretch of their own, 5.5 s. */
constexpr int TOGETHER = 16;
constexpr float QUIETEST = 3.0f;   /* 60 dB under a frame's loudest, in twenties of dB */

typedef float four_t __attribute__((vector_size(16)));

/* to[i] += by * from[i], `n` a multiple of four. */
inline void add_times(float *to, const float *from, float by, int n) {
	const four_t factor = { by, by, by, by };
	for (int i = 0; i < n; i += 4) {
		four_t a, b;
		std::memcpy(&a, to + i, sizeof a);
		std::memcpy(&b, from + i, sizeof b);
		a += b * factor;
		std::memcpy(to + i, &a, sizeof a);
	}
}

/* `frames` rows of `size` averaged `n` at a time in place; how many are left. */
int average(std::vector<float> &rows, int frames, int size, int n) {
	int left = 0;
	for (int from = 0; from < frames; from += n, ++left) {
		const int many = std::min(n, frames - from);
		for (int i = 0; i < size; ++i) {
			float sum = 0;
			for (int f = 0; f < many; ++f) sum += rows[size_t((from + f) * size + i)];
			rows[size_t(left * size + i)] = sum / float(many);
		}
	}
	return left;
}

void upwards(float *values, int n) {
	for (int i = 0; i < n; ++i) values[i] = std::max(values[i], 0.0f);
}

/* Sums of `in` channels of NOTES notes, each with its AROUND neighbours:
 * silence past either end. */
void in_place(const float *from, int in, float *to, int out, const int8_t *weights, const float *scales, const float *offsets) {
	float padded[NOTES + AROUND - 1] = {};
	for (int o = 0; o < out; ++o) std::fill(to + o * NOTES, to + (o + 1) * NOTES, offsets[o]);
	for (int i = 0; i < in; ++i) {
		std::copy(from + i * NOTES, from + (i + 1) * NOTES, padded + AROUND / 2);
		for (int o = 0; o < out; ++o)
			for (int k = 0; k < AROUND; ++k) add_times(to + o * NOTES, padded + k, scales[o] * float(weights[(o * in + i) * AROUND + k]), NOTES);
	}
}

/* Sums of `in` channels of the twelve notes, each with all twelve from it
 * on, round the octave. */
void round_the_octave(const float *from, int in, float *to, int out, const int8_t *weights, const float *scales, const float *offsets) {
	float twice[24];
	for (int o = 0; o < out; ++o) std::fill(to + o * 12, to + (o + 1) * 12, offsets[o]);
	for (int i = 0; i < in; ++i) {
		std::copy(from + i * 12, from + (i + 1) * 12, twice);
		std::copy(from + i * 12, from + (i + 1) * 12, twice + 12);
		for (int o = 0; o < out; ++o)
			for (int k = 0; k < 12; ++k) add_times(to + o * 12, twice + k, scales[o] * float(weights[(o * in + i) * 12 + k]), 12);
	}
}
}

snurra_key_ear::snurra_key_ear(double rate) : m_window(size_t(WINDOW)), m_ring(size_t(WINDOW), 0.0f), m_first(size_t(WINDOW), 0.0f), m_spectrum(size_t(WINDOW)) {
	double sum = 0;
	for (int i = 0; i < WINDOW; ++i) {
		m_window[size_t(i)] = float(0.5 - 0.5 * std::cos(2 * M_PI * i / WINDOW));
		sum += double(m_window[size_t(i)]);
	}
	m_scale = float(2 / sum);
	/* A triangle a band, from the middle of the one under it to that of the
	 * one over it, and no narrower than a bin. */
	const double bin = rate / WINDOW;
	auto middle = [](int band) { return 440 * std::pow(2.0, (LOWEST + band / double(THIRDS) - 69) / 12); };
	for (int band = 0; band < BINS; ++band) {
		const double at = middle(band), under = std::max(at - middle(band - 1), bin), over = std::max(middle(band + 1) - at, bin);
		band_t one;
		one.from = std::clamp(int(std::ceil((at - under) / bin)), 0, WINDOW / 2);
		double all = 0;
		for (int k = one.from; k <= WINDOW / 2 && k * bin < at + over; ++k) {
			const double off = k * bin - at;
			one.weights.push_back(float(std::max(0.0, 1 - std::abs(off) / (off < 0 ? under : over))));
			all += double(one.weights.back());
		}
		for (float &weight : one.weights) weight = all > 0 ? float(double(weight) / all) : 0.0f;
		m_bands.push_back(std::move(one));
	}
	/* The first window stands about the first frame. */
	m_since = STEP;
}

void snurra_key_ear::add(float frame) {
	m_ring[size_t(m_at)] = frame;
	m_at = (m_at + 1) % WINDOW;
	++m_given;
	if (++m_since < WINDOW) return;
	m_since = WINDOW - STEP;
	hear();
}

/* Two windows to a transform, one its real part and one its imaginary,
 * which the spectrum's symmetry parts again. */
void snurra_key_ear::hear() {
	if (!m_holding) {
		for (int i = 0; i < WINDOW; ++i) m_first[size_t(i)] = m_ring[size_t((m_at + i) % WINDOW)] * m_window[size_t(i)];
		m_holding = true;
		return;
	}
	m_holding = false;
	for (int i = 0; i < WINDOW; ++i) m_spectrum[size_t(i)] = { m_first[size_t(i)], m_ring[size_t((m_at + i) % WINDOW)] * m_window[size_t(i)] };
	snurra_fft(m_spectrum);
	std::vector<float> first(size_t(WINDOW / 2 + 1)), second(size_t(WINDOW / 2 + 1));
	for (int k = 0; k <= WINDOW / 2; ++k) {
		const std::complex<float> x = m_spectrum[size_t(k)], y = std::conj(m_spectrum[size_t((WINDOW - k) % WINDOW)]);
		const std::complex<float> a = x + y, b = x - y;   /* twice each window's */
		first[size_t(k)] = 0.5f * std::sqrt(a.real() * a.real() + a.imag() * a.imag());
		second[size_t(k)] = 0.5f * std::sqrt(b.real() * b.real() + b.imag() * b.imag());
	}
	keep(first);
	keep(second);
}

void snurra_key_ear::keep(const std::vector<float> &magnitude) {
	for (const band_t &band : m_bands) {
		float sum = 0;
		for (size_t i = 0; i < band.weights.size(); ++i) sum += magnitude[size_t(band.from) + i] * band.weights[i];
		m_heard.push_back(uint8_t(std::clamp(std::lround((20 * std::log10(sum * m_scale + 1e-7f) + 100) * 2.2f), 0L, 255L)));
	}
}

void snurra_key_ear::finish() {
	if (m_given == 0) return;
	/* As many windows as steps begun, the last with silence after it; and
	 * one more of silence, not kept, where a pair wants its second. */
	const size_t frames = size_t(m_given / STEP + 1);
	while (m_heard.size() < frames * BINS) add(0);
	m_heard.resize(frames * BINS);
}

void snurra_key_ear::join(const snurra_key_ear &after) { m_heard.insert(m_heard.end(), after.m_heard.begin(), after.m_heard.end()); }

bool snurra_key_ear::likely(std::array<float, 24> &keys) const {
	keys.fill(0);
	const int frames = int(m_heard.size() / BINS);
	if (frames == 0) return false;
	/* In twenties of dB, nothing further under its frame's loudest than
	 * QUIETEST, the tune's mean taken out. */
	std::vector<float> floors;
	double sum = 0;
	for (int f = 0; f < frames; ++f) {
		const uint8_t *frame = m_heard.data() + size_t(f) * BINS;
		floors.push_back(float(*std::max_element(frame, frame + BINS)) / 44 - QUIETEST);
		for (int i = 0; i < BINS; ++i) sum += double(std::max(float(frame[i]) / 44, floors.back()));
	}
	const float mean = float(sum / (double(frames) * BINS));
	std::vector<std::array<float, 24>> said;
	std::vector<float> tells;
	std::vector<float> spectrum(size_t(TOGETHER * THIRDS * NOTES)), low(size_t(TOGETHER * H * NOTES)), high(low), folded(size_t(TOGETHER * K * 12)), turned(folded), answer(size_t(3 * 12));
	std::vector<float> wide(size_t(K * NOTES));
	for (int from = 0; from < frames; from += TOGETHER) {
		int n = std::min(TOGETHER, frames - from);
		for (int f = 0; f < n; ++f)
			for (int i = 0; i < BINS; ++i)
				spectrum[size_t((f * THIRDS + i % THIRDS) * NOTES + i / THIRDS)] = std::max(float(m_heard[size_t(from + f) * BINS + size_t(i)]) / 44, floors[size_t(from + f)]) - mean;
		for (int f = 0; f < n; ++f) in_place(&spectrum[size_t(f * THIRDS * NOTES)], THIRDS, &low[size_t(f * H * NOTES)], H, KEY_NET_A, KEY_NET_A_SCALE, KEY_NET_A_OFFSET);
		upwards(low.data(), n * H * NOTES);
		n = average(low, n, H * NOTES, 2);
		for (int f = 0; f < n; ++f) in_place(&low[size_t(f * H * NOTES)], H, &high[size_t(f * H * NOTES)], H, KEY_NET_B, KEY_NET_B_SCALE, KEY_NET_B_OFFSET);
		upwards(high.data(), n * H * NOTES);
		n = average(high, n, H * NOTES, 2);
		/* The octaves laid together, each at its own weight. */
		for (int f = 0; f < n; ++f)
			for (int k = 0; k < K; ++k) {
				float *note = wide.data() + k * NOTES;
				std::fill(note, note + NOTES, KEY_NET_C_OFFSET[k]);
				for (int h = 0; h < H; ++h) add_times(note, &high[size_t((f * H + h) * NOTES)], KEY_NET_C_SCALE[k] * float(KEY_NET_C[k * H + h]), NOTES);
				upwards(note, NOTES);
				float *twelve = &folded[size_t((f * K + k) * 12)];
				std::fill(twelve, twelve + 12, 0.0f);
				for (int octave = 0; octave < OCTAVES; ++octave) add_times(twelve, note + 12 * octave, KEY_NET_OCTAVE[k * OCTAVES + octave], 12);
			}
		for (int f = 0; f < n; ++f) round_the_octave(&folded[size_t(f * K * 12)], K, &turned[size_t(f * K * 12)], K, KEY_NET_D, KEY_NET_D_SCALE, KEY_NET_D_OFFSET);
		upwards(turned.data(), n * K * 12);
		average(turned, n, K * 12, 4);
		round_the_octave(turned.data(), K, folded.data(), K, KEY_NET_E, KEY_NET_E_SCALE, KEY_NET_E_OFFSET);
		upwards(folded.data(), K * 12);
		for (int o = 0; o < 3; ++o) {
			std::fill(&answer[size_t(o * 12)], &answer[size_t(o * 12)] + 12, KEY_NET_F_OFFSET[o]);
			for (int k = 0; k < K; ++k) add_times(&answer[size_t(o * 12)], &folded[size_t(k * 12)], KEY_NET_F_SCALE[o] * float(KEY_NET_F[o * K + k]), 12);
		}
		/* From E, the lowest note, to C. */
		std::array<float, 24> key;
		float telling = 0;
		for (int i = 0; i < 12; ++i) {
			key[size_t((i + LOWEST) % 12)] = answer[size_t(i)];
			key[size_t(12 + (i + LOWEST) % 12)] = answer[size_t(12 + i)];
			telling += answer[size_t(24 + i)] / 12;
		}
		said.push_back(key);
		tells.push_back(telling);
	}
	const float most = *std::max_element(tells.begin(), tells.end());
	double all = 0;
	for (float &one : tells) all += double(one = std::exp(one - most));
	for (size_t s = 0; s < said.size(); ++s)
		for (size_t k = 0; k < 24; ++k) keys[k] += float(double(tells[s]) / all) * said[s][k];
	const float best = *std::max_element(keys.begin(), keys.end());
	double whole = 0;
	for (float &one : keys) whole += double(one = std::exp(one - best));
	for (float &one : keys) one = float(double(one) / whole);
	const int first = int(std::max_element(keys.begin(), keys.end()) - keys.begin());
	qCDebug(key_net_log, "%d frames, %d stretches: %s by %.2f", frames, int(said.size()), qPrintable(snurra_key_name(first)), double(keys[size_t(first)]));
	return true;
}
