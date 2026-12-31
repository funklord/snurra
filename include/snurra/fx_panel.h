#ifndef SNURRA_FX_PANEL_H
#define SNURRA_FX_PANEL_H

#include <QPointer>
#include <QWidget>

#include <functional>

#include "snurra/fx.h"

class snurra_choice;
class QBoxLayout;
class QVBoxLayout;
class QTimer;
class QToolButton;
class snurra_deck;
class snurra_knob;

/*
 * A deck's effects on screen (project.md sec 3f, effects): a Traktor
 * effect unit's row -- which effect, on, its amount, its own knob, how
 * many beats -- over an RMX-1000's pads: rolls held at a sixteenth of a
 * beat to a beat, a gate held, and the release effects, a vinyl brake,
 * a backspin and an echo out, each of which ends with the deck stopped;
 * and its drum pads, a kick, a snare, a clap and a hi-hat.
 * The effect chosen is the deck's first unit, the pads its second
 * (deck.h). Kept here while tracks come and go: a deck loaded is given
 * what is set (bind).
 */
class snurra_fx_panel : public QWidget {
	Q_OBJECT
public:
	/* `title`: the on button's word, where it is not a deck's. */
	explicit snurra_fx_panel(QWidget *parent = nullptr, const QString &title = QString());

	/* The pads' two rows, folded away until asked for: open on every
	 * deck, they left a laptop's browser two rows of tunes. The button
	 * opens them on every panel of the view and it is remembered
	 * (decks/effect_pads; closed, the default, keeps nothing). */
	void show_pads(bool shown);
	bool pads_shown() const;
	/* What is going in it: the effect or a pad held, and its drums. */
	bool effect_going() const;
	bool drums_going() const;
	/* The pads opened or folded away, or its boxes onto other lines: the
	 * window around it may fit itself again (a player's, which keeps its
	 * height to what shows). */
	std::function<void()> on_pads;
	/* For a finger: the pads larger and always there -- the section they
	 * are in is the drawer -- in rows of five, the rolls, then what plays
	 * over the track or ends it, then the drums; at a phone's half width
	 * the effect on a row and its knobs and beats on the next, `wide` all
	 * on one, the first two rows of pads too. */
	void set_touch(bool touch, bool wide = false);
	/* Its drums, with the pads unless a layout has a place of their own
	 * for them: given to `to`, or with none back again. */
	void lend_drums(QBoxLayout *to);
	QWidget *drums() const { return m_drums; }

