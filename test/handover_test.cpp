/*
 * Handovers between real snurra processes (project.md sec 3b), driven over
 * their sockets the way a peer would drive them: the taker is playing
 * before the giver stops, the position carries on without a jump, a
 * handover that fails costs the giver nothing -- and, from what each
 * process actually rendered, the two cross over in step and sum to one
 * stream throughout.
 */
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QLibrary>
#include <QLocalServer>
#include <QLocalSocket>
#include <QMimeData>
#include <QUrl>
#include <QMap>
#include <QFileInfo>
#include <QProcess>
#include <QScopeGuard>
#include <QImage>
#include <QGuiApplication>
#include <QScreen>
#include <QSettings>
#include <QStandardPaths>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>
#include <pthread.h>
#include <QTemporaryDir>
#include <QtTest>

#include <csignal>

#include "snurra/clock.h"
#include "snurra/deck.h"
#include "snurra/node.h"
#include "snurra/output.h"
#include "snurra/set_file.h"
#include "snurra/tile.h"
#include "snurra/source.h"
#include "snurra/wire.h"

class handover_test : public QObject {
	Q_OBJECT

private slots:
	void init();
	void cleanup();
	void only_the_first_opens_with_controls_and_plays();
	void a_merge_is_taken_before_it_is_let_go();
	void a_tile_pulled_out_plays_on_in_a_new_process();
	void a_taker_that_never_answers_leaves_the_giver_playing();
	void a_merge_crosses_over_in_step_without_a_gap();
	void a_tile_pulled_out_crosses_over_in_step_without_a_gap();
	void a_merge_between_two_alsa_outputs_is_heard_in_step();
	void alsa_keeps_three_of_a_dmixs_periods();
	void the_queue_deepens_when_late_and_comes_back();
	void no_thread_is_realtime_unless_asked();
	void a_tile_dragged_onto_another_window_joins_it();
	void a_window_let_go_over_the_end_of_a_player_joins_it();
	void a_tile_opens_at_the_pointer_clamped_to_the_screen();
	void a_display_that_goes_ends_a_film_and_a_scan_without_a_crash();
	void mplayers_keys_drive_the_tile();
	void mplayers_options_say_where_and_how_it_plays();
	void a_playlist_is_a_train_of_what_it_names();
	void shuffle_plays_the_files_in_another_order();
	void mplayers_everyday_options_are_taken();
	void standard_input_plays_as_mplayers_dash();
	void audiofile_gives_the_first_file_its_sound();
	void a_chapters_file_gives_the_first_file_its_tracklist();
	void a_tile_plays_a_player_and_the_wire_carries_it();
	void tiles_go_onto_decks_and_back_out_in_step();
	void a_window_opens_its_player_in_the_decks();
	void a_player_not_installed_has_its_icon();
	void a_socket_it_cannot_make_is_said();
	void a_dark_tde_desktop_gets_a_dark_player();
	void started_with_nothing_it_plays_nothing();
	void a_film_playing_keeps_the_screen_awake();
	void a_train_plays_its_tiles_in_sequence_crossed_at_equal_power();
	void a_stack_plays_its_lanes_at_once_from_one_time();
	void a_stack_finds_its_time_in_a_lane_that_is_a_train();

private:
	QString start_x_server();
	static QString xdotool(const QString &display, const QStringList &args);
	QProcess *start(const QStringList &args = {}, const QString &output = QStringLiteral("null"),
	                const QProcessEnvironment &extra = {}, QProcess::ProcessChannelMode said = QProcess::ForwardedErrorChannel);
	QString capture_dir() const { return m_dir->filePath(QStringLiteral("capture")); }
	void check_crossover(qint64 giver, qint64 taker, const snurra_wire::message &status);
	QString socket_of(QProcess *process) const;
	QProcess *start_process_for_options(const QString &time);
	QStringList sockets() const;
	bool wait_for_socket(const QString &path, int ms = 10000);
	snurra_wire::message ask(const QString &path, const snurra_wire::message &m, int ms = 3000);
	void tell(const QString &path, const snurra_wire::message &m);

	QTemporaryDir *m_dir = nullptr;
	QList<QProcess *> m_processes;
};

void handover_test::init() {
	m_dir = new QTemporaryDir;
	QVERIFY(m_dir->isValid());
}

void handover_test::cleanup() {
	/*
	 * Last started first, so a client goes before its server; and asked
	 * to stop before being made to: snurra closes its output on SIGTERM
	 * (a dmix's shared memory goes with it), and Xvfb removes its socket
	 * and lock -- both left behind by a SIGKILL.
	 */
	for (auto it = m_processes.rbegin(); it != m_processes.rend(); ++it) {
		QProcess *process = *it;
		if (process->state() != QProcess::NotRunning) {
			process->terminate();
			if (!process->waitForFinished(3000)) {
				process->kill();
				process->waitForFinished(3000);
			}
		}
		delete process;
	}
	m_processes.clear();
	/*
	 * A process that adopted a tile is no child of this test, so it is
	 * ended by the pid its socket is named for -- only sockets in this
	 * test's own directory, so nothing else of the user's is touched.
	 */
	for (const QString &path : sockets()) {
		const qint64 pid = QFileInfo(path).baseName().toLongLong();
		if (pid > 0) QProcess::execute(QStringLiteral("kill"), { QString::number(pid) });
	}
	delete m_dir;
	m_dir = nullptr;
}

QProcess *handover_test::start(const QStringList &args, const QString &output, const QProcessEnvironment &extra, QProcess::ProcessChannelMode said) {
	QProcess *process = new QProcess;
	QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
	env.insert(QStringLiteral("SNURRA_RUNTIME_DIR"), m_dir->path());
	env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
	/* No sound card is touched: null, or a capture the test reads. */
	env.insert(QStringLiteral("SNURRA_OUTPUT"), output);
	for (const QString &key : extra.keys()) env.insert(key, extra.value(key));
	process->setProcessEnvironment(env);
	process->setProcessChannelMode(said);
	/* $SNURRA_BIN runs these against another build of the player:
	 * `make check-mk`'s, from snurra.mk alone. */
	process->start(qEnvironmentVariable("SNURRA_BIN", QStringLiteral(SNURRA_BIN)), args);
	m_processes << process;
	return process;
}

QString handover_test::socket_of(QProcess *process) const {
	return m_dir->filePath(QStringLiteral("%1.sock").arg(process->processId()));
}

QStringList handover_test::sockets() const {
	QStringList found;
	const QDir dir(m_dir->path());
	for (const QString &name : dir.entryList({ QStringLiteral("*.sock") }, QDir::System | QDir::Files))
		found << dir.filePath(name);
	return found;
}

bool handover_test::wait_for_socket(const QString &path, int ms) {
	QElapsedTimer waited;
	waited.start();
	while (waited.elapsed() < ms) {
		QLocalSocket probe;
		probe.connectToServer(path);
		if (probe.waitForConnected(200)) return true;
		QTest::qWait(50);
	}
	return false;
}

snurra_wire::message handover_test::ask(const QString &path, const snurra_wire::message &m, int ms) {
	QLocalSocket socket;
	socket.connectToServer(path);
	if (!socket.waitForConnected(ms)) return {};
	socket.write(snurra_wire::encode(m));
	socket.flush();
	QByteArray buffer;
	QElapsedTimer waited;
	waited.start();
	while (waited.elapsed() < ms) {
		if (socket.waitForReadyRead(100)) buffer += socket.readAll();
		const QList<snurra_wire::message> got = snurra_wire::decode(buffer);
		if (!got.isEmpty()) return got.first();
	}
	return {};
}

void handover_test::tell(const QString &path, const snurra_wire::message &m) {
	QLocalSocket socket;
	socket.connectToServer(path);
	QVERIFY(socket.waitForConnected(3000));
	socket.write(snurra_wire::encode(m));
	QVERIFY(socket.waitForBytesWritten(3000));
	socket.disconnectFromServer();
}

/* Whether `process` has ended, waiting up to `ms`: waitForFinished() is
 * false for a process already finished -- noticed by an event loop the
 * test ran while it polled -- so a process gone before the wait read as
 * one that stayed (a_window_opens_its_player_in_the_decks, two runs in
 * eight, 2026-11-21; gdb found no such process). */
static bool ended(QProcess *process, int ms) {
	return process->state() == QProcess::NotRunning || process->waitForFinished(ms);
}

static snurra_wire::message status_request() {
	snurra_wire::message m;
	m.type = snurra_wire::STATUS;
	return m;
}

void handover_test::only_the_first_opens_with_controls_and_plays() {
	/*
	 * project.md sec 3c: the first snurra opens with its controls out and
	 * plays; one opened beside it is a waveform, paused, so a screen of
	 * tiles is not a screen of control panels. Pulled out, its controls
	 * show; pushed back in, a tile stops. A handover carries which.
	 */
	QProcess *a = start({ QStringLiteral("a.flac") });
	QVERIFY(a->waitForStarted() && wait_for_socket(socket_of(a)));
	QProcess *b = start({ QStringLiteral("b.flac") });
	QVERIFY(b->waitForStarted() && wait_for_socket(socket_of(b)));

	const snurra_tile_state first = ask(socket_of(a), status_request()).states.value(0);
	QVERIFY2(first.controls && first.playing, "the first did not open with controls, playing");
	const snurra_tile_state second = ask(socket_of(b), status_request()).states.value(0);
	QVERIFY2(!second.controls && !second.playing, "a second opened with controls or playing");

	snurra_wire::message pull;
	pull.type = snurra_wire::SHOW_CONTROLS;
	pull.index = 0;
	pull.time = 1;
	tell(socket_of(b), pull);
	QTRY_VERIFY_WITH_TIMEOUT(ask(socket_of(b), status_request()).states.value(0).controls, 3000);

	snurra_wire::message push = pull;
	push.time = 0;
	tell(socket_of(a), push);
	QTRY_VERIFY_WITH_TIMEOUT(!ask(socket_of(a), status_request()).states.value(0).controls, 3000);
	QVERIFY2(!ask(socket_of(a), status_request()).states.value(0).playing, "controls pushed in, still playing");

	/* Moved, each keeps its controls as they were. */
	snurra_wire::message merge;
	merge.type = snurra_wire::MERGE_INTO;
	merge.path = socket_of(a);
	tell(socket_of(b), merge);
	QVERIFY(ended(b, 5000));
	const QList<snurra_tile_state> both = ask(socket_of(a), status_request()).states;
	QCOMPARE(both.size(), 2);
	for (const snurra_tile_state &state : both)
		QCOMPARE(state.controls, state.source.endsWith(QLatin1String("b.flac")));
}

void handover_test::a_merge_is_taken_before_it_is_let_go() {
	/* The first plays; the second, a waveform, is where it goes. */
	QProcess *a = start({ QStringLiteral("a.flac") });
	QVERIFY(a->waitForStarted() && wait_for_socket(socket_of(a)));
	QProcess *b = start({ QStringLiteral("b.flac") });
	QVERIFY(b->waitForStarted() && wait_for_socket(socket_of(b)));
	QTest::qWait(400);

	const snurra_wire::message before = ask(socket_of(a), status_request());
	QCOMPARE(before.states.size(), 1);
	const snurra_tile_state given = before.states.first();
	QVERIFY(given.playing);

	snurra_wire::message merge;
	merge.type = snurra_wire::MERGE_INTO;
	merge.path = socket_of(b);
	tell(socket_of(a), merge);
	QVERIFY2(ended(a, 5000), "the giver did not go once its tile was taken");

	const snurra_wire::message after = ask(socket_of(b), status_request());
	QCOMPARE(after.states.size(), 2);
	QVERIFY2(after.started > 0 && after.stopped > 0, "no handover times recorded");
	QVERIFY2(after.started <= after.stopped,
	         qPrintable(QStringLiteral("the taker started %1 ms after the giver stopped")
	                            .arg(after.started - after.stopped)));

	/* The moved tile is a lane of its own below, and went on from where it
	 * was: no replay, no jump, within a scheduling slice either way. */
	snurra_tile_state moved;
	for (const snurra_tile_state &state : after.states)
		if (state.source.endsWith(QLatin1String("a.flac"))) moved = state;
	QVERIFY(moved.playing);
	QCOMPARE(moved.row, 1);
	QCOMPARE(moved.column, 0);
	const qint64 expected = given.position_now(moved.sampled_at_us);
	QVERIFY2(qAbs(moved.position_us - expected) <= 2000,
	         qPrintable(QStringLiteral("position %1 us, expected %2").arg(moved.position_us).arg(expected)));
}

void handover_test::a_tile_pulled_out_plays_on_in_a_new_process() {
	QProcess *group = start({ QStringLiteral("one.flac"), QStringLiteral("two.flac") });
	QVERIFY(group->waitForStarted());
	const QString group_socket = socket_of(group);
	QVERIFY(wait_for_socket(group_socket));
	QTest::qWait(300);
	QCOMPARE(ask(group_socket, status_request()).states.size(), 2);

	snurra_wire::message release;
	release.type = snurra_wire::RELEASE;
	release.index = 0;   /* the first, the one playing */
	release.frame = QRect(40, 40, 1, 1);
	tell(group_socket, release);

	/* A new socket appears: the process that took the tile. */
	QString adopted;
	QElapsedTimer waited;
	waited.start();
	while (adopted.isEmpty() && waited.elapsed() < 10000) {
		for (const QString &path : sockets()) {
			if (path == group_socket) continue;
			const snurra_wire::message status = ask(path, status_request(), 500);
			if (status.states.size() == 1) adopted = path;
		}
		QTest::qWait(100);
	}
	QVERIFY2(!adopted.isEmpty(), "no process took the released tile");
	QTRY_COMPARE_WITH_TIMEOUT(ask(group_socket, status_request()).states.size(), 1, 5000);

	const snurra_wire::message taken = ask(adopted, status_request());
	QCOMPARE(taken.states.first().source, QStringLiteral("one.flac"));
	QVERIFY(taken.states.first().playing);
	QVERIFY2(taken.started <= taken.stopped && taken.stopped > 0,
	         qPrintable(QStringLiteral("started %1, stopped %2").arg(taken.started).arg(taken.stopped)));
}

void handover_test::a_taker_that_never_answers_leaves_the_giver_playing() {
	/* A taker that takes the offer and says nothing. */
	QLocalServer silent;
	const QString silent_path = m_dir->filePath(QStringLiteral("silent.listen"));
	QVERIFY(silent.listen(silent_path));
	QByteArray heard;
	connect(&silent, &QLocalServer::newConnection, this, [&] {
		QLocalSocket *socket = silent.nextPendingConnection();
		connect(socket, &QLocalSocket::readyRead, this, [&heard, socket] { heard += socket->readAll(); });
	});

	QProcess *a = start({ QStringLiteral("a.flac") });
	QVERIFY(a->waitForStarted());
	QVERIFY(wait_for_socket(socket_of(a)));
	snurra_wire::message merge;
	merge.type = snurra_wire::MERGE_INTO;
	merge.path = silent_path;
	tell(socket_of(a), merge);

	QTRY_VERIFY_WITH_TIMEOUT(!heard.isEmpty(), 3000);
	QTest::qWait(2600);
	QByteArray copy = heard;
	QList<snurra_wire::type_t> types;
	for (const snurra_wire::message &m : snurra_wire::decode(copy)) types << m.type;
	QVERIFY2(types.contains(snurra_wire::OFFER), "no offer was made");
	QVERIFY2(types.contains(snurra_wire::ABORT), "the giver did not abort a handover nobody answered");
	QCOMPARE(a->state(), QProcess::Running);
	const snurra_wire::message status = ask(socket_of(a), status_request());
	QCOMPARE(status.states.size(), 1);
	QVERIFY(status.states.first().playing);
}

