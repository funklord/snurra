#ifndef SNURRA_ESTATE_NODE_H
#define SNURRA_ESTATE_NODE_H

#include <QByteArray>
#include <QElapsedTimer>
#include <QObject>
#include <QString>
#include <QStringList>

#include <functional>
#include <vector>

class QProcess;
class QTimer;

/*
 * A fuzznet node of snurra's own, for a phone (project.md
 * #estate-on-a-phone): Android keeps apps from each other's sockets and
 * files, so the player cannot be a client of another app's node as it is
 * of the machine's on a desktop. This starts fuzznet's daemon, packaged
 * beside the player, as a program of its own; sees it up, starts it again
 * where it ends, stops it; names it; and has it join the estate by a code
 * from another of the person's hosts.
 *
 * Off until asked for (set_wanted), and stopped while held (set_held): a
 * phone at rest behind another app runs none. The node is asked on a
 * thread of its own, never the window's.
 *
 * What it keeps, its keys among it, is in `folder`, made for this user
 * alone. Neither a code nor a key is ever logged.
 */
class snurra_estate_node : public QObject {
	Q_OBJECT
public:
	struct setup_t {
		QString program;   /* fuzznetd */
		QString folder;    /* its store and its socket */
		QString name;      /* what the other hosts see it called */
	};
	enum state_t { off, starting, up, ended };
	/* A host on this network that lets devices find it. */
	struct found_t {
		QString name;
		QString key;       /* 16 hex digits, to compare with the host's */
		QString code;
	};

	explicit snurra_estate_node(const setup_t &setup, QObject *parent = nullptr);
	~snurra_estate_node() override;

	/* Where a node in `folder` answers. */
	static QString socket_in(const QString &folder);

	void set_wanted(bool wanted);
	bool wanted() const { return m_wanted; }
	void set_held(bool held);
	state_t state() const { return m_state; }
	/* The process, 0 for none; for the tests. */
	qint64 process() const;
	/* The person's other hosts, as the node last named them; empty until
	 * it has joined. */
	QStringList hosts() const { return m_hosts; }
	QString name() const { return m_setup.name; }
	/* The other hosts asked for again. */
	void refresh();

	/* Joins the estate of the host `code` is from. False, with joined()
	 * told nothing, where it is no code or the node is not up. */
	bool join(const QString &code);
	bool joining() const { return m_looks > 0; }
	/* Leaves it: another of the hosts is asked to take this one out, for
	 * as long as half a minute where none is reached; then the node is
	 * stopped, all it kept erased, its keys too, and one begun anew that is
	 * in no estate. left() says so, `told` where the others know: else they
	 * name the old one until it is unlinked there. */
	void leave();
	bool leaving() const { return m_leaving; }
	/* Asks the network for hosts that let devices find them; `found` is
	 * told a second and a half later. */
	void look();

signals:
	/* The state, or the other hosts. */
	void changed();
	/* A join's end: `why` empty where it did, else in words. */
	void joined(bool did, const QString &why);
	/* A leaving's end, as joined(). */
	void left(bool did, bool told, const QString &why);
	void found(const std::vector<snurra_estate_node::found_t> &hosts, const QString &why);

private:
	void settle();        /* started or stopped, as it should be */
	void start();
	void stop();
	void went(int code);
	void erase();
	void ask_whether_up();
	void ask_about_itself();
	void ask_whether_joined();
	void ask_to_be_out();
	void out(bool told);
	void set_state(state_t state);
	/* `work` on a thread, and what it returns on this one, if this is
	 * still here and still about the same process. */
	void apart(std::function<std::function<void()>()> work);
	QByteArray socket() const;

	setup_t m_setup;
	bool m_wanted = false;
	bool m_held = false;
	bool m_stopping = false;
	bool m_leaving = false;
	bool m_told = false;       /* the others, that this one has left */
	enum { not_asked, to_ask, asked_all, asked_out } m_out = not_asked;   /* how far the asking to be taken out is */
	QElapsedTimer m_out_since;
	bool m_asking = false;
	state_t m_state = off;
	QProcess *m_process = nullptr;
	int m_run = 0;             /* which start of it an answer is about */
	int m_wait_ms;             /* before the next start, after an end unasked */
	QTimer *m_again = nullptr;
	QTimer *m_poll = nullptr;  /* whether it is up, then whether it has joined */
	QStringList m_hosts;
	QByteArray m_before;       /* whom it served as before a join */
	int m_looks = 0;           /* looks left for a join's end */
	int m_idle = 0;            /* looks in a row that found it asking no more */
};

#endif
