#ifndef SNURRA_BESIDE_H
#define SNURRA_BESIDE_H

#include <QJsonArray>
#include <QJsonObject>
#include <QString>

/*
 * What is found of the tunes, written beside them (the holder, 2026-12-18:
 * "Write everything into files next to the files or into the files tags"):
 * a hidden .snurra.json in each folder, every tune of it by its file's
 * name, with its size and time then and its full scans (scan.h) -- so the
 * folder carries them to another machine, another snurra, a reinstall.
 * What is guessed at a glance is not written: only what holds.
 *
 * Written a folder at a time, at most every 20 s while scans come in and
 * once more as snurra ends: one file for each step of each tune would be
 * gigabytes over a network's disk. A folder that cannot be written to is
 * said once and left. scan/beside, on unless turned off.
 */
constexpr const char *SNURRA_BESIDE_NAME = ".snurra.json";

/* `path`'s, to be written beside it soon: its stamp now (snurra_kept_stamp)
 * and its scans as JSON, of which the full ones are taken. */
void snurra_put_beside(const QString &path, const QString &stamp, const QJsonObject &scans);
/* What its folder's file says of `path`, where its stamp is `stamp`; empty
 * where nothing, or something of another file. */
QJsonObject snurra_read_beside(const QString &path, const QString &stamp);
/* The hot cues a person set or cleared (hot_cues.h), beside it too, with
 * no stamp: a file retagged keeps its places. Empty where none are. */
void snurra_put_cues_beside(const QString &path, const QJsonArray &cues);
QJsonArray snurra_read_cues_beside(const QString &path);
/* A genre a person gave it (the holder, 2026-12-18: "Genre can stay in
 * the browser, not filled in or manually filled in"), beside it with no
 * stamp, as the cues are; empty, none -- the file's own tag shown again.
 * The file itself is not written. */
void snurra_put_genre_beside(const QString &path, const QString &genre);
QString snurra_read_genre_beside(const QString &path);
/* A genre a named source gives it, in a field that says whose it is, so
 * that one source can be held against another (the holder, 2027-01-01: "a
 * special field called discogs-genre when we use auth sources"): `source`
 * and "-genre", all that the source said in it. Never mixed with the
 * person's or the file's own. Empty, none. */
void snurra_put_source_genre_beside(const QString &path, const QString &source, const QJsonObject &said);
QJsonObject snurra_read_source_genre_beside(const QString &path, const QString &source);
/* A person's stars for it, 1 to 5, 0 none; and a colour tag, by its word
 * (snurra_colours: "red", "blue", ...), empty none -- rekordbox's,
 * Serato's, Traktor's, Engine's: beside it with no stamp, as the genre
 * by hand, so the folder carries them. The file itself is not written. */
void snurra_put_rating_beside(const QString &path, int stars);
int snurra_read_rating_beside(const QString &path);
void snurra_put_colour_beside(const QString &path, const QString &colour);
QString snurra_read_colour_beside(const QString &path);
/* The colours a tune may be tagged with, rekordbox's eight in its order:
 * the word kept, and how it is shown. */
struct snurra_colour {
	const char *word;
	unsigned rgb;
};
const snurra_colour *snurra_colours(int &count);
/* Its place among them from 1, 0 for none or a word not among them. */
int snurra_colour_place(const QString &word);
/* All that waits, written now, so that it is read so next; what goes into
 * the tunes' own files is read so at once, and is written when it is due. */
void snurra_write_beside_now();
bool snurra_beside_on();

/*
 * Into the tunes' own files rather than one for a folder (notes.h,
 * project.md #notes; the holder, 2027-01-01): every function above then
 * reads and writes there, the folder's file read for a tune that has no
 * notes of its own yet. scan/notes_in_files, off unless turned on.
 */
bool snurra_notes_in_files();
/* All of it into the files now, however lately it came. */
void snurra_write_notes_now();
/* Only there, as a folder's file would be megabytes: its beats one by one
 * (beat_map.h), as they are of the sound it has now; the bar's first beat
 * as set by hand, in seconds, below 0 none; and when it came to the
 * library, ms since 1970, 0 where its file's own birth is that. */
void snurra_put_beat_map_beside(const QString &path, const QJsonObject &map);
QJsonObject snurra_read_beat_map_beside(const QString &path);
void snurra_put_bar_beside(const QString &path, double seconds);
double snurra_read_bar_beside(const QString &path);
qint64 snurra_read_added_beside(const QString &path);
/* Its words as sung (lyric_hits.h), a form as written. */
void snurra_put_lyrics_beside(const QString &path, const QByteArray &form);
QByteArray snurra_read_lyrics_beside(const QString &path);

#endif
