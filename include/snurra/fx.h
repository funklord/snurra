#ifndef SNURRA_FX_H
#define SNURRA_FX_H

#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

/*
 * An effect unit (the holder, 2026-12-08: "we want all the standard FX
 * found in most DJ software and the stuff typically done on units like
 * RMX1000 and its follow ups and copies"): one effect at a time on a
 * stereo stream, worked in place, its times in beats. A deck has one
 * after its fader, as a DJM mixer's beat effects sit (deck.h), so an
 * echo or a reverb rings on when the fader closes or the deck stops.
 *
 * The effects, by kind:
 *   echo          the beat repeated, each fainter (param: how long it rings)
 *   ping_pong     the echo crossing from side to side
 *   reverb        a room (param: its size)
 *   flanger       a short delay swept, a beat at a time or more
 *   phaser        notches swept up and down the sound
 *   filter        a resonant low pass swept (param: resonance)
 *   gate          the sound cut on and off, a "transformer" (param: how
 *                 much of each step is heard)
 *   roll          the last stretch repeated while held (RMX's roll, a
 *                 loop roll; the deck plays on underneath)
 *   crush         fewer bits and a lower rate (param: how few)
 *   ring          ring modulation (param: the carrier, 30 Hz to 2 kHz)
 *   drive         distortion (param: how hard)
 *   brake         the record slowed to a stop over the beats (a vinyl
 *                 brake, a release effect)
 *   backspin      the record spun back and gone
 *   noise         white noise swept in (param: where its sweep is)
 *   siren         a tone rising and falling (param: its pitch)
 *   spiral        an echo whose repeats rise (param: how long it rings)
 *   reverse       what came in played backwards from the press, while
 *                 held (Traktor's reverser, Serato's reverse roll)
 *   freeze        what is sounding held still in a reverb that does not
 *                 fade while it is on (Traktor's Iceverb), then let ring
 *   delay         the beat repeated once (param: how bright)
 *   pitch         the key moved, up to an octave either way (param: how
 *                 far, the middle none), the time kept
 *   build         a build-up: the lows swept away and noise swelling in
 *                 over four times the beats, then held (param: resonance)
 *   tremolo       the level up and down (param: from round to square)
 *   autopan       from side to side (param: how far)
 *   wah           a resonant peak that opens with the sound's own level
 *                 (param: how readily)
 *   vowel         three peaks moving through a, e, i, o, u (param: how
 *                 sharp)
 *   chorus        two detuned copies close behind (param: how deep)
 *   helix         an echo whose repeats fall, a spiral the other way
 *   mobius        a tone rising without end, or falling (param: which way
 *                 and how fast)
 *   slicer        the last four steps played in another order (param:
 *                 which of eight)
 *   shimmer       a reverb whose tail climbs by octaves (param: its size)
 *   noise_gate    only what is louder than the knob says is let through
 *   low_pass, high_pass, band_pass   a filter standing where the knob says,
 *                 20 Hz to 20 kHz (its last knob: how sharp its peak)
 *
 * And an RMX-1000's ten scenes, as its manual has them: the amount is the
 * scene's one large knob, none of it the sound untouched and all of it
 * the scene whole, so a hand turned over some bars is a build-up or a
 * break-down; the beats are its echo's, the param its second knob.
 *   bpf_echo      through a band pass climbing (param: modulation)
 *   echo_up       from the sound to its echo (param: the echo's highs cut)
 *   noise_up      noise through a filter climbing (param: modulation)
 *   spiral_up     repeats closing up and rising (param: how much rises)
 *   reverb_up     into a room (param: its lows cut)
 *   hpf_echo      the lows swept away (param: modulation)
 *   lpf_echo      the highs swept away (param: modulation)
 *   crush_echo    crushed away (param: modulation)
 *   spiral_down   repeats drawing out and falling (param: how much falls)
 *   reverb_down   into a room (param: its highs cut)
 *
 * Any of them on a part of the sound alone, its lows, mids or highs
 * (set_bands): an RMX-1000's isolate section, a roll of the highs over
 * the bass as it was, a DJM-900NXS2's "FX frequency".
 *
 * And, apart from the kind, a drum machine: four hits (hit()), repeated
 * while held at a step of the beat, and recorded over one another into a
 * loop of four beats, its X-pad's overdub.
 *
 * Any thread may ask; process() is the audio callback's alone and never
 * allocates. Times are in beats: `beats` from 1/16 to 8, a beat as long
 * as set_beat() says.
 */
struct snurra_fx_settings;

/* A sound held whole, stereo interleaved. */
struct snurra_sample {
	int rate = 0;
	std::vector<float> frames;
};

