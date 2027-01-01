/*
 * The estate's music (app/estate.h, project.md sec 3b) against a real
 * fuzznetd -- built from the vendored fuzznet by `make test` and named by
 * $SNURRA_FUZZNETD -- in a store of its own: a file stored and catalogued
 * through fuzznet's typed calls, listed by the player and played from the
 * node's bytes, read on and sought. No stand-in for the node: the holder
 * (2026-11-14), these projects become stable by being used rigorously.
 */
#include <QUdpSocket>
#include <QProcess>
#include <QTemporaryDir>
#include <QtTest>

#include <cmath>
#include <atomic>
#include <csignal>
#include <sys/prctl.h>

#include "estate.h"
#include "estate_node.h"
#include "estate_page.h"
#include "snurra/beats.h"
#include "snurra/library.h"
#include "snurra/node.h"
#include "snurra/tile.h"
#include "snurra/source.h"

#include <QAbstractItemModel>
#include <QCheckBox>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QSettings>
#include <QSignalSpy>
#include <QTreeView>

namespace {

constexpr int RATE = 48000;

/* A mono 16-bit WAV of `frames` frames, each `sample(i)`. */
QByteArray wav_of(int frames, const std::function<int(int)> &sample) {
	QByteArray data;
	for (int i = 0; i < frames; ++i) {
		const qint16 v = qint16(sample(i));
		data.append(reinterpret_cast<const char *>(&v), 2);
	}
	auto le32 = [](quint32 v) { return QByteArray(reinterpret_cast<const char *>(&v), 4); };
	auto le16 = [](quint16 v) { return QByteArray(reinterpret_cast<const char *>(&v), 2); };
	return "RIFF" + le32(quint32(36 + data.size())) + "WAVEfmt " + le32(16) + le16(1) + le16(1) + le32(RATE)
	       + le32(RATE * 2) + le16(2) + le16(16) + "data" + le32(quint32(data.size())) + data;
}

/* Crossings up through zero a second, in the left channel. */
double frequency(const std::vector<float> &left) {
	int crossings = 0;
	for (size_t i = 1; i < left.size(); ++i)
		if (left[i - 1] < 0 && left[i] >= 0) ++crossings;
	return left.empty() ? 0 : crossings * double(RATE) / double(left.size());
}

}   // namespace

class estate_test : public QObject {
	Q_OBJECT

private slots:
	void initTestCase();
	void cleanupTestCase();
	void a_catalogued_file_is_listed_and_played_from_the_node();
	void no_node_says_so_and_lists_nothing();
	void the_library_lists_the_estate_beside_the_folder();
	void a_file_on_another_host_plays_as_it_arrives();
	void a_tunes_grid_comes_from_what_its_host_heard();
	void a_sets_tracklist_comes_from_the_estate();
	void a_node_of_its_own_runs_while_wanted_and_not_at_rest();
	void a_node_of_its_own_joins_by_a_code_and_plays_the_others_tunes();
	void the_page_keeps_the_choice_and_says_what_is_no_code();

private:
	/* A WAV stored on the node and catalogued as `title`: its root. */
	QByteArray catalogue(const QString &title, const QByteArray &wav, const QByteArray &kind = "audio");
	QTemporaryDir m_dir{ QStringLiteral("/tmp/snurra-estate.XXXXXX") };   /* short: a socket path is */
	QProcess m_node;
	QString m_socket;
	quint16 m_port = 0;
};

void estate_test::initTestCase() {
	/* Under test/estate_two_hosts.py: its B, already running, and no node
	 * of our own. */
	if (!qEnvironmentVariable("SNURRA_ESTATE_ROOT").isEmpty()) {
		m_socket = qEnvironmentVariable("SNURRA_FUZZNET_SOCKET");
		QVERIFY2(!m_socket.isEmpty(), "two hosts, and no socket for B");
		return;
	}
	const QString daemon = qEnvironmentVariable("SNURRA_FUZZNETD");
	if (daemon.isEmpty() || !QFileInfo(daemon).isExecutable())
		QSKIP("no fuzznetd: `make test` builds one from the vendored fuzznet and names it in $SNURRA_FUZZNETD");
	QVERIFY(m_dir.isValid());
	const QString store = m_dir.filePath(QStringLiteral("store"));
	QVERIFY(QDir().mkpath(store));
	const QStringList capability{ QStringLiteral("--fuzznet-service=1"), QStringLiteral("--fuzznet-product=1") };
	QProcess root;
	root.start(daemon, QStringList{ QStringLiteral("--fuzznet-dir=") + store, QStringLiteral("--new-root") } + capability);
	QVERIFY(root.waitForFinished(20000));
	QVERIFY2(root.exitCode() == 0, root.readAllStandardError().constData());
	m_socket = m_dir.filePath(QStringLiteral("s"));
	/* Gone with this process, however it ends: a daemon a crashed test
	 * left would hold its port and store for ever. */
	m_node.setChildProcessModifier([] { ::prctl(PR_SET_PDEATHSIG, SIGKILL); });
	m_node.setProcessChannelMode(QProcess::ForwardedErrorChannel);
	m_node.setStandardOutputFile(QProcess::nullDevice());
	qputenv("SNURRA_FUZZNET_SOCKET", m_socket.toLocal8Bit());
	/* On a port the system says is free -- one made from the process id
	 * was another project's node's (2026-12-10) -- and on another where
	 * it was taken between the asking and the node's start, which ends
	 * the node at once. */
	QString error;
	for (int attempt = 0; attempt < 5; ++attempt) {
		quint16 port = 0;
		{
			QUdpSocket free;
			QVERIFY(free.bind(QHostAddress::AnyIPv4, 0));
			port = m_port = free.localPort();
		}
		m_node.start(daemon, QStringList{ QStringLiteral("--socket=") + m_socket, QStringLiteral("--fuzznet-dir=") + store,
		                                  QStringLiteral("--log-dir=") + m_dir.filePath(QStringLiteral("log")),
		                                  QStringLiteral("--udp-port=") + QString::number(port) }
		                         + capability);
		QVERIFY(m_node.waitForStarted(5000));
		/* Up once it answers: an empty catalogue, not "not running". */
		error = QStringLiteral("not asked");
		QElapsedTimer waited;
		waited.start();
		while (waited.elapsed() < 15000 && m_node.state() != QProcess::NotRunning) {
			error.clear();
			snurra_estate_list(&error);
			if (error.isEmpty()) return;
			QTest::qWait(100);
		}
		if (m_node.state() != QProcess::NotRunning) break;   /* up, and silent: no port's fault */
	}
	QVERIFY2(error.isEmpty(), qPrintable(error));
}

