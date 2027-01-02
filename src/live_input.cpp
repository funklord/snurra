#include "snurra/live_input.h"

#include <QCoreApplication>
#include <QHash>
#include <QLoggingCategory>
#include <QSet>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <utility>

#include "snurra/clock.h"
#include "snurra/own_sound.h"
#ifdef CONFIG_SNURRA_FX
#include "snurra/fx.h"
#endif
#include "snurra/genre.h"
#ifdef CONFIG_SNURRA_KNOWN
#include "snurra/known_tunes.h"
#endif
#include "snurra/source.h"
#include "snurra/year.h"
#include "snurra/app_state.h"

Q_LOGGING_CATEGORY(live_input_log, "snurra.input", QtInfoMsg)

namespace {
/* What the ear hears at a time, how little it makes do with at first, and
 * how often it listens. */
constexpr double EAR_S = 16, LEAST_S = 8, EVERY_S = 2;
/* Under this nothing is playing: a quiet room through a phone's
 * microphone is some -60 dBFS. */
constexpr float QUIET = 0.0018f;   /* -55 dBFS */
/* How many beats back a beat to come is taken from. */
constexpr int PHRASE = 16;

/* The inputs whose beats are followed, by their leads' names. */
std::mutex named_lock;
QHash<QString, std::weak_ptr<snurra_live_input>> &named() {
	static QHash<QString, std::weak_ptr<snurra_live_input>> all;
	return all;
}

class heard_source : public snurra_source {
public:
	explicit heard_source(std::vector<float> mono) : m_mono(std::move(mono)) {}
	int read(float *out, int frames) override {
		const int n = int(std::clamp<int64_t>(length() - m_at, 0, frames));
		for (int i = 0; i < n; ++i) out[2 * i] = out[2 * i + 1] = m_mono[size_t(m_at + i)];
		m_at += n;
		return n;
	}
	bool at_end() const override { return m_at >= length(); }
	void seek(int64_t frame) override { m_at = std::clamp<int64_t>(frame, 0, length()); }
	int64_t position() const override { return m_at; }
	int64_t length() const override { return int64_t(m_mono.size()); }

private:
	std::vector<float> m_mono;
	int64_t m_at = 0;
};
}

/* A lead's frames: the beat as named, so many frames each from 0, laid on
 * the beats as they came. */
class live_source : public snurra_source {
public:
	live_source(std::shared_ptr<snurra_live_input> input, QString name) : m_input(std::move(input)), m_name(std::move(name)) {}
	int read(float *out, int frames) override {
		double anchor, now, named_at;
		{
			std::lock_guard<std::mutex> hold(m_input->m_lock);
			if (m_input->m_name != m_name) return 0;
			anchor = m_input->m_anchor;
			now = m_input->m_beat_now;
			named_at = m_input->m_beat_named;
		}
		const double newest = double(m_input->newest()) - 2, oldest = std::max(0.0, newest - double(snurra_live_input::MONO) * 0.95);
		/* A phrase back, or a bar while less than a phrase has come. */
		const double back = (newest - oldest > (PHRASE + 2) * now ? PHRASE : 4) * now;
		for (int i = 0; i < frames; ++i, ++m_at) {
			const double beat = double(m_at) / named_at;
			double place = anchor + beat * now;
			/* By whole beats, so one beat is all from one place. */
			const double ends = anchor + (std::floor(beat) + 1) * now;
			if (ends > newest) place -= std::ceil((ends - newest) / back) * back;
			float v = 0;
			if (place >= oldest) {
				const int64_t at = int64_t(std::floor(place));
				const float part = float(place - double(at));
				v = m_input->mono(at) * (1 - part) + m_input->mono(at + 1) * part;
			}
			out[2 * i] = out[2 * i + 1] = v;
		}
		return frames;
	}
	bool at_end() const override { return false; }
	void seek(int64_t frame) override { m_at = frame; }
	int64_t position() const override { return m_at; }
	int64_t length() const override { return int64_t(1) << 40; }

private:
	std::shared_ptr<snurra_live_input> m_input;
	QString m_name;
	int64_t m_at = 0;
};

std::unique_ptr<snurra_source> snurra_live_input::open_source(const QString &name) {
	std::shared_ptr<snurra_live_input> input;
	{
		std::lock_guard<std::mutex> hold(named_lock);
		input = named().value(name).lock();
	}
	if (!input) return nullptr;
	return std::make_unique<live_source>(std::move(input), name);
}

std::shared_ptr<snurra_live_input> snurra_live_input::open(const QString &spec, QString *why) {
	std::unique_ptr<snurra_capture> capture = snurra_open_capture(spec, why);
	return capture ? run(std::move(capture), why) : nullptr;
}

