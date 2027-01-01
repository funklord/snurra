#include "snurra/lyrics.h"

#include "snurra/beside.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QSaveFile>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QStringDecoder>

#include <algorithm>
#include <cmath>

#include "snurra/source.h"
#include "snurra/store.h"
#include "snurra/subtitles.h"

Q_LOGGING_CATEGORY(lyrics_log, "snurra.lyrics", QtInfoMsg)

namespace {
/* The lyrics' own version, as each value worked out has one (beats.cpp):
 * raised when what makes them -- Whisper's model, which of its doubts are
 * left out -- would make them differently, so older ones are made again.
 * In the file's [re:] tag; those made before it had one are version 1. */
constexpr int LYRICS_VERSION = 2;   /* 2: only where a voice is, each passage heard by itself (2026-12-20) */

/* Singing stopped this long ends a line's showing. */
constexpr int64_t GAP_US = 2000000;

QString text_of(const QByteArray &data) {
	QByteArray bytes = data;
	if (bytes.startsWith("\xEF\xBB\xBF")) bytes.remove(0, 3);
	QStringDecoder utf8(QStringDecoder::Utf8);
	const QString text = utf8.decode(bytes);
	if (!utf8.hasError()) return text;
	return QString::fromLatin1(bytes);
}

/* "mm:ss.xx", "mm:ss:xx" or "mm:ss" as microseconds; -1 where it is not. */
int64_t time_of(QStringView said) {
	static const QRegularExpression TIME(QStringLiteral("^\\s*(\\d+):(\\d{1,2})(?:[.:](\\d{1,3}))?\\s*$"));
	const QRegularExpressionMatch match = TIME.matchView(said);
	if (!match.hasMatch()) return -1;
	int64_t us = (match.captured(1).toLongLong() * 60 + match.captured(2).toLongLong()) * 1000000;
	const QString part = match.captured(3);
	if (!part.isEmpty()) us += part.toLongLong() * (part.size() == 1 ? 100000 : part.size() == 2 ? 10000 : 1000);
	return us;
}

QString said_time(int64_t us) {
	us = std::max<int64_t>(0, us);
	const int64_t hundredths = (us + 5000) / 10000;
	return QStringLiteral("%1:%2.%3")
	        .arg(hundredths / 6000, 2, 10, QLatin1Char('0'))
	        .arg(hundredths / 100 % 60, 2, 10, QLatin1Char('0'))
	        .arg(hundredths % 100, 2, 10, QLatin1Char('0'));
}

/* When the same voice begins its next line; INT64_MAX for none. */
int64_t next_start(const snurra_lyrics &lyrics, size_t line) {
	for (size_t i = line + 1; i < lyrics.lines.size(); ++i)
		if (lyrics.lines[i].voice == lyrics.lines[line].voice) return lyrics.lines[i].start_us;
	return INT64_MAX;
}

/* Each line's end where nothing gave one: the next line's start, or its
 * last word's end and a little. */
void settle(snurra_lyrics &lyrics) {
	std::stable_sort(lyrics.lines.begin(), lyrics.lines.end(),
	                 [](const snurra_lyric_line &a, const snurra_lyric_line &b) { return a.start_us < b.start_us; });
	for (size_t i = 0; i < lyrics.lines.size(); ++i) {
		snurra_lyric_line &line = lyrics.lines[i];
		const int64_t next = next_start(lyrics, i);
		if (line.end_us <= line.start_us) {
			const int64_t sung = line.words.empty() ? 0 : line.words.back().end_us;
			line.end_us = sung > line.start_us ? sung : std::min(next, line.start_us + 6000000);
		}
		line.end_us = std::min(line.end_us, next);
		for (size_t w = 0; w < line.words.size(); ++w) {
			snurra_lyric_word &word = line.words[w];
			if (word.end_us <= word.start_us) word.end_us = w + 1 < line.words.size() ? line.words[w + 1].start_us : line.end_us;
		}
		if (line.text.isEmpty()) {
			QStringList words;
			for (const snurra_lyric_word &word : line.words) words << word.text;
			line.text = words.join(QLatin1Char(' '));
		}
	}
}
}

