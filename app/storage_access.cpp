//! @os android
/* Android alone, as snurra.pro's android {} block builds it. */

#include "storage_access.h"

#include "snurra/in_window.h"

#include "qtkit/qtkit_android_page.h"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QLoggingCategory>
#include <QMessageBox>
#include <QPointer>
#include <QSettings>
#include <QWidget>

namespace {

Q_LOGGING_CATEGORY(storage_log, "snurra.android.storage", QtInfoMsg)

const char *const ASKED = "android/all_files_asked";

/*
 * READ_MEDIA_AUDIO and _VIDEO show an app only the files Android's media
 * store calls audio or video, by name: a tracker module, WavPack, TTA,
 * CAF, E-AC-3 or a DVD's VOB is not listed and cannot be opened (measured
 * on API 34, 2026-12-15). All files access is the one grant that reaches
 * them, and Android gives it only from its own settings page. Before
 * Android 11 READ_EXTERNAL_STORAGE reaches every file, and there is no
 * such grant: held. qtkit asks there for WRITE_EXTERNAL_STORAGE, which
 * snurra's manifest does not name.
 */
bool all_files() {
	if (QNativeInterface::QAndroidApplication::sdkVersion() < 30) return true;
	return qtkit_android_allows(qtkit_android_page::all_files);
}

/* Android's page for it opened, over snurra so that Back comes here
 * again, and `granted` told once it is. */
void open_settings(QWidget *parent, std::function<void()> granted) {
	if (!qtkit_open_android_page(qtkit_android_page::all_files)) {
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
	QMessageBox *asked = new QMessageBox(
	        QMessageBox::Question, QObject::tr("Read all your music?"),
	        QObject::tr("Android shows snurra only the files it knows as sound or film. "
	                    "WavPack, TTA, CAF, E-AC-3, a DVD's VOB files and some other kinds "
	                    "stay hidden unless snurra may read all files.\n\n"
	                    "Open the setting that allows it?"),
	        QMessageBox::Yes | QMessageBox::No, parent);
	asked->setAttribute(Qt::WA_DeleteOnClose);
	QObject::connect(asked, &QDialog::finished, parent, [parent, granted = std::move(granted)](int answer) {
		QSettings().setValue(QLatin1String(ASKED), true);
		if (answer != QMessageBox::Yes) {
			qCInfo(storage_log) << "all files access declined in snurra's own question";
			return;
		}
		open_settings(parent, granted);
	});
	snurra_open(asked);
}

