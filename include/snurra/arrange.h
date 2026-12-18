#ifndef SNURRA_ARRANGE_H
#define SNURRA_ARRANGE_H

#include "snurra/bass_follower.h"
#include "snurra/chord_follower.h"
#include "snurra/drum_follower.h"
#include "snurra/fill.h"
#include "snurra/guitar_follower.h"
#include "snurra/sections.h"

#include <cstdint>
#include <functional>
#include <vector>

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
/*
 * The bar each part starts on, the parts' times given in bars (`bar_of`,
 * from the bars' count): the nearest bar, then onto a phrase -- a part a
 * bar either side of a whole number of 4 bars after the one before is
 * taken as that number, as a band plays them and a part is found a little
 * off (the holder, 2026-12-18: fills "one too early, which means music
 * structure detection isn't 100%").
 */
std::vector<int64_t> snurra_part_bars(const snurra_structure &structure, const std::function<double(qint64 us)> &bar_of);
/* Bar `bar`'s place among them -- before the first part and with no parts
 * known, full, as with no parts at all; with `every` (bars, 0 none), a fill also
 * on the last bar of each `every` counted from its part's first. */
snurra_place snurra_place_in_bars(const snurra_structure &structure, const std::vector<int64_t> &starts, int64_t bar, int every);

void snurra_arrange_drums(snurra_drum_bar &bar, snurra_playing playing);
void snurra_arrange_bass(snurra_bass_bar &bar, snurra_playing playing);
void snurra_arrange_chords(snurra_chord_bar &bar, snurra_playing playing);
void snurra_arrange_guitar(snurra_guitar_bar &bar, snurra_playing playing);

#endif
