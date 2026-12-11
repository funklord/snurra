#include "back_key.h"

#include <QApplication>
#include <QDialog>
#include <QKeyEvent>
#include <QWidget>
#include <QWindow>

/* How long after the finger was taken the Back may come: 130 ms measured
 * for a quick swipe, and a slow one is held at the edge while looking. */
static constexpr qint64 SWIPE_MS = 1500;

back_key::back_key(QWidget *player, QObject *parent) : QObject(parent), m_player(player) {
	/* A finger beside a dialog gives the keys to the window behind, where
	 * Qt drops them. Queued: the focus is still being moved. */
	connect(
	        qGuiApp, &QGuiApplication::focusWindowChanged, this,
	        [] {
		        QWidget *modal = QApplication::activeModalWidget();
		        const QWindow *focus = QGuiApplication::focusWindow();
		        if (modal && focus && focus != modal->windowHandle() && !QApplication::activePopupWidget()) modal->activateWindow();
	        },
	        Qt::QueuedConnection);
}

bool back_key::eventFilter(QObject *watched, QEvent *event) {
	const QEvent::Type type = event->type();
	if (type != QEvent::KeyPress && type != QEvent::KeyRelease) {
		if (watched->isWindowType()) watch_touch(watched, event);
		return false;
	}
	if (static_cast<QKeyEvent *>(event)->key() != Qt::Key_Back) return false;
	bool ours = m_held;
	if (type == QEvent::KeyRelease) m_held = false;
	else if (!ours) ours = m_held = pressed();
	event->setAccepted(ours);
	return ours;
}

/* Whether this Back was for something over the player. */
bool back_key::pressed() {
	const bool spent = m_spent.isValid() && m_spent.elapsed() < SWIPE_MS;
	m_spent.invalidate();
	if (spent) return true;
	if (QWidget *popup = QApplication::activePopupWidget()) {
		popup->close();
		return true;
	}
	if (QWidget *modal = QApplication::activeModalWidget()) {
		if (QDialog *dialog = qobject_cast<QDialog *>(modal)) dialog->reject();
		else modal->close();
		return true;
	}
	/* A picture full screen, its own window. */
	QWidget *window = QApplication::activeWindow();
	return window && m_player && window != m_player->window() && window->close();
}

void back_key::watch_touch(QObject *watched, QEvent *event) {
	switch (event->type()) {
	case QEvent::TouchBegin:
	case QEvent::TouchEnd:
		m_touching = event->type() == QEvent::TouchBegin;
		m_touch_closed = false;
		m_spent.invalidate();
		break;
	case QEvent::Hide:
		if (m_touching && static_cast<QWindow *>(watched)->type() == Qt::Popup) m_touch_closed = true;
		break;
	case QEvent::TouchCancel:
		m_touching = false;
		if (m_touch_closed) m_spent.start();
		m_touch_closed = false;
		break;
	default: break;
	}
}
