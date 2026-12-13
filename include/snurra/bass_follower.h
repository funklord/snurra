#ifndef SNURRA_BASS_FOLLOWER_H
#define SNURRA_BASS_FOLLOWER_H

#include <array>
#include <atomic>
#include <cstdint>
#include <random>
#include <vector>

/*
 * The bass follower (project.md sec 3g, the holder 2026-12-13: "a model
 * that generates basslines or phrases that follow the music being played
 * in real time", with "an innovative set of parameters"): a bass voice
 * that listens to the music a deck plays, beat by beat, and plays a line
 * under it in its tempo and its harmony.
 *
 * Its parameters say what the line is to do, not which notes: how closely
 * it follows the harmony, how busy it is, whether it sits with the kick
 * or between, how far it moves, how much it strays from the chord, how
 * much of a riff it keeps, whether it answers the track's own bass or
 * plays over it. The notes come from those and from what is heard.
 *
 * Three parts, each testable alone:
 *   snurra_bass_hear      one beat of audio -> what the music does on it
 *   snurra_bass_composer  four beats heard -> a bar of notes
 *   snurra_bass_voice     the notes -> sound, in the audio callback
 * and snurra_bass_follower (follower.h's live part) joins them to a deck.
 */

/* What the music does on one beat, as the follower hears it. */
struct snurra_bass_beat {
	/* Each pitch class's share of the harmony above the bass (C = 0),
	 * the loudest 1; all 0 where nothing pitched was heard. */
	std::array<float, 12> chroma{};
	/* The low end (below some 150 Hz -- the kick and the bass) on each
	 * sixteenth of the beat, the loudest of the four 1. */
	std::array<float, 4> low{};
	/* How much of the beat's sound is its own bass, as a share of its
	 * level (the root of the power's share), 0 to 1. */
	float bass = 0;
	bool heard = false;
};

/* One beat of stereo audio, interleaved, `frames` long, at `rate`. */
snurra_bass_beat snurra_bass_hear(const float *stereo, int64_t frames, int rate);

/* A chord as the follower names it: its root's pitch class and whether
 * it is minor. */
struct snurra_bass_chord {
	int root = 0;
	bool minor = false;
};
/*
 * The chord of a beat: the major or minor triad its chroma fits best,
 * pulled toward the key's own tonic chord by `1 - follow` -- at follow 0
 * the key's tonic throughout (with no key known, the chord of the whole
 * of `fallback`'s chroma), at 1 each beat's own.
 */
snurra_bass_chord snurra_bass_chord_of(const std::array<float, 12> &chroma, int key, float follow,
                                       const std::array<float, 12> &fallback);

struct snurra_bass_params {
	/* 0: the key's root throughout, a drone; 1: each beat's own chord. */
	float follow = 0.8f;
	/* Notes a bar: 0 one, 1 every sixteenth. */
	float density = 0.4f;
	/* -1: between the kicks (house's off-beat bass); 0: anywhere; 1: on
	 * them (locked to the kick drum). */
	float push = -0.5f;
	/* 0: the root only; then octaves and fifths; at 1 the chord's third
	 * and steps of its scale as well. */
	float motion = 0.3f;
	/* 0: notes of the chord; then of the key's scale; past 0.6 chromatic
	 * approach notes into the next beat's root. */
	float tension = 0.2f;
	/* 0: a new phrase every bar; 1: one riff kept, carried by the harmony
	 * -- each bar of a riff changed by 1 - memory. */
	float memory = 0.7f;
	/* 0: over the track's own bass; 1: only where it is quiet, an answer. */
	float space = 0.0f;
	/* How much of the gap to the next note is held; past 0.9 tied, with a
	 * glide into the next. */
	float length = 0.6f;
	/* The lowest the root is put: a MIDI note, 28 (E1) to 45 (A2). */
	int lowest = 33;
	/* The sound: brightness, how hard the filter's envelope bites, the
	 * glide's time, the sub an octave down, and the level. */
	float tone = 0.4f;
	float bite = 0.5f;
	float glide = 0.2f;
	float sub = 0.4f;
	float level = 0.7f;
};

/* One sixteenth's note, or none. */
struct snurra_bass_step {
	bool on = false;
	int pitch = 0;           /* MIDI */
	float steps = 1;         /* how long held, in sixteenths */
	float velocity = 1;
	bool glide = false;      /* slid into from the note before */
};
using snurra_bass_bar = std::array<snurra_bass_step, 16>;

class snurra_bass_composer {
public:
	explicit snurra_bass_composer(uint32_t seed = 1) : m_random(seed) {}
	/*
	 * A bar of notes for four beats heard, in `key` (beats.h's: 0 to 11
	 * major, 12 to 23 minor; -1 none). The riff it keeps (memory) is its
	 * own: bars composed in turn carry it on.
	 */
	snurra_bass_bar compose(const snurra_bass_beat beats[4], int key, const snurra_bass_params &asked);
	/* What the last bar played on each beat, as chords. */
	const std::array<snurra_bass_chord, 4> &chords() const { return m_chords; }

private:
	/* A riff: which steps sound, and each one's part of the chord. */
	enum role_t : uint8_t { root, octave, fifth, third, scale, approach };
	struct riff_t {
		std::array<bool, 16> on{};
		std::array<role_t, 16> role{};
		float density = -1, push = 0, space = 0;
		bool made = false;
	};
	void make_rhythm(const snurra_bass_beat beats[4], const snurra_bass_params &asked);
	role_t pick_role(int step, const snurra_bass_params &asked);
	riff_t m_riff;
	std::array<snurra_bass_chord, 4> m_chords{};
	std::mt19937 m_random;
};

/*
 * The voice: one note at a time, a saw and a square through a low-pass
 * filter with an envelope, and a sine an octave down. Rendered into the
 * mix by the audio callback; nothing here locks or allocates.
 */
class snurra_bass_voice {
public:
	void note_on(int pitch, float velocity, bool glide, int rate);
	void note_off();
	/* Added into `out`, stereo, interleaved. */
	void render_add(float *out, int frames, int rate, const snurra_bass_params &sound);
	bool sounding() const { return m_gate || m_level > 1e-4f; }

private:
	double m_phase = 0, m_sub_phase = 0;
	double m_hz = 0, m_target_hz = 0;
	bool m_gate = false;
	float m_level = 0, m_velocity = 0;
	float m_env = 0;   /* the filter's */
	float m_low = 0, m_band = 0;
};

#endif
