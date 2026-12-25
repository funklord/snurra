/*
 * Sound effects played by hand over the mix (sound_fx.h): each made from
 * its few settings as it plays, nothing sampled.
 */
#include "snurra/sound_fx.h"
#include "snurra/fx.h"
#include "snurra/stretch.h"

#include <QCoreApplication>
#include <QLoggingCategory>

#include <algorithm>
#include <cmath>

Q_LOGGING_CATEGORY(sound_fx_log, "snurra.sound_fx")

namespace {
constexpr double TWO_PI = 2 * M_PI;

/* From `low` to `high` as `x` goes 0 to 1, evenly in pitch. */
double between(double low, double high, double x) {
	return low * std::pow(high / low, std::clamp(x, 0.0, 1.0));
}

double fraction(double x) {
	return x - std::floor(x);
}

/* A sawtooth smoothed at its edge, so a high one does not alias into a
 * whistle (polyBLEP). */
double saw(double phase, double step) {
	double s = 2 * phase - 1;
	if (phase < step) {
		const double t = phase / step;
		s -= t + t - t * t - 1;
	} else if (phase > 1 - step) {
		const double t = (phase - 1) / step;
		s -= t * t + t + t + 1;
	}
	return s;
}

/* Sine to near square as `hard` goes 0 to 1. */
double hardened(double sine, double hard) {
	if (hard <= 0.001) return sine;
	const double k = 1 + 9 * hard;
	return std::tanh(k * sine) / std::tanh(k);
}

struct kind_info_t {
	const char *name;
	int params;
	const char *param[SNURRA_SOUND_PARAMS];
	std::array<float, SNURRA_SOUND_PARAMS> usual;
	snurra_sound::trigger_t trigger;
};

/* The settings' names stay the device's where it has them: pitch, rate,
 * depth. */
const kind_info_t KINDS[SNURRA_SOUND_KINDS] = {
	{ QT_TRANSLATE_NOOP("snurra_sound_fx", "Siren"), 6,
	  { QT_TRANSLATE_NOOP("snurra_sound_fx", "Pitch"), QT_TRANSLATE_NOOP("snurra_sound_fx", "Rate"),
			  QT_TRANSLATE_NOOP("snurra_sound_fx", "Depth"), QT_TRANSLATE_NOOP("snurra_sound_fx", "Wave"),
			  QT_TRANSLATE_NOOP("snurra_sound_fx", "Hardness"), QT_TRANSLATE_NOOP("snurra_sound_fx", "Glide") },
	  /* As the device in the holder's video plays it (project.md #sound-fx):
	   * a near-square tone falling from 1.41 kHz to 1 kHz along a saw,
	   * 1.9 times a second, back up at once. */
	  { 0.674f, 0.488f, 0.248f, 0.6f, 0.85f, 0.262f }, snurra_sound::HOLD },
	{ QT_TRANSLATE_NOOP("snurra_sound_fx", "Air horn"), 5,
	  { QT_TRANSLATE_NOOP("snurra_sound_fx", "Pitch"), QT_TRANSLATE_NOOP("snurra_sound_fx", "Blasts"),
			  QT_TRANSLATE_NOOP("snurra_sound_fx", "Length"), QT_TRANSLATE_NOOP("snurra_sound_fx", "Brightness"),
			  QT_TRANSLATE_NOOP("snurra_sound_fx", "Bend") },
	  /* Held, the rave's horn; played once, its blasts. */
	  { 0.486f, 0.6f, 0.35f, 0.6f, 0.5f }, snurra_sound::HOLD },
	{ QT_TRANSLATE_NOOP("snurra_sound_fx", "Gunshot"), 4,
	  { QT_TRANSLATE_NOOP("snurra_sound_fx", "Decay"), QT_TRANSLATE_NOOP("snurra_sound_fx", "Tone"),
			  QT_TRANSLATE_NOOP("snurra_sound_fx", "Thump"), QT_TRANSLATE_NOOP("snurra_sound_fx", "Pitch") },
	  { 0.4f, 0.55f, 0.6f, 0.4f }, snurra_sound::ONCE },
	{ QT_TRANSLATE_NOOP("snurra_sound_fx", "Laser"), 5,
	  { QT_TRANSLATE_NOOP("snurra_sound_fx", "Pitch"), QT_TRANSLATE_NOOP("snurra_sound_fx", "Fall"),
			  QT_TRANSLATE_NOOP("snurra_sound_fx", "Length"), QT_TRANSLATE_NOOP("snurra_sound_fx", "Repeats"),
			  QT_TRANSLATE_NOOP("snurra_sound_fx", "Hardness") },
	  { 0.6f, 0.3f, 0.25f, 0.3f, 0.3f }, snurra_sound::ONCE },
	{ QT_TRANSLATE_NOOP("snurra_sound_fx", "Hoover"), 5,
	  { QT_TRANSLATE_NOOP("snurra_sound_fx", "Pitch"), QT_TRANSLATE_NOOP("snurra_sound_fx", "Detune"),
			  QT_TRANSLATE_NOOP("snurra_sound_fx", "Bend"), QT_TRANSLATE_NOOP("snurra_sound_fx", "Wobble"),
			  QT_TRANSLATE_NOOP("snurra_sound_fx", "Brightness") },
	  { 0.45f, 0.5f, 0.5f, 0.3f, 0.55f }, snurra_sound::HOLD },
	{ QT_TRANSLATE_NOOP("snurra_sound_fx", "Horn"), 6,
	  { QT_TRANSLATE_NOOP("snurra_sound_fx", "Pitch"), QT_TRANSLATE_NOOP("snurra_sound_fx", "Chord"),
			  QT_TRANSLATE_NOOP("snurra_sound_fx", "Detune"), QT_TRANSLATE_NOOP("snurra_sound_fx", "Length"),
			  QT_TRANSLATE_NOOP("snurra_sound_fx", "Brightness"), QT_TRANSLATE_NOOP("snurra_sound_fx", "Stabs") },
	  { 0.5f, 0.9f, 0.4f, 0.3f, 0.6f, 0.0f }, snurra_sound::ONCE },
	{ QT_TRANSLATE_NOOP("snurra_sound_fx", "Riser"), 4,
	  { QT_TRANSLATE_NOOP("snurra_sound_fx", "Beats"), QT_TRANSLATE_NOOP("snurra_sound_fx", "From"),
			  QT_TRANSLATE_NOOP("snurra_sound_fx", "Rise"), QT_TRANSLATE_NOOP("snurra_sound_fx", "Tone") },
	  { 0.5f, 0.3f, 0.6f, 0.3f }, snurra_sound::ONCE },
	{ QT_TRANSLATE_NOOP("snurra_sound_fx", "Fall"), 4,
	  { QT_TRANSLATE_NOOP("snurra_sound_fx", "Beats"), QT_TRANSLATE_NOOP("snurra_sound_fx", "From"),
			  QT_TRANSLATE_NOOP("snurra_sound_fx", "Boom"), QT_TRANSLATE_NOOP("snurra_sound_fx", "Noise") },
	  { 0.4f, 0.7f, 0.6f, 0.7f }, snurra_sound::ONCE },
};

/* A riser's or fall's length in beats, by its first setting. */
double beats_of(float setting, bool fall) {
	static const double RISE[] = { 2, 4, 8, 16, 32 };
	static const double FALL[] = { 1, 2, 4, 8 };
	if (fall) return FALL[std::min(3, int(setting * 4))];
	return RISE[std::min(4, int(setting * 5))];
}

/* An air horn's blasts, the last one long: ba ba ba baaaa. */
struct blasts_t {
	int count;
	double length, gap;
	double at(int k) const { return k * (length + gap); }
	double last_length() const { return count > 1 ? length * 2.5 : length; }
	double total() const { return at(count - 1) + last_length(); }
};
blasts_t blasts_of(const std::array<float, SNURRA_SOUND_PARAMS> &p) {
	blasts_t b;
	b.count = 1 + std::min(5, int(p[1] * 6));
	b.length = 0.08 + p[2] * 0.35;
	b.gap = b.length * 0.35;
	return b;
}
} // namespace

