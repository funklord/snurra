#ifndef SNURRA_STRIKES_H
#define SNURRA_STRIKES_H

#include <array>
#include <functional>
#include <vector>

class snurra_source;

/*
 * What is struck on each beat, for the genre (genre.h, project.md #genre):
 * a kick on all four, or a kick and a snare in turn, or neither, which is
 * what tells house from breakbeat where the whole track's bands do not. At
 * each beat the twentieth of a second of sound from its loudest sample on,
 * looked for a twentieth of a second either side, and how its energy lies
 * over six bands -- up to 200, 400, 800, 1600, 3200 and 22050 Hz -- as
 * Essentia's BeatsLoudness measures it, whose numbers of a million
 * recordings the genre was taught on.
 */
constexpr int SNURRA_STRIKE_BANDS = 6;
/*
 * And how sharply its sound moves, heard in the same pass and needing no
 * beat: of each of the year's 27 Bark bands (year.h), frame by frame, how
 * much its change from one frame to the next turns about, that turning's
 * spread and its loudest frame, each against its mean, as logarithms; and
 * how many things begin in a second, as Essentia's OnsetRate counts them.
 */
constexpr int SNURRA_SHARP_BANDS = 27;
struct snurra_strikes_heard {
	/* Each band's share of a beat: its mean over the beats, its spread, how
	 * much it changes from one beat to the next, and how much that change
	 * turns about -- twice the change where two strikes take turns. Then of
	 * how strong the beats are, against their mean, as logarithms: the
	 * median, the change, its turning about, the spread. */
	std::array<float, 4 * SNURRA_STRIKE_BANDS + 4> raw{};
	bool known = false;
	std::array<float, 3 * SNURRA_SHARP_BANDS + 1> sharp{};
	bool sharp_known = false;
};
/* Raised when what it hears changes. */
constexpr int SNURRA_STRIKES_VERSION = 1;
/* Read at this rate, SNURRA_YEAR_RATE. The beats from `first` seconds on,
 * each `period` after the last: of all of it, and then of each part that
 * begins at one of `parts`, seconds in order, up to the next (year.h).
 * Known false where there are too few, or no period; what needs no beat is
 * heard all the same. */
std::vector<snurra_strikes_heard> snurra_hear_strikes(snurra_source &source, int rate, double first, double period, const std::vector<double> &parts = {},
                                                      const std::function<bool()> &stop = {});

#endif
