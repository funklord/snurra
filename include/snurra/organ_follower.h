#ifndef SNURRA_ORGAN_FOLLOWER_H
#define SNURRA_ORGAN_FOLLOWER_H

#include <array>
#include <atomic>
#include <cstdint>
#include <map>

#include "snurra/chord_follower.h"
#include "snurra/follower.h"

/*
 * The organ follower (project.md sec 3g, the holder 2026-12-15: "Then we
 * want Organ Follower too"): a drawbar organ that listens to the deck
 * heard most and plays its chords with it -- held, as a gospel organ
 * under a song, or in house's off-beat stabs. Its own follower rather
 * than an instrument of the chord follower's, so organ and pad can play
 * together; its playing is the chord follower's composer
 * (snurra_chord_composer), its sound its own.
 *
 * The voice: each note nine sines at the drawbars' footages -- 16', 5
 * 1/3', 8', 4', 2 2/3', 2', 1 3/5', 1 1/3', 1' -- set by the organ
 * chosen; percussion (the third harmonic struck and dying, as a
 * tonewheel organ's), a key click, a rotary speaker (its horn's turning
 * as level, place in the stereo field and a little pitch, slow to fast),
 * and drive. Rendered by the audio callback; nothing here locks or
 * allocates.
 */

/* The organs, as drawbar settings and how a note sounds. */
enum snurra_organ_kind {
	SNURRA_ORGAN_GOSPEL,   /* 88 8800 000: full and round, with percussion */
	SNURRA_ORGAN_JAZZ,     /* 88 8000 000: the three lowest, percussion sharp */
	SNURRA_ORGAN_HOUSE,    /* the house stab: bright upper bars, each note dying a little */
	SNURRA_ORGAN_FULL,     /* every bar out */
	SNURRA_ORGANS
};

struct snurra_organ_params {
	/* The playing, as the chord follower's (chord_follower.h). */
	snurra_chord_params chords;
	/* The organ, one of snurra_organ_kind. */
	int organ = SNURRA_ORGAN_GOSPEL;
	/* The rotary speaker: 0 still; then slow, to 1 fast. */
	float rotor = 0.3f;
	float percussion = 0.5f;
	float click = 0.3f;
	float drive = 0.2f;
	float level = 0.5f;
};

class snurra_organ_voice {
public:
	void chord(const int *notes, int count, float velocity);
	void release();
	void render_add(float *out, int frames, int rate, const snurra_organ_params &sound);
	bool sounding() const;
	bool held() const;

private:
	static constexpr int VOICES = 8;
	static constexpr int BARS = 9;
	struct voice_t {
		int note = -1;
		bool gate = false;
		float level = 0, velocity = 0;
		std::array<double, BARS> phase{};
		float struck = 0;   /* percussion and the click, 1 at the key's fall */
		double age = 0;     /* seconds since struck */
	};
	std::array<voice_t, VOICES> m_voices{};
	double m_rotor = 0;
	float m_rotor_speed = 0;
	uint32_t m_noise = 777;
};

/*
 * The live organ follower: heard and composed as the chord follower is,
 * the "other" stem where there is one; its chords played by the organ.
 */
class snurra_organ_follower : public snurra_follower {
public:
	/* `seed`: what its composer draws from, so that two of them in one
	 * rack do not play the same line. */
	explicit snurra_organ_follower(uint32_t seed = 1);
	~snurra_organ_follower() override;
	void set_params(const snurra_organ_params &asked);
	snurra_organ_params params() const;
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
	snurra_organ_params m_params, m_asked;
	std::map<int64_t, heard_t> m_heard;
	float m_loudest = 0;
	snurra_chord_composer m_composer;
	std::atomic<int> m_organ{ 0 };
	std::atomic<float> m_rotor, m_percussion, m_click, m_drive, m_level;
	snurra_organ_voice m_voice;
	double m_chord_end = 0;
};

#endif
