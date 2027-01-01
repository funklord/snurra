#include "snurra/engine.h"
#include "snurra/own_sound.h"
#include "snurra/headroom.h"
#include "snurra/fx.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <thread>

#include <QLoggingCategory>
#include <QTimer>

#include <cstdio>

#include "snurra/app_state.h"
#include "snurra/clock.h"
#include "snurra/output.h"
#ifdef CONFIG_SNURRA_BROADCAST
#include "snurra/broadcast.h"
#endif
#include "snurra/recording.h"
#include "snurra/tap.h"

Q_LOGGING_CATEGORY(engine_log, "snurra.engine", QtInfoMsg)

snurra_engine::snurra_engine(QObject *parent) : snurra_engine(QString::fromLocal8Bit(qgetenv("SNURRA_OUTPUT")), parent) {}

snurra_engine::snurra_engine(const QString &output, QObject *parent) : QObject(parent) {
	const QByteArray wanted = output.toLocal8Bit();
#ifdef Q_OS_ANDROID
	/* No ALSA for an app there: AAudio, and QAudioSink if it will not. */
	const QString fallback = QStringLiteral("aaudio");
	const QString second = QStringLiteral("qt");
#else
	const QString fallback = QStringLiteral("alsa:default");
	const QString second;
#endif
	const QString spec = wanted.isEmpty() ? fallback : QString::fromLocal8Bit(wanted);
	m_output = snurra_open_output(spec);
	if (!m_output && wanted.isEmpty() && !second.isEmpty()) {
		qWarning("snurra: no output from %s; trying %s", qPrintable(spec), qPrintable(second));
		m_output = snurra_open_output(second);
	}
	if (!m_output) {
		qWarning("snurra: no output from %s; playing to none", qPrintable(spec));
		m_output = snurra_open_output(QStringLiteral("null"));
	}
	begin();
}

snurra_engine::snurra_engine(std::unique_ptr<snurra_output> output, QObject *parent) : QObject(parent), m_output(std::move(output)) {
	if (!m_output) {
		qCWarning(engine_log, "an engine was given no output; playing to none");
		m_output = snurra_open_output(QStringLiteral("null"));
	}
	begin();
}

void snurra_engine::begin() {
	m_running = m_output->start(
	        [this](float *out, int frames, int64_t present_us) { render(out, frames, present_us); });
	if (!m_running) {
		qWarning("snurra: %s would not start; playing to none", qPrintable(m_output->name()));
		m_output = snurra_open_output(QStringLiteral("null"));
		m_running = m_output->start(
		        [this](float *out, int frames, int64_t present_us) { render(out, frames, present_us); });
	}

	m_sweeper = new QTimer(this);
	m_sweeper->setInterval(10);
	connect(m_sweeper, &QTimer::timeout, this, &snurra_engine::sweep);
	/* Held behind with nothing playing (app_state.h), where the output
	 * would render silence for nobody. */
	connect(&snurra_app_state::shared(), &snurra_app_state::resting_changed, this, [this](bool resting) {
		m_app_resting = resting;
		rest_output();
	});
	/* And held in front with nothing in it to sound (empty): a phone's
	 * AAudio asked for 250 blocks of silence a second while the library
	 * was read, 1 % of a core of the 3.2 an idle window took (the
	 * emulator, 2026-12-28; project.md #front-still). Looked at once
	 * whoever made it has had the chance to add a deck. */
	m_hold_check = new QTimer(this);
	m_hold_check->setSingleShot(true);
	connect(m_hold_check, &QTimer::timeout, this, &snurra_engine::hold_if_empty);
	m_hold_check->start(0);
}

namespace {
/* Nothing heard for this long before the output is held: a fade's or an
 * echo's tail is let die away. */
constexpr int64_t HOLD_AFTER_US = 2000000;
}

bool snurra_engine::empty() const {
#ifdef CONFIG_SNURRA_BROADCAST
	/* Silence is sent too: a server lets go of a source that sends nothing. */
	if (m_broadcast && m_broadcast->going()) return false;
#endif
	for (const std::atomic<snurra_deck *> &slot : m_slots)
		if (slot.load(std::memory_order_acquire)) return false;
	return m_unplaced.isEmpty() && m_retiring.isEmpty() && m_graveyard.isEmpty() && m_leaving.isEmpty() && m_generators_owned.empty()
	       && !(m_recording && m_recording->going()) && !m_tap && !m_own_sound
	       && (!m_other_side.load(std::memory_order_acquire) || m_other_side_rests.load(std::memory_order_relaxed));
}

