#ifndef SNURRA_GUITAR_PANEL_H
#define SNURRA_GUITAR_PANEL_H

#include <functional>

#include "snurra/follower_panel.h"
#include "snurra/guitar_follower.h"

/*
 * The guitar follower's panel (project.md sec 3g; follower_panel.h): its
 * knobs, the playing's -- follow, busy, push, mute, colour, position,
 * pick, length, swing, space, memory -- and the sound's -- tone, wah,
 * attack, level -- kept as guitar/NAME and learned as guitar_NAME, and
 * its styles: scratch, chops, stabs, arpeggio.
 */
class snurra_guitar_panel : public snurra_follower_panel {
	Q_OBJECT
public:
	explicit snurra_guitar_panel(std::function<snurra_guitar_follower *()> follower, QWidget *parent = nullptr, int number = 1);
	/* The parameters as the knobs stand. */
	snurra_guitar_params params() const;

protected:
	void apply(snurra_follower *follower) override;
};

#endif
