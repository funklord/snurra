#ifndef SNURRA_MARKS_H
#define SNURRA_MARKS_H

#include <QDateTime>
#include <QHash>
#include <QMap>
#include <QString>

/*
 * A track's marks (project.md sec 3b, the browser; the holder,
 * 2026-12-07: "mark played tracks in the browser -- small mark, we may
 * need other types of marks too"): a word for each kind of mark and its
 * value, kept by the track's kept key (beats.h) in the person's data --
 * marks.ini under $XDG_DATA_HOME/snurra, beside the hot cues -- so every
 * snurra process sees what another marked. Only a file or a lasting name
 * (source.h) is marked.
 *
 * The kinds: "played", its value the moment it was last heard played
 * (ISO 8601, UTC); "plays", how many times snurra has heard it played --
 * counted where a tile counts it as played (snurra_tile::notice_played:
 * heard in the mix for 20 s, or half of a shorter one), not by a mark
 * set by hand. More may follow under their own words; a reader passes
 * over a kind it does not know.
 */
QString snurra_marks_file();
QMap<QString, QString> snurra_marks_of(const QString &name);
void snurra_set_mark(const QString &name, const QString &kind, const QString &value);
void snurra_clear_mark(const QString &name, const QString &kind);

/* Every track's marks at once, by kept key -- for a list of thousands,
 * one reading of the file rather than one a row. */
QHash<QString, QMap<QString, QString>> snurra_marks_by_key();

/* "played", now; and with `counted`, one more of its "plays" -- a mark
 * by hand says it was played somewhere, not that snurra heard it. */
void snurra_mark_played(const QString &name, bool counted = true);
/* How many times it was heard played, from its marks. */
int snurra_plays_of(const QMap<QString, QString> &marks);
/* When it was last played, invalid where never. */
QDateTime snurra_played_at(const QString &name);
/* Whether a track played at `at` counts as played tonight: within the
 * last twelve hours -- a night's set -- so a mark from last week does
 * not hide what is still to play. */
bool snurra_played_lately(const QDateTime &at, const QDateTime &now = QDateTime::currentDateTimeUtc());

#endif
