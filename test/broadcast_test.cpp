/*
 * The main output sent to an Icecast server (broadcast.h): what arrives is
 * what was played, in each format; the server is asked as Icecast is, and
 * told what plays; one that refuses is said, one that goes is come back to,
 * and one that says nothing is not waited for. Against a server made here,
 * and by hand against a real one: $SNURRA_BROADCAST_TO, its address with the
 * password in it.
 */
#include <QDialog>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSettings>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QToolButton>
#include <QUrlQuery>
#include <QtTest>

#include <cmath>
#include <vector>

#include "snurra/broadcast.h"
#include "snurra/broadcast_button.h"
#include "snurra/clock.h"
#include "snurra/embed.h"
#include "snurra/source.h"

namespace {

/* What an Icecast server is to a source: its PUT taken and its sound kept,
 * and its page for the titles. */
class icecast : public QTcpServer {
public:
	icecast() {
		connect(this, &QTcpServer::newConnection, this, [this] {
			while (QTcpSocket *one = nextPendingConnection()) {
				connect(one, &QTcpSocket::readyRead, this, [this, one] { read(one); });
				connect(one, &QTcpSocket::disconnected, one, &QObject::deleteLater);
			}
		});
	}
	QByteArray answer = "HTTP/1.1 200 OK\r\n\r\n";
	bool mute = false;
	int sources = 0;
	QByteArray head, sound;      /* the last source's */
	QList<QUrl> told;
	QList<QByteArray> told_by;
	QPointer<QTcpSocket> source;
	/* With `host` the address of it. */
	snurra_broadcast_to address() const {
		snurra_broadcast_to to;
		to.host = QStringLiteral("127.0.0.1");
		to.port = serverPort();
		to.password = QStringLiteral("p@ss:w/rd %41");
		return to;
	}

private:
	void read(QTcpSocket *one) {
		if (one == source) {
			sound += one->readAll();
			return;
		}
		if (mute) return;
		QByteArray &had = m_had[one];
		had += one->readAll();
		const int end = had.indexOf("\r\n\r\n");
		if (end < 0) return;
		const QByteArray whole = had.left(end), rest = had.mid(end + 4);
		m_had.remove(one);
		if (whole.startsWith("GET ")) {
			told << QUrl::fromEncoded(whole.split(' ').value(1));
			for (const QByteArray &line : whole.split('\n'))
				if (line.toLower().startsWith("authorization:")) told_by << line.mid(14).trimmed();
			one->write("HTTP/1.1 200 OK\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
			one->disconnectFromHost();
			return;
		}
		++sources;
		head = whole;
		if (!answer.contains(" 200 ")) {
			one->write(answer);
			one->disconnectFromHost();
			return;
		}
		one->write("HTTP/1.1 100 Continue\r\n\r\n");
		source = one;
		sound = rest;
	}
	QHash<QTcpSocket *, QByteArray> m_had;
};

/* A second of it a tenth at a time, each waited for about as long as it
 * lasts where `paced`. */
void play(snurra_broadcast &broadcast, int rate, double seconds, double hz = 440) {
	std::vector<float> block(size_t(2 * (rate / 100)));
	int64_t at = 0;
	for (int i = 0; i < int(seconds * 100); ++i) {
		for (size_t f = 0; f < block.size() / 2; ++f, ++at) block[2 * f] = block[2 * f + 1] = float(0.5 * std::sin(2 * M_PI * hz * double(at) / rate));
		broadcast.put(block.data(), int(block.size() / 2));
		if (i % 20 == 19) QTest::qWait(5);
	}
}

}   // namespace

class broadcast_test : public QObject {
	Q_OBJECT

private slots:
	void init();
	void an_address_is_read_as_a_station_gives_it();
	void what_arrives_is_what_was_played_data();
	void what_arrives_is_what_was_played();
	void a_server_that_refuses_is_said_and_not_asked_again();
	void one_lost_is_come_back_to_and_told_what_plays();
	void one_that_says_nothing_is_not_waited_for();
	void the_decks_button_asks_where_to_and_goes_on_air();
	void a_real_server_takes_it();
};

void broadcast_test::init() {
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("broadcast"));
}

