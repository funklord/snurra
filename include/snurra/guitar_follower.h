#ifndef SNURRA_GUITAR_FOLLOWER_H
#define SNURRA_GUITAR_FOLLOWER_H

#include <array>
#include <atomic>
#include <cstdint>
#include <map>
#include <random>
#include <vector>

#include "snurra/bass_follower.h"
#include "snurra/follower.h"

/*
 * The guitar follower (project.md sec 3g, the holder 2026-12-15: "we want
 * another Funky Guitar Follower (It needs to be able to do Funky guitar
 * like in disco house) Or can it be combined as a single Guitar
 * follower?"): one guitar, its playing a choice of style, listening to
 * the deck heard most and playing its chords with it in its tempo --
 * disco's muted scratch on every sixteenth first, then chops, stabs and
 * picked arpeggios.
 *
 * One follower and not two: funk guitar and any other guitar part hear
 * the same chords and strum a pattern over them; what differs is the
 * pattern and the touch, which are its parameters.
 *
 * As the others', its parameters say what to do, not which notes: how
 * closely the chords follow the harmony heard, how busy the hand is and
 * where it accents, how many strokes are muted -- the scratch -- how
 * coloured and how high the voicings are, picked or strummed, how long a
 * chord rings, the swing, how much of a pattern is kept.
 *
 * Three parts, each testable alone:
 *   hearing                 the bass follower's (snurra_bass_hear)
 *   snurra_guitar_composer  four beats heard -> a bar of strokes
 *   snurra_guitar_voice     the strokes -> sound, in the audio callback:
 *                           six plucked strings (Karplus-Strong), strummed
 *                           down on the beat's sixteenths and up between,
 *                           a stroke damped to a "chk" where muted, and a
 *                           wah following each stroke
 */

struct snurra_guitar_params {
	/* 0: the key's own chord throughout; 1: each beat's own chord. */
	float follow = 0.9f;
	/* Strokes a bar: 0 one, 1 every sixteenth -- the hand never stops. */
	float density = 0.8f;
	/* -1: the accents between the beats (house's off-beat chops); 0:
	 * even; 1: on the beats. */
	float push = -0.4f;
	/* The share of strokes muted, a percussive scratch with no note: 0
	 * every one rings; 1 all but the accents scratch. */
	float mute = 0.6f;
	/* 0: triads; past a third sevenths, past two thirds ninths. */
	float colour = 0.6f;
	/* How high the voicings sit: 0 the lowest strings, E3 and up; 1 high
	 * on the neck, the bright small chords disco is played with. */
	float position = 0.7f;
	/* 0: strummed, every string of the chord; 1: picked, a note of it a
	 * stroke, going up and down -- an arpeggio. */
	float pick = 0.0f;
	/* How long a ringing stroke is held, of the gap to the next. */
	float length = 0.3f;
	/* 0: over the track's own harmony; 1: only where it is quiet. */
	float space = 0.0f;
	/* 0: a new pattern each bar; 1: one kept. */
	float memory = 0.8f;
	/* The off sixteenths late, 0 straight to 1 a triplet's shuffle. */
	float swing = 0.0f;
	/* The sound: brightness, the wah's sweep with each stroke, the pick's
	 * attack, the level. */
	float tone = 0.5f;
	float wah = 0.3f;
	float attack = 0.6f;
	float level = 0.6f;
	/* The pattern, one of snurra_guitar_pattern: which family of strokes
	 * the knobs above shape (project.md #follower-patterns). */
	int pattern = 0;
};

/* The guitar's patterns (the holder 2026-12-23: "more types of
 * patterns"): each a rule for where the strokes fall, its steps sure,
 * likely, possible or rare; the sure and likely ring, the less sure are
 * scratched as far as `mute` asks. The first is the follower's own, as
 * it was before there were others. */
enum snurra_guitar_pattern {
	SNURRA_GUITAR_OWN,       /* the hand's own strokes, accented by `push`, scratched by `mute` */
	SNURRA_GUITAR_SKANK,     /* reggae's chop: an upstroke on each off-beat eighth, short */
	SNURRA_GUITAR_STRUM,     /* down, down-up, up-down-up: the campfire's eighths */
	SNURRA_GUITAR_POWER,     /* the root and fifth alone, low, each eighth down and palm-muted */
	SNURRA_GUITAR_FUNK,      /* sixteenths, three ringing -- one, two's and, three's and -- the rest scratched */
	SNURRA_GUITAR_ARPEGGIO,  /* picked, a note a stroke, up and down, whatever `pick` says */
	SNURRA_GUITAR_PATTERNS
};
float snurra_guitar_leaning(int pattern, int step);

/* One sixteenth's stroke, or none: its notes are `mask`'s pitch classes
 * rising from `bottom` (as snurra_chord_step's), at most four; `up` an
 * upstroke; `dead` muted, a scratch; `string` the one note picked, -1
 * all of them strummed. */
struct snurra_guitar_step {
	bool on = false;
	int bottom = 0;          /* MIDI */
	uint16_t mask = 0;       /* pitch classes, C = bit 0 */
	bool up = false;
	bool dead = false;
	int string = -1;
	float velocity = 1;
	float steps = 1;         /* how long it rings, in sixteenths */
	/* The notes, low to high. */
	std::vector<int> notes() const;
};
using snurra_guitar_bar = std::array<snurra_guitar_step, 16>;