void snurra_engine::hold_if_empty() {
	if (!empty()) return;
	const int64_t heard = m_heard_last_us.load(std::memory_order_relaxed);
	const int64_t quiet = heard ? snurra_clock_us() - heard : HOLD_AFTER_US;
	if (quiet < HOLD_AFTER_US) {
		m_hold_check->start(int((HOLD_AFTER_US - quiet) / 1000) + 10);
		return;
	}
	hold(true);
}

void snurra_engine::hold(bool held) {
	if (!held) m_hold_check->stop();
	if (held == m_held_empty) return;
	m_held_empty = held;
	if (held) qCDebug(engine_log, "%s: nothing in the mix to sound and nothing heard for %lld ms: the output held", qPrintable(output_name()), qint64(HOLD_AFTER_US / 1000));
	else qCDebug(engine_log, "%s: something to sound added: the output on again", qPrintable(output_name()));
	rest_output();
}

/* Told only as it changes: an AAudio stream started twice reads as
 * dead, and is opened anew. */
void snurra_engine::rest_output() {
	const bool resting = m_held_empty || m_app_resting;
	if (!m_output || resting == m_output_resting) return;
	m_output_resting = resting;
	m_output->rest(resting);
}

snurra_engine::~snurra_engine() {
	/* A headroom's keeper (headroom.h) gives back what it turned up as it
	 * ends, trimming this engine: before anything of it is gone. */
	qDeleteAll(findChildren<snurra_headroom *>(Qt::FindDirectChildrenOnly));
	if (m_output) m_output->stop();
	m_recording.reset();
#ifdef CONFIG_SNURRA_BROADCAST
	m_broadcast.reset();
#endif
	for (std::atomic<snurra_generator *> &slot : m_generators) slot.store(nullptr);
	for (std::atomic<snurra_deck *> &slot : m_slots) delete slot.exchange(nullptr);
	for (snurra_deck *deck : m_unplaced) delete deck;
	for (const buried_t &buried : m_graveyard) delete buried.deck;
}

snurra_generator *snurra_engine::add_generator(std::unique_ptr<snurra_generator> made) {
	if (!made) return nullptr;
	hold(false);
	for (std::atomic<snurra_generator *> &slot : m_generators) {
		if (slot.load(std::memory_order_relaxed)) continue;
		snurra_generator *one = made.get();
		m_generators_owned.push_back(std::move(made));
		slot.store(one, std::memory_order_release);
		return one;
	}
	return nullptr;
}

void snurra_engine::remove_generator(snurra_generator *one, int64_t at_us) {
	if (!one) return;
	m_leaving << leaving_t{ one, at_us, 0, false };
	m_sweeper->start();
}

/* As the decks are (sweep): out of its slot when its time is come, and
 * deleted once no callback can be holding it. Not counted in busy(): a
 * process ending need not wait for a note to die away. */
void snurra_engine::sweep_generators(int64_t now, uint64_t cycle) {
	for (int i = int(m_leaving.size()) - 1; i >= 0; --i) {
		leaving_t &leaving = m_leaving[i];
		if (!leaving.out) {
			if (leaving.at_us > now) continue;
			for (std::atomic<snurra_generator *> &slot : m_generators) {
				snurra_generator *expected = leaving.one;
				if (slot.compare_exchange_strong(expected, nullptr, std::memory_order_acq_rel)) break;
			}
			leaving.out = true;
			leaving.cycle = cycle;
		}
		if (m_running && cycle < leaving.cycle + 2) continue;
		snurra_generator *gone = leaving.one;
		m_leaving.removeAt(i);
		m_generators_owned.erase(std::remove_if(m_generators_owned.begin(), m_generators_owned.end(),
		                                        [gone](const std::unique_ptr<snurra_generator> &held) { return held.get() == gone; }),
		                         m_generators_owned.end());
	}
}

/*
 * The other side of an engine's output (snurra_engine::split), as an output
 * for the engine that plays there: called by the first's callback, at its
 * rate, period and latency.
 */