void estate_test::cleanupTestCase() {
	qunsetenv("SNURRA_FUZZNET_SOCKET");
	if (m_node.state() != QProcess::NotRunning) {
		m_node.terminate();
		if (!m_node.waitForFinished(5000)) {
			m_node.kill();
			m_node.waitForFinished(5000);
		}
	}
}

/*
 * A 440 Hz tone of 3 s stored on the node and catalogued "Tone A": listed
 * with its name, this host holding it; opened as "fuzznet:ROOT" it plays
 * 440 Hz for 3 s through the node's slices; and a second file, whose
 * samples count the frame, sought back and forth gives the very frames
 * the file gives opened by path.
 */
void estate_test::a_catalogued_file_is_listed_and_played_from_the_node() {
	const QString tone = m_dir.filePath(QStringLiteral("tone.wav"));
	{
		QFile file(tone);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(wav_of(3 * RATE, [](int i) { return int(12000 * std::sin(2 * M_PI * 440 * i / double(RATE))); }));
	}
	fzn_rpc_t call;
	fzn_rpc_init(&call);
	QCOMPARE(fzn_rpc_set_node_socket(&call, m_socket.toLocal8Bit().constData()), 0);
	fzn_rpc_blob_add_resp_t added{};
	const QByteArray path = tone.toLocal8Bit();
	QVERIFY2(fzn_rpc_blob_add(&call, path.constData(), size_t(path.size()), FZN_RPC_BLOB_TIER_PRIVATE, &added) == FZN_RPC_OK,
	         call.error);
	fzn_rpc_library_add_req_t entry{};
	memcpy(entry.root, added.root, sizeof entry.root);
	memcpy(entry.content_key, added.key, sizeof entry.content_key);
	entry.size = added.byte_len;
	entry.duration_ms = 3000;
	const QByteArray name("Tone A"), kind("audio");
	memcpy(entry.name, name.constData(), size_t(name.size()));
	entry.name_len = size_t(name.size());
	memcpy(entry.kind, kind.constData(), size_t(kind.size()));
	entry.kind_len = size_t(kind.size());
	QVERIFY2(fzn_rpc_library_add(&call, &entry) == FZN_RPC_OK, call.error);

	QString error;
	const std::vector<snurra_estate_file> files = snurra_estate_list(&error);
	QVERIFY2(error.isEmpty(), qPrintable(error));
	const auto found = std::find_if(files.begin(), files.end(), [](const snurra_estate_file &f) { return f.name == QLatin1String("Tone A"); });
	QVERIFY2(found != files.end(), qPrintable(QStringLiteral("%1 files listed, none Tone A").arg(files.size())));
	QCOMPARE(found->kind, QStringLiteral("audio"));
	QCOMPARE(found->root, QByteArray(reinterpret_cast<const char *>(added.root), 32));
	QVERIFY(found->here);
	QVERIFY(found->holders >= 1);

	const QString named = snurra_estate_name(added.root);
	uint8_t back[32];
	QVERIFY(snurra_estate_root(named, back) && memcmp(back, added.root, 32) == 0);
	QVERIFY(!snurra_estate_root(QStringLiteral("fuzznet:xyz"), back));

	snurra_estate_install();
	/* Titled by its catalogued name, not its 64 hex digits. */
	QCOMPARE(snurra_title_of(named), QStringLiteral("Tone A"));
	QCOMPARE(snurra_title_of(QStringLiteral("/music/x.mp3")), QStringLiteral("x"));   /* as names are shown (names.h) */
	std::unique_ptr<snurra_source> source = snurra_open_source(named, RATE, RATE);
	QVERIFY(source);
	QVERIFY2(source->length() > 0, "a silent stand-in, not the node's file");
	qInfo("Tone A from the node: %lld frames", (long long)source->length());
	QVERIFY(std::abs(source->length() - 3 * RATE) < RATE / 50);
	std::vector<float> left;
	std::vector<float> block(2 * 4096);
	for (int n; (n = source->read(block.data(), 4096)) > 0;)
		for (int i = 0; i < n; ++i) left.push_back(block[size_t(2 * i)]);
	const double hz = frequency(left);
	qInfo("read %zu frames, %.1f Hz", left.size(), hz);
	QVERIFY(std::abs(double(left.size()) - 3 * RATE) < RATE / 50);
	QVERIFY2(std::abs(hz - 440) < 2, qPrintable(QString::number(hz)));

	/* Sought: a second file whose samples count the frame. */
	const QString ramp = m_dir.filePath(QStringLiteral("ramp.wav"));
	{
		QFile file(ramp);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(wav_of(3 * RATE, [](int i) { return (i / 2) % 30000; }));
	}
	const QByteArray ramp_path = ramp.toLocal8Bit();
	fzn_rpc_blob_add_resp_t ramp_added{};
	QVERIFY2(fzn_rpc_blob_add(&call, ramp_path.constData(), size_t(ramp_path.size()), FZN_RPC_BLOB_TIER_PRIVATE, &ramp_added) == FZN_RPC_OK,
	         call.error);
	std::unique_ptr<snurra_source> counted = snurra_open_source(snurra_estate_name(ramp_added.root), RATE, RATE);
	QVERIFY(counted && counted->length() > 0);
	/* Against the file itself, opened by path: the node's bytes must
	 * play exactly as it does (a mono file comes out 3 dB down a side,
	 * 18000 as 12728, either way). At several places, back and forth. */
	std::unique_ptr<snurra_source> local = snurra_open_source(ramp, RATE, RATE);
	QVERIFY(local && local->length() == counted->length());
	for (int64_t at : { int64_t(2 * RATE), int64_t(RATE / 3), int64_t(5 * RATE / 2), int64_t(0), int64_t(3 * RATE - 100) }) {
		counted->seek(at);
		local->seek(at);
		std::vector<float> theirs(2 * 64), ours(2 * 64);
		QCOMPARE(counted->read(theirs.data(), 64), local->read(ours.data(), 64));
		QVERIFY2(theirs == ours, qPrintable(QStringLiteral("frames from %1 differ").arg(at)));
		const int expected = int(std::lround((at / 2) % 30000 * M_SQRT1_2));
		const int heard = int(std::lround(double(theirs[0]) * 32768));
		QVERIFY2(std::abs(heard - expected) <= 1, qPrintable(QStringLiteral("at %1: %2, not %3").arg(at).arg(heard).arg(expected)));
	}
	qInfo("sought to five places, back and forth: the node's frames are the file's");
}

