#include "snurra/fx.h"
#include "snurra/deck.h"

#include <QLoggingCategory>

#include <algorithm>
#include <cmath>
#include <cstring>

Q_LOGGING_CATEGORY(fx_unit_log, "snurra.fx.unit", QtInfoMsg)

namespace {
const char *const WORDS[snurra_fx::KINDS] = { "none",  "echo", "ping pong", "reverb", "flanger", "phaser",   "filter", "gate", "roll",
	                                      "crush", "ring", "drive",     "brake",  "backspin", "noise", "siren",  "spiral",
	                                      "reverse", "freeze", "delay", "pitch", "build",
	                                      "tremolo", "autopan", "wah", "vowel", "chorus", "helix", "mobius", "slicer", "shimmer", "noise gate",
	                                      "low pass", "high pass", "band pass",
	                                      "bpf echo", "echo up", "noise up", "spiral up", "reverb up", "hpf echo", "lpf echo", "crush echo",
	                                      "spiral down", "reverb down" };

double fraction(double x) {
	return x - std::floor(x);
}

/* Freeverb's tunings, at 44.1 kHz. */
constexpr int COMBS[8] = { 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617 };
constexpr int PASSES[4] = { 556, 441, 341, 225 };
constexpr int SPREAD = 23;
}

const char *snurra_fx::word(kind_t kind) {
	return kind >= 0 && kind < KINDS ? WORDS[kind] : WORDS[0];
}

snurra_fx::kind_t snurra_fx::kind_named(const char *word) {
	for (int k = 0; k < KINDS; ++k)
		if (std::strcmp(word, WORDS[k]) == 0) return kind_t(k);
	return none;
}

bool snurra_fx::trails(kind_t kind) {
	return kind == echo || kind == ping_pong || kind == reverb || kind == spiral || kind == freeze || kind == delay || kind == helix
	       || kind == shimmer || (scene(kind) && kind != noise_up);
}

bool snurra_fx::replaces(kind_t kind) {
	return kind == roll || kind == brake || kind == backspin || kind == reverse;
}

snurra_fx_settings snurra_fx::settings() const {
	snurra_fx_settings now;
	now.kind = kind();
	now.on = on();
	now.amount = amount();
	now.beats = beats();
	now.param = param();
	for (int part = 0; part < 3; ++part) now.shares[part] = share(part);
	now.extra = extra();
	for (int i = 0; i < LINKS; ++i) {
		const snurra_fx *one = linked(i);
		if (!one) continue;
		snurra_fx_settings::link_t &link = now.links[i];
		link.kind = one->kind();
		link.on = one->on();
		link.amount = one->amount();
		link.beats = one->beats();
		link.param = one->param();
		for (int part = 0; part < 3; ++part) link.shares[part] = one->share(part);
		link.extra = one->extra();
	}
	return now;
}

void snurra_fx::set(const snurra_fx_settings &asked) {
	set_kind(asked.kind);
	set_amount(asked.amount);
	set_beats(asked.beats);
	set_param(asked.param);
	for (int part = 0; part < 3; ++part) set_share(part, asked.shares[part]);
	set_extra(asked.extra);
	/* The chain: a link made only where one is heard, and one already
	 * made told what is asked, off included, so it rings out as it does. */
	for (int i = 0; i < LINKS; ++i) {
		const snurra_fx_settings::link_t &asked_link = asked.links[i];
		if (!asked_link.heard() && !linked(i)) continue;
		snurra_fx &one = link(i);
		one.set_kind(asked_link.kind);
		one.set_amount(asked_link.amount);
		one.set_beats(asked_link.beats);
		one.set_param(asked_link.param);
		for (int part = 0; part < 3; ++part) one.set_share(part, asked_link.shares[part]);
		one.set_extra(asked_link.extra);
		one.set_on(asked_link.on);
	}
	set_on(asked.on);
}

void snurra_fx::play_colour(colour_t colour, float knob) {
	const float amount = std::min(1.0f, std::abs(knob));
	/* A step either side of the middle is none, as a controller's knob is
	 * caught there: the unit off, and the sound by it exactly. */
	if (amount < 0.02f || colour == colour_filter || colour < 0 || colour >= COLOURS) {
		set_on(false);
		return;
	}
	const bool right = knob > 0;
	switch (colour) {
	case colour_space:
		set_kind(right ? reverb_up : reverb_down);
		set_beats(1);
		set_param(0.5f);
		set_extra(0.5f);
		set_amount(amount);
		break;
	case colour_dub_echo:
		set_kind(right ? hpf_echo : lpf_echo);
		set_beats(0.75f);
		set_param(0.5f);
		set_amount(amount);
		break;
	case colour_noise:
		set_kind(noise_up);
		set_beats(1);
		set_param(right ? 0.75f : 0.25f);
		set_extra(0.5f);
		set_amount(amount);
		break;
	case colour_crush:
		set_kind(crush_echo);
		set_beats(0.5f);
		set_param(right ? 0.75f : 0.25f);
		set_amount(amount);
		break;
	case colour_sweep:
		if (right) {
			/* The band climbing from some 200 Hz to 10 kHz, faded in
			 * over the first third so no step is heard leaving the
			 * middle. */
			set_kind(band_pass);
			set_param(0.3f + 0.6f * amount);
			set_extra(0.5f);
			set_amount(std::min(1.0f, 3 * amount));
		} else {
			/* Each sixteenth cut shorter and deeper the farther it is
			 * turned: open nine tenths of it near the middle, a tenth
			 * at the end, and cut to silence from halfway. */
			set_kind(gate);
			set_beats(0.25f);
			set_param(1 - amount);
			set_amount(std::min(1.0f, 2 * amount));
		}
		break;
	case colour_pitch:
		/* A semitone a twelfth of the way, an octave at the end; the
		 * key moved whole, not mixed under the sound as it was. */
		set_kind(pitch);
		set_param(0.5f + 0.5f * std::clamp(knob, -1.0f, 1.0f));
		set_amount(1);
		break;
	default:
		break;
	}
	set_on(true);
}

/*
 * The sound in two: the parts worked on and the rest. Split by the decks'
 * isolator, whose parts add up to the whole turned in phase, not bent in
 * level; so the split glides in and out over 10 ms, and with every part
 * asked for there is none.
 */
struct snurra_fx::split_t {
	static constexpr int FRAMES = 512;
	snurra_isolator ours, others;
	float gain[SNURRA_EQ_BANDS] = { 1, 1, 1 }, rest[SNURRA_EQ_BANDS] = {};
	float in = 0;   /* how far split, 0 to 1 */
	float work[2 * FRAMES], left[2 * FRAMES];
};

snurra_fx::~snurra_fx() = default;

snurra_fx::snurra_fx(int rate, double seconds) : m_rate(std::max(8000, rate)), m_seconds(seconds), m_split(std::make_unique<split_t>()) {
	m_split->ours.make(m_rate, snurra_eq::THREE);
	m_split->others.make(m_rate, snurra_eq::THREE);
	const size_t frames = size_t(std::max(1.0, seconds * m_rate));
	m_input.assign(2 * frames, 0.0f);
	m_effect.assign(2 * frames, 0.0f);
	m_delay.assign(2 * frames, 0.0f);
	const double scale = m_rate / 44100.0;
	for (int side = 0; side < 2; ++side) {
		for (int c = 0; c < 8; ++c) m_combs[side][c].line.assign(size_t(std::max(1.0, (COMBS[c] + side * SPREAD) * scale)), 0.0f);
		for (int p = 0; p < 4; ++p) m_passes[side][p].line.assign(size_t(std::max(1.0, (PASSES[p] + side * SPREAD) * scale)), 0.0f);
	}
}

