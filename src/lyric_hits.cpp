#include "snurra/lyric_hits.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QSaveFile>

#include <algorithm>
#include <cmath>
#include <memory>

#include "snurra/beside.h"
#include "snurra/source.h"
#ifdef CONFIG_SNURRA_STEMS
#include "snurra/separate.h"
#endif

Q_LOGGING_CATEGORY(lyric_hits_log, "snurra.lyrics.hits", QtInfoMsg)

namespace {
/* What finds the hits; raised, they are heard again. */
constexpr int HITS_VERSION = 1;
constexpr int RATE = 22050, HOP = 110;   /* 5 ms */
constexpr double HOP_S = double(HOP) / RATE;
/* A rise of so much within 60 ms is an attack, no two nearer than 90 ms,
 * and nothing so far under the loud of the voice: that is what leaked. */
constexpr float RISE_DB = 5, QUIET_DB = 26;
constexpr int RISE_HOPS = 12, APART_HOPS = 18, PEAK_HOPS = 24;
/* Sung before its word is said to begin, by a file's times. */
constexpr int64_t EARLY_US = 80000;
/* A syllable, spoken. */
constexpr int64_t SPOKEN_US = 250000;
constexpr size_t MOST_HITS = 8;

bool vowel(QChar c) {
	static const QString VOWELS = QStringLiteral("aeiouy\u00e5\u00e4\u00f6\u00e6\u00f8\u00fc");
	const QChar plain = c.toLower().decomposition().isEmpty() ? c.toLower() : c.toLower().decomposition().at(0);
	return VOWELS.contains(c.toLower()) || VOWELS.contains(plain);
}

double rounded(double value, double to) { return std::round(value * to) / to; }
snurra_form seconds(int64_t us) { return snurra_form::number(rounded(double(us) / 1e6, 1000)); }
int64_t us_of(const snurra_form &form) { return std::llround(std::clamp(form.to_number(), 0.0, 1e6) * 1e6); }

/* The words of a line that has only its text, by its syllables, over as
 * much of it as so many would take. */
void spread_words(snurra_lyric_line &line, const std::vector<snurra_attack> &attacks) {
	const QStringList words = line.text.split(QLatin1Char(' '), Qt::SkipEmptyParts);
	std::vector<double> parts;
	double all = 0;
	for (const QString &word : words) {
		parts.push_back(double(snurra_syllables_of(word).size()) + 0.35);
		all += parts.back();
	}
	if (words.isEmpty() || line.end_us <= line.start_us) return;
	constexpr double SLOWEST_US = 480000;   /* a syllable; a line held on for its gap is not sung through it */
	const double each = std::min(SLOWEST_US, double(line.end_us - line.start_us) / all);
	double at = double(line.start_us);
	for (int i = 0; i < words.size(); ++i) {
		int64_t start = int64_t(at);
		at += parts[size_t(i)] * each;
		/* To the attack nearest, within half a syllable. */
		int64_t nearest = -1;
		for (const snurra_attack &one : attacks)
			if (std::llabs(one.at_us - start) <= int64_t(each / 2) && (nearest < 0 || std::llabs(one.at_us - start) < std::llabs(nearest - start))) nearest = one.at_us;
		if (nearest >= 0) start = nearest;
		if (!line.words.empty()) {
			start = std::max(start, line.words.back().start_us + 40000);
			line.words.back().end_us = start;
		}
		line.words.push_back({ start, std::max(int64_t(at), start + 40000), words[i], {} });
	}
}

QString stems_of(const QString &track) {
#ifdef CONFIG_SNURRA_STEMS
	if (!QFileInfo(track).isFile()) return {};
	return snurra_stem_names(track).isEmpty() ? snurra_separation::kept(track) : track;
#else
	(void)track;
	return {};
#endif
}

/* What the hits are of: the words and times shown, and what heard them. */
QString mark_of(const snurra_lyrics &lyrics) {
	return QString::fromLatin1(QCryptographicHash::hash("hits " + QByteArray::number(HITS_VERSION) + '\n' + snurra_write_lrc(lyrics), QCryptographicHash::Sha1).toHex().left(16));
}

QString kept_file(const QString &track) {
	const QFileInfo lrc(snurra_lyrics_kept_file(track));
	return lrc.absolutePath() + QLatin1Char('/') + lrc.completeBaseName() + QStringLiteral(".hits");
}

/* Those heard before, in the cache or the tune's own notes. */
bool kept_hits(const QString &track, const QString &mark, snurra_lyrics &lyrics) {
	QByteArray bytes;
	if (QFile file(kept_file(track)); file.open(QIODevice::ReadOnly)) bytes = file.read(SNURRA_SEXPR_LARGEST);
	for (const bool notes : { false, true }) {
		if (notes) bytes = snurra_read_lyrics_beside(track);
		if (bytes.isEmpty()) continue;
		snurra_form form;
		QString why, of;
		if (!snurra_read_form(bytes, form, why)) {
			qCWarning(lyric_hits_log, "the hits kept of %s could not be read: %s", qUtf8Printable(track), qUtf8Printable(why));
			continue;
		}
		if (snurra_lyrics_of_form(form, lyrics, &of) && of == mark) return true;
	}
	return false;
}
}

