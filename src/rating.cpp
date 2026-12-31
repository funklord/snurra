#include "snurra/rating.h"

#include <QElapsedTimer>
#include <QLoggingCategory>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <chrono>
#include <cmath>

#include "snurra/balance.h"
#include "snurra/clock.h"
#include "snurra/controls.h"
#include "snurra/source.h"
#include "snurra/tap.h"
#include "snurra/app_state.h"

Q_LOGGING_CATEGORY(rating_log, "snurra.rating", QtInfoMsg)

namespace {
/* The window, as a source for snurra_find_beats. */
class window_source : public snurra_source {
public:
	explicit window_source(const std::vector<float> &mono) : m_mono(mono) {}
	int read(float *out, int frames) override {
		const int n = int(std::min<int64_t>(frames, int64_t(m_mono.size()) - m_at));
		for (int i = 0; i < n; ++i) out[2 * i] = out[2 * i + 1] = m_mono[size_t(m_at + i)];
		m_at += std::max(0, n);
		return std::max(0, n);
	}
	bool at_end() const override { return m_at >= int64_t(m_mono.size()); }
	void seek(int64_t frame) override { m_at = std::clamp<int64_t>(frame, 0, int64_t(m_mono.size())); }
	int64_t position() const override { return m_at; }
	int64_t length() const override { return int64_t(m_mono.size()); }

private:
	const std::vector<float> &m_mono;
	int64_t m_at = 0;
};

constexpr float SILENT = 1e-4f;   /* -80 dB */
}

snurra_rating::snurra_rating(snurra_tap *tap, int rate, QObject *parent) : QObject(parent), m_tap(tap), m_rate(std::max(8000, rate)) {
	m_tap->skip();
	m_tap->set_on(true);
	m_thread = std::thread([this] { snurra_name_thread("snurra rating"); work(); });
}

snurra_rating::~snurra_rating() {
	m_stop = true;
	if (m_thread.joinable()) m_thread.join();
	m_tap->set_on(false);
}

void snurra_rating::listen_to(std::shared_ptr<snurra_tap> tap, int rate) {
	std::lock_guard<std::mutex> hold(m_lock);
	m_next = std::move(tap);
	m_next_rate = std::max(8000, rate);
}

std::vector<snurra_rating::rated_t> snurra_rating::rated() const {
	std::lock_guard<std::mutex> hold(m_lock);
	return m_rated;
}

int snurra_rating::now() const {
	std::lock_guard<std::mutex> hold(m_lock);
	return m_silent || m_rated.empty() ? -1 : m_rated.back().score;
}

int snurra_rating::average() const {
	std::lock_guard<std::mutex> hold(m_lock);
	double sum = 0;
	for (const rated_t &one : m_rated) sum += one.score;
	return m_rated.empty() ? -1 : int(std::lround(sum / double(m_rated.size())));
}

int snurra_rating::best() const {
	std::lock_guard<std::mutex> hold(m_lock);
	int at = -1;
	for (size_t i = 0; i < m_rated.size(); ++i)
		if (at < 0 || m_rated[i].score > m_rated[size_t(at)].score) at = int(i);
	return at;
}

