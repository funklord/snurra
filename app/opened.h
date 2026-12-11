#ifndef SNURRA_OPENED_H
#define SNURRA_OPENED_H

#include <functional>

struct snurra_media;

/*
 * Android: the files other apps give snurra to play, from its start and
 * while it runs. `play` is called on the GUI thread, once a file; one
 * given before this is called is given at once. For the life of the
 * process.
 */
void snurra_take_opened(std::function<void(const snurra_media &media)> play);

#endif
