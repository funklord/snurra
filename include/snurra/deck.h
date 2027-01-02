#ifndef SNURRA_DECK_H
#define SNURRA_DECK_H

#include <QString>
#include <QStringList>

#include <algorithm>
#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

#include "snurra/meter.h"
#include "snurra/hits.h"
#include "snurra/eq.h"
#include "snurra/spsc.h"
#include "snurra/stretch.h"

class snurra_bytes;
class snurra_source;

/* SNURRA_EQ_KILL, an EQ band at none of its sound (snurra_deck::set_eq):
 * below -24 dB, the deepest a band otherwise goes. Finite, so a state
 * carrying it streams, compares and rounds as any gain. In eq.h, with the
 * EQ's bands. */

/*
 * One stream in the engine (project.md sec 3a, Mixxx's EngineDeck and
 * CachingReader in one): a reader thread decodes ahead into blocks, and the
 * output's callback takes them. The two meet only through lock-free queues
 * and atomics, so the callback never waits on a decoder, a disk or a
 * network -- a block that is not there yet is silence, and the position
 * holds until it comes (fuzzypickles' stall contract).
 *
 * A deck can start *anchored*: told that frame F was heard at time T, it
 * plays whatever frame belongs to each moment, from wherever its data
 * starts, so a handover's taker sounds in step with the giver. And it
 * carries a *fade*, a gain ramp over a stretch of the shared clock, which
 * is what a handover's two sides schedule to cross over in the same
 * moment.
 */
/*
 * The deck's EQ, an isolator: the track split at a layout's crossovers
 * (eq.h; a DJ's three at 250 Hz and 4 kHz) by Linkwitz-Riley 8
 * crossovers, whose bands add back to an allpass, each band weighted. Its
 * own type so a player's nested track (timeline.h) is equalised as a deck
 * equalises it, and so the EQ's line draws what it does (response).
 */
struct snurra_isolator {
	/* In double: at 32 and 64 Hz a float section's poles sit too near 1,
	 * and twelve bands at unity came out 0.024 dB down at 64 Hz. */
	struct biquad_t {
		double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
		double z1[2] = { 0, 0 };
		double z2[2] = { 0, 0 };
		double run(double x, int channel) {
			const double y = b0 * x + z1[channel];
			z1[channel] = b1 * x - a1 * y + z2[channel];
			z2[channel] = b2 * x - a2 * y;
			return y;
		}
		void rest() { z1[0] = z1[1] = z2[0] = z2[1] = 0; }
	};
	/* By the grid's crossover: its low and high pass, and the allpass
	 * the bands below it go through to stay in phase with those above. */
	biquad_t below[SNURRA_EQ_BANDS - 1][4], above[SNURRA_EQ_BANDS - 1][4], align[SNURRA_EQ_BANDS - 1][2];
	int used[SNURRA_EQ_BANDS - 1] = {};   /* the crossovers split at, low to high */
	int count = 0;
	quint16 splits = 0;
	/* Its crossovers, for `rate` and a layout's splits (eq.h) -- those
	 * the rate can carry, under 0.45 of it. At rest. */
	void make(int rate, quint16 splits = snurra_eq::THREE);
	/* Its bands, count + 1: what each band's gain is, from an EQ whose
	 * splits are these (the band's narrowest first). */
	void gains(const snurra_eq &eq, float gain[SNURRA_EQ_BANDS]) const;
	/* One channel's frame, split and weighted by band. */
	float run(float x, int channel, const float gain[SNURRA_EQ_BANDS]);
	/* What it does to `hz`, as a gain (not dB), for these band gains:
	 * the line the EQ is drawn as. */
	double response(double hz, int rate, const float gain[SNURRA_EQ_BANDS]) const;
	void rest();
};

class snurra_fx;
struct snurra_fx_settings;

class snurra_deck {
public:
	struct start_t {
		QString source;                       /* a name; or, with bytes, a hint at their kind */
		std::shared_ptr<snurra_bytes> bytes;  /* from a transport, still arriving or not */
		int rate = 48000;
		int64_t fallback_length = 0;   /* frames, for a source that says none */
		int64_t anchor_frame = 0;      /* heard at anchor_us */
		int64_t anchor_us = 0;
		bool playing = false;
		float level = 1;
		bool held = false;             /* silent until a fade brings it in */
		bool anchored = false;         /* in step with the anchor's clock: a handover's taker */
		int64_t lead_us = 0;           /* how far ahead the first block is needed */
		int64_t end_frame = 0;         /* where it ends, before its source does; 0 with it */
		int audio_track = -1;          /* the sound track to open on; -1 the file's choice */
		/* A file whose sound tracks after the first are this deck's stems
		 * (project.md sec 3e: a stem file, or a plain track's separated,
		 * separate.h), read beside the source in step with it, so each
		 * has a level of its own (set_stem_level); empty for none. */
		QString stems;
		/* Room for stems given later (attach_stems), where there are none
		 * yet: a track being separated while it plays. */
		bool stems_room = false;
		/* Seconds of what was played kept to read back -- a scratch's way
		 * backwards (project.md sec 3f, c3) -- 0 for none: a deck that is
		 * never scratched pays nothing. Fixed when the deck is made, so
		 * the callback never allocates. */
		double history_seconds = 0;
		/* Silent, and rendered not at all, until this deck of the same
		 * engine has played its last frame; then from the next (follow). */
		const snurra_deck *after = nullptr;
		/* Opens the source in place of `source` and `bytes` where set: a
		 * player's output (timeline.h), which the deck need not know. */
		std::function<std::unique_ptr<snurra_source>(int rate, std::function<bool()> interrupted)> open;
	};

	explicit snurra_deck(const start_t &start);
	~snurra_deck();

