#include "snurra/sections.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QFileInfo>
#include <QHash>
#include <QMutex>
#include <QThreadPool>
#include <QLoggingCategory>
#include <QSettings>
#include <QStringList>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <mutex>

#include "snurra/beat_map.h"
#include "snurra/clock.h"
#include "snurra/ear.h"
#include "snurra/lyrics.h"
#include "snurra/source.h"
#include "snurra/app_state.h"

Q_LOGGING_CATEGORY(sections_log, "snurra.sections", QtInfoMsg)

namespace {
/* Raised when a track's parts would be found elsewhere than before. */
constexpr int SECTIONS_VERSION = 2;   /* 2: the way the track is made found first */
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
	case SNURRA_INTRO: said = QCoreApplication::translate("snurra_section", "intro"); break;
	case SNURRA_VERSE: said = QCoreApplication::translate("snurra_section", "verse"); break;
	case SNURRA_CHORUS: said = QCoreApplication::translate("snurra_section", "chorus"); break;
	case SNURRA_BRIDGE: said = QCoreApplication::translate("snurra_section", "bridge"); break;
	case SNURRA_PART: said = QCoreApplication::translate("snurra_section", "part %1").arg(QChar(char16_t(u'A' + like % 26))); break;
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
	std::vector<snurra_section> sections;
	int count[SNURRA_SECTION_KINDS] = {};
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

/* The words a track has now: found anew where they came since. */
static QString words_said(const QString &path) {
	const QString file = snurra_lyrics_file(path);
	return file.isEmpty() ? QStringLiteral("-") : QString::number(QFileInfo(file).lastModified().toSecsSinceEpoch());
}

bool snurra_cached_structure(const QString &path, int audio_track, const snurra_beat_grid &grid, snurra_structure &structure) {
	const QStringList kept = QSettings(snurra_kept_file(), QSettings::IniFormat).value(QStringLiteral("sections/") + snurra_kept_key(path, audio_track)).toStringList();
	if (kept.size() < 5 || kept.at(0) != QStringLiteral("v%1").arg(SECTIONS_VERSION) || kept.at(1) != snurra_kept_stamp(path) || kept.at(2) != grid_said(grid) || kept.at(3) != words_said(path)) return false;
	structure = {};
	structure.made = snurra_track_kind(std::clamp(kept.at(4).toInt(), int(SNURRA_TRACK_UNKNOWN), int(SNURRA_TRACK_PARTS)));
	for (int i = 5; i < kept.size() && structure.parts.size() < 500; ++i) {
		const QStringList parts = kept.at(i).split(QLatin1Char(' '));
		if (parts.size() != 5) continue;
		snurra_section one;
		one.kind = snurra_section_kind(std::clamp(parts.at(0).toInt(), 0, SNURRA_SECTION_KINDS - 1));
		one.number = std::max(1, parts.at(1).toInt());
		one.at_us = std::max<qint64>(0, parts.at(2).toLongLong());
		one.like = std::clamp(parts.at(3).toInt(), 0, 500);
		one.energy = std::clamp(parts.at(4).toFloat(), 0.0f, 1.0f);
		structure.parts.push_back(one);
	}
	return true;
}

void snurra_cache_structure(const QString &path, int audio_track, const snurra_beat_grid &grid, const snurra_structure &structure) {
	QStringList kept{ QStringLiteral("v%1").arg(SECTIONS_VERSION), snurra_kept_stamp(path), grid_said(grid), words_said(path), QString::number(int(structure.made)) };
	for (const snurra_section &one : structure.parts)
		kept << QStringLiteral("%1 %2 %3 %4 %5").arg(int(one.kind)).arg(one.number).arg(one.at_us).arg(one.like).arg(double(one.energy), 0, 'f', 2);
	QSettings(snurra_kept_file(), QSettings::IniFormat).setValue(QStringLiteral("sections/") + snurra_kept_key(path, audio_track), kept);
}

void snurra_forget_structure(const QString &path, int audio_track) {
	QSettings(snurra_kept_file(), QSettings::IniFormat).remove(QStringLiteral("sections/") + snurra_kept_key(path, audio_track));
}

snurra_structure snurra_structure_of(const QString &path, int audio_track, const snurra_beat_grid &grid, const std::function<bool()> &stop) {
	snurra_structure structure;
	if (snurra_cached_structure(path, audio_track, grid, structure)) return structure;
	/* One at a time: a deck's cues and its followers ask for the same at
	 * once, and the second finds what the first kept. */
	static std::timed_mutex one_at_a_time;
	std::unique_lock<std::timed_mutex> hold(one_at_a_time, std::defer_lock);
	while (!hold.try_lock_for(std::chrono::milliseconds(50)))
		if (stop && stop()) return structure;
	if (snurra_cached_structure(path, audio_track, grid, structure)) return structure;
	const std::unique_ptr<snurra_source> source = snurra_open_source(path, SNURRA_EAR_RATE, 0, stop);
	/* Held from here, so its beats are found from the same hearing. */
	const std::shared_ptr<const snurra_heard> heard = source && !source->stand_in() ? snurra_heard_of(path, audio_track, stop) : nullptr;
	if (!heard) {
		if (!(stop && stop())) qCDebug(sections_log, "no parts looked for: %s does not open", qUtf8Printable(path));
		return structure;
	}
	if (audio_track >= 0) source->choose_audio_track(audio_track);
	snurra_beat_map beats;
	if (const std::shared_ptr<const snurra_beat_map> map = snurra_beat_map_of(path, audio_track, grid, true)) beats = *map;
	if (stop && stop()) return structure;
	const snurra_lyrics words = snurra_lyrics_of(path);
	structure = snurra_find_structure(*source, *heard, beats, words.empty() ? nullptr : &words, grid.hook_at >= 0 && grid.rate > 0 ? grid.hook_at / grid.rate : -1, stop);
	if (!(stop && stop())) snurra_cache_structure(path, audio_track, grid, structure);
	return structure;
}

namespace {
struct known_t {
	QMutex lock;
	QHash<QString, std::shared_ptr<const snurra_structure>> ready;   /* null: being found */
	QHash<QString, std::pair<qint64, QString>> words;              /* a track's words as last looked for, and when */
};
known_t &known() {
	static known_t *all = new known_t;   /* a pool's thread may outlast the statics */
	return *all;
}
}

std::shared_ptr<const snurra_structure> snurra_structure_known(const QString &path, int audio_track, const snurra_beat_grid &grid, bool wait) {
	if (path.isEmpty() || !QFileInfo(path).isFile()) return nullptr;
	/* And its words, as what is kept on disk: a song's parts are named
	 * again once they come, or are mended. Looked for every few seconds,
	 * not each time: that lists the track's folder, and this is asked
	 * twenty times a second. */
	constexpr qint64 LOOK_AGAIN_MS = 3000;
	QString words;
	{
		QMutexLocker hold(&known().lock);
		const auto seen = known().words.constFind(path);
		const qint64 now = QDateTime::currentMSecsSinceEpoch();
		if (seen != known().words.constEnd() && now - seen->first < LOOK_AGAIN_MS) words = seen->second;
		else {
			hold.unlock();
			words = words_said(path);
			hold.relock();
			if (known().words.size() > 64) known().words.clear();
			known().words.insert(path, { now, words });
		}
	}
	const QString key = snurra_kept_key(path, audio_track) + QLatin1Char(' ') + grid_said(grid) + QLatin1Char(' ') + words;
	{
		QMutexLocker hold(&known().lock);
		const auto found = known().ready.constFind(key);
		if (found != known().ready.constEnd() && (*found || !wait)) return *found;
		if (known().ready.size() > 64) known().ready.clear();
		known().ready.insert(key, nullptr);
	}
	auto make = [path, audio_track, grid, key] {
		std::shared_ptr<const snurra_structure> structure = std::make_shared<snurra_structure>(snurra_structure_of(path, audio_track, grid, [] { return QCoreApplication::closingDown(); }));
		QMutexLocker hold(&known().lock);
		known().ready.insert(key, structure);
		return structure;
	};
	if (wait) return make();
	QThreadPool::globalInstance()->start([make] { make(); });
	return nullptr;
}

snurra_sections::snurra_sections(const QString &source, int audio_track, const snurra_beat_grid &grid, std::function<void(const snurra_structure &)> done) {
	m_thread = std::thread([this, source, audio_track, grid, done = std::move(done)] {
		snurra_name_thread("snurra parts");
		const auto stopped = [this] { return m_stop.load(std::memory_order_relaxed); };
		const snurra_structure structure = snurra_structure_of(source, audio_track, grid, stopped);
		if (!stopped()) done(structure);
	});
}

snurra_sections::~snurra_sections() {
	m_stop = true;
	if (m_thread.joinable()) m_thread.join();
}
