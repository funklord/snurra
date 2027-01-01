#ifndef SNURRA_DISCOGS_H
#define SNURRA_DISCOGS_H

#include <QJsonObject>
#include <QString>
#include <QStringList>

/*
 * What Discogs says of the collection's own tunes (project.md #genre-said):
 * found by tool/genre_discogs.py in Discogs' monthly dump, here on the
 * person's machine, and taken in with --import-genres. Files' own genre
 * tags are not to be gone by (the holder, 2027-01-01: "completely
 * unreliable"), and Discogs is the source they named.
 */
struct snurra_discogs_said {
	/* Whose release it was found on: its artist's, with this very version
	 * on it; with another version; or only a compilation, whose styles are
	 * those of all that is on it. */
	enum by_t { NONE, OWN, OTHER, COMPILED } by = NONE;
	QString genre;    /* as Discogs calls it: a style, or the wide genre where no style leads; may be empty */
	QString family;   /* House, Techno, UK Garage, Drum n Bass or Trance, settled before the genre within it; else empty */
	QStringList unsure;   /* which others of those it may as well be */
	QJsonObject styles;   /* each style said of it, "Electronic---House", and how often, 0 to 1 */
	QString shares;   /* the most of those, for a tooltip */
	int year = 0;     /* the first release this version was found on, 0 unknown */
};

/* What is said of this file, by its path; one moved since, by its name
 * where only one tune has that; else by its field beside it, written by a
 * snurra that knew. */
snurra_discogs_said snurra_discogs_of(const QString &path);
/* The same, and written beside the tune as its field "discogs-genre"
 * (beside.h) where what was taken in says something else than is there. */
snurra_discogs_said snurra_discogs_beside(const QString &path);
/* A file genre_discogs.py wrote taken in, in place of the one before: how
 * many tunes it tells of, or -1 with why not. */
int snurra_import_discogs(const QString &file, QString &why);

#endif
