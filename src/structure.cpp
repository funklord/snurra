#include "snurra/sections.h"

#include <QLoggingCategory>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>

#include <algorithm>
#include <cmath>
#include <numeric>

#include "snurra/beat_map.h"
#include "snurra/ear.h"
#include "snurra/lyrics.h"
#include "snurra/source.h"

Q_LOGGING_CATEGORY(structure_log, "snurra.structure", QtInfoMsg)

namespace {

constexpr int KINDS = 5;   /* intro, verse, chorus, bridge, outro: the weights' columns */
constexpr snurra_section_kind KIND_OF[KINDS] = { SNURRA_INTRO, SNURRA_VERSE, SNURRA_CHORUS, SNURRA_BRIDGE, SNURRA_OUTRO };
#include "structure_weights.inc"

constexpr int BANDS = SNURRA_EAR_BANDS;
/* A set, not a tune: a table of likeness is this squared. */
constexpr int MOST_UNITS = 1500;

/* Two beats: how strong each note is against the track's own usual, and
 * how loud each band, in dB and against its own usual. */
struct unit_t {
	std::array<double, 12> notes{};
	std::array<double, BANDS> loud{};
	std::array<double, BANDS> shape{};
	double all = 0;
};

using table_t = std::vector<std::vector<float>>;

double dot(const std::array<double, 12> &a, const std::array<double, 12> &b) {
	double sum = 0;
	for (size_t i = 0; i < 12; ++i) sum += a[i] * b[i];
	return sum;
}

/* `units` of two beats, from beats in seconds. */
std::vector<unit_t> units_of(const snurra_heard &heard, const std::vector<double> &at) {
	const int n = int(at.size()) - 1, last = int(heard.notes.size()) - 1;
	std::vector<unit_t> units(size_t(std::max(0, n)));
	const double looks = double(SNURRA_EAR_RATE) / SNURRA_EAR_NOTE_HOP;
	for (int i = 0; i < n; ++i) {
		const int from = std::clamp(int(at[size_t(i)] * looks + 0.5), 0, last), to = std::clamp(int(at[size_t(i) + 1] * looks + 0.5), from + 1, last + 1);
		unit_t &one = units[size_t(i)];
		std::array<double, BANDS> power{};
		for (int k = from; k < to; ++k) {
			for (size_t note = 0; note < 12; ++note) one.notes[note] += heard.notes[size_t(k)][note] / double(to - from);
			for (size_t b = 0; b < BANDS; ++b) power[b] += heard.bands[size_t(k)][b] / double(to - from);
		}
		for (size_t b = 0; b < BANDS; ++b) one.loud[b] = 10 * std::log10(power[b] + 1e-7);
	}
	/* The notes as far from the track's own mean, a length of one. */
	auto to_length = [](std::array<double, 12> &notes) {
		const double length = std::sqrt(dot(notes, notes)) + 1e-6;
		for (double &one : notes) one /= length;
	};
	std::array<double, 12> mean{};
	for (unit_t &one : units) {
		to_length(one.notes);
		for (size_t i = 0; i < 12; ++i) mean[i] += one.notes[i] / n;
	}
	for (unit_t &one : units) {
		for (size_t i = 0; i < 12; ++i) one.notes[i] -= mean[i];
		to_length(one.notes);
	}
	for (size_t b = 0; b < BANDS; ++b) {
		std::vector<double> all;
		for (const unit_t &one : units) all.push_back(one.loud[b]);
		std::sort(all.begin(), all.end());
		const double place = 0.9 * double(all.size() - 1);
		const size_t below = size_t(place);
		const double high = all[below] + (place - double(below)) * (all[std::min(all.size() - 1, below + 1)] - all[below]);
		double sum = 0, squares = 0;
		for (unit_t &one : units) {
			one.loud[b] = std::max(one.loud[b], high - 40);
			sum += one.loud[b] / n;
		}
		for (const unit_t &one : units) squares += (one.loud[b] - sum) * (one.loud[b] - sum) / n;
		for (unit_t &one : units) one.shape[b] = (one.loud[b] - sum) / (std::sqrt(squares) + 1.5);
	}
	for (unit_t &one : units) {
		double power = 1e-9;
		for (double loud : one.loud) power += std::pow(10, loud / 10);
		one.all = 10 * std::log10(power);
	}
	return units;
}

/* How unlike what is on either side of each place is, `wide` units each
 * way, and how like itself each side (Foote, 2000); in its own spread. */
std::vector<double> novelty(const table_t &like, int wide) {
	const int n = int(like.size());
	std::vector<std::vector<double>> sum(size_t(n) + 1, std::vector<double>(size_t(n) + 1, 0.0));
	for (int i = 0; i < n; ++i)
		for (int j = 0; j < n; ++j) sum[size_t(i) + 1][size_t(j) + 1] = like[size_t(i)][size_t(j)] + sum[size_t(i)][size_t(j) + 1] + sum[size_t(i) + 1][size_t(j)] - sum[size_t(i)][size_t(j)];
	auto box = [&sum](int a, int b, int c, int d) {
		return (sum[size_t(b)][size_t(d)] - sum[size_t(a)][size_t(d)] - sum[size_t(b)][size_t(c)] + sum[size_t(a)][size_t(c)]) / std::max(1, (b - a) * (d - c));
	};
	std::vector<double> out(size_t(n) + 1, 0.0);
	for (int i = 1; i < n; ++i) {
		const int a = std::max(0, i - wide), b = std::min(n, i + wide);
		out[size_t(i)] = (box(a, i, a, i) + box(i, b, i, b)) / 2 - box(a, i, i, b);
	}
	std::vector<double> sorted = out;
	std::sort(sorted.begin(), sorted.end());
	const size_t half = sorted.size() / 2;
	const double middle = sorted.size() % 2 ? sorted[half] : (sorted[half - 1] + sorted[half]) / 2;
	double mean = 0, squares = 0;
	for (double one : out) mean += one / double(out.size());
	for (double one : out) squares += (one - mean) * (one - mean) / double(out.size());
	for (double &one : out) one = (one - middle) / (std::sqrt(squares) + 1e-9);
	return out;
}

/* Where the parts are cut: the places that differ most, parts of ten bars
 * or so liked best. The four shares, what a part costs and how it grows
 * with its length's distance from that were searched for on the 44 songs:
 * half of the marked places within three seconds on those left out, where
 * a cut each eight bars has a third. */
std::vector<int> cuts_of(const table_t &notes, const table_t &shapes) {
	const int n = int(notes.size());
	const std::vector<double> a = novelty(shapes, 4), b = novelty(shapes, 8), c = novelty(notes, 8), d = novelty(notes, 16);
	std::vector<double> best(size_t(n) + 1, -1e9);
	std::vector<int> from(size_t(n) + 1, 0);
	best[0] = 0;
	for (int end = 4; end <= n; ++end)
		for (int length = 4; length <= std::min(end, 64); ++length) {
			const size_t at = size_t(end - length);
			const double differs = at > 0 ? 0.7747 * a[at] + 0.2776 * b[at] + 0.8471 * c[at] + 0.5017 * d[at] : 0;
			const double is = best[at] + differs - 0.7435 - 0.7638 * std::abs(std::log2(length / 20.0));
			if (is > best[size_t(end)]) {
				best[size_t(end)] = is;
				from[size_t(end)] = int(at);
			}
		}
	std::vector<int> cuts{ n };
	while (cuts.back() > 0) cuts.push_back(from[size_t(cuts.back())]);
	std::reverse(cuts.begin(), cuts.end());
	return cuts;
}

/* Two parts played beside each other, the shorter from wherever in the
 * longer its harmony is most like it; and how they sound. */
double likeness(const table_t &notes, const table_t &shapes, int a, int a_end, int b, int b_end) {
	const int la = a_end - a, lb = b_end - b, shorter = std::min(la, lb);
	double best = -1;
	for (int off = -(la - shorter); off <= lb - shorter; ++off) {
		double sum = 0;
		for (int k = 0; k < shorter; ++k) sum += notes[size_t(a + k + std::max(0, -off))][size_t(b + k + std::max(0, off))];
		best = std::max(best, sum / shorter);
	}
	double sound = 0;
	for (int i = a; i < a_end; ++i)
		for (int j = b; j < b_end; ++j) sound += shapes[size_t(i)][size_t(j)];
	return 0.75 * best + 0.25 * sound / (la * lb);
}

std::vector<double> in_spreads(const std::vector<double> &values) {
	double mean = 0, squares = 0;
	for (double v : values) mean += v / double(values.size());
	for (double v : values) squares += (v - mean) * (v - mean) / double(values.size());
	std::vector<double> out;
	for (double v : values) out.push_back((v - mean) / (std::sqrt(squares) + 1e-6));
	return out;
}

/* What is sung in each part: how much of it, how much of that comes again
 * elsewhere and how often, and whether it is before the first word or after
 * the last. None for words too few to tell by. */
std::vector<std::array<double, 6>> sung_in(const std::vector<double> &times, const snurra_lyrics *lyrics) {
	std::vector<std::array<double, 6>> out(times.size() - 1, std::array<double, 6>{});
	if (!lyrics) return {};
	struct line_t {
		double from, to;
		QSet<QString> words;
		int again = 0;
	};
	static const QRegularExpression NOT_WORD(QStringLiteral("[^\\p{L}\\p{N}]+"));
	std::vector<line_t> lines;
	for (const snurra_lyric_line &line : lyrics->lines) {
		const QStringList words = line.text.toLower().remove(QLatin1Char('\'')).split(NOT_WORD, Qt::SkipEmptyParts);
		if (words.isEmpty()) continue;
		lines.push_back({ double(line.start_us) / 1e6, std::min(double(line.end_us) / 1e6, double(line.start_us) / 1e6 + 6), QSet<QString>(words.begin(), words.end()), 0 });
	}
	if (lines.size() < 6) return {};
	for (line_t &one : lines)
		for (const line_t &other : lines) {
			if (std::abs(other.from - one.from) <= 12) continue;
			const int least = int(std::min(one.words.size(), other.words.size()));
			const double share = least > 1 ? double((one.words & other.words).size()) / least : one.words == other.words ? 1 : 0;
			one.again += share > 0.75;
		}
	for (size_t k = 0; k + 1 < times.size(); ++k) {
		const double from = times[k], to = times[k + 1], long_ = std::max(0.1, to - from);
		double sung = 0, again = 0, any = 0;
		for (const line_t &one : lines) {
			const double part = std::max(0.0, std::min(to, one.to) - std::max(from, one.from));
			sung += part;
			again += part * std::min(3, one.again);
			any += one.again > 0 ? part : 0;
		}
		out[k] = { sung / long_, again / long_ / 3, any / long_, to < lines.front().from + 2 ? 1.0 : 0.0, from > lines.back().from - 2 ? 1.0 : 0.0, sung / long_ < 0.2 ? 1.0 : 0.0 };
	}
	return out;
}

/* All that is known of each part, a row each, as the weights have them. */
std::vector<std::vector<double>> things_of(const std::vector<unit_t> &units, const std::vector<int> &cuts, const std::vector<std::vector<double>> &like) {
	const size_t n = cuts.size() - 1;
	auto mean_of = [&](auto &&value) {
		std::vector<double> out;
		for (size_t k = 0; k < n; ++k) {
			double sum = 0;
			for (int i = cuts[k]; i < cuts[k + 1]; ++i) sum += value(units[size_t(i)]);
			out.push_back(sum / (cuts[k + 1] - cuts[k]));
		}
		return in_spreads(out);
	};
	auto shape = [](size_t from, size_t to) {
		return [from, to](const unit_t &unit) { return std::accumulate(unit.shape.begin() + std::ptrdiff_t(from), unit.shape.begin() + std::ptrdiff_t(to), 0.0) / double(to - from); };
	};
	const std::vector<double> sound[4] = { mean_of([](const unit_t &unit) { return unit.all; }), mean_of(shape(8, BANDS)), mean_of(shape(0, 3)), mean_of(shape(4, 8)) };
	std::vector<double> moves;
	for (size_t k = 0; k < n; ++k) {
		double sum = 0;
		for (int i = cuts[k] + 1; i < cuts[k + 1]; ++i)
			for (size_t b = 0; b < BANDS; ++b) sum += std::abs(units[size_t(i)].shape[b] - units[size_t(i) - 1].shape[b]);
		moves.push_back(sum / std::max(1, (cuts[k + 1] - cuts[k] - 1) * BANDS));
	}
	moves = in_spreads(moves);
	/* How much more alike than two parts of it usually are. */
	double mean = 0, squares = 0;
	const double pairs = double(std::max<size_t>(1, n * (n - 1)));
	for (size_t i = 0; i < n; ++i)
		for (size_t j = 0; j < n; ++j) mean += i != j ? like[i][j] / pairs : 0;
	for (size_t i = 0; i < n; ++i)
		for (size_t j = 0; j < n; ++j) squares += i != j ? (like[i][j] - mean) * (like[i][j] - mean) / pairs : 0;
	std::vector<std::vector<double>> things;
	const double whole = double(units.size());
	for (size_t k = 0; k < n; ++k) {
		std::vector<double> more(n), share(n);
		double total = 1e-9;
		for (size_t j = 0; j < n; ++j) {
			more[j] = j == k ? -9 : (like[k][j] - mean) / (std::sqrt(squares) + 1e-6);
			share[j] = j == k ? 0 : std::exp(1.5 * std::min(more[j], 3.0));
			total += share[j];
		}
		std::vector<double> sorted = more;
		std::sort(sorted.rbegin(), sorted.rend());
		const double middle = (cuts[k] + cuts[k + 1]) / 2.0 / whole, length = cuts[k + 1] - cuts[k];
		std::vector<double> row{ sound[0][k], sound[1][k], sound[2][k], sound[3][k], sorted[0], n > 2 ? sorted[1] : sorted[0], double(std::count_if(more.begin(), more.end(), [](double one) { return one > 1; })) / 3, moves[k],
			                     middle, (middle - 0.5) * (middle - 0.5) * 4, std::log2(length / 16) };
		for (const std::vector<double> &of : sound) {
			double theirs = 0;
			for (size_t j = 0; j < n; ++j) theirs += share[j] / total * of[j];
			row.push_back(theirs);
		}
		for (const std::vector<double> &of : sound) row.push_back(of[k] - (k + 1 < n ? of[k + 1] : 0));
		for (const std::vector<double> &of : sound) row.push_back(of[k] - (k > 0 ? of[k - 1] : 0));
		for (bool is : { k == 0, k + 1 == n, k == 1, k + 2 == n, middle < 0.08, middle > 0.92, true }) row.push_back(is ? 1 : 0);
		things.push_back(std::move(row));
	}
	return things;
}

template <size_t ROWS>
std::array<double, KINDS> likely(const std::vector<double> &row, const double (&weights)[ROWS][KINDS]) {
	std::array<double, KINDS> out{};
	for (size_t i = 0; i < std::min(row.size(), ROWS); ++i)
		for (size_t k = 0; k < KINDS; ++k) out[k] += row[i] * weights[i][k];
	const double most = *std::max_element(out.begin(), out.end());
	double sum = 0;
	for (double &one : out) sum += one = std::exp(one - most);
	for (double &one : out) one /= sum;
	return out;
}

/* The likeliest kinds in an order a song can have: an intro before all the
 * rest, an outro after it. */
std::vector<size_t> ordered(const std::vector<std::array<double, KINDS>> &kinds) {
	const size_t n = kinds.size();
	std::vector<size_t> middle;
	for (const auto &one : kinds) middle.push_back(size_t(std::max_element(one.begin() + 1, one.begin() + 4) - one.begin()));
	double best = -1e18;
	size_t intro = 0, outro = n;
	for (size_t i = 0; i <= n; ++i)
		for (size_t o = i; o <= n; ++o) {
			double sum = 0;
			for (size_t k = 0; k < n; ++k) sum += std::log(kinds[k][k < i ? 0 : k < o ? middle[k] : 4] + 1e-9);
			if (sum <= best) continue;
			best = sum;
			intro = i;
			outro = o;
		}
	for (size_t k = 0; k < n; ++k) middle[k] = k < intro ? 0 : k < outro ? middle[k] : 4;
	return middle;
}

/* Parts alike given one number, from the first on: the two most alike put
 * together while they are more so than not. */
std::vector<int> pattern_of(const std::vector<std::vector<double>> &like) {
	constexpr double ALIKE = 0.45;
	std::vector<std::vector<size_t>> groups;
	for (size_t i = 0; i < like.size(); ++i) groups.push_back({ i });
	while (groups.size() > 1) {
		double most = -1;
		size_t first = 0, second = 0;
		for (size_t a = 0; a < groups.size(); ++a)
			for (size_t b = a + 1; b < groups.size(); ++b) {
				double sum = 0;
				for (size_t i : groups[a])
					for (size_t j : groups[b]) sum += like[i][j];
				if (sum / double(groups[a].size() * groups[b].size()) > most) {
					most = sum / double(groups[a].size() * groups[b].size());
					first = a;
					second = b;
				}
			}
		if (most < ALIKE) break;
		groups[first].insert(groups[first].end(), groups[second].begin(), groups[second].end());
		groups.erase(groups.begin() + std::ptrdiff_t(second));
	}
	std::vector<int> of(like.size(), -1);
	for (size_t g = 0; g < groups.size(); ++g)
		for (size_t i : groups[g]) of[i] = int(g);
	std::vector<int> letters(groups.size(), -1);
	int next = 0;
	for (int &one : of) {
		if (letters[size_t(one)] < 0) letters[size_t(one)] = next++;
		one = letters[size_t(one)];
	}
	return of;
}

/* How far the tempo is from one all through: the middle half of what it is
 * over eight bars at a time, a share of it. */
double wanders(const snurra_beat_map &beats) {
	std::vector<double> lengths;
	for (size_t i = 32; i < beats.at.size(); i += 8) lengths.push_back(beats.at[i] - beats.at[i - 32]);
	if (lengths.size() < 4) return 1;
	std::sort(lengths.begin(), lengths.end());
	return (lengths[lengths.size() * 3 / 4] - lengths[lengths.size() / 4]) / lengths[lengths.size() / 2];
}

/* How often the bass goes for four bars or more, between two where it is
 * there: in songs marked by hand hardly one, in club tracks one to three. */
int bass_goes(const std::vector<unit_t> &units) {
	const int n = int(units.size()) / 4;
	std::vector<double> bass;
	for (int i = 0; i < n; ++i) {
		double sum = 0;
		for (int k = 4 * i; k < 4 * i + 4; ++k) {
			double power = 1e-9;
			for (size_t b = 0; b < 3; ++b) power += std::pow(10, units[size_t(k)].loud[b] / 10);
			sum += 10 * std::log10(power) / 4;
		}
		bass.push_back(sum);
	}
	if (bass.size() < 8) return 0;
	std::vector<double> sorted = bass;
	std::sort(sorted.begin(), sorted.end());
	const double loud = sorted[size_t(0.8 * double(sorted.size() - 1))];
	int times = 0, length = 0;
	bool been = false;
	for (double one : bass) {
		if (one < loud - 8) {
			++length;
			continue;
		}
		if (been && length >= 2) ++times;
		been = true;
		length = 0;
	}
	return times;
}

}

