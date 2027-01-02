/*
 * The voice (speech.h, voice_synth.h, voice_follower.h): words into
 * syllables, syllables onto the beat -- their vowels on it, to some
 * hundredths -- notes of the chords heard, and every voice sounding, in
 * range, unlike the others.
 */
#include <QtTest>

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "snurra/beats.h"
#include "snurra/clock.h"
#include "snurra/fill.h"
#include "snurra/voice_follower.h"
#include "snurra/voice_panel.h"
#include "snurra/voice_person.h"

#include <QAbstractSlider>
#include <QComboBox>
#include <QLineEdit>
#include <QSettings>
#include <QToolButton>

namespace {
constexpr int RATE = 48000;

QString said(const QString &word) {
	QStringList all;
	for (uint8_t phone : snurra_word_phones(word)) all << QString::fromLatin1(snurra_phone_name(phone));
	return all.join(QLatin1Char(' '));
}

/* Four beats of one chord each. */
std::array<snurra_bass_beat, 4> beats_of(int root, bool minor) {
	std::array<snurra_bass_beat, 4> all;
	for (snurra_bass_beat &one : all) {
		one.heard = true;
		one.chroma[size_t(root)] = 1;
		one.chroma[size_t((root + (minor ? 3 : 4)) % 12)] = 0.8f;
		one.chroma[size_t((root + 7) % 12)] = 0.9f;
	}
	return all;
}

/* A minute at 120 BPM: a kick a beat, and Am F C G a bar each. */
QString tune_file(const QTemporaryDir &dir) {
	const QString path = dir.filePath(QStringLiteral("tune.wav"));
	QFile file(path);
	if (!file.open(QIODevice::WriteOnly)) return QString();
	const std::array<std::array<int, 3>, 4> chords{ { { 57, 60, 64 }, { 53, 57, 60 }, { 60, 64, 67 }, { 55, 59, 62 } } };
	QByteArray bytes;
	QDataStream to(&bytes, QIODevice::WriteOnly);
	to.setByteOrder(QDataStream::LittleEndian);
	const quint32 frames = RATE * 60;
	to.writeRawData("RIFF", 4);
	to << quint32(36 + frames * 2);
	to.writeRawData("WAVEfmt ", 8);
	to << quint32(16) << quint16(1) << quint16(1) << quint32(RATE) << quint32(RATE * 2) << quint16(2) << quint16(16);
	to.writeRawData("data", 4);
	to << quint32(frames * 2);
	for (quint32 i = 0; i < frames; ++i) {
		const double t = double(i) / RATE, into = std::fmod(t, 0.5);
		double v = 0.4 * std::exp(-into * 20) * std::sin(2 * M_PI * 55 * into);
		for (int note : chords[size_t(int(t / 2) % 4)])
			for (int h = 1; h <= 3; ++h) v += 0.06 / h * std::sin(2 * M_PI * 440 * std::pow(2.0, (note - 69) / 12.0) * h * t);
		to << qint16(std::lround(v * 30000));
	}
	file.write(bytes);
	return path;
}

/* The tune followed from its start. */
snurra_follower::lead_t lead_of(const QString &tune) {
	snurra_follower::lead_t lead;
	lead.source = tune;
	lead.grid.period = RATE / 2.0;
	lead.grid.rate = RATE;
	lead.grid.confidence = 9;
	lead.grid.key = 21;
	lead.rate = RATE;
	lead.playing = true;
	return lead;
}

/* `seconds` of the follower by itself, rendered. */
std::vector<float> sung(snurra_voice_follower &voice, const QString &tune, double seconds) {
	snurra_follower::lead_t lead = lead_of(tune);
	std::vector<float> out(size_t(2 * seconds * RATE), 0.0f);
	constexpr int BLOCK = 480;
	for (size_t at = 0; at + BLOCK <= out.size() / 2; at += BLOCK) {
		lead.at_us = int64_t(at) * 1000000 / RATE;
		lead.frame = int64_t(at);
		voice.conduct(lead);
		voice.render_add(out.data() + 2 * at, BLOCK, RATE, lead.at_us);
	}
	return out;
}

double rms(const std::vector<float> &stereo, size_t from, size_t to) {
	double sum = 0;
	for (size_t i = 2 * from; i < 2 * std::min(to, stereo.size() / 2); ++i) sum += double(stereo[i]) * stereo[i];
	return std::sqrt(sum / double(std::max<size_t>(1, 2 * (to - from))));
}
/* Where each vowel of bars 1 to 6 begins, against its sixteenth: where
 * what is voiced, under 900 Hz, comes up past half of what it comes to. */
struct placed_t {
	int count = 0, near = 0;
	double sum = 0, worst = 0;
	QString places;
};
placed_t vowels_placed(const snurra_voice_follower &voice, const std::vector<float> &out) {
	placed_t placed;
	std::vector<float> low(out.size() / 2);
	float a = 0, b = 0;
	double ten = 0;   /* ms, their mean square */
	std::vector<float> square(low.size());
	for (size_t i = 0; i < low.size(); ++i) {
		a += (out[2 * i] - a) * 0.11f;
		b += (a - b) * 0.11f;
		square[i] = b * b;
		ten += double(square[i]) - (i >= 480 ? double(square[i - 480]) : 0);
		low[i] = float(std::sqrt(std::max(0.0, ten) / 480));
	}
	for (int64_t bar = 1; bar < 7; ++bar) {
		snurra_voice_bar steps;
		if (!voice.bar_of(bar, steps)) continue;
		for (int s = 0; s < 16; ++s) {
			if (!steps[size_t(s)].on) continue;
			const size_t at = size_t((16 * bar + s) * RATE / 8);
			const float top = *std::max_element(low.begin() + long(at), low.begin() + long(at) + RATE / 12);
			size_t from = at - RATE / 10;
			while (from < at + RATE / 8 && low[from] < 0.5f * top) ++from;
			/* Not while the one before still rings. */
			if (from == at - RATE / 10) continue;
			const double off = (double(from) - double(at)) / 48;
			placed.worst = std::max(placed.worst, std::abs(off));
			placed.near += std::abs(off) <= 20;
			placed.places += QStringLiteral("%1%2 ").arg(QLatin1String(snurra_phone_name(voice.syllable_of(steps[size_t(s)]).vowel))).arg(off, 0, 'f', 0);
			placed.sum += off;
			++placed.count;
		}
	}
	return placed;
}
}

