#ifndef SNURRA_SEPARATE_H
#define SNURRA_SEPARATE_H

#include <QList>
#include <QMap>
#include <QObject>
#include <QString>

#include <functional>
#include <memory>

class QProcess;

/*
 * A program that works for minutes on every core -- Demucs, Whisper --
 * started behind what plays, at nice 10 as the scanner's threads are,
 * whatever this process has: it inherited snurra's own priority, and so
 * wanted the processors as much as the sound did (2026-12-30, forty
 * threads of it beside a set that stuttered; raised, snurra raised them
 * with it). To be called before the process is started.
 */
void snurra_step_back(QProcess *process);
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
	 * absolute path, size and time. Where that finds none, kept() looks
	 * through the cache for stems of the same sound (sound_key), so a
	 * track moved, renamed or retagged keeps its stems. */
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
	/* `path`'s stems as they are said to be wrong, or right after all:
	 * kept() gives none then, until they are made again. The files stay. */
	static void refuse(const QString &path, bool wrong);
	/*
	 * How `tune`'s kept stems add up to it (stem_sum.h, project.md
	 * #stem-sum): read only. And those made before that was looked at put
	 * right where they are, without Demucs: turned up and moved as the
	 * tune says, written over the old only once they add up. What was
	 * done or found, for a person; false where they do not add up, or
	 * there are none.
	 */
	static bool weigh_kept(const QString &tune, QString &said);
	static bool mend_kept(const QString &tune, QString &said);
	/* How many times kept() has gone to the files, for tests. */
	static int looked();

	/*
	 * A track's sound, as a key that stays when the file is moved,
	 * renamed or retagged (project.md sec 3e, *Found again by its
	 * sound*): the codec, its rate and channels, and a SHA-1 of the first
	 * 256 KiB of the sound's own packets -- what a stem file's mix holds
	 * bit for bit -- 16 hex. Of a stem file, its mix's. Empty where the
	 * file has no sound FFmpeg can read. Kept by path, size and time, so
	 * a file is read for it once while snurra runs.
	 */
	static QString sound_key(const QString &path);

	/* A stem file of the cache, never one beside the music: what it is,
	 * the track it was made of where that was written down (stems made
	 * before 2026-12-28 say none), and the bytes of its files. */
	struct cached_t {
		QString file, source, sound;
		qint64 bytes = 0;
	};
	/* How many stem files the cache holds, and their bytes: sizes only,
	 * nothing opened. */
	static qint64 cache_bytes(int *count);
	/* Every one, each one's sound read where it was not written down
	 * (and then written beside it, so once). */
	static QList<cached_t> cached();
	/* Those no tune answers to: their track not where it was, and no
	 * tune of `tunes` of their sound. `going` is told how far, and false
	 * from it stops all, nothing found. Only ever at a person's press. */
	static QList<cached_t> unanswered(const QStringList &tunes, const std::function<bool(int done, int of)> &going = {});
	/* Those removed from the cache, their folder with them where it is
	 * left empty; how many bytes were freed, and in `removed` how many. */
	static qint64 remove_cached(const QList<cached_t> &which, int *removed = nullptr);
	/* Every stem file in the cache; a separation's own work is left. */
	static qint64 remove_all_cached(int *removed = nullptr);

	/*
	 * The stems kept up to date, unasked (project.md sec 3e, *Kept up to
	 * date by itself*; the holder, 2026-12-28: "yes the stems should be
	 * kept up to date, and delete unnecessary ones"; 2026-12-30: "you
	 * shouldn't be deleting them, only if they are invalidated should you
	 * overwrite them with the better version"). Removed: only stems out of
	 * date -- of an older version, or of their track's sound since changed
	 * -- of a tune that has current ones elsewhere. Where it has none, the
	 * tune is in `remake`, its stale stems with it, removed only once the
	 * new are kept (remove_superseded). Stems whose track is not found are
	 * kept, always: it may be on a share not mounted or a stick pulled out.
	 * Those beside a track moved go beside it where it is now, or into the
	 * cache where nothing may be written there.
	 * `folders` are where .snurra-stems are looked for; `going` is asked
	 * before each file, and false stops all, `finished` false.
	 */
	struct swept_t {
		struct removed_t {
			QString file;
			qint64 bytes = 0;
			QString why;
		};
		struct remake_t {
			QString tune;
			QStringList stale;
		};
		QList<removed_t> removed;
		qint64 bytes = 0;
		QList<remake_t> remake;
		int moved = 0;     /* beside stems of a tune moved, moved with it */
		int unfound = 0;   /* kept, no tune found of them */
		bool finished = false;
	};
	static swept_t sweep(const QStringList &tunes, const QStringList &folders, const std::function<bool()> &going = {});
	/* `tune`'s `stale` stems, once its new ones are kept as `kept`: each
	 * removed, but `kept` itself and none that is not snurra's own stem
	 * file (the cache's, or one in a .snurra-stems folder). The bytes. */
	static qint64 remove_superseded(const QString &tune, const QStringList &stale, const QString &kept);
	/* The stems' version written now (raised when Demucs's model or how
	 * stems are kept changes), and a stem file's, from its .version in
	 * the cache or its tags beside; 0 where it says none it can read. */
	static int version();
	static int version_of(const QString &stems);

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
