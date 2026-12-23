#ifndef SNURRA_MARKER_H
#define SNURRA_MARKER_H

#include <QRect>
#include <QWidget>

/*
 * The marker shown while a track is pulled out of a window (project.md
 * sec 3d): where its own window would open, filled. A frameless window of
 * its own above the others, which takes no input, so the drag goes on
 * through it. On Wayland a program cannot place one, so there it is not
 * shown. Until 2026-12-23 also the shape of a group a window would snap
 * into; a window joins a player now only let go over it, which shows it.
 */
class snurra_marker : public QWidget {
public:
	snurra_marker();

	/* A global rectangle; an empty one hides the marker. */
	void show_at(const QRect &landing);

	QRect landing() const { return m_landing; }

protected:
	void paintEvent(QPaintEvent *) override;

private:
	QRect m_landing;
};

#endif
