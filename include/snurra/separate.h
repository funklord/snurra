#ifndef SNURRA_SEPARATE_H
#define SNURRA_SEPARATE_H

#include <QMap>
#include <QObject>
#include <QString>

#include <functional>
#include <memory>

class QProcess;
class QTemporaryDir;
struct snurra_stems_keeping;

/*
 * A plain track separated into stems (project.md sec 3e, step 2): Demucs
 * run as an outside tool, once, and what it makes kept as one file -- the
 * track's own sound first, as a stem file's mix is, then drums, bass,
 * other and vocals, each a sound track named by its title -- opened as any
 * other stem file is (snurra_stem_names).
 *
 * Kept beside the track (the holder, 2026-12-24: "keep stems beside the
 * music, cache as fallback"), in a hidden folder of its own folder,
 * .snurra-stems/<its file's name>/<its name>.stem.mka, so a folder copied
 * to a stick or a deck carries them; a folder that cannot be written is
 * said once and left, and they go in the cache instead. The file says in
 * its own tags which track it was made of -- its size, its time and a mark
 * of its first and last 64 KiB -- so one whose track has changed is not
 * used, and one whose track was copied, a new time and all, still is.
 * Written beside under scan/beside, the switch for everything snurra
 * writes into a music folder; found there either way.
 * Matroska rather than MP4 so that the track's own sound is copied as it
 * is, whatever its codec: MP4 holds no Vorbis, and copying keeps it bit
 * for bit.
 *
 * What Demucs made is written off the thread the separation lives on --
 * 100 to 150 MB to a USB 2 stick or a network's share takes 10 to 30 s,
 * which on the GUI's thread froze the decks mid-set -- and finished() or
 * failed() come back to it when that is done.
 */
class snurra_separation : public QObject {
	Q_OBJECT
	friend struct snurra_stems_keeping;
public:
	explicit snurra_separation(QObject *parent = nullptr);
	~snurra_separation() override;

	/* Demucs: $SNURRA_DEMUCS, else `demucs` on the path or in
	 * ~/.local/bin, where pip puts it. Empty when there is none. */
	static QString program();
	/* Where `path`'s stems are kept in the cache, made or not: by its
	 * absolute path, size and time, so a file changed is separated again. */
	static QString kept_file(const QString &path);
	/* Where they are kept beside it, made or not. */
	static QString beside_file(const QString &path);
	/* Its stems, if they were made already and are of it as it is now --
	 * beside it first, then the cache; else empty. From any thread. The
	 * answer is kept for KEPT_CHECKED_MS before the files are looked at
	 * again, so a menu over many tracks, or a caller asking often, does
	 * not stat a music folder each time (a mount stalled stalls whoever
	 * asks); a separation's end answers anew at once. */
	static QString kept(const QString &path);
	static constexpr int KEPT_CHECKED_MS = 2000;
	/* How many times kept() has gone to the files, for tests. */
	static int looked();

	/* Starts on `path`; false with the reason in error() when it cannot
	 * (no Demucs, one running, not a file). */
	bool start(const QString &path);
	void cancel();
	/* Demucs running, or what it made being written. */
	bool running() const { return m_process != nullptr || m_keeping != nullptr; }
	QString error() const { return m_error; }
	QString source() const { return m_path; }

signals:
	/* 0 to 100, as Demucs says it. */
	void progress(int percent);
	void finished(const QString &kept);
	void failed(const QString &why);

private:
	void launch(bool on_cpu);
	void ended();
	void fail(const QString &why);
	void kept_done(const std::shared_ptr<snurra_stems_keeping> &job);
	QProcess *m_process = nullptr;
	/* What Demucs made being written, off this thread; null when not. */
	std::shared_ptr<snurra_stems_keeping> m_keeping;
	QTemporaryDir *m_work = nullptr;
	QString m_path;
	QString m_error;
	QByteArray m_said;
	bool m_on_cpu = false;
};

/* The hidden folder, in a track's own folder, its stems are kept in. */
constexpr const char *SNURRA_STEMS_BESIDE_NAME = ".snurra-stems";

/* `stems` -- named in order -- under `path`'s own sound into `to`, every
 * packet copied, the file's own tags `tags` laid over the track's. False
 * with the reason in `why`, and FFmpeg's code for it in `error` (an
 * AVERROR, AVERROR(errno) where the system refused). */
bool snurra_mux_stems(const QString &path, const QStringList &stems, const QStringList &names, const QString &to,
                      QString *why, const QMap<QString, QString> &tags = {}, int *error = nullptr);

/* For tests: called on the writer's thread before what Demucs made is
 * written, so a test can make the write slow and see where it runs. */
extern std::function<void()> snurra_stems_keeping_hook;

#endif
