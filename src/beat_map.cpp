#include "snurra/beat_map.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QLoggingCategory>
#include <QMutex>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QThreadPool>

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>

#include "snurra/source.h"

Q_LOGGING_CATEGORY(beat_map_log, "snurra.beat_map", QtInfoMsg)

namespace {

constexpr int MAP_VERSION = 1;
constexpr int RATE = SNURRA_BEAT_MAP_RATE;

/* Onsets: a hundred looks a second. */
constexpr int HOP = 220, WINDOW = 1024;
constexpr double LOOKS = double(RATE) / HOP;
constexpr int BANDS = 7;
constexpr double BAND_FROM[BANDS + 1] = { 20, 110, 250, 600, 1500, 3500, 7000, 11025 };
/* Harmony: the notes told apart down to 65 Hz. */
constexpr int NOTE_HOP = 1024, NOTE_WINDOW = 4096;
/* How strongly a beat is held to come a beat after the last: the square of
 * the tempo's change, in log. Tried at 30, 100 and 300 on forty songs whose
 * bars are marked: 71, 73 and 74 in a hundred. */
constexpr double HOLD = 300;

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

struct heard_t {
	std::array<std::vector<float>, BANDS> energy;   /* a look */
	std::vector<std::array<float, 12>> notes;       /* a note look */
	std::vector<std::array<float, 2>> low;          /* and its energy at 60 to 120 Hz, and all of it */
};

/* The sound once through; false where it was stopped. */
bool hear(snurra_source &source, heard_t &heard, const std::function<bool()> &stop) {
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
	const int low_from = int(std::ceil(60.0 * NOTE_WINDOW / RATE)), low_to = int(std::ceil(120.0 * NOTE_WINDOW / RATE));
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
			float low = 0, all = 0;
			for (int k = 1; k < NOTE_WINDOW / 2; ++k) {
				const float power = std::norm(note_spectrum[size_t(k)]);
				all += power;
				if (k >= low_from && k < low_to) low += power;
			}
			heard.notes.push_back(notes);
			heard.low.push_back({ low, all });
		}
		const int64_t done = std::min(next, next_note) - base;
		if (done > 1 << 16) {
			mono.erase(mono.begin(), mono.begin() + std::ptrdiff_t(done));
			base += done;
		}
	}
	return true;
}

/* A band's rises over two looks, against the second around, a unit its own
 * spread. */
std::vector<float> rises_of(const std::vector<float> &energy) {
	const size_t n = energy.size();
	std::vector<float> rises(n, 0.0f);
	if (n < 8) return rises;
	std::vector<float> sorted = energy;
	const size_t high = std::min(n - 1, size_t(0.95 * double(n)));
	std::nth_element(sorted.begin(), sorted.begin() + std::ptrdiff_t(high), sorted.end());
	const double loud = double(sorted[high]) + 1e-9;
	std::vector<double> level(n), sum(n + 1, 0.0);
	for (size_t i = 0; i < n; ++i) level[i] = std::log10(1 + 1e4 * energy[i] / loud);
	std::vector<double> rise(n, 0.0);
	double squares = 0;
	for (size_t i = 1; i + 1 < n; ++i) rise[i] = std::max(0.0, level[i + 1] - level[i - 1]);
	for (size_t i = 0; i < n; ++i) {
		sum[i + 1] = sum[i] + rise[i];
		squares += rise[i] * rise[i];
	}
	const double mean = sum[n] / double(n), spread = std::sqrt(std::max(0.0, squares / double(n) - mean * mean)) + 1e-6;
	const size_t around = size_t(LOOKS / 2);
	for (size_t i = 0; i < n; ++i) {
		const size_t a = i > around ? i - around : 0, b = std::min(n, i + around + 1);
		rises[i] = float(std::max(0.0, rise[i] - (sum[b] - sum[a]) / double(b - a)) / spread);
	}
	return rises;
}

/* The tempo of what has no grid: how alike it is to itself a beat, two and
 * four later, drawn toward 118 a minute. In looks a beat. */
