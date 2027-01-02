#include "snurra/voice_follower.h"

#include <QLoggingCategory>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <random>

#include "snurra/fill.h"
#include "snurra/app_state.h"

Q_LOGGING_CATEGORY(voice_log, "snurra.follower.voice", QtInfoMsg)

namespace {
/* How strong a place in the bar is. */
constexpr float METRIC[16] = { 1.0f, 0.15f, 0.45f, 0.2f, 0.8f, 0.15f, 0.45f, 0.2f, 0.9f, 0.15f, 0.45f, 0.2f, 0.8f, 0.15f, 0.45f, 0.25f };

int64_t floor_div(int64_t a, int64_t b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }

uint32_t mixed(uint32_t a, uint32_t b) {
	uint32_t h = a * 2654435761u ^ (b + 0x9e3779b9u + (a << 6) + (a >> 2));
	h ^= h >> 15;
	return h * 2246822519u ^ (h >> 13);
}
float chance_of(uint32_t h) { return float(h & 0xffffffu) / float(0x1000000); }

/* A part's way over, in three bits. */
constexpr int OVER[8] = { 0, 3, 4, 5, 7, 8, 9, 12 };
uint32_t over_code(int semitones) {
	for (uint32_t i = 0; i < 8; ++i)
		if (OVER[i] == semitones) return i;
	return 0;
}

/* The notes of `key` (beats.h's), or of C major's for none. */
bool in_key(int note, int key) {
	static constexpr int MAJOR = 0xab5, MINOR = 0x5ad;   /* a bit a semitone over the root */
	const int root = key < 0 ? 0 : key % 12;
	return ((key >= 12 ? MINOR : MAJOR) >> (((note - root) % 12 + 12) % 12)) & 1;
}
bool in_chord(int note, const snurra_bass_chord &chord) {
	const int over = ((note - chord.root) % 12 + 12) % 12;
	return over == 0 || over == 7 || over == (chord.minor ? 3 : 4);
}
}

uint32_t snurra_voice_pack(const snurra_voice_step &step) {
	if (!step.on) return 0;
	return 1u | uint32_t(step.table & 7) << 1 | uint32_t(step.syllable & 255) << 4 | uint32_t(std::clamp(step.note, 0, 127)) << 12
	       | uint32_t(std::clamp<long>(std::lround(step.steps * 2), 1, 63)) << 19 | over_code(step.up[0]) << 25 | over_code(step.up[1]) << 28 | (step.strong ? 1u : 0u) << 31;
}

snurra_voice_step snurra_voice_unpack(uint32_t word) {
	snurra_voice_step step;
	step.on = word & 1;
	step.table = int(word >> 1 & 7);
	step.syllable = int(word >> 4 & 255);
	step.note = int(word >> 12 & 127);
	step.steps = float(word >> 19 & 63) / 2;
	step.up[0] = OVER[word >> 25 & 7];
	step.up[1] = OVER[word >> 28 & 7];
	step.strong = word >> 31;
	return step;
}

/*
 * Every way of putting the syllables on sixteenths in their order is
 * weighed, and the best taken (a table over syllable and place): what is
 * leaned on wants a strong place, each wants to come after the last by its
 * share of the bars, more after a word's end, and a little chance decides
 * between what is as good.
 */