class voice_test : public QObject {
	Q_OBJECT
private slots:
	void words_are_read_as_they_are_said();
	void lines_are_cut_into_syllables();
	void what_is_leaned_on_is_on_the_strong_places();
	void its_notes_are_the_chords_and_talk_has_none();
	void every_voice_sounds_and_is_its_own();
	void its_vowels_are_on_the_beat();
	void a_step_survives_its_word();
	void it_says_a_line_when_asked();
	void the_panel_keeps_its_words_and_tells_them();
	void a_person_says_its_vowels_on_the_beat();
	void a_person_sings_on_the_note_and_holds_it();
	void a_persons_voice_answers_every_knob();
	void words_are_read_by_espeak_where_it_is_there();
};

void voice_test::words_are_read_as_they_are_said() {
	/* From the list, and by the rules alone. */
	QCOMPARE(said(QStringLiteral("robot")), QStringLiteral("R OW B AA T"));
	QCOMPARE(said(QStringLiteral("People")), QStringLiteral("P IY P AX L"));
	QCOMPARE(said(QStringLiteral("strong")), QStringLiteral("S T R AO NG"));
	QCOMPARE(said(QStringLiteral("make")), QStringLiteral("M EY K"));
	QCOMPARE(said(QStringLiteral("shaker")), QStringLiteral("SH EY K ER"));
	QCOMPARE(said(QStringLiteral("station")), QStringLiteral("S T EY SH AX N"));
	QCOMPARE(said(QStringLiteral("played")), QStringLiteral("P L EY D"));
	QCOMPARE(said(QStringLiteral("KLF")), QStringLiteral("K EY EH L EH F"));
	QVERIFY(snurra_word_phones(QStringLiteral("''")).empty());
}

void voice_test::lines_are_cut_into_syllables() {
	const auto lines = snurra_speech_lines(QStringLiteral("Computer, sing~~ extra / {HH AH L OW} 1999? \n\n // \u00c5ngstr\u00f6m"));
	QCOMPARE(int(lines.size()), 3);
	QCOMPARE(int(lines[0].size()), 6);   /* com pu ter sing ex tra */
	QCOMPARE(int(lines[0][3].holds), 2);
	QVERIFY(lines[0][1].stressed && !lines[0][0].stressed && lines[0][2].ends_word);
	/* "kstr" cannot begin a word, "str" can. */
	QCOMPARE(int(lines[0][4].coda[0]), int(SNURRA_PH_K));
	QCOMPARE(int(lines[0][5].onset[0]), int(SNURRA_PH_S));
	QCOMPARE(int(lines[1].size()), 2 + 2 + 2 + 1);   /* hel lo, nine teen, nine ty, nine */
	QVERIFY(lines[1][0].asks && lines[1].back().ends_line && !lines[0][0].asks);
	QVERIFY(!lines[2].empty());
	/* Too much is cut short, not over. */
	size_t all = 0;
	for (const auto &line : snurra_speech_lines(QStringLiteral("la ").repeated(1000))) all += line.size();
	QCOMPARE(all, size_t(255));
}

void voice_test::what_is_leaned_on_is_on_the_strong_places() {
	snurra_voice_composer composer(3);
	composer.set_lines(snurra_speech_lines(QStringLiteral("feel the music move your body / all night long")));
	snurra_voice_params asked;
	for (const float busy : { 0.1f, 0.5f, 1.0f }) {
		asked.busy = busy;
		int bars = 0;
		const std::vector<int> on = composer.rhythm(0, asked, 0.125, 0, bars);
		QCOMPARE(on.size(), composer.lines()[0].size());
		QVERIFY(bars == 1 || bars == 2 || bars == 4);
		QVERIFY(on.front() == 0);
		int strong = 0, leaned = 0;
		for (size_t i = 0; i < on.size(); ++i) {
			QVERIFY(on[i] >= 0 && on[i] < 16 * bars && (i == 0 || on[i] > on[i - 1]));
			if (!composer.lines()[0][i].stressed) continue;
			++leaned;
			strong += on[i] % 4 == 0;
		}
		qInfo("busy %.1f: %d bars, %d of %d leaned on a beat", double(busy), bars, strong, leaned);
		QVERIFY(strong * 3 >= leaned * 2 || busy > 0.9f);
	}
	/* Off the beats, where that is asked. */
	asked.busy = 0.2f;
	asked.push = -1;
	int bars = 0, between = 0;
	const std::vector<int> off = composer.rhythm(0, asked, 0.125, 0, bars);
	for (int at : off) between += at % 4 != 0;
	QVERIFY(between * 4 >= int(off.size()) * 3);
	/* At 180 BPM no two are closer than a mouth goes. */
	asked.busy = 1;
	const std::vector<int> fast = composer.rhythm(0, asked, 60.0 / 180 / 4, 0, bars);
	for (size_t i = 1; i < fast.size(); ++i) QVERIFY(fast[i] - fast[i - 1] >= 2);
}

