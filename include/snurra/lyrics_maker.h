#ifndef SNURRA_LYRICS_MAKER_H
#define SNURRA_LYRICS_MAKER_H

#include <atomic>
#include <memory>

#include "snurra/lyric_fit.h"
#include <QObject>
#include <QString>

class QProcess;
class QTemporaryDir;
class snurra_separation;

/*
 * Lyrics made from a track (project.md sec 3h): its vocals -- the stem
 * Demucs makes, separated first where the track has no stems yet -- heard
 * by Whisper, run as an outside tool as Demucs is, each word with its
 * time; kept as LRC where snurra_lyrics_kept_file says, so they are made
 * once. Steps, each said by progress(): separating, taking the vocals out
 * (ffmpeg, which Whisper itself needs), hearing them.
 */
class snurra_lyrics_maker : public QObject {
	Q_OBJECT
public:
	explicit snurra_lyrics_maker(QObject *parent = nullptr);
	~snurra_lyrics_maker() override;

	/* Whisper: $SNURRA_WHISPER, else `whisper` on the path, in ~/.local/bin,
	 * or beside Demucs, in whose environment it may have been put. Empty
	 * when there is none. */
	static QString program();
	/* The model asked of it: $SNURRA_WHISPER_MODEL, else "turbo". */
	static QString model();

	/* Starts on `track`; false with the reason in error() when it cannot
	 * (no Whisper, no Demucs and no stems, one running, not a file). */
	bool start(const QString &track);
	/* For a track with no stems, its vocals separated for this alone, in
	 * its own scratch, and not kept (scanner.h, ahead): a library's stems
	 * would be terabytes. Before start(). */
	void set_vocals_only(bool only) { m_vocals_only = only; }
	void cancel();
	bool running() const;
	QString error() const { return m_error; }
	QString source() const { return m_track; }

signals:
	/* What it is doing, and how far through that, 0 to 100. */
	void progress(const QString &doing, int percent);
	void finished(const QString &kept);
	void failed(const QString &why);

private:
	void from_stems(const QString &stems);
	void separate_vocals(bool on_cpu = false);
	/* On the graphics card, as Whisper chooses, and again on the processor
	 * where the card has no room. */
	void hear(const QString &vocals, bool on_cpu = false);
	/* First whether anybody sings in it: where nobody does, Whisper is not
	 * asked, and none kept. */
	void look_for_voice(const QString &vocals);
	void keep(const snurra_lyrics &lyrics, const QString &language);
	void heard();
	void fail(const QString &why);
	QProcess *run(const QString &program, const QStringList &arguments);
	snurra_separation *m_separation = nullptr;
	QProcess *m_process = nullptr;
	QTemporaryDir *m_work = nullptr;
	QString m_track;
	bool m_vocals_only = false;
	QString m_error;
	QByteArray m_said;
	snurra_voice m_voice;
	std::shared_ptr<std::atomic<bool>> m_looking;   /* for one: told to stop by true */
};

#endif
