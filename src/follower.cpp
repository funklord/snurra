#include "snurra/follower.h"
#include "snurra/app_state.h"

#include <QHash>

#include <algorithm>
#include <chrono>
#include <cmath>

#include "snurra/bass_follower.h"
#include "snurra/clock.h"
#include "snurra/deck.h"
#include "snurra/arrange.h"
#include "snurra/fill.h"
#include "snurra/beats.h"
#include "snurra/source.h"
#include "snurra/tile.h"

namespace {
constexpr int64_t WRITING = INT64_MIN;
/* Bars composed before they come: the next for what is played, those
 * after it to be seen coming. */
constexpr int AHEAD = 3;
/* A bar's first beat found by the map is taken where it stands out this
 * much (beat_map.h); else by where the chords change alone. */
constexpr double SURE = 0.5;

int64_t floor_div(int64_t a, int64_t b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }
size_t slot_of(int64_t bar) { return size_t(((bar % 16) + 16) % 16); }

/*
 * The bar's first beat of a file, one for every follower of it (the
 * holder, 2026-12-14: "the bass and drum follower need to sync
 * automatically"): found by ear by whichever follows it first, or "one"
 * pressed on either, and taken by the other -- each finding its own,
 * the bass from the harmony and the drums from the mix, over other
 * stretches of the file, they could start their bars a beat or two
 * apart. Keyed by the file and its sound track.
 */
struct shared_one_t {
	int one = 0;
	bool pressed = false;
	uint64_t version = 0;
};
std::mutex shared_lock;
QHash<QString, shared_one_t> shared_ones;
uint64_t shared_versions = 0;

QString shared_key(const snurra_follower::lead_t &lead) {
	/* Beats counted from the map's first are other beats. */
	return lead.source + QLatin1Char('|') + QString::number(lead.audio_track) + (lead.moving() ? QLatin1String("|moving") : QLatin1String());
}

void share_one(const QString &key, int one, bool pressed, bool over) {
	std::lock_guard<std::mutex> hold(shared_lock);
	if (!over && shared_ones.contains(key)) return;
	if (shared_ones.size() > 64) shared_ones.clear();
	shared_ones.insert(key, shared_one_t{ one, pressed, ++shared_versions });
}
}

double snurra_follower::lead_t::beat_of(double frame) const {
	if (moving()) return map->beat_of(frame / rate);
	const double scale = grid.rate > 0 ? double(grid.rate) / rate : 1.0;
	return (frame - grid.first / scale) / (grid.period / scale);
}

double snurra_follower::lead_t::frame_of(double beat) const {
	if (moving()) return map->time_of(beat) * rate;
	const double scale = grid.rate > 0 ? double(grid.rate) / rate : 1.0;
	return grid.first / scale + beat * grid.period / scale;
}

float snurra_follower::lead_t::stem_level(const QString &name) const {
	const int at = int(stem_names.indexOf(name));
	return at >= 0 && size_t(at) < stem_levels.size() ? stem_levels[size_t(at)] : 1.0f;
}

snurra_follower::snurra_follower(const char *stem, bool harmonic) : m_stem_name(QString::fromLatin1(stem)), m_harmonic(harmonic) {
	for (std::atomic<int64_t> &bar : m_slot_bar) bar.store(WRITING);
	m_slot_composed_bar.fill(WRITING);
}

snurra_follower::~snurra_follower() {
	stop();
}

void snurra_follower::start() {
	if (!m_worker.joinable()) m_worker = std::thread([this] { work(); });
}

void snurra_follower::stop() {
	{
		std::lock_guard<std::mutex> hold(m_lock);
		m_stop = true;
	}
	m_wake.notify_all();
	if (m_worker.joinable()) m_worker.join();
}

void snurra_follower::follow(const lead_t &lead) {
	bool woken = false;
	{
		std::lock_guard<std::mutex> hold(m_lock);
		woken = lead.playing && !m_lead.playing;
		m_lead = lead;
	}
	if (woken) m_wake.notify_all();
}

void snurra_follower::set_on(bool on) {
	{
		/* Under the lock, so the worker waiting for it cannot miss it. */
		std::lock_guard<std::mutex> hold(m_lock);
		m_on.store(on, std::memory_order_relaxed);
	}
	m_wake.notify_all();
}

