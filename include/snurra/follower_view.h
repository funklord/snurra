#ifndef SNURRA_FOLLOWER_VIEW_H
#define SNURRA_FOLLOWER_VIEW_H

#include <QWidget>

#include <functional>

class snurra_follower;

/*
 * What a follower keeps time to and what it makes of it, going past
 * (project.md #follower-view; the holder, 2026-12-17: "it would help if I
 * saw the beat it was trying to adhere to, and another view next to it for
 * the triggers it produces ... a scrolling view with upcoming patterns
 * overlayed on top of the waveform it was using to evaluate this"). Now is
 * a line a fifth of the way across; to its right the three bars it has
 * composed by now. A beat a thin line, a bar's first a thick one with the
 * bar's number; in each row, grey, what it listened to, and over it what it
 * plays, as high as it is hard. A beat pressed is a bar's first from then
 * on, whenever that track is played.
 */
class snurra_follower_view : public QWidget {
	Q_OBJECT
public:
	/* `rows`: how many it will have, for its height before there is a
	 * follower to ask. */
	snurra_follower_view(std::function<snurra_follower *()> follower, int rows, QWidget *parent = nullptr);
	QSize sizeHint() const override;
	QSize minimumSizeHint() const override;
	/* The beat at `x` across, counted from the bars' first; and where a
	 * beat is: for a press and for a test. */
	double beat_at(double x) const;
	double x_of(double beat) const;

protected:
	void paintEvent(QPaintEvent *event) override;
	void mouseReleaseEvent(QMouseEvent *event) override;
	void contextMenuEvent(QContextMenuEvent *event) override;
	void showEvent(QShowEvent *event) override;
	void hideEvent(QHideEvent *event) override;

private:
	int said_height() const;
	std::function<snurra_follower *()> m_follower;
	const int m_rows;
	class QTimer *m_timer;
	double m_now = 0;
	bool m_going = false;
};

#endif
