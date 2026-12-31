/*
 * Sound coming in (capture.h, live_input.h): heard in the mix when told
 * to, its two clocks' drift taken up; its beat and key found, through a
 * room's noise too; rated, and followed, whether heard or not.
 */
#include <QElapsedTimer>
#include <QtTest>

#include <array>
#include <cmath>
#include <random>
#include <thread>
#include <vector>

#include "snurra/capture.h"
#include "snurra/clock.h"
#include "snurra/engine.h"
#include "snurra/live_input.h"
#ifdef CONFIG_SNURRA_KNOWN
#include "snurra/known_tunes.h"
#endif
#include "snurra/own_sound.h"
#include "snurra/source.h"
#include "snurra/stretch.h"
#include "snurra/genre.h"
#include "snurra/year.h"
#ifdef CONFIG_SNURRA_DJ
#include "snurra/rating.h"
#include "snurra/controls.h"
#include "snurra/embed.h"
#include "snurra/follower_rack.h"
#include "snurra/input_panel.h"
#include "snurra/library.h"
#include "snurra/tile.h"

#include <QComboBox>
#include <QDir>
#include <QFileInfo>
#include <QLabel>
#include <QSettings>
#include <QToolButton>
#include <QTreeView>
#endif
#ifdef CONFIG_SNURRA_FOLLOWERS
#include "snurra/drum_follower.h"
#endif

#if SNURRA_ALSA
#include <alsa/asoundlib.h>
#include <unistd.h>
#endif

namespace {
/* A device that gives what the test tells it to, when it tells it. */
class told_capture : public snurra_capture {
public:
	explicit told_capture(int rate) : m_rate(rate) {}
	bool start(came_t came) override {
		give = std::move(came);
		return true;
	}
	void stop() override { give = nullptr; }
	int rate() const override { return m_rate; }
	int period() const override { return 480; }
	QString name() const override { return QStringLiteral("told"); }
	came_t give;

private:
	int m_rate;
};

/* A tune: a kick on each beat, a hat between, a snare on two and four, a
 * chord a bar, i VI III VII in A minor, the same four bars round. Its
 * first beat on its first frame. */
std::vector<float> tune(double bpm, double seconds, int rate, double noise = 0, unsigned seed = 3) {
	std::vector<float> out(size_t(seconds * rate));
	std::mt19937 random(seed);
	std::normal_distribution<double> hiss(0, 1);
	const std::array<std::array<int, 3>, 4> chords{ { { 57, 60, 64 }, { 53, 57, 60 }, { 60, 64, 67 }, { 55, 59, 62 } } };
	const double beat = 60.0 / bpm;
	for (size_t i = 0; i < out.size(); ++i) {
		const double t = double(i) / rate, beats = t / beat, into = (beats - std::floor(beats)) * beat;
		const int bar = int(beats / 4) % 4, in_bar = int(beats) % 4;
		double v = 0.5 * std::exp(-into * 18) * std::sin(2 * M_PI * (50 * into + 4 * (1 - std::exp(-into * 40))));
		const double half = into - beat / 2;
		if (half > 0) v += 0.10 * std::exp(-half * 60) * hiss(random);
		if (in_bar % 2) v += 0.18 * std::exp(-into * 25) * hiss(random);
		for (int note : chords[size_t(bar)])
			for (int h = 1; h <= 3; ++h) v += 0.04 / h * std::sin(2 * M_PI * 440 * std::pow(2.0, (note - 69) / 12.0) * h * t);
		v += noise * hiss(random);
		out[i] = float(v);
	}
	return out;
}

/* `mono` given in blocks from `frame` on, its frame 0 captured at `origin`. */
void give(told_capture *device, const std::vector<float> &mono, size_t from, size_t to, int64_t origin) {
	std::vector<float> block(2 * 480);
	for (size_t at = from; at + 480 <= to; at += 480) {
		for (size_t i = 0; i < 480; ++i) block[2 * i] = block[2 * i + 1] = mono[(at + i) % mono.size()];
		device->give(block.data(), 480, origin + int64_t(at) * 1000000 / device->rate());
	}
}

double rms(const std::vector<float> &stereo, size_t from, size_t to) {
	double sum = 0;
	for (size_t i = 2 * from; i < 2 * to; ++i) sum += double(stereo[i]) * stereo[i];
	return std::sqrt(sum / double(2 * (to - from)));
}

/* A sine given by a device `ppm` fast, beside a render at 48 kHz in blocks
 * of 1024; what is rendered. */
std::vector<float> through(snurra_input_channel &channel, told_capture *device, double hz, double ppm, double seconds, float under = 0) {
	std::vector<float> out;
	const int64_t origin = 1000000000;
	const double in_rate = device->rate() * (1 + ppm / 1e6);
	std::vector<float> block(2 * 480);
	int64_t given = 0;
	for (int64_t n = 0; n * 1024 < int64_t(seconds * 48000); ++n) {
		const int64_t now = origin + n * 1024 * 1000000 / 48000;
		/* All that was captured by now. */
		while (double(given + 480) / in_rate <= double(now - origin) / 1e6) {
			for (int i = 0; i < 480; ++i) block[size_t(2 * i)] = block[size_t(2 * i + 1)] = 0.25f * float(std::sin(2 * M_PI * hz * double(given + i) / in_rate));
			device->give(block.data(), 480, origin + int64_t(std::llround(double(given) / in_rate * 1e6)));
			given += 480;
		}
		const size_t at = out.size();
		out.resize(at + 2 * 1024, under);
		channel.render_add(out.data() + at, 1024, 48000, now + 40000);
	}
	return out;
}
}

namespace {
QString wav_of(const QTemporaryDir &dir, const QString &name, const std::vector<float> &mono, int rate) {
	const QString path = dir.filePath(name);
	QFile file(path);
	if (!file.open(QIODevice::WriteOnly)) return QString();
	QByteArray bytes;
	QDataStream to(&bytes, QIODevice::WriteOnly);
	to.setByteOrder(QDataStream::LittleEndian);
	const quint32 size = quint32(mono.size() * 2);
	to.writeRawData("RIFF", 4);
	to << quint32(36 + size);
	to.writeRawData("WAVEfmt ", 8);
	to << quint32(16) << quint16(1) << quint16(1) << quint32(rate) << quint32(rate * 2) << quint16(2) << quint16(16);
	to.writeRawData("data", 4);
	to << size;
	for (float v : mono) to << qint16(std::lround(std::clamp(v, -1.0f, 1.0f) * 32767));
	file.write(bytes);
	return path;
}
}

class input_test : public QObject {
	Q_OBJECT
private slots:
	void it_is_heard_only_when_told_and_whole_whatever_its_clock();
	void the_music_goes_down_under_a_voice();
	void a_microphone_on_one_side_is_on_both();
	void its_beat_and_key_are_found_through_a_rooms_noise();
	void noise_and_quiet_have_no_beat();
#ifdef CONFIG_SNURRA_KNOWN
	void a_tune_of_ones_own_is_known_by_ear();
	void what_was_learnt_is_gathered_and_replaced();
	void ones_own_tunes_are_found_in_a_set();
#endif
	void it_sounds_like_the_year_its_file_does();
	void a_file_comes_in_as_a_device_would_give_it();
#ifdef CONFIG_SNURRA_DJ
	void it_is_rated_though_unheard();
	void noise_is_not_rated();
	void the_decks_keep_to_it_and_all_take_it_where_none_plays();
	void the_panel_opens_nothing_unasked_and_keeps_only_what_is_chosen();
#ifdef CONFIG_SNURRA_KNOWN
	void the_tune_heard_is_shown_in_the_browser();
#endif
#endif
#ifdef CONFIG_SNURRA_FOLLOWERS
	void the_drums_follow_it();
#endif
	void a_tune_heard_ahead_is_its_last_phrase();
	void snurras_own_sound_is_taken_out_of_it();
	void alsas_capture_gives_what_was_played_and_when();
	void what_the_computer_plays_is_heard_and_nothing_kept_from_it();
	void another_players_beat_is_heard_past_snurras_own();
};

