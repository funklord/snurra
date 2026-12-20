#include "snurra/voice_person.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QProcess>
#include <QStandardPaths>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <deque>
#include <mutex>

Q_LOGGING_CATEGORY(person_log, "snurra.follower.voice.person", QtInfoMsg)

namespace {
/*
 * Run by Piper's own interpreter: reads what to say as one line of JSON,
 * writes one line of JSON -- the rate, the samples, each syllable's place --
 * and then the samples, 32-bit floats. Each sound is followed by Piper's
 * pad, as its own phonemizer does, and the samples each id took are summed
 * into the syllable it is of.
 */
const char *const HELPER = R"PY(
import json, sys
import numpy as np
from piper_tts import PiperVoice
from piper_tts.voice import SynthesisConfig

asked = json.loads(sys.stdin.buffer.readline().decode("utf-8"))
voice = PiperVoice.load(asked["model"], include_alignments=True)
speaker = asked.get("speaker", -1)
config = SynthesisConfig(speaker_id=None if speaker < 0 else speaker, length_scale=asked.get("length", 1.0))
ids_of = voice.config.phoneme_id_map
pad = list(ids_of["_"])
stress = ("\u02c8", "\u02cc")
out, places, total = [], [], 0
for line in asked["lines"]:
    ids, owner, vowel = list(ids_of["^"]) + pad, [-1] * (1 + len(pad)), [False] * (1 + len(pad))
    def put(symbols, n, is_vowel):
        for ch in symbols:
            if ch not in ids_of:
                continue
            for i in list(ids_of[ch]) + pad:
                ids.append(i)
                owner.append(n)
                vowel.append(is_vowel and ch not in stress)
    for n, syllable in enumerate(line["syllables"]):
        for k, sound in enumerate(syllable["sounds"]):
            put(sound, n, k == syllable["vowel"])
        if syllable.get("ends_word"):
            put(" ", -1, False)
    put(line.get("close", "."), -1, False)
    ids += list(ids_of["$"])
    owner.append(-1)
    vowel.append(False)
    made = voice.phoneme_ids_to_audio(ids, config, include_alignments=True)
    if not isinstance(made, tuple) or made[1] is None or len(made[1]) != len(ids):
        sys.stderr.write("this voice tells no alignments\n")
        sys.exit(3)
    audio, samples = made
    audio = np.clip(audio, -1, 1).astype(np.float32)
    spans = [[-1, -1, -1] for _ in line["syllables"]]
    at = 0
    for i, n in enumerate(owner):
        width = int(samples[i])
        if n >= 0:
            if spans[n][0] < 0:
                spans[n][0] = total + at
            if vowel[i] and spans[n][1] < 0:
                spans[n][1] = total + at
            spans[n][2] = total + at + width
        at += width
    places += spans
    out.append(audio)
    total += len(audio)
sys.stdout.buffer.write((json.dumps({"rate": voice.config.sample_rate, "samples": total, "places": places}) + "\n").encode())
for audio in out:
    sys.stdout.buffer.write(audio.tobytes())
sys.stdout.buffer.flush()
)PY";

/* The ARPABET as espeak writes it in English, in the order of snurra_phone;
 * a stressed AH and ER are a strong vowel, unstressed a weak one. */
const char *const IPA[SNURRA_PHONES] = {
	"",
	"ɑː", "æ", "ʌ", "ɔː", "ə", "ɛ", "ɜː", "ɪ", "iː", "ʊ", "uː",
	"aʊ", "aɪ", "eɪ", "oʊ", "ɔɪ",
	"b", "d", "ɡ", "p", "t", "k", "tʃ", "dʒ",
	"f", "v", "θ", "ð", "s", "z", "ʃ", "ʒ", "h",
	"m", "n", "ŋ", "l", "ɹ", "w", "j",
};

QString home_piper() { return QDir::homePath() + QStringLiteral("/.local/share/piper"); }

/* "en_US-ryan-high" -> "Ryan (US)"; "en_US-libritts_r-medium" -> "Libritts R (US)". */
QString caption_of(const QString &name) {
	const QStringList parts = name.split(QLatin1Char('-'));
	QString who = parts.size() > 1 ? parts[1] : name;
	QStringList words = who.split(QLatin1Char('_'), Qt::SkipEmptyParts);
	for (QString &one : words) one[0] = one[0].toUpper();
	who = words.join(QLatin1Char(' '));
	const QString country = parts[0].section(QLatin1Char('_'), 1);
	return country.isEmpty() ? who : QStringLiteral("%1 (%2)").arg(who, country);
}