QString snurra_sound_name(snurra_sound_kind kind) {
	if (kind < 0 || kind >= SNURRA_SOUND_KINDS) return QString();
	return QCoreApplication::translate("snurra_sound_fx", KINDS[kind].name);
}

int snurra_sound_param_count(snurra_sound_kind kind) {
	if (kind < 0 || kind >= SNURRA_SOUND_KINDS) return 0;
	return KINDS[kind].params;
}

QString snurra_sound_param_name(snurra_sound_kind kind, int index) {
	if (index < 0 || index >= snurra_sound_param_count(kind)) return QString();
	return QCoreApplication::translate("snurra_sound_fx", KINDS[kind].param[index]);
}

snurra_sound snurra_sound_usual(snurra_sound_kind kind) {
	snurra_sound s;
	if (kind < 0 || kind >= SNURRA_SOUND_KINDS) return s;
	s.kind = kind;
	s.param = KINDS[kind].usual;
	s.trigger = KINDS[kind].trigger;
	return s;
}

snurra_sound_kit snurra_sound_kit_usual(int kit) {
	snurra_sound_kit k;
	auto with = [](snurra_sound_kind kind, std::initializer_list<std::pair<int, float>> set) {
		snurra_sound s = snurra_sound_usual(kind);
		for (const auto &[i, v] : set) s.param[size_t(i)] = v;
		return s;
	};
	switch (kit) {
	default:
	case 0:
		/* Dub: the siren on the big button, as on the device; a second
		 * siren, its rising whoop. */
		k.name = QCoreApplication::translate("snurra_sound_fx", "Dub");
		k.pads = { snurra_sound_usual(SNURRA_SOUND_SIREN), snurra_sound_usual(SNURRA_SOUND_AIRHORN),
			   snurra_sound_usual(SNURRA_SOUND_GUNSHOT), snurra_sound_usual(SNURRA_SOUND_LASER),
			   /* The video's other: a whoop rising from 645 Hz to 1 kHz, 3.75
			    * times a second, gliding back down. */
			   with(SNURRA_SOUND_SIREN, { { 0, 0.518f }, { 1, 0.651f }, { 2, 0.323f }, { 3, 0.4f }, { 4, 0.85f }, { 5, 0.553f } }) };
		break;
	case 1:
		k.name = QCoreApplication::translate("snurra_sound_fx", "Trance and hard house");
		k.pads = { snurra_sound_usual(SNURRA_SOUND_HOOVER), snurra_sound_usual(SNURRA_SOUND_HORN),
			   snurra_sound_usual(SNURRA_SOUND_RISER), snurra_sound_usual(SNURRA_SOUND_FALL),
			   with(SNURRA_SOUND_HORN, { { 1, 0.1f }, { 3, 0.12f }, { 5, 0.7f } }) };
		break;
	case 2:
		/* Jungle: the siren rising, the whoop. */
		k.name = QCoreApplication::translate("snurra_sound_fx", "Jungle");
		k.pads = { with(SNURRA_SOUND_SIREN, { { 0, 0.518f }, { 1, 0.651f }, { 2, 0.323f }, { 3, 0.4f }, { 4, 0.85f }, { 5, 0.553f } }),
			   with(SNURRA_SOUND_AIRHORN, { { 1, 0.0f }, { 2, 0.9f } }), snurra_sound_usual(SNURRA_SOUND_GUNSHOT),
			   with(SNURRA_SOUND_HOOVER, { { 0, 0.3f }, { 2, 0.8f } }),
			   with(SNURRA_SOUND_LASER, { { 0, 0.8f }, { 3, 0.0f } }) };
		break;
	}
	return k;
}