int snurra_structure::at(qint64 us) const {
	int in = -1;
	for (size_t i = 0; i < parts.size() && parts[i].at_us <= us; ++i) in = int(i);
	return in;
}

QString snurra_structure::pattern() const {
	QString letters;
	for (const snurra_section &one : parts) letters += QChar(char16_t(u'A' + one.like % 26));
	return letters;
}

snurra_structure snurra_find_structure(snurra_source &source, const snurra_beat_map &beats, const snurra_lyrics *words, double hook_s, const std::function<bool()> &stop) {
	snurra_structure found;
	snurra_heard heard;
	if (!snurra_hear(source, heard, stop) || heard.notes.empty()) return found;
	const double lasts = double(heard.notes.size()) * SNURRA_EAR_NOTE_HOP / SNURRA_EAR_RATE;
	/* Two beats at a time, from a bar's first; a beat and a bar as a
	 * likely tempo has them, where it was found at half or twice it. With
	 * no beat, a second. */
	std::vector<double> at;
	snurra_beat_grid grid;
	if (beats.valid()) {
		const double usual = (beats.at.back() - beats.at.front()) / double(beats.at.size() - 1);
		const double step = usual > 60.0 / 58 ? 1 : usual < 60.0 / 190 ? 4 : 2;
		for (double beat = beats.one % 2; beats.time_of(beat) < std::min(lasts, beats.at.back() + usual); beat += step) at.push_back(beats.time_of(beat));
		grid = { usual * SNURRA_EAR_RATE, beats.at.front() * SNURRA_EAR_RATE, 10, SNURRA_EAR_RATE };
	} else {
		for (double t = 0; t < lasts; t += 1) at.push_back(t);
	}
	const size_t n = at.size() > 1 ? at.size() - 1 : 0;
	const std::vector<unit_t> units = n > 0 ? units_of(heard, at) : std::vector<unit_t>();
	double loudest = -100;
	for (const unit_t &one : units) loudest = std::max(loudest, one.all);
	if (n < 32 || n > MOST_UNITS || loudest < 0) {
		/* Too short to have parts, a set whose tunes are its chapters, or
		 * silence: where its first beat is, if it has one. */
		if (loudest >= 0) found.parts = snurra_find_sections(source, SNURRA_EAR_RATE, grid, stop);
		if (n > MOST_UNITS && !found.parts.empty()) found.parts.resize(1);
		return found;
	}
	const int gone = bass_goes(units);
	const std::vector<std::array<double, 6>> any = sung_in({ 0, lasts }, words);
	const bool sung = !any.empty() && any[0][0] > 0.15;
	const double wander = beats.valid() ? wanders(beats) : 1;
	qCDebug(structure_log, "%zu times two beats, its bass goes %d times, its tempo wanders %.2f%%%s, %s", n, gone, 100 * wander, beats.steady ? " (one all through)" : "", sung ? "sung" : "no words known");
	/* A club track's tempo is a machine's: of eighteen here none whose bass
	 * goes wanders over 0.20 %, where the songs played by people whose bass
	 * rests through a verse begin at 0.54. */
	const bool machine = beats.steady || wander < 0.003;
	if (machine && gone >= (sung ? 2 : 1)) {
		snurra_beat_grid hooked = grid;
		if (hook_s >= 0) hooked.hook_at = hook_s * SNURRA_EAR_RATE;
		found.parts = snurra_find_sections(source, SNURRA_EAR_RATE, hooked, stop);
		/* A grid is as straight as its beats are not: each place to the
		 * beat it is nearest. */
		if (beats.valid())
			for (snurra_section &one : found.parts) one.at_us = std::llround(beats.time_of(std::round(beats.beat_of(one.at_us / 1e6))) * 1e6);
		if (std::any_of(found.parts.begin(), found.parts.end(), [](const snurra_section &one) { return one.kind == SNURRA_BREAKDOWN; })) {
			found.made = SNURRA_TRACK_CLUB;
			for (snurra_section &one : found.parts) {
				one.like = one.kind == SNURRA_DROP ? 1 : one.kind == SNURRA_BREAKDOWN ? 2 : one.kind == SNURRA_OUTRO ? 3 : one.kind == SNURRA_HOOK ? 1 : 0;
				one.energy = one.kind == SNURRA_DROP || one.kind == SNURRA_HOOK ? 1.0f : one.kind == SNURRA_BREAKDOWN ? 0.2f : 0.4f;
			}
			return found;
		}
		found.parts.clear();
	}
	if (stop && stop()) return found;
	table_t notes(n, std::vector<float>(n)), shapes(n, std::vector<float>(n));
	for (size_t i = 0; i < n; ++i)
		for (size_t j = 0; j < n; ++j) {
			notes[i][j] = float(dot(units[i].notes, units[j].notes));
			double apart = 0;
			for (size_t b = 0; b < BANDS; ++b) apart += (units[i].shape[b] - units[j].shape[b]) * (units[i].shape[b] - units[j].shape[b]) / BANDS;
			shapes[i][j] = float(std::exp(-apart));
		}
	const std::vector<int> cuts = cuts_of(notes, shapes);
	const size_t parts = cuts.size() - 1;
	std::vector<std::vector<double>> like(parts, std::vector<double>(parts, 1.0));
	for (size_t i = 0; i < parts; ++i)
		for (size_t j = i + 1; j < parts; ++j) like[i][j] = like[j][i] = likeness(notes, shapes, cuts[i], cuts[i + 1], cuts[j], cuts[j + 1]);
	if (stop && stop()) return found;
	const std::vector<std::vector<double>> things = things_of(units, cuts, like);
	std::vector<double> times;
	for (int cut : cuts) times.push_back(at[size_t(cut)]);
	const std::vector<std::array<double, 6>> said = sung ? sung_in(times, words) : std::vector<std::array<double, 6>>();
	const std::vector<int> letters = pattern_of(like);
	/* Each part's kind, and how sure of it. */
	std::vector<std::array<double, KINDS>> kinds;
	double sure = 0;
	for (size_t k = 0; k < parts; ++k) {
		std::vector<double> row = things[k];
		if (sung) row.insert(row.begin(), said[k].begin(), said[k].end());
		kinds.push_back(sung ? likely(row, BY_WORDS) : likely(row, BY_SOUND));
		sure += *std::max_element(kinds.back().begin(), kinds.back().end()) * (cuts[k + 1] - cuts[k]) / double(n);
	}
	/* Told by the sound alone it is right two times in three where it is
	 * half sure; less than that, or a machine's beat with no words known, the
	 * pattern is what can be said. */
	found.made = sung || (sure >= 0.5 && !machine) ? SNURRA_TRACK_SONG : SNURRA_TRACK_PARTS;
	std::vector<double> loud;
	for (size_t k = 0; k < parts; ++k) {
		double sum = 0;
		for (int i = cuts[k]; i < cuts[k + 1]; ++i) sum += units[size_t(i)].all;
		loud.push_back(sum / (cuts[k + 1] - cuts[k]));
	}
	const double most = *std::max_element(loud.begin(), loud.end());
	/* The first beat there is sound on. */
	double begins = at.front();
	for (size_t i = 0; i < n && units[i].all < loudest - 45; ++i) begins = at[i + 1];
	const std::vector<size_t> is = ordered(kinds);
	int last = 0;   /* how long the part before is, in units */
	for (size_t k = 0; k < parts; ++k) {
		snurra_section one;
		const int length = cuts[k + 1] - cuts[k];
		one.kind = found.made == SNURRA_TRACK_SONG ? KIND_OF[is[k]] : SNURRA_PART;
		one.like = letters[k];
		one.energy = float(std::clamp(1 - (most - loud[k]) / 12, 0.0, 1.0));
		one.at_us = std::llround(std::max(begins, times[k]) * 1e6);
		/* Going on as the one before it, it is the same part: alike, or either
		 * of the two under eight bars, or a kind there is one of at a time. */
		if (!found.parts.empty() && found.parts.back().kind == one.kind) {
			const bool told = one.kind == SNURRA_VERSE || one.kind == SNURRA_CHORUS || one.kind == SNURRA_PART;
			if (!told || found.parts.back().like == one.like || (one.kind != SNURRA_PART && std::min(last, length) < 16)) {
				last += length;
				continue;
			}
		}
		last = length;
		found.parts.push_back(one);
	}
	int count[SNURRA_SECTION_KINDS] = {};
	std::vector<int> of_letter(parts, 0);
	for (snurra_section &one : found.parts) one.number = one.kind == SNURRA_PART ? ++of_letter[size_t(one.like)] : ++count[one.kind];
	qCInfo(structure_log, "%s: %s", found.made == SNURRA_TRACK_SONG ? "a song" : "parts", qUtf8Printable(found.pattern()));
	return found;
}

