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
		float density = -1, push = 0, space = 0;
		bool made = false;
	};
	void make_rhythm(riff_t &riff, const snurra_bass_beat beats[4], const snurra_bass_params &asked, int from = 0);
	role_t pick_role(int step, const snurra_bass_params &asked);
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
	double m_phase = 0, m_sub_phase = 0;
	double m_hz = 0, m_target_hz = 0;
	bool m_gate = false;
	float m_level = 0, m_velocity = 0;
	float m_env = 0;   /* the filter's */
	float m_low = 0, m_band = 0;
};

/*
 * The live follower: a generator the engine plays (engine.h), following
 * one deck. The deck plays a file, so what it is about to play can be read
 * before it is heard: a thread of its own reads the file a beat or two
 * ahead of the playhead, hears each beat, and composes each bar before it
 * comes; the callback plays the bar's notes on the deck's beat, read from
 * where the deck is heard. Turned off, or the deck stopped, the note
 * sounding is let go.
 */
class snurra_bass_follower : public snurra_generator {
public:
	/* What it follows, told a few times a second by the host's thread. */
	struct lead_t {
		QString source;          /* the file the deck plays; empty: none */
		int audio_track = -1;
		snurra_beat_grid grid;   /* its beats; beat 0 taken as a bar's first */
		int64_t at_us = 0;       /* `frame` is heard at `at_us` */
		int64_t frame = 0;       /* in the deck's frames, at `rate` */
		int rate = 48000;
		double tempo = 1;
		bool playing = false;
		int semitones = 0;       /* how far the deck is heard from the file's key */
		/* Its stems' file, if it has one: the chords are heard from the
		 * stem named "other", without drums, bass or voice; and how far
		 * its "bass" stem is up, so a bass turned down leaves room. */
		QString stems;
		float track_bass = 1;
	};
	snurra_bass_follower();
	~snurra_bass_follower() override;

	void follow(const lead_t &lead);
	void set_on(bool on);
	bool on() const { return m_on.load(std::memory_order_relaxed); }
	/* The line's parameters, taken from the next bar not yet begun; the
	 * sound's at once. */
	void set_params(const snurra_bass_params &asked);
	snurra_bass_params params() const;
	/* The beat heard now taken as a bar's first, where the grid's beat 0
	 * is not one (a DJ's "set downbeat"); kept until the deck followed
	 * plays another file. one() is how many beats the bars start after
	 * the grid's, 0 to 3 -- found by ear when a file is first followed
	 * (snurra_bass_downbeat), and pressed over that. */
	void set_one();
	int one() const { return m_one.load(std::memory_order_relaxed); }
	/* The bar playing now and its notes, for a view and for a test; -1
	 * none. */
	int64_t bar_now() const { return m_bar_now.load(std::memory_order_relaxed); }
	bool notes_of(int64_t bar, snurra_bass_bar &notes) const;

	void render_add(float *out, int frames, int rate, int64_t present_us) override;

private:
	void work();
	void publish(int64_t bar, const snurra_bass_bar &notes);
	bool step_of(int64_t bar, int step, snurra_bass_step &got) const;

	/* The host's side and the worker's. */
	mutable std::mutex m_lock;
	std::condition_variable m_wake;
	bool m_stop = false;
	lead_t m_lead;
	snurra_bass_params m_params;
	uint64_t m_params_version = 0;
	std::thread m_worker;

	/* The worker's own. */
	std::unique_ptr<snurra_source> m_reader;
	QString m_reader_of;
	int m_reader_track = -1, m_reader_rate = 0;
	std::unique_ptr<snurra_source> m_harmony;   /* the "other" stem, if any */
	QString m_harmony_of;
	std::map<int64_t, snurra_bass_beat> m_heard;
	int m_heard_one = 0;
	bool m_downbeat_sought = false;   /* for this file */
	snurra_bass_composer m_composer;
	int64_t m_composed_to = INT64_MIN;
	uint64_t m_composed_version = 0;

	/* Shared with the callback, lock-free: four bars of sixteenths, each
	 * packed in a word (pack()), and the bar each slot holds, -1 while it
	 * is being written; and the deck's beat clock. */
	std::array<std::atomic<int64_t>, 4> m_slot_bar{};
	std::array<std::array<std::atomic<uint32_t>, 16>, 4> m_slot_steps{};
	std::atomic<uint32_t> m_clock_version{ 0 };
	std::atomic<int64_t> m_clock_us{ 0 };
	std::atomic<double> m_clock_beat{ 0 };
	std::atomic<double> m_clock_rate{ 0 };   /* beats a microsecond; 0 stopped */
	std::atomic<int> m_semitones{ 0 };
	std::atomic<int> m_one{ 0 };
	std::atomic<bool> m_one_pressed{ false };   /* until another file */
	std::atomic<bool> m_on{ false };
	std::atomic<int64_t> m_bar_now{ -1 };
	/* The sound, read by the callback at once. */
	std::atomic<float> m_tone, m_bite, m_glide, m_sub, m_level;

	/* The callback's own. */
	snurra_bass_voice m_voice;
	int64_t m_last_step = INT64_MIN;
	double m_note_end = 0;   /* in sixteenths */
};

#endif