class split_output : public snurra_output {
public:
	explicit split_output(snurra_engine *whole) : m_whole(whole) {}
	~split_output() override {
		stop();
		m_whole->m_split_out = false;
	}
	bool start(render_t render) override {
		m_render = std::move(render);
		m_whole->m_other_side_rests.store(false, std::memory_order_relaxed);
		m_whole->m_other_side.store(this);
		m_whole->hold(false);
		return true;
	}
	void stop() override {
		split_output *self = this;
		if (!m_whole->m_other_side.compare_exchange_strong(self, nullptr)) return;
		/* A callback that took it before may be in it yet: a block's time. */
		while (m_whole->m_other_side_held.load()) std::this_thread::sleep_for(std::chrono::microseconds(100));
		m_whole->hold_if_empty();
	}
	int rate() const override { return m_whole->m_output->rate(); }
	int period() const override { return m_whole->m_output->period(); }
	int64_t latency_us() const override { return m_whole->m_output->latency_us(); }
	int underruns() const override { return m_whole->m_output->underruns(); }
	int64_t worst_render_us() const override { return m_whole->m_output->worst_render_us(); }
	QString name() const override { return QStringLiteral("a side of %1").arg(m_whole->m_output->name()); }
	void rest(bool resting) override {
		m_whole->m_other_side_rests.store(resting, std::memory_order_relaxed);
		if (resting) m_whole->hold_if_empty();
		else m_whole->hold(false);
	}
	void render(float *out, int frames, int64_t present_us) { m_render(out, frames, present_us); }

private:
	snurra_engine *m_whole;
	render_t m_render;
};

std::unique_ptr<snurra_output> snurra_engine::split(bool other_on_left) {
	if (m_split_out) {
		qCWarning(engine_log, "%s is split already: no second engine on its other side", qPrintable(output_name()));
		return nullptr;
	}
	m_split_out = true;
	m_other_on_left.store(other_on_left, std::memory_order_relaxed);
	qCInfo(engine_log, "%s split: its own sound on the %s in mono, another engine's on the %s", qPrintable(output_name()), other_on_left ? "right" : "left",
	       other_on_left ? "left" : "right");
	return std::make_unique<split_output>(this);
}

/* On the callback, last. Gone over to and back in 10 ms, so that neither
 * is a click; while it goes back, the other side is silent. */
void snurra_engine::add_other_side(float *out, int frames, int64_t present_us) {
	m_other_side_held.store(true);
	split_output *side = m_other_side.load();
	if (side || m_split_now > 0) {
		const bool left = m_other_on_left.load(std::memory_order_relaxed);
		const int rate = m_output ? m_output->rate() : 48000, most = int(m_other_block.size() / 2);
		const float step = 1 / (0.01f * float(rate));
		for (int from = 0; from < frames; from += most) {
			const int count = std::min(most, frames - from);
			std::fill_n(m_other_block.begin(), 2 * count, 0.0f);
			if (side && !m_other_side_rests.load(std::memory_order_relaxed)) side->render(m_other_block.data(), count, present_us + int64_t(from) * 1000000 / rate);
			for (int i = 0; i < count; ++i) {
				float *frame = out + 2 * (from + i);
				m_split_now = std::clamp(m_split_now + (side ? step : -step), 0.0f, 1.0f);
				const float own = 0.5f * (frame[0] + frame[1]), other = 0.5f * (m_other_block[size_t(2 * i)] + m_other_block[size_t(2 * i + 1)]);
				frame[0] += m_split_now * ((left ? other : own) - frame[0]);
				frame[1] += m_split_now * ((left ? own : other) - frame[1]);
			}
		}
	}
	m_other_side_held.store(false);
}

int snurra_engine::rate() const {
	return m_output->rate();
}

int snurra_engine::period() const {
	return m_output->period();
}

int64_t snurra_engine::latency_us() const {
	return m_output->latency_us() + snurra_frames_to_us(snurra_master_stage::held_back(rate()), rate());
}

int snurra_engine::underruns() const {
	return m_output->underruns();
}

int64_t snurra_engine::worst_render_us() const {
	return m_output->worst_render_us();
}

QString snurra_engine::output_name() const {
	return m_output->name();
}