/* ---- what was heard ----------------------------------------------------- */

namespace {

/* A capture (output.h), frame by frame: when it was heard, and the ramp's
 * two channels -- the frame index over 2^24 times the gain, and the gain. */
struct capture_t {
	QList<double> us;
	QList<float> left;
	QList<float> right;

	double gain(int i) const { return i >= 0 && i < right.size() ? right.at(i) : 0.0; }
	double frame(int i) const { return double(left.at(i)) / right.at(i) * SNURRA_RAMP_SCALE; }

	/* The frame being heard at exactly `when`, to a fraction: the ramp is
	 * a straight line in time, so the nearest frame says where it is. */
	double frame_at(int i, double when) const { return frame(i) + (when - us.at(i)) * 48000 / 1e6; }

	/* The frame heard nearest `at`, or -1 outside the capture. */
	int at(double when) const {
		if (us.isEmpty() || when < us.first() - 11 || when > us.last() + 11) return -1;
		const double step = 1e6 / 48000;
		return qBound(0, int((when - us.first()) / step + 0.5), int(us.size()) - 1);
	}
};

capture_t read_capture(const QString &path) {
	capture_t capture;
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly)) return capture;
	const QByteArray bytes = file.readAll();
	qsizetype at = 0;
	while (at + 12 <= bytes.size()) {
		qint64 present = 0;
		qint32 frames = 0;
		memcpy(&present, bytes.constData() + at, 8);
		memcpy(&frames, bytes.constData() + at + 8, 4);
		at += 12;
		if (frames <= 0 || at + qsizetype(frames) * 8 > bytes.size()) break;
		const float *samples = reinterpret_cast<const float *>(bytes.constData() + at);
		for (int i = 0; i < frames; ++i) {
			capture.us << double(present) + i * 1e6 / 48000;
			capture.left << samples[2 * i];
			capture.right << samples[2 * i + 1];
		}
		at += qsizetype(frames) * 8;
	}
	return capture;
}

}

/*
 * From the two captures, around the crossfade the taker reports: at every
 * frame the taker heard, the two gains sum to one (nothing missing,
 * nothing doubled); where both sound, they play the same frame; each
 * plays its frames one after another, without a skip or a repeat; and the
 * fade really overlaps, rather than one side cutting off.
 */
void handover_test::check_crossover(qint64 giver_pid, qint64 taker_pid, const snurra_wire::message &status) {
	const QDir dir(capture_dir());
	const capture_t giver = read_capture(dir.filePath(QStringLiteral("%1.capture").arg(giver_pid)));
	const capture_t taker = read_capture(dir.filePath(QStringLiteral("%1.capture").arg(taker_pid)));
	QVERIFY2(!giver.us.isEmpty() && !taker.us.isEmpty(), "no capture to read");
	QVERIFY2(status.started > 0 && status.stopped > status.started, "no crossfade reported");

	const double from = double(status.started) - 200000;
	const double to = double(status.stopped) + 200000;
	/* The giver from before; the taker, which may be a process started
	 * for the handover, from before its fade -- silent until then. */
	QVERIFY2(giver.us.first() < from, "the giver's capture does not reach back before the crossfade");
	QVERIFY2(taker.us.first() < double(status.started) && taker.us.last() > to,
	         "the taker's capture does not cover the crossfade");

	int checked = 0;
	int both = 0;
	double worst_sum = 1;
	double worst_at = 0;
	double worst_apart = 0;
	/* A grid of times, each from the start rather than summed, compared
	 * by nearest frame: good for gains and for where each side is, not for
	 * whether frames follow one another -- two grids half a frame apart
	 * can round onto one frame twice. That is checked below, on each
	 * capture's own frames. */
	const qint64 steps = qint64((to - from) * 48000 / 1e6);
	for (qint64 step = 0; step <= steps; ++step) {
		const double when = from + double(step) * 1e6 / 48000;
		const int t = taker.at(when);
		const int g = giver.at(when);
		const double gain_taker = taker.gain(t);
		const double gain_giver = giver.gain(g);
		const double sum = gain_taker + gain_giver;
		if (qAbs(sum - 1) > qAbs(worst_sum - 1)) {
			worst_sum = sum;
			worst_at = when - double(status.started);
		}
		++checked;
		if (gain_taker > 0.01 && gain_giver > 0.01) {
			++both;
			worst_apart = qMax(worst_apart, qAbs(giver.frame_at(g, when) - taker.frame_at(t, when)));
		}
	}
	/* Each side's own run, over the whole of its capture's sounding part:
	 * every frame the one after the last, no skip and no repeat. */
	for (const capture_t *capture : { &giver, &taker }) {
		const char *side = capture == &giver ? "giver" : "taker";
		double previous = -1;
		for (int i = 0; i < capture->us.size(); ++i) {
			if (capture->gain(i) <= 0.001) continue;
			const double frame = capture->frame(i);
			if (previous >= 0)
				QVERIFY2(qAbs(frame - previous - 1) < 0.5,
				         qPrintable(QStringLiteral("the %1 went from frame %2 to %3 at %4 ms from the fade's start")
				                            .arg(QLatin1String(side))
				                            .arg(previous)
				                            .arg(frame)
				                            .arg((capture->us.at(i) - double(status.started)) / 1000, 0, 'f', 2)));
			previous = frame;
		}
	}

	qInfo("crossover: %d frames checked, %d with both sounding, gains summed to %.4f at worst "
	      "(%.1f ms from the fade's start), %.2f frames apart at worst",
	      checked, both, worst_sum, worst_at / 1000, worst_apart);
	QVERIFY2(checked > 20000, "too little of the crossfade was checked");
	QVERIFY2(qAbs(worst_sum - 1) < 0.02,
	         qPrintable(QStringLiteral("the gains summed to %1: a gap or a doubling").arg(worst_sum)));
	QVERIFY2(both >= 48000 * (status.stopped - status.started) / 2000000,
	         qPrintable(QStringLiteral("only %1 frames with both sounding: no real overlap").arg(both)));
	/* A deck plays whole frames, so half a frame is the floor without
	 * resampling the taker; a little over it is the clock's microsecond.
	 * Measured over ten runs 2026-11-12: 0.48 at worst. */
	QVERIFY2(worst_apart <= 0.55, qPrintable(QStringLiteral("the two were %1 frames apart").arg(worst_apart)));
}

void handover_test::a_merge_crosses_over_in_step_without_a_gap() {
	const QString output = QStringLiteral("capture:") + capture_dir();
	QProcess *a = start({ QStringLiteral("snurra-test:ramp") }, output);
	QVERIFY(a->waitForStarted() && wait_for_socket(socket_of(a)));
	QProcess *b = start({ QStringLiteral("b.flac") }, output);
	QVERIFY(b->waitForStarted() && wait_for_socket(socket_of(b)));
	QTest::qWait(500);
	const qint64 giver = a->processId();

	snurra_wire::message merge;
	merge.type = snurra_wire::MERGE_INTO;
	merge.path = socket_of(b);
	tell(socket_of(a), merge);
	QVERIFY2(ended(a, 5000), "the giver did not go once its fade was heard");
	QTest::qWait(500);

	const snurra_wire::message status = ask(socket_of(b), status_request());
	QCOMPARE(status.states.size(), 2);
	check_crossover(giver, b->processId(), status);
}

void handover_test::a_tile_pulled_out_crosses_over_in_step_without_a_gap() {
	const QString output = QStringLiteral("capture:") + capture_dir();
	QProcess *group = start({ QStringLiteral("snurra-test:ramp"), QStringLiteral("two.flac") }, output);
	QVERIFY(group->waitForStarted());
	const QString group_socket = socket_of(group);
	QVERIFY(wait_for_socket(group_socket));
	QTest::qWait(500);

	snurra_wire::message release;
	release.type = snurra_wire::RELEASE;
	release.index = 0;
	release.frame = QRect(40, 40, 1, 1);
	tell(group_socket, release);

	QString adopted;
	snurra_wire::message status;
	QElapsedTimer waited;
	waited.start();
	while (adopted.isEmpty() && waited.elapsed() < 10000) {
		for (const QString &path : sockets()) {
			if (path == group_socket) continue;
			status = ask(path, status_request(), 500);
			if (status.states.size() == 1 && status.stopped > 0) adopted = path;
		}
		QTest::qWait(100);
	}
	QVERIFY2(!adopted.isEmpty(), "no process took the released tile");
	QTest::qWait(500);
	status = ask(adopted, status_request());
	check_crossover(group->processId(), QFileInfo(adopted).baseName().toLongLong(), status);
}

/*
 * The same merge between two real ALSA outputs, as the default setup has
 * them: two processes writing to one dmix, so the device's own clock and
 * its own idea of latency place every frame. snd-aloop carries what the
 * dmix plays to a capture, which arecord records. No clocks need lining
 * up, because the mix describes itself: from the ramp source, the right
 * channel is the two gains summed, and left over right the frame heard
 * -- in step, the same frame from both. So: the right channel stays at 1
 * from the first sound to the last (no gap, nothing doubled), and the
 * frame heard less the sample's own index is one constant throughout
 * (no skip, no repeat, and the taker where the giver was).
 *
 * Skipped where there is no loopback card, no arecord, or no subdevice
 * free -- the machine's own default may be using one.
 */
/* Shared memory in this test's key range (0x5e00....) with nothing
 * attached, by key and id, from /proc -- no parsing of a tool's output. */
static QStringList dmix_segments() {
	QStringList found;
	QFile file(QStringLiteral("/proc/sysvipc/shm"));
	if (!file.open(QIODevice::ReadOnly)) return found;
	const QList<QByteArray> lines = file.readAll().split('\n');
	for (qsizetype i = 1; i < lines.size(); ++i) {
		const QList<QByteArray> fields = lines.at(i).simplified().split(' ');
		if (fields.size() < 7) continue;
		const qint64 key = fields.at(0).toLongLong();
		const qint64 attached = fields.at(6).toLongLong();
		if ((key >> 16) == 0x5e00 && attached == 0) found << QStringLiteral("%1/%2").arg(key, 0, 16).arg(QString::fromLatin1(fields.at(1)));
	}
	return found;
}

/* A loopback subdevice nobody has open at either end, or -1. */
static int free_loopback_sub() {
	for (int k = 7; k >= 1; --k) {
		auto closed = [k](const char *side) {
			QFile status(QStringLiteral("/proc/asound/Loopback/%1/sub%2/status").arg(QLatin1String(side)).arg(k));
			return status.open(QIODevice::ReadOnly) && status.readAll().trimmed() == "closed";
		};
		if (closed("pcm0p") && closed("pcm1c") && closed("pcm1p") && closed("pcm0c")) return k;
	}
	return -1;
}

