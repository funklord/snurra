#ifndef SNURRA_SCAN_EXPORT_H
#define SNURRA_SCAN_EXPORT_H

#include <QByteArray>
#include <QStringList>

/*
 * What was found, for other software (project.md #scans; the holder: the
 * full scan "is exported to other software"). Only what was made in full:
 * a quick guess is for the eye that waits, not for another program to keep.
 *
 * rekordbox's XML, which rekordbox imports and Mixxx, Traktor's and Serato's
 * converters and most others read: each tune's tags, tempo and first beat,
 * key, its hot cues -- the person's, else the sections found -- and how
 * catchy it is and the year it sounds like among its comments. `name`, the
 * playlist they are in.
 *
 * And all of it as JSON: a list of {"path", "tags", "scans"}, each scan as
 * snurra keeps it (scan.h), with its version.
 *
 * Both read every tune's tags, so off the UI thread.
 */
QByteArray snurra_rekordbox_xml(const QStringList &paths, const QString &name);
QByteArray snurra_scans_json(const QStringList &paths);

#endif
