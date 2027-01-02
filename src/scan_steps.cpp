#include "snurra/balance.h"
#include "snurra/scan_steps.h"

#include <QEventLoop>
#include <QTimer>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLoggingCategory>

#include <algorithm>
#include <cmath>
#include <memory>

#include "snurra/lyric_fit.h"
#include "snurra/lyric_hits.h"
#include "snurra/lyrics.h"
#include "snurra/sections.h"
#include "snurra/source.h"
#include "snurra/year.h"
#include "snurra/genre.h"
#include "snurra/strikes.h"
#include "snurra/energy.h"
#ifdef CONFIG_SNURRA_STEMS
#include "snurra/separate.h"
#endif
#ifdef CONFIG_SNURRA_LYRICS
#include "snurra/lyrics_maker.h"
#endif

Q_LOGGING_CATEGORY(steps_log, "snurra.scan.steps", QtInfoMsg)

namespace {
constexpr int RATE = 48000;
/* The versions of each value, as the two ways work them out: raised when
 * that way's value would come out differently. */
constexpr int BEATS_FULL = 4, BEATS_QUICK = 4;   /* 2: on the beat, not between; 3: half or double by the line between; 4: drum and bass's two-step */
constexpr int KEY_FULL = 5, KEY_QUICK = 3;   /* full 2: where it moves within the track; 3: or its relative, by its ends; 4 and quick 2: the harmonic part, the bass, Faraldo's profile; 5 and quick 3: a network (key_net.h) */
constexpr int LOUDNESS_FULL = 1, LOUDNESS_QUICK = 1;
constexpr int REPEATS_FULL = 1, REPEATS_QUICK = 1;
constexpr int STEMS_FULL = 1;      /* Demucs' htdemucs */
constexpr int VOICE_FULL = 2;   /* 2: how well it is sung */
constexpr int SECTIONS_FULL = 2;
constexpr int LYRICS_FULL = 3;     /* Whisper, on the vocals; 2: judged by the voice; 3: only what is sung */
constexpr int LYRICS_QUICK = 2;    /* a file beside it, or its tags */
constexpr int CATCHY_FULL = 2, CATCHY_QUICK = 2;   /* 2: how its spectrum is balanced */

/* Pieces of a track end to end, as a track of their own: what the quick
 * way hears. */
class pieces_source : public snurra_source {
public:
	struct piece_t {
		int64_t from, frames;
	};
	pieces_source(snurra_source &of, std::vector<piece_t> pieces) : m_of(of), m_pieces(std::move(pieces)) {
		for (const piece_t &one : m_pieces) m_length += one.frames;
		pieces_source::seek(0);
	}
	int read(float *out, int frames) override {
		while (m_piece < m_pieces.size() && m_in >= m_pieces[m_piece].frames) {
			++m_piece;
			m_in = 0;
			if (m_piece < m_pieces.size()) m_of.seek(m_pieces[m_piece].from);
		}
		if (m_piece >= m_pieces.size()) return 0;
		const int n = m_of.read(out, int(std::min<int64_t>(frames, m_pieces[m_piece].frames - m_in)));
		if (n <= 0) {
			m_in = m_pieces[m_piece].frames;   /* the track's end, sooner than said */
			return m_piece + 1 < m_pieces.size() ? read(out, frames) : 0;
		}
		m_in += n;
		m_at += n;
		return n;
	}
	bool at_end() const override { return m_at >= m_length; }
	void seek(int64_t frame) override {
		m_at = std::clamp<int64_t>(frame, 0, m_length);
		m_piece = 0;
		m_in = m_at;
		while (m_piece < m_pieces.size() && m_in >= m_pieces[m_piece].frames) m_in -= m_pieces[m_piece++].frames;
		if (m_piece < m_pieces.size()) m_of.seek(m_pieces[m_piece].from + m_in);
	}
	int64_t position() const override { return m_at; }
	int64_t length() const override { return m_length; }

private:
	snurra_source &m_of;
	std::vector<piece_t> m_pieces;
	size_t m_piece = 0;
	int64_t m_in = 0, m_at = 0, m_length = 0;
};

std::vector<pieces_source::piece_t> glanced(int64_t length, int rate) {
	std::vector<pieces_source::piece_t> pieces;
	for (const auto &[from, frames] : snurra_glanced(length, rate)) pieces.push_back({ from, frames });
	return pieces;
}

std::unique_ptr<snurra_source> opened(const QString &path, const std::function<bool()> &stop) {
	std::unique_ptr<snurra_source> source = snurra_open_source(path, RATE, 0, stop);
	if (!source || source->stand_in() || source->length() <= 0) return nullptr;
	return source;
}

void put_hearing(const snurra_beat_grid &grid, QHash<QString, QJsonObject> &made) {
	if (grid.valid())
		made.insert(QStringLiteral("beats"), { { QStringLiteral("period"), grid.period }, { QStringLiteral("first"), grid.first }, { QStringLiteral("rate"), grid.rate },
		                                       { QStringLiteral("bpm"), std::round(grid.bpm() * 1000) / 1000 }, { QStringLiteral("confidence"), grid.confidence } });
	if (grid.key >= 0 || !grid.key_parts.empty()) {
		QJsonObject key{ { QStringLiteral("key"), grid.key }, { QStringLiteral("name"), snurra_key_name(grid.key) }, { QStringLiteral("fit"), grid.key_fit }, { QStringLiteral("profile"), grid.key_profile } };
		if (!grid.key_parts.empty()) {
			QJsonArray parts;
			for (const snurra_key_part &part : grid.key_parts) parts.append(QJsonArray{ part.from, part.key });
			key.insert(QStringLiteral("parts"), parts);
			key.insert(QStringLiteral("rate"), grid.rate);
		}
		made.insert(QStringLiteral("key"), key);
	}
	QJsonObject loud{ { QStringLiteral("peak"), grid.peak } };
	if (grid.loudness_known) loud.insert(QStringLiteral("lufs"), grid.loudness);
	made.insert(QStringLiteral("loudness"), loud);
	if (grid.repeat >= 0 || grid.pulse >= 0)
		made.insert(QStringLiteral("repeats"), { { QStringLiteral("repeat"), double(grid.repeat) }, { QStringLiteral("hook"), double(grid.hook) },
		                                         { QStringLiteral("hook_at"), grid.hook_at }, { QStringLiteral("pulse"), double(grid.pulse) }, { QStringLiteral("rate"), grid.rate } });
}

void without_beats(snurra_beat_grid &grid) { grid.period = grid.first = grid.confidence = 0; }

void without_key(snurra_beat_grid &grid) {
	grid.key = -1;
	grid.key_fit = 0;
	grid.key_profile = -1;
	grid.key_parts.clear();
}

bool hear_full(const snurra_scan_input &input, QHash<QString, QJsonObject> &made) {
	snurra_beat_grid grid;
	const QStringList gives{ QStringLiteral("beats"), QStringLiteral("key"), QStringLiteral("loudness"), QStringLiteral("repeats") };
	const bool again = std::any_of(gives.begin(), gives.end(), [&](const QString &name) { return input.anew.contains(name); });
	if (again || !snurra_cached_beats(input.path, -1, RATE, grid) || !grid.complete) {
		const std::unique_ptr<snurra_source> source = opened(input.path, input.stop);
		if (!source) return false;
		grid = snurra_find_beats(*source, RATE, input.stop);
		if (input.stop && input.stop()) return false;
		grid.rate = RATE;
		if (input.anew.contains(gives[0])) snurra_forget_hand_beats(input.path, -1);
		/* The decks go by what is kept: without what is refused still. */
		snurra_beat_grid kept = grid;
		if (!input.anew.contains(gives[0]) && !input.known.value(gives[0]).refused.isEmpty()) without_beats(kept);
		if (!input.anew.contains(gives[1]) && !input.known.value(gives[1]).refused.isEmpty()) without_key(kept);
		snurra_cache_beats(input.path, -1, kept);
	}
	put_hearing(grid, made);
	return true;
}

bool hear_quick(const snurra_scan_input &input, QHash<QString, QJsonObject> &made) {
	const std::unique_ptr<snurra_source> source = opened(input.path, input.stop);
	if (!source) return false;
	const snurra_beat_grid grid = snurra_glance_beats(*source, RATE, input.stop);
	if (input.stop && input.stop()) return false;
	put_hearing(grid, made);
	return true;
}

#if defined(CONFIG_SNURRA_STEMS) || defined(CONFIG_SNURRA_LYRICS)
/* Until `loop` is told to end, or `stop` says to give it up. */
void wait_on(QEventLoop &loop, const std::function<bool()> &stop) {
	QTimer asking;
	if (stop) {
		QObject::connect(&asking, &QTimer::timeout, &loop, [&] {
			if (stop()) loop.quit();
		});
		asking.start(200);
	}
	loop.exec();
}
#endif

#ifdef CONFIG_SNURRA_STEMS
/* An outside program's work waited for, on this thread, with a loop of its
 * own for what Qt's process tells. */
bool separate(const snurra_scan_input &input, QHash<QString, QJsonObject> &made) {
	const bool again = input.anew.contains(QStringLiteral("stems"));
	QString file = !snurra_stem_names(input.path).isEmpty() ? input.path : again ? QString() : snurra_separation::kept(input.path);
	if (file.isEmpty()) {
		snurra_separation separation;
		QEventLoop loop;
		QObject::connect(&separation, &snurra_separation::finished, &loop, [&](const QString &kept) {
			file = kept;
			loop.quit();
		});
		QObject::connect(&separation, &snurra_separation::failed, &loop, [&](const QString &why) {
			qCWarning(steps_log, "%s was not separated: %s", qUtf8Printable(input.path), qUtf8Printable(why));
			loop.quit();
		});
		if (!separation.start(input.path)) {
			qCWarning(steps_log, "%s cannot be separated: %s", qUtf8Printable(input.path), qUtf8Printable(separation.error()));
			return false;
		}
		wait_on(loop, input.stop);
	}
	if (file.isEmpty()) return false;
	made.insert(QStringLiteral("stems"), { { QStringLiteral("file"), file } });
	return true;
}
#endif

bool hear_voice(const snurra_scan_input &input, QHash<QString, QJsonObject> &made) {
	double share = snurra_cached_voice(input.path);
	if (share < 0) {
		share = snurra_hear_voice_of(input.path, input.value(QStringLiteral("stems")).value(QLatin1String("file")).toString(), input.stop);
		if (share < 0) return false;
	}
	made.insert(QStringLiteral("voice"), { { QStringLiteral("share"), share }, { QStringLiteral("sung"), snurra_cached_sung(input.path) } });
	return true;
}

bool find_sections(const snurra_scan_input &input, QHash<QString, QJsonObject> &made) {
	snurra_beat_grid grid;
	if (!snurra_grid_of(input.known, RATE, grid)) return false;
	if (input.anew.contains(QStringLiteral("sections"))) snurra_forget_structure(input.path, -1);
	const snurra_structure found = snurra_structure_of(input.path, -1, grid, input.stop);
	if (input.stop && input.stop()) return false;
	QJsonArray cues;
	for (const snurra_section &one : snurra_cues_of(found))
		cues.append(QJsonObject{ { QStringLiteral("kind"), int(one.kind) }, { QStringLiteral("number"), one.number }, { QStringLiteral("at_us"), one.at_us }, { QStringLiteral("name"), one.name() } });
	made.insert(QStringLiteral("sections"), { { QStringLiteral("cues"), cues }, { QStringLiteral("pattern"), found.pattern() } });
	return true;
}

bool put_lyrics(const QString &path, QHash<QString, QJsonObject> &made) {
	const snurra_lyrics lyrics = snurra_lyrics_of(path);
	if (lyrics.empty()) return false;
	made.insert(QStringLiteral("lyrics"), { { QStringLiteral("file"), snurra_lyrics_file(path) }, { QStringLiteral("lines"), int(lyrics.lines.size()) },
	                                        { QStringLiteral("repeat"), snurra_lyrics_repeat(lyrics) } });
	return true;
}

#ifdef CONFIG_SNURRA_LYRICS
bool make_lyrics(const snurra_scan_input &input, QHash<QString, QJsonObject> &made) {
	/* Asked for again: those fetched and said to be wrong are gone, and
	 * the rest heard anew where Whisper is, else judged anew. */
	const bool again = input.anew.contains(QStringLiteral("lyrics"));
	if (again) {
		if (snurra_lyrics_judged_now(input.path) == SNURRA_LYRICS_REFUSED) snurra_forget_fetched(input.path);
		snurra_forget_verdict(input.path);
	}
	/* What it has judged first, and made where that was not its own. */
	snurra_judge_lyrics(input.path, input.stop);
	if (snurra_lyrics_file(input.path).isEmpty() || (again && !snurra_lyrics_maker::program().isEmpty())) {
		snurra_lyrics_maker maker;
		QEventLoop loop;
		QObject::connect(&maker, &snurra_lyrics_maker::finished, &loop, &QEventLoop::quit);
		QObject::connect(&maker, &snurra_lyrics_maker::failed, &loop, [&](const QString &why) {
			qCWarning(steps_log, "the lyrics of %s were not made: %s", qUtf8Printable(input.path), qUtf8Printable(why));
			loop.quit();
		});
		if (!maker.start(input.path)) {
			qCWarning(steps_log, "the lyrics of %s cannot be made: %s", qUtf8Printable(input.path), qUtf8Printable(maker.error()));
			return false;
		}
		wait_on(loop, input.stop);
		if (input.stop && input.stop()) return false;
		snurra_judge_lyrics(input.path, input.stop);
	}
	/* Where each word is pushed, in the stems there are (lyric_hits.h). */
	snurra_hear_hits(input.path, input.stop);
	return put_lyrics(input.path, made);
}
#endif

bool rate_catchy(const snurra_scan_input &input, QHash<QString, QJsonObject> &made) {
	snurra_beat_grid grid;
	snurra_grid_of(input.known, RATE, grid);
	const QJsonObject voice = input.value(QStringLiteral("voice")), lyrics = input.value(QStringLiteral("lyrics"));
	snurra_catchy_parts parts;
	const int score = snurra_catchiness(grid, lyrics.value(QLatin1String("repeat")).toDouble(-1), &parts, voice.value(QLatin1String("share")).toDouble(-1), -1,
	                                    voice.value(QLatin1String("sung")).toDouble(-1), snurra_balance_part(snurra_balance_known(input.known)));
	if (score < 0) return false;
	made.insert(QStringLiteral("catchy"),
	            { { QStringLiteral("score"), score }, { QStringLiteral("repeat"), double(parts.repeat) }, { QStringLiteral("hook"), double(parts.hook) }, { QStringLiteral("pulse"), double(parts.pulse) },
	              { QStringLiteral("tonal"), double(parts.tonal) }, { QStringLiteral("words"), double(parts.words) }, { QStringLiteral("voice"), double(parts.voice) }, { QStringLiteral("balance"), double(parts.balance) } });
	return true;
}

bool put_year(const snurra_year &found, QHash<QString, QJsonObject> &made) {
	if (found.year <= 0) return false;
	made.insert(QStringLiteral("year"), { { QStringLiteral("year"), found.year }, { QStringLiteral("spread"), found.spread } });
	return true;
}

/* The genre heard from the same Bark bands as the year (genre.h): kept
 * where a family stands out, or only its wide kind, with what was
 * likeliest otherwise too. */
QJsonObject genre_said(const snurra_genre_found &found) {
	const auto &all = snurra_genres();
	auto name = [&all](int i) { return i >= 0 ? QString::fromLatin1(all[size_t(i)].name) : QString(); };
	/* One of two: said as that, "House / UK Garage", which a search for
	 * either finds; no family, since none was settled. */
	const QString genre = found.either >= 0 ? name(found.either) + QStringLiteral(" / ") + name(found.or_else) : name(found.genre);
	return { { QStringLiteral("genre"), genre }, { QStringLiteral("family"), name(found.family) }, { QStringLiteral("likeliest"), name(found.likeliest) }, { QStringLiteral("sure"), found.sure },
	         { QStringLiteral("wide"), found.wide }, { QStringLiteral("wide_sure"), found.wide_sure } };
}

/* The most particular that was named: the genre, else its wide kind. */
QString genre_named(const QJsonObject &genre) {
	const QString named = genre.value(QLatin1String("genre")).toString();
	return named.isEmpty() ? genre.value(QLatin1String("wide")).toString() : named;
}
double genre_named_sure(const QJsonObject &genre) {
	return genre.value(genre.value(QLatin1String("genre")).toString().isEmpty() ? QLatin1String("wide_sure") : QLatin1String("sure")).toDouble();
}

snurra_bands_heard bands_of(const QJsonArray &kept) {
	snurra_bands_heard bands;
	if (kept.size() != int(bands.raw.size())) return bands;
	for (int i = 0; i < kept.size(); ++i) bands.raw[size_t(i)] = float(kept[i].toDouble());
	bands.known = true;
	return bands;
}

/* What is struck on each beat and how sharply the sound moves (strikes.h),
 * of all of it and of each part the year step found the genre moving to:
 * read for the genre step. With no beat the first is empty and the second
 * there all the same. */
QJsonObject strikes_kept(const snurra_strikes_heard &heard) {
	auto numbers = [](const auto &raw, bool known) {
		QJsonArray kept;
		if (known)
			for (float v : raw) kept.append(double(v));
		return kept;
	};
	return { { QStringLiteral("strikes"), numbers(heard.raw, heard.known) }, { QStringLiteral("sharp"), numbers(heard.sharp, heard.sharp_known) } };
}

bool hear_strikes(const snurra_scan_input &input, QHash<QString, QJsonObject> &made) {
	snurra_beat_grid grid;
	const bool beats = snurra_grid_of(input.known, SNURRA_YEAR_RATE, grid) && grid.valid();
	if (!beats) qCDebug(steps_log, "%s has no beat to hear strikes on: only how sharply it moves", qUtf8Printable(input.path));
	const std::unique_ptr<snurra_source> source = snurra_open_source(input.path, SNURRA_YEAR_RATE, 0, input.stop);
	if (!source || source->stand_in() || source->length() <= 0) return false;
	std::vector<double> from;
	for (const QJsonValue &one : input.value(QStringLiteral("year")).value(QLatin1String("genre_parts")).toArray()) from.push_back(one.toObject().value(QLatin1String("from")).toDouble());
	const std::vector<snurra_strikes_heard> heard = snurra_hear_strikes(*source, SNURRA_YEAR_RATE, beats ? grid.first / SNURRA_YEAR_RATE : 0, beats ? grid.period / SNURRA_YEAR_RATE : 0, from, input.stop);
	if ((input.stop && input.stop()) || !(heard[0].known || heard[0].sharp_known)) return false;
	QJsonObject strikes = strikes_kept(heard[0]);
	QJsonArray parts;
	for (size_t i = 0; i < from.size(); ++i) {
		QJsonObject part = strikes_kept(heard[1 + i]);
		part.insert(QStringLiteral("from"), from[i]);
		parts.append(part);
	}
	if (!parts.isEmpty()) strikes.insert(QStringLiteral("parts"), parts);
	made.insert(QStringLiteral("strikes"), strikes);
	return true;
}

snurra_strikes_heard strikes_of(const QJsonObject &kept) {
	snurra_strikes_heard strikes;
	auto take = [&kept](const char *name, auto &raw, bool &known) {
		const QJsonArray numbers = kept.value(QLatin1String(name)).toArray();
		known = numbers.size() == qsizetype(raw.size());
		for (size_t i = 0; known && i < raw.size(); ++i) raw[i] = float(numbers[qsizetype(i)].toDouble());
	};
	take("strikes", strikes.raw, strikes.known);
	take("sharp", strikes.sharp, strikes.sharp_known);
	return strikes;
}

/* The genre from the bands the year step kept, the beats' tempo and what the
 * strikes step heard, the last two where they are there: no sound read, so a
 * network taught again is only this again. And where the year step found
 * the genre moving, each part named so too (year.h): from its first second
 * on, its genre, family and how sure; one named as the one before it is that
 * one's, and none where all of it is one. */
bool hear_genre(const snurra_scan_input &input, QHash<QString, QJsonObject> &made) {
	const QJsonObject year = input.value(QStringLiteral("year"));
	const snurra_bands_heard bands = bands_of(year.value(QLatin1String("bands")).toArray());
	if (!bands.known) return false;
	snurra_beat_grid grid;
	const double bpm = snurra_grid_of(input.known, RATE, grid) && grid.valid() ? grid.bpm() : 0;
	const QJsonObject struck = input.value(QStringLiteral("strikes"));
	const snurra_strikes_heard strikes = strikes_of(struck);
	QJsonObject genre = genre_said(snurra_genre_of_bands(bands, bpm, &strikes));
	QJsonArray parts;
	for (const QJsonValue &one : year.value(QLatin1String("genre_parts")).toArray()) {
		const QJsonObject part = one.toObject();
		const snurra_bands_heard its = bands_of(part.value(QLatin1String("bands")).toArray());
		if (!its.known) continue;
		/* Its own strikes, found by where it begins: the two steps' parts
		 * are of one year, or a new one's strikes are still to come. */
		snurra_strikes_heard its_strikes;
		for (const QJsonValue &other : struck.value(QLatin1String("parts")).toArray())
			if (other.toObject().value(QLatin1String("from")).toDouble() == part.value(QLatin1String("from")).toDouble()) its_strikes = strikes_of(other.toObject());
		QJsonObject said = genre_said(snurra_genre_of_bands(its, bpm, &its_strikes));
		if (!parts.isEmpty() && genre_named(parts.last().toObject()) == genre_named(said)) continue;
		said.insert(QStringLiteral("from"), part.value(QLatin1String("from")).toDouble());
		parts.append(said);
	}
	if (parts.size() >= 2) {
		genre.insert(QStringLiteral("parts"), parts);
		QStringList told;
		for (const QJsonValue &one : parts) told << QStringLiteral("%1 from %2 s").arg(genre_named(one.toObject()).isEmpty() ? QStringLiteral("no one genre") : genre_named(one.toObject())).arg(one.toObject().value(QLatin1String("from")).toDouble(), 0, 'f', 0);
		qCInfo(steps_log, "the genre of %s moves: %s", qUtf8Printable(input.path), qUtf8Printable(told.join(QStringLiteral(", "))));
	}
	made.insert(QStringLiteral("genre"), genre);
	return true;
}

/* How much energy it has (energy.h), from what the hearing and the year
 * step found: no sound read. And where the year step found what it
 * sounds like moving, each part's too, by its own bands with the whole's
 * loudness and tempo: from its first second, its level; one the same as
 * the one before it is that one's, and none where all of it is one. */
bool rate_energy(const snurra_scan_input &input, QHash<QString, QJsonObject> &made) {
	const QJsonObject year = input.value(QStringLiteral("year")), loud = input.value(QStringLiteral("loudness"));
	const snurra_bands_heard bands = bands_of(year.value(QLatin1String("bands")).toArray());
	if (!bands.known) return false;
	snurra_beat_grid grid;
	const bool beat = snurra_grid_of(input.known, RATE, grid) && grid.valid();
	const double lufs = loud.contains(QLatin1String("lufs")) ? loud.value(QLatin1String("lufs")).toDouble() : std::nan("");
	const double bpm = beat ? grid.bpm() : 0, pulse = beat ? (grid.pulse >= 0 ? grid.pulse : grid.confidence) : -1;
	const snurra_energy found = snurra_energy_of(bands, lufs, bpm, pulse);
	if (found.level <= 0) return false;
	auto part = [](float value) { return std::round(double(value) * 1000) / 1000; };
	QJsonObject energy{ { QStringLiteral("level"), found.level }, { QStringLiteral("score"), part(found.score) }, { QStringLiteral("loud"), part(found.loud) },
		            { QStringLiteral("busy"), part(found.busy) }, { QStringLiteral("strike"), part(found.strike) }, { QStringLiteral("bright"), part(found.bright) },
		            { QStringLiteral("pace"), part(found.pace) } };
	QJsonArray parts;
	for (const QJsonValue &one : year.value(QLatin1String("genre_parts")).toArray()) {
		const QJsonObject its = one.toObject();
		const snurra_energy here = snurra_energy_of(bands_of(its.value(QLatin1String("bands")).toArray()), lufs, bpm, pulse);
		if (here.level <= 0 || (!parts.isEmpty() && parts.last().toArray().at(1).toInt() == here.level)) continue;
		parts.append(QJsonArray{ its.value(QLatin1String("from")).toDouble(), here.level });
	}
	if (parts.size() >= 2) energy.insert(QStringLiteral("parts"), parts);
	qCDebug(steps_log, "the energy of %s: %d%s", qUtf8Printable(input.path), found.level,
	        parts.size() >= 2 ? qPrintable(QStringLiteral(", in parts %1").arg(QString::fromUtf8(QJsonDocument(parts).toJson(QJsonDocument::Compact)))) : "");
	made.insert(QStringLiteral("energy"), energy);
	return true;
}

/* The year it sounds like, and the 135 numbers it was heard by for the
 * genre step. In full, where either moves within the track (year.h), its
 * parts: the year's, each from its first second, year and spread; and the
 * genre's, each from its first second with its own numbers, named by the
 * genre step. A glance finds none. */
/* The year again from the numbers the version before kept beside it, which
 * only the network changed since: 1 to 3 s of each file's reading saved over
 * a whole library. Not where the year moved within the tune, whose parts
 * are found in the sound, nor where a person asked for it to be heard. */
bool year_from_kept(const snurra_scan_input &input, QHash<QString, QJsonObject> &made) {
	const snurra_scanned kept = input.known.value(QStringLiteral("year"));
	if (kept.tier != SNURRA_SCAN_FULL || kept.version != SNURRA_YEAR_SAME_BANDS || input.anew.contains(QStringLiteral("year")) || kept.value.contains(QLatin1String("parts"))) return false;
	const snurra_bands_heard bands = bands_of(kept.value.value(QLatin1String("bands")).toArray());
	if (!bands.known || !put_year(snurra_year_of(bands), made)) return false;
	QJsonObject year = kept.value;
	const QJsonObject now = made.value(QStringLiteral("year"));
	for (auto it = now.begin(); it != now.end(); ++it) year.insert(it.key(), it.value());
	made.insert(QStringLiteral("year"), year);
	qCDebug(steps_log, "the year of %s made from the bands kept by version %d: %d", qUtf8Printable(input.path), kept.version, now.value(QLatin1String("year")).toInt());
	return true;
}

bool hear_year(const snurra_scan_input &input, bool quick, QHash<QString, QJsonObject> &made) {
	if (!quick && year_from_kept(input, made)) return true;
	const std::unique_ptr<snurra_source> source = snurra_open_source(input.path, SNURRA_YEAR_RATE, 0, input.stop);
	if (!source || source->stand_in() || source->length() <= 0) return false;
	snurra_bands_parts heard;
	if (!quick) {
		heard = snurra_hear_band_parts(*source, SNURRA_YEAR_RATE, input.stop);
	} else {
		pieces_source pieces(*source, glanced(source->length(), SNURRA_YEAR_RATE));
		heard.whole = snurra_hear_bands(pieces, SNURRA_YEAR_RATE, input.stop);
	}
	if (!heard.whole.known) return false;
	if (!put_year(snurra_year_of(heard.whole), made)) return false;
	auto numbers = [](const snurra_bands_heard &bands) {
		QJsonArray kept;
		for (float v : bands.raw) kept.append(double(v));
		return kept;
	};
	QJsonObject year = made.value(QStringLiteral("year"));
	year.insert(QStringLiteral("bands"), numbers(heard.whole));
	if (!heard.years.empty()) {
		QJsonArray parts;
		for (const snurra_year_part &part : heard.years) parts.append(QJsonArray{ part.from, part.year.year, part.year.spread });
		year.insert(QStringLiteral("parts"), parts);
	}
	if (!heard.genres.empty()) {
		QJsonArray parts;
		for (const snurra_bands_part &part : heard.genres) parts.append(QJsonObject{ { QStringLiteral("from"), part.from }, { QStringLiteral("bands"), numbers(part.bands) } });
		year.insert(QStringLiteral("genre_parts"), parts);
	}
	made.insert(QStringLiteral("year"), year);
	return true;
}
}