void input_test::it_is_heard_only_when_told_and_whole_whatever_its_clock() {
	for (const int rate : { 48000, 44100 }) {
		for (const double ppm : { 0.0, 300.0, -300.0 }) {
			auto owned = std::make_unique<told_capture>(rate);
			told_capture *device = owned.get();
			std::shared_ptr<snurra_live_input> input = snurra_live_input::run(std::move(owned));
			QVERIFY(input);
			snurra_input_channel off(input), on(input);
			on.set_on(true);
			const std::vector<float> out = through(on, device, 440, ppm, 20);
			QCOMPARE(on.dry(), 0);
			QVERIFY(on.late_us() > 0 && on.late_us() < 80000);
			/* As loud as it came, at its pitch, and nowhere a step a 440
			 * Hz sine of a quarter does not make: 0.0144 a frame. */
			const size_t half = out.size() / 4, end = out.size() / 2;
			QVERIFY(std::abs(rms(out, half, end) - 0.25 / std::sqrt(2)) < 0.002);
			double step = 0;
			int turns = 0;
			for (size_t i = 48000; i < end; ++i) {
				step = std::max(step, std::abs(double(out[2 * i]) - out[2 * i - 2]));
				turns += i > half && out[2 * i - 2] < 0 && out[2 * i] >= 0;
			}
			qInfo("%d Hz, %+.0f ppm: %lld us late, the greatest step %.4f, %.2f Hz", rate, ppm, (long long)on.late_us(), step, turns / (double(end - half) / 48000));
			QVERIFY2(step < 0.0150, qPrintable(QString::number(step)));
			QVERIFY(std::abs(turns / (double(end - half) / 48000) - 440) < 0.3);
			std::vector<float> none(2 * 1024, 0.0f);
			off.render_add(none.data(), 1024, 48000, 1020000000);
			QVERIFY(std::all_of(none.begin(), none.end(), [](float v) { return v == 0; }));
		}
	}
}

void input_test::the_music_goes_down_under_a_voice() {
	auto owned = std::make_unique<told_capture>(48000);
	told_capture *device = owned.get();
	std::shared_ptr<snurra_live_input> input = snurra_live_input::run(std::move(owned));
	snurra_input_channel channel(input);
	channel.set_on(true);
	channel.set_talkover_db(12);
	/* The music a constant, so it is what the mix's mean is. */
	const std::vector<float> out = through(channel, device, 400, 0, 3, 0.2f);
	double mean = 0;
	for (size_t i = 96000; i < 2 * 96000; ++i) mean += out[i];
	mean /= 96000;
	QVERIFY2(std::abs(mean - 0.2 * std::pow(10, -12 / 20.0)) < 0.002, qPrintable(QString::number(mean)));
	/* Nobody speaking, it comes back. */
	std::vector<float> still(2 * 480, 0.0f), later(2 * 48000 * 2, 0.2f);
	for (int n = 0; n < 250; ++n) device->give(still.data(), 480, 1003000000 + n * 10000);
	for (int n = 0; n < 93; ++n) channel.render_add(later.data() + 2 * 1024 * n, 1024, 48000, 1003040000 + int64_t(n) * 1024 * 1000000 / 48000);
	QVERIFY2(std::abs(later[2 * 1024 * 92] - 0.2f) < 0.001f, qPrintable(QString::number(double(later[2 * 1024 * 92]))));
}

void input_test::a_microphone_on_one_side_is_on_both() {
	auto owned = std::make_unique<told_capture>(48000);
	told_capture *device = owned.get();
	std::shared_ptr<snurra_live_input> input = snurra_live_input::run(std::move(owned));
	std::vector<float> block(2 * 480);
	for (int i = 0; i < 480; ++i) block[size_t(2 * i)] = 0.5f;
	block[2 * 100] = std::nanf("");   /* and a driver's nonsense is nothing */
	input->set_side(snurra_live_input::LEFT);
	device->give(block.data(), 480, 1000000);
	QCOMPARE(input->sample(479, 0), 0.5f);
	QCOMPARE(input->sample(479, 1), 0.5f);
	QCOMPARE(input->sample(100, 0), 0.0f);
	QCOMPARE(input->take_peak(), 0.5f);
	input->set_side(snurra_live_input::RIGHT);
	device->give(block.data(), 480, 1010000);
	QCOMPARE(input->sample(959, 0), 0.0f);
}

void input_test::its_beat_and_key_are_found_through_a_rooms_noise() {
	for (const double bpm : { 124.0, 138.0, 96.0, 174.0 }) {
		for (const double noise : { 0.0, 0.05 }) {
			auto owned = std::make_unique<told_capture>(48000);
			told_capture *device = owned.get();
			std::shared_ptr<snurra_live_input> input = snurra_live_input::run(std::move(owned));
			const std::vector<float> mono = tune(bpm, 20, 48000, noise);
			/* Captured by now: the last of it just came. */
			const int64_t origin = snurra_clock_us() - 20000000;
			give(device, mono, 0, mono.size(), origin);
			QTRY_VERIFY_WITH_TIMEOUT(input->heard().beat, 20000);
			const snurra_live_input::heard_t heard = input->heard();
			double beats = double(heard.at_us - origin) / 1e6 * bpm / 60;
			beats -= std::round(beats);
			const double ratio = heard.bpm() / bpm;
			qInfo("%.0f BPM, noise %.2f: %.2f BPM, a beat %.1f ms off, key %d", bpm, noise, heard.bpm(), beats * 60000 / bpm, heard.key);
			QVERIFY2(std::abs(ratio - 1) < 0.003 || std::abs(ratio - 0.5) < 0.0015, qPrintable(QString::number(heard.bpm())));
			QVERIFY2(std::abs(beats * 60000 / bpm) < 10, qPrintable(QString::number(beats * 60000 / bpm)));
			/* A minor, or C major, which are the same notes. */
			QVERIFY2(heard.key == 21 || heard.key == 0, qPrintable(QString::number(heard.key)));
		}
	}
}

void input_test::noise_and_quiet_have_no_beat() {
	for (const double level : { 0.1, 0.0005 }) {
		auto owned = std::make_unique<told_capture>(48000);
		told_capture *device = owned.get();
		std::shared_ptr<snurra_live_input> input = snurra_live_input::run(std::move(owned));
		std::mt19937 random(5);
		std::normal_distribution<float> hiss(0, float(level));
		std::vector<float> mono(48000 * 20);
		for (float &v : mono) v = hiss(random);
		give(device, mono, 0, mono.size(), snurra_clock_us() - 20000000);
		QTest::qWait(3000);
		QVERIFY(!input->heard().beat);
		snurra_live_input::lead_t lead;
		QVERIFY(!input->lead(lead));
	}
}


void input_test::a_file_comes_in_as_a_device_would_give_it() {
	QTemporaryDir dir;
	std::vector<float> ramp(48000);
	for (size_t i = 0; i < ramp.size(); ++i) ramp[i] = float(i) / 48000;
	QString why;
	std::shared_ptr<snurra_live_input> input = snurra_live_input::open(QStringLiteral("file:") + wav_of(dir, QStringLiteral("ramp.wav"), ramp, 48000), &why);
	QVERIFY2(input, qPrintable(why));
	QTest::qWait(1500);
	/* By its times, a second of it a second; and round again. */
	double a = 0, b = 0;
	const int64_t now = snurra_clock_us();
	QVERIFY(input->frame_at(now, a) && input->frame_at(now + 1000000, b));
	QVERIFY(std::abs(b - a - 48000) < 1);
	QVERIFY(std::abs(a - double(input->newest())) < 4800);
	const int64_t at = input->newest() - 100;
	/* One channel in both, 3 dB down, as every file of one is played. */
	QVERIFY2(std::abs(input->sample(at, 0) - float(at % 48000) / 48000 * float(M_SQRT1_2)) < 0.001f,
	         qPrintable(QStringLiteral("%1 at %2").arg(double(input->sample(at, 0))).arg(at)));
	QVERIFY(!snurra_live_input::open(QStringLiteral("file:/nowhere.wav"), &why));
	QVERIFY(!why.isEmpty());
	QVERIFY(!snurra_live_input::open(QStringLiteral("none"), &why));
}

#ifdef CONFIG_SNURRA_KNOWN
namespace {
/* Music no two of which are alike: a random phrase of notes for each seed,
 * never quite the same twice, over a kick. */
std::vector<float> song(unsigned seed, double seconds, int rate) {
	std::mt19937 random(seed);
	std::vector<float> out(size_t(seconds * rate));
	const double step = 0.21 + 0.01 * double(seed % 7);
	for (double at = 0; at < seconds; at += step) {
		const double hz = 220 * std::pow(2.0, double(random() % 40) / 12);
		const size_t from = size_t(at * rate), to = std::min(out.size(), from + size_t(0.5 * rate));
		for (size_t i = from; i < to; ++i) {
			const double t = double(i - from) / rate;
			for (int h = 1; h <= 4; ++h) out[i] += float(0.08 / h * std::exp(-t * 6) * std::sin(2 * M_PI * hz * h * t));
			out[i] += float(0.2 * std::exp(-t * 30) * std::sin(2 * M_PI * 55 * t));
		}
	}
	return out;
}
std::vector<float> through_a_room(std::vector<float> sound, double noise) {
	std::mt19937 random(9);
	std::normal_distribution<double> hiss(0, noise);
	double low = 0;
	for (float &v : sound) {
		low += 0.4 * (double(v) + hiss(random) - low);
		v = float(low);
	}
	return sound;
}
}

