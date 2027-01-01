#include "snurra/lyric_fit.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QRegularExpression>
#include <QSaveFile>

#include <algorithm>
#include <cmath>
#include <memory>

#include "snurra/source.h"
#ifdef CONFIG_SNURRA_STEMS
#include "snurra/separate.h"
#endif

Q_LOGGING_CATEGORY(lyric_fit_log, "snurra.lyrics.fit", QtInfoMsg)

namespace {

constexpr int RATE = 22050;
/* Fits are looked for this far each way, and what is far from the best of
 * them is chance. */
constexpr double FAR_S = 25, STEP_S = 1.0 / SNURRA_VOICE_LOOKS, APART_S = 3;
constexpr size_t LEAST_LINES = 6;
/* Less than this is not seen on a screen. */
constexpr double LEAST_MOVE_S = 0.25;
/* A recording as long, within this, is the same one. */
constexpr double SAME_S = 3;
/* And another copy is taken for one that fits already only where it fits
 * this much better. */
constexpr double BETTER = 1.5;

QStringList words_of(const QString &text) {
	static const QRegularExpression NOT_WORD(QStringLiteral("[^\\p{L}\\p{N}]+"));
	return text.toLower().remove(QLatin1Char('\'')).remove(QChar(0x2019)).split(NOT_WORD, Qt::SkipEmptyParts);
}

double spread_of(const std::vector<double> &values, double &mean) {
	mean = 0;
	for (double one : values) mean += one / double(values.size());
	double squares = 0;
	for (double one : values) squares += (one - mean) * (one - mean) / double(values.size());
	return std::sqrt(squares) + 1e-9;
}

bool write(const QString &file, const QByteArray &bytes) {
	QDir().mkpath(QFileInfo(file).absolutePath());
	QSaveFile out(file);
	if (out.open(QIODevice::WriteOnly) && out.write(bytes) == bytes.size() && out.commit()) return true;
	qCWarning(lyric_fit_log, "%s could not be written: %s", qUtf8Printable(file), qUtf8Printable(out.errorString()));
	return false;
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

}

std::vector<float> snurra_voice_level(snurra_source &vocals, int rate, const std::function<bool()> &stop) {
	std::vector<float> level;
	std::vector<float> block(2 * 8192);
	double sum = 0;
	int64_t at = 0, until = rate / SNURRA_VOICE_LOOKS, from = 0;
	for (;;) {
		if (stop && stop()) return {};
		const int n = vocals.read(block.data(), 8192);
		if (n <= 0) break;
		for (int i = 0; i < n; ++i) {
			const double one = 0.5 * (block[size_t(2 * i)] + block[size_t(2 * i) + 1]);
			sum += one * one;
			if (++at < until) continue;
			level.push_back(float(10 * std::log10(sum / double(at - from) + 1e-10)));
			sum = 0;
			from = at;
			until = int64_t(level.size() + 1) * rate / SNURRA_VOICE_LOOKS;
		}
	}
	if (level.size() < size_t(10 * SNURRA_VOICE_LOOKS)) return {};
	std::vector<float> sorted = level;
	const size_t high = size_t(0.95 * double(sorted.size() - 1));
	std::nth_element(sorted.begin(), sorted.begin() + std::ptrdiff_t(high), sorted.end());
	const float loud = sorted[high];
	if (loud < -60) return {};   /* nobody sings */
	for (float &one : level) one = std::clamp((one - (loud - 30)) / 20, 0.0f, 1.0f);
	return level;
}

snurra_voice snurra_voice_in(snurra_source &vocals, snurra_source &whole, int rate, const std::function<bool()> &stop) {
	/* The 95th percentile of each tenth of a second's level, of both. */
	const auto loud = [&](snurra_source &source) {
		std::vector<float> block(2 * 8192), level;
		double sum = 0;
		int64_t frames = 0;
		const int64_t each = rate / 10;
		source.seek(0);
		for (int n; (n = source.read(block.data(), 8192)) > 0;) {
			if (stop && stop()) return 0.0;
			for (int i = 0; i < n; ++i) {
				const double one = 0.5 * (block[size_t(2 * i)] + block[size_t(2 * i) + 1]);
				sum += one * one;
				if (++frames < each) continue;
				level.push_back(float(10 * std::log10(sum / double(each) + 1e-10)));
				sum = 0;
				frames = 0;
			}
		}
		if (level.empty()) return 0.0;
		const size_t high = size_t(0.95 * double(level.size() - 1));
		std::nth_element(level.begin(), level.begin() + std::ptrdiff_t(high), level.end());
		return double(level[high]);
	};
	snurra_voice voice;
	const double sung = loud(vocals), all = loud(whole);
	if ((stop && stop()) || sung == 0 || all == 0) return voice;
	vocals.seek(0);
	voice.level = snurra_voice_level(vocals, rate, stop);
	voice.over_db = sung - all;
	voice.known = true;
	return voice;
}

snurra_lyrics snurra_lyrics_sung(const snurra_lyrics &heard, const snurra_voice &voice) {
	snurra_lyrics sung;
	if (voice.known && !voice.sung()) return sung;
	/* A line's share with a voice in it, a quarter of a second let go at
	 * its ends, where Whisper is early or late. */
	const auto there = [&voice](const snurra_lyric_line &line) {
		if (voice.level.empty()) return 1.0;
		int64_t from = line.start_us, to = line.end_us;
		if (!line.words.empty()) {
			from = line.words.front().start_us;
			to = line.words.back().end_us;
		}
		const int n = int(voice.level.size());
		const int a = std::clamp(int((double(from) / 1e6 - 0.25) * SNURRA_VOICE_LOOKS), 0, n), b = std::clamp(int((double(to) / 1e6 + 0.25) * SNURRA_VOICE_LOOKS) + 1, a, n);
		double most = 0;
		for (int i = a; i < b; ++i) most += voice.level[size_t(i)] > 0.5f;
		return b > a ? most / (b - a) : 0.0;
	};
	std::vector<bool> stands;
	for (const snurra_lyric_line &line : heard.lines) stands.push_back(!snurra_lyric_filler(line.text) && there(line) >= 0.25);
	int filler = 0, unsung = 0;
	for (size_t i = 0; i < heard.lines.size(); ++i) {
		bool keep = stands[i];
		if (!keep && snurra_lyric_filler(heard.lines[i].text) && there(heard.lines[i]) >= 0.5) {
			/* Amid the song: a line that stands within ten seconds on both sides. */
			const bool before = i > 0 && stands[i - 1] && heard.lines[i].start_us - heard.lines[i - 1].end_us < 10000000;
			const bool after = i + 1 < heard.lines.size() && stands[i + 1] && heard.lines[i + 1].start_us - heard.lines[i].end_us < 10000000;
			keep = before && after && !heard.lines[i].text.trimmed().isEmpty() && heard.lines[i].text.contains(QLatin1String("thank you"), Qt::CaseInsensitive);
		}
		if (keep) sung.lines.push_back(heard.lines[i]);
		else if (snurra_lyric_filler(heard.lines[i].text)) ++filler;
		else ++unsung;
	}
	qCInfo(lyric_fit_log, "of %zu lines heard %zu were sung: %d filler, %d where there is no voice; the vocals %.0f dB against the tune", heard.lines.size(), sung.lines.size(), filler, unsung, voice.over_db);
	return sung;
}

snurra_lyric_fit snurra_fit_lyrics(const std::vector<float> &voice, const snurra_lyrics &lyrics, double within_s) {
	const int n = int(voice.size());
	struct line_t {
		double from, to;
	};
	std::vector<line_t> lines;
	for (size_t i = 0; i < lyrics.lines.size(); ++i) {
		const double from = double(lyrics.lines[i].start_us) / 1e6;
		const double next = i + 1 < lyrics.lines.size() ? double(lyrics.lines[i + 1].start_us) / 1e6 : from + 4;
		if (from * SNURRA_VOICE_LOOKS < n) lines.push_back({ from, std::min(next, from + std::min(6.0, 0.6 + 0.32 * double(words_of(lyrics.lines[i].text).size()))) });
	}
	if (lines.size() < LEAST_LINES || n == 0) return {};
	std::vector<double> sum(size_t(n) + 1, 0.0);
	for (int i = 0; i < n; ++i) sum[size_t(i) + 1] = sum[size_t(i)] + voice[size_t(i)];
	const double usual = sum.back() / n;
	auto look = [n](double at) { return std::clamp(int(std::lround(at * SNURRA_VOICE_LOOKS)), 0, n); };
	auto mean = [&](double from, double to) {
		const int a = look(from), b = look(to);
		return (sum[size_t(b)] - sum[size_t(a)]) / std::max(1, b - a);
	};
	/* At each place, how much a voice comes in as the lines begin, and how
	 * much of it there is while they are sung and not between. */
	const int places = int(std::lround(FAR_S / STEP_S));
	std::vector<double> comes, there;
	for (int k = -places; k <= places; ++k) {
		const double by = k * STEP_S;
		double in = 0, sung = 0;
		for (const line_t &line : lines) {
			in += mean(line.from + by + 0.05, line.from + by + 0.65) - mean(line.from + by - 0.45, line.from + by);
			const int a = look(line.from + by), b = look(line.to + by);
			if (b > a) sung += sum[size_t(b)] - sum[size_t(a)] - usual * (b - a);
		}
		comes.push_back(in);
		there.push_back(sung);
	}
	double middle = 0;
	const double comes_by = spread_of(comes, middle), there_by = spread_of(there, middle);
	std::vector<double> fits;
	for (size_t i = 0; i < comes.size(); ++i) fits.push_back(comes[i] / comes_by + there[i] / there_by);
	const int within = std::min(places, int(std::lround(within_s / STEP_S)));
	const auto best = std::max_element(fits.begin() + places - within, fits.begin() + places + within + 1);
	const int at = int(best - fits.begin());
	std::vector<double> chance;
	for (int i = 0; i < int(fits.size()); ++i)
		if (std::abs(i - at) * STEP_S > APART_S) chance.push_back(fits[size_t(i)]);
	const double spread = spread_of(chance, middle);
	return { (at - places) * STEP_S, (*best - middle) / spread };
}

snurra_lyrics snurra_moved(snurra_lyrics lyrics, double by_s) {
	const int64_t by = std::llround(by_s * 1e6);
	auto move = [by](int64_t &at) { at = std::max<int64_t>(0, at + by); };
	for (snurra_lyric_line &line : lyrics.lines) {
		move(line.start_us);
		move(line.end_us);
		for (snurra_lyric_word &word : line.words) {
			move(word.start_us);
			move(word.end_us);
			for (snurra_lyric_hit &hit : word.hits) move(hit.at_us);
		}
	}
	return lyrics;
}

snurra_lyrics snurra_time_words(const QStringList &rows, const snurra_lyrics &heard) {
	struct said_t {
		QString word;
		int row = 0, place = 0;
	};
	std::vector<said_t> said;
	for (int r = 0; r < rows.size(); ++r) {
		const QStringList words = words_of(rows.at(r));
		for (int p = 0; p < words.size(); ++p) said.push_back({ words.at(p), r, p });
	}
	std::vector<std::pair<QString, int64_t>> sung;
	for (const snurra_lyric_line &line : heard.lines)
		for (const snurra_lyric_word &word : line.words)
			for (const QString &one : words_of(word.text)) sung.emplace_back(one, word.start_us);
	constexpr size_t MOST = 4000;   /* a table of both */
	if (said.empty() || sung.empty() || said.size() > MOST || sung.size() > MOST) return {};
	/* The most words that are in both in one order. */
	const size_t wide = sung.size() + 1;
	std::vector<uint16_t> same((said.size() + 1) * wide, 0);
	for (size_t i = said.size(); i-- > 0;)
		for (size_t j = sung.size(); j-- > 0;)
			same[i * wide + j] = said[i].word == sung[j].first ? uint16_t(same[(i + 1) * wide + j + 1] + 1) : std::max(same[(i + 1) * wide + j], same[i * wide + j + 1]);
	/* Each row from its first word heard, less what is sung before that. */
	constexpr int64_t A_WORD_US = 350000;
	std::vector<int64_t> at(size_t(rows.size()), -1);
	for (size_t i = 0, j = 0; i < said.size() && j < sung.size();) {
		if (said[i].word == sung[j].first && same[i * wide + j] == same[(i + 1) * wide + j + 1] + 1) {
			int64_t &row = at[size_t(said[i].row)];
			if (row < 0) row = std::max<int64_t>(0, sung[j].second - said[i].place * A_WORD_US);
			++i;
			++j;
		} else if (same[(i + 1) * wide + j] >= same[i * wide + j + 1]) {
			++i;
		} else {
			++j;
		}
	}
	const auto known = std::count_if(at.begin(), at.end(), [](int64_t one) { return one >= 0; });
	if (2 * known < std::ptrdiff_t(at.size())) return {};
	snurra_lyrics timed;
	int64_t last = 0;
	for (size_t r = 0; r < at.size(); ++r) {
		if (at[r] < 0) {
			/* Not heard: its share of the way between those that were. */
			size_t next = r;
			while (next < at.size() && at[next] < 0) ++next;
			if (next == at.size() || timed.lines.empty()) continue;
			at[r] = last + (at[next] - last) / int64_t(next - r + 1);
		}
		at[r] = std::max(at[r], last);
		last = at[r];
		snurra_lyric_line line;
		line.start_us = at[r];
		line.text = rows.at(int(r));
		timed.lines.push_back(line);
	}
	/* Their ends as the file's reading settles them. */
	return snurra_read_lrc(snurra_write_lrc(timed));
}

bool snurra_lyrics_unjudged(const QString &track) {
	if (!QFileInfo(track).isFile() || snurra_lyrics_judged_now(track) != SNURRA_LYRICS_UNJUDGED) return false;
	return !stems_of(track).isEmpty() && (!snurra_lyrics_of(track).empty() || !snurra_words_of(track).isEmpty());
}

bool snurra_judge_lyrics(const QString &track, const std::function<bool()> &stop) {
	if (!snurra_lyrics_unjudged(track)) return false;
	/* Whisper's and nothing else: its times are the voice's own. */
	const bool heard_here = snurra_lyrics_file(track) == snurra_lyrics_kept_file(track);
	if (heard_here && snurra_lyrics_offers(track).isEmpty() && snurra_words_of(track).isEmpty()) {
		snurra_keep_verdict(track, SNURRA_LYRICS_KEPT);
		snurra_put_lyrics_beside(track);
		return false;
	}
	const QString stems = stems_of(track);
	const int vocals = int(snurra_stem_names(stems).indexOf(QStringLiteral("vocals")));
	const std::unique_ptr<snurra_source> source = vocals >= 0 ? snurra_open_source(stems, RATE, 0, stop) : nullptr;
	if (!source || source->stand_in() || !source->choose_audio_track(vocals + 1)) {
		qCWarning(lyric_fit_log, "the lyrics of %s are not judged: %s has no vocals to judge them by", qUtf8Printable(track), qUtf8Printable(stems));
		return false;
	}
	const std::vector<float> voice = snurra_voice_level(*source, RATE, stop);
	if (stop && stop()) return false;
	const double lasts = double(voice.size()) / SNURRA_VOICE_LOOKS;

	const QStringList beside = snurra_lyrics_beside(track);
	const snurra_lyrics own = snurra_lyrics_of(track);
	snurra_lyrics best;
	QString why;
	double most = 0;
	snurra_lyrics_verdict verdict = SNURRA_LYRICS_KEPT;
	if (!own.empty() && !heard_here) {
		const snurra_lyric_fit fit = snurra_fit_lyrics(voice, own);
		most = fit.sure;
		why = QStringLiteral("they fit %1 at %2 s").arg(fit.sure, 0, 'f', 1).arg(fit.move_s, 0, 'f', 2);
		if (fit.sure >= SNURRA_FIT_SURE && std::abs(fit.move_s) >= LEAST_MOVE_S) {
			best = snurra_moved(own, fit.move_s);
			verdict = SNURRA_LYRICS_MENDED;
		} else if (fit.sure < SNURRA_FIT_WRONG && beside.isEmpty() && own.lines.size() >= 2 * LEAST_LINES && !voice.empty()) {
			verdict = SNURRA_LYRICS_WRONG;
		}
	}
	/* The other copies there were, of any length. */
	if (beside.isEmpty() || most < SNURRA_FIT_WRONG) {
		for (const snurra_lyrics_offer &offer : snurra_lyrics_offers(track)) {
			const snurra_lyrics lyrics = snurra_read_lrc(offer.lrc.toUtf8());
			const bool same = std::abs(offer.seconds - lasts) <= SAME_S;
			const snurra_lyric_fit fit = snurra_fit_lyrics(voice, lyrics, same ? 3 : 20);
			qCDebug(lyric_fit_log, "copy %d, %.0f s long, fits %.1f at %+.2f s", offer.id, offer.seconds, fit.sure, fit.move_s);
			if (fit.sure < (same ? SNURRA_FIT_SURE : SNURRA_FIT_SURE_FAR) || fit.sure < (most >= SNURRA_FIT_SURE ? most + BETTER : most)) continue;
			most = fit.sure;
			best = std::abs(fit.move_s) >= LEAST_MOVE_S ? snurra_moved(lyrics, fit.move_s) : lyrics;
			why = QStringLiteral("LRCLIB's %1 fits %2 at %3 s").arg(offer.id).arg(fit.sure, 0, 'f', 1).arg(fit.move_s, 0, 'f', 2);
			verdict = SNURRA_LYRICS_MENDED;
		}
	}
	/* None in time: the words alone, sung when Whisper heard them. */
	if (verdict != SNURRA_LYRICS_MENDED && (own.empty() || heard_here || verdict == SNURRA_LYRICS_WRONG)) {
		QStringList rows = snurra_words_of(track);
		if (verdict == SNURRA_LYRICS_WRONG)   /* right words, it may be, at wrong times */
			for (const snurra_lyric_line &line : own.lines) rows << line.text;
		if (const QString made = snurra_lyrics_made_file(track); !rows.isEmpty() && !made.isEmpty()) {
			const snurra_lyrics timed = snurra_time_words(rows, snurra_read_lyrics(made));
			const snurra_lyric_fit fit = snurra_fit_lyrics(voice, timed, 1);
			if (!timed.empty() && fit.sure >= SNURRA_FIT_SURE) {
				best = snurra_moved(timed, fit.move_s);
				why = QStringLiteral("its words given the times heard, they fit %1").arg(fit.sure, 0, 'f', 1);
				verdict = SNURRA_LYRICS_MENDED;
			}
		}
	}
	const QByteArray before = snurra_write_lrc(own);
	if (verdict == SNURRA_LYRICS_MENDED && !write(snurra_lyrics_mended_file(track), snurra_write_lrc(best))) return false;
	if (!snurra_keep_verdict(track, verdict)) return false;
	if (verdict != SNURRA_LYRICS_WRONG) snurra_put_lyrics_beside(track);
	qCInfo(lyric_fit_log, "the lyrics of %s %s: %s", qUtf8Printable(track),
	       verdict == SNURRA_LYRICS_MENDED ? "are mended" : verdict == SNURRA_LYRICS_WRONG ? "are not its own" : "stay", qUtf8Printable(why.isEmpty() ? QStringLiteral("nothing better") : why));
	return snurra_write_lrc(snurra_lyrics_of(track)) != before;
}