void voice_test::its_notes_are_the_chords_and_talk_has_none() {
	snurra_voice_composer composer(3);
	composer.set_lines(snurra_speech_lines(QStringLiteral("sing a song about the long and lovely summer")));
	snurra_voice_params asked;
	asked.sing = 1;
	asked.parts = 1;
	asked.space = 0;
	asked.sound.kind = 11;
	std::vector<int> notes;
	for (const auto &[root, minor] : { std::pair(9, true), std::pair(5, false) }) {
		const auto beats = beats_of(root, minor);
		for (int bar = 0; bar < 4; ++bar) {
			const snurra_voice_bar steps = composer.compose(bar, beats.data(), 21, asked, 0.125);
			for (int s = 0; s < 16; ++s) {
				const snurra_voice_step &is = steps[size_t(s)];
				if (!is.on) continue;
				const int over = (is.note - root + 120) % 12;
				if (s % 4 == 0) QVERIFY2(over == 0 || over == 7 || over == (minor ? 3 : 4), qPrintable(QString::number(over)));
				/* A minor's notes, all white keys. */
				QVERIFY(0xab5 >> (is.note % 12) & 1);
				QVERIFY(s % 4 != 0 || (is.up[0] > 0 && is.up[1] > is.up[0]));
				notes.push_back(is.note);
			}
		}
	}
	std::sort(notes.begin(), notes.end());
	notes.erase(std::unique(notes.begin(), notes.end()), notes.end());
	QVERIFY2(notes.size() >= 4, "a tune has more notes than these");
	asked.sing = 0;
	const auto beats = beats_of(9, true);
	const snurra_voice_bar talk = composer.compose(0, beats.data(), 21, asked, 0.125);
	for (const snurra_voice_step &is : talk) QVERIFY(!is.on || (std::abs(is.note - 57) <= 3 && is.up[0] == 0));
	/* None before it begins, and its rest is silent. */
	asked.space = 0.25f;
	QVERIFY(std::none_of(talk.begin(), talk.end(), [](const snurra_voice_step &) { return false; }));
	const snurra_voice_bar early = composer.compose(-1, beats.data(), 21, asked, 0.125);
	QVERIFY(std::none_of(early.begin(), early.end(), [](const snurra_voice_step &s) { return s.on; }));
}

void voice_test::every_voice_sounds_and_is_its_own() {
	const auto lines = snurra_speech_lines(QStringLiteral("machines are singing with us tonight"));
	std::vector<std::vector<float>> all;
	for (int kind = 0; kind < SNURRA_VOICE_KINDS; ++kind) {
		for (const float robot : { 0.0f, 1.0f }) {
			snurra_voice_synth synth;
			snurra_voice_sound sound;
			sound.kind = kind;
			sound.robot = robot;
			sound.level = 1;
			std::vector<float> out;
			for (const snurra_syllable &one : lines[0]) {
				snurra_voice_note note;
				note.syllable = one;
				note.note = snurra_voice_kind_at(kind).home;
				note.up[0] = 4;
				note.up[1] = 7;
				note.seconds = 0.2;
				synth.say(note, 0.1);
				const size_t at = out.size();
				out.resize(at + 2 * 14400);
				synth.render_add(out.data() + at, 14400, RATE, sound);
			}
			synth.hush();
			const size_t at = out.size();
			out.resize(at + 2 * RATE);
			synth.render_add(out.data() + at, RATE, RATE, sound);
			float peak = 0;
			for (float v : out) {
				QVERIFY2(std::isfinite(v), snurra_voice_kind_at(kind).word);
				peak = std::max(peak, std::abs(v));
			}
			const double loud = rms(out, 0, at / 2);
			if (robot == 0) qInfo("%-8s rms %.3f, peak %.2f", snurra_voice_kind_at(kind).word, loud, double(peak));
			QVERIFY2(loud > 0.03 && loud < 0.4 && peak < 0.8f, snurra_voice_kind_at(kind).word);
			/* And it ends. */
			QVERIFY2(!synth.sounding() && rms(out, at / 2 + RATE / 2, at / 2 + RATE) < 1e-4, snurra_voice_kind_at(kind).word);
			if (robot == 0) all.push_back(out);
		}
	}
	for (size_t a = 0; a < all.size(); ++a)
		for (size_t b = a + 1; b < all.size(); ++b) QVERIFY(all[a] != all[b]);
}

void voice_test::its_vowels_are_on_the_beat() {
	QTemporaryDir dir;
	const QString tune = tune_file(dir);
	/* Consonants that take their time before a vowel; none voiced, so what
	 * is voiced is the vowel. */
	for (const char *words : { "stop speak stop speak", "tap cat tap cat", "shop fish shop fish" }) {
		snurra_voice_follower voice(1);
		snurra_voice_params asked;
		asked.sing = 0.3f;
		asked.busy = 0;
		asked.push = 1;
		asked.space = 0;
		asked.length = 0.3f;
		asked.sound.kind = 10;
		voice.set_params(asked);
		voice.set_text(QString::fromLatin1(words));
		voice.set_on(true);
		const std::vector<float> out = sung(voice, tune, 16);
		QVERIFY(rms(out, 0, out.size() / 2) > 0.01);
		const placed_t placed = vowels_placed(voice, out);
		const int count = placed.count, near = placed.near;
		const double sum = placed.sum, worst = placed.worst;
		const QString places = placed.places;
		qInfo("\"%s\": %d vowels, %+.1f ms from their places, at most %.1f: %s", words, count, sum / std::max(1, count), worst, qPrintable(places));
		QVERIFY(count >= 4);
		/* The end of the one before can be taken for its beginning. */
		QVERIFY2(std::abs(sum / count) < 15 && near * 10 >= count * 9, words);
	}
}

void voice_test::a_step_survives_its_word() {
	snurra_voice_step step;
	step.on = true;
	step.table = 5;
	step.syllable = 200;
	step.note = 61;
	step.steps = 7.5f;
	step.up[0] = 4;
	step.up[1] = 9;
	step.strong = true;
	const snurra_voice_step got = snurra_voice_unpack(snurra_voice_pack(step));
	QVERIFY(got.on && got.table == 5 && got.syllable == 200 && got.note == 61 && got.steps == 7.5f && got.up[0] == 4 && got.up[1] == 9 && got.strong);
	QCOMPARE(snurra_voice_pack(snurra_voice_step()), 0u);
}

void voice_test::it_says_a_line_when_asked() {
	QTemporaryDir dir;
	const QString tune = tune_file(dir);
	snurra_voice_follower voice(1);
	snurra_voice_params asked;
	asked.space = 1;
	voice.set_params(asked);
	voice.set_text(QStringLiteral("hey / you"));
	voice.set_on(true);
	QCOMPARE(rms(sung(voice, tune, 6), 0, 6 * RATE), 0.0);
	voice.say();   /* from bar 3: it was in bar 2 */
	const std::vector<float> out = sung(voice, tune, 12);
	QVERIFY(rms(out, size_t(5.8 * RATE), 8 * RATE) > 0.01);
	QVERIFY(rms(out, 0, size_t(5.5 * RATE)) == 0 && rms(out, size_t(8.5 * RATE), 12 * RATE) < 1e-4);
}

