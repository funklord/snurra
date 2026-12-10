#ifndef SNURRA_FX_H
#define SNURRA_FX_H

#include <atomic>
#include <cstdint>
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
 * And, apart from the kind, a drum machine's four hits (hit()).
 *
 * Any thread may ask; process() is the audio callback's alone and never
 * allocates. Times are in beats: `beats` from 1/16 to 8, a beat as long
 * as set_beat() says.
 */
struct snurra_fx_settings;

class snurra_fx {
public:
	enum kind_t { none, echo, ping_pong, reverb, flanger, phaser, filter, gate, roll, crush, ring, drive, brake, backspin, noise, siren, spiral,
		      reverse, freeze, delay, pitch, build };
	static constexpr int KINDS = build + 1;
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
	void hit(hit_t sound) { m_hits.fetch_or(1u << sound, std::memory_order_relaxed); }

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
	void add_hits(float *io, int frames);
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
	bool heard() const { return on && kind != snurra_fx::none; }
};

#endif