void snurra_follower::set_one() {
	/* The clock as last told, whole, and the first beat it was counted
	 * from -- not the one now, which a pass may have moved since: pressed
	 * just after the bars were found by ear, the beat counted from the
	 * old first and the new added put "one" a bar's three beats off. */
	double per_us = 0, beat = 0;
	int counted_from = 0;
	for (;;) {
		const uint32_t before = m_clock_version.load(std::memory_order_acquire);
		const int64_t at_us = m_clock_us.load(std::memory_order_relaxed);
		const double at_beat = m_clock_beat.load(std::memory_order_relaxed);
		per_us = m_clock_rate.load(std::memory_order_relaxed);
		counted_from = m_clock_one.load(std::memory_order_relaxed);
		std::atomic_thread_fence(std::memory_order_acquire);
		if ((before & 1u) == 0 && before == m_clock_version.load(std::memory_order_relaxed)) {
			beat = at_beat + double(snurra_clock_us() - at_us) * per_us;
			break;
		}
	}
	if (per_us <= 0) return;
	/* The beat heard, counted from the grid's own 0. */
	set_one_at(int64_t(std::floor(beat + 0.5)) + counted_from);
}

void snurra_follower::set_one_at(int64_t beat) {
	m_one_pressed.store(true, std::memory_order_relaxed);
	const int one = int(((beat % 4) + 4) % 4);
	m_one.store(one, std::memory_order_relaxed);
	lead_t lead;
	{
		std::lock_guard<std::mutex> hold(m_lock);
		++m_asked_version;
		lead = m_lead;
	}
	/* For the other followers of the file too; and for every time it is
	 * played from now on, as the place in the file it was said of. */
	share_one(shared_key(lead), one, true, true);
	if (lead.has_beats() && !lead.source.isEmpty()) snurra_keep_one(lead.source, lead.audio_track, std::max(0.0, lead.frame_of(double(beat)) / std::max(1, lead.rate)));
	m_wake.notify_all();
}

void snurra_follower::find_one() {
	lead_t lead;
	{
		std::lock_guard<std::mutex> hold(m_lock);
		lead = m_lead;
	}
	snurra_keep_one(lead.source, lead.audio_track, -1);
	m_one_pressed.store(false, std::memory_order_relaxed);
	share_one(shared_key(lead), lead.map && lead.map->valid() ? lead.map->one : 0, false, true);
	m_wake.notify_all();
}

bool snurra_follower::heard_now(double &beat, int64_t now_us) const {
	const uint32_t before = m_clock_version.load(std::memory_order_acquire);
	const int64_t at_us = m_clock_us.load(std::memory_order_relaxed);
	const double at_beat = m_clock_beat.load(std::memory_order_relaxed), per_us = m_clock_rate.load(std::memory_order_relaxed);
	std::atomic_thread_fence(std::memory_order_acquire);
	if ((before & 1u) != 0 || before != m_clock_version.load(std::memory_order_relaxed) || per_us <= 0) return false;
	beat = at_beat + double(now_us - at_us) * per_us;
	return true;
}

snurra_follower::lead_t snurra_follower::lead() const {
	std::lock_guard<std::mutex> hold(m_lock);
	return m_lead;
}

void snurra_follower::row(int, int64_t bar, row_t &shown) const {
	shown = {};
	std::array<uint32_t, 16> words;
	if (!words_of(bar, words)) return;
	shown.known = true;
	for (size_t s = 0; s < 16; ++s) shown.plays[s] = words[s] ? 1.0f : 0.0f;
}

/* Every bar held is of something else now -- another file, or bars that
 * start elsewhere -- and none of them is played. */
void snurra_follower::forget_bars() {
	forget();
	m_notes.clear();
	++m_made;
	for (std::atomic<int64_t> &bar : m_slot_bar) bar.store(WRITING, std::memory_order_release);
	m_slot_composed_bar.fill(WRITING);
}

void snurra_follower::fill(int64_t bar, const snurra_fill &fill) {
	m_fill_bar.store(INT64_MIN, std::memory_order_release);   /* none, while its parts change */
	m_fill_from.store(fill.from, std::memory_order_relaxed);
	m_fill_kind.store(fill.kind, std::memory_order_relaxed);
	m_fill_bar.store(bar, std::memory_order_release);
	{
		std::lock_guard<std::mutex> hold(m_lock);
		m_told = true;
	}
	m_wake.notify_all();
}

void snurra_follower::set_fill_every(int bars) { m_fill_every.store(std::max(0, bars), std::memory_order_relaxed); }