/* Out of the middle of it, through a noise near as loud as it, and 3 %
 * faster on a turntable: which it is, and where in it. One not learnt is
 * none of them. */
void input_test::a_tune_of_ones_own_is_known_by_ear() {
	QTemporaryDir dir;
	snurra_known_tunes known(dir.path());
	QStringList paths;
	for (unsigned seed = 1; seed <= 6; ++seed) {
		paths << wav_of(dir, QStringLiteral("song %1.wav").arg(seed), song(seed, 60, 44100), 44100);
		QVERIFY(!known.knows(paths.back()));
		QVERIFY(known.learn(paths.back()));
		QVERIFY(known.knows(paths.back()));
	}
	known.gather();
	QCOMPARE(known.count(), 6);
	QVERIFY(known.knows(paths[2]));
	const std::vector<float> whole = song(3, 60, 48000);
	auto piece = [](const std::vector<float> &of, double from, double to) { return std::vector<float>(of.begin() + std::ptrdiff_t(from * 48000), of.begin() + std::ptrdiff_t(to * 48000)); };
	const snurra_known_tunes::found_t heard = known.find(snurra_at_landmark_rate(through_a_room(piece(whole, 20, 35), 0.1), 48000));
	qInfo("%s at %.2f s, %d of %d points, %d", qUtf8Printable(heard.path), heard.at_s, heard.hits, heard.of, heard.score);
	QCOMPARE(heard.path, paths[2]);
	QVERIFY(heard.sure);
	QVERIFY2(std::abs(heard.at_s - 35) < 0.15, qPrintable(QString::number(heard.at_s)));
	/* A turntable: pitch and all. */
	std::vector<float> fast;
	for (double at = 20 * 48000; at < 40 * 48000; at += 1.03) fast.push_back(whole[size_t(at)]);
	const snurra_known_tunes::found_t faster = known.find(snurra_at_landmark_rate(through_a_room(fast, 0.05), 48000));
	QCOMPARE(faster.path, paths[2]);
	QVERIFY(std::abs(faster.tempo - 1.03) < 0.006);
	QVERIFY2(std::abs(faster.at_s - 40) < 0.4, qPrintable(QString::number(faster.at_s)));
	/* A deck that keeps the pitch: 4 % faster, note for note. */
	{
		std::vector<float> quick;
		snurra_stretch stretch(48000, [at = size_t(20 * 48000), &whole](float *frame) mutable {
			std::fill(frame, frame + snurra_stretch::CHANNELS, at < whole.size() ? whole[at] : 0.0f);
			++at;
			return true;
		});
		float frame[snurra_stretch::CHANNELS];
		while (quick.size() < 18 * 48000 && stretch.next(frame, 1.04, true)) quick.push_back(frame[0]);
		const snurra_known_tunes::found_t kept = known.find(snurra_at_landmark_rate(through_a_room(quick, 0.05), 48000));
		QCOMPARE(kept.path, paths[2]);
		QVERIFY2(std::abs(kept.tempo - 1.04) < 0.011, qPrintable(QString::number(kept.tempo)));
	}
	for (unsigned seed = 21; seed < 23; ++seed) {
		const snurra_known_tunes::found_t none = known.find(snurra_at_landmark_rate(piece(song(seed, 40, 48000), 10, 30), 48000));
		QVERIFY2(!none.sure, qPrintable(QStringLiteral("%1 for a stranger: %2 of %3 points, %4").arg(none.path).arg(none.hits).arg(none.of).arg(none.score)));
	}
	QVERIFY(known.find({}).path.isEmpty());
	/* The same figure in every bar of both is not the same tune: it
	 * agrees at each bar, and is a few landmarks. */
	auto stroked = [](std::vector<float> sound, int rate) {
		for (size_t i = 0; i < sound.size(); ++i) {
			const double t = std::fmod(double(i) / rate, 1.0), after = t - 0.15;
			double stroke = std::exp(-t * 25) * std::sin(2 * M_PI * 1200 * t);
			if (after > 0) stroke += std::exp(-after * 25) * std::sin(2 * M_PI * 1700 * after);
			sound[i] = 0.3f * sound[i] + float(0.3 * stroke);
		}
		return sound;
	};
	QVERIFY(known.learn(wav_of(dir, QStringLiteral("stroked.wav"), stroked(song(9, 60, 44100), 44100), 44100)));
	known.gather();
	const snurra_known_tunes::found_t stroke = known.find(snurra_at_landmark_rate(piece(stroked(song(31, 40, 48000), 48000), 10, 30), 48000));
	qInfo("a stroke in common: \"%s\", %d of %d points, %d", qUtf8Printable(stroke.path), stroke.hits, stroke.of, stroke.score);
	QVERIFY(stroke.path.isEmpty());

	/* And as it comes in: named, and gone when it has stopped. */
	QVERIFY(snurra_known_tunes::shared().learn(paths[2]));
	auto owned = std::make_unique<told_capture>(48000);
	told_capture *device = owned.get();
	std::shared_ptr<snurra_live_input> input = snurra_live_input::run(std::move(owned));
	QVERIFY(input);
	const auto named = [&input] {
		QStringList paths;
		for (const auto &one : input->heard().tunes) paths << one.path;
		paths.sort();
		return paths.join(QLatin1Char(' '));
	};
	/* Where in it at `when`, by a look at more than the first `from_s`. */
	const auto place = [&input](int64_t when, double from_s) {
		const auto tunes = input->heard().tunes;
		return tunes.empty() || tunes.front().at_s < from_s ? -1.0 : tunes.front().at_s + double(when - tunes.front().at_us) / 1e6 * tunes.front().tempo;
	};
	give(device, whole, 12 * 48000, 36 * 48000, snurra_clock_us() - int64_t(36) * 1000000);
	QTRY_COMPARE_WITH_TIMEOUT(named(), paths[2], 20000);
	QVERIFY2(input->heard().tunes_known >= 1, qPrintable(QString::number(input->heard().tunes_known)));
	/* Named first from what had come by then, and where it is by what comes
	 * after: far enough on that a slow machine looks again. */
	give(device, whole, 36 * 48000, 58 * 48000, snurra_clock_us() - int64_t(22) * 1000000);
	const int64_t ends = snurra_clock_us();
	/* All 22 s came at once, and a slow machine looks part way through
	 * them and long after: as they end it is 58 s into it less what the
	 * look took, and by now that or more. */
	QTRY_VERIFY2_WITH_TIMEOUT(place(ends, 40) > 0 && place(ends, 40) < 58.2 && place(snurra_clock_us(), 40) > 57.8,
	                          qPrintable(QStringLiteral("%1 then, %2 now").arg(place(ends, 40)).arg(place(snurra_clock_us(), 40))), 30000);
	give(device, std::vector<float>(48000 * 6, 0.0f), 0, 48000 * 6, snurra_clock_us());
	QTRY_VERIFY_WITH_TIMEOUT(input->heard().tunes.empty(), 20000);
	/* Another mixed into it: both, and then the other alone, once three
	 * looks have not found the first. */
	const std::vector<float> second = song(12, 120, 48000);
	const QString longer = wav_of(dir, QStringLiteral("another.wav"), second, 48000);
	QVERIFY(snurra_known_tunes::shared().learn(longer));
	owned = std::make_unique<told_capture>(48000);
	device = owned.get();
	input = snurra_live_input::run(std::move(owned));
	std::vector<float> mixed(size_t(130) * 48000);
	for (size_t i = 0; i < mixed.size(); ++i) mixed[i] = 0.7f * ((i < 30 * 48000 ? whole[i] : 0) + (i >= 10 * 48000 ? second[i - 10 * 48000] : 0));
	const int64_t origin = snurra_clock_us();
	give(device, mixed, 0, 28 * 48000, origin);
	QTRY_COMPARE_WITH_TIMEOUT(named(), longer + QLatin1Char(' ') + paths[2], 60000);
	/* Named by what had come by then; the one began ten seconds later. */
	const auto both = input->heard().tunes;
	QCOMPARE(both.size(), size_t(2));
	QVERIFY2(std::abs(std::abs(both[0].at_s - both[1].at_s) - 10) < 0.2, qPrintable(QStringLiteral("%1 and %2").arg(both[0].at_s).arg(both[1].at_s)));
	/* As a sound comes, a little at a time, each looked at or a few at once. */
	for (int given = 28; given < 124 && named() != longer; given += 6) {
		give(device, mixed, size_t(given) * 48000, size_t(given + 6) * 48000, origin);
		const int64_t looked = input->heard().tunes.empty() ? 0 : input->heard().tunes.back().at_us;
		QElapsedTimer waited;
		waited.start();
		while (waited.elapsed() < 3000 && !input->heard().tunes.empty() && input->heard().tunes.back().at_us == looked) QTest::qWait(50);
	}
	QCOMPARE(named(), longer);
}

