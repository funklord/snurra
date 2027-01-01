#ifndef SNURRA_YEAR_H
#define SNURRA_YEAR_H

#include <array>
#include <functional>
#include <vector>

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
/* Raised when the network or what it hears changes: the full scan's, and a
 * glance's, which finds no parts. */
constexpr int SNURRA_YEAR_VERSION = 4;   /* 2: the bands kept beside it, for the genre; 3: its parts; 4: the network taught on */
/* The one before, whose bands are the same: a year is made from those. */
constexpr int SNURRA_YEAR_SAME_BANDS = 3;
constexpr int SNURRA_YEAR_QUICK_VERSION = 3;
/* Read at this rate, the one it was taught at. */
constexpr int SNURRA_YEAR_RATE = 44100;
snurra_year snurra_sounds_like(snurra_source &source, int rate, const std::function<bool()> &stop = {});

/* What the year is heard from, and the genre too (genre.h): for each of
 * the 27 Bark bands its share of the whole and four ratios to it -- its
 * spread, median, mean change from frame to frame and that change's
 * spread -- as logarithms, the bands within each of the five. Known false
 * where too little was heard. One pass over the sound for both. */
struct snurra_bands_heard {
	std::array<float, 5 * 27> raw{};
	bool known = false;
};
snurra_bands_heard snurra_hear_bands(snurra_source &source, int rate, const std::function<bool()> &stop = {});

/* The same of a sound that goes on -- what a set sends out -- put in as
 * it comes, mono: the numbers of its last seconds, and no more kept than
 * asked for. One thread's. */
constexpr int SNURRA_BAND_HOP = 1024;
class snurra_band_ear {
public:
	snurra_band_ear(int rate, double keep_s);
	void put(const float *mono, size_t frames);
	void forget();
	snurra_bands_heard heard() const;
	/* Each band's energy, frame by frame, SNURRA_BAND_HOP of sound apart. */
	const std::vector<std::vector<float>> &frames() const { return m_bands; }

private:
	int m_rate;
	size_t m_keep;                            /* frames of the transform */
	std::vector<float> m_window, m_rest;
	std::vector<std::vector<float>> m_bands;   /* each band's energy, frame by frame */
};
snurra_year snurra_year_of(const snurra_bands_heard &heard);

/*
 * Where what it sounds like moves within a track (project.md
 * #sound-parts; the holder, 2026-12-23: "we need the genre and sounds as
 * year also"): a mix of many tunes, a track that changes character. Ten
 * seconds at a time, the bands of the seventy about it -- the shortest that
 * still holds a verse and its chorus, as the network was taught on whole
 * tracks -- a part changed only where another sounds clearly else three
 * steps running, a part under eighty seconds the one before's; each part then
 * heard again over all of it. `from` in seconds. Empty, each, where it is
 * one throughout.
 */
struct snurra_year_part {
	double from = 0;
	snurra_year year;
};
/* Where the genre heard moves: each part's bands, for the genre step to
 * name with the beats' tempo (genre.h). */
struct snurra_bands_part {
	double from = 0;
	snurra_bands_heard bands;
};
struct snurra_bands_parts {
	snurra_bands_heard whole;
	std::vector<snurra_year_part> years;
	std::vector<snurra_bands_part> genres;
};
snurra_bands_parts snurra_hear_band_parts(snurra_source &source, int rate, const std::function<bool()> &stop = {});

#endif
