#include "snurra/deck.h"
#include "snurra/app_state.h"
#include "snurra/fx.h"

#include <QLoggingCategory>

#include <algorithm>
#include <complex>
#include <chrono>
#include <cmath>

#include "snurra/clock.h"
#include "snurra/source.h"

Q_LOGGING_CATEGORY(deck_log, "snurra.deck", QtInfoMsg)

snurra_deck::snurra_deck(const start_t &start)
    : m_rate(start.rate), m_blocks(new block[BLOCKS]), m_playing(start.playing), m_level(start.level),
      m_stretch(start.rate, [this](float *frame) { return pull_ahead(frame); }) {
	/* Room for stems only where there may be some: 3 MB a deck, and not
	 * cleared, so that it takes no memory until stems are read into it --
	 * a window of a hundred tunes kept 786 KB for each, for none. */
	if (!start.stems.isEmpty() || start.stems_room) {
		m_stem_frames.reset(new float[size_t(BLOCKS) * STEMS * 2 * BLOCK_FRAMES]);
		for (int i = 0; i < BLOCKS; ++i) m_blocks[i].stems = m_stem_frames.get() + size_t(i) * STEMS * 2 * BLOCK_FRAMES;
	}
	for (int i = 0; i < BLOCKS; ++i) m_free.push(&m_blocks[i]);
	m_eq.make(m_rate, snurra_eq::THREE);
	set_end(start.end_frame);
	m_after.store(start.after, std::memory_order_relaxed);
	if (start.history_seconds > 0) m_history.assign(size_t(2 * std::max(1.0, start.history_seconds * m_rate)), 0.0f);

	/*
	 * Anchored -- a handover's taker, which must sound in step with the
	 * giver -- the first block is read from where the anchor will be when
	 * it is needed, and the callback places it by the clock. Any other deck
	 * starts where it was asked: anchoring every playing deck made a newly
	 * opened file skip what passed while it opened, its first 80 ms on
	 * ALSA, and a file still arriving would skip all it waited for.
	 */
	m_anchored = start.playing && start.anchored;
	m_anchor_frame = start.anchor_frame;
	m_anchor_us = start.anchor_us;
	int64_t first = start.anchor_frame;
	if (m_anchored) {
		const int64_t ahead = snurra_clock_us() + start.lead_us - start.anchor_us;
		first += snurra_us_to_frames(ahead, m_rate);
	}
	first = std::max<int64_t>(0, first);
	m_seek_target.store(first);
	m_position = m_anchored ? 0 : first;
	m_published_frame.store(start.anchor_frame);
	m_published_us.store(start.anchor_us);
	m_locked.store(!m_anchored, std::memory_order_release);
	m_slew = start.playing ? start.level : 0;
	if (start.held) fade(INT64_MAX, 0, 0, 0);

	/* The source is opened on the reader's thread: opening may block --
	 * bytes still arriving block until the format can be known. */
	const QString name = start.source;
	const int64_t fallback = start.fallback_length;
	std::shared_ptr<snurra_bytes> bytes = start.bytes;
	const int track = start.audio_track;
	const QString stems = start.stems;
	auto open = start.open;
	m_reader = std::thread([this, name, fallback, bytes, track, open, stems] {
		/* A wait for bytes is given up for a seek elsewhere or a close. */
		auto interrupted = [this] {
			return m_stop.load(std::memory_order_relaxed)
			       || m_generation.load(std::memory_order_acquire) != m_reader_generation;
		};
		m_reader_generation = m_generation.load(std::memory_order_acquire);
		if (open) m_source = open(m_rate, interrupted);
		if (!m_source && bytes) m_source = snurra_open_source(bytes, name, m_rate, interrupted);
		if (!m_source) m_source = snurra_open_source(bytes ? QString() : name, m_rate, fallback, interrupted);
		/* Not for a close that gave up the opening: that is not a failure. */
		if (m_source->stand_in() && !m_stop.load()) m_failed.store(true, std::memory_order_release);
		m_length.store(m_source->length(), std::memory_order_relaxed);
		m_opened.store(true, std::memory_order_release);
		/* Opened on its track, before a frame is read: a stem's lane is
		 * never heard as the mix. */
		if (track >= 0) {
			m_audio_wanted.store(track, std::memory_order_release);
			if (m_source->choose_audio_track(track)) m_source->seek(0);
		}
		{
			std::lock_guard<std::mutex> lock(m_audio_mutex);
			m_audio_tracks = m_source->audio_tracks();
		}
		m_audio_track.store(m_source->audio_track(), std::memory_order_release);
		if (m_stem_frames && !m_source->stand_in() && !stems.isEmpty()) open_stems(stems, fallback, interrupted);
		read_loop();
	});
}

/* Each stem a reader of its own on its own sound track, the mix the
 * first; as many as open, up to STEMS. On the reader's thread. */
void snurra_deck::open_stems(const QString &stems, int64_t fallback, const std::function<bool()> &interrupted) {
	const int named = int(std::min<qsizetype>(snurra_stem_names(stems).size(), STEMS));
	for (int k = 0; k < named && !m_stop.load(); ++k) {
		std::unique_ptr<snurra_source> stem = snurra_open_source(stems, m_rate, fallback, interrupted);
		if (!stem || stem->stand_in()) break;
		stem->choose_audio_track(k + 1);
		if (stem->audio_track() != k + 1) break;
		stem->seek(m_source->position());
		m_stem_sources.push_back(std::move(stem));
	}
	m_stem_count.store(int(m_stem_sources.size()), std::memory_order_release);
}

bool snurra_deck::attach_stems(const QString &stems) {
	if (!m_stem_frames || m_stem_count.load(std::memory_order_acquire) > 0 || stems.isEmpty()) return false;
	{
		std::lock_guard<std::mutex> lock(m_stems_mutex);
		m_stems_asked = stems;
	}
	m_stems_waiting.store(true, std::memory_order_release);
	wake_reader();
	return true;
}

QStringList snurra_deck::audio_tracks() const {
	std::lock_guard<std::mutex> lock(m_audio_mutex);
	return m_audio_tracks;
}

/*
 * The stretch's next frame. It reads ahead of what it plays -- key lock a
 * segment and its search, 55 ms -- and the source's end ended the deck when
 * it was read, not when it was heard: the last of every track off its own
 * tempo was never played (found 2026-12-17, when tunes were to follow on
 * with no gap). Read past its end it is given what follows (set_beyond),
 * else silence, and the deck ends where the end is heard (render_dry).
 */
bool snurra_deck::pull_ahead(float *frame) {
	if (next_frame(frame[0], frame[1], frame + 2)) {
		++m_position;
		m_padded = 0;
		if (m_ends_at <= 0 || m_position - 1 < m_ends_at) return true;
	} else {
		if (!m_source_over) return false;
		if (m_over_at < 0 || m_position < m_over_at) m_over_at = m_position;
		++m_padded;
	}
	/* The frame just given, counted from the end. */
	const int64_t end = m_ends_at > 0 && (m_over_at < 0 || m_ends_at < m_over_at) ? m_ends_at : m_over_at;
	const int64_t past = m_position + m_padded - 1 - end;
	const std::vector<float> *beyond = m_beyond.load(std::memory_order_acquire);
	const bool there = beyond && past >= 0 && size_t(2 * past + 1) < beyond->size();
	if (m_padded == 0 && !beyond) return true;   /* ended early, its own frames going on */
	frame[0] = there ? (*beyond)[size_t(2 * past)] : 0;
	frame[1] = there ? (*beyond)[size_t(2 * past + 1)] : 0;
	frame[2] = frame[3] = 0;
	return true;
}

void snurra_deck::set_beyond(std::vector<float> frames) {
	if (frames.empty()) {
		m_beyond.store(nullptr, std::memory_order_release);
		return;
	}
	m_beyonds.push_back(std::make_unique<const std::vector<float>>(std::move(frames)));
	m_beyond.store(m_beyonds.back().get(), std::memory_order_release);
}

void snurra_deck::stop_waiting(const snurra_deck &before) {
	m_at_once = true;
	if (before.m_speed) {
		const double over = before.m_stretch.position() - std::floor(before.m_stretch.position());
		m_stretch.go_on(m_position, before.m_stretch, over);
		m_speed = true;
	}
	m_after.store(nullptr, std::memory_order_release);
}

snurra_deck::~snurra_deck() {
	stop_reading();
}

void snurra_deck::stop_reading() {
	m_stop.store(true);
	wake_reader();
	if (m_reader.joinable()) m_reader.join();
}

/* Under the lock, so a reader between its look and its wait cannot miss it. */
void snurra_deck::wake_reader() {
	{
		std::lock_guard<std::mutex> hold(m_reader_lock);
	}
	m_reader_wake.notify_all();
}

void snurra_deck::seek(int64_t frame) {
	m_seek_read.store(-1, std::memory_order_relaxed);
	m_seek_target.store(std::max<int64_t>(0, frame), std::memory_order_relaxed);
	m_seek_anchor_us.store(INT64_MIN, std::memory_order_relaxed);
	m_generation.fetch_add(1, std::memory_order_release);
	wake_reader();
}

void snurra_deck::start_at(int64_t frame, int64_t us, int64_t read_from) {
	/* A seek the callback anchors: before `us` the position is short of
	 * `frame` and the data ahead of it, so it plays silence and reaches
	 * the frame exactly then (render_add). */
	frame = std::max<int64_t>(0, frame);
	const bool before = read_from >= 0 && read_from < frame && frame - read_from <= m_rate && !m_history.empty();
	m_seek_read.store(before ? read_from : -1, std::memory_order_relaxed);
	m_seek_target.store(frame, std::memory_order_relaxed);
	m_seek_anchor_us.store(us, std::memory_order_relaxed);
	m_generation.fetch_add(1, std::memory_order_release);
	wake_reader();
}

