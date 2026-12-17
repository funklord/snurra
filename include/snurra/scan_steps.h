#ifndef SNURRA_SCAN_STEPS_H
#define SNURRA_SCAN_STEPS_H

#include "snurra/beats.h"
#include "snurra/scan.h"

/*
 * snurra's own steps (scan.h), and the one pipeline of them. What each
 * value holds:
 *
 *   beats      period, first (frames at rate), rate, bpm, confidence; hand
 *              true where a person set them, which nothing takes the place of
 *   key        key (beats.h's numbering, -1 none), name ("8A Am"), fit
 *   loudness   lufs (absent: silence), peak
 *   repeats    repeat, hook, hook_at (frames at rate), pulse, rate
 *   stems      file, the stem file made or the file itself
 *   voice      share, the vocals' of the stems' energy
 *   sections   cues, each kind, number, at_us, name
 *   lyrics     file (empty: in the file's tags), lines, repeat
 *   catchy     score, 0 to 100, and its parts
 *   year       year, spread (years it is likely within), by what was measured
 */
const snurra_scan_pipeline &snurra_scan_all();

/* What is known of `path`: as kept, with what older snurras kept elsewhere
 * (beats.ini, the stems' and lyrics' folders) and a grid set by hand. */
snurra_scans snurra_known_scans(const QString &path);

/* The grid, key, loudness and repeats out of them, as the decks take them;
 * `tier` the lower of the beats' and the key's. False with no beats looked
 * for yet. */
bool snurra_grid_of(const snurra_scans &scans, int rate, snurra_beat_grid &grid, snurra_scan_tier *tier = nullptr);

#endif