snurra_deck *snurra_engine::add(snurra_deck::start_t start) {
	hold(false);
	start.rate = rate();
	/* The first block is wanted by the time a period rendered now is
	 * heard, and a little after, for the reader to get there. */
	start.lead_us = latency_us() + int64_t(period()) * 1000000 / rate() + 20000;
	snurra_deck *deck = new snurra_deck(start);
	for (std::atomic<snurra_deck *> &slot : m_slots) {
		snurra_deck *empty = nullptr;
		if (slot.compare_exchange_strong(empty, deck, std::memory_order_release)) return deck;
	}
	m_unplaced << deck;
	return deck;
}

void snurra_engine::retire(snurra_deck *deck, int64_t at_us) {
	if (!deck) return;
	m_retiring << retiring_t{ deck, at_us };
	sweep();
	if (busy()) m_sweeper->start();
}

#ifdef CONFIG_SNURRA_FX
snurra_fx &snurra_engine::master_fx(int unit) {
	unit = std::clamp(unit, 0, 2);
	if (!m_master_fx_owned[unit]) {
		m_master_fx_owned[unit] = std::make_unique<snurra_fx>(m_output ? m_output->rate() : 48000);
		m_master_fx[unit].store(m_master_fx_owned[unit].get(), std::memory_order_release);
	}
	return *m_master_fx_owned[unit];
}
#endif

bool snurra_engine::has_master_fx() const {
	return m_master_fx[0].load(std::memory_order_acquire) || m_master_fx[1].load(std::memory_order_acquire)
	       || m_master_fx[2].load(std::memory_order_acquire);
}

snurra_recording &snurra_engine::recording() {
	hold(false);   /* asked for to record: the output goes, silence and all */
	if (!m_recording) {
		m_recording = std::make_unique<snurra_recording>(rate());
		m_recorder.store(m_recording.get(), std::memory_order_release);
	}
	return *m_recording;
}

#ifdef CONFIG_SNURRA_BROADCAST
snurra_broadcast &snurra_engine::broadcast() {
	hold(false);
	if (!m_broadcast) {
		m_broadcast = std::make_unique<snurra_broadcast>(rate());
		m_on_air.store(m_broadcast.get(), std::memory_order_release);
	}
	return *m_broadcast;
}
#endif

snurra_tap &snurra_engine::tap() {
	hold(false);
	if (!m_tap) {
		m_tap = std::make_unique<snurra_tap>();
		m_tapped.store(m_tap.get(), std::memory_order_release);
	}
	return *m_tap;
}

snurra_own_sound &snurra_engine::own_sound() {
	hold(false);
	if (!m_own_sound) {
		m_own_sound = std::make_unique<snurra_own_sound>();
		m_own_kept.store(m_own_sound.get(), std::memory_order_release);
	}
	return *m_own_sound;
}

snurra_fx_settings snurra_engine::master_effect() const {
#ifdef CONFIG_SNURRA_FX
	const snurra_fx *chosen = m_master_fx[0].load(std::memory_order_acquire);
	return chosen ? chosen->settings() : snurra_fx_settings{};
#else
	return snurra_fx_settings{};
#endif
}

float snurra_power(const float *stereo, int frames) {
	double sum = 0;
	for (int i = 0; i < 2 * frames; ++i) sum += double(stereo[i]) * double(stereo[i]);
	return frames > 0 ? float(sum / frames) : 0.0f;
}

