#ifndef SNURRA_ORGAN_PANEL_H
#define SNURRA_ORGAN_PANEL_H

#include <functional>

#include "snurra/follower_panel.h"
#include "snurra/organ_follower.h"

/*
 * The organ follower's panel (project.md sec 3g; follower_panel.h): the
 * playing's knobs, as the chord follower's, and the sound's -- the
 * rotor, percussion, click, drive, level -- with the organ's list and
 * its styles; kept as organ/NAME and learned as organ_NAME.
 */
class snurra_organ_panel : public snurra_follower_panel {
	Q_OBJECT
public:
	explicit snurra_organ_panel(std::function<snurra_organ_follower *()> follower, QWidget *parent = nullptr, int number = 1);
	snurra_organ_params params() const;

protected:
	void apply(snurra_follower *follower) override;
};

#endif
