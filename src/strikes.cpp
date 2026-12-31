/*
 * What is struck on each beat (strikes.h, project.md #genre).
 */
#include "snurra/strikes.h"

#include <QLoggingCategory>

#include <algorithm>
#include <cmath>
#include <complex>
#include <vector>

#include "snurra/beats.h"
#include "snurra/source.h"

Q_LOGGING_CATEGORY(strikes_log, "snurra.strikes", QtInfoMsg)

namespace {
constexpr size_t BANDS = size_t(SNURRA_STRIKE_BANDS);
constexpr double EDGE[BANDS + 1] = { 0, 200, 400, 800, 1600, 3200, 22000 };
constexpr double AROUND_S = 0.05, STRIKE_S = 0.05;
constexpr size_t SIZE = 4096;     /* the transform's, over twice a strike's length */
constexpr size_t FEWEST = 32;     /* beats, eight bars */

struct strike_t {
	double loud = 0;
	std::array<double, BANDS> share{};
};

/* One beat's, from its loudest sample on. Essentia has the transform as
 * long as the strike and both bands take the bin their edge falls in; the
 * finer bins here are taken as those wide ones lie. */
strike_t strike_of(const float *sound, const std::vector<float> &window, int rate) {
	std::vector<std::complex<float>> data(SIZE);
	for (size_t i = 0; i < window.size(); ++i) data[i] = sound[i] * window[i];
	snurra_fft(data);
	std::array<double, SIZE / 2 + 1> power{};
	strike_t out;
	for (size_t k = 0; k <= SIZE / 2; ++k) out.loud += power[k] = double(std::norm(data[k]));
	if (out.loud <= 0) return out;
	const double wide = double(rate) / double(window.size()), fine = double(rate) / double(SIZE);
	for (size_t b = 0; b < BANDS; ++b) {
		const double from = (std::round(EDGE[b] / wide) - 0.5) * wide, to = (std::round(EDGE[b + 1] / wide) + 0.5) * wide;
		const size_t last = std::min(SIZE / 2, size_t(to / fine));
		for (size_t k = size_t(std::max(0.0, std::ceil(from / fine))); k <= last; ++k) out.share[b] += power[k];
		out.share[b] /= out.loud;
	}
	return out;
}

/* The mean of `values`, their spread, their mean change from one to the
 * next and that change's turning about. */
struct moves_t {
	double mean = 0, spread = 0, change = 0, turning = 0;
};
moves_t moves_of(const std::vector<double> &values) {
	moves_t out;
	const size_t n = values.size();
	for (double v : values) out.mean += v / double(n);
	for (double v : values) out.spread += (v - out.mean) * (v - out.mean) / double(n);
	out.spread = std::sqrt(out.spread);
	for (size_t i = 1; i < n; ++i) out.change += std::abs(values[i] - values[i - 1]) / double(n - 1);
	for (size_t i = 2; i < n; ++i) out.turning += std::abs(values[i] - 2 * values[i - 1] + values[i - 2]) / double(n - 2);
	return out;
}

/* The numbers of the strikes [from, to). */
snurra_strikes_heard heard_of(const std::vector<strike_t> &strikes, size_t from, size_t to) {
	snurra_strikes_heard out;
	const size_t n = to > from ? to - from : 0;
	double loud = 0;
	for (size_t i = from; i < to; ++i) loud += strikes[i].loud;
	if (n < FEWEST || loud <= 0) {
		qCDebug(strikes_log, "%zu beats, %.3g in all: too little to say what is struck", n, loud);
		return out;
	}
	std::vector<double> values(n);
	for (size_t b = 0; b < BANDS; ++b) {
		for (size_t i = 0; i < n; ++i) values[i] = strikes[from + i].share[b];
		const moves_t its = moves_of(values);
		out.raw[b] = float(its.mean);
		out.raw[BANDS + b] = float(its.spread);
		out.raw[2 * BANDS + b] = float(its.change);
		out.raw[3 * BANDS + b] = float(its.turning);
	}
	for (size_t i = 0; i < n; ++i) values[i] = strikes[from + i].loud * double(n) / loud;
	const moves_t its = moves_of(values);
	std::nth_element(values.begin(), values.begin() + std::ptrdiff_t(n / 2), values.end());
	const double of[4] = { values[n / 2], its.change, its.turning, its.spread };
	for (size_t i = 0; i < 4; ++i) out.raw[4 * BANDS + i] = float(std::log(of[i] + 1e-3));
	out.known = true;
	qCDebug(strikes_log, "%zu beats struck: %.2f of each below 200 Hz, %.2f more or less from one to the next", n, double(out.raw[0]), double(out.raw[2 * BANDS]));
	return out;
}
}

std::vector<snurra_strikes_heard> snurra_hear_strikes(snurra_source &source, int rate, double first, double period, const std::vector<double> &parts,
                                                      const std::function<bool()> &stop) {
	std::vector<snurra_strikes_heard> out(1 + parts.size());
	if (rate < 8000 || !(period > 0.1) || !std::isfinite(first)) {
		qCDebug(strikes_log, "no beats to hear strikes at: first %.3f s, period %.3f s, rate %d", first, period, rate);
		return out;
	}
	const int64_t around = int64_t(AROUND_S * rate), length = int64_t(STRIKE_S * rate) / 2 * 2;
	if (size_t(length) > SIZE) return out;
	std::vector<float> window(size_t(length), 0.0f);
	for (size_t i = 0; i < window.size(); ++i) window[i] = float(0.5 - 0.5 * std::cos(2 * M_PI * double(i) / double(length - 1)));
	std::vector<strike_t> strikes;
	std::vector<double> when;
	/* The sound from frame `from` on, as far as a beat ahead wants it. */
	std::vector<float> block(2 * 4096), mono;
	int64_t from = 0;
	double beat = std::ceil((AROUND_S - first) / period);
	source.seek(0);
	for (;;) {
		if (stop && stop()) return out;
		const int n = source.read(block.data(), 4096);
		if (n <= 0) break;
		for (int i = 0; i < n; ++i) mono.push_back(0.5f * (block[size_t(2 * i)] + block[size_t(2 * i + 1)]));
		for (;; ++beat) {
			const int64_t start = std::llround((first + beat * period) * rate) - around - from;
			if (start < 0) continue;
			if (start + 2 * around + length > int64_t(mono.size())) {
				const int64_t gone = std::min(start, int64_t(mono.size()));
				mono.erase(mono.begin(), mono.begin() + gone);
				from += gone;
				break;
			}
			const float *sound = mono.data() + start;
			const float *loudest = std::max_element(sound, sound + 2 * around, [](float a, float b) { return std::abs(a) < std::abs(b); });
			strikes.push_back(strike_of(loudest, window, rate));
			when.push_back(first + beat * period);
		}
	}
	out[0] = heard_of(strikes, 0, strikes.size());
	auto place = [&when](double at) { return size_t(std::lower_bound(when.begin(), when.end(), at) - when.begin()); };
	for (size_t i = 0; i < parts.size(); ++i) out[1 + i] = heard_of(strikes, place(parts[i]), i + 1 < parts.size() ? place(parts[i + 1]) : strikes.size());
	return out;
}
