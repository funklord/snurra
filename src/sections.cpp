#include "snurra/sections.h"

#include <QCoreApplication>
#include <QLoggingCategory>
#include <QSettings>
#include <QStringList>

#include <algorithm>
#include <cmath>

#include "snurra/clock.h"
#include "snurra/source.h"

Q_LOGGING_CATEGORY(sections_log, "snurra.sections", QtInfoMsg)

namespace {
/* Raised when a track's parts would be found elsewhere than before. */
constexpr int SECTIONS_VERSION = 1;
constexpr int BAR = 4;
constexpr int RUN = 4;            /* bars a part lasts at the least */
constexpr double QUIET = -90;     /* dB, of silence */

double db_of(double power) { return power > 1e-9 ? 10 * std::log10(power) : QUIET; }

/* The value `share` of them are under. */
double at_share(std::vector<double> values, double share) {
	if (values.empty()) return QUIET;
	const size_t at = std::min(values.size() - 1, size_t(share * double(values.size())));
	std::nth_element(values.begin(), values.begin() + std::ptrdiff_t(at), values.end());
	return values[at];
}

/* The mean of `values` from `from` to `to`, what is outside left out. */
double mean(const std::vector<double> &values, int from, int to) {
	from = std::max(0, from);
	to = std::min(int(values.size()), to);
	double sum = 0;
	for (int i = from; i < to; ++i) sum += values[size_t(i)];
	return to > from ? sum / (to - from) : 0;
}
}

QString snurra_section::name() const {
	QString said;
	switch (kind) {
	case SNURRA_FIRST_BEAT: said = QCoreApplication::translate("snurra_section", "first beat"); break;
	case SNURRA_DROP: said = QCoreApplication::translate("snurra_section", "drop"); break;
	case SNURRA_BREAKDOWN: said = QCoreApplication::translate("snurra_section", "breakdown"); break;
	case SNURRA_HOOK: said = QCoreApplication::translate("snurra_section", "hook"); break;
	case SNURRA_OUTRO: said = QCoreApplication::translate("snurra_section", "outro"); break;
	}
	return number > 1 ? QStringLiteral("%1 %2").arg(said).arg(number) : said;
}