class snurra_fx {
public:
	enum kind_t { none, echo, ping_pong, reverb, flanger, phaser, filter, gate, roll, crush, ring, drive, brake, backspin, noise, siren, spiral,
		      reverse, freeze, delay, pitch, build,
		      tremolo, autopan, wah, vowel, chorus, helix, mobius, slicer, shimmer, noise_gate,
		      low_pass, high_pass, band_pass,
		      bpf_echo, echo_up, noise_up, spiral_up, reverb_up, hpf_echo, lpf_echo, crush_echo, spiral_down, reverb_down };
	static constexpr int KINDS = reverb_down + 1;
	/* One of the RMX-1000's scenes: its amount is how far into it. */
	static bool scene(kind_t kind) { return kind >= bpf_echo; }
	/* Its word, for a setting or a controller's name: "echo", ... */
	static const char *word(kind_t kind);
	static kind_t kind_named(const char *word);
	/* Whether it rings on after it is turned off -- an echo's repeats, a
	 * reverb's tail -- rather than going at once. */
	static bool trails(kind_t kind);
	/* Whether it replaces the sound while on rather than adding to it:
	 * a roll, a brake, a backspin. */
	static bool replaces(kind_t kind);

	/* `seconds`: the longest stretch it keeps, for an echo's beat and a
	 * roll's: four seconds is a bar at 60 BPM. */
	explicit snurra_fx(int rate, double seconds = 4);
	~snurra_fx();

	/* ---- any thread ---- */
	void set_kind(kind_t kind) { m_kind.store(kind, std::memory_order_relaxed); }
	kind_t kind() const { return kind_t(m_kind.load(std::memory_order_relaxed)); }
	void set_on(bool on) { m_on.store(on, std::memory_order_release); }
	bool on() const { return m_on.load(std::memory_order_acquire); }
	/* How much of it: dry/wet for most, the level for noise and siren,
	 * the depth of a gate. 0 to 1. */
	void set_amount(float amount) { m_amount.store(amount < 0 ? 0 : amount > 1 ? 1 : amount, std::memory_order_relaxed); }
	float amount() const { return m_amount.load(std::memory_order_relaxed); }
	void set_beats(float beats) { m_beats.store(beats < 0.0625f ? 0.0625f : beats > 8 ? 8 : beats, std::memory_order_relaxed); }
	float beats() const { return m_beats.load(std::memory_order_relaxed); }
	/* Which parts of the sound it works on, a bit each, split as the decks'
	 * EQ is; all of them, the sound is not split at all. */
	enum { LOW = 1, MID = 2, HIGH = 4, ALL = 7 };
	void set_bands(unsigned bands) {
		for (int part = 0; part < 3; ++part) set_share(part, bands >> part & 1 ? 1.0f : 0.0f);
	}
	unsigned bands() const { return unsigned(share(0) > 0) * LOW | unsigned(share(1) > 0) * MID | unsigned(share(2) > 0) * HIGH; }
	/* Or so much of each, 0 low to 2 high, as an RMX-1000's three isolate
	 * knobs: 1 all of it worked on, 0 none, between them the one over the
	 * other. */
	void set_share(int part, float share) { m_shares[part].store(share < 0 ? 0 : share > 1 ? 1 : share, std::memory_order_relaxed); }
	float share(int part) const { return m_shares[part].load(std::memory_order_relaxed); }
	/* A last knob, where it has one: how loud a scene's noise is, how
	 * much of a room there is, how sharp a filter's peak. A half is as
	 * they were made. */
	static bool filters(kind_t kind) { return kind == low_pass || kind == high_pass || kind == band_pass; }
	static bool has_extra(kind_t kind) { return filters(kind) || kind == noise_up || kind == reverb_up || kind == reverb_down; }
	void set_extra(float extra) { m_extra.store(extra < 0 ? 0 : extra > 1 ? 1 : extra, std::memory_order_relaxed); }
	float extra() const { return m_extra.load(std::memory_order_relaxed); }
	/* Each effect's own knob, 0 to 1 (above). */
	void set_param(float param) { m_param.store(param < 0 ? 0 : param > 1 ? 1 : param, std::memory_order_relaxed); }
	float param() const { return m_param.load(std::memory_order_relaxed); }
	/* All of the above together: for a render, whose own unit is set as
	 * the one heard is (timeline.h, snurra_desk). */
	snurra_fx_settings settings() const;
	void set(const snurra_fx_settings &asked);
	/* An RMX-1000's drum pads: a hit, made here rather than played from
	 * a sample, added to whatever the unit does, heard from the next
	 * period. Any thread. */
	enum hit_t { kick, snare, clap, hat };
	static constexpr int HITS = hat + 1;
	/* One's own sound for a pad, or none for the one made here: heard from
	 * the pad's next hit. One thread's alone; a sound replaced is kept
	 * until the unit goes, since the callback may be in it. */
	void set_sample(hit_t sound, const std::shared_ptr<const snurra_sample> &sample);
	const snurra_sample *sample(hit_t sound) const { return m_samples[sound].load(std::memory_order_relaxed); }
	void hit(hit_t sound) { m_hits.fetch_or(1u << sound, std::memory_order_relaxed); }
	/* The same held: heard at once, then on each `beats` of the beat until
	 * let go. */
	void hold_hit(hit_t sound, bool on) {
		if (on) m_holds.fetch_or(1u << sound, std::memory_order_relaxed);
		else m_holds.fetch_and(~(1u << sound), std::memory_order_relaxed);
	}
	bool held(hit_t sound) const { return m_holds.load(std::memory_order_relaxed) >> sound & 1; }
	float hold_beats() const { return m_hold_beats.load(std::memory_order_relaxed); }
	void set_hold_beats(float beats) { m_hold_beats.store(beats < 0.0625f ? 0.0625f : beats, std::memory_order_relaxed); }
	/*
	 * The loop, LOOP_BEATS long: on, each hit goes into it at the nearest
	 * eighth of a beat and comes round again, over those before it; off,
	 * it stops and is empty, as an RMX-1000's overdub pressed again. A
	 * sound muted is in it still and not heard; erased, it is gone.
	 */
	static constexpr int LOOP_BEATS = 4, LOOP_STEPS = 32;
	void set_loop(bool on);
	bool loop() const { return m_loop.load(std::memory_order_relaxed); }
	void mute(hit_t sound, bool on) {
		if (on) m_mutes.fetch_or(1u << sound, std::memory_order_relaxed);
		else m_mutes.fetch_and(~(1u << sound), std::memory_order_relaxed);
	}
	bool muted(hit_t sound) const { return m_mutes.load(std::memory_order_relaxed) >> sound & 1; }
	void erase(hit_t sound) { m_steps[sound].store(0, std::memory_order_relaxed); }
	/* The loop as it is, for a unit taking over from another. */
	void set_steps(hit_t sound, uint32_t steps) { m_steps[sound].store(steps, std::memory_order_relaxed); }
	uint32_t steps(hit_t sound) const { return m_steps[sound].load(std::memory_order_relaxed); }
	/* How loud the hits are, 1 as made, and their pitch, 1 as made. */
	void set_hit_level(float level) { m_hit_level.store(level < 0 ? 0 : level, std::memory_order_relaxed); }
	void set_hit_pitch(float pitch) { m_hit_pitch.store(pitch < 0.25f ? 0.25f : pitch > 4 ? 4 : pitch, std::memory_order_relaxed); }