/* Two tunes of one's own in a set, one of them faster, with a stranger
 * between: found at their places, and the set opens into them. */
void input_test::ones_own_tunes_are_found_in_a_set() {
	constexpr int AT = 22050;
	QTemporaryDir dir, music;
	snurra_known_tunes &known = snurra_known_tunes::shared();
	const QString one = wav_of(music, QStringLiteral("One.wav"), song(41, 90, AT), AT), two = wav_of(music, QStringLiteral("Two.wav"), song(42, 90, AT), AT);
	QVERIFY(known.learn(one) && known.learn(two));
	/* The library has it twice, as libraries do. */
	QVERIFY(QFile::copy(two, music.filePath(QStringLiteral("Two, again.wav"))) && known.learn(music.filePath(QStringLiteral("Two, again.wav"))));
	std::vector<float> set = song(41, 90, AT);
	set.erase(set.begin(), set.begin() + 20 * AT);              /* 70 s of it, from 20 s in */
	const std::vector<float> stranger = song(77, 90, AT), other = song(42, 90, AT);
	set.insert(set.end(), stranger.begin(), stranger.end());    /* to 2:40 */
	for (double at = 5 * AT; at < 90 * AT - 1; at += 1.03) set.push_back(other[size_t(at)]);
	const QString path = wav_of(dir, QStringLiteral("Set.wav"), set, AT);
	/* Itself learnt, as a library's sets are, and not taken for its own. */
	QVERIFY(known.learn(path));
	double told = 0;
	const std::vector<snurra_known_tunes::part_t> parts = known.parts_of(path, {}, [&](double part) { told = part; });
	for (const auto &part : parts) qInfo("%s: %.0f to %.0f s, from %.1f s in it at %.2f, %d looks", qUtf8Printable(part.path), part.from_s, part.to_s, part.at_s, part.tempo, part.looks);
	QVERIFY(told > 0.9);
	QCOMPARE(parts.size(), size_t(2));
	QCOMPARE(parts[0].path, one);
	QVERIFY(QFileInfo(parts[1].path).fileName().startsWith(QStringLiteral("Two")));
	QVERIFY(parts[0].from_s < 1 && std::abs(parts[0].at_s - 20) < 0.5);
	QVERIFY(std::abs(parts[1].from_s - 160) <= 12 && std::abs(parts[1].tempo - 1.03) < 0.011);
	/* Given up at once. */
	QVERIFY(known.parts_of(path, [] { return true; }).empty());

	/* Half a minute of one, and nothing else. */
	const QString part = wav_of(dir, QStringLiteral("Piece.wav"), std::vector<float>(other.begin() + 61 * AT / 2, other.begin() + 121 * AT / 2), AT);

	/* In the browser: a row for each, and one for what is not known. */
	snurra_library library(dir.path());
	library.resize(900, 600);
	library.show();
	QTRY_VERIFY_WITH_TIMEOUT(!library.loading() && library.shown().contains(path), 20000);
	library.find_tunes_in({ path });
	QVERIFY(library.finding_tunes());
	QTRY_VERIFY_WITH_TIMEOUT(!library.finding_tunes(), 60000);
	const std::vector<snurra_chapter> tracks = snurra_read_chapters(path);
	QCOMPARE(tracks.size(), size_t(3));
	QCOMPARE(tracks[0].title, QStringLiteral("One"));
	QCOMPARE(tracks[1].title, QStringLiteral("?"));
	QVERIFY(tracks[2].title.startsWith(QStringLiteral("Two")));
	QVERIFY(std::abs(double(tracks[2].start_us) / 1e6 - parts[1].from_s) < 0.1);
	const auto *view = library.findChild<QTreeView *>();
	QVERIFY(view);
	const QModelIndexList rows = view->model()->match(view->model()->index(0, 0), Qt::DisplayRole, QStringLiteral("Two"), 1, Qt::MatchContains | Qt::MatchRecursive);
	QVERIFY(!rows.isEmpty() && rows[0].parent().isValid());
	/* A part of a tune has said of what and where from, and no tracklist. */
	library.find_tunes_in({ part });
	QTRY_VERIFY_WITH_TIMEOUT(!library.finding_tunes(), 60000);
	const QLabel *status = library.findChild<QLabel *>(QStringLiteral("snurra-library-status"));
	QVERIFY(status);
	QVERIFY2(status->text().contains(QStringLiteral("it is Two")) && status->text().endsWith(QStringLiteral("from 0:30 on")), qPrintable(status->text()));
	QVERIFY(snurra_read_chapters(part).empty());
	/* Its own sheet may be written again; another's is left. */
	QVERIFY(!snurra_has_own_tracks(path));
	QCOMPARE(snurra_put_tracks(path, parts), snurra_cue_of(path));
	QFile sheet(dir.filePath(QStringLiteral("Set.cue")));
	QVERIFY(sheet.open(QIODevice::WriteOnly | QIODevice::Truncate));
	sheet.write("FILE \"Set.wav\" WAVE\n TRACK 01 AUDIO\n  TITLE \"By hand\"\n  INDEX 01 00:00:00\n");
	sheet.close();
	QVERIFY(snurra_has_own_tracks(path));
	QVERIFY(snurra_put_tracks(path, parts).isEmpty());
	QCOMPARE(snurra_read_chapters(path)[0].title, QStringLiteral("By hand"));
}

/* One changed since is learnt again, and the one before it gone; a torn
 * index is none, and is not read past its end. */
void input_test::what_was_learnt_is_gathered_and_replaced() {
	QTemporaryDir dir;
	snurra_known_tunes known(dir.path());
	const QString one = wav_of(dir, QStringLiteral("one.wav"), song(1, 40, 44100), 44100), two = wav_of(dir, QStringLiteral("two.wav"), song(2, 40, 44100), 44100);
	QVERIFY(known.learn(one) && known.learn(two));
	known.gather();
	QVERIFY(QDir(dir.path() + QStringLiteral("/landmarks")).entryList(QDir::Files).isEmpty());
	auto of = [&](unsigned seed) {
		const std::vector<float> whole = song(seed, 40, 11025);
		return known.find(std::vector<float>(whole.begin() + 11025 * 10, whole.begin() + 11025 * 30)).path;
	};
	QCOMPARE(of(1), one);
	QCOMPARE(of(2), two);
	/* The file is another tune now. */
	wav_of(dir, QStringLiteral("one.wav"), song(5, 45, 44100), 44100);
	QVERIFY(!known.knows(one));
	QVERIFY(known.learn(one));
	known.gather();
	QCOMPARE(known.count(), 2);
	QCOMPARE(of(5), one);
	QCOMPARE(of(2), two);
	QVERIFY(of(1) != one);
	/* Another snurra of the same cache has them. */
	QVERIFY(snurra_known_tunes(dir.path()).knows(two));
	const QString index = dir.path() + QStringLiteral("/landmarks.idx");
	const qint64 whole = QFileInfo(index).size();
	QVERIFY(QFile::resize(index, whole / 2));
	QCOMPARE(known.count(), 0);
	QVERIFY(of(2).isEmpty());
	QVERIFY(known.learn(two));
	known.gather();
	QCOMPARE(of(2), two);
}
#endif

/* Half a minute coming in at 48 kHz sounds like the year the same half
 * minute read as a file does. */
