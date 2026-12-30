#include "snurra/spectrum.h"

#include "snurra/deck.h"
#include "snurra/engine.h"
#include "snurra/eq.h"

#include <QAction>
#include <QDateTime>
#include <QMenu>
#include <QPainter>
#include <QSettings>

#include <cmath>
#include <complex>

namespace {
/* Read once, then as set: a tile asks ten times a second. Kept as
 * mixer/spectrum; a choice made of the level meter it replaced
 * (mixer/vu_meter, 2026-12-11) was a choice about the same cost, and is
 * taken until one is made again. */
QString &spectrum_cache() {
	static QString chosen = [] {
		QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
		if (settings.contains(QStringLiteral("mixer/spectrum"))) return settings.value(QStringLiteral("mixer/spectrum")).toString();
		return settings.value(QStringLiteral("mixer/vu_meter")).toString();
	}();
	return chosen;
}

/* An FFT in place, radix 2; `n` a power of two. */
void fft(std::vector<std::complex<float>> &a) {
	const size_t n = a.size();
	for (size_t i = 1, j = 0; i < n; ++i) {
		size_t bit = n >> 1;
		for (; j & bit; bit >>= 1) j ^= bit;
		j ^= bit;
		if (i < j) std::swap(a[i], a[j]);
	}
	for (size_t len = 2; len <= n; len <<= 1) {
		const double turn = -2 * M_PI / double(len);
		const std::complex<float> step(float(std::cos(turn)), float(std::sin(turn)));
		for (size_t i = 0; i < n; i += len) {
			std::complex<float> w(1, 0);
			for (size_t k = 0; k < len / 2; ++k) {
				const std::complex<float> u = a[i + k], v = a[i + k + len / 2] * w;
				a[i + k] = u + v;
				a[i + k + len / 2] = u - v;
				w *= step;
			}
		}
	}
}

constexpr int BAR = 4;   /* px a bar, gap included */
}

snurra_spectrum::snurra_spectrum(QWidget *parent) : QWidget(parent) {
	setAttribute(Qt::WA_TransparentForMouseEvents);
	setFocusPolicy(Qt::NoFocus);
}

double snurra_spectrum::fraction_of(double hz) const {
	if (m_across) return snurra_eq_fraction_of(hz);
	/* A third each: LOW to 250 Hz, MID to 4 kHz, HI to 20 kHz. */
	hz = std::clamp(hz, 20.0, 20000.0);
	if (hz < 250) return std::log(hz / 20) / std::log(250.0 / 20) / 3;
	if (hz < 4000) return (1 + std::log(hz / 250) / std::log(4000.0 / 250)) / 3;
	return (2 + std::log(hz / 4000) / std::log(20000.0 / 4000)) / 3;
}

double snurra_spectrum::hz_at(double fraction) const {
	if (m_across) return snurra_eq_hz_at(fraction);
	fraction = std::clamp(fraction, 0.0, 1.0) * 3;
	if (fraction < 1) return 20 * std::pow(250.0 / 20, fraction);
	if (fraction < 2) return 250 * std::pow(4000.0 / 250, fraction - 1);
	return 4000 * std::pow(20000.0 / 4000, fraction - 2);
}

void snurra_spectrum::show_deck(const snurra_deck *deck, bool smooth) {
	static_assert(FRAMES == snurra_deck::SCOPE && FRAMES == snurra_engine::SCOPE, "a look is all a scope keeps");
	static thread_local std::vector<float> frames(FRAMES);
	const uint32_t at = deck ? deck->scope(frames.data(), FRAMES) : m_last_at;
	show(deck ? frames.data() : nullptr, at, deck && deck->rate() > 0 ? deck->rate() : 48000, smooth);
}

void snurra_spectrum::show_master(const snurra_engine *engine, bool smooth) {
	static thread_local std::vector<float> frames(FRAMES);
	const uint32_t at = engine ? engine->master_scope(frames.data(), FRAMES) : m_last_at;
	show(engine ? frames.data() : nullptr, at, engine ? engine->rate() : 48000, smooth);
}

