#include "estate_node.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QPointer>
#include <QProcess>
#include <QRegularExpression>
#include <QTimer>

#include <csignal>
#include <memory>
#include <thread>
#ifdef Q_OS_LINUX   /* Android as well */
#include <sys/prctl.h>
#endif

extern "C" {
#include "chain/service.h"
#include "local/rpc.h"
#include "local/rpc_err.h"
}

/* Never a code, a key or an address: what is said here goes to the phone's
 * log, which other programs of a debugging computer read. */
Q_LOGGING_CATEGORY(estate_node_log, "snurra.estate.node", QtInfoMsg)

namespace {
constexpr int UP_POLL_MS = 250;
constexpr int JOIN_POLL_MS = 1000;
/* As long as the node goes on asking: its host's person may be asked
 * first, and is given a quarter of an hour (fuzznet's sec 896). */
constexpr int JOIN_LOOKS = 15 * 60;
constexpr int IDLE_LOOKS = 3;
constexpr int FOUND_AFTER_MS = 1500;
constexpr int AGAIN_FIRST_MS = 2000;
constexpr int AGAIN_MOST_MS = 60000;
constexpr int STOP_MS = 5000;
/* To be taken out of the estate by another host: looked at so often, given
 * up on where none is reached in so long, or where the one asked has not
 * done it in so long (it may wait for others in charge). */
constexpr int OUT_POLL_MS = 400;
constexpr int OUT_REACH_MS = 30000;
constexpr int OUT_MOST_MS = 90000;
/* What a node says as it goes, kept for one line in the log. */
constexpr int LAST_WORDS = 2048;

using caller = std::unique_ptr<fzn_rpc_t>;

caller call_to(const QByteArray &socket) {
	caller call = std::make_unique<fzn_rpc_t>();   /* kilobytes: not on a thread's stack */
	fzn_rpc_init(call.get());
	if (fzn_rpc_set_node_socket(call.get(), socket.constData()) != 0) {
		qCWarning(estate_node_log, "the node's socket cannot be named: a path of %d bytes", int(socket.size()));
		return nullptr;
	}
	return call;
}

bool ask(fzn_rpc_t *call, const char *verb, const QByteArray &words, QByteArray *answer = nullptr) {
	const char *rest = nullptr;
	size_t len = 0;
	if (fzn_rpc_node(call, verb, words.constData(), size_t(words.size()), &rest, &len) != FZN_RPC_OK) return false;
	if (answer) *answer = QByteArray(rest, qsizetype(len)).trimmed();
	return true;
}

/* The last line a node said, for the log: a code, and what could be a key
 * or a part of one, taken out of it. */
QByteArray last_line(const QByteArray &said) {
	static const QRegularExpression SECRET(QStringLiteral("FZI1:\\S*|[0-9A-Fa-f]{8,}"));
	return QString::fromUtf8(said.mid(said.lastIndexOf('\n') + 1)).replace(SECRET, QStringLiteral("...")).toUtf8();
}
}   // namespace

snurra_estate_node::snurra_estate_node(const setup_t &setup, QObject *parent)
    : QObject(parent), m_setup(setup), m_wait_ms(AGAIN_FIRST_MS) {
	/* As much as fuzznet keeps of a host's name, whole letters. */
	while (m_setup.name.toUtf8().size() > FZN_RPC_HOST_NAME_MAX) m_setup.name.chop(1);
	m_again = new QTimer(this);
	m_again->setSingleShot(true);
	connect(m_again, &QTimer::timeout, this, &snurra_estate_node::settle);
	m_poll = new QTimer(this);
	connect(m_poll, &QTimer::timeout, this, [this] {
		if (m_state == starting) ask_whether_up();
		else if (m_out != not_asked) ask_to_be_out();
		else if (m_looks > 0) ask_whether_joined();
		else m_poll->stop();
	});
}

snurra_estate_node::~snurra_estate_node() {
	if (!m_process) return;
	m_process->disconnect(this);
	m_process->terminate();
	if (!m_process->waitForFinished(2000)) {
		qCWarning(estate_node_log, "the node did not stop in two seconds and is ended");
		m_process->kill();
		m_process->waitForFinished(1000);
	}
}

