#ifndef SNURRA_VOICE_FOLLOWER_H
#define SNURRA_VOICE_FOLLOWER_H

#include <QString>

#include <array>
#include <atomic>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include "snurra/bass_follower.h"
#include "snurra/follower.h"
#include "snurra/speech.h"
#include "snurra/voice_person.h"
#include "snurra/voice_synth.h"

/*
 * The voice follower (project.md #voice-follower; the holder, 2026-12-19:
 * "We need a voice synth that talks/sings in time too. With many different
 * voices, robot to people"): what is typed, said or sung with the music a
 * deck plays, on its beat and to its chords.
 *
 *   speech.h               words -> syllables
 *   snurra_voice_composer  a line's syllables onto sixteenths, what is
 *                          leaned on onto the strong ones, and a tune of
 *                          the chords heard
 *   snurra_voice_synth     the syllables -> sound, in the audio callback
 *
 * A syllable is heard where its vowel begins, so that is what is on the
 * beat: its consonants are begun before it, as a singer begins them.
 */
struct snurra_voice_params {
	/* 0 talks; a third chants on one note; 1 sings a tune over an octave. */
	float sing = 0.6f;
	/* Syllables a bar, some three to fourteen; a line takes as many bars as
	 * that makes it. */
	float busy = 0.35f;
	/* -1 between the beats, 1 on them. */
	float push = 0.3f;
	/* Bars of rest after each line: 0 none, under 1 up to eight; 1, nothing
	 * is said but when asked (say()). */
	float space = 0.25f;
	/* Short, or each held to the next. */
	float length = 0.8f;
	/* 0: a new rhythm and tune each time a line comes round; 1: its own. */
	float memory = 0.9f;
	/* 0 one voice; from a third on a second sings the chord over it, from
	 * two thirds a third. */
	float parts = 0;
	/* Semitones over the voice's own place. */
	int pitch = 0;
	snurra_voice_sound sound;
	/* A person's voice (voice_person.h) in place of sound's, by its word;
	 * empty, none. */
	QByteArray person;
};

struct snurra_voice_step {
	bool on = false;
	int table = 0, syllable = 0;   /* which text's, and which of it */
	int note = 48;
	float steps = 1;               /* to its end, in sixteenths */
	int up[2] = { 0, 0 };          /* semitones over, 0 or 3 to 12 */
	bool strong = false;
};
using snurra_voice_bar = std::array<snurra_voice_step, 16>;
uint32_t snurra_voice_pack(const snurra_voice_step &step);
snurra_voice_step snurra_voice_unpack(uint32_t word);

class snurra_voice_composer {
public:
	explicit snurra_voice_composer(uint32_t seed = 1) : m_seed(seed) {}
	void set_lines(std::vector<std::vector<snurra_syllable>> lines) { m_lines = std::move(lines); }
	const std::vector<std::vector<snurra_syllable>> &lines() const { return m_lines; }
	/* A line's syllables' sixteenths, from its first bar's; and how many
	 * bars it takes. `variant` another way of the same. */
	std::vector<int> rhythm(size_t line, const snurra_voice_params &asked, double sixteenth_s, uint32_t variant, int &bars) const;
	/* Bar `bar`, counted from where the first line begins, over the beats
	 * heard; nothing before 0. `once`: the line `from` alone, once. */
	snurra_voice_bar compose(int64_t bar, const snurra_bass_beat beats[4], int key, const snurra_voice_params &asked, double sixteenth_s, int once = -1) const;

private:
	std::vector<std::vector<snurra_syllable>> m_lines;
	uint32_t m_seed;
};

class snurra_voice_follower : public snurra_follower {
public:
	explicit snurra_voice_follower(uint32_t seed = 1);
	~snurra_voice_follower() override;

