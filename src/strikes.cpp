/*
 * What is struck on each beat, and how sharply the sound moves (strikes.h,
 * project.md #genre).
 */
#include "snurra/strikes.h"

#include <QLoggingCategory>

#include <algorithm>
#include <cmath>
#include <complex>
#include <vector>

#include "snurra/beats.h"
#include "snurra/source.h"
#include "snurra/year.h"

Q_LOGGING_CATEGORY(strikes_log, "snurra.strikes", QtInfoMsg)

namespace {
constexpr size_t BANDS = size_t(SNURRA_STRIKE_BANDS);
constexpr double EDGE[BANDS + 1] = { 0, 200, 400, 800, 1600, 3200, 22000 };
constexpr double AROUND_S = 0.05, STRIKE_S = 0.05;
constexpr size_t SIZE = 4096;     /* the transform's, over twice a strike's length */
constexpr size_t FEWEST = 32;     /* beats, eight bars */
constexpr double WHOLE_S = 1e7;   /* longer than any file: every band's frame is kept */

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

/*
 * Where something begins, as Essentia's OnsetRate finds it: frames of 1024,
 * each half over the last, and of each two numbers -- how much lies high,
 * and how far its spectrum is from what the two before it lead to expect.
 * Either against its largest, the two together smoothed over five frames;
 * something begins where that stands over those five's median and a tenth of
 * their mean for two frames running at least.
 */
constexpr size_t ONSET_SIZE = 1024, ONSET_HOP = ONSET_SIZE / 2, ONSET_BINS = ONSET_SIZE / 2 + 1;
class onset_ear {
public:
	onset_ear() : m_data(ONSET_SIZE), m_window(ONSET_SIZE) {
		for (size_t i = 0; i < ONSET_SIZE; ++i) m_window[i] = float(0.5 - 0.5 * std::cos(2 * M_PI * double(i) / double(ONSET_SIZE - 1)));
	}

	void put(const float *mono, size_t frames) {
		m_rest.insert(m_rest.end(), mono, mono + frames);
		size_t at = 0;
		/* Two frames a transform, one in each half of the complex numbers. */
		for (; m_rest.size() - at >= ONSET_SIZE + ONSET_HOP; at += 2 * ONSET_HOP) {
			for (size_t i = 0; i < ONSET_SIZE; ++i) m_data[i] = { m_rest[at + i] * m_window[i], m_rest[at + ONSET_HOP + i] * m_window[i] };
			snurra_fft(m_data);
			for (size_t k = 0; k < ONSET_BINS; ++k) {
				const std::complex<float> p = m_data[k], q = std::conj(m_data[(ONSET_SIZE - k) % ONSET_SIZE]), d = p - q;
				m_first[k] = 0.5f * (p + q);
				m_second[k] = { 0.5f * d.imag(), -0.5f * d.real() };
			}
			hear(m_first);
			hear(m_second);
		}
		m_rest.erase(m_rest.begin(), m_rest.begin() + std::ptrdiff_t(at));
	}

	/* How many begin in a second of the frames [from, to). */
	double rate_of(size_t from, size_t to, int rate) const {
		to = std::min(to, m_high.size());
		if (to < from + 2) return 0;
		const size_t n = to - from;
		const float high = *std::max_element(m_high.begin() + std::ptrdiff_t(from), m_high.begin() + std::ptrdiff_t(to));
		const float strange = *std::max_element(m_strange.begin() + std::ptrdiff_t(from), m_strange.begin() + std::ptrdiff_t(to));
		auto both = [&](size_t i) { return (high > 0 ? m_high[from + i] / high : 0) + (strange > 0 ? m_strange[from + i] / strange : 0); };
		constexpr size_t OVER = 5;
		constexpr float SILENT = 0.02f * 2, PROPORTION = 0.1f;
		std::array<float, OVER> last{};
		std::vector<bool> stands(n + 1, false);
		for (size_t i = 1; i < n; ++i) {
			float smooth = 0;
			for (size_t back = 0; back < OVER && back <= i; ++back) smooth += both(i - back) / float(OVER);
			if (smooth < SILENT) smooth = 0;
			last[i % OVER] = smooth;
			std::array<float, OVER> sorted = last;
			std::sort(sorted.begin(), sorted.end());
			float mean = 0;
			for (float v : last) mean += v / float(OVER);
			stands[i] = smooth > sorted[OVER / 2] + PROPORTION * mean;
		}
		size_t begun = 0;
		for (size_t i = 1; i < n; ++i) begun += stands[i] && !stands[i - 1] && (i + 1 == n || stands[i + 1]);
		return double(begun) * rate / double(n * ONSET_HOP);
	}

private:
	using spectrum_t = std::array<std::complex<float>, ONSET_BINS>;

	/* What is expected of a bin is as strong as it was, and turned on from
	 * there by as much as it last turned. */
	void hear(const spectrum_t &now) {
		float high = 0, strange = 0;
		for (size_t k = 0; k < ONSET_BINS; ++k) {
			const float strong = std::sqrt(now[k].real() * now[k].real() + now[k].imag() * now[k].imag());
			const std::complex<float> way = strong > 0 ? now[k] / strong : std::complex<float>(1, 0);
			const std::complex<float> twice = times(m_way[k], m_way[k]), expected = times(twice, std::conj(m_way_before[k]));
			const float re = now[k].real() - m_strong[k] * expected.real(), im = now[k].imag() - m_strong[k] * expected.imag();
			high += float(k) * strong;
			strange += std::sqrt(re * re + im * im);
			m_way_before[k] = m_way[k];
			m_way[k] = way;
			m_strong[k] = strong;
		}
		m_high.push_back(high);
		m_strange.push_back(strange);
	}
	/* By hand, as std::complex checks for infinities each time. */
	static std::complex<float> times(std::complex<float> a, std::complex<float> b) { return { a.real() * b.real() - a.imag() * b.imag(), a.real() * b.imag() + a.imag() * b.real() }; }
	static spectrum_t ahead() {
		spectrum_t all;
		all.fill({ 1, 0 });
		return all;
	}

