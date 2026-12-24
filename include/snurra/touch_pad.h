#ifndef SNURRA_TOUCH_PAD_H
#define SNURRA_TOUCH_PAD_H

#include <QElapsedTimer>
#include <QPointF>
#include <QStringList>
#include <QVector>
#include <QWidget>

#include <functional>

#include "snurra/fx.h"

class QHBoxLayout;
class QTimer;
class QToolButton;
class snurra_choice;

/*
 * A Kaoss pad (Korg's): one surface under a finger, an effect heard while
 * it is touched, across and up its two knobs -- a filter's cutoff and its
 * peak, an echo's time and how long it rings. Held, it stays as the finger
 * left it; looped, what the finger drew goes round again, to the beat,
 * until it is touched or let go. On one deck or on all that goes out, as
 * chosen; a unit of its own there, over whatever the effects panel does.
 */
class snurra_touch_pad : public QWidget {
	Q_OBJECT
public:
	explicit snurra_touch_pad(QWidget *parent = nullptr);

	/* What it can be put on, by name, and the unit of each: none where
	 * there is nothing there. The one put on stays by its place. */
	void set_targets(const QStringList &names);
	std::function<snurra_fx *(int target)> unit;
	/* The "Loop roll" program's: the deck at `target` looping 2 to `size`
	 * beats, -5 to 2, as slip has it; LOOP_ROLL_OFF, let go. */
	std::function<void(int target, int size)> loop_roll;
	static constexpr int LOOP_ROLL_OFF = -100;
	/* A beat's seconds as heard there. */
	std::function<double(int target)> beat_seconds;
	int target() const { return m_target; }
	void set_target(int target);
	/* What is at `target` is another: what the pad does, on it. */
	void again(int target) { if (m_on && target == m_target) put(m_at, true); }

	static int programs();
	static QString program_name(int program);
	/* The colour the surface's eighths are drawn in, read on its ground. */
	static QColor grid_colour(const QPalette &colours);
	int program() const { return m_program; }
	void set_program(int program);
	/* A finger at `at`, 0 to 1 across and up; or lifted. */
	void touch(const QPointF &at);
	void lift();
	bool held() const;
	bool touched() const { return m_on; }
	QPointF place() const { return m_at; }
	void set_touch(bool touch);
	/* A controller's (project.md sec 3f, the pad): one of its two ways,
	 * 0 to 1 -- a knob or a touch strip -- touching there, with the other
	 * way kept; lifted LET_GO_MS after the last move, unless its touch is
	 * held down; and that touch, pressed and let go. */
	void controller_way(bool across, double value);
	void controller_touch(bool down);
	static constexpr int LET_GO_MS = 400;
	QWidget *surface_widget() const;

private:
	class surface;
	void put(const QPointF &at, bool on);
	void play_motion();
	surface *m_surface;
	snurra_choice *m_choice;
	QToolButton *m_hold;
	QToolButton *m_loop;
	QHBoxLayout *m_targets;
	QVector<QToolButton *> m_target_buttons;
	int m_target = 0;
	int m_program = 0;
	class QTimer *m_let_go = nullptr;
	bool m_controller_down = false;
	QPointF m_at{ 0.5, 0.5 };
	bool m_on = false;       /* heard */
	bool m_finger = false;   /* a finger on it */
	struct point {
		qint64 ms;
		QPointF at;
	};
	QVector<point> m_motion;
	QElapsedTimer m_drawn;   /* since the finger came down, or the round began */
	qint64 m_round_ms = 0;   /* how long it goes round in, 0 none */
	QTimer *m_timer;
};

#endif
