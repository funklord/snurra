#ifndef SNURRA_ENERGY_H
#define SNURRA_ENERGY_H

#include "snurra/year.h"

/*
 * How much energy a tune has, 1 to 10 (project.md #energy): Mixed In Key's
 * scale, which Engine DJ and the rest read -- 1 to 3 a warm-up or a film's
 * calm, 5 to 6 a dance floor at ease, 8 to 10 its peak. Made from what the
 * full scan has heard already, no sound read again: how loud it is (the
 * hearing's LUFS), how busy it is (how much each Bark band changes from
 * one 23 ms frame to the next, the year step's bands), how hard its low
 * end strikes, how much of it lies above 2.7 kHz (hats, cymbals, noise),
 * and its tempo as far as a clear beat carries it.
 *
 * Each part 0 to 1, -1 where not known; `level` 0 where nothing is known
 * to say it by. Weighed by what the arousal research ranks first, not
 * taught on listeners' ratings: see the section for what it is and is not.
 */
struct snurra_energy {
	int level = 0;
	float score = -1;    /* the whole, 0 to 1, before it is put in ten steps */
	float loud = -1;     /* integrated LUFS, -20 to -6 */
	float busy = -1;     /* the bands' change from frame to frame */
	float strike = -1;   /* the same below 200 Hz, by how much lies there */
	float bright = -1;   /* the share above 2.7 kHz */
	float pace = -1;     /* the tempo, 70 to 140 BPM, as clear as its beat is */
};
/* Raised when it would come out differently. */
constexpr int SNURRA_ENERGY_VERSION = 1;

/* `lufs` NaN where not known (silence); `bpm` 0 and `pulse` -1 (beats.h)
 * where there is no beat. Without the bands, nothing. */
snurra_energy snurra_energy_of(const snurra_bands_heard &bands, double lufs, double bpm, double pulse);

/* The raw measures before they are put 0 to 1, for judging the scale:
 * the bands' change, the low end's strike and the share above 2.7 kHz. */
struct snurra_energy_raw {
	double busy = 0, strike = 0, bright = 0;
};
snurra_energy_raw snurra_energy_raw_of(const snurra_bands_heard &bands);

#endif