void snurra_engine::render(float *out, int frames, int64_t present_us) {
	const int made_at = m_output ? m_output->rate() : 48000;
	/* What is made now leaves the master a little later than it goes in
	 * (snurra_master_stage::held_back): it is made for when it is heard. */
	const int64_t heard_us = present_us;
	present_us += snurra_frames_to_us(snurra_master_stage::held_back(made_at), made_at);
	auto add = [this, made_at](snurra_deck *deck, float *to, int count, int64_t at_us) {
		/* What this deck adds, told from what was there before: how loud
		 * it is, and its hits heard where asked. */
		const bool told = size_t(2 * count) <= m_before.size();
		if (told) std::copy(to, to + 2 * count, m_before.begin());
		deck->render_add(to, count, at_us);
		if (!told) return;
		float peak = 0;
		for (int i = 0; i < 2 * count; ++i) {
			m_before[size_t(i)] = to[i] - m_before[size_t(i)];
			peak = std::max(peak, std::abs(m_before[size_t(i)]));
		}
		deck->hold_peak(peak);
		deck->loudness_meter().measure(m_before.data(), count, made_at);
		if (deck->hits_heard()) deck->hits().hear(m_before.data(), count, made_at, at_us);
	};
	/* Those waiting for another to finish, after all the others: begun in
	 * the period it finished in, on the frame after its last. */
	snurra_deck *waiting[SLOTS];
	int waits = 0;
	for (std::atomic<snurra_deck *> &slot : m_slots)
		if (snurra_deck *deck = slot.load(std::memory_order_acquire)) {
			if (deck->waits_for()) waiting[waits++] = deck;
			else add(deck, out, frames, present_us);
		}
	for (int w = 0; w < waits; ++w)
		for (std::atomic<snurra_deck *> &slot : m_slots) {
			const snurra_deck *before = slot.load(std::memory_order_acquire);
			if (!before || before != waiting[w]->waits_for() || before->waits_for()) continue;
			/* Finished in an earlier period -- this one's file was slow to
			 * open -- and perhaps paused since: at once. */
			const int from = before->finished_at() >= 0 || !before->ended() ? before->finished_at() : 0;
			if (from < 0) break;
			waiting[w]->stop_waiting(*before);
			if (from < frames) add(waiting[w], out + 2 * from, frames - from, present_us + int64_t(from) * 1000000 / made_at);
			break;
		}
	/* Of the decks alone: measured before the first has added itself. */
	float power = -1;
	for (std::atomic<snurra_generator *> &slot : m_generators)
		if (snurra_generator *one = slot.load(std::memory_order_acquire)) {
			if (power < 0) power = snurra_power(out, frames);
			one->music(power, frames, made_at);
			one->render_add(out, frames, made_at, present_us);
		}
#ifdef CONFIG_SNURRA_FX
	/* The master's effects, over the whole mix, on its beat. */
	const double seconds = m_master_beat_seconds.load(std::memory_order_relaxed);
	const int rate = m_output ? m_output->rate() : 48000;
	const double phase = seconds > 0 ? double(present_us - m_master_beat_at.load(std::memory_order_relaxed)) / 1e6 / seconds : -1;
	for (std::atomic<snurra_fx *> &slot : m_master_fx)
		if (snurra_fx *unit = slot.load(std::memory_order_acquire))
			unit->process(out, frames, seconds * rate, phase < 0 && seconds > 0 ? phase + std::ceil(-phase) : phase);
#endif
	master(out, frames);
	if (snurra_recording *recorder = m_recorder.load(std::memory_order_acquire)) recorder->put(out, frames);
#ifdef CONFIG_SNURRA_BROADCAST
	if (snurra_broadcast *on_air = m_on_air.load(std::memory_order_acquire)) on_air->put(out, frames);
#endif
	if (m_hits_heard.load(std::memory_order_relaxed)) m_hits.hear(out, frames, made_at, heard_us);
	if (snurra_tap *tap = m_tapped.load(std::memory_order_acquire)) tap->put(out, frames);
	if (snurra_own_sound *own = m_own_kept.load(std::memory_order_acquire)) own->put(out, frames, made_at, heard_us);
	add_other_side(out, frames, heard_us);
	m_cycles.fetch_add(1, std::memory_order_release);
}

