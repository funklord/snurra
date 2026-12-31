#ifndef SNURRA_MIXER_H
#define SNURRA_MIXER_H

#include <QWidget>

#include "snurra/spectrum.h"

#include <functional>
#include <vector>

class QDial;
class QSlider;
class QToolButton;
class snurra_tile;
class snurra_engine;
class QLabel;
class QProgressBar;

/*
 * The decks' mixer, between them as Traktor's (project.md sec 3f, step 3,
 * the holder 2026-11-24: "for each channel on the mixer we also have gain,
 * 3ch eq and possible FX inserts"): a strip a deck -- its gain, its EQ, drawn
 * or as three knobs (eq_knobs.h), its fader, its cue -- in the deck's colour. Each control is
 * the deck's tile's own (set_gain_db, set_eq, set_level), read back from
 * it ten times a second, so a change made anywhere else -- the tile's
 * panel, a controller, the automation -- is seen here too.
 *
 * Where there is no room for it -- a phone upright -- it hides, watching
 * its parent's width; the tile's panel has the same controls.
 */
class snurra_mixer : public QWidget {
	Q_OBJECT
public:
	explicit snurra_mixer(QWidget *parent = nullptr);

	void set_deck_count(int count);
	int deck_count() const { return int(m_strips.size()); }

	/* The tile on a deck, or none. */
	std::function<snurra_tile *(int deck)> tile_of;
	/* A strip's cue: the headphones onto that deck, or off it -- where there
	 * are none, on_cue asks for them -- and whether they are on it now, and
	 * whether there are any. */
	std::function<void(int deck, bool on)> on_cue;
	std::function<bool(int deck)> cued;
	std::function<bool()> has_headphones;
	/* A strip's EQ button: the deck's drawn EQ opened, or closed; and
	 * whether it is open now. */
	std::function<void(int deck, bool open)> on_eq;
	std::function<bool(int deck)> eq_opened;
	/* Told when the mixer shows or hides for want of room, so what it
	 * holds can show on the decks instead. */
	std::function<void(bool shown)> on_shown;

	/* The master section (project.md sec 3f, e): the level, the EQ's three
	 * parts and the limiter of everything sent out, with a meter -- opened
	 * and closed by hand, at the right end of the strips. */
	void set_master(snurra_engine *engine);
	void set_master_open(bool open);
	/* Whether a layout has any use for it: a phone's has its decks' own
	 * level and tempo, and no height for strips however wide it is. */
	void set_wanted(bool wanted);
	/* A drawer's handle (follower_drawer.h), kept at the row's end, or
	 * its beginning. */
	void set_handle(QWidget *handle, bool first = false);
	bool master_open() const;
	struct master_strip {
		QWidget *box = nullptr;
		QDial *level = nullptr;
		QDial *high = nullptr;
		QDial *mid = nullptr;
		QDial *low = nullptr;
		QToolButton *limit = nullptr;
		QProgressBar *meter = nullptr;
		QLabel *reduction = nullptr;
		QLabel *loudness = nullptr;   /* short-term LUFS; the rest its tooltip */
		class snurra_eq_knobs *knobs = nullptr;
		class snurra_eq_line *line = nullptr;   /* the master's EQ, drawn */
		snurra_spectrum *spectrum = nullptr;   /* what goes out, behind it */
	};
	const master_strip &master() const { return m_master; }

	/* An EQ knob runs -100 to 100, 0 dB at its middle; -100 the kill. */
	static constexpr int KILL_STEP = -100;
	/* The strips left to right, by deck: as the decks sit, the left
	 * column's from the bottom up, then the right's from the top down --
	 * Traktor's C A B D for four. */
	void set_order(const std::vector<int> &decks);
	int place_of(int deck) const;

	struct strip {
		QDial *gain = nullptr;
		QDial *high = nullptr;
		QDial *mid = nullptr;
		QDial *low = nullptr;
		QDial *filter = nullptr;
		QLabel *filter_name = nullptr;   /* FILTER, or the colour chosen */
		QSlider *fader = nullptr;
		QToolButton *cue = nullptr;
		QToolButton *eq = nullptr;
		QWidget *box = nullptr;
		QLabel *high_name = nullptr;
		snurra_spectrum *spectrum = nullptr;   /* behind the EQ's knobs */
		class snurra_eq_knobs *knobs = nullptr;   /* HI, MID, LOW, FILTER */
		class snurra_eq_line *line = nullptr;   /* the EQ drawn, in their place (eq_knobs.h) */
		QLabel *loudness = nullptr;   /* what it adds: short-term LUFS, the rest its tooltip */
	};
	const strip &strip_of(int deck) const { return m_strips.at(size_t(deck)); }
	/* The channel knob's effect, every deck's (snurra_tile's colour). */
	void choose_colour(int colour);

	/* The meters behind the EQ: "full" (their own tick, 30 a second,
	 * falling and holding a peak), "light" (the strip's ten a second, as
	 * they are: for a slow machine), "off" (none drawn, none measured);
	 * empty follows the default, full. Kept only where chosen
	 * (mixer/vu_meter), as a config file keeps intent. */
	void set_spectrum_mode(const QString &mode);
	QString spectrum_mode() const { return m_spectrum_chosen; }
	QString spectrum_shown() const;

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;
	/* No width owed, so the decks beside it keep theirs and a phone upright
	 * hides it (eventFilter); but its height, while shown: owing none, the
	 * deck view could be made 500 px tall with the strip's knobs drawn over
	 * their labels; owing it, the view asks some 700 (measured in Xvfb,
	 * 2026-12-07). Tiles loaded after the view is shown can still ask
	 * more than the window then has. */
	QSize minimumSizeHint() const override { return QSize(0, isHidden() ? 0 : QWidget::minimumSizeHint().height()); }

private:
	void name_colours();
	void refresh();
	void spectrum_menu(QWidget *on, const QPoint &at);
	void place_spectrum(const strip &one);
	void show_eq(const strip &one);
	void spread(int width);
	void spectrum_tick();
	QString m_spectrum_chosen;   /* empty: the default */
	class QTimer *m_spectrum_timer = nullptr;

	std::vector<strip> m_strips;
	master_strip m_master;
	snurra_engine *m_engine = nullptr;
	bool m_wanted = true;
	void take_room(int width);
	QWidget *m_room = nullptr;   /* the view whose width it watches */
	class QHBoxLayout *m_row;
	QWidget *m_handle = nullptr;
	bool m_handle_first = false;
};

/* A master section's controls, wired to `engine`, in a box of their own
 * under `parent` -- the decks' mixer's, or a player window's -- and their
 * refresh from the engine, a meter's look included. */

snurra_mixer::master_strip snurra_master_strip(QWidget *parent, snurra_engine *engine);
void snurra_master_refresh(const snurra_mixer::master_strip &strip, snurra_engine *engine);

#endif
