#ifndef SNURRA_FOLLOWER_H
#define SNURRA_FOLLOWER_H

#include <QString>
#include <QStringList>

#include <array>
#include <map>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <limits>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include "snurra/beat_map.h"
#include "snurra/beats.h"
#include "snurra/engine.h"

enum snurra_playing : int;
struct snurra_fill;
struct snurra_place;
struct snurra_structure;

class snurra_source;
class snurra_tile;

/* A deck at this level or under is not heard, and not followed: 60 dB
 * down. The crossfader all the way over leaves the other side some 1e-7,
 * not 0, and it was followed where the one heard had no beats known. */
constexpr float SNURRA_FOLLOW_LEAST = 1e-3f;

/*
 * What a generator that follows a deck shares (project.md sec 3g): the
 * bass follower and the drum follower each hear, compose and play their
 * own way, on one way of following.
 *
 * The deck plays a file, so what it is about to play can be read before
 * it is heard: a thread of the follower's own reads the file a bar ahead
 * of the playhead, beat by beat, from a stem where the track has stems
 * and the follower names one, and has each beat heard; then has each bar
 * composed before it comes, into sixteen words. The callback plays the
 * bar's sixteenths on the deck's beat, read from where the deck is heard,
 * from sixteen bars held lock-free (a word a sixteenth, the bar's number
 * written last). Wherever the deck goes -- back, on, round a loop -- the
 * bar there is the one wanted next, and what would be sounding there is
 * taken up. Once a file, the bar's first beat is found by ear
 * (snurra_bass_downbeat), and "one" pressed is kept over it -- one for
 * every follower of the file, so the bass and the drums start their
 * bars together. Turned off,
 * or the deck stopped, what is sounding is let go.
 */
class snurra_follower : public snurra_generator {
public:
	/* What it follows, told a few times a second by the host's thread. */
	struct lead_t {
		QString source;          /* the file the deck plays; empty: none */
		int audio_track = -1;
		snurra_beat_grid grid;   /* its beats; beat 0 taken as a bar's first */
		/* Every beat where it is, once known (beat_map.h): where they move
		 * they are followed and not the grid, which then need not be. */
		std::shared_ptr<const snurra_beat_map> map;
		/* Its parts (sections.h), once known; null till then. */
		std::shared_ptr<const snurra_structure> structure;
		bool moving() const { return map && map->valid() && !map->steady; }
		bool has_beats() const { return grid.valid() || moving(); }
		/* Beats counted from the grid's first, or the map's: which is
		 * heard at `frame`, and the frame beat `beat` is at; in the deck's
		 * frames, at `rate`. */
		double beat_of(double frame) const;
		double frame_of(double beat) const;
		int64_t at_us = 0;       /* `frame` is heard at `at_us` */
		int64_t frame = 0;       /* in the deck's frames, at `rate` */
		int rate = 48000;
		double tempo = 1;
		bool playing = false;
		int semitones = 0;       /* how far the deck is heard from the file's key */
		/* Its stems' file, if it has one, their names, and how far each
		 * is up on the deck. */
		QString stems;
		QStringList stem_names;
		std::vector<float> stem_levels;
		/* How far the stem named `name` is up: 1 where there is none. */
		float stem_level(const QString &name) const;
	};
	~snurra_follower() override;