	void set_params(const snurra_voice_params &asked);
	/* As typed (snurra_speech_lines). */
	void set_text(const QString &text);
	/* From the next bar: the first line again, or with space at 1 the next
	 * line, once. */
	void say();
	/* A bar as composed, for a test. */
	bool bar_of(int64_t bar, snurra_voice_bar &steps) const;
	snurra_syllable syllable_of(const snurra_voice_step &step) const { return m_tables[size_t(step.table)][size_t(step.syllable)]; }
	/* A person's voice asked: whether what it says is still being made,
	 * and why it could not be, where it could not. */
	bool person_making() const { return m_person_state.load(std::memory_order_relaxed) == 1; }
	QString person_failed() const;

protected:
	void take_asked() override;
	void forget() override { m_heard.clear(); }
	void hear(int64_t index, const float *mix, int64_t frames, const float *stem, int64_t stem_frames, int rate) override;
	bool heard(int64_t index) const override { return m_heard.count(index) > 0; }
	void forget_before(int64_t index) override { m_heard.erase(m_heard.begin(), m_heard.lower_bound(index)); }
	std::array<uint32_t, 16> compose(int64_t bar, const lead_t &lead) override;
	void fill_in(int64_t bar, const lead_t &lead, const snurra_fill &fill, const std::array<uint32_t, 16> *next, std::array<uint32_t, 16> &words) override;
	void land(int64_t, const lead_t &, std::array<uint32_t, 16> &) override {}
	void arrange(snurra_playing, std::array<uint32_t, 16> &) override {}
	void begin_step(int64_t step, uint32_t word, int rate, int transpose) override;
	double act(double at, int rate) override;
	void let_go() override;
	void sound(float *out, int frames, int rate) override;

private:
	bool next_after(int64_t step, int64_t within, int64_t &found, snurra_voice_step &is) const;
	double begins(int64_t step, const snurra_voice_step &is, double sixteenth) const;
	void begin_one(int64_t step, const snurra_voice_step &is, double lead_s, double sixteenth);
	/* The worker's: a take of the text in the voice asked, made where
	 * there is none, and taken up once made. */
	void want_take();
	void want_take_now();
	const snurra_person_take *take_of(const snurra_voice_step &is) const;

	/* The host's, under lock(), and the worker's copies. */
	snurra_voice_params m_params, m_asked;
	QString m_text, m_text_asked, m_text_made;
	bool m_made = false;
	int64_t m_from = 0, m_from_before = 0, m_from_asked = 0, m_before_asked = 0;
	int m_once = -1, m_once_asked = -1;
	/* The worker's. */
	std::map<int64_t, snurra_bass_beat> m_heard;
	snurra_voice_composer m_composer;
	/* The texts' syllables, the last eight texts': a word says which, so
	 * one still playing keeps its own while the next is written. */
	static constexpr int TABLES = 8;
	std::array<std::array<snurra_syllable, 256>, TABLES> m_tables{};
	int m_table = 0;
	/* The sound, read by the callback at once. */
	std::atomic<int> m_kind{ 0 };
	std::array<std::atomic<float>, 8> m_sound{};
	std::atomic<float> m_talk{ 0 };
	/* A person's voice: the takes of the tables; a take replaced is kept
	 * some seconds, for the callback may be saying it. One is made at a
	 * time, by a thread of its own. */
	std::array<std::atomic<const snurra_person_take *>, TABLES> m_takes{};
	std::array<std::unique_ptr<snurra_person_take>, TABLES> m_owned;
	std::array<QByteArray, TABLES> m_take_voice;
	std::vector<std::pair<int64_t, std::unique_ptr<snurra_person_take>>> m_old;
	std::thread m_making;
	std::atomic<bool> m_making_stop{ false }, m_making_done{ false };
	int m_making_table = -1;
	QByteArray m_making_voice;
	std::atomic<int> m_person_state{ 0 };              /* 0 none or ready, 1 making, 2 failed */
	/* Over the takes owned and why one failed; never the callback's. */
	mutable std::mutex m_take_lock;
	QString m_why;
	std::atomic<bool> m_person_on{ false };
	/* The callback's. */
	snurra_person_player m_person;
	snurra_voice_synth m_voice;
	int64_t m_said = INT64_MIN;   /* the last sixteenth begun */
	int m_transpose = 0;
};

#endif