/* Everything it holds back to silence: a kind changed in the quiet. */
void snurra_fx::rest() {
	std::fill(m_delay.begin(), m_delay.end(), 0.0f);
	m_delay_at = 0;
	m_damp[0] = m_damp[1] = 0;
	std::memset(m_short, 0, sizeof m_short);
	std::memset(m_allpass, 0, sizeof m_allpass);
	m_phaser_back[0] = m_phaser_back[1] = 0;
	std::memset(m_svf, 0, sizeof m_svf);
	std::memset(m_peaks, 0, sizeof m_peaks);
	m_level_now = m_open = 0;
	m_scene = 0;
	m_length = 0;
	std::memset(m_turns, 0, sizeof m_turns);
	for (auto &side : m_combs)
		for (comb_t &comb : side) {
			std::fill(comb.line.begin(), comb.line.end(), 0.0f);
			comb.store = 0;
		}
	for (auto &side : m_passes)
		for (pass_t &pass : side) std::fill(pass.line.begin(), pass.line.end(), 0.0f);
	m_noise_high[0] = m_noise_high[1] = 0;
	m_quiet = 0;
}

/* What came in at `frame` (counted from the first ever written), read
 * between frames; silence where it is no longer, or not yet, kept. */
float snurra_fx::input_at(double frame, int side) const {
	const int64_t size = int64_t(m_input.size() / 2);
	const int64_t a = int64_t(std::floor(frame));
	if (a < m_written - size + 1 || a + 1 >= m_written || a < 0) return 0;
	const float t = float(frame - double(a));
	const float x = m_input[size_t(a % size) * 2 + size_t(side)];
	const float y = m_input[size_t((a + 1) % size) * 2 + size_t(side)];
	return x + (y - x) * t;
}

float snurra_fx::white() {
	/* xorshift32: white, and no allocation or lock. */
	m_noise ^= m_noise << 13;
	m_noise ^= m_noise >> 17;
	m_noise ^= m_noise << 5;
	return float(int32_t(m_noise)) / 2147483648.0f;
}

/*
 * The hits, each a voice made as it sounds: a kick a sine falling from
 * 150 to 50 Hz, a snare a 180 Hz body under bright noise, a clap three
 * bursts of noise and a tail, a hi-hat noise above 7 kHz -- each fading
 * out within half a second.
 */
void snurra_fx::voice(int h, float *io, int from, int to) {
	if (m_voice[h] < 0 && m_voice_tail[h][0] == 0 && m_voice_tail[h][1] == 0) return;
	const double pitch = m_hit_pitch.load(std::memory_order_relaxed);
	const float level = m_hit_level.load(std::memory_order_relaxed);
	/* One's own: played through at its pitch, a hit cutting off the one
	 * before within some milliseconds rather than at once, a click. */
	if (m_voice_sample[h] || m_voice_tail[h][0] != 0 || m_voice_tail[h][1] != 0) {
		const snurra_sample *sample = m_voice[h] < 0 ? nullptr : m_voice_sample[h];
		const double step = sample ? pitch * sample->rate / m_rate : 0;
		const int64_t length = sample ? int64_t(sample->frames.size() / 2) : 0;
		const float fade = float(std::exp(-1.0 / (0.002 * m_rate)));
		/* The loop turned off takes a long sound in it along. */
		const float let_go = !m_was_loop && m_voice_gain[h] < 1 ? 20.0f / float(m_rate) : 0.0f;
		for (int i = from; i < to; ++i) {
			const int64_t at = int64_t(m_sample_at[h]);
			const bool in_it = sample && at < length && m_voice_gain[h] > 0;
			const float t = float(m_sample_at[h] - double(at));
			for (int side = 0; side < 2; ++side) {
				float v = 0;
				if (in_it) {
					const float x = sample->frames[size_t(at * 2 + side)];
					const float y = at + 1 < length ? sample->frames[size_t(at * 2 + 2 + side)] : 0.0f;
					v = level * m_voice_gain[h] * (x + (y - x) * t);
				}
				m_voice_out[h][side] = v;
				io[2 * i + side] += v + m_voice_tail[h][side];
				m_voice_tail[h][side] = std::abs(m_voice_tail[h][side]) < 1e-5f ? 0.0f : m_voice_tail[h][side] * fade;
			}
			if (sample && !in_it) m_voice[h] = -1;
			m_sample_at[h] += step;
			m_voice_gain[h] = std::max(0.0f, m_voice_gain[h] - let_go);
		}
		if (m_voice_sample[h] || m_voice[h] < 0) return;
	}
	const float bright = float(std::exp(-2 * M_PI * std::min(1000.0 * pitch, 0.4 * m_rate) / m_rate));
	const float above = float(std::exp(-2 * M_PI * std::min(7000.0 * pitch, 0.4 * m_rate) / m_rate));
	for (int i = from; i < to; ++i, ++m_voice[h]) {
		const double t = double(m_voice[h]) / m_rate;
		if (t > 0.5) {
			m_voice[h] = -1;
			break;
		}
		float v = 0;
		switch (hit_t(h)) {
		case kick: {
			const double hz = pitch * (50 + 100 * std::exp(-t / 0.04));
			m_voice_phase[h] = float(fraction(m_voice_phase[h] + hz / m_rate));
			v = float(0.9 * std::exp(-t / 0.25) * std::sin(2 * M_PI * m_voice_phase[h]));
			break;
		}
		case snare: {
			m_voice_phase[h] = float(fraction(m_voice_phase[h] + pitch * 180.0 / m_rate));
			const float hiss = white();
			m_voice_state[h][0] = bright * m_voice_state[h][0] + (1 - bright) * hiss;
			v = float(0.4 * std::exp(-t / 0.08) * std::sin(2 * M_PI * m_voice_phase[h]) + 0.5 * std::exp(-t / 0.15) * (hiss - m_voice_state[h][0]));
			break;
		}
		case clap: {
			const float hiss = white();
			m_voice_state[h][0] = bright * m_voice_state[h][0] + (1 - bright) * hiss;
			const double burst = t < 0.03 ? std::exp(-std::fmod(t, 0.01) / 0.003) : std::exp(-(t - 0.03) / 0.12);
			v = float(0.6 * burst * (hiss - m_voice_state[h][0]));
			break;
		}
		case hat: {
			const float hiss = white();
			m_voice_state[h][0] = above * m_voice_state[h][0] + (1 - above) * hiss;
			v = float(0.4 * std::exp(-t / 0.04) * (hiss - m_voice_state[h][0]));
			break;
		}
		}
		io[2 * i] += level * v;
		io[2 * i + 1] += level * v;
	}
}

void snurra_fx::set_sample(hit_t sound, const std::shared_ptr<const snurra_sample> &sample) {
	if (sample.get() == m_samples[sound].load(std::memory_order_relaxed)) return;
	if (sample && std::find(m_samples_kept.begin(), m_samples_kept.end(), sample) == m_samples_kept.end()) m_samples_kept.push_back(sample);
	m_samples[sound].store(sample.get(), std::memory_order_release);
}

snurra_fx &snurra_fx::link(int index) {
	index = std::clamp(index, 0, LINKS - 1);
	if (!m_links_owned[index]) {
		m_links_owned[index] = std::make_unique<snurra_fx>(m_rate, m_seconds);
		m_links[index].store(m_links_owned[index].get(), std::memory_order_release);
		qCDebug(fx_unit_log, "the unit's chain has a link %d from now", index + 2);
	}
	return *m_links_owned[index];
}

void snurra_fx::set_loop(bool on) {
	m_loop.store(on, std::memory_order_relaxed);
	if (on) return;
	for (std::atomic<uint32_t> &one : m_steps) one.store(0, std::memory_order_relaxed);
	m_mutes.store(0, std::memory_order_relaxed);
}

