#include "snurra/motion.h"

#include <QApplication>
#include <QEvent>
#include <QLoggingCategory>
#include <QMouseEvent>
#include <QStyleHints>
#include <QTimer>
#include <QWidget>

#include <algorithm>

#include "snurra/app_state.h"
#include "snurra/clock.h"
#include "snurra/engine.h"

Q_LOGGING_CATEGORY(motion_log, "snurra.motion", QtInfoMsg)

namespace {
/* How often what moves is asked, while anything does. */
constexpr int LOOK_MS = 250;
/* Still this long after the last movement: a meter has fallen, a fade
 * ended, a finger lifted between two taps. */
constexpr int STILL_AFTER_MS = 1500;
/* Heard going out this recently: a tune's quiet bar still moves the
 * meters. */
constexpr int64_t HEARD_US = 2000000;
/* GTK's gtk-cursor-blink-timeout: a text cursor blinks for ten seconds
 * after the last key or press, then stands. */
constexpr int BLINK_FOR_MS = 10000;
}

snurra_motion &snurra_motion::shared() {
	static snurra_motion *one = new snurra_motion;   /* the GUI thread's, for the process */
	return *one;
}

snurra_motion::snurra_motion() : m_still_after_ms(STILL_AFTER_MS) {
	m_moved.start();
	m_look = new QTimer(this);
	m_look->setInterval(LOOK_MS);
	connect(m_look, &QTimer::timeout, this, &snurra_motion::look);
	m_look->start();
	m_blink_rest = new QTimer(this);
	m_blink_rest->setSingleShot(true);
	m_blink_rest->setInterval(BLINK_FOR_MS);
	connect(m_blink_rest, &QTimer::timeout, this, [this] {
		const int flash = QGuiApplication::styleHints()->cursorFlashTime();
		if (flash <= 0) return;
		m_flash_ms = flash;
		QGuiApplication::styleHints()->setCursorFlashTime(0);
		qCDebug(motion_log, "no key or press for %d ms: the text cursor stands, its %d ms blink held", m_blink_rest->interval(), flash);
	});
	m_blink_rest->start();
	if (qApp) qApp->installEventFilter(this);
	/* In front again from rest behind (app_state.h): what is shown looks
	 * again at once. */
	connect(&snurra_app_state::shared(), &snurra_app_state::resting_changed, this, [this](bool resting) {
		if (!resting) wake("in front again");
	});
}

void snurra_motion::follow(QTimer *timer) {
	if (!timer) return;
	m_followed.emplace_back(timer);
	/* Started by its owner while still -- a strip shown, a deck's display
	 * begun some way not woken by: everything looks again, and is still
	 * again once nothing moves. */
	connect(timer, &QTimer::timeout, this, [this] {
		if (m_still) wake("a display's timer started while still");
	});
}

void snurra_motion::moves_while(QObject *owner, std::function<bool()> moving) {
	if (moving) m_sources.push_back({ QPointer<QObject>(owner), std::move(moving) });
}

bool snurra_motion::moving() {
	const int64_t heard = snurra_heard_last_us();
	if (heard != 0 && snurra_clock_us() - heard < HEARD_US) return true;
	m_sources.erase(std::remove_if(m_sources.begin(), m_sources.end(), [](const source_t &one) { return !one.owner; }), m_sources.end());
	for (const source_t &one : m_sources)
		if (one.moving()) return true;
	return false;
}

void snurra_motion::look() {
	if (moving()) {
		m_moved.restart();
		return;
	}
	if (!m_still && m_moved.elapsed() >= m_still_after_ms) become_still();
}

void snurra_motion::become_still() {
	m_still = true;
	m_look->stop();
	m_stopped.clear();
	m_followed.erase(std::remove_if(m_followed.begin(), m_followed.end(), [](const QPointer<QTimer> &one) { return !one; }), m_followed.end());
	for (const QPointer<QTimer> &timer : m_followed) {
		if (!timer->isActive() || timer->isSingleShot()) continue;
		timer->stop();
		m_stopped.push_back(timer);
	}
	qCDebug(motion_log, "nothing moving for %lld ms: %d of %d display timers stopped", qint64(m_moved.elapsed()), int(m_stopped.size()), int(m_followed.size()));
	emit still_changed(true);
}

void snurra_motion::wake(const char *why) {
	m_moved.restart();
	if (!m_still) return;
	m_still = false;
	int started = 0;
	for (const QPointer<QTimer> &timer : m_stopped) {
		/* Started again by its owner meanwhile, or gone: as it is. */
		if (!timer || timer->isActive()) continue;
		timer->start();
		++started;
	}
	m_stopped.clear();
	m_look->start();
	qCDebug(motion_log, "woken (%s): %d display timers started again", why, started);
	emit still_changed(false);
}

void snurra_motion::set_blink_for(int ms) {
	m_blink_rest->setInterval(std::max(1, ms));
	blink_again();
}

void snurra_motion::blink_again() {
	if (m_flash_ms > 0 && QGuiApplication::styleHints()->cursorFlashTime() == 0) {
		QGuiApplication::styleHints()->setCursorFlashTime(m_flash_ms);
		qCDebug(motion_log, "a key or press: the text cursor blinks again, every %d ms", m_flash_ms);
	}
	m_blink_rest->start();
}

bool snurra_motion::eventFilter(QObject *watched, QEvent *event) {
	switch (event->type()) {
	case QEvent::MouseMove:
		if (static_cast<QMouseEvent *>(event)->buttons() == Qt::NoButton) break;
		[[fallthrough]];
	case QEvent::MouseButtonPress:
	case QEvent::MouseButtonRelease:
	case QEvent::MouseButtonDblClick:
	case QEvent::Wheel:
	case QEvent::KeyPress:
	case QEvent::KeyRelease:
	case QEvent::TouchBegin:
	case QEvent::TouchUpdate:
	case QEvent::TouchEnd:
	case QEvent::TabletPress:
	case QEvent::Drop:
	case QEvent::InputMethod:
		blink_again();
		wake("a key, press or touch");
		break;
	case QEvent::Resize:
		/* A window resized or a phone turned: what its displays say may
		 * want another form. */
		if (watched->isWidgetType() && static_cast<QWidget *>(watched)->isWindow()) wake("a window resized");
		break;
	default: break;
	}
	return QObject::eventFilter(watched, event);
}
