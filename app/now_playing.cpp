#include "now_playing.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QThreadPool>
#include <QTimer>
#include <QUrl>
#include <QWidget>

#include <algorithm>
#include <cmath>

#include "snurra/clock.h"
#include "snurra/deck.h"
#include "snurra/source.h"
#include "snurra/tile.h"
#include "snurra/motion.h"

#if SNURRA_DBUS
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusVariant>
#include <QDBusVirtualObject>
#endif
#ifdef Q_OS_ANDROID
#include <QJniEnvironment>
#include <QJniObject>
#endif

namespace {

#if SNURRA_DBUS
const QString PATH = QStringLiteral("/org/mpris/MediaPlayer2");
const QString ROOT = QStringLiteral("org.mpris.MediaPlayer2");
const QString PLAYER = QStringLiteral("org.mpris.MediaPlayer2.Player");
const QString PROPERTIES = QStringLiteral("org.freedesktop.DBus.Properties");

/*
 * MPRIS 2, as the specification at specifications.freedesktop.org has it,
 * one name a process. A virtual object rather than adaptors, which would
 * need moc in every build this is listed in.
 */
class mpris : public QDBusVirtualObject, public now_playing::end {
public:
	explicit mpris(now_playing *player) : QDBusVirtualObject(player), m_player(player) {}
	~mpris() override {
		if (!m_there) return;
		QDBusConnection::sessionBus().unregisterObject(PATH);
		QDBusConnection::sessionBus().unregisterService(m_name);
	}

	void say(const now_playing_facts &facts, bool moved) override {
		const now_playing_facts was = m_facts;
		m_facts = facts;
		if (!m_there) {
			QDBusConnection bus = QDBusConnection::sessionBus();
			m_name = QStringLiteral("org.mpris.MediaPlayer2.snurra.instance%1").arg(QCoreApplication::applicationPid());
			m_there = bus.isConnected() && bus.registerVirtualObject(PATH, this) && bus.registerService(m_name);
			if (!m_there) return;
		}
		QVariantMap changed;
		const QVariantMap now = properties(PLAYER);
		m_facts = was;
		const QVariantMap before = properties(PLAYER);
		m_facts = facts;
		for (auto it = now.begin(); it != now.end(); ++it)
			if (it.key() != QLatin1String("Position") && before.value(it.key()) != it.value()) changed.insert(it.key(), it.value());
		if (!changed.isEmpty()) {
			QDBusMessage said = QDBusMessage::createSignal(PATH, PROPERTIES, QStringLiteral("PropertiesChanged"));
			said << PLAYER << changed << QStringList();
			QDBusConnection::sessionBus().send(said);
		}
		if (moved) {
			QDBusMessage said = QDBusMessage::createSignal(PATH, PLAYER, QStringLiteral("Seeked"));
			said << facts.position_us;
			QDBusConnection::sessionBus().send(said);
		}
	}

	QString introspect(const QString &) const override {
		auto property = [](const char *name, const char *type) { return QStringLiteral("<property name=\"%1\" type=\"%2\" access=\"read\"/>").arg(QLatin1String(name), QLatin1String(type)); };
		auto method = [](const char *name, const QString &args = QString()) { return QStringLiteral("<method name=\"%1\">%2</method>").arg(QLatin1String(name), args); };
		return QStringLiteral("<interface name=\"%1\">").arg(ROOT) + method("Raise") + method("Quit") + property("CanQuit", "b") + property("CanRaise", "b")
		       + property("HasTrackList", "b") + property("Identity", "s") + property("DesktopEntry", "s") + property("SupportedUriSchemes", "as")
		       + property("SupportedMimeTypes", "as") + QStringLiteral("</interface><interface name=\"%1\">").arg(PLAYER) + method("Next") + method("Previous")
		       + method("Pause") + method("PlayPause") + method("Stop") + method("Play")
		       + method("Seek", QStringLiteral("<arg name=\"Offset\" type=\"x\" direction=\"in\"/>"))
		       + method("SetPosition", QStringLiteral("<arg name=\"TrackId\" type=\"o\" direction=\"in\"/><arg name=\"Position\" type=\"x\" direction=\"in\"/>"))
		       + QStringLiteral("<signal name=\"Seeked\"><arg name=\"Position\" type=\"x\"/></signal>") + property("PlaybackStatus", "s") + property("Rate", "d")
		       + property("MinimumRate", "d") + property("MaximumRate", "d") + property("Metadata", "a{sv}") + property("Volume", "d") + property("Position", "x")
		       + property("CanGoNext", "b") + property("CanGoPrevious", "b") + property("CanPlay", "b") + property("CanPause", "b") + property("CanSeek", "b")
		       + property("CanControl", "b") + QStringLiteral("</interface>");
	}