QByteArray estate_test::catalogue(const QString &title, const QByteArray &wav, const QByteArray &kind) {
	const QString path = m_dir.filePath(title + QStringLiteral(".wav"));
	QFile file(path);
	if (!file.open(QIODevice::WriteOnly)) return QByteArray();
	file.write(wav);
	file.close();
	fzn_rpc_t call;
	fzn_rpc_init(&call);
	if (fzn_rpc_set_node_socket(&call, m_socket.toLocal8Bit().constData()) != 0) return QByteArray();
	fzn_rpc_blob_add_resp_t added{};
	const QByteArray local = path.toLocal8Bit();
	if (fzn_rpc_blob_add(&call, local.constData(), size_t(local.size()), FZN_RPC_BLOB_TIER_PRIVATE, &added) != FZN_RPC_OK) {
		qWarning("blob add: %s", call.error);
		return QByteArray();
	}
	fzn_rpc_library_add_req_t entry{};
	memcpy(entry.root, added.root, sizeof entry.root);
	memcpy(entry.content_key, added.key, sizeof entry.content_key);
	entry.size = added.byte_len;
	const QByteArray name = title.toUtf8();
	memcpy(entry.name, name.constData(), size_t(std::min<qsizetype>(name.size(), 255)));
	entry.name_len = size_t(std::min<qsizetype>(name.size(), 255));
	memcpy(entry.kind, kind.constData(), size_t(kind.size()));
	entry.kind_len = size_t(kind.size());
	if (fzn_rpc_library_add(&call, &entry) != FZN_RPC_OK) {
		qWarning("library add: %s", call.error);
		return QByteArray();
	}
	return QByteArray(reinterpret_cast<const char *>(added.root), 32);
}

/* No node at the socket: nothing listed, and the reason in words. */
void estate_test::no_node_says_so_and_lists_nothing() {
	const QByteArray kept = qgetenv("SNURRA_FUZZNET_SOCKET");
	qputenv("SNURRA_FUZZNET_SOCKET", m_dir.filePath(QStringLiteral("nobody")).toLocal8Bit());
	QString error;
	const std::vector<snurra_estate_file> files = snurra_estate_list(&error);
	qputenv("SNURRA_FUZZNET_SOCKET", kept);
	QVERIFY(files.empty());
	qInfo("no node: %s", qPrintable(error));
	QVERIFY(error.contains(QLatin1String("not running")));
}

/*
 * The library (the player's, through snurra_estate_offer): Tone A,
 * catalogued in the test before, is a row named so and held "on this
 * host", beside the folder's own file; played, it is asked for by its
 * "fuzznet:ROOT", which a tile is given as it is. A change of folder
 * keeps it; listed again, it is one row still.
 */
void estate_test::the_library_lists_the_estate_beside_the_folder() {
	QTemporaryDir folder;
	QFile local(folder.filePath(QStringLiteral("local.wav")));
	QVERIFY(local.open(QIODevice::WriteOnly));
	local.write(wav_of(RATE, [](int) { return 0; }));
	local.close();
	QVERIFY(!catalogue(QStringLiteral("Tone L"), wav_of(RATE, [](int i) { return int(8000 * std::sin(2 * M_PI * 330 * i / double(RATE))); }))
	             .isEmpty());
	/* Its beat kept before, by its lasting name: the row shows it, as a
	 * folder's file kept shows its BPM and key. */
	snurra_estate_install();
	std::vector<snurra_estate_file> listed = snurra_estate_list(nullptr);
	const auto tone_l = std::find_if(listed.begin(), listed.end(), [](const snurra_estate_file &f) { return f.name == QLatin1String("Tone L"); });
	QVERIFY(tone_l != listed.end());
	const QString tone_l_name = snurra_estate_name(reinterpret_cast<const uint8_t *>(tone_l->root.constData()));
	snurra_beat_grid kept;
	kept.rate = RATE;
	kept.period = 24000;
	kept.key = 21;
	snurra_cache_beats(tone_l_name, -1, kept);
	snurra_beat_grid back;
	QVERIFY2(snurra_cached_beats(tone_l_name, -1, RATE, back), "a lasting name's grid was not kept");
	QCOMPARE(back.period, 24000.0);
	snurra_library library(folder.path());
	snurra_estate_offer(&library);
	QAbstractItemModel *model = library.findChild<QTreeView *>()->model();
	auto row_of = [&](const QString &title) {
		for (int row = 0; row < model->rowCount(); ++row)
			if (model->index(row, 0).data().toString() == title) return row;
		return -1;
	};
	QTRY_VERIFY_WITH_TIMEOUT(row_of(QStringLiteral("Tone L")) >= 0, 10000);
	QTRY_VERIFY_WITH_TIMEOUT(row_of(QStringLiteral("local")) >= 0, 5000);
	const int tone = row_of(QStringLiteral("Tone L"));
	QCOMPARE(model->index(tone, 4).data().toString(), QStringLiteral("on this host"));
	QCOMPARE(model->index(tone, 2).data().toString(), QStringLiteral("120.0"));
	QCOMPARE(model->index(tone, 3).data().toString(), QStringLiteral("8A Am"));
	const QString name = library.shown().at(tone);
	uint8_t root[32];
	QVERIFY2(snurra_estate_root(name, root), qPrintable(name));
	QCOMPARE(snurra_source_of(name), name);
	QVERIFY(snurra_source_of(QStringLiteral("tone:440")) == QStringLiteral("tone:440"));
	QVERIFY(snurra_source_of(QStringLiteral("local.wav")).startsWith(QLatin1Char('/')));

	QSignalSpy asked(&library, &snurra_library::play_requested);
	QTreeView *view = library.findChild<QTreeView *>();
	emit view->doubleClicked(model->index(tone, 0));
	QCOMPARE(asked.size(), 1);
	QCOMPARE(asked.at(0).at(0).toString(), name);

	QTemporaryDir other;
	library.set_folder(other.path());
	QTRY_VERIFY_WITH_TIMEOUT(!library.scanning(), 5000);
	QVERIFY(row_of(QStringLiteral("Tone L")) >= 0);
	QVERIFY(row_of(QStringLiteral("local")) < 0);
	snurra_estate_offer(&library);
	QTest::qWait(1500);
	int tones = 0;
	for (int row = 0; row < model->rowCount(); ++row)
		if (model->index(row, 0).data().toString() == QLatin1String("Tone L")) ++tones;
	QCOMPARE(tones, 1);
}

