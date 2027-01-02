#ifndef SNURRA_VOICE_PERSON_H
#define SNURRA_VOICE_PERSON_H

#include <QByteArray>
#include <QString>

#include <array>
#include <atomic>
#include <cstdint>
#include <vector>

#include "snurra/speech.h"

/*
 * A person's voice (project.md #voice-person): what the voice follower says
 * spoken by a trained network -- Piper, where it is installed, as Demucs and
 * Whisper are taken where they are -- in place of the formant voice. The
 * holder, 2026-12-20: "Yes. we need better speech synths."
 *
 * Piper is given our own syllables as its sounds, a line at a time, so it
 * says what the composer has placed, and tells how many of its samples each
 * sound took: so where each syllable's vowel begins is known, and that is
 * put on the sixteenth, as the formant voice's is.
 */
struct snurra_person_voice {
	QByteArray word;      /* "piper:en_US-ryan-high", ":12" after it for a speaker */
	QString caption;      /* "Ryan (US)" */
	QString model;        /* the .onnx */
	int speaker = -1;     /* of a model of many; -1 its only one */
};

/* What is installed: Piper's English voices in $SNURRA_PIPER_VOICES
 * (directories between colons) where it is set, else ~/.local/share/piper/voices
 * and /usr/share/piper-voices; where Piper itself is found. Looked for once. */
const std::vector<snurra_person_voice> &snurra_person_voices();
/* The voice by its word; null where it is not installed. */
const snurra_person_voice *snurra_person_voice_named(const QByteArray &word);
/* Piper's interpreter: $SNURRA_PIPER_PYTHON, ~/.local/share/piper/bin/python3,
 * or the one `piper` on PATH is run by; empty, none. */
QString snurra_person_python();

/* A syllable's sounds as Piper's (IPA, as espeak writes English), its vowel
 * marked stressed; `vowel` is which of them it is. */
std::vector<QString> snurra_person_phones(const snurra_syllable &syllable, int &vowel);

/* A text said: one run of audio, and where each syllable is in it -- its
 * first sample, its vowel's first, its end -- in the order of the lines'. */
struct snurra_person_take {
	int rate = 0;
	std::vector<float> audio;
	struct place_t {
		int64_t start = -1, vowel = -1, end = -1;
	};
	std::vector<place_t> places;
	bool has(size_t syllable) const { return syllable < places.size() && places[syllable].vowel >= 0; }
	/* Where the folds close, a sample each period, where it is voiced
	 * (snurra_person_mark): what a period is moved by, to sing it on a
	 * note or hold it longer. And the voice's own pitch, its median. */
	std::vector<int32_t> marks;
	float own_hz = 0;
};

/* The take's periods found: its pitch heard frame by frame (autocorrelation,
 * 60 to 400 Hz), and a mark on each period's peak through what is voiced. */
void snurra_person_mark(snurra_person_take &take);

/* Said by Piper; blocking, some seconds the first time a voice is loaded.
 * False with `why` where it could not be. `stop` asked ends it early. */
bool snurra_person_say(const snurra_person_voice &voice, const std::vector<std::vector<snurra_syllable>> &lines, snurra_person_take &take,
                       QString &why, const std::atomic<bool> *stop = nullptr);

/* The sound's knobs over a person's voice, as snurra_voice_sound's and
 * with its defaults: as it was said. */
struct snurra_person_sound {
	float robot = 0;     /* 1: one pitch a note and the mouth in steps of 22 ms */
	float size = 0;      /* -1 larger, deeper in the throat; 1 smaller: the pitch stays */
	float breath = 0;    /* its own periods laid at random among the voice's */
	float bright = 0.5f;
	float glide = 0;     /* from note to note: 0 at once, 1 a fifth of a second */
	float width = 0;     /* its parts apart, left to right */
	float level = 0.6f;
};

/*
 * A take's syllables played, in the audio callback: one begun puts its
 * vowel `lead` seconds on, and ends where it is told to, faded; the one
 * before it fades as it begins. Sung, what is voiced is a period at a time
 * (PSOLA: each a grain two of its periods wide, laid down as often as the
 * note asks) on the note, in the octave nearest the voice's own; held
 * longer than it was said, its vowel's periods are laid down again. It
 * neither locks nor allocates.
 */
class snurra_person_player {
public:
	/* `note` MIDI, or under 0 its own pitch; `vibrato` semitones either
	 * way on a note held; `up` parts sung with it so many semitones over,
	 * 0 none -- of the same periods, as a singer's double. */
	void say(const snurra_person_take *take, size_t syllable, double lead, double seconds, float velocity, float note = -1, float vibrato = 0,
	         const float *up = nullptr);
	void hush();
	bool sounding() const;
	void render_add(float *out, int frames, int rate, const snurra_person_sound &sound);

private:
	struct grain_t {
		double centre = 0, off = 0;   /* its mark, and how far from it now */
		float half = 0, gain = 0;     /* a period, in the take's samples; the larger the throat, the slower it is read */
		bool on = false;
	};
	static constexpr int GRAINS = 12;
	struct one_t {
		const snurra_person_take *take = nullptr;
		double at = 0;        /* in the take's samples; under the start, silence */
		int64_t start = 0, end = 0, vowel = 0;
		double gone = 0;      /* fading out: of 1, how far */
		float gain = 0;
		bool fading = false;
		float hz = 0;         /* sung at; 0 its own */
		float vibrato = 0;
		double slower = 1;    /* from its vowel on: of a sample, how far on each */
		double since = 0;     /* seconds from its vowel */
		float periods = 0;    /* how far it is said in periods, 0 to 1 */
		/* The note and the parts over it: each its own grains. */
		static constexpr int PARTS = 3;
		std::array<float, PARTS> over{};                  /* as a ratio; 0 not sung */
		std::array<double, PARTS> till{};                 /* the next grain, in the take's samples */
		std::array<std::array<grain_t, GRAINS>, PARTS> grains{};
		/* The breath's, half as wide, and when its next is due. */
		std::array<grain_t, GRAINS> wind{};
		double wind_till = 0;
		/* The mouth held, for a robot: the mark taken from, how long yet. */
		double held_mark = -1, held_period = 0, held_for = 0;
		std::array<float, 2> low{};                       /* under the brightness' corner, left and right */
	};
	static constexpr int AT_ONCE = 4;
	std::array<one_t, AT_ONCE> m_ones{};
	int m_next = 0;
	double m_hz = 0;      /* the note sung now, on its way to the next; 0 none yet */
	uint32_t m_random = 0x9e3779b9u;
};

#endif
