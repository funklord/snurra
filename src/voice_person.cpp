#include "snurra/voice_person.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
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

/* "en_US-ryan-high" -> "Ryan (US)", "en_US-hfc_male-medium" -> "HFC man
 * (US)", "en_US-libritts_r-medium" -> "LibriTTS-R (US)": a name as it is
 * written, the corpora's as theirs. */
QString caption_of(const QString &name, int number) {
	static const QHash<QString, QString> SAID{ { QStringLiteral("hfc"), QStringLiteral("HFC") }, { QStringLiteral("libritts"), QStringLiteral("LibriTTS") },
		                                   { QStringLiteral("male"), QStringLiteral("man") }, { QStringLiteral("female"), QStringLiteral("woman") } };
	const QStringList parts = name.split(QLatin1Char('-'));
	QStringList words = (parts.size() > 1 ? parts[1] : name).split(QLatin1Char('_'), Qt::SkipEmptyParts);
	QString who;
	for (int i = 0; i < words.size(); ++i) {
		QString one = SAID.value(words[i], words[i]);
		if (one == words[i]) one[0] = one[0].toUpper();
		/* LibriTTS-R: a corpus's letter after it. */
		who += i == 0 ? one : (one.size() == 1 ? QLatin1Char('-') : QLatin1Char(' ')) + one;
	}
	/* Of a model of many, which. */
	if (number > 0) who += QStringLiteral(" %1").arg(number);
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
				one.caption = caption_of(name, speakers > 1 ? i + 1 : 0);
				if (speakers > 1) {
					one.speaker = i * speakers / shown;
					one.word += ':' + QByteArray::number(one.speaker);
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
	QString said = QString::fromUtf8(IPA[syllable.vowel < SNURRA_PHONES ? syllable.vowel : uint8_t(SNURRA_PH_AX)]);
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
	if (take.rate <= 0) {
		why = QStringLiteral("Piper told no rate");
		return false;
	}
	snurra_person_mark(take);
	qCInfo(person_log, "%s said %d syllables in %.1f s of sound, at %.0f Hz of its own", voice.word.constData(), int(count), double(samples) / take.rate, double(take.own_hz));
	return true;
}

void snurra_person_mark(snurra_person_take &take) {
	take.marks.clear();
	take.own_hz = 0;
	const std::vector<float> &x = take.audio;
	const int rate = take.rate;
	if (rate <= 0 || x.size() < size_t(rate / 10)) return;
	const int hop = rate / 200, wide = rate * 3 / 100;
	const int shortest = rate / 400, longest = rate / 60;
	float loudest = 0;
	for (float v : x) loudest = std::max(loudest, std::abs(v));
	const size_t frames = (x.size() - size_t(wide + longest)) / size_t(hop);
	/* Each frame's period, 0 where it is not voiced. */
	std::vector<int> period(frames, 0);
	std::vector<double> r(size_t(longest + 1), 0);
	for (size_t f = 0; f < frames; ++f) {
		const float *w = x.data() + f * size_t(hop);
		double energy = 0;
		for (int n = 0; n < wide; ++n) energy += double(w[n]) * w[n];
		if (std::sqrt(energy / wide) < 0.03 * loudest) continue;
		double best = 0;
		for (int lag = shortest; lag <= longest; ++lag) {
			double sum = 0, there = 0;
			for (int n = 0; n < wide; ++n) {
				sum += double(w[n]) * w[n + lag];
				there += double(w[n + lag]) * w[n + lag];
			}
			r[size_t(lag)] = sum / std::sqrt(std::max(1e-12, energy * there));
			best = std::max(best, r[size_t(lag)]);
		}
		if (best < 0.5) continue;
		/* The first peak nearly as high as the highest: not an octave
		 * under it. */
		for (int lag = shortest + 1; lag < longest; ++lag)
			if (r[size_t(lag)] >= 0.85 * best && r[size_t(lag)] >= r[size_t(lag - 1)] && r[size_t(lag)] >= r[size_t(lag + 1)]) {
				period[f] = lag;
				break;
			}
	}
	/* A lone frame's guess evened out by its neighbours'. */
	std::vector<int> even = period;
	for (size_t f = 2; f + 2 < frames; ++f) {
		std::array<int, 5> around{ period[f - 2], period[f - 1], period[f], period[f + 1], period[f + 2] };
		if (std::count(around.begin(), around.end(), 0) > 2 || !period[f]) continue;
		std::sort(around.begin(), around.end());
		even[f] = around[size_t(2 + std::count(around.begin(), around.end(), 0) / 2)];
	}
	auto period_at = [&](int64_t at) {
		const int64_t f = (at - wide / 2) / hop;
		return f >= 0 && size_t(f) < frames ? even[size_t(f)] : 0;
	};
	std::vector<int> heard;
	for (int64_t at = wide / 2; at + longest < int64_t(x.size());) {
		const int p = period_at(at);
		if (!p) {
			at += hop;
			continue;
		}
		/* A run begun on the highest peak of its first period, and each
		 * mark after on the highest near a period on. */
		int64_t mark = at;
		for (int64_t n = at; n < at + p; ++n)
			if (x[size_t(n)] > x[size_t(mark)]) mark = n;
		while (true) {
			take.marks.push_back(int32_t(mark));
			const int q = period_at(mark);
			if (!q) break;
			heard.push_back(q);
			const int64_t guess = mark + q, reach = q / 5;
			if (guess + reach >= int64_t(x.size())) break;
			int64_t best = guess;
			for (int64_t n = guess - reach; n <= guess + reach; ++n)
				if (x[size_t(n)] > x[size_t(best)]) best = n;
			mark = best;
		}
		at = mark + hop;
	}
	if (!heard.empty()) {
		std::nth_element(heard.begin(), heard.begin() + long(heard.size() / 2), heard.end());
		take.own_hz = float(rate) / float(heard[heard.size() / 2]);
	}
	qCDebug(person_log, "%d periods marked, the voice's own pitch %.0f Hz", int(take.marks.size()), double(take.own_hz));
}

/* ---- the callback's ---- */

void snurra_person_player::say(const snurra_person_take *take, size_t syllable, double lead, double seconds, float velocity, float note, float vibrato,
                                const float *up) {
	if (!take || !take->has(syllable) || take->rate <= 0) return;
	for (one_t &one : m_ones)
		if (one.take && !one.fading) one.fading = true;
	one_t &one = m_ones[size_t(m_next)];
	m_next = (m_next + 1) % AT_ONCE;
	const snurra_person_take::place_t &place = take->places[syllable];
	const double rate = take->rate;
	one = one_t{};
	one.take = take;
	/* Its consonants hurried where there is not time for them: begun
	 * that far into them. */
	one.at = double(place.vowel) - std::max(0.0, lead) * rate;
	one.start = std::max<int64_t>(place.start, int64_t(std::floor(std::max(one.at, 0.0))));
	if (one.at > double(place.start)) one.start = int64_t(one.at);
	one.vowel = place.vowel;
	/* On the note, in the octave nearest the voice's own. */
	if (note >= 0 && take->own_hz > 0) {
		double hz = 440.0 * std::pow(2.0, (note - 69) / 12.0);
		hz *= std::pow(2.0, std::round(std::log2(take->own_hz / hz)));
		one.hz = float(hz);
		one.vibrato = vibrato;
		for (int i = 0; up && i < 2; ++i)
			if (up[i] > 0) one.over[size_t(1 + i)] = std::pow(2.0f, up[i] / 12);
	}
	one.over[0] = 1;
	/* Held longer than it was said: its vowel's periods laid down again,
	 * up to four times as long. */
	const double wanted = std::max(0.05, seconds) * rate, said = double(place.end - place.vowel);
	const auto first = std::lower_bound(take->marks.begin(), take->marks.end(), int32_t(place.vowel));
	const bool voiced = first != take->marks.end() && *first < place.end;
	if (voiced && wanted > 1.1 * said) one.slower = std::max(0.25, said / wanted);
	const int64_t told = place.vowel + int64_t(one.slower < 1 ? said : wanted);
	one.end = std::min<int64_t>({ told, place.end + int64_t(0.04 * rate), int64_t(take->audio.size()) - 1 });
	one.gain = velocity;
}

void snurra_person_player::hush() {
	m_hz = 0;
	for (one_t &one : m_ones)
		if (one.take) one.fading = true;
}

bool snurra_person_player::sounding() const {
	return std::any_of(m_ones.begin(), m_ones.end(), [](const one_t &one) { return one.take != nullptr; });
}

void snurra_person_player::render_add(float *out, int frames, int rate, const snurra_person_sound &sound) {
	if (rate <= 0) return;
	const float robot = std::clamp(sound.robot, 0.0f, 1.0f), breath = std::clamp(sound.breath, 0.0f, 1.0f);
	/* A throat's size moves its resonances and not its pitch: each period
	 * read faster or slower, and laid down as often as before. */
	const double size = std::pow(1.35, double(std::clamp(sound.size, -1.0f, 1.0f)));
	const float high = std::pow(5.0f, std::clamp(sound.bright, 0.0f, 1.0f) * 2 - 1);
	/* Brighter and no louder: real voices came out twice as loud without. */
	const float calm = high > 1 ? 1 / std::sqrt(high) : 1;
	const float under = 1 - std::exp(-2 * float(M_PI) * 1000 / float(rate));
	const double glide_s = double((1 - robot) * sound.glide * sound.glide) * 0.2 + 0.002;
	const double slide = 1 - std::exp(-1.0 / (glide_s * rate));
	const float width = std::clamp(sound.width, 0.0f, 1.0f);
	auto random = [this] {
		m_random = m_random * 1664525u + 1013904223u;
		return float(m_random >> 8) / float(1 << 24);
	};
	for (one_t &one : m_ones) {
		if (!one.take) continue;
		const std::vector<float> &audio = one.take->audio;
		const std::vector<int32_t> &marks = one.take->marks;
		const double own = one.take->rate;
		const double step = own / rate;
		const double fade_in = 0.004 * own, fade_out = 0.015 * own;
		const double let_go = 1.0 / (0.012 * rate);
		const float gain = 0.8f * sound.level * one.gain;
		const float ease = 1 - std::exp(-1.0f / (0.003f * float(rate)));
		const bool moved = one.hz > 0 || one.slower < 1 || robot > 0 || breath > 0 || std::abs(size - 1) > 1e-3;
		const int together = int(std::count_if(one.over.begin(), one.over.end(), [](float over) { return over > 0; }));
		auto read = [&audio](double at) {
			if (at < 0 || at >= double(audio.size() - 1)) return 0.0f;
			const size_t k = size_t(at);
			return audio[k] + (audio[k + 1] - audio[k]) * float(at - double(k));
		};
		for (int i = 0; i < frames; ++i) {
			if (one.fading) {
				one.gone += let_go;
				if (one.gone >= 1) break;
			}
			if (one.at < double(one.start)) {
				one.at += step;
				continue;
			}
			if (one.at >= double(one.end - 1)) {
				one.gone = 1;
				break;
			}
			/* Between two marks a period apart, it is voiced; looked at a
			 * period ahead, where the next grain is taken from. */
			auto around = [&marks, own](double x, double &period, double &nearest) {
				const auto after = std::upper_bound(marks.begin(), marks.end(), int32_t(x));
				if (after == marks.begin() || after == marks.end()) return false;
				const double before = *(after - 1), next = *after;
				period = next - before;
				nearest = x - before < next - x ? before : next;
				return period < own / 55;
			};
			double period = 0, mark = 0;
			const bool here = moved && around(one.at, period, mark);
			const bool voiced = moved && around(one.at + (here ? period : own / 120), period, mark);
			one.periods += ((voiced ? 1.0f : 0.0f) - one.periods) * ease;
			float left = read(one.at) * (1 - one.periods), right = left;
			if (moved) {
				/* From the note before to this one, as the formant voice. */
				if (one.hz > 0 && !one.fading) m_hz = m_hz > 0 ? m_hz * std::pow(one.hz / m_hz, slide) : one.hz;
				double hz = one.hz > 0 ? (one.fading ? one.hz : m_hz) : 0;
				/* Talking, a robot's pitch is drawn to one. */
				if (hz <= 0 && robot > 0 && voiced && one.take->own_hz > 0) hz = own / period * std::pow(one.take->own_hz * period / own, robot);
				if (robot > 0 && voiced) {
					one.held_for -= 1.0 / rate;
					if (one.held_mark < 0 || one.held_for <= 0) {
						one.held_mark = mark;
						one.held_period = period;
						one.held_for = 0.022 * robot;
					}
					mark = one.held_mark;
					period = one.held_period;
				} else one.held_mark = -1;
				if (one.hz > 0 && one.vibrato > 0) {
					const double deep = one.vibrato * (1 - robot) * std::clamp((one.since - 0.15) / 0.2, 0.0, 1.0);
					hz *= std::pow(2.0, deep * std::sin(2 * M_PI * 5.5 * one.since) / 12);
				}
				/* As loud with its parts as without. */
				const float even = one.periods / std::sqrt(1 + 0.49f * float(std::max(0, together - 1)));
				int nth = 0;
				for (size_t part = 0; part < size_t(one_t::PARTS); ++part) {
					if (one.over[part] <= 0) continue;
					float sum = 0;
					double &till = one.till[part];
					till -= step;
					if (voiced && till <= 0) {
						const double laid = hz > 0 ? own / (hz * one.over[part]) : period;
						/* The mark a period ahead, so its centre sounds when
						 * it would have: what is heard is what was said
						 * then. */
						for (grain_t &grain : one.grains[part])
							if (!grain.on) {
								grain = { mark, -period / size, float(period), float(laid / period * size), true };
								break;
							}
						till += laid;
					} else if (!voiced) till = std::max(0.0, till);
					for (grain_t &grain : one.grains[part]) {
						if (!grain.on) continue;
						const double far = grain.off * size;
						if (far >= double(grain.half)) {
							grain.on = false;
							continue;
						}
						const float window = far <= -double(grain.half) ? 0.0f : 0.5f + 0.5f * std::cos(float(M_PI) * float(far) / grain.half);
						sum += grain.gain * window * read(grain.centre + far) * (part ? 0.7f : 1.0f);
						grain.off += step;
					}
					/* The note in the middle, its parts beside it. */
					const float pan = part && together > 1 ? (float(nth) / float(together - 1) * 2 - 1) * width : 0;
					++nth;
					sum *= even * (1 - 0.5f * breath);
					left += sum * std::min(1.0f, 1 - pan);
					right += sum * std::min(1.0f, 1 + pan);
				}
				/* Breath: half periods of what is being said, four to a
				 * period at random, as often turned over as not -- a hiss
				 * in the shape of the mouth, with no note in it. */
				if (breath > 0) {
					one.wind_till -= step;
					if (voiced && one.wind_till <= 0) {
						for (grain_t &grain : one.wind)
							if (!grain.on) {
								grain = { mark + (random() - 0.5) * period, -period / 2 / size, float(period / 2), random() < 0.5f ? -0.8f : 0.8f, true };
								break;
							}
						one.wind_till = period * 0.5 * double(random());
					}
					float sum = 0;
					for (grain_t &grain : one.wind) {
						if (!grain.on) continue;
						const double far = grain.off * size;
						if (far >= double(grain.half)) {
							grain.on = false;
							continue;
						}
						sum += grain.gain * (0.5f + 0.5f * std::cos(float(M_PI) * float(far) / grain.half)) * read(grain.centre + far);
						grain.off += step;
					}
					left += sum * one.periods * breath;
					right += sum * one.periods * breath;
				}
			}
			one.low[0] += (left - one.low[0]) * under;
			one.low[1] += (right - one.low[1]) * under;
			left = (one.low[0] + (left - one.low[0]) * high) * calm;
			right = (one.low[1] + (right - one.low[1]) * high) * calm;
			const double in = (one.at - double(one.start)) / fade_in, until = (double(one.end) - one.at) / fade_out;
			const float loud = float(std::min({ 1.0, in, until, 1 - one.gone })) * gain;
			out[2 * i] += left * loud;
			out[2 * i + 1] += right * loud;
			if (one.at >= double(one.vowel)) one.since += 1.0 / rate;
			one.at += step * (here && one.at >= double(one.vowel) ? one.slower : 1);
		}
		if (one.gone >= 1) one = one_t{};
	}
}
