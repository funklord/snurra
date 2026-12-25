#ifndef SNURRA_DRUM_SOUNDS_H
#define SNURRA_DRUM_SOUNDS_H

#include <QObject>
#include <QString>

#include <atomic>
#include <memory>
#include <vector>

#include "snurra/fx.h"

/*
 * What the drum pads play: the sounds snurra makes (fx.h), or a file of
 * one's own for any of the four, as an RMX-1000's X-pad plays the samples
 * on its card. One set for every deck and the master, remembered
 * (drums/kick, ...; snurra's own keeps nothing). The GUI thread's; a file
 * is decoded on another, its first SECONDS alone.
 */
/* A file's first `seconds`, stereo at 48 kHz, its end faded where it is
 * cut short; none where it has no sound or `stop` came. Any thread but
 * the audio callback's; the drum pads' and the sampler's (sound_fx.h). */
std::shared_ptr<const snurra_sample> snurra_decode_sample(const QString &path, int seconds, const std::shared_ptr<std::atomic<bool>> &stop);
/* A file an Android picker gives ("content:"), copied into `folder` by
 * the name its provider gives it -- it may not be read again after a
 * restart -- through qtkit_open_picked; any other, as it is. The copy
 * that `replacing` names is written over. The copy's path, or `path`
 * where it could not be copied. */
QString snurra_keep_picked(const QString &path, const QString &folder, const QString &replacing);

class snurra_drum_sounds : public QObject {
	Q_OBJECT
public:
	/* The one set of this process. */
	static snurra_drum_sounds &all();
	~snurra_drum_sounds() override;

	static constexpr int SECONDS = 10;
	/* None: snurra's own, or a file not decoded yet, or that cannot be. */
	std::shared_ptr<const snurra_sample> sound(snurra_fx::hit_t hit) const { return m_sounds[hit]; }
	/* The file chosen; empty, snurra's own. */
	QString path(snurra_fx::hit_t hit) const { return m_paths[hit]; }
	/* Whether the file chosen has no sound to play: snurra's own is heard. */
	bool failed(snurra_fx::hit_t hit) const { return m_failed[hit]; }
	/* A file an Android picker gives ("content:") is copied among the
	 * program's own, since it may not be read again after a restart. */
	void choose(snurra_fx::hit_t hit, const QString &path);
	/* A sound sampled (stereo frames at `rate`): kept as a file among the
	 * program's own, chosen as a file is. */
	bool take(snurra_fx::hit_t hit, const std::vector<float> &stereo, int rate);

signals:
	void changed();

private:
	explicit snurra_drum_sounds(QObject *parent);
	void load(snurra_fx::hit_t hit);
	std::shared_ptr<const snurra_sample> m_sounds[snurra_fx::HITS];
	QString m_paths[snurra_fx::HITS];
	bool m_failed[snurra_fx::HITS] = {};
	int m_asked[snurra_fx::HITS] = {};   /* counted: an older file's decoding comes to nothing */
	std::shared_ptr<std::atomic<bool>> m_stop;
};

#endif