/*
 * A file another of the user's hosts holds (test/estate_two_hosts.py: A
 * holds it, B -- the node at $SNURRA_FUZZNET_SOCKET -- has only its name and
 * reference): not here at first; played, B's fetch is moved to where the
 * reader is, and what plays is every frame of the file itself, opened by
 * path where A was given it; sought ahead into what may not have arrived,
 * it waits and goes on from the very frame. Only when the script runs it.
 */
void estate_test::a_file_on_another_host_plays_as_it_arrives() {
	const QString root_hex = qEnvironmentVariable("SNURRA_ESTATE_ROOT");
	const QString original = qEnvironmentVariable("SNURRA_ESTATE_FILE");
	if (root_hex.isEmpty() || original.isEmpty()) QSKIP("two hosts: run by test/estate_two_hosts.py");
	uint8_t root[32];
	QVERIFY(snurra_estate_root(QStringLiteral("fuzznet:") + root_hex, root));
	auto bytes = std::make_shared<snurra_estate_bytes>(root);
	qInfo("on B at first: fetch begun %d, size %lld, whole here %d, the node said: %s", int(bytes->begun()),
	      (long long)bytes->size(), int(bytes->has(0, std::max<int64_t>(1, bytes->size()))), qPrintable(bytes->last_error()));
	QVERIFY2(bytes->begun(), "B held the file already: nothing would arrive");
	QElapsedTimer took;
	took.start();
	std::unique_ptr<snurra_source> arriving = snurra_open_source(bytes, QStringLiteral("song.wav"), RATE, nullptr);
	QVERIFY2(arriving, "not opened from B");
	std::unique_ptr<snurra_source> local = snurra_open_source(original, RATE, RATE);
	QVERIFY(local && local->length() > 0);
	/* Ahead first, into the middle: it waits there for the bytes. */
	const int64_t middle = local->length() / 2;
	arriving->seek(middle);
	local->seek(middle);
	std::vector<float> theirs(2 * 256), ours(2 * 256);
	int got = 0;
	while (got == 0 && took.elapsed() < 60000) {
		got = arriving->read(theirs.data(), 256);
		if (got == 0) QTest::qWait(20);
	}
	QCOMPARE(got, local->read(ours.data(), 256));
	QVERIFY2(theirs == ours, "the frames from the middle differ");
	qInfo("the middle, from B, after %lld ms; the fetch moved %d time(s)", (long long)took.elapsed(), bytes->wants_asked());
	/* Then the whole, from the start, frame for frame. */
	arriving->seek(0);
	local->seek(0);
	int64_t frames = 0;
	std::vector<float> a(2 * 4096), b(2 * 4096);
	while (took.elapsed() < 120000) {
		const int n = arriving->read(a.data(), 4096);
		if (n == 0 && !arriving->at_end()) {
			QTest::qWait(10);
			continue;
		}
		const int m = local->read(b.data(), n > 0 ? n : 4096);
		QCOMPARE(n > 0 ? n : 0, m > 0 ? m : 0);
		if (n <= 0) break;
		QVERIFY2(std::equal(a.begin(), a.begin() + 2 * n, b.begin()), qPrintable(QStringLiteral("frames from %1 differ").arg(frames)));
		frames += n;
	}
	qInfo("played %lld frames from B in %lld ms, every one the file's own; told %d time(s), %d missing, the fetch moved %d time(s)",
	      (long long)frames, (long long)took.elapsed(), bytes->wants_told(), bytes->wants_missing(), bytes->wants_asked());
	QCOMPARE(frames, local->length());
	/* The reader said where it was; and where its bytes were missing then,
	 * the fetch was moved there. Under load the fetch can outrun the
	 * reader, the middle here before it is asked for, and then no move
	 * is owed (seen twice in full runs, 2026-12; 3 of 3 alone). */
	QVERIFY2(bytes->wants_told() >= 1, "the reader never said where it was");
	QVERIFY2(bytes->wants_missing() == 0 || bytes->wants_asked() >= 1, "B's fetch was never moved to the reader");
}

int run_estate_tests(int argc, char **argv) {
	estate_test test;
	return QTest::qExec(&test, argc, argv);
}


/*
 * What the host holding a tune heard (fuzznet's music catalogue, its sec
 * 1457): a kick at 120 BPM, its first beat at a quarter second, stored as
 * music; once the node has heard it, its grid comes from the catalogue --
 * nothing kept here, nothing analysed here -- at the rate asked. Without
 * the estate's heard grids nothing is found and it fails.
 */
