#ifndef SNURRA_SECTIONS_H
#define SNURRA_SECTIONS_H

#include <QString>

#include <atomic>
#include <functional>
#include <memory>
#include <thread>
#include <vector>

#include "snurra/beats.h"

class snurra_source;

/*
 * A track's parts (project.md #parts), for a deck's hot cues and for
 * whatever plays along. Not all tracks are made the same way, so the way
 * this one is made is found first and its parts named by it (the holder,
 * 2026-12-17: "not all tracks have the same structure, you should find the
 * pattern they have first then name the parts accordingly"):
 *
 *   club    the bass and all the rest up together, and the bass gone for
 *           four bars or more and back: drops and breakdowns, the first
 *           beat before them and the outro after the last;
 *   song    words sung, or else parts that are told from each other as a
 *           song's are: intro, verse, chorus, bridge, outro;
 *   parts   neither: its own pattern, A B A C, like parts one letter.
 */
enum snurra_section_kind { SNURRA_FIRST_BEAT, SNURRA_DROP, SNURRA_BREAKDOWN, SNURRA_HOOK, SNURRA_OUTRO, SNURRA_INTRO, SNURRA_VERSE, SNURRA_CHORUS, SNURRA_BRIDGE, SNURRA_PART };
constexpr int SNURRA_SECTION_KINDS = SNURRA_PART + 1;
enum snurra_track_kind { SNURRA_TRACK_UNKNOWN, SNURRA_TRACK_CLUB, SNURRA_TRACK_SONG, SNURRA_TRACK_PARTS };
struct snurra_section {
	snurra_section_kind kind = SNURRA_FIRST_BEAT;
	int number = 1;        /* the drop, the second drop */
	qint64 at_us = 0;
	int like = 0;          /* which of its pattern: parts alike have one, from 0 */
	float energy = 1;      /* how loud it is: 1 as its loudest part, 0 twelve dB under that */
	/* "first beat", "drop", "breakdown 2", "chorus", "part B": what its
	 * cue is named. */
	QString name() const;
};
struct snurra_structure {
	snurra_track_kind made = SNURRA_TRACK_UNKNOWN;
	std::vector<snurra_section> parts;   /* in time order, from the first beat on */
	/* The part `us` is in, -1 before the first; and how far on the next is,
	 * -1 for none. */
	int at(qint64 us) const;
	/* Its pattern as letters, "ABABCB". */
	QString pattern() const;
};
/* The pads keep two of their eight for the hand. */
constexpr int SNURRA_SECTIONS_MOST = 6;
/* Those of `structure`'s parts that are worth a cue, in time order: the
 * first of each kind, then the choruses and drops after it. */
std::vector<snurra_section> snurra_cues_of(const snurra_structure &structure);

struct snurra_heard;
struct snurra_lyrics;
struct snurra_beat_map;
/* From a track heard (ear.h), with its beats and its words, where it has
 * them timed; and the track itself at SNURRA_EAR_RATE, which a club track
 * is read from again, more closely. */
snurra_structure snurra_find_structure(snurra_source &source, const snurra_heard &heard, const snurra_beat_map &beats, const snurra_lyrics *words, double hook_s = -1, const std::function<bool()> &stop = {});

/* As a club track's alone, by how loud each beat is, its bass and its
 * whole, against how loud the track gets: from a track read at `rate`, its
 * beats in `grid`; without any, in half seconds. A place is the beat the
 * change is greatest at. `stop` gives up, with none. */
std::vector<snurra_section> snurra_find_sections(snurra_source &source, int rate, const snurra_beat_grid &grid, const std::function<bool()> &stop = {});

/* Kept beside the beats (beats.h), by the file's size and time, the way
 * of finding them's version, the grid they were found on and the words
 * there were; false where none are, true with none for a track found to
 * have none. */
bool snurra_cached_structure(const QString &path, int audio_track, const snurra_beat_grid &grid, snurra_structure &structure);
void snurra_cache_structure(const QString &path, int audio_track, const snurra_beat_grid &grid, const snurra_structure &structure);
/* Kept, or found now and kept: with the track's map and its lyrics. */
/* What is kept of them, let go of: they are found again when asked. */
void snurra_forget_structure(const QString &path, int audio_track);
snurra_structure snurra_structure_of(const QString &path, int audio_track, const snurra_beat_grid &grid, const std::function<bool()> &stop = {});

/* For what plays along and asks many times a second: null until it is known,
 * found on a thread of the pool the first time; with `wait`, found here. */
std::shared_ptr<const snurra_structure> snurra_structure_known(const QString &path, int audio_track, const snurra_beat_grid &grid, bool wait = false);

/* The same on a thread of its own, kept when found; `done` is called on
 * that thread, not at all where it was stopped. */
class snurra_sections {
public:
	snurra_sections(const QString &source, int audio_track, const snurra_beat_grid &grid, std::function<void(const snurra_structure &)> done);
	~snurra_sections();

private:
	std::atomic<bool> m_stop{ false };
	std::thread m_thread;
};

#endif