std::vector<snurra_section> snurra_cues_of(const snurra_structure &structure) {
	const std::vector<snurra_section> &parts = structure.parts;
	if (int(parts.size()) <= SNURRA_SECTIONS_MOST) return parts;
	/* What a person would jump to first: where it begins, the first of each
	 * kind, and then the later drops and choruses, breakdowns and bridges,
	 * and verses, the earlier before the later. */
	std::vector<std::pair<int, size_t>> wanted;
	for (size_t i = 0; i < parts.size(); ++i) {
		const snurra_section &one = parts[i];
		const int again = one.number - 1;
		int late = 0;
		if (i == 0) late = -10;
		else if (one.kind == SNURRA_OUTRO) late = -2;
		else if (one.kind == SNURRA_HOOK) late = -1;
		else if (one.kind == SNURRA_DROP || one.kind == SNURRA_CHORUS) late = 3 * again;
		else if (one.kind == SNURRA_BREAKDOWN || one.kind == SNURRA_BRIDGE) late = 1 + 4 * again;
		else late = 1 + 5 * again;
		wanted.emplace_back(late, i);
	}
	std::stable_sort(wanted.begin(), wanted.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
	wanted.resize(SNURRA_SECTIONS_MOST);
	std::vector<size_t> kept;
	for (const auto &one : wanted) kept.push_back(one.second);
	std::sort(kept.begin(), kept.end());
	std::vector<snurra_section> cues;
	for (size_t i : kept) cues.push_back(parts[i]);
	return cues;
}