	std::vector<std::complex<float>> m_data;
	std::vector<float> m_window, m_rest, m_high, m_strange;
	spectrum_t m_first{}, m_second{}, m_way = ahead(), m_way_before = ahead();
	std::array<float, ONSET_BINS> m_strong{};
};

/* How sharply the bands' frames [from, to) move, and `onsets` a second. */
void hear_sharp(const std::vector<std::vector<float>> &bands, size_t from, size_t to, double onsets, snurra_strikes_heard &out) {
	constexpr size_t N = size_t(SNURRA_SHARP_BANDS), FEWEST_FRAMES = 400;   /* as the year's */
	if (bands.size() != N) return;
	to = std::min(to, bands[0].size());
	const size_t n = to > from ? to - from : 0;
	double sum = 0;
	std::array<double, N> mean{};
	for (size_t b = 0; b < N; ++b) {
		for (size_t i = from; i < to; ++i) mean[b] += double(bands[b][i]) / double(n);
		sum += mean[b];
	}
	if (n < FEWEST_FRAMES || sum < 1e-6) {
		qCDebug(strikes_log, "%zu frames of %.3g in all: too little to say how sharply it moves", n, sum);
		return;
	}
	for (size_t b = 0; b < N; ++b) {
		const std::vector<float> &band = bands[b];
		double turning = 0, square = 0;
		for (size_t i = from + 2; i < to; ++i) {
			const double turn = std::abs(double(band[i]) - 2 * double(band[i - 1]) + double(band[i - 2]));
			turning += turn / double(n - 2);
			square += turn * turn / double(n - 2);
		}
		const double loudest = double(*std::max_element(band.begin() + std::ptrdiff_t(from), band.begin() + std::ptrdiff_t(to)));
		const double of[3] = { turning, std::sqrt(std::max(0.0, square - turning * turning)), loudest };
		for (size_t k = 0; k < 3; ++k) out.sharp[k * N + b] = float(std::log(of[k] / sum + 1e-12) - std::log(mean[b] / sum + 1e-12));
	}
	out.sharp[3 * N] = float(onsets);
	out.sharp_known = true;
	qCDebug(strikes_log, "%zu frames, %.2f things begun a second", n, onsets);
}
}

std::vector<snurra_strikes_heard> snurra_hear_strikes(snurra_source &source, int rate, double first, double period, const std::vector<double> &parts,
                                                      const std::function<bool()> &stop) {
	std::vector<snurra_strikes_heard> out(1 + parts.size());
	if (rate < 8000) {
		qCDebug(strikes_log, "nothing heard at a rate of %d", rate);
		return out;
	}
	const bool beats = period > 0.1 && std::isfinite(first);
	if (!beats) qCDebug(strikes_log, "no beats to hear strikes at: first %.3f s, period %.3f s", first, period);
	const int64_t around = int64_t(AROUND_S * rate), length = int64_t(STRIKE_S * rate) / 2 * 2;
	if (size_t(length) > SIZE) return out;
	std::vector<float> window(size_t(length), 0.0f);
	for (size_t i = 0; i < window.size(); ++i) window[i] = float(0.5 - 0.5 * std::cos(2 * M_PI * double(i) / double(length - 1)));
	std::vector<strike_t> strikes;
	std::vector<double> when;
	/* The sound from frame `from` on, as far as a beat ahead wants it. */
	std::vector<float> block(2 * 4096), mono;
	int64_t from = 0;
	double beat = beats ? std::ceil((AROUND_S - first) / period) : 0;
	snurra_band_ear bands(rate, WHOLE_S);
	onset_ear onsets;
	std::vector<float> here(4096);
	source.seek(0);
	for (;;) {
		if (stop && stop()) return out;
		const int n = source.read(block.data(), 4096);
		if (n <= 0) break;
		for (size_t i = 0; i < size_t(n); ++i) here[i] = 0.5f * (block[2 * i] + block[2 * i + 1]);
		bands.put(here.data(), size_t(n));
		onsets.put(here.data(), size_t(n));
		if (!beats) continue;
		mono.insert(mono.end(), here.begin(), here.begin() + n);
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
	/* All of it, then from each part's first second to the next one's. */
	for (size_t i = 0; i < out.size(); ++i) {
		const double start = i == 0 ? 0 : parts[i - 1], end = i == 0 || i == parts.size() ? WHOLE_S : parts[i];
		if (beats) {
			auto place = [&when](double at) { return size_t(std::lower_bound(when.begin(), when.end(), at) - when.begin()); };
			out[i] = heard_of(strikes, i == 0 ? 0 : place(start), place(end));
		}
		auto frame = [rate](double at, size_t hop) { return size_t(std::llround(at * rate / double(hop))); };
		hear_sharp(bands.frames(), frame(start, SNURRA_BAND_HOP), frame(end, SNURRA_BAND_HOP), onsets.rate_of(frame(start, ONSET_HOP), frame(end, ONSET_HOP), rate), out[i]);
	}
	return out;
}
