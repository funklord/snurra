#include "snurra/year.h"

#include <QLoggingCategory>
#include <QStringList>

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <map>
#include <vector>

#include "snurra/genre.h"
#include "snurra/source.h"

Q_LOGGING_CATEGORY(year_log, "snurra.year", QtInfoMsg)

namespace {
#include "year_weights.inc"   /* BANDS, HIDDEN, CLASSES; MEAN, SCALE; IN, IN_BIAS; OUT, OUT_BIAS */

constexpr int WINDOW = 2048, HOP = SNURRA_BAND_HOP, ALL_BANDS = 27;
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

namespace {
std::array<int, ALL_BANDS + 1> edges_at(int rate) {
	std::array<int, ALL_BANDS + 1> edge{};
	for (int b = 0; b <= ALL_BANDS; ++b) edge[size_t(b)] = std::min(WINDOW / 2 + 1, int(std::lround(EDGE[b] * WINDOW / rate)));
	return edge;
}

std::vector<float> window_of() {
	std::vector<float> window(WINDOW);
	for (int i = 0; i < WINDOW; ++i) {
		const double t = double(i) / (WINDOW - 1);
		window[size_t(i)] = float(0.44959 - 0.49364 * std::cos(2 * M_PI * t) + 0.05677 * std::cos(4 * M_PI * t));
	}
	return window;
}

/* What of `mono` makes whole frames, two a transform, one in each half of
 * the complex numbers: each band's energy added to `bands`, and the sound
 * no later frame reaches back to taken off. */
void hear_frames(std::vector<float> &mono, const std::vector<float> &window, const std::array<int, ALL_BANDS + 1> &edge, std::vector<std::vector<float>> &bands) {
	std::vector<std::complex<float>> both(WINDOW);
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

/* Each band's energy, frame by frame. Empty where stopped. */
std::vector<std::vector<float>> band_frames(snurra_source &source, int rate, const std::function<bool()> &stop) {
	const std::array<int, ALL_BANDS + 1> edge = edges_at(rate);
	const std::vector<float> window = window_of();
	std::vector<std::vector<float>> bands(BANDS);
	std::vector<float> block(2 * 4096), mono;
	source.seek(0);
	for (;;) {
		if (stop && stop()) return {};
		const int n = source.read(block.data(), 4096);
		if (n <= 0) break;
		for (int i = 0; i < n; ++i) mono.push_back(0.5f * (block[size_t(2 * i)] + block[size_t(2 * i + 1)]));
		hear_frames(mono, window, edge, bands);
	}
	return bands;
}

/* The frames [from, to) as the network was taught to hear a track: each
 * band against its own mean, the means against their sum, so how loud it
 * is says nothing. */
snurra_bands_heard heard_of(const std::vector<std::vector<float>> &frames, size_t from, size_t to) {
	if (frames.size() != size_t(BANDS)) return {};
	to = std::min(to, frames[0].size());
	const size_t n = to > from ? to - from : 0;
	double sum = 0;
	std::array<double, BANDS> mean{};
	std::vector<float> band(n);
	for (size_t b = 0; b < size_t(BANDS); ++b) {
		band.assign(frames[b].begin() + std::ptrdiff_t(from), frames[b].begin() + std::ptrdiff_t(to));
		sum += mean[b] = mean_of(band);
	}
	if (n < 400 || sum < 1e-6) {
		qCDebug(year_log, "%zu frames of %.3g in all: too little to say a year or a genre by", n, sum);
		return {};
	}
	snurra_bands_heard out;
	out.known = true;
	std::vector<float> change(n - 1);
	for (size_t b = 0; b < size_t(BANDS); ++b) {
		band.assign(frames[b].begin() + std::ptrdiff_t(from), frames[b].begin() + std::ptrdiff_t(to));
		const double m = mean[b] / sum + 1e-12, scale = 1 / sum;
		for (size_t i = 1; i < n; ++i) change[i - 1] = std::abs(band[i] - band[i - 1]);
		const double change_mean = mean_of(change);
		const double deviation = std::sqrt(variance_of(band, mean[b])) * scale, change_deviation = std::sqrt(variance_of(change, change_mean)) * scale;
		std::nth_element(band.begin(), band.begin() + std::ptrdiff_t(n / 2), band.end());
		const double of[5] = { std::log(m), std::log(deviation + 1e-12) - std::log(m), std::log(double(band[n / 2]) * scale + 1e-12) - std::log(m),
			               std::log(change_mean * scale + 1e-12) - std::log(m), std::log(change_deviation + 1e-12) - std::log(m) };
		for (size_t k = 0; k < 5; ++k) out.raw[k * size_t(BANDS) + b] = float(of[k]);
	}
	return out;
}

/*
 * Where what it sounds like moves (year.h, project.md #sound-parts). A
 * step of PART_STEP seconds at a time, the bands of the PART_AROUND steps
 * either side of it too, seventy seconds: the network was taught on whole
 * tracks, and a window of a few bars hears one sound of a song -- its
 * break, its chorus -- and not the song. A step's value is the part's it is
 * in until another is clearly else (`apart`) PART_HELD steps running, as
 * alike as `same` says. A window reaching across a change hears both sides
 * blended -- a chord pad then a kick heard between as IDM, or the new
 * sound heard from its first ten seconds in where it is the louder -- so
 * where a part begins is then looked for again, with thirty seconds either
 * side of each place near it, as the place where those sound most like the
 * part before and the part after (`close`); a stretch under PART_SHORTEST
 * steps, longer than a window, is the one before's, the first one the
 * next's. Each part's first step; one, 0, where it is one throughout.
 */
constexpr int PART_STEP = 10, PART_AROUND = 3, PART_HELD = 3, PART_SHORTEST = 2 * PART_AROUND + 2;
/* A decade: the network tells an old sound from a new one and not a year
 * from the next; a steady track's windows stay within two or three. */
constexpr int YEAR_APART = 10;

template <typename value_t>
struct part_rules {
	std::function<bool(const value_t &part, const value_t &step)> apart;
	std::function<bool(const value_t &a, const value_t &b)> same;
	std::function<value_t(const std::vector<value_t> &)> of_part;   /* a part's, from its steps' */
	std::function<value_t(int from, int to)> heard;                  /* of the steps [from, to) */
	std::function<double(const value_t &part, const value_t &heard)> close;
};

template <typename value_t>
std::vector<int> parts_of(const std::vector<value_t> &steps, const value_t &whole, const part_rules<value_t> &rules) {
	const int n = int(steps.size());
	if (n < 2 * PART_SHORTEST) return { 0 };
	/* Each step's part, numbered; a part's value is of its steps so far. */
	std::vector<int> in(size_t(n), 0);
	int part = 0, wanted_for = 0;
	value_t now = whole;
	std::vector<value_t> its, wanted;
	for (int u = 0; u < n; ++u) {
		const value_t &here = steps[size_t(u)];
		if (!rules.apart(now, here)) {
			wanted_for = 0;
			wanted.clear();
			its.push_back(here);
			now = rules.of_part(its);
		} else if (wanted_for > 0 && rules.same(wanted.front(), here)) {
			++wanted_for;
			wanted.push_back(here);
		} else {
			wanted_for = 1;
			wanted = { here };
		}
		if (wanted_for >= PART_HELD) {
			++part;
			its = wanted;
			now = rules.of_part(its);
			for (int back = u - PART_HELD + 1; back < u; ++back) in[size_t(back)] = part;
			wanted_for = 0;
			wanted.clear();
		}
		in[size_t(u)] = part;
	}
	/* Runs of one part; one too short is the one before's, the first the
	 * next's. */
	auto longest_only = [n](const std::vector<int> &starts) {
		std::vector<int> kept;
		for (size_t r = 0; r < starts.size(); ++r) {
			const int end = r + 1 < starts.size() ? starts[r + 1] : n;
			if (end - starts[r] < PART_SHORTEST && !kept.empty()) continue;
			kept.push_back(starts[r]);
		}
		if (kept.size() >= 2 && kept[1] < PART_SHORTEST) kept.erase(kept.begin() + 1);
		return kept;
	};
	std::vector<int> raw;
	for (int u = 0; u < n; ++u)
		if (u == 0 || in[size_t(u)] != in[size_t(u - 1)]) raw.push_back(u);
	raw = longest_only(raw);
	std::vector<value_t> value;
	for (size_t r = 0; r < raw.size(); ++r) {
		const int end = r + 1 < raw.size() ? raw[r + 1] : n;
		value.push_back(rules.of_part(std::vector<value_t>(steps.begin() + raw[r], steps.begin() + end)));
	}
	/* Where each begins, looked for again from a window's length before
	 * to half of one after. */
	std::vector<int> starts{ 0 };
	for (size_t r = 1; r < raw.size(); ++r) {
		const int low = std::max(starts.back() + 1, raw[r] - 2 * PART_AROUND - 1);
		const int high = std::min(r + 1 < raw.size() ? raw[r + 1] - 1 : n - 1, raw[r] + PART_AROUND + 1);
		double best = -1e9;
		std::vector<int> tied;
		for (int c = low; c <= high; ++c) {
			const double score = rules.close(value[r - 1], rules.heard(c - PART_AROUND, c)) + rules.close(value[r], rules.heard(c, c + PART_AROUND));
			if (score > best + 1e-9) {
				best = score;
				tied = { c };
			} else if (score > best - 1e-9) {
				tied.push_back(c);
			}
		}
		starts.push_back(tied.empty() ? low : tied[(tied.size() - 1) / 2]);
	}
	const std::vector<int> firsts = longest_only(starts);
	if (raw.size() > 1) {
		QStringList said;
		for (size_t r = 0; r < raw.size(); ++r) said << QStringLiteral("%1 then %2").arg(raw[r]).arg(starts[r]);
		qCDebug(year_log, "parts from steps %s", qPrintable(said.join(QStringLiteral(", "))));
	}
	return firsts;
}
}

snurra_band_ear::snurra_band_ear(int rate, double keep_s)
: m_rate(std::max(8000, rate)), m_keep(size_t(std::max(1.0, keep_s) * m_rate / HOP)), m_window(window_of()), m_bands(BANDS) {}

void snurra_band_ear::put(const float *mono, size_t frames) {
	m_rest.insert(m_rest.end(), mono, mono + frames);
	hear_frames(m_rest, m_window, edges_at(m_rate), m_bands);
	/* Cut back a tenth at a time, not at every block. */
	if (m_bands[0].size() > m_keep + m_keep / 10)
		for (std::vector<float> &band : m_bands) band.erase(band.begin(), band.end() - std::ptrdiff_t(m_keep));
}

void snurra_band_ear::forget() {
	m_rest.clear();
	for (std::vector<float> &band : m_bands) band.clear();
}

snurra_bands_heard snurra_band_ear::heard() const {
	const size_t n = m_bands[0].size();
	return heard_of(m_bands, n > m_keep ? n - m_keep : 0, n);
}

snurra_bands_heard snurra_hear_bands(snurra_source &source, int rate, const std::function<bool()> &stop) {
	if (rate <= 0) return {};
	const std::vector<std::vector<float>> frames = band_frames(source, rate, stop);
	if (frames.empty()) return {};
	return heard_of(frames, 0, frames[0].size());
}

snurra_bands_parts snurra_hear_band_parts(snurra_source &source, int rate, const std::function<bool()> &stop) {
	snurra_bands_parts out;
	if (rate <= 0) return out;
	const std::vector<std::vector<float>> frames = band_frames(source, rate, stop);
	if (frames.empty()) return out;
	const size_t all = frames[0].size();
	out.whole = heard_of(frames, 0, all);
	if (!out.whole.known) return out;
	/* Frames a step: two each two hops. */
	const double per_step = double(PART_STEP) * rate / HOP;
	const int n = int(double(all) / per_step);
	if (n < 2 * PART_SHORTEST) {
		qCDebug(year_log, "%d s: too short to have parts", n * PART_STEP);
		return out;
	}
	auto frame_of = [&](int step) { return std::min(all, size_t(std::max(0.0, std::round(step * per_step)))); };
	auto heard_about = [&](int u) { return heard_of(frames, frame_of(u - PART_AROUND), frame_of(u + 1 + PART_AROUND)); };
	std::vector<snurra_year> years(size_t(std::max(0, n)));
	std::vector<int> families(size_t(std::max(0, n)), -1);
	for (int u = 0; u < n; ++u) {
		if (stop && stop()) return out;
		const snurra_bands_heard here = heard_about(u);
		years[size_t(u)] = snurra_year_of(here);
		const snurra_genre_found genre = snurra_genre_of_bands(here);
		families[size_t(u)] = genre.family;
		qCDebug(year_log, "from %d s: %d +-%d; %s", u * PART_STEP, years[size_t(u)].year, years[size_t(u)].spread, qUtf8Printable(genre.why));
	}
	auto from_s = [&](int step) { return step == 0 ? 0.0 : double(frame_of(step)) * HOP / rate; };
	auto ends = [&](const std::vector<int> &firsts, size_t i) { return i + 1 < firsts.size() ? frame_of(firsts[i + 1]) : all; };

	/* The years: a step clearly else where it is YEAR_APART from its
	 * part's mean. */
	part_rules<snurra_year> year_rules;
	year_rules.apart = [](const snurra_year &part, const snurra_year &step) { return step.year > 0 && part.year > 0 && std::abs(step.year - part.year) >= YEAR_APART; };
	year_rules.same = [](const snurra_year &a, const snurra_year &b) { return b.year > 0 && std::abs(a.year - b.year) < YEAR_APART; };
	year_rules.of_part = [](const std::vector<snurra_year> &its) {
		double sum = 0;
		int known = 0;
		for (const snurra_year &one : its)
			if (one.year > 0) sum += one.year, ++known;
		return known ? snurra_year{ int(std::lround(sum / known)), 0 } : snurra_year{};
	};
	year_rules.heard = [&](int from, int to) { return snurra_year_of(heard_of(frames, frame_of(from), frame_of(to))); };
	year_rules.close = [](const snurra_year &part, const snurra_year &heard) { return part.year > 0 && heard.year > 0 ? -std::abs(part.year - heard.year) / double(YEAR_APART) : -1.0; };
	const std::vector<int> year_firsts = parts_of(years, snurra_year_of(out.whole), year_rules);
	for (size_t i = 0; i < year_firsts.size(); ++i) {
		const snurra_year heard = snurra_year_of(heard_of(frames, frame_of(year_firsts[i]), ends(year_firsts, i)));
		if (heard.year <= 0) continue;
		/* Heard over all of it, as alike as the one before: the same part. */
		if (!out.years.empty() && std::abs(out.years.back().year.year - heard.year) < YEAR_APART) continue;
		out.years.push_back({ from_s(year_firsts[i]), heard });
	}
	if (out.years.size() < 2) out.years.clear();

	/* The genres: a step clearly else where it names a family, another
	 * than its part's; one naming none is no sign either way. */
	part_rules<int> genre_rules;
	genre_rules.apart = [](const int &part, const int &step) { return step >= 0 && step != part; };
	genre_rules.same = [](const int &a, const int &b) { return a == b; };
	genre_rules.of_part = [](const std::vector<int> &its) {
		std::map<int, int> count;
		for (int one : its) ++count[one];
		int best = -1, most = 0;
		for (const auto &[family, times] : count)
			if (times > most) best = family, most = times;
		return best;
	};
	genre_rules.heard = [&](int from, int to) { return snurra_genre_of_bands(heard_of(frames, frame_of(from), frame_of(to))).family; };
	genre_rules.close = [](const int &part, const int &heard) { return part == heard ? 1.0 : 0.0; };
	const std::vector<int> genre_firsts = parts_of(families, snurra_genre_of_bands(out.whole).family, genre_rules);
	for (size_t i = 0; i < genre_firsts.size(); ++i) {
		const snurra_bands_heard heard = heard_of(frames, frame_of(genre_firsts[i]), ends(genre_firsts, i));
		if (heard.known) out.genres.push_back({ from_s(genre_firsts[i]), heard });
	}
	if (out.genres.size() < 2) out.genres.clear();

	if (!out.years.empty() || !out.genres.empty()) {
		QStringList said;
		for (const snurra_year_part &part : out.years) said << QStringLiteral("%1 from %2 s").arg(part.year.year).arg(part.from, 0, 'f', 0);
		qCInfo(year_log, "what it sounds like moves within it: %s; %d parts of its genre to be named", said.isEmpty() ? "one year throughout" : qPrintable(said.join(QStringLiteral(", "))),
		       int(out.genres.size()));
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
