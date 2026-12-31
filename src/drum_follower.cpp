#include "snurra/drum_follower.h"
#include "snurra/arrange.h"
#include "snurra/bass_follower.h"
#include "snurra/fill.h"
#include "snurra/fx.h"

#include <QCoreApplication>

#include <algorithm>
#include <cmath>
#include <numeric>

namespace {
constexpr double TAU = 2 * M_PI;

/* An RBJ biquad, direct form I. */
struct biquad {
	double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, x1 = 0, x2 = 0, y1 = 0, y2 = 0;
	static biquad made(int kind, double hz, double q, int rate) {
		const double w = TAU * hz / rate, alpha = std::sin(w) / (2 * q), c = std::cos(w);
		biquad f;
		double a0 = 1 + alpha;
		if (kind == 0) {   /* low pass */
			f.b0 = (1 - c) / 2;
			f.b1 = 1 - c;
			f.b2 = (1 - c) / 2;
		} else if (kind == 1) {   /* high pass */
			f.b0 = (1 + c) / 2;
			f.b1 = -(1 + c);
			f.b2 = (1 + c) / 2;
		} else {   /* band pass, 0 dB at its peak */
			f.b0 = alpha;
			f.b1 = 0;
			f.b2 = -alpha;
		}
		f.a1 = -2 * c;
		f.a2 = 1 - alpha;
		f.b0 /= a0;
		f.b1 /= a0;
		f.b2 /= a0;
		f.a1 /= a0;
		f.a2 /= a0;
		return f;
	}
	double run(double x) {
		const double y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
		x2 = x1;
		x1 = x;
		y2 = y1;
		y1 = y;
		return y;
	}
};

/* Where a part is expected on a step, before anything is heard: four on
 * the floor, or a broken beat, blended by `broken`. */
float expected(int part, int step, float broken) {
	if (part == SNURRA_DRUM_KICK) {
		const float floor = step % 4 == 0 ? 1.0f : 0.05f;
		float off = 0.05f;
		switch (step) {
		case 0: off = 1.0f; break;
		case 10: off = 0.85f; break;
		case 7: off = 0.6f; break;
		case 14: off = 0.4f; break;
		case 3: off = 0.3f; break;
		case 8: off = 0.2f; break;
		default: break;
		}
		return (1 - broken) * floor + broken * off;
	}
	if (part == SNURRA_DRUM_SNARE) {
		if (step == 4 || step == 12) return 1.0f;
		if (step == 15 || step == 9) return 0.05f + 0.3f * broken;
		return 0.05f;
	}
	return step % 4 == 2 ? 1.0f : step % 2 == 0 ? 0.6f : 0.35f;
}

/* The patterns, each part's leaning on each sixteenth of the bar as a
 * line of sixteen: X sure, x likely, o possible, . rare, - hardly. Busy
 * takes in X alone at none, X and x at the default, everything but - at
 * its most, the hats every sixteenth. The first, the follower's own, is
 * `expected` above and has no line. */
constexpr const char *PATTERNS[SNURRA_DRUM_PATTERNS][SNURRA_DRUM_PARTS] = {
	{ nullptr, nullptr, nullptr },
	/* house */
	{ "X---X---X---X-.-", "----X-------X--.", ".oXo.oXo.oXo.oXo" },
	/* breakbeat: the amen's kick 1, 1&, 3&, 3e&; snare 2, 2a, 3e, 4, 4a */
	{ "X-x-------Xo---.", "----X--x-x--X--o", "XoXoXoXoXoXoXoXo" },
	/* garage */
	{ "X------o--X----.", "----X-------X---", "..Xo..Xo..Xo..Xo" },
	/* half time */
	{ "X--.------o-----", "--------X------.", "X.x.X.x.X.x.X.x." },
	/* trap */
	{ "X--.---x--x---.-", "--------X-------", "XxXxXxXxXxXxXxXx" },
	/* son clave 3-2: 1, 1a, 2&, 3&, 4 */
	{ "X-----o-X-----o-", "X--X--X---X-X---", "X.XoX.XoX.XoX.Xo" },
	/* dembow */
	{ "X---X---X---X---", "---X--X----X--X-", "..o...o...o...o." },
	/* drum'n'bass */
	{ "X------.--Xo----", "----X-------X--o", "XoXoXoXoXoXoXoXo" },
	/* rock */
	{ "X------.X-x-----", "----X-------X---", "X.X.X.X.X.X.X.X." },
};

float leaning(char said) {
	switch (said) {
	case 'X': return 1.0f;
	case 'x': return 0.7f;
	case 'o': return 0.4f;
	case '.': return 0.15f;
	default: return 0.03f;
	}
}
}