void snurra_deck::fade(int64_t start_us, int64_t length_us, float from, float to, bool power) {
	m_fade_sequence.fetch_add(1, std::memory_order_acq_rel);
	m_fade_start.store(start_us, std::memory_order_relaxed);
	m_fade_length.store(length_us, std::memory_order_relaxed);
	m_fade_from.store(from, std::memory_order_relaxed);
	m_fade_to.store(to, std::memory_order_relaxed);
	m_fade_power.store(power, std::memory_order_relaxed);
	m_fade_sequence.fetch_add(1, std::memory_order_release);
}

void snurra_deck::set_envelope(const envelope_t &points) {
	const int count = int(std::min<size_t>(points.size(), ENVELOPE_POINTS));
	m_envelope_sequence.fetch_add(1, std::memory_order_acq_rel);
	for (int i = 0; i < count; ++i) {
		m_envelope_frame[i].store(points[size_t(i)].first, std::memory_order_relaxed);
		m_envelope_gain[i].store(points[size_t(i)].second, std::memory_order_relaxed);
	}
	m_envelope_count.store(count, std::memory_order_relaxed);
	m_envelope_sequence.fetch_add(1, std::memory_order_release);
}

void snurra_deck::set_automation(int curve, const envelope_t &points) {
	if (curve < 0 || curve >= AUTOMATIONS) return;
	const int count = int(std::min<size_t>(points.size(), ENVELOPE_POINTS));
	m_automation_sequence.fetch_add(1, std::memory_order_acq_rel);
	for (int i = 0; i < count; ++i) {
		m_automation_frame[curve][i].store(points[size_t(i)].first, std::memory_order_relaxed);
		m_automation_value[curve][i].store(points[size_t(i)].second, std::memory_order_relaxed);
	}
	m_automation_count[curve].store(count, std::memory_order_relaxed);
	m_automation_sequence.fetch_add(1, std::memory_order_release);
}

const snurra_deck::automation_snapshot &snurra_deck::automation_now() {
	/* As the envelope: a few tries, and the last whole one otherwise. */
	for (int attempt = 0; attempt < 4; ++attempt) {
		const uint32_t before = m_automation_sequence.load(std::memory_order_acquire);
		if (before & 1) continue;
		automation_snapshot automation;
		for (int curve = 0; curve < AUTOMATIONS; ++curve) {
			envelope_snapshot &one = automation.curve[curve];
			one.count = std::clamp(m_automation_count[curve].load(std::memory_order_relaxed), 0, int(ENVELOPE_POINTS));
			for (int i = 0; i < one.count; ++i) {
				one.frame[i] = m_automation_frame[curve][i].load(std::memory_order_relaxed);
				one.gain[i] = m_automation_value[curve][i].load(std::memory_order_relaxed);
			}
		}
		std::atomic_thread_fence(std::memory_order_acquire);
		if (m_automation_sequence.load(std::memory_order_relaxed) == before) {
			m_automation_last = automation;
			break;
		}
	}
	return m_automation_last;
}

float snurra_deck::automation_at(const envelope_snapshot &curve, double frame, float none) {
	if (curve.count == 0) return none;
	int segment = 0;
	return envelope_gain(curve, segment, int64_t(std::floor(frame)));
}

float snurra_deck::automation_step(const envelope_snapshot &curve, int &segment, int64_t frame, float none) {
	/* Before its first point, as without one: a switch is thrown there. */
	if (curve.count == 0 || frame < curve.frame[0]) return none;
	const int last = curve.count - 1;
	if (frame >= curve.frame[last]) return curve.gain[last];
	if (segment < 0 || segment >= last || frame < curve.frame[segment]) segment = 0;
	while (frame >= curve.frame[segment + 1]) ++segment;
	return curve.gain[segment];
}

float snurra_deck::step_at(const envelope_t &points, double frame) {
	float value = 0;
	for (const auto &point : points) {
		if (double(point.first) > frame) break;
		value = point.second;
	}
	return value;
}

float snurra_deck::line_at(const envelope_t &points, int &segment, double frame) {
	if (points.empty()) return 1;
	if (frame <= double(points.front().first)) return points.front().second;
	if (frame >= double(points.back().first)) return points.back().second;
	const int last = int(points.size()) - 1;
	if (segment < 0 || segment >= last || frame < double(points[size_t(segment)].first)) segment = 0;
	while (frame >= double(points[size_t(segment) + 1].first)) ++segment;
	const double from = double(points[size_t(segment)].first);
	const double span = double(points[size_t(segment) + 1].first) - from;
	const double t = span > 0 ? (frame - from) / span : 1;
	return float(points[size_t(segment)].second + (points[size_t(segment) + 1].second - points[size_t(segment)].second) * t);
}

const snurra_deck::envelope_snapshot &snurra_deck::envelope_now() {
	/* As the fade: a few tries, and the last whole one otherwise. */
	for (int attempt = 0; attempt < 4; ++attempt) {
		const uint32_t before = m_envelope_sequence.load(std::memory_order_acquire);
		if (before & 1) continue;
		envelope_snapshot envelope;
		envelope.count = std::clamp(m_envelope_count.load(std::memory_order_relaxed), 0, int(ENVELOPE_POINTS));
		for (int i = 0; i < envelope.count; ++i) {
			envelope.frame[i] = m_envelope_frame[i].load(std::memory_order_relaxed);
			envelope.gain[i] = m_envelope_gain[i].load(std::memory_order_relaxed);
		}
		std::atomic_thread_fence(std::memory_order_acquire);
		if (m_envelope_sequence.load(std::memory_order_relaxed) == before) {
			m_envelope_last = envelope;
			break;
		}
	}
	return m_envelope_last;
}

/* `segment` is the caller's cursor, carried from frame to frame: frames
 * mostly go forward, so it moves on rather than searching again. */
float snurra_deck::envelope_gain(const envelope_snapshot &envelope, int &segment, int64_t frame) {
	if (envelope.count == 0) return 1;
	if (frame <= envelope.frame[0]) return envelope.gain[0];
	const int last = envelope.count - 1;
	if (frame >= envelope.frame[last]) return envelope.gain[last];
	if (segment < 0 || segment >= last || frame < envelope.frame[segment]) segment = 0;
	while (frame >= envelope.frame[segment + 1]) ++segment;
	const int64_t from = envelope.frame[segment];
	const int64_t span = envelope.frame[segment + 1] - from;
	const float t = span > 0 ? float(double(frame - from) / double(span)) : 1.0f;
	return envelope.gain[segment] + (envelope.gain[segment + 1] - envelope.gain[segment]) * t;
}

snurra_deck::fade_t snurra_deck::fade_snapshot() {
	/* A few tries; a writer is a handful of stores away from done, and if
	 * it is not, the last whole fade serves for one more period. */
	for (int attempt = 0; attempt < 4; ++attempt) {
		const uint32_t before = m_fade_sequence.load(std::memory_order_acquire);
		if (before & 1) continue;
		fade_t fade{ m_fade_start.load(std::memory_order_relaxed), m_fade_length.load(std::memory_order_relaxed),
			     m_fade_from.load(std::memory_order_relaxed), m_fade_to.load(std::memory_order_relaxed),
			     m_fade_power.load(std::memory_order_relaxed) };
		std::atomic_thread_fence(std::memory_order_acquire);
		if (m_fade_sequence.load(std::memory_order_relaxed) == before) {
			m_fade_last = fade;
			break;
		}
	}
	return m_fade_last;
}

float snurra_deck::fade_at(int64_t us) const {
	return fade_gain(fade_t{ m_fade_start.load(std::memory_order_relaxed), m_fade_length.load(std::memory_order_relaxed),
	                         m_fade_from.load(std::memory_order_relaxed), m_fade_to.load(std::memory_order_relaxed),
	                         m_fade_power.load(std::memory_order_relaxed) },
	                 us);
}

float snurra_deck::fade_gain(const fade_t &fade, int64_t us) const {
	if (us < fade.start_us) return fade.from;
	if (fade.length_us <= 0 || us >= fade.start_us + fade.length_us) return fade.to;
	const float t = float(double(us - fade.start_us) / double(fade.length_us));
	if (fade.power) {
		const float angle = t * float(M_PI_2);
		return fade.from * std::cos(angle) + fade.to * std::sin(angle);
	}
	return fade.from + (fade.to - fade.from) * t;
}

void snurra_deck::last_rendered(int64_t &frame, int64_t &us, int64_t &advanced) const {
	/* A seek asked and not yet rendered: where it was asked, held there --
	 * so a second jump made before the output's next period goes on from
	 * the first, not from where the deck was. */
	const uint64_t asked = m_generation.load(std::memory_order_acquire);
	if (asked != m_published_generation.load(std::memory_order_acquire)) {
		frame = m_seek_target.load(std::memory_order_relaxed);
		const int64_t anchor = m_seek_anchor_us.load(std::memory_order_relaxed);
		us = anchor != INT64_MIN ? anchor : snurra_clock_us();
		advanced = 0;
		return;
	}
	for (;;) {
		const uint32_t before = m_published_sequence.load(std::memory_order_acquire);
		if (before & 1) continue;
		frame = m_published_frame.load(std::memory_order_relaxed);
		us = m_published_us.load(std::memory_order_relaxed);
		advanced = m_published_advanced.load(std::memory_order_relaxed);
		std::atomic_thread_fence(std::memory_order_acquire);
		if (m_published_sequence.load(std::memory_order_relaxed) == before) break;
	}
}

