#ifndef SNURRA_STEM_SUM_H
#define SNURRA_STEM_SUM_H

#include <QString>
#include <QStringList>

#include <cstdint>
#include <vector>

/*
 * Whether stems add up to the tune they were made of (project.md
 * #stem-sum). Demucs turns each stem that would clip down by its own peak
 * unless told not to: the drums alone too quiet, and some of them left
 * where they were taken out. Weighed here, put right, and weighed again
 * after every separation; stems that do not add up are not kept.
 */

/* What Demucs works at, and the stems are kept at. */
constexpr int SNURRA_STEM_RATE = 44100;
/* Left over past this, in dB of the tune, with their levels put right, and
 * they are not its stems: Demucs' own error is 19 to 37 dB under it, and
 * another tune's are over it. */
constexpr double SNURRA_STEMS_APART_DB = -12;
/* And past this once what was left over is given to one of them: 16 bits'
 * own rounding is some 80 dB under. */
constexpr double SNURRA_STEMS_WHOLE_DB = -60;
/* Kept ones are called right from here: their levels are, whatever the rest. */
constexpr double SNURRA_STEMS_RIGHT_DB = -25;

/* One stem: a sound track of a file, turned up by `level`. */
struct snurra_stem_sound {
	QString file;
	int track = 0;
	double level = 1;
};

struct snurra_stem_sum {
	bool read = false;        /* all of them were; else why not */
	QString why;
	double left_db = 0;       /* the tune less their sum, as they are, in dB of the tune */
	double right_db = 0;      /* and with `levels` and `late` put right */
	std::vector<double> levels;   /* what each is to be turned up by: 1 but for one Demucs turned down */
	std::vector<double> peaks;    /* as they are */
	int late = 0;             /* frames they begin after the tune does */
	bool as_it_is() const;    /* nothing to put right */
};

snurra_stem_sum snurra_weigh_stems(const QString &tune, const std::vector<snurra_stem_sound> &stems);

/* The stems put right, into `folder`, a FLAC of 16 bits each by its name:
 * turned up and moved as `sum` says, and all of them down by one level,
 * `kept_at`, where the loudest would not fit -- to be turned up by 1 over
 * it as they are read, which a file's SNURRA_STEMS_LEVEL tells the source
 * (source.h). Their files, empty with the reason in `why`.
 *
 * What they leave over of `tune` goes into the one named
 * SNURRA_STEM_TAKES_REST, so that all of them together are the tune: the
 * rumble Demucs leaves out of every stem, and its own error. None so
 * named, or no tune given, and it stays left over. */
constexpr char SNURRA_STEM_TAKES_REST[] = "other";
QStringList snurra_right_stems(const QString &tune, const std::vector<snurra_stem_sound> &stems, const snurra_stem_sum &sum, const QStringList &names,
                               const QString &folder, double &kept_at, QString &why);

#endif