bool snurra_follower::fill_beat(int64_t ahead_us, double &beat) const {
	const uint32_t before = m_clock_version.load(std::memory_order_acquire);
	const int64_t at_us = m_clock_us.load(std::memory_order_relaxed);
	const double at_beat = m_clock_beat.load(std::memory_order_relaxed), per_us = m_clock_rate.load(std::memory_order_relaxed);
	std::atomic_thread_fence(std::memory_order_acquire);
	if (!on() || per_us <= 0 || (before & 1u) || before != m_clock_version.load(std::memory_order_relaxed)) return false;
	beat = at_beat + double(snurra_clock_us() + ahead_us - at_us) * per_us;
	return true;
}

bool snurra_follower::filling() const {
	const int64_t bar = m_fill_bar.load(std::memory_order_acquire), now = m_bar_now.load(std::memory_order_relaxed);
	return on() && now >= 0 && bar >= now && bar <= now + 1;
}

/* Where bar `bar` is among the track's parts, each begun on a bar and a
 * phrase (snurra_part_bars); as with none, where they are not known or not
 * to be played by. A fill every so many bars counts from its part's first. */
snurra_place snurra_follower::place_of(int64_t bar, const lead_t &lead) const {
	const int every = m_fill_every.load(std::memory_order_relaxed);
	if (!by_parts() || !lead.structure || lead.rate <= 0) return snurra_place_in_bars(snurra_structure{}, {}, bar, every);
	const int one = m_one.load(std::memory_order_relaxed);
	const std::vector<int64_t> starts = snurra_part_bars(*lead.structure, [&lead, one](qint64 us) { return (lead.beat_of(double(us) * lead.rate / 1e6) - one) / 4; });
	return snurra_place_in_bars(*lead.structure, starts, bar, every);
}

/* The fill in bar `bar`, if any: the one asked for, else the one out of its
 * part, else the one due. */
bool snurra_follower::fill_of(int64_t bar, const lead_t &lead, snurra_fill &fill) const {
	if (m_fill_bar.load(std::memory_order_acquire) == bar) {
		fill.from = m_fill_from.load(std::memory_order_relaxed);
		fill.kind = m_fill_kind.load(std::memory_order_relaxed);
		return true;
	}
	const snurra_place place = place_of(bar, lead);
	if (!place.leads || bar < 0) return false;
	fill = place.fill;
	return true;
}

/* A bar composed as it is to be played: with its fill, and landed on
 * where the one before has one. */
std::array<uint32_t, 16> snurra_follower::filled(int64_t bar, const lead_t &lead) {
	std::array<uint32_t, 16> words = m_slot_composed[slot_of(bar)];
	const snurra_place place = place_of(bar, lead);
	if (place.playing != SNURRA_PLAY_FULL) arrange(place.playing, words);
	snurra_fill fill;
	if (fill_of(bar - 1, lead, fill)) land(bar, lead, words);
	if (fill_of(bar, lead, fill)) {
		const size_t next = slot_of(bar + 1);
		fill_in(bar, lead, fill, m_slot_composed_bar[next] == bar + 1 ? &m_slot_composed[next] : nullptr, words);
	}
	return words;
}

void snurra_follower::publish(int64_t bar, const std::array<uint32_t, 16> &words) {
	const size_t slot = slot_of(bar);
	m_slot_bar[slot].store(WRITING, std::memory_order_relaxed);
	std::atomic_thread_fence(std::memory_order_release);
	for (int s = 0; s < 16; ++s) m_slot_steps[slot][size_t(s)].store(words[size_t(s)], std::memory_order_relaxed);
	m_slot_bar[slot].store(bar, std::memory_order_release);
}

bool snurra_follower::word_of(int64_t bar, int step, uint32_t &word) const {
	const size_t slot = slot_of(bar);
	if (m_slot_bar[slot].load(std::memory_order_acquire) != bar) return false;
	word = m_slot_steps[slot][size_t(step)].load(std::memory_order_relaxed);
	std::atomic_thread_fence(std::memory_order_acquire);
	return m_slot_bar[slot].load(std::memory_order_relaxed) == bar;
}

bool snurra_follower::words_of(int64_t bar, std::array<uint32_t, 16> &words) const {
	for (int s = 0; s < 16; ++s)
		if (!word_of(bar, s, words[size_t(s)])) return false;
	return true;
}

