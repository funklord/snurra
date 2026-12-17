#ifndef SNURRA_ARRANGE_H
#define SNURRA_ARRANGE_H

#include "snurra/bass_follower.h"
#include "snurra/chord_follower.h"
#include "snurra/drum_follower.h"
#include "snurra/fill.h"
#include "snurra/guitar_follower.h"
#include "snurra/sections.h"

/*
 * The followers playing as a band does, by what part of the track they are
 * in (project.md #follow-parts; the holder, 2026-12-17: "we want the
 * followers to eventually know structurally what part of a track they are
 * in so they can adjust their patterns accordingly"). A chorus or a drop is
 * played as the knobs ask, the fullest there is; a verse held back; a
 * breakdown, an intro or a quiet bridge thin, with nothing that drives it.
 * And the last bar of a part leads into the next with a fill that suits
 * where it goes, all of them landing together.
 */
enum snurra_playing : int { SNURRA_PLAY_THIN, SNURRA_PLAY_HELD, SNURRA_PLAY_FULL };

/* How `part` is played. */
snurra_playing snurra_playing_of(const snurra_structure &structure, int part);

struct snurra_place {
	snurra_playing playing = SNURRA_PLAY_FULL;
	bool leads = false;   /* its part's last bar, and `fill` takes it to the next */
	snurra_fill fill;
};
/* Of a bar whose middle is at `us`, a bar lasting `bar_us`. Before the
 * first part and with no parts known: full, as with no parts at all. */
snurra_place snurra_place_of(const snurra_structure &structure, qint64 us, qint64 bar_us);

void snurra_arrange_drums(snurra_drum_bar &bar, snurra_playing playing);
void snurra_arrange_bass(snurra_bass_bar &bar, snurra_playing playing);
void snurra_arrange_chords(snurra_chord_bar &bar, snurra_playing playing);
void snurra_arrange_guitar(snurra_guitar_bar &bar, snurra_playing playing);

#endif