void input_test::it_sounds_like_the_year_its_file_does() {
	QTemporaryDir dir;
	const std::vector<float> mono = tune(124, 40, 48000, 0.01);
	std::unique_ptr<snurra_source> file = snurra_open_source(wav_of(dir, QStringLiteral("tune.wav"), mono, 48000), SNURRA_YEAR_RATE, 0);
	const snurra_year wanted = snurra_sounds_like(*file, SNURRA_YEAR_RATE);
	QVERIFY(wanted.year > 0);
	auto owned = std::make_unique<told_capture>(48000);
	told_capture *device = owned.get();
	std::shared_ptr<snurra_live_input> input = snurra_live_input::run(std::move(owned));
	give(device, mono, 0, mono.size(), snurra_clock_us() - 40000000);
	QTRY_VERIFY_WITH_TIMEOUT(input->heard().year > 0, 20000);
	qInfo("the file like %d (+-%d), coming in like %d", wanted.year, wanted.spread, input->heard().year);
	QVERIFY(std::abs(input->heard().year - wanted.year) <= 2);
	/* The genre as well, by its wide kind where no more stands out. */
	file->seek(0);
	const snurra_genre_found sounds = snurra_genre_of_bands(snurra_hear_bands(*file, SNURRA_YEAR_RATE), 124);
	QVERIFY(!sounds.wide.isEmpty());
	qInfo("the file like %s, coming in like %s", qUtf8Printable(sounds.why), qUtf8Printable(input->heard().genre));
	QCOMPARE(input->heard().genre, sounds.genre >= 0 ? QString::fromLatin1(snurra_genres()[size_t(sounds.genre)].name) : sounds.wide);
	/* And quiet, like none. */
	give(device, std::vector<float>(48000 * 4, 0.0f), 0, 48000 * 4, snurra_clock_us());
	QTRY_COMPARE_WITH_TIMEOUT(input->heard().year, 0, 60000);
	QVERIFY(input->heard().genre.isEmpty());
}

#ifdef CONFIG_SNURRA_DJ
void input_test::it_is_rated_though_unheard() {
	auto owned = std::make_unique<told_capture>(48000);
	told_capture *device = owned.get();
	std::shared_ptr<snurra_live_input> input = snurra_live_input::run(std::move(owned));
	snurra_rating rating(&input->tap(), input->rate());
	const std::vector<float> mono = tune(124, 60 * 16 / 124.0 * 8, 48000, 0.02);
	const int64_t origin = snurra_clock_us();
	for (size_t at = 0; at < mono.size(); at += 48000 * 3) {
		give(device, mono, at, std::min(mono.size(), at + 48000 * 3), origin);
		QTest::qWait(250);
	}
	QTRY_VERIFY_WITH_TIMEOUT(rating.now() >= 0, 20000);
	qInfo("rated %d", rating.now());
	QVERIFY(rating.now() > 40);
}

/* A room with nothing playing in it is no tune: a hiss at a microphone's
 * level gets no number. */
void input_test::noise_is_not_rated() {
	auto owned = std::make_unique<told_capture>(48000);
	told_capture *device = owned.get();
	std::shared_ptr<snurra_live_input> input = snurra_live_input::run(std::move(owned));
	snurra_rating rating(&input->tap(), input->rate());
	std::mt19937 random(5);
	for (const float level : { 0.003f, 0.05f }) {
		std::normal_distribution<float> hiss(0, level);
		std::vector<float> mono(48000 * 48);
		for (float &v : mono) v = hiss(random);
		const int64_t origin = snurra_clock_us();
		for (size_t at = 0; at < mono.size(); at += 48000 * 3) {
			give(device, mono, at, at + 48000 * 3, origin);
			QTest::qWait(250);
		}
		QTest::qWait(1500);
		qInfo("a hiss of %.3f rated %d", double(level), rating.now());
		QCOMPARE(rating.now(), -1);
	}
}

/*
 * The decks' view with an input of 124 BPM: SYNC DECKS on, a deck playing
 * a tune of 120 goes at 124, its beat on the input's within 10 ms and held
 * there, with nothing of the input heard; SYNC, with no other deck, meets
 * it too. And where no deck plays the followers and the rating take it.
 */
void input_test::the_decks_keep_to_it_and_all_take_it_where_none_plays() {
	QTemporaryDir dir;
	/* Whole phrases, so it goes round on the beat. */
	qputenv("SNURRA_INPUT", "file:" + wav_of(dir, QStringLiteral("room.wav"), tune(124, 60.0 / 124 * 64, 48000), 48000).toLocal8Bit());
	auto none = qScopeGuard([] { qputenv("SNURRA_INPUT", "none"); });
	const QString slow = wav_of(dir, QStringLiteral("slow.wav"), tune(120, 64, 48000), 48000);
	snurra_beat_grid grid;
	grid.period = 24000;
	grid.rate = 48000;
	grid.confidence = 9;
	grid.key = 21;
	grid.key_fit = 0.9;
	snurra_cache_beats(slow, -1, grid);
	snurra_dj dj;
	dj.resize(1100, 800);
	dj.show();
	auto *panel = dj.findChild<snurra_input_panel *>();
	QVERIFY(panel && !panel->listening());
	auto *lock = panel->findChild<QToolButton *>(QStringLiteral("snurra-input-lock"));
	lock->click();   /* which listens as well */
	QVERIFY(panel->listening() && panel->leads_decks() && !panel->heard());
	int64_t at_us = 0;
	double seconds = 0;
	QTRY_VERIFY_WITH_TIMEOUT(panel->beat(at_us, seconds), 25000);
	QVERIFY(std::abs(60 / seconds - 124) < 0.3);
	/* RATE turns to it, nothing playing here; and back once a deck does. */
	QTest::ignoreMessage(QtInfoMsg, QRegularExpression(QStringLiteral("^rated now: file:")));
	dj.findChild<QToolButton *>(QStringLiteral("snurra-rating-toggle"))->click();
	QTest::qWait(1000);
#ifdef CONFIG_SNURRA_FOLLOWERS
	auto *rack = dj.findChild<snurra_follower_rack *>();
	snurra_follower *drums = rack->follower(QStringLiteral("drum"));
	QVERIFY(drums);
	drums->set_on(true);
	QTRY_VERIFY_WITH_TIMEOUT(drums->bar_now() >= 0, 5000);
	QVERIFY(drums->lead().source.startsWith(QLatin1String("snurra-live:")));
	QVERIFY(rack->waiting().isEmpty());
	drums->set_on(false);
#endif
	snurra_media media;
	media.path = slow;
	QVERIFY(dj.load(0, media));
	snurra_tile *tile = dj.findChild<snurra_tile *>();
	QVERIFY(tile);
	QTRY_VERIFY_WITH_TIMEOUT(tile->beats().valid(), 10000);
	QTest::ignoreMessage(QtInfoMsg, "rated now: what goes out");
	tile->set_playing(true);
	/* How far the deck's beat is from the input's now, in ms. */
	auto apart = [&]() -> double {
		if (!panel->beat(at_us, seconds)) return 1e9;
		const int64_t now = snurra_clock_us();
		double off = double(now - at_us) / 1e6 / seconds - tile->beat_phase(now);
		return (off - std::round(off)) * seconds * 1000;
	};
	/* At its tempo first: at 120 it passes by the beat too. */
	QTRY_VERIFY_WITH_TIMEOUT(std::abs(tile->beats().bpm() * double(tile->tempo()) - 124) < 0.3, 3000);
	QTRY_VERIFY_WITH_TIMEOUT(std::abs(apart()) < 4, 8000);
	QTest::qWait(500);
	double worst = 0;
	for (int n = 0; n < 60; ++n) {
		QTest::qWait(100);
		worst = std::max(worst, std::abs(apart()));
	}
	qInfo("the deck at %.2f BPM, at most %.1f ms from the input's beat", tile->beats().bpm() * double(tile->tempo()), worst);
	QVERIFY(std::abs(tile->beats().bpm() * double(tile->tempo()) - 124) < 0.3);
	QVERIFY2(worst < 6, qPrintable(QString::number(worst)));
	/* Let go of and set off, it stays off, until SYNC. */
	lock->click();
	tile->set_tempo(1);
	QTest::qWait(1200);
	QCOMPARE(tile->tempo(), 1.0f);
	tile->request_sync();
	QVERIFY(std::abs(tile->beats().bpm() * double(tile->tempo()) - 124) < 0.3);
	QTRY_VERIFY_WITH_TIMEOUT(std::abs(apart()) < 12, 6000);
	tile->request_key_sync();
	auto *listen = panel->findChild<QToolButton *>(QStringLiteral("snurra-input-listen"));
	listen->click();
	QVERIFY(!panel->listening() && !panel->beat(at_us, seconds));
}