void snurra_follower::work() {
	snurra_name_thread("snurra follower");
	for (;;) {
		lead_t lead;
		uint64_t version = 0;
		{
			std::unique_lock<std::mutex> hold(m_lock);
			/* With nothing to follow -- its deck not playing, or it off --
			 * until it is told, not 30 ms at a time: behind on a phone,
			 * that was a hundredth of a core for nothing (the emulator,
			 * 2026-12-28). A pass with nothing to follow has said so. */
			const auto following = [this] { return m_lead.playing && on(); };
			if (following()) m_wake.wait_for(hold, std::chrono::milliseconds(30), [this] { return m_stop || m_told; });
			else m_wake.wait(hold, [this, following] { return m_stop || m_told || following(); });
			if (m_stop) return;
			m_told = false;
			lead = m_lead;
			version = m_asked_version;
			take_asked();
		}
		/* Another pass wanted at once comes with the next 30 ms. */
		pass(lead, version, snurra_clock_us());
	}
}

void snurra_follower::conduct(const lead_t &lead) {
	stop();
	m_conducted.store(true, std::memory_order_relaxed);
	m_on.store(true, std::memory_order_relaxed);
	uint64_t version = 0;
	{
		std::lock_guard<std::mutex> hold(m_lock);
		m_lead = lead;
		version = m_asked_version;
		take_asked();
	}
	/* Its first bars found, its count begun from them, then the bars. */
	for (int i = 0; i < 8 && pass(lead, version, lead.at_us); ++i) {
	}
}

/* Where the deck is at `now_us`, and the bars there composed. True where
 * what it counts from has just changed, and another is wanted. */