float snurra_drum_leaning(int pattern, int part, int step) {
	if (pattern <= SNURRA_DRUM_OWN || pattern >= SNURRA_DRUM_PATTERNS || part < 0 || part >= SNURRA_DRUM_PARTS || step < 0 || step > 15) return 0;
	return leaning(PATTERNS[pattern][part][step]);
}

snurra_drum_beat snurra_drum_hear(const float *stereo, int64_t frames, int rate) {
	snurra_drum_beat beat;
	if (!stereo || frames <= 0 || rate <= 0) return beat;
	/* The kick below 100 Hz, four poles, under a snare's body at some
	 * 180; the snare about 2.5 kHz; the hats above 8 kHz, four poles. */
	biquad kick[2] = { biquad::made(0, 100, 0.707, rate), biquad::made(0, 100, 0.707, rate) };
	biquad snare[2] = { biquad::made(2, 2500, 0.8, rate), biquad::made(2, 2500, 0.8, rate) };
	biquad hat[2] = { biquad::made(1, 8000, 0.707, rate), biquad::made(1, 8000, 0.707, rate) };
	/* Each sixteenth in eight blocks; a part's level on it is its loudest
	 * block's, so a hit counts at its attack rather than spread over the
	 * sixteenth's ringing. */
	constexpr int BLOCKS = 32;
	std::array<std::array<double, BLOCKS>, SNURRA_DRUM_PARTS> power{};
	std::array<double, BLOCKS> count{};
	for (int64_t i = 0; i < frames; ++i) {
		const double in = 0.5 * (double(stereo[2 * i]) + double(stereo[2 * i + 1]));
		const double low = kick[1].run(kick[0].run(in));
		const double mid = snare[1].run(snare[0].run(in));
		const double high = hat[1].run(hat[0].run(in));
		const size_t block = size_t(std::min<int64_t>(BLOCKS - 1, i * BLOCKS / frames));
		power[SNURRA_DRUM_KICK][block] += low * low;
		power[SNURRA_DRUM_SNARE][block] += mid * mid;
		power[SNURRA_DRUM_HAT][block] += high * high;
		count[block] += 1;
	}
	for (int block = 0; block < BLOCKS; ++block) {
		const double n = std::max(1.0, count[size_t(block)]);
		const size_t q = size_t(block * 4 / BLOCKS);
		const double low = std::sqrt(power[SNURRA_DRUM_KICK][size_t(block)] / n);
		const double mid = std::sqrt(power[SNURRA_DRUM_SNARE][size_t(block)] / n);
		/* A snare's noise reaches the hats' band as well, a hat's hardly
		 * the snare's: the hats are what is above 8 kHz beyond what the
		 * snare's band would bring there. */
		const double high = std::max(0.0, std::sqrt(power[SNURRA_DRUM_HAT][size_t(block)] / n) - 3 * mid);
		const double levels[SNURRA_DRUM_PARTS] = { low, mid, high };
		for (int part = 0; part < SNURRA_DRUM_PARTS; ++part) {
			float &kept = beat.band[size_t(part)][q];
			kept = std::max(kept, float(levels[part]));
			beat.fine[size_t(part)][size_t(block)] = float(levels[part]);
			beat.heard = beat.heard || levels[part] > 1e-5;
		}
	}
	return beat;
}

void snurra_drum_composer::renew(lean_t &lean, float share) {
	std::uniform_real_distribution<float> any(0.0f, 1.0f);
	for (std::array<float, 16> &part : lean)
		for (float &one : part)
			if (share >= 1 || any(m_random) < share) one = any(m_random);
}