const snurra_scan_pipeline &snurra_scan_all() {
	static const snurra_scan_pipeline all = [] {
		std::vector<snurra_scan_step> steps;
		{
			snurra_scan_step hearing;
			hearing.name = QStringLiteral("hearing");
			hearing.gives = { { QStringLiteral("beats"), BEATS_QUICK, BEATS_FULL }, { QStringLiteral("key"), KEY_QUICK, KEY_FULL },
				          { QStringLiteral("loudness"), LOUDNESS_QUICK, LOUDNESS_FULL }, { QStringLiteral("repeats"), REPEATS_QUICK, REPEATS_FULL } };
			hearing.quick = hear_quick;
			hearing.full = hear_full;
			steps.push_back(hearing);
		}
#ifdef CONFIG_SNURRA_STEMS
		{
			snurra_scan_step stems;
			stems.name = QStringLiteral("separating");
			stems.gives = { { QStringLiteral("stems"), 0, STEMS_FULL } };
			stems.full = separate;
			stems.asked_only = true;
			steps.push_back(stems);
			snurra_scan_step voice;
			voice.name = QStringLiteral("voice");
			voice.gives = { { QStringLiteral("voice"), 0, VOICE_FULL } };
			voice.needs = QStringList{ QStringLiteral("stems") };
			voice.full = hear_voice;
			steps.push_back(voice);
		}
#endif
		{
			snurra_scan_step sections;
			sections.name = QStringLiteral("sections");
			sections.gives = { { QStringLiteral("sections"), 0, SECTIONS_FULL } };
			sections.needs = QStringList{ QStringLiteral("beats") };
			sections.uses = QStringList{ QStringLiteral("repeats"), QStringLiteral("lyrics") };
			sections.full = find_sections;
			steps.push_back(sections);
		}
		{
			snurra_scan_step lyrics;
			lyrics.name = QStringLiteral("lyrics");
			lyrics.gives = { { QStringLiteral("lyrics"), LYRICS_QUICK, LYRICS_FULL } };
			lyrics.quick = [](const snurra_scan_input &input, QHash<QString, QJsonObject> &made) { return put_lyrics(input.path, made); };
			lyrics.quick_alone = true;
#ifdef CONFIG_SNURRA_LYRICS
			lyrics.needs = QStringList{ QStringLiteral("stems") };
			lyrics.full = make_lyrics;
#endif
			lyrics.asked_only = true;
			steps.push_back(lyrics);
		}
		{
			snurra_scan_step catchy;
			catchy.name = QStringLiteral("catchiness");
			catchy.gives = { { QStringLiteral("catchy"), CATCHY_QUICK, CATCHY_FULL } };
			catchy.needs = QStringList{ QStringLiteral("repeats") };
			catchy.uses = QStringList{ QStringLiteral("beats"), QStringLiteral("key"), QStringLiteral("voice"), QStringLiteral("lyrics"), QStringLiteral("year") };
			catchy.quick = catchy.full = rate_catchy;
			steps.push_back(catchy);
		}
		{
			snurra_scan_step year;
			year.name = QStringLiteral("year");
			year.gives = { { QStringLiteral("year"), SNURRA_YEAR_QUICK_VERSION, SNURRA_YEAR_VERSION } };
			year.quick = [](const snurra_scan_input &input, QHash<QString, QJsonObject> &made) { return hear_year(input, true, made); };
			year.full = [](const snurra_scan_input &input, QHash<QString, QJsonObject> &made) { return hear_year(input, false, made); };
			steps.push_back(year);
		}
		{
			snurra_scan_step strikes;
			strikes.name = QStringLiteral("strikes");
			strikes.gives = { { QStringLiteral("strikes"), 0, SNURRA_STRIKES_VERSION } };
			strikes.uses = QStringList{ QStringLiteral("beats"), QStringLiteral("year") };
			strikes.full = hear_strikes;
			steps.push_back(strikes);
		}
		{
			snurra_scan_step genre;
			genre.name = QStringLiteral("genre");
			genre.gives = { { QStringLiteral("genre"), SNURRA_GENRE_VERSION, SNURRA_GENRE_VERSION } };
			genre.uses = QStringList{ QStringLiteral("year"), QStringLiteral("beats"), QStringLiteral("strikes") };
			genre.quick = genre.full = hear_genre;
			steps.push_back(genre);
		}
		{
			snurra_scan_step energy;
			energy.name = QStringLiteral("energy");
			energy.gives = { { QStringLiteral("energy"), SNURRA_ENERGY_VERSION, SNURRA_ENERGY_VERSION } };
			energy.needs = QStringList{ QStringLiteral("year"), QStringLiteral("loudness") };
			energy.uses = QStringList{ QStringLiteral("beats"), QStringLiteral("repeats") };
			energy.quick = energy.full = rate_energy;
			steps.push_back(energy);
		}
		return snurra_scan_pipeline(steps);
	}();
	return all;
}

