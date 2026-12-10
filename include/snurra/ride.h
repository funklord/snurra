#ifndef SNURRA_RIDE_H
#define SNURRA_RIDE_H

#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

#include "snurra/tile_state.h"

/*
 * What a hand did with a deck's fader while its track played, against the
 * track's own frames (project.md sec 3f, step 5): the fader over the
 * track's level, a point where it moved and held between. A part played
 * again is the hand's again: going back drops what was noted from there.
 */
class snurra_ride {
public:
	/* The fader at `gain` (1: the track's level) as `frame` is heard. */
	void at(int64_t frame, double gain);
	bool empty() const { return m_points.empty(); }
	/* Whether the track played at all, moved or not. */
	bool played() const { return m_last_frame >= 0; }
	/* Where it was pulled down to nothing and left; false where it was not. */
	bool silent_from(int64_t &frame) const;
	double gain_at(double frame) const;
	std::vector<int64_t> frames() const;

private:
	std::vector<std::pair<int64_t, double>> m_points;
	int64_t m_last_frame = -1;
	double m_last_gain = 1;
};

/*
 * `gain`, a curve over the track's frames at `rate`, into `state`: its
 * envelope times it, at `frames` and the envelope's own points, the level
 * raised where the curve goes over 1 (to 100 at most), and the points
 * thinned to what a deck holds, the ones that matter least first.
 */
void snurra_shape_level(snurra_tile_state &state, const std::function<double(double frame)> &gain, std::vector<int64_t> frames, int rate);

#endif