std::vector<int> snurra_voice_composer::rhythm(size_t which, const snurra_voice_params &asked, double sixteenth_s, uint32_t variant, int &bars) const {
	const std::vector<snurra_syllable> &line = m_lines[which];
	const int count = int(line.size());
	int held = 0;
	for (const snurra_syllable &one : line) held += one.holds;
	const double a_bar = 3 + 11 * double(std::clamp(asked.busy, 0.0f, 1.0f));
	/* No closer than a mouth can: some 110 ms. */
	const int least = std::max(1, int(std::ceil(0.11 / std::max(0.03, sixteenth_s) - 0.05)));
	const int most = std::max(1, 15 / least);
	bars = std::max(1, int(std::ceil(double(count) / std::min(a_bar, double(most)) + held * 0.25 - 0.2)));
	if (bars == 3) bars = 4;
	else if (bars > 4) bars = (bars + 3) / 4 * 4;
	bars = std::min(bars, 64);
	const int places = 16 * bars;
	const double share = double(places - 3) / std::max(1, count + 4 * held);
	const float push = std::clamp(asked.push, -1.0f, 1.0f);
	std::vector<std::vector<float>> best(size_t(count), std::vector<float>(size_t(places), -1e9f));
	std::vector<std::vector<int>> from(size_t(count), std::vector<int>(size_t(places), -1));
	auto worth = [&](int i, int p) {
		const int in_bar = p % 16;
		float strong = METRIC[in_bar];
		/* Off the beats: their halves are the strong ones. */
		if (push < 0) strong = strong * (1 + push) - push * (in_bar % 4 == 2 ? 1.0f : in_bar % 4 == 0 ? 0.1f : 0.3f);
		else if (in_bar % 2) strong *= 1 - 0.8f * push;
		const float lean = line[size_t(i)].stressed ? 1.5f : 0.45f;
		return lean * strong + 0.12f * chance_of(mixed(mixed(m_seed, variant), uint32_t(i * 131 + p)));
	};
	for (int p = 0; p < places; ++p) best[0][size_t(p)] = worth(0, p) - 0.35f * float(std::abs(push < 0 ? p - 2 : p));
	for (int i = 1; i < count; ++i) {
		const snurra_syllable &before = line[size_t(i - 1)];
		const double ideal = std::max<double>(least, share * ((before.ends_word ? 1.2 : 0.85) + 4 * before.holds));
		for (int p = i * least; p < places; ++p) {
			const float here = worth(i, p);
			for (int q = std::max(0, p - 32); q <= p - least; ++q) {
				if (best[size_t(i - 1)][size_t(q)] < -1e8f) continue;
				const double off = (p - q - ideal) / std::max(1.5, ideal);
				const float total = best[size_t(i - 1)][size_t(q)] + here - float(0.8 * off * off);
				if (total > best[size_t(i)][size_t(p)]) {
					best[size_t(i)][size_t(p)] = total;
					from[size_t(i)][size_t(p)] = q;
				}
			}
		}
	}
	int at = -1;
	for (int p = 0; p < places; ++p)
		if (best[size_t(count - 1)][size_t(p)] > -1e8f && (at < 0 || best[size_t(count - 1)][size_t(p)] - (p > places - 2 ? 0.6f : 0) > best[size_t(count - 1)][size_t(at)])) at = p;
	std::vector<int> on(size_t(count), -1);
	for (int i = count - 1; i >= 0 && at >= 0; --i) {
		on[size_t(i)] = at;
		at = from[size_t(i)][size_t(at)];
	}
	return on;
}