	/*
	 * A DJM's Sound Color FX, a mixer channel's one knob (tile.h): `knob`
	 * -1 to 1, nothing within 2 % of the middle, more of it either way --
	 * the unit set and turned on or off to play it. The filter is the
	 * deck's own (deck.h), not a unit's, and is not played here.
	 *   space     a room, its highs cut left, its lows right
	 *   dub_echo  an echo through a low pass left, a high pass right
	 *   noise     noise swept in, its level shaken four times a beat,
	 *             deeper right
	 *   crush     fewer bits and a lower rate, shaken so, deeper right
	 *   sweep     a gate closing on each sixteenth left, a band pass
	 *             climbing right (a DJM-900NXS2's SWEEP)
	 *   pitch     the key moved, up to an octave down left and up right,
	 *             the time kept (a DJM-V10's PITCH)
	 * Any thread.
	 */
	enum colour_t { colour_filter, colour_space, colour_dub_echo, colour_noise, colour_crush, colour_sweep, colour_pitch };
	static constexpr int COLOURS = colour_pitch + 1;
	void play_colour(colour_t colour, float knob);

	/*
	 * A release effect (rekordbox's Release FX): what the unit is making
	 * played out on its own, the deck going on beneath untouched --
	 *   brake     slowed to a stop, a turntable's motor switched off
	 *   backspin  spun back, three times as fast and slowing, fading
	 *   echo      the last beat of it again on each beat, fainter each time
	 * -- ending on the grid's beat line `beats` beats after the one the
	 * press is on (an eighth of a beat late still counts as on it), and
	 * the effect off from then, nothing of its own tail left to ring. A
	 * brake lets the effect go on making its sound while it slows; the
	 * others take its last. Any thread; asked of a unit that is not heard,
	 * nothing. Turn it off as well, after asking: the unit ignores its
	 * switch until the release has ended.
	 */
	enum release_t { release_none, release_brake, release_backspin, release_echo };
	void release(release_t how, float beats) {
		m_release_beats.store(beats < 0.25f ? 0.25f : beats > 4 ? 4 : beats, std::memory_order_relaxed);
		m_release_on.store(on(), std::memory_order_relaxed);
		m_release_ask.store(how, std::memory_order_release);
	}
	/* Whether a release is being heard. */
	bool releasing() const { return m_releasing.load(std::memory_order_relaxed); }