snurra_drum_bar snurra_drum_composer::compose(const snurra_drum_beat beats[4], const snurra_drum_params &asked, int64_t bar) {
	const int phrase = asked.phrase >= 4 ? 4 : asked.phrase >= 2 ? 2 : 1;
	const int at = int(((bar % phrase) + phrase) % phrase);
	const float memory = std::clamp(asked.memory, 0.0f, 1.0f);
	/* A pattern kept, renewed at a phrase's start by 1 - memory; each bar
	 * changes it a little by the same, for itself alone. */
	if (at == 0 && (!m_made[0] || snurra_riff_renewed(m_random, bar, phrase, memory, 1 - memory))) {
		for (int b = 0; b < 4; ++b) {
			renew(m_leans[size_t(b)], 1);
			m_made[size_t(b)] = true;
		}
	}
	if (!m_made[size_t(at)]) {
		renew(m_leans[size_t(at)], 1);
		m_made[size_t(at)] = true;
	}
	lean_t lean = m_leans[size_t(at)];
	renew(lean, (1 - memory) * 0.3f);

	/* What the track's drums do, each part against its own in the bar:
	 * 0 its quietest step, 1 its loudest; nothing where the part barely
	 * moves. */
	std::array<std::array<float, 16>, SNURRA_DRUM_PARTS> heard{};
	for (int part = 0; part < SNURRA_DRUM_PARTS; ++part) {
		float most = 0, least = 1e9f;
		for (int s = 0; s < 16; ++s) {
			const float v = beats[s / 4].band[size_t(part)][size_t(s % 4)];
			most = std::max(most, v);
			least = std::min(least, v);
		}
		if (most < 1e-4f || most < 1.5f * least) continue;
		for (int s = 0; s < 16; ++s)
			heard[size_t(part)][size_t(s)] = (beats[s / 4].band[size_t(part)][size_t(s % 4)] - least) / (most - least);
	}

	const float follow = std::clamp(asked.follow, 0.0f, 1.0f), space = std::clamp(asked.space, 0.0f, 1.0f);
	const float broken = std::clamp(asked.broken, 0.0f, 1.0f), density = std::clamp(asked.density, 0.0f, 1.0f);
	const int pattern = asked.pattern > SNURRA_DRUM_OWN && asked.pattern < SNURRA_DRUM_PATTERNS ? asked.pattern : int(SNURRA_DRUM_OWN);
	int wanted[SNURRA_DRUM_PARTS] = { int(std::lround(1 + density * 7)), int(std::lround(1 + density * 3)), int(std::lround(density * 16)) };
	if (pattern != SNURRA_DRUM_OWN) {
		/* As many as the pattern leans to at least the busyness's mark:
		 * the sure steps alone at none, every one but the hardly at its
		 * most -- the hats every sixteenth. */
		const float mark = 0.85f - 0.9f * density;
		for (int part = 0; part < SNURRA_DRUM_PARTS; ++part) {
			const float least = part == SNURRA_DRUM_HAT ? mark : std::max(0.1f, mark);
			wanted[part] = 0;
			for (int s = 0; s < 16; ++s) wanted[part] += snurra_drum_leaning(pattern, part, s) >= least;
		}
	}
	snurra_drum_bar made{};
	for (int part = 0; part < SNURRA_DRUM_PARTS; ++part) {
		std::array<float, 16> weight{};
		for (int s = 0; s < 16; ++s) {
			const float h = heard[size_t(part)][size_t(s)];
			float own = expected(part, s, broken);
			/* A pattern's own leaning, its kicks pulled toward the broken
			 * beat's as far as broken is turned. */
			if (pattern != SNURRA_DRUM_OWN) {
				own = snurra_drum_leaning(pattern, part, s);
				if (part == SNURRA_DRUM_KICK) own = (1 - broken) * own + broken * expected(part, s, 1);
			}
			weight[size_t(s)] = ((1 - follow) * own + follow * h) * (1 - space * h) + 0.12f * lean[size_t(part)][size_t(s)];
		}
		std::array<int, 16> order{};
		std::iota(order.begin(), order.end(), 0);
		std::stable_sort(order.begin(), order.end(), [&weight](int a, int b) { return weight[size_t(a)] > weight[size_t(b)]; });
		for (int i = 0; i < wanted[part]; ++i) {
			const int s = order[size_t(i)];
			/* Space takes steps away: none where only the leaning is left. */
			if (weight[size_t(s)] < 0.2f * space) break;
			float velocity = 0.85f;
			if (part == SNURRA_DRUM_KICK && s % 4 == 0) velocity = 1.0f;
			if (part == SNURRA_DRUM_SNARE) velocity = 0.9f;
			if (part == SNURRA_DRUM_HAT) velocity = s % 4 == 2 ? 0.8f : 0.55f;
			/* The clave on the snare's rim: lighter, a click. */
			if (part == SNURRA_DRUM_SNARE && pattern == SNURRA_DRUM_CLAVE && snurra_drum_leaning(pattern, part, s) >= 1) velocity = 0.65f;
			made[size_t(s)].velocity[size_t(part)] = velocity;
		}
	}
	/* Trap's hat rolls: on the off sixteenths and the bar's last beat,
	 * where the pattern leans to them -- more of them as it is busier --
	 * a pair of 32nds, a triplet or four, by the same leaning. */
	if (pattern == SNURRA_DRUM_TRAP) {
		for (int s : { 3, 7, 11, 13, 14, 15 }) {
			const float draw = lean[SNURRA_DRUM_HAT][size_t(s)];
			if (made[size_t(s)].velocity[SNURRA_DRUM_HAT] <= 0 || draw >= 0.12f + 0.4f * density) continue;
			made[size_t(s)].roll = draw < 0.05f ? 4 : draw < 0.15f ? 3 : 2;
		}
	}
	/* Ghost notes: quiet snares on off sixteenths, where the pattern
	 * leans, away from the snares already there. */
	const float ghost = std::clamp(asked.ghost, 0.0f, 1.0f);
	for (int s = 1; s < 16; s += 2) {
		const bool near = made[size_t(s)].velocity[SNURRA_DRUM_SNARE] > 0 || made[size_t((s + 15) % 16)].velocity[SNURRA_DRUM_SNARE] > 0.5f
		                  || made[size_t((s + 1) % 16)].velocity[SNURRA_DRUM_SNARE] > 0.5f;
		if (!near && lean[SNURRA_DRUM_SNARE][size_t(s)] < ghost * 0.45f) made[size_t(s)].velocity[SNURRA_DRUM_SNARE] = 0.3f;
	}
	/* A fill on the phrase's last bar: snares on every sixteenth of its
	 * end, rising, a kick where it starts. */
	const float fill = std::clamp(asked.fill, 0.0f, 1.0f);
	if (at == phrase - 1 && fill > 0.05f) {
		const int from = 16 - std::max(2, int(std::lround(fill * 8)));
		for (int s = from; s < 16; ++s) {
			made[size_t(s)].velocity[SNURRA_DRUM_SNARE] = 0.5f + 0.5f * float(s - from + 1) / float(16 - from);
			made[size_t(s)].velocity[SNURRA_DRUM_HAT] = 0;
			made[size_t(s)].roll = 0;
		}
		made[size_t(from)].velocity[SNURRA_DRUM_KICK] = 1.0f;
	}
	return made;
}