void handover_test::a_merge_between_two_alsa_outputs_is_heard_in_step() {
	if (!QFile::exists(QStringLiteral("/proc/asound/Loopback"))) QSKIP("no snd-aloop card");
	const QString arecord = QStandardPaths::findExecutable(QStringLiteral("arecord"));
	if (arecord.isEmpty()) QSKIP("no arecord");
	const int sub = free_loopback_sub();
	if (sub < 0) QSKIP("no loopback subdevice free");

	/* The system's configuration, and a shared device of this test's own. */
	const QString config = m_dir->filePath(QStringLiteral("asound.conf"));
	{
		QFile file(config);
		QVERIFY(file.open(QIODevice::WriteOnly));
		const int key = 0x5e000000 + int(QCoreApplication::applicationPid() & 0xffff);
		file.write(QStringLiteral("</usr/share/alsa/alsa.conf>\n"
		                          "pcm.snurra_test_mix {\n"
		                          "\ttype dmix\n\tipc_key %1\n\tipc_perm 0600\n"
		                          "\tslave { pcm \"hw:Loopback,0,%2\" format S32_LE rate 48000 channels 2 "
		                          "period_size 256 buffer_size 2048 }\n}\n"
		                          "pcm.snurra_test { type plug slave.pcm \"snurra_test_mix\" }\n")
		                   .arg(key)
		                   .arg(sub)
		                   .toUtf8());
	}
	const QStringList dmix_segments_before = dmix_segments();
	QProcessEnvironment extra;
	extra.insert(QStringLiteral("ALSA_CONFIG_PATH"), config);
	const QString output = QStringLiteral("alsa:snurra_test");

	QProcess *a = start({ QStringLiteral("snurra-test:wrapped-ramp") }, output, extra);
	QVERIFY(a->waitForStarted() && wait_for_socket(socket_of(a)));
	QProcess *b = start({ QStringLiteral("b.flac") }, output, extra);
	QVERIFY(b->waitForStarted() && wait_for_socket(socket_of(b)));
	const QString recorded = m_dir->filePath(QStringLiteral("loop.raw"));
	QProcess recorder;
	recorder.start(arecord, { QStringLiteral("-q"), QStringLiteral("-D"), QStringLiteral("plughw:Loopback,1,%1").arg(sub),
	                          QStringLiteral("-t"), QStringLiteral("raw"), QStringLiteral("-f"), QStringLiteral("S32_LE"),
	                          QStringLiteral("-c"), QStringLiteral("2"), QStringLiteral("-r"), QStringLiteral("48000"),
	                          QStringLiteral("-d"), QStringLiteral("6"), recorded });
	QVERIFY(recorder.waitForStarted());
	/* Begun once both players are up, and six seconds: begun before
	 * them, for four, the two started on a loaded machine (the ml350 at a
	 * load of 80 to 160, 2026-12-28, some 2.5 s each) merged after the
	 * recording had ended, and the wait for it, on a recorder already
	 * gone, failed for the merge. */
	QElapsedTimer recording;
	recording.start();
	QTest::qWait(200);

	QTest::qWait(1000);
	snurra_wire::message merge;
	merge.type = snurra_wire::MERGE_INTO;
	merge.path = socket_of(b);
	tell(socket_of(a), merge);
	QVERIFY2(ended(a, 5000), "the giver did not go once its fade was heard");
	const qint64 merged_ms = recording.elapsed();
	QVERIFY2(merged_ms < 5500, qPrintable(QStringLiteral("the giver went %1 ms into a 6 s recording: the merge not recorded whole").arg(merged_ms)));
	QVERIFY2(ended(&recorder, 10000), "arecord did not finish");
	QCOMPARE(recorder.exitCode(), 0);
	const snurra_wire::message status = ask(socket_of(b), status_request());
	QCOMPARE(status.states.size(), 2);
	b->terminate();
	QVERIFY2(ended(b, 3000), "the taker did not end on SIGTERM");

	/* $SNURRA_KEEP_RECORDING: a copy, to look at a run by hand. */
	if (qEnvironmentVariableIsSet("SNURRA_KEEP_RECORDING"))
		QFile::copy(recorded, qEnvironmentVariable("SNURRA_KEEP_RECORDING"));
	QFile file(recorded);
	QVERIFY(file.open(QIODevice::ReadOnly));
	/* In the dmix's own format: snd-aloop takes the format of whichever
	 * end opens first, and a dmix needs an integer one. The wrapped ramp
	 * plays at half scale, so read back at double. */
	const QByteArray bytes = file.readAll();
	const qsizetype frames = bytes.size() / 8;
	QList<float> samples(2 * frames);
	for (qsizetype i = 0; i < 2 * frames; ++i) {
		qint32 v = 0;
		memcpy(&v, bytes.constData() + 4 * i, 4);
		samples[i] = float(double(v) / 1073741824.0);
	}
	/* From the first sound to a little before the recording or the taker
	 * stopped -- what is checked is the stretch both ends of which sound. */
	qsizetype first = -1;
	qsizetype last = -1;
	for (qsizetype i = 0; i < frames; ++i) {
		if (samples[2 * i + 1] > 0.5f) {
			if (first < 0) first = i;
			last = i;
		}
	}
	QVERIFY2(first >= 0 && last - first > 48000, "too little sound recorded");
	first += 2400;   /* past the first period's start */
	last -= 2400;

	/*
	 * The frame heard less the sample's index, from the wrapped ramp:
	 * modulo 2^16, so each is taken as the nearest to the first, which
	 * holds while the two sides are within half of 2^16 frames.
	 */
	double reference = std::nan("");
	auto residual = [&](qsizetype i) {
		const double wrap = SNURRA_WRAPPED_RAMP_SCALE;
		double heard = double(samples[2 * i]) / samples[2 * i + 1] * wrap - double(i);
		heard = std::fmod(heard, wrap);
		if (std::isnan(reference)) reference = heard;
		heard -= std::round((heard - reference) / wrap) * wrap;
		return heard;
	};

	double worst_gain = 1;
	double lowest = 1e18;
	double highest = -1e18;
	qsizetype lowest_at = 0;
	qsizetype highest_at = 0;
	for (qsizetype i = first; i <= last; ++i) {
		const double gain = samples[2 * i + 1];
		if (qAbs(gain - 1) > qAbs(worst_gain - 1)) worst_gain = gain;
		if (gain < 0.5) continue;
		const double heard = residual(i);
		if (heard < lowest) {
			lowest = heard;
			lowest_at = i;
		}
		if (heard > highest) {
			highest = heard;
			highest_at = i;
		}
	}
	/* Its shape: within the giver alone (the first half second), within
	 * the taker alone (the last), and the step between them. */
	auto spread = [&](qsizetype from, qsizetype to, double &low, double &high) {
		low = 1e18;
		high = -1e18;
		for (qsizetype i = from; i <= to; ++i) {
			if (samples[2 * i + 1] < 0.5f) continue;
			const double heard = residual(i);
			low = qMin(low, heard);
			high = qMax(high, heard);
		}
	};
	double giver_low, giver_high, taker_low, taker_high;
	spread(first, first + 24000, giver_low, giver_high);
	spread(last - 24000, last, taker_low, taker_high);
	qInfo("alsa through the loopback (subdevice %d): %.2f s checked, gains summed to %.4f at worst, "
	      "the frame heard moved by %.2f frames (lowest at %.3f s, highest at %.3f s); giver alone %.2f, "
	      "taker alone %.2f, the step %+.2f",
	      sub, double(last - first) / 48000, worst_gain, highest - lowest, double(lowest_at - first) / 48000,
	      double(highest_at - first) / 48000, giver_high - giver_low, taker_high - taker_low,
	      (taker_low + taker_high) / 2 - (giver_low + giver_high) / 2);
	QVERIFY2(qAbs(worst_gain - 1) < 0.02,
	         qPrintable(QStringLiteral("the gains summed to %1: a gap or a doubling").arg(worst_gain)));
	/* A quarter frame. Measured 2026-11-12 over 24 runs, both builds,
	 * with the half-scale ramp and the median-filtered clock: 0.05 at
	 * worst, and the taker on the giver's very frame every time. */
	/*
	 * A cleanup is proved by counting what it left: a dmix frees its shared
	 * memory when its last client closes, and only then. Counted as what
	 * is new in this test's key range since it began, rather than by the
	 * key configured -- alsa-lib does not use that key as given (one run
	 * configured ...6640 and left ...6d40), and a check for the wrong key
	 * passed over a leak.
	 */
	const QStringList left_behind = dmix_segments();
	QVERIFY2(QFile::exists(QStringLiteral("/proc/sysvipc/shm")), "cannot list shared memory");
	QStringList new_ones;
	for (const QString &segment : left_behind)
		if (!dmix_segments_before.contains(segment)) new_ones << segment;
	QVERIFY2(new_ones.isEmpty(),
	         qPrintable(QStringLiteral("the dmix's shared memory was left behind: %1").arg(new_ones.join(QLatin1Char(' ')))));
	QVERIFY2(highest - lowest <= 0.25,
	         qPrintable(QStringLiteral("the frame heard moved by %1 frames across the handover").arg(highest - lowest)));
}

/*
 * Wayland's gesture (project.md sec 3b): a tile's title dragged onto
 * another snurra's window, as a drag and drop, joins it. Wayland itself is
 * not here, so the same drag and drop runs on X11 -- $SNURRA_DRAG=dnd -- in
 * a private Xvfb, driven by xdotool through XTEST: a real button pressed,
 * moved and let go, the way a hand does it. What is not shown is that a
 * compositor carries it the same way.
 */
void handover_test::a_tile_dragged_onto_another_window_joins_it() {
	const QString name = start_x_server();
	if (name.isEmpty()) QSKIP("no Xvfb, no xdotool, or no free display number");
	QProcessEnvironment x11;
	x11.insert(QStringLiteral("DISPLAY"), name);
	x11.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("xcb"));
	x11.insert(QStringLiteral("SNURRA_DRAG"), QStringLiteral("dnd"));
	auto run = [&](const QStringList &args) { return xdotool(name, args); };
	auto window_of = [&](QProcess *p) {
		return run({ QStringLiteral("search"), QStringLiteral("--sync"), QStringLiteral("--onlyvisible"),
		             QStringLiteral("--pid"), QString::number(p->processId()) })
		        .section(QLatin1Char('\n'), 0, 0);
	};

	QProcess *a = start({ QStringLiteral("a.flac") }, QStringLiteral("null"), x11);
	QVERIFY(a->waitForStarted() && wait_for_socket(socket_of(a)));
	QProcess *b = start({ QStringLiteral("b.flac") }, QStringLiteral("null"), x11);
	QVERIFY(b->waitForStarted() && wait_for_socket(socket_of(b)));
	/* Both open at the pointer; set apart. */
	run({ QStringLiteral("windowmove"), window_of(a), QStringLiteral("100"), QStringLiteral("100") });
	run({ QStringLiteral("windowmove"), window_of(b), QStringLiteral("720"), QStringLiteral("450") });
	QTest::qWait(300);

	snurra_wire::message where;
	where.type = snurra_wire::WHERE;
	const QRect from = ask(socket_of(a), where).frame;
	const QRect onto = ask(socket_of(b), where).frame;
	QVERIFY2(from.isValid() && onto.isValid() && !from.intersects(onto),
	         qPrintable(QStringLiteral("windows at %1,%2 and %3,%4").arg(from.x()).arg(from.y()).arg(onto.x()).arg(onto.y())));

	/* Pressed on A's title, moved in steps, let go near B's right edge. */
	{
		const QPoint grab = from.topLeft() + QPoint(24, 12);
		const QPoint drop(onto.right() - 8, onto.center().y());
		run({ QStringLiteral("mousemove"), QString::number(grab.x()), QString::number(grab.y()) });
		run({ QStringLiteral("mousedown"), QStringLiteral("1") });
		for (int step = 1; step <= 20; ++step) {
			const QPoint at = grab + (drop - grab) * step / 20;
			run({ QStringLiteral("mousemove"), QString::number(at.x()), QString::number(at.y()) });
			QTest::qWait(30);
		}
		QTest::qWait(1000);   /* the other told of the drag, and its answer back, on a busy machine too */
		run({ QStringLiteral("mouseup"), QStringLiteral("1") });
	}

	QVERIFY2(ended(a, 20000), "the dragged tile's process did not hand it over and go");
	const snurra_wire::message joined = ask(socket_of(b), status_request());
	QCOMPARE(joined.states.size(), 2);
	snurra_tile_state moved;
	for (const snurra_tile_state &state : joined.states)
		if (state.source.endsWith(QLatin1String("a.flac"))) moved = state;
	QVERIFY2(moved.source.endsWith(QLatin1String("a.flac")), "the dragged tile is not there");
	QCOMPARE(moved.row, 1);   /* a lane of its own, not next in a train (2026-12-12) */
	QCOMPARE(moved.column, 0);

	/* A drag along the screen, pressed at `grab` and let go at `drop`. */
	auto drag = [&](const QPoint &grab, const QPoint &drop) {
		run({ QStringLiteral("mousemove"), QString::number(grab.x()), QString::number(grab.y()) });
		run({ QStringLiteral("mousedown"), QStringLiteral("1") });
		for (int step = 1; step <= 20; ++step) {
			const QPoint at = grab + (drop - grab) * step / 20;
			run({ QStringLiteral("mousemove"), QString::number(at.x()), QString::number(at.y()) });
			QTest::qWait(30);
		}
		QTest::qWait(1000);
		run({ QStringLiteral("mouseup"), QStringLiteral("1") });
	};

	/* Dropped on nothing, a tile of a group is pulled out into a process
	 * of its own -- dragged by its waveform (the window's bar moves the
	 * window), with no window to land in. */
	QTest::qWait(300);
	const QRect group = ask(socket_of(b), where).frame;
	/* The second lane's, a.flac's, under b.flac's. */
	const QPoint second_waveform(group.x() + group.width() / 2 + 24, group.y() + 130);
	/* Let go over itself, inside its own window: it stays where it was,
	 * not torn out into a window of its own. */
	{
		const int before = int(sockets().size());
		drag(second_waveform, second_waveform + QPoint(60, 0));
		QTest::qWait(1500);
		QCOMPARE(ask(socket_of(b), status_request()).states.size(), 2);
		QCOMPARE(int(sockets().size()), before);
	}
	drag(second_waveform, QPoint(100, 650));
	QString pulled;
	QElapsedTimer waited;
	waited.start();
	while (pulled.isEmpty() && waited.elapsed() < 10000) {
		for (const QString &path : sockets())
			if (path != socket_of(b) && ask(path, status_request(), 500).states.size() == 1) pulled = path;
		QTest::qWait(100);
	}
	QVERIFY2(!pulled.isEmpty(), "a tile dropped on nothing was not pulled out");
	QTRY_COMPARE_WITH_TIMEOUT(ask(socket_of(b), status_request()).states.size(), 1, 5000);
	QVERIFY(ask(pulled, status_request()).states.value(0).source.endsWith(QLatin1String("a.flac")));

	/* And dropped by the bottom edge, it becomes a lane below. */
	QTest::qWait(300);
	const QRect lone = ask(pulled, where).frame;
	const QRect target = ask(socket_of(b), where).frame;
	QVERIFY2(lone.isValid() && !lone.intersects(target),
	         qPrintable(QStringLiteral("the pulled-out window, %1 x %2 at %3,%4, lies over the group, %5 x %6 at %7,%8")
	                            .arg(lone.width()).arg(lone.height()).arg(lone.x()).arg(lone.y()).arg(target.width()).arg(target.height()).arg(target.x()).arg(target.y())));
	drag(lone.topLeft() + QPoint(24, 12), QPoint(target.center().x(), target.bottom() - 6));
	QTRY_COMPARE_WITH_TIMEOUT(ask(socket_of(b), status_request()).states.size(), 2, 8000);
	snurra_tile_state below;
	for (const snurra_tile_state &state : ask(socket_of(b), status_request()).states)
		if (state.source.endsWith(QLatin1String("a.flac"))) below = state;
	QCOMPARE(below.row, 1);
	QCOMPARE(below.column, 0);
}

/*
 * X11's own gesture (sec 3b, 3d): a lone window dragged by its bar and
 * let go with the pointer over the end of another player -- the holder,
 * 2026-12-12: "dragged ... onto the end of the player", which mostly did
 * not join, the window's left edge far from the player's right one,
 * where only 24 px of edge counted. Now the pointer over the player is
 * enough: it joins its train. In a private Xvfb, by xdotool's XTEST.
 */
void handover_test::a_window_let_go_over_the_end_of_a_player_joins_it() {
	const QString name = start_x_server();
	if (name.isEmpty()) QSKIP("no Xvfb, no xdotool, or no free display number");
	QProcessEnvironment x11;
	x11.insert(QStringLiteral("DISPLAY"), name);
	x11.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("xcb"));
	auto run = [&](const QStringList &args) { return xdotool(name, args); };
	auto window_of = [&](QProcess *p) {
		return run({ QStringLiteral("search"), QStringLiteral("--sync"), QStringLiteral("--onlyvisible"),
		             QStringLiteral("--pid"), QString::number(p->processId()) })
		        .section(QLatin1Char('\n'), 0, 0);
	};
	QProcess *a = start({ QStringLiteral("--paused"), QStringLiteral("a.flac") }, QStringLiteral("null"), x11);
	QVERIFY(a->waitForStarted() && wait_for_socket(socket_of(a)));
	QProcess *b = start({ QStringLiteral("--paused"), QStringLiteral("b.flac") }, QStringLiteral("null"), x11);
	QVERIFY(b->waitForStarted() && wait_for_socket(socket_of(b)));
	run({ QStringLiteral("windowmove"), window_of(a), QStringLiteral("100"), QStringLiteral("100") });
	run({ QStringLiteral("windowmove"), window_of(b), QStringLiteral("300"), QStringLiteral("600") });
	QTest::qWait(300);
	snurra_wire::message where;
	where.type = snurra_wire::WHERE;
	const QRect player = ask(socket_of(a), where).frame;
	const QRect lone = ask(socket_of(b), where).frame;
	QVERIFY(player.isValid() && lone.isValid() && !player.intersects(lone));
	/* Its bar's title, at the left; let go 40 px inside the player's end. */
	const QPoint grab = lone.topLeft() + QPoint(22, 14);
	const QPoint drop(player.right() - 40, player.top() + player.height() / 3);
	run({ QStringLiteral("mousemove"), QString::number(grab.x()), QString::number(grab.y()) });
	run({ QStringLiteral("mousedown"), QStringLiteral("1") });
	for (int step = 1; step <= 20; ++step) {
		const QPoint at = grab + (drop - grab) * step / 20;
		run({ QStringLiteral("mousemove"), QString::number(at.x()), QString::number(at.y()) });
		QTest::qWait(30);
	}
	QTest::qWait(300);
	run({ QStringLiteral("mouseup"), QStringLiteral("1") });
	QVERIFY2(ended(b, 8000), "the window let go over the player's end did not join it");
	const snurra_wire::message joined = ask(socket_of(a), status_request());
	QCOMPARE(joined.states.size(), 2);
	snurra_tile_state moved;
	for (const snurra_tile_state &state : joined.states)
		if (state.source.endsWith(QLatin1String("b.flac"))) moved = state;
	/* A lane of its own below, coming in where it was let go along the
	 * player's timeline -- 40 px inside its end, so late in it. */
	QCOMPARE(moved.row, 1);
	QCOMPARE(moved.column, 0);
	const snurra_tile_state &kept = joined.states.first().source.endsWith(QLatin1String("a.flac")) ? joined.states.first() : joined.states.last();
	QVERIFY2(moved.lane_start_us > kept.duration_us / 2,
	         qPrintable(QStringLiteral("comes in at %1 us of %2").arg(moved.lane_start_us).arg(kept.duration_us)));
}