/*
 * The hits of this period, `from` beats on: those asked now, on its first
 * frame; those held, at each step of the beat they are held to; and the
 * loop's, each on the frame its step falls on.
 */
void snurra_fx::add_hits(float *io, int frames, double from, double beat) {
	const unsigned asked = m_hits.exchange(0, std::memory_order_relaxed);
	const unsigned held = m_holds.load(std::memory_order_relaxed);
	const unsigned mutes = m_mutes.load(std::memory_order_relaxed);
	const bool loop = m_loop.load(std::memory_order_relaxed);
	const double every = m_hold_beats.load(std::memory_order_relaxed);
	constexpr double STEP = double(LOOP_BEATS) / LOOP_STEPS;
	const double to = from + frames / beat;
	auto into_loop = [&](int h, double at) {
		const int64_t step = std::llround(at / STEP);
		m_steps[h].fetch_or(1u << unsigned(((step % LOOP_STEPS) + LOOP_STEPS) % LOOP_STEPS), std::memory_order_relaxed);
		/* Put on a step still to come: it has been heard, so not again. */
		if (double(step) * STEP >= at) m_skip_step[h] = step;
	};
	/* From just after the last step gone through, so none is played twice
	 * or missed where a grid's phase is a hair off the one before. */
	const double begin = std::abs(m_last_step - from) < 0.5 * STEP ? m_last_step : from - 1e-9;
	if (m_was_loop && !loop)
		for (float &gain : m_voice_gain) gain = std::min(gain, 0.9999f);   /* let go (voice) */
	m_was_loop = loop;
	for (int h = 0; h < HITS; ++h) {
		const unsigned bit = 1u << h;
		int done = 0;
		auto strike = [&](int frame) {
			frame = std::clamp(frame, done, frames);
			voice(h, io, done, frame);
			if (m_voice[h] >= 0 && m_voice_sample[h])
				for (int side = 0; side < 2; ++side) m_voice_tail[h][side] += m_voice_out[h][side];
			m_voice_sample[h] = m_samples[h].load(std::memory_order_acquire);
			m_sample_at[h] = 0;
			m_voice_gain[h] = 1;
			m_voice[h] = 0;
			m_voice_phase[h] = 0;
			m_voice_state[h][0] = m_voice_state[h][1] = 0;
			done = frame;
		};
		/* Held from now: at once, or with the step it was pressed just
		 * ahead of, not twice. */
		bool pressed = (held & bit) && !(m_was_held & bit);
		if (pressed && (std::floor(from / every + 1e-9) + 1) * every - from < every / 4) pressed = false;
		if ((asked & bit) || pressed) {
			strike(0);
			if (loop) into_loop(h, from);
		}
		/* Held and looped, in the order they fall. */
		double next_held = (held & bit) && !pressed ? (std::floor(begin / every + 1e-9) + 1) * every : to + 1;
		int64_t step = int64_t(std::floor(begin / STEP + 1e-9)) + 1;
		const uint32_t steps = loop && !(mutes & bit) ? m_steps[h].load(std::memory_order_relaxed) : 0;
		for (;;) {
			const double next_step = steps ? double(step) * STEP : to + 1;
			const double next = std::min(next_held, next_step);
			if (next >= to) break;
			bool due = next == next_held;
			if (next == next_step) {
				const bool set = steps >> unsigned(((step % LOOP_STEPS) + LOOP_STEPS) % LOOP_STEPS) & 1;
				if (set && m_skip_step[h] != step) due = true;
				if (m_skip_step[h] == step) m_skip_step[h] = -1;
				++step;
			}
			if (next == next_held) {
				if (loop) into_loop(h, next);
				next_held += every;
			}
			if (due) strike(int(std::lround((next - from) * beat)));
		}
		voice(h, io, done, frames);
	}
	m_was_held = held;
	m_last_step = to - 1e-9;
}

void snurra_fx::engage(kind_t kind) {
	m_held_for = 0;
	m_speed = kind == backspin ? -3.0 : 1.0;
	m_read = double(m_written);
	m_slice_from = 0;
	m_slice_length = 0;
	m_window = double(m_written);
}

/* The effect gone at once: nothing of it heard, nothing left ringing,
 * as a new kind is made in the quiet. */
void snurra_fx::cut() {
	m_wet = 0;
	m_feed = 0;
	rest();
	m_quiet = INT64_MAX / 2;   /* a tail ended: it does not come back */
	m_was_on = false;
}

/* What it added at `frame`, read between frames; silence where that is
 * no longer, or not yet, kept. */
float snurra_fx::effect_at(double frame, int side) const {
	const int64_t size = int64_t(m_effect.size() / 2);
	const int64_t a = int64_t(std::floor(frame));
	if (a < 0 || a < m_effect_end - size + 1 || a + 1 >= m_effect_end) return 0;
	const float t = float(frame - double(a));
	const float x = m_effect[size_t(a % size) * 2 + size_t(side)];
	const float y = m_effect[size_t((a + 1) % size) * 2 + size_t(side)];
	return x + (y - x) * t;
}

/*
 * A release asked: as long as from `at_beat` to the beat line its beats
 * after the one it is on -- an eighth late still on it -- and from what
 * the unit last added. Nothing where nothing of the unit is heard.
 */
void snurra_fx::start_release(release_t how, double beat, double at_beat) {
	const bool kept_on = m_release_on.load(std::memory_order_relaxed);
	if (m_wet <= 0 && !kept_on) return;
	const double beats = double(m_release_beats.load(std::memory_order_relaxed));
	const double end = std::floor(at_beat + 0.125) + beats;
	m_release = how;
	m_release_kept_on = kept_on;
	m_release_length = std::max(1.0, std::round((end - at_beat) * beat));
	m_release_beat = beat;
	m_release_t = 0;
	m_release_from = double(m_effect_end);
	m_release_read = m_release_from - 1;
	if (how != release_brake) cut();
	m_releasing.store(true, std::memory_order_relaxed);
}

/* The release's sound added over the deck's, until its length is done. */
void snurra_fx::play_release(float *io, int frames) {
	if (m_release == release_none) return;
	const double length = m_release_length;
	const double fade = 0.005 * m_rate;   /* its last 5 ms, so it stops without a click */
	for (int i = 0; i < frames; ++i) {
		const double t = m_release_t;
		if (t >= length) {
			if (m_release == release_brake) cut();
			m_release = release_none;
			m_releasing.store(false, std::memory_order_relaxed);
			return;
		}
		const double left = 1 - t / length;
		const float gain = float(std::min(1.0, (length - t) / fade));
		/* An echo's: which repeat of the last beat, and how faint. */
		const double repeat = std::floor(t / m_release_beat);
		const float faint = m_release == release_echo ? float(std::pow(0.6, repeat + 1)) : 1.0f;
		for (int side = 0; side < 2; ++side) {
			float v = 0;
			switch (m_release) {
			case release_brake:
				/* Read behind what it makes, slower and slower: the
				 * pitch and the time falling together to a stop. */
				if (side == 0) m_release_read += left;
				v = effect_at(m_release_read, side);
				break;
			case release_backspin:
				if (side == 0) m_release_read -= 3 * left;
				v = effect_at(m_release_read, side) * float(left);
				break;
			case release_echo:
				/* The last beat again from the press, each time 0.6 of
				 * the one before. */
				v = effect_at(m_release_from - m_release_beat + (t - repeat * m_release_beat), side) * faint;
				break;
			default:
				break;
			}
			io[2 * i + side] += v * gain;
		}
		m_release_t += 1;
	}
}

/*
 * The effect on the parts of the sound it is asked for, then the drums
 * over it all.
 */