QString snurra_estate_node::socket_in(const QString &folder) {
	return folder + QStringLiteral("/node.sock");
}

QByteArray snurra_estate_node::socket() const {
	return QFile::encodeName(socket_in(m_setup.folder));
}

qint64 snurra_estate_node::process() const {
	return m_process ? m_process->processId() : 0;
}

void snurra_estate_node::set_state(state_t state) {
	if (m_state == state) return;
	m_state = state;
	emit changed();
}

void snurra_estate_node::apart(std::function<std::function<void()>()> work) {
	m_asking = true;
	std::thread([to = QPointer<snurra_estate_node>(this), run = m_run, work = std::move(work)] {
		std::function<void()> then = work();
		QCoreApplication *app = QCoreApplication::instance();
		if (!app) return;
		QMetaObject::invokeMethod(app, [to, run, then = std::move(then)] {
			if (!to) return;
			to->m_asking = false;
			if (run == to->m_run && then) then();
		});
	}).detach();
}

void snurra_estate_node::set_wanted(bool wanted) {
	if (m_wanted == wanted) return;
	qCInfo(estate_node_log, "the estate is %s", wanted ? "wanted: a node of this app's own is started" : "not wanted: its node is stopped");
	m_wanted = wanted;
	m_wait_ms = AGAIN_FIRST_MS;
	settle();
}

void snurra_estate_node::set_held(bool held) {
	if (m_held == held) return;
	if (m_wanted) qCInfo(estate_node_log, "%s", held ? "at rest: the node is stopped until the app is used" : "in use again: the node is started");
	m_held = held;
	settle();
}

void snurra_estate_node::settle() {
	const bool should = m_wanted && !m_held && (!m_leaving || m_out != not_asked);
	if (should && !m_process) start();
	else if (!should) stop();
	/* Stopping, and wanted again: started once the last has gone (went),
	 * which has the store and the port until then. */
}

void snurra_estate_node::start() {
	m_again->stop();
	/* For this user alone, before a key is in it. */
	const QString store = m_setup.folder + QStringLiteral("/fuzznet");
	constexpr QFileDevice::Permissions MINE = QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner;
	if (!QDir().mkpath(store) || !QFile::setPermissions(m_setup.folder, MINE) || !QFile::setPermissions(store, MINE)) {
		qCWarning(estate_node_log, "no node: its folder %s cannot be made for this user alone", qPrintable(m_setup.folder));
		return set_state(ended);
	}
	++m_run;
	m_asking = false;
	m_stopping = false;
	m_process = new QProcess(this);
#ifdef Q_OS_LINUX
	/* Gone with the player, however that ends. */
	m_process->setChildProcessModifier([] { ::prctl(PR_SET_PDEATHSIG, SIGTERM); });
#endif
	m_process->setProcessChannelMode(QProcess::MergedChannels);
	connect(m_process, &QProcess::readyRead, this, [process = m_process] {
		/* Read, so that it never waits on a full pipe; the end kept. */
		process->setProperty("said", (process->property("said").toByteArray() + process->readAll()).right(LAST_WORDS));
	});
	connect(m_process, &QProcess::finished, this, [this](int code) { went(code); });
	connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
		if (error == QProcess::FailedToStart) went(-1);
	});
	/* On fuzznet's span of ports, the first that is free: another app's
	 * node on this phone may have the usual one. */
	const QStringList words{ QStringLiteral("--socket=") + socket_in(m_setup.folder), QStringLiteral("--fuzznet-dir=") + store,
		                 QStringLiteral("--no-log-file"), QStringLiteral("--log-level=warning"), QStringLiteral("--udp-port=span"),
		                 QStringLiteral("--fuzznet-service=%1").arg(FZN_SERVICE_NODE),
		                 QStringLiteral("--fuzznet-product=%1").arg(FZN_PRODUCT_HOST) };
	set_state(starting);
	m_process->start(m_setup.program, words, QIODevice::ReadOnly);
	m_poll->start(UP_POLL_MS);
}