void estate_test::a_tunes_grid_comes_from_what_its_host_heard() {
	if (!qEnvironmentVariable("SNURRA_ESTATE_ROOT").isEmpty()) QSKIP("one host's test");
	const int first = RATE / 4, period = RATE / 2;
	const QByteArray wav = wav_of(20 * RATE, [=](int i) {
		if (i < first) return 0;
		const double t = double((i - first) % period) / RATE;
		return int(24000 * std::exp(-t * 18) * std::sin(2 * M_PI * 55 * t));
	});
	const QByteArray root = catalogue(QStringLiteral("Kick 120"), wav, "audio/wav");
	QCOMPARE(root.size(), 32);
	const QString name = snurra_estate_name(reinterpret_cast<const uint8_t *>(root.constData()));

	/* The node hears it on its own, in a child, a tune at a time. */
	snurra_estate_tune heard;
	QElapsedTimer waited;
	waited.start();
	while (waited.elapsed() < 60000) {
		QString error;
		for (const snurra_estate_tune &tune : snurra_estate_music(&error))
			if (tune.name == name) heard = tune;
		if (!heard.bpm.isEmpty()) break;
		QTest::qWait(250);
	}
	qInfo("the node heard it after %lld ms: bpm %s, beat %s, key \"%s\", loudness %s, peak %s", waited.elapsed(),
	      qPrintable(heard.bpm), qPrintable(heard.beat), qPrintable(heard.key), qPrintable(heard.loudness),
	      qPrintable(heard.peak));
	QVERIFY2(!heard.bpm.isEmpty(), "the node never heard the tune");
	/* And asked alone, by its root: the same row. */
	snurra_estate_tune alone;
	QString why;
	QCOMPARE(snurra_estate_music_one(name, alone, &why), 1);
	QCOMPARE(alone.bpm, heard.bpm);
	QCOMPARE(alone.beat, heard.beat);

	snurra_estate_install();
	snurra_beat_grid grid;
	waited.restart();
	bool found = false;
	while (!(found = snurra_cached_beats(name, -1, 44100, grid)) && waited.elapsed() < 15000) QTest::qWait(250);
	QVERIFY2(found, "no grid for the tune the node heard");
	QCOMPARE(grid.rate, 44100);
	QVERIFY2(std::abs(grid.bpm() - 120) < 0.1, qPrintable(QString::number(grid.bpm())));
	/* At 44100, the quarter second the tune began its beat at. */
	QVERIFY2(std::abs(grid.first - 0.25 * 44100) < 0.02 * 44100, qPrintable(QString::number(grid.first)));
	/* The level match's numbers, as heard. */
	QVERIFY(grid.loudness_known);
	QCOMPARE(grid.loudness, heard.loudness.toDouble());
	QCOMPARE(grid.peak, heard.peak.toDouble());
	QVERIFY(grid.peak > 0);
	/* A sound other than the default is not what the host heard. */
	snurra_beat_grid other;
	QVERIFY(!snurra_cached_beats(name, 1, 44100, other));
	/* And its row in the browser, as heard: no key found in a kick. */
	QTemporaryDir empty;
	snurra_library library(empty.path());
	snurra_estate_offer(&library);
	QAbstractItemModel *model = library.findChild<QTreeView *>()->model();
	auto row_of = [&](const QString &title) {
		for (int row = 0; row < model->rowCount(); ++row)
			if (model->index(row, 0).data().toString() == title) return row;
		return -1;
	};
	QTRY_VERIFY_WITH_TIMEOUT(row_of(QStringLiteral("Kick 120")) >= 0, 10000);
	QCOMPARE(model->index(row_of(QStringLiteral("Kick 120")), 2).data().toString(), QStringLiteral("120.0"));
}

/*
 * A set's tracklist (fuzznet's sec 1472; its inbox 20261126T1722Z): "Set.wav"
 * and "Set.cue" stored side by side, the node links the sheet to the tune
 * as its tracklist, and a fuzznet:ROOT tile shows the sheet's tracks as its
 * chapters -- read off the UI thread, fetched by root. And a Matroska mix
 * with chapters of its own and no sheet: its container's, read through a
 * second reader of the node's bytes. Without the estate's chapters
 * resolver the first fails; without a source's chapters, the second.
 */
void estate_test::a_sets_tracklist_comes_from_the_estate() {
	if (!qEnvironmentVariable("SNURRA_ESTATE_ROOT").isEmpty()) QSKIP("one host's test");
	snurra_estate_install();
	const QByteArray set = catalogue(QStringLiteral("Set.wav"), wav_of(10 * RATE, [](int i) {
		return int(8000 * std::sin(2 * M_PI * 330 * i / double(RATE)));
	}), "audio/wav");
	QCOMPARE(set.size(), 32);
	const QByteArray sheet = "PERFORMER \"Someone\"\nTITLE \"A set\"\nFILE \"Set.wav\" WAVE\n"
	                         "  TRACK 01 AUDIO\n    TITLE \"Opening\"\n    INDEX 01 00:00:00\n"
	                         "  TRACK 02 AUDIO\n    TITLE \"Peak\"\n    PERFORMER \"Other\"\n    INDEX 01 00:04:37\n";
	const QByteArray sheet_root = catalogue(QStringLiteral("Set.cue"), sheet, "text/plain");
	QCOMPARE(sheet_root.size(), 32);
	/* A sheet is no tune, asked alone. */
	snurra_estate_tune not_one;
	QCOMPARE(snurra_estate_music_one(snurra_estate_name(reinterpret_cast<const uint8_t *>(sheet_root.constData())), not_one, nullptr), 0);
	const QString name = snurra_estate_name(reinterpret_cast<const uint8_t *>(set.constData()));
	bool linked = false;
	QElapsedTimer waited;
	waited.start();
	while (!linked && waited.elapsed() < 30000) {
		for (const snurra_estate_tune &tune : snurra_estate_music(nullptr))
			if (tune.name == name && tune.tracklist.size() == 32) linked = true;
		if (!linked) QTest::qWait(250);
	}
	QVERIFY2(linked, "the node never linked the sheet to the tune");
	/* The player's own view of the catalogue is a few seconds behind the
	 * node's at most. */
	std::vector<snurra_chapter> read;
	waited.restart();
	while ((read = snurra_chapters_of_name(name, {})).empty() && waited.elapsed() < 10000) QTest::qWait(250);
	QCOMPARE(int(read.size()), 2);
	QCOMPARE(read[0].start_us, 0);
	QCOMPARE(read[0].title, QStringLiteral("Someone - Opening"));
	QCOMPARE(read[1].start_us, qint64(4) * 1000000 + 37 * 1000000 / 75);
	QCOMPARE(read[1].title, QStringLiteral("Other - Peak"));
	{
		snurra_node node;
		snurra_tile_state state;
		state.source = name;
		state.duration_us = 10000000;
		snurra_tile *tile = node.add_tile(state);
		node.show();
		QTRY_COMPARE_WITH_TIMEOUT(tile->chapter_count(), 2, 10000);
	}

	const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
	if (ffmpeg.isEmpty()) QSKIP("no ffmpeg for the Matroska mix");
	const QString meta = m_dir.filePath(QStringLiteral("mix-chapters.txt"));
	{
		QFile file(meta);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(";FFMETADATA1\n[CHAPTER]\nTIMEBASE=1/1000\nSTART=0\nEND=3000\ntitle=One\n"
		           "[CHAPTER]\nTIMEBASE=1/1000\nSTART=3000\nEND=6000\ntitle=Two\n");
	}
	const QString mix = m_dir.filePath(QStringLiteral("mix.mka"));
	QProcess make;
	make.start(ffmpeg, { QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y"), QStringLiteral("-f"), QStringLiteral("lavfi"),
	                     QStringLiteral("-i"), QStringLiteral("sine=d=6"), QStringLiteral("-i"), meta, QStringLiteral("-map_metadata"),
	                     QStringLiteral("1"), QStringLiteral("-map_chapters"), QStringLiteral("1"), QStringLiteral("-c:a"),
	                     QStringLiteral("flac"), mix });
	QVERIFY(make.waitForFinished(30000) && make.exitCode() == 0);
	QFile made(mix);
	QVERIFY(made.open(QIODevice::ReadOnly));
	const QByteArray mix_root = catalogue(QStringLiteral("Mix.mka"), made.readAll(), "audio/x-matroska");
	QCOMPARE(mix_root.size(), 32);
	const std::vector<snurra_chapter> inside =
	        snurra_chapters_of_name(snurra_estate_name(reinterpret_cast<const uint8_t *>(mix_root.constData())), {});
	QCOMPARE(int(inside.size()), 2);
	QVERIFY(qAbs(inside[1].start_us - 3000000) < 30000);
	QCOMPARE(inside[1].title, QStringLiteral("Two"));
}

