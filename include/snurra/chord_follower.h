#ifndef SNURRA_CHORD_FOLLOWER_H
#define SNURRA_CHORD_FOLLOWER_H

#include <array>
#include <atomic>
#include <cstdint>
#include <map>
#include <random>
#include <vector>

#include "snurra/bass_follower.h"
#include "snurra/follower.h"

/*
 * The chord follower (project.md sec 3g, the holder 2026-12-14: "next
 * generator should be a chord pad follower"): a pad that listens to the
 * music a deck plays, beat by beat, and plays its chords with it, in its
 * tempo -- held under it, or in stabs.
 *
 * As the bass's and the drums', its parameters say what the chords are to
 * do, not which notes: how closely they follow the harmony heard, how
 * often they sound and where in the beat, how coloured and how open they
 * are, how smoothly one leads into the next, whether they play over the
 * track's own harmony or answer where it is quiet, how long they are
 * held, and how much of a rhythm is kept.
 *
 * Three parts, each testable alone:
 *   hearing               the bass follower's (snurra_bass_hear) -- the
 *                         chroma and the kick -- and the harmony's level
 *   snurra_chord_composer four beats heard -> a bar of chords, voiced
 *   snurra_chord_voice    the chords -> sound, in the audio callback
 */

struct snurra_chord_params {
	/* 0: the key's own chord throughout; 1: each beat's own chord. */
	float follow = 0.9f;
	/* Chords a bar: 0 one each time the harmony moves, held; 1 a stab on
	 * most sixteenths. */
	float density = 0.2f;
	/* -1: between the beats, house's off-beat stabs; 0: anywhere; 1: on
	 * the beats, with the kick. */
	float push = 0.0f;
	/* 0: triads; past a third sevenths, past two thirds ninths. */
	float colour = 0.3f;
	/* 0: close, within an octave; 1: open, every other note an octave up. */
	float spread = 0.3f;
	/* 0: each chord from its root, moving as a block; 1: each voiced
	 * nearest the one before, its notes moving least. */
	float smooth = 0.7f;
	/* 0: over the track's own harmony; 1: only where it is quiet, an
	 * answer. */
	float space = 0.0f;
	/* How much of the gap to the next chord is held; past 0.9 held into
	 * it, the notes the two share not struck again. */
	float length = 0.95f;
	/* 0: a new rhythm each bar; 1: one kept. */
	float memory = 0.8f;
	/* Where the chords sit: the lowest note a MIDI note, 48 (C3) to 72
	 * (C5). */
	int lowest = 57;
	/* The sound: the swell's time, the release's, brightness, the width
	 * (detune and stereo), and the level. */
	float attack = 0.3f;
	float release = 0.4f;
	float bright = 0.4f;
	float width = 0.5f;
	float level = 0.6f;
	/* The pattern, one of snurra_chord_pattern: which family of rhythms
	 * the knobs above shape (project.md #follower-patterns). */
	int pattern = 0;
};

/* The chords' patterns, the organ's too (the holder 2026-12-23: "more
 * types of patterns"): each a rule for where the chords fall, its steps
 * sure, likely, possible or rare. Busy takes in the less sure as it is
 * turned up, memory keeps the draws that vary it; colour, spread, smooth,
 * space and length shape each as the first. The first is the follower's
 * own, as it was before there were others. */
enum snurra_chord_pattern {
	SNURRA_CHORD_OWN,       /* the follower's own rhythm, pushed by `push`, each chord heard sounded */
	SNURRA_CHORD_STABS,     /* house's: short, on each off-beat eighth */
	SNURRA_CHORD_SKANK,     /* reggae's: short, on two and four, doubled on their ands */
	SNURRA_CHORD_PADS,      /* held: one where the bar starts and each time the harmony moves, into the next */
	SNURRA_CHORD_COMPING,   /* the Charleston: one, two's and, a push into the bar after */
	SNURRA_CHORD_ARPEGGIO,  /* the chord's notes one at a time, up and down, each eighth */
	SNURRA_CHORD_PUMP,      /* each eighth, short, the off-beats leaning */
	SNURRA_CHORD_PATTERNS
};
/* How a pattern leans to a chord on `step`, as snurra_drum_leaning; 0 for
 * the follower's own and for the pads, which have rules rather than
 * lines. */
float snurra_chord_leaning(int pattern, int step);

/* One sixteenth's chord, or none: its notes are `mask`'s pitch classes
 * rising from `bottom`, each the first of its class at or above the one
 * before; `open` puts every other one above the lowest an octave up. */