int snurra_lyrics::line_at(int64_t us, int voice) const {
	for (size_t i = 0; i < lines.size(); ++i) {
		const snurra_lyric_line &line = lines[i];
		if (us < line.start_us) break;
		if (line.voice != voice) continue;
		const int64_t next = next_start(*this, i);
		/* Held on through a short gap, so the screen does not blink. */
		const int64_t until = next - line.end_us < GAP_US ? next : line.end_us;
		if (us < until) return int(i);
	}
	return -1;
}

int snurra_lyrics::line_after(int64_t us, int voice) const {
	for (size_t i = 0; i < lines.size(); ++i)
		if (lines[i].start_us > us && lines[i].voice == voice) return int(i);
	return -1;
}

snurra_lyrics snurra_read_lrc(const QByteArray &data) {
	static const QRegularExpression TAG(QStringLiteral("^\\[([^\\]]*)\\]"));
	static const QRegularExpression WORD(QStringLiteral("<([^>]*)>([^<]*)"));
	snurra_lyrics lyrics;
	int64_t offset_us = 0;
	std::vector<std::pair<int64_t, QString>> timed, behind;   /* each line's times and its text; the voices behind's */
	const QStringList rows = text_of(data).split(QRegularExpression(QStringLiteral("\r\n|\n|\r")));
	for (const QString &row : rows) {
		QStringView rest(row);
		std::vector<int64_t> times;
		for (QRegularExpressionMatch match = TAG.matchView(rest); match.hasMatch(); match = TAG.matchView(rest)) {
			const QString inside = match.captured(1);
			const int64_t at = time_of(inside);
			if (at >= 0) times.push_back(at);
			else if (inside.startsWith(QLatin1String("bg:"), Qt::CaseInsensitive)) {
				/* The form shared for voices behind the lead: its words, timed. */
				const QString words = inside.mid(3).trimmed();
				const QRegularExpressionMatch first = WORD.match(words);
				if (const int64_t from = first.hasMatch() ? time_of(first.captured(1)) : -1; from >= 0) behind.push_back({ from, words });
			} else if (inside.startsWith(QLatin1String("offset:"), Qt::CaseInsensitive))
				/* A positive offset shows the lyrics sooner. */
				offset_us = -inside.mid(7).trimmed().toLongLong() * 1000;
			rest = rest.mid(match.capturedLength(0));
		}
		for (int64_t at : times) timed.push_back({ at, rest.toString() });
	}
	/* In time order: a line given several times (a chorus) is followed
	 * at each by what follows it there, an empty line ending it. */
	std::stable_sort(timed.begin(), timed.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
	const size_t leads = timed.size();
	timed.insert(timed.end(), behind.begin(), behind.end());
	if (!behind.empty()) lyrics.voices = { QStringLiteral("lead"), QStringLiteral("backing") };
	for (size_t t = 0; t < timed.size(); ++t) {
		const auto &[at, said] = timed[t];
		snurra_lyric_line line;
		line.start_us = at;
		line.voice = t < leads ? 0 : 1;
		const int first = said.indexOf(QLatin1Char('<'));
		if (first < 0) {
			line.text = said.trimmed();
		} else {
			/* Enhanced: words each after their time; a time with no word
			 * after it ends the one before. */
			QStringList words;
			for (QRegularExpressionMatchIterator it = WORD.globalMatch(said); it.hasNext();) {
				const QRegularExpressionMatch match = it.next();
				const int64_t word_at = time_of(match.captured(1));
				const QString word = match.captured(2).trimmed();
				if (word_at < 0) continue;
				if (!line.words.empty() && line.words.back().end_us <= 0) line.words.back().end_us = word_at;
				if (word.isEmpty()) {
					line.end_us = word_at;
					continue;
				}
				line.words.push_back({ word_at, 0, word });
				words << word;
			}
			line.text = words.join(QLatin1Char(' '));
		}
		/* An empty line only ends the one before it. */
		if (line.text.isEmpty()) {
			if (!lyrics.lines.empty() && lyrics.lines.back().start_us < at && lyrics.lines.back().end_us <= 0) lyrics.lines.back().end_us = at;
			continue;
		}
		lyrics.lines.push_back(line);
	}
	if (offset_us) {
		for (snurra_lyric_line &line : lyrics.lines) {
			line.start_us = std::max<int64_t>(0, line.start_us + offset_us);
			if (line.end_us > 0) line.end_us = std::max<int64_t>(0, line.end_us + offset_us);
			for (snurra_lyric_word &word : line.words) {
				word.start_us = std::max<int64_t>(0, word.start_us + offset_us);
				if (word.end_us > 0) word.end_us = std::max<int64_t>(0, word.end_us + offset_us);
			}
		}
	}
	settle(lyrics);
	return lyrics;
}

QByteArray snurra_write_lrc(const snurra_lyrics &lyrics) {
	QString out = QStringLiteral("[re:snurra lyrics %1]\n").arg(LYRICS_VERSION);
	for (size_t i = 0; i < lyrics.lines.size(); ++i) {
		const snurra_lyric_line &line = lyrics.lines[i];
		if (line.voice != 0 && line.words.empty()) continue;   /* there is no writing them so */
		out += line.voice != 0 ? QStringLiteral("[bg:") : QLatin1Char('[') + said_time(line.start_us) + QLatin1Char(']');
		if (line.words.empty()) {
			out += line.text;
		} else {
			for (size_t w = 0; w < line.words.size(); ++w) {
				const snurra_lyric_word &word = line.words[w];
				out += QLatin1Char('<') + said_time(word.start_us) + QLatin1Char('>') + word.text;
				if (w + 1 < line.words.size()) out += QLatin1Char(' ');
			}
			out += QLatin1Char('<') + said_time(line.words.back().end_us) + QLatin1Char('>');
		}
		if (line.voice != 0) out += QLatin1Char(']');
		out += QLatin1Char('\n');
		if (line.voice != 0) continue;
		const int64_t next = next_start(lyrics, i);
		if (next - line.end_us >= GAP_US) out += QLatin1Char('[') + said_time(line.end_us) + QStringLiteral("]\n");
	}
	return out.toUtf8();
}

bool snurra_lyric_filler(const QString &line) {
	static const QRegularExpression NOT_WORD(QStringLiteral("[^\\p{L}\\p{N}]+"));
	const QString said = line.toLower().remove(QLatin1Char('\'')).remove(QChar(0x2019)).split(NOT_WORD, Qt::SkipEmptyParts).join(QLatin1Char(' '));
	if (said.isEmpty()) return true;
	static const QRegularExpression KNOWN(QStringLiteral(
	        "^(thank you( (very|so) much)?( thank you)*|thanks|thanks? (you )?for (watching|listening|your attention)( .*)?|(please )?(like and )?subscribe( .*)?"
	        "|(well|were|ill) be right back|were right back|you|bye( bye)*|the end|music|applause|silence|amen"
	        "|((transcription|transcribed|transcript|subtitles|subtitled|captions|captioned)( (by|outsourcing))?( .*)?)|castingwords( .*)?"
	        "|(undertexter|undertitlar|untertitel|sous titres|sottotitoli|subtitulos|subtítulos|legendas|ondertiteld|ondertiteling|napisy)( .*)?)$"));
	return KNOWN.match(said).hasMatch();
}

snurra_lyrics snurra_lyrics_from_whisper(const QByteArray &json, QString *language) {
	snurra_lyrics lyrics;
	QJsonParseError error;
	const QJsonObject top = QJsonDocument::fromJson(json, &error).object();
	if (error.error != QJsonParseError::NoError) {
		qCWarning(lyrics_log, "Whisper's output is not JSON: %s at %d", qPrintable(error.errorString()), error.offset);
		return lyrics;
	}
	if (language) *language = top.value(QStringLiteral("language")).toString();
	int doubted = 0;
	for (const QJsonValue &value : top.value(QStringLiteral("segments")).toArray()) {
		const QJsonObject segment = value.toObject();
		/* Whisper's own test for no speech, and its test for a loop of the
		 * same words, which it falls into over a long instrumental. */
		if ((segment.value(QStringLiteral("no_speech_prob")).toDouble() > 0.6 && segment.value(QStringLiteral("avg_logprob")).toDouble() < -1.0)
		    || segment.value(QStringLiteral("compression_ratio")).toDouble() > 2.4) {
			++doubted;
			continue;
		}
		snurra_lyric_line line;
		line.start_us = int64_t(std::llround(segment.value(QStringLiteral("start")).toDouble() * 1e6));
		line.end_us = int64_t(std::llround(segment.value(QStringLiteral("end")).toDouble() * 1e6));
		for (const QJsonValue &one : segment.value(QStringLiteral("words")).toArray()) {
			const QJsonObject word = one.toObject();
			const QString text = word.value(QStringLiteral("word")).toString().trimmed();
			if (text.isEmpty()) continue;
			line.words.push_back({ int64_t(std::llround(word.value(QStringLiteral("start")).toDouble() * 1e6)),
			                       int64_t(std::llround(word.value(QStringLiteral("end")).toDouble() * 1e6)), text });
		}
		if (line.words.empty()) line.text = segment.value(QStringLiteral("text")).toString().trimmed();
		else line.start_us = std::min(line.start_us, line.words.front().start_us);
		if (line.words.empty() && line.text.isEmpty()) continue;
		lyrics.lines.push_back(line);
	}
	settle(lyrics);
	qCInfo(lyrics_log, "Whisper heard %zu lines in %s, %d left out as doubted", lyrics.lines.size(),
	       qPrintable(top.value(QStringLiteral("language")).toString()), doubted);
	return lyrics;
}

namespace {
/* Made by this version of what makes lyrics: its first line says. */
bool kept_current(const QString &file) {
	QFile in(file);
	if (!in.open(QIODevice::ReadOnly)) return false;
	const QByteArray first = in.readLine(64).trimmed();
	if (first == "[re:snurra]") return LYRICS_VERSION == 1;
	return first == QStringLiteral("[re:snurra lyrics %1]").arg(LYRICS_VERSION).toUtf8();
}
}

namespace {
/* One snurra wrote beside it: its first line says so (snurra_write_lrc). */
bool written_here(const QString &file) {
	QFile in(file);
	return in.open(QIODevice::ReadOnly) && in.readLine(64).startsWith("[re:snurra");
}
}

QString snurra_lyrics_ours_beside(const QString &track) {
	const QFileInfo info(track);
	const QString own = info.absolutePath() + QLatin1Char('/') + info.completeBaseName() + QStringLiteral(".lrc");
	/* An older version's are made again, and then written over or away. */
	return QFileInfo::exists(own) && written_here(own) && kept_current(own) ? own : QString();
}

QStringList snurra_lyrics_beside(const QString &track) {
	const QFileInfo info(track);
	const QDir dir = info.absoluteDir();
	const QString base = info.completeBaseName();
	QStringList found;
	for (const char *suffix : { "lrc", "srt" }) {
		const QString own = base + QLatin1Char('.') + QLatin1String(suffix);
		if (dir.exists(own) && !(qstrcmp(suffix, "lrc") == 0 && written_here(dir.filePath(own)))) found << dir.filePath(own);
		QStringList others = dir.entryList({ base + QStringLiteral(".*.") + QLatin1String(suffix) }, QDir::Files, QDir::Name);
		for (const QString &other : others) found << dir.filePath(other);
	}
	return found;
}

snurra_lyrics snurra_read_lyrics(const QString &file) {
	QFile in(file);
	if (!in.open(QIODevice::ReadOnly)) {
		qCWarning(lyrics_log, "Lyrics in %s cannot be read: %s", qPrintable(file), qPrintable(in.errorString()));
		return {};
	}
	/* A lyrics file is small: one of megabytes is something else. */
	const QByteArray data = in.read(4 << 20);
	if (!file.endsWith(QLatin1String(".srt"), Qt::CaseInsensitive)) return snurra_read_lrc(data);
	snurra_lyrics lyrics;
	for (const snurra_cue &cue : snurra_read_srt(data)) {
		snurra_lyric_line line;
		line.start_us = cue.start_us;
		line.end_us = cue.end_us == INT64_MAX ? 0 : cue.end_us;
		QStringList rows;
		for (const auto &spans : cue.lines) {
			QString row;
			for (const snurra_subtitle_span &span : spans) row += span.text;
			rows << row;
		}
		line.text = rows.join(QLatin1Char(' ')).simplified();
		if (!line.text.isEmpty()) lyrics.lines.push_back(line);
	}
	settle(lyrics);
	return lyrics;
}

QString snurra_track_key(const QString &track) {
	const QFileInfo info(track);
	const QString stamp = snurra_stamp_before(track, info.size(), info.lastModified().toMSecsSinceEpoch());
	const QByteArray who = (info.absoluteFilePath() + QLatin1Char('|') + QString(stamp).replace(QLatin1Char(' '), QLatin1Char('|'))).toUtf8();
	return QString::fromLatin1(QCryptographicHash::hash(who, QCryptographicHash::Sha1).toHex().left(16));
}

QString snurra_lyrics_kept_file(const QString &track) {
	QString dir = qEnvironmentVariable("SNURRA_CACHE");
	if (dir.isEmpty()) dir = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/snurra");
	return dir + QStringLiteral("/lyrics/") + snurra_track_key(track) + QLatin1Char('/') + QFileInfo(track).completeBaseName() + QStringLiteral(".lrc");
}

QString snurra_lyrics_fetched_file(const QString &track, bool timed) {
	const QFileInfo made(snurra_lyrics_kept_file(track));
	return made.absolutePath() + (timed ? QStringLiteral("/fetched.lrc") : QStringLiteral("/fetched.txt"));
}

QString snurra_lyrics_mended_file(const QString &track) { return QFileInfo(snurra_lyrics_kept_file(track)).absolutePath() + QStringLiteral("/mended.lrc"); }

namespace {
QString offers_file(const QString &track) { return QFileInfo(snurra_lyrics_kept_file(track)).absolutePath() + QStringLiteral("/offered.json"); }
QString verdict_file(const QString &track) { return QFileInfo(snurra_lyrics_kept_file(track)).absolutePath() + QStringLiteral("/judged"); }

/* How lyrics are judged (lyric_fit.cpp): raised, all are judged again. */
constexpr int FIT_VERSION = 1;

/* The files a verdict was given on, by their sizes and times. */
QByteArray judged_on(const QString &track) {
	QStringList files = snurra_lyrics_beside(track);
	files << snurra_lyrics_fetched_file(track, true) << snurra_lyrics_fetched_file(track, false) << offers_file(track) << snurra_lyrics_kept_file(track);
	QString said = QString::number(FIT_VERSION);
	for (const QString &file : files) {
		const QFileInfo info(file);
		if (info.exists()) said += QStringLiteral("|%1 %2 %3").arg(info.fileName()).arg(info.size()).arg(info.lastModified().toMSecsSinceEpoch());
	}
	return QCryptographicHash::hash(said.toUtf8(), QCryptographicHash::Sha1).toHex().left(16);
}
}

void snurra_forget_fetched(const QString &track) {
	for (bool timed : { true, false }) QFile::remove(snurra_lyrics_fetched_file(track, timed));
	QFile::remove(offers_file(track));
}

snurra_lyrics_verdict snurra_lyrics_judged_now(const QString &track) {
	QFile in(verdict_file(track));
	if (!in.open(QIODevice::ReadOnly)) return SNURRA_LYRICS_UNJUDGED;
	const QList<QByteArray> said = in.read(64).trimmed().split(' ');
	if (said.size() != 2 || said[0] != judged_on(track)) return SNURRA_LYRICS_UNJUDGED;
	return snurra_lyrics_verdict(std::clamp(said[1].toInt(), int(SNURRA_LYRICS_UNJUDGED), int(SNURRA_LYRICS_REFUSED)));
}

void snurra_forget_verdict(const QString &track) { QFile::remove(verdict_file(track)); }

bool snurra_keep_verdict(const QString &track, snurra_lyrics_verdict verdict) {
	const QString file = verdict_file(track);
	QDir().mkpath(QFileInfo(file).absolutePath());
	QSaveFile out(file);
	if (out.open(QIODevice::WriteOnly) && out.write(judged_on(track) + ' ' + QByteArray::number(int(verdict)) + '\n') > 0 && out.commit()) return true;
	qCWarning(lyrics_log, "What was judged of the lyrics of %s could not be kept: %s", qUtf8Printable(track), qUtf8Printable(out.errorString()));
	return false;
}

QList<snurra_lyrics_offer> snurra_lyrics_offers(const QString &track) {
	QFile in(offers_file(track));
	QList<snurra_lyrics_offer> offers;
	if (!in.open(QIODevice::ReadOnly)) return offers;
	for (const QJsonValue &value : QJsonDocument::fromJson(in.read(8 << 20)).array()) {
		const QJsonObject one = value.toObject();
		offers << snurra_lyrics_offer{ one.value(QStringLiteral("id")).toInt(), one.value(QStringLiteral("seconds")).toDouble(), one.value(QStringLiteral("lrc")).toString() };
	}
	return offers;
}

bool snurra_keep_offers(const QString &track, const QList<snurra_lyrics_offer> &offers) {
	QJsonArray all;
	for (const snurra_lyrics_offer &one : offers) all << QJsonObject{ { QStringLiteral("id"), one.id }, { QStringLiteral("seconds"), one.seconds }, { QStringLiteral("lrc"), one.lrc } };
	const QString file = offers_file(track);
	QDir().mkpath(QFileInfo(file).absolutePath());
	QSaveFile out(file);
	const QByteArray bytes = QJsonDocument(all).toJson(QJsonDocument::Compact);
	if (out.open(QIODevice::WriteOnly) && out.write(bytes) == bytes.size() && out.commit()) return true;
	qCWarning(lyrics_log, "LRCLIB's other copies for %s could not be kept: %s", qUtf8Printable(track), qUtf8Printable(out.errorString()));
	return false;
}

bool snurra_lyrics_fetched(const QString &track) {
	return QFileInfo::exists(snurra_lyrics_fetched_file(track, true)) || QFileInfo::exists(snurra_lyrics_fetched_file(track, false));
}

QString snurra_lyrics_made_file(const QString &track) {
	const QString kept = snurra_lyrics_kept_file(track);
	return QFileInfo::exists(kept) && kept_current(kept) ? kept : QString();
}

QString snurra_lyrics_file(const QString &track) {
	const snurra_lyrics_verdict verdict = snurra_lyrics_judged_now(track);
	if (verdict == SNURRA_LYRICS_REFUSED) return {};
	if (const QString mended = snurra_lyrics_mended_file(track); verdict == SNURRA_LYRICS_MENDED && QFileInfo::exists(mended)) return mended;
	const QStringList beside = snurra_lyrics_beside(track);
	if (!beside.isEmpty()) return beside.first();
	if (const QString fetched = snurra_lyrics_fetched_file(track, true); verdict != SNURRA_LYRICS_WRONG && QFileInfo::exists(fetched)) return fetched;
	if (const QString made = snurra_lyrics_made_file(track); !made.isEmpty()) return made;
	/* Last, those this or another snurra wrote beside it: nothing else
	 * here, as on another machine. */
	return snurra_lyrics_ours_beside(track);
}

void snurra_put_lyrics_beside(const QString &track) {
	if (!QFileInfo(track).isFile() || !snurra_beside_on() || !snurra_lyrics_beside(track).isEmpty()) return;
	const snurra_lyrics lyrics = snurra_lyrics_of(track);
	const QFileInfo info(track);
	const QString to = info.absolutePath() + QLatin1Char('/') + info.completeBaseName() + QStringLiteral(".lrc");
	if (lyrics.empty()) {
		/* Words heard by an older version, and now nobody heard to sing. */
		const bool refused = snurra_lyrics_judged_now(track) == SNURRA_LYRICS_REFUSED;
		const bool outdated = !kept_current(to) && !snurra_lyrics_made_file(track).isEmpty();
		if (QFileInfo::exists(to) && written_here(to) && (refused || outdated) && QFile::remove(to))
			qCInfo(lyrics_log, "the lyrics written beside %s taken away: %s", qUtf8Printable(track), refused ? "refused by a person" : "nobody sings in it");
		return;
	}
	const QByteArray bytes = snurra_write_lrc(lyrics);
	if (QFile was(to); was.open(QIODevice::ReadOnly) && was.readAll() == bytes) return;
	QSaveFile out(to);
	if (out.open(QIODevice::WriteOnly) && out.write(bytes) == bytes.size() && out.commit()) {
		qCInfo(lyrics_log, "the lyrics of %s written beside it, %s", qUtf8Printable(track), qUtf8Printable(info.completeBaseName() + QStringLiteral(".lrc")));
		return;
	}
	qCWarning(lyrics_log, "the lyrics of %s could not be written beside it: %s", qUtf8Printable(track), qUtf8Printable(out.errorString()));
}

snurra_lyrics snurra_lyrics_of(const QString &track) {
	if (const QString file = snurra_lyrics_file(track); !file.isEmpty()) return snurra_read_lyrics(file);
	if (!QFileInfo(track).isFile() || snurra_lyrics_judged_now(track) >= SNURRA_LYRICS_WRONG) return {};
	/* Untimed, there is no telling when a line is sung: no lines
	 * (snurra_words_of). */
	const QString carried = snurra_read_tags(track).lyrics;
	return carried.isEmpty() ? snurra_lyrics() : snurra_read_lrc(carried.toUtf8());
}

QStringList snurra_words_of(const QString &track) {
	if (!QFileInfo(track).isFile() || snurra_lyrics_judged_now(track) == SNURRA_LYRICS_REFUSED) return {};
	QString carried;
	if (QFile fetched(snurra_lyrics_fetched_file(track, false)); fetched.open(QIODevice::ReadOnly)) carried = text_of(fetched.read(1 << 20));
	if (carried.isEmpty()) carried = snurra_read_tags(track).lyrics;
	if (carried.isEmpty() || !snurra_read_lrc(carried.toUtf8()).empty()) return {};
	static const QRegularExpression ROW_END(QStringLiteral("\r\n|\n|\r"));
	/* "[Chorus]", "[ar:...]": about the words, and not sung. */
	static const QRegularExpression ABOUT(QStringLiteral("^\\[[^\\]]*\\]$"));
	QStringList rows;
	for (const QString &row : carried.split(ROW_END)) {
		const QString words = row.simplified();
		if (!words.isEmpty() && !ABOUT.match(words).hasMatch()) rows << words;
	}
	return rows;
}

double snurra_lyrics_repeat(const snurra_lyrics &lyrics) {
	QHash<QString, int> seen;
	QStringList said;
	static const QRegularExpression NOT_LETTER(QStringLiteral("[^\\p{L}\\p{N}]+"));
	for (const snurra_lyric_line &line : lyrics.lines) {
		const QString words = line.text.toLower().replace(NOT_LETTER, QStringLiteral(" ")).simplified();
		if (words.isEmpty()) continue;
		said << words;
		++seen[words];
	}
	if (said.isEmpty()) return -1;
	int again = 0;
	for (const QString &words : said) again += seen.value(words) > 1;
	return double(again) / said.size();
}

double snurra_lyrics_repeat_of(const QString &track) {
	const QFileInfo info(track);
	if (!info.isFile()) return -1;
	QString file = info.absolutePath() + QLatin1Char('/') + info.completeBaseName() + QStringLiteral(".lrc");
	if (!QFileInfo::exists(file) || (written_here(file) && !kept_current(file))) file = snurra_lyrics_fetched_file(track, true);
	if (!QFileInfo::exists(file)) {
		file = snurra_lyrics_kept_file(track);
		if (!QFileInfo::exists(file) || !kept_current(file)) return -1;
	}
	return snurra_lyrics_repeat(snurra_read_lyrics(file));
}