/* A WAV of `seconds` at 48 kHz, its left at `left` and right at `right`,
 * 16-bit, every frame the same: a constant a capture reads as a gain. */
static bool write_constant_wav(const QString &path, int seconds, qint16 left, qint16 right) {
	QFile file(path);
	if (!file.open(QIODevice::WriteOnly)) return false;
	const quint32 bytes = quint32(seconds) * 48000 * 4;
	auto u32 = [&file](quint32 v) { file.write(reinterpret_cast<const char *>(&v), 4); };
	auto u16 = [&file](quint16 v) { file.write(reinterpret_cast<const char *>(&v), 2); };
	file.write("RIFF");
	u32(36 + bytes);
	file.write("WAVEfmt ");
	u32(16);
	u16(1);
	u16(2);
	u32(48000);
	u32(48000 * 4);
	u16(4);
	u16(16);
	file.write("data");
	u32(bytes);
	QByteArray frame(4, Qt::Uninitialized);
	std::memcpy(frame.data(), &left, 2);
	std::memcpy(frame.data() + 2, &right, 2);
	file.write(frame.repeated(int(bytes / 4)));
	return true;
}

/*
 * A train (project.md sec 3b): B snapped to the right of a playing A
 * follows it, B starting on the very moment A reaches its length less the
 * overlap, the two crossed at equal power. A holds half scale on the left
 * only and B on the right only, so A's process's capture reads each one's
 * gain directly: the overlap is exactly as long as asked, the summed
 * power through it is one, A is whole before it and B after, B plays all
 * of itself -- so it began at its first frame -- and the controls end on
 * B, with A stopped.
 */
void handover_test::a_train_plays_its_tiles_in_sequence_crossed_at_equal_power() {
	const QString a_file = m_dir->filePath(QStringLiteral("a.wav"));
	const QString b_file = m_dir->filePath(QStringLiteral("b.wav"));
	QVERIFY(write_constant_wav(a_file, 3, 16384, 0));
	QVERIFY(write_constant_wav(b_file, 3, 0, 16384));
	QProcessEnvironment train;
	train.insert(QStringLiteral("SNURRA_TRAIN_OVERLAP_MS"), QStringLiteral("1000"));
	const QString output = QStringLiteral("capture:") + capture_dir();

	/* A train from a launch of the two: a window or a drop no longer makes
	 * one (2026-12-12). */
	QProcess *a = start({ a_file, b_file }, output, train);
	QVERIFY(a->waitForStarted() && wait_for_socket(socket_of(a)));
	QTRY_VERIFY_WITH_TIMEOUT(!ask(socket_of(a), status_request()).states.value(1).playing
	                                 && ask(socket_of(a), status_request()).states.size() == 2
	                                 && QFileInfo(capture_dir() + QStringLiteral("/%1.capture").arg(a->processId())).size()
	                                            > 8 * 48000 * 6,
	                         12000);
	QTest::qWait(500);

	const capture_t heard = read_capture(QDir(capture_dir()).filePath(QStringLiteral("%1.capture").arg(a->processId())));
	auto gain_a = [&](int i) { return double(heard.left.at(i)) / 0.5; };
	auto gain_b = [&](int i) { return double(heard.right.at(i)) / 0.5; };
	int b_first = -1;
	int b_last = -1;
	int a_last = -1;
	/* Any sample above zero sounds: an equal-power fade begins at sin 0,
	 * so a threshold of 1e-4 cut three frames off each end of it. */
	for (int i = 0; i < heard.us.size(); ++i) {
		if (gain_b(i) > 0) {
			if (b_first < 0) b_first = i;
			b_last = i;
		}
		if (gain_a(i) > 0) a_last = i;
	}
	QVERIFY2(b_first > 0 && a_last > b_first, "B never followed A, or A stopped first");
	const int overlap = a_last - b_first + 1;
	double worst_power = 0;
	for (int i = b_first; i <= a_last; ++i)
		worst_power = qMax(worst_power, qAbs(gain_a(i) * gain_a(i) + gain_b(i) * gain_b(i) - 1));
	double worst_before = 0;
	for (int i = b_first - 24000; i < b_first; ++i) worst_before = qMax(worst_before, qAbs(gain_a(i) - 1));
	double worst_after = 0;
	for (int i = a_last + 1; i <= b_last; ++i) worst_after = qMax(worst_after, qAbs(gain_b(i) - 1));
	qInfo("train: overlap %d frames, summed power off by %.4f at worst, A before %.4f, B after %.4f, B played %d frames",
	      overlap, worst_power, worst_before, worst_after, b_last - b_first + 1);
	QVERIFY2(qAbs(overlap - 48000) <= 2, qPrintable(QStringLiteral("an overlap of %1 frames").arg(overlap)));
	QVERIFY2(worst_power < 0.01, qPrintable(QStringLiteral("the summed power is off by %1").arg(worst_power)));
	QVERIFY2(worst_before < 1e-4 && worst_after < 1e-4, "a side was not whole outside the overlap");
	QVERIFY2(qAbs(b_last - b_first + 1 - 3 * 48000) <= 2,
	         qPrintable(QStringLiteral("B played %1 frames of %2").arg(b_last - b_first + 1).arg(3 * 48000)));

	const QList<snurra_tile_state> states = ask(socket_of(a), status_request()).states;
	for (const snurra_tile_state &state : states)
		QCOMPARE(state.controls, state.source == b_file);
}

/*
 * A stack (project.md sec 3b, step 4): B snapped below A is a second lane,
 * and the transport is the group's. Paused from A, sought to one second
 * from B and played from B, both lanes start on the same frame of the
 * shared clock and each plays what is left of it after that second --
 * A, three seconds long, two more; B, two seconds long, one more. A is
 * on the left only and B the right only, at a quarter scale, so the
 * capture reads each lane apart.
 */
void handover_test::a_stack_plays_its_lanes_at_once_from_one_time() {
	const QString a_file = m_dir->filePath(QStringLiteral("a.wav"));
	const QString b_file = m_dir->filePath(QStringLiteral("b.wav"));
	QVERIFY(write_constant_wav(a_file, 3, 8192, 0));
	QVERIFY(write_constant_wav(b_file, 2, 0, 8192));
	const QString output = QStringLiteral("capture:") + capture_dir();

	QProcess *a = start({ a_file }, output);
	QVERIFY(a->waitForStarted() && wait_for_socket(socket_of(a)));
	QProcess *b = start({ b_file }, output);
	QVERIFY(b->waitForStarted() && wait_for_socket(socket_of(b)));
	snurra_wire::message merge;
	merge.type = snurra_wire::MERGE_INTO;
	merge.path = socket_of(a);
	tell(socket_of(b), merge);
	QVERIFY2(ended(b, 5000), "B did not join A");
	QTRY_COMPARE_WITH_TIMEOUT(ask(socket_of(a), status_request()).states.size(), 2, 5000);
	QList<snurra_tile_state> states = ask(socket_of(a), status_request()).states;
	QCOMPARE(states.at(1).row, 1);

	auto control = [&](snurra_wire::type_t type, int index, qint64 time) {
		snurra_wire::message m;
		m.type = type;
		m.index = index;
		m.time = time;
		tell(socket_of(a), m);
	};
	control(snurra_wire::PLAY, 0, 0);
	QTRY_VERIFY_WITH_TIMEOUT(!ask(socket_of(a), status_request()).states.value(0).playing, 2000);
	control(snurra_wire::SEEK, 1, 1000000);
	QTest::qWait(300);

	states = ask(socket_of(a), status_request()).states;
	QCOMPARE(states.at(0).position_us, qint64(1000000));
	QCOMPARE(states.at(1).position_us, qint64(1000000));

	const double from = double(snurra_clock_us());
	control(snurra_wire::PLAY, 1, 1);
	QTRY_VERIFY_WITH_TIMEOUT(ask(socket_of(a), status_request()).states.value(0).playing, 2000);
	QTRY_VERIFY_WITH_TIMEOUT(!ask(socket_of(a), status_request()).states.value(0).playing, 5000);
	QTest::qWait(300);

	const capture_t heard = read_capture(QDir(capture_dir()).filePath(QStringLiteral("%1.capture").arg(a->processId())));
	int a_first = -1, a_last = -1, b_first = -1, b_last = -1;
	double worst = 0;
	for (int i = 0; i < heard.us.size(); ++i) {
		if (heard.us.at(i) < from) continue;
		if (heard.left.at(i) > 0) {
			if (a_first < 0) a_first = i;
			a_last = i;
			worst = qMax(worst, qAbs(heard.left.at(i) - 0.25));
		}
		if (heard.right.at(i) > 0) {
			if (b_first < 0) b_first = i;
			b_last = i;
			worst = qMax(worst, qAbs(heard.right.at(i) - 0.25));
		}
	}
	qInfo("stack: lanes began %d frames apart; A played %d frames, B %d; level off by %.5f at worst",
	      b_first - a_first, a_last - a_first + 1, b_last - b_first + 1, worst);
	QVERIFY2(a_first > 0 && b_first > 0, "a lane never sounded after the play");
	QCOMPARE(b_first, a_first);
	QVERIFY2(qAbs(a_last - a_first + 1 - 2 * 48000) <= 1,
	         qPrintable(QStringLiteral("A played %1 frames, not two seconds").arg(a_last - a_first + 1)));
	QVERIFY2(qAbs(b_last - b_first + 1 - 48000) <= 1,
	         qPrintable(QStringLiteral("B played %1 frames, not one second").arg(b_last - b_first + 1)));
	QVERIFY2(worst < 1e-4, "a lane was not at its level throughout");
}

/*
 * A lane that is itself a train (project.md sec 3b, step 4): A and B side
 * by side, two seconds each with a one-second overlap, so B begins at one
 * second on the timeline; C, three seconds, below them. Sought to 2.5 s
 * from C, the upper lane is B at 1.5 s -- not A -- and the lower C at
 * 2.5 s: each plays half a second, from one frame. A is at half scale on
 * the left, B a quarter on the left, C a quarter on the right.
 */
void handover_test::a_stack_finds_its_time_in_a_lane_that_is_a_train() {
	const QString a_file = m_dir->filePath(QStringLiteral("a.wav"));
	const QString b_file = m_dir->filePath(QStringLiteral("b.wav"));
	const QString c_file = m_dir->filePath(QStringLiteral("c.wav"));
	QVERIFY(write_constant_wav(a_file, 2, 16384, 0));
	QVERIFY(write_constant_wav(b_file, 2, 8192, 0));
	QVERIFY(write_constant_wav(c_file, 3, 0, 8192));
	QProcessEnvironment train;
	train.insert(QStringLiteral("SNURRA_TRAIN_OVERLAP_MS"), QStringLiteral("1000"));
	const QString output = QStringLiteral("capture:") + capture_dir();

	/* A train from a launch of A and B: a window or a drop no longer makes
	 * one (2026-12-12). */
	QProcess *a = start({ a_file, b_file }, output, train);
	QVERIFY(a->waitForStarted() && wait_for_socket(socket_of(a)));
	auto join = [&](const QString &file) {
		QProcess *p = start({ file }, output, train);
		if (!p->waitForStarted() || !wait_for_socket(socket_of(p))) return false;
		snurra_wire::message merge;
		merge.type = snurra_wire::MERGE_INTO;
		merge.path = socket_of(a);
		tell(socket_of(p), merge);
		return ended(p, 5000);
	};
	auto control = [&](snurra_wire::type_t type, int index, qint64 time) {
		snurra_wire::message m;
		m.type = type;
		m.index = index;
		m.time = time;
		tell(socket_of(a), m);
	};
	/* Paused, so no train runs on its own meanwhile. */
	control(snurra_wire::PLAY, 0, 0);
	QTRY_COMPARE_WITH_TIMEOUT(ask(socket_of(a), status_request()).states.size(), 2, 5000);
	QVERIFY2(join(c_file), "C did not join below");
	QTRY_COMPARE_WITH_TIMEOUT(ask(socket_of(a), status_request()).states.size(), 3, 5000);
	const QList<snurra_tile_state> states = ask(socket_of(a), status_request()).states;
	int c_index = -1;
	for (int i = 0; i < states.size(); ++i) {
		QVERIFY2(!states.at(i).playing, "a tile was playing before the play");
		if (states.at(i).source == c_file) c_index = i;
	}
	QVERIFY(c_index >= 0);
	QCOMPARE(states.at(c_index).row, 1);

	control(snurra_wire::SEEK, c_index, 2500000);
	QTest::qWait(300);
	const double from = double(snurra_clock_us());
	control(snurra_wire::PLAY, c_index, 1);
	QTest::qWait(1500);

	const capture_t heard = read_capture(QDir(capture_dir()).filePath(QStringLiteral("%1.capture").arg(a->processId())));
	int up_first = -1, up_last = -1, down_first = -1, down_last = -1;
	float up_loudest = 0;
	for (int i = 0; i < heard.us.size(); ++i) {
		if (heard.us.at(i) < from) continue;
		if (heard.left.at(i) > 0) {
			if (up_first < 0) up_first = i;
			up_last = i;
			up_loudest = qMax(up_loudest, heard.left.at(i));
		}
		if (heard.right.at(i) > 0) {
			if (down_first < 0) down_first = i;
			down_last = i;
		}
	}
	qInfo("stack with a train: lanes began %d frames apart; upper %d frames at %.4f, lower %d frames",
	      down_first - up_first, up_last - up_first + 1, up_loudest, down_last - down_first + 1);
	QVERIFY2(up_first > 0 && down_first > 0, "a lane never sounded after the play");
	QCOMPARE(down_first, up_first);
	QVERIFY2(qAbs(up_loudest - 0.25f) < 1e-4, "the upper lane played A, not B");
	QVERIFY2(qAbs(up_last - up_first + 1 - 24000) <= 1, "the upper lane did not play B's last half second");
	QVERIFY2(qAbs(down_last - down_first + 1 - 24000) <= 1, "the lower lane did not play C's last half second");
}

/* A private Xvfb, 1280x800, ended in cleanup() with the rest: its
 * display name, or empty where there is no Xvfb, no xdotool to drive it,
 * or no free display number. */