void input_test::the_panel_opens_nothing_unasked_and_keeps_only_what_is_chosen() {
	QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
	kept.remove(QStringLiteral("input"));
	QTemporaryDir dir;
	std::shared_ptr<snurra_engine> engine = snurra_shared_engine();
	const int before = engine->generators();
	{
		snurra_input_panel panel([engine] { return engine; }, nullptr);
		panel.show();
		QVERIFY(!panel.listening());
		kept.beginGroup(QStringLiteral("input"));
		QVERIFY(kept.allKeys().isEmpty());
		kept.endGroup();
		/* None there: said, and nothing left on. */
		auto *listen = panel.findChild<QToolButton *>(QStringLiteral("snurra-input-listen"));
		auto *said = panel.findChild<QLabel *>(QStringLiteral("snurra-input-said"));
		listen->click();
		QVERIFY(!panel.listening() && !listen->isChecked());
		QVERIFY(said->text().contains(QStringLiteral("no input of that kind")));
		qputenv("SNURRA_INPUT", "file:" + wav_of(dir, QStringLiteral("tone.wav"), std::vector<float>(48000, 0.5f), 48000).toLocal8Bit());
		auto none = qScopeGuard([] { qputenv("SNURRA_INPUT", "none"); });
		listen->click();
		QVERIFY(panel.listening());
		QCOMPARE(engine->generators(), before);   /* listened to, not heard */
		panel.findChild<QToolButton *>(QStringLiteral("snurra-input-hear"))->click();
		QCOMPARE(engine->generators(), before + 1);
		QVERIFY(panel.heard());
		QTRY_VERIFY_WITH_TIMEOUT(engine->master_loudness().rms_db > -20, 4000);
		auto *talk = panel.findChild<snurra_knob *>(QStringLiteral("snurra-input-talkover-db"));
		talk->setValue(12);
		QCOMPARE(kept.value(QStringLiteral("input/talkover_db")).toInt(), 12);
		talk->setValue(talk->home());
		kept.sync();
		QVERIFY(!kept.contains(QStringLiteral("input/talkover_db")));
	}
	/* Gone, it leaves the mix. */
	QTRY_COMPARE_WITH_TIMEOUT(engine->generators(), before, 5000);
}

#ifdef CONFIG_SNURRA_KNOWN
/* Named by INPUT, and SHOW chooses it in the browser: in its folder, out
 * from under a search that hid it. */
void input_test::the_tune_heard_is_shown_in_the_browser() {
	QTemporaryDir dir;
	QVERIFY(QDir(dir.path()).mkpath(QStringLiteral("deep/er")));
	const std::vector<float> heard = song(14, 40, 44100);
	const QString wanted = wav_of(dir, QStringLiteral("deep/er/wanted.wav"), heard, 44100);
	wav_of(dir, QStringLiteral("deep/other.wav"), song(15, 40, 44100), 44100);
	wav_of(dir, QStringLiteral("another.wav"), song(16, 40, 44100), 44100);
	QVERIFY(snurra_known_tunes::shared().learn(wanted));
	QTemporaryDir room;
	qputenv("SNURRA_INPUT", "file:" + wav_of(room, QStringLiteral("room.wav"), heard, 44100).toLocal8Bit());
	auto none = qScopeGuard([] { qputenv("SNURRA_INPUT", "none"); });
	snurra_dj dj;
	dj.set_browser_folder(dir.path());
	dj.set_browser_visible(true);
	dj.resize(1200, 900);
	dj.show();
	auto *panel = dj.findChild<snurra_input_panel *>();
	auto *browser = dj.findChild<snurra_library *>();
	auto *show = dj.findChild<QToolButton *>(QStringLiteral("snurra-input-show"));
	QVERIFY(panel && browser && show);
	const QString list = snurra_library::crate_file(snurra_library::heard_crate(QDateTime::currentDateTime()));
	QVERIFY2(!QFileInfo::exists(list), qPrintable(list));   /* the tests' own room, and none has listened in it */
	auto gone = qScopeGuard([&list] { QFile::remove(list); });
	QSignalSpy kept(panel, &snurra_input_panel::tune_heard);
	const QDateTime began = QDateTime::currentDateTime();
	browser->set_view(snurra_library::folder_view);
	QTRY_VERIFY_WITH_TIMEOUT(!browser->loading(), 20000);
	QVERIFY(!browser->show_tune(QStringLiteral("/nowhere.wav")));
	browser->set_search(QStringLiteral("another"));
	QVERIFY(show->isHidden());
	/* A phone behind stays awake for the room it listens to, nothing
	 * playing (app_state.h): it rates it. */
	QVERIFY(!dj.at_work());
	panel->set_listening(true);
	QVERIFY(panel->listening());
	QVERIFY(dj.at_work());
	QTRY_VERIFY_WITH_TIMEOUT(!show->isHidden(), 60000);
	/* How many it knows is said, so an input naming nothing on a first start is not taken for broken. */
	bool told = false;
	for (QLabel *one : panel->findChildren<QLabel *>()) told |= one->toolTip().contains(QStringLiteral("of your tunes by ear"));
	QVERIFY(told);
	show->click();
	QTRY_COMPARE_WITH_TIMEOUT(browser->current(), wanted, 5000);
	browser->set_view(snurra_library::list_view);
	QVERIFY(browser->show_tune(wanted));
	QCOMPARE(browser->current(), wanted);
	/* And it is in the night's list, once, with when it came. */
	QTRY_COMPARE_WITH_TIMEOUT(snurra_playlist(list, 10), QStringList{ wanted }, 20000);
	const QDateTime at = snurra_library::started_times(snurra_library::heard_crate(began)).value(wanted);
	QVERIFY2(at.isValid() && at >= began.addSecs(-1) && at.secsTo(QDateTime::currentDateTime()) >= 9, qPrintable(at.toString(Qt::ISODate)));
	QTest::qWait(1500);
	QCOMPARE(kept.size(), 1);
	/* What a deck here plays is none: the history has it. */
	snurra_media media;
	media.path = wanted;
	QVERIFY(dj.load(0, media));
	dj.findChild<snurra_tile *>()->set_playing(true);
	QVERIFY(QFile::remove(list));
	emit panel->tune_heard(wanted, began);
	QVERIFY(!QFileInfo::exists(list));
	dj.findChild<snurra_tile *>()->set_playing(false);
	emit panel->tune_heard(wanted, began);
	QCOMPARE(snurra_playlist(list, 10), QStringList{ wanted });
	panel->set_listening(false);
	QVERIFY(show->isHidden());
	QVERIFY(!dj.at_work());
}
#endif
#endif

void input_test::a_tune_heard_ahead_is_its_last_phrase() {
	auto owned = std::make_unique<told_capture>(48000);
	told_capture *device = owned.get();
	std::shared_ptr<snurra_live_input> input = snurra_live_input::run(std::move(owned));
	const std::vector<float> mono = tune(120, 24, 48000);
	const int64_t origin = snurra_clock_us() - 24000000;
	give(device, mono, 0, mono.size(), origin);
	snurra_live_input::lead_t lead;
	QTRY_VERIFY_WITH_TIMEOUT(input->lead(lead), 20000);
	QVERIFY(std::abs(lead.grid.bpm() - 120) < 0.2);
	/* Eight beats on from now: the tune's own, four bars round. */
	std::unique_ptr<snurra_source> ahead = snurra_open_source(lead.source, 48000, 0);
	QVERIFY(ahead && !ahead->stand_in());
	for (const int beats : { -6, 1, 8, 14 }) {
		const int64_t beat = std::llround(double(lead.frame) / lead.grid.period) + beats;
		ahead->seek(std::llround(double(beat) * lead.grid.period));
		std::vector<float> got(2 * 24000);
		QCOMPARE(ahead->read(got.data(), 24000), 24000);
		/* Where that is in the tune, by the clock: `frame` at at_us. */
		double seconds = double(lead.at_us - origin) / 1e6 + (double(beat) * lead.grid.period - double(lead.frame)) / 48000 / lead.tempo;
		if (beats > 0)
			while (seconds + 0.5 > 24) seconds -= 8;   /* not come: the phrase before */
		/* Within 5 ms: a tempo told 0.03 % off is 3 ms in sixteen beats,
		 * half a turn of the chord's upper notes. */
		double alike = 0;
		for (int lag = -240; lag <= 240; lag += 4) {
			double both = 0, one = 0, other = 0;
			for (size_t i = 0; i < 24000; ++i) {
				const float is = mono[size_t(std::llround(seconds * 48000) + int64_t(i) + lag + int64_t(mono.size())) % mono.size()];
				both += double(is) * got[2 * i];
				one += double(is) * is;
				other += double(got[2 * i]) * got[2 * i];
			}
			alike = std::max(alike, both / std::sqrt(std::max(1e-9, one * other)));
		}
		qInfo("%+d beats: alike %.2f", beats, alike);
		QVERIFY2(alike > 0.8, qPrintable(QString::number(alike)));
	}
	/* Gone with its input. */
	ahead.reset();
	input.reset();
	QVERIFY(snurra_open_source(lead.source, 48000, 0)->stand_in());
}