snurra_voice_bar snurra_voice_composer::compose(int64_t bar, const snurra_bass_beat beats[4], int key, const snurra_voice_params &asked, double sixteenth_s, int once) const {
	snurra_voice_bar steps;
	if (bar < 0 || m_lines.empty()) return steps;
	/* Which line this bar is of, and which of its bars: each takes its own
	 * and its rest. */
	const int rest = int(std::lround(std::clamp(asked.space, 0.0f, 0.99f) * 8));
	size_t which = 0;
	int64_t into = bar, round = 0;
	int bars = 1;
	if (once >= 0) {
		which = size_t(once) % m_lines.size();
		rhythm(which, asked, sixteenth_s, 0, bars);
		if (into >= bars) return steps;
		round = once / int(m_lines.size());
	} else {
		std::vector<int> long_is(m_lines.size());
		int64_t all = 0;
		for (size_t i = 0; i < m_lines.size(); ++i) {
			rhythm(i, asked, sixteenth_s, 0, long_is[i]);
			all += long_is[i] + rest;
		}
		round = bar / all;
		into = bar % all;
		while (into >= long_is[which] + rest) into -= long_is[which++] + rest;
		if (into >= long_is[which]) return steps;
	}
	const std::vector<snurra_syllable> &line = m_lines[which];
	/* Another way of it this time round, as memory lets go. */
	const float loose = 1 - std::clamp(asked.memory, 0.0f, 1.0f);
	const uint32_t variant = chance_of(mixed(mixed(m_seed, uint32_t(round)), uint32_t(which) + 77)) < loose ? uint32_t(round) + 1 : 0;
	const std::vector<int> on = rhythm(which, asked, sixteenth_s, variant, bars);
	int first = 0;
	for (size_t i = 0; i < which; ++i) first += int(m_lines[i].size());

	std::array<float, 12> whole{};
	for (int b = 0; b < 4; ++b)
		for (int pc = 0; pc < 12; ++pc) whole[size_t(pc)] += beats[b].chroma[size_t(pc)];
	snurra_bass_chord chords[4];
	for (int b = 0; b < 4; ++b) chords[b] = snurra_bass_chord_of(beats[b].chroma, key, 0.9f, whole);

	const float sing = std::clamp(asked.sing, 0.0f, 1.0f);
	const snurra_voice_kind &kind = snurra_voice_kind_at(asked.sound.kind);
	const int base = int(std::lround(kind.home)) + std::clamp(asked.pitch, -24, 24);
	const int reach = int(std::lround(std::max(0.0f, (sing - 0.35f) / 0.65f) * 8));   /* steps of the scale */
	const int others = kind.chord ? 2 : asked.parts >= 2.0f / 3 ? 2 : asked.parts >= 1.0f / 3 ? 1 : 0;
	/* The tune: a walk by steps of the scale, drawn for the line and kept
	 * with it, home again at its end; what it comes to is the chords'. */
	std::vector<int> walk(line.size(), 0);
	int step = reach / 3;
	for (size_t i = 0; i < line.size(); ++i) {
		const uint32_t draw = mixed(mixed(m_seed + 5, variant * 31 + uint32_t(which)), uint32_t(i));
		static constexpr int MOVES[8] = { -2, -1, -1, 0, 0, 1, 1, 2 };
		if (i > 0) step += MOVES[draw & 7] + (line[i].stressed && (draw >> 3 & 3) == 0 ? 2 : 0);
		if (step < 0) step = -step;
		if (step > reach) step = std::max(0, 2 * reach - step);
		walk[i] = line[i].ends_line ? std::min(step, 0) : step;
	}
	int last = base;
	for (size_t i = 0; i < line.size(); ++i) {
		const int at = on[i];
		if (at < 0) continue;
		const int next = i + 1 < line.size() ? on[i + 1] : std::min(16 * (bars + (rest > 0 ? 1 : 0)), at + 5 + 4 * line[i].holds);
		const snurra_bass_chord &chord = chords[(at % 16) / 4];
		int note;
		if (sing < 0.2f) {
			/* Talk: about its own place, sinking along the line. */
			note = base + int(std::lround(2.0 - 4.0 * double(i) / double(line.size())));
		} else {
			/* From the chord's root nearest its place, so many steps of
			 * the scale up; a strong one on the chord. */
			int root = base - 6 + ((chord.root - (base - 6)) % 12 + 12) % 12;
			note = root;
			for (int left = walk[i]; left > 0;)
				if (in_key(++note, key)) --left;
			const bool strong = at % 4 == 0 || line[i].ends_line || reach == 0;
			for (int by = 0; by < 7; ++by) {
				const bool up = strong ? in_chord(note + by, chord) : in_key(note + by, key), down = strong ? in_chord(note - by, chord) : in_key(note - by, key);
				if (!up && !down) continue;
				/* Nearest, and of two the one nearer the note before. */
				note += up && (!down || std::abs(note + by - last) <= std::abs(note - by - last)) ? by : -by;
				break;
			}
			last = note;
		}
		if (at / 16 != into) continue;
		snurra_voice_step &is = steps[size_t(at % 16)];
		is.on = true;
		is.syllable = first + int(i);
		is.note = std::clamp(note, 20, 100);
		is.strong = line[i].stressed;
		const float until = float(std::max(1, next - at));
		is.steps = std::max(0.5f, until * (0.3f + 0.7f * std::clamp(asked.length, 0.0f, 1.0f)));
		if (others > 0 && sing >= 0.2f) {
			int found = 0;
			for (int over = 3; over <= 12 && found < others; ++over)
				if (in_chord(is.note + over, chord) && over_code(over)) is.up[found++] = over;
		}
	}
	return steps;
}

/* ---- the live follower ---- */

snurra_voice_follower::snurra_voice_follower(uint32_t seed) : snurra_follower("other", true), m_composer(seed) {
	set_params(snurra_voice_params());
	start();
}

snurra_voice_follower::~snurra_voice_follower() {
	stop();
	m_making_stop.store(true);
	if (m_making.joinable()) m_making.join();
}

QString snurra_voice_follower::person_failed() const {
	std::lock_guard<std::mutex> hold(m_take_lock);
	return m_person_state.load(std::memory_order_relaxed) == 2 ? m_why : QString();
}

namespace {
int64_t now_ms() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
}

/* The worker's, at each bar composed: a take wanted and not made is begun
 * -- of this table's text in the voice asked -- and one being made that is
 * no longer wanted is stopped. The thread making it puts it in place
 * itself, at once; a render waits for it. */
