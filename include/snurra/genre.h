#ifndef SNURRA_GENRE_H
#define SNURRA_GENRE_H

#include <QString>
#include <QStringList>

#include <vector>

/*
 * A tune's genre, found carefully from what was heard of it (project.md
 * #genre; the holder, 2026-12-18: "we should try to find the genre very
 * carefully based on scanned properties"; "For genres we need to use a
 * much richer set than any of the databases out there have, most genres
 * have subgenres"). A family and its subgenres, each with the tempo, beat,
 * syncopation, voice and years it usually has; a tune is weighed against
 * each, and named only as far as one stands clearly above the next: a
 * subgenre, or its family, or nothing. A file's own genre tag, where it
 * names one of them, is the strongest sign and is weighed so, never
 * written over.
 */
enum snurra_beat_feel {
	SNURRA_FEEL_ANY,
	SNURRA_FEEL_FOUR,     /* a kick on every beat */
	SNURRA_FEEL_BROKEN,   /* breakbeats, 2-step: the kick off the beats */
	SNURRA_FEEL_HALF,     /* a backbeat at half the tempo: dubstep, trap, drum and bass's */
	SNURRA_FEEL_SWING,    /* shuffled: swing jazz, shuffle blues, swing house */
	SNURRA_FEEL_NONE,     /* no beat to speak of: ambient, drone */
};
enum snurra_voice_use { SNURRA_VOICE_ANY, SNURRA_VOICE_NONE, SNURRA_VOICE_SOME, SNURRA_VOICE_LEAD };

struct snurra_genre {
	const char *family;
	const char *name;      /* the subgenre; the family's own entry is named as the family */
	double bpm_low, bpm_high;
	snurra_beat_feel feel;
	snurra_voice_use voice;
	int year_from, year_to;   /* when it was made most; 0 not said */
	const char *aliases;      /* what file tags call it, lower case, ";" between */
	const char *kin;          /* the wider kind: electronic, band, urban, jamaican, world, quiet, spoken */
};

/* Every one there is, families first-come with their subgenres after. */
const std::vector<snurra_genre> &snurra_genres();
/* The entry a file's genre tag names, matched by its aliases ("Deep
 * house", "deep-house", "Deep House" alike); -1 where it names none. */
int snurra_genre_of_tag(const QString &tag);

/* What was heard of a tune, each -1 where not known. */
struct snurra_heard_traits {
	double bpm = -1;
	double syncopation = -1;
	double pulse = -1;        /* the beat's clarity, the detector's (beats.h) */
	double key_fit = -1;
	double loudness = -100;   /* LUFS, integrated; -100 not known */
	double voice = -1;        /* the vocals stem's share */
	double repeat = -1;
	int year = -1;            /* what it sounds like (sounds_like), or its tag's */
	QString tag;              /* the file's own genre tag */
};

struct snurra_genre_found {
	int genre = -1;        /* an entry of snurra_genres(): a subgenre, or a family's own; -1 none */
	int family = -1;       /* its family's own entry */
	int likeliest = -1;    /* the family that fits best, named or not: "perhaps" */
	double sure = 0;       /* by how much over the next, in nats: 1 is some three to one */
	QString why;           /* what decided it, for a tooltip */
};
snurra_genre_found snurra_find_genre(const snurra_heard_traits &heard);

/*
 * The genre heard, as the year is (year.h, project.md #genre): the Bark
 * bands put through a network taught on the AcousticBrainz Genre dataset
 * by what its sources -- Discogs, Last.fm, tagtraum -- agree on. A family
 * named where its probability stands 0.4 above the next family's (on the
 * dataset's own recordings, right some nine times in ten); a subgenre of
 * it where it holds over half the family's. `sure` is that margin.
 */
constexpr int SNURRA_GENRE_VERSION = 3;   /* 3: where it moves within a track, its parts (year.h) */
struct snurra_bands_heard;
/* `bpm` the beats' tempo, where the network was taught one; 0 unknown. */
snurra_genre_found snurra_genre_of_bands(const snurra_bands_heard &heard, double bpm = 0);

#endif
