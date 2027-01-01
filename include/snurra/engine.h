#ifndef SNURRA_ENGINE_H
#define SNURRA_ENGINE_H

#include <QList>
#include <QObject>

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

#include "snurra/meter.h"
#include "snurra/deck.h"

class QTimer;
class snurra_output;

/*
 * The master section's sound (project.md sec 3f, e): the sum through an
 * EQ of three parts -- the decks' own isolator -- a level eased over some
 * 10 ms so a turn does not click, and a limiter whose ceiling is full
 * scale: it takes off at once what would go over and gives it back over
 * some 100 ms, and never touches a sum that stays under. Flat and at
 * full, the EQ and the level are not run at all. The engine's callback
 * runs one; a render of a set runs its own (render.h), so a file is the
 * set as the room heard it.
 */
struct snurra_master_settings {
	float level = 1.0f;
	/* Its EQ, drawn (the holder, 2026-12-18: "the main EQ is always a
	 * drawn EQ"): the line's bands, moved by the three knobs' parts. */
	snurra_eq eq;
	bool limiter = true;
};

class snurra_master_stage {
public:
	/* `out` stereo, interleaved, in place; `peak` the loudest sent, and
	 * `least` the most the limiter took off (a gain), for a meter. */
	void run(float *out, int frames, int rate, const snurra_master_settings &asked, float &peak, float &least);
	/* How much later than it goes in a frame comes out, limiter or not: a
	 * millisecond, so that the limiter is down before a peak is there. */
	static int held_back(int rate) { return std::max(1, rate / 1000); }

private:
	snurra_isolator m_eq;
	quint16 m_layout = 0;   /* the splits m_eq was made for */
	float m_gain[SNURRA_EQ_BANDS] = {};
	float m_now = 1.0f;          /* the level, eased */
	/* The limiter's: the sound held back a millisecond (held_back), what
	 * each frame in it needs to stay under full scale, and the gain on its
	 * way there. */
	std::vector<float> m_held;    /* 2 a frame */
	std::vector<float> m_need;
	std::vector<float> m_eased;
	size_t m_held_at = 0;
	float m_limit_gain = 1.0f;
	int m_quiet = 0;              /* frames since one needed it, and it had let go */
	bool m_made = false;
};

/*
 * The mixer (project.md sec 3a, Mixxx's EngineMixer): every deck summed
 * into one output, inside the output's callback. One per process; a tile
 * is a deck in it.
 *
 * Decks join and leave from the GUI thread through a fixed table of
 * atomic slots, so the callback never takes a lock. A deck that leaves is
 * deleted only once the callback has gone round twice without it -- and
 * may be told to leave at a time to come, which is how a handover's giver
 * keeps sounding through its fade after its tile has gone from the window.
 */
class snurra_fx;
class snurra_recording;
class snurra_broadcast;
struct snurra_fx_settings;

/*
 * A sound the engine makes rather than reads -- a generator, as the bass
 * follower (bass_follower.h): added into the mix by the callback after the
 * decks and before the master's effects, so it is heard, recorded and
 * limited as they are.
 */
class snurra_generator {
public:
	virtual ~snurra_generator() = default;
	/* Added into `out`, stereo, interleaved; its first frame heard at
	 * `present_us` on the shared clock. On the callback: it must neither
	 * lock nor allocate. */
	virtual void render_add(float *out, int frames, int rate, int64_t present_us) = 0;
	/* Before it, how loud the decks are together in this block, as heard:
	 * the sum of both channels' mean squares (snurra_power). */
	virtual void music(float power, int frames, int rate) {
		(void)power;
		(void)frames;
		(void)rate;
	}
};

/* The sum of both channels' mean squares, EBU R128's measure but for its
 * weighting: -10 LUFS is some 0.117. */
float snurra_power(const float *stereo, int frames);

class snurra_engine : public QObject {
	Q_OBJECT

public:
	/* Opens $SNURRA_OUTPUT, or alsa:default, or null failing those. */
	explicit snurra_engine(QObject *parent = nullptr);
	/* Opens `output` in its place: a second engine on an output of its own
	 * -- a listener's headphones (project.md sec 3f). */
	snurra_engine(const QString &output, QObject *parent);
	snurra_engine(std::unique_ptr<snurra_output> output, QObject *parent);
	~snurra_engine() override;