void snurra_voice_follower::want_take() {
	want_take_now();
	/* A render waits for it: it would be over before the voice was made. */
	if (conducted() && m_making.joinable()) {
		qCDebug(voice_log, "a render waits for %s to say the words", m_making_voice.constData());
		m_making.join();
	}
}

void snurra_voice_follower::want_take_now() {
	const QByteArray &wanted = m_asked.person;
	if (m_making.joinable() && m_making_done.load()) m_making.join();
	std::lock_guard<std::mutex> hold(m_take_lock);
	/* What the callback may still be saying is let go of some seconds on. */
	const int64_t now = now_ms();
	m_old.erase(std::remove_if(m_old.begin(), m_old.end(), [now](const auto &one) { return now - one.first > 5000; }), m_old.end());
	if (wanted.isEmpty()) {
		if (m_making.joinable()) m_making_stop.store(true);
		m_person_state.store(0, std::memory_order_relaxed);
		return;
	}
	const size_t t = size_t(m_table);
	if (m_making.joinable()) {
		if (m_making_table != m_table || m_making_voice != wanted) m_making_stop.store(true);
		return;
	}
	if (m_take_voice[t] == wanted) return;
	const snurra_person_voice *voice = snurra_person_voice_named(wanted);
	if (!voice) {
		m_why = QStringLiteral("the voice %1 is not installed").arg(QString::fromUtf8(wanted));
		m_take_voice[t] = wanted;
		m_person_state.store(2, std::memory_order_relaxed);
		qCWarning(voice_log, "the voice %s asked for is not installed", wanted.constData());
		return;
	}
	m_making_table = m_table;
	m_making_voice = wanted;
	m_making_stop.store(false);
	m_making_done.store(false);
	m_person_state.store(1, std::memory_order_relaxed);
	qCDebug(voice_log, "the words to be said by %s", wanted.constData());
	m_making = std::thread([this, one = *voice, lines = m_composer.lines(), t] {
		snurra_name_thread("snurra voices");
		auto take = std::make_unique<snurra_person_take>();
		QString why;
		const bool made = snurra_person_say(one, lines, *take, why, &m_making_stop);
		{
			std::lock_guard<std::mutex> hold(m_take_lock);
			if (made && !m_making_stop.load()) {
				if (m_owned[t]) m_old.emplace_back(now_ms(), std::move(m_owned[t]));
				m_owned[t] = std::move(take);
				m_take_voice[t] = one.word;
				m_takes[t].store(m_owned[t].get(), std::memory_order_release);
				m_person_state.store(0, std::memory_order_relaxed);
			} else if (!m_making_stop.load()) {
				qCWarning(voice_log, "the voice %s could not say the words: %s", one.word.constData(), qPrintable(why));
				m_why = why;
				m_take_voice[t] = one.word;   /* not again until asked again */
				m_person_state.store(2, std::memory_order_relaxed);
			}
		}
		m_making_done.store(true);
		wake();
	});
}

const snurra_person_take *snurra_voice_follower::take_of(const snurra_voice_step &is) const {
	if (!m_person_on.load(std::memory_order_relaxed)) return nullptr;
	const snurra_person_take *take = m_takes[size_t(is.table)].load(std::memory_order_acquire);
	return take && take->has(size_t(is.syllable)) ? take : nullptr;
}

void snurra_voice_follower::set_params(const snurra_voice_params &asked) {
	{
		std::lock_guard<std::mutex> hold(lock());
		m_params = asked;
		asked_again();
	}
	const snurra_voice_sound &s = asked.sound;
	const float all[8] = { s.robot, s.size, s.breath, s.vibrato, s.bright, s.glide, s.width, s.level };
	for (size_t i = 0; i < 8; ++i) m_sound[i].store(all[i], std::memory_order_relaxed);
	m_kind.store(s.kind, std::memory_order_relaxed);
	m_talk.store(std::clamp(1 - (asked.sing - 0.1f) / 0.15f, 0.0f, 1.0f), std::memory_order_relaxed);
	m_person_on.store(!asked.person.isEmpty(), std::memory_order_relaxed);
	wake();
}

void snurra_voice_follower::set_text(const QString &text) {
	{
		std::lock_guard<std::mutex> hold(lock());
		if (text == m_text) return;
		m_text = text;
		asked_again();
	}
	wake();
}

void snurra_voice_follower::say() {
	const int64_t next = std::max<int64_t>(0, bar_now() + 1);
	{
		std::lock_guard<std::mutex> hold(lock());
		m_from_before = m_from;
		m_from = next;
		++m_once;
		asked_again();
	}
	qCDebug(voice_log, "asked to say it from bar %lld", (long long)next);
	wake();
}

