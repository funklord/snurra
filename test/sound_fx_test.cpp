/*
 * The sound effects played by hand (sound_fx.h): each kind sounds, at the
 * pitch its settings say; a held one stops at its release, one played
 * through plays to its end, a latched one turns off at its second press;
 * the echo comes back a beat's fraction later.
 */
#include <QtTest>

#include <cmath>
#include <vector>

#include "snurra/sound_fx.h"
#include "snurra/sound_fx_panel.h"
#include "snurra/controls.h"
#include "snurra/engine.h"

#include <QComboBox>
#include <QPushButton>
#include <QSettings>

namespace {
constexpr int RATE = 48000;

/* `seconds` of what it adds to silence, its first frame heard at
 * `from_us` on the shared clock (0: no time told). */
std::vector<float> played(snurra_sound_fx &fx, double seconds, int64_t from_us = 0) {
	std::vector<float> out(size_t(2 * seconds * RATE), 0.0f);
	const int block = 256;
	for (size_t at = 0; at < out.size() / 2; at += block) {
		const int frames = int(std::min<size_t>(block, out.size() / 2 - at));
		fx.render_add(out.data() + 2 * at, frames, RATE, from_us ? from_us + int64_t(at) * 1000000 / RATE : 0);
	}
	return out;
}

double rms(const std::vector<float> &stereo, double from = 0, double to = 1e9) {
	const size_t a = size_t(from * RATE), b = std::min(stereo.size() / 2, size_t(to * RATE));
	if (b <= a) return 0;
	double sum = 0;
	for (size_t i = a; i < b; ++i) sum += double(stereo[2 * i]) * stereo[2 * i];
	return std::sqrt(sum / double(b - a));
}

/* The left side's pitch over a stretch, by its rising zero crossings. */
double pitch(const std::vector<float> &stereo, double from, double to) {
	int crossings = 0;
	for (size_t i = size_t(from * RATE) + 1; i < size_t(to * RATE); ++i)
		if (stereo[2 * (i - 1)] < 0 && stereo[2 * i] >= 0) ++crossings;
	return crossings / (to - from);
}

snurra_sound_fx *dry() {
	auto *fx = new snurra_sound_fx;
	fx->set_echo(0.75f, 0, 0);
	fx->set_level(1);
	return fx;
}
} // namespace

class sound_fx_test : public QObject {
	Q_OBJECT
private slots:
	void every_kind_sounds_and_stays_in_range();
	void the_siren_sings_at_its_pitch_and_moves_by_its_depth();
	void the_usual_siren_and_horn_are_the_ones_heard_in_dub();
	void held_stops_at_release_once_plays_through_latched_turns_off();
	void the_echo_comes_back_after_its_beats();
	void every_kit_names_sounds_with_their_settings();
	void presses_wait_for_their_beat_when_quantized();
	void sixteen_sound_at_once_and_a_press_beyond_ends_the_oldest();
	void the_panel_plays_its_pads_and_keeps_only_what_is_changed();
};

void sound_fx_test::every_kind_sounds_and_stays_in_range() {
	for (int k = 0; k < SNURRA_SOUND_KINDS; ++k) {
		std::unique_ptr<snurra_sound_fx> fx(dry());
		fx->set_beat(0, 0.25);   /* a riser of 8 beats in 2 s */
		const snurra_sound sound = snurra_sound_usual(snurra_sound_kind(k));
		fx->press(0, sound);
		const std::vector<float> out = played(*fx, 2.5);
		float peak = 0;
		for (float s : out) {
			QVERIFY2(std::isfinite(s), qPrintable(snurra_sound_name(sound.kind)));
			peak = std::max(peak, std::abs(s));
		}
		const double loud = rms(out);
		qInfo("%s: rms %.3f, peak %.3f", qPrintable(snurra_sound_name(sound.kind)), loud, double(peak));
		QVERIFY2(loud > 0.02, qPrintable(snurra_sound_name(sound.kind)));
		QVERIFY2(peak < 1.0f, qPrintable(snurra_sound_name(sound.kind)));
		QVERIFY(!snurra_sound_name(sound.kind).isEmpty());
		for (int p = 0; p < snurra_sound_param_count(sound.kind); ++p) QVERIFY(!snurra_sound_param_name(sound.kind, p).isEmpty());
	}
}

