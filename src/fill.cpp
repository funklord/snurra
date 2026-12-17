#include "snurra/fill.h"

#include <algorithm>
#include <cmath>

namespace {
/* What was struck before the fill ends as it begins. */
template <typename bar_t> void cut_at(bar_t &bar, int from) {
	for (int s = 0; s < from; ++s)
		if (bar[size_t(s)].on) bar[size_t(s)].steps = std::min(bar[size_t(s)].steps, float(from - s));
	for (int s = from; s < 16; ++s) bar[size_t(s)] = {};
}

/* The bar's chord at `step`: the last struck by then, else the first of
 * those after; not on where the bar has none. */
template <typename bar_t> auto voiced_at(const bar_t &bar, int step) {
	for (int s = step; s >= 0; --s)
		if (bar[size_t(s)].on) return bar[size_t(s)];
	for (int s = step + 1; s < 16; ++s)
		if (bar[size_t(s)].on) return bar[size_t(s)];
	return typename bar_t::value_type{};
}

/* How far through the half bar `step` is, for what rises: 0.5 to 1. */
float rise(int step) { return 0.5f + 0.5f * float(step - 8) / 7.0f; }

/* Stop-time's hits: three, three and two sixteenths apart. */
bool is_hit(int step) { return step == 8 || step == 11 || step == 14; }
/* With the last beat alone, two, an eighth apart. */
bool is_hit(int step, int from) { return from < 12 ? is_hit(step) : step == 12 || step == 14; }

/* The linear one's kicks and main snares; between them, quiet snares. */
bool is_kick(int step) { return step == 8 || step == 11 || step == 13; }
bool is_snare(int step) { return step == 10 || step == 12 || step == 14 || step == 15; }
}

int64_t snurra_fill_at(double beat, snurra_fill &fill) {
	const int64_t bar = int64_t(std::floor(beat / 4));
	const double in = beat - 4 * double(bar);
	fill.from = in > 2 && in <= 3 ? 12 : 8;
	return in > 3 ? bar + 1 : bar;
}

void snurra_fill_drums(snurra_drum_bar &bar, const snurra_fill &fill) {
	for (int s = fill.from; s < 16; ++s) {
		std::array<float, SNURRA_DRUM_PARTS> hit{};
		switch (fill.kind) {
		case SNURRA_FILL_HITS:
			if (is_hit(s, fill.from)) hit = { 1.0f, 0.95f, 0.0f };
			break;
		case SNURRA_FILL_BREAK:
			if (s >= 14) hit[SNURRA_DRUM_SNARE] = s == 14 ? 0.7f : 1.0f;
			break;
		case SNURRA_FILL_LINEAR:
			if (is_kick(s)) hit[SNURRA_DRUM_KICK] = 0.95f;
			else hit[SNURRA_DRUM_SNARE] = is_snare(s) ? 0.75f + 0.25f * rise(s) : 0.3f;
			break;
		default:
			/* Eighths, then sixteenths, louder all the way; the kick under
			 * the beats, so the floor is not lost. */
			if (s >= 12 || s % 2 == 0) hit[SNURRA_DRUM_SNARE] = rise(s);
			if (s % 4 == 0) hit[SNURRA_DRUM_KICK] = 0.85f;
			break;
		}
		bar[size_t(s)].velocity = hit;
	}
}

void snurra_fill_bass(snurra_bass_bar &bar, const snurra_fill &fill, int root, int next) {
	constexpr int LOWEST = 28;   /* E1 */
	cut_at(bar, fill.from);
	auto play = [&bar, &fill](int step, int pitch, float steps, float velocity) {
		if (step < fill.from) return;
		while (pitch < LOWEST) pitch += 12;
		snurra_bass_step &one = bar[size_t(step)];
		one.on = true;
		one.pitch = pitch;
		one.steps = steps;
		one.velocity = velocity;
	};
	switch (fill.kind) {
	case SNURRA_FILL_HITS:
		/* The beat's root with the band; the last on the next one's fifth
		 * below, which wants to go home. */
		for (int s = fill.from; s < 14; ++s)
			if (is_hit(s, fill.from)) play(s, root, 1, 1);
		play(14, next - 5, 1.5f, 1);
		break;
	case SNURRA_FILL_BREAK:
		play(14, next - 2, 1, 0.85f);
		play(15, next - 1, 1, 1);
		break;
	case SNURRA_FILL_LINEAR:
		play(8, root, 1.5f, 1);
		play(11, root + 12, 1, 0.9f);
		play(13, next - 5, 1.5f, 0.95f);
		play(15, next - 1, 1, 1);
		break;
	default:
		play(8, root, 3, 0.85f);
		play(12, next - 5, 1.8f, 0.9f);
		play(14, next - 2, 1, 0.95f);
		play(15, next - 1, 1, 1);
		break;
	}
}