/* ---- the voice ---------------------------------------------------------- */

float snurra_drum_voice::white() {
	m_noise = m_noise * 1664525u + 1013904223u;
	return float(int32_t(m_noise)) / 2147483648.0f;
}

void snurra_drum_voice::hit(snurra_drum_part part, float velocity, const snurra_sample *sample) {
	if (part < 0 || part >= SNURRA_DRUM_PARTS || velocity <= 0) return;
	part_t &one = m_parts[size_t(part)];
	one.at = 0;
	one.velocity = std::min(velocity, 1.0f);
	one.phase = 0;
	one.phase2 = 0;
	one.state = one.state2 = 0;
	one.sample = sample && sample->rate > 0 && !sample->frames.empty() ? sample : nullptr;
	one.sample_at = 0;
}

bool snurra_drum_voice::sounding() const {
	return std::any_of(m_parts.begin(), m_parts.end(), [](const part_t &one) { return one.at >= 0; });
}

/* The pads' own sounds (fx.cpp, snurra_fx's voice), at `tone`. */
void snurra_drum_voice::render_add(float *out, int frames, int rate, const snurra_drum_params &sound) {
	if (rate <= 0) return;
	const float pitch = std::clamp(sound.tone, 0.5f, 2.0f);
	const float level = std::clamp(sound.level, 0.0f, 1.0f);
	const float clap = std::clamp(sound.clap, 0.0f, 1.0f);
	const float gains[SNURRA_DRUM_PARTS] = { std::clamp(sound.kick, 0.0f, 1.0f), std::clamp(sound.snare, 0.0f, 1.0f), std::clamp(sound.hat, 0.0f, 1.0f) };
	const float bright = float(std::exp(-TAU * std::min(1000.0 * pitch, 0.4 * rate) / rate));
	const float above = float(std::exp(-TAU * std::min(7000.0 * pitch, 0.4 * rate) / rate));
	const double second = 1.0 / rate;
	const int kit = std::clamp(sound.kit, 0, SNURRA_DRUM_KITS - 1);
	/* The 808's kick booms on well past the others' half second. */
	const double longest = kit == SNURRA_DRUM_KIT_808 ? 2.0 : kit == SNURRA_DRUM_KIT_ELECTRO ? 0.5 : 0.6;
	for (int p = 0; p < SNURRA_DRUM_PARTS; ++p) {
		part_t &one = m_parts[size_t(p)];
		if (one.at < 0) continue;
		const float gain = level * gains[p] * one.velocity;
		/* One's own: through to its end at the tone, between its frames. */
		if (one.sample) {
			const snurra_sample &sample = *one.sample;
			const int64_t length = int64_t(sample.frames.size() / 2);
			const double step = double(pitch) * sample.rate / rate;
			for (int i = 0; i < frames; ++i, one.sample_at += step) {
				const int64_t at = int64_t(one.sample_at);
				if (at >= length) {
					one.at = -1;
					one.sample = nullptr;
					break;
				}
				const float t = float(one.sample_at - double(at));
				for (int side = 0; side < 2; ++side) {
					const float x = sample.frames[size_t(2 * at + side)];
					const float y = at + 1 < length ? sample.frames[size_t(2 * at + 2 + side)] : 0.0f;
					out[2 * i + side] += gain * (x + (y - x) * t);
				}
			}
			continue;
		}
		for (int i = 0; i < frames; ++i, one.at += second) {
			const double t = one.at;
			if (t > longest) {
				one.at = -1;
				break;
			}
			const float v = kit == SNURRA_DRUM_KIT_ELECTRO ? pads_hit(p, one, t, pitch, clap, bright, above, rate)
			                                            : kit_hit(kit, p, one, t, pitch, clap, rate);
			out[2 * i] += gain * v;
			out[2 * i + 1] += gain * v;
		}
	}
}