bool snurra_follower::pass(const lead_t &lead, uint64_t version, int64_t now_us) {
	std::vector<float> &buffer = m_buffer, &stem_buffer = m_stem_buffer;
	const snurra_beat_grid &grid = lead.grid;
	if (!on() || !lead.playing || !lead.has_beats() || lead.source.isEmpty() || lead.rate <= 0 || lead.tempo <= 0) {
		m_clock_rate.store(0, std::memory_order_relaxed);
		m_bar_now.store(-1, std::memory_order_relaxed);
		return false;
	}
	/* Another count of the beats -- the map come, and its beats not the
	 * grid's: which of them is a bar's first is found again in it. */
	if (lead.moving() != m_heard_moving || (lead.map && !m_heard_map)) {
		m_downbeat_sought = false;
		m_shared_seen = 0;
	}
	const int one = m_one.load(std::memory_order_relaxed);
	/* Bars from the beat taken as the first, `one` after the first. The
	 * clock is straight from here to the next telling, at the tempo here. */
	const double beat_at = lead.beat_of(double(lead.frame)) - one;
	const double period = std::max(1.0, lead.frame_of(beat_at + one + 0.5) - lead.frame_of(beat_at + one - 0.5));
	const double per_us = double(lead.rate) * lead.tempo / 1e6 / period;
	m_clock_version.fetch_add(1, std::memory_order_relaxed);
	std::atomic_thread_fence(std::memory_order_release);
	m_clock_us.store(lead.at_us, std::memory_order_relaxed);
	m_clock_beat.store(beat_at, std::memory_order_relaxed);
	m_clock_rate.store(per_us, std::memory_order_relaxed);
	m_clock_one.store(one, std::memory_order_relaxed);
	m_clock_version.fetch_add(1, std::memory_order_release);
	m_semitones.store(lead.semitones, std::memory_order_relaxed);
	const double beat_now = beat_at + double(now_us - lead.at_us) * per_us;
	const int64_t bar_now = int64_t(std::floor(beat_now / 4));
	m_bar_now.store(bar_now, std::memory_order_relaxed);
	/* The file, opened again only when it changes. */
	if (!m_reader || lead.source != m_reader_of || lead.audio_track != m_reader_track || lead.rate != m_reader_rate) {
		m_reader = snurra_open_source(lead.source, lead.rate, 0);
		if (m_reader && lead.audio_track >= 0) m_reader->choose_audio_track(lead.audio_track);
		m_reader_of = lead.source;
		m_reader_track = lead.audio_track;
		m_reader_rate = lead.rate;
		forget_bars();
		/* Another file: its own bars, found by ear (below) or
		 * pressed, from the next pass. */
		m_downbeat_sought = false;
		m_shared_seen = 0;
		m_one_pressed.store(false, std::memory_order_relaxed);
		if (m_one.exchange(0) != 0) return true;
	}
	/* Its bars as another follower of the file found or was told
	 * them, since this one last looked. */
	{
		shared_one_t told;
		{
			std::lock_guard<std::mutex> hold(shared_lock);
			told = shared_ones.value(shared_key(lead));
		}
		if (told.version != 0 && told.version != m_shared_seen) {
			m_shared_seen = told.version;
			m_downbeat_sought = true;
			m_one_pressed.store(told.pressed, std::memory_order_relaxed);
			if (told.one != one) {
				m_one.store(told.one, std::memory_order_relaxed);
				return true;
			}
		}
	}
	/* The beats heard are counted from the first: a new one, heard
	 * again. */
	if (one != m_heard_one || grid.period != m_heard_grid.period || grid.first != m_heard_grid.first || lead.moving() != m_heard_moving) {
		m_heard_one = one;
		m_heard_grid = grid;
		m_heard_map = lead.map;
		forget_bars();
	}
	m_heard_map = lead.map;
	m_heard_moving = lead.moving();
	if (!m_reader) return false;
	/* The stem it hears from, where the track has stems. */
	if (lead.stems != m_stem_of) {
		m_stem.reset();
		m_stem_of = lead.stems;
		const int at = lead.stems.isEmpty() ? -1 : int(lead.stem_names.indexOf(m_stem_name));
		if (at >= 0) {
			m_stem = snurra_open_source(lead.stems, lead.rate, 0);
			if (m_stem && !m_stem->choose_audio_track(at + 1)) m_stem.reset();
		}
		forget();
		++m_made;
	}
	/* Asked otherwise: this bar and the next composed again. */
	if (version != m_heard_version) {
		m_heard_version = version;
		++m_made;
	}
	/* A stem up or down: from the next bar. */
	if (lead.stem_levels != m_heard_levels) {
		m_heard_levels = lead.stem_levels;
		for (size_t slot = 0; slot < m_slot_made.size(); ++slot)
			if (slot != slot_of(bar_now)) m_slot_made[slot] = 0;
	}
	/* One beat, `beat` from the first there is: the mix's frames and the
	 * stem's. */
	auto read = [&](snurra_source *from, std::vector<float> &into, int64_t beat) {
		const int64_t start = std::llround(lead.frame_of(double(beat))), frames = std::max<int64_t>(64, std::llround(lead.frame_of(double(beat) + 1)) - start);
		into.assign(size_t(2 * frames), 0.0f);
		if (!from || start < 0) return int64_t(0);
		from->seek(start);
		int64_t got = 0;
		while (got < frames) {
			const int n = from->read(into.data() + 2 * got, int(std::min<int64_t>(frames - got, 8192)));
			if (n <= 0) break;
			got += n;
		}
		return got;
	};
	/*
	 * The bar's first beat, by ear, once a file: from where the
	 * chords change over the 32 beats from the one playing
	 * (snurra_bass_downbeat), for a grid whose beat 0 is not a bar's
	 * first -- from the stem where it carries the harmony. Some 16 s
	 * of sound read once, on this thread; "one" pressed is kept over
	 * it.
	 */
	if (!m_downbeat_sought) {
		m_downbeat_sought = true;
		/* As a person said once, whatever is found; else by all there is to
		 * tell it by, over the whole of the track. */
		const double kept = snurra_kept_one(lead.source, lead.audio_track);
		const bool told = lead.map && lead.map->valid() && lead.map->sure >= SURE;
		if (kept >= 0 || told) {
			const int64_t beat = kept >= 0 ? std::llround(lead.beat_of(kept * lead.rate)) : lead.map->one;
			const int is = int(((beat % 4) + 4) % 4);
			share_one(shared_key(lead), is, kept >= 0, true);
			if (is != one) {
				m_one.store(is, std::memory_order_relaxed);
				return true;
			}
			return false;
		}
		const int64_t from = std::max<int64_t>(0, int64_t(std::floor(lead.beat_of(double(lead.frame)))));
		/* From the harmony for every follower, the drums' too, so the
		 * bars are the ones the bass would hear: the stem carrying it
		 * where there is one, else the mix. */
		snurra_source *harmony = m_harmonic && m_stem ? m_stem.get() : m_reader.get();
		std::unique_ptr<snurra_source> other;
		if (!m_harmonic) {
			const int at = int(lead.stem_names.indexOf(QStringLiteral("other")));
			if (at >= 0) other = snurra_open_source(lead.stems, lead.rate, 0);
			if (other && other->choose_audio_track(at + 1)) harmony = other.get();
		}
		std::vector<snurra_bass_beat> run;
		for (int64_t k = 0; k < 32 && !m_one_pressed.load(std::memory_order_relaxed); ++k) {
			const int64_t got = read(harmony, buffer, from + k);
			run.push_back(got > 0 ? snurra_bass_hear(buffer.data(), got, lead.rate) : snurra_bass_beat());
		}
		const int found = snurra_bass_downbeat(run);
		if (found >= 0 && !m_one_pressed.load(std::memory_order_relaxed)) {
			const int heard_one = int(((from + found) % 4 + 4) % 4);
			share_one(shared_key(lead), heard_one, false, false);
			if (heard_one != one) {
				m_one.store(heard_one, std::memory_order_relaxed);
				return true;
			}
		}
	}
	/* The bar playing and the next, wherever the deck now is, unless
	 * they are held. It went only onwards from the last composed until
	 * 2026-12-16: after a jump back nothing was composed before the
	 * deck had come up to there again, and a loop of four bars lost
	 * its first to the one after its last. */
	for (int64_t bar = bar_now; bar <= bar_now + AHEAD; ++bar) {
		const size_t slot = slot_of(bar);
		if (m_slot_bar[slot].load(std::memory_order_relaxed) == bar && m_slot_made[slot] == m_made) continue;
		for (int b = 0; b < 4; ++b) {
			const int64_t index = 4 * bar + b;
			if (heard(index)) continue;
			const int64_t got = read(m_reader.get(), buffer, index + one);
			const int64_t stem_got = m_stem && got > 0 ? read(m_stem.get(), stem_buffer, index + one) : 0;
			hear(index, buffer.data(), got, stem_got > 0 ? stem_buffer.data() : nullptr, stem_got, lead.rate);
		}
		m_slot_composed[slot] = compose(bar, lead);
		m_slot_composed_bar[slot] = bar;
		m_slot_made[slot] = m_made;
		m_slot_given[slot] = filled(bar, lead);
		publish(bar, m_slot_given[slot]);
	}
	/* A fill laid over them where one is asked or due, or its next bar has
	 * since been composed; told to the callback only where it differs. */
	for (int64_t bar = bar_now; bar <= bar_now + AHEAD; ++bar) {
		const size_t slot = slot_of(bar);
		const std::array<uint32_t, 16> words = filled(bar, lead);
		if (words == m_slot_given[slot] && m_slot_bar[slot].load(std::memory_order_relaxed) == bar) continue;
		m_slot_given[slot] = words;
		publish(bar, words);
	}
	forget_before(4 * (bar_now - 1));
	m_notes.erase(m_notes.begin(), m_notes.lower_bound(4 * (bar_now - KEY_BARS - 1)));
	return false;
}