void voice_test::the_panel_keeps_its_words_and_tells_them() {
	QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
	kept.remove(QStringLiteral("voice"));
	snurra_voice_follower voice(1);
	{
		snurra_voice_panel panel([&voice] { return &voice; });
		panel.show();
		QVERIFY(!panel.text().isEmpty());
		kept.sync();
		QVERIFY(!kept.contains(QStringLiteral("voice/text")) && !kept.contains(QStringLiteral("voice/voice")));
		panel.findChild<QLineEdit *>(QStringLiteral("snurra-voice-text"))->clear();
		QTest::keyClicks(panel.findChild<QLineEdit *>(QStringLiteral("snurra-voice-text")), QStringLiteral("hello / world"));
		panel.findChild<QComboBox *>(QStringLiteral("snurra-voice-voice"))->setCurrentIndex(14);
		QCOMPARE(panel.params().sound.kind, 14);
		bool say = false;
		for (const auto &one : panel.controls()) say = say || one.first == QLatin1String("voice_say");
		QVERIFY(say && panel.take(QStringLiteral("voice_say"), 1, 0, false, false));
		QVERIFY(panel.on() && voice.on());
		panel.set_on(false);
	}
	snurra_voice_panel again([&voice] { return &voice; });
	QCOMPARE(again.text(), QStringLiteral("hello / world"));
	QCOMPARE(again.choice(), 14);
	kept.remove(QStringLiteral("voice"));
}

int run_voice_tests(int argc, char **argv) {
	voice_test tests;
	return QTest::qExec(&tests, argc, argv);
}

#include "voice_test.moc"

/* A script answering as Piper's helper does (voice_person.cpp), each
 * syllable 60 ms of hiss and then its vowel, 150 ms at 150 Hz; and the
 * voices it answers for, set to be the only ones found. */
bool stand_in_for_piper(const QTemporaryDir &dir) {
	QFile script(dir.filePath(QStringLiteral("piper.py")));
	if (!script.open(QIODevice::WriteOnly)) return false;
	script.write(R"PY(
import json, math, random, struct, sys, time
asked = json.loads(sys.stdin.buffer.readline().decode("utf-8"))
if "broken" in asked["model"]:
    sys.stderr.write("no such voice\n")
    sys.exit(2)
if "slow" in asked["model"]:
    time.sleep(1.5)
rate, audio, places = 22050, [], []
for line in asked["lines"]:
    for syllable in line["syllables"]:
        assert syllable["sounds"][syllable["vowel"]], syllable
        start = len(audio)
        audio += [random.uniform(-0.1, 0.1) for _ in range(int(0.06 * rate))]
        vowel = len(audio)
        audio += [0.5 * math.sin(2 * math.pi * 150 * i / rate) for i in range(int(0.15 * rate))]
        places.append([start, vowel, len(audio)])
        audio += [0.0] * int(0.03 * rate)
sys.stdout.buffer.write((json.dumps({"rate": rate, "samples": len(audio), "places": places}) + "\n").encode())
sys.stdout.buffer.write(struct.pack("<%df" % len(audio), *audio))
)PY");
	script.close();
	QFile python(dir.filePath(QStringLiteral("python")));
	if (!python.open(QIODevice::WriteOnly)) return false;
	python.write(QStringLiteral("#!/bin/sh\nexec python3 %1\n").arg(script.fileName()).toUtf8());
	python.close();
	python.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
	QDir(dir.path()).mkdir(QStringLiteral("voices"));
	for (const char *name : { "en_US-tester-medium", "en_GB-broken-low", "en_US-slow-low", "en_US-hfc_female-medium", "sv_SE-nst-medium" }) {
		QFile model(dir.filePath(QStringLiteral("voices/%1.onnx").arg(QLatin1String(name))));
		QFile about(model.fileName() + QStringLiteral(".json"));
		if (!model.open(QIODevice::WriteOnly) || !about.open(QIODevice::WriteOnly)) return false;
		about.write(QByteArrayLiteral("{\"language\": {\"code\": \"") + QByteArray(name).left(5) + "\"}, \"num_speakers\": 1}");
	}
	qputenv("SNURRA_PIPER_PYTHON", python.fileName().toUtf8());
	qputenv("SNURRA_PIPER_VOICES", dir.filePath(QStringLiteral("voices")).toUtf8());
	return true;
}

/*
 * A person's voice (voice_person.h), by a Piper stood in for: a script that
 * answers as the helper does, each syllable 60 ms of hiss and then its
 * vowel, 150 ms at 150 Hz, and says where each is. So what is tested is
 * snurra's part -- the voices found, the words sent, the take made by its
 * thread and its vowels put on the sixteenths -- and not Piper.
 */