void snurra_fx::process(float *io, int frames, double beat_frames, double phase) {
	const double beat = beat_frames > 1 ? beat_frames : m_rate * 0.5;   /* 120 BPM where none is known */
	/* The beats gone by, put on the grid's phase where there is one: the
	 * nearest whole number of them to what was counted. */
	const double from = phase >= 0 ? phase - std::floor(phase) + std::round(m_beats_gone - (phase - std::floor(phase))) : m_beats_gone;
	const int asked_release = m_release_ask.exchange(release_none, std::memory_order_acquire);
	if (asked_release != release_none) start_release(release_t(asked_release), beat, from);
	const float shares[3] = { share(0), share(1), share(2) };
	split_t &split = *m_split;
	const bool wanted = (shares[0] < 1 || shares[1] < 1 || shares[2] < 1) && (m_on.load(std::memory_order_acquire) || m_wet > 0);
	if (!wanted && split.in <= 0) {
		work(io, frames, beat_frames, phase);
	} else {
		if (split.in <= 0) {
			split.ours.rest();
			split.others.rest();
			for (int band = 0; band < 3; ++band) split.gain[band] = shares[band];
		}
		const float glide = 100.0f / float(m_rate);
		for (int done = 0; done < frames; done += split_t::FRAMES) {
			const int n = std::min(split_t::FRAMES, frames - done);
			float *at = io + 2 * done;
			for (int i = 0; i < n; ++i) {
				for (int band = 0; band < 3; ++band) {
					split.gain[band] += std::clamp(shares[band] - split.gain[band], -glide, glide);
					split.rest[band] = 1 - split.gain[band];
				}
				split.in = std::clamp(split.in + (wanted ? glide : -glide), 0.0f, 1.0f);
				for (int side = 0; side < 2; ++side) {
					const float x = at[2 * i + side];
					const float ours = split.ours.run(x, side, split.gain), others = split.others.run(x, side, split.rest);
					/* Not split, all of it is worked on and nothing left. */
					split.work[2 * i + side] = x + (ours - x) * split.in;
					split.left[2 * i + side] = others * split.in;
				}
			}
			work(split.work, n, beat_frames, phase >= 0 ? phase + done / beat : phase);
			for (int i = 0; i < 2 * n; ++i) at[i] = split.work[i] + split.left[i];
		}
	}
	play_release(io, frames);
	/* The chain: what this one made, through the next and the one after. */
	bool linked = false;
	for (const std::atomic<snurra_fx *> &one : m_links)
		if (snurra_fx *link = one.load(std::memory_order_acquire)) {
			link->process(io, frames, beat_frames, phase);
			linked = linked || link->active();
		}
	const bool ringing = m_active.load(std::memory_order_relaxed) || m_release != release_none || linked;
	add_hits(io, frames, from, beat);
	m_beats_gone = from + frames / beat;
	bool sounding = ringing || m_loop.load(std::memory_order_relaxed);
	for (int h = 0; h < HITS; ++h) sounding = sounding || m_voice[h] >= 0 || m_voice_tail[h][0] != 0 || m_voice_tail[h][1] != 0;
	m_active.store(sounding, std::memory_order_relaxed);
}

/* What the delay line held `length` frames ago, between frames. */
float snurra_fx::delayed(double length, int side) const {
	const int64_t size = int64_t(m_delay.size() / 2);
	const double from = double(m_delay_at) - std::clamp(length, 1.0, double(size - 2));
	const int64_t a = int64_t(std::floor(from));
	const float t = float(from - double(a));
	const float x = m_delay[size_t(((a % size) + size) % size) * 2 + size_t(side)];
	const float y = m_delay[size_t((((a + 1) % size) + size) % size) * 2 + size_t(side)];
	return x + (y - x) * t;
}

/* A room, Freeverb's: `into` each side, the sound of it out. */
void snurra_fx::room(const float into[2], float size, float made[2]) {
	for (int side = 0; side < 2; ++side) {
		float sum = 0;
		for (comb_t &comb : m_combs[side]) {
			float &cell = comb.line[size_t(comb.at)];
			const float out = cell;
			comb.store = out * 0.8f + comb.store * 0.2f;   /* damped */
			cell = into[side] + comb.store * size;
			if (++comb.at >= int(comb.line.size())) comb.at = 0;
			sum += out;
		}
		for (pass_t &pass : m_passes[side]) {
			float &cell = pass.line[size_t(pass.at)];
			const float out = cell - sum;
			cell = sum + cell * 0.5f;
			if (++pass.at >= int(pass.line.size())) pass.at = 0;
			sum = out;
		}
		made[side] = sum * 3;
	}
}

