#ifndef SNURRA_DRUM_FOLLOWER_H
#define SNURRA_DRUM_FOLLOWER_H

#include <array>
#include <atomic>
#include <cstdint>
#include <map>
#include <random>
#include <vector>

#include "snurra/follower.h"

struct snurra_sample;

/*
 * The drum follower (project.md sec 3g, the holder 2026-12-14: "we also
 * want a drum follower", the next generator after the bass follower): a
 * drum kit that listens to the music a deck plays, beat by beat, and
 * plays a pattern with it in its tempo.
 *
 * As the bass follower's, its parameters say what the drums are to do,
 * not which hits: how far they take the track's own groove, how busy and
 * how broken they are, how they swing, whether they double the track's
 * drums or answer where they are quiet, the ghost notes and the fills,
 * and how much of a pattern is kept.
 *
 * Three parts, each testable alone:
 *   snurra_drum_hear      one beat of audio -> where its drums hit
 *   snurra_drum_composer  four beats heard -> a bar of hits
 *   snurra_drum_voice     the hits -> sound, in the audio callback
 */

/* The kit's parts the follower composes for. */
enum snurra_drum_part { SNURRA_DRUM_KICK, SNURRA_DRUM_SNARE, SNURRA_DRUM_HAT, SNURRA_DRUM_PARTS };

/* What the drums do on one beat, as heard: each part's band's level on
 * each sixteenth (the root of its power), the low below some 150 Hz for
 * the kick, 1.5 to 5 kHz for the snare, above 7 kHz for the hats. Levels,
 * not judgements: the composer weighs them against the bar's own. */
struct snurra_drum_beat {
	std::array<std::array<float, 4>, SNURRA_DRUM_PARTS> band{};
	std::array<std::array<float, 32>, SNURRA_DRUM_PARTS> fine{};   /* the same, a 32nd of the beat each, for a view */
	bool heard = false;
};

snurra_drum_beat snurra_drum_hear(const float *stereo, int64_t frames, int rate);

/* One sixteenth: each part's velocity, 0 for none; `roll` the hat
 * struck that many times evenly through the sixteenth (2 a pair of 32nds,
 * 3 a triplet), 0 or 1 once. */
struct snurra_drum_step {
	std::array<float, SNURRA_DRUM_PARTS> velocity{};
	int roll = 0;
	bool any() const { return velocity[0] > 0 || velocity[1] > 0 || velocity[2] > 0; }
};
using snurra_drum_bar = std::array<snurra_drum_step, 16>;

struct snurra_drum_params {
	/* 0: the follower's own groove; 1: the track's own drums' pattern,
	 * where it hits, doubled. */
	float follow = 0.6f;
	/* Hits a bar: 0 a kick and a snare; 1 every sixteenth's hat, a busy
	 * kick and snare. */
	float density = 0.4f;
	/* 0: four on the floor, a kick each beat; 1: a broken beat, its kicks
	 * off the beat. */
	float broken = 0.0f;
	/* The off sixteenths pushed late, 0 straight to 1 a triplet's shuffle. */
	float swing = 0.0f;
	/* 0: over the track's drums; 1: only where its part is quiet, an
	 * answer. */
	float space = 0.0f;
	/* Quiet snare hits between the main ones. */
	float ghost = 0.2f;
	/* A fill on the last beats of a phrase: 0 none, 1 the whole last bar's
	 * second half. */
	float fill = 0.3f;
	/* 0: a new pattern each phrase and bars varied; 1: one kept. */
	float memory = 0.8f;
	/* Bars in a phrase: 1, 2 or 4; a fill ends each. */
	int phrase = 4;
	/* The sound: the drums' pitch (0.5 an octave down to 2 one up, 1 as
	 * made), the clap's share of the snare, each part's level, and the
	 * whole's. */
	float tone = 1.0f;
	float clap = 0.3f;
	float kick = 0.9f;
	float snare = 0.7f;
	float hat = 0.5f;
	float level = 0.7f;
	/* The kit, one of snurra_drum_kit. */
	int kit = 0;
	/* The pattern, one of snurra_drum_pattern: which family of grooves
	 * the knobs above shape (project.md #follower-patterns). */
	int pattern = 0;
	/* A bar of the person's own (drum_steps.h, project.md #drum-steps),
	 * played as written in place of a composed one while `written`:
	 * every bar from the next not yet begun, in time with what it
	 * follows, swung as asked; a phrase's fill over it as `fill` says. */
	bool written = false;
	snurra_drum_bar steps{};
};