std::shared_ptr<snurra_live_input> snurra_live_input::run(std::unique_ptr<snurra_capture> capture, QString *why) {
	auto input = std::make_shared<snurra_live_input>(std::move(capture));
	/* Named before it runs: the ear's names are looked up by weak ones. */
	input->m_name = QStringLiteral("snurra-live:%1-%2").arg(QCoreApplication::applicationPid()).arg(snurra_clock_us());
	{
		std::lock_guard<std::mutex> hold(named_lock);
		named().insert(input->m_name, input);
	}
	snurra_live_input *self = input.get();
	if (!input->m_capture->start([self](const float *stereo, int frames, int64_t us) { self->came(stereo, frames, us); })) {
		qCWarning(live_input_log, "%s opened and would not start", qUtf8Printable(input->name()));
		if (why) *why = QCoreApplication::translate("snurra_capture", "It opened, and would not start");
		return nullptr;
	}
	input->m_ear = std::thread([self] { snurra_name_thread("snurra ear"); self->listen(); });
#ifdef CONFIG_SNURRA_KNOWN
	input->m_namer = std::thread([self] { snurra_name_thread("snurra tunes"); self->name_tune(); });
#endif
	return input;
}

snurra_live_input::snurra_live_input(std::unique_ptr<snurra_capture> capture)
        : m_capture(std::move(capture)), m_rate(m_capture->rate()), m_period(m_capture->period()), m_mono(size_t(MONO)), m_stereo(size_t(2 * STEREO)), m_block(2 * 4096) {}

snurra_live_input::~snurra_live_input() {
	m_stop = true;
	m_capture->stop();
	if (m_ear.joinable()) m_ear.join();
#ifdef CONFIG_SNURRA_KNOWN
	if (m_namer.joinable()) m_namer.join();
#endif
	if (m_own) m_own->set_on(false);
	std::lock_guard<std::mutex> hold(named_lock);
	named().remove(m_name);
}

void snurra_live_input::set_gain_db(float db) { m_gain.store(std::pow(10.0f, std::clamp(db, -60.0f, 60.0f) / 20), std::memory_order_relaxed); }

/* The capture's thread: nothing here locks or allocates. */
void snurra_live_input::came(const float *stereo, int frames, int64_t captured_us) {
	/* Sound lost on the way is a silence as long, so that frames stay as
	 * far apart as the sound was, and a beat found stays where it is. */
	double due = 0;
	if (frame_at(captured_us, due)) {
		const int64_t lost = std::min<int64_t>(int64_t(due) - m_come.load(std::memory_order_relaxed), 3 * m_rate);
		if (lost > m_rate / 50) {
			const int64_t at = m_come.load(std::memory_order_relaxed);
			for (int64_t i = at; i < at + lost; ++i) {
				m_mono[size_t(i & (MONO - 1))].store(0, std::memory_order_relaxed);
				m_stereo[size_t((i & (STEREO - 1)) * 2)].store(0, std::memory_order_relaxed);
				m_stereo[size_t((i & (STEREO - 1)) * 2 + 1)].store(0, std::memory_order_relaxed);
			}
			m_come.store(at + lost, std::memory_order_release);
		}
	}
	const snurra_own_sound *own = m_own_used.load(std::memory_order_acquire);
	const int64_t own_by = m_own_by.load(std::memory_order_relaxed);
	const float own_gain = own_found() * m_gain.load(std::memory_order_relaxed);
	const int side = m_side.load(std::memory_order_relaxed);
	for (int from = 0; from < frames;) {
		const int count = std::min(frames - from, int(m_block.size() / 2));
		const float asked = m_gain.load(std::memory_order_relaxed), step = (asked - m_gain_now) / float(count);
		const int64_t at = m_come.load(std::memory_order_relaxed);
		float peak = 0;
		for (int i = 0; i < count; ++i) {
			m_gain_now += step;
			const float *in = stereo + 2 * (from + i);
			float left = in[side == RIGHT ? 1 : 0] * m_gain_now, right = in[side == LEFT ? 0 : 1] * m_gain_now;
			/* A driver's NaN would stay in every filter it reached. */
			if (!std::isfinite(left)) left = 0;
			if (!std::isfinite(right)) right = 0;
			m_block[size_t(2 * i)] = left;
			m_block[size_t(2 * i + 1)] = right;
			const size_t place = size_t(((at + i) & (STEREO - 1)) * 2);
			m_stereo[place].store(left, std::memory_order_relaxed);
			m_stereo[place + 1].store(right, std::memory_order_relaxed);
			if (own) {
				m_own_now += std::clamp(own_gain - m_own_now, -0.002f, 0.002f);
				left -= m_own_now * own->sample(at + i + own_by, 0);
				right -= m_own_now * own->sample(at + i + own_by, 1);
				m_block[size_t(2 * i)] = left;
				m_block[size_t(2 * i + 1)] = right;
			}
			m_mono[size_t((at + i) & (MONO - 1))].store(0.5f * (left + right), std::memory_order_relaxed);
			peak = std::max({ peak, std::abs(left), std::abs(right) });
		}
		m_gain_now = asked;
		m_clock_version.fetch_add(1, std::memory_order_relaxed);
		std::atomic_thread_fence(std::memory_order_release);
		m_clock_frame.store(at, std::memory_order_relaxed);
		m_clock_us.store(captured_us + snurra_frames_to_us(from, m_rate), std::memory_order_relaxed);
		m_clock_version.fetch_add(1, std::memory_order_release);
		m_come.store(at + count, std::memory_order_release);
		m_tap.put(m_block.data(), count);
		m_loudness.measure(m_block.data(), count, m_rate);
		if (peak > m_peak.load(std::memory_order_relaxed)) m_peak.store(peak, std::memory_order_relaxed);
		from += count;
	}
}

