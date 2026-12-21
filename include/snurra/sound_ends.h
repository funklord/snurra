#ifndef SNURRA_SOUND_ENDS_H
#define SNURRA_SOUND_ENDS_H

#include <QStringList>

class QThreadPool;

#include <cstdint>
#include <functional>
#include <vector>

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

/*
 * A music folder played in order (the holder, 2026-12-19: "What's the best
 * way to play songs in order in a dir and continue from dir to next dir?"):
 * a folder's own files, then the folders in it, each the same way, then the
 * one after it -- never out of `root`. The next folder after `folder` in
 * that order with anything to play in it, and what is to be played; empty
 * at the end of `root`. A link back to a folder it is in is passed by.
 */
QStringList in_next_folder(const QString &folder, const QString &root, const std::function<bool()> &stop);
/* A folder's own files to play, in order; and the first of a whole tree. */
QStringList in_folder(const QString &folder);
QStringList first_in(const QString &root, const std::function<bool()> &stop);
/* How far from `path` its playing goes on: all of `music` where it is in
 * there, else its own folder and those in it -- the folders beside a file
 * in Downloads or /tmp are nobody's next album. */
QString root_for(const QString &path, const QString &music);

/* The first that plays and sounds of `after`, then of the folders that
 * come after the last of those -- `root` empty, only `after`. */
struct next_t {
	QString path;                /* empty: none */
	int64_t first = -1, length = 0;
	std::vector<float> begins;   /* its first tenth of a second of sound */
};
next_t next_after(const QString &now, const QStringList &after, const QString &root, int rate, const std::function<bool()> &stop);

/* Where to look for the next: threads of its own, not Qt's global pool,
 * where a scan, a beat map or the lyrics' hearing may hold every thread
 * for minutes, and the next was found after the last had ended -- or
 * never played (onward_test, a_folder_plays_on_while_the_pool_is_busy). */
QThreadPool *pool();
}

#endif