uint32_t snurra_deck::scope(float *out, int count) const {
	count = std::clamp(count, 0, SCOPE);
	const uint32_t at = m_scope_at.load(std::memory_order_acquire);
	for (int i = 0; i < count; ++i) out[i] = m_scope[(at - uint32_t(count) + uint32_t(i)) % SCOPE].load(std::memory_order_relaxed);
	return at;
}

int64_t snurra_deck::position_at(int64_t us) const {
	/*
	 * A timed seek asked and its moment not come: the old place is what is
	 * heard, and is reported. Reported as the target held, the time shown
	 * read the target, then the old place once the callback took the seek,
	 * then the target again, for some 100 ms before every jump and every
	 * loop's way back (2026-11-14).
	 */
	const int64_t anchor = m_seek_anchor_us.load(std::memory_order_relaxed);
	if (anchor != INT64_MIN && us < anchor
	    && m_generation.load(std::memory_order_acquire) != m_published_generation.load(std::memory_order_acquire)) {
		int64_t frame = 0;
		int64_t at = 0;
		int64_t advanced = 0;
		for (;;) {
			const uint32_t before = m_published_sequence.load(std::memory_order_acquire);
			if (before & 1) continue;
			frame = m_published_frame.load(std::memory_order_relaxed);
			at = m_published_us.load(std::memory_order_relaxed);
			advanced = m_published_advanced.load(std::memory_order_relaxed);
			std::atomic_thread_fence(std::memory_order_acquire);
			if (m_published_sequence.load(std::memory_order_relaxed) == before) break;
		}
		const double tempo = m_published_tempo.load(std::memory_order_relaxed);
		const int64_t along = advanced > 0 ? int64_t(std::llround(double(snurra_us_to_frames(us - at, m_rate)) * tempo)) : 0;
		return std::max<int64_t>(0, looped(frame, frame + along));
	}
	return planned_at(us);
}

int64_t snurra_deck::aimed_at(int64_t us) const {
	const int64_t anchor = m_seek_anchor_us.load(std::memory_order_relaxed);
	const int64_t planned = planned_at(us);
	if (anchor == INT64_MIN || us >= anchor || m_generation.load(std::memory_order_acquire) == m_published_generation.load(std::memory_order_acquire))
		return planned;
	return std::max<int64_t>(0, planned - int64_t(std::llround(double(snurra_us_to_frames(anchor - us, m_rate)) * double(tempo()))));
}

/* As the callback turns it: from inside the loop and carried past its
 * end, back into it -- a frame published before a turn, carried along;
 * and carried back before its start, to its end -- a period is rendered
 * ahead of when it is heard, so a moment before a period just turned is
 * the pass before's last frames, not those before the loop. */
int64_t snurra_deck::looped(int64_t from_frame, int64_t frame) const {
	const int64_t to = m_loop_to.load(std::memory_order_acquire);
	const int64_t from = m_loop_from.load(std::memory_order_relaxed);
	if (to <= from || from_frame < from || from_frame >= to || (frame >= from && frame < to)) return frame;
	int64_t into = (frame - from) % (to - from);
	if (into < 0) into += to - from;
	return from + into;
}

int64_t snurra_deck::planned_at(int64_t us) const {
	int64_t frame = 0;
	int64_t at = 0;
	int64_t advanced = 0;
	last_rendered(frame, at, advanced);
	/* Carried along the clock, but never past what was rendered moving: a
	 * paused or starved deck stays put. */
	const double tempo = m_published_tempo.load(std::memory_order_relaxed);
	const int64_t along = advanced > 0 ? int64_t(std::llround(double(snurra_us_to_frames(us - at, m_rate)) * tempo)) : 0;
	return std::max<int64_t>(0, looped(frame, frame + along));
}

/* ---- the reader thread ----------------------------------------------- */

void snurra_deck::read_loop() {
	snurra_name_thread("snurra deck");
	uint64_t generation = 0;
	block *spare = nullptr;
	bool ended = false;
	bool gave_any = false;   /* a frame, ever: a source ending without one could not be read */
	/* Nothing can take its blocks: the output is held, it does not play. */
	const auto resting = [this] { return snurra_app_at_rest() && !m_playing.load(std::memory_order_acquire); };
	/* Looks in a row with nothing to do, the deck not playing. */
	int idle = 0;
	/* What it must see at once, waiting long (wake_reader). */
	const auto woken = [this, &generation] {
		return m_stop.load(std::memory_order_relaxed) || m_generation.load(std::memory_order_acquire) != generation
		       || m_stems_waiting.load(std::memory_order_acquire) || m_stand_in_length.load(std::memory_order_acquire) >= 0 || m_playing.load(std::memory_order_acquire);
	};
	/* At rest a second at a time, until woken. Stopped and with nothing to
	 * do for 50 looks, a tenth: a hand scratching a stopped deck takes
	 * blocks and wakes no one, and the two seconds read ahead last far
	 * longer than that. Else the old short look. */
	const auto wait = [this, &resting, &woken, &idle](int ms) {
		idle = m_playing.load(std::memory_order_acquire) ? 0 : std::min(idle + 1, 50);
		m_reader_looks.fetch_add(1, std::memory_order_relaxed);
		const bool rest = resting();
		if (!rest && idle < 50) {
			std::this_thread::sleep_for(std::chrono::milliseconds(ms));
			return;
		}
		std::unique_lock<std::mutex> hold(m_reader_lock);
		m_reader_wake.wait_for(hold, std::chrono::milliseconds(rest ? 1000 : 100), woken);
	};
	int dry_said = 0;
	while (!m_stop.load(std::memory_order_relaxed)) {
		/* Said here: the callback, which found it so, never logs. */
		if (const int dry = m_ran_dry.load(std::memory_order_relaxed); dry != dry_said) {
			qCInfo(deck_log, "a playing deck ran dry at %.1f s, its reader or its bytes late: %d time(s) since it was loaded",
			       double(m_source->position()) / m_rate, dry);
			dry_said = dry;
		}
		/* A stand-in told its length: on this thread, the source's own. */
		const int64_t told = m_stand_in_length.exchange(-1, std::memory_order_acq_rel);
		if (told >= 0 && m_source->stand_in()) {
			m_source->set_length(told);
			m_length.store(told, std::memory_order_relaxed);
			ended = false;
		}
		const uint64_t now = m_generation.load(std::memory_order_acquire);
		if (now != generation) {
			generation = now;
			idle = 0;   /* the callback gives back the blocks of before in a moment */
			m_reader_generation = now;
			const int wanted = m_audio_wanted.load(std::memory_order_acquire);
			if (wanted >= 0 && wanted != m_audio_track.load(std::memory_order_relaxed) && m_source->choose_audio_track(wanted))
				m_audio_track.store(m_source->audio_track(), std::memory_order_release);
			const int64_t read = m_seek_read.load(std::memory_order_relaxed);
			m_source->seek(read >= 0 ? read : m_seek_target.load(std::memory_order_relaxed));
			for (auto &stem : m_stem_sources) stem->seek(m_source->position());
			ended = false;
		}
		/* Stems given since: from the block after the last one read. */
		if (m_stems_waiting.exchange(false, std::memory_order_acq_rel) && m_stem_sources.empty() && !m_source->stand_in()) {
			QString stems;
			{
				std::lock_guard<std::mutex> lock(m_stems_mutex);
				stems = m_stems_asked;
			}
			open_stems(stems, m_length.load(std::memory_order_relaxed), [this] { return m_stop.load(std::memory_order_relaxed); });
			add_stems(generation);
		}
		if (ended) {
			/* At its end until it is moved: as when full, below. */
			wait(10);
			continue;
		}
		if (!spare && !m_free.pop(spare)) {
			/* Full: the lead is read, 96 blocks of 21 ms at 48 kHz, and
			 * looked at again in 4 ms: a render, a bounce or a train's next
			 * deck takes blocks faster than they are heard, and a 20 ms wait
			 * per refill left a test's render short of its second's budget
			 * and a train's next deck silent at its crossing (2026-12-28).
			 * The callback frees blocks and may wake no one, so the look is
			 * the only way to see room. Only at rest (app_state.h), with the
			 * output held and the deck not playing, nothing can be taken: it
			 * waits then, a second at a time, for a seek, playing, stems or
			 * its end -- a paused deck behind woke 250 times a second for
			 * nothing, 2.8 % of a core on the emulator. In front, stopped,
			 * it did so still: a tenth of a second at a time there. */
			wait(4);
			continue;
		}
		idle = 0;
		spare->stem_count.store(0, std::memory_order_relaxed);
		spare->generation = generation;
		spare->start = m_source->position();
		spare->frames = m_source->read(spare->data, BLOCK_FRAMES);
		if (spare->frames > 0) {
			if (!m_stem_sources.empty()) read_stems(spare);
			gave_any = true;
			m_filled.push(spare);
			spare = nullptr;
		} else if (m_source->at_end()) {
			ended = true;
			if (!gave_any && spare->start == 0) m_failed.store(true, std::memory_order_release);
			m_ended_generation.store(int64_t(generation), std::memory_order_release);
		} else {
			/* Not here yet: a source still arriving. */
			std::this_thread::sleep_for(std::chrono::milliseconds(5));
		}
	}
}

/* The stems' frames for the block just read, from the same frame: a stem
 * somewhere else -- the source's read began past where it was asked --
 * is moved there first; one short is silent for the rest. */