struct snurra_chord_step {
	bool on = false;
	int bottom = 0;          /* MIDI */
	uint16_t mask = 0;       /* pitch classes, C = bit 0 */
	bool open = false;
	float velocity = 1;
	float steps = 1;         /* how long held, in sixteenths */
	/* The notes, low to high (at most six). */
	std::vector<int> notes() const;
};
using snurra_chord_bar = std::array<snurra_chord_step, 16>;
/* A step as the follower keeps it, a word a sixteenth: sounding, the
 * bottom note, the pitch classes, open, the velocity in eighths, the
 * length in quarter sixteenths -- the organ's too (organ_follower.h). */
uint32_t snurra_chord_pack(const snurra_chord_step &step);
snurra_chord_step snurra_chord_unpack(uint32_t word);

/* How loud a beat's harmony is: the root of its power, from the stem
 * named "other" where there is one. */
float snurra_chord_level(const float *stereo, int64_t frames);

class snurra_chord_composer {
public:
	explicit snurra_chord_composer(uint32_t seed = 1) : m_random(seed) {}
	/*
	 * A bar of chords for four beats heard, in `key` (beats.h's; -1 none);
	 * `harmony` each beat's level of the track's own harmony, 0 to 1 of
	 * the loudest lately (for `space`). The rhythm kept (memory) and the
	 * voicing last played (smooth) are its own: bars composed in turn
	 * carry them on.
	 */
	snurra_chord_bar compose(const snurra_bass_beat beats[4], const std::array<float, 4> &harmony, int key,
	                         const snurra_chord_params &asked, int64_t bar = 0);
	/* What the last bar played on each beat. */
	const std::array<snurra_bass_chord, 4> &chords() const { return m_chords; }

private:
	void make_rhythm(const snurra_bass_beat beats[4], const snurra_chord_params &asked);
	std::array<bool, 16> m_on{};
	/* A pattern's draws, each step's, renewed with its rhythm. */
	std::array<float, 16> m_dice{};
	bool m_diced = false;
	float m_density = -1, m_push = 0;
	std::vector<int> m_last;   /* the voicing last played */
	std::array<snurra_bass_chord, 4> m_chords{};
	std::mt19937 m_random;
};

/*
 * The voice: a pad of up to six notes, each two saws detuned about it and
 * set apart in the stereo field, through a low pass, swelling in and
 * dying away; a new chord keeps sounding the notes it shares with one
 * still held and lets the others go. Rendered into the mix by the audio
 * callback; nothing here locks or allocates.
 */
class snurra_chord_voice {
public:
	void chord(const int *notes, int count, float velocity);
	void release();
	/* Added into `out`, stereo, interleaved. */
	void render_add(float *out, int frames, int rate, const snurra_chord_params &sound);
	bool sounding() const;
	bool held() const;

private:
	static constexpr int VOICES = 12;
	struct voice_t {
		int note = -1;
		bool gate = false;
		float level = 0, velocity = 0;
		double phase[2] = { 0, 0.37 };
		float low = 0, band = 0;
		float pan = 0;   /* -1 to 1 */
	};
	std::array<voice_t, VOICES> m_voices{};
	int m_next_pan = 0;
};

/*
 * The live chord follower: a follower (follower.h) whose beats are heard
 * for their harmony -- from the stem named "other" where the track has
 * stems -- and whose bars are chords, played by the pad. The track's
 * harmony counts for `space` as far as its "other" stem is up, so turned
 * down it leaves the follower room.
 */
class snurra_chord_follower : public snurra_follower {
public:
	/* `seed`: what its composer draws from, so that two of them in one
	 * rack do not play the same line. */
	explicit snurra_chord_follower(uint32_t seed = 1);
	~snurra_chord_follower() override;

	/* The chords' parameters, taken from the next bar not yet begun; the
	 * sound's at once. */
	void set_params(const snurra_chord_params &asked);
	snurra_chord_params params() const;
	/* A bar's chords, for a view and for a test; false where it is not
	 * (yet, or any more) held. */
	bool chords_of(int64_t bar, snurra_chord_bar &chords) const;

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
	double lasts(uint32_t word) const override { return double(snurra_chord_unpack(word).steps); }
	void let_go() override { m_voice.release(); }
	void sound(float *out, int frames, int rate) override;

private:
	struct heard_t {
		snurra_bass_beat beat;
		float level = 0;
	};
	/* The host's side, under lock(), and the worker's copy. */
	snurra_chord_params m_params, m_asked;
	/* The worker's own: the beats heard, and the loudest harmony lately,
	 * falling slowly so a quiet passage becomes quiet's measure. */
	std::map<int64_t, heard_t> m_heard;
	float m_loudest = 0;
	snurra_chord_composer m_composer;
	/* The sound, read by the callback at once. */
	std::atomic<float> m_attack, m_release, m_bright, m_width, m_level;
	/* The callback's own. */
	snurra_chord_voice m_voice;
	double m_chord_end = 0;
};

#endif