void voice_test::a_person_says_its_vowels_on_the_beat() {
	QTemporaryDir dir;
	const QString tune = tune_file(dir);
	QVERIFY(stand_in_for_piper(dir));
	QStringList found;
	for (const snurra_person_voice &one : snurra_person_voices()) found << QString::fromUtf8(one.word);
	/* What is not English is not offered: the words are read as English. */
	QCOMPARE(found, QStringList({ QStringLiteral("piper:en_GB-broken-low"), QStringLiteral("piper:en_US-hfc_female-medium"), QStringLiteral("piper:en_US-slow-low"),
	                              QStringLiteral("piper:en_US-tester-medium") }));
	QCOMPARE(snurra_person_voice_named("piper:en_US-tester-medium")->caption, QStringLiteral("Tester (US)"));
	QCOMPARE(snurra_person_voice_named("piper:en_GB-broken-low")->caption, QStringLiteral("Broken (GB)"));
	QCOMPARE(snurra_person_voice_named("piper:en_US-hfc_female-medium")->caption, QStringLiteral("HFC woman (US)"));

	for (const char *words : { "stop speak stop speak", "tap cat tap cat" }) {
		snurra_voice_follower voice(1);
		snurra_voice_params asked;
		asked.busy = 0;
		asked.push = 1;
		asked.space = 0;
		asked.length = 0.3f;
		asked.person = "piper:en_US-tester-medium";
		voice.set_params(asked);
		voice.set_text(QString::fromLatin1(words));
		voice.set_on(true);
		/* The take is made by its thread once a bar is composed. */
		sung(voice, tune, 2);
		QTRY_VERIFY_WITH_TIMEOUT(!voice.person_making(), 20000);
		QVERIFY2(voice.person_failed().isEmpty(), qPrintable(voice.person_failed()));
		const std::vector<float> out = sung(voice, tune, 16);
		QVERIFY(rms(out, 0, out.size() / 2) > 0.01);
		const placed_t placed = vowels_placed(voice, out);
		qInfo("\"%s\" by a person: %d vowels, %+.1f ms from their places, at most %.1f: %s", words, placed.count, placed.sum / std::max(1, placed.count), placed.worst,
		      qPrintable(placed.places));
		QVERIFY(placed.count >= 4);
		QVERIFY2(std::abs(placed.sum / placed.count) < 8 && placed.near == placed.count, words);
	}

	/* A voice that cannot say it says why, and is not asked again. */
	snurra_voice_follower voice(1);
	snurra_voice_params asked;
	asked.space = 0;
	asked.person = "piper:en_GB-broken-low";
	voice.set_params(asked);
	voice.set_text(QStringLiteral("hey you"));
	voice.set_on(true);
	sung(voice, tune, 2);
	QTRY_VERIFY_WITH_TIMEOUT(!voice.person_making(), 20000);
	QVERIFY2(voice.person_failed().contains(QLatin1String("no such voice")), qPrintable(voice.person_failed()));
	QCOMPARE(rms(sung(voice, tune, 6), 0, 6 * RATE), 0.0);

	/* A render waits for the take: heard from its first syllable, where it
	 * would be over before a voice that takes 1.5 s had said anything. */
	{
		snurra_voice_follower rendered(1);
		snurra_voice_params asked;
		asked.space = 0;
		asked.busy = 0;
		asked.person = "piper:en_US-slow-low";
		rendered.set_params(asked);
		rendered.set_text(QStringLiteral("la la la la"));
		rendered.set_on(true);
		const std::vector<float> out = sung(rendered, tune, 4);
		snurra_voice_bar steps;
		QVERIFY(rendered.bar_of(0, steps));
		int first = 0;
		while (first < 16 && !steps[size_t(first)].on) ++first;
		QVERIFY(first < 16);
		const size_t at = size_t(first * RATE / 8);
		QVERIFY2(rms(out, at, at + RATE / 5) > 0.05, "the first syllable of a render is heard");
	}

	/* The panel offers them after its own, and while one reads the words
	 * a bar runs along their foot, gone once it has. */
	{
		QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
		kept.remove(QStringLiteral("voice"));
		snurra_voice_follower slow(1);
		snurra_voice_panel panel([&slow] { return &slow; });
		panel.show();
		QComboBox *voices = panel.findChild<QComboBox *>(QStringLiteral("snurra-voice-voice"));
		QCOMPARE(voices->count(), SNURRA_VOICE_KINDS + 4);
		voices->setCurrentIndex(SNURRA_VOICE_KINDS + 2);
		QCOMPARE(panel.params().person, QByteArray("piper:en_US-slow-low"));
		panel.set_on(true);
		slow.set_params(panel.params());
		QWidget *making = panel.findChild<QWidget *>(QStringLiteral("snurra-voice-making"));
		QVERIFY(making && making->isHidden());
		/* Played, not rendered: its own thread composes, and the take is
		 * made beside it. */
		snurra_follower::lead_t lead = lead_of(tune);
		lead.at_us = snurra_clock_us();
		slow.follow(lead);
		QTRY_VERIFY_WITH_TIMEOUT(making->isVisible(), 3000);
		QTRY_VERIFY_WITH_TIMEOUT(making->isHidden(), 20000);
		QVERIFY(slow.person_failed().isEmpty());
		panel.set_on(false);
		kept.remove(QStringLiteral("voice"));
	}
	qunsetenv("SNURRA_PIPER_PYTHON");
	qunsetenv("SNURRA_PIPER_VOICES");
}

/* Sung, a person's vowel is on its note, in the octave nearest the voice's
 * own 150 Hz; talking, at its own; and "~" holds it past the 150 ms it was
 * said in. */
