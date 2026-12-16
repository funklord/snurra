#ifndef SNURRA_FOLLOWER_DRAWER_H
#define SNURRA_FOLLOWER_DRAWER_H

#include <QFrame>
#include <QList>
#include <QPair>

class QHBoxLayout;
class QScrollArea;
class QToolButton;
class snurra_follower_rack;
class snurra_mixer;

/*
 * The followers' levels beside the channels' (the holder, 2026-12-16:
 * "stack next to the A/B(C/D) volume faders as a pullout drawer that goes
 * over the channel views next to it"; project.md sec 3g): a strip a
 * device of the rack -- its switch, its level on a fader as long as the
 * channels', its dynamics under it -- in a drawer a handle at the mixer's
 * edge pulls out over the decks beside it -- to the right, or the left
 * where the mixer is at the right. Each control is the device's own on its panel, the two moving
 * together. Out or in is kept (followers/drawer); where the mixer is
 * hidden, on a phone, so is the drawer.
 */
class snurra_follower_drawer : public QFrame {
	Q_OBJECT
public:
	/* Over `view`, which holds the mixer somewhere in it. */
	snurra_follower_drawer(snurra_follower_rack *rack, snurra_mixer *mixer, QWidget *view);

	QToolButton *handle() const { return m_handle; }
	bool open() const;
	void set_open(bool open);
	/* Its controls by the names a controller learns them by: the rack's. */
	QList<QPair<QString, QWidget *>> controls() const { return m_controls; }

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	void fill();
	void place();
	void place_soon();

	snurra_follower_rack *m_rack;
	snurra_mixer *m_mixer;
	QToolButton *m_handle;
	QScrollArea *m_scroll;
	QWidget *m_body = nullptr;
	QList<QPair<QString, QWidget *>> m_controls;
	bool m_placing = false;
};

#endif
