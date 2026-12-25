#ifndef SNURRA_SOUND_FX_H
#define SNURRA_SOUND_FX_H

#include <QString>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

#include "snurra/engine.h"

struct snurra_sample;

/*
 * Sound effects played by hand over the mix, a kit for each kind of music
 * (project.md #sound-fx; the holder, 2026-12-18: "Those sirens are so
 * common, ubiquitous and very useful for anyone who'd be DJing dub that it
 * would completely mind-blowing for them to have them built in to
 * DJ-equipment, Maybe make it one of several categories of sound-FX for
 * different genres of music, like the horns for 90s-2000s trance and hard
 * house"; "Many of these can be synthesized instead of holding samples.
 * Then we can have parameters and save space").
 *
 * After a dub siren and sampler, Oficina de Sonido's La Golden Acapulco: a
 * main button and four pads, the main one a sound with its pitch, rate and
 * depth, the four one each; every one made here, nothing sampled, each
 * with its own few parameters; an echo over them all, timed to the beat of
 * what plays. A kit is three things to play and their settings; three
 * kits, as the device's three banks.
 */
enum snurra_sound_kind {
	SNURRA_SOUND_SIREN,    /* a tone whose pitch a wave moves: dub's siren */
	SNURRA_SOUND_AIRHORN,  /* a brassy cluster in blasts: dub's and jungle's horn */
	SNURRA_SOUND_GUNSHOT,  /* a burst of noise and a thump: the "bo" */
	SNURRA_SOUND_LASER,    /* a tone falling fast: the zap */
	SNURRA_SOUND_HOOVER,   /* detuned saws bending: hardcore's and trance's hoover */
	SNURRA_SOUND_HORN,     /* a bright detuned chord in stabs: hard house's horn */
	SNURRA_SOUND_RISER,    /* noise and a tone rising over bars */
	SNURRA_SOUND_FALL,     /* noise falling onto a boom: the downlifter */
	SNURRA_SOUND_KINDS
};

/* A sound's own few settings, each 0 to 1; what each means is the kind's
 * (snurra_sound_params_named). */
constexpr int SNURRA_SOUND_PARAMS = 6;
struct snurra_sound {
	snurra_sound_kind kind = SNURRA_SOUND_SIREN;
	std::array<float, SNURRA_SOUND_PARAMS> param{};
	/* Held: sounding while pressed; latched: a press on, the next off; once:
	 * a press plays it through. */
	enum trigger_t { HOLD, LATCH, ONCE } trigger = HOLD;
	/* A file's sound in place of a made one (the sampler, project.md
	 * #sampler): its kind and settings unused. Its trigger read for a
	 * file: held, gated -- sounding while pressed, to its end at most;
	 * latched, looped -- round until pressed again; once, played through.
	 * `sample` must outlive every press of it (snurra_sound_fx::keep). */
	const snurra_sample *sample = nullptr;
	/* Its own level, 0 to 1; the sounds' level (set_level) is the made
	 * sounds' alone. */
	float level = 1;
	/* Its beat, in seconds, where it has one; 0 none. With `sync`, played
	 * faster or slower to the beat of what plays -- by whole octaves of
	 * tempo nearest, so a half-time loop is not played double fast -- and
	 * from its first beat, `first` seconds in. */
	double beat = 0;
	double first = 0;
	bool sync = false;
	/* Synced, its key kept (project.md #sampler): its tempo moved by the
	 * decks' key lock (stretch.h, WSOLA) rather than by its speed, so a
	 * loop of 120 over 126 a minute is in its own key still. */
	bool key_lock = false;
};
/* A kind's name and its settings' names, for a panel; and its usual. */
QString snurra_sound_name(snurra_sound_kind kind);
int snurra_sound_param_count(snurra_sound_kind kind);
QString snurra_sound_param_name(snurra_sound_kind kind, int index);
snurra_sound snurra_sound_usual(snurra_sound_kind kind);

/* Five sounds to play, the first the big one. */
constexpr int SNURRA_SOUND_PADS = 5;
struct snurra_sound_kit {
	QString name;
	std::array<snurra_sound, SNURRA_SOUND_PADS> pads;
};
/* The kits made here: dub, trance and hard house, jungle. */
constexpr int SNURRA_SOUND_KITS = 3;
/* Every kit's pads, played from one page (the holder, 2026-12-18: "put
 * them all on one page. Just categorized in groups"): kit K's pad P is
 * K * SNURRA_SOUND_PADS + P. */