bool snurra_live_input::frame_at(int64_t us, double &frame) const {
	for (int tries = 0; tries < 8; ++tries) {
		const uint32_t before = m_clock_version.load(std::memory_order_acquire);
		if (before == 0) return false;
		const int64_t at = m_clock_frame.load(std::memory_order_relaxed), then = m_clock_us.load(std::memory_order_relaxed);
		std::atomic_thread_fence(std::memory_order_acquire);
		if ((before & 1) || m_clock_version.load(std::memory_order_relaxed) != before) continue;
		frame = double(at) + double(us - then) * m_rate / 1e6;
		return true;
	}
	return false;
}

/* The ear: every other second the last quarter of a minute is read as a
 * track is -- less often on a machine it takes longer, so that it is never
 * over an eighth of a core. At the whole rate: at half, as the rating has
 * it, the detector's steps are 21 ms, and the beat was found within 9 ms
 * and 0.1 BPM where this has it within 3 and 0.02, for 154 ms of work
 * instead of 80 (the ml350, 2026-12-19). */
void snurra_live_input::listen() {
	int64_t heard_to = 0;
	double every = EVERY_S;
	int64_t sought = 0, dated = 0;
	while (!m_stop) {
		std::this_thread::sleep_for(std::chrono::milliseconds(50));
		const int64_t to = newest();
		if (m_own_used.load(std::memory_order_acquire) && to - sought > m_rate) {
			sought = to;
			find_own();
		}
		if (double(to - heard_to) < every * m_rate || double(to) < LEAST_S * m_rate) continue;
		heard_to = to;
		/* Not with snurra's own sound in it, from before it was found or
		 * while it had slipped: what was known stands until enough has
		 * come since. */
		const int64_t from = std::max(m_clean_from.load(), to - int64_t(EAR_S * m_rate));
		if (double(to - from) < LEAST_S * m_rate) continue;
		std::vector<float> window;
		window.reserve(size_t(to - from));
		double late = 0;   /* the last two seconds' */
		for (int64_t i = from; i < to; ++i) {
			const float v = mono(i);
			window.push_back(v);
			if (to - i < 2 * m_rate) late += double(v) * v;
		}
		if (std::sqrt(late / (2.0 * m_rate)) < double(QUIET)) {
			std::lock_guard<std::mutex> hold(m_lock);
			if (m_beat || m_key >= 0) qCDebug(live_input_log, "quiet: its beat is let go of");
			m_beat = false;
			m_key = m_key_profile = -1;
			m_genre.clear();
			m_year = 0;
			dated = to;   /* another tune may come: from here on */
			m_apart = m_missed = 0;
			continue;
		}
		const int64_t began = snurra_clock_us();
		heard_source source(std::move(window));
		const snurra_beat_grid found = snurra_find_beats(source, m_rate, [this] { return m_stop.load(std::memory_order_relaxed); });
		if (m_stop) return;
		qCDebug(live_input_log, "heard %.1f s in %lld ms: %.2f BPM (%.1f), key %d (%.2f)", double(to - from) / m_rate, (long long)(snurra_clock_us() - began) / 1000,
		        found.valid() ? found.bpm() : 0.0, found.confidence, found.key, found.key_fit);
		every = std::max(EVERY_S, 8 * double(snurra_clock_us() - began) / 1e6);
		follow_beat(found, double(from) + found.first, double(to));
		/* Half a minute of it says the year, every quarter. */
		if (double(to - dated) > 30.0 * m_rate) {
			dated = to - int64_t(15.0 * m_rate);
			hear_year(to, found.valid() ? found.bpm() : 0);
		}
	}
}