std::vector<int> snurra_syllables_of(const QString &word) {
	std::vector<int> begins{ 0 };
	bool in_vowel = false;
	int vowels = 0, last_vowel_end = 0;
	for (int i = 0; i < word.size(); ++i) {
		const bool now = vowel(word[i]);
		if (now && !in_vowel) {
			/* An e alone at the end is not sung: "come", "love". */
			const bool silent = vowels > 0 && word[i].toLower() == QLatin1Char('e') && [&] {
				for (int j = i + 1; j < word.size(); ++j)
					if (word[j].isLetter()) return false;
				return true;
			}();
			if (!silent && vowels > 0) begins.push_back(std::max(last_vowel_end + (i - last_vowel_end > 1 ? 1 : 0), i - 1 > last_vowel_end ? i - 1 : last_vowel_end));
			if (!silent) ++vowels;
		}
		if (now) last_vowel_end = i + 1;
		in_vowel = now;
	}
	return begins;
}

snurra_lyrics snurra_split_voices(const snurra_lyrics &lyrics) {
	snurra_lyrics split;
	split.voices = lyrics.voices;
	int backing = -1;
	auto backing_voice = [&] {
		if (backing >= 0) return backing;
		if (split.voices.isEmpty()) split.voices << QStringLiteral("lead");
		backing = int(split.voices.indexOf(QStringLiteral("backing")));
		if (backing < 0) {
			backing = int(split.voices.size());
			split.voices << QStringLiteral("backing");
		}
		return backing;
	};
	for (const snurra_lyric_line &line : lyrics.lines) {
		if (line.voice != 0 || !line.text.contains(QLatin1Char('('))) {
			split.lines.push_back(line);
			continue;
		}
		/* Word by word, inside brackets or not; the brackets go. */
		std::vector<snurra_lyric_word> words = line.words;
		const bool timed = !words.empty();
		if (!timed)
			for (const QString &word : line.text.split(QLatin1Char(' '), Qt::SkipEmptyParts)) words.push_back({ 0, 0, word, {} });
		snurra_lyric_line own, others;
		QStringList own_text, others_text;
		int depth = 0, before = 0, first_other = -1, place = 0;
		for (snurra_lyric_word word : words) {
			const bool inside = depth > 0 || word.text.startsWith(QLatin1Char('('));
			depth = std::max(0, depth + int(word.text.count(QLatin1Char('('))) - int(word.text.count(QLatin1Char(')'))));
			if (inside) word.text.remove(QLatin1Char('(')).remove(QLatin1Char(')'));
			++place;
			if (word.text.isEmpty()) continue;
			if (inside && first_other < 0) {
				first_other = place - 1;
				before = int(own_text.size());
			}
			(inside ? others_text : own_text) << word.text;
			if (timed) (inside ? others : own).words.push_back(word);
		}
		if (others_text.isEmpty()) {
			split.lines.push_back(line);
			continue;
		}
		const int64_t length = line.end_us - line.start_us;
		own.start_us = line.start_us;
		own.end_us = line.end_us;
		own.text = own_text.join(QLatin1Char(' '));
		others.voice = backing_voice();
		others.text = others_text.join(QLatin1Char(' '));
		others.start_us = timed ? others.words.front().start_us : line.start_us + length * first_other / std::max<int64_t>(1, int64_t(words.size()));
		others.end_us = timed ? std::max(others.words.back().end_us, others.start_us) : line.end_us;
		if (!own_text.isEmpty()) {
			if (timed) own.end_us = std::max(own.words.back().end_us, own.start_us);
			else if (before == own_text.size()) own.end_us = std::max(own.start_us + 1, others.start_us);   /* all its own before theirs */
			split.lines.push_back(own);
		}
		split.lines.push_back(others);
	}
	std::stable_sort(split.lines.begin(), split.lines.end(), [](const snurra_lyric_line &a, const snurra_lyric_line &b) { return a.start_us < b.start_us; });
	return split;
}

