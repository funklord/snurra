#ifndef SNURRA_BASS_PANEL_H
#define SNURRA_BASS_PANEL_H

#include <functional>

#include "snurra/bass_follower.h"
#include "snurra/follower_panel.h"

/*
 * The bass follower's panel (project.md sec 3g; follower_panel.h): its
 * knobs, the line's -- follow, busy, push, motion, tension, memory,
 * phrase, space, length -- and the sound's -- low, tone, bite, glide,
 * sub, level -- kept as bass/NAME and learned as bass_NAME.
 */
class snurra_bass_panel : public snurra_follower_panel {
	Q_OBJECT
public:
	explicit snurra_bass_panel(std::function<snurra_bass_follower *()> follower, QWidget *parent = nullptr, int number = 1);
	/* The parameters as the knobs stand. */
	snurra_bass_params params() const;

protected:
	void apply(snurra_follower *follower) override;
};

#endif