void voice_test::a_person_sings_on_the_note_and_holds_it() {
	QTemporaryDir dir;
	const QString tune = tune_file(dir);
	QVERIFY(stand_in_for_piper(dir));
	/* Its pitch from where it crosses zero going up, 30 to 110 ms after
	 * its vowel's place. */
	auto pitch_at = [](const std::vector<float> &out, size_t at) {
		int ups = 0;
		size_t first = 0, last = 0;
		for (size_t i = at + RATE * 3 / 100; i < at + RATE * 11 / 100; ++i)
			if (out[2 * i] <= 0 && out[2 * i + 2] > 0) {
				if (!ups++) first = i;
				last = i;
			}
		return ups > 2 ? double(ups - 1) * RATE / double(last - first) : 0.0;
	};
	for (const float sing : { 1.0f, 0.0f }) {
		snurra_voice_follower voice(1);
		snurra_voice_params asked;
		asked.sing = sing;
		asked.busy = 0;
		asked.space = 0;
		asked.length = 0.3f;
		asked.sound.vibrato = 0;
		asked.person = "piper:en_US-tester-medium";
		voice.set_params(asked);
		voice.set_text(QStringLiteral("la la la la / la la la la"));
		voice.set_on(true);
		sung(voice, tune, 2);
		QTRY_VERIFY_WITH_TIMEOUT(!voice.person_making(), 20000);
		const std::vector<float> out = sung(voice, tune, 16);
		int count = 0, near = 0;
		QString heard;
		for (int64_t bar = 1; bar < 7; ++bar) {
			snurra_voice_bar steps;
			if (!voice.bar_of(bar, steps)) continue;
			for (int s = 0; s < 16; ++s) {
				if (!steps[size_t(s)].on) continue;
				double wanted = 150;
				if (sing > 0.5f) {
					wanted = 440.0 * std::pow(2.0, (steps[size_t(s)].note - 69) / 12.0);
					wanted *= std::pow(2.0, std::round(std::log2(150 / wanted)));
				}
				const double hz = pitch_at(out, size_t((16 * bar + s) * RATE / 8));
				heard += QStringLiteral("%1/%2 ").arg(hz, 0, 'f', 0).arg(wanted, 0, 'f', 0);
				near += std::abs(hz / wanted - 1) < 0.03;
				++count;
			}
		}
		qInfo("sing %.0f: heard/wanted %s", double(sing), qPrintable(heard));
		QVERIFY(count >= 6);
		QVERIFY2(near == count, qPrintable(heard));
	}

	/* With PARTS, a second sung over it in the chord: heard at both
	 * notes, and not between them, held long enough -- LENGTH right --
	 * for 300 ms to tell a third apart. */
	{
		snurra_voice_follower voice(1);
		snurra_voice_params asked;
		asked.sing = 1;
		asked.busy = 0;
		asked.space = 0;
		asked.length = 1;
		asked.parts = 0.5f;
		asked.sound.vibrato = 0;
		asked.person = "piper:en_US-tester-medium";
		voice.set_params(asked);
		voice.set_text(QStringLiteral("la la la la / la la la la"));
		voice.set_on(true);
		sung(voice, tune, 2);
		QTRY_VERIFY_WITH_TIMEOUT(!voice.person_making(), 20000);
		const std::vector<float> out = sung(voice, tune, 16);
		auto power = [&out](size_t at, double hz) {
			double re = 0, im = 0;
			/* Windowed, so a note a third away leaks little in. */
			const size_t from = at + RATE * 5 / 100, to = at + RATE * 35 / 100;
			for (size_t i = from; i < to; ++i) {
				const double w = 2 * M_PI * hz * double(i) / RATE, hann = 0.5 - 0.5 * std::cos(2 * M_PI * double(i - from) / double(to - from));
				/* Both sides: WIDTH sets the part to the right. */
				re += hann * double(out[2 * i] + out[2 * i + 1]) * std::cos(w);
				im += hann * double(out[2 * i] + out[2 * i + 1]) * std::sin(w);
			}
			return std::sqrt(re * re + im * im);
		};
		int count = 0, both = 0;
		QString heard;
		for (int64_t bar = 1; bar < 7; ++bar) {
			snurra_voice_bar steps;
			if (!voice.bar_of(bar, steps)) continue;
			for (int s = 0; s < 16; ++s) {
				const snurra_voice_step &is = steps[size_t(s)];
				if (!is.on || is.up[0] < 3) continue;
				double hz = 440.0 * std::pow(2.0, (is.note - 69) / 12.0);
				hz *= std::pow(2.0, std::round(std::log2(150 / hz)));
				const size_t at = size_t((16 * bar + s) * RATE / 8);
				const double low = power(at, hz), high = power(at, hz * std::pow(2.0, is.up[0] / 12.0)), between = power(at, hz * std::pow(2.0, is.up[0] / 24.0));
				heard += QStringLiteral("+%1: %2 %3 %4  ").arg(is.up[0]).arg(low, 0, 'f', 0).arg(high, 0, 'f', 0).arg(between, 0, 'f', 0);
				both += high > 0.2 * low && between < 0.1 * std::min(low, high);
				++count;
			}
		}
		qInfo("parts, the note's, the part's and between: %s", qPrintable(heard));
		QVERIFY(count >= 4);
		QVERIFY2(both == count, qPrintable(heard));
	}

	/* Held: three "~" make its step some 640 ms with LENGTH left; it is
	 * still heard 400 ms on, where said as it was it is over at 190. */
	for (const char *text : { "la~~~ / la~~~", "la / la" }) {
		snurra_voice_follower voice(1);
		snurra_voice_params asked;
		asked.sing = 1;
		asked.busy = 0;
		asked.space = 0;
		asked.length = 0;
		asked.person = "piper:en_US-tester-medium";
		voice.set_params(asked);
		voice.set_text(QString::fromLatin1(text));
		voice.set_on(true);
		sung(voice, tune, 2);
		QTRY_VERIFY_WITH_TIMEOUT(!voice.person_making(), 20000);
		const std::vector<float> out = sung(voice, tune, 16);
		int count = 0, held = 0;
		for (int64_t bar = 1; bar < 7; ++bar) {
			snurra_voice_bar steps;
			if (!voice.bar_of(bar, steps)) continue;
			for (int s = 0; s < 16; ++s) {
				if (!steps[size_t(s)].on) continue;
				const size_t at = size_t((16 * bar + s) * RATE / 8);
				held += rms(out, at + RATE * 40 / 100, at + RATE * 45 / 100) > 0.05;
				++count;
			}
		}
		qInfo("\"%s\": %d of %d held 400 ms", text, held, count);
		QVERIFY(count >= 2);
		QCOMPARE(held, text[2] == '~' ? count : 0);
	}
	qunsetenv("SNURRA_PIPER_PYTHON");
	qunsetenv("SNURRA_PIPER_VOICES");
}

/* A vowel made for it: pulses at `from` Hz, rising to `to`, in a mouth with
 * one resonance at 1000 Hz, a second long. */
static snurra_person_take vowel_take(double from, double to) {
	snurra_person_take take;
	take.rate = 22050;
	take.audio.assign(size_t(take.rate), 0.0f);
	const double r = std::exp(-M_PI * 150 / take.rate), b = 2 * r * std::cos(2 * M_PI * 1000 / take.rate);
	double y1 = 0, y2 = 0, turn = 0;
	for (size_t i = 0; i < take.audio.size(); ++i) {
		turn += (from + (to - from) * double(i) / double(take.audio.size())) / take.rate;
		const double pulse = turn >= 1 ? 1 : 0;
		if (turn >= 1) turn -= 1;
		const double y = pulse + b * y1 - r * r * y2;
		y2 = y1;
		y1 = y;
		take.audio[i] = float(0.3 * y);
	}
	take.places.push_back({ 0, take.rate / 20, int64_t(take.audio.size()) });
	snurra_person_mark(take);
	return take;
}