double tempo_of(const std::vector<float> &rises) {
	const size_t n = std::min(rises.size(), size_t(240 * LOOKS));
	double mean = 0;
	for (size_t i = 0; i < n; ++i) mean += rises[i] / double(n);
	const int most = int(4 * LOOKS) + 2;
	std::vector<double> alike(size_t(most), 0.0);
	for (int lag = 20; lag < most; ++lag) {
		double sum = 0;
		for (size_t i = 0; i + size_t(lag) < n; ++i) sum += (rises[i] - mean) * (rises[i + size_t(lag)] - mean);
		alike[size_t(lag)] = sum;
	}
	auto at = [&](double lag) {
		const int below = std::clamp(int(lag), 0, most - 2);
		const double part = lag - below;
		return (1 - part) * alike[size_t(below)] + part * alike[size_t(below) + 1];
	};
	double best = 0, found = 0;
	for (double bpm = 60; bpm < 200; bpm += 0.25) {
		const double beat = 60 / bpm * LOOKS, off = std::log2(bpm / 118) / 0.55;
		const double score = (at(beat) + 0.8 * at(2 * beat) + 0.6 * at(4 * beat)) * std::exp(-0.5 * off * off);
		if (score > best) {
			best = score;
			found = beat;
		}
	}
	return found;
}

/* The beats, each where the most rises come up to it, a beat after the
 * beat before as nearly as the music has it (Ellis, "Beat Tracking by
 * Dynamic Programming", 2007). In looks. */
std::vector<int> tracked(const std::vector<float> &rises, double beat) {
	const int n = int(rises.size()), least = int(0.6 * beat), most = int(1.5 * beat) + 1;
	std::vector<double> held(size_t(most - least + 1));
	for (int k = least; k <= most; ++k) {
		const double off = std::log(std::max(1, k) / beat);
		held[size_t(k - least)] = -HOLD * off * off;
	}
	std::vector<double> score(size_t(n), 0.0);
	std::vector<int> before(size_t(n), -1);
	for (int i = 0; i < n; ++i) {
		double best = 0;
		for (int k = least; k <= most && k <= i; ++k) {
			const double come = score[size_t(i - k)] + held[size_t(k - least)];
			if (come > best) {
				best = come;
				before[size_t(i)] = i - k;
			}
		}
		score[size_t(i)] = rises[size_t(i)] + best;
	}
	std::vector<int> beats;
	if (n <= most) return beats;
	int at = int(std::max_element(score.end() - most, score.end()) - score.begin());
	for (; at >= 0; at = before[size_t(at)]) beats.push_back(at);
	std::reverse(beats.begin(), beats.end());
	return beats;
}

/* Each beat where a straight line through the eight either side has it:
 * a player's tempo moves slower than one hit's hurry. */
std::vector<double> smoothed(const std::vector<int> &beats) {
	const int n = int(beats.size());
	std::vector<double> out(size_t(n), 0.0);
	for (int i = 0; i < n; ++i) {
		const int from = std::max(0, i - 8), to = std::min(n, i + 9);
		std::vector<int> steps;
		for (int k = from + 1; k < to; ++k) steps.push_back(beats[size_t(k)] - beats[size_t(k) - 1]);
		std::nth_element(steps.begin(), steps.begin() + std::ptrdiff_t(steps.size() / 2), steps.end());
		const double step = steps[steps.size() / 2];
		std::vector<double> rest;
		for (int k = from; k < to; ++k) rest.push_back(beats[size_t(k)] - step * k);
		std::vector<double> middle = rest;
		std::nth_element(middle.begin(), middle.begin() + std::ptrdiff_t(middle.size() / 2), middle.end());
		const double centre = middle[middle.size() / 2];
		double sx = 0, sy = 0, sxx = 0, sxy = 0, count = 0;
		for (int k = from; k < to; ++k) {
			if (std::abs(rest[size_t(k - from)] - centre) >= 0.25 * step) continue;   /* a stray */
			const double x = k - i, y = beats[size_t(k)];
			sx += x, sy += y, sxx += x * x, sxy += x * y, ++count;
		}
		const double det = count * sxx - sx * sx;
		out[size_t(i)] = count > 3 && det > 0 ? (sxx * sy - sx * sxy) / det : beats[size_t(i)];
		if (i > 0) out[size_t(i)] = std::max(out[size_t(i)], out[size_t(i) - 1] + 1);
	}
	return out;
}