	/* A frame it has played, read back from its history: false where it
	 * was not played within the last history_seconds, or since a jump --
	 * a seek -- began the history again. From the callback's thread, or
	 * from another while the callback is not running (a test). */
	bool history_frame(int64_t frame, float &left, float &right) const;
	/* The frames held: [first, end). */
	int64_t history_first() const { return m_history_first; }
	int64_t history_end() const { return m_history_end; }

	/* ---- a hand on the platter (project.md sec 3f, c3 step 2) ---- */
	/* Held, the deck plays where the hand moves it, either way, at the
	 * hand's speed, from its history -- a scratch; let go, it goes on as
	 * it was from where the hand left it. Any thread but the callback. */
	void hold(bool on) { m_hand_on.store(on, std::memory_order_release); }
	bool held_by_hand() const { return m_hand_on.load(std::memory_order_acquire); }
	/* Where the hand has the record: a track frame. */
	void set_hand(double frame) { m_hand_frame.store(frame, std::memory_order_relaxed); }

	/*
	 * Kept by whoever goes on reading the deck -- its tile -- and let go
	 * when it is done: a deck retired leaves the mix at its moment, but
	 * the engine deletes it only once nobody keeps it (snurra_engine::
	 * sweep). A token, not the deck, so that letting go is safe after the
	 * deck has gone with its engine. The engine's thread alone.
	 */
	std::shared_ptr<void> keep() const { return m_kept; }
	bool kept() const { return m_kept.use_count() > 1; }

	/* ---- any thread but the callback ---- */

	/* Released, and read by the callback before the seek generation: a
	 * start_at() made before set_playing(true) is then always seen with
	 * it, and the deck never sounds a block from where it was. */
	void set_playing(bool playing) {
		m_playing.store(playing, std::memory_order_release);
		wake_reader();
	}
	void set_level(float level) { m_level.store(level, std::memory_order_relaxed); }
	/* A mixer's gain past the channel's level -- its side of a crossfader
	 * -- smoothed with the level, and apart from fade(), which a handover
	 * uses: a deck crossed over by a handover keeps its side's gain. */
	void set_mix(float mix) { m_mix.store(mix, std::memory_order_relaxed); }
	float mix() const { return m_mix.load(std::memory_order_relaxed); }
	/* Where it stands between the sides, -1 left to 1 right, 0 as it is:
	 * a balance -- each side kept at full towards its own end, the other
	 * taken down -- as a stereo track's pan is in Audacity, so the middle
	 * changes nothing (a lane's strip, project.md sec 3b). */
	void set_pan(float pan) { m_pan.store(pan < -1 ? -1 : pan > 1 ? 1 : pan, std::memory_order_relaxed); }
	float pan() const { return m_pan.load(std::memory_order_relaxed); }
	static void pan_gains(float pan, float &left, float &right) {
		left = pan > 0 ? 1.0f - pan : 1.0f;
		right = pan < 0 ? 1.0f + pan : 1.0f;
	}
	/* The loudest sample it added to the mix since this was last asked,
	 * as heard -- every gain and the pan applied: a lane's meter. The
	 * engine's callback holds it (hold_peak). */
	float take_peak() { return m_peak.exchange(0.0f, std::memory_order_relaxed); }
	void hold_peak(float peak) {
		float was = m_peak.load(std::memory_order_relaxed);
		while (peak > was && !m_peak.compare_exchange_weak(was, peak, std::memory_order_relaxed)) {}
	}
	/* The gain the callback last gave a frame -- level, trim, mix, fade
	 * and envelope together: what is heard of it, for a meter that shows
	 * the automation moving (project.md sec 3f). 0 while silent. */
	float heard_gain() const { return m_heard_gain.load(std::memory_order_relaxed); }
	/* A spectrum's (mixer.h, snurra_spectrum): the last SCOPE frames as
	 * heard after the gain knob and the EQ and before the fader, as a DJ
	 * mixer's channel display reads, the two sides summed -- kept only
	 * while metered, a spectrum shown. scope() copies the last `count`,
	 * oldest first, and says how many frames were ever kept, so a reader
	 * can tell a deck that has gone quiet from one still sounding. */
	static constexpr int SCOPE = 4096;
	/* The kicks heard of it, at its fader (hits.h), for its beat lights:
	 * the engine's callback hears them once asked to. */
	snurra_hits &hits() { return m_hits; }
	void set_hits_heard(bool on) { m_hits_heard.store(on, std::memory_order_relaxed); }
	bool hits_heard() const { return m_hits_heard.load(std::memory_order_relaxed); }
	void set_metered(bool metered) { m_metered.store(metered, std::memory_order_relaxed); }
	/* How loud what it adds to the mix is (meter.h): fed by the engine on
	 * the callback, read by any thread. */
	snurra_loudness_meter &loudness_meter() { return m_loudness; }
	snurra_loudness loudness() const { return m_loudness.read(); }
	/* The same for the dancefloor's screen (screen.h), apart from the
	 * mixer's choice, so neither turns the other's off. */
	void set_watched(bool watched) { m_watched.store(watched, std::memory_order_relaxed); }
	uint32_t scope(float *out, int count) const;
	/* A sampler's (the touch pad's KP3, the drum pads' sounds): the
	 * track's frames [from, from + frames), stereo, copied by the callback
	 * out of its history; asked, then taken once there -- empty where the
	 * history no longer or not yet holds them. false while one is asked. */
	bool ask_sample(int64_t from, int64_t frames);
	bool take_sample(std::vector<float> &stereo);
	/* Asked and not wanted after all: none asked again, unless the
	 * callback is copying it now. */
	void cancel_sample();
	/* A gain under the level, the tune's own (the level match): moved
	 * toward at one unit of gain a second -- half a second from -6 dB to
	 * none -- so one that arrives while it plays is heard as a short fade
	 * rather than a jump; at once while nothing has sounded. */
	void set_trim(float trim) { m_trim.store(trim, std::memory_order_relaxed); }
	float trim() const { return m_trim.load(std::memory_order_relaxed); }

