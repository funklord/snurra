#ifndef SNURRA_CRASH_TRACE_H
#define SNURRA_CRASH_TRACE_H

/*
 * Where the program stood when it crashed, written to stderr -- a
 * desktop's ~/.xsession-errors -- before it ends as it would have: the
 * signal, the version, the thread, and each frame as a file and an offset,
 * which the package's debug symbols turn into lines (addr2line). Called
 * once, from main, with a version that lasts as long as the program. Nothing is sent, and a core is dumped as before where
 * the system dumps them.
 */
void snurra_trace_crashes(const char *version);

/*
 * A library that calls exit() while the program runs -- Qt and Xlib do,
 * once the X server or the compositor is gone, as at a logout -- ends it
 * at once, and says so: what exit() would take down, static objects, is
 * still in use by the threads that decode, draw and scan, and the program
 * crashed in them. Called once the QCoreApplication is there, from its
 * thread; a program that quits by itself ends as it did.
 */
void snurra_end_at_once_on_exit();

#endif