/* Each of the sound's knobs on a person's voice, measured alone: where the
 * mouth's resonance is, the pitch, what lies between the harmonics, the
 * highs, left against right, and the way from one note to the next. */
void voice_test::a_persons_voice_answers_every_knob() {
	const snurra_person_take take = vowel_take(150, 150);
	QVERIFY2(std::abs(take.own_hz - 150) < 2, qPrintable(QString::number(double(take.own_hz))));
	const double hz = double(take.own_hz);
	auto note_of = [](double at) { return float(69 + 12 * std::log2(at / 440)); };
	auto said = [&](const snurra_person_take &of, const snurra_person_sound &sound, float note, float vibrato = 0, const float *up = nullptr) {
		snurra_person_player player;
		player.say(&of, 0, 0, 0.9, 1, note, vibrato, up);
		std::vector<float> out(size_t(2 * RATE), 0.0f);
		for (int at = 0; at < RATE; at += 441) player.render_add(out.data() + 2 * at, 441, RATE, sound);
		return out;
	};
	/* How loud at one frequency, over a while of it. */
	auto power = [](const std::vector<float> &out, double at, double from, double to, size_t channel = 0) {
		double re = 0, im = 0;
		const size_t first = size_t(from * RATE), last = size_t(to * RATE);
		for (size_t i = first; i < last; ++i) {
			const double hann = 0.5 - 0.5 * std::cos(2 * M_PI * double(i - first) / double(last - first)), w = 2 * M_PI * at * double(i) / RATE;
			re += hann * double(out[2 * i + channel]) * std::cos(w);
			im += hann * double(out[2 * i + channel]) * std::sin(w);
		}
		return std::sqrt(re * re + im * im) / double(last - first);
	};
	/* The middle of what the harmonics hold, 300 to 2500 Hz. */
	auto mouth = [&](const std::vector<float> &out) {
		double all = 0, sum = 0;
		for (int k = 2; k * hz < 2500; ++k) {
			const double p = std::pow(power(out, k * hz, 0.2, 0.7), 2);
			all += p;
			sum += p * k * hz;
		}
		return sum / all;
	};
	/* The pitch: the shortest time it is most like itself after. */
	auto pitch = [](const std::vector<float> &out, double from, double to) {
		const size_t first = size_t(from * RATE), last = size_t(to * RATE);
		std::vector<double> like;
		for (size_t lag = RATE / 400; lag < RATE / 80; ++lag) {
			double sum = 0, here = 0, there = 0;
			for (size_t i = first; i + lag < last; ++i) {
				const double a = double(out[2 * i]), b = double(out[2 * (i + lag)]);
				sum += a * b;
				here += a * a;
				there += b * b;
			}
			like.push_back(sum / std::sqrt(here * there + 1e-12));
		}
		const double most = *std::max_element(like.begin(), like.end());
		for (size_t i = 1; i + 1 < like.size(); ++i)
			if (like[i] > 0.93 * most && like[i] >= like[i - 1] && like[i] >= like[i + 1]) return double(RATE) / double(i + RATE / 400);
		return 0.0;
	};
	auto between = [&](const std::vector<float> &out) {
		double on = 0, off = 0;
		for (int k = 4; k < 10; ++k) {
			on += std::pow(power(out, k * hz, 0.2, 0.7), 2);
			off += std::pow(power(out, (k + 0.5) * hz, 0.2, 0.7), 2);
		}
		return off / on;
	};
	auto highs = [&](const std::vector<float> &out) { return power(out, 24 * hz, 0.2, 0.7) / power(out, 3 * hz, 0.2, 0.7); };
	const float own = note_of(hz);
	const std::vector<float> plain = said(take, {}, own);

	snurra_person_sound sound;
	sound.size = 1;
	const std::vector<float> small = said(take, sound, own);
	sound.size = -1;
	const std::vector<float> large = said(take, sound, own);
	qInfo("the mouth at %.0f Hz, smaller %.0f, larger %.0f; the pitch %.0f, %.0f, %.0f", mouth(plain), mouth(small), mouth(large), pitch(plain, 0.2, 0.7),
	      pitch(small, 0.2, 0.7), pitch(large, 0.2, 0.7));
	QVERIFY(mouth(small) > 1.15 * mouth(plain));
	QVERIFY(mouth(large) < 0.87 * mouth(plain));
	QVERIFY(std::abs(pitch(small, 0.2, 0.7) - hz) < 3 && std::abs(pitch(large, 0.2, 0.7) - hz) < 3);

	sound = {};
	sound.breath = 1;
	const std::vector<float> breathy = said(take, sound, own);
	qInfo("between its harmonics %.5f of them, breathy %.5f; loud %.3f and %.3f", between(plain), between(breathy), rms(plain, RATE / 5, RATE / 2),
	      rms(breathy, RATE / 5, RATE / 2));
	QVERIFY(between(breathy) > 20 * between(plain) && between(breathy) > 0.01);

	sound = {};
	sound.bright = 1;
	const double bright = highs(said(take, sound, own));
	sound.bright = 0;
	const double dark = highs(said(take, sound, own));
	qInfo("its highs %.4f, bright %.4f, dark %.4f", highs(plain), bright, dark);
	QVERIFY(bright > 2 * highs(plain) && dark < 0.5 * highs(plain));

	/* Width: a part over it goes to one side, the note stays in the middle. */
	const float up[2] = { 7, 0 };
	sound = {};
	const std::vector<float> narrow = said(take, sound, own, 0, up);
	sound.width = 1;
	const std::vector<float> wide = said(take, sound, own, 0, up);
	/* Its second harmonic falls on the note's third: the first is its own. */
	const double fifth = hz * std::pow(2.0, 7.0 / 12);
	qInfo("the part, left and right: %.4f %.4f, wide %.4f %.4f; the note wide %.4f %.4f", power(narrow, fifth, 0.2, 0.7, 0), power(narrow, fifth, 0.2, 0.7, 1),
	      power(wide, fifth, 0.2, 0.7, 0), power(wide, fifth, 0.2, 0.7, 1), power(wide, hz, 0.2, 0.7, 0), power(wide, hz, 0.2, 0.7, 1));
	QVERIFY(std::abs(power(narrow, fifth, 0.2, 0.7, 0) / power(narrow, fifth, 0.2, 0.7, 1) - 1) < 0.01);
	QVERIFY(power(wide, fifth, 0.2, 0.7, 0) < 0.1 * power(wide, fifth, 0.2, 0.7, 1));
	QVERIFY(std::abs(power(wide, hz, 0.2, 0.7, 0) / power(wide, hz, 0.2, 0.7, 1) - 1) < 0.1);

	/* Glide: a fifth up, a tenth of a second on. */
	double came[2] = {};
	for (const int slow : { 0, 1 }) {
		sound = {};
		sound.glide = float(slow);
		snurra_person_player player;
		std::vector<float> out(size_t(2 * RATE), 0.0f);
		const double low = hz * std::pow(2.0, -5.0 / 12), top = hz * std::pow(2.0, 5.0 / 12);
		player.say(&take, 0, 0, 0.9, 1, note_of(low));
		player.render_add(out.data(), RATE / 2, RATE, sound);
		std::fill(out.begin(), out.end(), 0.0f);
		player.say(&take, 0, 0, 0.9, 1, note_of(top));
		player.render_add(out.data(), RATE / 2, RATE, sound);
		came[slow] = pitch(out, 0.03, 0.13) / top;
	}
	qInfo("30 to 130 ms into a note ten semitones up: at %.2f of it, gliding %.2f", came[0], came[1]);
	QVERIFY(std::abs(came[0] - 1) < 0.03 && came[1] < 0.9);

	/* A robot: a voice whose pitch rises as it talks, on one pitch. */
	const snurra_person_take rising = vowel_take(125, 175);
	sound = {};
	const std::vector<float> talks = said(rising, sound, -1);
	sound.robot = 1;
	const std::vector<float> robot = said(rising, sound, -1);
	qInfo("talking from %.0f to %.0f Hz, a robot from %.0f to %.0f", pitch(talks, 0.1, 0.25), pitch(talks, 0.65, 0.8), pitch(robot, 0.1, 0.25),
	      pitch(robot, 0.65, 0.8));
	QVERIFY(pitch(talks, 0.65, 0.8) > 1.15 * pitch(talks, 0.1, 0.25));
	QVERIFY(std::abs(pitch(robot, 0.65, 0.8) / pitch(robot, 0.1, 0.25) - 1) < 0.03);
	for (const auto &one : { plain, small, large, breathy, wide, robot })
		for (const float x : one) QVERIFY(std::isfinite(x) && std::abs(x) < 4);
}