	/*
	 * A chain (project.md #fx-chain; Traktor's group mode, Serato's three,
	 * Mixxx's chains): up to LINKS more effects after this one, in
	 * series, each a unit of its own -- its kind, on, amount -- fed what
	 * this one made, its release included. Made at the first asking,
	 * never in the callback, and kept until this unit goes. The GUI
	 * thread's.
	 */
	static constexpr int LINKS = 2;
	snurra_fx &link(int index);
	/* None till it is asked for: nothing of it is run. */
	snurra_fx *linked(int index) const {
		return index >= 0 && index < LINKS ? m_links[index].load(std::memory_order_acquire) : nullptr;
	}

	/* Whether anything is heard of it -- on, or ringing on: a deck asks,
	 * to know whether to run it at all. */
	bool active() const { return m_active.load(std::memory_order_relaxed); }

	/* ---- the callback ---- */
	/*
	 * `frames` of interleaved stereo in `io`, in place. A beat is
	 * `beat_frames` frames of this stream; `phase` is where the first
	 * frame is in the beat, counted in beats (its fraction what matters),
	 * or negative where no grid says, and the unit keeps its own count.
	 */
	void process(float *io, int frames, double beat_frames, double phase);

private:
	int m_rate;
	double m_seconds;
	std::unique_ptr<snurra_fx> m_links_owned[LINKS];
	std::atomic<snurra_fx *> m_links[LINKS] = {};
	std::atomic<int> m_kind{ none };
	std::atomic<bool> m_on{ false };
	std::atomic<float> m_amount{ 0.5f };
	std::atomic<float> m_beats{ 1 };
	std::atomic<float> m_param{ 0.5f };
	std::atomic<bool> m_active{ false };

	/* The callback's own. */
	kind_t m_now = none;   /* the kind being heard */
	float m_wet = 0;       /* how far it is in, 0 to 1, gliding */
	float m_feed = 0;      /* how much goes into its repeats, gliding */
	bool m_was_on = false;
	double m_own_phase = 0;   /* beats, where no grid says */
	int64_t m_quiet = 0;      /* frames its tail has been under hearing */

	/* A release: asked, and the callback's own while it plays out. */
	std::atomic<int> m_release_ask{ release_none };
	std::atomic<float> m_release_beats{ 1 };
	std::atomic<bool> m_release_on{ false }, m_releasing{ false };
	release_t m_release = release_none;
	bool m_release_kept_on = false;   /* the effect on when it was asked: a brake keeps it going */
	double m_release_t = 0, m_release_length = 0, m_release_read = 0, m_release_from = 0, m_release_beat = 0;
	/* What the unit added to the sound, frame by frame in m_input's count:
	 * a release's source. Written up to m_effect_end. */
	std::vector<float> m_effect;
	int64_t m_effect_end = 0;
	float effect_at(double frame, int side) const;
	void start_release(release_t how, double beat, double at_beat);
	void play_release(float *io, int frames);
	void cut();   /* the effect gone at once, nothing ringing */

	/* What came in, kept: a roll's, a brake's, a backspin's source. */
	std::vector<float> m_input;
	int64_t m_written = 0;   /* frames written into m_input, ever */
	/* A delay line: the echoes'. */
	std::vector<float> m_delay;
	int64_t m_delay_at = 0;
	float m_damp[2] = { 0, 0 };
	/* A roll, a brake, a backspin: where in m_input it reads, in frames
	 * ever written, and how fast. */
	double m_read = 0;
	double m_speed = 1;
	double m_slice_from = 0, m_slice_length = 0;
	double m_held_for = 0;   /* frames since it was engaged */
	/* The modulators. */
	double m_lfo = 0;   /* 0 to 1 */
	float m_short[2][2048] = {};   /* a flanger's line */
	int m_short_at = 0;
	float m_allpass[2][6] = {};
	float m_phaser_back[2] = { 0, 0 };
	double m_svf[2][2] = {};   /* a filter's two states, a side */
	float m_crush_hold[2] = { 0, 0 };
	double m_crush_count = 0;
	double m_ring_phase = 0;
	double m_pitch_at = 0;   /* where in its window a pitch's tap is, 0 to 1 */
	double m_tone_phase = 0;
	uint32_t m_noise = 22222;
	float m_noise_high[2] = { 0, 0 };
	/* A reverb, Freeverb's: eight combs and four all-passes a side. */
	struct comb_t {
		std::vector<float> line;
		int at = 0;
		float store = 0;
	};
	struct pass_t {
		std::vector<float> line;
		int at = 0;
	};
	comb_t m_combs[2][8];
	pass_t m_passes[2][4];

