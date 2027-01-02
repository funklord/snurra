#include "crash_trace.h"

#include <QCoreApplication>
#include <QLoggingCategory>
#include <QMetaObject>
#include <cstdio>
#include <cstdlib>

/* glibc's, and only there; a program built to have its memory checked has a
 * handler of its own, which says more. Android keeps its crashes itself
 * (hang_watch.cpp). */
#if defined(__GLIBC__) && !defined(__SANITIZE_ADDRESS__) && !defined(__SANITIZE_THREAD__)
#define TRACES 1
#include <cerrno>
#include <cstring>
#include <execinfo.h>
#include <pthread.h>
#include <signal.h>
#include <unistd.h>
#endif

Q_LOGGING_CATEGORY(crash_log, "snurra.crash", QtInfoMsg)

#ifdef TRACES
namespace {
constexpr int SIGNALS[] = { SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT };
constexpr int MOST_FRAMES = 96;
constexpr size_t STACK = 128 * 1024;
/* A stack of its own: one that overflowed has no room to say so. */
alignas(16) char stack[STACK];
const char *version_said = "";

void put(const char *text) {
	size_t left = strlen(text);
	while (left > 0) {
		const ssize_t n = write(STDERR_FILENO, text, left);
		if (n <= 0) return;
		text += n;
		left -= size_t(n);
	}
}

void put_number(unsigned long value) {
	char digits[24];
	int at = sizeof digits - 1;
	digits[at] = 0;
	do digits[--at] = char('0' + value % 10);
	while ((value /= 10) > 0);
	put(digits + at);
}

/* In the thread that crashed: nothing here may lock or allocate. The
 * signal comes again as this returns and, its own doing restored
 * (SA_RESETHAND), ends the program as it would have. */
void say_where(int signal, siginfo_t *info, void *) {
	put("snurra.crash: snurra ");
	put(version_said);
	put(" ended by signal ");
	put_number(unsigned(signal));
	char name[16] = "";
	if (pthread_getname_np(pthread_self(), name, sizeof name) == 0) {
		put(" in its thread \"");
		put(name);
		put("\"");
	}
	put(", process ");
	put_number(static_cast<unsigned long>(getpid()));
	put("; it stood in, innermost first:\n");
	void *frames[MOST_FRAMES];
	const int count = backtrace(frames, MOST_FRAMES);
	backtrace_symbols_fd(frames, count, STDERR_FILENO);
	put("snurra.crash: that was all\n");
	/* One sent by a program, or raised, does not come again of itself. */
	if (info->si_code <= 0) raise(signal);
}
}
#endif

void snurra_trace_crashes(const char *version) {
#ifdef TRACES
	version_said = version;
	/* Once before it is needed: the first call loads the unwinder, which
	 * allocates, and a crash may be in the allocator. */
	void *one[1];
	backtrace(one, 1);
	stack_t own{};
	own.ss_sp = stack;
	own.ss_size = sizeof stack;
	if (sigaltstack(&own, nullptr) != 0) qCWarning(crash_log, "no stack of its own for a crash's trace (%s): one of a stack run out is not written", strerror(errno));
	for (const int signal : SIGNALS) {
		struct sigaction action {};
		action.sa_sigaction = say_where;
		action.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_RESETHAND;
		if (sigaction(signal, &action, nullptr) != 0) qCWarning(crash_log, "a crash by signal %d is not written down: %s", signal, strerror(errno));
	}
#else
	(void)version;
	qCDebug(crash_log, "built without a trace of its crashes");
#endif
}

namespace {
/* A thread's own objects go before any static one, and exit() begins with
 * those of the thread that calls it: the one place that comes before all
 * that it takes down. */
struct exit_guard {
	bool running = false;
	~exit_guard() {
		if (!running) return;
		qCWarning(crash_log, "ended by a library that called exit(), as where the display is gone: ended at once, with what was playing and scanned left as it is");
		std::fflush(nullptr);
		std::_Exit(EXIT_FAILURE);
	}
};
thread_local exit_guard guard;
}

void snurra_end_at_once_on_exit() {
	/* Between its first event and its last: before and after it, main's own
	 * return ends the program, with the threads stopped. */
	QMetaObject::invokeMethod(qApp, [] { guard.running = true; }, Qt::QueuedConnection);
	QObject::connect(qApp, &QCoreApplication::aboutToQuit, qApp, [] { guard.running = false; });
}