	/* Track frames a frame out (1: as recorded), and whether the pitch
	 * stays as the tempo moves -- key lock -- or moves with it, as a
	 * turntable's (stretch.h). Heard from the next period on. */
	void set_tempo(float tempo) { m_tempo.store(std::clamp(tempo, 0.25f, 4.0f), std::memory_order_relaxed); }
	float tempo() const { return m_tempo.load(std::memory_order_relaxed); }
	void set_key_lock(bool on) { m_key_lock.store(on, std::memory_order_relaxed); }
	/* The key moved on its own, in semitones, -12 to 12 (a DJ's key
	 * shift): on top of the tempo's without key lock, alone with it. */
	void set_key_shift(int semitones) { m_key_shift.store(std::clamp(semitones, -12, 12), std::memory_order_relaxed); }
	int key_shift() const { return m_key_shift.load(std::memory_order_relaxed); }

	/* A nudge (project.md sec 4), as a turntable's: `frames` more of the
	 * track (fewer, negative) played over the next moments, at most a
	 * tenth faster or slower -- 10 ms in 100 ms -- with no gap. Bends add
	 * up. */
	void bend(int64_t frames) { m_bend_asked.fetch_add(frames, std::memory_order_relaxed); }
	/*
	 * A loop the callback keeps itself, to the frame: heard reaching `to`,
	 * it goes back to `from` as far past as it was, and plays on from its
	 * history (history_seconds) -- so a loop of any length down to a few
	 * frames, as a CDJ's 1/32 beat, where a seek a pass, asked by a tick,
	 * held none under some 250 ms (project.md, *A beat loop*). Only where
	 * the history holds all of [from, to), which it does once the loop has
	 * been played through since the last seek; else it plays on and the
	 * host's own way back is wanted. The last LOOP_FADE frames before the
	 * turn are crossed into those before `from`, so it does not click;
	 * where the history has not got them, a dip of LOOP_DIP frames either
	 * side instead. `to` <= `from`: none.
	 */
	void set_loop(int64_t from, int64_t to) {
		m_loop_missed.store(false, std::memory_order_relaxed);
		m_loop_from.store(from, std::memory_order_relaxed);
		m_loop_to.store(to, std::memory_order_release);
	}
	/* Heard past the loop's end and not turned, the history not holding
	 * it: the host's own way back is wanted. Cleared by a turn. */
	bool loop_missed() const { return m_loop_missed.load(std::memory_order_relaxed); }
	int64_t history_frames() const { return int64_t(m_history.size() / 2); }
	/* The loop it was told to keep, its end; 0 for none. */
	int64_t kept_loop_to() const { return m_loop_to.load(std::memory_order_relaxed); }
	static constexpr int LOOP_DIP = 64;
	static constexpr int LOOP_FADE = 128;
	bool key_lock() const { return m_key_lock.load(std::memory_order_relaxed); }
	void seek(int64_t frame);

	/* Plays `frame` at `us` on the shared clock and on from there, silent
	 * until then: how a train's next tile starts on the very frame the
	 * one before it reaches its overlap. The deck must be playing. */
	void start_at(int64_t frame, int64_t us, int64_t read_from = -1);
	/* With `read_from` before `frame` -- a loop's start, the place
	 * entered a lead on from it -- read from there, and the frames up to
	 * `frame` kept in the history as if played: the loop then turns on
	 * its first pass, its start held (a saved loop's pad, 2026-12-12). A
	 * second at most; further, as without it. */

	/*
	 * The gain goes from `from` to `to` over [start_us, start_us + length_us]
	 * of the shared clock. In a straight line by default: the two sides of
	 * a handover play the same samples in step, so straight lines sum to
	 * one. With `power`, along a quarter circle -- cos falling, sin rising,
	 * for fades between 0 and 1 -- so that two DIFFERENT signals, a train's
	 * two tracks, keep their summed power, where straight lines dip 3 dB
	 * in the middle.
	 */
	void fade(int64_t start_us, int64_t length_us, float from, float to, bool power = false);
	/*
	 * A DJ's three-band EQ (project.md sec 4), each band's gain in dB from
	 * -24 to +6, or SNURRA_EQ_KILL for none of it: an isolator, as
	 * Mixxx's and a DJ mixer's -- the track split at 250 Hz and 4 kHz by
	 * Linkwitz-Riley crossovers, whose bands add back to the whole, each
	 * band weighted. All at 0 dB the track is passed by, so a deck
	 * untouched is exact. Heard from the next period on, gliding over
	 * 10 ms rather than stepping.
	 */
	void set_eq(float low_db, float mid_db, float high_db);
	/* Any layout of bands (eq.h). A new layout is heard once the old has
	 * faded out to the dry track and the new in, 10 ms each way. */
	void set_eq(const snurra_eq &eq);
	/* Under the EQ and unseen by it: so much more of the bass, the middle
	 * and the treble, in dB, to bring this tune to another's balance
	 * (tone.h). A band killed stays so. */
	void set_tone(const float add[3]);
	float tone(int band) const { return m_tone_db[band].load(std::memory_order_relaxed); }
	/*
	 * A DJ mixer's filter, one knob (Traktor's and Mixxx's quick filter):
	 * -1 to 0 a low pass swept down from the top of hearing to 80 Hz, 0
	 * to 1 a high pass swept up from 20 Hz to 8 kHz, each a second-order
	 * Butterworth; within 0.02 of the middle, none, so a deck untouched
	 * is exact. Heard from the next period, faded in and out over 10 ms;
	 * across the middle the one fades out before the other comes in.
	 */
	void set_filter(float position) { m_filter.store(std::clamp(position, -1.0f, 1.0f), std::memory_order_relaxed); }
	float filter() const { return m_filter.load(std::memory_order_relaxed); }
	/* Its corner for a knob's `position`, Hz: 0 for none. */
	static double filter_corner(float position);
	/* The section it is heard through, for a corner at `rate`; what the
	 * section holds is left. */
	static void make_filter(snurra_isolator::biquad_t &section, double corner, bool high, int rate);