void broadcast_test::an_address_is_read_as_a_station_gives_it() {
	snurra_broadcast_to to;
	QVERIFY(to.set_address(QStringLiteral(" radio.example.org:8010/night ")));
	QCOMPARE(to.host, QStringLiteral("radio.example.org"));
	QCOMPARE(to.port, 8010);
	QCOMPARE(to.mount, QStringLiteral("/night"));
	QVERIFY(!to.tls);
	QCOMPARE(to.address(), QStringLiteral("radio.example.org:8010/night"));
	QVERIFY(to.set_address(QStringLiteral("https://dj@radio.example.org/live")));
	QVERIFY(to.tls);
	QCOMPARE(to.port, 8000);
	QCOMPARE(to.user, QStringLiteral("dj"));
	snurra_broadcast_to again;
	QVERIFY(again.set_address(to.address()));
	QCOMPARE(again.address(), to.address());
	QVERIFY(!to.set_address(QStringLiteral("two words")));
	QVERIFY(!to.set_address(QStringLiteral("ftp://radio.example.org")));
	QCOMPARE(to.host, QStringLiteral("radio.example.org"));

	/* Kept: what was chosen, and nothing of what was not. */
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	snurra_broadcast_to().keep();
	settings.sync();
	settings.beginGroup(QStringLiteral("broadcast"));
	QCOMPARE(settings.allKeys(), QStringList());
	to.password = QStringLiteral("hush");
	to.titles = false;
	to.keep();
	settings.sync();
	QStringList keys = settings.allKeys();
	keys.sort();
	QCOMPARE(keys, (QStringList{ QStringLiteral("host"), QStringLiteral("password"), QStringLiteral("titles"), QStringLiteral("tls"), QStringLiteral("user") }));
	const snurra_broadcast_to back = snurra_broadcast_to::kept();
	QCOMPARE(back.address(), to.address());
	QCOMPARE(back.password, to.password);
	QVERIFY(!back.titles && back.tls);
	QCOMPARE(int(QFile::permissions(settings.fileName()) & (QFile::ReadGroup | QFile::ReadOther)), 0);
	/* And so it stays as something else of snurra's is written. */
	settings.endGroup();
	settings.setValue(QStringLiteral("broadcast/other"), 1);
	settings.sync();
	QCOMPARE(int(QFile::permissions(settings.fileName()) & (QFile::ReadGroup | QFile::ReadOther)), 0);
}

void broadcast_test::what_arrives_is_what_was_played_data() {
	QTest::addColumn<QString>("format");
	QTest::addColumn<int>("rate");
	QTest::addColumn<QByteArray>("type");
	const QHash<QString, QByteArray> types{ { QStringLiteral("mp3"), "audio/mpeg" }, { QStringLiteral("opus"), "audio/ogg" }, { QStringLiteral("aac"), "audio/aac" }, { QStringLiteral("flac"), "audio/ogg" } };
	for (const QString &format : snurra_broadcast::formats())
		for (int rate : { 44100, 96000 }) QTest::addRow("%s at %d", qPrintable(format), rate) << format << rate << types.value(format);
}

void broadcast_test::what_arrives_is_what_was_played() {
	QFETCH(QString, format);
	QFETCH(int, rate);
	QFETCH(QByteArray, type);
	icecast server;
	QVERIFY(server.listen(QHostAddress::LocalHost));
	snurra_broadcast_to to = server.address();
	to.format = format;
	to.name = QStringLiteral("B\u00e4stkusten");
	snurra_broadcast broadcast(rate);
	broadcast.start(to);
	QTRY_COMPARE_WITH_TIMEOUT(broadcast.state(), snurra_broadcast::ON_AIR, 10000);
	QVERIFY2(server.head.startsWith("PUT /live HTTP/1.1"), server.head.constData());
	QVERIFY2(server.head.contains("Content-Type: " + type), server.head.constData());
	QVERIFY2(server.head.contains("Authorization: Basic " + QByteArray("source:p@ss:w/rd %41").toBase64()), server.head.constData());
	QVERIFY2(server.head.toLower().contains("ice-name: " + to.name.toUtf8().toLower()), server.head.constData());
	play(broadcast, rate, 4);
	QTRY_COMPARE_WITH_TIMEOUT(broadcast.frames(), int64_t(4 * rate), 20000);
	QCOMPARE(broadcast.lost(), int64_t(0));
	QTest::qWait(100);
	broadcast.stop();
	QCOMPARE(broadcast.state(), snurra_broadcast::OFF);

	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("heard.") + (type == "audio/ogg" ? QStringLiteral("ogg") : format));
	QFile file(path);
	QVERIFY(file.open(QIODevice::WriteOnly));
	file.write(server.sound);
	file.close();
	const std::unique_ptr<snurra_source> source = snurra_open_source(path, 48000, 0);
	QVERIFY(source);
	std::vector<float> heard;
	std::vector<float> block(2 * 4800);
	while (!source->at_end() && heard.size() < 2 * 48000 * 10) {
		const int got = source->read(block.data(), 4800);
		if (got <= 0) break;
		heard.insert(heard.end(), block.begin(), block.begin() + 2 * got);
	}
	const double seconds = double(heard.size() / 2) / 48000;
	int crossings = 0;
	double power = 0;
	for (size_t f = 48000; f < 2 * 48000; ++f) {
		if (f < heard.size() / 2) {
			crossings += heard[2 * f - 2] <= 0 && heard[2 * f] > 0;
			power += double(heard[2 * f]) * double(heard[2 * f]);
		}
	}
	qInfo("%s at %d: %lld bytes, %.2f s of 4, %d Hz at %.3f", qPrintable(format), rate, qlonglong(server.sound.size()), seconds, crossings, std::sqrt(power / 48000));
	/* What the encoder still held as it stopped is not there. */
	QVERIFY(seconds > 3.3 && seconds < 4.15);
	QVERIFY(std::abs(crossings - 440) <= 2);
	QVERIFY(std::abs(std::sqrt(power / 48000) - 0.5 / std::sqrt(2.0)) < 0.02);
}