/* The drum pads' own, as they were the follower's only kit. */
float snurra_drum_voice::pads_hit(int p, part_t &one, double t, float pitch, float clap, float bright, float above, int rate) {
	if (p == SNURRA_DRUM_KICK) {
		const double hz = pitch * (50 + 100 * std::exp(-t / 0.04));
		one.phase = float(std::fmod(one.phase + hz / rate, 1.0));
		return float(0.9 * std::exp(-t / 0.25) * std::sin(TAU * one.phase));
	}
	if (p == SNURRA_DRUM_SNARE) {
		one.phase = float(std::fmod(one.phase + pitch * 180.0 / rate, 1.0));
		const float hiss = white();
		one.state = bright * one.state + (1 - bright) * hiss;
		const float snare = float(0.4 * std::exp(-t / 0.08) * std::sin(TAU * one.phase) + 0.5 * std::exp(-t / 0.15) * (hiss - one.state));
		const double burst = t < 0.03 ? std::exp(-std::fmod(t, 0.01) / 0.003) : std::exp(-(t - 0.03) / 0.12);
		const float clapped = float(0.6 * burst * (hiss - one.state));
		return (1 - clap) * snare + clap * clapped;
	}
	const float hiss = white();
	one.state = above * one.state + (1 - above) * hiss;
	return float(0.4 * std::exp(-t / 0.04) * (hiss - one.state));
}

namespace {
/* A one-pole low pass's coefficient for `hz`. */
float pole(double hz, int rate) { return float(std::exp(-TAU * std::min(hz, 0.45 * rate) / rate)); }
}