void snurra_fx::work(float *io, int frames, double beat_frames, double phase) {
	const kind_t asked = kind_t(m_kind.load(std::memory_order_relaxed));
	const bool on = m_on.load(std::memory_order_acquire);
	/* Another kind: this one out first, then the new made in the quiet. */
	if (asked != m_now && m_wet == 0) {
		m_now = asked;
		rest();
		m_was_on = false;
	}
	/* Under a release its switch is not heard: a brake keeps the effect
	 * as it was asked for, the others have cut it. */
	const bool switched = m_release == release_brake ? m_release_kept_on : m_release != release_none ? false : on;
	const bool on_now = switched && asked == m_now && m_now != none;
	const float amount = m_amount.load(std::memory_order_relaxed);
	const float beats = m_beats.load(std::memory_order_relaxed);
	const float param = m_param.load(std::memory_order_relaxed);
	const float more = m_extra.load(std::memory_order_relaxed);
	const double beat = beat_frames > 1 ? beat_frames : m_rate * 0.5;   /* 120 BPM where none is known */
	const double period = std::max(1.0, double(beats) * beat);
	const float glide = 100.0f / float(m_rate);   /* 10 ms the whole way */
	const bool trailing = trails(m_now);
	/* A repeat's own gap is silence too: an echo of two beats let go after
	 * one clap was taken for ended before it had come back once. */
	const double gap = m_now == echo || m_now == ping_pong || m_now == spiral || m_now == delay ? period : m_now == helix || scene(m_now) ? 2 * period : 0;
	const int64_t ended_after = m_rate / 2 + int64_t(gap);
	const int64_t size = int64_t(m_input.size() / 2);
	const int64_t delay_size = int64_t(m_delay.size() / 2);

	if (on_now && !m_was_on) {
		engage(m_now);
		/* A roll begins at the step it was pressed in, as a mixer's
		 * quantised roll: what of that step has already gone by is in
		 * the record. */
		if (m_now == roll) {
			const double at = phase >= 0 ? phase : m_own_phase;
			/* Pressed on a step's very start, the phase may come a hair
			 * under it: that is this step, not the one before. */
			double into = fraction(at / double(beats));
			if (into > 1 - 1e-6) into = 0;
			const double back = std::min(double(size - 2), into * period);
			m_slice_from = double(m_written) - back;
			m_slice_length = std::min(period, double(delay_size));
		}
	}
	/* A roll's length changed while it is held, the finger slid along its
	 * pads: from the same beginning, the longer one's end taken from what
	 * has been played since -- or, held past what is kept, begun again. */
	const double asked_length = std::min(period, double(delay_size));
	if (on_now && m_was_on && m_now == roll && m_slice_length > 0 && std::abs(asked_length - m_slice_length) > 1) {
		if (asked_length > m_slice_length) {
			if (double(m_written) - m_slice_from > double(size - 2)) m_slice_from = double(m_written);
			const int64_t first = int64_t(std::llround(m_slice_from));
			const int64_t have = std::min<int64_t>(m_written - first, int64_t(asked_length));
			for (int64_t i = 0; i < have; ++i)
				for (int side = 0; side < 2; ++side)
					m_delay[size_t(i % delay_size) * 2 + size_t(side)] = m_input[size_t((first + i) % size) * 2 + size_t(side)];
		}
		m_slice_length = asked_length;
	}
	m_was_on = on_now;
	if (!on_now && m_wet == 0) {
		/* Nothing heard, and nothing ringing: only kept, for a roll to
		 * come. */
		for (int i = 0; i < frames; ++i, ++m_written) {
			const size_t at = size_t(m_written % size) * 2;
			m_input[at] = io[2 * i];
			m_input[at + 1] = io[2 * i + 1];
		}
		/* Nothing added -- but what a release is playing out is kept. */
		if (m_release == release_none) {
			for (int64_t at = std::max(m_effect_end, m_written - size); at < m_written; ++at) {
				m_effect[size_t(at % size) * 2] = 0;
				m_effect[size_t(at % size) * 2 + 1] = 0;
			}
			m_effect_end = m_written;
		}
		m_own_phase = (phase >= 0 ? phase : m_own_phase) + frames / beat;
		m_active.store(false, std::memory_order_relaxed);
		return;
	}

	/* The modulators' coefficients that hold for the block. */
	const float feedback = 0.3f + 0.6f * param;
	const float room_size = 0.7f + 0.28f * param;
	const double ring_hz = 30.0 * std::pow(2000.0 / 30.0, double(param));
	const float drive_gain = 1 + 29 * param;
	const float drive_norm = std::tanh(drive_gain);
	const int crush_hold = 1 + int(20 * param);
	const float crush_levels = std::pow(2.0f, 16.0f - 14.0f * param);
	const double noise_corner = 100.0 * std::pow(100.0, double(param));
	const float noise_pole = float(std::exp(-2 * M_PI * noise_corner / m_rate));
	const double siren_low = 300.0 * std::pow(4.0, double(param));
	float loudest = 0;
	/* What it added kept, for a release; under one, what it makes is
	 * not heard as it is but as the release plays it (play_release). */
	auto added = [this, size](float *out, const float in[2]) {
		const size_t at = size_t((m_written - 1) % size) * 2;
		for (int side = 0; side < 2; ++side) {
			m_effect[at + size_t(side)] = out[side] - in[side];
			if (m_release != release_none) out[side] = in[side];
		}
	};

	for (int i = 0; i < frames; ++i) {
		const float in[2] = { io[2 * i], io[2 * i + 1] };
		{
			const size_t at = size_t(m_written % size) * 2;
			m_input[at] = in[0];
			m_input[at + 1] = in[1];
			++m_written;
		}
		/* In or out, gliding; a tail keeps it in while it rings. */
		const bool ringing = trailing && !on_now && m_quiet < ended_after;
		m_wet += std::clamp((on_now || ringing ? 1.0f : 0.0f) - m_wet, -glide, glide);
		m_feed += std::clamp((on_now ? 1.0f : 0.0f) - m_feed, -glide, glide);
		const double at_beat = (phase >= 0 ? phase : m_own_phase) + i / beat;
		const double lfo = fraction(at_beat / double(beats));
		float made[2] = { in[0], in[1] }, tail[2] = { 0, 0 };

		switch (m_now) {
		case none: break;
		case echo:
		case delay:
		case helix:
		case spiral: {
			/* A spiral's repeats rise: its beat shortens the longer it is
			 * held, to an eighth over four beats, which bends each
			 * repeat up as it passes. */
			double length = std::min(period, double(delay_size - 2));
			if (m_now == spiral && on_now) length *= 1.0 - 0.875 * std::min(1.0, m_held_for / (4 * beat));
			/* A helix's draw out, to twice as long, and fall. */
			if (m_now == helix) length = std::min(length * (1.0 + std::min(1.0, m_held_for / (8 * beat))), double(delay_size - 2));
			for (int side = 0; side < 2; ++side) {
				const double from = double(m_delay_at) - length;
				const int64_t a = int64_t(std::floor(from));
				const float t = float(from - double(a));
				const float x = m_delay[size_t(((a % delay_size) + delay_size) % delay_size) * 2 + size_t(side)];
				const float y = m_delay[size_t((((a + 1) % delay_size) + delay_size) % delay_size) * 2 + size_t(side)];
				const float back = x + (y - x) * t;
				/* Each repeat a little duller, as a tape's. */
				const bool once = m_now == delay;
				m_damp[side] += (once ? 0.05f + 0.95f * param : 0.35f) * (back - m_damp[side]);
				m_delay[size_t(m_delay_at % delay_size) * 2 + size_t(side)] = in[side] * m_feed + (once ? 0.0f : m_damp[side] * feedback);
				made[side] = once ? m_damp[side] : back;
			}
			++m_delay_at;
			break;
		}
		case ping_pong: {
			const int64_t length = std::max<int64_t>(1, std::min<int64_t>(int64_t(period), delay_size - 2));
			const size_t now = size_t(m_delay_at % delay_size) * 2;
			const size_t then = size_t(((m_delay_at - length) % delay_size + delay_size) % delay_size) * 2;
			const float left = m_delay[then], right = m_delay[then + 1];
			/* The sound into the left, the left's repeat into the right,
			 * the right's back into the left. */
			m_delay[now] = 0.5f * (in[0] + in[1]) * m_feed + right * feedback;
			m_delay[now + 1] = left * feedback;
			made[0] = left;
			made[1] = right;
			++m_delay_at;
			break;
		}
		case reverb:
		case freeze: {
			/* A freeze takes in its first quarter second, then holds it
			 * in a room that does not fade while it is on. */
			const bool held = m_now == freeze && on_now;
			const float into = held && m_held_for >= 0.25 * m_rate ? 0.0f : (in[0] + in[1]) * 0.015f * m_feed;
			const float room = held ? 0.995f : room_size;
			const float both[2] = { into, into };
			this->room(both, room, made);
			break;
		}
		case flanger: {
			const double sweep = 0.5 - 0.5 * std::cos(2 * M_PI * lfo);
			const double length = (0.0005 + 0.0045 * sweep) * m_rate;
			for (int side = 0; side < 2; ++side) {
				const double from = m_short_at - length;
				const int a = int(std::floor(from));
				const float t = float(from - a);
				const float x = m_short[side][(a + 2048) & 2047], y = m_short[side][(a + 2049) & 2047];
				const float back = x + (y - x) * t;
				m_short[side][m_short_at & 2047] = in[side] + back * 0.6f * param;
				made[side] = 0.5f * (in[side] + back);
			}
			m_short_at = (m_short_at + 1) & 2047;
			break;
		}
		case phaser: {
			const double sweep = 0.5 - 0.5 * std::cos(2 * M_PI * lfo);
			const double hz = 200.0 * std::pow(10.0, sweep);
			const double w = std::tan(M_PI * std::min(hz, 0.45 * m_rate) / m_rate);
			const float a = float((w - 1) / (w + 1));
			for (int side = 0; side < 2; ++side) {
				float x = in[side] + m_phaser_back[side] * 0.7f * param;
				for (float &state : m_allpass[side]) {
					const float y = a * x + state;
					state = x - a * y;
					x = y;
				}
				m_phaser_back[side] = x;
				made[side] = 0.5f * (in[side] + x);
			}
			break;
		}
		case filter: {
			/* A low pass swept from 150 Hz to 8 kHz and back, resonant as
			 * the knob is (a state-variable filter, Simper's). */
			const double sweep = 0.5 - 0.5 * std::cos(2 * M_PI * lfo);
			const double hz = 150.0 * std::pow(8000.0 / 150.0, sweep);
			const double g = std::tan(M_PI * std::min(hz, 0.45 * m_rate) / m_rate);
			const double k = 2.0 - 1.9 * param;
			const double a1 = 1 / (1 + g * (g + k)), a2 = g * a1, a3 = g * a2;
			for (int side = 0; side < 2; ++side) {
				double &ic1 = m_svf[side][0], &ic2 = m_svf[side][1];
				const double v3 = in[side] - ic2;
				const double v1 = a1 * ic1 + a2 * v3;
				const double v2 = ic2 + a2 * ic1 + a3 * v3;
				ic1 = 2 * v1 - ic1;
				ic2 = 2 * v2 - ic2;
				made[side] = float(v2);
			}
			break;
		}
		case low_pass:
		case high_pass:
		case band_pass: {
			/* To where the knob is over some 20 ms, in octaves: a finger's
			 * jump is a sweep, and no step is heard. */
			if (m_scene <= 0) m_scene = 1 + double(param);
			m_scene += (1 + double(param) - m_scene) * 50.0 / m_rate;
			const double hz = 20.0 * std::pow(1000.0, m_scene - 1);
			const double g = std::tan(M_PI * std::min(hz, 0.45 * m_rate) / m_rate), k = 1.8 * std::pow(0.11, double(more));
			const double a1 = 1 / (1 + g * (g + k)), a2 = g * a1, a3 = g * a2;
			for (int side = 0; side < 2; ++side) {
				double &ic1 = m_svf[side][0], &ic2 = m_svf[side][1];
				const double v3 = in[side] - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
				ic1 = 2 * v1 - ic1;
				ic2 = 2 * v2 - ic2;
				made[side] = float(m_now == low_pass ? v2 : m_now == high_pass ? in[side] - k * v1 - v2 : k * v1);
			}
			break;
		}
		case pitch: {
			/* Two taps run through a short stretch of what came in,
			 * faster or slower than it was written, half a stretch
			 * apart and crossfaded, each silent as it jumps back: a
			 * pitch shifter as a mixer's, fifty milliseconds of it. */
			const int semitones = int(std::lround((double(param) - 0.5) * 24));
			if (semitones == 0) break;
			const double window = 0.05 * m_rate;
			m_pitch_at = fraction(m_pitch_at + (1 - std::pow(2.0, semitones / 12.0)) / window);
			for (int tap = 0; tap < 2; ++tap) {
				const double at = fraction(m_pitch_at + 0.5 * tap);
				const double s = std::sin(M_PI * at);
				for (int side = 0; side < 2; ++side) {
					if (tap == 0) made[side] = 0;
					made[side] += float(s * s) * input_at(double(m_written - 2) - at * window, side);
				}
			}
			break;
		}
		case build: {
			/* A high pass climbing from 20 Hz to 2 kHz, and noise
			 * swelling with it, then held there: let go, the lows are
			 * back on the beat, the drop. */
			const double grown = std::min(1.0, m_held_for / (4 * period));
			const double hz = 20.0 * std::pow(100.0, grown);
			const double g = std::tan(M_PI * std::min(hz, 0.45 * m_rate) / m_rate);
			const double k = 1.4 - 1.1 * param;
			const double a1 = 1 / (1 + g * (g + k)), a2 = g * a1, a3 = g * a2;
			const float hiss = white() * float(0.15 * grown * grown);
			for (int side = 0; side < 2; ++side) {
				double &ic1 = m_svf[side][0], &ic2 = m_svf[side][1];
				const double v3 = in[side] - ic2;
				const double v1 = a1 * ic1 + a2 * v3;
				const double v2 = ic2 + a2 * ic1 + a3 * v3;
				ic1 = 2 * v1 - ic1;
				ic2 = 2 * v2 - ic2;
				made[side] = float(in[side] - k * v1 - v2) + hiss;
			}
			break;
		}
		case tremolo: {
			/* From a sine to nearly a square, its edges still 2 ms. */
			const double wave = std::sin(2 * M_PI * lfo);
			const double shaped = std::tanh(wave * (1 + 20 * double(param) * param)) / std::tanh(1 + 20 * double(param) * param);
			for (int side = 0; side < 2; ++side) made[side] = in[side] * float(0.5 + 0.5 * shaped);
			break;
		}
		case autopan: {
			const double angle = M_PI_4 * (1 + double(param) * std::sin(2 * M_PI * lfo));
			made[0] = in[0] * float(M_SQRT2 * std::cos(angle));
			made[1] = in[1] * float(M_SQRT2 * std::sin(angle));
			break;
		}
		case wah: {
			/* The louder, the higher: up at once, back over a tenth of a
			 * second. */
			const float loud = std::max(std::abs(in[0]), std::abs(in[1]));
			m_level_now += (loud - m_level_now) * (loud > m_level_now ? 400.0f : 10.0f) / float(m_rate);
			const double open = std::min(1.0, double(m_level_now) * (0.5 + 4 * double(param)));
			const double hz = 300.0 * std::pow(8.0, open);
			const double g = std::tan(M_PI * std::min(hz, 0.45 * m_rate) / m_rate), k = 0.25;
			const double a1 = 1 / (1 + g * (g + k)), a2 = g * a1, a3 = g * a2;
			for (int side = 0; side < 2; ++side) {
				double &ic1 = m_svf[side][0], &ic2 = m_svf[side][1];
				const double v3 = in[side] - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
				ic1 = 2 * v1 - ic1;
				ic2 = 2 * v2 - ic2;
				made[side] = float(k * v1 * 1.5 + 0.25 * in[side]);
			}
			break;
		}
		case vowel: {
			/* The first three resonances of a, e, i, o and u, sung by a
			 * man (Peterson and Barney), from one to the next. */
			static constexpr double VOWELS[5][3] = { { 730, 1090, 2440 }, { 530, 1840, 2480 }, { 270, 2290, 3010 }, { 570, 840, 2410 }, { 300, 870, 2240 } };
			const double along = lfo * 5;
			const int now = int(along) % 5, then = (now + 1) % 5;
			const double t = along - std::floor(along), k = 0.3 - 0.22 * param;
			made[0] = made[1] = 0;
			for (int p = 0; p < 3; ++p) {
				const double hz = VOWELS[now][p] * std::pow(VOWELS[then][p] / VOWELS[now][p], t);
				const double g = std::tan(M_PI * std::min(hz, 0.45 * m_rate) / m_rate);
				const double a1 = 1 / (1 + g * (g + k)), a2 = g * a1, a3 = g * a2;
				for (int side = 0; side < 2; ++side) {
					double &ic1 = m_peaks[p][side][0], &ic2 = m_peaks[p][side][1];
					const double v3 = in[side] - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
					ic1 = 2 * v1 - ic1;
					ic2 = 2 * v2 - ic2;
					made[side] += float(k * v1 * (p == 0 ? 1.4 : 1.0));
				}
			}
			break;
		}
		case chorus: {
			/* 15 and 22 ms behind, each drifting a few either way, apart
			 * left and right. */
			const double deep = (0.5 + 3.5 * param) * 0.001 * m_rate;
			for (int side = 0; side < 2; ++side) {
				const double turn = 2 * M_PI * lfo + side * M_PI_2;
				const double a = 0.015 * m_rate + deep * std::sin(turn), b = 0.022 * m_rate + deep * std::sin(turn * 1 + 2.1);
				made[side] = 0.6f * in[side] + 0.45f * (input_at(double(m_written - 2) - a, side) + input_at(double(m_written - 2) - b, side));
			}
			break;
		}
		case mobius: {
			/* Shepard's tone: eight octaves of one note climbing, the top
			 * one gone as the bottom one comes, so it climbs for ever --
			 * or falls, the knob left of its middle; an octave over four
			 * times the beats at the knob's ends, a quarter as fast at its
			 * middle. */
			const double way = param < 0.5f ? -1 : 1;
			const double next = m_tone_phase + way * (0.25 + 0.75 * std::abs(2 * double(param) - 1)) / (4 * period);
			/* Gone an octave round, each takes over the one beside it. */
			if (next >= 1) std::rotate(m_turns, m_turns + 7, m_turns + 8);
			else if (next < 0) std::rotate(m_turns, m_turns + 1, m_turns + 8);
			m_tone_phase = fraction(next);
			double sum = 0;
			for (int octave = 0; octave < 8; ++octave) {
				const double place = (octave + m_tone_phase) / 8;
				const double hz = 40.0 * std::pow(2.0, octave + m_tone_phase);
				double &turn = m_turns[octave];
				turn = fraction(turn + hz / m_rate);
				sum += (0.5 - 0.5 * std::cos(2 * M_PI * place)) * std::sin(2 * M_PI * turn);
			}
			made[0] = made[1] = float(0.12 * sum);
			break;
		}
		case slicer: {
			/* Steps of the beats' length, four to a window; each window
			 * plays its steps as the order says, one not yet played taken
			 * from the window before. */
			static constexpr int ORDERS[8][4] = { { 0, 0, 2, 2 }, { 0, 1, 0, 1 }, { 3, 2, 1, 0 }, { 0, 2, 1, 3 },
				                              { 0, 0, 0, 0 }, { 0, 3, 0, 3 }, { 2, 3, 0, 1 }, { 1, 0, 3, 2 } };
			const double length = std::min(period, double(size) / 9);
			double gone = double(m_written - 1) - m_window;
			if (gone >= 4 * length) {
				m_window += 4 * length;
				gone -= 4 * length;
			}
			const int step = std::clamp(int(gone / length), 0, 3);
			const double into = gone - step * length;
			const int from = ORDERS[std::min(7, int(param * 8))][step];
			const double at = m_window + from * length + into - (from > step ? 4 * length : 0);
			/* 2 ms in and out of each, or every cut is a click. */
			const double edge = 0.002 * m_rate;
			const float shade = from == step ? 1.0f : float(std::clamp(std::min(into, length - into) / edge, 0.0, 1.0));
			for (int side = 0; side < 2; ++side) made[side] = from == step ? in[side] : shade * input_at(at, side);
			break;
		}
		case shimmer: {
			/* What comes out of the room goes back in an octave up, by
			 * the pitch's two taps over its own last fifty milliseconds. */
			const double window = 0.05 * m_rate;
			m_pitch_at = fraction(m_pitch_at - 1 / window);
			float up[2] = { 0, 0 };
			for (int tap = 0; tap < 2; ++tap) {
				const double at = fraction(m_pitch_at + 0.5 * tap), s = std::sin(M_PI * at);
				for (int side = 0; side < 2; ++side) up[side] += float(s * s) * delayed(at * window + 1, side);
			}
			/* Off, it climbs no more, and fades as a room does. */
			const float climb = 0.55f * m_feed;
			const float into[2] = { (in[0] * m_feed + climb * up[0]) * 0.03f, (in[1] * m_feed + climb * up[1]) * 0.03f };
			room(into, room_size, made);
			m_delay[size_t(m_delay_at % delay_size) * 2] = made[0];
			m_delay[size_t(m_delay_at % delay_size) * 2 + 1] = made[1];
			++m_delay_at;
			break;
		}
		case noise_gate: {
			const float loud = std::max(std::abs(in[0]), std::abs(in[1]));
			m_level_now += (loud - m_level_now) * (loud > m_level_now ? 2000.0f : 30.0f) / float(m_rate);
			const float at = float(std::pow(10.0, -3 + 2.8 * param));   /* -60 to -4 dB */
			m_open += std::clamp((m_level_now > at ? 1.0f : 0.0f) - m_open, -200.0f / float(m_rate), 1000.0f / float(m_rate));
			for (int side = 0; side < 2; ++side) made[side] = in[side] * m_open;
			break;
		}
		case bpf_echo:
		case echo_up:
		case noise_up:
		case spiral_up:
		case reverb_up:
		case hpf_echo:
		case lpf_echo:
		case crush_echo:
		case spiral_down:
		case reverb_down: {
			/* How far in, over some 20 ms, so the knob does not step. */
			m_scene += (double(amount) - m_scene) * 50.0 / m_rate;
			const double x = m_scene;
			if (m_now == noise_up) {
				/* Through a band climbing from 200 Hz to 10 kHz. */
				const double hz = 200.0 * std::pow(50.0, x);
				const double g = std::tan(M_PI * std::min(hz, 0.45 * m_rate) / m_rate), k = 0.6;
				const double a1 = 1 / (1 + g * (g + k)), a2 = g * a1, a3 = g * a2;
				const double shake = 1 - double(param) * (0.5 + 0.5 * std::cos(2 * M_PI * fraction(at_beat * 4)));
				const double v3 = white() - m_svf[0][1], v1 = a1 * m_svf[0][0] + a2 * v3, v2 = m_svf[0][1] + a2 * m_svf[0][0] + a3 * v3;
				m_svf[0][0] = 2 * v1 - m_svf[0][0];
				m_svf[0][1] = 2 * v2 - m_svf[0][1];
				for (int side = 0; side < 2; ++side) made[side] = in[side] + float(double(more) * std::min(1.0, 2 * x) * shake * k * v1);
				break;
			}
			const bool in_room = m_now == reverb_up || m_now == reverb_down;
			const bool spirals = m_now == spiral_up || m_now == spiral_down;
			/* The sound itself, filtered or crushed as far as x says: the
			 * first quarter of the knob brings it in, the rest sweeps it. */
			const double in_it = std::min(1.0, 4 * x);
			double hz = 0;
			bool high = false, band = false;
			if (m_now == bpf_echo) hz = 300.0 * std::pow(20.0, x), band = true;
			else if (m_now == hpf_echo) hz = 20.0 * std::pow(200.0, x), high = true;
			else if (m_now == lpf_echo) hz = 18000.0 * std::pow(150.0 / 18000.0, x);
			else if (m_now == echo_up) hz = 20000.0 * std::pow(800.0 / 20000.0, double(param));
			else if (m_now == reverb_up) hz = 20.0 * std::pow(100.0, double(param) * x), high = true;
			else if (m_now == reverb_down) hz = 20000.0 * std::pow(400.0 / 20000.0, double(param) * x);
			float went[2] = { in[0], in[1] };
			if (hz > 0) {
				const double g = std::tan(M_PI * std::min(hz, 0.45 * m_rate) / m_rate), k = band ? 0.7 : 1.0;
				const double a1 = 1 / (1 + g * (g + k)), a2 = g * a1, a3 = g * a2;
				for (int side = 0; side < 2; ++side) {
					double &ic1 = m_svf[side][0], &ic2 = m_svf[side][1];
					const double v3 = in[side] - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
					ic1 = 2 * v1 - ic1;
					ic2 = 2 * v2 - ic2;
					const double through = band ? k * v1 : high ? in[side] - k * v1 - v2 : v2;
					went[side] = float(in[side] + (through - in[side]) * in_it);
				}
			}
			if (m_now == crush_echo) {
				const float levels = float(std::pow(2.0, 12 - 10 * x));
				if (m_crush_count <= 0) {
					for (int side = 0; side < 2; ++side) m_crush_hold[side] = std::round(in[side] * levels) / levels;
					m_crush_count = 1 + std::floor(24 * x * x);
				}
				--m_crush_count;
				for (int side = 0; side < 2; ++side) went[side] = float(in[side] + (m_crush_hold[side] - in[side]) * in_it);
			}
			/* Its modulation, the level shaken four times a beat. */
			if (band || m_now == hpf_echo || m_now == lpf_echo || m_now == crush_echo) {
				const float shake = 1 - param * float(x) * float(0.5 + 0.5 * std::cos(2 * M_PI * fraction(at_beat * 4)));
				for (float &one : went) one *= shake;
			}
			if (in_room) {
				const float into[2] = { 0.02f * went[0] * m_feed * float(in_it), 0.02f * went[1] * m_feed * float(in_it) };
				room(into, float(0.75 + 0.22 * x * (0.4 + 0.6 * double(m_feed))), tail);
				for (int side = 0; side < 2; ++side) {
					made[side] = went[side] * float(1 - 0.6 * x);
					tail[side] *= float(0.3 + 0.8 * x) * 2 * more;
				}
				break;
			}
			/* Its echo: of what went through, fed back the more the
			 * further in; a spiral's drawn together or apart, by x and
			 * as much as its knob says. */
			double length = period;
			if (m_now == spiral_up) length *= 1 - 0.875 * x * (0.25 + 0.75 * param);
			if (m_now == spiral_down) length *= 1 + x * (0.25 + 0.75 * param);
			length = std::min(length, double(delay_size - 2));
			if (m_length <= 0) m_length = length;
			m_length += (length - m_length) * (spirals ? 4.0 : 12.0) / m_rate;
			/* Let go, it dies away in a few repeats, not in thirty. */
			const float back = float(0.4 + 0.35 * x) * (0.6f + 0.4f * m_feed);
			for (int side = 0; side < 2; ++side) {
				const float rep = delayed(m_length, side);
				m_damp[side] += 0.5f * (rep - m_damp[side]);
				const float into = spirals ? in[side] : went[side];
				m_delay[size_t(m_delay_at % delay_size) * 2 + size_t(side)] = into * m_feed * float(in_it) + m_damp[side] * back;
				tail[side] = rep * float(0.25 + 0.5 * x);
				if (m_now == echo_up) {
					/* The echo's own highs cut; the sound gives way to it. */
					made[side] = in[side] * float(std::min(1.0, 2 - 2 * x));
				} else {
					made[side] = spirals ? in[side] * float(1 - 0.5 * x) : went[side];
				}
			}
			++m_delay_at;
			break;
		}
		case gate: {
			/* Open for the first part of each step, as long as the knob
			 * says (a tenth to nine tenths), with 2 ms edges. */
			const double open = 0.1 + 0.8 * param;
			const double edge = std::max(1e-6, 0.002 * m_rate / period);
			const double t = lfo;
			double level = t < open ? 1.0 : 0.0;
			if (t < edge) level = t / edge;
			else if (t >= open && t < open + edge) level = 1 - (t - open) / edge;
			for (int side = 0; side < 2; ++side) made[side] = float(in[side] * level);
			break;
		}
		case roll: {
			/* The step, captured as it plays, then again and again. */
			if (on_now && m_slice_length > 0) {
				const double gone = double(m_written - 1) - m_slice_from;   /* frames since the step began */
				const double length = m_slice_length;
				const int64_t slot = int64_t(gone < length ? gone : std::fmod(gone, length));
				if (gone < length) {
					const int64_t frame = int64_t(std::llround(m_slice_from)) + slot;
					const int64_t size_now = int64_t(m_input.size() / 2);
					for (int side = 0; side < 2; ++side) {
						/* Whole frames, the newest included: nothing to read
						 * between. */
						const float kept = frame >= 0 && frame < m_written && frame >= m_written - size_now
						                           ? m_input[size_t(frame % size_now) * 2 + size_t(side)]
						                           : 0.0f;
						m_delay[size_t(slot % delay_size) * 2 + size_t(side)] = kept;
						made[side] = kept;
					}
				} else {
					for (int side = 0; side < 2; ++side) made[side] = m_delay[size_t(slot % delay_size) * 2 + size_t(side)];
				}
			}
			break;
		}
		case reverse: {
			/* Back from where it was pressed, a frame a frame. */
			if (on_now) {
				m_read -= 1;
				for (int side = 0; side < 2; ++side) made[side] = input_at(m_read, side);
			}
			break;
		}
		case brake: {
			/* Slowed to a stop over the beats, as a turntable's motor
			 * switched off; then nothing until it is let go. */
			if (on_now) {
				m_speed = std::max(0.0, m_speed - 1.0 / period);
				m_read += m_speed;
				for (int side = 0; side < 2; ++side) made[side] = m_speed > 0 ? input_at(m_read, side) : 0.0f;
			}
			break;
		}
		case backspin: {
			/* Spun back three times as fast, slowing to a stop over the
			 * beats, fading as it slows. */
			if (on_now) {
				m_speed = std::min(0.0, m_speed + 3.0 / period);
				m_read = std::max(double(m_written - size + 2), m_read + m_speed);
				const float fade = float(-m_speed / 3.0);
				for (int side = 0; side < 2; ++side) made[side] = m_speed < 0 ? input_at(m_read, side) * fade : 0.0f;
			}
			break;
		}
		case crush: {
			if (m_crush_count <= 0) {
				for (int side = 0; side < 2; ++side) m_crush_hold[side] = std::round(in[side] * crush_levels) / crush_levels;
				m_crush_count = crush_hold;
			}
			--m_crush_count;
			made[0] = m_crush_hold[0];
			made[1] = m_crush_hold[1];
			break;
		}
		case ring: {
			const float carrier = float(std::sin(2 * M_PI * m_ring_phase));
			m_ring_phase = fraction(m_ring_phase + ring_hz / m_rate);
			made[0] = in[0] * carrier;
			made[1] = in[1] * carrier;
			break;
		}
		case drive:
			for (int side = 0; side < 2; ++side) made[side] = std::tanh(in[side] * drive_gain) / drive_norm;
			break;
		case noise: {
			/* White, its lows taken off up to the knob's corner. */
			const float hiss = white();
			for (int side = 0; side < 2; ++side) {
				m_noise_high[side] = noise_pole * m_noise_high[side] + (1 - noise_pole) * hiss;
				made[side] = (hiss - m_noise_high[side]) * 0.3f;
			}
			break;
		}
		case siren: {
			/* Up an octave and back over the beats. */
			const double rise = lfo < 0.5 ? 2 * lfo : 2 - 2 * lfo;
			const double hz = siren_low * std::pow(2.0, rise);
			m_tone_phase = fraction(m_tone_phase + hz / m_rate);
			const float tone = float(0.3 * std::sin(2 * M_PI * m_tone_phase));
			made[0] = made[1] = tone;
			break;
		}
		}
		if (on_now) m_held_for += 1;

		/* Into the stream, by the kind's way of being heard. */
		if (scene(m_now)) {
			/* A scene's whole sound is made above: the sound as it goes
			 * into the scene while it is on -- at once itself again when
			 * it is not -- and what rings of it. */
			for (int side = 0; side < 2; ++side) {
				io[2 * i + side] = in[side] + (made[side] - in[side]) * m_feed + tail[side] * m_wet;
				loudest = std::max(loudest, std::abs(tail[side]));
			}
			added(io + 2 * i, in);
			continue;
		}
		const bool adds = trailing || m_now == noise || m_now == siren || m_now == mobius;
		for (int side = 0; side < 2; ++side) {
			float &out = io[2 * i + side];
			/* As a blend of the two, so that wholly in or out is exactly
			 * the one or the other. */
			const float w = replaces(m_now) ? m_wet : m_wet * amount;
			if (adds) out = in[side] + made[side] * w;
			else out = in[side] * (1 - w) + made[side] * w;
			if (trailing) loudest = std::max(loudest, std::abs(made[side]));
		}
		added(io + 2 * i, in);
	}
	m_effect_end = m_written;
	/* A tail under hearing for half a second past its gap has ended. */
	if (trailing) m_quiet = loudest < 1e-4f ? m_quiet + frames : 0;
	m_own_phase = (phase >= 0 ? phase : m_own_phase) + frames / beat;
	m_active.store(on_now || m_wet > 0, std::memory_order_relaxed);
}