void snurra_follower::heard_notes(int64_t index, const std::array<float, 12> &notes) {
	if (std::any_of(notes.begin(), notes.end(), [](float v) { return v > 0; })) m_notes[index] = notes;
	else m_notes.erase(index);
}

int snurra_follower::key_at(int64_t bar, const lead_t &lead) const {
	/* The track's own key there: its part's, where the scan found it moves. */
	const int whole = lead.grid.key_parts.empty() ? lead.grid.key : lead.grid.key_at(lead.frame_of(double(4 * bar + m_one.load(std::memory_order_relaxed))));
	double notes[12] = {};
	int beats = 0;
	for (auto it = m_notes.lower_bound(4 * (bar - KEY_BARS + 1)); it != m_notes.end() && it->first < 4 * (bar + 1); ++it, ++beats) {
		/* Each beat counts alike, however loud: a quiet verse is in its
		 * key as much as a loud chorus. */
		double size = 0;
		for (float v : it->second) size += double(v) * v;
		if (size <= 0) continue;
		for (int k = 0; k < 12; ++k) notes[k] += it->second[size_t(k)] / std::sqrt(size);
	}
	if (beats < 16) return whole;
	/* These bars are held to the profiles, which may call the whole track
	 * another key than the network that found it: their name for it is the
	 * track's own, or a better key would be played over by a worse one
	 * wherever the two differ. */
	const int own = lead.grid.key, own_named = own >= 0 && lead.grid.key_profile >= 0 ? lead.grid.key_profile : own;
	const int whole_named = whole == own ? own_named : whole;
	double fit = 0;
	const int here = snurra_key_of(notes, fit);
	if (here < 0 || here == whole || here == whole_named) return whole;
	if (whole >= 0 && fit - snurra_key_fit(notes, whole_named) < KEY_OVER) return whole;
	return here == own_named ? own : here;
}

/* What began before `step` and would sound still, begun again: the
 * nearest before it that began, if it lasts till here. */
void snurra_follower::take_up(int64_t step, int rate, int transpose) {
	for (int64_t from = step - 1; from >= step - 32; --from) {
		const int64_t bar = floor_div(from, 16);
		uint32_t word = 0;
		if (!word_of(bar, int(from - 16 * bar), word)) return;
		if (word == 0) continue;
		if (lasts(word) > double(step - from)) begin_step(from, word, rate, transpose);
		return;
	}
}