void snurra_deck::read_stems(block *into) {
	for (size_t k = 0; k < m_stem_sources.size(); ++k) {
		snurra_source &stem = *m_stem_sources[k];
		float *to = into->stems + k * 2 * BLOCK_FRAMES;
		if (stem.position() != into->start) stem.seek(into->start);
		int got = 0;
		while (got < into->frames) {
			const int more = stem.read(to + 2 * got, into->frames - got);
			if (more <= 0) break;
			got += more;
		}
		std::fill(to + 2 * got, to + 2 * into->frames, 0.0f);
	}
	/* Last: the callback may have the block already (add_stems). */
	into->stem_count.store(int(m_stem_sources.size()), std::memory_order_release);
}

/* Stems just opened, read into what is read ahead of the mix, in its
 * order: a tune's stems are found a moment after it is loaded, and were
 * otherwise first heard past all that the reader had already given. A
 * block's mix is not touched, nor is a block taken back: only this thread
 * writes one, and its stems count only once they are there. */
void snurra_deck::add_stems(uint64_t generation) {
	if (m_stem_sources.empty()) return;
	std::vector<block *> given;
	for (int i = 0; i < BLOCKS; ++i)
		if (m_blocks[i].generation == generation && m_blocks[i].frames > 0) given.push_back(&m_blocks[i]);
	std::sort(given.begin(), given.end(), [](const block *one, const block *other) { return one->start < other->start; });
	for (block *one : given) {
		/* A jump meanwhile: what was read is for nobody. */
		if (m_stop.load(std::memory_order_relaxed) || m_generation.load(std::memory_order_acquire) != generation) return;
		read_stems(one);
	}
	qCDebug(deck_log, "%d stems read into the %d blocks read ahead of them", int(m_stem_sources.size()), int(given.size()));
}

/* ---- the callback ----------------------------------------------------- */

/* The pending seek's moment: its generation seen from here, its frame
 * placed on this moment, the old place's block let go and the new one's
 * first, held till now, taken up. */
void snurra_deck::switch_to_pending(int64_t us, int i) {
	m_pending = false;
	keep_tail(i);
	m_seen_generation = m_pending_generation;
	m_position = m_pending_frame;
	m_anchored = true;
	m_anchor_frame = m_pending_frame;
	m_anchor_us = us;
	m_locked.store(false, std::memory_order_release);
	m_finished.store(false, std::memory_order_relaxed);
	m_speed = false;
	if (m_current) m_free.push(m_current);
	m_current = m_held;
	m_held = nullptr;
	m_offset = 0;
}

/*
 * The old place's next frames, from the block it was playing, before that
 * block is let go -- only where it was being heard: a paused seek or a
 * tile not yet sounding has nothing to fade out. The tail is what is
 * left of that block, up to 5 ms; the new place rises over exactly that
 * length as the tail falls, so the two always sum whole -- a fixed 5 ms
 * rise against a shorter tail dipped the sum to 0.67.
 */
void snurra_deck::keep_tail(int from) {
	m_tail_len = m_tail_at = 0;
	if (!m_sounded || !m_current) return;
	const int n = std::min(TAIL, m_current->frames - m_offset);
	for (int j = 0; j < n; ++j) {
		m_tail[2 * j] = m_current->data[2 * (m_offset + j)];
		m_tail[2 * j + 1] = m_current->data[2 * (m_offset + j) + 1];
	}
	m_tail_len = std::max(0, n);
	m_tail_from = from;
}

/* A frame played, into the history; a jump -- a seek -- begins it again,
 * so what is held is always one unbroken run of the track. */
void snurra_deck::keep(int64_t frame, float left, float right) {
	const int64_t size = int64_t(m_history.size() / 2);
	if (frame != m_history_end) m_history_first = frame;
	m_history_end = frame + 1;
	if (m_history_end - m_history_first > size) m_history_first = m_history_end - size;
	const size_t at = size_t(frame % size) * 2;
	m_history[at] = left;
	m_history[at + 1] = right;
}

bool snurra_deck::history_frame(int64_t frame, float &left, float &right) const {
	if (m_history.empty() || frame < m_history_first || frame >= m_history_end) return false;
	const size_t at = size_t(frame % int64_t(m_history.size() / 2)) * 2;
	left = m_history[at];
	right = m_history[at + 1];
	return true;
}

bool snurra_deck::ask_sample(int64_t from, int64_t frames) {
	if (frames <= 0 || m_sample_state.load(std::memory_order_acquire) != 0) return false;
	m_sample.assign(size_t(2 * frames), 0.0f);
	m_sample_from = from;
	m_sample_state.store(1, std::memory_order_release);
	return true;
}

void snurra_deck::cancel_sample() {
	int asked = 1;
	if (m_sample_state.compare_exchange_strong(asked, 0, std::memory_order_acq_rel)) return;
	std::vector<float> dropped;
	take_sample(dropped);
}

bool snurra_deck::take_sample(std::vector<float> &stereo) {
	if (m_sample_state.load(std::memory_order_acquire) != 2) return false;
	stereo.clear();
	if (m_sample_got) stereo.swap(m_sample);
	m_sample.clear();
	m_sample_state.store(0, std::memory_order_release);
	return true;
}

/* The callback's: no allocation, the buffer the GUI made -- unless the
 * GUI took the asking back first (cancel_sample). */
void snurra_deck::make_sample() {
	int asked = 1;
	if (!m_sample_state.compare_exchange_strong(asked, 3, std::memory_order_acq_rel)) return;
	const int64_t frames = int64_t(m_sample.size() / 2);
	m_sample_got = m_sample_from >= m_history_first && m_sample_from + frames <= m_history_end;
	for (int64_t i = 0; m_sample_got && i < frames; ++i)
		history_frame(m_sample_from + i, m_sample[size_t(2 * i)], m_sample[size_t(2 * i + 1)]);
	m_sample_state.store(2, std::memory_order_release);
}

bool snurra_deck::next_frame(float &left, float &right, float *sent) {
	if (sent) sent[0] = sent[1] = 0;
	/* Let go behind the newest frame played: those frames again, from the
	 * history, until the reader's next is the one wanted. */
	if (m_replay) {
		if (m_position < m_history_end && history_frame(m_position, left, right)) return true;
		m_replay = false;
	}
	for (;;) {
		if (!m_current) {
			if (m_held) return false;   /* the pending seek's: not until its moment */
			if (!m_filled.pop(m_current)) return false;
			m_offset = 0;
			if (m_pending && m_current->generation == m_pending_generation) {
				m_held = m_current;
				m_current = nullptr;
				return false;
			}
			if (m_current->generation != m_seen_generation) {
				m_free.push(m_current);
				m_current = nullptr;
				continue;
			}
		}
		const int64_t here = m_current->start + m_offset;
		if (here < m_position) {
			/* Behind the position: skipped, as a seek or an anchor asks --
			 * kept in the history where the seek read from before it. */
			const int skip = int(std::min<int64_t>(m_position - here, m_current->frames - m_offset));
			if (m_keep_from >= 0 && here >= m_keep_from && !m_history.empty())
				for (int k = 0; k < skip; ++k)
					keep(here + k, m_current->data[2 * (m_offset + k)], m_current->data[2 * (m_offset + k) + 1]);
			m_offset += skip;
		} else if (here > m_position) {
			/* Data starts later than this frame: silence until it does. */
			left = right = 0;
			return true;
		} else {
			left = m_current->data[2 * m_offset];
			right = m_current->data[2 * m_offset + 1];
			m_keep_from = -1;   /* reached: what is skipped later was never read for */
			if (const int count = m_current->stem_count.load(std::memory_order_acquire); count > 0) {
				/* The stems at their levels, and what Demucs gave to none of
				 * them -- the mix less their sum, 14 dB under the music in
				 * an MP3 measured (2026-12-15) -- at their levels' mean:
				 * so m mix + sum (level - m) stem, m the mean. Every level
				 * 1, the source itself; one cut, the others whole and that
				 * remainder at three quarters; one alone, it at a quarter;
				 * all off, silence, where `mix + (level - 1) stem` left the
				 * remainder playing whole (the holder: "there is still some
				 * left when switching off all 4"). Each level moves over
				 * 10 ms, frame by frame. */
				const float step = 100.0f / float(m_rate);
				float mean = 0;   /* the levels' mean */
				bool whole = true;
				for (int k = 0; k < count; ++k) {
					const float want = m_stem_level[k].load(std::memory_order_relaxed);
					float &now = m_stem_now[k];
					if (now != want) now = now < want ? std::min(want, now + step) : std::max(want, now - step);
					/* Its share as heard, sent to the effects: split off
					 * from what is heard after the stretch (render_dry). */
					const float send_want = m_sending && m_stem_fx[k].load(std::memory_order_relaxed) ? 1.0f : 0.0f;
					float &send = m_send_now[k];
					if (send != send_want) send = send < send_want ? std::min(send_want, send + step) : std::max(send_want, send - step);
					mean += now / float(count);
					whole = whole && now == 1.0f && (send == 0 || !sent);
				}
				if (!whole) {
					left *= mean;
					right *= mean;
					for (int k = 0; k < count; ++k) {
						const float now = m_stem_now[k], send = m_send_now[k];
						const float *stem = m_current->stems + size_t(k) * 2 * BLOCK_FRAMES + 2 * m_offset;
						left += (now - mean) * stem[0];
						right += (now - mean) * stem[1];
						if (sent && send > 0) {
							sent[0] += send * now * stem[0];
							sent[1] += send * now * stem[1];
						}
					}
				}
			}
			++m_offset;
			if (!m_history.empty()) keep(here, left, right);
		}
		if (m_offset >= m_current->frames) {
			m_free.push(m_current);
			m_current = nullptr;
		}
		if (here == m_position) return true;
	}
}