std::vector<snurra_attack> snurra_voice_attacks(snurra_source &vocals, int rate, const std::function<bool()> &stop) {
	std::vector<float> level, block(2 * 8192);
	const int64_t hop = std::max(1, rate * HOP / RATE);
	double sum = 0;
	int64_t in = 0;
	for (int n; (n = vocals.read(block.data(), 8192)) > 0;) {
		if (stop && stop()) return {};
		for (int i = 0; i < n; ++i) {
			const double one = 0.5 * (block[size_t(2 * i)] + block[size_t(2 * i) + 1]);
			sum += one * one;
			if (++in < hop) continue;
			level.push_back(float(10 * std::log10(sum / double(hop) + 1e-10)));
			sum = 0;
			in = 0;
		}
	}
	if (level.size() < 40) return {};
	/* A period of a low voice is two of these: three together are steady. */
	std::vector<float> smooth(level.size());
	for (size_t i = 0; i < level.size(); ++i) {
		const size_t from = i > 0 ? i - 1 : 0, to = std::min(level.size() - 1, i + 1);
		float all = 0;
		for (size_t j = from; j <= to; ++j) all += level[j];
		smooth[i] = all / float(to - from + 1);
	}
	std::vector<float> sorted = smooth;
	const size_t high = size_t(0.97 * double(sorted.size() - 1));
	std::nth_element(sorted.begin(), sorted.begin() + std::ptrdiff_t(high), sorted.end());
	const float loud = sorted[high];
	if (loud < -60) return {};   /* nobody sings */
	const int count = int(smooth.size());
	std::vector<float> rise(smooth.size(), 0.0f);
	for (int i = 1; i < count; ++i) {
		const float floor = loud - QUIET_DB;
		float least = 0;
		for (int j = std::max(0, i - RISE_HOPS); j < i; ++j) least = std::min(least, smooth[size_t(j)]);
		if (smooth[size_t(i)] > floor) rise[size_t(i)] = smooth[size_t(i)] - std::max(floor, least);
	}
	std::vector<snurra_attack> attacks;
	std::vector<float> peaks, rises;
	for (int i = 1; i < count; ++i) {
		const float now = rise[size_t(i)];
		if (now < RISE_DB) continue;
		bool most = true;
		for (int j = std::max(0, i - APART_HOPS); most && j <= std::min(count - 1, i + APART_HOPS); ++j)
			most = j < i ? rise[size_t(j)] < now : rise[size_t(j)] <= now;
		if (!most) continue;
		/* Where it began to rise, rather than where it is loudest. */
		int begun = i;
		while (begun > std::max(1, i - RISE_HOPS) && smooth[size_t(begun - 1)] > smooth[size_t(i)] - 0.7f * now) --begun;
		float peak = smooth[size_t(i)];
		for (int j = i; j < std::min(count, i + PEAK_HOPS); ++j) peak = std::max(peak, smooth[size_t(j)]);
		attacks.push_back({ int64_t(double(begun) * double(hop) / rate * 1e6), 0 });
		peaks.push_back(peak);
		rises.push_back(now);
	}
	if (attacks.empty()) return attacks;
	/* As hard as its own hardest: against how loud those get, not against
	 * the voice's loud, which is of its long notes and is soon passed. */
	sorted = peaks;
	const size_t hard = size_t(std::lround(0.9 * double(sorted.size() - 1)));
	std::nth_element(sorted.begin(), sorted.begin() + std::ptrdiff_t(hard), sorted.end());
	const float hardest = sorted[hard];
	for (size_t k = 0; k < attacks.size(); ++k)
		attacks[k].strength = 0.75f * std::clamp((peaks[k] - (hardest - 20)) / 20, 0.0f, 1.0f) + 0.25f * std::clamp(rises[k] / 20, 0.0f, 1.0f);
	return attacks;
}