void snurra_spectrum::show(const float *frames, uint32_t at, double rate, bool smooth) {
	const int bars = std::max(1, (m_across ? width() : height()) / BAR);
	std::vector<float> now(size_t(bars), FLOOR_DB);
	/* What was kept since the last look; nothing new is silence. */
	constexpr int N = FRAMES;
	if (frames && at != m_last_at) {
		std::vector<std::complex<float>> bins(N);
		for (int i = 0; i < N; ++i) bins[size_t(i)] = frames[i] * float(0.5 - 0.5 * std::cos(2 * M_PI * i / (N - 1)));
		fft(bins);
		for (int bar = 0; bar < bars; ++bar) {
			const double from = hz_at(double(bar) / bars), to = hz_at(double(bar + 1) / bars);
			/* The loudest bin in its stretch, or the nearest where the
			 * stretch is narrower than a bin. */
			int first = int(std::floor(from * N / rate)), last = int(std::ceil(to * N / rate));
			first = std::clamp(first, 1, N / 2 - 1);
			last = std::clamp(last, first, N / 2 - 1);
			float most = 0;
			for (int k = first; k <= last; ++k) most = std::max(most, std::abs(bins[size_t(k)]));
			/* A full-scale sine under a Hann window: N / 4. */
			const float db = most > 0 ? 20 * std::log10(most * 4 / N) : FLOOR_DB;
			now[size_t(bar)] = std::clamp(db, FLOOR_DB, 0.0f);
		}
	}
	m_last_at = at;
	const qint64 ms = QDateTime::currentMSecsSinceEpoch();
	const float fall = smooth && m_last_ms >= 0 ? 40.0f * float(ms - m_last_ms) / 1000.0f : 1000.0f;
	m_last_ms = ms;
	if (m_shown.size() != now.size()) m_shown.assign(now.size(), FLOOR_DB);
	bool moved = false;
	for (size_t bar = 0; bar < now.size(); ++bar) {
		const float shown = std::max(now[bar], m_shown[bar] - fall);
		moved = moved || std::abs(shown - m_shown[bar]) > 0.5f;
		m_shown[bar] = shown;
	}
	if (moved) update();
}

float snurra_spectrum::level_at(double hz) const {
	if (m_shown.empty()) return FLOOR_DB;
	const int bar = std::clamp(int(fraction_of(hz) * double(m_shown.size())), 0, int(m_shown.size()) - 1);
	return m_shown[size_t(bar)];
}

void snurra_spectrum::paintEvent(QPaintEvent *) {
	if (m_shown.empty()) return;
	QPainter paint(this);
	QColor colour = palette().color(QPalette::Highlight);
	colour.setAlpha(80);
	const int bars = int(m_shown.size());
	const int along = m_across ? width() : height(), deep = m_across ? height() : width();
	for (int bar = 0; bar < bars; ++bar) {
		const float db = m_shown[size_t(bar)];
		if (db <= FLOOR_DB) continue;
		const double reach = double(deep) * double(db - FLOOR_DB) / double(-FLOOR_DB);
		const double start = double(bar) * along / bars;
		const double size = std::max(1.0, double(along) / bars - 1);
		if (m_across) paint.fillRect(QRectF(start, height() - reach, size, reach), colour);
		else paint.fillRect(QRectF(0, height() - start - size, reach, size), colour);
	}
}

QString snurra_spectrum_shown() {
	const QString &chosen = spectrum_cache();
	if (chosen == QLatin1String("light") || chosen == QLatin1String("off")) return chosen;
	return QStringLiteral("full");
}

QString snurra_spectrum_chosen() {
	return spectrum_cache();
}

void snurra_spectrum_choose(const QString &mode) {
	const QString chosen = mode == QLatin1String("full") || mode == QLatin1String("light") || mode == QLatin1String("off") ? mode : QString();
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	spectrum_cache() = chosen;
	settings.remove(QStringLiteral("mixer/vu_meter"));
	if (chosen.isEmpty()) settings.remove(QStringLiteral("mixer/spectrum"));
	else settings.setValue(QStringLiteral("mixer/spectrum"), chosen);
}

void snurra_add_spectrum_menu(QMenu *into) {
	QMenu *menu = into->addMenu(QObject::tr("Spectrum behind the EQ"));
	menu->setObjectName(QStringLiteral("snurra-spectrum-choices"));
	const QString chosen = snurra_spectrum_chosen();
	auto add = [&](const QString &words, const QString &mode) {
		QAction *one = menu->addAction(words);
		one->setCheckable(true);
		one->setChecked(chosen == mode);
		QObject::connect(one, &QAction::triggered, menu, [mode] { snurra_spectrum_choose(mode); });
	};
	add(QObject::tr("Default (full)"), QString());
	add(QObject::tr("Full"), QStringLiteral("full"));
	add(QObject::tr("Light, for a slow machine"), QStringLiteral("light"));
	add(QObject::tr("Off"), QStringLiteral("off"));
}