float most_at(const std::vector<float> &rises, double place, int around) {
	const int middle = int(std::lround(place));
	float most = 0;
	for (int i = std::max(0, middle - around); i <= std::min(int(rises.size()) - 1, middle + around); ++i) most = std::max(most, rises[size_t(i)]);
	return most;
}

/*
 * Which beat begins a bar: what sits on a bar's four beats, learned from
 * the 523 clips in four time of the Ballroom set, their bars marked by
 * hand -- 85 in a hundred right on clips left out, 98 in the surer half.
 * A row for each beat counted from the one tried; a column for how far the
 * notes are from those of the one, two and four beats before, and for what
 * rises at 20 to 110 Hz, to 250, at 600 to 3500 and over 7000, and how far
 * the bass moved. Each over all its beats in units of its own spread.
 */
constexpr int TOLD = 8;
constexpr double SITS[4][TOLD] = {
	{ 0.9037, 1.4354, -0.5510, 0.7125, 0.0347, 0.7791, -0.0012, -0.0363 },
	{ -1.0322, -0.2378, -0.0085, -0.6691, -0.1458, 0.4172, -0.1853, 0.2484 },
	{ 0.5515, -1.2766, -0.1614, 0.2382, -0.2321, -0.8000, -0.0018, -0.1314 },
	{ -0.4229, 0.0790, 0.7209, -0.2815, 0.3433, -0.3963, 0.1884, -0.0807 },
};

void bars_of(const heard_t &heard, const std::array<std::vector<float>, BANDS> &rises, const std::vector<double> &beats, int &one, double &sure) {
	const int n = int(beats.size()) - 1;
	one = 0;
	sure = 0;
	if (n < 16 || heard.notes.empty()) return;
	const double looks = double(RATE) / NOTE_HOP;
	std::vector<std::array<double, 12>> notes(size_t(n), std::array<double, 12>{});
	std::vector<double> low(size_t(n), 0.0);
	for (int i = 0; i < n; ++i) {
		const int last = int(heard.notes.size()) - 1;
		auto mean = [&](int from, int to, auto &&add) {
			from = std::clamp(from, 0, last);
			to = std::clamp(to, from + 1, last + 1);
			for (int k = from; k < to; ++k) add(k, 1.0 / (to - from));
		};
		mean(int(beats[size_t(i)] * looks + 0.8), int(beats[size_t(i) + 1] * looks), [&](int k, double share) {
			for (int note = 0; note < 12; ++note) notes[size_t(i)][size_t(note)] += share * heard.notes[size_t(k)][size_t(note)];
		});
		double power = 0, length = 1e-6;
		mean(int(beats[size_t(i)] * looks + 0.5), int(beats[size_t(i) + 1] * looks + 0.5), [&](int k, double share) { power += share * heard.low[size_t(k)][0]; });
		low[size_t(i)] = std::log10(power + 1e-6);
		for (double v : notes[size_t(i)]) length += v * v;
		for (double &v : notes[size_t(i)]) v /= std::sqrt(length);
	}
	std::array<std::vector<double>, TOLD> told;
	for (std::vector<double> &row : told) row.assign(size_t(n), 0.0);
	const int apart[3] = { 1, 2, 4 };
	for (int i = 1; i < n; ++i) {
		for (int w = 0; w < 3; ++w) {
			std::array<double, 12> was{}, is{};
			const int from = std::max(0, i - apart[w]), to = std::min(n, i + apart[w]);
			for (int k = from; k < i; ++k)
				for (size_t note = 0; note < 12; ++note) was[note] += notes[size_t(k)][note] / (i - from);
			for (int k = i; k < to; ++k)
				for (size_t note = 0; note < 12; ++note) is[note] += notes[size_t(k)][note] / (to - i);
			double sum = 0;
			for (size_t note = 0; note < 12; ++note) sum += (is[note] - was[note]) * (is[note] - was[note]);
			told[size_t(w)][size_t(i)] = std::sqrt(sum);
		}
		told[7][size_t(i)] = std::abs(low[size_t(i)] - low[size_t(i) - 1]);
	}
	for (int i = 0; i < n; ++i) {
		const double place = beats[size_t(i)] * LOOKS;
		told[3][size_t(i)] = most_at(rises[0], place, 2);
		told[4][size_t(i)] = most_at(rises[1], place, 2);
		told[5][size_t(i)] = most_at(rises[3], place, 2) + most_at(rises[4], place, 2);
		told[6][size_t(i)] = most_at(rises[6], place, 2);
	}
	double by[TOLD][4] = {};
	for (int t = 0; t < TOLD; ++t) {
		const std::vector<double> &row = told[size_t(t)];
		double mean = 0, squares = 0;
		for (double v : row) mean += v / n;
		for (double v : row) squares += (v - mean) * (v - mean) / n;
		const double spread = std::sqrt(squares) + 1e-9;
		int count[4] = {};
		for (int i = 0; i < n; ++i) ++count[i % 4], by[t][i % 4] += (row[size_t(i)] - mean) / spread;
		for (int p = 0; p < 4; ++p) by[t][p] /= std::max(1, count[p]);
	}
	double likely[4] = {};
	for (int p = 0; p < 4; ++p)
		for (int s = 0; s < 4; ++s)
			for (int t = 0; t < TOLD; ++t) likely[p] += SITS[s][t] * by[t][(p + s) % 4];
	one = int(std::max_element(likely, likely + 4) - likely);
	double next = -1e9;
	for (int p = 0; p < 4; ++p)
		if (p != one) next = std::max(next, likely[p]);
	sure = likely[one] - next;
}

}

