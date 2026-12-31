#ifndef SNURRA_LIVE_INPUT_H
#define SNURRA_LIVE_INPUT_H

#include <QString>

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include "snurra/beats.h"
#include "snurra/capture.h"
#include "snurra/engine.h"
#include "snurra/eq.h"
#include "snurra/meter.h"
#include "snurra/tap.h"

class snurra_fx;
class snurra_source;

/*
 * Sound coming in, live (project.md #direct-input; the holder, 2026-12-19:
 * "add mic or other input and ensure the rating and other features work on
 * direct input. The mic on mobile needs to work too"). What a capture
 * gives is levelled, metered and kept for a while, and listened to --
 * rated through its tap, its beat and key found by a thread of its own --
 * whether or not it is heard: a microphone in front of its own speakers
 * howls, and a phone rating a room has nothing to play. Being heard is a
 * snurra_input_channel's, any number of them, each in an engine.
 */
class snurra_live_input {
public:
	/* Null where `spec` will not open or run, `why` saying so. */
	static std::shared_ptr<snurra_live_input> open(const QString &spec, QString *why = nullptr);
	/* The same of a capture made already; null where it will not start. */
	static std::shared_ptr<snurra_live_input> run(std::unique_ptr<snurra_capture> capture, QString *why = nullptr);
	explicit snurra_live_input(std::unique_ptr<snurra_capture> capture);
	~snurra_live_input();
	snurra_live_input(const snurra_live_input &) = delete;
	snurra_live_input &operator=(const snurra_live_input &) = delete;

	int rate() const { return m_rate; }
	QString name() const { return m_capture->name(); }
	/* Unplugged: to be opened again. */
	bool lost() const { return m_capture->lost(); }

	/* ---- any thread ---- */
	/* Before everything, its listeners too. */
	void set_gain_db(float db);
	/* A microphone on one side of a line input: that side in both. */
	enum side_t { BOTH, LEFT, RIGHT };
	void set_side(side_t side) { m_side.store(side, std::memory_order_relaxed); }
	snurra_loudness loudness() const { return m_loudness.read(); }
	float take_peak() { return m_peak.exchange(0, std::memory_order_relaxed); }
	/* For the one that rates it (rating.h). */
	snurra_tap &tap() { return m_tap; }

	/* What it plays, as heard where it is captured. */
	struct heard_t {
		bool beat = false;
		double seconds = 0;      /* a beat's length */
		int64_t at_us = 0;       /* a beat was captured then, on the shared clock */
		int key = -1;            /* as snurra_beat_grid's */
		int year = 0;            /* it sounds like (year.h), 0 not known */
		QString genre;           /* and as (genre.h): the most particular that stands out, its wide kind at the least */
		/* Those of the person's own it plays (known_tunes.h), the longest
		 * there first: two while one is mixed into another. */
		struct tune_t {
			QString path;
			double at_s = 0;     /* where in it, at at_us */
			int64_t at_us = 0;
			double tempo = 1;    /* how much faster than it is kept */
		};
		std::vector<tune_t> tunes;
		int tunes_known = -1;    /* how many it could name, -1 not yet looked or not built */
		double bpm() const { return seconds > 0 ? 60 / seconds : 0; }
	};
	heard_t heard() const;

	/*
	 * For the followers, which read what they follow ahead of time: its
	 * beats as a file's, under the name `source`, which snurra_open_source
	 * reads. A beat not yet come is the one sixteen before it, a phrase of
	 * four bars ago, as music made for dancing mostly is. Its tempo moving
	 * a little moves `tempo`; another tune has another name. False with no
	 * beat known.
	 */
	struct lead_t {
		QString source;
		snurra_beat_grid grid;
		int64_t at_us = 0, frame = 0;   /* `frame` captured at `at_us` */
		double tempo = 1;
	};
	bool lead(lead_t &lead) const;

	/*
	 * `own`, which it holds, is in what it hears: snurra's own sound,
	 * where the input is all this computer plays. Found in it by
	 * correlation once a second, to the frame, and taken out at the level
	 * it is there, before anything listens. One that is not there -- muted
	 * in the system's mixer, or on another card -- is left alone.
	 */
	void take_out(std::shared_ptr<class snurra_own_sound> own);
	/* How much of it is there now, as a gain; 0 for none found. */
	float own_found() const { return m_own_there.load(std::memory_order_relaxed) ? m_own_gain.load(std::memory_order_relaxed) : 0; }

	/* ---- the channels' and the sources' ---- */
	/* Frames come so far; the last STEREO of them are there. */
	int64_t newest() const { return m_come.load(std::memory_order_acquire); }
	static constexpr int64_t STEREO = int64_t(1) << 15;
	float sample(int64_t frame, int channel) const {
		return m_stereo[size_t((frame & (STEREO - 1)) * 2 + channel)].load(std::memory_order_relaxed);
	}
	/* Which frame was, or will be, captured at `us`; false before any. */
	bool frame_at(int64_t us, double &frame) const;
	int period() const { return m_period; }

	/* A lead's source, by its name; null for one gone. */
	static std::unique_ptr<snurra_source> open_source(const QString &name);

private:
	friend class live_source;
	void came(const float *stereo, int frames, int64_t captured_us);
	void listen();
	void follow_beat(const snurra_beat_grid &found, double first, double end);
	/* Mono, a minute's two thirds at 48 kHz: what the ear and the
	 * followers hear. */
	static constexpr int64_t MONO = int64_t(1) << 21;
	float mono(int64_t frame) const { return m_mono[size_t(frame & (MONO - 1))].load(std::memory_order_relaxed); }