struct snurra_sound_fx::voice_t {
	bool on = false;
	int pad = 0;
	int64_t wait = 0;         /* frames before it starts: its beat */
	int64_t release_in = -1;  /* frames until it is let go; -1, not yet */
	bool released = false;
	snurra_sound sound;
	double t = 0;            /* seconds since the press */
	double released_t = 0;   /* seconds since the release */
	double length = 0;       /* a sound played through: how long; else 0 */
	double beat = 0.5;       /* the beat when pressed */
	double phase[6] = {};
	double lfo = 0;
	double hz = 0;           /* a glide's pitch now */
	double low = 0, band = 0;   /* a filter's state */
	double lp = 0;
	double at = 0;           /* a file's: the frame it plays, in its own rate */
	bool locked = false;     /* a file's, its key kept: played through its stretch */
	int64_t pull_at = 0;     /* and the file's frame its stretch is given next */
};

/* A stretch for each sample voice, as a deck's key lock has (stretch.h):
 * its segments 40 ms at 48 kHz, near enough at a file's other rates. */
struct snurra_sound_fx::locks_t {
	std::vector<std::unique_ptr<snurra_stretch>> stretch;
};

namespace {
/* A file's frames a second of output, as far as `sound` is synced to a
 * beat of `beat` seconds: by the ratio of the two beats, moved by whole
 * octaves of tempo to the nearest, so that a loop of 70 a minute over
 * 140 plays at its own speed rather than twice it. */
double sample_step(const snurra_sound &sound, int rate, double beat, bool known) {
	double step = double(sound.sample->rate) / rate;
	if (sound.sync && sound.beat > 0 && known && beat > 0) {
		double ratio = sound.beat / beat;
		while (ratio > M_SQRT2) ratio /= 2;
		while (ratio < M_SQRT1_2) ratio *= 2;
		step *= ratio;
	}
	return step;
}

/* Where a file is played from, and to (a loop's end): from its first beat
 * where it is synced, round whole beats where it has them, else the whole
 * file. In frames of the file. */
void sample_bounds(const snurra_sound &sound, double &from, double &to) {
	const double frames = double(sound.sample->frames.size() / 2);
	const double rate = sound.sample->rate;
	from = 0;
	to = frames;
	if (!sound.sync || sound.beat <= 0) return;
	from = std::clamp(sound.first * rate, 0.0, std::max(0.0, frames - 1));
	const double beats = std::floor((frames - from) / (sound.beat * rate) + 0.1);
	if (beats >= 1) to = std::min(frames, from + beats * sound.beat * rate);
}

/* A held file let go, or one played again, fades this long: a click
 * otherwise, and no tail to keep. */
constexpr double SAMPLE_FADE = 0.01;
} // namespace

snurra_sound_fx::snurra_sound_fx() {
	m_voices = new voice_t[VOICES + SAMPLE_VOICES];
	/* Two seconds at 96 kHz, made here: the callback allocates nothing. */
	m_echo.assign(size_t(2 * 2 * 96000), 0.0f);
}

snurra_sound_fx::~snurra_sound_fx() {
	delete[] m_voices;
}