void snurra_rating::work() {
	/* Halved at a sound card's rates: what the meter hears, harmony and
	 * onsets, is all under 12 kHz, and it is half the reading. */
	int by = m_rate >= 44100 ? 2 : 1, rate = m_rate / by;
	std::vector<float> come, window;
	/* How it is balanced is heard at the full rate: the treble's half of
	 * it is above what the halved sound holds. */
	auto ear = std::make_unique<snurra_band_ear>(m_rate, WINDOW_S);
	double heard_s = 0, rated_at = 0, quiet_s = 0;
	while (!m_stop) {
		std::this_thread::sleep_for(std::chrono::milliseconds(200));
		std::shared_ptr<snurra_tap> next;
		int next_rate = 0;
		{
			std::lock_guard<std::mutex> hold(m_lock);
			next.swap(m_next);
			next_rate = m_next_rate;
		}
		if (next) {
			m_tap->set_on(false);
			m_held = std::move(next);
			m_tap = m_held.get();
			m_tap->skip();
			m_tap->set_on(true);
			m_rate = next_rate;
			by = m_rate >= 44100 ? 2 : 1;
			rate = m_rate / by;
			come.clear();
			window.clear();
			ear = std::make_unique<snurra_band_ear>(m_rate, WINDOW_S);
			rated_at = heard_s;
			quiet_s = 0;
			if (!m_silent.exchange(true)) emit changed();
		}
		m_tap->take(come);
		const size_t whole = come.size() / size_t(by);
		float peak = 0;
		for (size_t i = 0; i < whole; ++i) {
			float v = 0;
			for (int k = 0; k < by; ++k) v += come[i * size_t(by) + size_t(k)] / float(by);
			window.push_back(v);
			peak = std::max(peak, std::abs(v));
		}
		if (m_rate >= 32000) ear->put(come.data(), whole * size_t(by));
		come.erase(come.begin(), come.begin() + std::ptrdiff_t(whole * size_t(by)));
		const double seconds = double(whole) / rate;
		quiet_s = peak > SILENT ? 0 : quiet_s + seconds;
		/* Nothing for three seconds: the set has stopped, and what was is
		 * no part of what comes after. Silence is not rated. */
		if (quiet_s > 3) {
			window.clear();
			ear->forget();
			rated_at = heard_s;
			if (!m_silent.exchange(true)) emit changed();
			continue;
		}
		heard_s += seconds;
		const size_t most = size_t(WINDOW_S) * size_t(rate);
		if (window.size() > most + size_t(rate)) window.erase(window.begin(), window.end() - std::ptrdiff_t(most));
		if (window.size() < size_t(LEAST_S) * size_t(rate) || heard_s - rated_at < EVERY_S) continue;
		rated_at = heard_s;
		QElapsedTimer took;
		took.start();
		window_source source(window);
		const snurra_beat_grid grid = snurra_find_beats(source, rate, [this] { return m_stop.load(std::memory_order_relaxed); });
		if (m_stop) return;
		/* Without what comes back it has nothing to go by but its key. */
		if (grid.repeat < 0) {
			qCDebug(rating_log, "no number: %.0f s heard are too few to say what comes back", double(window.size()) / rate);
			continue;
		}
		rated_t one;
		one.at_s = heard_s;
		const snurra_balance balance = snurra_balance_of(ear->heard());
		const double voice = m_voice.load(std::memory_order_relaxed);
		const double in_time = in_time_now(snurra_clock_us());
		one.score = snurra_catchiness(grid, -1, &one.parts, voice, in_time, m_sung.load(std::memory_order_relaxed), snurra_balance_part(balance));
		one.amiss = snurra_balance_said(balance);
		one.sure = voice >= 0;
		qCDebug(rating_log, "%d of 100 at %.0f s, from %.0f s of sound, worked out in %lld ms; its spectrum %.1f dB off (%s)", one.score, heard_s, double(window.size()) / rate, (long long)took.elapsed(),
		        double(balance.fault), qUtf8Printable(one.amiss));
		if (one.score < 0) continue;
		/* In no key and with no beat it is no music: an empty room through
		 * a microphone, an applause. Not a bad tune, 0 of 100; nothing. A
		 * hiss fits its nearest key at 0.30, a tune at 0.8. */
		if (!grid.valid() && grid.key_fit < 0.4 && one.parts.pulse <= 0) {
			qCDebug(rating_log, "no number: neither a key (%.2f) nor a beat in it", grid.key_fit);
			if (!m_silent.exchange(true)) emit changed();
			continue;
		}
		{
			std::lock_guard<std::mutex> hold(m_lock);
			m_rated.push_back(one);
		}
		m_silent = false;
		emit changed();
	}
}

void snurra_rating::note_in_time(double in_time, double weight) {
	if (weight <= 0) return;
	std::lock_guard<std::mutex> hold(m_lock);
	m_in_time.push_back({ snurra_clock_us(), std::clamp(in_time, 0.0, 1.0), weight });
}

/* The window's: how much of what two decks played together kept to one
 * beat, by how loud the quieter was; -1 where only one was heard. */
double snurra_rating::in_time_now(int64_t now_us) {
	std::lock_guard<std::mutex> hold(m_lock);
	const int64_t from = now_us - int64_t(WINDOW_S) * 1000000;
	m_in_time.erase(m_in_time.begin(), std::find_if(m_in_time.begin(), m_in_time.end(), [from](const in_time_t &one) { return one.at_us >= from; }));
	double sum = 0, weights = 0;
	for (const in_time_t &one : m_in_time) {
		sum += one.in_time * one.weight;
		weights += one.weight;
	}
	/* Some seconds of two together, at full, before it says. */
	return weights >= 4 ? sum / weights : -1;
}

/* ---- on screen ---------------------------------------------------------- */

snurra_rating_view::snurra_rating_view(QWidget *parent) : QWidget(parent) {
	setObjectName(QStringLiteral("snurra-rating"));
	setAccessibleName(tr("How catchy the set is"));
}

QSize snurra_rating_view::sizeHint() const {
	const int line = fontMetrics().height();
	return { line * 26, line * 12 };
}

QSize snurra_rating_view::minimumSizeHint() const {
	const int line = fontMetrics().height();
	return { line * 14, line * 8 };
}

void snurra_rating_view::show_rating(const snurra_rating *rating) {
	m_listening = rating;
	m_rated = rating ? rating->rated() : std::vector<snurra_rating::rated_t>();
	m_now = rating ? rating->now() : -1;
	m_average = rating ? rating->average() : -1;
	m_best = rating ? rating->best() : -1;
	update();
}

