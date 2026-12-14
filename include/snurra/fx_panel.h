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
	/* The pads opened or folded away: the window around them may fit
	 * itself again (a player's, which keeps its height to what shows). */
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

protected:
	void resizeEvent(QResizeEvent *event) override;

private:
	void arrange();
	bool m_touch = false, m_wide = false;
	/* For a finger, the pads across a line: ten wide, five on half a
	 * phone, fewer where their words would be cut (a fold's cover). */
	int pads_across() const;
	int m_across = 0;   /* as last arranged */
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
	QWidget *m_pads;
	QWidget *m_drums;
	bool m_lent = false;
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
	snurra_choice *m_beats;
	QTimer *m_release_end;
};

#endif