constexpr int SNURRA_SOUND_ALL = SNURRA_SOUND_KITS * SNURRA_SOUND_PADS;
snurra_sound_kit snurra_sound_kit_usual(int kit);
/* The sampler's slots, a file each (project.md #sampler), pressed as the
 * pads are: slot S is SNURRA_SOUND_ALL + S. */
constexpr int SNURRA_SAMPLER_SLOTS = 64;
constexpr int SNURRA_SOUND_PRESSABLE = SNURRA_SOUND_ALL + SNURRA_SAMPLER_SLOTS;

class snurra_sound_fx : public snurra_generator {
public:
	snurra_sound_fx();
	~snurra_sound_fx() override;

	/* As many as sound at once: a press beyond them ends the oldest. The
	 * sampler's files have as many of their own, so a siren never ends a
	 * loop. */
	static constexpr int VOICES = 16;
	static constexpr int SAMPLE_VOICES = 16;

	/* From the GUI thread, never waited on. A press of `pad` playing
	 * `sound`, each press a sound of its own, so a pad pressed again
	 * before its sound ends plays over it; its release, which ends what
	 * it holds. */
	void press(int pad, const snurra_sound &sound);
	void release(int pad);
	/* A file's sound held until this maker goes, so that a press of it
	 * may still be sounding when its slot takes another. The GUI
	 * thread's. */
	void keep(const std::shared_ptr<const snurra_sample> &sample);
	/* Whether anything of `pad` sounds now, or waits for its beat. */
	bool sounding(int pad) const;
	void set_level(float level) { m_level.store(level, std::memory_order_relaxed); }
	/* The echo: how long, in beats of what plays (a beat a half second
	 * where none is told); how much comes back; how much of it is heard. */
	void set_echo(float beats, float feedback, float mix);
	/* What plays: a beat heard at `at_us` on the shared clock, and its
	 * length. `at_us` 0: no beats known, and nothing waits for one. */
	void set_beat(int64_t at_us, double seconds) {
		m_beat_at.store(at_us, std::memory_order_relaxed);
		m_beat.store(seconds > 0 ? seconds : 0.5, std::memory_order_relaxed);
	}
	/* Presses wait for the next of every `beats` beats (a quarter, a
	 * half, 1, 2, 4); 0, the default, plays them at once. A press a
	 * moment late, within 25 ms, still plays at once. */
	void set_quantize(float beats) { m_quantize.store(std::max(0.0f, beats), std::memory_order_relaxed); }
	float quantize() const { return m_quantize.load(std::memory_order_relaxed); }

	void render_add(float *out, int frames, int rate, int64_t present_us) override;

private:
	struct event_t {
		int pad = 0;
		bool down = false;
		float quantize = 0;
		snurra_sound sound;
	};
	struct voice_t;
	/* The sample voices' key lock (snurra_sound::key_lock): a stretch
	 * each, made at the first press that asks for one, on the pressing
	 * thread, never in the callback; kept until the maker goes. */
	struct locks_t;
	std::unique_ptr<locks_t> m_locks_owned;
	std::atomic<locks_t *> m_locks{ nullptr };
	bool pull_locked(int voice, float *frame);
	static constexpr int EVENTS = 64;
	std::array<event_t, EVENTS> m_events;
	std::atomic<uint32_t> m_written{ 0 }, m_read{ 0 };
	std::array<std::atomic<bool>, SNURRA_SOUND_PRESSABLE> m_sounding{};
	std::vector<std::shared_ptr<const snurra_sample>> m_kept;   /* the GUI thread's */
	std::atomic<float> m_level{ 0.7f };
	std::atomic<float> m_echo_beats{ 0.75f }, m_echo_feedback{ 0.45f }, m_echo_mix{ 0.35f };
	std::atomic<double> m_beat{ 0.5 };
	std::atomic<int64_t> m_beat_at{ 0 };
	std::atomic<float> m_quantize{ 0 };
	/* The callback's own. */
	voice_t *m_voices = nullptr;
	std::vector<float> m_echo;   /* stereo, two seconds at the rate first played */
	size_t m_echo_at = 0;
	int m_rate = 0;
	float m_echo_low[2] = {};
	float m_echo_time = 0;   /* in frames, eased toward what is asked */
	uint32_t m_noise = 22222;
	float m_gain = 1;
};

#endif
