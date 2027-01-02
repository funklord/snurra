//! @os android
/* Android alone, as snurra.pro's android {} block builds it: fmake's scan
 * cannot see the #ifdef Q_OS_ANDROID around its header in main.cpp. */

#include "opened.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QJniArray>
#include <QJniObject>
#include <QtCore/private/qandroidextras_p.h>
#include <QtCore/private/qjnihelpers_p.h>

#include <mutex>

#include "snurra/embed.h"
#include "snurra/source.h"

namespace {

/*
 * What was given as content rather than a file: read through Qt, which
 * opens it with Android's resolver. Its readers -- the sound's, the
 * waveform's -- take turns.
 */
class content_bytes : public snurra_bytes {
public:
	explicit content_bytes(const QString &uri) : m_file(uri) { m_file.open(QIODevice::ReadOnly); }
	bool good() const { return m_file.isOpen() && m_file.size() > 0; }
	int64_t size() const override { return m_file.size(); }
	int64_t read(int64_t offset, uint8_t *out, int64_t n) override {
		std::lock_guard<std::mutex> lock(m_lock);
		if (offset >= m_file.size() || !m_file.seek(offset)) return -1;
		const qint64 got = m_file.read(reinterpret_cast<char *>(out), n);
		return got > 0 ? got : -1;
	}
	bool has(int64_t offset, int64_t n) const override { return offset + n <= m_file.size(); }

private:
	mutable std::mutex m_lock;
	QFile m_file;
};

void give(const QJniObject &intent, const std::function<void(const snurra_media &)> &play) {
	const QJniObject context = QNativeInterface::QAndroidApplication::context();
	const QJniObject given = QJniObject::callStaticObjectMethod("se/vibes/snurra/snurra_opened", "given",
	                                                            "(Landroid/content/Context;Landroid/content/Intent;)[Ljava/lang/String;", context.object(),
	                                                            intent.object());
	if (!given.isValid()) return;
	QJniEnvironment env;
	const jobjectArray both = given.object<jobjectArray>();
	const QString where = QJniObject::fromLocalRef(env->GetObjectArrayElement(both, 0)).toString();
	const QString name = QJniObject::fromLocalRef(env->GetObjectArrayElement(both, 1)).toString();
	QMetaObject::invokeMethod(
	        QCoreApplication::instance(),
	        [where, name, play] {
		        snurra_media media;
		        if (where.startsWith(QLatin1String("content:"))) {
			        const auto bytes = std::make_shared<content_bytes>(where);
			        if (!bytes->good()) return;
			        media.bytes = bytes;
			        media.name = name.isEmpty() ? QStringLiteral("opened") : name;
			        /* A list given as its words, not its place: kept as a file to
			         * be read as one, where its addresses are found, if not the
			         * files beside it. */
			        if (snurra_is_playlist(media.name)) {
				        const QDir kept(QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/opened"));
				        QFile from(where), to(kept.filePath(QFileInfo(media.name).fileName()));
				        constexpr qint64 MOST_BYTES = 1 << 20;
				        if (!kept.mkpath(QStringLiteral(".")) || !from.open(QIODevice::ReadOnly) || !to.open(QIODevice::WriteOnly)) {
					        qWarning("snurra: the playlist %s could not be kept to be read: %s", qUtf8Printable(media.name), qUtf8Printable(to.errorString()));
					        return;
				        }
				        to.write(from.read(MOST_BYTES));
				        media = {};
				        media.path = to.fileName();
			        }
		        } else {
			        media.path = where;
		        }
		        play(media);
	        },
	        Qt::QueuedConnection);
}

class listener : public QtAndroidPrivate::NewIntentListener {
public:
	explicit listener(std::function<void(const snurra_media &)> play) : m_play(std::move(play)) {}
	bool handleNewIntent(JNIEnv *, jobject intent) override {
		give(QJniObject(intent), m_play);
		return false;   /* anybody else's too */
	}

private:
	std::function<void(const snurra_media &)> m_play;
};
}

void snurra_take_opened(std::function<void(const snurra_media &media)> play) {
	const QJniObject activity = QtAndroidPrivate::activity();
	if (activity.isValid()) give(activity.callObjectMethod("getIntent", "()Landroid/content/Intent;"), play);
	QtAndroidPrivate::registerNewIntentListener(new listener(std::move(play)));
}