/* The drums' patterns (the holder 2026-12-23: "more types of
 * patterns"): each a rule for where each part leans on each sixteenth,
 * its steps sure, likely, possible or rare; busy takes in the less sure
 * as it is turned up, follow and space weigh the track's drums against
 * it as before, broken pulls its kicks toward the broken beat's. The
 * first is the follower's own, as it was before there were others. */
enum snurra_drum_pattern {
	SNURRA_DRUM_OWN,         /* four on the floor, broken by `broken` */
	SNURRA_DRUM_HOUSE,       /* a kick each beat, the clap on two and four, the hats between */
	SNURRA_DRUM_BREAKBEAT,   /* the amen's: kicks on one, its and, three's and; snares on two, four and between */
	SNURRA_DRUM_GARAGE,      /* two-step: the kick on one and three's and, skipping two and four */
	SNURRA_DRUM_HALF_TIME,   /* the snare on three alone, the bar felt at half its speed */
	SNURRA_DRUM_TRAP,        /* half time, sixteenth hats and their rolls, the kick's 808 skips */
	SNURRA_DRUM_CLAVE,       /* son clave 3-2 on the snare's rim, the bombo on one and three */
	SNURRA_DRUM_DEMBOW,      /* reggaeton: a kick each beat, the snare on each beat's last sixteenth and the next's and */
	SNURRA_DRUM_DNB,         /* drum'n'bass two-step: kicks on one and three's and, snares on two and four */
	SNURRA_DRUM_ROCK,        /* the backbeat: kicks on one and three, snares on two and four, eighth hats */
	SNURRA_DRUM_PATTERNS
};
/* How a pattern leans to `part` on `step`: 1 sure, 0.7 likely, 0.4
 * possible, 0.15 rare, 0.03 hardly; 0 for the follower's own, which has
 * its rule rather than a line. */
float snurra_drum_leaning(int pattern, int part, int step);

/* The drums' kits (the holder 2026-12-15: "what is lacking is a variety
 * in ... the drums"). Each makes the three parts its own way; a sound of
 * one's own given a part plays in every kit. */
enum snurra_drum_kit {
	SNURRA_DRUM_KIT_ELECTRO,   /* the drum pads' own sounds, plain electronic: the first one */
	SNURRA_DRUM_KIT_808,       /* a long booming kick, a clap, metal hats */
	SNURRA_DRUM_KIT_909,       /* a punchy kick with a click, a bright snare and hat */
	SNURRA_DRUM_KIT_BOOM_BAP,  /* dusty: a short thumping kick, a dark fat snare, soft hats */
	SNURRA_DRUM_KITS
};


class snurra_drum_composer {
public:
	explicit snurra_drum_composer(uint32_t seed = 1) : m_random(seed) {}
	/* A bar of hits for four beats heard; `bar` its number, which says
	 * where in a phrase it falls. The pattern kept (memory) is its own:
	 * bars composed in turn carry it on. */
	snurra_drum_bar compose(const snurra_drum_beat beats[4], const snurra_drum_params &asked, int64_t bar = 0);

private:
	/* What a pattern keeps: a leaning for each part on each step, the
	 * choice among steps of like weight; renewed or kept by memory. */
	using lean_t = std::array<std::array<float, 16>, SNURRA_DRUM_PARTS>;
	void renew(lean_t &lean, float share);
	std::array<lean_t, 4> m_leans{};
	std::array<bool, 4> m_made{};
	std::mt19937 m_random;
};

/*
 * The voice: a kick, a snare with a clap layered on it, and a closed hat,
 * each one hit at a time, made as the drum pads' own (fx.h) -- or, where
 * a hit is given one, a sound of one's own played through at the tone, as
 * a pad plays the file chosen for it. Rendered into the mix by the audio
 * callback; nothing here locks or allocates.
 */
class snurra_drum_voice {
public:
	void hit(snurra_drum_part part, float velocity, const snurra_sample *sample = nullptr);
	/* Added into `out`, stereo, interleaved. */
	void render_add(float *out, int frames, int rate, const snurra_drum_params &sound);
	bool sounding() const;

private:
	float white();
	struct part_t {
		double at = -1;   /* seconds since hit; -1 silent */
		float velocity = 0;
		float phase = 0, phase2 = 0, state = 0, state2 = 0;
		std::array<float, 6> metal{};   /* the 808 hat's six squares */
		const snurra_sample *sample = nullptr;
		double sample_at = 0;   /* in the sample's frames */
	};
	float pads_hit(int part, part_t &one, double t, float pitch, float clap, float bright, float above, int rate);
	float kit_hit(int kit, int part, part_t &one, double t, float pitch, float clap, int rate);
	std::array<part_t, SNURRA_DRUM_PARTS> m_parts{};
	uint32_t m_noise = 22222;
};