	void follow(const lead_t &lead);
	/* For a render, which has no clock to keep to: on, following `lead` at
	 * its own at_us, its bars there composed before this returns. Its
	 * thread is ended at the first; render_add then, from the same
	 * thread, with present_us on the same count. */
	void conduct(const lead_t &lead);
	void set_on(bool on);
	bool on() const { return m_on.load(std::memory_order_relaxed); }
	/* The beat heard now taken as a bar's first, where the grid's beat 0
	 * is not one (a DJ's "set downbeat"); kept until the deck followed
	 * plays another file. one() is how many beats the bars start after
	 * the grid's, 0 to 3 -- found by ear when a file is first followed
	 * (snurra_bass_downbeat), and pressed over that. */
	void set_one();
	/* The same of the beat `beat`, counted from the grid's or the map's
	 * first. Either is kept with the track, for every time it is played;
	 * until find_one(), by ear again. */
	void set_one_at(int64_t beat);
	void find_one();
	bool one_pressed() const { return m_one_pressed.load(std::memory_order_relaxed); }
	int one() const { return m_one.load(std::memory_order_relaxed); }
	/* The bar playing now, for a view and for a test; -1 none. */
	/* For a view of it (follower_view.h): what it follows; which beat is
	 * heard at `now_us`, from the bars' first, false with nothing
	 * followed; and a bar of what it hears and will play, in rows(). */
	lead_t lead() const;
	bool heard_now(double &beat, int64_t now_us) const;
	struct row_t {
		bool known = false;                /* the bar is composed */
		std::array<float, 16> plays{};     /* each sixteenth, how hard; 0 not */
		std::array<float, 128> heard{};    /* what it listened to there, 0 to 1 */
	};
	virtual std::vector<QString> rows() const { return { QString() }; }
	virtual void row(int at, int64_t bar, row_t &shown) const;
	int64_t bar_now() const { return m_bar_now.load(std::memory_order_relaxed); }

	/*
	 * Fills (fill.h): `fill` played in bar `bar` as soon as it can be,
	 * the next landed on; one at a time, the last asked. And by itself at
	 * the end of every `bars` bars counted from the track's first, 0 for
	 * never, the gestures in turn. fill_beat() is the beat, from the bars'
	 * first, whose sound can still be changed if told now: false with
	 * nothing followed. filling(): one is wanted and not over.
	 */
	void fill(int64_t bar, const snurra_fill &fill);
	void set_fill_every(int bars);
	/* Whether it plays by what part of the track a bar is in (arrange.h),
	 * with a fill out of each; on, until told not. */
	void set_by_parts(bool by) { m_by_parts.store(by, std::memory_order_relaxed); }
	bool by_parts() const { return m_by_parts.load(std::memory_order_relaxed); }
	bool fill_beat(int64_t ahead_us, double &beat) const;
	bool filling() const;

	void render_add(float *out, int frames, int rate, int64_t present_us) override;
	void music(float power, int frames, int rate) override;
	/* How far it is as loud as the music: 0, always as loud as its level
	 * says; 1, as far under or over that as what the decks sound together
	 * is under or over -10 LUFS -- gone with it in a break or under a
	 * fader, back with it. */
	void set_dynamics(float dynamics) { m_dynamics.store(dynamics, std::memory_order_relaxed); }
	float dynamics() const { return m_dynamics.load(std::memory_order_relaxed); }

protected:
	/* `stem`: the stem a beat is heard from where the track has stems
	 * ("other" for harmony, "drums"), and whether it carries the
	 * harmony, so the bar's first beat can be heard from it too. */
	snurra_follower(const char *stem, bool harmonic);
	/* Started by the follower made last, once it is whole: the thread
	 * calls the virtuals below. */
	void start();
	/* Stopped by the follower made last, before its part goes. */
	void stop();
	/* Driven by conduct(), a render's, which waits for nothing: what takes
	 * time to make is made before it goes on. */
	bool conducted() const { return m_conducted.load(std::memory_order_relaxed); }

	/* ---- the worker's ---- */
	/* What the follower asks, copied for a pass; under lock(). */
	virtual void take_asked() = 0;
	/* Another file or another first beat: what was heard is gone. */
	virtual void forget() = 0;
	/* One beat, `index` from the bars' first: the mix's frames and the
	 * stem's (`stem` null where there is none). */
	virtual void hear(int64_t index, const float *mix, int64_t frames, const float *stem, int64_t stem_frames, int rate) = 0;
	virtual bool heard(int64_t index) const = 0;
	/* Beats before `index` are needed no more. */
	virtual void forget_before(int64_t index) = 0;
	/* A bar, its four beats heard, in sixteen words for the callback. */
	virtual std::array<uint32_t, 16> compose(int64_t bar, const lead_t &lead) = 0;

