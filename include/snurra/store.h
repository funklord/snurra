#ifndef SNURRA_STORE_H
#define SNURRA_STORE_H

#include <QHash>
#include <QString>
#include <QStringList>

#include <utility>
#include <vector>

struct snurra_tags;

/*
 * What snurra reads from a tune and keeps, in one SQLite file in its cache
 * (snurra.db; the holder, 2026-12-18: "we also cache all of this in an
 * sqlite db for faster loading"). A library of ten thousand tunes on a
 * network's disk opened every one with FFmpeg at each start to read its
 * tags; now once, and then only what has changed, by its size and time.
 * Where Qt has no SQLite here, nothing is kept and all is read as before.
 */

/* Its tags as read before, where the file is as it was then; false where
 * not kept, or the file changed. */
bool snurra_stored_tags(const QString &path, snurra_tags &tags);
void snurra_store_tags(const QString &path, const snurra_tags &tags);
/* What was found of it (scan.h), as JSON, under the stamp it had then;
 * false where none is kept. */
bool snurra_stored_scans(const QString &path, QString &stamp, QByteArray &json);
void snurra_store_scans(const QString &path, const QString &stamp, const QByteArray &json);
/* Every tune's stamp as its tags were last read, by its path; and where
 * those that have moved are now, by where each was (moved.h). */
QHash<QString, QString> snurra_stored_stamps();
QHash<QString, QString> snurra_stored_moves();
/* Moved, each from the first to the second: its tags, what was found of it
 * and how it is shown with it. */
void snurra_store_moves(const std::vector<std::pair<QString, QString>> &moves);
/* A file's stamp now, as the store compares them. */
QString snurra_store_stamp(const QString &path);
/*
 * What the tunes' own files say of them (notes.h), kept so that no file is
 * opened for it twice: as it was in the file of `stamp`; and laid over it
 * what has come since and is still to be written there, from `due` on.
 * Kept here it survives snurra ending before it is written.
 */
struct snurra_stored_note {
	QString stamp;
	QByteArray data, news;   /* JSON; no news, all is in the file */
	qint64 due = 0;          /* ms since 1970 */
};
bool snurra_read_stored_note(const QString &path, snurra_stored_note &note);
void snurra_store_note(const QString &path, const snurra_stored_note &note);
/* Those with something to be written by now, the longest waiting first. */
QStringList snurra_stored_notes_due(qint64 now_ms);
/*
 * A file whose notes snurra wrote has another size and time, and is the
 * same tune: all that is kept of it goes by `was`, "size time" before the
 * first of them, as long as the file is as snurra left it.
 */
void snurra_store_rewritten(const QString &path, const QString &was);
QString snurra_stamp_before(const QString &path, qint64 size, qint64 time_ms);
/* Moved, as snurra left it: known at `to` as it was at `from`. */
void snurra_rewritten_moved(const QString &from, const QString &to);
/* A folder's listing as last read: its tunes, and each folder under it
 * with the time it was last changed then -- one whose time is the same
 * has the same entries, and need not be read again. */
bool snurra_stored_listing(const QString &folder, QStringList &paths, QHash<QString, qint64> &folders);
void snurra_store_listing(const QString &folder, const QStringList &paths, const QHash<QString, qint64> &folders);
/*
 * A tune as the library showed it last: its tags, and what was worked out
 * of it, in one; all of a folder's read at once. Put together anew from
 * where each is kept, ten thousand took 40 s on a busy machine, the list
 * empty or half of it there (the holder, 2026-12-20: "Snurra shows no music
 * now?"). Shown first, and what is different then told after. The lyrics
 * its tags carry are not in it.
 */
QHash<QString, snurra_tags> snurra_stored_rows(const QString &folder);
void snurra_store_rows(const std::vector<std::pair<QString, snurra_tags>> &rows);
/* Whether two would look the same in the list. */
bool snurra_same_row(const snurra_tags &a, const snurra_tags &b);
/* Whether the store can be used at all here. */
bool snurra_store_ready();
/*
 * Whether a file is one of the store's own -- snurra.db, its -wal, -shm or
 * -journal in the store's folder -- which nothing but SQLite may open:
 * closing any descriptor of a file ends every POSIX lock the process
 * holds on it, SQLite's included, and another snurra then takes the store
 * for unused, checkpoints it and deletes its WAL under this one's
 * connections ("file is not a database" from then on, 2026-12-25). Said
 * in the log where it is true, as what asked is then refused.
 */
bool snurra_store_keeps_out(const QString &path);

#endif