	bool handleMessage(const QDBusMessage &message, const QDBusConnection &bus) override {
		const QString what = message.member(), interface = message.interface();
		const QList<QVariant> args = message.arguments();
		if (interface == PROPERTIES) {
			const QVariantMap all = properties(args.value(0).toString());
			if (what == QLatin1String("GetAll")) return bus.send(message.createReply(QVariant(all)));
			if (what == QLatin1String("Get")) {
				const QString name = args.value(1).toString();
				if (!all.contains(name)) return bus.send(message.createErrorReply(QDBusError::UnknownProperty, name));
				return bus.send(message.createReply(QVariant::fromValue(QDBusVariant(all.value(name)))));
			}
			/* The rate and the level are a hand's here. */
			if (what == QLatin1String("Set")) return bus.send(message.createErrorReply(QDBusError::PropertyReadOnly, args.value(1).toString()));
			return false;
		}
		if (what == QLatin1String("Raise")) m_player->raise();
		else if (what == QLatin1String("PlayPause")) m_player->toggle();
		else if (what == QLatin1String("Play")) m_player->play();
		else if (what == QLatin1String("Pause") || what == QLatin1String("Stop")) m_player->pause();
		else if (what == QLatin1String("Next")) m_player->step(1);
		else if (what == QLatin1String("Previous")) m_player->step(-1);
		else if (what == QLatin1String("Seek")) m_player->seek_by(args.value(0).toLongLong());
		else if (what == QLatin1String("SetPosition")) {
			/* Asked of a track gone by since: nothing, as it is to be. */
			if (args.value(0).value<QDBusObjectPath>().path() == track()) m_player->seek_to(args.value(1).toLongLong());
		} else if (what != QLatin1String("Quit")) {
			return false;
		}
		return bus.send(message.createReply());
	}

private:
	/* A track's name there is an object's path: its source's, hashed. */
	QString track() const { return QStringLiteral("/se/vibes/snurra/track/%1").arg(qHash(m_facts.source), 0, 16); }

	QVariantMap properties(const QString &interface) const {
		if (interface == ROOT)
			return { { QStringLiteral("CanQuit"), false },
			         { QStringLiteral("CanRaise"), true },
			         { QStringLiteral("HasTrackList"), false },
			         { QStringLiteral("Identity"), QStringLiteral("snurra") },
			         { QStringLiteral("DesktopEntry"), QStringLiteral("se.vibes.snurra") },
			         { QStringLiteral("SupportedUriSchemes"), QStringList() },
			         { QStringLiteral("SupportedMimeTypes"), QStringList() } };
		if (interface != PLAYER) return {};
		QVariantMap about{ { QStringLiteral("mpris:trackid"), QVariant::fromValue(QDBusObjectPath(track())) },
			           { QStringLiteral("xesam:title"), m_facts.title } };
		if (!m_facts.artist.isEmpty()) about.insert(QStringLiteral("xesam:artist"), QStringList{ m_facts.artist });
		if (m_facts.duration_us > 0 && !m_facts.live) about.insert(QStringLiteral("mpris:length"), m_facts.duration_us);
		if (QFileInfo(m_facts.source).isAbsolute()) about.insert(QStringLiteral("xesam:url"), QUrl::fromLocalFile(m_facts.source).toString());
		return { { QStringLiteral("PlaybackStatus"), m_facts.playing ? QStringLiteral("Playing") : QStringLiteral("Paused") },
			 { QStringLiteral("Rate"), m_facts.rate },
			 { QStringLiteral("MinimumRate"), 0.25 },
			 { QStringLiteral("MaximumRate"), 4.0 },
			 { QStringLiteral("Metadata"), about },
			 { QStringLiteral("Volume"), 1.0 },
			 { QStringLiteral("Position"), m_player->facts().position_us },
			 { QStringLiteral("CanGoNext"), m_facts.can_step },
			 { QStringLiteral("CanGoPrevious"), m_facts.can_step },
			 { QStringLiteral("CanPlay"), m_facts.any },
			 { QStringLiteral("CanPause"), m_facts.any },
			 { QStringLiteral("CanSeek"), m_facts.any && !m_facts.live },
			 { QStringLiteral("CanControl"), true } };
	}