void snurra_master_stage::run(float *out, int frames, int rate, const snurra_master_settings &asked, float &peak, float &least) {
	if (!m_made || asked.eq.splits != m_layout) {
		m_eq.make(rate, asked.eq.splits);
		m_layout = asked.eq.splits;
		m_made = true;
	}
	const bool flat = asked.eq.flat();
	if (!flat) {
		m_eq.gains(asked.eq, m_gain);
		for (int i = 0; i < frames; ++i) {
			out[2 * i] = m_eq.run(out[2 * i], 0, m_gain);
			out[2 * i + 1] = m_eq.run(out[2 * i + 1], 1, m_gain);
		}
	}
	if (asked.level != 1.0f || m_now != 1.0f) {
		const float most = 1.0f / (0.01f * float(rate));
		for (int i = 0; i < frames; ++i) {
			m_now += std::clamp(asked.level - m_now, -most, most);
			out[2 * i] *= m_now;
			out[2 * i + 1] *= m_now;
		}
	}
	/*
	 * The limiter looks a millisecond ahead (2026-12-31). A frame over full
	 * scale is known of before it is due, and the gain goes down to it over
	 * that millisecond: the least any frame there needs, let go again over
	 * 150 ms, averaged over as many frames, which is at what the loudest
	 * needs just as it comes out. Until then the gain jumped at the sample
	 * itself and was back 100 ms at the latest after, 16 ms for 1.5 dB: a
	 * bass's every wave turned, heard as grit, and three quarters of the
	 * holder's tunes have peaks over full scale once decoded.
	 */
	const size_t ahead = size_t(held_back(rate)), window = ahead + 1;
	if (m_need.size() != window) {
		m_held.assign(2 * window, 0.0f);
		m_need.assign(window, 1.0f);
		m_eased.assign(window, 1.0f);
		m_held_at = 0;
		m_limit_gain = 1.0f;
		m_quiet = int(window);
	}
	const float release = 1 - std::exp(-1.0f / (0.15f * float(rate)));
	peak = 0;
	least = 1;
	for (int i = 0; i < frames; ++i) {
		const size_t at = m_held_at;
		m_held_at = at + 1 == window ? 0 : at + 1;
		m_held[2 * at] = out[2 * i];
		m_held[2 * at + 1] = out[2 * i + 1];
		const float loudest = std::max(std::abs(out[2 * i]), std::abs(out[2 * i + 1]));
		m_need[at] = asked.limiter && loudest > 1.0f ? 1.0f / loudest : 1.0f;
		if (m_need[at] < 1.0f) m_quiet = 0;
		float gain = 1.0f;
		if (!asked.limiter) {
			m_limit_gain = 1.0f;
			m_eased[at] = 1.0f;
		} else if (m_quiet >= int(window)) {
			m_eased[at] = 1.0f;
		} else {
			float held = 1.0f, sum = 0.0f;
			for (const float one : m_need) held = std::min(held, one);
			m_limit_gain = held < m_limit_gain ? held : m_limit_gain + (held - m_limit_gain) * release;
			if (m_limit_gain > 0.9999f) m_limit_gain = 1.0f;
			m_eased[at] = m_limit_gain;
			for (const float one : m_eased) sum += one;
			gain = std::min(1.0f, sum / float(window));
			m_quiet = m_limit_gain < 1.0f ? 0 : m_quiet + 1;
		}
		/* The oldest held: the next to be written over. */
		for (size_t side = 0; side < 2; ++side) {
			float v = m_held[2 * m_held_at + side] * gain;
			if (asked.limiter) v = std::clamp(v, -1.0f, 1.0f);   /* the rounding's last bit */
			out[size_t(2 * i) + side] = v;
			peak = std::max(peak, std::abs(v));
		}
		least = std::min(least, gain);
	}
}

/* The master section (snurra_master_stage), as the person set it. */
namespace {
std::atomic<int64_t> &heard_last() {
	static std::atomic<int64_t> when{ 0 };
	return when;
}
}

int64_t snurra_heard_last_us() { return heard_last().load(std::memory_order_relaxed); }

snurra_master_settings snurra_engine::master_settings() const {
	snurra_master_settings now;
	now.level = m_master_level.load(std::memory_order_relaxed);
	now.eq = m_master_shape;
	now.limiter = m_limiter.load(std::memory_order_relaxed);
	return now;
}

void snurra_engine::set_master_eq(const snurra_eq &asked) {
	snurra_eq eq = asked;
	eq.splits = quint16((eq.splits | snurra_eq::THREE) & snurra_eq::TWELVE);
	for (float &db : eq.part) db = std::isnan(db) ? 0.0f : db < -24.0f ? SNURRA_EQ_KILL : std::min(db, 6.0f);
	for (float &db : eq.db) db = std::isnan(db) ? 0.0f : db <= SNURRA_EQ_KILL ? SNURRA_EQ_KILL : std::clamp(db, -54.0f, 30.0f);
	m_master_shape = eq;
	for (int fine = 0; fine < SNURRA_EQ_BANDS; ++fine) m_master_band[size_t(fine)].store(eq.level(fine), std::memory_order_relaxed);
	m_master_splits.store(eq.splits, std::memory_order_relaxed);
}

uint32_t snurra_engine::master_scope(float *out, int count) const {
	count = std::clamp(count, 0, SCOPE);
	const uint32_t at = m_master_scope_at.load(std::memory_order_acquire);
	for (int i = 0; i < count; ++i) out[i] = m_master_scope[(at - uint32_t(count) + uint32_t(i)) % SCOPE].load(std::memory_order_relaxed);
	return at;
}