/* The other kits, each part its own way; `pitch` moves them all. */
float snurra_drum_voice::kit_hit(int kit, int p, part_t &one, double t, float pitch, float clap, int rate) {
	if (p == SNURRA_DRUM_KICK) {
		double hz, length, sweep, from;
		float click = 0;
		if (kit == SNURRA_DRUM_KIT_808) {
			from = 110, hz = 46, sweep = 0.03, length = 0.7;
		} else if (kit == SNURRA_DRUM_KIT_909) {
			from = 230, hz = 55, sweep = 0.018, length = 0.28;
			click = float(0.5 * std::exp(-t / 0.003));
		} else {
			from = 140, hz = 58, sweep = 0.025, length = 0.17;
			click = float(0.3 * std::exp(-t / 0.006));
		}
		const double now = pitch * (hz + (from - hz) * std::exp(-t / sweep));
		one.phase = float(std::fmod(one.phase + now / rate, 1.0));
		float v = float(std::exp(-t / length) * std::sin(TAU * one.phase));
		/* The beater: a click of noise, low passed for the dusty kit. */
		if (click > 0) {
			const float hiss = white();
			const float k = pole(kit == SNURRA_DRUM_KIT_909 ? 6000.0 : 2500.0, rate);
			one.state = k * one.state + (1 - k) * hiss;
			v += click * one.state;
		}
		/* The dusty kit's thump: rounded into overtones. */
		return kit == SNURRA_DRUM_KIT_BOOM_BAP ? 0.95f * std::tanh(1.8f * v) : 0.9f * v;
	}
	if (p == SNURRA_DRUM_SNARE) {
		const float hiss = white();
		if (kit == SNURRA_DRUM_KIT_808) {
			/* A clap: three quick bursts and a tail, band passed near
			 * 1.2 kHz; `clap` here is how much snare drum is under it. */
			const float k = pole(pitch * 1200.0, rate), k2 = pole(pitch * 4000.0, rate);
			one.state = k * one.state + (1 - k) * hiss;
			one.state2 = k2 * one.state2 + (1 - k2) * hiss;
			const float band = one.state2 - one.state;
			const double burst = t < 0.03 ? std::exp(-std::fmod(t, 0.01) / 0.002) : std::exp(-(t - 0.03) / 0.18);
			one.phase = float(std::fmod(one.phase + pitch * 160.0 / rate, 1.0));
			const float drum = float(std::exp(-t / 0.06) * std::sin(TAU * one.phase));
			return float(1.6 * burst) * band + (1 - clap) * 0.35f * drum;
		}
		if (kit == SNURRA_DRUM_KIT_909) {
			one.phase = float(std::fmod(one.phase + pitch * 190.0 / rate, 1.0));
			one.phase2 = float(std::fmod(one.phase2 + pitch * 330.0 / rate, 1.0));
			const float tones = float(std::exp(-t / 0.06) * (0.35 * std::sin(TAU * one.phase) + 0.2 * std::sin(TAU * one.phase2)));
			const float k = pole(pitch * 2000.0, rate);
			one.state = k * one.state + (1 - k) * hiss;
			const float rattle = float(0.55 * std::exp(-t / (0.12 + 0.1 * clap)) * (hiss - one.state));
			return tones + rattle;
		}
		/* Dusty: a fat body near 200 Hz and noise low passed, so dark. */
		one.phase = float(std::fmod(one.phase + pitch * (185 + 40 * std::exp(-t / 0.01)) / rate, 1.0));
		const float k = pole(pitch * 5000.0, rate), k2 = pole(pitch * 400.0, rate);
		one.state = k * one.state + (1 - k) * hiss;
		one.state2 = k2 * one.state2 + (1 - k2) * one.state;
		const float body = float(0.5 * std::exp(-t / 0.07) * std::sin(TAU * one.phase));
		const float crack = float((0.7 + 0.5 * clap) * std::exp(-t / 0.16) * (one.state - one.state2));
		return std::tanh(1.4f * (body + crack)) * 0.8f;
	}
	/* The hat. */
	if (kit == SNURRA_DRUM_KIT_808) {
		/* Six squares out of tune with each other, high passed: metal. */
		static const float HZ[6] = { 205.3f, 304.4f, 369.6f, 522.7f, 540.0f, 800.0f };
		float sum = 0;
		for (size_t n = 0; n < one.metal.size(); ++n) {
			one.metal[n] = float(std::fmod(one.metal[n] + pitch * HZ[n] * 1.7 / rate, 1.0));
			sum += one.metal[n] < 0.5f ? 1.0f : -1.0f;
		}
		const float k = pole(pitch * 7000.0, rate);
		one.state = k * one.state + (1 - k) * sum;
		return float(0.08 * std::exp(-t / 0.035)) * (sum - one.state);
	}
	const float hiss = white();
	if (kit == SNURRA_DRUM_KIT_909) {
		const float k = pole(pitch * 8000.0, rate);
		one.state = k * one.state + (1 - k) * hiss;
		return float(0.45 * std::exp(-t / 0.06)) * (hiss - one.state);
	}
	/* Dusty: band passed near 6 kHz, soft and short. */
	const float k = pole(pitch * 5000.0, rate), k2 = pole(pitch * 9000.0, rate);
	one.state = k * one.state + (1 - k) * hiss;
	one.state2 = k2 * one.state2 + (1 - k2) * hiss;
	return float(0.5 * std::exp(-t / 0.03)) * (one.state2 - one.state);
}

/* ---- the live follower -------------------------------------------------- */

namespace {
/* A sixteenth in a word: each part's velocity in 255ths, a byte each,
 * and the hat's roll in the last, where there is a hat to roll. */
uint32_t pack(const snurra_drum_step &step) {
	uint32_t word = 0;
	for (int part = 0; part < SNURRA_DRUM_PARTS; ++part)
		word |= uint32_t(std::lround(std::clamp(step.velocity[size_t(part)], 0.0f, 1.0f) * 255)) << (8 * part);
	if (step.roll > 1 && (word >> (8 * SNURRA_DRUM_HAT) & 255u)) word |= uint32_t(std::min(step.roll, 8)) << 24;
	return word;
}

snurra_drum_step unpack(uint32_t word) {
	snurra_drum_step step;
	for (int part = 0; part < SNURRA_DRUM_PARTS; ++part) step.velocity[size_t(part)] = float(word >> (8 * part) & 255u) / 255.0f;
	step.roll = int(word >> 24 & 255u);
	return step;
}
}

snurra_drum_follower::snurra_drum_follower(uint32_t seed) : snurra_follower("drums", false), m_composer(seed) {
	set_params(snurra_drum_params());
	start();
}

snurra_drum_follower::~snurra_drum_follower() {
	stop();
}

void snurra_drum_follower::set_params(const snurra_drum_params &asked) {
	{
		std::lock_guard<std::mutex> hold(lock());
		m_params = asked;
		asked_again();
	}
	m_tone.store(asked.tone, std::memory_order_relaxed);
	m_clap.store(asked.clap, std::memory_order_relaxed);
	m_kick.store(asked.kick, std::memory_order_relaxed);
	m_snare.store(asked.snare, std::memory_order_relaxed);
	m_hat.store(asked.hat, std::memory_order_relaxed);
	m_level.store(asked.level, std::memory_order_relaxed);
	m_kit.store(std::clamp(asked.kit, 0, SNURRA_DRUM_KITS - 1), std::memory_order_relaxed);
	m_swing.store(asked.swing, std::memory_order_relaxed);
	wake();
}