class snurra_guitar_composer {
public:
	explicit snurra_guitar_composer(uint32_t seed = 1) : m_random(seed) {}
	/* A bar of strokes for four beats heard, in `key` (beats.h's; -1
	 * none); `harmony` each beat's level of the track's own, 0 to 1 (for
	 * `space`). The pattern kept (memory) is its own. */
	snurra_guitar_bar compose(const snurra_bass_beat beats[4], const std::array<float, 4> &harmony, int key,
	                          const snurra_guitar_params &asked, int64_t bar = 0);
	const std::array<snurra_bass_chord, 4> &chords() const { return m_chords; }

private:
	void make_pattern(const snurra_bass_beat beats[4], const snurra_guitar_params &asked);
	std::array<bool, 16> m_on{};
	std::array<float, 16> m_dice{};
	float m_density = -1, m_push = 0;
	std::vector<int> m_last;
	std::array<snurra_bass_chord, 4> m_chords{};
	std::mt19937 m_random;
};

/*
 * The voice: six strings, each a delay line a period long whose sound
 * runs round through a low pass (Karplus-Strong) and an all pass that
 * makes its period what the note's is, struck by a burst of
 * noise -- dark or bright by tone, soft or hard by attack -- one after
 * another across the strum, a few milliseconds apart; a muted stroke
 * struck and damped at once; let go, a string damped over 30 ms. Then a
 * wah: a band pass swept up by each stroke and falling back. Nothing here
 * locks or allocates.
 */
class snurra_guitar_voice {
public:
	snurra_guitar_voice();
	/* A stroke: `notes` low to high, strummed down or up, or `dead`; or
	 * the one of them picked, `only`, the chord's others ringing on. */
	void stroke(const int *notes, int count, bool up, bool dead, float velocity, int rate, int only = -1);
	void release();
	void render_add(float *out, int frames, int rate, const snurra_guitar_params &sound);
	bool sounding() const;

private:
	static constexpr int STRINGS = 6;
	static constexpr int LONGEST = 4096;   /* E2 at 192 kHz is 2335 */
	struct string_t {
		std::array<float, LONGEST> line{};
		int length = 0, at = 0;
		float period = 0;          /* in frames, not whole ones */
		float pass = 0, passed = 0, given = 0;   /* the all pass that is the rest of it */
		float loss = 0.996f;       /* how much of a pass is kept */
		float level = 0;           /* for sounding() */
		int wait = -1;             /* frames to its pluck; -1 none */
		float pluck = 0;
		bool dead = false;
		float pan = 0;
	};
	void excite(string_t &one, float velocity, bool dead, float bright, float attack);
	std::array<string_t, STRINGS> m_strings;
	uint32_t m_noise = 99991;
	float m_wah_env = 0;
	float m_low = 0, m_band = 0;
	bool m_held = false;
};

/*
 * The live guitar follower: a follower (follower.h) whose beats are heard
 * for their harmony -- from the stem named "other" where the track has
 * stems -- and whose bars are strokes, played by the voice, the off
 * sixteenths swung. The track's harmony counts for `space` as far as its
 * "other" stem is up.
 */
class snurra_guitar_follower : public snurra_follower {
public:
	/* `seed`: what its composer draws from, so that two of them in one
	 * rack do not play the same line. */
	explicit snurra_guitar_follower(uint32_t seed = 1);
	~snurra_guitar_follower() override;
	void set_params(const snurra_guitar_params &asked);
	snurra_guitar_params params() const;
	/* A bar's strokes, for a view and for a test. */
	bool strokes_of(int64_t bar, snurra_guitar_bar &strokes) const;

protected:
	void take_asked() override;
	void forget() override { m_heard.clear(); }
	void hear(int64_t index, const float *mix, int64_t frames, const float *stem, int64_t stem_frames, int rate) override;
	bool heard(int64_t index) const override { return m_heard.count(index) > 0; }
	void forget_before(int64_t index) override { m_heard.erase(m_heard.begin(), m_heard.lower_bound(index)); }
	std::array<uint32_t, 16> compose(int64_t bar, const lead_t &lead) override;
	void fill_in(int64_t bar, const lead_t &lead, const snurra_fill &fill, const std::array<uint32_t, 16> *next, std::array<uint32_t, 16> &words) override;
	void land(int64_t bar, const lead_t &lead, std::array<uint32_t, 16> &words) override;
	void arrange(snurra_playing playing, std::array<uint32_t, 16> &words) override;
	void begin_step(int64_t step, uint32_t word, int rate, int transpose) override;
	double act(double at, int rate) override;
	void let_go() override { m_voice.release(); }
	void sound(float *out, int frames, int rate) override;

private:
	struct heard_t {
		snurra_bass_beat beat;
		float level = 0;
	};
	void play(uint32_t word, int rate, int transpose, double at);
	snurra_guitar_params m_params, m_asked;
	std::map<int64_t, heard_t> m_heard;
	float m_loudest = 0;
	snurra_guitar_composer m_composer;
	std::atomic<float> m_tone, m_wah, m_attack, m_level, m_swing;
	snurra_guitar_voice m_voice;
	double m_ring_end = 0;
	uint32_t m_pending = 0;
	int m_pending_transpose = 0;
	double m_due = 0;
};

#endif
