#ifndef SNURRA_BASS_FOLLOWER_H
#define SNURRA_BASS_FOLLOWER_H

#include <QString>

#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <random>
#include <thread>
#include <vector>

#include "snurra/beats.h"
#include "snurra/engine.h"
#include "snurra/follower.h"

class snurra_source;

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
 * and snurra_bass_follower joins them to a deck, as a generator of the
 * engine (engine.h).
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

/*
 * Which of four beats starts a bar, from the beats heard in a row: the
 * one where the harmony changes most, as chords mostly change on a bar's
 * first beat. 0 to 3, counted from `beats[0]`; -1 where no position
 * stands out -- a drone, a track with no chords, too few beats -- and the
 * grid's own beat 0 is better kept.
 */
int snurra_bass_downbeat(const std::vector<snurra_bass_beat> &beats);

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

/*
 * Whether a composer lets the riff it keeps go for a new one at `bar`, its
 * chance `each` where its phrase of `phrase` bars begins. Past the middle
 * of memory only where eight bars begin, as likely by then as it was bar
 * by bar: a riff heard twice and dropped in the middle of the tune's own
 * line never came to be one (project.md #patterns-judged). Under the
 * middle at any phrase, as restless as it was asked to be.
 */
bool snurra_riff_renewed(std::mt19937 &random, int64_t bar, int phrase, float memory, float each);

struct snurra_bass_params {
	/* 0: the key's root throughout, a drone; 1: each beat's own chord. */
	float follow = 0.5f;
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
	/* 0: a new phrase each time one ends; 1: one phrase kept, carried by
	 * the harmony -- each bar of it changed by 1 - memory. */
	float memory = 0.7f;
	/* 0: over the track's own bass; 1: only where it is quiet, an answer. */
	float space = 0.0f;
	/* How much of the gap to the next note is held; past 0.9 tied, with a
	 * glide into the next. */
	float length = 0.6f;
	/* Bars in a phrase: 1, 2 or 4. Each bar after the first answers it --
	 * its first half the first bar's, its second half its own -- and
	 * memory keeps or renews the phrase as a whole. */
	int phrase = 1;
	/* The lowest the root is put: a MIDI note, 28 (E1) to 45 (A2). */
	int lowest = 33;
	/* The sound: brightness, how hard the filter's envelope bites, the
	 * glide's time, the sub an octave down, and the level. */
	float tone = 0.4f;
	float bite = 0.5f;
	float glide = 0.2f;
	float sub = 0.4f;
	float level = 0.7f;
	/* The instrument, one of snurra_bass_instrument; tone and bite mean
	 * what each makes of them. */
	int voice = 0;
	/* Funk and disco (the holder 2026-12-15: "the bass follower needs to
	 * have some way of making it more funky/disco"), each 0 none, as
	 * before them, to 1:
	 *  octaves  the off-beat eighths an octave over the beat's root, the
	 *           beats on it: disco's bounce;
	 *  ghosts   muted notes, quiet and short, between the others;
	 *  first    the one: the bar's first sixteenth sure, the root, and
	 *           heavier;
	 *  early    a beat's note a sixteenth before it, held over, the
	 *           beat's chord already: funk's anticipation;
	 *  swing    the off sixteenths late, as the drums' swing. */
	float octaves = 0;
	float ghosts = 0;
	float first = 0;
	float early = 0;
	float swing = 0;
	/* The pattern, one of snurra_bass_pattern: which family of lines the
	 * knobs above shape (project.md #follower-patterns). */
	int pattern = 0;
};

/* The bass's patterns (the holder 2026-12-23: "more types of patterns"):
 * each a rule for where its notes fall, its steps sure, likely, possible
 * or rare, and which part of the chord each plays. Busy takes in the less
 * sure as it is turned up; follow, space, length, lowest and the funk and
 * disco knobs work on each as on the first; memory keeps its draws. The
 * first is the follower's own, as it was before there were others. */
enum snurra_bass_pattern {
	SNURRA_BASS_OWN,       /* a riff of the follower's own, pushed and moved by the knobs */
	SNURRA_BASS_WALKING,   /* a note each beat, a chord tone or a step, never the same twice, leading into the next chord */
	SNURRA_BASS_DISCO,     /* octaves: each eighth, the root on the beat and the octave between */
	SNURRA_BASS_ROLLING,   /* the three sixteenths after each kick on the root, the kick's own left */
	SNURRA_BASS_ONE_DROP,  /* reggae: the bar's first held, the third and fifth answering, a lead into the next */
	SNURRA_BASS_ACID_LINE, /* a 303's sixteenths: root, octave and the minor's notes, accented and slid by its draws */
	SNURRA_BASS_DUB,       /* the root held long and low, a fifth and an octave in the space after */
	SNURRA_BASS_PATTERNS
};
/* How a pattern leans to a note on `step`: 1 sure, 0.7 likely, 0.4
 * possible, 0.15 rare, 0.03 hardly; 0 for the follower's own, which has
 * its rule rather than a line. */
float snurra_bass_leaning(int pattern, int step);

/* The bass's instruments (the holder 2026-12-15: "what is lacking is a
 * variety in the bass instrument"). */
