#ifndef SNURRA_SOUND_ENDS_H
#define SNURRA_SOUND_ENDS_H

#include <QStringList>

#include <cstdint>
#include <functional>

class snurra_source;

/*
 * Where a file's sound begins and ends, the silence before and after it
 * left out (continuous play, project.md sec 3f): what an encoder put in
 * front or filled its last block with and the file does not say -- an MP3
 * with no gapless tag -- and the seconds of nothing many a track ends in.
 * Silence is all of it under SILENT, some -72 dB, which no room hears: a
 * quiet passage or a record's surface is sound, and is kept.
 *
 * Both read `source` and leave it anywhere; off the UI thread.
 */
namespace snurra_sound_ends {
constexpr float SILENT = 0.00025f;

/* The first frame that sounds; -1 where none does, or `stop` gave up. */
int64_t first(snurra_source &source, const std::function<bool()> &stop);
/* The frame after the last that sounds, read backwards from the end, so a
 * long file costs its silence and not its length; -1 as above. `length`
 * is told the frame the file was read to. */
int64_t last(snurra_source &source, int rate, int64_t &length, const std::function<bool()> &stop);

/* What comes after `path` in its own folder: the files to play there, in
 * the order people count (2 before 10). */
QStringList after_in_folder(const QString &path);
}

#endif