void sound_fx_test::the_siren_sings_at_its_pitch_and_moves_by_its_depth() {
	/* No depth: one tone, at its pitch, 150 Hz to 2.5 kHz evenly. */
	snurra_sound siren = snurra_sound_usual(SNURRA_SOUND_SIREN);
	siren.param = { 0.5f, 0.5f, 0.0f, 0.0f, 0.0f, 0.0f };
	std::unique_ptr<snurra_sound_fx> fx(dry());
	fx->press(0, siren);
	const std::vector<float> flat = played(*fx, 1);
	const double hz = 150 * std::sqrt(2500.0 / 150);
	qInfo("flat siren: %.1f Hz, asked %.1f", pitch(flat, 0.1, 1), hz);
	QVERIFY(std::abs(pitch(flat, 0.1, 1) - hz) < 4);

	/* Two tones an octave apart, a second each way: the low, then the
	 * high. Square wave, rate 0.5 Hz, depth half (an octave). */
	siren.param = { 0.3f, 0.0f, 0.5f, 1.0f, 0.0f, 0.0f };
	siren.param[1] = float(std::log(0.5 / 0.25) / std::log(16 / 0.25));
	fx.reset(dry());
	fx->press(0, siren);
	const std::vector<float> two = played(*fx, 2);
	const double low = pitch(two, 0.1, 0.9), high = pitch(two, 1.1, 1.9);
	qInfo("two tones: %.1f and %.1f Hz", low, high);
	QVERIFY(std::abs(high / low - 2) < 0.03);
}

/* As measured from the device the holder showed (project.md #sound-fx):
 * the siren falls from about 1.41 to 1 kHz, 1.9 times a second, its tone
 * near square -- odd harmonics, the second far under the third. The horn
 * sounds as long as it is held, buzzing well above its note. */
void sound_fx_test::the_usual_siren_and_horn_are_the_ones_heard_in_dub() {
	std::unique_ptr<snurra_sound_fx> fx(dry());
	fx->press(0, snurra_sound_usual(SNURRA_SOUND_SIREN));
	const std::vector<float> out = played(*fx, 2.2);
	double highest = 0, lowest = 1e9;
	std::vector<double> track;
	for (double t = 0.2; t + 0.05 < 2.2; t += 0.02) {
		const double hz = pitch(out, t, t + 0.05);
		track.push_back(hz);
		highest = std::max(highest, hz);
		lowest = std::min(lowest, hz);
	}
	qInfo("siren: %.0f to %.0f Hz", lowest, highest);
	QVERIFY(highest > 1300 && highest < 1500);
	QVERIFY(lowest > 950 && lowest < 1080);
	/* Falling: up through its middle 3 or 4 times in 2 s, at 1.9 a second,
	 * each time fast; down only slowly. */
	int cycles = 0;
	double fastest_up = 0, fastest_down = 0;
	const double middle = (highest + lowest) / 2;
	for (size_t i = 1; i < track.size(); ++i) {
		const double moved = track[i] - track[i - 1];
		fastest_up = std::max(fastest_up, moved);
		fastest_down = std::max(fastest_down, -moved);
		cycles += track[i - 1] < middle && track[i] >= middle;
	}
	qInfo("siren: %d cycles, up by %.0f Hz at most in a step, down by %.0f", cycles, fastest_up, fastest_down);
	QVERIFY(cycles >= 3 && cycles <= 5);
	QVERIFY(fastest_up > 2 * fastest_down);
	/* Odd harmonics: the third well over the second, and near a square's. */
	auto power_at = [](const std::vector<float> &in, double hz, double from, double to) {
		double re = 0, im = 0;
		for (size_t i = size_t(from * RATE); i < size_t(to * RATE); ++i) {
			re += in[2 * i] * std::cos(2 * M_PI * hz * double(i) / RATE);
			im += in[2 * i] * std::sin(2 * M_PI * hz * double(i) / RATE);
		}
		return re * re + im * im;
	};
	snurra_sound steady = snurra_sound_usual(SNURRA_SOUND_SIREN);
	steady.param[2] = 0;   /* no sweep, to measure its tone */
	steady.param[1] = 0;
	fx.reset(dry());
	fx->press(0, steady);
	const std::vector<float> tone = played(*fx, 0.6);
	const double f0 = 150 * std::pow(2500.0 / 150, double(steady.param[0]));
	auto near = [&](double hz) {
		double most = 0;
		for (double off = -3; off <= 3; off += 0.5) most = std::max(most, power_at(tone, hz + off, 0.1, 0.6));
		return most;
	};
	const double h1 = near(f0), h2 = near(2 * f0), h3 = near(3 * f0);
	qInfo("siren tone at %.0f Hz: the third %.1f dB under the first, the second %.1f", f0, 10 * std::log10(h1 / h3), 10 * std::log10(h1 / std::max(1e-12, h2)));
	QVERIFY(10 * std::log10(h1 / h3) < 14);
	QVERIFY(h3 > 30 * h2);

	/* The horn: held 2 s, sounding all through; buzzing above 1 kHz. */
	fx.reset(dry());
	fx->press(1, snurra_sound_usual(SNURRA_SOUND_AIRHORN));
	const std::vector<float> horn = played(*fx, 2.0);
	QVERIFY(rms(horn, 1.6, 2.0) > 0.1);
	QVERIFY(fx->sounding(1));
	fx->release(1);
	QCOMPARE(rms(played(*fx, 0.5), 0.15), 0.0);
}