QString handover_test::start_x_server() {
	const QString xvfb = QStandardPaths::findExecutable(QStringLiteral("Xvfb"));
	if (xvfb.isEmpty() || QStandardPaths::findExecutable(QStringLiteral("xdotool")).isEmpty()) return QString();
	int display = -1;
	for (int n = 90; n < 130 && display < 0; ++n)
		if (!QFile::exists(QStringLiteral("/tmp/.X11-unix/X%1").arg(n)) && !QFile::exists(QStringLiteral("/tmp/.X%1-lock").arg(n)))
			display = n;
	if (display < 0) return QString();
	const QString name = QStringLiteral(":%1").arg(display);
	QProcess *server = new QProcess;
	m_processes << server;
	server->start(xvfb, { name, QStringLiteral("-screen"), QStringLiteral("0"), QStringLiteral("1280x800x24"),
	                      QStringLiteral("-nolisten"), QStringLiteral("tcp") });
	if (!server->waitForStarted()) return QString();
	QElapsedTimer waited;
	waited.start();
	/* Answering, not merely listening: its socket appears before it
	 * serves, and a pointer moved then stays where it was. */
	while (!xdotool(name, { QStringLiteral("getmouselocation") }).startsWith(QLatin1String("x:")) && waited.elapsed() < 5000)
		QTest::qWait(50);
	return waited.elapsed() < 5000 ? name : QString();
}

/* xdotool on `display`: what it printed. */
QString handover_test::xdotool(const QString &display, const QStringList &args) {
	QProcess tool;
	QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
	env.insert(QStringLiteral("DISPLAY"), display);
	tool.setProcessEnvironment(env);
	tool.start(QStringLiteral("xdotool"), args);
	tool.waitForFinished(5000);
	return QString::fromLocal8Bit(tool.readAllStandardOutput()).trimmed();
}

/*
 * A logout takes the X server away with a film playing and the library
 * being scanned: Qt calls exit() and the threads went on in what it had
 * taken down -- a crash, and a trace of it. Ended at once, and said.
 */
void handover_test::a_display_that_goes_ends_a_film_and_a_scan_without_a_crash() {
	const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
	if (ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	QProcess make;
	make.start(ffmpeg, { QStringLiteral("-nostdin"), QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
	                     QStringLiteral("testsrc=s=320x240:r=25:d=20"), QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"), QStringLiteral("anoisesrc=d=20:a=0.2"),
	                     QStringLiteral("-c:v"), QStringLiteral("mpeg4"), QStringLiteral("-c:a"), QStringLiteral("flac"), m_dir->filePath(QStringLiteral("film.mkv")) });
	QVERIFY(make.waitForFinished(60000));
	QCOMPARE(make.exitCode(), 0);
	for (int round = 0; round < 3; ++round) {
		const QString name = start_x_server();
		if (name.isEmpty()) QSKIP("no Xvfb, no xdotool, or no free display number");
		QProcess *server = m_processes.last();
		QProcessEnvironment x11;
		x11.insert(QStringLiteral("DISPLAY"), name);
		x11.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("xcb"));
		QProcess *film = start({ m_dir->filePath(QStringLiteral("film.mkv")) }, QStringLiteral("null"), x11, QProcess::SeparateChannels);
		QVERIFY(film->waitForStarted() && wait_for_socket(socket_of(film)));
		QTest::qWait(1500);
		QCOMPARE(film->state(), QProcess::Running);
		server->terminate();
		QTRY_COMPARE_WITH_TIMEOUT(film->state(), QProcess::NotRunning, 15000);
		const QByteArray said = film->readAllStandardError();
		QVERIFY2(film->exitStatus() == QProcess::NormalExit, said.right(3000).constData());
		QCOMPARE(film->exitCode(), EXIT_FAILURE);
		QVERIFY2(said.contains("a library that called exit()"), said.right(3000).constData());
		QVERIFY2(!said.contains("snurra.crash: snurra"), said.right(3000).constData());
	}
}

/*
 * project.md sec 3b: a tile opens at the pointer -- where the file was
 * clicked -- clamped to the screen. By the bottom right corner it lies
 * wholly on the screen; in the middle, it is centred on the pointer.
 */
void handover_test::a_tile_opens_at_the_pointer_clamped_to_the_screen() {
	const QString name = start_x_server();
	if (name.isEmpty()) QSKIP("no Xvfb, no xdotool, or no free display number");
	QProcessEnvironment x11;
	x11.insert(QStringLiteral("DISPLAY"), name);
	x11.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("xcb"));
	const QRect screen(0, 0, 1280, 800);
	snurra_wire::message where;
	where.type = snurra_wire::WHERE;

	/* Xvfb with no window at all reports the pointer where it started,
	 * however it is moved -- XWarpPointer and XTEST alike -- and Qt asks
	 * the same way. One window open, and it follows. */
	QProcess *placeholder = start({ QStringLiteral("z.flac"), QStringLiteral("--paused") }, QStringLiteral("null"), x11);
	QVERIFY(placeholder->waitForStarted() && wait_for_socket(socket_of(placeholder)));
	xdotool(name, { QStringLiteral("mousemove"), QStringLiteral("1275"), QStringLiteral("795") });
	QVERIFY2(xdotool(name, { QStringLiteral("getmouselocation") }).startsWith(QLatin1String("x:1275 y:795")),
	         "the pointer did not move");
	QProcess *corner = start({ QStringLiteral("a.flac") }, QStringLiteral("null"), x11);
	QVERIFY(corner->waitForStarted() && wait_for_socket(socket_of(corner)));
	QRect frame;
	QTRY_VERIFY_WITH_TIMEOUT((frame = ask(socket_of(corner), where).frame).isValid(), 5000);
	QVERIFY2(screen.contains(frame),
	         qPrintable(QStringLiteral("opened at %1,%2 %3x%4, off the screen")
	                            .arg(frame.x()).arg(frame.y()).arg(frame.width()).arg(frame.height())));
	QVERIFY2(frame.right() >= 1270 && frame.bottom() >= 790, qPrintable(QStringLiteral("at %1,%2 %3x%4: not as near the pointer as the screen allows").arg(frame.x()).arg(frame.y()).arg(frame.width()).arg(frame.height())));

	xdotool(name, { QStringLiteral("mousemove"), QStringLiteral("640"), QStringLiteral("400") });
	QProcess *middle = start({ QStringLiteral("b.flac") }, QStringLiteral("null"), x11);
	QVERIFY(middle->waitForStarted() && wait_for_socket(socket_of(middle)));
	QTRY_VERIFY_WITH_TIMEOUT((frame = ask(socket_of(middle), where).frame).isValid(), 5000);
	QVERIFY2((frame.center() - QPoint(640, 400)).manhattanLength() <= 4,
	         qPrintable(QStringLiteral("centred on %1,%2, not the pointer").arg(frame.center().x()).arg(frame.center().y())));
}

/*
 * snurra is to replace mplayer (project.md sec 1), so it answers to its
 * keys: real key presses through XTEST into the window, in Xvfb. Paused,
 * a seek moves by exactly what the key says.
 */
void handover_test::mplayers_keys_drive_the_tile() {
	const QString name = start_x_server();
	if (name.isEmpty()) QSKIP("no Xvfb, no xdotool, or no free display number");
	QProcessEnvironment x11;
	x11.insert(QStringLiteral("DISPLAY"), name);
	x11.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("xcb"));
	QProcess *a = start({ QStringLiteral("a.flac") }, QStringLiteral("null"), x11);
	QVERIFY(a->waitForStarted() && wait_for_socket(socket_of(a)));
	snurra_wire::message where;
	where.type = snurra_wire::WHERE;
	QRect frame;
	QTRY_VERIFY_WITH_TIMEOUT((frame = ask(socket_of(a), where).frame).isValid(), 5000);
	/* Xvfb's focus follows the pointer: over the waveform, below the title. */
	xdotool(name, { QStringLiteral("mousemove"), QString::number(frame.center().x()), QString::number(frame.center().y()) });
	QTest::qWait(200);
	auto key = [&](const QString &which) {
		xdotool(name, { QStringLiteral("key"), which });
		QTest::qWait(150);
	};
	auto now = [&] { return ask(socket_of(a), status_request()).states.value(0); };

	QVERIFY(now().playing);
	key(QStringLiteral("space"));
	QVERIFY2(!now().playing, "space did not pause");
	key(QStringLiteral("space"));
	QVERIFY2(now().playing, "space did not play again");
	key(QStringLiteral("p"));
	QVERIFY2(!now().playing, "p did not pause");

	const qint64 from = now().position_us;
	key(QStringLiteral("Right"));
	QCOMPARE(now().position_us - from, qint64(10000000));
	key(QStringLiteral("Up"));
	QCOMPARE(now().position_us - from, qint64(70000000));
	key(QStringLiteral("Left"));
	QCOMPARE(now().position_us - from, qint64(60000000));

	QCOMPARE(now().level, 100);
	key(QStringLiteral("9"));
	QCOMPARE(now().level, 97);
	key(QStringLiteral("0"));
	QCOMPARE(now().level, 100);
	key(QStringLiteral("m"));
	QCOMPARE(now().level, 0);
	key(QStringLiteral("m"));
	QCOMPARE(now().level, 100);

	/* mplayer's speed keys, on the tempo. */
	QCOMPARE(now().tempo, 1.0f);
	key(QStringLiteral("bracketright"));
	QVERIFY(qAbs(now().tempo - 1.1f) < 1e-4f);
	key(QStringLiteral("bracketleft"));
	QVERIFY(qAbs(now().tempo - 1.0f) < 1e-4f);
	key(QStringLiteral("braceright"));
	QVERIFY(qAbs(now().tempo - 2.0f) < 1e-4f);
	key(QStringLiteral("braceleft"));
	key(QStringLiteral("braceleft"));
	QVERIFY(qAbs(now().tempo - 0.5f) < 1e-4f);
	key(QStringLiteral("BackSpace"));
	QCOMPARE(now().tempo, 1.0f);

	/* A prompt quit has ended by the time it is asked (ended()). */
	key(QStringLiteral("q"));
	QVERIFY2(ended(a, 5000), "q did not quit");
}

void handover_test::mplayers_options_say_where_and_how_it_plays() {
	/* As the hands type them, one dash and a word: -ss in each of its
	 * forms, the level and the speed; and a time that is none is refused
	 * rather than read as 0. */
	const struct {
		QString time;
		qint64 us;
	} starts[] = { { QStringLiteral("75"), 75000000 },
		       { QStringLiteral("1:02.5"), 62500000 },
		       { QStringLiteral("1:00:03"), 3603000000 } };
	for (const auto &start : starts) {
		QProcess *a = start_process_for_options(start.time);
		QVERIFY(a->waitForStarted() && wait_for_socket(socket_of(a)));
		snurra_tile_state now;
		QTRY_VERIFY_WITH_TIMEOUT((now = ask(socket_of(a), status_request()).states.value(0)).duration_us > 0, 5000);
		QCOMPARE(now.position_us, start.us);
		QVERIFY(!now.playing);
		QCOMPARE(now.level, 50);
		QVERIFY(qAbs(now.tempo - 1.5f) < 1e-4f);
		a->terminate();
		QVERIFY(ended(a, 5000));
	}
	QProcess *bad = start({ QStringLiteral("-ss"), QStringLiteral("soon"), QStringLiteral("a.flac") });
	QVERIFY(ended(bad, 5000));
	QCOMPARE(bad->exitCode(), 2);
}

/*
 * mplayer's playlists: an .m3u -- a comment, a path beside it, an absolute
 * one, a file:// URL, an http one and a playlist in it, left out -- and a
 * .pls whose File2 is written before File1. Read, they are their entries
 * in order; launched, positional or as -playlist, the player's train is
 * them; dropped, they join as their entries.
 */
void handover_test::a_playlist_is_a_train_of_what_it_names() {
	const QDir dir(m_dir->path());
	QVERIFY(dir.mkpath(QStringLiteral("lists")));
	const QString m3u = dir.filePath(QStringLiteral("lists/mix.m3u"));
	const QString pls = dir.filePath(QStringLiteral("lists/radio.pls"));
	auto write = [](const QString &path, const QByteArray &text) {
		QFile file(path);
		return file.open(QIODevice::WriteOnly) && file.write(text) == text.size();
	};
	QVERIFY(write(m3u, "#EXTM3U\n#EXTINF:3,One\none.flac\n\n" + dir.filePath(QStringLiteral("two.flac")).toUtf8()
	                            + "\nfile://" + dir.filePath(QStringLiteral("three flac.flac")).toUtf8().replace(' ', "%20")
	                            + "\nhttp://127.0.0.1:9/four\nother.m3u\n"));
	QVERIFY(write(pls, "[playlist]\nFile2=b.flac\nTitle2=B\nFile1=a.flac\nNumberOfEntries=2\nVersion=2\n"));
	const QStringList mix{ dir.filePath(QStringLiteral("lists/one.flac")), dir.filePath(QStringLiteral("two.flac")),
		               dir.filePath(QStringLiteral("three flac.flac")), QStringLiteral("http://127.0.0.1:9/four") };
	const QStringList radio{ dir.filePath(QStringLiteral("lists/a.flac")), dir.filePath(QStringLiteral("lists/b.flac")) };
	QCOMPARE(snurra_playlist(m3u), mix);
	QCOMPARE(snurra_playlist(pls), radio);
	QCOMPARE(snurra_playlist(m3u, 2), mix.mid(0, 2));
	QVERIFY(snurra_playlist(dir.filePath(QStringLiteral("two.flac"))).isEmpty());
	QMimeData mime;
	mime.setUrls({ QUrl::fromLocalFile(pls) });
	QCOMPARE(snurra_dropped(&mime), radio);

	/* Hydra's mix: the one file once a track, each from its start-time --
	 * one entry, not the mix once a track. */
	const QString hydra = dir.filePath(QStringLiteral("lists/mix.m3u8"));
	QVERIFY(write(hydra, "#EXTM3U\n#PLAYLIST:A mix\n#EXTINF:120,A - One\n#EXTVLCOPT:start-time=0.000\n"
	                     "#EXTVLCOPT:stop-time=120.000\nmix.webm\n#EXTINF:95,B - Two\n#EXTVLCOPT:start-time=120.000\n"
	                     "mix.webm\n"));
	QCOMPARE(snurra_playlist(hydra), QStringList{ dir.filePath(QStringLiteral("lists/mix.webm")) });

	QProcess *a = start({ QStringLiteral("--paused"), QStringLiteral("-playlist"), pls, m3u });
	QVERIFY(a->waitForStarted() && wait_for_socket(socket_of(a)));
	QList<snurra_tile_state> states;
	QTRY_COMPARE_WITH_TIMEOUT((states = ask(socket_of(a), status_request()).states).size(), 6, 5000);
	QMap<int, QString> train;
	for (const snurra_tile_state &state : states) {
		QCOMPARE(state.row, 0);
		train.insert(state.column, state.source);
	}
	QCOMPARE(train.values(), radio + mix);
	a->terminate();
	QVERIFY(ended(a, 5000));
}

/*
 * mplayer's -shuffle: the same files, in a random order. Eight names, so
 * the order given comes back by chance once in 40320; twice in a row, never.
 */