void snurra_fill_chords(snurra_chord_bar &bar, const snurra_fill &fill) {
	const snurra_chord_bar was = bar;
	cut_at(bar, fill.from);
	auto play = [&](int step, float steps, float velocity) {
		if (step < fill.from) return;
		snurra_chord_step one = voiced_at(was, step);
		if (!one.on) return;
		one.steps = steps;
		one.velocity = velocity;
		bar[size_t(step)] = one;
	};
	switch (fill.kind) {
	case SNURRA_FILL_HITS:
		for (int s = fill.from; s < 16; ++s)
			if (is_hit(s, fill.from)) play(s, 1, 1);
		break;
	case SNURRA_FILL_BREAK: break;
	case SNURRA_FILL_LINEAR:
		play(10, 1, 0.8f);
		play(12, 1, 0.9f);
		play(14, 1.5f, 1);
		break;
	default:
		play(fill.from, float(14 - fill.from), 0.65f);
		play(14, 1.5f, 1);
		break;
	}
}

void snurra_fill_guitar(snurra_guitar_bar &bar, const snurra_fill &fill) {
	const snurra_guitar_bar was = bar;
	cut_at(bar, fill.from);
	/* The hand as ever: down on a beat's even sixteenths, up between. */
	auto play = [&](int step, bool dead, float steps, float velocity) {
		if (step < fill.from) return;
		snurra_guitar_step one = voiced_at(was, step);
		if (!one.on) return;
		one.dead = dead;
		one.up = step % 2 == 1;
		one.string = -1;   /* the whole chord, an arpeggio's too */
		one.steps = steps;
		one.velocity = velocity;
		bar[size_t(step)] = one;
	};
	switch (fill.kind) {
	case SNURRA_FILL_HITS:
		for (int s = fill.from; s < 16; ++s)
			if (is_hit(s, fill.from)) play(s, false, 1, 1);
		break;
	case SNURRA_FILL_BREAK:
		play(14, true, 0.5f, 0.75f);
		play(15, true, 0.5f, 1);
		break;
	case SNURRA_FILL_LINEAR:
		for (int s = fill.from; s < 16; ++s) play(s, !is_snare(s), is_snare(s) ? 1.0f : 0.5f, is_snare(s) ? 1.0f : 0.5f);
		break;
	default:
		for (int s = fill.from; s < 15; ++s) play(s, true, 0.5f, rise(s));
		play(15, false, 1, 1);
		break;
	}
}

void snurra_land_drums(snurra_drum_bar &bar) {
	bar[0].velocity[SNURRA_DRUM_KICK] = 1;
	bar[0].velocity[SNURRA_DRUM_HAT] = std::max(bar[0].velocity[SNURRA_DRUM_HAT], 0.9f);
}

void snurra_land_bass(snurra_bass_bar &bar, int root) {
	int next = 1;
	while (next < 16 && !bar[size_t(next)].on) ++next;
	if (!bar[0].on) bar[0].steps = std::min(3.0f, float(next));
	bar[0].on = true;
	bar[0].pitch = root;
	bar[0].velocity = 1;
	bar[0].glide = bar[0].ghost = false;
}

namespace {
template <typename bar_t> void land(bar_t &bar) {
	if (!bar[0].on) {
		auto one = voiced_at(bar, 0);
		if (!one.on) return;
		int next = 1;
		while (next < 16 && !bar[size_t(next)].on) ++next;
		one.steps = std::min(3.0f, float(next));
		bar[0] = one;
	}
	bar[0].velocity = 1;
}
}

void snurra_land_chords(snurra_chord_bar &bar) { land(bar); }

void snurra_land_guitar(snurra_guitar_bar &bar) {
	land(bar);
	bar[0].dead = bar[0].up = false;
	bar[0].string = -1;
}