#ifdef CONFIG_SNURRA_KNOWN
/*
 * The last twenty seconds looked for among the tunes known by ear, every
 * five. One that stands out is named at once; one that is only likelier
 * than the rest when the next look finds it again, as much further on in it
 * as time has gone. Named, it stays until three looks have not found it:
 * a break or a voice over it is not another tune. Two are named while one
 * is mixed into the other, and the one that has gone out not for longer
 * than half of what is looked through; and one not found where another has
 * come has made way for it, or is a copy of it that a library also has.
 * Less often where a look takes long, a large library's on a phone: an
 * eighth of a core at most.
 */
void snurra_live_input::name_tune() {
	constexpr double HEARD_S = 20, LEAST_HEARD_S = 5, LOOK_S = 5, GATHER_S = 600;
	constexpr double APART_S = 0.5;
	snurra_known_tunes &known = snurra_known_tunes::shared();
	int64_t looked = 0, searched = 0, gathered = 0;
	double every = LOOK_S;
	std::vector<snurra_known_tunes::found_t> were;
	int64_t were_to = 0;
	QHash<QString, int> missed;   /* of those named, how many looks in a row */
	while (!m_stop) {
		std::this_thread::sleep_for(std::chrono::milliseconds(100));
		const int64_t to = newest();
		if (gathered == 0 || double(to - gathered) > GATHER_S * m_rate) {
			gathered = std::max<int64_t>(1, to);
			known.gather();
			m_tunes_known = known.count();
			if (m_tunes_known == 0) qCInfo(live_input_log, "no tunes are known by ear yet: a full scan learns them");
		}
		if (double(to - looked) < LOOK_S * m_rate || double(to) < LEAST_HEARD_S * m_rate) continue;
		looked = to;
		if (known.count() == 0) continue;
		const int64_t from = std::max({ int64_t(0), to - int64_t(HEARD_S * m_rate), m_clean_from.load() });
		if (double(to - from) < LEAST_HEARD_S * m_rate) continue;
		std::vector<float> window(size_t(to - from));
		double late = 0;
		for (int64_t i = from; i < to; ++i) {
			const float v = window[size_t(i - from)] = mono(i);
			if (to - i < 2 * m_rate) late += double(v) * v;
		}
		std::vector<snurra_known_tunes::found_t> found;
		/* That it has stopped is told at once, however long a look takes. */
		const bool quiet = std::sqrt(late / (2.0 * m_rate)) < double(QUIET);
		if (!quiet && double(to - searched) < every * m_rate) continue;
		searched = to;
		const int64_t began = snurra_clock_us();
		if (!quiet) found = known.find_all(snurra_at_landmark_rate(window, m_rate), were.empty() ? 1 : were.front().tempo, [this] { return m_stop.load(std::memory_order_relaxed); });
		if (m_stop) return;
		every = std::max(LOOK_S, 8 * double(snurra_clock_us() - began) / 1e6);
		const double heard_s = double(to - from) / m_rate;
		const int64_t to_us = snurra_clock_us() - int64_t(double(newest() - to) / m_rate * 1e6);
		QSet<QString> there;
		bool come = false;
		{
			std::lock_guard<std::mutex> hold(m_lock);
			for (const snurra_known_tunes::found_t &one : found) {
				const double gone = double(to - were_to) / m_rate * one.tempo;
				const bool again = std::any_of(were.begin(), were.end(), [&](const snurra_known_tunes::found_t &was) { return was.path == one.path && std::abs(one.at_s - was.at_s - gone) < APART_S; });
				if ((!one.sure && !again) || one.to_s < heard_s / 2) continue;
				there << one.path;
				const heard_t::tune_t now{ one.path, one.at_s, to_us, one.tempo };
				const auto named = std::find_if(m_named.begin(), m_named.end(), [&](const heard_t::tune_t &had) { return had.path == one.path; });
				if (named != m_named.end()) {
					*named = now;
					continue;
				}
				qCInfo(live_input_log, "it is %s, %.1f s into it at %.3f of its tempo (%d of its %d points heard)%s", qUtf8Printable(one.path), one.at_s, one.tempo, one.hits, one.of,
				       m_named.empty() ? "" : ", with what is named already");
				m_named.push_back(now);
				come = true;
			}
			m_named.erase(std::remove_if(m_named.begin(), m_named.end(), [&](const heard_t::tune_t &one) {
				if (there.contains(one.path)) missed[one.path] = 0;
				else if (quiet || come || ++missed[one.path] >= 3) {
					qCInfo(live_input_log, "it is %s no more", qUtf8Printable(one.path));
					missed.remove(one.path);
					return true;
				}
				return false;
			}), m_named.end());
		}
		were = std::move(found);
		were_to = to;
	}
}
#endif