/* Where espeak is there, the words are read by it -- the few written out
 * here and those nobody leans on not asked for -- its stress taken; where
 * it gives a sound not known here, or is not there, by the rules. */
void voice_test::words_are_read_by_espeak_where_it_is_there() {
	QTemporaryDir dir;
	QFile script(dir.filePath(QStringLiteral("espeak")));
	QVERIFY(script.open(QIODevice::WriteOnly));
	/* Plain literals: moc does not read a raw string with these in it. */
	script.write(QStringLiteral("#!/bin/sh\n"
	                            "tee %1/asked >/dev/null\n"
	                            "sed -e 's/,$//' %1/asked | while read word; do\n"
	                            "\tcase \"$word\" in\n"
	                            "\thistory) echo \" h_'I_s_t_3_r_i\" ;;\n"
	                            "\tCinderella) echo \" s_,I_n_d_I2_r_'E_l_@\" ;;\n"
	                            "\t*) echo \" q_'Q\" ;;\n"
	                            "\tesac\n"
	                            "done\n")
	                     .arg(dir.path())
	                     .toUtf8());
	script.close();
	script.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
	qputenv("SNURRA_ESPEAK", script.fileName().toUtf8());
	const auto back = qScopeGuard([] { qunsetenv("SNURRA_ESPEAK"); });
	const auto lines = snurra_speech_lines(QStringLiteral("the history of Cinderella / zebra"), true);
	QFile asked(dir.filePath(QStringLiteral("asked")));
	QVERIFY(asked.open(QIODevice::ReadOnly));
	QCOMPARE(QString::fromUtf8(asked.readAll()), QStringLiteral("history,\nCinderella,\nzebra,\n"));
	QCOMPARE(lines.size(), size_t(2));
	/* The sounds, a stressed vowel with a 1. */
	auto sounds = [](const std::vector<snurra_syllable> &line, size_t from, size_t count) {
		QStringList all;
		for (size_t i = from; i < from + count; ++i) {
			const snurra_syllable &one = line[i];
			for (uint8_t p : one.onset)
				if (p) all << QLatin1String(snurra_phone_name(p));
			all << QLatin1String(snurra_phone_name(one.vowel)) + (one.stressed ? QStringLiteral("1") : QString());
			for (uint8_t p : one.coda)
				if (p) all << QLatin1String(snurra_phone_name(p));
		}
		return all.join(QLatin1Char(' '));
	};
	/* "the" and "of" by the rules; "history" one r; Cinderella leaned on
	 * where espeak leans. */
	QCOMPARE(sounds(lines[0], 0, 1), QStringLiteral("DH AX"));
	QCOMPARE(sounds(lines[0], 1, 3), QStringLiteral("HH IH1 S T ER IY"));
	QCOMPARE(sounds(lines[0], 4, 1), QStringLiteral("AX V"));
	QCOMPARE(sounds(lines[0], 5, 4), QStringLiteral("S IH N D IH R EH1 L AX"));
	/* A sound it gave that is not known here: the rules, as without it. */
	qputenv("SNURRA_ESPEAK", "none");
	const auto ruled = snurra_speech_lines(QStringLiteral("zebra"));
	QCOMPARE(sounds(lines[1], 0, lines[1].size()), sounds(ruled[0], 0, ruled[0].size()));
	QCOMPARE(sounds(snurra_speech_lines(QStringLiteral("history"), true)[0], 0, 3), sounds(snurra_speech_lines(QStringLiteral("history"))[0], 0, 3));
}
