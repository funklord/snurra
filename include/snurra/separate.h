#ifndef SNURRA_SEPARATE_H
#define SNURRA_SEPARATE_H

#include <QObject>
#include <QString>

class QProcess;
class QTemporaryDir;

/*
 * A plain track separated into stems (project.md sec 3e, step 2): Demucs
 * run as an outside tool, once, and what it makes kept as one file -- the
 * track's own sound first, as a stem file's mix is, then drums, bass,
 * other and vocals, each a sound track named by its title -- in the cache,
 * where a stem file is opened from as any other is (snurra_stem_names).
 * Matroska rather than MP4 so that the track's own sound is copied as it
 * is, whatever its codec: MP4 holds no Vorbis, and copying keeps it bit
 * for bit.
 */
class snurra_separation : public QObject {
	Q_OBJECT
public:
	explicit snurra_separation(QObject *parent = nullptr);
	~snurra_separation() override;

	/* Demucs: $SNURRA_DEMUCS, else `demucs` on the path or in
	 * ~/.local/bin, where pip puts it. Empty when there is none. */
	static QString program();
	/* Where `path`'s stems are kept, made or not: by its absolute path,
	 * size and time, so a file changed is separated again. */
	static QString kept_file(const QString &path);
	/* Its stems, if they were made already; else empty. */
	static QString kept(const QString &path);

	/* Starts on `path`; false with the reason in error() when it cannot
	 * (no Demucs, one running, not a file). */
	bool start(const QString &path);
	void cancel();
	bool running() const { return m_process != nullptr; }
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
	QProcess *m_process = nullptr;
	QTemporaryDir *m_work = nullptr;
	QString m_path;
	QString m_error;
	QByteArray m_said;
	bool m_on_cpu = false;
};

/* `stems` -- named in order -- under `path`'s own sound into `to`, every
 * packet copied. False with the reason in `why`. */
bool snurra_mux_stems(const QString &path, const QStringList &stems, const QStringList &names, const QString &to,
                      QString *why);

#endif
