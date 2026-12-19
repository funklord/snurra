#ifndef SNURRA_LISTENING_H
#define SNURRA_LISTENING_H

class QWidget;

/* The input of `view` (input_panel.h) goes on with the screen off or
 * another app in front, for as long as it listens: Android's own service
 * for a microphone, which says so and can stop it. */
void snurra_listen_on(QWidget *view);

#endif