void snurra_estate_node::stop() {
	m_again->stop();
	m_poll->stop();
	/* Left for another app while it asked: said, or the page waits on. */
	if (std::exchange(m_looks, 0) > 0) emit joined(false, tr("It stopped before it had joined. Make a new code and try again."));
	if (!m_process) return set_state(off);
	if (m_stopping) return;
	m_stopping = true;
	m_process->terminate();
	QTimer::singleShot(STOP_MS, m_process, [process = m_process] {
		if (process->state() == QProcess::NotRunning) return;
		qCWarning(estate_node_log, "the node did not stop in %d ms and is ended", STOP_MS);
		process->kill();
	});
	set_state(off);
}

void snurra_estate_node::went(int code) {
	if (!m_process) return;
	const QByteArray said = m_process->property("said").toByteArray().trimmed();
	const bool asked = std::exchange(m_stopping, false);
	const QString why = m_process->error() == QProcess::FailedToStart ? m_process->errorString() : QString();
	m_process->deleteLater();
	m_process = nullptr;
	m_poll->stop();
	++m_run;
	if (asked) {
		qCInfo(estate_node_log, "the node has stopped");
		if (m_leaving) erase();
		return settle();
	}
	if (m_leaving) return out(m_told);   /* taken out, it stops by itself */
	/* Its last line, which is why: a port, a folder, a setting it would
	 * not take. */
	qCWarning(estate_node_log, "the node ended by itself with %d%s%s, saying \"%s\": started again in %d s", code, why.isEmpty() ? "" : ", ",
	          qPrintable(why), last_line(said).constData(), m_wait_ms / 1000);
	const bool was_joining = std::exchange(m_looks, 0) > 0;
	m_again->start(m_wait_ms);
	m_wait_ms = std::min(2 * m_wait_ms, AGAIN_MOST_MS);
	set_state(ended);
	if (was_joining) emit joined(false, tr("It stopped before it had joined. Make a new code and try again."));
}

void snurra_estate_node::leave() {
	if (m_leaving) return;
	m_leaving = true;
	m_told = false;
	if (m_state == up && !m_hosts.isEmpty() && !joining()) {
		qCInfo(estate_node_log, "leaving the estate: another of its hosts is asked to take this one out");
		m_out = to_ask;
		m_out_since.start();
		m_poll->start(OUT_POLL_MS);
		return;
	}
	out(false);
}

/* A step of it at a time; what fuzznet's node says comes back in words for
 * the log alone, as they are its own. */
void snurra_estate_node::ask_to_be_out() {
	if (m_out_since.elapsed() > (m_out == asked_out ? OUT_MOST_MS : OUT_REACH_MS)) {
		qCInfo(estate_node_log, "no other host has taken this one out in %lld s", (long long)(m_out_since.elapsed() / 1000));
		return out(false);
	}
	if (m_asking) return;
	apart([this, socket = socket(), at = m_out]() -> std::function<void()> {
		const caller call = call_to(socket);
		if (!call) return {};
		if (at == to_ask) {
			if (fzn_rpc_apart_ask(call.get(), nullptr) == FZN_RPC_OK) return [this] { m_out = asked_all; };
			const QByteArray why = call->error;
			return [this, why] {
				qCInfo(estate_node_log, "the node cannot ask to be taken out: %s", why.constData());
				out(false);
			};
		}
		auto stands = std::make_unique<fzn_rpc_apart_t>();
		if (fzn_rpc_apart(call.get(), stands.get()) != FZN_RPC_OK) return {};
		const int state = stands->state;
		if (state == FZN_RPC_APART_OUT) return [this] { out(true); };
		/* What only this one has goes with it: it was told so before, and
		 * the music on the phone is none of the node's. */
		if (at == asked_all && (state == FZN_RPC_APART_ALL || state == FZN_RPC_APART_LACKING)) {
			const bool did = fzn_rpc_apart_out(call.get(), state == FZN_RPC_APART_LACKING) == FZN_RPC_OK;
			return [this, did, lacks = qulonglong(stands->lacking)] {
				qCInfo(estate_node_log, "another host is reached, and lacks %llu things this one holds", lacks);
				if (!did) return out(false);
				m_out = asked_out;
				m_out_since.restart();
			};
		}
		if (state == FZN_RPC_APART_ASKING) return {};
		return [this, why = QByteArray(stands->why)] {
			qCInfo(estate_node_log, "this host was not taken out: %s", why.constData());
			out(false);
		};
	});
}