	/* The deck its effects are, or none. */
	void bind(snurra_deck *deck);
	/* Or any two units: `unit` makes or gives unit 0 or 1, `made` says
	 * whether either exists yet (the master's, engine.h). */
	void bind(std::function<snurra_fx &(int unit)> unit, std::function<bool()> made);
	/* A drum pad's sound sampled from what this panel's deck played --
	 * the last `beats` beats up to the last beat gone by -- as a KP3's
	 * sampler; offered in the sounds menu where it is set. */
	std::function<void(snurra_fx::hit_t hit, int beats)> sample;
	/* A release effect ended: the deck is to stop. */
	std::function<void()> on_stop;
	/* A beat's seconds as heard now, for a release effect's end; 0.5
	 * where none says. */
	std::function<double()> beat_seconds;
	/* Every knob of the unit, its beats and the parts it works on back as
	 * they were made, as a follower's reset; false where all already were. */
	bool reset();
	/* The chain (snurra_fx::link): two more effects after the unit's, in
	 * series, each with its own on and knob, the unit's switch and mix
	 * over them all; shown by "chain", off and out of sight until then.
	 * A finger has no room for two more boxes: its chain is on the menu
	 * of the effect's switch, held, and so is how the effect ends
	 * (project.md #fx-chain). */
	void show_chain(bool shown);
	bool chain_shown() const;
	/*
	 * Kept across a start under `group` (`effects/deck_a`, ...): the
	 * effect chosen, its knobs, beats, parts, release and chain, each
	 * only where a hand set it away from the usual and forgotten when set
	 * back (project.md #fx-chain). Read now; from then on written as it
	 * is turned. Not its switch: a set begins with no effect sounding.
	 */
	void keep_as(const QString &group);

protected:
	void resizeEvent(QResizeEvent *event) override;

private:
	void arrange();
	bool m_touch = false, m_wide = false;
	/*
	 * Each effect in a box of its own, laid out inside one way and never
	 * another (the holder, 2026-12-14: "each FX should be in a separate
	 * box and not affecting the other widgets"): the effect chosen and its
	 * knobs, the rolls, the pads (held and release), the parts it works
	 * on, the drums. The boxes go on lines in this order, as many to
	 * a line as fit whole, the rest on the next: a narrow panel has more
	 * lines, never another arrangement inside a box. Only the size of
	 * what is in them is a finger's or a mouse's.
	 */
	QWidget *m_effect_box = nullptr, *m_knob_box = nullptr;
	/* The pads', the chain's and the reset's buttons, a desk's alone: a
	 * box apart from the knobs, so a deck too narrow for both has them on
	 * a line of their own, not every button of the knobs' box cut (seen
	 * at 412 wide, "reset" 37 of the 44 it asks, 2026-12-25). */
	QWidget *m_tool_box = nullptr;
	QWidget *m_roll_box = nullptr, *m_hold_box = nullptr, *m_band_box = nullptr;
	QVBoxLayout *m_unit_lines = nullptr, *m_pad_lines = nullptr;
	/* Where each list of boxes broke into lines, last placed. */
	QList<int> m_unit_breaks, m_pad_breaks;
	void flow(bool again = false);
	static QList<int> place_boxes(QVBoxLayout *lines, const QList<QWidget *> &boxes, int width, const QList<int> &was, bool again);
	QList<QWidget *> m_unit_row, m_roll_row, m_band_row, m_drum_row;   /* in order; a label first in the pads' */
	QVBoxLayout *m_rows = nullptr;
	void apply();
	void hold(snurra_fx::kind_t kind, float beats, bool on);
	void release(snurra_fx::kind_t kind);
	std::function<snurra_fx &(int unit)> m_unit;
	std::function<bool()> m_made;
	int m_binding = 0;   /* counted at each bind: a late timer's deck gone */
	snurra_choice *m_kind;
	QToolButton *m_on;
	QToolButton *m_open;
	QToolButton *m_reset;
	/* How the effect ends when turned off: as it rings, or a release
	 * (snurra_fx::release). */
	snurra_choice *m_end;
	void release_effect();
	/* A finger's, on the switch held: how it ends and the chain, and one
	 * of the chain's effects -- which, on or off, how much. */
	void switch_menu();
	void link_menu(int link);
	QString m_on_word;   /* the switch's, a "+" after it with a chain not seen */
	void show_word();
	void marks_again();   /* the reset offered where a knob is turned */
	QWidget *m_pads;
	QWidget *m_drums;
	bool m_lent = false;
	class QHBoxLayout *m_drum_how = nullptr, *m_drum_how_too = nullptr;   /* how the drums go: a line, or two */
	snurra_knob *m_bands[3] = {};
	snurra_knob *m_extra = nullptr;        /* a scene's last, shown where it has one */
	QList<QToolButton *> m_rolls;          /* shortest first */
	/* A finger slid along the pads it holds: which, from where, and where
	 * along them it is. */
	QToolButton *m_slid = nullptr;
	double m_slid_from = 0;
	int m_slid_to = -1;
	bool eventFilter(QObject *watched, QEvent *event) override;
	QToolButton *m_drum_pads[snurra_fx::HITS] = {};
	snurra_choice *m_drum_rate;
	QToolButton *m_drum_loop;
	QToolButton *m_drum_mute;
	snurra_knob *m_drum_level;
	snurra_knob *m_drum_pitch;
	QToolButton *m_drum_sounds;
	void apply_drums();
	void apply_sounds();
	void show_sounds();
	uint32_t m_kept_steps[snurra_fx::HITS] = {};   /* the loop, from one deck's unit to the next's */
	bool m_kept_mutes[snurra_fx::HITS] = {};
	void show_mutes();
	snurra_knob *m_amount;
	snurra_knob *m_param;
	QToolButton *m_chain = nullptr;
	QWidget *m_link_box[snurra_fx::LINKS] = {};
	QToolButton *m_link_on[snurra_fx::LINKS] = {};
	snurra_choice *m_link_kind[snurra_fx::LINKS] = {};
	snurra_knob *m_link_amount[snurra_fx::LINKS] = {};
	void apply_links(snurra_fx &fx);
	QString m_kept_group;
	bool m_reading_kept = false;
	void keep();
	snurra_choice *m_beats;
	QTimer *m_release_end;
};

#endif