void handover_test::shuffle_plays_the_files_in_another_order() {
	QStringList given;
	for (int i = 0; i < 8; ++i) given << QStringLiteral("%1.flac").arg(QChar('a' + i));
	int reordered = 0;
	for (int run = 0; run < 2; ++run) {
		QProcess *a = start(QStringList{ QStringLiteral("--paused"), QStringLiteral("-shuffle") } + given);
		QVERIFY(a->waitForStarted() && wait_for_socket(socket_of(a)));
		QList<snurra_tile_state> states;
		QTRY_COMPARE_WITH_TIMEOUT((states = ask(socket_of(a), status_request()).states).size(), 8, 5000);
		QMap<int, QString> train;
		for (const snurra_tile_state &state : states) train.insert(state.column, QFileInfo(state.source).fileName());
		QStringList sorted = train.values();
		sorted.sort();
		QCOMPARE(sorted, given);
		if (train.values() != given) ++reordered;
		a->terminate();
		QVERIFY(ended(a, 5000));
	}
	QVERIFY2(reordered > 0, "-shuffle played the files in the order given, twice");
}

/*
 * mplayer's everyday options (sec 1: replacing mplayer in the holder's
 * use): its console's and remote's taken and let be, -nosound muting,
 * -geometry placing the window; -endpos ending the player that long
 * after -ss, as mplayer does. Refused, a habit or a script typing them
 * got "Unknown option" and nothing played.
 */
void handover_test::mplayers_everyday_options_are_taken() {
	QProcess *a = start({ QStringLiteral("-really-quiet"), QStringLiteral("-quiet"), QStringLiteral("-nolirc"),
	                      QStringLiteral("-noconsolecontrols"), QStringLiteral("-nosound"), QStringLiteral("-novideo"),
	                      QStringLiteral("-ontop"), QStringLiteral("-geometry"), QStringLiteral("+50+60"), QStringLiteral("a.flac") });
	QVERIFY(a->waitForStarted() && wait_for_socket(socket_of(a)));
	QList<snurra_tile_state> states;
	QTRY_COMPARE_WITH_TIMEOUT((states = ask(socket_of(a), status_request()).states).size(), 1, 5000);
	QCOMPARE(states.first().level, 0);
	snurra_wire::message where;
	where.type = snurra_wire::WHERE;
	QRect frame;
	QTRY_VERIFY_WITH_TIMEOUT((frame = ask(socket_of(a), where).frame).isValid(), 5000);
	QCOMPARE(frame.topLeft(), QPoint(50, 60));
	a->terminate();
	QVERIFY(ended(a, 5000));

	/* A size alone opens, at that size; a minus counts the window's far
	 * edge from the screen's, at the size it opened at. */
	QProcess *sized = start({ QStringLiteral("-geometry"), QStringLiteral("900x500"), QStringLiteral("a.flac") });
	QVERIFY(sized->waitForStarted() && wait_for_socket(socket_of(sized)));
	QTRY_VERIFY_WITH_TIMEOUT((frame = ask(socket_of(sized), where).frame).isValid(), 5000);
	QVERIFY2(frame.width() >= 900 && frame.height() >= 500, qPrintable(QStringLiteral("%1x%2").arg(frame.width()).arg(frame.height())));
	sized->terminate();
	QVERIFY(ended(sized, 5000));
	QProcess *right = start({ QStringLiteral("-geometry"), QStringLiteral("-0+0"), QStringLiteral("a.flac") });
	QVERIFY(right->waitForStarted() && wait_for_socket(socket_of(right)));
	QTRY_VERIFY_WITH_TIMEOUT((frame = ask(socket_of(right), where).frame).isValid(), 5000);
	const QRect screen = QGuiApplication::primaryScreen()->geometry();
	QVERIFY2(frame.right() == screen.right() && frame.left() > screen.left(), qPrintable(QStringLiteral("%1..%2 on a screen to %3").arg(frame.left()).arg(frame.right()).arg(screen.right())));
	right->terminate();
	QVERIFY(ended(right, 5000));

	QElapsedTimer played;
	played.start();
	QProcess *b = start({ QStringLiteral("-ss"), QStringLiteral("1"), QStringLiteral("-endpos"), QStringLiteral("1"), QStringLiteral("a.flac") });
	QVERIFY(b->waitForStarted() && wait_for_socket(socket_of(b)));
	QVERIFY2(ended(b, 8000), "-endpos 1: still playing");
	QVERIFY2(played.elapsed() >= 800, qPrintable(QStringLiteral("ended after %1 ms").arg(played.elapsed())));

	/* -nosound with a set after a file: every tile muted, the file's
	 * not toggled back by the set's. */
	std::vector<snurra_tile_state> one(1);
	one[0].source = m_dir->filePath(QStringLiteral("a.flac"));
	one[0].duration_us = 2000000;
	one[0].level = 70;
	const QString set = m_dir->filePath(QStringLiteral("muted.snurraset"));
	QVERIFY(snurra_write_set(set, one, snurra_master_settings{}));
	QProcess *c = start({ QStringLiteral("-nosound"), QStringLiteral("a.flac"), set });
	QVERIFY(c->waitForStarted() && wait_for_socket(socket_of(c)));
	QTRY_COMPARE_WITH_TIMEOUT((states = ask(socket_of(c), status_request()).states).size(), 2, 5000);
	for (const snurra_tile_state &each : states) QVERIFY2(each.level == 0, qPrintable(QStringLiteral("%1 at %2").arg(each.source).arg(each.level)));
	c->terminate();
	QVERIFY(ended(c, 5000));

	/* A count -loop cannot read is refused before anything plays. */
	QProcess *d = start({ QStringLiteral("-loop"), QStringLiteral("often"), QStringLiteral("a.flac") });
	QVERIFY(d->waitForStarted());
	QVERIFY(ended(d, 5000));
	QCOMPARE(d->exitCode(), 2);
}

/*
 * mplayer's "-" (`curl ... | mplayer -`): what arrives on standard input
 * plays, all of it and nothing else -- a two-second WAV piped in is two
 * seconds heard at its level, though its size is known only when the
 * pipe closes.
 */
void handover_test::standard_input_plays_as_mplayers_dash() {
	const QString file = m_dir->filePath(QStringLiteral("piped.wav"));
	QVERIFY(write_constant_wav(file, 2, 16384, 0));
	QFile wav(file);
	QVERIFY(wav.open(QIODevice::ReadOnly));
	const QByteArray bytes = wav.readAll();
	QProcess *a = start({ QStringLiteral("-") }, QStringLiteral("capture:") + capture_dir());
	QVERIFY(a->waitForStarted());
	a->write(bytes.left(bytes.size() / 2));
	QVERIFY(wait_for_socket(socket_of(a)));
	QTest::qWait(300);   /* the rest arriving while it plays */
	a->write(bytes.mid(bytes.size() / 2));
	a->closeWriteChannel();
	const QString heard_file = QDir(capture_dir()).filePath(QStringLiteral("%1.capture").arg(a->processId()));
	QTRY_VERIFY_WITH_TIMEOUT(QFileInfo(heard_file).size() > 4 * 48000 * 6, 10000);
	const capture_t heard = read_capture(heard_file);
	int at_level = 0;
	for (int i = 0; i < heard.us.size(); ++i)
		if (std::abs(double(heard.left.at(i)) - 0.5) < 1e-3) ++at_level;
	QVERIFY2(std::abs(at_level - 2 * 48000) <= 2, qPrintable(QStringLiteral("%1 frames at its level, of %2").arg(at_level).arg(2 * 48000)));
	a->terminate();
	QVERIFY(ended(a, 5000));
}

/*
 * mplayer's -audiofile and mpv's --audio-file=: the first file's sound
 * from a file of its own, carried in the tile's state over the wire.
 */
void handover_test::audiofile_gives_the_first_file_its_sound() {
	const QString sound = QStringLiteral("http://127.0.0.1:1/sound.webm");
	for (const QStringList &option : { QStringList{ QStringLiteral("-audiofile"), sound },
	                                   QStringList{ QStringLiteral("--audio-file=") + sound } }) {
		QProcess *a = start(QStringList{ QStringLiteral("--paused") } + option
		                    + QStringList{ QStringLiteral("a.flac"), QStringLiteral("b.flac") });
		QVERIFY(a->waitForStarted() && wait_for_socket(socket_of(a)));
		QList<snurra_tile_state> states;
		QTRY_COMPARE_WITH_TIMEOUT((states = ask(socket_of(a), status_request()).states).size(), 2, 5000);
		for (const snurra_tile_state &state : states) QCOMPARE(state.sound, state.column == 0 ? sound : QString());
		a->terminate();
		QVERIFY(ended(a, 5000));
	}
}

/*
 * mpv's --chapters-file, as hydra writes one for a streamed set: FFmpeg's
 * metadata format, read at launch into the first tile's state, which
 * carries the list itself over the wire -- the file is hydra's to
 * overwrite with the next set. A tile given them shows them as its own.
 */
void handover_test::a_chapters_file_gives_the_first_file_its_tracklist() {
	const QString file = m_dir->filePath(QStringLiteral("watch-chapters.txt"));
	QFile out(file);
	QVERIFY(out.open(QIODevice::WriteOnly));
	out.write(";FFMETADATA1\n[CHAPTER]\nTIMEBASE=1/1000\nSTART=0\nEND=90000\ntitle=First\n"
	          "[CHAPTER]\nTIMEBASE=1/1000\nSTART=90000\nEND=200000\ntitle=Second\n");
	out.close();
	const QList<QPair<qint64, QString>> expected{ { 0, QStringLiteral("First") }, { 90000000, QStringLiteral("Second") } };
	QProcess *a = start({ QStringLiteral("--paused"), QStringLiteral("--chapters-file"), file, QStringLiteral("a.flac"),
	                      QStringLiteral("b.flac") });
	QVERIFY(a->waitForStarted() && wait_for_socket(socket_of(a)));
	QList<snurra_tile_state> states;
	QTRY_COMPARE_WITH_TIMEOUT((states = ask(socket_of(a), status_request()).states).size(), 2, 5000);
	const QList<QPair<qint64, QString>> none;
	for (const snurra_tile_state &state : states) QCOMPARE(state.chapters, state.column == 0 ? expected : none);
	a->terminate();
	QVERIFY(ended(a, 5000));

	snurra_node node;
	snurra_tile_state state;
	state.source = QStringLiteral("tone:440");
	state.duration_us = 200000000;
	state.chapters = expected;
	snurra_tile *tile = node.add_tile(state);
	QCOMPARE(tile->chapter_count(), 2);
}

/*
 * A player in a tile (project.md sec 3f, step 2): a tile whose state
 * holds a train of two plays their sum on a real deck -- as long as the
 * train, not failed, moving -- and a message carries the player whole,
 * nested to sixteen deep; seventeen is refused, so a stream cannot nest a
 * reader into its stack's end.
 */
void handover_test::a_tile_plays_a_player_and_the_wire_carries_it() {
	snurra_tile_state state;
	state.source = QStringLiteral("a mix");
	state.duration_us = 3500000;
	state.controls = true;
	state.playing = true;
	state.sampled_at_us = snurra_clock_us();
	state.player.resize(2);
	for (int i = 0; i < 2; ++i) {
		state.player[size_t(i)].source = QStringLiteral("tone:%1").arg(440 * (i + 1));
		state.player[size_t(i)].duration_us = 2000000;
		state.player[size_t(i)].column = i;
	}
	state.player[1].overlap_us = 500000;
	/* Its EQ split into five, the sub killed: carried as it is. */
	state.player[1].eq.set_layout(snurra_eq::FIVE);
	state.player[1].eq.set_band(0, SNURRA_EQ_KILL);
	state.player[1].eq.set_band(3, 4.5f);
	state.player[1].eq.set_part(1, -3.0f);   /* its mid knob down, the shape kept */
	{
		snurra_node node;
		snurra_tile *tile = node.add_tile(state);
		node.show();
		QTRY_COMPARE_WITH_TIMEOUT(tile->deck()->length(), int64_t(3.5 * tile->deck()->rate()), 3000);
		QVERIFY(!tile->deck()->failed());
		QTRY_VERIFY_WITH_TIMEOUT(tile->state().position_us > 500000, 3000);
	}

	snurra_wire::message offer;
	offer.type = snurra_wire::OFFER;
	offer.states << state;
	QByteArray bytes = snurra_wire::encode(offer);
	const QByteArray sent = bytes;
	const QList<snurra_wire::message> got = snurra_wire::decode(bytes);
	QCOMPARE(got.size(), 1);
	QCOMPARE(int(got.first().states.first().player.size()), 2);
	QCOMPARE(got.first().states.first().player[1].overlap_us, qint64(500000));
	QVERIFY(got.first().states.first().player[1].eq == state.player[1].eq);
	QCOMPARE(got.first().states.first().player[1].eq.bands(), 5);
	QCOMPARE(got.first().states.first().player[1].eq.part_db(1), -3.0f);
	QCOMPARE(snurra_wire::encode(got.first()), sent);

	auto nested = [](int depth) {
		snurra_tile_state top;
		top.source = QStringLiteral("level 0");
		snurra_tile_state *at = &top;
		for (int i = 1; i <= depth; ++i) {
			at->player.resize(1);
			at = &at->player[0];
			at->source = QStringLiteral("level %1").arg(i);
		}
		snurra_wire::message m;
		m.type = snurra_wire::OFFER;
		m.states << top;
		return snurra_wire::encode(m);
	};
	QByteArray deep = nested(SNURRA_PLAYER_DEPTH);
	QCOMPARE(snurra_wire::decode(deep).size(), 1);
	QByteArray too_deep = nested(SNURRA_PLAYER_DEPTH + 1);
	QCOMPARE(snurra_wire::decode(too_deep).size(), 0);
}

/*
 * The deck view on the wire (project.md sec 3f, step 3), between real
 * processes: a window's playing tile handed onto deck C of a four-deck
 * view plays on there in step -- the position the giver's own, carried
 * across, the crossfade taken -- and the window, empty, goes; a whole
 * player of two handed onto deck A is one tile holding both, standing at
 * the group's time; and deck C pulled out opens a window of its own that
 * plays on, the deck left empty.
 */
/*
 * A socket's name takes 107 bytes at most, and a runtime folder deep
 * enough leaves no room for snurra's: it found one so (a session's
 * scratch folder, 2026-11-23) and ended with status 1 and not a word.
 * Now it says where it could not listen.
 */
void handover_test::a_socket_it_cannot_make_is_said() {
	const QString deep = m_dir->path() + QStringLiteral("/") + QString(120, QLatin1Char('d'));
	QProcess process;
	QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
	env.insert(QStringLiteral("SNURRA_RUNTIME_DIR"), deep);
	env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
	env.insert(QStringLiteral("SNURRA_OUTPUT"), QStringLiteral("null"));
	process.setProcessEnvironment(env);
	process.start(qEnvironmentVariable("SNURRA_BIN", QStringLiteral(SNURRA_BIN)), { QStringLiteral("tone:440") });
	QVERIFY(process.waitForFinished(10000));
	QCOMPARE(process.exitCode(), 1);
	const QString said = QString::fromLocal8Bit(process.readAllStandardError());
	QVERIFY2(said.contains(QStringLiteral("snurra: cannot listen at ") + deep), qPrintable(said));
}