/* The year and the genre the last half minute sounds like, as a track's
 * are, at the rate they were taught at. */
void snurra_live_input::hear_year(int64_t to, double bpm) {
	const double step = double(m_rate) / SNURRA_YEAR_RATE;
	const int64_t from = to - int64_t(30.0 * m_rate);
	if (from < std::max<int64_t>(2, m_clean_from.load())) return;
	std::vector<float> window(size_t(double(to - from - 4) / step));
	for (size_t i = 0; i < window.size(); ++i) {
		const double place = double(from) + double(i) * step;
		const int64_t at = int64_t(place);
		const float t = float(place - double(at)), a = mono(at - 1), b = mono(at), d = mono(at + 1), e = mono(at + 2);
		window[i] = b + 0.5f * t * (d - a + t * (2 * a - 5 * b + 4 * d - e + t * (3 * (b - d) + e - a)));
	}
	heard_source source(std::move(window));
	const snurra_bands_heard bands = snurra_hear_bands(source, SNURRA_YEAR_RATE, [this] { return m_stop.load(std::memory_order_relaxed); });
	if (!bands.known) return;
	const snurra_year year = snurra_year_of(bands);
	const snurra_genre_found genre = snurra_genre_of_bands(bands, bpm);
	qCDebug(live_input_log, "it sounds like %d (+-%d); %s", year.year, year.spread, qUtf8Printable(genre.why));
	std::lock_guard<std::mutex> hold(m_lock);
	m_year = year.year;
	/* As a file's scan names it: the genre, else its wide kind. */
	auto name = [](int i) { return QString::fromLatin1(snurra_genres()[size_t(i)].name); };
	m_genre = genre.genre >= 0 ? name(genre.genre) : genre.either >= 0 ? name(genre.either) + QStringLiteral(" / ") + name(genre.or_else) : genre.wide;
}

/* What was found, taken into what is followed. `first`: one of its beats,
 * in frames come. Near the same it nudges; otherwise it has to be found so
 * a second time, as a break's odd window is not another tune. */
void snurra_live_input::follow_beat(const snurra_beat_grid &found, double first, double end) {
	std::lock_guard<std::mutex> hold(m_lock);
	if (found.key >= 0 && found.key_fit > 0.5) {
		m_key = found.key;
		m_key_profile = found.key_profile;
	}
	if (!found.valid()) {
		/* Three times nothing, some six seconds: it has none. */
		if (m_beat && ++m_missed >= 3) {
			qCInfo(live_input_log, "no beat in it any more");
			m_beat = false;
		}
		return;
	}
	m_missed = 0;
	double period = found.period * m_rate / std::max(1, found.rate);
	if (m_beat) {
		/* Told at half or twice the tempo is told the same. */
		for (const double times : { 0.5, 2.0 })
			if (std::abs(period * times / m_beat_now - 1) < 0.04) period *= times;
		const double beat = std::round((end - m_anchor) / m_beat_now), ours = m_anchor + beat * m_beat_now;
		const double off = ours - first, apart = off - std::round(off / period) * period;
		if (std::abs(period / m_beat_now - 1) < 0.04 && std::abs(apart) < 0.2 * period) {
			m_apart = 0;
			const double now = m_beat_now + 0.5 * (period - m_beat_now);
			m_anchor = ours - 0.5 * apart - beat * now;
			m_beat_now = now;
			/* A per cent from where it was named, the names' frames are too
			 * far from the beat's for their pitch: named anew. */
			if (std::abs(m_beat_now / m_beat_named - 1) < 0.01) return;
		} else if (++m_apart < 2) {
			return;
		}
	}
	const std::weak_ptr<snurra_live_input> self = [this] {
		std::lock_guard<std::mutex> names(named_lock);
		return named().take(m_name);
	}();
	if (!m_beat || m_apart >= 2) {
		m_beat_now = period;
		m_anchor = first;
	}
	m_beat = true;
	m_apart = 0;
	m_beat_named = m_beat_now;
	m_name = QStringLiteral("snurra-live:%1-%2").arg(QCoreApplication::applicationPid()).arg(snurra_clock_us());
	{
		std::lock_guard<std::mutex> names(named_lock);
		named().insert(m_name, self);
	}
	qCInfo(live_input_log, "its beat: %.2f BPM", 60.0 * m_rate / m_beat_now);
}