/*
 * A key-locked voice's file, a frame at a time, as its stretch asks: round
 * its loop where it is latched, else silence past its end -- the stretch
 * reads a segment and its search ahead of what it gives, and the voice
 * ends where what it gives reaches the end (render_add).
 */
bool snurra_sound_fx::pull_locked(int voice, float *frame) {
	voice_t &v = m_voices[voice];
	if (!v.on || !v.sound.sample) return false;
	const snurra_sample &sample = *v.sound.sample;
	double from = 0, to = 0;
	sample_bounds(v.sound, from, to);
	if (double(v.pull_at) >= to && v.sound.trigger == snurra_sound::LATCH && to > from) v.pull_at = int64_t(from);
	const size_t count = sample.frames.size() / 2;
	if (v.pull_at >= 0 && double(v.pull_at) < to && size_t(v.pull_at) < count) {
		frame[0] = sample.frames[2 * size_t(v.pull_at)];
		frame[1] = sample.frames[2 * size_t(v.pull_at) + 1];
	}
	++v.pull_at;
	return true;
}

void snurra_sound_fx::keep(const std::shared_ptr<const snurra_sample> &sample) {
	if (sample && std::find(m_kept.begin(), m_kept.end(), sample) == m_kept.end()) m_kept.push_back(sample);
}

void snurra_sound_fx::press(int pad, const snurra_sound &sound) {
	if (pad < 0 || pad >= SNURRA_SOUND_PRESSABLE) return;
	const uint32_t w = m_written.load(std::memory_order_relaxed);
	if (w - m_read.load(std::memory_order_acquire) >= EVENTS) {
		qCWarning(sound_fx_log, "pad %d pressed but %d presses wait already; this one is dropped", pad, EVENTS);
		return;
	}
	if (sound.sample && sound.sync && sound.key_lock && !m_locks_owned) {
		/* Made here, before the press is told: the callback takes the
		 * stretches as it finds them and makes none. */
		auto made = std::make_unique<locks_t>();
		for (int n = 0; n < SAMPLE_VOICES; ++n)
			made->stretch.push_back(std::make_unique<snurra_stretch>(48000, [this, n](float *frame) { return pull_locked(VOICES + n, frame); }));
		m_locks.store(made.get(), std::memory_order_release);
		m_locks_owned = std::move(made);
		qCDebug(sound_fx_log, "the sampler's key lock made, a stretch for each of its %d voices", SAMPLE_VOICES);
	}
	m_events[w % EVENTS] = event_t{ pad, true, quantize(), sound };
	m_written.store(w + 1, std::memory_order_release);
	/* Shown at once; the callback says otherwise when it ends. */
	m_sounding[size_t(pad)].store(true, std::memory_order_relaxed);
	if (sound.sample) qCDebug(sound_fx_log, "sampler slot %d pressed: a file of %zu frames, trigger %d", pad - SNURRA_SOUND_ALL + 1, sound.sample->frames.size() / 2, int(sound.trigger));
	else qCDebug(sound_fx_log, "pad %d pressed: %s", pad, qPrintable(snurra_sound_name(sound.kind)));
}

void snurra_sound_fx::release(int pad) {
	if (pad < 0 || pad >= SNURRA_SOUND_PRESSABLE) return;
	const uint32_t w = m_written.load(std::memory_order_relaxed);
	if (w - m_read.load(std::memory_order_acquire) >= EVENTS) {
		qCWarning(sound_fx_log, "pad %d released but %d presses wait already; the release is dropped", pad, EVENTS);
		return;
	}
	m_events[w % EVENTS] = event_t{ pad, false, quantize(), {} };
	m_written.store(w + 1, std::memory_order_release);
}

bool snurra_sound_fx::sounding(int pad) const {
	if (pad < 0 || pad >= SNURRA_SOUND_PRESSABLE) return false;
	return m_sounding[size_t(pad)].load(std::memory_order_relaxed);
}

void snurra_sound_fx::set_echo(float beats, float feedback, float mix) {
	m_echo_beats.store(std::clamp(beats, 0.0f, 4.0f), std::memory_order_relaxed);
	m_echo_feedback.store(std::clamp(feedback, 0.0f, 0.95f), std::memory_order_relaxed);
	m_echo_mix.store(std::clamp(mix, 0.0f, 1.0f), std::memory_order_relaxed);
}

