#ifndef SNURRA_DRUM_PANEL_H
#define SNURRA_DRUM_PANEL_H

#include <functional>

#include "snurra/drum_follower.h"
#include "snurra/follower_panel.h"

/*
 * The drum follower's panel (project.md sec 3g; follower_panel.h): its
 * knobs, the pattern's -- follow, busy, broken, swing, space, ghost,
 * fill, memory, phrase -- and the sound's -- tone, clap, kick, snare,
 * hat, level -- kept as drum/NAME and learned as drum_NAME.
 */
class snurra_drum_panel : public snurra_follower_panel {
	Q_OBJECT
public:
	explicit snurra_drum_panel(std::function<snurra_drum_follower *()> follower, QWidget *parent = nullptr, int number = 1);
	/* The parameters as the knobs stand. */
	snurra_drum_params params() const;

protected:
	void apply(snurra_follower *follower) override;
};

/* The drum pads' sounds of one's own (drum_sounds.h) given to `drums`,
 * kick, snare and hat, now and whenever they change, while `context`
 * lives. */
void snurra_drum_take_pad_sounds(snurra_drum_follower *drums, QObject *context);

#endif