void snurra_place_hits(snurra_lyrics &lyrics, const std::vector<snurra_attack> &attacks) {
	for (snurra_lyric_line &line : lyrics.lines) {
		if (line.words.empty()) spread_words(line, attacks);
		for (size_t w = 0; w < line.words.size(); ++w) {
			snurra_lyric_word &word = line.words[w];
			const std::vector<int> syllables = snurra_syllables_of(word.text);
			word.hits.clear();
			const int64_t until = w + 1 < line.words.size() ? std::min(word.end_us, line.words[w + 1].start_us - EARLY_US) : word.end_us;
			std::vector<snurra_attack> in;
			for (const snurra_attack &one : attacks)
				if (one.at_us >= word.start_us - EARLY_US && one.at_us < std::max(until, word.start_us + 1)) in.push_back(one);
			if (in.empty() || in.front().at_us > word.start_us + 150000) {
				/* Slid into: it still begins. As soft as what it is among. */
				float strength = 0.35f;
				if (attacks.empty()) strength = std::min(0.9f, 0.35f + (w == 0 ? 0.3f : 0.0f) + 0.08f * float(std::min<qsizetype>(word.text.size(), 6)) * (word.text.size() > 3 ? 1.0f : 0.0f));
				in.insert(in.begin(), { word.start_us, strength });
				/* Nothing heard to go by: its syllables as long as each other,
				 * and no longer than spoken: what is held is the last. */
				const int64_t each = std::min((word.end_us - word.start_us) / int64_t(syllables.size()), SPOKEN_US);
				if (attacks.empty())
					for (size_t s = 1; s < syllables.size(); ++s) in.push_back({ word.start_us + each * int64_t(s), 0.6f * strength });
			}
			/* Too many for its letters: the softest go. */
			while (in.size() > MOST_HITS) in.erase(std::min_element(in.begin() + 1, in.end(), [](const snurra_attack &a, const snurra_attack &b) { return a.strength < b.strength; }));
			for (size_t i = 0; i < in.size(); ++i)
				word.hits.push_back({ in[i].at_us, std::clamp(in[i].strength, 0.0f, 1.0f), syllables[std::min(i, syllables.size() - 1)] });
		}
	}
}

snurra_form snurra_lyrics_form(const snurra_lyrics &lyrics, const QString &of) {
	snurra_form all = snurra_form::named(QStringLiteral("lyrics"));
	if (!of.isEmpty()) all.items.push_back(snurra_form::named(QStringLiteral("of"), { snurra_form::string(of) }));
	const int voices = std::max(1, int(lyrics.voices.size()));
	for (int v = 0; v < voices; ++v) {
		snurra_form voice = snurra_form::named(QStringLiteral("voice"), { snurra_form::string(lyrics.voices.value(v, QStringLiteral("lead"))) });
		for (const snurra_lyric_line &line : lyrics.lines) {
			if (line.voice != v) continue;
			snurra_form said = snurra_form::named(QStringLiteral("line"), { seconds(line.start_us), seconds(line.end_us) });
			if (line.words.empty()) said.items.push_back(snurra_form::string(line.text));
			for (const snurra_lyric_word &word : line.words) {
				snurra_form one = snurra_form::list({ snurra_form::string(word.text), seconds(word.start_us), seconds(word.end_us) });
				for (const snurra_lyric_hit &hit : word.hits)
					one.items.push_back(snurra_form::list({ snurra_form::number(hit.letter), seconds(hit.at_us), snurra_form::number(rounded(double(hit.strength), 100)) }));
				said.items.push_back(std::move(one));
			}
			voice.items.push_back(std::move(said));
		}
		all.items.push_back(std::move(voice));
	}
	return all;
}