snurra_drum_params snurra_drum_follower::params() const {
	std::lock_guard<std::mutex> hold(lock());
	return m_params;
}

void snurra_drum_follower::take_asked() {
	m_asked = m_params;
}

bool snurra_drum_follower::hits_of(int64_t bar, snurra_drum_bar &hits) const {
	std::array<uint32_t, 16> words;
	if (!words_of(bar, words)) return false;
	for (int s = 0; s < 16; ++s) hits[size_t(s)] = unpack(words[size_t(s)]);
	return true;
}

void snurra_drum_follower::forget() {
	m_heard.clear();
	std::lock_guard<std::mutex> hold(lock());
	m_seen.clear();
	m_seen_most.fill(0);
}

/* Where the drums hit, from their stem where there is one. */
void snurra_drum_follower::hear(int64_t index, const float *mix, int64_t frames, const float *stem, int64_t stem_frames, int rate) {
	const snurra_drum_beat heard = stem && stem_frames > 0 ? snurra_drum_hear(stem, stem_frames, rate) : frames > 0 ? snurra_drum_hear(mix, frames, rate) : snurra_drum_beat();
	m_heard[index] = heard;
	std::lock_guard<std::mutex> hold(lock());
	m_seen[index] = heard.fine;
	while (m_seen.size() > 64) m_seen.erase(index > m_seen.begin()->first + 32 ? m_seen.begin() : std::prev(m_seen.end()));
	for (size_t part = 0; part < SNURRA_DRUM_PARTS; ++part)
		for (float one : heard.fine[part]) m_seen_most[part] = std::max(m_seen_most[part], one);
}

std::vector<QString> snurra_drum_follower::rows() const {
	return { QCoreApplication::translate("snurra_drum_follower", "hat"), QCoreApplication::translate("snurra_drum_follower", "snare"), QCoreApplication::translate("snurra_drum_follower", "kick") };
}

void snurra_drum_follower::row(int at, int64_t bar, row_t &shown) const {
	shown = {};
	snurra_drum_bar hits;
	if (at < 0 || at > 2 || !hits_of(bar, hits)) return;
	const size_t part = at == 0 ? SNURRA_DRUM_HAT : at == 1 ? SNURRA_DRUM_SNARE : SNURRA_DRUM_KICK;
	shown.known = true;
	for (size_t s = 0; s < 16; ++s) shown.plays[s] = hits[s].velocity[part];
	std::lock_guard<std::mutex> hold(lock());
	if (m_seen_most[part] <= 0) return;
	for (int b = 0; b < 4; ++b)
		if (const auto known = m_seen.find(4 * bar + b); known != m_seen.end())
			for (size_t i = 0; i < 32; ++i) shown.heard[size_t(32 * b) + i] = known->second[part][i] / m_seen_most[part];
}

std::array<uint32_t, 16> snurra_drum_follower::compose(int64_t bar, const lead_t &lead) {
	std::array<uint32_t, 16> words{};
	if (m_asked.written) {
		/* The person's bar, as written; the composer and what it keeps
		 * left as they were, for when it is let go. */
		for (int s = 0; s < 16; ++s) words[size_t(s)] = pack(m_asked.steps[size_t(s)]);
		return words;
	}
	snurra_drum_beat beats[4];
	/* The track's drums as far as their stem is up. */
	const float up = std::clamp(lead.stem_level(QStringLiteral("drums")), 0.0f, 1.0f);
	for (int b = 0; b < 4; ++b) {
		auto known = m_heard.find(4 * bar + b);
		if (known != m_heard.end()) beats[b] = known->second;
		for (std::array<float, 4> &band : beats[b].band)
			for (float &one : band) one *= up;
	}
	const snurra_drum_bar hits = m_composer.compose(beats, m_asked, bar);
	for (int s = 0; s < 16; ++s) words[size_t(s)] = pack(hits[size_t(s)]);
	return words;
}

void snurra_drum_follower::set_sample(snurra_drum_part part, const std::shared_ptr<const snurra_sample> &sample) {
	if (part < 0 || part >= SNURRA_DRUM_PARTS || sample.get() == m_samples[size_t(part)].load(std::memory_order_relaxed)) return;
	if (sample && std::find(m_samples_kept.begin(), m_samples_kept.end(), sample) == m_samples_kept.end()) m_samples_kept.push_back(sample);
	m_samples[size_t(part)].store(sample.get(), std::memory_order_release);
}

