//! @os android
/* Android alone, as snurra.pro's android {} block builds it. */

#include "listening.h"

#include "snurra/app_state.h"
#include "snurra/input_panel.h"

#include <QCoreApplication>
#include <QJniEnvironment>
#include <QJniObject>
#include <QLoggingCategory>
#include <QPointer>

Q_LOGGING_CATEGORY(listening_log, "snurra.android.listening", QtInfoMsg)

namespace {
const char *const JAVA = "se/vibes/snurra/snurra_listening";

QPointer<snurra_input_panel> &panel() {
	static QPointer<snurra_input_panel> one;   /* the GUI thread's */
	return one;
}

/* Its notification's Stop, or the app swept away, on Android's main
 * thread. */
void java_stopped(JNIEnv *, jclass) {
	QMetaObject::invokeMethod(
	        QCoreApplication::instance(),
	        [] {
		        qCInfo(listening_log, "stopped from the notification");
		        if (panel()) panel()->set_listening(false);
	        },
	        Qt::QueuedConnection);
}

void set(bool on) {
	const QJniObject context = QNativeInterface::QAndroidApplication::context();
	QJniObject::callStaticMethod<void>(JAVA, "set", "(Landroid/content/Context;Z)V", context.object(), jboolean(on));
	qCInfo(listening_log, on ? "a service holds the microphone open out of sight" : "the microphone's service is ended");
}
}

void snurra_listen_on(QWidget *view) {
	panel() = view->findChild<snurra_input_panel *>();
	if (!panel()) return;
	QJniEnvironment env;
	const JNINativeMethod method = { "stopped", "()V", reinterpret_cast<void *>(java_stopped) };
	if (!QJniObject::isClassAvailable(JAVA) || !env.registerNativeMethods(JAVA, { method })) {
		qCWarning(listening_log, "no service for the microphone in this package: it is silent out of sight");
		return;
	}
	QObject::connect(panel(), &snurra_input_panel::changed, view, [] { set(panel() && panel()->listening()); });
	/* What it hears is followed out of sight too: awake while it listens. */
	snurra_app_state::shared().keep_awake_while([] { return panel() && panel()->listening(); });
	QObject::connect(panel(), &QObject::destroyed, QCoreApplication::instance(), [] { set(false); });
}