/* The asking is over, and the rest is done here. */
void snurra_estate_node::out(bool told) {
	qCInfo(estate_node_log, "leaving the estate, %s: the node is stopped and what it kept is erased", told ? "taken out at the others" : "the others not told");
	m_out = not_asked;
	m_told = told;
	settle();
	/* Not running already: nothing to wait for. */
	if (!m_process) {
		erase();
		settle();
	}
}

/* Its store alone, by the name start() makes it under; the node is not
 * running, so nothing is written there meanwhile. */
void snurra_estate_node::erase() {
	m_leaving = false;
	m_out = not_asked;
	const QString store = m_setup.folder + QStringLiteral("/fuzznet");
	const bool did = !m_setup.folder.isEmpty() && QDir::isAbsolutePath(store) && (!QFileInfo::exists(store) || QDir(store).removeRecursively());
	if (did) qCInfo(estate_node_log, "left the estate: its keys and all it kept are erased");
	else qCWarning(estate_node_log, "not all the node kept in %s could be erased", qPrintable(store));
	m_hosts.clear();
	emit left(did, m_told, did ? QString() : tr("Not all of it could be erased. Try again."));
	emit changed();
}

void snurra_estate_node::ask_whether_up() {
	if (m_asking) return;
	apart([this, socket = socket()]() -> std::function<void()> {
		const caller call = call_to(socket);
		if (!call || !ask(call.get(), "get", QByteArrayLiteral("identity"))) return {};
		return [this] {
			if (m_state != starting) return;
			qCInfo(estate_node_log, "the node is up, process %lld", (long long)process());
			m_poll->stop();
			m_wait_ms = AGAIN_FIRST_MS;
			set_state(up);
			ask_about_itself();
		};
	});
}

void snurra_estate_node::refresh() {
	if (m_state == up) ask_about_itself();
}

/* Named where it has no name, the one a person gave it elsewhere left; and
 * the other hosts asked for. */
void snurra_estate_node::ask_about_itself() {
	apart([this, socket = socket(), name = m_setup.name.toUtf8()]() -> std::function<void()> {
		const caller call = call_to(socket);
		if (!call) return {};
		QByteArray named;
		const QByteArray cell = QByteArrayLiteral("setting host host/name");
		if (!name.isEmpty() && ask(call.get(), "get", cell, &named) && named == "absent" && !ask(call.get(), "set", cell + ' ' + name))
			qCWarning(estate_node_log, "the node did not take its name: %s", call->error);
		auto listed = std::make_unique<fzn_rpc_sibling_list_resp_t>();
		if (fzn_rpc_sibling_list(call.get(), listed.get()) != FZN_RPC_OK) {
			qCWarning(estate_node_log, "the node did not say which other hosts there are: %s", call->error);
			return {};
		}
		QStringList hosts;
		/* One taken out is listed still, and is none of them. */
		for (size_t i = 0; i < listed->count; ++i)
			if (!listed->entries[i].out && !listed->entries[i].unlinked) hosts << QString::fromUtf8(listed->entries[i].name, qsizetype(listed->entries[i].name_len));
		return [this, hosts] {
			if (hosts == m_hosts) return;
			qCInfo(estate_node_log, "%d other hosts", int(hosts.size()));
			m_hosts = hosts;
			emit changed();
		};
	});
}