double snurra_beat_map::beat_of(double seconds) const {
	if (at.size() < 2) return 0;
	const auto next = std::upper_bound(at.begin(), at.end(), seconds);
	const size_t i = size_t(std::clamp<std::ptrdiff_t>(next - at.begin() - 1, 0, std::ptrdiff_t(at.size()) - 2));
	return double(i) + (seconds - at[i]) / (at[i + 1] - at[i]);
}

double snurra_beat_map::time_of(double beat) const {
	if (at.size() < 2) return 0;
	const size_t i = size_t(std::clamp(std::floor(beat), 0.0, double(at.size()) - 2));
	return at[i] + (beat - double(i)) * (at[i + 1] - at[i]);
}

snurra_beat_map snurra_find_beat_map(snurra_source &source, const snurra_beat_grid &grid, const std::function<bool()> &stop) {
	snurra_beat_map map;
	heard_t heard;
	if (!hear(source, heard, stop)) return map;
	std::array<std::vector<float>, BANDS> rises;
	for (size_t b = 0; b < BANDS; ++b) rises[b] = rises_of(heard.energy[b]);
	std::vector<float> all(rises[0].size(), 0.0f);
	for (const std::vector<float> &band : rises)
		for (size_t i = 0; i < all.size(); ++i) all[i] += band[i];
	if (double(all.size()) < 16 * LOOKS) return map;
	const bool known = grid.valid() && grid.rate > 0;
	const double beat = known ? grid.period / grid.rate * LOOKS : tempo_of(all);
	if (beat < 8) return map;
	std::vector<int> found = tracked(all, beat);
	if (found.size() < 16) return map;
	std::vector<double> beats = smoothed(found);
	/* How much rises on them, against the place between. */
	auto fit = [&](auto &&place, int count) {
		double best = 0;
		for (double off = -4; off <= 4; off += 0.5) {
			double sum = 0;
			for (int i = 0; i < count; ++i) {
				const double at = place(i) + off;
				const int below = int(std::floor(at));
				if (below < 0 || below + 1 >= int(all.size())) continue;
				sum += (1 - (at - below)) * all[size_t(below)] + (at - below) * all[size_t(below) + 1];
			}
			best = std::max(best, sum / std::max(1, count));
		}
		return best;
	};
	const double moving = fit([&](int i) { return beats[size_t(i)]; }, int(beats.size()));
	double mean = 0;
	for (float v : all) mean += double(v) / double(all.size());
	/* Noise and speech have rises as well, of no beat: on a song's, four
	 * times the mean and more. */
	if (moving < 1.8 * mean) {
		qCDebug(beat_map_log, "no beat: %.2f on the likeliest, %.2f all over", moving, mean);
		return map;
	}
	/* On the beat, and not halfway between, where a house track's open hat
	 * is: each band asked by itself, as the grid is (beats.cpp). */
	double sides = 0;
	for (const std::vector<float> &band : rises) {
		double on = 0, off = 0;
		for (size_t i = 0; i + 1 < beats.size(); ++i) {
			on += most_at(band, beats[i], 3);
			off += most_at(band, (beats[i] + beats[i + 1]) / 2, 3);
		}
		if (on + off > 0) sides += (on - off) / (on + off);
	}
	if (sides < 0) {
		for (size_t i = 0; i + 1 < beats.size(); ++i) beats[i] = (beats[i] + beats[i + 1]) / 2;
		beats.pop_back();
	}
	for (double &one : beats) one /= LOOKS;
	if (known) {
		const double period = grid.period / grid.rate;
		const double first = std::fmod(grid.first / grid.rate, period);
		const int count = int((double(all.size()) / LOOKS - first) / period);
		const double fixed = fit([&](int i) { return (first + i * period) * LOOKS; }, count);
		/* Beside the grid all along, if not on it, is no tempo of its own:
		 * the beats that keep within 25 ms of where they mostly stand to
		 * it. In songs played by people 8 to 43 in a hundred do; by a
		 * machine, from 60 up. */
		std::vector<double> apart;
		for (double one : beats) {
			const double at = (one - first) / period;
			apart.push_back((at - std::round(at)) * period);
		}
		std::vector<double> sorted = apart;
		std::nth_element(sorted.begin(), sorted.begin() + std::ptrdiff_t(sorted.size() / 2), sorted.end());
		const double usual = sorted[sorted.size() / 2];
		const double together = double(std::count_if(apart.begin(), apart.end(), [usual](double one) { return std::abs(one - usual) < 0.025; })) / double(apart.size());
		map.steady = fixed > 0.85 * moving || together > 0.6;
		qCDebug(beat_map_log, "on the grid's beats %.2f, on those that move %.2f, beside it %.2f: %s", fixed, moving, together, map.steady ? "steady" : "it moves");
		if (map.steady) {
			beats.clear();
			for (int i = 0; i < count; ++i) beats.push_back(first + i * period);
		}
	}
	map.at = beats;
	bars_of(heard, rises, beats, map.one, map.sure);
	qCInfo(beat_map_log, "%zu beats, %s; bars from beat %d, by %.1f", map.at.size(), map.steady ? "steady" : "moving", map.one, map.sure);
	return map;
}

