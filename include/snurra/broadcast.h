#ifndef SNURRA_BROADCAST_H
#define SNURRA_BROADCAST_H

#include <QString>

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

class QNetworkAccessManager;
class QSettings;

/*
 * The main output as it is played, to an Icecast server and so to whoever
 * listens there (project.md #broadcast): an engine's (engine.h), fed by its
 * callback the very samples it sends out, as a recording is (recording.h).
 * They wait in a ring of ten seconds for a thread that encodes and sends
 * them, so a network that is slow is never heard in the room.
 *
 * A server that cannot be reached at the start, or will not have it, is
 * said and that is the end of it. One that was reached and lost is tried
 * again until it is stopped, sooner at first: a set is being played, and
 * nobody is at the settings. What is played meanwhile is not sent late.
 */
struct snurra_broadcast_to {
	QString host;
	int port = 8000;
	QString mount = QStringLiteral("/live");   /* with its slash */
	QString user = QStringLiteral("source");
	QString password;
	bool tls = false;
	QString format;       /* one of snurra_broadcast::formats(); empty, the first */
	int kbps = 192;
	QString name, genre;  /* the station's, as listeners' players show them */
	bool titles = true;   /* the tune heard most told as it changes */

	bool set() const { return !host.isEmpty() && !password.isEmpty(); }
	/* "host", "host:8000" or "host:8000/mount", with http:// or https://
	 * before it or not, as a station gives it. False, unchanged, where it
	 * is none of them. */
	bool set_address(const QString &typed);
	QString address() const;
	/* As kept in snurra's settings, which only the person can read: the
	 * keys that differ from the above, and no others. */
	static snurra_broadcast_to kept();
	void keep() const;
};

class snurra_broadcast {
public:
	enum state_t { OFF, CONNECTING, ON_AIR, LOST, FAILED };

	explicit snurra_broadcast(int rate);
	~snurra_broadcast();

	/* What this FFmpeg can make of those a listener's player takes, the
	 * most widely played first: "mp3", "opus", "aac", "flac". */
	static QStringList formats();

	void start(const snurra_broadcast_to &to);
	void stop();   /* at once: a server not answering is not waited for */

	/* ---- any thread ---- */
	state_t state() const { return m_state.load(std::memory_order_acquire); }
	/* Wanted: on air, or on its way there. */
	bool going() const {
		const state_t now = state();
		return now == CONNECTING || now == ON_AIR || now == LOST;
	}
	QString error() const;      /* of FAILED, and why LOST */
	int64_t frames() const { return m_sent.load(std::memory_order_relaxed); }   /* sent since the start */
	int64_t lost() const { return m_lost.load(std::memory_order_relaxed); }     /* to a network too slow */
	const snurra_broadcast_to &to() const { return m_to; }   /* the GUI thread's */

	/* What plays, told to the server where the format cannot carry it: MP3
	 * and AAC, through Icecast's own page for it. The GUI thread's. Nothing
	 * off the air, or where it is what was told last. */
	void tell_title(const QString &title);

	/* ---- the callback ---- */
	void put(const float *sound, int frames);

private:
	struct sender;
	void send_on(snurra_broadcast_to to);
	bool wait_ms(int ms);   /* false where it is to end */
	void say(state_t state, const QString &error = QString());
	static int interrupted(void *self);

	const int m_rate;
	snurra_broadcast_to m_to;
	std::vector<float> m_ring;   /* made at the first start, kept since the callback may hold it */
	const int64_t m_room;
	std::atomic<bool> m_open{ false };
	std::atomic<bool> m_end{ false };
	std::atomic<state_t> m_state{ OFF };
	std::atomic<int64_t> m_put{ 0 }, m_got{ 0 };
	std::atomic<int64_t> m_sent{ 0 }, m_lost{ 0 };
	std::atomic<int64_t> m_give_up_us{ 0 };   /* a call to the network past this is cut off */
	std::atomic<uint32_t> m_connected{ 0 };   /* times: a title is told again after each */
	std::thread m_sender;
	mutable std::mutex m_error_mutex;
	QString m_error;
	std::unique_ptr<QNetworkAccessManager> m_network;
	QString m_told;
	uint32_t m_told_at = 0;
};

#endif
