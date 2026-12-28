#include "snurra/record_button.h"
#include "snurra/source.h"
#include "snurra/in_window.h"

#include <QContextMenuEvent>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include "snurra/file_dialog.h"
#include <QFileInfo>
#include <QMenu>
#include <QMessageBox>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QToolTip>
#include <QUrl>
#ifdef Q_OS_ANDROID
#include <QCoreApplication>
#include <QJniEnvironment>
#include <QJniObject>
#endif

#include "snurra/engine.h"
#include "snurra/recording.h"
#include "snurra/motion.h"

namespace {

const QString FOLDER_KEY = QStringLiteral("record/folder");

/* "0:07", "12:30", "1:02:03". */
QString length_of(int64_t seconds) {
	const QString rest = QStringLiteral("%1:%2").arg(seconds / 60 % 60, seconds >= 3600 ? 2 : 1, 10, QLatin1Char('0')).arg(seconds % 60, 2, 10, QLatin1Char('0'));
	return seconds >= 3600 ? QStringLiteral("%1:%2").arg(seconds / 3600).arg(rest) : rest;
}

#ifdef Q_OS_ANDROID
/* The phone told of a file of sound made: else its music players list it
 * only once something has the storage gone through again. */
void tell_the_phone(const QString &path) {
	QJniEnvironment env;
	const QJniObject name = QJniObject::fromString(path);
	jobjectArray paths = env->NewObjectArray(1, env->FindClass("java/lang/String"), name.object());
	QJniObject::callStaticMethod<void>("android/media/MediaScannerConnection", "scanFile",
	                                   "(Landroid/content/Context;[Ljava/lang/String;[Ljava/lang/String;"
	                                   "Landroid/media/MediaScannerConnection$OnScanCompletedListener;)V",
	                                   QNativeInterface::QAndroidApplication::context().object(), paths, nullptr, nullptr);
	env->DeleteLocalRef(paths);
	env.checkAndClearExceptions();
}
#endif

}   // namespace

snurra_record_button::snurra_record_button(std::function<snurra_engine *(bool make)> engine, QWidget *parent)
    : QToolButton(parent), m_engine(std::move(engine)) {
	setObjectName(QStringLiteral("snurra-record"));
	setText(tr("record"));
	setAccessibleName(tr("Record the main output"));
	setToolTip(tr("All that is sent out, as it is played -- pads, scratches and all -- into a FLAC file in %1").arg(QDir::toNativeSeparators(folder())));
	setCheckable(true);
	connect(this, &QToolButton::clicked, this, &snurra_record_button::toggle_recording);
	QTimer *look = new QTimer(this);
	look->setInterval(200);
	connect(look, &QTimer::timeout, this, &snurra_record_button::show_state);
	look->start();
	/* Its time counts while a recording goes, which moves (motion.h);
	 * one begun by a controller wakes it as a press does. */
	snurra_motion::shared().follow(look);
	snurra_motion::shared().moves_while(this, [this] {
		snurra_engine *engine = m_engine ? m_engine(false) : nullptr;
		const snurra_recording *recording = engine ? engine->recording_made() : nullptr;
		return recording && recording->going();
	});
}

/* One width for its word and its time: nothing beside it moves. */
QSize snurra_record_button::sizeHint() const {
	const int wide = std::max(fontMetrics().horizontalAdvance(tr("record")), fontMetrics().horizontalAdvance(QStringLiteral("0:00:00")));
	return QSize(wide + fontMetrics().averageCharWidth() * 2, QToolButton::sizeHint().height());
}

QString snurra_record_button::folder() {
	const QString chosen = QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(FOLDER_KEY).toString();
	if (!chosen.isEmpty()) return chosen;
#ifdef Q_OS_ANDROID
	/* The phone's own Music, which other apps see and which stays when
	 * snurra is removed; Qt's is the app's private one, which does not. An
	 * app may make its own files there without asking, from Android 11. */
	return QStringLiteral("/storage/emulated/0/Music/snurra");
#else
	return QDir(snurra_music_folder()).filePath(QStringLiteral("snurra"));
#endif
}

