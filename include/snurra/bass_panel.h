#ifndef SNURRA_BASS_PANEL_H
#define SNURRA_BASS_PANEL_H

#include <QWidget>

#include <functional>

#include "snurra/bass_follower.h"

class QGridLayout;
class snurra_tile;
class QToolButton;
class snurra_knob;

/*
 * The bass follower's panel (project.md sec 3g): on and off, "one" (this
 * beat a bar's first), and a knob
 * for each of its parameters -- the line's (what it is to do) above, the
 * sound's below -- each named above it and in its tooltip by what it
 * does at either end. A knob's double-click puts it back. What is turned
 * is kept (bass/NAME in the settings) as the person's choice; a knob at
 * its default keeps nothing, so a default changed later is followed.
 */
class snurra_bass_panel : public QWidget {
	Q_OBJECT
public:
	/* `follower` is asked for at the first turn or switch, not before:
	 * the decks' engine is made when it is needed. */
	explicit snurra_bass_panel(std::function<snurra_bass_follower *()> follower, QWidget *parent = nullptr);

	/* The parameters as the knobs stand. */
	snurra_bass_params params() const;
	bool on() const;
	void set_on(bool on);
	/* Each control's name for a controller (bass_on, bass_follow, ...)
	 * and its widget; and a controller's message for one: a position 0
	 * to 1, or a step, or a press. False for a name not its own. */
	QList<QPair<QString, QWidget *>> controls() const;
	bool take(const QString &control, double at, int step, bool relative, bool off);

	QSize minimumSizeHint() const override;
	QSize sizeHint() const override;

protected:
	void resizeEvent(QResizeEvent *event) override;

private:
	struct knob_t {
		const char *name;
		snurra_knob *knob;
		int least, most, home;
	};
	void changed();
	void reflow(int wide);
	QSize widest() const;
	std::function<snurra_bass_follower *()> m_follower;
	QToolButton *m_on = nullptr;
	QToolButton *m_one = nullptr;
	QList<knob_t> m_knobs;
	QGridLayout *m_grid = nullptr;
	QList<QWidget *> m_line_cells, m_sound_cells;
	int m_columns = 0;
};

/*
 * What the follower follows among `tiles` (a deck view's decks, a
 * window's lanes): the one heard most that plays a file with beats --
 * a player's mix has no one file to read ahead -- where it is heard, its
 * tempo, pitch and stems; nothing playing, a lead that is not.
 */
snurra_bass_follower::lead_t snurra_bass_lead(const QList<snurra_tile *> &tiles);

#endif