	/*
	 * Its effect unit (fx.h), after the fader as a DJM mixer's beat
	 * effects sit, so an echo or a reverb rings on when the fader closes
	 * or the deck stops. Made at the first asking, off the callback, and
	 * kept with the deck; until then the deck pays nothing for it.
	 */
	/* Two units, in a row, as an RMX-1000's sections: 0 the effect
	 * chosen and turned on, 1 the pads' -- a roll or a gate while held,
	 * a release effect -- after it. */
	static constexpr int FX_UNITS = 4;   /* the chosen, the pads, the touch pad (touch_pad.h), the channel's colour */
	/* The channel knob's effect when it is not the filter (a DJM's Sound
	 * Color FX, tile.h): run first, before the beat effects, as a DJM's
	 * sits before them. */
	static constexpr int COLOUR_UNIT = 3;
#ifdef CONFIG_SNURRA_FX
	snurra_fx &fx(int unit = 0);
#endif
	/* Stopped, its effects let go: whether an echo or a reverb rings on. */
	bool ring_out();
	/* The effect chosen, as it is set; none made, none. */
	snurra_fx_settings effect() const;
	bool has_fx() const { return m_fx[0].load(std::memory_order_acquire) || m_fx[1].load(std::memory_order_acquire) || m_fx[2].load(std::memory_order_acquire); }
	/* Its beat, in the track's frames at the deck's rate: where one falls
	 * and how long one is. The effects keep to it; none (a period of 0),
	 * they count 120 BPM of their own. */
	void set_beat_grid(double first, double period) {
		m_beat_first.store(first, std::memory_order_relaxed);
		m_beat_period.store(period, std::memory_order_relaxed);
	}

	/* The gain the last fade asked ends at: a crossfader's, held. */
	float fade_to() const { return m_fade_to.load(std::memory_order_relaxed); }
	/* What the fade asked last is at `us`: where one that takes its place
	 * then is to begin, or a deck given away while it crosses jumps to
	 * full first. From the thread that asks them. */
	float fade_at(int64_t us) const;
	float fade_from() const { return m_fade_from.load(std::memory_order_relaxed); }

	/*
	 * The envelope (project.md sec 3b, step 5): a level curve over the
	 * deck's own frames, so it moves with the track wherever it is played
	 * from. Points are (frame, gain), in order; between two the gain is a
	 * straight line in amplitude, as Audacity's envelope; before the first
	 * and after the last it holds. None: 1 throughout. At most
	 * ENVELOPE_POINTS are kept. It multiplies the level and any fade.
	 */
	static constexpr int ENVELOPE_POINTS = 64;
	using envelope_t = std::vector<std::pair<int64_t, float>>;
	void set_envelope(const envelope_t &points);
	/*
	 * Automation along the lane (project.md sec 3b, "Automation"): the
	 * EQ's three parts and the filter drawn over the deck's own frames, as
	 * the envelope is -- points (frame, value) in order, a straight line
	 * between two, held before the first and after the last; none, the knob
	 * alone. A part's value is dB added to its knob, SNURRA_EQ_KILL a kill;
	 * the filter's a position added to its knob's (set_filter). Read for
	 * each period's last frame and glided to across it, as a knob turned
	 * is -- the EQ's gains a frame at a time, the filter's corner every
	 * FILTER_STEP frames -- so a curve is heard as a ramp, not in steps.
	 * The lane's strip too: its level's curve a share of the gain, its
	 * pan's added to set_pan's, both read a frame at a time on their line;
	 * its mute's a step, 1 muted, the gain taken down and up over 5 ms as
	 * a fader's slew is. And the knob's colour effect (tile.h), added to
	 * set_colour_knob's knob, played through COLOUR_UNIT each period.
	 */
	enum automation_t { AUTO_LOW, AUTO_MID, AUTO_HIGH, AUTO_FILTER, AUTO_LANE_LEVEL, AUTO_PAN, AUTO_MUTE, AUTO_COLOUR, AUTOMATIONS };
	static constexpr int FILTER_STEP = 32;
	void set_automation(int curve, const envelope_t &points);
	/* A narrowest band's dB as heard (SNURRA_EQ_KILL a kill) with `add` dB
	 * of automation on its part: killed where either is, no higher than
	 * +6. And the part a narrowest band is in: 0 low, 1 mid, 2 high. */
	static float automated_band(float db, float add) {
		if (db <= SNURRA_EQ_KILL || add <= SNURRA_EQ_KILL) return SNURRA_EQ_KILL;
		return std::min(db + add, 6.0f);
	}
	static int part_of_band(int fine) { return fine <= 3 ? 0 : fine <= 7 ? 1 : 2; }
	static float automated_filter(float knob, float add) { return std::clamp(knob + add, -1.0f, 1.0f); }
	/* A straight line between points of (frame, value), held at the ends:
	 * what an envelope or an automation is at `frame`. 1 where none. */
	static float line_at(const envelope_t &points, int &segment, double frame);
	/* What a stepping curve (the mute's) is at `frame`: its last point's
	 * value at or before it; 0, heard, before its first or with none --
	 * a switch is thrown at a point, not before it. */
	static float step_at(const envelope_t &points, double frame);
	/* The knob's colour effect and where the knob stands (tile.h's
	 * colour_t, 0 the filter): what an AUTO_COLOUR curve is added to. With
	 * such a curve the deck plays the colour; without, the tile does. */
	void set_colour_knob(int colour, float knob) {
		m_colour_kind.store(colour, std::memory_order_relaxed);
		m_colour_knob.store(std::clamp(knob, -1.0f, 1.0f), std::memory_order_relaxed);
	}