double snurra_deck::filter_corner(float position) {
	const double away = std::abs(double(position));
	if (away < 0.02) return 0;
	/* Even steps of the knob, even steps of pitch: an exponential sweep. */
	const double along = (std::min(away, 1.0) - 0.02) / 0.98;
	return position < 0 ? 20000.0 * std::pow(80.0 / 20000.0, along) : 20.0 * std::pow(8000.0 / 20.0, along);
}

void snurra_deck::make_filter(snurra_isolator::biquad_t &f, double corner, bool high, int rate) {
	const double w = 2 * M_PI * std::min(corner, 0.45 * rate) / rate;
	const double cw = std::cos(w), alpha = std::sin(w) / (2 * M_SQRT1_2);
	const double a0 = 1 + alpha;
	f.b0 = (high ? (1 + cw) / 2 : (1 - cw) / 2) / a0;
	f.b1 = (high ? -(1 + cw) : 1 - cw) / a0;
	f.b2 = f.b0;
	f.a1 = -2 * cw / a0;
	f.a2 = (1 - alpha) / a0;
}

void snurra_deck::set_eq(float low_db, float mid_db, float high_db) {
	snurra_eq eq;
	eq.set_part(0, low_db);
	eq.set_part(1, mid_db);
	eq.set_part(2, high_db);
	set_eq(eq);
}

void snurra_deck::set_tone(const float add[3]) {
	for (int band = 0; band < 3; ++band) m_tone_db[band].store(std::isfinite(add[band]) ? std::clamp(add[band], -12.0f, 12.0f) : 0.0f, std::memory_order_relaxed);
}

void snurra_deck::set_eq(const snurra_eq &eq) {
	/* What each band is heard at: its shape moved by its part's knob. */
	auto band = [](float db) { return std::isnan(db) ? 0.0f : db <= SNURRA_EQ_KILL ? SNURRA_EQ_KILL : std::min(db, 6.0f); };
	for (int fine = 0; fine < SNURRA_EQ_BANDS; ++fine) m_eq_db[fine].store(band(eq.level(fine)), std::memory_order_relaxed);
	m_eq_splits.store(eq.splits & snurra_eq::TWELVE, std::memory_order_relaxed);
}

/*
 * The isolator's crossovers, fixed for the deck's rate: Linkwitz-Riley 8,
 * a fourth-order Butterworth twice -- the Audio EQ Cookbook's sections at
 * Q 0.54 and 1.31 -- as Mixxx's isolator, since a kill must be one: a
 * fourth order's 24 dB an octave left a killed high band's 8 kHz at -27
 * dB, an octave from its split. A Linkwitz-Riley's low and high pass add
 * to an allpass, flat. Above 250 Hz is split again at 4 kHz, so the low
 * band goes through that split's allpass too, or the three would not add
 * up flat: the band's own phase against the two above it.
 */
void snurra_isolator::make(int rate, quint16 layout) {
	enum kind_t { low_pass, high_pass, all_pass };
	auto section = [rate](biquad_t &made, double hz, double q, kind_t kind) {
		const double w = 2 * M_PI * hz / rate;
		const double cosw = std::cos(w);
		const double alpha = std::sin(w) / (2 * q);
		double b0, b1, b2;
		if (kind == low_pass) {
			b0 = b2 = (1 - cosw) / 2;
			b1 = 1 - cosw;
		} else if (kind == high_pass) {
			b0 = b2 = (1 + cosw) / 2;
			b1 = -(1 + cosw);
		} else {
			b0 = 1 - alpha;
			b1 = -2 * cosw;
			b2 = 1 + alpha;
		}
		const double a0 = 1 + alpha;
		made = biquad_t{};
		made.b0 = (b0 / a0);
		made.b1 = (b1 / a0);
		made.b2 = (b2 / a0);
		made.a1 = (-2 * cosw / a0);
		made.a2 = ((1 - alpha) / a0);
	};
	const double q[2] = { 1 / (2 * std::cos(M_PI / 8)), 1 / (2 * std::cos(3 * M_PI / 8)) };
	splits = 0;
	count = 0;
	for (int j = 0; j < SNURRA_EQ_BANDS - 1; ++j) {
		if (!((layout >> j) & 1) || SNURRA_EQ_CROSSOVERS[j] >= 0.45 * rate) continue;
		const double hz = SNURRA_EQ_CROSSOVERS[j];
		for (int i = 0; i < 4; ++i) {
			section(below[j][i], hz, q[i % 2], low_pass);
			section(above[j][i], hz, q[i % 2], high_pass);
		}
		for (int i = 0; i < 2; ++i) section(align[j][i], hz, q[i], all_pass);
		used[count++] = j;
		splits = quint16(splits | (1u << j));
	}
	rest();
}

void snurra_isolator::gains(const snurra_eq &eq, float gain[SNURRA_EQ_BANDS]) const {
	int fine = 0;
	for (int band = 0; band <= count; ++band) {
		const float db = eq.level(fine);
		gain[band] = db <= SNURRA_EQ_KILL ? 0.0f : std::pow(10.0f, db / 20.0f);
		if (band < count) fine = used[band] + 1;
	}
}

namespace {

template <size_t N, typename section_t> double through(section_t (&sections)[N], double x, int channel) {
	for (section_t &made : sections) x = made.run(x, channel);
	return x;
}

}   // namespace

/*
 * Split from the bottom: at each crossover, the rest so far into the band
 * below it and the rest above. The bands already taken go through that
 * crossover's allpass before the new one joins them, so all add up flat:
 * each band's phase against those above it. With splits at 250 Hz and
 * 4 kHz this is the three-band isolator it was.
 */
float snurra_isolator::run(float x, int channel, const float gain[SNURRA_EQ_BANDS]) {
	double sum = 0, rest = x;
	for (int k = 0; k < count; ++k) {
		const int j = used[k];
		const double band = through(below[j], rest, channel);
		rest = through(above[j], rest, channel);
		if (k > 0) sum = through(align[j], sum, channel);
		sum += double(gain[k]) * band;
	}
	return float(sum + double(gain[count]) * rest);
}

namespace {

/* A section at e^{jw}, as it runs: (b0 + b1 z^-1 + b2 z^-2) / (1 + a1 z^-1 + a2 z^-2). */
std::complex<double> at(const snurra_isolator::biquad_t &made, std::complex<double> z1) {
	const std::complex<double> z2 = z1 * z1;
	return (double(made.b0) + double(made.b1) * z1 + double(made.b2) * z2) / (1.0 + double(made.a1) * z1 + double(made.a2) * z2);
}

template <size_t N> std::complex<double> chain(const snurra_isolator::biquad_t (&sections)[N], std::complex<double> z1) {
	std::complex<double> made = 1;
	for (const snurra_isolator::biquad_t &one : sections) made *= at(one, z1);
	return made;
}

}   // namespace

double snurra_isolator::response(double hz, int rate, const float gain[SNURRA_EQ_BANDS]) const {
	const std::complex<double> z1 = std::polar(1.0, -2 * M_PI * hz / rate);
	std::complex<double> sum = 0, rest = 1;
	for (int k = 0; k < count; ++k) {
		const int j = used[k];
		const std::complex<double> band = rest * chain(below[j], z1);
		rest *= chain(above[j], z1);
		if (k > 0) sum *= chain(align[j], z1);
		sum += double(gain[k]) * band;
	}
	return std::abs(sum + double(gain[count]) * rest);
}

void snurra_isolator::rest() {
	for (int j = 0; j < SNURRA_EQ_BANDS - 1; ++j) {
		for (int i = 0; i < 4; ++i) {
			below[j][i].rest();
			above[j][i].rest();
		}
		for (biquad_t &made : align[j]) made.rest();
	}
}


/*
 * Under the hand: the position goes where the hand has the record, its
 * speed eased so the sound glides rather than jumps -- toward the hand
 * over some 20 ms, at mean eight times the track's speed either way --
 * read between frames from the history, and silent where the record
 * stands still, as vinyl is. Ahead of what was played, the reader is
 * asked for more, which keeps it in the history as it comes.
 */
void snurra_deck::render_held(float *out, int frames, int64_t present_us) {
	if (!m_scratching) {
		m_scratching = true;
		m_scratch_at = m_speed ? m_stretch.position() : double(m_position);
		m_scratch_speed = 0;
		m_speed = false;
	}
	const double hand = m_hand_frame.load(std::memory_order_relaxed);
	const float level = m_level.load(std::memory_order_relaxed) * m_trim_now * m_mix.load(std::memory_order_relaxed);
	float pan_left = 1, pan_right = 1;
	pan_gains(m_pan.load(std::memory_order_relaxed), pan_left, pan_right);
	const int64_t first = int64_t(std::floor(m_scratch_at));
	const double from = m_scratch_at;
	for (int i = 0; i < frames; ++i) {
		const double wanted = std::clamp((hand - m_scratch_at) / (0.02 * m_rate), -8.0, 8.0);
		m_scratch_speed += (wanted - m_scratch_speed) * 0.01;
		m_scratch_at = std::max(double(m_history_first), m_scratch_at + m_scratch_speed);
		while (int64_t(std::floor(m_scratch_at)) + 2 > m_history_end) {
			float left = 0, right = 0;
			if (!next_frame(left, right)) break;
			++m_position;
		}
		const int64_t frame = int64_t(std::floor(m_scratch_at));
		float a_left = 0, a_right = 0, b_left = 0, b_right = 0;
		if (!history_frame(frame, a_left, a_right) || !history_frame(frame + 1, b_left, b_right)) continue;
		const float t = float(m_scratch_at - double(frame));
		const float gain = level * float(std::min(1.0, std::abs(m_scratch_speed) * 4));
		out[2 * i] += pan_left * gain * (a_left + (b_left - a_left) * t);
		out[2 * i + 1] += pan_right * gain * (a_right + (b_right - a_right) * t);
	}
	m_published_sequence.fetch_add(1, std::memory_order_acq_rel);
	m_published_frame.store(first, std::memory_order_relaxed);
	m_published_us.store(present_us, std::memory_order_relaxed);
	m_published_advanced.store(frames, std::memory_order_relaxed);
	m_published_tempo.store(float((m_scratch_at - from) / std::max(1, frames)), std::memory_order_relaxed);
	m_published_sequence.fetch_add(1, std::memory_order_release);
}