#ifdef CONFIG_SNURRA_FOLLOWERS
void input_test::the_drums_follow_it() {
	QTemporaryDir dir;
	/* Sixteen bars, so it goes round on the beat. */
	std::shared_ptr<snurra_live_input> input = snurra_live_input::open(QStringLiteral("file:") + wav_of(dir, QStringLiteral("tune.wav"), tune(120, 32, 48000), 48000));
	QVERIFY(input);
	snurra_drum_follower drums(1);
	drums.set_on(true);
	double energy = 0;
	std::array<double, 16> steps{};
	std::vector<float> block(2 * 480);
	const int64_t began = snurra_clock_us();
	int64_t rendered = began;
	while (snurra_clock_us() - began < 22000000) {
		QTest::qWait(10);
		snurra_live_input::lead_t live;
		snurra_follower::lead_t lead;
		if (input->lead(live)) {
			lead.source = live.source;
			lead.grid = live.grid;
			lead.at_us = live.at_us;
			lead.frame = live.frame;
			lead.rate = live.grid.rate;
			lead.tempo = live.tempo;
			lead.playing = true;
		}
		drums.follow(lead);
		for (; rendered < snurra_clock_us(); rendered += 10000) {
			std::fill(block.begin(), block.end(), 0.0f);
			drums.render_add(block.data(), 480, 48000, rendered);
			double sum = 0;
			for (float v : block) sum += double(v) * v;
			energy += sum;
			const snurra_live_input::heard_t heard = input->heard();
			if (!heard.beat) continue;
			double into = double(rendered - heard.at_us) / 1e6 / heard.seconds;
			steps[size_t((into - std::floor(into)) * 16)] += sum;
		}
	}
	const double loudest = *std::max_element(steps.begin(), steps.end());
	qInfo("the drums' energy %.2f; into the beat, in sixteenths of it: %.2f %.2f %.2f %.2f .. %.2f", energy, steps[0] / loudest, steps[1] / loudest, steps[2] / loudest,
	      steps[3] / loudest, steps[15] / loudest);
	QVERIFY(energy > 1);
	/* Struck on the beat, not just before it. */
	QVERIFY(steps[0] + steps[1] > 4 * (steps[14] + steps[15]));
}
#endif

/*
 * All this computer plays, a deck of snurra's own at 120 among it, louder
 * than the other player's 133: the deck's sound is found, 331 frames from
 * where the output says, at the level the system's mixer gives it, and
 * taken out, so the beat is the other's. And where it is not in it,
 * nothing is.
 */
void input_test::snurras_own_sound_is_taken_out_of_it() {
	for (const double level : { 0.6, 0.0 }) {
		auto owned = std::make_unique<told_capture>(48000);
		told_capture *device = owned.get();
		std::shared_ptr<snurra_live_input> input = snurra_live_input::run(std::move(owned));
		auto own = std::make_shared<snurra_own_sound>();
		input->take_out(own);
		const std::vector<float> deck = tune(120, 30, 48000), other = tune(133, 30, 48000, 0, 4);
		const int64_t origin = snurra_clock_us();
		std::vector<float> sent(2 * 480), come(2 * 480);
		float wrongly = 0;
		for (size_t at = 0; at + 480 <= deck.size(); at += 480) {
			if (level == 0) wrongly = std::max(wrongly, input->own_found());
			for (size_t i = 0; i < 480; ++i) {
				/* Sent 4000 frames before it is heard, as a card's buffer. */
				const size_t s = at + 4000 + i;
				sent[2 * i] = s < deck.size() ? deck[s] : 0;
				sent[2 * i + 1] = 0.8f * sent[2 * i];
				const float is = at + i + 331 < deck.size() ? deck[at + i + 331] : 0;
				come[2 * i] = 0.4f * other[at + i] + float(level) * is;
				come[2 * i + 1] = 0.4f * other[at + i] + float(level) * 0.8f * is;
			}
			const int64_t now = origin + int64_t(at) * 1000000 / 48000;
			own->put(sent.data(), 480, 48000, now + int64_t(4000) * 1000000 / 48000);
			device->give(come.data(), 480, now);
			const int64_t wait = now - snurra_clock_us();
			if (wait > 1000) QTest::qWait(int(wait / 1000));
		}
		qInfo("own sound at %.2f: found at %.4f, the beat %.2f", level, double(input->own_found()), input->heard().bpm());
		QVERIFY(std::abs(double(input->own_found()) - level) < 0.01);
		QCOMPARE(wrongly, 0.0f);
		QVERIFY(input->heard().beat);
		QVERIFY(std::abs(input->heard().bpm() - 133) < 0.3 || std::abs(input->heard().bpm() - 66.5) < 0.15);
	}
}

void input_test::alsas_capture_gives_what_was_played_and_when() {
#if SNURRA_ALSA
	/* The loopback card's last pair, which nothing else here uses. */
	snd_pcm_t *player = nullptr;
	if (snd_pcm_open(&player, "hw:Loopback,0,7", SND_PCM_STREAM_PLAYBACK, 0) < 0) QSKIP("no loopback card here");
	auto closed = qScopeGuard([&player] { snd_pcm_close(player); });
	QCOMPARE(snd_pcm_set_params(player, SND_PCM_FORMAT_S16, SND_PCM_ACCESS_RW_INTERLEAVED, 2, 48000, 0, 100000), 0);
	QString why;
	std::shared_ptr<snurra_live_input> input = snurra_live_input::open(QStringLiteral("alsa:plughw:CARD=Loopback,DEV=1,SUBDEV=7"), &why);
	QVERIFY2(input, qPrintable(why));
	std::vector<int16_t> block(2 * 4800);
	for (int n = 0; n < 20; ++n) {
		for (int i = 0; i < 4800; ++i) block[size_t(2 * i)] = block[size_t(2 * i + 1)] = int16_t(8000 * std::sin(2 * M_PI * 440 * (n * 4800 + i) / 48000.0));
		if (snd_pcm_writei(player, block.data(), 4800) < 0) snd_pcm_prepare(player);
	}
	const snurra_loudness loud = input->loudness();
	QVERIFY2(std::abs(loud.rms_db - 20 * std::log10(8000 / 32768.0 / std::sqrt(2))) < 0.5, qPrintable(QString::number(double(loud.rms_db))));
	double now = 0;
	QVERIFY(input->frame_at(snurra_clock_us(), now));
	qInfo("%s: rms %.1f dB, the newest frame %.1f ms old", qUtf8Printable(input->name()), double(loud.rms_db), (now - double(input->newest())) / 48);
	QVERIFY(std::abs(now - double(input->newest())) < 48 * 60);
	bool listed = false;
	for (const snurra_capture_device &one : snurra_capture_devices()) listed |= one.spec == QLatin1String("alsa:plughw:CARD=Loopback,DEV=1");
	QVERIFY(listed);
#else
	QSKIP("no ALSA");
#endif
}

/*
 * Two players sharing a card by a dmix of the test's own, on a loopback
 * pair nothing else uses: both are heard, at their levels and when they
 * sound; and one gone, the card is free for the next at once.
 */
