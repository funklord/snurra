#ifndef SNURRA_BEAT_MAP_H
#define SNURRA_BEAT_MAP_H

#include <QString>

#include <functional>
#include <memory>
#include <vector>

#include "snurra/beats.h"

struct snurra_heard;
class snurra_source;

/*
 * Every beat of a track, where it is (project.md #beat-map). The grid
 * (beats.h) is one tempo from end to end, which a drum machine keeps and
 * people do not: against bar lines marked by hand in forty of the holder's
 * songs it had 53 in a hundred, and this 74; and where a band's tempo moves
 * too much for a grid at all, this has its beats still. With them, which
 * beat is a bar's first.
 *
 * The track's, and not of what is heard of it: with its drums' stem taken
 * down they are where they were (the holder, 2026-12-17: "the beat
 * information scanned from that is still valid").
 */
struct snurra_beat_map {
	std::vector<double> at;   /* seconds, in order */
	bool steady = false;      /* the grid has them as well: the grid is right to the frame, and kept */
	int one = 0;              /* the first of them that begins a bar, 0 to 3; of the grid's where it is steady */
	double sure = 0;          /* by how much over the next likeliest, in nats; above 1, nine in ten right */

	bool valid() const { return at.size() >= 16; }
	/* Which beat is heard at `seconds`, and parts of one; and when beat
	 * `beat` is. Past either end the tempo there goes on. */
	double beat_of(double seconds) const;
	double time_of(double beat) const;
};

/* From a track read from its start to its end at SNURRA_BEAT_MAP_RATE,
 * its grid where it has one. Not valid for what has no beat. */
constexpr int SNURRA_BEAT_MAP_RATE = 22050;
snurra_beat_map snurra_find_beat_map(snurra_source &source, const snurra_beat_grid &grid, const std::function<bool()> &stop = {});
/* From one heard (ear.h). */
snurra_beat_map snurra_find_beat_map(const snurra_heard &heard, const snurra_beat_grid &grid);

/* Kept with the scans' cache, by the file's size and time and its grid. */
bool snurra_cached_beat_map(const QString &path, int audio_track, const snurra_beat_grid &grid, snurra_beat_map &map);
void snurra_cache_beat_map(const QString &path, int audio_track, const snurra_beat_grid &grid, const snurra_beat_map &map);

/* A bar's first beat pressed by a person, kept with the track's own data
 * and over what is found: how far into a bar the beat heard at `seconds`
 * then was, as that time -- which holds whatever grid or map is found
 * later. Below 0, none. */
double snurra_kept_one(const QString &path, int audio_track);
void snurra_keep_one(const QString &path, int audio_track, double seconds);

/* The map of a track, ready or made on a thread of its own: null until it
 * is there. Asked as often as wanted. `wait`, for a render: made now. */
std::shared_ptr<const snurra_beat_map> snurra_beat_map_of(const QString &path, int audio_track, const snurra_beat_grid &grid, bool wait = false);

#endif