/*
 * Its own icon though not installed (claude-guidelines' inbox message
 * 20261124T2111Z): the window icon fell back to the theme's
 * "multimedia-audio-player", which neither hicolor nor TDE's crystalsvg
 * has, so a snurra run from its build had none. Now the PNGs are compiled
 * in: with no icon theme to find anything in, the window still carries
 * them, every size, in _NET_WM_ICON, read with xprop.
 */
void handover_test::a_player_not_installed_has_its_icon() {
	const QString name = start_x_server();
	if (name.isEmpty()) QSKIP("no Xvfb, no xdotool, or no free display number");
	if (QStandardPaths::findExecutable(QStringLiteral("xprop")).isEmpty()) QSKIP("no xprop");
	QProcessEnvironment x11;
	x11.insert(QStringLiteral("DISPLAY"), name);
	x11.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("xcb"));
	/* Nowhere to find an installed icon. */
	x11.insert(QStringLiteral("XDG_DATA_DIRS"), m_dir->path());
	x11.insert(QStringLiteral("XDG_DATA_HOME"), m_dir->path());
	QProcess *window = start({ QStringLiteral("tone:440") }, QStringLiteral("null"), x11);
	QVERIFY(window->waitForStarted() && wait_for_socket(socket_of(window)));
	QString ids;
	QTRY_VERIFY_WITH_TIMEOUT(!(ids = xdotool(name, { QStringLiteral("search"), QStringLiteral("--onlyvisible"), QStringLiteral("--pid"), QString::number(window->processId()) })).isEmpty(), 5000);
	QString icons;
	for (const QString &id : ids.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
		QProcess xprop;
		QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
		env.insert(QStringLiteral("DISPLAY"), name);
		xprop.setProcessEnvironment(env);
		xprop.start(QStringLiteral("xprop"), { QStringLiteral("-id"), id, QStringLiteral("_NET_WM_ICON") });
		QVERIFY(xprop.waitForFinished(5000));
		icons += QString::fromLocal8Bit(xprop.readAllStandardOutput());
	}
	for (int size : {16, 22, 32, 48, 64, 128})
		QVERIFY2(icons.contains(QStringLiteral("Icon (%1 x %1)").arg(size)), qPrintable(icons.left(300)));
}

/*
 * The way to the decks from a window (the holder, 2026-11-21: "I don't
 * know how to switch to deck mode"): its menu's "Open in the decks", by
 * a real right-click and keys in Xvfb, starts the deck view, which takes
 * the player of two whole and unfolds it -- each track on its own deck --
 * and the window stays, following it there in the background -- the way
 * back to the player view (the holder, 2026-11-25: "maybe we should not
 * close it down when decks are opened? only leave it in the background?").
 */
void handover_test::a_window_opens_its_player_in_the_decks() {
#ifdef CONFIG_SNURRA_DJ
	const QString name = start_x_server();
	if (name.isEmpty()) QSKIP("no Xvfb, no xdotool, or no free display number");
	QProcessEnvironment x11;
	x11.insert(QStringLiteral("DISPLAY"), name);
	x11.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("xcb"));
	QProcess *window = start({ QStringLiteral("a.flac"), QStringLiteral("b.flac") }, QStringLiteral("null"), x11);
	QVERIFY(window->waitForStarted() && wait_for_socket(socket_of(window)));
	snurra_wire::message where;
	where.type = snurra_wire::WHERE;
	QRect frame;
	QTRY_VERIFY_WITH_TIMEOUT((frame = ask(socket_of(window), where).frame).isValid(), 5000);
	QTRY_COMPARE_WITH_TIMEOUT(ask(socket_of(window), status_request()).states.size(), 2, 5000);
	xdotool(name, { QStringLiteral("mousemove"), QString::number(frame.center().x()), QString::number(frame.center().y()) });
	QTest::qWait(200);
	xdotool(name, { QStringLiteral("click"), QStringLiteral("3") });
	QTest::qWait(400);
	/* By its key, D: counted Downs broke three times as the menu grew
	 * (df5bd96, 2026-12-24's edits, 2026-12-27's snap grid and markers),
	 * each unseen, the test needing an Xvfb the NAS has not. */
	xdotool(name, { QStringLiteral("key"), QStringLiteral("d") });

	QString decks;
	QElapsedTimer waited;
	waited.start();
	while (decks.isEmpty() && waited.elapsed() < 40000) {
		for (const QString &path : sockets())
			if (path.endsWith(QLatin1String(snurra_wire::DECKS_SUFFIX))) decks = path;
		QTest::qWait(100);
	}
	QVERIFY2(!decks.isEmpty(), "no deck view opened");
	auto unfolded = [&] {
		const snurra_wire::message status = ask(decks, status_request(), 500);
		if (status.states.size() != 2) return false;
		for (const snurra_tile_state &state : status.states)
			if (!state.player.empty()) return false;
		return true;
	};
	QTRY_VERIFY_WITH_TIMEOUT(unfolded(), 40000);
	/* The window stays, following the decks' player: its two tracks
	 * shown again (closed 2026-11-24, which lost the way back). */
	QVERIFY2(window->state() == QProcess::Running,
	         qPrintable(QStringLiteral("the window, having given its player, ended: %1 %2").arg(window->exitStatus() == QProcess::CrashExit ? QStringLiteral("by signal") : QStringLiteral("itself, status")).arg(window->exitCode())));
	QTRY_COMPARE_WITH_TIMEOUT(ask(socket_of(window), status_request(), 500).states.size(), 2, 20000);

	/* The decks too busy to answer for a while -- held still here -- are
	 * not gone: the window follows them on after. Given up after half a
	 * second, its tracks were its own again, and it left them paused. */
	const int busy = QFileInfo(decks).fileName().section(QLatin1Char('.'), 0, 0).toInt();
	QVERIFY2(busy > 1, qPrintable(decks));
	QVERIFY(::kill(busy, SIGSTOP) == 0);
	QTest::qWait(3000);
	QVERIFY(::kill(busy, SIGCONT) == 0);
	QTest::qWait(1500);
	{
		/* Emptied on the decks, it is emptied here: it still follows. */
		const snurra_wire::message now = ask(socket_of(window), status_request(), 2000);
		QCOMPARE(now.states.size(), 2);
		QVERIFY(window->state() == QProcess::Running);
	}

	/* --follow, kept underneath though no button starts it now: a window
	 * following the decks' player holds its two tracks. */
	QProcess *follower = start({ QStringLiteral("--follow"), decks }, QStringLiteral("null"), x11);
	QVERIFY(follower->waitForStarted() && wait_for_socket(socket_of(follower)));
	QTRY_COMPARE_WITH_TIMEOUT(ask(socket_of(follower), status_request(), 500).states.size(), 2, 5000);

	/* And back (a deck's "Into a window", as RELEASE): the player gathered
	 * from its decks into a window whole, its two tracks tiles again; the
	 * window following it, with nothing left to follow, gone. */
	snurra_wire::message release;
	release.type = snurra_wire::RELEASE;
	release.index = 1;
	release.frame = QRect(40, 40, 1, 1);
	tell(decks, release);
	QString back;
	waited.restart();
	while (back.isEmpty() && waited.elapsed() < 40000) {
		for (const QString &path : sockets())
			if (path != decks && path != socket_of(window) && path != socket_of(follower)
			    && !path.endsWith(QLatin1String(snurra_wire::DECKS_SUFFIX)) && ask(path, status_request(), 500).states.size() == 2)
				back = path;
		QTest::qWait(100);
	}
	QVERIFY2(!back.isEmpty(), "the decks' player did not come back into a window whole");
	QTRY_COMPARE_WITH_TIMEOUT(ask(decks, status_request()).states.size(), 0, 5000);
	QVERIFY2(ended(follower, 10000), "the window following the decks stayed after they folded");
	QVERIFY2(ended(window, 10000), "the window the decks were opened from stayed after they folded");
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The holder's desktop (project.md sec 3b): TDE, dark, with no dark status
 * to ask -- only its kdeglobals says so. The player, through qtkit's
 * theme, comes up dark on it, as seen on the screen; $SNURRA_THEME=light
 * over the same desktop, light. Measured as the share of the window's
 * pixels darker than a third of full luma.
 */
void handover_test::a_dark_tde_desktop_gets_a_dark_player() {
	const QString name = start_x_server();
	if (name.isEmpty()) QSKIP("no Xvfb, no xdotool, or no free display number");
	if (QStandardPaths::findExecutable(QStringLiteral("import")).isEmpty()) QSKIP("no ImageMagick import to read the screen");
	QTemporaryDir home;
	QVERIFY(QDir(home.path()).mkpath(QStringLiteral(".trinity/share/config")));
	QFile kdeglobals(home.filePath(QStringLiteral(".trinity/share/config/kdeglobals")));
	QVERIFY(kdeglobals.open(QIODevice::WriteOnly));
	kdeglobals.write("[General]\nwindowBackground=0,42,78\nwindowForeground=220,220,220\n");
	kdeglobals.close();
	auto dark_share = [&](const QString &theme) -> double {
		QProcessEnvironment x11;
		x11.insert(QStringLiteral("DISPLAY"), name);
		x11.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("xcb"));
		x11.insert(QStringLiteral("QT_QPA_PLATFORMTHEME"), QString());
		x11.insert(QStringLiteral("HOME"), home.path());
		x11.insert(QStringLiteral("TDEHOME"), home.filePath(QStringLiteral(".trinity")));
		x11.insert(QStringLiteral("XDG_CURRENT_DESKTOP"), QStringLiteral("TDE"));
		x11.insert(QStringLiteral("SNURRA_THEME"), theme);
		QProcess *player = start({ QStringLiteral("--paused"), QStringLiteral("a.flac") }, QStringLiteral("null"), x11);
		if (!player->waitForStarted() || !wait_for_socket(socket_of(player))) return -1;
		snurra_wire::message where;
		where.type = snurra_wire::WHERE;
		QRect frame;
		QElapsedTimer waited;
		waited.start();
		while (!(frame = ask(socket_of(player), where).frame).isValid() && waited.elapsed() < 5000) QTest::qWait(100);
		QTest::qWait(500);
		const QString shot = m_dir->filePath(QStringLiteral("screen-%1.png").arg(theme.isEmpty() ? QStringLiteral("desktop") : theme));
		QProcess import;
		import.start(QStringLiteral("import"), { QStringLiteral("-display"), name, QStringLiteral("-window"), QStringLiteral("root"), shot });
		import.waitForFinished(10000);
		player->terminate();
		player->waitForFinished(3000);
		const QImage screen(shot);
		if (screen.isNull() || !frame.isValid()) return -1;
		const QRect inside = frame.intersected(screen.rect());
		qint64 dark = 0, all = 0;
		for (int y = inside.top(); y <= inside.bottom(); y += 2)
			for (int x = inside.left(); x <= inside.right(); x += 2) {
				const QColor c = screen.pixelColor(x, y);
				dark += 0.2126 * c.redF() + 0.7152 * c.greenF() + 0.0722 * c.blueF() < 1.0 / 3;
				++all;
			}
		return all ? double(dark) / all : -1;
	};
	const double on_tde = dark_share(QString());
	QVERIFY2(on_tde > 0.6, qPrintable(QStringLiteral("dark on a dark TDE desktop: %1 of the window dark").arg(on_tde)));
	const double asked_light = dark_share(QStringLiteral("light"));
	QVERIFY2(asked_light >= 0 && asked_light < 0.4, qPrintable(QStringLiteral("light when asked: %1 of the window dark").arg(asked_light)));
}