std::vector<snurra_person_voice> look() {
	std::vector<snurra_person_voice> found;
	if (snurra_person_python().isEmpty()) {
		qCDebug(person_log, "no Piper found: only the voices made here");
		return found;
	}
	/* Where it is said, there only. */
	QStringList dirs = qEnvironmentVariable("SNURRA_PIPER_VOICES").split(QLatin1Char(':'), Qt::SkipEmptyParts);
	if (dirs.isEmpty()) dirs << home_piper() + QStringLiteral("/voices") << QStringLiteral("/usr/share/piper-voices") << QStringLiteral("/usr/local/share/piper-voices");
	for (const QString &dir : dirs) {
		const QStringList models = QDir(dir).entryList({ QStringLiteral("*.onnx") }, QDir::Files, QDir::Name);
		for (const QString &file : models) {
			const QString model = QDir(dir).filePath(file);
			QFile config(model + QStringLiteral(".json"));
			if (!config.open(QIODevice::ReadOnly)) {
				qCInfo(person_log, "Piper voice %s left out: no %s.json beside it", qPrintable(model), qPrintable(file));
				continue;
			}
			const QJsonObject about = QJsonDocument::fromJson(config.readAll()).object();
			const QString name = QFileInfo(file).completeBaseName();
			const QString language = about.value(QStringLiteral("language")).toObject().value(QStringLiteral("code")).toString(name.section(QLatin1Char('-'), 0, 0));
			/* Our sounds are English's. */
			if (!language.startsWith(QLatin1String("en"))) {
				qCDebug(person_log, "Piper voice %s left out: it speaks %s, and the words are read as English", qPrintable(name), qPrintable(language));
				continue;
			}
			if (std::any_of(found.begin(), found.end(), [&](const snurra_person_voice &one) { return one.word == "piper:" + name.toUtf8(); })) continue;
			const int speakers = about.value(QStringLiteral("num_speakers")).toInt(1);
			/* Of a model of hundreds, eight across them. */
			const int shown = std::min(8, std::max(1, speakers));
			for (int i = 0; i < shown; ++i) {
				snurra_person_voice one;
				one.model = model;
				one.word = "piper:" + name.toUtf8();
				one.caption = caption_of(name);
				if (speakers > 1) {
					one.speaker = i * speakers / shown;
					one.word += ':' + QByteArray::number(one.speaker);
					one.caption += QStringLiteral(" %1").arg(i + 1);
				}
				found.push_back(one);
			}
		}
	}
	qCInfo(person_log, "%d voices of Piper's found", int(found.size()));
	return found;
}
}

QString snurra_person_python() {
	const QString asked = qEnvironmentVariable("SNURRA_PIPER_PYTHON");
	if (!asked.isEmpty()) return QFileInfo(asked).isExecutable() ? asked : QString();
	const QString own = home_piper() + QStringLiteral("/bin/python3");
	if (QFileInfo(own).isExecutable()) return own;
	QString piper = QStandardPaths::findExecutable(QStringLiteral("piper"));
	if (piper.isEmpty()) piper = QStandardPaths::findExecutable(QStringLiteral("piper"), { QDir::homePath() + QStringLiteral("/.local/bin") });
	QFile script(piper);
	if (piper.isEmpty() || !script.open(QIODevice::ReadOnly)) return QString();
	const QByteArray first = script.readLine(4096).trimmed();
	if (!first.startsWith("#!")) return QString();
	const QString interpreter = QString::fromLocal8Bit(first.mid(2)).trimmed().section(QLatin1Char(' '), 0, 0);
	return QFileInfo(interpreter).isExecutable() ? interpreter : QString();
}

/* Looked for again only where where to look has changed -- a test's --
 * and what was found before kept, for a panel may still name it. */