	now_playing *m_player;
	now_playing_facts m_facts;
	QString m_name;
	bool m_there = false;
};
#endif

#ifdef Q_OS_ANDROID
const char *const JAVA = "se/vibes/snurra/snurra_session";

now_playing *&asked() {
	static now_playing *one = nullptr;   /* the GUI thread's */
	return one;
}

/* What the notification, a headset or a call asks, on Android's main
 * thread: done on ours. */
void java_asked(JNIEnv *, jclass, jint what, jlong at_ms) {
	QMetaObject::invokeMethod(
	        QCoreApplication::instance(),
	        [what, at_ms] {
		        now_playing *player = asked();
		        if (!player) return;
		        switch (what) {
		        case 0: player->pause(); break;
		        case 1: player->play(); break;
		        case 2: player->step(1); break;
		        case 3: player->step(-1); break;
		        case 4: player->seek_to(qint64(at_ms) * 1000); break;
		        }
	        },
	        Qt::QueuedConnection);
}

class session : public now_playing::end {
public:
	explicit session(now_playing *player) {
		asked() = player;
		QJniEnvironment env;
		if (!QJniObject::isClassAvailable(JAVA)) return;
		const JNINativeMethod method = { "asked", "(IJ)V", reinterpret_cast<void *>(java_asked) };
		m_ready = env.registerNativeMethods(JAVA, { method });
	}
	~session() override {
		asked() = nullptr;
		if (m_ready) QJniObject::callStaticMethod<void>(JAVA, "end", "()V");
	}
	void say(const now_playing_facts &facts, bool) override {
		if (!m_ready) return;
		const QJniObject context = QNativeInterface::QAndroidApplication::context();
		QJniObject::callStaticMethod<void>(JAVA, "say", "(Landroid/content/Context;ZLjava/lang/String;Ljava/lang/String;JJFZ)V", context.object(),
		                                   jboolean(facts.playing), QJniObject::fromString(facts.title).object<jstring>(),
		                                   QJniObject::fromString(facts.artist).object<jstring>(), jlong(facts.position_us / 1000),
		                                   jlong(facts.live ? 0 : facts.duration_us / 1000), jfloat(facts.rate), jboolean(facts.can_step));
	}

private:
	bool m_ready = false;
};
#endif
}

now_playing::now_playing(QWidget *view, std::function<void(int)> step, std::function<bool()> silent, std::function<bool()> can_step)
    : QObject(view), m_view(view), m_step(std::move(step)), m_silent(std::move(silent)), m_can_step(std::move(can_step)), m_timer(new QTimer(this)) {
#if SNURRA_DBUS
	/* Only where a bus is named: asked with none, Qt starts a daemon that
	 * nothing ends (tile.cpp, portal_keeps_awake). */
	if (!qEnvironmentVariableIsEmpty("DBUS_SESSION_BUS_ADDRESS")) m_end = std::make_unique<mpris>(this);
#elif defined(Q_OS_ANDROID)
	m_end = std::make_unique<session>(this);
#endif
	if (!m_end) return;
	m_timer->setInterval(250);
	connect(m_timer, &QTimer::timeout, this, [this] { look(); });
	m_timer->start();
	/* What the media session says changes only while something moves
	 * (motion.h): its tile search four times a second was the most of
	 * an idle window's on Android. */
	snurra_motion::shared().follow(m_timer);
}

now_playing::~now_playing() = default;

QList<snurra_tile *> now_playing::tiles() const {
	if (!m_view || (m_silent && m_silent())) return {};
	return m_view->findChildren<snurra_tile *>();
}

/* The one the room hears most; with none playing, the one heard last, or
 * the first there is. */
snurra_tile *now_playing::heard() const {
	const QList<snurra_tile *> all = tiles();
	snurra_tile *most = nullptr;
	for (snurra_tile *tile : all)
		if (tile->playing() && (!most || tile->deck()->heard_gain() > most->deck()->heard_gain())) most = tile;
	if (most) return most;
	return all.contains(m_last.data()) ? m_last.data() : all.value(0);
}

