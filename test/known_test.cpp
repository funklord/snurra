/*
 * The person's own tunes known by ear (known_tunes.h): short pieces, far
 * tempos and other keys, two at once, and files made of pieces, all of
 * music made here.
 *
 * And measured: how many of a few hundred real tunes are named from a
 * piece of them, after all that befalls one on its way here. By hand: the
 * files are only read.
 *
 * SNURRA_KNOWN_FILES    a file naming the tunes learnt, one a line
 * SNURRA_KNOWN_OTHERS   the same, of tunes that are not
 * SNURRA_KNOWN_SET      a DJ set, to see what is found in it
 * SNURRA_KNOWN_CACHE    the folder their landmarks are kept in, not the
 *                       person's own cache
 * SNURRA_KNOWN_MANY     how many of the tunes are tried
 * SNURRA_KNOWN_SECONDS  how long tunes_are_learnt goes on learning
 * SNURRA_KNOWN_PART     "2/8", every eighth from the second: for several
 *                       at a time
 * SNURRA_KNOWN_KINDS    the kinds of harm wanted, a regular expression
 * SNURRA_KNOWN_PIECES   a folder the harmed pieces are kept in, half a MB
 *                       each: made once, and the same for every run
 */
#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QtTest>

#include <cmath>
#include <complex>
#include <functional>
#include <random>
#include <vector>

#include "snurra/clock.h"
#include "snurra/known_tunes.h"
#include "snurra/source.h"
#include "snurra/stretch.h"