	std::atomic<unsigned> m_hits{ 0 };
	/* Each hit's voice: how far into it, in frames; -1 silent. */
	int64_t m_voice[HITS] = { -1, -1, -1, -1 };
	float m_voice_phase[HITS] = {};
	float m_voice_state[HITS][2] = {};
	std::vector<std::shared_ptr<const snurra_sample>> m_samples_kept;
	std::atomic<const snurra_sample *> m_samples[HITS] = {};
	const snurra_sample *m_voice_sample[HITS] = {};   /* what the voice is playing */
	double m_sample_at[HITS] = {};
	float m_voice_out[HITS][2] = {};    /* its last frame, and what is left of one cut off by the next hit */
	float m_voice_tail[HITS][2] = {};
	float m_voice_gain[HITS] = {};      /* 1, falling once the loop it was in is off */
	bool m_was_loop = false;
	std::atomic<unsigned> m_holds{ 0 }, m_mutes{ 0 };
	std::atomic<float> m_hold_beats{ 0.25f }, m_hit_level{ 1 }, m_hit_pitch{ 1 };
	std::atomic<bool> m_loop{ false };
	std::atomic<uint32_t> m_steps[HITS] = {};
	std::atomic<float> m_shares[3] = { { 1 }, { 1 }, { 1 } };
	std::atomic<float> m_extra{ 0.5f };
	/* The beats gone by, whole ones too -- the grid's phase says only
	 * where in one it is -- which the loop's four are counted on. */
	double m_beats_gone = 0;
	unsigned m_was_held = 0;
	int64_t m_skip_step[HITS] = { -1, -1, -1, -1 };   /* recorded ahead of itself: heard already */
	double m_last_step = -1;   /* the last step gone through */
	void add_hits(float *io, int frames, double from, double beat);
	void voice(int hit, float *io, int from, int to);
	/* The effect itself, on what it is given. */
	void work(float *io, int frames, double beat_frames, double phase);
	/* The parts it does not work on, kept apart (set_bands). */
	struct split_t;
	std::unique_ptr<split_t> m_split;
	/* The wah's and the gate's: how loud it is, followed. */
	float m_level_now = 0, m_open = 0;
	double m_peaks[3][2][2] = {};   /* the vowel's: three peaks, a side, two states */
	double m_scene = 0;             /* how far into the scene, gliding */
	double m_length = 0;            /* a scene's echo's length, gliding */
	double m_window = 0;            /* the slicer's: where its four steps began, in frames written */
	double m_turns[8] = {};         /* the mobius's eight octaves */
	void room(const float into[2], float size, float made[2]);
	float delayed(double length, int side) const;
	void engage(kind_t kind);
	void rest();
	float input_at(double frame, int side) const;
	float white();
};

/* What a unit is set to; none, as it comes. */
struct snurra_fx_settings {
	snurra_fx::kind_t kind = snurra_fx::none;
	bool on = false;
	float amount = 0.5f;
	float beats = 1;
	float param = 0.5f;
	float shares[3] = { 1, 1, 1 };
	float extra = 0.5f;
	/* Its chain (snurra_fx::link), each as it stands: none made, none
	 * on. A render plays it as the room heard it (project.md #fx-chain). */
	struct link_t {
		snurra_fx::kind_t kind = snurra_fx::none;
		bool on = false;
		float amount = 0.5f;
		float beats = 1;
		float param = 0.5f;
		float shares[3] = { 1, 1, 1 };
		float extra = 0.5f;
		bool heard() const { return on && kind != snurra_fx::none; }
	};
	link_t links[snurra_fx::LINKS];
	bool chained() const {
		for (const link_t &one : links)
			if (one.heard()) return true;
		return false;
	}
	bool heard() const { return on && (kind != snurra_fx::none || chained()); }
};

#endif