	snurra_deck *add(snurra_deck::start_t start);

	/* Out of the mix at `at_us` on the shared clock (now, when past), and
	 * deleted once the callback cannot be holding it. */
	void retire(snurra_deck *deck, int64_t at_us = 0);

	/* Decks still to retire or delete: the process must not end yet. */
	bool busy() const { return !m_retiring.isEmpty() || !m_graveyard.isEmpty(); }
	/* Nothing in it that could sound: no deck, no generator, nothing
	 * leaving, recorded or tapped. With nothing heard for two seconds as
	 * well, its output is held (snurra_output::rest) until something is
	 * added -- a deck is long before it plays. */
	bool empty() const;
	bool output_held() const { return m_output_resting; }

	/* ---- the master's effects (fx.h; any thread) ----
	 * Two units over the whole mix before the master section, where an
	 * RMX-1000 sits between a mixer and its amplifier: made at the first
	 * asking, off the callback. Their beat falls at `at_us` on the shared
	 * clock and lasts `seconds`; 0, none, and they count 120 BPM. */
#ifdef CONFIG_SNURRA_FX
	snurra_fx &master_fx(int unit);
#endif
	bool has_master_fx() const;
	/* The effect chosen over the mix, as it is set: a render's too. The
	 * pads' -- a hand's, while held -- is not in it. */
	snurra_fx_settings master_effect() const;
	void set_master_beat(int64_t at_us, double seconds) {
		m_master_beat_at.store(at_us, std::memory_order_relaxed);
		m_master_beat_seconds.store(seconds, std::memory_order_relaxed);
	}

	/* ---- generators (any thread but the callback) ----
	 * Side by side, each added to the decks' sum before the master's
	 * effects, so their order changes nothing heard. The engine's until
	 * it goes or one is taken out. Up to GENERATORS; null when that many
	 * are there -- four until 2026-12-16, and the fifth follower turned on
	 * was refused without a word. */
	static constexpr int GENERATORS = 64;
	snurra_generator *add_generator(std::unique_ptr<snurra_generator> made);
	/* Out of the mix at `at_us` on the shared clock (now, when past) -- its
	 * last notes' time to die away, quietened by its own means before --
	 * and deleted once the callback cannot be holding it. */
	void remove_generator(snurra_generator *one, int64_t at_us = 0);
	int generators() const { return int(m_generators_owned.size()); }

	/* ---- the master (project.md sec 3f, e; any thread) ----
	 * What every deck's sum goes through on its way out: an EQ of three
	 * parts in dB (SNURRA_EQ_KILL a kill), a level, and a limiter that
	 * holds it under full scale -- on by default, touching nothing that
	 * was not over. Flat, at full and unlimited, the sum is untouched. */
	void set_master_level(float level) { m_master_level.store(level, std::memory_order_relaxed); }
	float master_level() const { return m_master_level.load(std::memory_order_relaxed); }
	/* The master's EQ, the GUI thread's to set: a part's knob, or the
	 * whole shape drawn. */
	void set_master_eq(int part, float db) {
		snurra_eq eq = m_master_shape;
		eq.set_part(part, db);
		set_master_eq(eq);
	}
	void set_master_eq(const snurra_eq &eq);
	float master_eq(int part) const { return m_master_shape.part_db(part); }
	const snurra_eq &master_shape() const { return m_master_shape; }
	void set_limiter(bool on) { m_limiter.store(on, std::memory_order_relaxed); }
	bool limiter() const { return m_limiter.load(std::memory_order_relaxed); }
	snurra_master_settings master_settings() const;
	/* The loudest sample sent out, and the most the limiter took off (a
	 * gain, 1 for nothing), since asked last: for a meter. */
	/* The last frames of all that goes out, for the spectrum behind the
	 * master's EQ, kept only while one is shown: as a deck's
	 * (snurra_deck::scope). */
	static constexpr int SCOPE = 4096;
	void set_master_metered(bool metered) { m_master_metered.store(metered, std::memory_order_relaxed); }
	uint32_t master_scope(float *out, int count) const;
	float take_master_peak() { return m_master_peak.exchange(0.0f, std::memory_order_relaxed); }
	/* When anything was last heard going out, on snurra_clock_us; any
	 * thread (scanner.h asks, before it takes the machine for lyrics). */
	int64_t heard_last_us() const { return m_heard_last_us.load(std::memory_order_relaxed); }
	float take_master_reduction() { return m_master_reduction.exchange(1.0f, std::memory_order_relaxed); }
	/* How loud what goes out is (meter.h): RMS and LUFS; the integrated
	 * from the last reset. Any thread. */
	snurra_loudness master_loudness() const { return m_master_loudness.read(); }
	void reset_master_loudness() { m_master_loudness.reset(); }
	/* The same two for the headroom's keeper (headroom.h), each taken
	 * apart from the meter's, which takes its own. */
	float take_headroom_peak() { return m_headroom_peak.exchange(0.0f, std::memory_order_relaxed); }
	float take_headroom_reduction() { return m_headroom_reduction.exchange(1.0f, std::memory_order_relaxed); }
	/* A gain on what goes out, below the person's master level and
	 * unseen by its fader: what the headroom's keeper took off while it
	 * turned a stage after this one up (headroom.h). 1, none. */
	void set_master_trim(float gain) { m_master_trim.store(gain, std::memory_order_relaxed); }
	float master_trim() const { return m_master_trim.load(std::memory_order_relaxed); }

