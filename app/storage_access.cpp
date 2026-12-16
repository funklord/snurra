//! @os android
/* Android alone, as snurra.pro's android {} block builds it. */

#include "storage_access.h"

#include <QGuiApplication>
#include <QJniObject>
#include <QLoggingCategory>
#include <QMessageBox>
#include <QPointer>
#include <QSettings>
#include <QWidget>

namespace {

Q_LOGGING_CATEGORY(storage_log, "snurra.android.storage", QtInfoMsg)

const char *const JAVA = "se/vibes/snurra/snurra_storage";
const char *const ASKED = "android/all_files_asked";

bool all_files() {
	return QJniObject::callStaticMethod<jboolean>(JAVA, "all_files", "()Z");
}

} /* namespace */

void snurra_ask_all_files(QWidget *parent, std::function<void()> granted) {
	if (all_files()) {
		qCDebug(storage_log) << "all files access is held";
		return;
	}
	QSettings settings;
	if (settings.value(QLatin1String(ASKED)).toBool()) {
		qCInfo(storage_log) << "all files access is not held and was asked for before: not asked again;"
		                    << "WavPack, TTA and other kinds the media store does not know stay hidden";
		return;
	}
	const QMessageBox::StandardButton answer = QMessageBox::question(
	        parent, QObject::tr("Read all your music?"),
	        QObject::tr("Android shows snurra only the files it knows as sound or film. "
	                    "WavPack, TTA, CAF, E-AC-3, a DVD's VOB files and some other kinds "
	                    "stay hidden unless snurra may read all files.\n\n"
	                    "Open the setting that allows it?"));
	settings.setValue(QLatin1String(ASKED), true);
	if (answer != QMessageBox::Yes) {
		qCInfo(storage_log) << "all files access declined in snurra's own question";
		return;
	}
	const QJniObject context = QNativeInterface::QAndroidApplication::context();
	if (!QJniObject::callStaticMethod<jboolean>(JAVA, "ask_all_files", "(Landroid/content/Context;)Z", context.object())) {
		qCWarning(storage_log) << "all files access: Android opened no settings page for it";
		return;
	}
	qCInfo(storage_log) << "all files access: Android's settings page opened";
	/* Back from the settings page: once, granted or not. */
	auto *watch = new QObject(parent);
	QObject::connect(qGuiApp, &QGuiApplication::applicationStateChanged, watch,
	                 [watch, granted = std::move(granted)](Qt::ApplicationState state) {
		                 if (state != Qt::ApplicationActive) return;
		                 const bool held = all_files();
		                 qCInfo(storage_log) << "back from the settings page, all files access" << (held ? "held" : "not held");
		                 if (held && granted) granted();
		                 watch->deleteLater();
	                 });
}
