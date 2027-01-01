#ifndef SNURRA_NOTES_H
#define SNURRA_NOTES_H

#include "snurra/sexpr.h"

#include <QJsonObject>
#include <QString>

#include <cstdint>

/*
 * What snurra knows of a tune, kept in the tune's own file (project.md
 * #notes; the holder, 2027-01-01: "the main authority of metadata should
 * be around the files themselves"): one field, `snurra`, in the file's own
 * tags, an s-expression:
 *
 *     (snurra 1
 *       (genre "Speed Garage" (by hand))
 *       (genre "UK Garage" (by discogs) (unsure "House"))
 *       (rating 4)
 *       (cue 1 (at 62.5) (name "drop"))
 *       (scans (stamp "...") (beats ...) (key ...)))
 *
 * A file whose format holds no tags has one beside it, its whole name and
 * `.snurra` after it: song.vob.snurra. Never one for a folder.
 */
constexpr int SNURRA_NOTES_FORMAT = 1;

/* An entry as beside.h keeps one -- genre, discogs-genre, rating, colour,
 * cues, stamp, scans -- as the notes, and back the same. A field this
 * snurra does not know is kept as it is, a later one's maybe. */
snurra_form snurra_notes_of(const QJsonObject &entry);
/* Empty where they are of a later format, or no notes. */
QJsonObject snurra_entry_of(const snurra_form &notes);

/* Notes of a format this snurra does not know: not to be written over. */
bool snurra_notes_later(const snurra_form &notes);

/* How much of a sound's packets its key is of: some 8 s of a 256 kbit/s
 * MP3, 1.5 s of a CD's FLAC -- read in a few milliseconds, and the same in
 * two files only where they hold the same encode of the same recording.
 * What is scanned is of a sound, and its notes say which: a file converted
 * takes its tags with it, and its beats are then some ms elsewhere. */
constexpr int64_t SNURRA_SOUND_KEY_BYTES = 256 * 1024;
struct AVFormatContext;
QString snurra_sound_key(AVFormatContext *format, int stream);
/* Of the sound `path` plays first; empty where there is none. */
QString snurra_sound_key(const QString &path);

enum snurra_notes_place { SNURRA_NOTES_NOWHERE, SNURRA_NOTES_IN_TAGS, SNURRA_NOTES_BESIDE };
/* Where `path`'s go: by what its file is, not by its name alone. */
snurra_notes_place snurra_notes_go(const QString &path);
QString snurra_notes_file(const QString &path);

/* Whether this snurra can write a file's tags at all: without TagLib every
 * tune would have a file beside it. */
bool snurra_notes_can_tag();

/* Its notes as they are on the disk; an empty list where there are none. */
snurra_form snurra_read_notes(const QString &path);
/*
 * Written: into a copy in the same folder, each packet of whose sound and
 * picture is then held against the file's, and only then renamed over it.
 * So a deck playing it plays on, and a write cut short leaves it as it
 * was. An empty list takes them away. False with why, the file untouched.
 */
bool snurra_write_notes(const QString &path, const snurra_form &notes, QString &why);

#endif
