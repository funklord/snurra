#ifndef SNURRA_HANG_WATCH_H
#define SNURRA_HANG_WATCH_H

/*
 * Where the app stands when it stops answering (project.md #hang-watch): a
 * thread that sees the event loop not come round for some seconds writes
 * where its thread is, and what was logged last, into
 * Download/snurra-hangs.txt, a file that can be taken off the phone. Android
 * shows nobody else a running app, and the holder's phone has no debugging.
 * How the app ended the times before, a crash say, is written beside it, as
 * Android keeps it. Nothing is sent anywhere. Android's player alone; elsewhere a debugger is.
 */
void snurra_watch_for_hangs();

#endif