	/* The frame heard at `us`, from what the callback last rendered -- the
	 * old place, carried along, until a timed seek's moment (start_at). */
	int64_t position_at(int64_t us) const;
	/* Where the deck is going at `us`: a seek's target once asked, before
	 * its moment too, so a second jump goes on from the first. */
	int64_t planned_at(int64_t us) const;
	/* The same as though that seek had been made already, its lead taken
	 * off: what a further jump adds its step to. From planned_at() each
	 * jump before the last was heard took the lead again, and a key held
	 * slid some 60 ms off the beat at every repeat (2026-12-30). */
	int64_t aimed_at(int64_t us) const;

	/* What the callback last rendered, exactly: `frame` is heard at `us`,
	 * and `advanced` frames from it went out (0: paused or starved). A
	 * handover passes the pair on as it is, since any other moment would be
	 * rounded to a frame once here and again by the taker. */
	void last_rendered(int64_t &frame, int64_t &us, int64_t &advanced) const;
	/* Its frames: the source's, or up to where it is to end before that. */
	int64_t length() const {
		const int64_t whole = whole_length(), end = m_end.load(std::memory_order_relaxed);
		return end > 0 && whole > end ? end : whole;
	}
	int64_t whole_length() const { return m_length.load(std::memory_order_relaxed); }
	/* To end at `frame`, as its source's end would; 0, with the source. */
	void set_end(int64_t frame) { m_end.store(std::max<int64_t>(0, frame), std::memory_order_relaxed); }
	int rate() const { return m_rate; }
	/* Where its sound ends, what is left being silence: played no further,
	 * though its length -- what is drawn and sought in -- stays. 0: none. */
	void set_sound_end(int64_t frame) { m_sound_end.store(std::max<int64_t>(0, frame), std::memory_order_relaxed); }

	/*
	 * Continuous play (project.md sec 3f): a deck made with start_t::after
	 * waits for that one to finish -- its source, its end, or its sound's
	 * -- and the engine's callback starts it on the very next frame out.
	 * Told by the frames and not by the clock, so neither a tempo moved, a
	 * pause or a seek meanwhile, nor the output's clock being filtered, nor
	 * a busy UI thread, opens a gap or an overlap. Null once it has begun;
	 * the one waited for is compared, never looked into.
	 */
	const snurra_deck *waits_for() const { return m_after.load(std::memory_order_acquire); }
	/* The callback's: waits no more, at its level from its first frame;
	 * off the track's own tempo, its stretch going on from `before`'s. */
	void stop_waiting(const snurra_deck &before);
	/* What will be heard after its end (stereo): read by its stretch, which
	 * looks some 55 ms ahead of what it plays, in place of silence -- so
	 * that the end is crossed into what follows as any place in a track is.
	 * Empty: silence. Any thread but the callback. */
	void set_beyond(std::vector<float> frames);
	/* The callback's: the frame of the period last rendered at which it
	 * had finished, -1 where it had not. */
	int finished_at() const { return m_finished_at; }

	/* Playing in step with its anchor (or never anchored). */
	bool locked() const { return m_locked.load(std::memory_order_acquire); }

	/* Played to the end of its source. */
	/* Not while a seek is asked and not yet rendered: the end was the old
	 * place's, and a play from the start asked at the end would otherwise
	 * be taken for ended before the output's next period (last_rendered
	 * asks the same). */
	bool ended() const {
		return m_finished.load(std::memory_order_relaxed)
		       && m_generation.load(std::memory_order_acquire) == m_published_generation.load(std::memory_order_acquire);
	}

	/* How often it ran dry, playing: a silence heard, the reader late or
	 * its bytes not here. Not a start or a jump waiting for its first. */
	int ran_dry() const { return m_ran_dry.load(std::memory_order_relaxed); }
	/* How often its reader has looked for something to do and found nothing. */
	int reader_looks() const { return m_reader_looks.load(std::memory_order_relaxed); }

	/* What it was given could not be opened: it plays silence instead. */
	bool failed() const { return m_failed.load(std::memory_order_acquire); }

	/* The source is open and its length() is its own answer: 0 then means
	 * it has none -- a live stream -- not that it is still opening. */
	bool opened() const { return m_opened.load(std::memory_order_acquire); }

	/* The source's sound tracks (a film's languages), empty for one, and
	 * which plays; known once opened. choose_audio_track takes effect at
	 * the next seek -- a tile seeks to where it is, so the change crosses
	 * over as a seek does. */
	QStringList audio_tracks() const;
	int audio_track() const { return m_audio_track.load(std::memory_order_acquire); }
	void choose_audio_track(int track) { m_audio_wanted.store(track, std::memory_order_release); }