void snurra_live_input::take_out(std::shared_ptr<snurra_own_sound> own) {
	if (m_own || !own) return;
	m_own = std::move(own);
	m_own->set_on(true);
	m_own_used.store(m_own.get(), std::memory_order_release);
}

/*
 * Where snurra's own sound is in what came last. The output's times say it
 * within some milliseconds; the rest is the phases' correlation (each
 * frequency counted alike, so a bass note does not say "about here"), a
 * single tall point where the same samples are in both and no point
 * anywhere where they are not.
 */
void snurra_live_input::find_own() {
	const snurra_own_sound &own = *m_own;
	constexpr int SIZE = 1 << 15, LOOK = SIZE - (1 << 13), REACH = 1 << 12;
	/* A little back from the newest, so that what was sent a little after
	 * is there as well, however short the output's buffer. */
	const int64_t to = newest() - REACH, from = to - LOOK;
	if (from < 0 || own.rate() != m_rate) return;
	double ours = 0, now = 0;
	const int64_t us = snurra_clock_us();
	if (!own.frame_at(us, ours) || !frame_at(us, now)) return;
	/* Own frames [first, first + SIZE) against ours [from, to). */
	const int64_t by = std::llround(ours - now), first = from + by - REACH;
	if (first < 0 || first + SIZE > own.newest() || own.newest() - first > snurra_own_sound::FRAMES) return;
	std::vector<std::complex<float>> a(SIZE), b(SIZE);
	double loud = 0;
	for (int i = 0; i < SIZE; ++i) {
		const float sent = own.sample(first + i, 0) + own.sample(first + i, 1);
		b[size_t(i)] = sent;
		loud += double(sent) * sent;
		if (i < LOOK) a[size_t(i)] = sample(from + i, 0) + sample(from + i, 1);
	}
	/* Nothing sent to speak of: what was found stands. */
	if (loud / SIZE < 1e-7) return;
	snurra_fft(a);
	snurra_fft(b);
	for (size_t i = 0; i < a.size(); ++i) {
		const std::complex<float> both = b[i] * std::conj(a[i]);
		const float size = std::abs(both);
		/* Back by the same transform: the conjugate's is the inverse's. */
		a[i] = size > 1e-12f ? std::conj(both / size) : std::complex<float>();
	}
	snurra_fft(a);
	int best = 0;
	double all = 0;
	for (int i = 0; i < 2 * REACH; ++i) {
		all += std::norm(a[size_t(i)]);
		if (a[size_t(i)].real() > a[size_t(best)].real()) best = i;
	}
	const double tall = a[size_t(best)].real() / std::sqrt(std::max(1e-30, all / (2 * REACH)));
	if (tall < 12) {
		if (m_own_there.load(std::memory_order_relaxed) && ++m_own_missed >= 3) {
			qCInfo(live_input_log, "snurra's own sound is not in it any more");
			m_own_there.store(false, std::memory_order_relaxed);
		}
		return;
	}
	m_own_missed = 0;
	const int64_t exact = first + best - from;
	/* At one place twice running, before anything is taken out: two tunes
	 * with one sample in them can be alike for a moment. */
	if (std::exchange(m_own_seen, exact) != exact) return;
	double both = 0, sent = 0;
	/* By each frame's step from the last: two tunes in one key have the
	 * bass and chords in common, and told the level 2 % low. */
	for (int i = 1; i < LOOK; ++i)
		for (int c = 0; c < 2; ++c) {
			const double y = double(own.sample(from + i + exact, c)) - own.sample(from + i + exact - 1, c);
			both += y * (double(sample(from + i, c)) - sample(from + i - 1, c));
			sent += y * y;
		}
	float gain = float(std::clamp(both / std::max(1e-12, sent) / std::max(1e-6f, m_gain.load(std::memory_order_relaxed)), 0.0, 4.0));
	/* One second's is some per cent off, by what the two tunes have in
	 * common just then; the volume itself stands still, until moved. */
	const float before = own_found();
	if (before > 0 && std::abs(gain / before - 1) < 0.15f) gain = before + 0.2f * (gain - before);
	const bool moved = !m_own_there.load(std::memory_order_relaxed) || m_own_by.load(std::memory_order_relaxed) != exact;
	if (moved)
		qCInfo(live_input_log, "snurra's own sound is in it, %lld frames from where the output says, at %.3f: taken out", (long long)(exact - by), double(gain));
	m_own_by.store(exact, std::memory_order_relaxed);
	m_own_gain.store(gain, std::memory_order_relaxed);
	m_own_there.store(true, std::memory_order_release);
	if (moved) m_clean_from = newest() + m_rate / 50;   /* the block being taken now is as it was */
}