void sound_fx_test::held_stops_at_release_once_plays_through_latched_turns_off() {
	/* Held: silent within 0.1 s of its release. */
	std::unique_ptr<snurra_sound_fx> fx(dry());
	fx->press(1, snurra_sound_usual(SNURRA_SOUND_SIREN));
	played(*fx, 0.5);
	QVERIFY(fx->sounding(1));
	fx->release(1);
	const std::vector<float> after = played(*fx, 0.5);
	QVERIFY(rms(after, 0, 0.02) > 0.01);
	QCOMPARE(rms(after, 0.1), 0.0);
	QVERIFY(!fx->sounding(1));

	/* Played through: a release does nothing, and it ends by itself. */
	snurra_sound horn = snurra_sound_usual(SNURRA_SOUND_AIRHORN);
	horn.trigger = snurra_sound::ONCE;
	horn.param[1] = 0.5f;   /* four blasts */
	fx.reset(dry());
	fx->press(2, horn);
	played(*fx, 0.1);
	fx->release(2);
	const std::vector<float> through = played(*fx, 3);
	QVERIFY(rms(through, 0.4, 0.8) > 0.02);
	QVERIFY(!fx->sounding(2));
	QCOMPARE(rms(through, 2.5), 0.0);

	/* Latched: on at a press, on still when let go, off at the next. */
	snurra_sound latched = snurra_sound_usual(SNURRA_SOUND_HOOVER);
	latched.trigger = snurra_sound::LATCH;
	fx.reset(dry());
	fx->press(0, latched);
	fx->release(0);
	QVERIFY(rms(played(*fx, 1), 0.5) > 0.02);
	QVERIFY(fx->sounding(0));
	fx->press(0, latched);
	QCOMPARE(rms(played(*fx, 0.5), 0.1), 0.0);
	QVERIFY(!fx->sounding(0));
}

void sound_fx_test::the_echo_comes_back_after_its_beats() {
	/* A shot, short, at 120 BPM with an echo of half a beat: it is heard
	 * again 0.25 s later, whole at a full mix, as a dub delay's first
	 * repeat is, and again after that, fainter and darker. */
	snurra_sound_fx fx;
	fx.set_level(1);
	fx.set_beat(0, 0.5);
	fx.set_echo(0.5f, 0.5f, 1.0f);
	snurra_sound shot = snurra_sound_usual(SNURRA_SOUND_GUNSHOT);
	shot.param = { 0.0f, 0.5f, 0.0f, 0.5f };   /* 0.25 s, no thump */
	fx.press(0, shot);
	const std::vector<float> out = played(fx, 1.2);
	const double first = rms(out, 0, 0.05), second = rms(out, 0.25, 0.30), third = rms(out, 0.50, 0.55);
	const double between = rms(out, 0.15, 0.24);
	qInfo("shot %.4f, echoes %.4f and %.4f, between %.4f", first, second, third, between);
	QVERIFY(second > first * 0.5 && second < first * 1.01);
	QVERIFY(third > second * 0.1 && third < second);
	QVERIFY(between < second * 0.5);
}