	/* A beat's twelve notes, C first, as hear() found them: told so that
	 * key_at can say the key the music is in where it plays. */
	void heard_notes(int64_t index, const std::array<float, 12> &notes);
	/*
	 * The key `bar` is in, for a follower's home: the notes of the eight
	 * bars up to its end, where at least four of them were heard, else the
	 * track's. One key for a whole file was wrong wherever the music
	 * moves -- a mix of many tunes, a song's last chorus a step up, a key
	 * read for the whole as its relative -- and a bass at `follow` under
	 * a half is held to that root. The track's is its part's where the
	 * scan found the key moving (snurra_beat_grid::key_parts). The track's
	 * stays where the bars' own is less than KEY_OVER better on these
	 * notes: a major key and its relative minor have the same notes, and
	 * the one cannot turn into the other bar by bar. And where the bars
	 * are in what the profile calls the whole track
	 * (snurra_beat_grid::key_profile).
	 */
	static constexpr double KEY_OVER = 0.05;
	static constexpr int KEY_BARS = 8;
	int key_at(int64_t bar, const lead_t &lead) const;

	/* `words`, a bar composed, with `fill` in it; `next`, the one after
	 * as composed, null where it is not yet. And a bar after one. */
	virtual void fill_in(int64_t bar, const lead_t &lead, const snurra_fill &fill, const std::array<uint32_t, 16> *next, std::array<uint32_t, 16> &words) = 0;
	virtual void land(int64_t bar, const lead_t &lead, std::array<uint32_t, 16> &words) = 0;
	/* And one held back or thinned, as its part wants (arrange.h). */
	virtual void arrange(snurra_playing playing, std::array<uint32_t, 16> &words) = 0;

	/* ---- the callback's ---- */
	/* A sixteenth begins: its word, 0 where none is known. */
	virtual void begin_step(int64_t step, uint32_t word, int rate, int transpose) = 0;
	/* What is due by `at` (in sixteenths) done; when the next is due, or
	 * infinity. */
	virtual double act(double at, int rate) = 0;
	/* How long `word` sounds, in sixteenths, where one begun before now
	 * is taken up again -- a held chord, after a jump into its middle or
	 * turned on there; 0, the default, for one only struck. */
	virtual double lasts(uint32_t word) const {
		(void)word;
		return 0;
	}
	/* Off, stopped, or the deck jumped: what is sounding let go. */
	virtual void let_go() = 0;
	/* The voice, added into `out`. */
	virtual void sound(float *out, int frames, int rate) = 0;

	/* The parameters changed: this bar and the next composed again.
	 * Under lock(). */
	void asked_again() { ++m_asked_version; }
	std::mutex &lock() const { return m_lock; }
	void wake() { m_wake.notify_all(); }

	/* A sixteenth's seconds as the deck goes now, for the callback; 0
	 * stopped. */
	double sixteenth_seconds() const {
		const double per_us = m_clock_rate.load(std::memory_order_relaxed);
		return per_us > 0 ? 1 / (4e6 * per_us) : 0;
	}

	static constexpr double NEVER = std::numeric_limits<double>::infinity();

private:
	void work();
	bool pass(const lead_t &lead, uint64_t version, int64_t now_us);
	void play(float *out, int frames, int rate, int64_t present_us);
	void forget_bars();
	void take_up(int64_t step, int rate, int transpose);
	void publish(int64_t bar, const std::array<uint32_t, 16> &words);
	snurra_place place_of(int64_t bar, const lead_t &lead) const;
	bool fill_of(int64_t bar, const lead_t &lead, snurra_fill &fill) const;
	std::array<uint32_t, 16> filled(int64_t bar, const lead_t &lead);
	bool word_of(int64_t bar, int step, uint32_t &word) const;

	const QString m_stem_name;
	const bool m_harmonic;
	std::map<int64_t, std::array<float, 12>> m_notes;   /* the worker's: heard_notes', the last KEY_BARS bars */

	mutable std::mutex m_lock;
	std::condition_variable m_wake;
	bool m_stop = false;
	bool m_told = false;   /* a fill asked: a pass at once */
	lead_t m_lead;
	uint64_t m_asked_version = 0;
	std::thread m_worker;