	/* ---- stems (project.md sec 3e: Serato's and rekordbox's) ---- */
	static constexpr int STEMS = 4;
	/* How many stems it has, once opened: 0 for none. */
	int stem_count() const { return m_stem_count.load(std::memory_order_acquire); }
	/* The stems of a track separated after it was loaded, read also
	 * into what is already read ahead, where the deck has room for them (start_t::
	 * stems_room) and none yet; from any thread. False where it has no
	 * room or has its stems already. */
	bool attach_stems(const QString &stems);
	/* 0 to 1, 1 as it was made. What is heard is each stem at its level
	 * and what Demucs gave to none of them (the source less their sum) at
	 * the levels' mean -- m source + sum (level - m) stem -- so at every
	 * level 1 it is the source exactly, every one off is silence, and a
	 * stem turned down goes from what is played now, not from what is
	 * read ahead; over 10 ms. */
	void set_stem_level(int stem, float level) {
		if (stem >= 0 && stem < STEMS) m_stem_level[stem].store(std::clamp(level, 0.0f, 1.0f), std::memory_order_relaxed);
	}
	float stem_level(int stem) const { return stem >= 0 && stem < STEMS ? m_stem_level[stem].load(std::memory_order_relaxed) : 1; }
	/* A stem through the deck's effects (Serato's stem FX): with any
	 * sent, its beat effects -- the chosen, the pads', the touch pad's --
	 * take those stems alone and the rest of the track goes by them dry;
	 * with none, they take the whole deck, as without stems. The
	 * channel's colour stays on the whole. Over 10 ms. */
	void set_stem_fx(int stem, bool on) {
		if (stem >= 0 && stem < STEMS) m_stem_fx[stem].store(on, std::memory_order_relaxed);
	}
	bool stem_fx(int stem) const { return stem >= 0 && stem < STEMS && m_stem_fx[stem].load(std::memory_order_relaxed); }

	/* A failed deck's stand-in silence made `frames` long -- a picture's
	 * length, for a file with no sound, so it ends with its picture. */
	void set_stand_in_length(int64_t frames) {
		m_stand_in_length.store(frames, std::memory_order_release);
		wake_reader();
	}

	/* Its reader stopped and joined: nothing reads its source or its bytes
	 * after this returns, and the callback finds no more blocks -- silence.
	 * For a host that must know its bytes are no longer called (embed.h). */
	void stop_reading();

	/* ---- the output's callback ---- */

	/* Adds this deck into `out` (interleaved stereo), the first frame of
	 * which is heard at `present_us`. */
	void render_add(float *out, int frames, int64_t present_us);

private:
	static constexpr int BLOCK_FRAMES = 1024;
	/* Two seconds at 48 kHz, 0.8 MB: how long the reader may be kept -- a
	 * processor others want, a disk asleep, a network's pause -- before a
	 * playing deck runs dry. Half of one until 2026-12-30. */
	static constexpr int BLOCKS = 96;
	std::shared_ptr<void> m_kept = std::make_shared<char>();

	struct block {
		uint64_t generation = 0;
		int64_t start = 0;
		int frames = 0;
		float data[2 * BLOCK_FRAMES];
		/* The stems' frames beside data's, STEMS of 2 * BLOCK_FRAMES, in
		 * m_stem_frames; null on a deck with none, which pays nothing. */
		float *stems = nullptr;
		/* Of them read for this block: none before the stems came, which
		 * the reader then adds to a block already handed over (add_stems). */
		std::atomic<int> stem_count{ 0 };
	};

	struct fade_t {
		int64_t start_us;
		int64_t length_us;
		float from;
		float to;
		bool power;
	};

	struct envelope_snapshot {
		int count = 0;
		int64_t frame[ENVELOPE_POINTS];
		float gain[ENVELOPE_POINTS];
	};
	/* The automation as last read whole, a curve an envelope's shape. */
	struct automation_snapshot {
		envelope_snapshot curve[AUTOMATIONS];
		bool any() const {
			for (const envelope_snapshot &one : curve)
				if (one.count > 0) return true;
			return false;
		}
	};
	const automation_snapshot &automation_now();
	/* A curve at `frame`, `none` where it has no points. */
	static float automation_at(const envelope_snapshot &curve, double frame, float none);
	/* A stepping curve at `frame`: as step_at, `none` where it has none. */
	static float automation_step(const envelope_snapshot &curve, int &segment, int64_t frame, float none);

	void read_loop();
	const envelope_snapshot &envelope_now();
	static float envelope_gain(const envelope_snapshot &envelope, int &segment, int64_t frame);
	/* `sent`, where given, the part of the frame its stems sent to the
	 * effects make (set_stem_fx): 0 where none. */
	bool next_frame(float &left, float &right, float *sent = nullptr);
	fade_t fade_snapshot();
	float fade_gain(const fade_t &fade, int64_t us) const;

	const int m_rate;
	std::unique_ptr<snurra_source> m_source;
	std::vector<std::unique_ptr<snurra_source>> m_stem_sources;   /* the reader's */
	std::unique_ptr<float[]> m_stem_frames;
	void read_stems(block *into);
	void add_stems(uint64_t generation);
	void open_stems(const QString &stems, int64_t fallback, const std::function<bool()> &interrupted);
	std::mutex m_stems_mutex;
	QString m_stems_asked;                    /* under m_stems_mutex */
	std::atomic<bool> m_stems_waiting{ false };
	std::atomic<int> m_stem_count{ 0 };
	std::atomic<float> m_stem_level[STEMS] = { 1, 1, 1, 1 };
	float m_stem_now[STEMS] = { 1, 1, 1, 1 };   /* the callback's, moving to the level */
	std::atomic<bool> m_stem_fx[STEMS] = {};
	float m_send_now[STEMS] = {};   /* the callback's, moving to m_stem_fx */
	bool m_sending = false;         /* the callback's: this period splits the sent part off */
	snurra_isolator m_eq_sent;      /* the EQ and filter again, on the sent part alone */
	snurra_isolator::biquad_t m_filter_sent;
	std::vector<float> m_fx_sent;   /* the sent part of a period, beside m_fx_frames */
	std::unique_ptr<block[]> m_blocks;
	snurra_spsc<block *, BLOCKS + 1> m_filled;   /* reader -> callback */
	snurra_spsc<block *, BLOCKS + 1> m_free;     /* callback -> reader */
	std::thread m_reader;
	/* The reader waits on these with its blocks full, and is woken by what
	 * it must see at once: a seek, playing, stems, its stopping. */
	std::mutex m_reader_lock;
	std::condition_variable m_reader_wake;
	std::atomic<int> m_reader_looks{ 0 };
	void wake_reader();
	std::atomic<bool> m_stop{ false };

