#ifndef SNURRA_OUTPUT_H
#define SNURRA_OUTPUT_H

#include <QList>
#include <QString>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>

/*
 * Where the mix goes (project.md sec 3a): an interface with a backend per
 * kind of output, the engine run inside the backend's own thread or
 * callback -- pull, as Mixxx does. The callback gets the buffer to fill
 * and the time on the shared clock (clock.h) at which its first frame will
 * be heard, which is what lets two processes cross over at one moment
 * whatever each output's latency.
 *
 * Interleaved stereo float, always; the rate is the output's.
 */
class snurra_output {
public:
	using render_t = std::function<void(float *out, int frames, int64_t present_us)>;

	virtual ~snurra_output() = default;

	/* Starts calling `render`; false when the output cannot run. */
	virtual bool start(render_t render) = 0;

	/* Stops, and `render` is not called again once this returns. */
	virtual void stop() = 0;

	virtual int rate() const = 0;

	/* Frames per call, and from rendering to hearing, as the device says. */
	virtual int period() const = 0;
	virtual int64_t latency_us() const = 0;

	/* Periods not written in time since the start: a dropout heard. The
	 * null and capture outputs count one rendered more than a period
	 * after it was due -- when a device buffering two would have run
	 * dry -- so a run with no card says what one would have done. */
	virtual int underruns() const { return 0; }
	/* The longest a render has taken, where the output measures it;
	 * -1 where it does not. */
	virtual int64_t worst_render_us() const { return -1; }
	/* The deepest its queue has been, where it follows the machine
	 * (snurra_queue_depth); -1 where it does not. */
	virtual int64_t deepest_us() const { return -1; }

	virtual QString name() const = 0;

	/* Held, `render` not called, while `resting`; then on again. Where
	 * the device would ask for silence all the while -- AAudio, behind,
	 * nothing playing (app_state.h); elsewhere nothing changes. */
	virtual void rest(bool resting) { (void)resting; }
};

/*
 * An output by its spec:
 *
 *   alsa:<device>     ALSA, e.g. alsa:default (shared: dmix, PulseAudio or
 *                     PipeWire behind it, so other programs go on sounding)
 *                     or alsa:hw:0,0 (the card alone, lowest latency)
 *   aaudio[:exclusive] Android's AAudio, low latency, shared unless asked;
 *                     the default there (SNURRA_AAUDIO)
 *   aaudio:device=<id> the same on one device, by Android's id of it
 *   qt[:<device>]     Qt Multimedia's QAudioSink, by its description or
 *                     the default: the plain fallback, and Android's
 *                     output; built where Qt Multimedia is (SNURRA_QT_AUDIO)
 *   null              nothing, paced by the clock as a device would be
 *   capture:<dir>     as null, and what was played written to
 *                     <dir>/<pid>.capture, for the tests
 *
 * $SNURRA_OUTPUT names it, alsa:default when unset (aaudio, then qt, on
 * Android); one that will not open
 * falls back to null, said on stderr, so a machine with no sound still
 * plays -- silently, with the positions moving as they would.
 *
 * A capture is a run of records, each one block as rendered:
 *   int64 present_us, int32 frames, then frames * 2 floats (L R),
 * native byte order, and it stops growing at 32 MB.
 */
/*
 * When the next frame written will be heard, filtered:
 * the device's clock is steady, so each period is heard one period after
 * the last, and measurements only nudge that prediction rather than
 * replacing it. A single reading jitters by tens of microseconds --
 * through snd-aloop, two to three frames -- and a handover takes one
 * reading from each side.
 *
 * The nudge is an eighth of the MEDIAN of the last fifteen errors, not
 * of the latest. On a loaded machine one reading in a few hundred is
 * milliseconds off (measured: 1 to 5 ms, against a clock that drifts by
 * parts per million); an eighth of that moved the prediction 24 frames,
 * and a handover that sampled just after one left the taker 18 frames
 * off the giver. A median does not see a rare outlier at all, and still
 * follows real drift. A reading far off the prediction (a start, an
 * underrun, a suspend) is taken as it is.
 */
class snurra_heard_clock {
public:
	/* `measured`: one reading of when the next frame written is heard;
	 * `frames`: how many are written now, at `rate`. The filtered time. */
	int64_t next(int64_t measured, int frames, int rate);

	/* Measure afresh: the device has restarted. */
	void restart() {
		m_predicted = 0;
		m_count = 0;
		m_next = 0;   /* the next error is the first the median reads */
	}