namespace {
constexpr int RATE = 44100;
using sound_t = std::vector<float>;

QStringList lines_of(const char *variable) {
	QFile file(qEnvironmentVariable(variable));
	if (!file.open(QIODevice::ReadOnly)) return {};
	QStringList all;
	while (!file.atEnd())
		if (const QString line = QString::fromUtf8(file.readLine()).trimmed(); !line.isEmpty()) all << line.section(QLatin1Char('\t'), 0, 0);
	return all;
}

QString wav_file(const QString &name, const sound_t &sound) {
	QFile file(name);
	if (!file.open(QIODevice::WriteOnly)) return QString();
	QByteArray body;
	QDataStream out(&body, QIODevice::WriteOnly);
	out.setByteOrder(QDataStream::LittleEndian);
	out.writeRawData("RIFF", 4);
	out << quint32(36 + 2 * sound.size());
	out.writeRawData("WAVEfmt ", 8);
	out << quint32(16) << quint16(1) << quint16(1) << quint32(RATE) << quint32(2 * RATE) << quint16(2) << quint16(16);
	out.writeRawData("data", 4);
	out << quint32(2 * sound.size());
	for (const float v : sound) out << qint16(std::lround(std::clamp(v, -1.0f, 1.0f) * 32767));
	file.write(body);
	return name;
}

/* Music no two of which are alike: a random phrase of notes for each seed,
 * never quite the same twice, over a kick every half second. */
sound_t song(unsigned seed, double seconds) {
	std::mt19937 random(seed);
	sound_t out(size_t(seconds * RATE));
	const double step = 0.21 + 0.01 * double(seed % 7);
	auto note = [&](double at, double hz, double level, double falls) {
		const size_t from = size_t(at * RATE), to = std::min(out.size(), from + size_t(0.5 * RATE));
		/* Turned and shrunk a sample at a time: a sine called for each made
		 * these tests a minute longer. */
		std::complex<double> now(level, 0);
		const std::complex<double> turn = std::polar(std::exp(-falls / RATE), 2 * M_PI * hz / RATE);
		for (size_t i = from; i < to; ++i, now *= turn) out[i] += float(now.imag());
	};
	for (double at = 0; at < seconds; at += step) {
		const double hz = 220 * std::pow(2.0, double(random() % 40) / 12);
		for (int h = 1; h <= 4; ++h) note(at, hz * h, 0.08 / h, 6);
	}
	for (double at = 0; at < seconds; at += 0.5) note(at, 130, 0.2, 30);
	return out;
}

sound_t cut(const sound_t &of, double from, double seconds) {
	return sound_t(of.begin() + std::ptrdiff_t(from * RATE), of.begin() + std::ptrdiff_t(std::min(of.size(), size_t((from + seconds) * RATE))));
}

/* This process's share of `many`. */
bool mine(int i) {
	const QStringList part = qEnvironmentVariable("SNURRA_KNOWN_PART", QStringLiteral("0/1")).split(QLatin1Char('/'));
	return part.size() != 2 || part[1].toInt() < 1 || i % part[1].toInt() == part[0].toInt() % part[1].toInt();
}

bool wanted(const QString &kind) {
	static const QRegularExpression kinds(QRegularExpression::anchoredPattern(qEnvironmentVariable("SNURRA_KNOWN_KINDS", QStringLiteral(".*"))));
	return kinds.match(kind).hasMatch();
}

/* `seconds` of it from `from` on, in one channel. */
sound_t piece_of(const QString &path, double from, double seconds) {
	const std::unique_ptr<snurra_source> source = snurra_open_source(path, RATE, 0);
	if (!source || source->stand_in()) return {};
	source->seek(int64_t(from * RATE));
	sound_t out;
	std::vector<float> block(2 * 8192);
	while (out.size() < size_t(seconds * RATE)) {
		const int n = source->read(block.data(), 8192);
		if (n <= 0) break;
		for (int i = 0; i < n; ++i) out.push_back(0.5f * (block[size_t(2 * i)] + block[size_t(2 * i + 1)]));
	}
	out.resize(std::min(out.size(), size_t(seconds * RATE)));
	return out;
}

double rms_of(const sound_t &sound) {
	double sum = 0;
	for (const float v : sound) sum += double(v) * v;
	return std::sqrt(sum / double(std::max<size_t>(1, sound.size())));
}

/* A small room's echoes, a phone's band, and pink noise `db` under. */
sound_t in_a_room(const sound_t &sound, double db, unsigned seed) {
	std::mt19937 random(seed);
	std::normal_distribution<double> normal(0, 1);
	sound_t out(sound.size(), 0.0f);
	std::vector<std::pair<size_t, float>> echoes{ { 0, 1.0f } };
	for (int i = 0; i < 60; ++i) {
		const double at = 0.003 + 0.35 * double(random() % 10000) / 10000;
		echoes.push_back({ size_t(at * RATE), float(0.35 * normal(random) * std::exp(-at / 0.09)) });
	}
	for (const auto &echo : echoes)
		for (size_t i = echo.first; i < out.size(); ++i) out[i] += echo.second * sound[i - echo.first];
	double low = 0, high = 0;
	const double up_to = 1 - std::exp(-2 * M_PI * 5000 / RATE), from = 1 - std::exp(-2 * M_PI * 250 / RATE);
	for (float &v : out) {
		low += up_to * (double(v) - low);
		high += from * (low - high);
		v = float(low - high);
	}
	sound_t noise(out.size());
	double a = 0, b = 0, c = 0;
	for (float &v : noise) {
		const double white = normal(random);
		a = 0.99765 * a + white * 0.0990460;
		b = 0.96300 * b + white * 0.2965164;
		c = 0.57000 * c + white * 1.0526913;
		v = float(a + b + c + white * 0.1848);
	}
	const float level = float(rms_of(out) / std::max(1e-9, rms_of(noise)) * std::pow(10, -db / 20));
	for (size_t i = 0; i < out.size(); ++i) out[i] += level * noise[i];
	return out;
}

/* `tempo` times as fast, at `pitch` times its pitch, as a deck plays it. */
sound_t on_a_deck(const sound_t &sound, double tempo, bool key_lock, double pitch) {
	size_t at = 0;
	snurra_stretch stretch(RATE, [&](float *frame) {
		if (at >= sound.size()) return false;
		std::fill(frame, frame + snurra_stretch::CHANNELS, sound[at++]);
		return true;
	});
	sound_t out;
	float frame[snurra_stretch::CHANNELS];
	while (stretch.next(frame, tempo, key_lock, pitch)) out.push_back(frame[0]);
	return out;
}

/* Through an encoder and back. */
sound_t encoded(const sound_t &sound, const QStringList &how) {
	auto run = [](const QStringList &given, const QByteArray &in) {
		QProcess ffmpeg;
		ffmpeg.start(QStringLiteral("ffmpeg"), QStringList{ QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-nostdin") } + given);
		if (!ffmpeg.waitForStarted()) return QByteArray();
		ffmpeg.write(in);
		ffmpeg.closeWriteChannel();
		return ffmpeg.waitForFinished(60000) ? ffmpeg.readAllStandardOutput() : QByteArray();
	};
	const QStringList raw{ QStringLiteral("-f"), QStringLiteral("f32le"), QStringLiteral("-ar"), QString::number(RATE), QStringLiteral("-ac"), QStringLiteral("1") };
	const QStringList in{ QStringLiteral("-i"), QStringLiteral("pipe:0") }, out{ QStringLiteral("pipe:1") };
	const QByteArray small = run(raw + in + how + out, QByteArray::fromRawData(reinterpret_cast<const char *>(sound.data()), qsizetype(sound.size() * sizeof(float))));
	const QByteArray back = run(in + raw + out, small);
	sound_t heard(size_t(back.size()) / sizeof(float));
	std::memcpy(heard.data(), back.constData(), heard.size() * sizeof(float));
	return heard;
}

sound_t mixed(const sound_t &one, const sound_t &other, double db) {
	sound_t out = one;
	const float level = float(rms_of(one) / std::max(1e-9, rms_of(other)) * std::pow(10, db / 20));
	for (size_t i = 0; i < out.size() && i < other.size(); ++i) out[i] += level * other[i];
	return out;
}

/* All harms are done to as much of a tune as makes twenty seconds, and the
 * shorter pieces cut from that. */
constexpr int WHOLE_S = 20;
struct harm_t {
	QString kind;
	std::vector<int> seconds;   /* of what is heard */
	double faster;              /* how much more of the tune that takes */
	std::function<sound_t(const sound_t &)> does;
};

std::vector<harm_t> harms() {
	std::vector<harm_t> all;
	all.push_back({ QStringLiteral("clean"), { 3, 5, 10, 20 }, 1, [](const sound_t &sound) { return sound; } });
	for (const int db : { 10, 5, 0, -5 }) all.push_back({ QStringLiteral("room %1 dB").arg(db), { 5, 10, 20 }, 1, [db](const sound_t &sound) { return in_a_room(sound, db, 7); } });
	all.push_back({ QStringLiteral("mp3 32k"), { 5, 20 }, 1, [](const sound_t &sound) { return encoded(sound, { QStringLiteral("-b:a"), QStringLiteral("32k"), QStringLiteral("-f"), QStringLiteral("mp3") }); } });
	const QStringList opus{ QStringLiteral("-c:a"), QStringLiteral("libopus"), QStringLiteral("-b:a"), QStringLiteral("16k"), QStringLiteral("-f"), QStringLiteral("ogg") };
	all.push_back({ QStringLiteral("opus 16k"), { 5, 20 }, 1, [opus](const sound_t &sound) { return encoded(sound, opus); } });
	for (const int by : { 3, -3, 6, -6, 8, -8, 12, -12 }) {
		const double tempo = 1 + by / 100.0;
		all.push_back({ QStringLiteral("turntable %1 %").arg(by), { 10, 20 }, tempo, [tempo](const sound_t &sound) { return on_a_deck(sound, tempo, false, 1); } });
		all.push_back({ QStringLiteral("key lock %1 %").arg(by), { 10, 20 }, tempo, [tempo](const sound_t &sound) { return on_a_deck(sound, tempo, true, 1); } });
	}
	for (const int by : { 1, -1, 2, -2 }) all.push_back({ QStringLiteral("key %1").arg(by), { 10, 20 }, 1, [by](const sound_t &sound) { return on_a_deck(sound, 1, true, std::pow(2, by / 12.0)); } });
	all.push_back({ QStringLiteral("key 1 at 4 %"), { 20 }, 1.04, [](const sound_t &sound) { return on_a_deck(sound, 1.04, true, std::pow(2, 1 / 12.0)); } });
	all.push_back({ QStringLiteral("turntable 4 % room 5 dB"), { 10, 20 }, 1.04, [](const sound_t &sound) { return in_a_room(on_a_deck(sound, 1.04, false, 1), 5, 7); } });
	all.push_back({ QStringLiteral("key lock 4 % room 5 dB"), { 10, 20 }, 1.04, [](const sound_t &sound) { return in_a_room(on_a_deck(sound, 1.04, true, 1), 5, 7); } });
	return all;
}

/* What `make` makes, at SNURRA_LANDMARK_RATE; kept as `name` where there is
 * a folder for it. */
sound_t kept_piece(const QString &name, const std::function<sound_t()> &make) {
	const QString folder = qEnvironmentVariable("SNURRA_KNOWN_PIECES");
	QFile file(folder + QLatin1Char('/') + name);
	std::vector<qint16> small;
	if (!folder.isEmpty() && file.open(QIODevice::ReadOnly)) {
		small.resize(size_t(file.size()) / 2);
		if (file.read(reinterpret_cast<char *>(small.data()), qint64(small.size() * 2)) != qint64(small.size() * 2)) small.clear();
	} else {
		const sound_t sound = snurra_at_landmark_rate(make(), RATE);
		for (const float v : sound) small.push_back(qint16(std::lround(std::clamp(v, -1.0f, 1.0f) * 32767)));
		if (!folder.isEmpty() && file.open(QIODevice::WriteOnly)) file.write(reinterpret_cast<const char *>(small.data()), qint64(small.size() * 2));
	}
	sound_t out;
	for (const qint16 v : small) out.push_back(float(v) / 32767);
	return out;
}

/* Of the tune, or stranger, of this number: from a place its own, and where. */
sound_t harmed_piece(const char *of, int i, const QString &path, const harm_t &harm, double from) {
	QString kind = harm.kind;
	return kept_piece(QStringLiteral("%1 %2 %3").arg(QLatin1String(of)).arg(i).arg(kind.replace(QLatin1Char(' '), QLatin1Char('_'))),
	                  [&] { return harm.does(piece_of(path, from, WHOLE_S * harm.faster)); });
}

sound_t first_of(const sound_t &sound, double seconds) {
	return sound_t(sound.begin(), sound.begin() + std::ptrdiff_t(std::min(sound.size(), size_t(seconds * SNURRA_LANDMARK_RATE))));
}

}

class known_test : public QObject {
	Q_OBJECT
private slots:
	void three_seconds_out_of_any_part_of_a_tune_are_known();
	void a_tempo_far_off_and_another_key_are_known();
	void two_mixed_are_both_named_and_a_copy_is_not_a_second();
	void a_file_is_taken_apart_into_its_pieces();
	void what_an_older_snurra_learnt_is_learnt_again();
	void tunes_are_learnt();
	void pieces_are_named();
	void two_at_once_are_named();
	void others_are_not_named();
	void files_of_pieces_are_taken_apart();
	void a_set_is_taken_apart();
};

/* From its beginning to its end, which is past AcoustID's two minutes. */
void known_test::three_seconds_out_of_any_part_of_a_tune_are_known() {
	QTemporaryDir dir;
	snurra_known_tunes known(dir.path());
	QStringList paths;
	for (unsigned seed = 1; seed <= 8; ++seed) {
		paths << wav_file(dir.filePath(QStringLiteral("%1.wav").arg(seed)), song(seed, seed == 3 ? 200 : 40));
		QVERIFY(known.learn(paths.back()));
	}
	known.gather();
	const sound_t whole = song(3, 200);
	for (const double from : { 0.0, 61.3, 130.7, 196.5 }) {
		const auto found = known.find(snurra_at_landmark_rate(cut(whole, from, 3.4), RATE));
		qInfo("from %.1f s: %s at %.2f s, %d of %d points, %d", from, qUtf8Printable(found.path), found.at_s, found.hits, found.of, found.score);
		QCOMPARE(found.path, paths[2]);
		QVERIFY(found.sure);
		QVERIFY2(std::abs(found.at_s - from - 3.4) < 0.1, qPrintable(QString::number(found.at_s)));
	}
	for (unsigned seed = 30; seed < 40; ++seed) {
		const auto none = known.find(snurra_at_landmark_rate(cut(song(seed, 30), 5, 20), RATE));
		QVERIFY2(!none.sure, qPrintable(QStringLiteral("%1 for a stranger, %2").arg(none.path).arg(none.score)));
	}
}

void known_test::a_tempo_far_off_and_another_key_are_known() {
	QTemporaryDir dir;
	snurra_known_tunes known(dir.path());
	QStringList paths;
	for (unsigned seed = 1; seed <= 6; ++seed) {
		paths << wav_file(dir.filePath(QStringLiteral("%1.wav").arg(seed)), song(seed, 60));
		QVERIFY(known.learn(paths.back()));
	}
	known.gather();
	const sound_t whole = song(4, 60);
	struct one_t {
		double tempo, pitch;
		bool key_lock;
	};
	const double semitone = std::pow(2, 1 / 12.0);
	for (const one_t &one : { one_t{ 1.12, 1, false }, one_t{ 0.92, 1, false }, one_t{ 1.115, 1, true }, one_t{ 0.885, 1, true }, one_t{ 1, semitone, true }, one_t{ 1, 1 / semitone / semitone, true } }) {
		const auto found = known.find(snurra_at_landmark_rate(on_a_deck(cut(whole, 20, 12 * one.tempo), one.tempo, one.key_lock, one.pitch), RATE));
		const double pitch = one.key_lock ? one.pitch : one.tempo;
		qInfo("at %.3f, pitch %.3f: %s at %.2f s, %.3f and %.3f, %d", one.tempo, pitch, qUtf8Printable(found.path), found.at_s, found.tempo, found.pitch, found.score);
		QCOMPARE(found.path, paths[3]);
		QVERIFY(found.sure);
		QVERIFY2(std::abs(found.tempo - one.tempo) < 0.004, qPrintable(QString::number(found.tempo)));
		QVERIFY2(std::abs(found.pitch - pitch) < 0.004, qPrintable(QString::number(found.pitch)));
	}
}

void known_test::two_mixed_are_both_named_and_a_copy_is_not_a_second() {
	QTemporaryDir dir;
	snurra_known_tunes known(dir.path());
	QStringList paths;
	for (unsigned seed = 1; seed <= 6; ++seed) {
		paths << wav_file(dir.filePath(QStringLiteral("%1.wav").arg(seed)), song(seed, 60));
		QVERIFY(known.learn(paths.back()));
	}
	const QString copy = dir.filePath(QStringLiteral("two again.wav"));
	QVERIFY(QFile::copy(paths[1], copy) && known.learn(copy));
	known.gather();
	/* The second from another place, at another tempo and quieter. */
	const sound_t one = cut(song(2, 60), 10, 20), other = on_a_deck(cut(song(5, 60), 25, 20 * 1.03), 1.03, false, 1);
	for (const double db : { 0.0, -6.0 }) {
		const auto both = known.find_all(snurra_at_landmark_rate(mixed(one, other, db), RATE));
		for (const auto &found : both) qInfo("%.0f dB: %s at %.2f s, %d of %d points, %d", db, qUtf8Printable(found.path), found.at_s, found.hits, found.of, found.score);
		QCOMPARE(both.size(), size_t(2));
		const auto &second = both[0].path == paths[4] ? both[0] : both[1], &first = both[0].path == paths[4] ? both[1] : both[0];
		QCOMPARE(second.path, paths[4]);
		QVERIFY(first.path == paths[1] || first.path == copy);
		QVERIFY(std::abs(first.at_s - 30) < 0.15 && std::abs(second.at_s - 25 - 20 * 1.03) < 0.3);
	}
	/* Alone, it is one, though the library has it twice. */
	QCOMPARE(known.find_all(snurra_at_landmark_rate(one, RATE)).size(), size_t(1));
	/* One after the other in what is heard: where each is. */
	sound_t row = cut(song(1, 60), 5, 9);
	const sound_t after = cut(song(6, 60), 40, 11);
	row.insert(row.end(), after.begin(), after.end());
	auto parts = known.find_all(snurra_at_landmark_rate(row, RATE));
	QCOMPARE(parts.size(), size_t(2));
	std::sort(parts.begin(), parts.end(), [](const auto &a, const auto &b) { return a.from_s < b.from_s; });
	qInfo("%.1f to %.1f s, %.1f to %.1f s", parts[0].from_s, parts[0].to_s, parts[1].from_s, parts[1].to_s);
	QCOMPARE(parts[0].path, paths[0]);
	QCOMPARE(parts[1].path, paths[5]);
	QVERIFY(std::abs(parts[0].to_s - 9) < 0.8 && std::abs(parts[1].from_s - 9) < 0.8);
}

/* An edit: pieces of three tunes, the middle one's ten seconds long, and a
 * file that is only the middle of a tune. */
void known_test::a_file_is_taken_apart_into_its_pieces() {
	QTemporaryDir dir;
	snurra_known_tunes known(dir.path());
	QStringList paths;
	for (unsigned seed = 1; seed <= 6; ++seed) {
		paths << wav_file(dir.filePath(QStringLiteral("%1.wav").arg(seed)), song(seed, 90));
		QVERIFY(known.learn(paths.back()));
	}
	sound_t edit = cut(song(1, 90), 30, 25);
	for (const sound_t &next : { cut(song(2, 90), 5, 10), cut(song(3, 90), 60, 28) }) edit.insert(edit.end(), next.begin(), next.end());
	const auto parts = known.parts_of(wav_file(dir.filePath(QStringLiteral("edit.wav")), edit));
	for (const auto &part : parts) qInfo("%s: %.1f to %.1f s, from %.1f s in it", qUtf8Printable(part.path), part.from_s, part.to_s, part.at_s);
	QCOMPARE(parts.size(), size_t(3));
	const double from[] = { 0, 25, 35 }, to[] = { 25, 35, 63 }, at[] = { 30, 5, 60 };
	for (size_t i = 0; i < 3; ++i) {
		QCOMPARE(parts[i].path, paths[int(i)]);
		QVERIFY2(std::abs(parts[i].from_s - from[i]) < 1.2 && std::abs(parts[i].to_s - to[i]) < 1.2, qPrintable(QStringLiteral("%1 to %2").arg(parts[i].from_s).arg(parts[i].to_s)));
		QVERIFY(std::abs(parts[i].at_s - parts[i].from_s - (at[i] - from[i])) < 0.2);
	}
	/* The first cut back in it while the next comes in over it is one part
	 * still. */
	const sound_t back = cut(song(1, 90), 5, 12), over = cut(song(2, 90), 30, 43);
	sound_t two = cut(song(1, 90), 10, 30);
	two.insert(two.end(), back.begin(), back.end());
	two.resize(size_t(70 * RATE));
	for (size_t i = 0; i < over.size(); ++i) two[size_t(27 * RATE) + i] += over[i];
	const auto both = known.parts_of(wav_file(dir.filePath(QStringLiteral("two.wav")), two));
	for (const auto &part : both) qInfo("%s: %.1f to %.1f s", qUtf8Printable(part.path), part.from_s, part.to_s);
	QCOMPARE(both.size(), size_t(2));
	QCOMPARE(both[0].path, paths[0]);
	QCOMPARE(both[1].path, paths[1]);
	QVERIFY(std::abs(both[0].to_s - 42) < 1.2 && std::abs(both[1].from_s - 27) < 1.2 && std::abs(both[1].to_s - 70) < 1.2);
	/* Shorter than one look, and most of another. */
	for (const double seconds : { 8.0, 26.0 }) {
		const auto alone = known.parts_of(wav_file(dir.filePath(QStringLiteral("part %1.wav").arg(seconds)), cut(song(5, 90), 40, seconds)));
		QCOMPARE(alone.size(), size_t(1));
		QCOMPARE(alone[0].path, paths[4]);
		QVERIFY(std::abs(alone[0].at_s - alone[0].from_s - 40) < 0.2 && std::abs(alone[0].to_s - seconds) < 1.2);
	}
}

/* What is kept has its form's number: another's is not read as this. */
void known_test::what_an_older_snurra_learnt_is_learnt_again() {
	QTemporaryDir dir;
	const QString one = wav_file(dir.filePath(QStringLiteral("one.wav")), song(1, 30)), two = wav_file(dir.filePath(QStringLiteral("two.wav")), song(2, 30));
	{
		snurra_known_tunes known(dir.path());
		QVERIFY(known.learn(one));
		known.gather();
		QVERIFY(known.learn(two));
		QVERIFY(known.knows(one) && known.knows(two));
	}
	const QDir loose(dir.path() + QStringLiteral("/landmarks"));
	QCOMPARE(loose.entryList(QDir::Files).size(), 1);
	for (const QString &name : { dir.filePath(QStringLiteral("landmarks.idx")), loose.filePath(loose.entryList(QDir::Files).first()) }) {
		QFile file(name);
		QVERIFY(file.open(QIODevice::ReadWrite));
		QByteArray bytes = file.readAll();
		const qsizetype at = bytes.indexOf("snurra-landmarks-");
		QVERIFY(at >= 0);
		bytes[at + 17] = '2';
		file.seek(0);
		file.write(bytes);
	}
	snurra_known_tunes known(dir.path());
	QCOMPARE(known.count(), 0);
	QVERIFY(!known.knows(one) && !known.knows(two));
	known.gather();
	QCOMPARE(known.count(), 0);
	QVERIFY(known.learn(one) && known.learn(two));
	known.gather();
	QCOMPARE(known.count(), 2);
	QCOMPARE(known.find(snurra_at_landmark_rate(cut(song(2, 30), 12, 6), RATE)).path, two);
}

void known_test::tunes_are_learnt() {
	const QStringList files = lines_of("SNURRA_KNOWN_FILES");
	if (files.isEmpty() || qEnvironmentVariableIsEmpty("SNURRA_KNOWN_CACHE")) QSKIP("no $SNURRA_KNOWN_FILES and $SNURRA_KNOWN_CACHE");
	snurra_known_tunes known(qEnvironmentVariable("SNURRA_KNOWN_CACHE"));
	const double least = qEnvironmentVariable("SNURRA_KNOWN_SECONDS", QStringLiteral("60")).toDouble();
	QElapsedTimer timer;
	timer.start();
	int learnt = 0;
	for (int i = 0; i < files.size() && timer.elapsed() < least * 1000; ++i)
		if (mine(i) && !known.knows(files[i])) learnt += known.learn(files[i]);
	qInfo("LEARNT %d in %.1f s", learnt, double(timer.elapsed()) / 1000);
	if (mine(0)) known.gather();
	qInfo("%d in the index", known.count());
}

/*
 * Each answer a line, for a script to count:
 * HEARD kind, seconds, the tune's number, right (1), another file (2) or
 * none (0), whether it was sure, its score, points heard, ms.
 */
void known_test::pieces_are_named() {
	const QStringList files = lines_of("SNURRA_KNOWN_FILES");
	if (files.isEmpty() || qEnvironmentVariableIsEmpty("SNURRA_KNOWN_CACHE")) QSKIP("no $SNURRA_KNOWN_FILES and $SNURRA_KNOWN_CACHE");
	snurra_known_tunes known(qEnvironmentVariable("SNURRA_KNOWN_CACHE"));
	const std::vector<harm_t> all = harms();
	const int many = qEnvironmentVariable("SNURRA_KNOWN_MANY", QStringLiteral("300")).toInt();
	for (int i = 0; i < files.size() && i < many; ++i) {
		if (!mine(i)) continue;
		std::mt19937 random(unsigned(i) + 1);
		const double length = double(snurra_read_tags(files[i]).length_us) / 1e6;
		const double from = 10 + std::max(0.0, length - 45) * double(random() % 1000) / 1000;
		for (const harm_t &harm : all) {
			if (!wanted(harm.kind)) continue;
			const sound_t whole = harmed_piece("tune", i, files[i], harm, from);
			if (rms_of(whole) < 0.002) continue;
			for (const int seconds : harm.seconds) {
				const sound_t piece = first_of(whole, seconds);
				const int64_t began = snurra_clock_us();
				const auto found = known.find_all(piece);
				const double ms = double(snurra_clock_us() - began) / 1000;
				int right = 0;
				if (!found.empty()) right = found[0].path == QFileInfo(files[i]).absoluteFilePath() ? 1 : 2;
				printf("HEARD\t%s\t%d\t%d\t%d\t%d\t%d\t%d\t%.0f\t%.3f\t%.1f\n", qPrintable(harm.kind), seconds, i, right, !found.empty() && found[0].sure, found.empty() ? 0 : found[0].score,
				       found.empty() ? 0 : found[0].hits, ms, found.empty() ? 0 : found[0].tempo, found.empty() ? 0 : found[0].at_s - from - seconds * harm.faster);
				if (right == 2) printf("OTHER\t%s\t%s\n", qUtf8Printable(files[i]), qUtf8Printable(found[0].path));
			}
		}
		fflush(stdout);
	}
}

/* BOTH kind, seconds, number, the louder named, the other named, how many more, ms. */
void known_test::two_at_once_are_named() {
	const QStringList files = lines_of("SNURRA_KNOWN_FILES");
	if (files.isEmpty() || qEnvironmentVariableIsEmpty("SNURRA_KNOWN_CACHE")) QSKIP("no $SNURRA_KNOWN_FILES and $SNURRA_KNOWN_CACHE");
	snurra_known_tunes known(qEnvironmentVariable("SNURRA_KNOWN_CACHE"));
	const int many = qEnvironmentVariable("SNURRA_KNOWN_MANY", QStringLiteral("300")).toInt();
	for (int i = 0; i + 1 < files.size() && i < many; ++i) {
		if (!mine(i)) continue;
		for (const double tempo : { 1.0, 1.03 }) {
			for (const int db : { 0, -6, -10 }) {
				const QString kind = QStringLiteral("mix %1 dB%2").arg(db).arg(tempo == 1 ? QString() : QStringLiteral(", each at its tempo"));
				if (!wanted(kind)) continue;
				const sound_t whole = kept_piece(QStringLiteral("mix %1 %2 %3").arg(i).arg(db).arg(tempo), [&] {
					const auto cut = [&](const QString &path, double from, double at) {
						const sound_t out = piece_of(path, from, WHOLE_S * at);
						return at == 1 ? out : on_a_deck(out, at, false, 1);
					};
					return mixed(cut(files[i], 60, tempo), cut(files[i + 1], 75, 2 - tempo), db);
				});
				for (const int s : { 10, 20 }) {
					const sound_t sound = first_of(whole, s);
					const int64_t began = snurra_clock_us();
					const auto found = known.find_all(sound);
					const double ms = double(snurra_clock_us() - began) / 1000;
					bool louder = false, softer = false;
					int more = 0;
					for (const auto &said : found) {
						if (said.path == QFileInfo(files[i]).absoluteFilePath()) louder = true;
						else if (said.path == QFileInfo(files[i + 1]).absoluteFilePath()) softer = true;
						else {
							++more;
							printf("OTHER\t%s + %s\t%s\n", qUtf8Printable(files[i]), qUtf8Printable(files[i + 1]), qUtf8Printable(said.path));
						}
					}
					printf("BOTH\t%s\t%d\t%d\t%d\t%d\t%d\t%.0f\n", qPrintable(kind), s, i, louder, softer, more, ms);
				}
			}
		}
		fflush(stdout);
	}
}

/* STRANGER kind, seconds, number, named, sure, score, points, ms. */
void known_test::others_are_not_named() {
	const QStringList files = lines_of("SNURRA_KNOWN_OTHERS");
	if (files.isEmpty() || qEnvironmentVariableIsEmpty("SNURRA_KNOWN_CACHE")) QSKIP("no $SNURRA_KNOWN_OTHERS and $SNURRA_KNOWN_CACHE");
	snurra_known_tunes known(qEnvironmentVariable("SNURRA_KNOWN_CACHE"));
	for (int i = 0; i < files.size(); ++i) {
		if (!mine(i)) continue;
		for (const double from : { 40.0, 100.0 }) {
			for (const harm_t &harm : harms()) {
				if ((harm.kind != QStringLiteral("clean") && harm.kind != QStringLiteral("room 5 dB")) || !wanted(harm.kind)) continue;
				const sound_t whole = harmed_piece(from < 60 ? "other" : "other later", i, files[i], harm, from);
				if (rms_of(whole) < 0.002) continue;
				for (const int seconds : harm.seconds) {
					const int64_t began = snurra_clock_us();
					const auto found = known.find_all(first_of(whole, seconds));
					printf("STRANGER\t%s\t%d\t%d\t%d\t%d\t%d\t%d\t%.0f\n", qPrintable(harm.kind), seconds, i, !found.empty(), !found.empty() && found[0].sure, found.empty() ? 0 : found[0].score,
					       found.empty() ? 0 : found[0].hits, double(snurra_clock_us() - began) / 1000);
					if (!found.empty()) printf("OTHER\t%s\t%s\n", qUtf8Printable(files[i]), qUtf8Printable(found[0].path));
				}
			}
		}
		fflush(stdout);
	}
}

/*
 * A file that is a minute of one, and one that is pieces of three with a
 * fade of three seconds between, the middle one's tune faster by 2 %.
 * PIECES kind, number, pieces right, pieces, others named, the worst end
 * of one, in s, ms.
 */
void known_test::files_of_pieces_are_taken_apart() {
	const QStringList files = lines_of("SNURRA_KNOWN_FILES");
	if (files.isEmpty() || qEnvironmentVariableIsEmpty("SNURRA_KNOWN_CACHE")) QSKIP("no $SNURRA_KNOWN_FILES and $SNURRA_KNOWN_CACHE");
	snurra_known_tunes known(qEnvironmentVariable("SNURRA_KNOWN_CACHE"));
	QTemporaryDir dir;
	const int many = qEnvironmentVariable("SNURRA_KNOWN_MANY", QStringLiteral("60")).toInt();
	struct one_t {
		QString path;
		double at, from, to;
	};
	auto look = [&](const char *kind, int i, const sound_t &sound, const std::vector<one_t> &holds) {
		const QString file = wav_file(dir.filePath(QStringLiteral("piece.wav")), sound);
		const int64_t began = snurra_clock_us();
		const auto parts = known.parts_of(file);
		const double ms = double(snurra_clock_us() - began) / 1000;
		int right = 0, others = 0;
		double worst = 0;
		for (const auto &part : parts) {
			const auto is = std::find_if(holds.begin(), holds.end(), [&](const one_t &one) { return QFileInfo(one.path).absoluteFilePath() == part.path; });
			if (is == holds.end() || std::abs(part.at_s - part.from_s - (is->at - is->from)) > 3) {
				++others;
				printf("OTHER\t%s\t%s\n", qUtf8Printable(files[i]), qUtf8Printable(part.path));
				continue;
			}
			++right;
			worst = std::max({ worst, std::abs(part.from_s - is->from), std::abs(part.to_s - is->to) });
		}
		printf("PIECES\t%s\t%d\t%d\t%zu\t%d\t%.1f\t%.0f\n", kind, i, right, holds.size(), others, worst, ms);
		fflush(stdout);
	};
	for (int i = 0; i + 2 < files.size() && i < many; ++i) {
		if (!mine(i)) continue;
		look("a minute", i, piece_of(files[i], 60, 60), { { files[i], 60, 0, 60 } });
		for (const int s : { 30, 12 }) {
			sound_t all;
			std::vector<one_t> holds;
			for (int k = 0; k < 3; ++k) {
				const double at = 50 + 20 * k, tempo = k == 1 ? 1.02 : 1;
				sound_t piece = piece_of(files[i + k], at, (s + 3) * tempo);
				if (tempo != 1) piece = on_a_deck(piece, tempo, true, 1);
				const size_t fade = all.empty() ? 0 : std::min({ size_t(3 * RATE), all.size(), piece.size() }), start = all.size() - fade;
				all.resize(start + piece.size());
				for (size_t n = 0; n < piece.size(); ++n) {
					const float in = n < fade ? float(n) / float(fade) : 1.0f;
					all[start + n] = n < fade ? all[start + n] * (1 - in) + in * piece[n] : piece[n];
				}
				holds.push_back({ files[i + k], at, double(start) / RATE, double(all.size()) / RATE });
			}
			look(s == 30 ? "three of half a minute" : "three of 12 s", i, all, holds);
		}
	}
}

/* PART from, to, looks, tempo, score, which. */
void known_test::a_set_is_taken_apart() {
	const QString set = qEnvironmentVariable("SNURRA_KNOWN_SET");
	if (set.isEmpty() || qEnvironmentVariableIsEmpty("SNURRA_KNOWN_CACHE")) QSKIP("no $SNURRA_KNOWN_SET and $SNURRA_KNOWN_CACHE");
	snurra_known_tunes known(qEnvironmentVariable("SNURRA_KNOWN_CACHE"));
	const int64_t began = snurra_clock_us();
	for (const auto &part : known.parts_of(set)) printf("PART\t%.0f\t%.0f\t%d\t%.3f\t%d\t%s\n", part.from_s, part.to_s, part.looks, part.tempo, part.score, qUtf8Printable(part.path));
	printf("SET\t%.0f s of %d tunes known\n", double(snurra_clock_us() - began) / 1e6, known.count());
}

int run_known_tests(int argc, char **argv) {
	known_test tests;
	return QTest::qExec(&tests, argc, argv);
}
#include "known_test.moc"
