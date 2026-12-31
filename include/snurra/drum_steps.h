#ifndef SNURRA_DRUM_STEPS_H
#define SNURRA_DRUM_STEPS_H

#include <QWidget>

#include <functional>

#include "snurra/drum_follower.h"

/*
 * A bar of drums written by hand (project.md #drum-steps; Traktor's
 * Pattern Player, rekordbox's sequencer): sixteen steps a part, the hat
 * on top, the snare, the kick at the foot, as the follower's view has
 * them. A click or a tap on a step turns it on, at the velocity it last
 * had there or 0.8, or off; held and drawn up or down, louder or softer.
 * The keys: the arrows go from step to step, Space turns one on or off,
 * Page Up and Page Down or + and - make it louder or softer. The step
 * playing now is lit, as `playing` says. A screen reader is told the
 * step with the focus, its part and how hard.
 */
class snurra_drum_steps : public QWidget {
	Q_OBJECT
public:
	explicit snurra_drum_steps(QWidget *parent = nullptr);

	void set_bar(const snurra_drum_bar &bar);
	const snurra_drum_bar &bar() const { return m_bar; }
	/* A step struck on a pad: written as a hand's click would, that hard. */
	void write(int part, int step, float velocity);
	/* The sixteenth playing now, 0 to 15; -1 none. Asked as it is drawn. */
	std::function<int()> playing;

	/* The cell of a part and a step, in its own coordinates. */
	QRect cell(int part, int step) const;
	/* The part and step with the focus; and its words for a reader. */
	int focus_part() const { return m_part; }
	int focus_step() const { return m_step; }
	QString said() const;

	QSize sizeHint() const override;
	QSize minimumSizeHint() const override;

signals:
	/* Changed by a hand. */
	void edited();

protected:
	void paintEvent(QPaintEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void mouseMoveEvent(QMouseEvent *event) override;
	void mouseReleaseEvent(QMouseEvent *event) override;
	void keyPressEvent(QKeyEvent *event) override;

private:
	bool at(const QPoint &point, int &part, int &step) const;
	void set_velocity(int part, int step, float velocity);
	void focus_on(int part, int step);
	snurra_drum_bar m_bar{};
	/* What each step had before it was turned off: turned on again, the same. */
	std::array<std::array<float, SNURRA_DRUM_PARTS>, 16> m_was{};
	int m_part = SNURRA_DRUM_KICK, m_step = 0;
	/* A press: where, on what, what it had, and whether it was drawn. */
	int m_held_part = -1, m_held_step = -1;
	QPoint m_held_at;
	float m_held_from = 0;
	bool m_drawn = false, m_turned_on = false;
};

/* A bar as a line of words for the settings, and back: each part's
 * sixteen velocities in hundredths, the parts in their order apart by
 * "|". False for a line that is not one. */
QString snurra_drum_steps_text(const snurra_drum_bar &bar);
bool snurra_drum_steps_read(const QString &text, snurra_drum_bar &bar);

#endif
