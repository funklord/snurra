#ifndef SNURRA_VOICE_SYNTH_H
#define SNURRA_VOICE_SYNTH_H

#include <QString>

#include <array>
#include <cstdint>

#include "snurra/speech.h"

/*
 * A voice made here (project.md #voice-follower): a throat as Klatt's
 * formant synthesizer has one -- a source, the folds' pulses or a
 * machine's saw, and breath; through five resonances that move from sound
 * to sound as a mouth does; a hiss beside them for s and sh -- nothing
 * sampled, so it is a few settings whether it is a robot's, a giant's or a
 * woman's, and runs on a phone. In the audio callback: it neither locks
 * nor allocates.
 */
struct snurra_voice_kind {
	const char *word, *caption;
	float home;          /* the note it talks on and its tunes begin at, MIDI */
	float size;          /* its formants' places: 1 a man's, a child's 1.3 */
	float saw;           /* the source: 0 the folds' pulses, 1 a machine's saw */
	float open;          /* the share of each pulse the folds are open */
	float breath;        /* 0 to 1 */
	float tilt_hz;       /* above it the source falls off */
	float shake;         /* how unsteady, pulse to pulse: an old one's */
	float vibrato;       /* semitones either way, on a note held */
	float vibrato_hz;
	float frame_ms;      /* how often the mouth moves; 0, all the time */
	float ring_hz;       /* a ring modulator, 0 none */
	float crush_hz;      /* sample and hold, 0 none */
	int together;        /* voices on one note */
	float detune;        /* semitones between them */
	bool chord;          /* sings the chord, not the note alone */
	bool whispers;
	bool narrow;         /* through a telephone */
};
constexpr int SNURRA_VOICE_KINDS = 15;
const snurra_voice_kind &snurra_voice_kind_at(int kind);

struct snurra_voice_sound {
	int kind = 0;
	float robot = 0;     /* 0 as the kind is; 1 no life left in it: one pitch a note, the mouth in steps, a saw */
	float size = 0;      /* -1 larger, deeper in the throat; 1 smaller */
	float breath = 0;    /* more of it */
	float vibrato = 0.5f;/* of the kind's own, a half; 1 twice it */
	float bright = 0.5f;
	float glide = 0.2f;  /* from note to note: 0 at once, 1 a fifth of a second */
	float width = 0.4f;  /* its parts apart, left to right */
	float level = 0.6f;
};

/* One syllable to say. */
struct snurra_voice_note {
	snurra_syllable syllable;
	float note = 48;         /* MIDI */
	float up[2] = { 0, 0 };  /* parts sung with it, so many semitones over; 0 none */
	double seconds = 0.2;    /* from its vowel to its end */
	float velocity = 1;
	float talk = 0;          /* 0 the note held; 1 rising and falling as speech */
};

class snurra_voice_synth {
public:
	/* How long before its vowel a syllable begins, its consonants said at
	 * their own pace: what is put on a beat is the vowel. */
	static double lead_of(const snurra_syllable &syllable);

	/* Begins now; its vowel `lead` seconds from now, the consonants before
	 * it hurried where that is less than theirs. */
	void say(const snurra_voice_note &note, double lead);
	/* Its end moved to `seconds` from now, and what closes it in time for
	 * that: the next one is coming. */
	void hush();
	bool sounding() const { return m_sounding; }
	void render_add(float *out, int frames, int rate, const snurra_voice_sound &sound);

private:
	struct sound_t {
		float seconds = 0;
		float f1 = 500, f2 = 1500, f3 = 2500;
		float wide = 1;                       /* the resonances' widths */
		float voiced = 0, breath = 0, hiss = 0;
		float hiss_hz = 5000, hiss_wide = 2000;
		float ease_ms = 14;                   /* how soon the mouth is there */
		bool snap = false;                    /* a burst: loud at once */
	};
	struct resonance_t {
		float a = 1, b = 0, c = 0, y1 = 0, y2 = 0;
		void set(float hz, float wide, float rate);
		float run(float x) {
			const float y = a * x + b * y1 + c * y2;
			y2 = y1;
			y1 = y;
			return y;
		}
	};
	struct part_t {
		float offset = 0;      /* semitones over the note, as sung */
		float gain = 0, wanted = 0, pan = 0;
		double phase = 0;
		float jitter = 0, tilt = 0, shimmer = 1, even = 0.3f;
		std::array<resonance_t, 5> throat;
		resonance_t hiss;
		float held = 0, hold = 0;          /* the crusher's */
		float band[4] = {};                /* the telephone's */
	};
	static constexpr int SOUNDS = 48, PARTS = 9;
	void add(uint8_t phone, uint8_t before, uint8_t after, float pace, float vowel_s);
	float noise();

	std::array<sound_t, SOUNDS> m_sounds{};
	int m_count = 0, m_at = 0;
	float m_left = 0;
	sound_t m_now;                             /* where the mouth is */
	bool m_sounding = false;
	float m_velocity = 1, m_talk = 0;
	bool m_stressed = false, m_asks = false, m_ends = false;
	double m_since = 0, m_vowel_at = 0, m_lasts = 0.2;   /* seconds into the syllable */
	float m_note = 48, m_pitch = 48;           /* asked, and where it is */
	float m_up[2] = { 0, 0 };
	double m_vibrato = 0, m_ring = 0, m_frame = 0;
	float m_drift = 0;
	std::array<part_t, PARTS> m_parts{};
	uint32_t m_seed = 22222;
	int m_fresh = 0;                           /* the next control step's samples left */
};

#endif