snurra_live_input::heard_t snurra_live_input::heard() const {
	heard_t told;
	const int64_t now = snurra_clock_us();
	double frame = 0;
	const bool known = frame_at(now, frame);
	std::lock_guard<std::mutex> hold(m_lock);
	told.key = m_key;
	told.year = m_year;
	told.genre = m_genre;
	told.tunes = m_named;
	told.tunes_known = m_tunes_known;
	if (!m_beat || !known) return told;
	const double into = (frame - m_anchor) / m_beat_now;
	told.beat = true;
	told.seconds = m_beat_now / m_rate;
	told.at_us = now - int64_t(std::llround((into - std::floor(into)) * told.seconds * 1e6));
	return told;
}

bool snurra_live_input::lead(lead_t &lead) const {
	lead.at_us = snurra_clock_us();
	double frame = 0;
	if (!frame_at(lead.at_us, frame)) return false;
	std::lock_guard<std::mutex> hold(m_lock);
	if (!m_beat) return false;
	lead.source = m_name;
	lead.grid = snurra_beat_grid();
	lead.grid.period = m_beat_named;
	lead.grid.first = 0;
	lead.grid.rate = m_rate;
	lead.grid.confidence = 6;
	lead.grid.key = m_key;
	lead.grid.key_profile = m_key_profile;
	lead.frame = std::llround((frame - m_anchor) / m_beat_now * m_beat_named);
	lead.tempo = m_beat_named / m_beat_now;
	return true;
}

/* ---- the channel ---- */

snurra_input_channel::snurra_input_channel(std::shared_ptr<snurra_live_input> input) : m_input(std::move(input)), m_own(2 * size_t(MOST)) {
	set_eq(snurra_eq());
}

snurra_input_channel::~snurra_input_channel() = default;

void snurra_input_channel::set_eq(const snurra_eq &eq) {
	for (int fine = 0; fine < SNURRA_EQ_BANDS; ++fine) m_band[size_t(fine)].store(eq.level(fine), std::memory_order_relaxed);
	m_splits.store(eq.splits, std::memory_order_relaxed);
}

#ifdef CONFIG_SNURRA_FX
snurra_fx &snurra_input_channel::fx(int unit, int rate) {
	unit = std::clamp(unit, 0, 1);
	if (!m_fx_owned[unit]) {
		m_fx_owned[unit] = std::make_unique<snurra_fx>(rate);
		m_fx[unit].store(m_fx_owned[unit].get(), std::memory_order_release);
	}
	return *m_fx_owned[unit];
}
#endif

/*
 * The next `frames` at `rate` into m_own, by when they are heard: what is
 * heard at T was captured at T less how late it is kept, by the two
 * devices' own filtered times, so neither clock's drift gathers. False
 * where too little has come, and it is kept later from then.
 */
bool snurra_input_channel::pull(int frames, int rate, int64_t present_us) {
	double ends = 0;
	if (!m_input->frame_at(present_us + int64_t(frames) * 1000000 / rate, ends)) return false;
	const double newest = double(m_input->newest()) - 3, in_rate = m_input->rate(), plain = in_rate / rate;
	if (!m_reading) {
		/* As late as it must be: to have this block now, and the next ones
		 * though the input's come a block at a time too. */
		m_late = std::max(0.0, ends - newest) + m_input->period() + 0.002 * in_rate;
		m_at = ends - m_late - frames * plain;
		m_reading = true;
		m_spare = 1e9;
		m_spare_frames = 0;
	}
	double to = ends - m_late;
	const double spare = newest - to;
	if (spare < 0) {
		m_late += -spare + 0.002 * in_rate;
		m_reading = false;
		m_dry.fetch_add(1, std::memory_order_relaxed);
		return false;
	}
	/* Later than it has needed to be for five seconds: crept up on. */
	m_spare = std::min(m_spare, spare);
	m_spare_frames += frames;
	if (m_spare_frames > 5 * rate) {
		if (m_spare > 0.006 * in_rate) m_late -= std::min(m_spare - 0.004 * in_rate, 0.002 * in_rate);
		m_spare = 1e9;
		m_spare_frames = 0;
	}
	if (m_at < 4 || std::abs(to - m_at - frames * plain) > 0.03 * in_rate) m_at = to - frames * plain;   /* a device began again */
	const double step = std::clamp((to - m_at) / frames, plain * 0.99, plain * 1.01);
	if (m_at < 4 || newest - m_at > double(snurra_live_input::STEREO) * 0.9 || m_at + step * frames > newest) return false;
	for (int i = 0; i < frames; ++i) {
		const double place = m_at + step * i;
		const int64_t at = int64_t(place);
		const float t = float(place - double(at));
		for (int c = 0; c < 2; ++c) {
			/* A cubic through the four about it (Hermite's). */
			const float a = m_input->sample(at - 1, c), b = m_input->sample(at, c), d = m_input->sample(at + 1, c), e = m_input->sample(at + 2, c);
			m_own[size_t(2 * i + c)] = b + 0.5f * t * (d - a + t * (2 * a - 5 * b + 4 * d - e + t * (3 * (b - d) + e - a)));
		}
	}
	m_at += step * frames;
	m_late_us.store(int64_t(m_late / in_rate * 1e6), std::memory_order_relaxed);
	return true;
}