	/* The worker's own. */
	std::vector<float> m_buffer, m_stem_buffer;
	std::unique_ptr<snurra_source> m_reader;
	QString m_reader_of;
	int m_reader_track = -1, m_reader_rate = 0;
	std::unique_ptr<snurra_source> m_stem;
	QString m_stem_of;
	int m_heard_one = 0;
	bool m_downbeat_sought = false;   /* for this file */
	uint64_t m_shared_seen = 0;       /* the bars another follower told, last taken */
	uint64_t m_heard_version = 0;     /* of what was asked */
	snurra_beat_grid m_heard_grid;
	std::shared_ptr<const snurra_beat_map> m_heard_map;
	bool m_heard_moving = false;
	std::vector<float> m_heard_levels;
	/* What each slot's bar was composed from, by m_made: one composed
	 * since nothing changed is kept, so a loop plays its own bars again
	 * and a jump back finds them. */
	uint64_t m_made = 1;
	std::array<uint64_t, 16> m_slot_made{};
	/* Each slot's bar as composed, and as given to the callback: the
	 * same but for a fill, which is laid over it without its being
	 * composed anew. */
	std::array<std::array<uint32_t, 16>, 16> m_slot_composed{}, m_slot_given{};
	std::array<int64_t, 16> m_slot_composed_bar{};

	/* The fill asked, in three words; from 0 is none. */
	std::atomic<int64_t> m_fill_bar{ INT64_MIN };
	std::atomic<int> m_fill_from{ 0 }, m_fill_kind{ 0 };
	std::atomic<int> m_fill_every{ 0 };
	std::atomic<bool> m_by_parts{ true };

	/* Shared with the callback, lock-free. */
	std::array<std::atomic<int64_t>, 16> m_slot_bar{};
	std::array<std::array<std::atomic<uint32_t>, 16>, 16> m_slot_steps{};
	std::atomic<uint32_t> m_clock_version{ 0 };
	std::atomic<int64_t> m_clock_us{ 0 };
	std::atomic<double> m_clock_beat{ 0 };
	std::atomic<double> m_clock_rate{ 0 };   /* beats a microsecond; 0 stopped */
	std::atomic<int> m_clock_one{ 0 };       /* the first beat the clock counts from */
	std::atomic<int> m_semitones{ 0 };
	std::atomic<int> m_one{ 0 };
	std::atomic<bool> m_one_pressed{ false };   /* until another file */
	std::atomic<bool> m_on{ false };
	std::atomic<bool> m_conducted{ false };
	std::atomic<int64_t> m_bar_now{ -1 };

	/* The callback's own. */
	int64_t m_last_step = INT64_MIN;
	std::atomic<float> m_dynamics{ 0 };
	float m_power = 0;    /* the music's, eased */
	float m_follow_gain = 1;
	std::array<float, 2 * 1024> m_own{};
	bool m_take_up = false;   /* come from elsewhere: what sounds here, once it is known */

protected:
	/* For a view and a test: a bar's words as published, false where it
	 * is not (yet, or any more) held. */
	bool words_of(int64_t bar, std::array<uint32_t, 16> &words) const;
};

/*
 * What a follower follows among `tiles` (a deck view's decks, a window's
 * lanes): the one heard most that plays a file with beats -- of a deck
 * playing a whole player, the track it sounds now, in that track's own
 * frames, tempo and pitch -- where it is heard, its tempo, pitch and
 * stems; nothing playing, a lead that is not.
 *
 * `held`, the deck followed until now, stays the lead while it plays and
 * is heard, until another is heard 3 dB over it: two decks crossing --
 * a crossfader in the middle, a controller's fader a step either way --
 * would otherwise turn every follower from file to file, each time
 * opened, its bars forgotten and its first beat sought again. `chosen`
 * says which it is.
 */
constexpr float SNURRA_FOLLOW_OVER = 1.41f;
snurra_follower::lead_t snurra_follower_lead(const QList<snurra_tile *> &tiles, const snurra_tile *held = nullptr, snurra_tile **chosen = nullptr);

#endif
