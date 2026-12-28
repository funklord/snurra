#ifndef SNURRA_STEMS_UPKEEP_H
#define SNURRA_STEMS_UPKEEP_H

#include <QDateTime>
#include <QObject>
#include <QStringList>

#include <atomic>
#include <functional>
#include <mutex>

class QTimer;

/*
 * The stems kept up to date by snurra itself (project.md sec 3e, *Kept up
 * to date by itself*; the holder, 2026-12-28: "yes the stems should be
 * kept up to date"; 2026-12-30: never deleted, only an invalidated one
 * replaced by a better): snurra_separation::sweep
 * run in the background, at most once a day, only while nothing plays and
 * snurra is neither at rest nor behind, on a thread of its own behind
 * everything else on the machine; stopped where something starts to play
 * or it rests, and then tried again later, not counted as the day's. What
 * it finds out of date is made again last of all by the scanner
 * (snurra_scanner::remake_stems). Each removal is logged at info, and the
 * last sweep's day and what it removed are kept for the menu to say.
 */
class snurra_stems_upkeep : public QObject {
	Q_OBJECT
public:
	static snurra_stems_upkeep &shared();

	/* Looked at from FIRST_LOOK_MS after this, and every LOOK_MS: `tunes`
	 * the library's, asked on this thread; those under the music folder
	 * are added to them off it. Called once, by the program. */
	void start(std::function<QStringList()> tunes);
	static constexpr int FIRST_LOOK_MS = 2 * 60 * 1000;
	static constexpr int LOOK_MS = 10 * 60 * 1000;
	static constexpr qint64 EVERY_SECS = 24 * 3600;

	/* Whether nothing plays now; by default, nothing heard going out for
	 * ten seconds. From any thread. The tests' seam. */
	void set_quiet(std::function<bool()> quiet);
	/* Whether a sweep is due at `now`: none ended in the last day. */
	static bool due(const QDateTime &now);
	/* A sweep started if due at `now`, nothing plays and snurra is in
	 * front and awake; whether one was. */
	bool look(const QDateTime &now = QDateTime::currentDateTime());
	bool running() const { return m_running.load(); }
	/* Stops one going on; it is tried again at a look after. */
	void stop();

	/* The last sweep that ended: when (invalid: none yet), how many stem
	 * files it removed and their bytes. */
	struct last_t {
		QDateTime at;
		int removed = 0;
		qint64 bytes = 0;
	};
	static last_t last();

signals:
	/* A sweep ended, `finished` false where it was stopped halfway. */
	void swept(bool finished, int removed, qint64 bytes, int remade);

private:
	snurra_stems_upkeep();
	bool quiet() const;
	bool may_go() const;

	std::function<QStringList()> m_tunes;
	mutable std::mutex m_quiet_lock;
	std::function<bool()> m_quiet;
	QTimer *m_timer = nullptr;
	std::atomic<bool> m_running{ false };
	std::atomic<bool> m_stop{ false };
};

#endif
