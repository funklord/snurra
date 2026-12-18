#include "snurra/year.h"

#include <QLoggingCategory>

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <vector>

#include "snurra/source.h"

Q_LOGGING_CATEGORY(year_log, "snurra.year", QtInfoMsg)

namespace {
#include "year_weights.inc"   /* BANDS, HIDDEN, CLASSES; MEAN, SCALE; IN, IN_BIAS; OUT, OUT_BIAS */

constexpr int WINDOW = 2048, HOP = 1024, ALL_BANDS = 27;
/* The Bark bands' edges, Hz, the first two halved as Essentia has them,
 * whose measurements these were taught on. */
constexpr double EDGE[ALL_BANDS + 1] = { 0, 50, 100, 150, 200, 300, 400, 510, 630, 770, 920, 1080, 1270, 1480, 1720, 2000, 2320, 2700, 3150, 3700, 4400, 5300, 6400, 7700, 9500, 12000, 15500, 20500 };

void fft(std::vector<std::complex<float>> &data) {
	const size_t n = data.size();
	for (size_t i = 1, j = 0; i < n; ++i) {
		size_t bit = n >> 1;
		for (; j & bit; bit >>= 1) j ^= bit;
		j ^= bit;
		if (i < j) std::swap(data[i], data[j]);
	}
	/* The turns of the one size there is, worked out once and not for each
	 * of a track's some twenty thousand transforms; and multiplied out by
	 * hand, as std::complex's own checks for infinities each time. */
	static const std::vector<std::complex<float>> turns = [] {
		std::vector<std::complex<float>> all(WINDOW / 2);
		for (size_t k = 0; k < all.size(); ++k) all[k] = std::polar(1.0f, float(-2 * M_PI * double(k) / WINDOW));
		return all;
	}();
	if (n != size_t(WINDOW)) return;
	for (size_t size = 2, step = n / 2; size <= n; size <<= 1, step >>= 1)
		for (size_t i = 0; i < n; i += size)
			for (size_t k = 0; k < size / 2; ++k) {
				const std::complex<float> a = data[i + k], c = data[i + k + size / 2], turn = turns[k * step];
				const std::complex<float> b(c.real() * turn.real() - c.imag() * turn.imag(), c.real() * turn.imag() + c.imag() * turn.real());
				data[i + k] = a + b;
				data[i + k + size / 2] = a - b;
			}
}

double mean_of(const std::vector<float> &values) {
	double sum = 0;
	for (float v : values) sum += v;
	return values.empty() ? 0 : sum / double(values.size());
}

double variance_of(const std::vector<float> &values, double mean) {
	double sum = 0;
	for (float v : values) sum += (v - mean) * (v - mean);
	return values.empty() ? 0 : sum / double(values.size());
}
}