void input_test::what_the_computer_plays_is_heard_and_nothing_kept_from_it() {
#if SNURRA_ALSA
	if (snd_card_get_index("Loopback") < 0) QSKIP("no loopback card here");
	const QByteArray card = QByteArray::number(snd_card_get_index("Loopback"));
	snd_config_t *config = nullptr;
	snd_input_t *text = nullptr;
	QVERIFY(snd_config_top(&config) == 0);
	const QByteArray mixer = "</usr/share/alsa/alsa.conf>\npcm.both { type plug slave.pcm { type dmix ipc_key " + QByteArray::number(int(getpid()) % 30000 + 70000)
	                         + " slave { pcm \"hw:" + card + ",0,6\" format S32_LE rate 48000 period_size 1024 buffer_size 8192 } bindings { 0 0 1 1 } } }\n";
	QVERIFY(snd_input_buffer_open(&text, mixer.constData(), mixer.size()) >= 0);
	QVERIFY(snd_config_load(config, text) >= 0);
	snd_input_close(text);
	auto unload = qScopeGuard([&config] { snd_config_delete(config); });
	snd_pcm_t *players[2] = {};
	auto play = [&](int which, double hz, double level, int tenths, int64_t from) {
		std::vector<int16_t> block(2 * 4800);
		for (int n = 0; n < tenths; ++n) {
			for (int i = 0; i < 4800; ++i) block[size_t(2 * i)] = block[size_t(2 * i + 1)] = int16_t(32768 * level * std::sin(2 * M_PI * hz * double(from + n * 4800 + i) / 48000.0));
			if (snd_pcm_writei(players[which], block.data(), 4800) < 0) snd_pcm_prepare(players[which]);
		}
	};
	for (snd_pcm_t *&one : players) {
		const int error = snd_pcm_open_lconf(&one, "both", SND_PCM_STREAM_PLAYBACK, 0, config);
		QVERIFY2(error >= 0, snd_strerror(error));
		QCOMPARE(snd_pcm_set_params(one, SND_PCM_FORMAT_S16, SND_PCM_ACCESS_RW_INTERLEAVED, 2, 48000, 0, 150000), 0);
	}
	std::thread first([&] { play(0, 440, 0.25, 30, 0); }), second([&] { play(1, 1000, 0.125, 30, 0); });
	QTest::qWait(300);
	QString why;
	std::shared_ptr<snurra_live_input> input = snurra_live_input::open(QStringLiteral("system:") + QString::fromLatin1(card) + QStringLiteral(",0,6"), &why);
	QVERIFY2(input, qPrintable(why));
	QTest::qWait(1600);
	/* The last half second, taken apart. */
	const int64_t to = input->newest(), from = to - 24000;
	auto much = [&](double hz) {
		double s = 0, c = 0;
		for (int64_t i = from; i < to; ++i) {
			s += input->sample(i, 0) * std::sin(2 * M_PI * hz * double(i) / 48000);
			c += input->sample(i, 0) * std::cos(2 * M_PI * hz * double(i) / 48000);
		}
		return 2 * std::hypot(s, c) / 24000;
	};
	const double a = much(440), b = much(1000), none = much(700);
	double now = 0;
	QVERIFY(input->frame_at(snurra_clock_us(), now));
	qInfo("440 Hz %.4f, 1 kHz %.4f, 700 Hz %.5f; read %.1f ms before it sounds", a, b, none, (double(to) - now) / 48);
	first.join();
	second.join();
	QVERIFY(std::abs(a - 0.25) < 0.003 && std::abs(b - 0.125) < 0.003 && none < 0.001);
	QVERIFY(std::abs(double(to) - now) < 48 * 30);
	/* Both gone while it listens, and the card taken by one that shares
	 * with nobody, twenty times over: never refused. */
	for (snd_pcm_t *one : players) snd_pcm_close(one);
	int refused = 0;
	for (int n = 0; n < 20; ++n) {
		const QByteArray alone = "hw:" + card + ",0,6";
		snd_pcm_t *next = nullptr;
		if (snd_pcm_open(&next, alone.constData(), SND_PCM_STREAM_PLAYBACK, SND_PCM_NONBLOCK) < 0) {
			++refused;
			continue;
		}
		if (snd_pcm_set_params(next, SND_PCM_FORMAT_S16, SND_PCM_ACCESS_RW_INTERLEAVED, 2, 48000, 0, 100000) < 0) ++refused;
		std::vector<int16_t> block(2 * 2400, 1000);
		snd_pcm_writei(next, block.data(), 2400);
		snd_pcm_start(next);
		QTest::qWait(30);
		/* And set up anew, without letting go of it. */
		snd_pcm_drop(next);
		if (snd_pcm_set_params(next, SND_PCM_FORMAT_S16, SND_PCM_ACCESS_RW_INTERLEAVED, 2, 48000, 0, 60000) < 0) ++refused;
		snd_pcm_close(next);
	}
	QCOMPARE(refused, 0);
	/* Silence, and time going on, with nothing playing. */
	QTest::qWait(1500);
	QVERIFY(input->loudness().rms_db < -100);
	QVERIFY(input->newest() > to + 48000);
#else
	QSKIP("no ALSA");
#endif
}

/*
 * The whole way: snurra's engine playing a tune of 120 and another player
 * one of 133 on one card, shared by a dmix on the loopback; the input
 * reads the card's buffer, finds what the engine sent in it as it was sent
 * and takes it out, and hears the other's beat where the other has it.
 */
void input_test::another_players_beat_is_heard_past_snurras_own() {
#if SNURRA_ALSA
	if (snd_card_get_index("Loopback") < 0) QSKIP("no loopback card here");
	const QByteArray card = QByteArray::number(snd_card_get_index("Loopback"));
	QTemporaryDir dir;
	QFile config(dir.filePath(QStringLiteral("asound.conf")));
	QVERIFY(config.open(QIODevice::WriteOnly));
	config.write("</usr/share/alsa/alsa.conf>\npcm.!default { type null }\npcm.room { type plug slave.pcm { type dmix ipc_key " + QByteArray::number(int(getpid()) % 30000 + 110000)
	             + " slave { pcm \"hw:" + card + ",0,5\" format S32_LE rate 48000 period_size 1024 buffer_size 8192 } bindings { 0 0 1 1 } } }\n");
	config.close();
	const QByteArray was = qgetenv("ALSA_CONFIG_PATH");
	qputenv("ALSA_CONFIG_PATH", config.fileName().toLocal8Bit());
	auto back = qScopeGuard([&was] {
		qputenv("ALSA_CONFIG_PATH", was);
		snd_config_update_free_global();
	});
	snd_config_update_free_global();
	class plays : public snurra_generator {
	public:
		explicit plays(std::vector<float> mono) : m_mono(std::move(mono)) {}
		void render_add(float *out, int frames, int, int64_t) override {
			for (int i = 0; i < frames; ++i, ++m_at)
				for (int c = 0; c < 2; ++c) out[2 * i + c] += 0.7f * m_mono[m_at % m_mono.size()];
		}

	private:
		std::vector<float> m_mono;
		size_t m_at = 0;
	};
	auto engine = std::make_shared<snurra_engine>(QStringLiteral("alsa:room"), nullptr);
	QCOMPARE(engine->output_name(), QStringLiteral("alsa:room"));
	engine->add_generator(std::make_unique<plays>(tune(120, 32, 48000)));
	std::atomic<bool> stop{ false };
	std::thread other([&stop] {
		snd_pcm_t *player = nullptr;
		if (snd_pcm_open(&player, "room", SND_PCM_STREAM_PLAYBACK, 0) < 0) return;
		snd_pcm_set_params(player, SND_PCM_FORMAT_FLOAT, SND_PCM_ACCESS_RW_INTERLEAVED, 2, 48000, 0, 150000);
		const std::vector<float> mono = tune(133, 60.0 / 133 * 64, 48000, 0.01, 4);
		std::vector<float> block(2 * 4800);
		for (size_t at = 0; !stop; at += 4800) {
			for (size_t i = 0; i < 4800; ++i) block[2 * i] = block[2 * i + 1] = 0.3f * mono[(at + i) % mono.size()];
			if (snd_pcm_writei(player, block.data(), 4800) < 0) snd_pcm_prepare(player);
		}
		snd_pcm_close(player);
	});
	auto joined = qScopeGuard([&] {
		stop = true;
		other.join();
	});
	QString why;
	std::shared_ptr<snurra_live_input> input = snurra_live_input::open(QStringLiteral("system:") + QString::fromLatin1(card) + QStringLiteral(",0,5"), &why);
	QVERIFY2(input, qPrintable(why));
	input->take_out(std::shared_ptr<snurra_own_sound>(engine, &engine->own_sound()));
	QTRY_VERIFY_WITH_TIMEOUT(input->own_found() > 0, 10000);
	/* Its own 120 is never what it says from then on. */
	for (int n = 0; n < 140; ++n) {
		QTest::qWait(100);
		QVERIFY2(!input->heard().beat || std::abs(input->heard().bpm() - 120) > 2, qPrintable(QString::number(input->heard().bpm())));
	}
	qInfo("snurra's own at %.4f; the beat %.2f", double(input->own_found()), input->heard().bpm());
	QVERIFY(std::abs(input->own_found() - 1) < 0.05f);
	QVERIFY(input->heard().beat);
	QVERIFY(std::abs(input->heard().bpm() - 133) < 0.4 || std::abs(input->heard().bpm() - 66.5) < 0.2);
#else
	QSKIP("no ALSA");
#endif
}

int run_input_tests(int argc, char **argv) {
	input_test tests;
	return QTest::qExec(&tests, argc, argv);
}

#include "input_test.moc"
