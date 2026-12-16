#ifndef SNURRA_CHORD_PANEL_H
#define SNURRA_CHORD_PANEL_H

#include <functional>

#include "snurra/chord_follower.h"
#include "snurra/follower_panel.h"

/*
 * The chord follower's panel (project.md sec 3g; follower_panel.h): its
 * knobs, the chords' -- follow, busy, push, colour, spread, smooth,
 * space, length, memory -- and the sound's -- low, attack, release,
 * bright, width, level -- kept as chord/NAME and learned as chord_NAME.
 */
class snurra_chord_panel : public snurra_follower_panel {
	Q_OBJECT
public:
	explicit snurra_chord_panel(std::function<snurra_chord_follower *()> follower, QWidget *parent = nullptr, int number = 1);
	/* The parameters as the knobs stand. */
	snurra_chord_params params() const;

protected:
	void apply(snurra_follower *follower) override;
};

#endif