void sound_fx_test::every_kit_names_sounds_with_their_settings() {
	for (int k = 0; k < SNURRA_SOUND_KITS; ++k) {
		const snurra_sound_kit kit = snurra_sound_kit_usual(k);
		QVERIFY(!kit.name.isEmpty());
		for (const snurra_sound &pad : kit.pads) {
			QVERIFY(pad.kind >= 0 && pad.kind < SNURRA_SOUND_KINDS);
			for (float p : pad.param) QVERIFY(p >= 0 && p <= 1);
		}
	}
	QCOMPARE(snurra_sound_kit_usual(0).pads[0].kind, SNURRA_SOUND_SIREN);
}

void sound_fx_test::presses_wait_for_their_beat_when_quantized() {
	/* Beats every 0.5 s, one at 1 s; heard from 1.1 s. */
	const int64_t beat_us = 1000000, from_us = 1100000;
	const snurra_sound shot = snurra_sound_usual(SNURRA_SOUND_GUNSHOT);

	/* Off, the default: at once. */
	std::unique_ptr<snurra_sound_fx> fx(dry());
	fx->set_beat(beat_us, 0.5);
	QCOMPARE(fx->quantize(), 0.0f);
	fx->press(0, shot);
	QVERIFY(rms(played(*fx, 0.1, from_us), 0, 0.02) > 0.02);

	/* To the beat: silent until 1.5 s, 0.4 s in, then the shot. */
	fx.reset(dry());
	fx->set_beat(beat_us, 0.5);
	fx->set_quantize(1);
	fx->press(0, shot);
	std::vector<float> out = played(*fx, 0.6, from_us);
	QVERIFY(fx->sounding(0));
	QCOMPARE(rms(out, 0, 0.399), 0.0);
	QVERIFY(rms(out, 0.4, 0.45) > 0.02);

	/* To the bar, four beats: from 1.1 s, the next is at 3 s. */
	fx.reset(dry());
	fx->set_beat(beat_us, 0.5);
	fx->set_quantize(4);
	fx->press(0, shot);
	out = played(*fx, 2.0, from_us);
	QCOMPARE(rms(out, 0, 1.899), 0.0);
	QVERIFY(rms(out, 1.9, 1.95) > 0.02);

	/* A moment late, 10 ms after its beat: at once. */
	fx.reset(dry());
	fx->set_beat(beat_us, 0.5);
	fx->set_quantize(1);
	fx->press(0, shot);
	QVERIFY(rms(played(*fx, 0.1, 1510000), 0, 0.02) > 0.02);

	/* Held and let go before its beat: it plays a beat from there. */
	fx.reset(dry());
	fx->set_beat(beat_us, 0.5);
	fx->set_quantize(1);
	fx->press(1, snurra_sound_usual(SNURRA_SOUND_SIREN));
	fx->release(1);
	out = played(*fx, 1.2, from_us);
	QCOMPARE(rms(out, 0, 0.399), 0.0);
	QVERIFY(rms(out, 0.45, 0.85) > 0.1);
	QCOMPARE(rms(out, 1.0), 0.0);
}

void sound_fx_test::sixteen_sound_at_once_and_a_press_beyond_ends_the_oldest() {
	std::unique_ptr<snurra_sound_fx> fx(dry());
	fx->press(0, snurra_sound_usual(SNURRA_SOUND_SIREN));
	played(*fx, 0.1);
	/* 15 more, a pad pressed again and again, each its own. */
	snurra_sound laser = snurra_sound_usual(SNURRA_SOUND_LASER);
	laser.param[3] = 1;   /* eight repeats: some 1.6 s */
	for (int n = 0; n < snurra_sound_fx::VOICES - 1; ++n) fx->press(1, laser);
	const std::vector<float> all = played(*fx, 0.05);
	const double one = rms(all);
	for (float x : all) QVERIFY(std::abs(x) <= 1.0f);
	QVERIFY(fx->sounding(0));
	QVERIFY(fx->sounding(1));
	/* The 17th: the siren, sounding longest, makes way. */
	fx->press(2, laser);
	played(*fx, 0.05);
	QVERIFY(!fx->sounding(0));
	QVERIFY(fx->sounding(2));
	/* Loud, and never past full scale. */
	qInfo("16 at once: rms %.3f", one);
	QVERIFY(one > 0.3 && one < 1.0);
	QCOMPARE(snurra_sound_fx::VOICES, 16);
}

