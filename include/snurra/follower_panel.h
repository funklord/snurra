#ifndef SNURRA_FOLLOWER_PANEL_H
#define SNURRA_FOLLOWER_PANEL_H

#include <QWidget>

#include <functional>
#include <vector>

class QAbstractSlider;
class QBoxLayout;
class QFrame;
class QGridLayout;
class QHBoxLayout;
class QToolButton;
class snurra_choice;
class snurra_follower;
class snurra_knob;

/*
 * A follower's panel (project.md sec 3g): on and off, "one" (this beat a
 * bar's first), its level a long fader down its side with "dynamics" under
 * it (how far it is as loud as the music), and a knob for each other of its
 * parameters -- what it is to
 * do above, the sound's below -- each named above it and in its tooltip
 * by what it does at either end, its value read where its word is while
 * it is pointed at or turned, and the word lit while it is turned from its
 * default; "reset" puts every knob and the instrument back, the level and
 * the dynamics left. A knob's double-click puts it back. What
 * is turned is kept (WORD/NAME in the settings) as the person's choice; a
 * knob at its default keeps nothing, so a default changed later is
 * followed. Each control is a controller's to learn as WORD_NAME,
 * WORD_on and WORD_one. The knobs stand in two groups, what it plays and
 * how it sounds, a line between them (the holder 2026-12-15: "group the
 * knobs with lines"): side by side where they fit, else one above the
 * other, each flowing to the width it gets. A follower with more than one
 * instrument has a list of them beside "one", kept as WORD/NAME by its
 * word and learned as WORD_NAME.
 *
 * A follower's own panel (bass_panel.h, drum_panel.h) gives the word, the
 * knobs and how they make its parameters. A rack (follower_rack.h) may hold
 * several of a kind: the first is WORD, the others WORD2, WORD3, each with
 * settings and a controller's names of its own.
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
		/* The groups' names, for a screen reader: what it plays, how it
		 * sounds. */
		QString plays, sounds;
	};
	/* A list of instruments: its name for settings and controllers, its
	 * tooltip, and each item's word for settings and its caption. The
	 * first is the default. */
	struct choice_spec {
		const char *name;
		QString says;
		std::vector<std::pair<const char *, QString>> items;
	};
	/* A style, a preset: knobs set together from its menu (the holder
	 * 2026-12-15: the bass "can be even better with more settings";
	 * 2026-12-23: "more presets"), each value then kept as the person's
	 * choice and theirs to move; a knob's name and its value as the knob
	 * has it, or the instrument list's name ("voice", "kit") and its place
	 * in the list, or "pattern" and the pattern's. A style naming no
	 * pattern means the first, the default one. */
	struct style_spec {
		QString caption;
		std::vector<std::pair<const char *, int>> values;
	};
	/* Sets `style`'s knobs and instrument, as its menu does. */
	void use_style(const style_spec &style);

	/* `follower` -- another of its kind -- set as the knobs stand. */
	void set_up(snurra_follower *follower);

	bool on() const;
	void set_on(bool on);
	/* Its word, with its number where it is not the first of its kind:
	 * what its settings and its controls are named by. */
	QString word() const { return m_word; }
	/* Folded to its head -- on and off, and what a rack put beside it. */
	void set_folded(bool folded);
	bool folded() const { return m_folded; }
	/* Its switch, and a control by its name ("level", "dynamics"), for
	 * another view of them (follower_drawer.h); null for none. */
	QToolButton *on_button() const { return m_on; }
	QAbstractSlider *slider(const char *name) const;
	/* Its head's row, for a rack's own buttons. */
	QHBoxLayout *head() const { return m_head; }
	/* The height its knobs need at `wide`, none of them scrolled away; and
	 * the least width at which they fit in `high`, or the width of its
	 * longer group in a row where none does. */
	int height_at(int wide) const;
	int width_in(int high) const;
	/* Its view of what is coming (follower_view.h), away where a rack is
	 * too low for it: a phone on its side. */
	void set_view_shown(bool shown);
	/* A knob's value, as it stands, and as it reads on it. */
	int value(const char *name) const;
	QString value_text(const char *name) const;
	/* The colour of a word lit: its knob turned from where it was made. */
	QColor lit_colour() const;
	/* Every knob and the instrument back at their defaults, keeping
	 * nothing; the level and the dynamics, the mix's, are left. False
	 * where all were there already. */
	bool reset();
	QToolButton *reset_button() const { return m_reset; }
	/* The instrument chosen, 0 where there is no list. */
	int choice() const;
	/* The pattern chosen (project.md #follower-patterns), 0 where there
	 * is no list of them. */
	int pattern() const;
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
	snurra_follower_panel(const char *word, int number, const words_t &words, const std::vector<knob_spec> &knobs,
	                      std::function<snurra_follower *()> follower, QWidget *parent, const choice_spec &choice = {},
	                      const std::vector<style_spec> &styles = {}, const choice_spec &patterns = {});
	/* A field of a follower's own in its head, there folded too -- the
	 * voice's words -- and its buttons, beside "one", that a controller may
	 * press, each by a name. */
	void add_row(QWidget *row, const QList<QPair<QByteArray, QToolButton *>> &buttons);
	/* Buttons elsewhere -- a window of the panel's -- a controller may
	 * press by a name too. After add_row. */
	void add_controls(const QList<QPair<QByteArray, QToolButton *>> &buttons);
	/* What is not a knob has changed. */
	void told_again() { changed(); }
	/* The knobs as they stand, told to the follower. */
	virtual void apply(snurra_follower *follower) = 0;
	void resizeEvent(QResizeEvent *event) override;
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	struct knob_t {
		const char *name;
		QAbstractSlider *knob;
		int least, most, home;
		/* Its word over it, and what it says: a knob's own only. */
		class QLabel *said = nullptr;
		QString caption, says;
	};
	/* A knob's value as a person reads it: "40", "+20", "E1", "2 bars". */
	QString shown(const knob_t &one, int value) const;
	/* Its word lit where it is turned from its default, and its value in
	 * place of the word while it is turned or pointed at. */
	void mark(const knob_t &one, bool value_shown);
	void marks_again();
	/* The groups side by side or not, and each one's columns. */
	struct shape_t {
		bool side;
		int plays, sounds;
	};
	shape_t shape_at(int wide) const;
	int knobs_high(const shape_t &shape) const;
	int above_knobs() const;
	int view_high() const;
	int side_wide() const;
	void keep_changes(const char *name, QAbstractSlider *slider, int home);
	int least_wide() const;
	void changed();
	void reflow(int wide);
	QSize widest() const;
	QString m_word;
	std::function<snurra_follower *()> m_follower;
	QToolButton *m_on = nullptr;
	QToolButton *m_one = nullptr;
	QToolButton *m_reset = nullptr;
	class QTimer *m_shown_for = nullptr;   /* a value shown, back to the word */
	const char *m_shown_name = nullptr;
	QList<knob_t> m_knobs;
	QHBoxLayout *m_head = nullptr;
	QList<QPair<QByteArray, QToolButton *>> m_row_buttons;
	QWidget *m_tools = nullptr;   /* "one", the instrument, the style */
	QHBoxLayout *m_tools_top = nullptr;   /* its first row, where the rack's buttons go */
	class snurra_follower_view *m_view = nullptr;
	QWidget *m_inside = nullptr;  /* all under the head */
	QWidget *m_side = nullptr;    /* the level and the dynamics */
	bool m_folded = false;
	QBoxLayout *m_groups = nullptr;
	QWidget *m_body = nullptr;
	class QScrollArea *m_scroll = nullptr;
	QWidget *m_plays = nullptr, *m_sounds = nullptr;
	QFrame *m_rule = nullptr;
	QGridLayout *m_plays_grid = nullptr, *m_sounds_grid = nullptr;
	QList<QWidget *> m_line_cells, m_sound_cells;
	/* A list: the instrument's, or the pattern's. */
	struct list_t {
		snurra_choice *box = nullptr;
		QByteArray name;
		std::vector<const char *> words;
	};
	list_t make_list(const choice_spec &spec, class QSettings &kept);
	bool take_list(const list_t &list, const QString &control, double at, int step, bool relative);
	list_t m_list, m_patterns;
	/* The arrangement made: side by side, and each group's columns. */
	bool m_beside = false;
	int m_plays_columns = 0, m_sounds_columns = 0;
};

#endif