const std::vector<snurra_person_voice> &snurra_person_voices() {
	static std::mutex lock;
	static std::deque<std::pair<QString, std::vector<snurra_person_voice>>> found;
	const QString where = qEnvironmentVariable("SNURRA_PIPER_PYTHON") + QLatin1Char('\n') + qEnvironmentVariable("SNURRA_PIPER_VOICES");
	std::lock_guard<std::mutex> hold(lock);
	if (found.empty() || found.back().first != where) found.emplace_back(where, look());
	return found.back().second;
}

const snurra_person_voice *snurra_person_voice_named(const QByteArray &word) {
	for (const snurra_person_voice &one : snurra_person_voices())
		if (one.word == word) return &one;
	return nullptr;
}

std::vector<QString> snurra_person_phones(const snurra_syllable &syllable, int &vowel) {
	std::vector<QString> sounds;
	for (uint8_t phone : syllable.onset)
		if (phone) sounds.push_back(QString::fromUtf8(IPA[phone < SNURRA_PHONES ? phone : 0]));
	vowel = int(sounds.size());
	QString said = QString::fromUtf8(IPA[syllable.vowel < SNURRA_PHONES ? syllable.vowel : SNURRA_PH_AX]);
	if (!syllable.stressed && syllable.vowel == SNURRA_PH_AH) said = QStringLiteral("ə");
	else if (!syllable.stressed && syllable.vowel == SNURRA_PH_ER) said = QStringLiteral("ɚ");
	sounds.push_back((syllable.stressed ? QStringLiteral("ˈ") : QString()) + said);
	for (uint8_t phone : syllable.coda)
		if (phone) sounds.push_back(QString::fromUtf8(IPA[phone < SNURRA_PHONES ? phone : 0]));
	return sounds;
}

bool snurra_person_say(const snurra_person_voice &voice, const std::vector<std::vector<snurra_syllable>> &lines, snurra_person_take &take, QString &why,
                       const std::atomic<bool> *stop) {
	const QString python = snurra_person_python();
	if (python.isEmpty()) {
		why = QStringLiteral("Piper is not installed");
		return false;
	}
	QJsonArray all;
	size_t count = 0;
	for (const std::vector<snurra_syllable> &line : lines) {
		QJsonArray syllables;
		for (const snurra_syllable &one : line) {
			int vowel = 0;
			QJsonArray sounds;
			for (const QString &sound : snurra_person_phones(one, vowel)) sounds.append(sound);
			syllables.append(QJsonObject{ { QStringLiteral("sounds"), sounds }, { QStringLiteral("vowel"), vowel }, { QStringLiteral("ends_word"), one.ends_word } });
		}
		count += line.size();
		const bool asks = !line.empty() && line.back().asks;
		all.append(QJsonObject{ { QStringLiteral("syllables"), syllables }, { QStringLiteral("close"), asks ? QStringLiteral("?") : QStringLiteral(".") } });
	}
	const QJsonObject asked{ { QStringLiteral("model"), voice.model }, { QStringLiteral("speaker"), voice.speaker }, { QStringLiteral("lines"), all } };

	QProcess piper;
	piper.start(python, { QStringLiteral("-I"), QStringLiteral("-c"), QString::fromLatin1(HELPER) });
	if (!piper.waitForStarted(10000)) {
		why = QStringLiteral("Piper's interpreter %1 did not start: %2").arg(python, piper.errorString());
		return false;
	}
	piper.write(QJsonDocument(asked).toJson(QJsonDocument::Compact) + '\n');
	piper.closeWriteChannel();
	QByteArray said;
	/* Loading a voice takes some seconds, saying a minute of text a few
	 * more: two minutes is plenty. */
	for (int waited = 0; piper.state() != QProcess::NotRunning; waited += 100) {
		if ((stop && stop->load()) || waited > 120000) {
			piper.kill();
			piper.waitForFinished(2000);
			why = stop && stop->load() ? QStringLiteral("no longer wanted") : QStringLiteral("Piper took over two minutes");
			return false;
		}
		piper.waitForFinished(100);
		said += piper.readAllStandardOutput();
	}
	said += piper.readAllStandardOutput();
	if (piper.exitStatus() != QProcess::NormalExit || piper.exitCode() != 0) {
		why = QStringLiteral("Piper failed (%1): %2").arg(piper.exitCode()).arg(QString::fromUtf8(piper.readAllStandardError().right(400)).trimmed());
		return false;
	}
	const qsizetype head_ends = said.indexOf('\n');
	const QJsonObject head = QJsonDocument::fromJson(said.left(std::max<qsizetype>(0, head_ends))).object();
	const int64_t samples = head.value(QStringLiteral("samples")).toInteger(-1);
	const QJsonArray places = head.value(QStringLiteral("places")).toArray();
	if (head_ends < 0 || samples < 0 || said.size() - head_ends - 1 != samples * 4 || size_t(places.size()) != count) {
		why = QStringLiteral("Piper's answer was not understood: %1 bytes, %2 places for %3 syllables").arg(said.size()).arg(places.size()).arg(count);
		return false;
	}
	take.rate = head.value(QStringLiteral("rate")).toInt();
	take.audio.resize(size_t(samples));
	std::memcpy(take.audio.data(), said.constData() + head_ends + 1, size_t(samples) * 4);
	take.places.clear();
	for (const QJsonValue &one : places) {
		const QJsonArray at = one.toArray();
		snurra_person_take::place_t place;
		place.start = at.at(0).toInteger(-1);
		place.vowel = at.at(1).toInteger(-1);
		place.end = at.at(2).toInteger(-1);
		if (place.start < 0 || place.end > samples || place.vowel > place.end) place = {};
		take.places.push_back(place);
	}
	qCInfo(person_log, "%s said %d syllables in %.1f s of sound", voice.word.constData(), int(count), double(samples) / std::max(1, take.rate));
	return take.rate > 0;
}

