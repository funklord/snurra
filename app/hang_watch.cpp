#include "hang_watch.h"

#include "qtkit/qtkit_ended.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QFile>
#include <QLoggingCategory>
#include <QMutex>
#include <QSettings>
#include <QStringList>
#include <QTimer>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <dlfcn.h>
#include <pthread.h>
#include <signal.h>
#include <sys/syscall.h>
#include <thread>
#include <ucontext.h>
#include <unistd.h>
#include <unwind.h>

Q_LOGGING_CATEGORY(hang_log, "snurra.android.hang", QtInfoMsg)

namespace {
constexpr int BEAT_MS = 500, HUNG_MS = 4000, MOST_FRAMES = 64, LAST_SAID = 60;
constexpr int64_t MOST_BYTES = 512 * 1024;
const char *const WHERE = "/storage/emulated/0/Download/snurra-hangs.txt";

std::atomic<int64_t> came_round{ 0 };
/* Written by the handler, in the thread that hangs; read once it is done. */
uintptr_t frames[MOST_FRAMES];
std::atomic<int> frame_count{ -1 };
uintptr_t stack_low = 0, stack_high = 0;

QMutex said_lock;
QStringList said;   /* the last of what was logged */
QtMessageHandler passed_to = nullptr;

int64_t now_ms() {
	return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

void keep_said(QtMsgType type, const QMessageLogContext &context, const QString &text) {
	{
		QMutexLocker hold(&said_lock);
		said << QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss.zzz ")) + QLatin1String(context.category ? context.category : "") + QStringLiteral(": ") + text.left(300);
		while (said.size() > LAST_SAID) said.removeFirst();
	}
	if (passed_to) passed_to(type, context, text);
}

#ifndef __aarch64__
_Unwind_Reason_Code one_frame(_Unwind_Context *context, void *count) {
	int &n = *static_cast<int *>(count);
	if (n >= MOST_FRAMES) return _URC_END_OF_STACK;
	frames[n++] = _Unwind_GetIP(context);
	return _URC_NO_REASON;
}
#endif

/* In the thread that hangs: nothing here may lock or allocate. */
void note_frames(int, siginfo_t *, void *context) {
	int n = 0;
#ifdef __aarch64__
	/* Every library for Android on ARM keeps its frame pointers: followed
	 * as long as they stay in this stack and climb. */
	const mcontext_t &at = static_cast<ucontext_t *>(context)->uc_mcontext;
	frames[n++] = at.pc;
	frames[n++] = at.regs[30];
	uintptr_t frame = at.regs[29], under = stack_low;
	while (n < MOST_FRAMES && frame > under && frame + 16 <= stack_high && frame % 8 == 0) {
		const uintptr_t *const pair = reinterpret_cast<const uintptr_t *>(frame);
		frames[n++] = pair[1] & 0x7fffffffffULL;   /* without a pointer's signature */
		under = frame;
		frame = pair[0];
	}
#else
	(void)context;
	_Unwind_Backtrace(one_frame, &n);
#endif
	frame_count.store(n, std::memory_order_release);
}

QByteArray frame_said(uintptr_t at) {
	Dl_info info{};
	if (!dladdr(reinterpret_cast<void *>(at), &info) || !info.dli_fname) return "  ? " + QByteArray::number(qulonglong(at), 16);
	const QByteArray file(info.dli_fname);
	return "  " + file.mid(file.lastIndexOf('/') + 1) + " +0x" + QByteArray::number(qulonglong(at - uintptr_t(info.dli_fbase)), 16) + ' ' + QByteArray(info.dli_sname ? info.dli_sname : "").left(160);
}

void write_down(const QByteArray &text) {
	QFile file(QString::fromLatin1(WHERE));
	const bool room = file.size() < MOST_BYTES;
	if (!file.open(QIODevice::WriteOnly | (room ? QIODevice::Append : QIODevice::Truncate)) || file.write(text) < 0)
		qCWarning(hang_log, "could not write %s: %s", WHERE, qUtf8Printable(file.errorString()));
}

void watch(pid_t thread) {
	int64_t hung_since = 0;
	int64_t looked = now_ms();
	for (;;) {
		std::this_thread::sleep_for(std::chrono::milliseconds(BEAT_MS));
		const int64_t now = now_ms();
		/* This thread has not run either: Android froze the app behind
		 * another, and nothing in it hangs. Counted from here again. */
		if (now - looked >= HUNG_MS) {
			qCInfo(hang_log, "the app was not run for %lld ms, frozen behind another or starved: not a hang", (long long)(now - looked));
			came_round.store(now);
		}
		looked = now;
		const int64_t last = came_round.load();
		if (now - last < HUNG_MS) {
			if (hung_since != 0) write_down("went on after " + QByteArray::number(double(last - hung_since) / 1000, 'f', 1) + " s\n\n");
			hung_since = 0;
			continue;
		}
		/* Once as it is seen, and again at 20 and 60 seconds: one that
		 * stands still is another fault than one that is slow. */
		const int64_t been = now - last;
		const bool first = hung_since == 0;
		const auto passes = [been](int64_t ms) { return been >= ms && been < ms + BEAT_MS; };
		if (!first && !passes(20000) && !passes(60000)) continue;
		hung_since = last;
		frame_count.store(-1);
		syscall(SYS_tgkill, getpid(), thread, SIGUSR2);
		for (int i = 0; i < 100 && frame_count.load(std::memory_order_acquire) < 0; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
		const int count = frame_count.load(std::memory_order_acquire);
		QByteArray text = QDateTime::currentDateTime().toString(Qt::ISODate).toLatin1() + " snurra " + QCoreApplication::applicationVersion().toUtf8() + " has not answered for " + QByteArray::number(double(been) / 1000, 'f', 1) + " s\n";
		if (count < 0) text += "  its thread does not take a signal\n";
		for (int i = 0; i < count; ++i) text += frame_said(frames[i]) + '\n';
		if (first) {
			text += "said last:\n";
			QMutexLocker hold(&said_lock);
			for (const QString &line : std::as_const(said)) text += "  " + line.toUtf8() + '\n';
		}
		write_down(text);
		qCWarning(hang_log, "the event loop has not come round for %lld ms; where it stands is in %s", (long long)been, WHERE);
	}
}
}

/*
 * How it ended before, as Android 11 and later keep it and tell the app
 * alone -- a crash, a hang Android ended, memory run out -- by qtkit's
 * (qtkit_ended.h): each once into Download/snurra-exits.txt and the log,
 * with Android's own trace of it beside, text for a hang and a tombstone
 * (protobuf) for a crash in native code. On a thread of its own: a hang's
 * trace is megabytes. Nothing is sent anywhere.
 */
static void write_exits() {
	const QString key = QStringLiteral("android/exits_written");
	const qint64 since = QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(key, 0).toLongLong();
	std::thread([key, since] {
		const QString folder = QStringLiteral("/storage/emulated/0/Download");
		qint64 newest = since;
		for (const qtkit_ended &end : qtkit_ends_since(since > 0 ? QDateTime::fromMSecsSinceEpoch(since) : QDateTime())) {
			newest = std::max(newest, end.at.toMSecsSinceEpoch());
			qCWarning(hang_log, "snurra %s", qUtf8Printable(end.line));
			QFile all(folder + QStringLiteral("/snurra-exits.txt"));
			if (!all.open(QIODevice::Append) || all.write(end.line.toUtf8() + '\n') < 0)
				qCWarning(hang_log, "how snurra ended before could not be written to %s: %s", qUtf8Printable(all.fileName()), qUtf8Printable(all.errorString()));
			if (end.trace.isEmpty()) continue;
			QFile trace(folder + QStringLiteral("/snurra-%1-%2.trace").arg(end.how, end.at.toString(QStringLiteral("yyyy-MM-dd_HH-mm-ss"))));
			if (!trace.open(QIODevice::WriteOnly) || trace.write(end.trace) != end.trace.size())
				qCWarning(hang_log, "Android's trace of a %s, %lld bytes, could not be written to %s: %s", qUtf8Printable(end.how),
				          (long long)end.trace.size(), qUtf8Printable(trace.fileName()), qUtf8Printable(trace.errorString()));
		}
		if (newest > since) QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(key, newest);
	}).detach();
}

void snurra_watch_for_hangs() {
	write_exits();
	pthread_attr_t attributes;
	if (pthread_getattr_np(pthread_self(), &attributes) == 0) {
		void *low = nullptr;
		size_t size = 0;
		pthread_attr_getstack(&attributes, &low, &size);
		stack_low = uintptr_t(low);
		stack_high = stack_low + size;
		pthread_attr_destroy(&attributes);
	}
	struct sigaction action {};
	action.sa_sigaction = note_frames;
	action.sa_flags = SA_SIGINFO | SA_RESTART | SA_ONSTACK;
	if (sigaction(SIGUSR2, &action, nullptr) != 0) {
		qCWarning(hang_log, "no signal to ask where the app stands; hangs are not written down");
		return;
	}
	passed_to = qInstallMessageHandler(keep_said);
	came_round.store(now_ms());
	QTimer *beat = new QTimer(qApp);
	QObject::connect(beat, &QTimer::timeout, qApp, [] { came_round.store(now_ms()); });
	beat->start(BEAT_MS);
	std::thread(watch, pid_t(syscall(SYS_gettid))).detach();
	/* For trying it: SNURRA_HANG is the seconds to stand still. */
	if (const int stand = qEnvironmentVariableIntValue("SNURRA_HANG"); stand > 0) QTimer::singleShot(3000, qApp, [stand] { std::this_thread::sleep_for(std::chrono::seconds(stand)); });
}