void snurra_rating_view::paintEvent(QPaintEvent *) {
	QPainter painter(this);
	painter.setRenderHint(QPainter::Antialiasing);
	const QPalette &colours = palette();
	const int line = fontMetrics().height();
	const QColor ink = colours.color(QPalette::WindowText), accent = colours.color(QPalette::Highlight);
	QColor faint = ink;
	faint.setAlphaF(0.55f);
	auto clock = [](double seconds) {
		const int s = int(seconds);
		return QStringLiteral("%1:%2").arg(s / 60).arg(s % 60, 2, 10, QLatin1Char('0'));
	};
	/* The number now, large, and the set's beside it. */
	QFont large = font();
	snurra_scale_font(large, 3);
	const QFontMetrics big(large);
	painter.setFont(large);
	painter.setPen(ink);
	const bool sure = !m_rated.empty() && m_rated.back().sure;
	const QString now = m_now >= 0 ? QString::number(m_now) + (sure ? QString() : QStringLiteral("?")) : QStringLiteral("--");
	painter.drawText(line / 2, big.ascent(), now);
	painter.setFont(font());
	const int beside = line / 2 + big.horizontalAdvance(QStringLiteral("100?")) + line;
	/* Over two lines on a phone, where the second is free until there is a best. */
	painter.drawText(QRect(beside, line / 2, std::max(1, width() - beside), 2 * line), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
	                 m_average >= 0 ? tr("The set: %1").arg(m_average) : m_listening ? tr("Listening: the first number after half a minute") : tr("Not listening"));
	painter.setPen(faint);
	if (m_best >= 0 && m_best < int(m_rated.size()))
		painter.drawText(beside, 2 * line + fontMetrics().ascent() - line / 2, tr("Best: %1 at %2").arg(m_rated[size_t(m_best)].score).arg(clock(m_rated[size_t(m_best)].at_s)));
	/* What it is made of, a bar each. */
	int top = big.height() + line / 3;
	const snurra_catchy_parts parts = m_rated.empty() ? snurra_catchy_parts() : m_rated.back().parts;
	const std::pair<QString, float> each[] = { { tr("comes back"), parts.repeat }, { tr("hook"), parts.hook }, { tr("in a key"), parts.tonal }, { tr("voice"), parts.voice }, { tr("in time"), parts.in_time }, { tr("groove"), parts.groove }, { tr("balance"), parts.balance } };
	const int count = int(std::size(each)), wide = (width() - line) / count;
	QFont small = font();
	snurra_scale_font(small, 0.8);
	painter.setFont(small);
	for (int i = 0; i < count; ++i) {
		const QRectF bar(line / 2 + i * wide, top + line, wide - line / 2, line / 4.0);
		painter.setPen(faint);
		painter.drawText(QRectF(bar.left(), top, bar.width(), line), Qt::AlignLeft | Qt::AlignVCenter, QFontMetrics(small).elidedText(each[i].first, Qt::ElideRight, int(bar.width())));
		painter.setPen(Qt::NoPen);
		QColor ground = ink;
		ground.setAlphaF(0.15f);
		painter.setBrush(ground);
		painter.drawRect(bar);
		painter.setBrush(accent);
		if (each[i].second >= 0) painter.drawRect(QRectF(bar.left(), bar.top(), bar.width() * std::clamp(each[i].second, 0.0f, 1.0f), bar.height()));
	}
	/* What is amiss with the spectrum, in words, where something is. */
	if (!m_rated.empty() && !m_rated.back().amiss.isEmpty()) {
		painter.setPen(ink);
		painter.drawText(QRectF(line / 2.0, top + 1.5 * line, width() - line, line), Qt::AlignLeft | Qt::AlignVCenter,
		                 QFontMetrics(small).elidedText(m_rated.back().amiss, Qt::ElideRight, width() - line));
		top += line;
	}
	/* The set, 0 to 100 up, its mean across it. */
	const QRectF chart(line / 2, top + 2 * line, width() - line, height() - top - 2.5 * line);
	if (chart.height() < line || m_rated.empty()) return;
	const double from = m_rated.front().at_s, span = std::max(60.0, m_rated.back().at_s - from);
	auto place = [&](double at, double score) { return QPointF(chart.left() + (at - from) / span * chart.width(), chart.bottom() - score / 100 * chart.height()); };
	QColor rule = ink;
	rule.setAlphaF(0.2f);
	painter.setPen(QPen(rule, 1));
	painter.drawLine(chart.bottomLeft(), chart.bottomRight());
	if (m_average >= 0) {
		painter.setPen(QPen(rule, 1, Qt::DashLine));
		painter.drawLine(place(from, m_average), QPointF(chart.right(), place(from, m_average).y()));
	}
	QPainterPath path(place(from, m_rated.front().score));
	for (size_t i = 1; i < m_rated.size(); ++i) {
		/* Broken where the sound stopped between two. */
		if (m_rated[i].at_s - m_rated[i - 1].at_s > 3 * snurra_rating::EVERY_S) path.moveTo(place(m_rated[i].at_s, m_rated[i].score));
		else path.lineTo(place(m_rated[i].at_s, m_rated[i].score));
	}
	painter.setBrush(Qt::NoBrush);
	painter.setPen(QPen(accent, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
	painter.drawPath(path);
	painter.setPen(Qt::NoPen);
	painter.setBrush(accent);
	painter.drawEllipse(place(m_rated.back().at_s, m_rated.back().score), 3.5, 3.5);
}