bool snurra_grid_of(const snurra_scans &scans, int rate, snurra_beat_grid &grid, snurra_scan_tier *tier) {
	const snurra_scanned beats = scans.value(QStringLiteral("beats")), key = scans.value(QStringLiteral("key"));
	if (!beats.known()) return false;
	const double found_at = beats.value.value(QLatin1String("rate")).toDouble(), scale = found_at > 0 ? rate / found_at : 1;
	grid = snurra_beat_grid{};
	grid.rate = rate;
	grid.period = beats.value.value(QLatin1String("period")).toDouble() * scale;
	grid.first = beats.value.value(QLatin1String("first")).toDouble() * scale;
	grid.confidence = beats.value.value(QLatin1String("confidence")).toDouble();
	grid.key = key.value.value(QLatin1String("key")).toInt(-1);
	grid.key_fit = key.value.value(QLatin1String("fit")).toDouble();
	grid.key_profile = std::clamp(key.value.value(QLatin1String("profile")).toInt(-1), -1, 23);
	const double key_rate = key.value.value(QLatin1String("rate")).toDouble();
	for (const QJsonValue &one : key.value.value(QLatin1String("parts")).toArray()) {
		const QJsonArray part = one.toArray();
		if (part.size() == 2) grid.key_parts.push_back({ part.at(0).toDouble() * (key_rate > 0 ? rate / key_rate : 1), std::clamp(part.at(1).toInt(-1), -1, 23) });
	}
	const QJsonObject loud = scans.value(QStringLiteral("loudness")).value, repeats = scans.value(QStringLiteral("repeats")).value;
	grid.loudness_known = loud.contains(QLatin1String("lufs"));
	grid.loudness = loud.value(QLatin1String("lufs")).toDouble();
	grid.peak = loud.value(QLatin1String("peak")).toDouble();
	grid.repeat = float(repeats.value(QLatin1String("repeat")).toDouble(-1));
	grid.hook = float(repeats.value(QLatin1String("hook")).toDouble(-1));
	grid.pulse = float(repeats.value(QLatin1String("pulse")).toDouble(-1));
	grid.hook_at = repeats.value(QLatin1String("hook_at")).toDouble(-1);
	if (grid.hook_at >= 0 && repeats.value(QLatin1String("rate")).toDouble() > 0) grid.hook_at *= rate / repeats.value(QLatin1String("rate")).toDouble();
	grid.complete = beats.tier == SNURRA_SCAN_FULL;
	if (tier) *tier = key.known() ? std::min(beats.tier, key.tier) : beats.tier;
	return true;
}

