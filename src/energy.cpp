/*
 * How much energy a tune has (energy.h), from what was heard of it.
 */
#include "snurra/energy.h"

#include <QLoggingCategory>

#include <algorithm>
#include <cmath>

Q_LOGGING_CATEGORY(energy_log, "snurra.energy", QtInfoMsg)

namespace {
constexpr int BANDS = 27;
/* The year step's bands (year.cpp): the first below 200 Hz are the
 * kick's and the bass's, from the eighteenth up above 2.7 kHz. */
constexpr int LOW_BANDS = 4, HIGH_FROM = 17;

/* Where each measure is 0 and where 1, between them in a line: about the
 * tenth and the ninetieth of a hundred of the holder's tunes, widened a
 * little (project.md #energy), so a tune at the top of every measure is
 * a 10 and one at the bottom of each a 1. */
constexpr double LOUD_FROM = -20, LOUD_TO = -6;          /* LUFS */
constexpr double BUSY_FROM = 0.45, BUSY_TO = 0.95;        /* the mean change against the mean, by energy */
constexpr double STRIKE_FROM = 0.10, STRIKE_TO = 0.65;
constexpr double BRIGHT_FROM = -5.0, BRIGHT_TO = -1.5;     /* the log of the share above 2.7 kHz */
constexpr double CLEAR_FROM = 4, CLEAR_TO = 14;           /* the beat's clarity (beats.h) */
constexpr double PACE_FROM = 70, PACE_TO = 140;           /* BPM */

/* The weights, loudness first, as the research ranks what makes music
 * heard as energetic (project.md #energy). They sum to one. */
constexpr double W_LOUD = 0.30, W_BUSY = 0.20, W_STRIKE = 0.15, W_BRIGHT = 0.15, W_PACE = 0.20;

double between(double value, double from, double to) {
	return std::clamp((value - from) / (to - from), 0.0, 1.0);
}
}

snurra_energy_raw snurra_energy_raw_of(const snurra_bands_heard &bands) {
	snurra_energy_raw raw;
	if (!bands.known) return raw;
	double high = 0;
	for (int b = 0; b < BANDS; ++b) {
		/* The share of the whole, and the mean change from frame to frame
		 * against the band's own mean, both kept as logarithms. */
		const double share = std::exp(double(bands.raw[size_t(b)])), change = std::exp(double(bands.raw[size_t(3 * BANDS + b)]));
		raw.busy += share * change;
		if (b < LOW_BANDS) raw.strike += share * change;
		if (b >= HIGH_FROM) high += share;
	}
	raw.bright = std::log(high + 1e-9);
	return raw;
}

snurra_energy snurra_energy_of(const snurra_bands_heard &bands, double lufs, double bpm, double pulse) {
	snurra_energy found;
	if (!bands.known) return found;
	const snurra_energy_raw raw = snurra_energy_raw_of(bands);
	/* Silence is as low as it goes. */
	found.loud = std::isnan(lufs) ? 0.0f : float(between(lufs, LOUD_FROM, LOUD_TO));
	found.busy = float(between(raw.busy, BUSY_FROM, BUSY_TO));
	found.strike = float(between(raw.strike, STRIKE_FROM, STRIKE_TO));
	found.bright = float(between(raw.bright, BRIGHT_FROM, BRIGHT_TO));
	/* A tempo counts as far as a beat is heard: an ambient piece's
	 * detector may still say 120. */
	const double clear = pulse >= 0 ? between(pulse, CLEAR_FROM, CLEAR_TO) : 0.0;
	found.pace = bpm > 0 ? float(clear * between(bpm, PACE_FROM, PACE_TO)) : 0.0f;
	found.score = float(W_LOUD * found.loud + W_BUSY * found.busy + W_STRIKE * found.strike + W_BRIGHT * found.bright + W_PACE * found.pace);
	found.level = std::clamp(1 + int(std::lround(9 * double(found.score))), 1, 10);
	qCDebug(energy_log, "energy %d (%.3f): loud %.2f (%.1f LUFS), busy %.2f (%.3f), strike %.2f (%.3f), bright %.2f (%.2f), pace %.2f (%.1f BPM, pulse %.2f)", found.level,
	        double(found.score), double(found.loud), lufs, double(found.busy), raw.busy, double(found.strike), raw.strike, double(found.bright), raw.bright, double(found.pace), bpm, pulse);
	return found;
}
