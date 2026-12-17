#ifndef SNURRA_HOT_CUES_H
#define SNURRA_HOT_CUES_H

#include <QColor>
#include <QString>

#include <array>

/* A tune's eight pads as a person left them (snurra_tile::hot_cue): kept
 * with their own data, not the cache's, by the track's kept key (beats.h)
 * and no stamp, so a file retagged keeps its places. */
struct snurra_hot_cue_t {
	qint64 at_us = -1;     /* -1 none */
	QString name;
	QRgb colour = 0;       /* 0: the one blue */
	qint64 loop_us = 0;    /* a saved loop's length, 0 a plain cue */
};
constexpr int SNURRA_HOT_CUES = 8;
using snurra_hot_cues = std::array<snurra_hot_cue_t, SNURRA_HOT_CUES>;

/* As kept, all none where nothing is; `kept`, where given, whether the
 * person ever set or cleared one. */
snurra_hot_cues snurra_kept_hot_cues(const QString &path, int audio_track, bool *kept = nullptr);
void snurra_keep_hot_cues(const QString &path, int audio_track, const snurra_hot_cues &cues);

#endif