bool snurra_lyrics_of_form(const snurra_form &form, snurra_lyrics &lyrics, QString *of) {
	if (form.head() != QLatin1String("lyrics")) return false;
	lyrics = {};
	if (of) *of = form.value("of") ? form.value("of")->text : QString();
	constexpr int MOST_VOICES = 8;
	for (const snurra_form &voice : form.items) {
		if (voice.head() != QLatin1String("voice") || voice.items.size() < 2 || lyrics.voices.size() >= MOST_VOICES) continue;
		const int v = int(lyrics.voices.size());
		lyrics.voices << voice.items[1].text;
		for (const snurra_form &said : voice.items) {
			if (said.head() != QLatin1String("line") || said.items.size() < 4) continue;
			snurra_lyric_line line;
			line.voice = v;
			line.start_us = us_of(said.items[1]);
			line.end_us = std::max(line.start_us, us_of(said.items[2]));
			QStringList words;
			for (size_t i = 3; i < said.items.size(); ++i) {
				const snurra_form &one = said.items[i];
				if (one.kind == snurra_form::STRING) {
					words << one.text;
					continue;
				}
				if (one.items.size() < 3 || one.items[0].kind != snurra_form::STRING || one.items[0].text.isEmpty()) continue;
				snurra_lyric_word word{ us_of(one.items[1]), us_of(one.items[2]), one.items[0].text, {} };
				word.end_us = std::max(word.end_us, word.start_us);
				for (size_t h = 3; h < one.items.size() && word.hits.size() < MOST_HITS; ++h)
					if (const snurra_form &hit = one.items[h]; hit.items.size() == 3)
						word.hits.push_back({ us_of(hit.items[1]), float(std::clamp(hit.items[2].to_number(), 0.0, 1.0)), std::clamp(int(std::clamp(hit.items[0].to_number(), 0.0, 1e6)), 0, int(word.text.size()) - 1) });
				words << word.text;
				line.words.push_back(std::move(word));
			}
			line.text = words.join(QLatin1Char(' '));
			if (!line.text.isEmpty()) lyrics.lines.push_back(std::move(line));
		}
	}
	std::stable_sort(lyrics.lines.begin(), lyrics.lines.end(), [](const snurra_lyric_line &a, const snurra_lyric_line &b) { return a.start_us < b.start_us; });
	return true;
}

snurra_lyrics snurra_lyrics_performed(const QString &track) {
	const snurra_lyrics shown = snurra_lyrics_of(track);
	snurra_lyrics performed;
	if (shown.empty()) {
		/* None here: those its own file brought from another machine. */
		snurra_form form;
		QString why;
		if (snurra_lyrics_judged_now(track) < SNURRA_LYRICS_WRONG && snurra_read_form(snurra_read_lyrics_beside(track), form, why)) snurra_lyrics_of_form(form, performed);
		return performed;
	}
	if (kept_hits(track, mark_of(shown), performed)) return performed;
	performed = snurra_split_voices(shown);
	snurra_place_hits(performed, {});
	return performed;
}

bool snurra_hits_unheard(const QString &track) {
	if (!QFileInfo(track).isFile() || stems_of(track).isEmpty()) return false;
	const snurra_lyrics shown = snurra_lyrics_of(track);
	snurra_lyrics performed;
	return !shown.empty() && !kept_hits(track, mark_of(shown), performed);
}

bool snurra_hear_hits(const QString &track, const std::function<bool()> &stop) {
	if (!snurra_hits_unheard(track)) return false;
	std::vector<snurra_attack> attacks;
#ifdef CONFIG_SNURRA_STEMS
	const QString stems = stems_of(track);
	const int vocals = int(snurra_stem_names(stems).indexOf(QStringLiteral("vocals")));
	const std::unique_ptr<snurra_source> source = vocals >= 0 ? snurra_open_source(stems, RATE, 0, stop) : nullptr;
	if (!source || source->stand_in() || !source->choose_audio_track(vocals + 1)) {
		qCWarning(lyric_hits_log, "how the words of %s are sung is not heard: %s has no vocals", qUtf8Printable(track), qUtf8Printable(stems));
		return false;
	}
	source->seek(0);
	attacks = snurra_voice_attacks(*source, RATE, stop);
#endif
	if (stop && stop()) return false;
	const snurra_lyrics shown = snurra_lyrics_of(track);
	snurra_lyrics performed = snurra_split_voices(shown);
	snurra_place_hits(performed, attacks);
	const QByteArray written = snurra_write_form(snurra_lyrics_form(performed, mark_of(shown)));
	const QString to = kept_file(track);
	QDir().mkpath(QFileInfo(to).absolutePath());
	QSaveFile out(to);
	if (!out.open(QIODevice::WriteOnly) || out.write(written) != written.size() || !out.commit()) {
		qCWarning(lyric_hits_log, "the hits of %s could not be kept: %s", qUtf8Printable(track), qUtf8Printable(out.errorString()));
		return false;
	}
	snurra_put_lyrics_beside(track, written);
	size_t hits = 0, words = 0;
	for (const snurra_lyric_line &line : performed.lines)
		for (const snurra_lyric_word &word : line.words) {
			hits += word.hits.size();
			++words;
		}
	qCInfo(lyric_hits_log, "%s: %zu attacks in its voice, %zu hits in %zu words of %d voices", qUtf8Printable(track), attacks.size(), hits, words, std::max(1, int(performed.voices.size())));
	return true;
}
