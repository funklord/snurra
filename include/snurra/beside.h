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
/* All that waits, written now. */
void snurra_write_beside_now();
bool snurra_beside_on();

#endif