now_playing_facts now_playing::facts() const {
	now_playing_facts now;
	snurra_tile *tile = heard();
	if (!tile) return now;
	const double rate = std::max(1, tile->deck()->rate());
	now.any = true;
	now.playing = tile->playing();
	now.live = tile->live();
	now.title = tile->title();
	now.source = tile->state().source;
	if (now.source == m_tagged) now.artist = m_artist;
	/* As a deck names it (deck_head.cpp): its tags' title, or the file's
	 * name without its ending; a set's, with the chapter playing, whole. */
	if (tile->chapter_title().isEmpty()) {
		if (now.source == m_tagged && !m_title.isEmpty()) now.title = m_title;
		else if (now.title == QFileInfo(now.source).fileName()) now.title = QFileInfo(now.source).completeBaseName();
	}
	now.position_us = std::max<qint64>(0, qint64(double(tile->frame_now()) * 1e6 / rate));
	now.duration_us = qint64(double(tile->length_frames()) * 1e6 / rate);
	now.rate = double(tile->tempo());
	now.can_step = m_step && (m_can_step ? m_can_step() : tiles().size() > 1);
	return now;
}

void now_playing::look() {
	snurra_tile *tile = heard();
	if (tile && tile->playing()) m_last = tile;
	now_playing_facts now = facts();
	/* Nothing to say until something has played. */
	if (!now.playing && !m_said.any) return;
	if (now.any && now.source != m_tagged) {
		m_tagged = now.source;
		m_title.clear();
		m_artist.clear();
		now = facts();
		/* A file opened to read its tags: not on this thread. */
		if (QFileInfo(now.source).isFile()) {
			QPointer<now_playing> self = this;
			QThreadPool::globalInstance()->start([self, source = now.source] {
				const snurra_tags tags = snurra_read_tags(source);
				QMetaObject::invokeMethod(
				        QCoreApplication::instance(),
				        [self, source, tags] {
					        if (!self || self->m_tagged != source) return;
					        self->m_title = tags.title;
					        self->m_artist = tags.artist;
				        },
				        Qt::QueuedConnection);
			});
		}
	}
	const qint64 at = snurra_clock_us();
	const bool same = now.source == m_said.source && now.any == m_said.any;
	const double due = double(m_said.position_us) + (m_said.playing ? double(at - m_said_at_us) * m_said.rate : 0);
	const bool moved = same && m_said.any && std::abs(double(now.position_us) - due) > 1e6;
	if (same && !moved && now.playing == m_said.playing && now.title == m_said.title && now.artist == m_said.artist && now.can_step == m_said.can_step
	    && std::abs(now.rate - m_said.rate) < 1e-4 && std::abs(now.duration_us - m_said.duration_us) < 100000)
		return;
	m_said = now;
	m_said_at_us = at;
	m_end->say(now, moved);
}

void now_playing::pause() {
	QList<QPointer<snurra_tile>> held;
	for (snurra_tile *tile : tiles())
		if (tile->playing()) held << tile;
	if (held.isEmpty()) return;
	m_held = held;
	/* In a window, one asked is its group asked: each in turn, as long as
	 * it still plays. */
	for (const QPointer<snurra_tile> &tile : held)
		if (tile && tile->playing()) tile->request_playing(false);
}

void now_playing::play() {
	const QList<snurra_tile *> all = tiles();
	for (snurra_tile *tile : all)
		if (tile->playing()) return;
	bool any = false;
	for (const QPointer<snurra_tile> &tile : m_held) {
		if (!tile || !all.contains(tile.data())) continue;
		any = true;
		if (!tile->playing()) tile->request_playing(true);
	}
	m_held.clear();
	if (any) return;
	if (snurra_tile *tile = heard()) tile->request_playing(true);
}

void now_playing::toggle() {
	for (snurra_tile *tile : tiles())
		if (tile->playing()) return pause();
	play();
}

void now_playing::step(int direction) {
	if (m_step && !tiles().isEmpty()) m_step(direction);
}

void now_playing::seek_by(qint64 delta_us) {
	snurra_tile *tile = heard();
	if (tile && !tile->live()) tile->seek_by(delta_us);
}

void now_playing::seek_to(qint64 position_us) {
	const now_playing_facts now = facts();
	if (now.any && position_us >= 0 && (now.duration_us <= 0 || position_us <= now.duration_us)) seek_by(position_us - now.position_us);
}

void now_playing::raise() {
	if (!m_view) return;
	QWidget *window = m_view->window();
	window->setWindowState(window->windowState() & ~Qt::WindowMinimized);
	window->raise();
	window->activateWindow();
}
