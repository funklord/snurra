#ifndef SNURRA_BACK_KEY_H
#define SNURRA_BACK_KEY_H

#include <QElapsedTimer>
#include <QObject>
#include <QPointer>

class QWidget;

/*
 * Android's Back closes what is open over the player -- a menu, a dialog, a
 * picture full screen -- and only with nothing open leaves it, which goes
 * on playing behind. Qt Widgets does nothing with the key itself. After
 * bbq-predictor's src/ui/back_key.cpp (its 7fb8a3d), which found what Qt
 * and Android do with it: one Back may come twice, press, press, release,
 * release; a swipe's finger closes a menu on its way, and the Back that
 * follows has done its work; a finger beside a dialog takes the keys from
 * it. Put on the application.
 */
class back_key : public QObject {
public:
	back_key(QWidget *player, QObject *parent);
	bool eventFilter(QObject *watched, QEvent *event) override;
#ifdef Q_OS_ANDROID
	/* Has Android give Back to this rather than to Qt, which waits for
	 * the answer on Android's thread and froze the app doing it while a
	 * drop-down was opening (android/.../snurra_back.java). */
	static void take_from_android();
#endif

private:
	bool pressed();
	void watch_touch(QObject *watched, QEvent *event);
	QPointer<QWidget> m_player;
	bool m_held = false;          /* a Back that closed something, not let go of yet */
	bool m_touching = false;
	bool m_touch_closed = false;  /* this finger closed a menu */
	QElapsedTimer m_spent;        /* and was then taken away: a swipe's */
};

#endif