std::vector<snurra_section> snurra_find_sections(snurra_source &source, int rate, const snurra_beat_grid &grid, const std::function<bool()> &stop) {
	if (rate <= 0) return {};
	/* The beats, from the first at or after the start. */
	const double beat = grid.valid() ? grid.period * rate / std::max(1, grid.rate) : rate / 2.0;
	double first = grid.valid() ? grid.first * rate / std::max(1, grid.rate) : 0;
	first -= std::floor(first / beat) * beat;
	/* Each beat's power, all of it and its bass: under some 150 Hz, two
	 * poles, so a voice or a guitar is not taken for one. */
	std::vector<double> whole, bass;
	const double step = 1 - std::exp(-2 * M_PI * 150 / rate);
	double low = 0, lower = 0, sum = 0, low_sum = 0;
	int64_t frame = 0, counted = 0;
	double next = first > 0 ? first : beat;
	std::vector<float> some(2 * 4096);
	bool before_first = first > 0;
	source.seek(0);
	for (;;) {
		if (stop && stop()) return {};
		const int n = source.read(some.data(), 4096);
		if (n <= 0) break;
		for (int i = 0; i < n; ++i, ++frame) {
			if (double(frame) >= next) {
				/* What is before the grid's first beat is of no beat. */
				if (!before_first && counted > 0) {
					whole.push_back(db_of(sum / double(counted)));
					bass.push_back(db_of(low_sum / double(counted)));
				}
				before_first = false;
				sum = low_sum = 0;
				counted = 0;
				next += beat;
			}
			const double mono = 0.5 * (double(some[size_t(2 * i)]) + double(some[size_t(2 * i + 1)]));
			low += (mono - low) * step;
			lower += (low - lower) * step;
			sum += mono * mono;
			low_sum += lower * lower;
			++counted;
		}
	}
	const int beats = int(whole.size());
	if (beats < 8 * BAR) return {};
	/* How loud it gets: what a fifth of it is over. */
	const double loud = at_share(whole, 0.8), loud_bass = at_share(bass, 0.8);
	if (loud <= QUIET + 10) return {};
	auto time_of = [&](int at) { return qint64(std::llround((first + at * beat) / rate * 1e6)); };

	/* Bars that are full: the bass near what it gets to, the rest not far
	 * under. A bar here is four beats from the first, the track's own or
	 * not: the place is found to the beat after. */
	const int bars = beats / BAR;
	std::vector<bool> full(static_cast<size_t>(bars));
	for (int b = 0; b < bars; ++b)
		full[size_t(b)] = mean(bass, b * BAR, (b + 1) * BAR) > loud_bass - 7 && mean(whole, b * BAR, (b + 1) * BAR) > loud - 6;
	/* A part shorter than RUN is a fill or a stray hit, and the part it is
	 * in goes on: the shortest first, till none is left. */
	struct run_t {
		int from, to;
		bool full;
	};
	std::vector<run_t> runs;
	for (int b = 0; b < bars; ++b) {
		if (runs.empty() || runs.back().full != bool(full[size_t(b)])) runs.push_back({ b, b, bool(full[size_t(b)]) });
		runs.back().to = b + 1;
	}
	while (runs.size() > 1) {
		size_t least = 0;
		for (size_t i = 1; i < runs.size(); ++i)
			if (runs[i].to - runs[i].from < runs[least].to - runs[least].from) least = i;
		if (runs[least].to - runs[least].from >= RUN) break;
		runs[least].full = !runs[least].full;
		std::vector<run_t> joined;
		for (const run_t &one : runs) {
			if (!joined.empty() && joined.back().full == one.full) joined.back().to = one.to;
			else joined.push_back(one);
		}
		runs = joined;
	}
	/* The beat a change is greatest at, within a bar of `bar`'s start: the
	 * four beats after it against the four before, bass and all. */
	auto changes_at = [&](int bar, bool up) {
		int best = bar * BAR;
		double most = -1e9;
		for (int at = std::max(1, bar * BAR - BAR); at <= std::min(beats - 1, bar * BAR + BAR); ++at) {
			const double by = mean(bass, at, at + BAR) - mean(bass, at - BAR, at) + mean(whole, at, at + BAR) - mean(whole, at - BAR, at);
			if ((up ? by : -by) > most) {
				most = up ? by : -by;
				best = at;
			}
		}
		return best;
	};

	struct found_t {
		snurra_section_kind kind;
		int beat;
	};
	std::vector<found_t> found;
	int start = 0;
	/* A hat alone under a whole track is some 35 dB down. */
	while (start < beats && whole[size_t(start)] < loud - 45) ++start;
	if (start == beats) return {};
	found.push_back({ SNURRA_FIRST_BEAT, start });
	bool dropped = false;
	for (size_t i = 0; i < runs.size(); ++i) {
		if (runs[i].full) {
			/* Full from its first bar: the first beat is that place. */
			if (runs[i].from * BAR > start + BAR) found.push_back({ SNURRA_DROP, changes_at(runs[i].from, true) });
			dropped = true;
		} else if (dropped) {
			found.push_back({ i + 1 == runs.size() ? SNURRA_OUTRO : SNURRA_BREAKDOWN, changes_at(runs[i].from, false) });
		}
	}
	if (grid.hook_at >= 0 && grid.rate > 0) {
		const int hook = int(std::lround((grid.hook_at / grid.rate * rate - first) / beat));
		if (hook >= 0 && hook < beats && std::none_of(found.begin(), found.end(), [&](const found_t &one) { return std::abs(one.beat - hook) <= 2 * BAR; }))
			found.push_back({ SNURRA_HOOK, hook });
	}
	std::stable_sort(found.begin(), found.end(), [](const found_t &a, const found_t &b) { return a.beat < b.beat; });
	/* More than there is room for: the later breakdowns and drops go, the
	 * last of them first; the first of each, the hook and the outro stay. */
	while (int(found.size()) > SNURRA_SECTIONS_MOST) {
		auto extra = std::find_if(found.rbegin(), found.rend(), [](const found_t &one) { return one.kind == SNURRA_DROP || one.kind == SNURRA_BREAKDOWN; });
		if (extra == found.rend()) break;
		found.erase(std::next(extra).base());
	}
	std::vector<snurra_section> sections;
	int count[5] = {};
	for (const found_t &one : found) {
		snurra_section made;
		made.kind = one.kind;
		made.number = ++count[one.kind];
		made.at_us = time_of(one.beat);
		sections.push_back(made);
	}
	qCDebug(sections_log, "%d beats, loud at %.1f dB, %d parts full or not, %d places", beats, loud, int(runs.size()), int(sections.size()));
	return sections;
}