enum snurra_bass_instrument {
	SNURRA_BASS_SYNTH,    /* a saw and a square, filtered: the first one */
	SNURRA_BASS_808,      /* a sine with a drop in pitch at its start, driven by tone */
	SNURRA_BASS_FINGER,   /* plucked: dark, its brightness and level dying while held */
	SNURRA_BASS_REESE,    /* two saws a little apart, beating */
	SNURRA_BASS_ACID,     /* a resonant filter swept by each note */
	SNURRA_BASS_SLAP,     /* bright and snapping: the thumb's pop, quick to fade */
	SNURRA_BASS_INSTRUMENTS
};

/* One sixteenth's note, or none. */
struct snurra_bass_step {
	bool on = false;
	int pitch = 0;           /* MIDI */
	float steps = 1;         /* how long held, in sixteenths */
	float velocity = 1;
	bool glide = false;      /* slid into from the note before */
	bool ghost = false;      /* muted: quiet and short, its length its own */
};
using snurra_bass_bar = std::array<snurra_bass_step, 16>;

class snurra_bass_composer {
public:
	explicit snurra_bass_composer(uint32_t seed = 1) : m_random(seed) {}
	/*
	 * A bar of notes for four beats heard, in `key` (beats.h's: 0 to 11
	 * major, 12 to 23 minor; -1 none); `bar` its number, which says where
	 * in a phrase it falls. The riffs it keeps (memory) are its own: bars
	 * composed in turn carry them on.
	 */
	snurra_bass_bar compose(const snurra_bass_beat beats[4], int key, const snurra_bass_params &asked, int64_t bar = 0);
	/* What the last bar played on each beat, as chords. */
	const std::array<snurra_bass_chord, 4> &chords() const { return m_chords; }

private:
	/* A riff: which steps sound, and each one's part of the chord. */
	enum role_t : uint8_t { root, octave, fifth, third, scale, approach };
	struct riff_t {
		std::array<bool, 16> on{};
		std::array<role_t, 16> role{};
		/* Each step's draw for the funk and disco touches, kept with the
		 * riff, so memory keeps them as it keeps its notes. */
		std::array<float, 16> dice{};
		float density = -1, push = 0, space = 0;
		bool made = false;
	};
	void make_rhythm(riff_t &riff, const snurra_bass_beat beats[4], const snurra_bass_params &asked, int from = 0);
	role_t pick_role(int step, const snurra_bass_params &asked);
	/* A bar of a pattern other than the follower's own, from the riff's
	 * draws. */
	snurra_bass_bar patterned(const riff_t &riff, const snurra_bass_beat beats[4], const snurra_bass_params &asked, int lowest) const;
	/* A phrase's bars, each a riff. */
	std::array<riff_t, 4> m_riffs{};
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
	bool held() const { return m_gate; }

private:
	double m_phase = 0, m_phase2 = 0, m_sub_phase = 0;
	float m_drop = 0;      /* the 808's pitch drop, 1 at a note's start */
	float m_pluck = 0;     /* a plucked note's level, 1 at its start */
	double m_hz = 0, m_target_hz = 0;
	bool m_gate = false;
	float m_level = 0, m_velocity = 0;
	float m_env = 0;   /* the filter's */
	float m_low = 0, m_band = 0;
};

/*
 * The live bass follower: a follower (follower.h) whose beats are heard
 * for their harmony -- from the stem named "other", without drums, bass
 * or voice, where the track has stems -- and whose bars are a line's
 * notes, played by the voice. The track's own bass counts for `space` as
 * far as its "bass" stem is up, so a bass turned down leaves room.
 */
class snurra_bass_follower : public snurra_follower {
public:
	/* `seed`: what its composer draws from, so that two of them in one
	 * rack do not play the same line. */
	explicit snurra_bass_follower(uint32_t seed = 1);
	~snurra_bass_follower() override;

	/* The line's parameters, taken from the next bar not yet begun; the
	 * sound's at once. */
	void set_params(const snurra_bass_params &asked);
	snurra_bass_params params() const;
	/* A bar's notes, for a view and for a test; false where it is not
	 * (yet, or any more) held. */
	bool notes_of(int64_t bar, snurra_bass_bar &notes) const;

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
	double lasts(uint32_t word) const override;
	void let_go() override { m_voice.note_off(); }
	void sound(float *out, int frames, int rate) override;

private:
	/* The host's side, under lock(), and the worker's copy. */
	snurra_bass_params m_params, m_asked;
	/* The worker's own. */
	std::map<int64_t, snurra_bass_beat> m_heard;
	int root_at(int64_t beat, const lead_t &lead) const;
	snurra_bass_composer m_composer;
	/* The sound, read by the callback at once. */
	std::atomic<float> m_tone, m_bite, m_glide, m_sub, m_level;
	std::atomic<int> m_instrument{0};
	/* The callback's own. */
	snurra_bass_voice m_voice;
	double m_note_end = 0;
	/* A note on an off sixteenth, swung: sounded at m_due. */
	uint32_t m_pending = 0;
	double m_due = 0;
	int m_pending_transpose = 0;
	std::atomic<float> m_swing{ 0 };
};

#endif