#ifdef CONFIG_SNURRA_FX
snurra_fx &snurra_deck::fx(int unit) {
	unit = std::clamp(unit, 0, FX_UNITS - 1);
	if (!m_fx_owned[unit]) {
		/* The frames' room before either unit is seen: the callback finds
		 * it made once it finds a unit. */
		if (m_fx_frames.empty()) {
			m_fx_frames.assign(size_t(2 * FX_FRAMES), 0.0f);
			m_fx_sent.assign(size_t(2 * FX_FRAMES), 0.0f);
		}
		m_fx_owned[unit] = std::make_unique<snurra_fx>(m_rate);
		m_fx[unit].store(m_fx_owned[unit].get(), std::memory_order_release);
	}
	return *m_fx_owned[unit];
}
#endif

bool snurra_deck::ring_out() {
	set_playing(false);
	bool rings = false;
#ifdef CONFIG_SNURRA_FX
	for (const std::unique_ptr<snurra_fx> &unit : m_fx_owned) {
		if (!unit) continue;
		rings = rings || (unit->active() && snurra_fx::trails(unit->kind()));
		unit->set_on(false);
		unit->set_loop(false);
	}
#endif
	return rings;
}

snurra_fx_settings snurra_deck::effect() const {
#ifdef CONFIG_SNURRA_FX
	const snurra_fx *chosen = m_fx[0].load(std::memory_order_acquire);
	return chosen ? chosen->settings() : snurra_fx_settings{};
#else
	return snurra_fx_settings{};
#endif
}

/*
 * The deck, then its effect units once it has one: its frames gathered
 * first, the units run over them, then added in. Always, not only while
 * one is on: a roll pressed begins at the step it was pressed in, which
 * a unit knows only from what it has been given. Off, a unit passes the
 * frames by exactly. Round the whole of the deck's rendering, so a deck
 * paused or under a hand goes through them as one that plays: an echo
 * rings on as the record is scratched.
 */
void snurra_deck::render_add(float *out, int frames, int64_t present_us) {
	/* A sample asked, whatever the deck is doing: paused or under a hand,
	 * its history is still there. */
	if (m_sample_state.load(std::memory_order_acquire) == 1) make_sample();
#ifndef CONFIG_SNURRA_FX
	/* Built without effects (Kconfig): the deck alone. */
	render_dry(out, frames, present_us);
#else
	snurra_fx *units[FX_UNITS];
	bool any = false;
	for (int u = 0; u < FX_UNITS; ++u) {
		units[u] = m_fx[u].load(std::memory_order_acquire);
		any = any || units[u];
	}
	if (!any || frames > FX_FRAMES) {
		render_dry(out, frames, present_us);
		return;
	}
	float *const made = m_fx_frames.data();
	std::fill(made, made + 2 * frames, 0.0f);
	/* Stems sent to the effects (set_stem_fx): rendered apart, the beat
	 * effects on them alone. Or while a send fades out. */
	bool sending = false;
	if (m_stem_count.load(std::memory_order_relaxed) > 0)
		for (int k = 0; k < STEMS; ++k) sending = sending || m_stem_fx[k].load(std::memory_order_relaxed) || m_send_now[k] > 0;
	float *const sent = sending ? m_fx_sent.data() : nullptr;
	if (sent) std::fill(sent, sent + 2 * frames, 0.0f);
	render_dry(made, frames, present_us, sent);
	/* A beat as long as it is heard: the grid's, at the tempo. Where in
	 * it, by the first frame just rendered -- but under a hand, whose
	 * place runs either way, by the units' own count. */
	const double period = m_beat_period.load(std::memory_order_relaxed);
	const double beat = period > 0 ? period / std::max(0.25, double(m_tempo.load(std::memory_order_relaxed))) : 0;
	double phase = -1;
	if (period > 0 && !m_scratching && m_published_advanced.load(std::memory_order_relaxed) > 0) {
		phase = (double(m_published_frame.load(std::memory_order_relaxed)) - m_beat_first.load(std::memory_order_relaxed)) / period;
		if (phase < 0) phase += std::ceil(-phase);
	}
	/* The colour first, then the rest in their row. */
	static constexpr int ORDER[FX_UNITS] = { COLOUR_UNIT, 0, 1, 2 };
	if (sent) {
		for (int u : ORDER)
			if (u != COLOUR_UNIT && units[u]) units[u]->process(sent, frames, beat, phase);
		for (int i = 0; i < 2 * frames; ++i) made[i] += sent[i];
		if (units[COLOUR_UNIT]) units[COLOUR_UNIT]->process(made, frames, beat, phase);
	} else {
		for (int u : ORDER)
			if (units[u]) units[u]->process(made, frames, beat, phase);
	}
	for (int i = 0; i < 2 * frames; ++i) out[i] += made[i];
#endif
}