bool snurra_estate_node::join(const QString &code) {
	/* As pasted: a line's end or a break in the middle is no part of it. */
	QByteArray text;
	for (const QChar one : code)
		if (!one.isSpace()) text.append(one.toLatin1());
	if (m_state != up || m_looks > 0 || !text.startsWith("FZI1:")) {
		qCInfo(estate_node_log, "not asked to join: %s", m_state != up ? "the node is not up" : m_looks > 0 ? "it is joining already" : "that is no code");
		return false;
	}
	m_looks = JOIN_LOOKS;
	apart([this, socket = socket(), text]() -> std::function<void()> {
		const caller call = call_to(socket);
		QByteArray before(32, '\0');
		const bool begun = call && fzn_rpc_device_join_begin(call.get(), text.constData(), size_t(text.size()), reinterpret_cast<uint8_t *>(before.data())) == FZN_RPC_OK;
		const QString why = call ? QString::fromUtf8(call->error) : QString();
		return [this, begun, why, before] {
			if (m_looks == 0) return;
			if (!begun) {
				qCWarning(estate_node_log, "the node would not join by that code: %s", qPrintable(why));
				m_looks = 0;
				emit joined(false, tr("That code was not taken. Copy it again, whole, from your other host."));
				return;
			}
			qCInfo(estate_node_log, "asking a code's host to be let in");
			m_before = before;
			m_idle = 0;
			m_poll->start(JOIN_POLL_MS);
		};
	});
	return true;
}

void snurra_estate_node::ask_whether_joined() {
	if (m_asking) return;
	if (--m_looks == 0) {
		qCWarning(estate_node_log, "the code's host did not answer in %d minutes", JOIN_LOOKS / 60);
		m_poll->stop();
		emit joined(false, tr("The code's host did not answer. Make a new code there and try again."));
		return;
	}
	apart([this, socket = socket(), before = m_before]() -> std::function<void()> {
		const caller call = call_to(socket);
		int did = 0;
		if (!call || fzn_rpc_device_joined(call.get(), reinterpret_cast<const uint8_t *>(before.constData()), &did) != FZN_RPC_OK) return {};
		if (!did) {
			/* Asking no more and in no other estate: refused, the code too
			 * old or used, or the host not reached. Three looks in a row,
			 * as it is idle for a moment while it starts again joined. */
			QByteArray doing;
			const bool idle = ask(call.get(), "get", QByteArrayLiteral("join"), &doing) && doing == "idle";
			return [this, idle] {
				if (m_looks == 0) return;
				m_idle = idle ? m_idle + 1 : 0;
				if (m_idle < IDLE_LOOKS) return;
				qCWarning(estate_node_log, "the code's host did not let this one in");
				m_looks = 0;
				m_poll->stop();
				emit joined(false, tr("The code's host did not let this one in. Make a new code there and try again."));
			};
		}
		return [this] {
			if (m_looks == 0) return;
			qCInfo(estate_node_log, "joined the estate");
			m_looks = 0;
			m_poll->stop();
			emit joined(true, QString());
			/* What it was named went with the estate it left. */
			ask_about_itself();
		};
	});
}

void snurra_estate_node::look() {
	if (m_state != up) return;
	apart([this, socket = socket()]() -> std::function<void()> {
		const caller call = call_to(socket);
		const bool asked = call && fzn_rpc_device_look(call.get()) == FZN_RPC_OK;
		const QString why = call ? QString::fromUtf8(call->error) : QString();
		return [this, asked, why, socket] {
			if (!asked) {
				qCWarning(estate_node_log, "the network could not be asked for hosts: %s", qPrintable(why));
				emit found({}, why);
				return;
			}
			QTimer::singleShot(FOUND_AFTER_MS, this, [this, socket] {
				apart([this, socket]() -> std::function<void()> {
					constexpr size_t MOST = 16;
					std::vector<fzn_rpc_offer_t> offers(MOST);
					size_t count = 0;
					const caller call = call_to(socket);
					const bool told = call && fzn_rpc_device_found(call.get(), offers.data(), MOST, &count) == FZN_RPC_OK;
					const QString why = told || !call ? QString() : QString::fromUtf8(call->error);
					std::vector<found_t> hosts;
					for (size_t i = 0; told && i < std::min(count, MOST); ++i)
						hosts.push_back({ QString::fromUtf8(offers[i].name), QString::fromLatin1(offers[i].fingerprint), QString::fromLatin1(offers[i].code) });
					return [this, hosts, why] {
						qCInfo(estate_node_log, "%d hosts on this network let devices find them", int(hosts.size()));
						emit found(hosts, why);
					};
				});
			});
		};
	});
}