namespace {
/* What is logged while this is there, beside where it goes. */
QByteArray heard_log;
QMutex heard_log_lock;
QtMessageHandler log_before;
struct log_kept {
	log_kept() {
		heard_log.clear();
		log_before = qInstallMessageHandler([](QtMsgType type, const QMessageLogContext &where, const QString &text) {
			{
				QMutexLocker hold(&heard_log_lock);
				heard_log += text.toUtf8() + '\n';
			}
			log_before(type, where, text);
		});
	}
	~log_kept() { qInstallMessageHandler(log_before); }
};

/* What `socket`'s node answers to a line of its own language. */
QByteArray told(const QString &socket, const char *verb, const QByteArray &words) {
	auto call = std::make_unique<fzn_rpc_t>();
	fzn_rpc_init(call.get());
	const char *rest = nullptr;
	size_t len = 0;
	if (fzn_rpc_set_node_socket(call.get(), socket.toLocal8Bit().constData()) != 0
	    || fzn_rpc_node(call.get(), verb, words.constData(), size_t(words.size()), &rest, &len) != FZN_RPC_OK)
		return QByteArray("not answered: ") + call->error;
	return QByteArray(rest, qsizetype(len)).trimmed();
}
}   // namespace

/*
 * The phone's node (app/estate_node.h), run here: none until it is wanted;
 * then up, in a folder nobody else may read, called what it was told to
 * be; stopped at rest and back after it; started again where it was
 * killed; and gone once not wanted.
 */
void estate_test::a_node_of_its_own_runs_while_wanted_and_not_at_rest() {
	if (m_port == 0) QSKIP("the two hosts' run has nodes of its own");
	const QString folder = m_dir.filePath(QStringLiteral("own"));
	snurra_estate_node node({ qEnvironmentVariable("SNURRA_FUZZNETD"), folder, QStringLiteral("snurra on Test 1") });
	QTest::qWait(300);
	QCOMPARE(node.state(), snurra_estate_node::off);
	QCOMPARE(node.process(), 0);
	QVERIFY2(!QFileInfo::exists(folder), "a folder made for one who never asked");

	node.set_wanted(true);
	QTRY_COMPARE_WITH_TIMEOUT(node.state(), snurra_estate_node::up, 20000);
	for (const QString &one : { folder, folder + QStringLiteral("/fuzznet") })
		QVERIFY2(!(QFile::permissions(one) & (QFile::ReadGroup | QFile::WriteGroup | QFile::ExeGroup | QFile::ReadOther | QFile::WriteOther | QFile::ExeOther)), qPrintable(one));
	const QString socket = snurra_estate_node::socket_in(folder);
	QTRY_VERIFY_WITH_TIMEOUT(told(socket, "get", "setting host host/name").contains("Test"), 5000);
	qInfo("its name: %s", told(socket, "get", "setting host host/name").constData());

	const qint64 first = node.process();
	QVERIFY(first > 0 && ::kill(pid_t(first), 0) == 0);
	node.set_held(true);
	QTRY_COMPARE_WITH_TIMEOUT(node.process(), 0, 8000);
	QVERIFY(::kill(pid_t(first), 0) != 0);
	/* Held and not, before the last has gone: one, and up. */
	node.set_held(false);
	QTRY_COMPARE_WITH_TIMEOUT(node.state(), snurra_estate_node::up, 20000);
	node.set_held(true);
	node.set_held(false);
	QTRY_COMPARE_WITH_TIMEOUT(node.state(), snurra_estate_node::up, 20000);

	const qint64 killed = node.process();
	QVERIFY(killed > 0 && killed != first);
	QCOMPARE(::kill(pid_t(killed), SIGKILL), 0);
	QTRY_COMPARE_WITH_TIMEOUT(node.state(), snurra_estate_node::ended, 5000);
	QTRY_COMPARE_WITH_TIMEOUT(node.state(), snurra_estate_node::up, 20000);

	node.set_wanted(false);
	QCOMPARE(node.state(), snurra_estate_node::off);
	QTRY_COMPARE_WITH_TIMEOUT(node.process(), 0, 8000);
}

/*
 * That node joined to the estate of the first by a code made there, as a
 * phone is: it says it has, names the other host, lists that host's tune
 * and plays it, 440 Hz, fetched as it is read. The code is in no log.
 */