void broadcast_test::a_server_that_refuses_is_said_and_not_asked_again() {
	icecast server;
	QVERIFY(server.listen(QHostAddress::LocalHost));
	server.answer = "HTTP/1.1 401 Authentication Required\r\nWWW-Authenticate: Basic realm=\"Icecast2 Server\"\r\nContent-Length: 0\r\n\r\n";
	snurra_broadcast broadcast(48000);
	broadcast.start(server.address());
	QTRY_COMPARE_WITH_TIMEOUT(broadcast.state(), snurra_broadcast::FAILED, 10000);
	QVERIFY(!broadcast.going() && !broadcast.error().isEmpty());
	qInfo("refused: %s", qPrintable(broadcast.error()));
	const int asked = server.sources;
	QTest::qWait(1500);
	QCOMPARE(server.sources, asked);

	/* No https there: said so, not as an "Input/output error". */
	snurra_broadcast_to plain = server.address();
	plain.tls = true;
	broadcast.start(plain);
	QTRY_COMPARE_WITH_TIMEOUT(broadcast.state(), snurra_broadcast::FAILED, 10000);
	QVERIFY2(broadcast.error().contains(QStringLiteral("no secure connection")), qPrintable(broadcast.error()));

	snurra_broadcast_to nobody = server.address();
	server.close();
	broadcast.start(nobody);
	QTRY_COMPARE_WITH_TIMEOUT(broadcast.state(), snurra_broadcast::FAILED, 10000);
	qInfo("nobody there: %s", qPrintable(broadcast.error()));
}

void broadcast_test::one_lost_is_come_back_to_and_told_what_plays() {
	icecast server;
	QVERIFY(server.listen(QHostAddress::LocalHost));
	snurra_broadcast broadcast(48000);
	broadcast.tell_title(QStringLiteral("too early"));
	broadcast.start(server.address());
	QTRY_COMPARE_WITH_TIMEOUT(broadcast.state(), snurra_broadcast::ON_AIR, 10000);
	const QString title = QStringLiteral("B\u00e4st & K\u00f6rd - a+b=100% #1");
	if (broadcast.formats().value(0) == QLatin1String("mp3")) {
		broadcast.tell_title(title);
		broadcast.tell_title(title);
		QTRY_COMPARE_WITH_TIMEOUT(server.told.size(), 1, 5000);
		const QUrlQuery query(server.told[0]);
		QCOMPARE(server.told[0].path(), QStringLiteral("/admin/metadata"));
		QCOMPARE(query.queryItemValue(QStringLiteral("song"), QUrl::FullyDecoded), title);
		QCOMPARE(query.queryItemValue(QStringLiteral("mount"), QUrl::FullyDecoded), QStringLiteral("/live"));
		QCOMPARE(server.told_by.value(0), "Basic " + QByteArray("source:p@ss:w/rd %41").toBase64());
	}
	play(broadcast, 48000, 1);
	QTRY_VERIFY_WITH_TIMEOUT(!server.sound.isEmpty(), 5000);
	server.source->abort();
	server.source = nullptr;
	server.sound.clear();
	QElapsedTimer clock;
	clock.start();
	while (broadcast.state() == snurra_broadcast::ON_AIR && clock.elapsed() < 10000) play(broadcast, 48000, 0.2);
	QCOMPARE(broadcast.state(), snurra_broadcast::LOST);
	QVERIFY(broadcast.going() && !broadcast.error().isEmpty());
	qInfo("lost: %s", qPrintable(broadcast.error()));
	/* Played while nobody could hear it: not sent late. */
	const int64_t sent = broadcast.frames();
	play(broadcast, 48000, 3);
	QTRY_COMPARE_WITH_TIMEOUT(broadcast.state(), snurra_broadcast::ON_AIR, 10000);
	QCOMPARE(server.sources, 2);
	QTest::qWait(200);
	QCOMPARE(broadcast.frames(), sent);
	play(broadcast, 48000, 1);
	QTRY_COMPARE_WITH_TIMEOUT(broadcast.frames(), sent + 48000, 5000);
	QTRY_VERIFY_WITH_TIMEOUT(!server.sound.isEmpty(), 5000);
	if (broadcast.formats().value(0) == QLatin1String("mp3")) {
		broadcast.tell_title(title);   /* to a server begun anew, again */
		QTRY_COMPARE_WITH_TIMEOUT(server.told.size(), 2, 5000);
	}
}