void snurra_sound_fx::render_add(float *out, int frames, int rate, int64_t present_us) {
	(void)present_us;
	if (rate <= 0) return;
	const double dt = 1.0 / rate;
	const double beat = m_beat.load(std::memory_order_relaxed);
	const bool beat_known = m_beat_at.load(std::memory_order_relaxed) != 0;

	/* The presses and releases told since the last block, each waiting
	 * for its beat where they are quantized. */
	const int64_t beat_at = m_beat_at.load(std::memory_order_relaxed);
	auto delay_of = [&](float quantize) -> int64_t {
		if (quantize <= 0 || beat_at == 0 || present_us == 0) return 0;
		const double grid = quantize * beat * 1e6;
		const double since = double(present_us - beat_at);
		const double late = since - std::floor(since / grid) * grid;
		if (late < 25000) return 0;
		return int64_t((grid - late) * rate / 1e6);
	};
	const uint32_t written = m_written.load(std::memory_order_acquire);
	for (uint32_t r = m_read.load(std::memory_order_relaxed); r != written; ++r) {
		const event_t &e = m_events[r % EVENTS];
		const int64_t delay = delay_of(e.quantize);
		if (!e.down) {
			/* Let go: what the pad holds ends -- one still waiting for its
			 * beat, a grid's length after it starts. */
			const int64_t grid = e.quantize > 0 ? int64_t(e.quantize * beat * rate) : 0;
			for (int n = 0; n < VOICES + SAMPLE_VOICES; ++n) {
				voice_t &v = m_voices[n];
				if (!v.on || v.pad != e.pad || v.released || v.release_in >= 0 || v.sound.trigger != snurra_sound::HOLD) continue;
				v.release_in = v.wait > 0 ? v.wait + grid : 0;
			}
			continue;
		}
		const bool file = e.sound.sample && !e.sound.sample->frames.empty();
		const int first = file ? VOICES : 0, last = file ? VOICES + SAMPLE_VOICES : VOICES;
		if (e.sound.trigger == snurra_sound::LATCH) {
			/* A latched pad pressed again: off, on its beat. */
			bool ended = false;
			for (int n = first; n < last; ++n) {
				voice_t &v = m_voices[n];
				if (!v.on || v.pad != e.pad || v.released || v.release_in >= 0 || v.sound.trigger != snurra_sound::LATCH) continue;
				v.release_in = std::max(delay, v.wait);
				ended = true;
			}
			if (ended) continue;
		} else if (file) {
			/* A file played again starts again: what it played before
			 * ends as this one begins, rather than sounding twice. */
			for (int n = first; n < last; ++n) {
				voice_t &v = m_voices[n];
				if (!v.on || v.pad != e.pad || v.released || v.release_in >= 0) continue;
				v.release_in = std::max(delay, v.wait);
			}
		}
		/* A voice free, or the one sounding longest. */
		int chosen = first;
		for (int n = first; n < last; ++n) {
			if (!m_voices[n].on) {
				chosen = n;
				break;
			}
			if (m_voices[n].t > m_voices[chosen].t) chosen = n;
		}
		voice_t &v = m_voices[chosen];
		v = voice_t{};
		v.on = true;
		v.pad = e.pad;
		v.wait = delay;
		v.sound = e.sound;
		v.beat = beat;
		if (file) {
			double to = 0;
			sample_bounds(v.sound, v.at, to);
			/* Its key kept: from its first frame through its stretch,
			 * which pulls the file from here (pull_locked). */
			if (v.sound.sync && v.sound.key_lock) {
				if (locks_t *locks = m_locks.load(std::memory_order_acquire)) {
					v.locked = true;
					v.pull_at = int64_t(v.at);
					locks->stretch[size_t(chosen - VOICES)]->reset(v.pull_at);
				}
			}
			continue;
		}
		const auto &p = v.sound.param;
		switch (v.sound.kind) {
		case SNURRA_SOUND_AIRHORN: v.length = blasts_of(p).total(); break;
		case SNURRA_SOUND_GUNSHOT: v.length = 0.25 + p[0] * 1.2; break;
		case SNURRA_SOUND_LASER: v.length = (0.05 + p[2] * 0.6) * (1 + std::min(7, int(p[3] * 8))); break;
		case SNURRA_SOUND_HORN: {
			const int stabs = 1 + std::min(3, int(p[5] * 4));
			v.length = (stabs - 1) * beat / 2 + 0.1 + p[3] * 1.1;
			break;
		}
		case SNURRA_SOUND_RISER: v.length = beats_of(p[0], false) * beat; break;
		case SNURRA_SOUND_FALL: v.length = beats_of(p[0], true) * beat; break;
		default: v.length = 0; break;
		}
		if (v.sound.trigger != snurra_sound::ONCE) v.length = 0;
	}
	m_read.store(written, std::memory_order_release);

	if (rate != m_rate) {
		m_rate = rate;
		std::fill(m_echo.begin(), m_echo.end(), 0.0f);
		m_echo_at = 0;
		m_echo_time = 0;
	}
	const size_t echo_frames = m_echo.size() / 2;
	const double asked = std::clamp(double(m_echo_beats.load(std::memory_order_relaxed)) * beat * rate, 1.0, double(echo_frames - 2));
	if (m_echo_time <= 0) m_echo_time = float(asked);
	const float feedback = m_echo_feedback.load(std::memory_order_relaxed);
	const float mix = m_echo_mix.load(std::memory_order_relaxed);
	const float level = m_level.load(std::memory_order_relaxed);
	/* The echo's feedback darkens each time round, as a tape's does. */
	const float dark = float(1 - std::exp(-TWO_PI * 2500.0 / rate));
	/* A moved time slides there, the tape's pitch bending with it. */
	const float ease = float(1 - std::exp(-dt / 0.15));

	for (int i = 0; i < frames; ++i) {
		double sum = 0;
		double files[2] = {};
		int sounding = 0;
		for (int n = 0; n < VOICES + SAMPLE_VOICES; ++n) {
			voice_t &v = m_voices[n];
			if (!v.on) continue;
			if (v.wait > 0) {
				--v.wait;
				if (v.release_in > 0) --v.release_in;
				continue;
			}
			if (v.release_in >= 0 && !v.released) {
				if (v.release_in == 0) {
					v.released = true;
					v.released_t = 0;
				} else {
					--v.release_in;
				}
			}
			if (n >= VOICES && v.locked) {
				/* A file, its key kept: its tempo moved by its stretch,
				 * the pitch read at the file's own rate. Played through
				 * where what it gives reaches its end, or looped. */
				snurra_stretch &stretch = *m_locks.load(std::memory_order_relaxed)->stretch[size_t(n - VOICES)];
				double from = 0, to = 0;
				sample_bounds(v.sound, from, to);
				float frame[snurra_stretch::CHANNELS];
				const double own = double(v.sound.sample->rate) / rate;
				if ((v.sound.trigger != snurra_sound::LATCH && stretch.position() >= to)
				    || !stretch.next(frame, sample_step(v.sound, rate, beat, beat_known), true, own)) {
					v.on = false;
					continue;
				}
				double env = std::min(1.0, v.t / 0.002);
				if (v.released) {
					env *= std::max(0.0, 1 - v.released_t / SAMPLE_FADE);
					v.released_t += dt;
					if (v.released_t >= SAMPLE_FADE) v.on = false;
				}
				const double gain = env * v.sound.level;
				for (int side = 0; side < 2; ++side) files[side] += gain * frame[side];
				v.t += dt;
				continue;
			}
			if (n >= VOICES) {
				/* A file: read where it has got to, between its frames. */
				const snurra_sample &sample = *v.sound.sample;
				double from = 0, to = 0;
				sample_bounds(v.sound, from, to);
				if (v.at >= to) {
					if (v.sound.trigger == snurra_sound::LATCH && to > from) {
						v.at = from + std::fmod(v.at - from, to - from);
					} else {
						v.on = false;
						continue;
					}
				}
				const size_t a = size_t(v.at);
				const size_t count = sample.frames.size() / 2;
				const size_t b = std::min(count - 1, a + 1);
				const float w = float(v.at - double(a));
				double env = std::min(1.0, v.t / 0.002);
				if (v.released) {
					env *= std::max(0.0, 1 - v.released_t / SAMPLE_FADE);
					v.released_t += dt;
					if (v.released_t >= SAMPLE_FADE) v.on = false;
				}
				const double gain = env * v.sound.level;
				for (int side = 0; side < 2; ++side)
					files[side] += gain * (sample.frames[2 * a + size_t(side)] * (1 - w) + sample.frames[2 * b + size_t(side)] * w);
				v.at += sample_step(v.sound, rate, beat, beat_known);
				v.t += dt;
				continue;
			}
			const auto &p = v.sound.param;
			double s = 0;
			double env = std::min(1.0, v.t / 0.005);
			switch (v.sound.kind) {
			case SNURRA_SOUND_SIREN: {
				const double lfo_hz = between(0.25, 16, p[1]);
				v.lfo = fraction(v.lfo + lfo_hz * dt);
				double m;
				switch (std::min(3, int(p[3] * 4))) {
				case 0: m = v.lfo < 0.5 ? 2 * v.lfo : 2 - 2 * v.lfo; break;   /* up and down */
				case 1: m = v.lfo; break;                                     /* rising: the whoop */
				case 2: m = 1 - v.lfo; break;                                 /* falling */
				default: m = v.lfo < 0.5 ? 0 : 1; break;                      /* two tones */
				}
				const double target = between(150, 2500, p[0]) * std::pow(2.0, 2.0 * p[2] * m);
				const double tau = 0.0005 + 0.08 * p[5] * p[5];
				v.hz = v.hz <= 0 ? target : v.hz + (target - v.hz) * (1 - std::exp(-dt / tau));
				v.phase[0] = fraction(v.phase[0] + v.hz * dt);
				s = 0.4 * hardened(std::sin(TWO_PI * v.phase[0]), p[4]);
				break;
			}
			case SNURRA_SOUND_AIRHORN: {
				/* A canister horn: a reed, so a narrow pulse, buzzing; two a
				 * hair apart beating, a third a minor third up; through the
				 * bell's ring near 1.8 kHz, the reed driven hard. Held, it
				 * sounds as long as the pad is; played once, in blasts. */
				double tb = v.t;
				if (v.sound.trigger == snurra_sound::ONCE) {
					const blasts_t b = blasts_of(p);
					const int k = std::min(b.count - 1, int(v.t / (b.length + b.gap)));
					tb = v.t - b.at(k);
					const double length = k == b.count - 1 ? b.last_length() : b.length;
					if (tb >= length + 0.02) break;
					env = std::min({ 1.0, tb / 0.01, (length + 0.02 - tb) / 0.02 });
				} else {
					env = std::min(1.0, tb / 0.012);
				}
				const double bend = std::pow(2.0, -p[4] * 4.0 / 12 * std::exp(-tb / 0.06));
				const double hz = between(250, 800, p[0]) * bend;
				const double ratios[3] = { 1.0, 1.0045, 1.19 };
				const double weights[3] = { 0.42, 0.38, 0.28 };
				for (int o = 0; o < 3; ++o) {
					const double step = hz * ratios[o] * dt;
					v.phase[o] = fraction(v.phase[o] + step);
					/* A pulse a fifth of the cycle wide: two saws apart. */
					s += weights[o] * (saw(v.phase[o], step) - saw(fraction(v.phase[o] + 0.2), step));
				}
				/* The bell: a ring near 1.8 kHz over what goes through. */
				const double f = 2 * std::sin(M_PI * 1800.0 * dt);
				v.low += f * v.band;
				const double high = s - v.low - 0.35 * v.band;
				v.band += f * high;
				const double cut = between(1500, 9000, p[3]);
				v.lp += (s - v.lp) * (1 - std::exp(-TWO_PI * cut * dt));
				s = 0.38 * std::tanh(2.2 * (0.7 * v.lp + 0.5 * v.band));
				break;
			}
			case SNURRA_SOUND_GUNSHOT: {
				const double decay = (0.25 + p[0] * 1.2) * 0.22;
				m_noise ^= m_noise << 13;
				m_noise ^= m_noise >> 17;
				m_noise ^= m_noise << 5;
				const double noise = double(m_noise) / 2147483648.0 - 1;
				const double cut = between(800, 12000, p[1]) * std::exp(-v.t / (decay * 2));
				v.lp += (noise - v.lp) * (1 - std::exp(-TWO_PI * std::max(100.0, cut) * dt));
				const double crack = v.t < 0.003 ? noise : 0;
				const double thump_hz = between(40, 200, p[3]) * std::exp(-v.t / 0.05) + 35;
				v.phase[0] = fraction(v.phase[0] + thump_hz * dt);
				const double thump = p[2] * std::sin(TWO_PI * v.phase[0]) * std::exp(-v.t / 0.12);
				s = 0.6 * ((v.lp * 1.6 + crack) * std::exp(-v.t / decay) + thump);
				break;
			}
			case SNURRA_SOUND_LASER: {
				const double one = 0.05 + p[2] * 0.6;
				const double tl = std::fmod(v.t, one);
				const double from = between(400, 6000, p[0]);
				const double to = from * between(0.05, 0.8, 1 - p[1]);
				const double hz = from * std::pow(to / from, tl / one);
				v.phase[0] = fraction(v.phase[0] + hz * dt);
				s = 0.35 * hardened(std::sin(TWO_PI * v.phase[0]), p[4]) * std::sqrt(std::max(0.0, 1 - tl / one));
				break;
			}
			case SNURRA_SOUND_HOOVER: {
				/* From below, gliding up to the note: the hoover's whoop. */
				const double glide = -12.0 * p[2] * std::exp(-v.t / 0.12);
				const double wobble = 0.35 * p[3] * std::sin(TWO_PI * 5.5 * v.t);
				const double hz = between(40, 400, p[0]) * std::pow(2.0, (glide + wobble) / 12);
				const double spread[5] = { -1, -0.5, 0, 0.5, 1 };
				for (int o = 0; o < 5; ++o) {
					const double step = hz * std::pow(2.0, spread[o] * 0.6 * p[1] / 12) * dt;
					v.phase[o] = fraction(v.phase[o] + step);
					s += saw(v.phase[o], step) / 5;
				}
				/* An octave down, a pulse: its weight. */
				v.phase[5] = fraction(v.phase[5] + hz / 2 * dt);
				s += 0.4 * (v.phase[5] < 0.3 ? 1 : -1);
				const double cut = between(300, 8000, p[4]);
				v.lp += (s - v.lp) * (1 - std::exp(-TWO_PI * cut * dt));
				s = 0.4 * std::tanh(1.5 * v.lp);
				break;
			}
			case SNURRA_SOUND_HORN: {
				const int stabs = 1 + std::min(3, int(p[5] * 4));
				const double spacing = v.beat / 2;
				const int k = std::min(stabs - 1, int(v.t / spacing));
				const double ts = v.t - k * spacing;
				const double length = 0.1 + p[3] * 1.1;
				if (ts >= length) break;
				env = std::min({ 1.0, ts / 0.004, (length - ts) / 0.03 });
				static const int CHORDS[3][4] = { { 0, 7, 12, 19 }, { 0, 3, 7, 12 }, { 0, 4, 7, 12 } };
				const int *chord = CHORDS[std::min(2, int(p[1] * 3))];
				const double hz = between(100, 800, p[0]);
				for (int o = 0; o < 4; ++o) {
					const double cents = (o % 2 ? 1 : -1) * 18 * p[2];
					const double step = hz * std::pow(2.0, (chord[o] + cents / 100) / 12) * dt;
					v.phase[o] = fraction(v.phase[o] + step);
					s += saw(v.phase[o], step) / 4;
				}
				/* Bright at the stab, closing: the horn's bite. */
				const double cut = between(500, 9000, p[4]) * (0.35 + 0.65 * std::exp(-ts / 0.15));
				v.lp += (s - v.lp) * (1 - std::exp(-TWO_PI * cut * dt));
				s = 0.5 * std::tanh(1.8 * v.lp);
				break;
			}
			case SNURRA_SOUND_RISER:
			case SNURRA_SOUND_FALL: {
				const bool fall = v.sound.kind == SNURRA_SOUND_FALL;
				const double length = std::max(0.05, v.length > 0 ? v.length : beats_of(p[0], fall) * v.beat);
				const double x = std::min(1.0, v.t / length);
				double hz;
				if (fall) hz = between(1000, 10000, p[1]) * std::pow(60.0 / between(1000, 10000, p[1]), x);
				else hz = between(100, 2000, p[1]) * std::pow(between(2, 16, p[2]), x);
				m_noise ^= m_noise << 13;
				m_noise ^= m_noise >> 17;
				m_noise ^= m_noise << 5;
				const double noise = double(m_noise) / 2147483648.0 - 1;
				/* A filter swept with it, its band ringing. */
				const double f = 2 * std::sin(M_PI * std::min(hz, rate / 6.0) * dt);
				const double q = 0.25;
				v.low += f * v.band;
				const double high = noise - v.low - q * v.band;
				v.band += f * high;
				v.phase[0] = fraction(v.phase[0] + hz * dt);
				const double tone = std::sin(TWO_PI * v.phase[0]);
				if (fall) {
					const double boom_hz = 80 * std::exp(-v.t / 0.4) + 30;
					v.phase[1] = fraction(v.phase[1] + boom_hz * dt);
					const double boom = p[2] * std::sin(TWO_PI * v.phase[1]) * std::exp(-v.t / 0.6);
					s = 0.5 * (p[3] * v.band * 0.6 * (1 - x) + boom);
				} else {
					s = 0.45 * x * x * ((1 - p[3]) * v.band * 0.6 + p[3] * tone);
				}
				if (v.length > 0) env = std::min(env, (v.length - v.t) / 0.01);
				break;
			}
			case SNURRA_SOUND_KINDS: break;
			}
			if (v.released) {
				env *= std::max(0.0, 1 - v.released_t / 0.08);
				v.released_t += dt;
				if (v.released_t >= 0.08) v.on = false;
			}
			if (v.length > 0 && v.t >= v.length) v.on = false;
			sum += s * std::clamp(env, 0.0, 1.0);
			v.t += dt;
			++sounding;
		}

		/* Many at once are made room for: two at full, 16 at a third,
		 * the change eased so that it is not heard as a step. */
		const float gain = float(1 / std::sqrt(std::max(1.0, sounding / 2.0)));
		m_gain += (gain - m_gain) * (gain < m_gain ? 0.01f : 0.0005f);
		sum *= m_gain;

		/* The echo over them all. */
		m_echo_time += (float(asked) - m_echo_time) * ease;
		const double back = double(m_echo_at) + echo_frames - m_echo_time;
		const size_t a = size_t(back) % echo_frames;
		const size_t b = (a + 1) % echo_frames;
		const float w = float(back - std::floor(back));
		float wet[2];
		for (int side = 0; side < 2; ++side) {
			wet[side] = m_echo[2 * a + side] * (1 - w) + m_echo[2 * b + side] * w;
			m_echo_low[side] += (wet[side] - m_echo_low[side]) * dark;
		}
		/* Ping-pong: what comes back crosses sides. */
		m_echo[2 * m_echo_at] = float(sum) + m_echo_low[1] * feedback;
		m_echo[2 * m_echo_at + 1] = float(sum) * 0.5f + m_echo_low[0] * feedback;
		m_echo_at = (m_echo_at + 1) % echo_frames;
		/* Rounded off rather than clipped where it still goes past full. */
		/* The files dry, out of the echo, at their own levels alone: a
		 * sampler's loop is a part of the mix, not a sound over it. */
		for (int side = 0; side < 2; ++side) out[2 * i + side] += level * std::tanh(float(sum) + wet[side] * mix) + float(files[side]);
	}
	bool any[SNURRA_SOUND_PRESSABLE] = {};
	for (int n = 0; n < VOICES + SAMPLE_VOICES; ++n)
		if (m_voices[n].on) any[m_voices[n].pad] = true;
	for (int pad = 0; pad < SNURRA_SOUND_PRESSABLE; ++pad) m_sounding[size_t(pad)].store(any[pad], std::memory_order_relaxed);
}