void estate_test::a_node_of_its_own_joins_by_a_code_and_plays_the_others_tunes() {
	if (m_port == 0) QSKIP("the two hosts' run has nodes of its own");
	const QByteArray root = catalogue(QStringLiteral("Tone J"), wav_of(2 * RATE, [](int i) { return int(12000 * std::sin(2 * M_PI * 440 * i / double(RATE))) + i % 3; }));
	QCOMPARE(root.size(), 32);
	told(m_socket, "set", "setting host net/address 127.0.0.1 " + QByteArray::number(m_port));
	auto call = std::make_unique<fzn_rpc_t>();
	fzn_rpc_init(call.get());
	QCOMPARE(fzn_rpc_set_node_socket(call.get(), m_socket.toLocal8Bit().constData()), 0);
	QByteArray code(512, '\0');
	QVERIFY2(fzn_rpc_device_invite(call.get(), code.data(), size_t(code.size())) == FZN_RPC_OK, call->error);
	code.truncate(qsizetype(qstrlen(code.constData())));
	QVERIFY(code.startsWith("FZI1:"));

	log_kept log;
	const QString folder = m_dir.filePath(QStringLiteral("own-joins"));
	snurra_estate_node node({ qEnvironmentVariable("SNURRA_FUZZNETD"), folder, QStringLiteral("snurra on Test 2") });
	QSignalSpy joined(&node, &snurra_estate_node::joined);
	QVERIFY(!node.join(QString::fromLatin1(code)));   /* not up */
	node.set_wanted(true);
	QTRY_COMPARE_WITH_TIMEOUT(node.state(), snurra_estate_node::up, 20000);
	QVERIFY(!node.join(QStringLiteral("a tune")));
	/* A code that is no good is said to be, in seconds. */
	QVERIFY(node.join(QString::fromLatin1(code.left(code.size() - 24) + "AAAAAAAAAAAAAAAAAAAAAAAA")));
	QTRY_COMPARE_WITH_TIMEOUT(joined.size(), 1, 60000);
	QVERIFY(!joined[0][0].toBool() && !joined[0][1].toString().isEmpty() && !node.joining());
	qInfo("refused: %s", qPrintable(joined[0][1].toString()));
	joined.clear();
	/* And one asking as it is stopped says so, rather than wait on. */
	QVERIFY(node.join(QString::fromLatin1(code)));
	node.set_held(true);
	QCOMPARE(joined.size(), 1);
	QVERIFY(!joined[0][0].toBool() && !node.joining());
	joined.clear();
	node.set_held(false);
	QTRY_COMPARE_WITH_TIMEOUT(node.state(), snurra_estate_node::up, 20000);
	code = QByteArray(512, '\0');
	QVERIFY2(fzn_rpc_device_invite(call.get(), code.data(), size_t(code.size())) == FZN_RPC_OK, call->error);
	code.truncate(qsizetype(qstrlen(code.constData())));
	/* As a message app hands it over: broken in two, a line's end after. */
	QVERIFY(node.join(QString::fromLatin1(code.left(60) + "\n" + code.mid(60) + "\n")));
	QVERIFY(node.joining());
	QTRY_COMPARE_WITH_TIMEOUT(joined.size(), 1, 60000);
	QVERIFY2(joined[0][0].toBool(), qPrintable(joined[0][1].toString()));
	QVERIFY(!node.joining());
	QTRY_VERIFY_WITH_TIMEOUT((node.refresh(), QTest::qWait(500), !node.hosts().isEmpty()), 90000);
	qInfo("the other hosts: %s", qPrintable(node.hosts().join(QStringLiteral(", "))));

	const QByteArray kept = qgetenv("SNURRA_FUZZNET_SOCKET");
	const auto back = qScopeGuard([&] { qputenv("SNURRA_FUZZNET_SOCKET", kept); });
	qputenv("SNURRA_FUZZNET_SOCKET", snurra_estate_node::socket_in(folder).toLocal8Bit());
	QElapsedTimer waited;
	waited.start();
	auto listed = [&] {
		for (const snurra_estate_file &file : snurra_estate_list(nullptr))
			if (file.root == root) return true;
		return false;
	};
	QTRY_VERIFY_WITH_TIMEOUT((QTest::qWait(500), listed()), 150000);
	qInfo("the other host's tune is listed %lld ms after joining", (long long)waited.elapsed());
	snurra_estate_install();
	std::vector<float> left;
	std::vector<float> block(2 * 4096);
	waited.restart();
	/* At once: its name is here a round before where its bytes are, and the
	 * tune begins when that has come. */
	const auto late = [&waited] { return waited.elapsed() > 130000; };
	while (left.empty() && !late()) {
		std::unique_ptr<snurra_source> source = snurra_open_source(snurra_estate_name(reinterpret_cast<const uint8_t *>(root.constData())), RATE, RATE, late);
		if (source && !source->stand_in() && source->length() > 0)
			while (left.size() < size_t(2 * RATE - 100) && !late()) {
				const int n = source->read(block.data(), 4096);
				for (int i = 0; i < n; ++i) left.push_back(block[size_t(2 * i)]);
				if (n <= 0) QTest::qWait(50);
			}
		else QTest::qWait(500);
	}
	const double hz = frequency(left);
	qInfo("played %zu frames of it, %.1f Hz, %lld ms after it was asked for", left.size(), hz, (long long)waited.elapsed());
	QVERIFY2(std::abs(hz - 440) < 2, qPrintable(QString::number(hz)));

	/* And it leaves by the page's button: the first press only says what
	 * it does. Its keys and the tune are gone, it is another host after,
	 * in no estate, and joins again. */
	{
		const QString own = snurra_estate_node::socket_in(folder);
		const QByteArray before = told(own, "get", "identity");
		QVERIFY(!before.isEmpty());
		snurra_estate_page page(&node, QString());
		page.resize(360, 640);
		page.show();
		QPushButton *leave = page.findChild<QPushButton *>(QStringLiteral("snurra-estate-leave"));
		QLabel *said = page.findChild<QLabel *>(QStringLiteral("snurra-estate-said"));
		QVERIFY(leave && said && leave->isVisible() && leave->height() >= 48);
		QTRY_VERIFY_WITH_TIMEOUT(leave->isEnabled(), 5000);
		QSignalSpy left_it(&node, &snurra_estate_node::left);
		leave->click();
		QVERIFY2(said->text().contains(QLatin1String("Press again")), qPrintable(said->text()));
		QTest::qWait(300);
		QVERIFY(left_it.isEmpty() && node.state() == snurra_estate_node::up && !node.hosts().isEmpty());
		leave->click();
		QTRY_COMPARE_WITH_TIMEOUT(left_it.size(), 1, 130000);
		QVERIFY2(left_it[0][0].toBool(), qPrintable(left_it[0][2].toString()));
		QVERIFY2(left_it[0][1].toBool(), "the other host was not told");
		/* Which that host bears out: it names it no more. */
		auto others = std::make_unique<fzn_rpc_sibling_list_resp_t>();
		const auto named = [&] {
			if (fzn_rpc_sibling_list(call.get(), others.get()) != FZN_RPC_OK) return true;
			for (size_t i = 0; i < others->count; ++i) {
				const fzn_rpc_sibling_entry_t &one = others->entries[i];
				if (!one.out && !one.unlinked && QByteArray(one.name, qsizetype(one.name_len)) == "snurra on Test 2") return true;
			}
			return false;
		};
		QTRY_VERIFY2_WITH_TIMEOUT((QTest::qWait(200), !named()), "the other host names it still", 20000);
		QVERIFY(!node.leaving() && node.hosts().isEmpty() && !leave->isVisible());
		QVERIFY2(said->text().contains(QLatin1String("has left")), qPrintable(said->text()));
		QTRY_COMPARE_WITH_TIMEOUT(node.state(), snurra_estate_node::up, 20000);
		QVERIFY(told(own, "get", "identity") != before);
		QVERIFY2(!listed(), "the other host's tune is listed by one that left");
		QTest::qWait(1500);
		QVERIFY(node.hosts().isEmpty());
		/* By another app's node on the phone, at a press: one that gives no
		 * code is said to, and one that does is joined. */
		code = QByteArray(512, '\0');
		QVERIFY2(fzn_rpc_device_invite(call.get(), code.data(), size_t(code.size())) == FZN_RPC_OK, call->error);
		code.truncate(qsizetype(qstrlen(code.constData())));
		joined.clear();
		std::atomic<int> asks{ 0 };
		snurra_estate_page other(&node, QString(), nullptr, { QStringLiteral("fuzzypickles"), [&] { return ++asks == 1 ? QString() : QString::fromLatin1(code); } });
		other.resize(360, 640);
		other.show();
		QPushButton *beside = other.findChild<QPushButton *>(QStringLiteral("snurra-estate-beside"));
		QVERIFY(beside && beside->isVisible() && beside->height() >= 48 && beside->text().contains(QLatin1String("fuzzypickles")));
		QVERIFY2(!page.findChild<QPushButton *>(QStringLiteral("snurra-estate-beside"))->isVisible(), "offered with no such app");
		QTRY_VERIFY_WITH_TIMEOUT(beside->isEnabled(), 5000);
		beside->click();
		QVERIFY(!beside->isEnabled());
		QTRY_VERIFY(beside->isEnabled());
		QVERIFY(other.findChild<QLabel *>(QStringLiteral("snurra-estate-said"))->text().contains(QLatin1String("did not let")));
		QVERIFY(!node.joining());
		beside->click();
		QTRY_COMPARE_WITH_TIMEOUT(joined.size(), 1, 60000);
		QVERIFY2(joined[0][0].toBool(), qPrintable(joined[0][1].toString()));

		/* With none of them to be reached it leaves all the same, and says
		 * that they do not know. */
		QTRY_VERIFY_WITH_TIMEOUT((node.refresh(), QTest::qWait(500), !node.hosts().isEmpty()), 90000);
		QTRY_VERIFY2(!beside->isVisible(), "offered still, once joined");
		const pid_t theirs = pid_t(m_node.processId());
		QVERIFY(theirs > 1 && ::kill(theirs, SIGSTOP) == 0);
		const auto wake = qScopeGuard([theirs] { ::kill(theirs, SIGCONT); });
		left_it.clear();
		leave->click();
		leave->click();
		QTRY_COMPARE_WITH_TIMEOUT(left_it.size(), 1, 60000);
		QVERIFY2(left_it[0][0].toBool(), qPrintable(left_it[0][2].toString()));
		QVERIFY2(!left_it[0][1].toBool(), "the others know, who were not there");
		QVERIFY2(said->text().contains(QLatin1String("None of them could be told")), qPrintable(said->text()));
		QVERIFY(node.hosts().isEmpty());
	}

	QMutexLocker hold(&heard_log_lock);
	QVERIFY(heard_log.contains("joined the estate"));
	QVERIFY2(!heard_log.contains("FZI1:") && !heard_log.contains(code.mid(5, 40)), "the code was logged");
}