void snurra_drum_follower::hit_all(uint32_t word) {
	const snurra_drum_step hits = unpack(word);
	for (int part = 0; part < SNURRA_DRUM_PARTS; ++part)
		m_voice.hit(snurra_drum_part(part), hits.velocity[size_t(part)], m_samples[size_t(part)].load(std::memory_order_acquire));
}

void snurra_drum_follower::fill_in(int64_t, const lead_t &, const snurra_fill &fill, const std::array<uint32_t, 16> *, std::array<uint32_t, 16> &words) {
	snurra_drum_bar bar;
	for (size_t s = 0; s < 16; ++s) bar[s] = unpack(words[s]);
	snurra_fill_drums(bar, fill);
	for (size_t s = 0; s < 16; ++s) words[s] = pack(bar[s]);
}

void snurra_drum_follower::land(int64_t, const lead_t &, std::array<uint32_t, 16> &words) {
	snurra_drum_bar bar;
	for (size_t s = 0; s < 16; ++s) bar[s] = unpack(words[s]);
	snurra_land_drums(bar);
	for (size_t s = 0; s < 16; ++s) words[s] = pack(bar[s]);
}

void snurra_drum_follower::arrange(snurra_playing playing, std::array<uint32_t, 16> &words) {
	snurra_drum_bar bar;
	for (size_t s = 0; s < 16; ++s) bar[s] = unpack(words[s]);
	snurra_arrange_drums(bar, playing);
	for (size_t s = 0; s < 16; ++s) words[s] = pack(bar[s]);
}

/* An off sixteenth's hits come late by the swing, a third of a sixteenth
 * at the most: a triplet's shuffle. */
void snurra_drum_follower::begin_step(int64_t step, uint32_t word, int, int) {
	m_pending = 0;
	m_roll_left = 0;
	if (!word) return;
	const float swing = std::clamp(m_swing.load(std::memory_order_relaxed), 0.0f, 1.0f);
	const double start = (step & 1) && swing > 0 ? double(step) + swing / 3.0 : double(step);
	/* A roll: the hats after the first evenly through what is left of
	 * the sixteenth, each a little harder, into the next. */
	const snurra_drum_step hits = unpack(word);
	if (hits.roll > 1 && hits.velocity[SNURRA_DRUM_HAT] > 0) {
		m_roll_left = hits.roll - 1;
		m_roll_every = (double(step) + 1 - start) / hits.roll;
		m_roll_due = start + m_roll_every;
		m_roll_velocity = hits.velocity[SNURRA_DRUM_HAT];
	}
	if (start > double(step)) {
		m_pending = word;
		m_due = start;
		return;
	}
	hit_all(word);
}

double snurra_drum_follower::act(double at, int) {
	if (m_pending && at >= m_due) {
		hit_all(m_pending);
		m_pending = 0;
	}
	while (!m_pending && m_roll_left > 0 && at >= m_roll_due) {
		m_roll_velocity = std::min(1.0f, m_roll_velocity * 1.08f);
		m_voice.hit(SNURRA_DRUM_HAT, m_roll_velocity, m_samples[SNURRA_DRUM_HAT].load(std::memory_order_acquire));
		--m_roll_left;
		m_roll_due += m_roll_every;
	}
	if (m_pending) return m_due;
	return m_roll_left > 0 ? m_roll_due : NEVER;
}

void snurra_drum_follower::strike(snurra_drum_part part, float velocity) {
	if (part < 0 || part >= SNURRA_DRUM_PARTS) return;
	m_struck[size_t(part)].store(std::clamp(velocity, 0.0f, 1.0f), std::memory_order_relaxed);
}

void snurra_drum_follower::sound(float *out, int frames, int rate) {
	for (int part = 0; part < SNURRA_DRUM_PARTS; ++part)
		if (m_struck[size_t(part)].load(std::memory_order_relaxed) > 0)
			m_voice.hit(snurra_drum_part(part), m_struck[size_t(part)].exchange(0, std::memory_order_relaxed), m_samples[size_t(part)].load(std::memory_order_acquire));
	snurra_drum_params sound;
	sound.tone = m_tone.load(std::memory_order_relaxed);
	sound.clap = m_clap.load(std::memory_order_relaxed);
	sound.kick = m_kick.load(std::memory_order_relaxed);
	sound.snare = m_snare.load(std::memory_order_relaxed);
	sound.hat = m_hat.load(std::memory_order_relaxed);
	sound.level = m_level.load(std::memory_order_relaxed);
	sound.kit = m_kit.load(std::memory_order_relaxed);
	m_voice.render_add(out, frames, rate, sound);
}
