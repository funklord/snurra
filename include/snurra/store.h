#ifndef SNURRA_STORE_H
#define SNURRA_STORE_H

#include <QHash>
#include <QString>
#include <QStringList>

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
/* Its tags as last kept, whatever the file is now, and the stamp (size and
 * time) it had then: a list shown at once, the files looked at after. */
bool snurra_stored_tags_as_kept(const QString &path, snurra_tags &tags, QString &stamp);
/* A file's stamp now, as the store compares them. */
QString snurra_store_stamp(const QString &path);
/* A folder's listing as last read: its tunes, and each folder under it
 * with the time it was last changed then -- one whose time is the same
 * has the same entries, and need not be read again. */
bool snurra_stored_listing(const QString &folder, QStringList &paths, QHash<QString, qint64> &folders);
void snurra_store_listing(const QString &folder, const QStringList &paths, const QHash<QString, qint64> &folders);
/* Whether the store can be used at all here. */
bool snurra_store_ready();

#endif