snurra_sound_parts::year_t snurra_sound_parts::year_at(double seconds) const {
	year_t here{ 0, year, spread };
	for (const year_t &part : years) {
		if (part.from > seconds) break;
		here = part;
	}
	return here;
}

snurra_sound_parts::genre_t snurra_sound_parts::genre_at(double seconds) const {
	genre_t here{ 0, genre, genre_sure };
	for (const genre_t &part : genres) {
		if (part.from > seconds) break;
		here = part;
	}
	return here;
}

snurra_sound_parts snurra_sound_parts_of(const snurra_scans &scans) {
	snurra_sound_parts out;
	const QJsonObject year = scans.value(QStringLiteral("year")).value, genre = scans.value(QStringLiteral("genre")).value;
	out.year = year.value(QLatin1String("year")).toInt();
	out.spread = year.value(QLatin1String("spread")).toInt();
	for (const QJsonValue &one : year.value(QLatin1String("parts")).toArray()) {
		const QJsonArray part = one.toArray();
		if (part.size() == 3 && part.at(1).toInt() > 0) out.years.push_back({ part.at(0).toDouble(), part.at(1).toInt(), part.at(2).toInt() });
	}
	out.genre = genre_named(genre);
	out.genre_sure = genre_named_sure(genre);
	for (const QJsonValue &one : genre.value(QLatin1String("parts")).toArray()) {
		const QJsonObject part = one.toObject();
		out.genres.push_back({ part.value(QLatin1String("from")).toDouble(), genre_named(part), genre_named_sure(part) });
	}
	return out;
}