	std::unique_ptr<snurra_capture> m_capture;
	const int m_rate, m_period;
	std::vector<std::atomic<float>> m_mono, m_stereo;
	std::atomic<int64_t> m_come{ 0 };
	std::atomic<float> m_gain{ 1 }, m_peak{ 0 };
	std::atomic<int> m_side{ BOTH };
	std::vector<float> m_block;   /* the capture thread's */
	float m_gain_now = 1;
	snurra_tap m_tap;
	snurra_loudness_meter m_loudness;
	/* A frame and when it was captured, written by the capture alone. */
	std::atomic<uint32_t> m_clock_version{ 0 };
	std::atomic<int64_t> m_clock_frame{ 0 }, m_clock_us{ 0 };

	/* The beat as it is followed: beat N at m_anchor + N * m_period_now,
	 * in frames come; named anew when it is another. */
	mutable std::mutex m_lock;
	bool m_beat = false;
	double m_anchor = 0, m_beat_now = 0, m_beat_named = 0;
	int m_key = -1, m_key_profile = -1, m_year = 0;
	QString m_genre;
	void hear_year(int64_t to, double bpm);
	QString m_name;
	int m_apart = 0, m_missed = 0;   /* the ear's: told otherwise, or nothing, in a row */

	/* snurra's own sound: frame f of what comes in has its frame
	 * f + m_own_by in it. m_stereo keeps what came, with it still in. */
	std::shared_ptr<class snurra_own_sound> m_own;   /* set before the ear and the capture see m_own_used */
	std::atomic<class snurra_own_sound *> m_own_used{ nullptr };
	std::atomic<int64_t> m_own_by{ 0 };
	std::atomic<float> m_own_gain{ 0 };
	std::atomic<bool> m_own_there{ false };
	void find_own();
	int m_own_missed = 0;                            /* the ear's */
	int64_t m_own_seen = INT64_MIN;
	std::atomic<int64_t> m_clean_from{ 0 };          /* before it, snurra's own is in what was kept */
	float m_own_now = 0;                             /* the capture's: eased */

	std::atomic<bool> m_stop{ false };
	std::thread m_ear;
#ifdef CONFIG_SNURRA_KNOWN
	/* Which tune it is, looked for beside the ear, as it may take longer. */
	void name_tune();
	std::thread m_namer;
#endif
	std::vector<heard_t::tune_t> m_named;   /* under m_lock */
	std::atomic<int> m_tunes_known{ -1 };
};

/*
 * It in a mix (engine.h's generator, so it is recorded, rated and limited
 * with the rest): its level, an EQ, effects, and the talkover -- the music
 * under it taken down while somebody speaks. Read behind what has come by
 * as little as the two devices' blocks allow, and that kept: their clocks
 * are two, and the reading goes by both's times, faster or slower by what
 * they drift. Off at first.
 */
class snurra_input_channel : public snurra_generator {
public:
	explicit snurra_input_channel(std::shared_ptr<snurra_live_input> input);
	~snurra_input_channel() override;

	/* ---- any thread ---- */
	void set_on(bool on) { m_on.store(on, std::memory_order_relaxed); }
	bool on() const { return m_on.load(std::memory_order_relaxed); }
	void set_level(float level) { m_level.store(level, std::memory_order_relaxed); }
	void set_eq(const snurra_eq &eq);
	/* How far the music goes down under a voice, in dB; 0, not at all. */
	void set_talkover_db(float db) { m_talkover.store(std::max(0.0f, db), std::memory_order_relaxed); }
	/* How long after it was captured it goes out; 0 while off. */
	int64_t late_us() const { return m_late_us.load(std::memory_order_relaxed); }
	/* How often it ran dry: what had come was not enough. */
	int dry() const { return m_dry.load(std::memory_order_relaxed); }
#ifdef CONFIG_SNURRA_FX
	/* Its effects, units 0 and 1 as a deck's, made at the first asking;
	 * the GUI thread's. On the beat told, as the master's. */
	snurra_fx &fx(int unit, int rate);
	bool has_fx() const { return m_fx[0].load(std::memory_order_acquire) || m_fx[1].load(std::memory_order_acquire); }
#endif
	void set_beat(int64_t at_us, double seconds) {
		m_beat_at.store(at_us, std::memory_order_relaxed);
		m_beat_seconds.store(seconds, std::memory_order_relaxed);
	}

	void render_add(float *out, int frames, int rate, int64_t present_us) override;

private:
	bool pull(int frames, int rate, int64_t present_us);
	std::shared_ptr<snurra_live_input> m_input;
	std::atomic<bool> m_on{ false };
	std::atomic<float> m_level{ 1 }, m_talkover{ 0 };
	std::array<std::atomic<float>, SNURRA_EQ_BANDS> m_band{};
	std::atomic<quint16> m_splits{ snurra_eq::THREE };
	std::atomic<int64_t> m_late_us{ 0 };
	std::atomic<int> m_dry{ 0 };
	std::atomic<int64_t> m_beat_at{ 0 };
	std::atomic<double> m_beat_seconds{ 0 };
#ifdef CONFIG_SNURRA_FX
	std::unique_ptr<snurra_fx> m_fx_owned[2];
	std::atomic<snurra_fx *> m_fx[2] = {};
#endif
	/* The callback's own. */
	static constexpr int MOST = 8192;
	std::vector<float> m_own;
	bool m_reading = false;
	double m_at = 0, m_late = 0;        /* frames of the input's */
	double m_spare = 0;                 /* the least to spare, this while */
	int m_spare_frames = 0;
	float m_now = 0, m_duck = 1, m_voice = 0;
	snurra_isolator m_eq;
	quint16 m_eq_layout = 0;
	int m_eq_rate = 0;
};

#endif
