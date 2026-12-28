#include "snurra/app_state.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QLoggingCategory>
#include <QTimer>
#include <QWidget>

#include <atomic>

#if defined(Q_OS_LINUX) || defined(Q_OS_ANDROID)
#include <pthread.h>
#endif

#include "snurra/clock.h"
#include "snurra/engine.h"
#include "snurra/scanner.h"

Q_LOGGING_CATEGORY(app_state_log, "snurra.app_state", QtInfoMsg)

namespace {
/* Heard going out this recently: still playing, a tune's quiet bar too. */
constexpr int64_t HEARD_US = 2000000;
/* How often what keeps it awake is asked, behind. */
constexpr int WATCH_MS = 500;
/* And how long nothing must have, before it rests: a train's next tune
 * follows the last one's end within 50 ms, after its quiet ending. */
constexpr int REST_AFTER_MS = 5000;

std::atomic<bool> &at_rest() {
	static std::atomic<bool> resting{ false };
	return resting;
}

const char *state_name(Qt::ApplicationState state) {
	switch (state) {
	case Qt::ApplicationSuspended: return "suspended";
	case Qt::ApplicationHidden: return "hidden";
	case Qt::ApplicationInactive: return "inactive";
	case Qt::ApplicationActive: return "active";
	}
	return "unknown";
}
}

snurra_app_state &snurra_app_state::shared() {
	static snurra_app_state *one = new snurra_app_state;   /* the GUI thread's, for the process */
	return *one;
}

snurra_app_state::snurra_app_state() : m_rest_after_ms(REST_AFTER_MS) {
	m_watch = new QTimer(this);
	m_watch->setInterval(WATCH_MS);
	connect(m_watch, &QTimer::timeout, this, &snurra_app_state::look);
}

bool snurra_app_state::behind() const {
	return m_state == Qt::ApplicationHidden || m_state == Qt::ApplicationSuspended;
}

void snurra_app_state::keep_awake_while(std::function<bool()> busy) {
	if (busy) m_busy.push_back(std::move(busy));
}

bool snurra_app_state::busy() const {
	const int64_t heard = snurra_heard_last_us();
	if (heard != 0 && snurra_clock_us() - heard < HEARD_US) return true;
	for (const std::function<bool()> &one : m_busy)
		if (one()) return true;
	return false;
}

void snurra_app_state::set_state(Qt::ApplicationState state) {
	if (state == m_state) return;
	qCDebug(app_state_log, "the application is %s, was %s", state_name(state), state_name(m_state));
	m_state = state;
	/* Watched while behind, for what starts or stops playing there: a
	 * notification's play, a controller's, the train's last tune ending. */
	if (behind()) m_watch->start();
	else m_watch->stop();
	look();
}

/* Kept short: Qt's Android plugin calls this from inside its own state
 * change, which also draws the windows again; nothing here draws. */
void snurra_app_state::look() {
	if (!behind() || busy()) {
		m_quiet.invalidate();
		if (m_resting) wake();
		return;
	}
	if (!m_quiet.isValid()) m_quiet.start();
	if (!m_resting && m_quiet.elapsed() >= m_rest_after_ms) rest();
}

void snurra_app_state::rest() {
	m_resting = true;
	at_rest().store(true);
	/* The windows' timers that repeat: what draws, polls and counts for a
	 * screen nobody sees. A single shot ends by itself and is left; so
	 * is what is not a window's (Qt's own, the hang watch's beat). */
	m_stopped.clear();
	for (QWidget *top : QApplication::topLevelWidgets()) {
		for (QTimer *timer : top->findChildren<QTimer *>()) {
			if (!timer->isActive() || timer->isSingleShot()) continue;
			timer->stop();
			m_stopped.emplace_back(timer);
		}
	}
	const int left = snurra_scanner::shared().left();
	snurra_scanner::shared().set_paused(true);
	qCInfo(app_state_log, "behind (%s) with nothing playing: the analysis paused with %d tunes left in full, %d timers stopped, the sound output held",
	       state_name(m_state), left, int(m_stopped.size()));
	emit resting_changed(true);
}

void snurra_app_state::wake() {
	m_resting = false;
	at_rest().store(false);
	int started = 0;
	for (const QPointer<QTimer> &timer : m_stopped) {
		/* Started again by its owner meanwhile, or gone: as it is. */
		if (!timer || timer->isActive()) continue;
		timer->start();
		++started;
	}
	m_stopped.clear();
	snurra_scanner::shared().set_paused(false);
	if (behind()) qCInfo(app_state_log, "something plays behind: the analysis goes on, %d timers started again", started);
	else qCInfo(app_state_log, "in front again (%s): the analysis goes on, %d timers started again", state_name(m_state), started);
	emit resting_changed(false);
}

bool snurra_app_at_rest() {
	return at_rest().load();
}

void snurra_app_state_changed(Qt::ApplicationState state) {
	snurra_app_state::shared().set_state(state);
}

void snurra_follow_app_state() {
#ifdef Q_OS_ANDROID
	QObject::connect(qGuiApp, &QGuiApplication::applicationStateChanged, &snurra_app_state::shared(), &snurra_app_state_changed);
	snurra_app_state_changed(QGuiApplication::applicationState());
#else
	qCDebug(app_state_log, "not following the application's state: a desktop's window behind goes on as in front");
#endif
}

void snurra_name_thread(const char *name) {
#if defined(Q_OS_LINUX) || defined(Q_OS_ANDROID)
	char cut[16] = {};
	for (int i = 0; i < 15 && name[i]; ++i) cut[i] = name[i];
	pthread_setname_np(pthread_self(), cut);
#else
	Q_UNUSED(name);
#endif
}