/*
 * The live drum follower: a follower (follower.h) whose beats are heard
 * for where their drums hit -- from the stem named "drums" where the
 * track has stems, so the rest of the track is not taken for drums -- and
 * whose bars are hits, played by the voice, the off sixteenths swung. The
 * track's drums count as far as their stem is up: turned down, the
 * follower hears them quiet, and `space` fills where they were.
 */
class snurra_drum_follower : public snurra_follower {
public:
	/* `seed`: what its composer draws from, so that two of them in one
	 * rack do not play the same line. */
	explicit snurra_drum_follower(uint32_t seed = 1);
	~snurra_drum_follower() override;

	/* The pattern's parameters, taken from the next bar not yet begun;
	 * the sound's and the swing at once. */
	void set_params(const snurra_drum_params &asked);
	snurra_drum_params params() const;
	/* A bar's hits, for a view and for a test; false where it is not
	 * (yet, or any more) held. */
	bool hits_of(int64_t bar, snurra_drum_bar &hits) const;
	std::vector<QString> rows() const override;
	void row(int at, int64_t bar, row_t &shown) const override;
	/* A part's sound of one's own (the drum pads', drum_sounds.h), or
	 * none for the one made: heard from its next hit. One thread's alone;
	 * a sound replaced is kept until the follower goes, since the callback
	 * may be in it. */
	void set_sample(snurra_drum_part part, const std::shared_ptr<const snurra_sample> &sample);
	const snurra_sample *sample(snurra_drum_part part) const { return m_samples[size_t(part)].load(std::memory_order_relaxed); }

	/* A part struck by a hand now, in the kit, over what it plays: heard
	 * with the callback's next piece. */
	void strike(snurra_drum_part part, float velocity);

protected:
	void take_asked() override;
	void forget() override;
	void hear(int64_t index, const float *mix, int64_t frames, const float *stem, int64_t stem_frames, int rate) override;
	bool heard(int64_t index) const override { return m_heard.count(index) > 0; }
	void forget_before(int64_t index) override { m_heard.erase(m_heard.begin(), m_heard.lower_bound(index)); }
	std::array<uint32_t, 16> compose(int64_t bar, const lead_t &lead) override;
	void fill_in(int64_t bar, const lead_t &lead, const snurra_fill &fill, const std::array<uint32_t, 16> *next, std::array<uint32_t, 16> &words) override;
	void land(int64_t bar, const lead_t &lead, std::array<uint32_t, 16> &words) override;
	void arrange(snurra_playing playing, std::array<uint32_t, 16> &words) override;
	void begin_step(int64_t step, uint32_t word, int rate, int transpose) override;
	double act(double at, int rate) override;
	void let_go() override {
		m_pending = 0;
		m_roll_left = 0;
	}
	void sound(float *out, int frames, int rate) override;

private:
	/* The host's side, under lock(), and the worker's copy. */
	snurra_drum_params m_params, m_asked;
	/* The worker's own. */
	std::map<int64_t, snurra_drum_beat> m_heard;
	snurra_drum_composer m_composer;
	/* What it listened to, beat by beat, for the view; under lock(). */
	std::map<int64_t, std::array<std::array<float, 32>, SNURRA_DRUM_PARTS>> m_seen;
	std::array<float, SNURRA_DRUM_PARTS> m_seen_most{};
	/* The sound and the swing, read by the callback at once. */
	std::atomic<float> m_tone, m_clap, m_kick, m_snare, m_hat, m_level, m_swing;
	std::atomic<int> m_kit{0};
	/* The callback's own: a swung step's hits, due at `m_due`. */
	snurra_drum_voice m_voice;
	void hit_all(uint32_t word);
	std::array<std::atomic<const snurra_sample *>, SNURRA_DRUM_PARTS> m_samples{};
	std::vector<std::shared_ptr<const snurra_sample>> m_samples_kept;
	std::array<std::atomic<float>, SNURRA_DRUM_PARTS> m_struck{};   /* a hand's, how hard; 0 none */
	uint32_t m_pending = 0;
	double m_due = 0;
	/* A roll's hats still to strike: how many, the next one's time and
	 * the time between them, in sixteenths, and how hard. */
	int m_roll_left = 0;
	double m_roll_due = 0, m_roll_every = 0;
	float m_roll_velocity = 0;
};

#endif