snurra_scans snurra_known_scans(const QString &path) {
	snurra_scans known = snurra_kept_scans(path);
	const snurra_scan_pipeline &all = snurra_scan_all();
	auto take = [&](const QString &name, int version, const QJsonObject &value) {
		const snurra_scanned was = known.value(name);
		/* One refused gives way to another, not to the same. */
		if (value.isEmpty() || (was.tier == SNURRA_SCAN_FULL && (was.refused.isEmpty() || was.refused == value))) return;
		snurra_scanned one;
		one.tier = SNURRA_SCAN_FULL;
		one.version = version;
		one.value = value;
		if (const snurra_scan_step *step = all.step_for(name)) one.from = snurra_scan_pipeline::stamp(*step, known);
		known.insert(name, one);
	};
	/* What was found before there was a pipeline, in its order. */
	snurra_beat_grid grid;
	if (snurra_cached_beats(path, -1, RATE, grid) && grid.complete) {
		QHash<QString, QJsonObject> made;
		put_hearing(grid, made);
		for (const char *name : { "beats", "key", "loudness", "repeats" }) take(QLatin1String(name), qstrcmp(name, "beats") == 0 ? BEATS_FULL : qstrcmp(name, "key") == 0 ? KEY_FULL : 1, made.value(QLatin1String(name)));
	}
	/* A grid set by hand, over whatever was found: and what was made of
	 * the one found is made again, its stamp another. */
	snurra_beat_grid hand;
	hand.rate = RATE;
	if (snurra_hand_over(path, -1, hand)) {
		snurra_scanned &beats = known[QStringLiteral("beats")];
		beats.tier = SNURRA_SCAN_FULL;
		beats.version = BEATS_FULL;
		beats.refused = {};
		beats.value = { { QStringLiteral("period"), hand.period }, { QStringLiteral("first"), hand.first }, { QStringLiteral("rate"), RATE },
			        { QStringLiteral("bpm"), std::round(hand.bpm() * 1000) / 1000 }, { QStringLiteral("confidence"), 100 }, { QStringLiteral("hand"), true } };
	}
#ifdef CONFIG_SNURRA_STEMS
	const QString stems = snurra_stem_names(path).isEmpty() ? snurra_separation::kept(path) : path;
	/* The same file as refused, given again: another was made over it, as
	 * kept() gives none that is refused. */
	if (!stems.isEmpty()) {
		if (!known.value(QStringLiteral("stems")).refused.isEmpty()) known.remove(QStringLiteral("stems"));
		take(QStringLiteral("stems"), STEMS_FULL, { { QStringLiteral("file"), stems } });
	}
#endif
	/* Other lyrics came since those refused: looked at again. */
	if (!known.value(QStringLiteral("lyrics")).refused.isEmpty() && !snurra_lyrics_file(path).isEmpty()) known.remove(QStringLiteral("lyrics"));
	return known;
}

