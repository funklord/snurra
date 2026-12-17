#ifndef SNURRA_STEP_BACK_H
#define SNURRA_STEP_BACK_H

class QWidget;

/*
 * What a phone's Back goes back from in snurra, where nothing is open over
 * the window (qtkit_back_key.h closes that): out of a folder entered in a
 * list shown, and out of a picture full screen. False with neither, and
 * the player goes behind, playing on.
 */
bool snurra_step_back(const QWidget *player);

#endif