namespace {
QString grid_said(const snurra_beat_grid &grid) {
	if (!grid.valid() || grid.rate <= 0) return QStringLiteral("-");
	return QStringLiteral("%1/%2").arg(std::llround(grid.period * 1e6 / grid.rate)).arg(std::llround(grid.first * 1e5 / grid.rate));
}

QString map_file(const QString &path, int audio_track) {
	return QFileInfo(snurra_kept_file()).absolutePath() + QStringLiteral("/beat-maps/") + snurra_kept_key(path, audio_track) + QStringLiteral(".txt");
}

QString ones_file() { return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/snurra/bars.ini"); }
}

bool snurra_cached_beat_map(const QString &path, int audio_track, const snurra_beat_grid &grid, snurra_beat_map &map) {
	QFile file(map_file(path, audio_track));
	if (!file.open(QIODevice::ReadOnly)) return false;
	const QList<QByteArray> lines = file.read(4 << 20).split('\n');
	if (lines.size() < 4 || lines[0] != "v" + QByteArray::number(MAP_VERSION) + ' ' + grid_said(grid).toLatin1() || lines[1] != snurra_kept_stamp(path).toUtf8()) return false;
	const QList<QByteArray> head = lines[2].split(' ');
	if (head.size() != 3) return false;
	map = {};
	map.steady = head[0] == "steady";
	map.one = std::clamp(head[1].toInt(), 0, 3);
	map.sure = head[2].toDouble();
	double at = 0;
	for (const QByteArray &one : lines[3].split(' ')) {
		if (one.isEmpty()) continue;
		const double step = one.toDouble() / 1e4;   /* each from the one before, in tenths of a millisecond */
		if (!map.at.empty() && step <= 0) return false;
		at += step;
		map.at.push_back(at);
	}
	return true;
}

void snurra_cache_beat_map(const QString &path, int audio_track, const snurra_beat_grid &grid, const snurra_beat_map &map) {
	const QString name = map_file(path, audio_track);
	QDir().mkpath(QFileInfo(name).absolutePath());
	QByteArray out = "v" + QByteArray::number(MAP_VERSION) + ' ' + grid_said(grid).toLatin1() + '\n' + snurra_kept_stamp(path).toUtf8() + '\n' + (map.steady ? "steady " : "moving ")
	                 + QByteArray::number(map.one) + ' ' + QByteArray::number(map.sure, 'f', 2) + '\n';
	qint64 before = 0;
	for (double at : map.at) {
		const qint64 now = std::llround(at * 1e4);
		out += QByteArray::number(now - before) + ' ';
		before = now;
	}
	out += '\n';
	QSaveFile file(name);
	if (!file.open(QIODevice::WriteOnly) || file.write(out) != out.size() || !file.commit()) qCWarning(beat_map_log, "the beats of %s could not be kept: %s", qUtf8Printable(path), qUtf8Printable(file.errorString()));
}

double snurra_kept_one(const QString &path, int audio_track) {
	bool number = false;
	const double at = QSettings(ones_file(), QSettings::IniFormat).value(snurra_kept_key(path, audio_track)).toDouble(&number);
	return number ? at : -1;
}

void snurra_keep_one(const QString &path, int audio_track, double seconds) {
	QSettings kept(ones_file(), QSettings::IniFormat);
	if (seconds < 0) kept.remove(snurra_kept_key(path, audio_track));
	else kept.setValue(snurra_kept_key(path, audio_track), QString::number(seconds, 'f', 4));
}

namespace {
struct maps_t {
	QMutex lock;
	QHash<QString, std::shared_ptr<const snurra_beat_map>> ready;   /* null: being made */
};
maps_t &maps() {
	static maps_t one;
	return one;
}

std::shared_ptr<const snurra_beat_map> made_now(const QString &path, int audio_track, const snurra_beat_grid &grid) {
	auto map = std::make_shared<snurra_beat_map>();
	if (snurra_cached_beat_map(path, audio_track, grid, *map)) return map;
	const auto stop = [] { return QCoreApplication::closingDown(); };
	const std::unique_ptr<snurra_source> source = snurra_open_source(path, SNURRA_BEAT_MAP_RATE, 0, stop);
	if (!source || source->stand_in()) return map;
	if (audio_track >= 0) source->choose_audio_track(audio_track);
	*map = snurra_find_beat_map(*source, grid, stop);
	/* A grid a person set is theirs, and kept to. */
	if (snurra_beat_grid hand = grid; map->valid() && !map->steady && grid.valid() && snurra_hand_over(path, audio_track, hand)) {
		const double period = grid.period / grid.rate, end = map->at.back();
		map->at.clear();
		for (double at = std::fmod(grid.first / grid.rate, period); at < end; at += period) map->at.push_back(at);
		map->steady = true;
		map->sure = 0;
	}
	if (!stop()) snurra_cache_beat_map(path, audio_track, grid, *map);
	return map;
}
}

std::shared_ptr<const snurra_beat_map> snurra_beat_map_of(const QString &path, int audio_track, const snurra_beat_grid &grid, bool wait) {
	/* What stays what it is: a live stream's beats are not there to be
	 * read ahead. */
	if (path.isEmpty() || !QFileInfo(path).isFile()) return nullptr;
	const QString key = snurra_kept_key(path, audio_track) + QLatin1Char(' ') + grid_said(grid);
	{
		QMutexLocker hold(&maps().lock);
		const auto known = maps().ready.constFind(key);
		if (known != maps().ready.constEnd() && (*known || !wait)) return *known;
		if (maps().ready.size() > 64) maps().ready.clear();
		maps().ready.insert(key, nullptr);
	}
	auto make = [path, audio_track, grid, key] {
		std::shared_ptr<const snurra_beat_map> map = made_now(path, audio_track, grid);
		QMutexLocker hold(&maps().lock);
		maps().ready.insert(key, map);
		return map;
	};
	if (wait) return make();
	QThreadPool::globalInstance()->start([make] { make(); });
	return nullptr;
}
