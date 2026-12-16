#ifndef SNURRA_SECTIONS_H
#define SNURRA_SECTIONS_H

#include <QString>

#include <atomic>
#include <functional>
#include <thread>
#include <vector>

#include "snurra/beats.h"

class snurra_source;

/*
 * Where a track's parts begin (project.md sec 3f, the holder 2026-12-16:
 * "an auto-cue point feature ... first could be the first starting beat,
 * the second is the loud part, then breakdown etc."), for a deck's hot
 * cues: the first beat; each drop -- the bass and all the rest up
 * together, for four bars or more; each breakdown after one, the bass
 * gone as long; its hook (beats.h's hook_at), where it is none of those;
 * and the outro, the last breakdown, that nothing comes back from. By how
 * loud each beat is, its bass and its whole, against how loud the track
 * gets; a place is the beat the change is greatest at. In time order,
 * SECTIONS_MOST at most: the eight pads keep two for the hand.
 */
enum snurra_section_kind { SNURRA_FIRST_BEAT, SNURRA_DROP, SNURRA_BREAKDOWN, SNURRA_HOOK, SNURRA_OUTRO };
struct snurra_section {
	snurra_section_kind kind = SNURRA_FIRST_BEAT;
	int number = 1;        /* the drop, the second drop */
	qint64 at_us = 0;
	/* "first beat", "drop", "breakdown 2": what its cue is named. */
	QString name() const;
};
constexpr int SNURRA_SECTIONS_MOST = 6;

/* From a track read from its start to its end, its beats in `grid` at
 * `rate`; without any, in half seconds. `stop` gives up, with none. */
std::vector<snurra_section> snurra_find_sections(snurra_source &source, int rate, const snurra_beat_grid &grid, const std::function<bool()> &stop = {});

/* Kept beside the beats (beats.h), by the file's size and time, the way
 * of finding them's version and the grid they were found on; false where
 * none are, true with none for a track found to have none. */
bool snurra_cached_sections(const QString &path, int audio_track, const snurra_beat_grid &grid, std::vector<snurra_section> &sections);
void snurra_cache_sections(const QString &path, int audio_track, const snurra_beat_grid &grid, const std::vector<snurra_section> &sections);

/* The same on a thread of its own, kept when found; `done` is called on
 * that thread, not at all where it was stopped. */
class snurra_sections {
public:
	snurra_sections(const QString &source, int audio_track, int rate, const snurra_beat_grid &grid,
	                std::function<void(const std::vector<snurra_section> &)> done);
	~snurra_sections();

private:
	std::atomic<bool> m_stop{ false };
	std::thread m_thread;
};

#endif