void snurra_input_channel::render_add(float *out, int frames, int rate, int64_t present_us) {
	const bool on = m_on.load(std::memory_order_relaxed);
	if (!on && m_now <= 0) {
		/* Off and faded away; an effect's tail goes with it. */
		m_reading = false;
		m_late_us.store(0, std::memory_order_relaxed);
		m_duck = 1;
		m_voice = 0;
		return;
	}
	const quint16 splits = m_splits.load(std::memory_order_relaxed);
	if (splits != m_eq_layout || rate != m_eq_rate) {
		m_eq.make(rate, splits);
		m_eq_layout = splits;
		m_eq_rate = rate;
	}
	snurra_eq eq;
	eq.splits = splits;
	for (int fine = 0; fine < SNURRA_EQ_BANDS; ++fine) eq.db[fine] = m_band[size_t(fine)].load(std::memory_order_relaxed);
	const bool flat = eq.flat();
	float gain[SNURRA_EQ_BANDS];
	m_eq.gains(eq, gain);
	const float ease = 1.0f / (0.01f * float(rate));
	const float under = std::pow(10.0f, -m_talkover.load(std::memory_order_relaxed) / 20);
	for (int from = 0; from < frames;) {
		const int count = std::min(frames - from, MOST);
		float *to = out + 2 * from;
		const bool has = pull(count, rate, present_us + int64_t(from) * 1000000 / rate);
		if (!has) {
			std::fill(m_own.begin(), m_own.begin() + 2 * count, 0.0f);
			m_now = 0;   /* in again from nothing: no click */
		}
		const float level = on && has ? m_level.load(std::memory_order_relaxed) : 0;
		for (int i = 0; i < count; ++i) {
			m_now += std::clamp(level - m_now, -ease, ease);
			for (int c = 0; c < 2; ++c) {
				float &v = m_own[size_t(2 * i + c)];
				v = (flat ? v : m_eq.run(v, c, gain)) * m_now;
			}
		}
#ifdef CONFIG_SNURRA_FX
		const double seconds = m_beat_seconds.load(std::memory_order_relaxed);
		double phase = seconds > 0 ? double(present_us + int64_t(from) * 1000000 / rate - m_beat_at.load(std::memory_order_relaxed)) / 1e6 / seconds : -1;
		if (seconds > 0 && phase < 0) phase += std::ceil(-phase);
		for (std::atomic<snurra_fx *> &slot : m_fx)
			if (snurra_fx *unit = slot.load(std::memory_order_acquire)) unit->process(m_own.data(), count, seconds * rate, phase);
#endif
		/* A voice over -36 dBFS takes the music down within 20 ms, and it
		 * comes back over half a second once it has been still for a
		 * third of one: the gaps between words are not the end. */
		const float power = snurra_power(m_own.data(), count) / 2;
		if (power > 2.5e-4f) m_voice = 0.35f * float(rate);
		else m_voice = std::max(0.0f, m_voice - float(count));
		const float wanted = m_voice > 0 ? under : 1.0f;
		const float down = 1.0f / (0.02f * float(rate)), up = 1.0f / (0.5f * float(rate));
		for (int i = 0; i < count; ++i) {
			m_duck += std::clamp(wanted - m_duck, -down, up);
			to[2 * i] = to[2 * i] * m_duck + m_own[size_t(2 * i)];
			to[2 * i + 1] = to[2 * i + 1] * m_duck + m_own[size_t(2 * i + 1)];
		}
		from += count;
	}
}
