#ifndef SNURRA_APP_STATE_H
#define SNURRA_APP_STATE_H

#include <QElapsedTimer>
#include <QObject>
#include <QPointer>

#include <functional>
#include <vector>

class QTimer;

/*
 * Whether the program is in front, and what it leaves undone behind
 * (project.md #behind). Android keeps snurra's event loop running there
 * (android.app.background_running, for a train's next tune), so every
 * timer went on ticking and every scan went on scanning, and Android ended
 * the program for the processor time it took while nothing played: 4 to
 * 25 % of a core over five minutes, against its limit of 10 % and later 2
 * (the Fold3, twenty times from 2026-12-19).
 *
 * At rest is behind -- Qt::ApplicationHidden or Suspended; never Inactive,
 * a window without the focus, which is all a desktop ever says -- with
 * nothing playing -- no tile playing, nothing heard going out for two
 * seconds, nothing else that keeps it awake -- for five seconds. Then the
 * analysis is paused (scanner.h), the windows' repeating timers stopped
 * and the sound output held; in front again, or something playing, all of
 * it goes on.
 *
 * Only Android tells the real state (snurra_follow_app_state): a desktop's
 * minimised window goes on scanning, as it did.
 */
class snurra_app_state : public QObject {
	Q_OBJECT
public:
	static snurra_app_state &shared();

	Qt::ApplicationState state() const { return m_state; }
	bool behind() const;
	bool resting() const { return m_resting; }
	/* Kept awake while `busy` says so, behind too: tiles playing, a
	 * microphone listened to. Asked twice a second while behind. */
	void keep_awake_while(std::function<bool()> busy);
	/* How long behind with nothing to do before it rests: five seconds,
	 * less in a test. */
	void set_rest_after(int ms) { m_rest_after_ms = ms; }
	/* How many timers the last rest stopped; for the tests. */
	int timers_stopped() const { return int(m_stopped.size()); }

	/* The state as the platform says it: the seam the tests drive. */
	void set_state(Qt::ApplicationState state);

signals:
	void resting_changed(bool resting);

private:
	snurra_app_state();
	bool busy() const;
	void look();
	void rest();
	void wake();

	Qt::ApplicationState m_state = Qt::ApplicationActive;
	bool m_resting = false;
	QElapsedTimer m_quiet;   /* behind with nothing to do, since */
	int m_rest_after_ms;
	QTimer *m_watch = nullptr;
	std::vector<std::function<bool()>> m_busy;
	std::vector<QPointer<QTimer>> m_stopped;
};

/* Whether it rests now, asked from any thread. */
bool snurra_app_at_rest();

/* What QGuiApplication::applicationStateChanged says, given on. */
void snurra_app_state_changed(Qt::ApplicationState state);
/* Follows the application's state, on Android alone (see above). */
void snurra_follow_app_state();

/* This thread named, as `top -H` and a tombstone show it: 15 letters. */
void snurra_name_thread(const char *name);

#endif