	double worst_error() const { return m_worst; }

private:
	double m_predicted = 0;
	double m_worst = 0;
	static constexpr size_t ERRORS = 15;   /* the median of this many */
	double m_errors[ERRORS] = {};
	size_t m_next = 0;
	size_t m_count = 0;
};

/*
 * The period asked of an output (project.md, "The period" {#period}):
 * frames a period and how many are buffered. $SNURRA_PERIOD_FRAMES and
 * $SNURRA_PERIODS, else the settings audio/period_frames and
 * audio/periods; 0 where nothing is asked, which leaves each output to
 * its own default -- ALSA its latency ($SNURRA_LATENCY_MS), null and
 * capture 480 frames. A key is in the settings only where somebody
 * pinned it. Frames are held to 16..4096, the count to 2..16; a value
 * outside is taken to the nearest, and one that is not a number is not
 * asked.
 */
struct snurra_period_asked {
	int frames = 0;
	int count = 0;
};
snurra_period_asked snurra_asked_period();

/*
 * How deep an output keeps its queue (project.md, "The queue's depth"
 * {#queue-depth}): `least` frames while its thread comes back in time, so
 * a hand on a fader is heard soon; deeper by a period each time it came
 * back with less than one left, by two where it ran dry, up to `most`; and
 * a period shallower again once a minute has passed in which one less would
 * have held as well. The queue is one line of frames, so a change of its
 * depth is not heard: the next frame follows the last whatever the depth.
 */
class snurra_queue_depth {
public:
	void set(int period, int least, int most, int rate) {
		m_period = std::max(1, period);
		m_least = std::max(m_period, least);
		m_most = std::max(m_least, most);
		m_depth = m_least;
		m_calm = rate > 0 ? int64_t(rate) * 60 : 0;
		forget();
	}
	int frames() const { return m_depth; }
	/* The thread is ready to write a period with `left` frames still queued
	 * -- 0, it ran dry. True where the depth changed. */
	bool came_back(int left) {
		m_since += m_period;
		if (left < m_period) return deeper(left <= 0 ? 2 : 1);
		m_nearest = std::min(m_nearest, left);
		if (m_calm <= 0 || m_since < m_calm) return false;
		/* A period less, and still one left at the worst of this minute. */
		const bool less = m_depth - m_period >= m_least && m_nearest >= 2 * m_period;
		if (less) m_depth -= m_period;
		forget();
		return less;
	}

private:
	bool deeper(int periods) {
		const int was = m_depth;
		m_depth = std::min(m_most, m_depth + periods * m_period);
		forget();
		return m_depth != was;
	}
	void forget() {
		m_since = 0;
		m_nearest = std::numeric_limits<int>::max();
	}
	int m_period = 1, m_least = 1, m_most = 1, m_depth = 1;
	int64_t m_calm = 0, m_since = 0;
	int m_nearest = 0;
};

/*
 * The calling thread, an output's or an input's, at real-time priority
 * (SCHED_FIFO, `above` its lowest) where the user has asked for it --
 * audio/realtime, or $SNURRA_REALTIME=1 -- and the system allows it. Not
 * by default (the holder, 2026-12-30, by dirigent: "it is very dangerous
 * if flaws exist", and no way round "issues in design and performance"):
 * a thread that never sleeps there takes the machine with it. A refusal
 * (RLIMIT_RTPRIO) is said once. `who` names it in what is said. True when
 * taken.
 */
bool snurra_audio_thread_realtime(const QString &who, int above = 10);

/* Locks `bytes` at `at` into memory, where RLIMIT_MEMLOCK allows; said
 * when refused, and harmless then. */
void snurra_audio_lock(const void *at, size_t bytes, const QString &who);

std::unique_ptr<snurra_output> snurra_open_output(const QString &spec);
/* The devices sound can go to, by spec and name, for a second output to be
 * chosen from (headphones_dialog.h): the ALSA cards', or a phone's. */
struct snurra_output_device {
	QString spec;
	QString name;
};
QList<snurra_output_device> snurra_output_devices();
QList<snurra_output_device> snurra_output_devices_alsa();
QList<snurra_output_device> snurra_output_devices_aaudio();
std::unique_ptr<snurra_output> snurra_open_output_alsa(const QString &device);
std::unique_ptr<snurra_output> snurra_open_output_qt(const QString &device);
/* `drop_ms` > 0: a test's disconnect, that long after the start, taken
 * down the error callback's own path -- a route change cannot be made on
 * an emulator, whose legacy path restores itself even when the audio
 * server dies. */
std::unique_ptr<snurra_output> snurra_open_output_aaudio(bool exclusive, int drop_ms = 0, int device = 0);

#endif