namespace {
QString grid_said(const snurra_beat_grid &grid) {
	if (!grid.valid() || grid.rate <= 0) return QStringLiteral("-");
	/* In microseconds, so one grid read at two rates is one. */
	return QStringLiteral("%1 %2").arg(std::llround(grid.period * 1e6 / grid.rate)).arg(std::llround(grid.first * 1e5 / grid.rate));
}
}

bool snurra_cached_sections(const QString &path, int audio_track, const snurra_beat_grid &grid, std::vector<snurra_section> &sections) {
	const QStringList kept = QSettings(snurra_kept_file(), QSettings::IniFormat).value(QStringLiteral("sections/") + snurra_kept_key(path, audio_track)).toStringList();
	if (kept.size() < 3 || kept.at(0) != QStringLiteral("v%1").arg(SECTIONS_VERSION) || kept.at(1) != snurra_kept_stamp(path) || kept.at(2) != grid_said(grid)) return false;
	sections.clear();
	for (int i = 3; i < kept.size() && int(sections.size()) < SNURRA_SECTIONS_MOST; ++i) {
		const QStringList parts = kept.at(i).split(QLatin1Char(' '));
		if (parts.size() != 3) continue;
		snurra_section one;
		one.kind = snurra_section_kind(std::clamp(parts.at(0).toInt(), int(SNURRA_FIRST_BEAT), int(SNURRA_OUTRO)));
		one.number = std::max(1, parts.at(1).toInt());
		one.at_us = std::max<qint64>(0, parts.at(2).toLongLong());
		sections.push_back(one);
	}
	return true;
}

void snurra_cache_sections(const QString &path, int audio_track, const snurra_beat_grid &grid, const std::vector<snurra_section> &sections) {
	QStringList kept{ QStringLiteral("v%1").arg(SECTIONS_VERSION), snurra_kept_stamp(path), grid_said(grid) };
	for (const snurra_section &one : sections) kept << QStringLiteral("%1 %2 %3").arg(int(one.kind)).arg(one.number).arg(one.at_us);
	QSettings(snurra_kept_file(), QSettings::IniFormat).setValue(QStringLiteral("sections/") + snurra_kept_key(path, audio_track), kept);
}

snurra_sections::snurra_sections(const QString &source, int audio_track, int rate, const snurra_beat_grid &grid,
                                 std::function<void(const std::vector<snurra_section> &)> done) {
	m_thread = std::thread([this, source, audio_track, rate, grid, done = std::move(done)] {
		const auto stopped = [this] { return m_stop.load(std::memory_order_relaxed); };
		std::unique_ptr<snurra_source> from = snurra_open_source(source, rate, 0, stopped);
		if (!from || from->stand_in()) {
			qCDebug(sections_log, "no parts looked for: %s does not open", qUtf8Printable(source));
			return;
		}
		if (audio_track >= 0) from->choose_audio_track(audio_track);
		const std::vector<snurra_section> sections = snurra_find_sections(*from, rate, grid, stopped);
		if (stopped()) return;
		snurra_cache_sections(source, audio_track, grid, sections);
		done(sections);
	});
}

snurra_sections::~snurra_sections() {
	m_stop = true;
	if (m_thread.joinable()) m_thread.join();
}