/* ---- the callback's ---- */

void snurra_person_player::say(const snurra_person_take *take, size_t syllable, double lead, double seconds, float velocity) {
	if (!take || !take->has(syllable) || take->rate <= 0) return;
	for (one_t &one : m_ones)
		if (one.take && !one.fading) one.fading = true;
	one_t &one = m_ones[size_t(m_next)];
	m_next = (m_next + 1) % AT_ONCE;
	const snurra_person_take::place_t &place = take->places[syllable];
	const double rate = take->rate;
	one.take = take;
	/* Its consonants hurried where there is not time for them: begun
	 * that far into them. */
	one.at = double(place.vowel) - std::max(0.0, lead) * rate;
	one.start = std::max<int64_t>(place.start, int64_t(std::floor(std::max(one.at, 0.0))));
	if (one.at > double(place.start)) one.start = int64_t(one.at);
	/* To its own end and a breath after it, or where the next is coming. */
	const int64_t told = place.vowel + int64_t(std::max(0.05, seconds) * rate);
	one.end = std::min<int64_t>({ told, place.end + int64_t(0.04 * rate), int64_t(take->audio.size()) });
	one.gain = velocity;
	one.gone = 0;
	one.fading = false;
}

void snurra_person_player::hush() {
	for (one_t &one : m_ones)
		if (one.take) one.fading = true;
}

bool snurra_person_player::sounding() const {
	return std::any_of(m_ones.begin(), m_ones.end(), [](const one_t &one) { return one.take != nullptr; });
}

void snurra_person_player::render_add(float *out, int frames, int rate, float level) {
	if (rate <= 0) return;
	for (one_t &one : m_ones) {
		if (!one.take) continue;
		const std::vector<float> &audio = one.take->audio;
		const double step = double(one.take->rate) / rate;
		const double fade_in = 0.004 * one.take->rate, fade_out = 0.015 * one.take->rate;
		const double let_go = 1.0 / (0.012 * rate);
		const float gain = 0.8f * level * one.gain;
		for (int i = 0; i < frames; ++i, one.at += step) {
			if (one.fading) {
				one.gone += let_go;
				if (one.gone >= 1) break;
			}
			if (one.at < double(one.start)) continue;
			if (one.at >= double(one.end - 1)) {
				one.gone = 1;
				break;
			}
			const size_t k = size_t(one.at);
			const float frac = float(one.at - double(k));
			float v = audio[k] + (audio[k + 1] - audio[k]) * frac;
			const double in = (one.at - double(one.start)) / fade_in, left = (double(one.end) - one.at) / fade_out;
			v *= float(std::min({ 1.0, in, left, 1 - one.gone })) * gain;
			out[2 * i] += v;
			out[2 * i + 1] += v;
		}
		if (one.gone >= 1) one = one_t{};
	}
}
