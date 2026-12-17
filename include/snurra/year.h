#ifndef SNURRA_YEAR_H
#define SNURRA_YEAR_H

#include <functional>

class snurra_source;

/*
 * The year a track sounds like (project.md #sounds-like; the holder,
 * 2026-12-16: a "(sounds like) year ... from a future sound estimation
 * scan"): not when it came out -- its tags say that, or nobody does -- but
 * when music was made to sound so, from how its energy lies over the
 * spectrum and how it moves there: the twenty-seven Bark bands' means,
 * medians, spreads and changes from frame to frame, put through a small
 * network taught on AcousticBrainz's measurements (CC0) of tracks whose
 * first release is known. `spread` is how many years either way it would
 * as soon say. year 0 where nothing is heard.
 */
struct snurra_year {
	int year = 0;
	int spread = 0;
};
/* Raised when the network or what it hears changes. */
constexpr int SNURRA_YEAR_VERSION = 1;
/* Read at this rate, the one it was taught at. */
constexpr int SNURRA_YEAR_RATE = 44100;
snurra_year snurra_sounds_like(snurra_source &source, int rate, const std::function<bool()> &stop = {});

#endif
