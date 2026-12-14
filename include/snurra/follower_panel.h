#ifndef SNURRA_FOLLOWER_PANEL_H
#define SNURRA_FOLLOWER_PANEL_H

#include <QWidget>

#include <functional>
#include <vector>

class QGridLayout;
class QToolButton;
class snurra_follower;
class snurra_knob;

/*
 * A follower's panel (project.md sec 3g): on and off, "one" (this beat a
 * bar's first), and a knob for each of its parameters -- what it is to
 * do above, the sound's below -- each named above it and in its tooltip
 * by what it does at either end. A knob's double-click puts it back. What
 * is turned is kept (WORD/NAME in the settings) as the person's choice; a
 * knob at its default keeps nothing, so a default changed later is
 * followed. Each control is a controller's to learn as WORD_NAME,
 * WORD_on and WORD_one. The knobs flow to the width they get: all on one
 * row where they fit, the sound's on a row of their own where the rest
 * has one, and flowing on from the rest where narrower.
 *
 * A follower's own panel (bass_panel.h, drum_panel.h) gives the word, the
 * knobs and how they make its parameters.
 */
class snurra_follower_panel : public QWidget {
	Q_OBJECT
public:
	struct knob_spec {
		const char *name;   /* for settings and controllers */
		QString caption, says;
		int least, most, home;
		bool sound;
	};
	struct words_t {
		QString on, on_name, on_tip, one_tip;
	};

	bool on() const;
	void set_on(bool on);
	/* A knob's value, as it stands. */
	int value(const char *name) const;
	/* Each control's name for a controller and its widget; and a
	 * controller's message for one: a position 0 to 1, or a step, or a
	 * press. False for a name not its own. */
	QList<QPair<QString, QWidget *>> controls() const;
	bool take(const QString &control, double at, int step, bool relative, bool off);

	QSize minimumSizeHint() const override;
	QSize sizeHint() const override;

protected:
	/* `follower` is asked for at the first turn or switch, not before:
	 * the engine is made when it is needed. */
	snurra_follower_panel(const char *word, const words_t &words, const std::vector<knob_spec> &knobs,
	                      std::function<snurra_follower *()> follower, QWidget *parent);
	/* The knobs as they stand, told to the follower. */
	virtual void apply(snurra_follower *follower) = 0;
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
	QString m_word;
	std::function<snurra_follower *()> m_follower;
	QToolButton *m_on = nullptr;
	QToolButton *m_one = nullptr;
	QList<knob_t> m_knobs;
	QGridLayout *m_grid = nullptr;
	QList<QWidget *> m_line_cells, m_sound_cells;
	int m_columns = 0;
};

#endif