snurra_bands_heard snurra_hear_bands(snurra_source &source, int rate, const std::function<bool()> &stop) {
	if (rate <= 0) return {};
	std::array<int, ALL_BANDS + 1> edge{};
	for (int b = 0; b <= ALL_BANDS; ++b) edge[size_t(b)] = std::min(WINDOW / 2 + 1, int(std::lround(EDGE[b] * WINDOW / rate)));
	std::vector<float> window(WINDOW);
	for (int i = 0; i < WINDOW; ++i) {
		const double t = double(i) / (WINDOW - 1);
		window[size_t(i)] = float(0.44959 - 0.49364 * std::cos(2 * M_PI * t) + 0.05677 * std::cos(4 * M_PI * t));
	}
	std::vector<std::vector<float>> bands(BANDS);
	std::vector<float> block(2 * 4096), mono;
	/* Two frames a transform, one in each half of the complex numbers. */
	std::vector<std::complex<float>> both(WINDOW);
	source.seek(0);
	for (;;) {
		if (stop && stop()) return {};
		const int n = source.read(block.data(), 4096);
		if (n <= 0) break;
		for (int i = 0; i < n; ++i) mono.push_back(0.5f * (block[size_t(2 * i)] + block[size_t(2 * i + 1)]));
		size_t at = 0;
		for (; mono.size() - at >= size_t(WINDOW + HOP); at += 2 * HOP) {
			for (size_t i = 0; i < size_t(WINDOW); ++i) both[i] = { mono[at + i] * window[i], mono[at + HOP + i] * window[i] };
			fft(both);
			for (int b = 0; b < BANDS; ++b) {
				float first = 0, second = 0;
				for (int k = edge[size_t(b)]; k < edge[size_t(b) + 1]; ++k) {
					const std::complex<float> p = both[size_t(k)], q = std::conj(both[size_t((WINDOW - k) % WINDOW)]);
					first += 0.25f * std::norm(p + q);
					second += 0.25f * std::norm(p - q);
				}
				bands[size_t(b)].push_back(first);
				bands[size_t(b)].push_back(second);
			}
		}
		mono.erase(mono.begin(), mono.begin() + std::ptrdiff_t(at));
	}
	const size_t frames = bands[0].size();
	double sum = 0;
	std::array<double, BANDS> mean{};
	for (size_t b = 0; b < size_t(BANDS); ++b) sum += mean[b] = mean_of(bands[b]);
	if (frames < 400 || sum < 1e-6) {
		qCDebug(year_log, "%zu frames of %.3g in all: too little to say a year or a genre by", frames, sum);
		return {};
	}
	/* As taught: each band against its own mean, the means against their
	 * sum, so how loud it is says nothing. */
	snurra_bands_heard out;
	out.known = true;
	for (size_t b = 0; b < size_t(BANDS); ++b) {
		std::vector<float> &band = bands[b];
		const double m = mean[b] / sum + 1e-12, scale = 1 / sum;
		std::vector<float> change(frames - 1);
		for (size_t i = 1; i < frames; ++i) change[i - 1] = std::abs(band[i] - band[i - 1]);
		const double change_mean = mean_of(change);
		const double deviation = std::sqrt(variance_of(band, mean[b])) * scale, change_deviation = std::sqrt(variance_of(change, change_mean)) * scale;
		std::nth_element(band.begin(), band.begin() + std::ptrdiff_t(frames / 2), band.end());
		const double of[5] = { std::log(m), std::log(deviation + 1e-12) - std::log(m), std::log(double(band[frames / 2]) * scale + 1e-12) - std::log(m),
			               std::log(change_mean * scale + 1e-12) - std::log(m), std::log(change_deviation + 1e-12) - std::log(m) };
		for (size_t k = 0; k < 5; ++k) out.raw[k * size_t(BANDS) + b] = float(of[k]);
	}
	return out;
}

snurra_year snurra_sounds_like(snurra_source &source, int rate, const std::function<bool()> &stop) {
	return snurra_year_of(snurra_hear_bands(source, rate, stop));
}

snurra_year snurra_year_of(const snurra_bands_heard &bands) {
	if (!bands.known) return {};
	std::array<float, 5 * BANDS> heard{};
	for (size_t i = 0; i < heard.size(); ++i) heard[i] = float(std::clamp((double(bands.raw[i]) - double(MEAN[i])) / double(SCALE[i]), -4.0, 4.0));
	std::array<double, CLASSES> said{};
	for (size_t h = 0; h < size_t(HIDDEN); ++h) {
		double v = double(IN_BIAS[h]);
		for (size_t i = 0; i < heard.size(); ++i) v += double(IN[h * heard.size() + i]) * double(heard[i]);
		if (v <= 0) continue;
		for (size_t c = 0; c < size_t(CLASSES); ++c) said[c] += v * double(OUT[c * size_t(HIDDEN) + h]);
	}
	double top = -1e9, all = 0, year = 0, square = 0;
	for (size_t c = 0; c < size_t(CLASSES); ++c) top = std::max(top, said[c] += double(OUT_BIAS[c]));
	for (double &v : said) all += v = std::exp(v - top);
	for (size_t c = 0; c < size_t(CLASSES); ++c) year += said[c] / all * (FIRST_YEAR + 5.0 * double(c));
	for (size_t c = 0; c < size_t(CLASSES); ++c) square += said[c] / all * std::pow(FIRST_YEAR + 5.0 * double(c) - year, 2);
	return { int(std::lround(year)), int(std::lround(std::sqrt(square))) };
}
