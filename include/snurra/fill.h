#ifndef SNURRA_FILL_H
#define SNURRA_FILL_H

#include <cstdint>

#include "snurra/bass_follower.h"
#include "snurra/chord_follower.h"
#include "snurra/drum_follower.h"
#include "snurra/guitar_follower.h"

/*
 * A fill played by every follower together (project.md #fills; the holder,
 * 2026-12-17: "we also want a fill feature that can affect all the
 * followers always giving good results"). What makes one good is not left
 * to chance: there are a few gestures, each written as a band would play
 * it -- the same shape for all at once, each instrument its own part of it
 * -- only steps are chosen, never notes outside the harmony but the bass's
 * walk into the next bar's root, and every one ends at a bar's end with all
 * of them landing on the next one's first sixteenth.
 */
enum snurra_fill_kind {
	SNURRA_FILL_ROLL,    /* a rising snare, the bass walking up into the next root, chords swelling */
	SNURRA_FILL_HITS,    /* stop-time: all on the same three hits, silence between */
	SNURRA_FILL_BREAK,   /* all silent, then a pickup of two sixteenths */
	SNURRA_FILL_LINEAR,  /* kick and snare in turn, the bass on the kicks, chords on the snares */
	SNURRA_FILLS
};

struct snurra_fill {
	int from = 8;   /* the bar's sixteenth it starts on, 0 to 14: 8 its second half, 12 its last beat */
	int kind = SNURRA_FILL_ROLL;
};

/*
 * Where one asked for at `beat` (counted from a bar's first, where the
 * followers will be when they can next be told) is played: from the next
 * beat, any of the four, or `at_once` from the next sixteenth, and worked
 * up to the bar's end, as a performance keyboard's fill does (the holder,
 * 2026-12-18: "it could start on any one of the 1/4 ... on some they start
 * immediately and work themselves up to the end of that 1/4 or 4/4"). Too
 * near the end for a gesture -- past the last beat, or the 15th sixteenth
 * at once -- the next bar whole. Never late. The bar is returned.
 */
int64_t snurra_fill_at(double beat, snurra_fill &fill, bool at_once = false);

/*
 * Each follower's bar with the fill in its steps from `fill.from` on, what
 * was there gone, and what began before it held no longer than to it. The
 * chords it takes are the bar's own, as they were voiced.
 */
void snurra_fill_drums(snurra_drum_bar &bar, const snurra_fill &fill);
/* `root` the beat's root where the fill starts, `next` the next bar's: both
 * MIDI notes; nothing lower than E1. */
void snurra_fill_bass(snurra_bass_bar &bar, const snurra_fill &fill, int root, int next);
void snurra_fill_chords(snurra_chord_bar &bar, const snurra_fill &fill);
void snurra_fill_guitar(snurra_guitar_bar &bar, const snurra_fill &fill);

/* The bar after: all of them on its first sixteenth, full. */
void snurra_land_drums(snurra_drum_bar &bar);
void snurra_land_bass(snurra_bass_bar &bar, int root);
void snurra_land_chords(snurra_chord_bar &bar);
void snurra_land_guitar(snurra_guitar_bar &bar);

#endif