void snurra_engine::master(float *out, int frames) {
	float peak = 0, least = 1;
	/* What each band is heard at, as the GUI thread last set it: a shape
	 * flat of knobs, each band its level. */
	snurra_master_settings heard;
	heard.level = m_master_level.load(std::memory_order_relaxed) * m_master_trim.load(std::memory_order_relaxed);
	heard.limiter = m_limiter.load(std::memory_order_relaxed);
	heard.eq.splits = m_master_splits.load(std::memory_order_relaxed);
	for (int fine = 0; fine < SNURRA_EQ_BANDS; ++fine) heard.eq.db[fine] = m_master_band[size_t(fine)].load(std::memory_order_relaxed);
	m_master_stage.run(out, frames, m_output ? m_output->rate() : 48000, heard, peak, least);
	m_master_loudness.measure(out, frames, m_output ? m_output->rate() : 48000);
	if (m_master_metered.load(std::memory_order_relaxed)) {
		uint32_t at = m_master_scope_at.load(std::memory_order_relaxed);
		for (int i = 0; i < frames; ++i) m_master_scope[at++ % SCOPE].store(0.5f * (out[2 * i] + out[2 * i + 1]), std::memory_order_relaxed);
		m_master_scope_at.store(at, std::memory_order_release);
	}
	if (peak > m_master_peak.load(std::memory_order_relaxed)) m_master_peak.store(peak, std::memory_order_relaxed);
	if (peak > 1e-3f) {
		const int64_t now = snurra_clock_us();
		m_heard_last_us.store(now, std::memory_order_relaxed);
		heard_last().store(now, std::memory_order_relaxed);
	}
	if (least < m_master_reduction.load(std::memory_order_relaxed)) m_master_reduction.store(least, std::memory_order_relaxed);
	if (peak > m_headroom_peak.load(std::memory_order_relaxed)) m_headroom_peak.store(peak, std::memory_order_relaxed);
	if (least < m_headroom_reduction.load(std::memory_order_relaxed)) m_headroom_reduction.store(least, std::memory_order_relaxed);
}

void snurra_engine::sweep() {
	const int64_t now = snurra_clock_us();
	const uint64_t cycle = m_cycles.load(std::memory_order_acquire);
	const bool was_busy = busy();
	sweep_generators(now, cycle);
	for (int i = int(m_retiring.size()) - 1; i >= 0; --i) {
		const retiring_t retiring = m_retiring.at(i);
		if (retiring.at_us > now) continue;
		m_retiring.removeAt(i);
		if (m_unplaced.removeOne(retiring.deck)) {
			/* Never in the mix: no callback to wait for. */
			m_graveyard << buried_t{ retiring.deck, cycle >= 2 ? cycle - 2 : 0 };
			continue;
		}
		for (std::atomic<snurra_deck *> &slot : m_slots) {
			snurra_deck *expected = retiring.deck;
			if (slot.compare_exchange_strong(expected, nullptr, std::memory_order_acq_rel)) break;
		}
		m_graveyard << buried_t{ retiring.deck, cycle };
	}
	/*
	 * The callback that was running when a slot was cleared may still
	 * hold its deck; once the count has moved on by two, no callback can.
	 * A stopped output holds nothing. And not while its tile still reads
	 * it (snurra_deck::keep): one dropped from its window is deleted from
	 * the event loop, and ticked on the freed deck until then -- for as
	 * long as a menu or a dialog, whose loop holds such deletes back,
	 * stayed open (found by AddressSanitizer, 2026-12-10).
	 */
	for (int i = int(m_graveyard.size()) - 1; i >= 0; --i) {
		if (m_graveyard.at(i).deck->kept()) continue;
		if (m_running && cycle < m_graveyard.at(i).cycle + 2) continue;
		delete m_graveyard.at(i).deck;
		m_graveyard.removeAt(i);
	}
	if (busy()) return;
	const bool swept = m_sweeper->isActive();
	if (swept && m_leaving.isEmpty()) m_sweeper->stop();
	if (swept && was_busy) emit idle();
	/* The last deck or generator gone: held once its sound has died. */
	if (!m_held_empty && !m_hold_check->isActive() && empty()) hold_if_empty();
}