	/* What is sent out, into a file as it is played (recording.h): made at
	 * the first asking; none until then. The engine going ends it. The
	 * engine's thread alone. */
	snurra_recording &recording();
	/* All that goes out, for one thread that listens to it (tap.h): made
	 * at the first asking, and off until turned on. */
	class snurra_tap &tap();
	/* The same with when it is heard, for an input that hears it too
	 * (own_sound.h): made at the first asking, off until turned on. */
	class snurra_own_sound &own_sound();
	/* The kicks heard in all that goes out (hits.h), once asked for. */
	snurra_hits &hits() {
		m_hits_heard.store(true, std::memory_order_relaxed);
		return m_hits;
	}
	const snurra_recording *recording_made() const { return m_recording.get(); }
#ifdef CONFIG_SNURRA_BROADCAST
	/* The same sent to a server as it is played (broadcast.h), and made,
	 * kept and ended the same way. */
	class snurra_broadcast &broadcast();
	const snurra_broadcast *broadcast_made() const { return m_broadcast.get(); }
#endif

	/*
	 * This engine's output split, for a second engine to play on: all that
	 * goes out here in mono on one side, the other engine's in mono on the
	 * other -- headphones beside the room where there is one stereo output
	 * and a splitter cable (project.md #split-cue). The other is rendered
	 * in this one's callback, block for block, so the two are heard at one
	 * moment; after everything that listens to what goes out here, so a
	 * recording is whole and stereo. One at a time, null while one is; it
	 * must not outlive this engine.
	 */
	std::unique_ptr<snurra_output> split(bool other_on_left);

	int rate() const;
	int period() const;
	int64_t latency_us() const;
	/* The output's dropouts since it started, and its longest render
	 * (snurra_output::underruns, worst_render_us). */
	int underruns() const;
	int64_t worst_render_us() const;
	QString output_name() const;

signals:
	void idle();

private:
	struct retiring_t {
		snurra_deck *deck;
		int64_t at_us;
	};
	struct buried_t {
		snurra_deck *deck;
		uint64_t cycle;
	};

	struct leaving_t {
		snurra_generator *one;
		int64_t at_us;
		uint64_t cycle;
		bool out;   /* of the mix, since `cycle` */
	};

	friend class split_output;
	void begin();
	void render(float *out, int frames, int64_t present_us);
	void add_other_side(float *out, int frames, int64_t present_us);
	void sweep();
	void hold_if_empty();
	void hold(bool held);
	void rest_output();
	void sweep_generators(int64_t now, uint64_t cycle);