void sound_fx_test::the_panel_plays_its_pads_and_keeps_only_what_is_changed() {
	auto sounds = [] {
		QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
		kept.beginGroup(QStringLiteral("sounds"));
		return kept.allKeys();
	};
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("sounds"));
	snurra_engine engine;
	{
		snurra_sound_fx_panel panel([&] { return &engine; }, [](int64_t &at, double &seconds) {
			at = 0;
			seconds = 0;
		});
		QVERIFY(!panel.maker());
		QCOMPARE(panel.pad_button(0)->text(), snurra_sound_name(SNURRA_SOUND_SIREN));
		/* A press of the big pad: made, and sounding while held. */
		QTest::mousePress(panel.pad_button(0), Qt::LeftButton);
		QVERIFY(panel.maker());
		QTRY_VERIFY(panel.pad_button(0)->isChecked());
		QTest::mouseRelease(panel.pad_button(0), Qt::LeftButton);
		QTRY_VERIFY_WITH_TIMEOUT(!panel.maker()->sounding(0), 2000);
		QTRY_VERIFY(!panel.pad_button(0)->isChecked());
		/* Played and untouched: nothing written. */
		QVERIFY2(sounds().isEmpty(), qPrintable(sounds().join(QLatin1Char(' '))));
		QCOMPARE(panel.maker()->quantize(), 0.0f);

		/* A pad's knob turned: that pad kept, whole, and played so. */
		panel.choose(2);
		auto *knob = panel.findChild<snurra_knob *>(QStringLiteral("snurra-sounds-param-0"));
		QVERIFY(knob);
		knob->setValue(90);
		QCOMPARE(panel.sound(2).param[0], 0.9f);
		QVERIFY(sounds().contains(QStringLiteral("kit0/pad2/kind")));
		QCOMPARE(sounds().filter(QStringLiteral("pad")).filter(QStringLiteral("pad2")).size(), sounds().size());
		/* Said on its face while turned, lit while away from the kind's
		 * usual; another pad's shown, not turned, its knobs their words. */
		QVERIFY(knob->shows_value());
		QCOMPARE(knob->shown(), QStringLiteral("90"));
		QCOMPARE(knob->lit(), knob->home() != 90);
		panel.choose(3);
		QCOMPARE(knob->shown(), knob->caption());
		QVERIFY(!knob->lit());
		snurra_knob *echo = panel.findChild<snurra_knob *>(QStringLiteral("snurra-sounds-echo-mix"));
		QVERIFY(echo && echo->shows_value());
		QCOMPARE(echo->shown(), echo->caption());
	}
	{
		/* Kept across a start; "Usual" forgets it. */
		snurra_sound_fx_panel panel([&] { return &engine; }, nullptr);
		QCOMPARE(panel.sound(2).param[0], 0.9f);
		panel.choose(2);
		panel.findChild<QPushButton *>(QStringLiteral("snurra-sounds-usual"))->click();
		QCOMPARE(panel.sound(2).param[0], snurra_sound_kit_usual(0).pads[2].param[0]);
		QVERIFY(sounds().isEmpty());
		/* Every group on the one page: trance and hard house's pads too. */
		QCOMPARE(panel.sound(SNURRA_SOUND_PADS).kind, SNURRA_SOUND_HOOVER);
		QCOMPARE(panel.pad_button(SNURRA_SOUND_ALL - 1)->text(), snurra_sound_name(snurra_sound_kit_usual(2).pads[4].kind));
		/* One of them played, and its settings the ones shown. */
		QTest::mousePress(panel.pad_button(SNURRA_SOUND_PADS + 1), Qt::LeftButton);
		QTest::mouseRelease(panel.pad_button(SNURRA_SOUND_PADS + 1), Qt::LeftButton);
		QCOMPARE(panel.chosen(), SNURRA_SOUND_PADS + 1);
		/* The level kept when set by any hand, not only a drag let go;
		 * set home again -- a double-click -- forgotten. */
		snurra_knob *level = panel.findChild<snurra_knob *>(QStringLiteral("snurra-sounds-level"));
		QVERIFY(level);
		level->setValue(20);
		QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("sounds/level")).toInt(), 20);
		level->setValue(level->home());
		QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("sounds/level")));
	}
}

int run_sound_fx_tests(int argc, char **argv) {
	sound_fx_test test;
	return QTest::qExec(&test, argc, argv);
}

#include "sound_fx_test.moc"