void snurra_record_button::toggle_recording() {
	snurra_engine *engine = m_engine ? m_engine(true) : nullptr;
	if (!engine) return;
	snurra_recording &recording = engine->recording();
	if (recording.going()) {
		const int64_t seconds = recording.frames() / engine->rate();
		const bool whole = recording.stop();
#ifdef Q_OS_ANDROID
		tell_the_phone(recording.path());
#endif
		const QString file = QDir::toNativeSeparators(recording.path());
		if (!whole) said(tr("The recording broke off: %1\nWhat there is of it is in %2").arg(recording.error(), file), true);
		else if (recording.lost() > 0)
			said(tr("Recorded %1, but %2 ms of it were lost to a slow disk:\n%3").arg(length_of(seconds)).arg(recording.lost() * 1000 / engine->rate()).arg(file), true);
		else said(tr("Recorded %1: %2").arg(length_of(seconds), file), false);
		show_state();
		return;
	}
	const QDir into(folder());
	const QString named = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd_HH-mm-ss"));
	QString path = into.filePath(named + QStringLiteral(".flac"));
	/* Never over another: two windows', begun in the same second. */
	for (int n = 2; QFileInfo::exists(path); ++n) path = into.filePath(QStringLiteral("%1_%2.flac").arg(named).arg(n));
	m_told = false;
	if (!into.mkpath(QStringLiteral("."))) said(tr("Not recording: no folder %1").arg(QDir::toNativeSeparators(into.path())), true);
	else if (!recording.start(path)) said(tr("Not recording: %1").arg(recording.error()), true);
	show_state();
}

/* Said beside the button, in nobody's way: a set is being played. What
 * went wrong stays until read. */
void snurra_record_button::said(const QString &what, bool wrong) {
	setToolTip(what);
	if (!wrong) {
		snurra_hint(mapToGlobal(QPoint(0, height())), what, this, 8000);
		return;
	}
	snurra_say(window(), QMessageBox::Warning, tr("Record"), what, QStringLiteral("snurra-record-wrong"));
}

void snurra_record_button::show_state() {
	snurra_engine *engine = m_engine ? m_engine(false) : nullptr;
	const snurra_recording *recording = engine ? engine->recording_made() : nullptr;
	const bool going = recording && recording->going();
	if (going && recording->failed() && !m_told && isVisible()) {
		/* Broken off by itself: ended and said now, not at the press. */
		m_told = true;
		toggle_recording();
		return;
	}
	if (isChecked() != going) setChecked(going);
	if (going) setText(length_of(recording->frames() / engine->rate()));
	if (going == m_shown_going) return;
	m_shown_going = going;
	if (!going) setText(tr("record"));
	setStyleSheet(going ? QStringLiteral("QToolButton { color: white; background: #c02020; border: 1px solid #801010; border-radius: 3px; }") : QString());
}

void snurra_record_button::contextMenuEvent(QContextMenuEvent *event) {
#ifdef Q_OS_ANDROID
	event->accept();   /* one folder there, which no file: link opens */
	return;
#endif
	QMenu menu(this);
	QAction *open = menu.addAction(tr("Open the folder of recordings"));
	open->setEnabled(QFileInfo(folder()).isDir());
	connect(open, &QAction::triggered, this, [] { QDesktopServices::openUrl(QUrl::fromLocalFile(folder())); });
	connect(menu.addAction(tr("Record into another folder...")), &QAction::triggered, this, [this] {
		const QString chosen = snurra_existing_folder(window(), tr("Record into"), folder());
		if (chosen.isEmpty()) return;
		QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(FOLDER_KEY, chosen);
		setToolTip(tr("Recording into %1").arg(QDir::toNativeSeparators(chosen)));
	});
	if (QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(FOLDER_KEY))
		connect(menu.addAction(tr("Default folder")), &QAction::triggered, this, [] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(FOLDER_KEY); });
	snurra_exec_menu(&menu, this, event->globalPos());
}
