#ifndef SNURRA_SCAN_STEPS_H
#define SNURRA_SCAN_STEPS_H

#include "snurra/beats.h"
#include "snurra/scan.h"

#include <QString>

#include <vector>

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
 *   year       year, spread (years it is likely within), by what was measured;
 *              bands, the 135 numbers it was heard by; in full, where it
 *              moves within the track, parts, each [from s, year, spread],
 *              and genre_parts, each from (s) and its bands
 *   genre      genre ("House / UK Garage" where it is one of the two), family,
 *              likeliest, sure (genre.h); parts, each those
 *              and from (s), where the genre moves within the track
 *   energy     level, 1 to 10, score and its parts, each 0 to 1 (energy.h);
 *              parts, each [from s, level], where it moves within the track
 */
const snurra_scan_pipeline &snurra_scan_all();

/* What is known of `path`: as kept, with what older snurras kept elsewhere
 * (beats.ini, the stems' and lyrics' folders) and a grid set by hand. */
snurra_scans snurra_known_scans(const QString &path);

/* The grid, key, loudness and repeats out of them, as the decks take them;
 * `tier` the lower of the beats' and the key's. False with no beats looked
 * for yet. */
bool snurra_grid_of(const snurra_scans &scans, int rate, snurra_beat_grid &grid, snurra_scan_tier *tier = nullptr);

/* What it sounds like where (year.h, genre.h): the year and the genre heard
 * over the whole, and over each part where they move within the track, as
 * the beats' key_parts are. Each part from `from` seconds; a genre is its
 * wide kind ("Electronic") where no family stands out, "" where neither. */
struct snurra_sound_parts {
	struct year_t {
		double from = 0;
		int year = 0, spread = 0;
	};
	struct genre_t {
		double from = 0;
		QString genre;
		double sure = 0;
	};
	int year = 0, spread = 0;
	QString genre;
	double genre_sure = 0;
	std::vector<year_t> years;
	std::vector<genre_t> genres;
	/* At `seconds`: its part's, else the whole's. */
	year_t year_at(double seconds) const;
	genre_t genre_at(double seconds) const;
	bool moves() const { return !years.empty() || !genres.empty(); }
};
snurra_sound_parts snurra_sound_parts_of(const snurra_scans &scans);

/*
 * What was found of `path` as `name` said by a person to be wrong, or right
 * after all (snurra_scanner::refuse, which keeps `known`): out of the scans,
 * and out of what else keeps it -- the decks' beats and key, the parts, the
 * lyrics, the stems -- so that nothing of snurra goes by it. Nothing is
 * deleted. False where there is nothing to refuse, or none refused.
 */
bool snurra_refuse_scan(const QString &path, const QString &name, bool wrong, snurra_scans &known);

#endif
