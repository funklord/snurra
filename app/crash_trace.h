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

#endif
