/*
 * A player's output as a source (timeline.h, project.md sec 3f step 2):
 * its tiles summed in the timeline's own time, each through a stretch of
 * its own, so a deck can play a whole player as its track.
 */
#include "snurra/sections.h"
#include "snurra/timeline.h"

#include <QFileInfo>
#include <QList>
#include <QLoggingCategory>
#include <QObject>
#include <QSettings>

#include <algorithm>
#include <cmath>
#include <map>

#include "snurra/beats.h"
#include "snurra/clock.h"
#include "snurra/deck.h"
#ifdef CONFIG_SNURRA_FOLLOWERS
#include "snurra/follower.h"
#endif
#include "snurra/source.h"
#include "snurra/stretch.h"
#include "snurra/tile.h"
#include "snurra/tile_state.h"
#include "snurra/tone.h"

Q_LOGGING_CATEGORY(timeline_log, "snurra.timeline", QtInfoMsg)

namespace {

/* The states in timeline order -- rows, each in column order -- and their
 * timeline: a window's lane is a train whose first comes in at its lane
 * start (snurra_node::timeline). */
std::vector<const snurra_tile_state *> in_order(const std::vector<snurra_tile_state> &states) {
	std::vector<const snurra_tile_state *> order;
	for (const snurra_tile_state &state : states) order.push_back(&state);
	std::stable_sort(order.begin(), order.end(), [](const snurra_tile_state *a, const snurra_tile_state *b) {
		return a->row != b->row ? a->row < b->row : a->column < b->column;
	});
	return order;
}

snurra_timeline timeline_of(const std::vector<const snurra_tile_state *> &order, int rate) {
	snurra_timeline timeline(rate);
	for (size_t i = 0; i < order.size(); ++i) {
		const snurra_tile_state &state = *order[i];
		snurra_timeline_track track;
		track.length = snurra_us_to_frames(state.end_us > 0 ? std::min(state.end_us, state.duration_us) : state.duration_us, rate);
		track.tempo = std::clamp(double(state.tempo), 0.25, 4.0);
		/* A part of its file: shorter by what is before it, and read from there. */
		const int64_t from = std::max<int64_t>(0, snurra_us_to_frames(state.from_us, rate));
		if (from > 0 && track.length > 0) track.length = std::max<int64_t>(1, track.length - from);
		track.offset = from + snurra_us_to_frames(state.offset_us, rate);
		/* Its beat, where it has been analysed: a window's trains cross on
		 * the bars (snurra_train_overlap), and these states are to cross
		 * where they do there -- in a render, or as a deck's track. */
		if (state.player.empty() && !snurra_cached_beats(state.sound_source(), state.audio_track, rate, track.grid))
			track.grid = snurra_beat_grid{};
		track.grid.first -= from;   /* as trains cross on it: from the part's beginning */
		if (i == 0 || order[i - 1]->row != state.row) {
			track.position = snurra_us_to_frames(state.lane_start_us, rate);
		} else {
			track.follows = int(i) - 1;
			track.chosen_overlap = state.overlap_us >= 0 ? snurra_us_to_frames(state.overlap_us, rate) : -1;
		}
		timeline.tracks.push_back(track);
	}
	return timeline;
}

/*
 * A track with some of its stems down: its mix and its stems read side by
 * side and summed as a deck sums them (snurra_deck::render_add) -- m mix +
 * sum (level - m) stem, m the levels' mean, so every stem up is the mix
 * and every one off is silence.
 */
class stems_source : public snurra_source {
public:
	stems_source(std::unique_ptr<snurra_source> mix, const QString &stems, const std::vector<float> &levels, int rate, int64_t fallback,
	             const std::function<bool()> &interrupted)
	    : m_mix(std::move(mix)), m_levels(levels) {
		for (size_t k = 0; k < m_levels.size(); ++k) {
			std::unique_ptr<snurra_source> one = snurra_open_source(stems, rate, fallback, interrupted);
			if (!one || one->stand_in() || !one->choose_audio_track(int(k) + 1)) {
				/* As a deck without its stems: the mix. */
				m_stems.clear();
				break;
			}
			one->seek(0);
			m_stems.push_back(std::move(one));
		}
		for (float level : m_levels) m_mean += level / float(m_levels.size());
	}
	int read(float *out, int frames) override {
		const int64_t from = m_mix->position();
		const int got = m_mix->read(out, frames);
		if (got <= 0 || m_stems.empty()) return got;
		for (int i = 0; i < 2 * got; ++i) out[i] *= m_mean;
		m_buffer.resize(size_t(2 * got));
		for (size_t k = 0; k < m_stems.size(); ++k) {
			snurra_source &one = *m_stems[k];
			if (one.position() != from) one.seek(from);
			int have = 0;
			while (have < got) {
				const int more = one.read(m_buffer.data() + 2 * have, got - have);
				if (more <= 0) break;
				have += more;
			}
			const float by = m_levels[k] - m_mean;
			for (int i = 0; i < 2 * have; ++i) out[i] += by * m_buffer[size_t(i)];
		}
		return got;
	}
	bool at_end() const override { return m_mix->at_end(); }
	void seek(int64_t frame) override { m_mix->seek(frame); }
	int64_t position() const override { return m_mix->position(); }
	int64_t length() const override { return m_mix->length(); }
	void set_interrupt(std::function<bool()> interrupted) override {
		m_mix->set_interrupt(interrupted);
		for (auto &one : m_stems) one->set_interrupt(interrupted);
	}
	bool stand_in() const override { return m_mix->stand_in(); }
	void set_length(int64_t frames) override { m_mix->set_length(frames); }

private:
	std::unique_ptr<snurra_source> m_mix;
	std::vector<std::unique_ptr<snurra_source>> m_stems;
	std::vector<float> m_levels, m_buffer;
	float m_mean = 0;
};

/* One tile of the timeline: what it plays and how. */
struct part {
	QString name;                 /* the sound's: a file, a URL, a test's name */
	std::vector<snurra_tile_state> player;   /* or a player of its own */
	int audio_track = -1;
	int64_t fallback = 0;         /* frames: its length as the state says it */
	float level = 1;
	float pan_left = 1, pan_right = 1;   /* its lane's pan, as its deck's (snurra_deck::pan_gains) */
	float pan = 0;                /* and the pan itself, which its pan's curve is added to */
	bool key_lock = false;
	double pitch = 1;             /* the key shift, as a ratio */
	std::vector<std::pair<int64_t, float>> envelope;   /* track frames, gain */
	float trim = 1;               /* the level match's, as its deck's would be */
	bool eq = false;              /* any band moved: the isolator heard */
	snurra_eq eq_asked;           /* its bands, as its deck would have them */
	float tone[3] = {};           /* under them, the tone match's: bass, middle, treble in dB (tone.h) */
	double corner = 0;            /* its deck's filter: Hz, 0 none; and which way */
	bool high_pass = false;
	float filter = 0;             /* its deck's filter knob, under its automation */
	snurra_deck::envelope_t automation[SNURRA_AUTOMATIONS];   /* track frames, value (tile_state.h) */
	bool automated = false;
	snurra_ride crossfader;       /* as it was moved under the track */
	size_t channel = 0;           /* whose effect it goes through */
	bool coloured = false;        /* the knob plays a colour effect on it, not the filter */
	float knob = 0;               /* and where that knob stands, under its curve */
	QString stems;                /* its stems' file, if it has one, their names and levels */
	QStringList stem_names;
	std::vector<float> stem_levels;
	bool stems_moved = false;     /* any of them not up */
	int semitones = 0;            /* how far it is heard from its file's key */
};

/* A part being heard: its source open, read through its stretch. */
struct voice {
	std::unique_ptr<snurra_source> source;
	std::unique_ptr<snurra_stretch> stretch;
	std::function<bool(float &, float &)> pull;   /* the track's next frame */
	int64_t frame = 0;            /* read straight, past the stretch: the next frame's */
	std::vector<float> chunk;     /* frames read ahead of the stretch, stereo */
	size_t chunk_at = 0;
	size_t chunk_len = 0;
	int64_t next_time = -1;       /* the timeline frame its next frame out is for */
	int segment = 0;              /* the envelope's, carried as the deck's is */
	snurra_isolator isolator;     /* its EQ, as a deck's (snurra_deck) */
	float eq_gain[SNURRA_EQ_BANDS] = {};
	snurra_isolator::biquad_t filter;
	/* Automated, as a deck: the EQ's gains glided toward what the curves
	 * say, the filter's corner stepped, and how much of the filter heard. */
	float eq_target[SNURRA_EQ_BANDS] = {};
	float filter_wet = 0;
	double filter_made = 0;
	bool filter_high = false;
	int automation_segment[SNURRA_AUTOMATIONS] = {};
	float mute_gain = 1;          /* its mute's curve, slewed as a deck's */
	double loudness = 0;          /* the gain its last frame had: whose beat the master's effect keeps */
};

float envelope_gain(const std::vector<std::pair<int64_t, float>> &points, int &segment, double frame) {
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

class timeline_source : public snurra_source {
public:
	timeline_source(const std::vector<snurra_tile_state> &states, int rate, std::function<bool()> interrupted,
	                const snurra_desk &desk, bool held = false)
	    : m_timeline(rate), m_rate(rate), m_colour(desk.colour), m_interrupted(std::move(interrupted)), m_held(held) {
		const std::vector<const snurra_tile_state *> order = in_order(states);
		m_timeline = timeline_of(order, rate);
		const bool matched = snurra_loudness_matched();
		/* The lanes' strips, as the window's decks take them: each lane's
		 * first track says its lane's (snurra_lane_gain). */
		bool any_solo = false;
		for (size_t i = 0; i < order.size(); ++i)
			if (i == 0 || order[i]->row != order[i - 1]->row) any_solo = any_solo || order[i]->lane_solo;
		const snurra_tile_state *lane_first = nullptr;
		for (size_t i = 0; i < order.size(); ++i) {
			const snurra_tile_state &state = *order[i];
			const snurra_timeline_track &track = m_timeline.tracks[i];
			part made;
			made.name = state.sound_source();
			made.player = state.player;
			made.audio_track = state.audio_track;
			made.fallback = track.length + snurra_us_to_frames(state.from_us, rate);
			made.level = float(std::clamp(state.level, 0, 100)) / 100.0f;
			if (!lane_first || lane_first->row != state.row) lane_first = &state;
			made.level *= snurra_lane_gain(*lane_first, any_solo);
			made.pan = float(std::clamp(lane_first->lane_pan, -100, 100)) / 100.0f;
			snurra_deck::pan_gains(made.pan, made.pan_left, made.pan_right);
			made.key_lock = state.key_lock;
			made.pitch = std::pow(2.0, double(state.key_shift) / 12.0);
			/* The level match, as a deck takes it (snurra_tile::set_beats):
			 * from the track's analysis where it has been kept, while the
			 * setting is on; a track not yet analysed plays as it is, as a
			 * deck's does until its analysis comes. */
			if (matched && state.player.empty()) {
				snurra_beat_grid grid;
				if (snurra_cached_beats(made.name, state.audio_track, rate, grid))
					made.trim = snurra_loudness_trim(grid);
			}
			made.eq_asked = state.eq;
			made.eq = !state.eq.flat();
			for (const auto &point : state.envelope)
				made.envelope.emplace_back(snurra_us_to_frames(point.first, rate), std::clamp(point.second, 0.0f, 1.0f));
			for (int curve = 0; curve < SNURRA_AUTOMATIONS; ++curve)
				for (const auto &point : state.automation[curve]) made.automation[curve].emplace_back(snurra_us_to_frames(point.first, rate), point.second);
			made.automated = state.automated();
			/* Its EQ's curves move it: the isolator heard. */
			for (int curve = SNURRA_AUTO_LOW; curve <= SNURRA_AUTO_HIGH; ++curve) made.eq = made.eq || !made.automation[curve].empty();
			if (i < desk.tracks.size()) {
				const snurra_desk::track_t &on = desk.tracks[i];
				made.level *= on.gain;
				made.crossfader = on.crossfader;
				(m_colour > 0 ? made.knob : made.filter) = on.filter;
				made.corner = snurra_deck::filter_corner(made.filter);
				made.high_pass = made.filter > 0;
				made.channel = size_t(std::max(0, on.channel));
				std::copy(std::begin(on.tone), std::end(on.tone), made.tone);
			}
#ifdef CONFIG_SNURRA_FX
			made.coloured = m_colour > 0 && (made.knob != 0 || !made.automation[SNURRA_AUTO_COLOUR].empty());
#endif
			/* A stem file's mix is its sound track 0, which a tile's state
			 * says once it is open (snurra_follower_lead). */
			snurra_tile_state plain = state;
			if (plain.audio_track == 0) plain.audio_track = -1;
			const bool moved = std::any_of(state.stem_levels.begin(), state.stem_levels.end(), [](float level) { return level != 1.0f; });
			if (moved || !desk.followers.empty()) made.stems = snurra_tile::stems_for(plain);
			if (!made.stems.isEmpty()) {
				made.stem_names = snurra_stem_names(made.stems);
				for (int k = 0; k < made.stem_names.size() && k < snurra_deck::STEMS; ++k)
					made.stem_levels.push_back(k < state.stem_levels.size() ? state.stem_levels.at(k) : 1.0f);
				made.stems_moved = moved && !made.stem_levels.empty();
			}
			made.semitones = state.key_shift + (state.key_lock ? 0 : int(std::lround(12 * std::log2(track.tempo))));
			m_parts.push_back(std::move(made));
		}
		m_voices.resize(m_parts.size());
		for (size_t i = 0; i < m_parts.size(); ++i) {
			m_starts.push_back(m_timeline.start(int(i)));
			m_ends.push_back(m_timeline.end(int(i)));
			const int before = m_timeline.tracks[i].follows;
			/* A crossing a hand made is in both envelopes already. */
			const int after = m_timeline.follower(int(i));
			m_in.push_back(before >= 0 && !order[i]->hand_faded ? m_timeline.overlap(before) : 0);
			m_out.push_back(after >= 0 && !order[size_t(after)]->hand_faded ? m_timeline.overlap(int(i)) : 0);
			m_length = std::max(m_length, m_ends.back());
		}
		even_tones(desk);
		for (part &one : m_parts) one.eq = one.eq || one.tone[0] != 0 || one.tone[1] != 0 || one.tone[2] != 0;
		m_effects_asked = desk.effects;
		m_master_asked = desk.master;
#ifdef CONFIG_SNURRA_FOLLOWERS
		m_followers = desk.followers;
#endif
		make_effects();
	}

	int read(float *out, int frames) override {
		const int n = int(std::max<int64_t>(0, std::min<int64_t>(m_ringing || m_coloured ? std::min(frames, STEP) : frames, m_length - m_position)));
		if (n == 0) return m_ringing && frames > 0 ? ring_on(out, std::min(frames, STEP)) : 0;
		std::fill(out, out + 2 * n, 0.0f);
		for (size_t i = 0; i < m_parts.size(); ++i) {
			const int64_t from = std::max(m_position, m_starts[i]);
			const int64_t to = std::min(m_position + n, m_ends[i]);
			if (from >= to) {
				if (m_position + n >= m_ends[i]) m_voices[i] = voice();   /* done with: closed */
				if (m_position >= m_ends[i]) colour(i, nullptr, out, n);
				continue;
			}
			/* Through its channel's effect, where it has one: gathered
			 * there first. */
			const size_t channel = m_parts[i].channel;
			effect *through = channel < m_channels.size() && m_channels[channel].unit ? &m_channels[channel] : nullptr;
			if (through) keep_to(*through, i);
			if (m_parts[i].coloured) {
				m_plain.assign(size_t(2 * n), 0.0f);
				render(i, from, to, m_plain.data() + 2 * (from - m_position));
				colour(i, m_plain.data(), out, n);
				continue;
			}
			render(i, from, to, (through ? through->gathered.data() : out) + 2 * (from - m_position));
		}
		if (m_ringing) through_effects(out, n);
		m_position += n;
		return n;
	}

	bool at_end() const override { return m_position >= m_length && !m_ringing; }
	void seek(int64_t frame) override {
		m_position = std::clamp<int64_t>(frame, 0, m_length);
		/* Back into the set after it rang out: its tracks were closed and
		 * its effects let go, so all is begun again as at the start. */
		if (m_rung > 0 && m_position < m_length) {
			qCDebug(timeline_log, "the set sought back to frame %lld after ringing out %lld frames: its parts and effects begun again",
			        (long long)m_position, (long long)m_rung);
			m_voices.clear();
			m_voices.resize(m_parts.size());
			m_rung = 0;
			make_effects();
		}
	}
	int64_t position() const override { return m_position; }
	int64_t length() const override { return m_length; }
	void set_interrupt(std::function<bool()> interrupted) override {
		m_interrupted = std::move(interrupted);
		for (voice &one : m_voices)
			if (one.source) one.source->set_interrupt(m_interrupted);
	}

private:
	/* A desk's effect: its unit, what it is given gathered, and the beat
	 * it keeps -- how long, and where in it the next frame is (fx.h). */
	struct effect {
#ifdef CONFIG_SNURRA_FX
		std::unique_ptr<snurra_fx> unit;
#else
		snurra_fx *unit = nullptr;   /* built without effects: none */
#endif
		std::vector<float> gathered;
		double beat = 0;
		double phase = -1;
	};
	static constexpr int STEP = 512;   /* frames an effect is given at once */

	/* The desk's effects as asked, on, and the set ringing on through them. */
	void make_effects() {
		m_channels.clear();
		for (const snurra_fx_settings &asked : m_effects_asked) m_channels.push_back(effect_of(asked));
		m_master = effect_of(m_master_asked);
		m_ringing = m_master.unit != nullptr || follows();
		for (const effect &one : m_channels) m_ringing = m_ringing || one.unit;
		m_colours.clear();
		m_colours.resize(m_parts.size());
		m_coloured = std::any_of(m_parts.begin(), m_parts.end(), [](const part &one) { return one.coloured; });
		m_ringing = m_ringing || (m_coloured && !m_held);
	}

	/*
	 * Part `i`'s `plain`, `frames` from m_position on, through its knob's
	 * colour and on to its channel's effect, or to `out`: the knob and its
	 * curve together, played for where the stretch ends, as its deck does
	 * (snurra_deck::render_dry). Null past the part's end, where what
	 * rings on of it is heard out.
	 */
	void colour(size_t i, float *plain, float *out, int frames) {
#ifdef CONFIG_SNURRA_FX
		const part &one = m_parts[i];
		if (!one.coloured) return;
		effect &own = m_colours[i];
		if (!plain) {
			if (!own.unit) return;
			own.unit->set_on(false);
			if (!own.unit->active()) {
				own.unit.reset();
				return;
			}
			m_plain.assign(size_t(2 * frames), 0.0f);
			plain = m_plain.data();
		} else {
			keep_to(own, i);
			const snurra_timeline_track &track = m_timeline.tracks[i];
			const double frame = double(m_position + frames - m_starts[i]) * track.tempo + double(track.offset);
			const snurra_deck::envelope_t &curve = one.automation[SNURRA_AUTO_COLOUR];
			int segment = 0;
			const float add = curve.empty() ? 0.0f : snurra_deck::line_at(curve, segment, frame);
			const float knob = std::clamp(one.knob + add, -1.0f, 1.0f);
			const bool first = !own.unit;
			if (first) own.unit = std::make_unique<snurra_fx>(m_rate);
			own.unit->play_colour(snurra_fx::colour_t(m_colour), knob);
			if (first) {
				/* Turned before the track began: its coming in is over. */
				std::vector<float> silence(size_t(2 * (m_rate / 50)), 0.0f);
				own.unit->process(silence.data(), int(silence.size() / 2), 0, -1);
			}
		}
		run(own, plain, frames);
		const bool through = one.channel < m_channels.size() && m_channels[one.channel].unit;
		float *to = through ? m_channels[one.channel].gathered.data() : out;
		for (int at = 0; at < 2 * frames; ++at) to[at] += plain[at];
#else
		(void)i, (void)plain, (void)out, (void)frames;
#endif
	}
	std::vector<float> m_plain;   /* a part's own frames, before its colour */

	effect effect_of(const snurra_fx_settings &asked) const {
		effect made;
#ifndef CONFIG_SNURRA_FX
		/* Built without effects: a set plays its tracks dry. */
		(void)asked;
		return made;
#else
		if (!asked.heard()) return made;
		made.unit = std::make_unique<snurra_fx>(m_rate);
		made.unit->set(asked);
		made.gathered.assign(size_t(2 * STEP), 0.0f);
		/* On before the set begins, as it was when a person started it:
		 * its 10 ms of coming in are over. */
		std::vector<float> silence(size_t(2 * (m_rate / 50)), 0.0f);
		made.unit->process(silence.data(), int(silence.size() / 2), 0, -1);
		return made;
#endif
	}

	/* `one` on part `i`'s beat from m_position on, as that part's deck
	 * says it (snurra_deck::render_add). */
	void keep_to(effect &one, size_t i) const {
		const snurra_timeline_track &track = m_timeline.tracks[i];
		one.beat = 0;
		one.phase = -1;
		if (!track.grid.valid()) return;
		one.beat = track.grid.period / track.tempo;
		const double frame = double(m_position - m_starts[i]) * track.tempo + double(track.offset);
		one.phase = (frame - track.grid.first) / track.grid.period;
		if (one.phase < 0) one.phase += std::ceil(-one.phase);
	}

	static void run(effect &one, float *io, int frames) {
#ifdef CONFIG_SNURRA_FX
		one.unit->process(io, frames, one.beat, one.phase);
#else
		(void)io;
#endif
		if (one.phase >= 0 && one.beat > 0) one.phase += frames / one.beat;
	}

	/* What the channels gathered through their effects into `out`, then
	 * all of it through the master's, on the beat of the part heard most. */
	void through_effects(float *out, int frames) {
		for (effect &one : m_channels) {
			if (!one.unit) continue;
			run(one, one.gathered.data(), frames);
			for (int i = 0; i < 2 * frames; ++i) out[i] += one.gathered[size_t(i)];
			std::fill(one.gathered.begin(), one.gathered.end(), 0.0f);
		}
		if (!m_master.unit && !follows()) return;
		double loudest = 0;
		int leading = -1;
		for (size_t i = 0; i < m_voices.size(); ++i) {
			if (!m_voices[i].source || !m_timeline.tracks[i].grid.valid() || m_voices[i].loudness <= loudest) continue;
			loudest = m_voices[i].loudness;
			leading = int(i);
		}
		play_along(loudest > LEAST ? leading : -1, out, frames);
		if (!m_master.unit) return;
		if (leading >= 0) keep_to(m_master, size_t(leading));
		run(m_master, out, frames);
	}

#ifdef CONFIG_SNURRA_FOLLOWERS
	static constexpr double LEAST = SNURRA_FOLLOW_LEAST;
	bool follows() const { return !m_followers.empty(); }
	std::vector<std::shared_ptr<snurra_follower>> m_followers;

	/* The followers on part `leading`, as snurra_follower_lead finds the
	 * deck to follow -- on none, what sounds of them let go -- counted in
	 * the set's own time. */
	void play_along(int leading, float *out, int frames) {
		if (m_followers.empty()) return;
		snurra_follower::lead_t lead;
		lead.at_us = snurra_frames_to_us(m_position + m_rung, m_rate);
		lead.rate = m_rate;
		if (leading >= 0) {
			const part &one = m_parts[size_t(leading)];
			const snurra_timeline_track &track = m_timeline.tracks[size_t(leading)];
			lead.source = one.name;
			lead.audio_track = one.audio_track;
			lead.grid = track.grid;
			lead.map = snurra_beat_map_of(one.name, one.audio_track, track.grid, true);
			lead.structure = snurra_structure_known(one.name, one.audio_track, track.grid, true);
			lead.frame = std::llround(double(m_position - m_starts[size_t(leading)]) * track.tempo + double(track.offset));
			lead.tempo = track.tempo;
			lead.playing = true;
			lead.semitones = one.semitones;
			lead.stems = one.stems;
			lead.stem_names = one.stem_names;
			lead.stem_levels = one.stem_levels;
		}
		m_along.assign(size_t(2 * frames), 0.0f);
		const float power = snurra_power(out, frames);
		for (const std::shared_ptr<snurra_follower> &one : m_followers) {
			one->music(power, frames, m_rate);
			one->conduct(lead);
			one->render_add(m_along.data(), frames, m_rate, lead.at_us);
		}
		m_along_peak = 0;
		for (int i = 0; i < 2 * frames; ++i) {
			out[i] += m_along[size_t(i)];
			m_along_peak = std::max(m_along_peak, std::abs(m_along[size_t(i)]));
		}
	}
	/* Past the set's end, their last notes still dying away: ten seconds
	 * of it at most. */
	bool along_rings() const { return m_along_peak > 1e-4f && m_rung < int64_t(m_rate) * 10; }
	std::vector<float> m_along;
	float m_along_peak = 0;
#else
	static constexpr double LEAST = 0;
	bool follows() const { return false; }
	void play_along(int, float *, int) {}
	bool along_rings() const { return false; }
#endif

	/* Past the set's end: the effects let go, and what rings of them. */
	int ring_on(float *out, int frames) {
		std::fill(out, out + 2 * frames, 0.0f);
#ifdef CONFIG_SNURRA_FX
		if (m_rung == 0) {
			for (effect &one : m_channels)
				if (one.unit) one.unit->set_on(false);
			if (m_master.unit) m_master.unit->set_on(false);
		}
#endif
		m_voices.clear();
		for (size_t i = 0; i < m_parts.size(); ++i) colour(i, nullptr, out, frames);
		through_effects(out, frames);
		m_rung += frames;
#ifdef CONFIG_SNURRA_FX
		m_ringing = m_master.unit && m_master.unit->active();
		for (const effect &one : m_channels) m_ringing = m_ringing || (one.unit && one.unit->active());
		for (const effect &one : m_colours) m_ringing = m_ringing || one.unit;
#else
		m_ringing = false;
#endif
		m_ringing = m_ringing || along_rings();
		if (m_rung >= int64_t(m_rate) * 300) m_ringing = false;
		return frames;
	}

	/* Part `i` from timeline frame `from` to `to`, added at `out`. */
	void render(size_t i, int64_t from, int64_t to, float *out) {
		const part &one = m_parts[i];
		const snurra_timeline_track &track = m_timeline.tracks[i];
		voice &heard = m_voices[i];
		if (!heard.source || heard.next_time != from) start(i, from);
		if (!heard.stretch) return;
		/* As a deck: straight from the track at tempo 1 with no key lock
		 * or shift, through the stretch only otherwise. */
		/* Key lock at the track's own tempo is the track as it is. */
		const bool straight = track.tempo == 1 && one.pitch == 1;
		const double fade_in = double(m_in[i]), fade_out = double(m_out[i]);
		for (int64_t time = from; time < to; ++time, out += 2) {
			float left = 0, right = 0;
			const double frame = straight ? double(heard.frame) : heard.stretch->position();
			bool got = false;
			if (straight) {
				got = heard.pull(left, right);
			} else {
				float frame[snurra_stretch::CHANNELS] = {};
				got = heard.stretch->next(frame, track.tempo, one.key_lock, one.pitch);
				left = frame[0];
				right = frame[1];
			}
			if (straight && got) ++heard.frame;
			if (!got) {
				/* The track has no more: silence, and no stretch to ask. */
				heard.next_time = time + 1;
				continue;
			}
			if (one.automated) automate(one, heard, frame, time - from);
			if (one.eq) {
				left = heard.isolator.run(left, 0, heard.eq_gain);
				right = heard.isolator.run(right, 1, heard.eq_gain);
			}
			if (one.automated && !one.automation[SNURRA_AUTO_FILTER].empty()) {
				if (heard.filter_wet > 0) {
					left += heard.filter_wet * (float(heard.filter.run(left, 0)) - left);
					right += heard.filter_wet * (float(heard.filter.run(right, 1)) - right);
				}
			} else if (one.corner > 0) {
				left = float(heard.filter.run(left, 0));
				right = float(heard.filter.run(right, 1));
			}
			/* As a deck: its level, its envelope at the frame heard, and a
			 * train's crossfades on a quarter circle (snurra_deck::fade). */
			double gain = one.level * one.trim * envelope_gain(one.envelope, heard.segment, frame);
			if (!one.crossfader.empty()) gain *= one.crossfader.gain_at(frame);
			const double into = double(time - m_starts[i]);
			if (fade_in > 0 && into < fade_in) gain *= std::sin(into / fade_in * M_PI_2);
			const double left_of = double(m_ends[i] - time);
			if (fade_out > 0 && left_of <= fade_out) gain *= std::cos((fade_out - left_of) / fade_out * M_PI_2);
			/* Its lane's strip under its curves, as its deck hears them. */
			float pan_left = one.pan_left, pan_right = one.pan_right;
			if (one.automated) {
				if (!one.automation[SNURRA_AUTO_LANE_LEVEL].empty())
					gain *= snurra_deck::line_at(one.automation[SNURRA_AUTO_LANE_LEVEL], heard.automation_segment[SNURRA_AUTO_LANE_LEVEL], frame);
				if (!one.automation[SNURRA_AUTO_MUTE].empty() || heard.mute_gain < 1) {
					const bool muted = snurra_deck::step_at(one.automation[SNURRA_AUTO_MUTE], frame) >= 0.5f;
					const float step = 1.0f / (0.005f * float(m_rate));
					heard.mute_gain += std::clamp((muted ? 0.0f : 1.0f) - heard.mute_gain, -step, step);
					gain *= heard.mute_gain;
				}
				if (!one.automation[SNURRA_AUTO_PAN].empty()) {
					const float add = snurra_deck::line_at(one.automation[SNURRA_AUTO_PAN], heard.automation_segment[SNURRA_AUTO_PAN], frame);
					snurra_deck::pan_gains(std::clamp(one.pan + add, -1.0f, 1.0f), pan_left, pan_right);
				}
			}
			out[0] += float(gain * pan_left * left);
			out[1] += float(gain * pan_right * right);
			heard.loudness = gain;
		}
		heard.next_time = to;
	}

	/* Its bands with the tone match under them and `add` a part's from its
	 * curves, as a deck has them (snurra_deck::render): a kill stays one. */
	static snurra_eq eq_of(const part &one, const float (&add)[3]) {
		snurra_eq asked;
		asked.splits = one.eq_asked.splits;
		for (int fine = 0; fine < SNURRA_EQ_BANDS; ++fine) {
			const int of = snurra_deck::part_of_band(fine);
			float db = one.eq_asked.level(fine);
			if (db > SNURRA_EQ_KILL) db += one.tone[of];
			asked.db[fine] = one.automated ? snurra_deck::automated_band(db, add[of]) : db;
		}
		return asked;
	}

	/* The tone match of each track not yet played on a deck that has it:
	 * to the one it comes in over, as that sounds. Each file is heard once,
	 * in sixteen places; a player in a track, or nothing before it, is left
	 * as it is, as on the decks. */
	void even_tones(const snurra_desk &desk) {
		std::map<QString, snurra_tone> heard;
		auto tone_of = [&](const part &one) {
			auto found = heard.find(one.name);
			if (found == heard.end()) {
				snurra_tone tone;
				if (one.player.empty() && QFileInfo(one.name).isFile())
					if (const std::unique_ptr<snurra_source> file = snurra_open_source(one.name, m_rate, one.fallback, m_interrupted); file && !file->stand_in())
						tone = snurra_tone_of(*file, m_rate, m_interrupted);
				found = heard.emplace(one.name, tone).first;
			}
			return found->second;
		};
		for (size_t i = 0; i < m_parts.size() && i < desk.tracks.size(); ++i) {
			if (!desk.tracks[i].even) continue;
			int over = m_timeline.tracks[i].follows;
			for (size_t k = 0; k < m_parts.size() && over < 0; ++k)
				if (k != i && m_starts[k] < m_starts[i] && m_ends[k] > m_starts[i]) over = int(k);
			if (over < 0) continue;
			const snurra_tone mine = tone_of(m_parts[i]);
			snurra_tone theirs = tone_of(m_parts[size_t(over)]);
			for (int band = 0; band < 3; ++band) theirs.db[band] += double(m_parts[size_t(over)].tone[band]);
			snurra_tone_match(mine, theirs, m_parts[i].tone);
			qCDebug(timeline_log, "%s's tone to %s's: bass %+.1f, middle %+.1f, treble %+.1f dB", qUtf8Printable(QFileInfo(m_parts[i].name).fileName()),
			        qUtf8Printable(QFileInfo(m_parts[size_t(over)].name).fileName()), double(m_parts[i].tone[0]), double(m_parts[i].tone[1]), double(m_parts[i].tone[2]));
		}
	}

	/*
	 * Its automation at track frame `frame`, `along` frames into this
	 * stretch, as its deck hears it (snurra_deck::set_automation): the
	 * EQ's gains a frame at a time toward the curves' every FILTER_STEP
	 * frames, the whole way in 10 ms, and the filter's corner stepped
	 * there, faded in and out of the dry track over 10 ms.
	 */
	void automate(const part &one, voice &heard, double frame, int64_t along) {
		const float step = 100.0f / float(m_rate);
		if (along % snurra_deck::FILTER_STEP == 0) {
			float add[3] = { 0, 0, 0 };
			for (int part = 0; part < 3; ++part)
				if (!one.automation[SNURRA_AUTO_LOW + part].empty())
					add[part] = snurra_deck::line_at(one.automation[SNURRA_AUTO_LOW + part], heard.automation_segment[SNURRA_AUTO_LOW + part], frame);
			heard.isolator.gains(eq_of(one, add), heard.eq_target);
			if (!one.automation[SNURRA_AUTO_FILTER].empty()) {
				const float position = snurra_deck::automated_filter(
				        one.filter, snurra_deck::line_at(one.automation[SNURRA_AUTO_FILTER], heard.automation_segment[SNURRA_AUTO_FILTER], frame));
				const double corner = snurra_deck::filter_corner(position);
				/* The other side waits for this one to fade out. */
				if (corner > 0 && (position > 0) != heard.filter_high && heard.filter_wet == 0) {
					heard.filter_high = position > 0;
					heard.filter.rest();
					heard.filter_made = 0;
				}
				heard.filter_made = corner > 0 && (position > 0) == heard.filter_high ? corner : -std::abs(heard.filter_made);
				if (heard.filter_made > 0) snurra_deck::make_filter(heard.filter, heard.filter_made, heard.filter_high, m_rate);
			}
		}
		if (one.eq)
			for (int band = 0; band < SNURRA_EQ_BANDS; ++band)
				heard.eq_gain[band] += std::clamp(heard.eq_target[band] - heard.eq_gain[band], -step, step);
		if (!one.automation[SNURRA_AUTO_FILTER].empty())
			heard.filter_wet += std::clamp((heard.filter_made > 0 ? 1.0f : 0.0f) - heard.filter_wet, -step, step);
	}

	/* Part `i` opened where timeline frame `time` falls in it. */
	void start(size_t i, int64_t time) {
		const part &one = m_parts[i];
		const snurra_timeline_track &track = m_timeline.tracks[i];
		voice &heard = m_voices[i];
		if (!heard.source) {
			heard.source = !one.player.empty() ? snurra_open_timeline(one.player, m_rate, m_interrupted)
			                                   : snurra_open_source(one.name, m_rate, one.fallback, m_interrupted);
			if (one.audio_track >= 0) heard.source->choose_audio_track(one.audio_track);
			if (one.stems_moved)
				heard.source = std::make_unique<stems_source>(std::move(heard.source), one.stems, one.stem_levels, m_rate, one.fallback, m_interrupted);
			heard.chunk.assign(2 * 1024, 0.0f);
			heard.isolator.make(m_rate, one.eq_asked.splits);
			heard.isolator.gains(eq_of(one, { 0, 0, 0 }), heard.eq_gain);
			if (one.corner > 0) snurra_deck::make_filter(heard.filter, one.corner, one.high_pass, m_rate);
			voice *self = &heard;
			heard.pull = [self](float &left, float &right) {
				if (self->chunk_at >= self->chunk_len) {
					self->chunk_len = size_t(std::max(0, self->source->read(self->chunk.data(), 1024)));
					self->chunk_at = 0;
					if (self->chunk_len == 0) return false;
				}
				left = self->chunk[2 * self->chunk_at];
				right = self->chunk[2 * self->chunk_at + 1];
				++self->chunk_at;
				return true;
			};
			heard.stretch = std::make_unique<snurra_stretch>(m_rate, [self](float *frame) {
				/* Past the track's last frame, silence: the stretch reads
				 * some 55 ms ahead, and a track's last 55 ms were never
				 * heard off its own tempo. Its end is the timeline's. */
				if (!self->pull(frame[0], frame[1])) frame[0] = frame[1] = 0;
				return true;
			});
		}
		const int64_t frame = std::max<int64_t>(0, std::llround(double(time - m_starts[i]) * track.tempo) + track.offset);
		heard.source->seek(frame);
		heard.chunk_at = heard.chunk_len = 0;
		heard.stretch->reset(frame);
		heard.frame = frame;
		heard.segment = 0;
		heard.isolator.rest();
		heard.filter.rest();
		/* Automated: from where its curves stand, at once. */
		if (one.automated) {
			std::fill(heard.automation_segment, heard.automation_segment + SNURRA_AUTOMATIONS, 0);
			heard.filter_made = 0;
			automate(one, heard, double(frame), 0);
			std::copy(heard.eq_target, heard.eq_target + SNURRA_EQ_BANDS, heard.eq_gain);
			heard.filter_wet = heard.filter_made > 0 ? 1.0f : 0.0f;
			heard.mute_gain = snurra_deck::step_at(one.automation[SNURRA_AUTO_MUTE], double(frame)) >= 0.5f ? 0.0f : 1.0f;
		}
		heard.next_time = time;
	}

	snurra_timeline m_timeline;
	int m_rate;
	int m_colour;             /* what the decks' knob plays (snurra_desk::colour) */
	std::function<bool()> m_interrupted;
	std::vector<part> m_parts;
	std::vector<voice> m_voices;
	std::vector<int64_t> m_starts, m_ends, m_in, m_out;
	std::vector<effect> m_channels;   /* a desk's: no unit, none */
	std::vector<effect> m_colours;    /* by part: its knob's colour, where it has one */
	effect m_master;
	bool m_coloured = false;
	bool m_held = false;      /* a deck's or a tile's own player: ends where its tracks do */
	bool m_ringing = false;   /* a desk's effects go on past the set's end */
	int64_t m_rung = 0;
	std::vector<snurra_fx_settings> m_effects_asked;
	snurra_fx_settings m_master_asked;
	int64_t m_length = 0;
	int64_t m_position = 0;
};

}   // namespace

snurra_timeline snurra_timeline_from(const std::vector<snurra_tile_state> &states, int rate,
                                     std::vector<snurra_tile_state> *in_timeline_order) {
	const std::vector<const snurra_tile_state *> order = in_order(states);
	if (in_timeline_order) {
		in_timeline_order->clear();
		for (const snurra_tile_state *state : order) in_timeline_order->push_back(*state);
	}
	return timeline_of(order, rate);
}

QList<snurra_tile_state> snurra_player_tracks(const snurra_tile_state &holder, int rate) {
	std::vector<snurra_tile_state> order;
	const snurra_timeline timeline = snurra_timeline_from(holder.player, rate, &order);
	const int64_t time = snurra_us_to_frames(holder.position_us, rate);
	QList<snurra_tile_state> tracks;
	for (size_t i = 0; i < order.size(); ++i) {
		snurra_tile_state track = order[i];
		const snurra_timeline_track &one = timeline.tracks[i];
		const int64_t start = timeline.start(int(i)), end = timeline.end(int(i));
		const bool sounding = start <= time && time < end;
		int64_t frame = one.offset;
		if (sounding) frame = std::max<int64_t>(0, std::llround(double(time - start) * one.tempo) + one.offset);
		else if (time >= end) frame = one.length + snurra_us_to_frames(track.from_us, rate);
		track.position_us = snurra_frames_to_us(frame, rate);
		track.sampled_at_us = holder.sampled_at_us;
		track.playing = holder.playing && sounding;
		track.controls = sounding || (i == 0 && !holder.playing);
		tracks << track;
	}
	return tracks;
}

snurra_tile_state snurra_player_state(const std::vector<snurra_tile_state> &states, int rate) {
	snurra_tile_state player;
	player.player = states;
	player.source = QObject::tr("%n tracks", nullptr, int(states.size()));
	const std::vector<const snurra_tile_state *> order = in_order(states);
	const snurra_timeline timeline = timeline_of(order, rate);
	int64_t length = 0;
	for (size_t i = 0; i < order.size(); ++i) length = std::max(length, timeline.end(int(i)));
	player.duration_us = snurra_frames_to_us(length, rate);
	/* Where the group stands: the time of a tile playing, else the first's,
	 * at that tile's own sample -- so a taker anchors on what the giver
	 * said, as it does a single tile. */
	size_t from = 0;
	for (size_t i = 0; i < order.size(); ++i)
		if (order[i]->playing) {
			from = i;
			break;
		}
	if (!order.empty()) {
		const snurra_tile_state &here = *order[from];
		player.playing = here.playing;
		player.sampled_at_us = here.sampled_at_us;
		player.position_us = snurra_frames_to_us(
		        timeline.time_of(int(from), snurra_us_to_frames(here.position_us, rate)), rate);
	}
	return player;
}

std::unique_ptr<snurra_source> snurra_open_timeline(const std::vector<snurra_tile_state> &states, int rate,
                                                    std::function<bool()> interrupted) {
	/* A player held: its tracks' curves of the knob's colour play what the
	 * decks' knobs do. */
	snurra_desk desk;
	desk.colour = std::max(0, snurra_tile::chosen_colour());
	return std::make_unique<timeline_source>(states, rate, std::move(interrupted), desk, true);
}

std::unique_ptr<snurra_source> snurra_open_timeline(const std::vector<snurra_tile_state> &states, int rate, const snurra_desk &desk) {
	return std::make_unique<timeline_source>(states, rate, nullptr, desk);
}