void snurra_voice_follower::take_asked() {
	m_asked = m_params;
	m_text_asked = m_text;
	m_from_asked = m_from;
	m_before_asked = m_from_before;
	m_once_asked = m_once;
}

void snurra_voice_follower::hear(int64_t index, const float *mix, int64_t frames, const float *stem, int64_t stem_frames, int rate) {
	snurra_bass_beat beat;
	if (frames > 0) beat = snurra_bass_hear(stem && stem_frames > 0 ? stem : mix, stem && stem_frames > 0 ? stem_frames : frames, rate);
	m_heard[index] = beat;
	heard_notes(index, beat.chroma);
}

std::array<uint32_t, 16> snurra_voice_follower::compose(int64_t bar, const lead_t &lead) {
	if (!m_made || m_text_asked != m_text_made) {
		m_text_made = m_text_asked;
		m_made = true;
		m_composer.set_lines(snurra_speech_lines(m_text_made, true));
		m_table = (m_table + 1) % TABLES;
		size_t i = 0;
		for (const std::vector<snurra_syllable> &line : m_composer.lines())
			for (const snurra_syllable &one : line) m_tables[size_t(m_table)][i++] = one;
		{
			std::lock_guard<std::mutex> hold(m_take_lock);
			m_takes[size_t(m_table)].store(nullptr, std::memory_order_release);
			if (m_owned[size_t(m_table)]) m_old.emplace_back(now_ms(), std::move(m_owned[size_t(m_table)]));
			m_take_voice[size_t(m_table)].clear();
		}
		qCDebug(voice_log, "%d lines, %d syllables to say", int(m_composer.lines().size()), int(i));
	}
	want_take();
	snurra_bass_beat beats[4];
	for (int b = 0; b < 4; ++b) {
		const auto known = m_heard.find(4 * bar + b);
		if (known != m_heard.end()) beats[b] = known->second;
	}
	const double beat_s = lead.rate > 0 && lead.tempo > 0 ? (lead.frame_of(double(4 * bar + 2)) - lead.frame_of(double(4 * bar + 1))) / lead.rate / lead.tempo : 0.5;
	const bool asked_only = m_asked.space >= 0.995f;
	/* A bar begun before it was asked again goes on as it was. */
	const int64_t from = bar >= m_from_asked ? m_from_asked : m_before_asked;
	snurra_voice_bar steps;
	const int key = key_at(bar, lead);
	if (!asked_only) steps = m_composer.compose(bar - from, beats, key, m_asked, beat_s / 4);
	else if (const int line = bar >= m_from_asked ? m_once_asked : m_once_asked - 1; line >= 0)
		steps = m_composer.compose(bar - from, beats, key, m_asked, beat_s / 4, line);
	std::array<uint32_t, 16> words{};
	for (size_t s = 0; s < 16; ++s) {
		steps[s].table = m_table;
		words[s] = snurra_voice_pack(steps[s]);
	}
	return words;
}

/* A fill is the syllable just said, over and over: the chop a sampler
 * makes of a voice. */
void snurra_voice_follower::fill_in(int64_t, const lead_t &, const snurra_fill &fill, const std::array<uint32_t, 16> *, std::array<uint32_t, 16> &words) {
	uint32_t chop = 0;
	for (int s = 0; s < 16; ++s)
		if (words[size_t(s)] && (!chop || s <= fill.from)) chop = words[size_t(s)];
	if (!chop) return;
	snurra_voice_step is = snurra_voice_unpack(chop);
	for (int s = fill.from; s < 16; ++s) {
		const int into = s - fill.from;
		bool on = false;
		switch (fill.kind) {
		case SNURRA_FILL_HITS: on = into % 3 == 0 && into <= 6; break;
		case SNURRA_FILL_BREAK: on = s >= 14; break;
		case SNURRA_FILL_LINEAR: on = into % 2 == 0; break;
		default: on = into % 2 == 0 || s >= 12; break;
		}
		is.steps = 1;
		words[size_t(s)] = on ? snurra_voice_pack(is) : 0;
	}
}

bool snurra_voice_follower::bar_of(int64_t bar, snurra_voice_bar &steps) const {
	std::array<uint32_t, 16> words;
	if (!words_of(bar, words)) return false;
	for (size_t s = 0; s < 16; ++s) steps[s] = snurra_voice_unpack(words[s]);
	return true;
}

/* ---- the callback's ---- */

