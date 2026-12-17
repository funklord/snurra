#include "snurra/hot_cues.h"

#include <QSettings>
#include <QStandardPaths>
#include <QStringList>

#include <algorithm>

#include "snurra/beats.h"

namespace {
QString hot_cue_file() { return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/snurra/hot-cues.ini"); }
}

snurra_hot_cues snurra_kept_hot_cues(const QString &path, int audio_track, bool *kept) {
	const QStringList values = QSettings(hot_cue_file(), QSettings::IniFormat).value(snurra_kept_key(path, audio_track)).toStringList();
	if (kept) *kept = values.size() >= SNURRA_HOT_CUES;
	snurra_hot_cues cues;
	for (int i = 0; i < SNURRA_HOT_CUES && i < values.size(); ++i) {
		snurra_hot_cue_t &one = cues[size_t(i)];
		one.at_us = values[i].toLongLong();
		one.name = values.value(SNURRA_HOT_CUES + i);
		const QColor colour = QColor::fromString(values.value(2 * SNURRA_HOT_CUES + i));
		one.colour = colour.isValid() ? colour.rgb() : 0;
		one.loop_us = one.at_us >= 0 ? std::max<qint64>(0, values.value(3 * SNURRA_HOT_CUES + i).toLongLong()) : 0;
	}
	return cues;
}

void snurra_keep_hot_cues(const QString &path, int audio_track, const snurra_hot_cues &cues) {
	QStringList places, names, colours, loops;
	for (const snurra_hot_cue_t &one : cues) {
		places << QString::number(one.at_us);
		names << one.name;
		colours << (one.colour ? QColor::fromRgb(one.colour).name() : QString());
		loops << (one.loop_us > 0 && one.at_us >= 0 ? QString::number(one.loop_us) : QString());
	}
	/* The loops after the rest, so a file kept before them reads as it did. */
	if (std::any_of(cues.begin(), cues.end(), [](const snurra_hot_cue_t &one) { return one.loop_us > 0; })) colours += loops;
	/* None left is kept too, as blanks: cleared by hand, the ones found
	 * by themselves would be back at the next load. */
	QSettings(hot_cue_file(), QSettings::IniFormat).setValue(snurra_kept_key(path, audio_track), places + names + colours);
}