	/* Controls. */
	std::atomic<bool> m_playing;
	std::atomic<float> m_level;
	std::atomic<float> m_mix{ 1 };
	std::atomic<float> m_pan{ 0 };
	std::atomic<float> m_peak{ 0 };
	std::atomic<float> m_heard_gain{ 0 };
	std::atomic<bool> m_metered{ false };
	snurra_loudness_meter m_loudness;
	snurra_hits m_hits;
	std::atomic<bool> m_hits_heard{ false };
	std::atomic<bool> m_watched{ false };
	/* Written by the callback alone, a word at a time: a reader may see
	 * a frame or two of the next period, which a picture does not mind. */
	std::array<std::atomic<float>, SCOPE> m_scope{};
	std::atomic<uint32_t> m_scope_at{ 0 };
	/* The sample: 0 none asked, 1 asked (the GUI's buffer ready), 3 the
	 * callback copying, 2 made (the callback done with it). */
	std::atomic<int> m_sample_state{ 0 };
	std::vector<float> m_sample;
	int64_t m_sample_from = 0;
	bool m_sample_got = false;
	void make_sample();
	std::atomic<float> m_trim{ 1 };
	float m_trim_now = -1;   /* the callback's: where the trim has got to; -1 before the first */
	std::atomic<float> m_tone_db[3] = {};
	std::atomic<float> m_eq_db[SNURRA_EQ_BANDS] = {};   /* asked, by the grid's narrowest bands */
	std::atomic<int> m_eq_splits{ snurra_eq::THREE };     /* asked: the layout */
	/* The callback's own: the isolator's fixed crossovers (make_eq), each
	 * section with its two channels' state; the bands' gains as heard,
	 * moving toward the asked; and how much of the isolator is heard
	 * against the dry track, 0 while every band is at 0 dB. */
	snurra_isolator m_eq;
	float m_eq_gain[SNURRA_EQ_BANDS] = { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 };
	float m_eq_wet = 0;
	quint16 m_eq_layout = snurra_eq::THREE;   /* the callback's: the layout m_eq is made for */
	std::atomic<float> m_filter{ 0 };
	std::atomic<int64_t> m_loop_from{ 0 };
	std::atomic<int64_t> m_loop_to{ 0 };
	std::atomic<bool> m_loop_missed{ false };
	int m_loop_since = LOOP_DIP;   /* the callback's: frames out since the last turn */
	bool m_loop_crossed = false;   /* the callback's: its last frame crossed into the loop's start */
	/* A frame carried along the clock, turned as the loop turns it. */
	int64_t looped(int64_t from_frame, int64_t frame) const;
	/* The callback's: the filter's section, whether it is a high pass,
	 * the corner it is made for, and how much of it is heard. */
	snurra_isolator::biquad_t m_filter_section;
	/* The effect unit, once asked for, and where the deck's frames are
	 * gathered for it: as many as a period of FX_FRAMES; a longer period
	 * goes by it dry. */
	static constexpr int FX_FRAMES = 16384;
#ifdef CONFIG_SNURRA_FX
	std::unique_ptr<snurra_fx> m_fx_owned[FX_UNITS];
#endif
	std::atomic<snurra_fx *> m_fx[FX_UNITS] = {};
	std::vector<float> m_fx_frames;
	std::atomic<double> m_beat_first{ 0 };
	std::atomic<double> m_beat_period{ 0 };
	bool m_filter_high = false;
	double m_filter_made = 0;
	float m_filter_wet = 0;
	std::atomic<float> m_tempo{ 1 };
	std::atomic<bool> m_key_lock{ false };
	/* The history (start_t::history_seconds): a ring of played frames,
	 * indexed by track frame modulo its size; [first, end) of them held. */
	std::vector<float> m_history;
	/* The hand: asked by the UI, followed by the callback. */
	std::atomic<bool> m_hand_on{ false };
	std::atomic<double> m_hand_frame{ 0 };
	bool m_scratching = false;   /* the callback's: under the hand now */
	double m_scratch_at = 0;     /* where, a track frame between frames */
	double m_scratch_speed = 0;  /* frames a frame, eased */
	bool m_replay = false;       /* let go behind what was played: from the history first */
	/* The deck without its effect units, playing or held. */
	/* `sent`, where given, takes the stems sent to the effects, and `out`
	 * the rest. */
	void render_dry(float *out, int frames, int64_t present_us, float *sent = nullptr);
	void render_held(float *out, int frames, int64_t present_us);
	int64_t m_history_first = 0;
	int64_t m_history_end = 0;
	void keep(int64_t frame, float left, float right);
	std::atomic<int> m_key_shift{ 0 };
	std::atomic<int64_t> m_bend_asked{ 0 };
	std::atomic<uint64_t> m_generation{ 1 };   /* bumped by every seek */
	std::atomic<int64_t> m_seek_target{ 0 };
	std::atomic<int64_t> m_seek_read{ -1 };   /* where the reader begins, before the target; -1 at it */
	int64_t m_keep_from = -1;   /* the callback's: skipped frames from here kept in the history */
	std::atomic<uint32_t> m_fade_sequence{ 0 };   /* a seqlock over the fade */
	std::atomic<int64_t> m_fade_start{ 0 };
	std::atomic<int64_t> m_fade_length{ 0 };
	std::atomic<float> m_fade_from{ 1 };
	std::atomic<float> m_fade_to{ 1 };
	std::atomic<bool> m_fade_power{ false };
	std::atomic<int64_t> m_seek_anchor_us{ INT64_MIN };   /* start_at's time; MIN for a plain seek */
	std::atomic<uint32_t> m_envelope_sequence{ 0 };   /* a seqlock over the envelope */
	std::atomic<int> m_envelope_count{ 0 };
	std::atomic<int64_t> m_envelope_frame[ENVELOPE_POINTS];
	std::atomic<float> m_envelope_gain[ENVELOPE_POINTS];
	std::atomic<uint32_t> m_automation_sequence{ 0 };   /* a seqlock over the automation */
	std::atomic<int> m_automation_count[AUTOMATIONS] = {};
	std::atomic<int64_t> m_automation_frame[AUTOMATIONS][ENVELOPE_POINTS];
	std::atomic<float> m_automation_value[AUTOMATIONS][ENVELOPE_POINTS];
	automation_snapshot m_automation_last;
	std::atomic<int> m_colour_kind{ 0 };
	std::atomic<float> m_colour_knob{ 0 };
	float m_auto_mute_gain = 1;     /* the callback's: the mute curve's gain, gliding */
	float m_colour_played = 2;      /* the callback's: the knob last played under a colour curve; 2 none */
	int m_colour_played_kind = -1;  /* and the colour it was played as */

