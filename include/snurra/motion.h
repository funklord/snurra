#ifndef SNURRA_MOTION_H
#define SNURRA_MOTION_H

#include <QElapsedTimer>
#include <QObject>
#include <QPointer>

#include <functional>
#include <vector>

class QTimer;

/*
 * A display's timer runs only while its source moves (project.md
 * #front-still). In front with nothing loaded, nothing playing and nothing
 * scanned, snurra took 4.8 % of a core on the emulator, most of it some
 * twenty timers -- the waveforms' 60 a second, the meters', each deck's
 * head and tempo, the pads', the lyrics' -- each looking at what had not
 * moved, and on Android a whole window drawn and sent for a blinking
 * cursor.
 *
 * Something moves while a source says so -- a tile playing, loading or
 * not yet settled, a set being mixed, a microphone listened to, sound
 * heard going out in the last two seconds -- and for a moment after it is
 * woken: a press, a key, a touch, a wheel, a window resized, a
 * controller's message, a tune loaded, played or moved however that came. Still for a second and a half after
 * the last of those, the timers that follow it are stopped; woken, they
 * are started again. A followed timer its owner starts while still wakes
 * it too, so a display begun some way this does not know of is not left
 * running alone.
 *
 * Only what draws or keeps a display follows it, each named where it is
 * made: a timer that does a job -- a hand-over's, a learning's -- runs as
 * its owner says.
 */
class snurra_motion : public QObject {
	Q_OBJECT
public:
	static snurra_motion &shared();

	/* `timer` runs only while something moves. */
	void follow(QTimer *timer);
	/* Something moves while `moving` says so, as long as `owner` lives. */
	void moves_while(QObject *owner, std::function<bool()> moving);
	/* Something may have begun to move: what follows it looks again. */
	void wake(const char *why);

	bool still() const { return m_still; }
	/* How long after the last movement it is still; less in a test. */
	void set_still_after(int ms) { m_still_after_ms = ms; }
	/* How long a text cursor blinks with no hand on anything, as GTK's
	 * (gtk-cursor-blink-timeout): ten seconds, less in a test. */
	void set_blink_for(int ms);

signals:
	void still_changed(bool still);

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	snurra_motion();
	bool moving();
	void look();
	void become_still();
	void blink_again();

	bool m_still = false;
	int m_still_after_ms;
	QElapsedTimer m_moved;   /* since anything last moved or woke it */
	QTimer *m_look = nullptr;
	QTimer *m_blink_rest = nullptr;
	int m_flash_ms = -1;     /* the style's own, while held at none */
	struct source_t {
		QPointer<QObject> owner;
		std::function<bool()> moving;
	};
	std::vector<source_t> m_sources;
	std::vector<QPointer<QTimer>> m_followed, m_stopped;
};

#endif