bool snurra_refuse_scan(const QString &path, const QString &name, bool wrong, snurra_scans &known) {
	const auto at = known.find(name);
	if (at == known.end() || at->refused.isEmpty() != wrong) return false;
	if (wrong && (at->value.isEmpty() || at->value.value(QLatin1String("hand")).toBool())) return false;
#ifdef CONFIG_SNURRA_STEMS
	/* The file is its own stems: there are no others to use instead. */
	if (name == QLatin1String("stems") && !snurra_stem_names(path).isEmpty()) return false;
#endif
	if (wrong) {
		at->refused = at->value;
		at->value = snurra_scan_pipeline::without(name, at->value);
	} else {
		at->value = at->refused;
		at->refused = {};
	}
	if (name == QLatin1String("beats") || name == QLatin1String("key")) {
		snurra_beat_grid grid;
		if (at->tier == SNURRA_SCAN_FULL && snurra_grid_of(known, RATE, grid)) snurra_cache_beats(path, -1, grid);
	} else if (name == QLatin1String("sections")) {
		snurra_beat_grid grid;
		if (!wrong) snurra_forget_structure(path, -1);
		else if (snurra_grid_of(known, RATE, grid)) snurra_cache_structure(path, -1, grid, {});
	} else if (name == QLatin1String("lyrics")) {
		if (wrong) {
			snurra_keep_verdict(path, SNURRA_LYRICS_REFUSED);
			snurra_put_lyrics_beside(path);   /* those snurra wrote there go */
		} else {
			snurra_forget_verdict(path);
		}
	}
#ifdef CONFIG_SNURRA_STEMS
	else if (name == QLatin1String("stems")) snurra_separation::refuse(path, wrong);
#endif
	qCInfo(steps_log, "%s: its %s %s", qUtf8Printable(path), qUtf8Printable(name), wrong ? "refused by a person" : "taken back, right after all");
	return true;
}