void handover_test::tiles_go_onto_decks_and_back_out_in_step() {
#ifdef CONFIG_SNURRA_DJ
	QProcess *decks = start({ QStringLiteral("--decks"), QStringLiteral("4") });
	QVERIFY(decks->waitForStarted());
	const QString deck_socket = m_dir->filePath(QStringLiteral("%1.decks.sock").arg(decks->processId()));
	QVERIFY(wait_for_socket(deck_socket));
	QCOMPARE(ask(deck_socket, status_request()).index, 4);

	QProcess *window = start({ QStringLiteral("one.flac") });
	QVERIFY(window->waitForStarted());
	QVERIFY(wait_for_socket(socket_of(window)));
	QTest::qWait(300);
	const snurra_tile_state given = ask(socket_of(window), status_request()).states.value(0);
	QVERIFY(given.playing);
	snurra_wire::message merge;
	merge.type = snurra_wire::MERGE_INTO;
	merge.path = deck_socket;
	merge.index = -1;
	merge.deck = 2;
	tell(socket_of(window), merge);
	QTRY_COMPARE_WITH_TIMEOUT(ask(deck_socket, status_request()).states.size(), 1, 5000);
	QTRY_VERIFY_WITH_TIMEOUT(ask(deck_socket, status_request()).stopped > 0, 3000);
	const snurra_wire::message taken = ask(deck_socket, status_request());
	const snurra_tile_state moved = taken.states.first();
	QCOMPARE(moved.column, 2);
	QCOMPARE(moved.source, QStringLiteral("one.flac"));
	QVERIFY(moved.playing);
	QVERIFY(taken.started <= taken.stopped);
	const qint64 expected = given.position_now(moved.sampled_at_us);
	QVERIFY2(qAbs(moved.position_us - expected) <= 2000,
	         qPrintable(QStringLiteral("position %1 us, expected %2").arg(moved.position_us).arg(expected)));
	QVERIFY2(ended(window, 5000), "the window, empty, stayed");

	/* A whole player: a train of two onto deck A, which unfolds by itself
	 * across the decks -- one player or its decks, no nesting on screen
	 * (sec 3f, 2026-11-24): its first on A, its second cued on B. */
	QProcess *train = start({ QStringLiteral("a.flac"), QStringLiteral("b.flac") });
	QVERIFY(train->waitForStarted());
	QVERIFY(wait_for_socket(socket_of(train)));
	QTest::qWait(300);
	QCOMPARE(ask(socket_of(train), status_request()).states.size(), 2);
	merge.deck = 0;
	tell(socket_of(train), merge);
	auto on_deck = [this, &deck_socket](int column) {
		for (const snurra_tile_state &state : ask(deck_socket, status_request()).states)
			if (state.column == column) return state;
		return snurra_tile_state{};
	};
	QTRY_COMPARE_WITH_TIMEOUT(on_deck(1).source, QStringLiteral("b.flac"), 5000);
	QCOMPARE(on_deck(0).source, QStringLiteral("a.flac"));
	QVERIFY(on_deck(0).player.empty());
	QVERIFY(on_deck(0).playing);
	QVERIFY(!on_deck(1).playing);
	QVERIFY(ended(train, 5000));

	/* Deck C out into a window of its own. */
	snurra_wire::message release;
	release.type = snurra_wire::RELEASE;
	release.index = 2;
	release.frame = QRect(40, 40, 1, 1);
	tell(deck_socket, release);
	QString adopted;
	QElapsedTimer waited;
	waited.start();
	while (adopted.isEmpty() && waited.elapsed() < 10000) {
		for (const QString &path : sockets()) {
			if (path == deck_socket) continue;
			const snurra_wire::message status = ask(path, status_request(), 500);
			if (status.states.size() == 1 && status.states.first().source == QStringLiteral("one.flac")) adopted = path;
		}
		QTest::qWait(100);
	}
	QVERIFY2(!adopted.isEmpty(), "no window took deck C");
	QVERIFY(ask(adopted, status_request()).states.first().playing);
	QTRY_COMPARE_WITH_TIMEOUT(ask(deck_socket, status_request()).states.size(), 2, 5000);

	/* Deck A, the train unfolded, out into a window: gathered back into
	 * one player and handed over whole, its two tracks tiles again, the
	 * first playing where deck A stood. */
	const snurra_tile_state holder = on_deck(0);
	release.index = 0;
	tell(deck_socket, release);
	QString unpacked;
	waited.restart();
	while (unpacked.isEmpty() && waited.elapsed() < 10000) {
		for (const QString &path : sockets()) {
			if (path == deck_socket || path == adopted) continue;
			if (ask(path, status_request(), 500).states.size() == 2) unpacked = path;
		}
		QTest::qWait(100);
	}
	QVERIFY2(!unpacked.isEmpty(), "deck A's player did not come out as its tiles");
	QMap<int, snurra_tile_state> tiles;
	for (const snurra_tile_state &state : ask(unpacked, status_request()).states) tiles.insert(state.column, state);
	QCOMPARE(tiles.value(0).source, QStringLiteral("a.flac"));
	QCOMPARE(tiles.value(1).source, QStringLiteral("b.flac"));
	QVERIFY(tiles.value(0).playing);
	QVERIFY(!tiles.value(1).playing);
	const qint64 player_at = holder.position_now(tiles.value(0).sampled_at_us);
	QVERIFY2(qAbs(tiles.value(0).position_us - player_at) <= 5000,
	         qPrintable(QStringLiteral("the first at %1 us, the player at %2").arg(tiles.value(0).position_us).arg(player_at)));
	QTRY_COMPARE_WITH_TIMEOUT(ask(deck_socket, status_request()).states.size(), 0, 5000);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * Started with no file, snurra opens its library (project.md sec 3b): no
 * tile of three minutes' silence, nothing playing -- and it stays, rather
 * than ending for want of a tile.
 */
void handover_test::started_with_nothing_it_plays_nothing() {
	QProcess *a = start({});
	QVERIFY(a->waitForStarted() && wait_for_socket(socket_of(a)));
	QTest::qWait(1500);
	QCOMPARE(a->state(), QProcess::Running);
	QCOMPARE(ask(socket_of(a), status_request()).states.size(), 0);
	a->terminate();
	QVERIFY(ended(a, 5000));
}

QProcess *handover_test::start_process_for_options(const QString &time) {
	return start({ QStringLiteral("-ss"), time, QStringLiteral("-volume"), QStringLiteral("50"), QStringLiteral("-speed"),
	               QStringLiteral("1.5"), QStringLiteral("--paused"), QStringLiteral("a.flac") });
}

/*
 * How long the X server on `display` has seen no input, in milliseconds,
 * as a screen saver or locker reads it (MIT-SCREEN-SAVER); -1 where it
 * cannot be asked. libX11 and libXss are resolved here rather than linked,
 * so the suite builds where they are not.
 */
static qint64 x_idle_ms(const QString &display) {
	struct info {
		unsigned long window;
		int state;
		int kind;
		unsigned long til_or_since;
		unsigned long idle;
		unsigned long event_mask;
	};
	using open_t = void *(*)(const char *);
	using close_t = int (*)(void *);
	using root_t = unsigned long (*)(void *);
	using query_t = int (*)(void *, unsigned long, info *);
	const auto open = reinterpret_cast<open_t>(QLibrary::resolve(QStringLiteral("X11"), 6, "XOpenDisplay"));
	const auto close = reinterpret_cast<close_t>(QLibrary::resolve(QStringLiteral("X11"), 6, "XCloseDisplay"));
	const auto root = reinterpret_cast<root_t>(QLibrary::resolve(QStringLiteral("X11"), 6, "XDefaultRootWindow"));
	const auto query = reinterpret_cast<query_t>(QLibrary::resolve(QStringLiteral("Xss"), 1, "XScreenSaverQueryInfo"));
	if (!open || !close || !root || !query) return -1;
	void *x = open(display.toLocal8Bit().constData());
	if (!x) return -1;
	info got {};
	const qint64 idle = query(x, root(x), &got) ? qint64(got.idle) : -1;
	close(x);
	return idle;
}

/*
 * A film playing keeps the screen saver and the locker away, as mplayer's
 * heartbeat does: on an X server nobody touches, past a half minute in, the
 * idle time a saver reads has been reset within the last half minute --
 * qtkit_awake's beat, half of the shortest wait a desktop offers.
 */
void handover_test::a_film_playing_keeps_the_screen_awake() {
	const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
	if (ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	const QString name = start_x_server();
	if (name.isEmpty()) QSKIP("no Xvfb, no xdotool, or no free display number");
	if (x_idle_ms(name) < 0) QSKIP("no libX11 or libXss to ask the server's idle time");
	const QString film = m_dir->filePath(QStringLiteral("film.mp4"));
	QProcess make;
	make.start(ffmpeg, { QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y"), QStringLiteral("-f"),
	                     QStringLiteral("lavfi"), QStringLiteral("-i"), QStringLiteral("testsrc=s=64x48:r=10:d=50"),
	                     QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"), QStringLiteral("sine=d=50"),
	                     QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p"), film });
	QVERIFY(make.waitForFinished(60000) && make.exitCode() == 0);

	QProcessEnvironment x11;
	x11.insert(QStringLiteral("DISPLAY"), name);
	x11.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("xcb"));
	QProcess *a = start({ QStringLiteral("-fs"), film }, QStringLiteral("null"), x11);
	QVERIFY(a->waitForStarted() && wait_for_socket(socket_of(a)));
	QTest::qWait(36000);
	const qint64 idle = x_idle_ms(name);
	qInfo("awake: the X server idle %lld ms, 36 seconds in", idle);
	QVERIFY2(idle >= 0 && idle < 30500, "the screen saver's idle time was not reset while the film played");
}

int run_handover_tests(int argc, char **argv) {
	handover_test test;
	return QTest::qExec(&test, argc, argv);
}
/*
 * A dmix fixes its period, and the 40 ms asked of it by default may be
 * two of them -- which underran 348 times a minute on the ml350's, writing
 * nothing but silence (output_alsa.cpp). So a period of 1024 frames, as
 * the holder's: three of them at the least, and a latency asked by name
 * kept as asked. Skipped where there is no loopback card or none free.
 */
void handover_test::alsa_keeps_three_of_a_dmixs_periods() {
	if (!QFile::exists(QStringLiteral("/proc/asound/Loopback"))) QSKIP("no snd-aloop card");
	const int sub = free_loopback_sub();
	if (sub < 0) QSKIP("no loopback subdevice free");
	const QString config = m_dir->filePath(QStringLiteral("periods.conf"));
	{
		QFile file(config);
		QVERIFY(file.open(QIODevice::WriteOnly));
		const int key = 0x5e010000 + int(QCoreApplication::applicationPid() & 0xffff);
		file.write(QStringLiteral("</usr/share/alsa/alsa.conf>\n"
		                          "pcm.snurra_periods_mix {\n"
		                          "\ttype dmix\n\tipc_key %1\n\tipc_perm 0600\n"
		                          "\tslave { pcm \"hw:Loopback,0,%2\" format S32_LE rate 48000 channels 2 "
		                          "period_size 1024 buffer_size 18432 }\n}\n"
		                          "pcm.snurra_periods { type plug slave.pcm \"snurra_periods_mix\" }\n")
		                   .arg(key)
		                   .arg(sub)
		                   .toUtf8());
	}
	const QByteArray config_before = qgetenv("ALSA_CONFIG_PATH");
	qputenv("ALSA_CONFIG_PATH", config.toLocal8Bit());
	auto restore = qScopeGuard([&config_before] {
		if (config_before.isNull()) qunsetenv("ALSA_CONFIG_PATH");
		else qputenv("ALSA_CONFIG_PATH", config_before);
		qunsetenv("SNURRA_LATENCY_MS");
	});
	qunsetenv("SNURRA_LATENCY_MS");
	{
		std::unique_ptr<snurra_output> output = snurra_open_output_alsa(QStringLiteral("snurra_periods"));
		QVERIFY2(output, "the test's dmix did not open");
		QCOMPARE(output->period(), 1024);
		const int64_t buffer = std::llround(double(output->latency_us()) * 48000 / 1e6);
		qInfo("by default: %lld frames in periods of %d", (long long)buffer, output->period());
		QVERIFY2(buffer >= 3 * 1024, qPrintable(QStringLiteral("%1 frames, fewer than three periods").arg(buffer)));
	}
	/* Held up, as on a loaded machine: a render 30 ms long leaves less than
	 * a period of the 64 ms queued, so the queue deepens before it runs
	 * dry, and the next like it is not even near. The frames go on in one
	 * line whatever the depth: each period is heard where the last ended. */
	{
		std::unique_ptr<snurra_output> output = snurra_open_output_alsa(QStringLiteral("snurra_periods"));
		QVERIFY2(output, "the test's dmix did not open");
		const int64_t first = output->latency_us();
		std::atomic<int> calls{ 0 };
		std::atomic<bool> late{ false };
		std::atomic<int64_t> gap_us{ 0 };
		std::mutex leads_guard;
		std::vector<int64_t> leads;
		/* What was really queued as each of the last 20 was asked for, a
		 * low one of them: the depth is only a number until it is. */
		auto queued = [&] {
			std::lock_guard lock(leads_guard);
			std::vector<int64_t> last(leads.end() - std::min<ptrdiff_t>(20, ptrdiff_t(leads.size())), leads.end());
			std::sort(last.begin(), last.end());
			return last.empty() ? int64_t(0) : last[last.size() / 4];
		};
		int64_t due = 0;
		QVERIFY(output->start([&](float *, int frames, int64_t present) {
			const int call = calls.fetch_add(1) + 1;
			if (call > 10 && due > 0) gap_us = std::max(gap_us.load(), std::abs(present - due));
			due = present + frames * int64_t(1000000) / 48000;
			{
				std::lock_guard lock(leads_guard);
				leads.push_back(present - snurra_clock_us());
			}
			if (late.exchange(false)) std::this_thread::sleep_for(std::chrono::milliseconds(30));
		}));
		QTRY_VERIFY_WITH_TIMEOUT(calls.load() > 30, 10000);
		const int64_t before = output->latency_us();
		const int64_t queued_before = queued();
		late = true;
		QTRY_VERIFY2_WITH_TIMEOUT(output->latency_us() > before, qPrintable(QStringLiteral("still %1 us").arg(output->latency_us())), 3000);
		const int from = calls.load();
		QTRY_VERIFY_WITH_TIMEOUT(calls.load() > from + 30, 10000);
		const int64_t queued_after = queued();
		QVERIFY2(queued_after > queued_before + 10000, qPrintable(QStringLiteral("%1 us queued, %2 before").arg(queued_after).arg(queued_before)));
		output->stop();
		qInfo("the queue from %lld us to %lld, at the deepest %lld; %d underruns; a period at most %lld us from the end of the last", (long long)first,
		      (long long)output->latency_us(), (long long)output->deepest_us(), output->underruns(), (long long)gap_us.load());
		QVERIFY(output->deepest_us() >= before + 21000);
		if (output->underruns() == 0) QVERIFY2(gap_us.load() < 5000, qPrintable(QString::number(gap_us.load())));
	}
	qputenv("SNURRA_LATENCY_MS", "40");
	{
		std::unique_ptr<snurra_output> output = snurra_open_output_alsa(QStringLiteral("snurra_periods"));
		QVERIFY2(output, "the test's dmix did not open");
		const int64_t buffer = std::llround(double(output->latency_us()) * 48000 / 1e6);
		QCOMPARE(buffer, int64_t(2048));
	}
}

/* How deep the output's queue is kept (output.h, snurra_queue_depth):
 * three periods while the thread is in time; one more for each time it came
 * back with less than one left, two where it ran dry, no further than the
 * most; one less after a minute that would have borne it, and not where the
 * minute was too near for that. */
void handover_test::the_queue_deepens_when_late_and_comes_back() {
	snurra_queue_depth depth;
	depth.set(1024, 3072, 12000, 48000);
	QCOMPARE(depth.frames(), 3072);
	for (int i = 0; i < 100; ++i) QVERIFY(!depth.came_back(2048));
	QVERIFY(depth.came_back(500));
	QCOMPARE(depth.frames(), 4096);
	QVERIFY(depth.came_back(0));
	QCOMPARE(depth.frames(), 6144);
	for (int i = 0; i < 20; ++i) depth.came_back(0);
	QCOMPARE(depth.frames(), 12000);
	QVERIFY(!depth.came_back(0));   /* no deeper, and not said again */
	/* A minute is 2813 periods of 1024. One of them near: it stays. */
	auto minute = [&](int nearest) {
		int changes = 0;
		for (int i = 0; i < 2813; ++i) changes += depth.came_back(i == 1000 ? nearest : 9000);
		return changes;
	};
	QCOMPARE(minute(1500), 0);
	QCOMPARE(depth.frames(), 12000);
	QCOMPARE(minute(4000), 1);
	QCOMPARE(depth.frames(), 12000 - 1024);
	for (int i = 0; i < 20; ++i) minute(4000);
	QVERIFY(depth.frames() >= 3072 && depth.frames() < 3072 + 1024);   /* and no shallower */
	/* Held as asked: a least that is the most. */
	depth.set(128, 256, 256, 48000);
	QVERIFY(!depth.came_back(0));
	QCOMPARE(depth.frames(), 256);
}

/* No thread asks for real time unless the user does (the holder,
 * 2026-12-30: "it is very dangerous if flaws exist"). */
void handover_test::no_thread_is_realtime_unless_asked() {
	const QByteArray before = qgetenv("SNURRA_REALTIME");
	const auto restore = qScopeGuard([&] {
		if (before.isNull()) qunsetenv("SNURRA_REALTIME");
		else qputenv("SNURRA_REALTIME", before);
		QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("audio/realtime"));
	});
	qunsetenv("SNURRA_REALTIME");
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("audio/realtime"));
	auto asked = [] {
		bool took = false;
		int policy = -1;
		std::thread([&] {
			took = snurra_audio_thread_realtime(QStringLiteral("test"));
			sched_param param{};
			pthread_getschedparam(pthread_self(), &policy, &param);
		}).join();
		return std::pair(took, policy);
	};
	/* What it runs at otherwise is the machine's: a suite running for
	 * minutes is put behind the rest from outside (SCHED_IDLE) here. */
	int stands = -1;
	sched_param own{};
	pthread_getschedparam(pthread_self(), &stands, &own);
	QVERIFY(stands != SCHED_FIFO && stands != SCHED_RR);
	QCOMPARE(asked(), std::pair(false, stands));
	/* Asked for, the answer is the system's: taken, or refused and on. */
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("audio/realtime"), true);
	const auto [took, policy] = asked();
	QCOMPARE(policy, took ? int(SCHED_FIFO) : stands);
}

#include "handover_test.moc"