/* Eased as a person hears loudness come and go: up within a tenth of a
 * second, so a drop is met; down over some six, so it holds between two
 * kicks. */
void snurra_follower::music(float power, int frames, int rate) {
	if (rate <= 0) return;
	const float seconds = power > m_power ? 0.1f : 0.6f;
	m_power += (power - m_power) * (1 - std::exp(-float(frames) / (seconds * float(rate))));
}

void snurra_follower::render_add(float *out, int frames, int rate, int64_t present_us) {
	const float dynamics = std::clamp(m_dynamics.load(std::memory_order_relaxed), 0.0f, 1.0f);
	/* -10 LUFS, where the decks bring every tune to, the weighting left
	 * out; 6 dB over it at the most. */
	constexpr float USUAL = 0.117f;
	const float wanted = dynamics <= 0 ? 1.0f : std::pow(std::min(2.0f, std::sqrt(m_power / USUAL)), dynamics);
	if (dynamics <= 0 && m_follow_gain == 1.0f) {
		play(out, frames, rate, present_us);
		return;
	}
	for (int at = 0; at < frames;) {
		const int n = std::min(frames - at, int(m_own.size() / 2));
		std::fill(m_own.begin(), m_own.begin() + 2 * n, 0.0f);
		play(m_own.data(), n, rate, present_us + (rate > 0 ? int64_t(at) * 1000000 / rate : 0));
		/* There by the block's end, each piece its share of the way. */
		const float from = m_follow_gain, to = from + (wanted - from) * float(n) / float(frames - at);
		for (int i = 0; i < n; ++i) {
			const float gain = from + (to - from) * float(i + 1) / float(n);
			out[2 * (at + i)] += gain * m_own[size_t(2 * i)];
			out[2 * (at + i) + 1] += gain * m_own[size_t(2 * i + 1)];
		}
		m_follow_gain = to;
		at += n;
	}
	if (std::abs(m_follow_gain - wanted) < 1e-5f) m_follow_gain = wanted;
}

void snurra_follower::play(float *out, int frames, int rate, int64_t present_us) {
	/* The deck's beat clock, as last told; torn by a write, read again
	 * next time. */
	const uint32_t before = m_clock_version.load(std::memory_order_acquire);
	const int64_t clock_us = m_clock_us.load(std::memory_order_relaxed);
	const double clock_beat = m_clock_beat.load(std::memory_order_relaxed);
	const double per_us = m_clock_rate.load(std::memory_order_relaxed);
	std::atomic_thread_fence(std::memory_order_acquire);
	const bool whole = (before & 1u) == 0 && before == m_clock_version.load(std::memory_order_relaxed);
	if (!on() || per_us <= 0 || rate <= 0 || !whole) {
		if (!on() || per_us <= 0) {
			if (m_last_step != INT64_MIN) let_go();
			m_last_step = INT64_MIN;
		}
		sound(out, frames, rate);
		return;
	}
	int transpose = ((m_semitones.load(std::memory_order_relaxed) % 12) + 12) % 12;
	if (transpose > 6) transpose -= 12;
	const double per_frame = per_us * 4 * 1e6 / rate;   /* sixteenths */
	double at = (clock_beat + double(present_us - clock_us) * per_us) * 4;
	int i = 0;
	while (i < frames) {
		const int64_t step = int64_t(std::floor(at));
		if (step != m_last_step) {
			/* Back, or far on: what was sounding is let go. */
			const bool from_nowhere = m_last_step == INT64_MIN || step < m_last_step || step > m_last_step + 2;
			if (from_nowhere && m_last_step != INT64_MIN) let_go();
			m_take_up = m_take_up || from_nowhere;
			m_last_step = step;
			const int64_t bar = floor_div(step, 16);
			uint32_t word = 0;
			/* Not composed yet, just after a jump: taken up once it is. */
			const bool known = word_of(bar, int(step - 16 * bar), word);
			if (!known) {
				word = 0;
				m_take_up = true;
			}
			begin_step(step, word, rate, transpose);
			if (known && m_take_up) {
				if (word == 0) take_up(step, rate, transpose);
				m_take_up = false;
			}
		}
		double next = std::min(std::floor(at) + 1, act(at, rate));
		if (next <= at) next = std::floor(at) + 1;
		const int n = std::clamp(int(std::ceil((next - at) / per_frame)), 1, frames - i);
		sound(out + 2 * i, n, rate);
		i += n;
		at += double(n) * per_frame;
	}
}