void snurra_deck::render_dry(float *out, int frames, int64_t present_us, float *sent) {
	m_sending = sent != nullptr;   /* next_frame splits the sent part off */
	m_finished_at = -1;
	/* A hand on the platter: the scratch, and nothing of the rest. */
	if (m_hand_on.load(std::memory_order_acquire) && !m_history.empty()) {
		render_held(out, frames, present_us);
		return;
	}
	if (m_scratching) {
		/* Let go: on from where the hand left it, the frames between there
		 * and the newest played replayed from the history. */
		m_scratching = false;
		m_position = std::max(m_history_first, int64_t(std::floor(m_scratch_at)));
		m_replay = m_position < m_history_end;
		m_speed = false;
	}
	const bool playing = m_playing.load(std::memory_order_acquire);   /* first: see set_playing */
	const uint64_t generation = m_generation.load(std::memory_order_acquire);
	const int64_t asked_at = m_seek_anchor_us.load(std::memory_order_relaxed);
	/*
	 * A seek for a moment ahead, while sounding: the old place plays on
	 * until that moment and the switch is made on its very frame, below --
	 * where dropping it at once, as any other seek does, left a silence
	 * the length of the wait at every jump.
	 */
	if (generation != m_seen_generation && generation != m_pending_generation && playing && m_sounded && !m_anchored
	    && asked_at != INT64_MIN && asked_at > present_us) {
		if (m_held) {
			m_free.push(m_held);
			m_held = nullptr;
		}
		m_pending = true;
		m_pending_generation = generation;
		m_pending_frame = m_seek_target.load(std::memory_order_relaxed);
		m_pending_us = asked_at;
		m_keep_from = m_seek_read.load(std::memory_order_relaxed);
	}
	if (generation != m_seen_generation && !(m_pending && generation == m_pending_generation)) {
		if (m_held) {
			m_free.push(m_held);
			m_held = nullptr;
		}
		m_pending = false;
		if (playing) keep_tail(0);
		/* A seek: what was read for before it is stale. */
		m_seen_generation = generation;
		m_position = m_seek_target.load(std::memory_order_relaxed);
		m_keep_from = m_seek_read.load(std::memory_order_relaxed);
		const int64_t anchor_us = m_seek_anchor_us.load(std::memory_order_relaxed);
		m_anchored = anchor_us != INT64_MIN;
		if (m_anchored) {
			m_anchor_frame = m_position;
			m_anchor_us = anchor_us;
		}
		m_locked.store(!m_anchored, std::memory_order_release);
		m_finished.store(false, std::memory_order_relaxed);
		m_speed = false;   /* the stretch begins again from the new place */
		/* Paused, a seek is heard as nothing: the slew down to silence was
		 * for the old position, and would otherwise sound the new one's
		 * first 5 ms -- and move it -- if the pause came in this period. */
		if (!playing) m_slew = 0;
		if (m_current) {
			m_free.push(m_current);
			m_current = nullptr;
		}
	}
	/* Stale blocks go back even while paused, or the reader waits on them --
	 * not the pending seek's, which are the next to play. */
	block *head = nullptr;
	while (!m_current && m_filled.peek(head) && head->generation != m_seen_generation
	       && !(m_pending && head->generation == m_pending_generation)) {
		m_filled.pop(head);
		m_free.push(head);
	}

	/* At its tempo: a handover's taker of a tile at +5 % must be where the
	 * giver is, which moves 1.05 frames a frame out. */
	if (m_anchored)
		m_position = m_anchor_frame
		             + std::llround(double(snurra_us_to_frames(present_us - m_anchor_us, m_rate))
		                            * double(m_tempo.load(std::memory_order_relaxed)));

	const fade_t fade = fade_snapshot();
	/* One of no length is a step, on the very frame a deck told to start
	 * then (start_at) sounds its first: told apart by microseconds, the
	 * two were a frame off as often as not, heard twice or not at all. */
	const int64_t step_at = snurra_us_to_frames(std::clamp<int64_t>(fade.start_us, present_us - 1000000, present_us + 1000000) - present_us, m_rate);
	/* The EQ asked: a gain a band, and whether it is heard at all. From
	 * the dry track it starts at rest and fades in, and back. Another
	 * layout fades this one out first, to be made anew in the quiet. */
	/* The automation, read for where this period ends in the track: the EQ
	 * glides there across it, as a knob turned does, and the filter's
	 * corner is stepped there every FILTER_STEP frames. */
	const automation_snapshot &automation = automation_now();
	const bool automated = automation.any();
	double auto_from = 0, auto_to = 0;
	if (automated) {
		auto_from = m_speed ? m_stretch.position() : double(m_position);
		auto_to = auto_from + double(frames) * double(m_tempo.load(std::memory_order_relaxed));
	}
	float auto_eq[3] = { 0, 0, 0 };
	if (automated)
		for (int part = 0; part < 3; ++part) auto_eq[part] = automation_at(automation.curve[AUTO_LOW + part], auto_to, 0.0f);
	snurra_eq asked;
	bool eq_asked = false;
	for (int fine = 0; fine < SNURRA_EQ_BANDS; ++fine) {
		asked.db[fine] = m_eq_db[fine].load(std::memory_order_relaxed);
		if (asked.db[fine] > SNURRA_EQ_KILL) asked.db[fine] += m_tone_db[fine <= 3 ? 0 : fine <= 7 ? 1 : 2].load(std::memory_order_relaxed);
		if (automated) asked.db[fine] = automated_band(asked.db[fine], auto_eq[part_of_band(fine)]);
		eq_asked = eq_asked || asked.db[fine] != 0;
	}
	asked.splits = quint16(m_eq_splits.load(std::memory_order_relaxed));
	const bool relayout = asked.splits != m_eq_layout;
	if (relayout && m_eq_wet == 0) {
		m_eq.make(m_rate, asked.splits);
		m_eq_sent.make(m_rate, asked.splits);
		m_eq_layout = asked.splits;
	}
	const bool eq_heard = eq_asked && asked.splits == m_eq_layout;
	float eq_target[SNURRA_EQ_BANDS];
	/* Fading out for another layout, or flat: the gains held as heard. */
	if (eq_heard) m_eq.gains(asked, eq_target);
	else std::copy(m_eq_gain, m_eq_gain + SNURRA_EQ_BANDS, eq_target);
	if (eq_heard && m_eq_wet == 0) {
		m_eq.rest();
		m_eq_sent.rest();
		for (float &gain : m_eq_gain) gain = 1;
	}
	const float eq_step = 100.0f / float(m_rate);   /* the whole way in 10 ms */
	/* The filter asked: its kind and corner. Another kind waits for this
	 * one to fade out; a corner moved is made anew each period, the
	 * section's state kept, as a knob turned sweeps it. */
	const float filter_knob = m_filter.load(std::memory_order_relaxed);
	const bool filter_automated = automated && automation.curve[AUTO_FILTER].count > 0;
	const float filter_asked = filter_automated ? automated_filter(filter_knob, automation_at(automation.curve[AUTO_FILTER], auto_to, 0.0f)) : filter_knob;
	const float filter_start = filter_automated ? automated_filter(filter_knob, automation_at(automation.curve[AUTO_FILTER], auto_from, 0.0f)) : filter_asked;
	/* The lane's strip under its curves, a frame at a time on their lines
	 * (the mute's a step, slewed); and the knob's colour, played for where
	 * the period ends as a hand's turn of the knob would be. */
	const bool level_automated = automated && automation.curve[AUTO_LANE_LEVEL].count > 0;
	const bool pan_automated = automated && automation.curve[AUTO_PAN].count > 0;
	const bool mute_automated = automated && automation.curve[AUTO_MUTE].count > 0;
	int level_segment = -1, pan_segment = -1, mute_segment = -1;
	const float pan_knob = m_pan.load(std::memory_order_relaxed);
#ifdef CONFIG_SNURRA_FX
	if (automated && automation.curve[AUTO_COLOUR].count > 0) {
		const int colour = m_colour_kind.load(std::memory_order_relaxed);
		snurra_fx *unit = m_fx[COLOUR_UNIT].load(std::memory_order_acquire);
		if (colour > 0 && unit) {
			const float knob = std::clamp(m_colour_knob.load(std::memory_order_relaxed) + automation_at(automation.curve[AUTO_COLOUR], auto_to, 0.0f), -1.0f, 1.0f);
			if (knob != m_colour_played || colour != m_colour_played_kind) {
				unit->play_colour(snurra_fx::colour_t(colour), knob);
				m_colour_played = knob;
				m_colour_played_kind = colour;
			}
		}
	} else {
		m_colour_played = 2;
	}
#endif
	const double corner = filter_corner(filter_asked);
	const bool filter_high = filter_asked > 0;
	if (corner > 0 && filter_high != m_filter_high && m_filter_wet == 0) {
		m_filter_high = filter_high;
		m_filter_made = 0;
	}
	const bool filter_heard = corner > 0 && filter_high == m_filter_high;
	/* From the dry track it starts at rest. */
	if (filter_heard && m_filter_wet == 0) {
		m_filter_section.rest();
		m_filter_sent.rest();
	}
	if (filter_heard && corner != m_filter_made) {
		make_filter(m_filter_section, corner, m_filter_high, m_rate);
		make_filter(m_filter_sent, corner, m_filter_high, m_rate);
		m_filter_made = corner;
	}
	const envelope_snapshot &envelope = envelope_now();
	int segment = -1;
	const float trim = m_trim.load(std::memory_order_relaxed);
	/* Unheard yet, it starts at the trim -- the slew too, which began at
	 * the level alone; else a unit a second. */
	if (m_trim_now < 0) {
		m_trim_now = trim;
		m_slew *= trim;
	} else if (m_position == 0) {
		m_trim_now = trim;
	} else {
		const float mean = float(frames) / float(m_rate);
		m_trim_now += std::clamp(trim - m_trim_now, -mean, mean);
	}
	const float level = m_level.load(std::memory_order_relaxed) * m_trim_now * m_mix.load(std::memory_order_relaxed);
	float pan_left = 1, pan_right = 1;
	pan_gains(m_pan.load(std::memory_order_relaxed), pan_left, pan_right);
	const float target = playing ? level : 0.0f;
	if (m_at_once) {
		m_slew = target;   /* the one before it stopped at full: so it begins */
		m_at_once = false;
	}
	const float step = 1.0f / (0.005f * float(m_rate));   /* 5 ms from silence to full */
	const bool ended = m_ended_generation.load(std::memory_order_acquire) == int64_t(m_seen_generation);
	int64_t end = m_end.load(std::memory_order_relaxed);
	if (const int64_t quiet = m_sound_end.load(std::memory_order_relaxed); quiet > 0 && (end <= 0 || quiet < end)) end = quiet;
	m_ends_at = end;
	m_source_over = ended;

	const float tempo = m_tempo.load(std::memory_order_relaxed);
	const bool key_lock = m_key_lock.load(std::memory_order_relaxed);
	const int shift = m_key_shift.load(std::memory_order_relaxed);
	const double pitch = shift == 0 ? 1.0 : std::pow(2.0, shift / 12.0);
	m_bend_left += double(m_bend_asked.exchange(0, std::memory_order_relaxed));
	/* Key lock alone changes nothing at the track's own tempo, and is on
	 * by default (2026-11-25): an untouched deck stays exact. */
	if (!m_speed && !m_anchored && (tempo != 1.0f || shift != 0 || m_bend_left != 0)) {
		m_speed = true;
		m_stretch.reset(m_position);
	}
	const int64_t loop_to = m_loop_to.load(std::memory_order_acquire);
	const int64_t loop_from = m_loop_from.load(std::memory_order_relaxed);
	/* The loop's turn, wherever it comes: before the period's first frame
	 * too, so what is published is where it is heard. */
	auto turn = [&](int64_t &heard) {
		if (loop_to <= loop_from || m_anchored || heard < loop_to) return false;
		if (m_history_first > loop_from || m_history_end < loop_to) {
			m_loop_missed.store(true, std::memory_order_relaxed);
			return false;
		}
		m_loop_missed.store(false, std::memory_order_relaxed);
		const int64_t to = loop_from + (heard - loop_to) % (loop_to - loop_from);
		m_position = to;
		m_replay = true;
		if (m_speed) m_stretch.reset(to);
		heard = to;
		/* Crossed into its start already, or else up out of a dip. */
		m_loop_since = m_loop_crossed ? LOOP_DIP : 0;
		m_loop_crossed = false;
		return true;
	};
	{
		int64_t heard = m_speed ? int64_t(std::floor(m_stretch.position())) : m_position;
		if (playing) turn(heard);
	}
	const int64_t first = m_speed ? int64_t(std::floor(m_stretch.position())) : m_position;
	int64_t advanced = 0;
	const bool metered = m_metered.load(std::memory_order_relaxed) || m_watched.load(std::memory_order_relaxed);
	uint32_t scope_at = m_scope_at.load(std::memory_order_relaxed);
	float last_gain = 0;
	for (int i = 0; i < frames; ++i) {
		if (m_slew < target) m_slew = std::min(target, m_slew + step);
		else if (m_slew > target) m_slew = std::max(target, m_slew - step);
		if (m_slew <= 0 && !playing) break;   /* paused: the position holds */

		float frame[snurra_stretch::CHANNELS] = {};
		float &left = frame[0];
		float &right = frame[1];
		float &sent_left = frame[2];    /* the stems sent to the effects (set_stem_fx) */
		float &sent_right = frame[3];
		/* On the frame nearest the moment: within half a frame of it. */
		if (m_pending && present_us + (int64_t(2 * i + 1) * 1000000) / (2 * m_rate) > m_pending_us)
			switch_to_pending(present_us + int64_t(i) * 1000000 / m_rate, i);
		int64_t heard = m_speed ? int64_t(std::floor(m_stretch.position())) : m_position;
		/* The loop's turn: back as far past its start as it is past its end,
		 * the frames from the history (set_loop). */
		const bool loop_kept = loop_to > loop_from && !m_anchored && m_history_first <= loop_from && m_history_end >= loop_to;
		turn(heard);
		if ((end > 0 && heard >= end) || (m_speed && m_over_at >= 0 && heard >= m_over_at)) {
			m_finished.store(true, std::memory_order_relaxed);
			m_finished_at = i;
			if (!playing) m_slew = 0;
			break;
		}
		/* A bend's share of this frame: a tenth at mean, the last exact. */
		const double bent = m_speed ? std::clamp(m_bend_left, -0.1, 0.1) : 0.0;
		/* Key lock holds the pitch where the tempo is moved; at the
		 * track's own tempo a bend is a hand on a platter, varispeed, as
		 * exact in time as the plain read (sync's nudge, 2026-11-25). */
		const bool have = m_speed ? m_stretch.next(frame, double(tempo) + bent, key_lock && tempo != 1.0f, pitch) : next_frame(left, right, frame + 2);
		if (have) {
			m_bend_left -= bent;
			m_flowed = m_seen_generation + 1;
		}
		if (!have) {
			if (m_anchored) {
				/* Not yet in step: the clock moves on regardless, at the
				 * tempo, so the frame it locks onto is the giver's. */
				const int64_t next_us = present_us + int64_t(i + 1) * 1000000 / m_rate;
				m_position = m_anchor_frame + std::llround(double(snurra_us_to_frames(next_us - m_anchor_us, m_rate)) * double(tempo));
				++advanced;
				continue;
			}
			if (ended) {
				m_finished.store(true, std::memory_order_relaxed);
				m_finished_at = i;
			}
			/* Nothing sounding to slew down from: paused while starved,
			 * the data that comes later must not play its first 5 ms. */
			if (!playing) m_slew = 0;
			else if (!ended && m_flowed == m_seen_generation + 1) m_ran_dry.fetch_add(1, std::memory_order_relaxed);
			m_flowed = 0;
			break;   /* starved: hold, and sound nothing until data comes */
		}
		bool just_locked = false;
		if (m_anchored) {
			m_anchored = false;
			just_locked = true;
			m_locked.store(true, std::memory_order_release);
		}
		/* The loop's last frames, crossed into the frames before its start
		 * as heard from the history, so the turn lands where those lead
		 * on: equal power, as two places in a track are two signals. */
		bool crossed = false;
		if (loop_kept && heard >= loop_from && heard < loop_to) {
			const int64_t ahead = loop_to - heard;
			const int64_t across = std::min<int64_t>(LOOP_FADE, (loop_to - loop_from) / 2);
			float before_left = 0;
			float before_right = 0;
			if (ahead <= across && m_history_first <= loop_from - across
			    && history_frame(loop_from - ahead, before_left, before_right)) {
				const double angle = (double(across - ahead) + 0.5) / double(across) * (M_PI / 2);
				const float stay = float(std::cos(angle));
				const float come = float(std::sin(angle));
				left = stay * left + come * before_left;
				right = stay * right + come * before_right;
				/* The history keeps the whole: what comes in is dry. */
				sent_left *= stay;
				sent_right *= stay;
				crossed = true;
			}
		}
		m_loop_crossed = crossed;
		const int64_t us = present_us + int64_t(i) * 1000000 / m_rate;
		float gain = m_slew * (fade.length_us > 0 ? fade_gain(fade, us) : i >= step_at ? fade.to : fade.from) * envelope_gain(envelope, segment, heard);
		/* Where the history has nothing before the loop's start to cross
		 * into: down into the turn and up out of it. */
		if (m_loop_since < LOOP_DIP) gain *= float(++m_loop_since) / LOOP_DIP;
		if (!crossed && loop_kept && heard >= loop_from && loop_to - heard < LOOP_DIP) gain *= float(loop_to - heard) / LOOP_DIP;
		/* Rising over a cut's tail, as it falls (keep_tail). */
		if (m_tail_at < m_tail_len && i >= m_tail_from)
			gain *= std::min(1.0f, float(m_tail_at + (i - m_tail_from)) / float(m_tail_len));
		if (level_automated) gain *= envelope_gain(automation.curve[AUTO_LANE_LEVEL], level_segment, heard);
		if (mute_automated || m_auto_mute_gain < 1) {
			const bool muted = mute_automated && automation_step(automation.curve[AUTO_MUTE], mute_segment, heard, 0.0f) >= 0.5f;
			m_auto_mute_gain += std::clamp((muted ? 0.0f : 1.0f) - m_auto_mute_gain, -step, step);
			gain *= m_auto_mute_gain;
		}
		float left_share = pan_left, right_share = pan_right;
		if (pan_automated)
			pan_gains(std::clamp(pan_knob + envelope_gain(automation.curve[AUTO_PAN], pan_segment, heard), -1.0f, 1.0f), left_share, right_share);
		last_gain = gain;
		if (eq_heard || m_eq_wet > 0) {
			m_eq_wet += std::clamp((eq_heard ? 1.0f : 0.0f) - m_eq_wet, -eq_step, eq_step);
			for (int band = 0; band <= m_eq.count; ++band)
				m_eq_gain[band] += std::clamp(eq_target[band] - m_eq_gain[band], -eq_step, eq_step);
			left += m_eq_wet * (m_eq.run(left, 0, m_eq_gain) - left);
			right += m_eq_wet * (m_eq.run(right, 1, m_eq_gain) - right);
			if (m_sending) {
				sent_left += m_eq_wet * (m_eq_sent.run(sent_left, 0, m_eq_gain) - sent_left);
				sent_right += m_eq_wet * (m_eq_sent.run(sent_right, 1, m_eq_gain) - sent_right);
			}
		}
		if (filter_heard || m_filter_wet > 0) {
			/* Automated: its corner along the period from where it was to
			 * where the curve has it at the end, a step every FILTER_STEP
			 * frames -- a knob's sweep, finer -- on its side of the middle. */
			if (filter_automated && filter_heard && i % FILTER_STEP == 0 && filter_start != filter_asked) {
				const float along = filter_start + (filter_asked - filter_start) * float(i) / float(std::max(1, frames));
				const double step_corner = filter_corner(along);
				if (step_corner > 0 && (along > 0) == m_filter_high && step_corner != m_filter_made) {
					make_filter(m_filter_section, step_corner, m_filter_high, m_rate);
					make_filter(m_filter_sent, step_corner, m_filter_high, m_rate);
					m_filter_made = step_corner;
				}
			}
			m_filter_wet += std::clamp((filter_heard ? 1.0f : 0.0f) - m_filter_wet, -eq_step, eq_step);
			left += m_filter_wet * (float(m_filter_section.run(left, 0)) - left);
			right += m_filter_wet * (float(m_filter_section.run(right, 1)) - right);
			if (m_sending) {
				sent_left += m_filter_wet * (float(m_filter_sent.run(sent_left, 0)) - sent_left);
				sent_right += m_filter_wet * (float(m_filter_sent.run(sent_right, 1)) - sent_right);
			}
		}
		if (metered) m_scope[scope_at++ % SCOPE].store(0.5f * m_trim_now * (left + right), std::memory_order_relaxed);
		if (sent) {
			/* The rest dry, the sent part to the effects (render_add). */
			out[2 * i] += left_share * gain * (left - sent_left);
			out[2 * i + 1] += right_share * gain * (right - sent_right);
			sent[2 * i] += left_share * gain * sent_left;
			sent[2 * i + 1] += right_share * gain * sent_right;
		} else {
			out[2 * i] += left_share * gain * left;
			out[2 * i + 1] += right_share * gain * right;
		}
		if (!m_speed) ++m_position;   /* the stretch moved it as it read */
		/* Just in step, off tempo 1: the stretch takes over from the next
		 * frame, not the next period, which at +5 % would be 24 frames
		 * off the giver by its end. */
		if (just_locked && !m_speed && (tempo != 1.0f || shift != 0 || m_bend_left != 0)) {
			m_speed = true;
			m_stretch.reset(m_position);
		}
		++advanced;
	}

	/* A cut's tail, falling over 5 ms from where it began, whether or not
	 * the new place has come yet. */
	if (m_tail_at < m_tail_len) {
		for (int i = m_tail_from; i < frames && m_tail_at < m_tail_len; ++i, ++m_tail_at) {
			const float w = level * (1.0f - float(m_tail_at) / float(m_tail_len));
			out[2 * i] += pan_left * w * m_tail[2 * m_tail_at];
			out[2 * i + 1] += pan_right * w * m_tail[2 * m_tail_at + 1];
		}
		m_tail_from = 0;
	}

	m_heard_gain.store(advanced > 0 ? last_gain : 0.0f, std::memory_order_relaxed);
	if (metered) m_scope_at.store(scope_at, std::memory_order_release);
	m_published_sequence.fetch_add(1, std::memory_order_acq_rel);
	m_published_frame.store(first, std::memory_order_relaxed);
	m_published_us.store(present_us, std::memory_order_relaxed);
	m_published_advanced.store(advanced, std::memory_order_relaxed);
	m_published_tempo.store(m_speed ? tempo : 1.0f, std::memory_order_relaxed);
	m_sounded = advanced > 0 && !m_anchored;
	m_published_sequence.fetch_add(1, std::memory_order_release);
	m_published_generation.store(m_seen_generation, std::memory_order_release);
}