/* The page: off until chosen, and the choice kept; what is no code said so
 * in place of being asked; and where there can be no node, only why. */
void estate_test::the_page_keeps_the_choice_and_says_what_is_no_code() {
	if (m_port == 0) QSKIP("the two hosts' run has nodes of its own");
	QVERIFY2(!snurra_estate_wanted(), "wanted by one who never asked");
	const auto forget = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("estate/on")); });
	snurra_estate_node node({ qEnvironmentVariable("SNURRA_FUZZNETD"), m_dir.filePath(QStringLiteral("own-page")), QStringLiteral("snurra on Test 3") });
	snurra_estate_page page(&node, QString());
	page.resize(360, 640);
	page.show();
	QCheckBox *on = page.findChild<QCheckBox *>(QStringLiteral("snurra-estate-on"));
	QWidget *joining = page.findChild<QWidget *>(QStringLiteral("snurra-estate-joining"));
	QPushButton *join = page.findChild<QPushButton *>(QStringLiteral("snurra-estate-join"));
	QLabel *state = page.findChild<QLabel *>(QStringLiteral("snurra-estate-state"));
	QLabel *said = page.findChild<QLabel *>(QStringLiteral("snurra-estate-said"));
	QVERIFY(on && joining && join && state && said);
	QVERIFY(!on->isChecked() && !joining->isVisible());
	QVERIFY2(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("estate/on")), "a choice kept that nobody made");
	on->click();
	QVERIFY(snurra_estate_wanted() && node.wanted() && joining->isVisible());
	QTRY_VERIFY_WITH_TIMEOUT(join->isEnabled(), 20000);
	QVERIFY2(state->text().contains(QLatin1String("snurra on Test 3")), qPrintable(state->text()));
	page.findChild<QLineEdit *>(QStringLiteral("snurra-estate-code"))->setText(QStringLiteral("hello"));
	join->click();
	QVERIFY2(said->text().contains(QLatin1String("not a join code")), qPrintable(said->text()));
	QVERIFY(!node.joining());
	for (const QPushButton *one : page.findChildren<QPushButton *>())
		QVERIFY2(one->isHidden() || one->height() >= 48, qPrintable(one->text()));
	QVERIFY2(page.width() <= 360, "wider than a phone");
	on->click();
	QVERIFY(!snurra_estate_wanted() && !node.wanted() && !joining->isVisible());

	snurra_estate_page none(nullptr, QStringLiteral("This needs Android 9 or later."));
	none.show();
	QVERIFY(!none.findChild<QCheckBox *>(QStringLiteral("snurra-estate-on"))->isEnabled());
	QVERIFY(!none.findChild<QWidget *>(QStringLiteral("snurra-estate-joining"))->isVisible());
}

#include "estate_test.moc"
