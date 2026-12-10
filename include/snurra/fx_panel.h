#ifndef SNURRA_FX_PANEL_H
#define SNURRA_FX_PANEL_H

#include <QPointer>
#include <QWidget>

#include <functional>

#include "snurra/fx.h"

class QComboBox;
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

	/* The deck its effects are, or none. */
	void bind(snurra_deck *deck);
	/* Or any two units: `unit` makes or gives unit 0 or 1, `made` says
	 * whether either exists yet (the master's, engine.h). */
	void bind(std::function<snurra_fx &(int unit)> unit, std::function<bool()> made);
	/* A release effect ended: the deck is to stop. */
	std::function<void()> on_stop;
	/* A beat's seconds as heard now, for a release effect's end; 0.5
	 * where none says. */
	std::function<double()> beat_seconds;

private:
	void apply();
	void hold(snurra_fx::kind_t kind, float beats, bool on);
	void release(snurra_fx::kind_t kind);
	std::function<snurra_fx &(int unit)> m_unit;
	std::function<bool()> m_made;
	int m_binding = 0;   /* counted at each bind: a late timer's deck gone */
	QComboBox *m_kind;
	QToolButton *m_on;
	QToolButton *m_open;
	QWidget *m_pads;
	snurra_knob *m_amount;
	snurra_knob *m_param;
	QComboBox *m_beats;
	QTimer *m_release_end;
};

#endif