void broadcast_test::one_that_says_nothing_is_not_waited_for() {
	icecast server;
	server.mute = true;
	QVERIFY(server.listen(QHostAddress::LocalHost));
	snurra_broadcast broadcast(48000);
	broadcast.start(server.address());
	QTest::qWait(300);
	QCOMPARE(broadcast.state(), snurra_broadcast::CONNECTING);
	QElapsedTimer clock;
	clock.start();
	broadcast.stop();
	QVERIFY2(clock.elapsed() < 2000, qPrintable(QString::number(clock.elapsed())));
	QCOMPARE(broadcast.state(), snurra_broadcast::OFF);
}

void broadcast_test::the_decks_button_asks_where_to_and_goes_on_air() {
	icecast server;
	QVERIFY(server.listen(QHostAddress::LocalHost));
	snurra_dj dj;
	dj.resize(1600, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_broadcast_button *button = dj.findChild<snurra_broadcast_button *>();
	QVERIFY(button && !button->isChecked());
	button->click();
	snurra_broadcast_dialog *dialog = dj.findChild<snurra_broadcast_dialog *>();
	QVERIFY(dialog && !button->isChecked());
	QPushButton *go = dialog->findChild<QPushButton *>(QStringLiteral("snurra-broadcast-go"));
	QLabel *said = dialog->findChild<QLabel *>(QStringLiteral("snurra-broadcast-said"));
	QVERIFY(go && said && said->isHidden());
	go->click();
	QVERIFY(!said->isHidden() && server.sources == 0);
	dialog->findChild<QLineEdit *>(QStringLiteral("snurra-broadcast-server"))->setText(QStringLiteral("127.0.0.1:%1/live").arg(server.serverPort()));
	dialog->findChild<QLineEdit *>(QStringLiteral("snurra-broadcast-password"))->setText(QStringLiteral("hush"));
	go->click();
	QTRY_VERIFY_WITH_TIMEOUT(button->broadcast() && button->broadcast()->state() == snurra_broadcast::ON_AIR, 10000);
	QVERIFY(dj.at_work());   /* not rested behind, nothing playing */
	QTRY_COMPARE(go->text(), QStringLiteral("Stop"));
	/* Silence is sent as it goes: a server lets go of one that sends nothing. */
	QTRY_COMPARE_WITH_TIMEOUT(button->text(), QStringLiteral("0:01"), 10000);
	QVERIFY(button->isChecked() && !server.sound.isEmpty());
	dialog->reject();
	QTRY_VERIFY(!dj.findChild<snurra_broadcast_dialog *>());
	button->click();
	QVERIFY(!button->isChecked() && !dj.at_work());
	button->click();   /* set now: no question */
	QVERIFY(!dj.findChild<snurra_broadcast_dialog *>());
	QTRY_COMPARE_WITH_TIMEOUT(server.sources, 2, 10000);
	button->click();
}

void broadcast_test::a_real_server_takes_it() {
	const QString where = qEnvironmentVariable("SNURRA_BROADCAST_TO");
	if (where.isEmpty()) QSKIP("no $SNURRA_BROADCAST_TO");
	for (const QString &format : snurra_broadcast::formats()) {
		snurra_broadcast_to to;
		QVERIFY(to.set_address(where));
		to.format = format;
		snurra_broadcast broadcast(48000);
		broadcast.start(to);
		QTRY_VERIFY_WITH_TIMEOUT(broadcast.state() != snurra_broadcast::CONNECTING, 15000);
		QVERIFY2(broadcast.state() == snurra_broadcast::ON_AIR, qPrintable(broadcast.error()));
		broadcast.tell_title(QStringLiteral("B\u00e4st & K\u00f6rd"));
		const int64_t began = snurra_clock_us();
		while (snurra_clock_us() - began < 8000000) {
			play(broadcast, 48000, 0.5);
			QTest::qWait(400);
		}
		QVERIFY2(broadcast.state() == snurra_broadcast::ON_AIR, qPrintable(broadcast.error()));
		qInfo("%s: %lld frames sent, %lld lost", qPrintable(format), qlonglong(broadcast.frames()), qlonglong(broadcast.lost()));
		broadcast.stop();
		QTest::qWait(500);
	}
}

int run_broadcast_tests(int argc, char **argv) {
	broadcast_test test;
	return QTest::qExec(&test, argc, argv);
}

#include "broadcast_test.moc"
