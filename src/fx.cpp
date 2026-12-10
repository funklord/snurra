#include "snurra/fx.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {
const char *const WORDS[snurra_fx::KINDS] = { "none",  "echo", "ping pong", "reverb", "flanger", "phaser",   "filter", "gate", "roll",
	                                      "crush", "ring", "drive",     "brake",  "backspin", "noise", "siren",  "spiral",
	                                      "reverse", "freeze", "delay", "pitch", "build" };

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
	return kind == echo || kind == ping_pong || kind == reverb || kind == spiral || kind == freeze || kind == delay;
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
	return now;
}

void snurra_fx::set(const snurra_fx_settings &asked) {
	set_kind(asked.kind);
	set_amount(asked.amount);
	set_beats(asked.beats);
	set_param(asked.param);
	set_on(asked.on);
}

snurra_fx::snurra_fx(int rate, double seconds) : m_rate(std::max(8000, rate)) {
	const size_t frames = size_t(std::max(1.0, seconds * m_rate));
	m_input.assign(2 * frames, 0.0f);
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
void snurra_fx::add_hits(float *io, int frames) {
	const unsigned asked = m_hits.exchange(0, std::memory_order_relaxed);
	for (int h = 0; h < HITS; ++h)
		if (asked & (1u << h)) {
			m_voice[h] = 0;
			m_voice_phase[h] = 0;
			m_voice_state[h][0] = m_voice_state[h][1] = 0;
		}
	const float bright = float(std::exp(-2 * M_PI * 1000.0 / m_rate));
	const float above = float(std::exp(-2 * M_PI * 7000.0 / m_rate));
	for (int h = 0; h < HITS; ++h) {
		if (m_voice[h] < 0) continue;
		for (int i = 0; i < frames; ++i, ++m_voice[h]) {
			const double t = double(m_voice[h]) / m_rate;
			if (t > 0.5) {
				m_voice[h] = -1;
				break;
			}
			float v = 0;
			switch (hit_t(h)) {
			case kick: {
				const double hz = 50 + 100 * std::exp(-t / 0.04);
				m_voice_phase[h] = float(fraction(m_voice_phase[h] + hz / m_rate));
				v = float(0.9 * std::exp(-t / 0.25) * std::sin(2 * M_PI * m_voice_phase[h]));
				break;
			}
			case snare: {
				m_voice_phase[h] = float(fraction(m_voice_phase[h] + 180.0 / m_rate));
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
			io[2 * i] += v;
			io[2 * i + 1] += v;
		}
	}
}

void snurra_fx::engage(kind_t kind) {
	m_held_for = 0;
	m_speed = kind == backspin ? -3.0 : 1.0;
	m_read = double(m_written);
	m_slice_from = 0;
	m_slice_length = 0;
}

void snurra_fx::process(float *io, int frames, double beat_frames, double phase) {
	const kind_t asked = kind_t(m_kind.load(std::memory_order_relaxed));
	const bool on = m_on.load(std::memory_order_acquire);
	/* Another kind: this one out first, then the new made in the quiet. */
	if (asked != m_now && m_wet == 0) {
		m_now = asked;
		rest();
		m_was_on = false;
	}
	const bool on_now = on && asked == m_now && m_now != none;
	const float amount = m_amount.load(std::memory_order_relaxed);
	const float beats = m_beats.load(std::memory_order_relaxed);
	const float param = m_param.load(std::memory_order_relaxed);
	const double beat = beat_frames > 1 ? beat_frames : m_rate * 0.5;   /* 120 BPM where none is known */
	const double period = std::max(1.0, double(beats) * beat);
	const float glide = 100.0f / float(m_rate);   /* 10 ms the whole way */
	const bool trailing = trails(m_now);
	/* A repeat's own gap is silence too: an echo of two beats let go after
	 * one clap was taken for ended before it had come back once. */
	const double gap = m_now == echo || m_now == ping_pong || m_now == spiral || m_now == delay ? period : 0;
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
	m_was_on = on_now;
	if (!on_now && m_wet == 0) {
		/* Nothing heard, and nothing ringing: only kept, for a roll to
		 * come. */
		for (int i = 0; i < frames; ++i, ++m_written) {
			const size_t at = size_t(m_written % size) * 2;
			m_input[at] = io[2 * i];
			m_input[at + 1] = io[2 * i + 1];
		}
		m_own_phase += frames / beat;
		add_hits(io, frames);
		bool sounding = false;
		for (int64_t voice : m_voice) sounding = sounding || voice >= 0;
		m_active.store(sounding, std::memory_order_relaxed);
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
		float made[2] = { in[0], in[1] };

		switch (m_now) {
		case none: break;
		case echo:
		case delay:
		case spiral: {
			/* A spiral's repeats rise: its beat shortens the longer it is
			 * held, to an eighth over four beats, which bends each
			 * repeat up as it passes. */
			double length = std::min(period, double(delay_size - 2));
			if (m_now == spiral && on_now) length *= 1.0 - 0.875 * std::min(1.0, m_held_for / (4 * beat));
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
			for (int side = 0; side < 2; ++side) {
				float sum = 0;
				for (comb_t &comb : m_combs[side]) {
					float &cell = comb.line[size_t(comb.at)];
					const float out = cell;
					comb.store = out * 0.8f + comb.store * 0.2f;   /* damped */
					cell = into + comb.store * room;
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
		const bool adds = trailing || m_now == noise || m_now == siren;
		for (int side = 0; side < 2; ++side) {
			float &out = io[2 * i + side];
			/* As a blend of the two, so that wholly in or out is exactly
			 * the one or the other. */
			const float w = replaces(m_now) ? m_wet : m_wet * amount;
			if (adds) out = in[side] + made[side] * w;
			else out = in[side] * (1 - w) + made[side] * w;
			if (trailing) loudest = std::max(loudest, std::abs(made[side]));
		}
	}
	/* A tail under hearing for half a second past its gap has ended. */
	if (trailing) m_quiet = loudest < 1e-4f ? m_quiet + frames : 0;
	m_own_phase += frames / beat;
	add_hits(io, frames);
	bool sounding = false;
	for (int64_t voice : m_voice) sounding = sounding || voice >= 0;
	m_active.store(on_now || m_wet > 0 || sounding, std::memory_order_relaxed);
}