	static constexpr int SLOTS = 64;
	std::array<std::atomic<snurra_deck *>, SLOTS> m_slots{};
	std::atomic<uint64_t> m_cycles{ 0 };
	/* The master: asked by any thread, applied by the callback. */
	std::atomic<float> m_master_level{ 1.0f };
	std::atomic<int64_t> m_heard_last_us{ 0 };
	snurra_eq m_master_shape;                                      /* the GUI thread's */
	std::array<std::atomic<float>, SNURRA_EQ_BANDS> m_master_band{};   /* each heard at, for the callback */
	std::atomic<quint16> m_master_splits{ snurra_eq::THREE };
	std::atomic<bool> m_limiter{ true };
	std::atomic<float> m_master_peak{ 0.0f };
	std::atomic<bool> m_master_metered{ false };
	std::array<std::atomic<float>, SCOPE> m_master_scope{};
	std::atomic<uint32_t> m_master_scope_at{ 0 };
	std::atomic<float> m_master_reduction{ 1.0f };
	std::atomic<float> m_headroom_peak{ 0.0f };
	std::atomic<float> m_headroom_reduction{ 1.0f };
	std::atomic<float> m_master_trim{ 1.0f };
	snurra_master_stage m_master_stage;
	snurra_loudness_meter m_master_loudness;   /* the callback's to feed */   /* the callback's */
#ifdef CONFIG_SNURRA_FX
	std::unique_ptr<snurra_fx> m_master_fx_owned[3];
#endif
	std::vector<std::unique_ptr<snurra_generator>> m_generators_owned;
	std::array<std::atomic<snurra_generator *>, GENERATORS> m_generators{};
	std::atomic<snurra_fx *> m_master_fx[3] = {};
	std::atomic<int64_t> m_master_beat_at{ 0 };
	std::atomic<double> m_master_beat_seconds{ 0 };
	void master(float *out, int frames);
	std::unique_ptr<snurra_recording> m_recording;
	std::atomic<snurra_recording *> m_recorder{ nullptr };   /* the same, the callback's */
#ifdef CONFIG_SNURRA_BROADCAST
	std::unique_ptr<snurra_broadcast> m_broadcast;
	std::atomic<snurra_broadcast *> m_on_air{ nullptr };     /* the same, the callback's */
#endif
	snurra_hits m_hits;
	std::atomic<bool> m_hits_heard{ false };
	std::array<float, 2 * 8192> m_before{};   /* the mix before a deck, the callback's */
	std::unique_ptr<class snurra_tap> m_tap;
	std::atomic<class snurra_tap *> m_tapped{ nullptr };
	std::unique_ptr<class snurra_own_sound> m_own_sound;
	std::atomic<class snurra_own_sound *> m_own_kept{ nullptr };
	/* The other side of a split: whose it is, held while the callback is
	 * in it, so that it is let go of with no lock; and how far the output
	 * has gone over to being split, the callback's, 0 to 1. */
	std::atomic<class split_output *> m_other_side{ nullptr };
	std::atomic<bool> m_other_side_held{ false }, m_other_on_left{ false }, m_other_side_rests{ false };
	bool m_split_out = false;   /* one is given out */
	float m_split_now = 0;
	std::array<float, 2 * 1024> m_other_block{};
	std::unique_ptr<snurra_output> m_output;
	bool m_running = false;
	QList<snurra_deck *> m_unplaced;   /* no slot was free: silent, but a deck */
	QList<retiring_t> m_retiring;
	QList<buried_t> m_graveyard;
	QList<leaving_t> m_leaving;
	QTimer *m_sweeper = nullptr;
	QTimer *m_hold_check = nullptr;   /* once, when it may have emptied */
	bool m_held_empty = false;        /* held for having nothing to sound */
	bool m_app_resting = false;       /* held for the program resting behind (app_state.h) */
	bool m_output_resting = false;    /* as the output was last told */
};

/* The process's one engine, made on first use and kept while any player
 * or deck view holds it (embed.h: the engine is inside). */
std::shared_ptr<snurra_engine> snurra_shared_engine();
/* When any engine of the process last sent out sound, on snurra_clock_us;
 * 0, never. Any thread. */
int64_t snurra_heard_last_us();

#endif