/* The first one after sixteenth `step`, up to `within` on. */
bool snurra_voice_follower::next_after(int64_t step, int64_t within, int64_t &found, snurra_voice_step &is) const {
	std::array<uint32_t, 16> words;
	int64_t have = INT64_MIN;
	for (int64_t s = step + 1; s <= step + within; ++s) {
		const int64_t bar = floor_div(s, 16);
		if (bar != have) {
			if (!words_of(bar, words)) return false;
			have = bar;
		}
		if (const uint32_t word = words[size_t(s - 16 * bar)]) {
			found = s;
			is = snurra_voice_unpack(word);
			return true;
		}
	}
	return false;
}

/* When one is begun for its vowel to be on its sixteenth: not before the
 * one said now has had most of its own. */
double snurra_voice_follower::begins(int64_t step, const snurra_voice_step &is, double sixteenth) const {
	const snurra_person_take *take = take_of(is);
	const snurra_person_take::place_t *place = take ? &take->places[size_t(is.syllable)] : nullptr;
	const double lead = (place ? double(place->vowel - place->start) / take->rate : snurra_voice_synth::lead_of(syllable_of(is))) / sixteenth;
	double at = double(step) - lead;
	if (m_said != INT64_MIN && m_said < step) at = std::max(at, double(m_said) + 0.45 * double(step - m_said));
	return at;
}

void snurra_voice_follower::begin_one(int64_t step, const snurra_voice_step &is, double lead_s, double sixteenth) {
	m_said = step;
	snurra_voice_note note;
	note.syllable = syllable_of(is);
	const float talk = m_talk.load(std::memory_order_relaxed);
	/* Talk has no key to be moved with. */
	note.note = float(is.note + (talk > 0.5f ? 0 : m_transpose));
	note.talk = talk;
	for (int i = 0; i < 2; ++i) note.up[i] = float(is.up[i]);
	note.velocity = is.strong ? 1.0f : 0.78f;
	double ends = double(step) + double(is.steps);
	int64_t then = 0;
	snurra_voice_step next;
	if (next_after(step, 32, then, next)) ends = std::min(ends, begins(then, next, sixteenth));
	note.seconds = std::max(0.05, (ends - double(step)) * sixteenth);
	if (m_person_on.load(std::memory_order_relaxed)) {
		/* Said by the person, once made; till then not at all. */
		if (const snurra_person_take *take = take_of(is))
			m_person.say(take, size_t(is.syllable), std::max(0.0, lead_s), note.seconds, note.velocity, talk > 0.5f ? -1.0f : note.note,
			             0.6f * m_sound[3].load(std::memory_order_relaxed), note.up);
		return;
	}
	m_voice.say(note, std::max(0.0, lead_s));
}

void snurra_voice_follower::begin_step(int64_t step, uint32_t word, int, int transpose) {
	m_transpose = transpose;
	/* Not begun before it -- turned on just here, or a deck set down in
	 * the middle -- it begins with its vowel. */
	if (word && step > m_said) {
		const double sixteenth = sixteenth_seconds();
		if (sixteenth > 0) begin_one(step, snurra_voice_unpack(word), 0, sixteenth);
	}
}

double snurra_voice_follower::act(double at, int) {
	const double sixteenth = sixteenth_seconds();
	if (sixteenth <= 0) return NEVER;
	for (int tries = 0; tries < 4; ++tries) {
		int64_t step = 0;
		snurra_voice_step is;
		if (!next_after(std::max(m_said, int64_t(std::floor(at))), 5, step, is)) return NEVER;
		const double begin = begins(step, is, sixteenth);
		if (begin > at + 1e-6) return begin;
		begin_one(step, is, (double(step) - at) * sixteenth, sixteenth);
	}
	return NEVER;
}

void snurra_voice_follower::let_go() {
	m_said = INT64_MIN;
	m_voice.hush();
	m_person.hush();
}

void snurra_voice_follower::sound(float *out, int frames, int rate) {
	snurra_voice_sound s;
	s.kind = m_kind.load(std::memory_order_relaxed);
	float *const all[8] = { &s.robot, &s.size, &s.breath, &s.vibrato, &s.bright, &s.glide, &s.width, &s.level };
	for (size_t i = 0; i < 8; ++i) *all[i] = m_sound[i].load(std::memory_order_relaxed);
	m_voice.render_add(out, frames, rate, s);
	m_person.render_add(out, frames, rate, { s.robot, s.size, s.breath, s.bright, s.glide, s.width, s.level });
}