	/* From the reader. */
	std::atomic<int64_t> m_length{ 0 };
	std::atomic<int64_t> m_end{ 0 };   /* asked: where it ends; 0 with its source */
	std::atomic<int64_t> m_sound_end{ 0 };   /* asked: where only silence is left; 0 none */
	std::atomic<const snurra_deck *> m_after{ nullptr };   /* waited for; the callback clears it */
	bool m_at_once = false;    /* the callback's: no rise from silence, nor to the mixer's side */
	int m_finished_at = -1;    /* the callback's */
	/* The stretch read past the end: from frame m_over_at, -1 not yet,
	 * with m_padded frames not the source's so far; the callback's. */
	bool m_source_over = false;
	int64_t m_ends_at = 0;
	int64_t m_over_at = -1;
	int64_t m_padded = 0;
	std::vector<std::unique_ptr<const std::vector<float>>> m_beyonds;   /* every one set, for as long as the deck is */
	std::atomic<const std::vector<float> *> m_beyond{ nullptr };
	bool pull_ahead(float *frame);
	std::atomic<int64_t> m_ended_generation{ -1 };
	uint64_t m_reader_generation = 0;   /* the reader's own */

	/* From the callback: where it was, published under a seqlock. */
	std::atomic<uint32_t> m_published_sequence{ 0 };
	std::atomic<int64_t> m_published_frame{ 0 };
	std::atomic<uint64_t> m_published_generation{ 1 };   /* the last seek rendered */
	std::atomic<float> m_published_tempo{ 1 };
	std::atomic<int64_t> m_published_us{ 0 };
	std::atomic<int64_t> m_published_advanced{ 0 };
	std::atomic<bool> m_locked{ false };
	std::atomic<bool> m_finished{ false };
	std::atomic<bool> m_failed{ false };
	std::atomic<bool> m_opened{ false };
	std::atomic<int64_t> m_stand_in_length{ -1 };   /* -1: as it is */
	std::atomic<int> m_audio_wanted{ -1 };
	std::atomic<int> m_audio_track{ -1 };
	mutable std::mutex m_audio_mutex;
	QStringList m_audio_tracks;

	/* The callback's own. */
	int64_t m_position = 0;
	uint64_t m_seen_generation = 1;
	int64_t m_anchor_frame = 0;
	int64_t m_anchor_us = 0;
	bool m_anchored = false;
	block *m_current = nullptr;
	int m_offset = 0;
	std::atomic<int> m_ran_dry{ 0 };
	uint64_t m_flowed = 0;   /* the callback's: the generation it last had a frame of, and one; 0 since it ran dry */
	float m_slew = 0;   /* play/pause and level, smoothed so neither clicks */
	/* Off tempo 1, or key-locked: frames come through the stretch, and
	 * m_position is where it reads the track, ahead of what is heard. */
	bool m_speed = false;
	double m_bend_left = 0;   /* frames of a bend still to play, the callback's */
	/* A seek for a moment ahead, made while playing: the old place plays
	 * on until then, and the new one's first block waits here. */
	bool m_pending = false;
	/* The last period played the track: what a jump keeps playing until
	 * its moment. Not a deck merely marked playing -- a train's next tile
	 * asked to start ahead has nothing to keep (ThreadSanitizer's timing
	 * let one sound its first blocks early). */
	bool m_sounded = false;
	uint64_t m_pending_generation = 0;
	int64_t m_pending_frame = 0;
	int64_t m_pending_us = 0;
	block *m_held = nullptr;
	void switch_to_pending(int64_t us, int i);
	/* A cut's tail: what the old place had next, faded out over 5 ms
	 * while the new one slews in, so a seek heard is not a click. */
	static constexpr int TAIL = 240;
	float m_tail[2 * TAIL] = {};
	int m_tail_len = 0;
	int m_tail_at = 0;
	int m_tail_from = 0;   /* the frame of this period it starts on */
	void keep_tail(int from);
	snurra_stretch m_stretch;
	fade_t m_fade_last{ 0, 0, 1, 1, false };
	envelope_snapshot m_envelope_last;
};

#endif