snurra_follower::lead_t snurra_follower_lead(const QList<snurra_tile *> &tiles, const snurra_tile *held, snurra_tile **chosen) {
	snurra_follower::lead_t lead;
	if (chosen) *chosen = nullptr;
	float loudest = SNURRA_FOLLOW_LEAST;
	/* The one held counted 3 dB louder than it is, so another must be so
	 * much over it; first, so that one heard alike after it does not win. */
	QList<snurra_tile *> order = tiles;
	if (held && order.removeOne(const_cast<snurra_tile *>(held))) order.prepend(const_cast<snurra_tile *>(held));
	for (snurra_tile *tile : order) {
		if (!tile || !tile->playing() || tile->deck()->heard_gain() <= SNURRA_FOLLOW_LEAST) continue;
		const float heard = tile->deck()->heard_gain() * (tile == held ? SNURRA_FOLLOW_OVER : 1.0f);
		if (heard <= loudest) continue;
		snurra_deck *sound = tile->deck();
		const int64_t at_us = snurra_clock_us();
		/* A deck playing a whole player (sec 3f) is followed through the
		 * track it sounds now, read ahead in its own file, at the deck's
		 * tempo times the track's in the player, and its key as both move
		 * it; a crossfade's the track it goes to, as the tile's beat is.
		 * A track itself a player is that player's mix: not followed. */
		snurra_tile_state played = tile->state();
		snurra_beat_grid grid = tile->beats();
		int64_t frame = sound->position_at(at_us);
		double tempo = double(sound->tempo());
		int semitones = tile->key_shift();
		const bool in_player = !played.player.empty();
		if (in_player) {
			const int track = tile->player_sounding();
			double track_frame = 0, track_tempo = 1;
			if (track < 0 || !tile->player_track_at(track, frame, track_frame, track_tempo)) continue;
			played = tile->player_track(track);
			grid = tile->player_grid(track);
			if (!played.player.empty() || track_tempo <= 0) continue;
			frame = int64_t(std::llround(track_frame));
			tempo *= track_tempo;
			semitones += played.key_shift + (played.key_lock ? 0 : int(std::lround(12 * std::log2(double(played.tempo)))));
		}
		/* Its beats one by one, read from the file on a thread of their own
		 * the first time; a grid a person set is theirs, and stays. */
		std::shared_ptr<const snurra_beat_map> map = snurra_beat_map_of(played.sound_source(), played.audio_track, grid);
		if (!grid.valid() && !(map && map->valid())) continue;
		loudest = heard;
		if (chosen) *chosen = tile;
		lead.map = map;
		lead.structure = snurra_structure_known(played.sound_source(), played.audio_track, grid);
		lead.source = played.sound_source();
		lead.audio_track = played.audio_track;
		lead.grid = grid;
		lead.at_us = at_us;
		lead.frame = frame;
		lead.rate = sound->rate();
		lead.tempo = tempo;
		lead.playing = true;
		lead.semitones = semitones;
		/* A stem file plays its mix as sound track 0 once open, which its
		 * state then says; its stems are the file's own still. */
		if (played.audio_track == 0) played.audio_track = -1;
		/* Asked twenty times a second on the GUI thread, and finding them
		 * opens the stem file with FFmpeg, 0.6 ms each: kept per track
		 * until its deck's stems change -- a separation finished while it
		 * plays (snurra_deck::attach_stems) -- or for two seconds, for one
		 * finished beside a deck that takes none. */
		struct known_t {
			int count = -1;
			int64_t at_us = 0;
			QString stems;
			QStringList names;
		};
		static QHash<QString, known_t> known;
		const QString key = lead.source + QLatin1Char('|') + QString::number(played.audio_track);
		known_t &one = known[key];
		if (one.count != sound->stem_count() || lead.at_us - one.at_us > 2000000) {
			one.count = sound->stem_count();
			one.at_us = lead.at_us;
			one.stems = snurra_tile::stems_for(played);
			one.names = one.stems.isEmpty() ? QStringList() : snurra_stem_names(one.stems);
		}
		if (known.size() > 16) {
			const known_t kept = one;
			known.clear();
			known.insert(key, kept);
		}
		lead.stems = known[key].stems;
		lead.stem_names = known[key].names;
		lead.stem_levels.clear();
		/* In a player, the track's own levels: empty or short, up. */
		for (int s = 0; s < lead.stem_names.size(); ++s)
			lead.stem_levels.push_back(!in_player ? tile->stem_level(s) : s < played.stem_levels.size() ? played.stem_levels.at(s) : 1.0f);
	}
	return lead;
}
