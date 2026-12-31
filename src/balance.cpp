#include "snurra/balance.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QLoggingCategory>
#include <QStringList>

#include <algorithm>
#include <cmath>
#include <vector>

Q_LOGGING_CATEGORY(balance_log, "snurra.balance", QtInfoMsg)

namespace {
#include "balance_weights.inc"   /* BALANCE_IN, BALANCE_HIDDEN; the means, scales and weights */

constexpr int BARK = 27, N = SNURRA_BALANCE_BANDS;
constexpr double DB = 4.342944819032518;   /* ten over the log of ten */
/* Each band's middle, Hz (year.cpp's edges). */
constexpr double MIDDLE[N] = { 35, 71, 122, 173, 245, 346, 452, 567, 696, 842, 997, 1171, 1371, 1595, 1855, 2154, 2503, 2916, 3414, 4035, 4829, 5824, 7020, 8553, 10677 };
}

snurra_balance snurra_balance_of(const snurra_bands_heard &bands) {
	snurra_balance found;
	if (!bands.known) return found;
	/* A band 70 dB under the whole has nothing in it: a tone, a test
	 * signal, a telephone's line. Not a mix, and none like it was taught. */
	for (int b = 0; b < N; ++b)
		if (bands.raw[size_t(b)] < -16) {
			qCDebug(balance_log, "nothing around %.0f Hz: no mix to judge the balance of", MIDDLE[b]);
			return found;
		}
	/* The balance itself, against its own mean, then the four ratios that
	 * no EQ changes, in dB all. */
	std::array<float, BALANCE_IN> in{};
	double mean = 0;
	for (int b = 0; b < N; ++b) mean += double(bands.raw[size_t(b)]) * DB / N;
	for (int b = 0; b < N; ++b) in[size_t(b)] = float(double(bands.raw[size_t(b)]) * DB - mean);
	for (int k = 1; k < 5; ++k)
		for (int b = 0; b < N; ++b) in[size_t(k * N + b)] = float(double(bands.raw[size_t(k * BARK + b)]) * DB);
	for (int i = 0; i < BALANCE_IN; ++i) in[size_t(i)] = std::clamp((in[size_t(i)] - BALANCE_MEAN[i]) / BALANCE_SCALE[i], -8.0f, 8.0f);
	std::array<float, BALANCE_HIDDEN> first{}, second{};
	for (int h = 0; h < BALANCE_HIDDEN; ++h) {
		float sum = BALANCE_B1[h];
		for (int i = 0; i < BALANCE_IN; ++i) sum += in[size_t(i)] * BALANCE_W1[i][h];
		first[size_t(h)] = std::max(sum, 0.0f);
	}
	for (int h = 0; h < BALANCE_HIDDEN; ++h) {
		float sum = BALANCE_B2[h];
		for (int i = 0; i < BALANCE_HIDDEN; ++i) sum += first[size_t(i)] * BALANCE_W2[i][h];
		second[size_t(h)] = std::max(sum, 0.0f);
	}
	double square = 0;
	for (int b = 0; b < N; ++b) {
		float sum = BALANCE_B3[b];
		for (int i = 0; i < BALANCE_HIDDEN; ++i) sum += second[size_t(i)] * BALANCE_W3[i][b];
		found.off[size_t(b)] = sum;
		square += double(sum) * double(sum) / N;
	}
	found.fault = float(std::sqrt(square));
	found.known = true;
	return found;
}

double snurra_balance_part(const snurra_balance &balance) {
	if (!balance.known) return -1;
	return std::clamp(1.0 - double(balance.fault - SNURRA_BALANCE_LEAST) / double(SNURRA_BALANCE_WORST - SNURRA_BALANCE_LEAST), 0.0, 1.0);
}

bool snurra_balance_mend(const snurra_balance &balance, snurra_eq &eq) {
	eq = snurra_eq();
	if (!balance.known || balance.fault < SNURRA_BALANCE_LEAST) {
		qCDebug(balance_log, "the balance left alone: %s, %.1f dB off where %.1f is sure", balance.known ? "known" : "not known", double(balance.fault), double(SNURRA_BALANCE_LEAST));
		return false;
	}
	float add[SNURRA_EQ_BANDS] = {};
	int heard[SNURRA_EQ_BANDS] = {};
	for (int b = 0; b < N; ++b) {
		const int fine = snurra_eq::fine_at(MIDDLE[b]);
		add[fine] -= balance.off[size_t(b)];
		++heard[fine];
	}
	/* A part wanting more than may be raised gets that much: the rest taken
	 * down for it instead mended no better (project.md #balance) and left
	 * the tune up to 3 dB quieter. */
	eq.splits = snurra_eq::TWELVE;
	bool any = false;
	for (int fine = 0; fine < SNURRA_EQ_BANDS; ++fine) {
		if (!heard[fine]) continue;
		eq.db[fine] = std::round(2 * std::clamp(add[fine] / float(heard[fine]), -SNURRA_MEND_CUT, SNURRA_MEND_RAISE)) / 2;
		any = any || eq.db[fine] != 0;
	}
	/* What nothing was heard in goes with its neighbour: no step in the
	 * line below 32 Hz or above 12 kHz. */
	for (int fine = SNURRA_EQ_BANDS / 2; fine >= 0; --fine)
		if (!heard[fine]) eq.db[fine] = eq.db[fine + 1];
	for (int fine = SNURRA_EQ_BANDS / 2; fine < SNURRA_EQ_BANDS; ++fine)
		if (!heard[fine]) eq.db[fine] = eq.db[fine - 1];
	eq.merge_near();
	qCInfo(balance_log, "%.1f dB off its kind (%s): mended by %.1f %.1f %.1f %.1f %.1f %.1f %.1f %.1f %.1f %.1f dB from 32 Hz up", double(balance.fault), qUtf8Printable(snurra_balance_said(balance)),
	        double(eq.level(1)), double(eq.level(2)), double(eq.level(3)), double(eq.level(4)), double(eq.level(5)), double(eq.level(6)), double(eq.level(7)), double(eq.level(8)), double(eq.level(9)), double(eq.level(10)));
	return any;
}

QString snurra_balance_said(const snurra_balance &balance) {
	if (!balance.known || balance.fault < SNURRA_BALANCE_LEAST) return {};
	/* The places an engineer has words for, and the words: too much of
	 * it, too little. */
	static const struct {
		double from, to;
		const char *much, *little;
	} place[] = {
		{ 0, 60, QT_TRANSLATE_NOOP("snurra_balance", "rumbling"), QT_TRANSLATE_NOOP("snurra_balance", "no deep bass") },
		{ 60, 150, QT_TRANSLATE_NOOP("snurra_balance", "boomy"), QT_TRANSLATE_NOOP("snurra_balance", "thin") },
		{ 150, 500, QT_TRANSLATE_NOOP("snurra_balance", "muddy"), QT_TRANSLATE_NOOP("snurra_balance", "lacking warmth") },
		{ 500, 1500, QT_TRANSLATE_NOOP("snurra_balance", "boxy"), QT_TRANSLATE_NOOP("snurra_balance", "hollow") },
		{ 1500, 6000, QT_TRANSLATE_NOOP("snurra_balance", "harsh"), QT_TRANSLATE_NOOP("snurra_balance", "distant") },
		{ 6000, 20000, QT_TRANSLATE_NOOP("snurra_balance", "sharp in the treble"), QT_TRANSLATE_NOOP("snurra_balance", "dull") },
	};
	struct worst_t {
		float db;
		int band;
		const char *word;
	};
	std::vector<worst_t> worst;
	for (const auto &one : place) {
		worst_t here{ 0, -1, nullptr };
		for (int b = 0; b < N; ++b)
			if (MIDDLE[b] >= one.from && MIDDLE[b] < one.to && std::abs(balance.off[size_t(b)]) > std::abs(here.db)) here = { balance.off[size_t(b)], b, nullptr };
		if (here.band < 0) continue;
		here.word = here.db > 0 ? one.much : one.little;
		worst.push_back(here);
	}
	std::stable_sort(worst.begin(), worst.end(), [](const worst_t &a, const worst_t &b) { return std::abs(a.db) > std::abs(b.db); });
	QStringList said;
	for (size_t i = 0; i < worst.size() && i < 2; ++i) {
		/* The second only where it is near as bad. */
		if (i > 0 && std::abs(worst[i].db) < 0.6f * std::abs(worst[0].db)) break;
		const double hz = MIDDLE[worst[i].band];
		const QString where = hz < 1000 ? QCoreApplication::translate("snurra_balance", "%1 Hz").arg(std::lround(hz / 10) * 10)
		                                : QCoreApplication::translate("snurra_balance", "%1 kHz").arg(hz / 1000, 0, 'f', 1);
		said << QCoreApplication::translate("snurra_balance", "%1 (%2 dB around %3)")
		                .arg(QCoreApplication::translate("snurra_balance", worst[i].word), QString::asprintf("%+d", int(std::lround(double(worst[i].db)))), where);
	}
	return said.join(QStringLiteral(", "));
}

snurra_balance snurra_balance_known(const snurra_scans &scans) {
	const QJsonArray kept = scans.value(QStringLiteral("year")).value.value(QLatin1String("bands")).toArray();
	snurra_bands_heard bands;
	if (kept.size() != int(bands.raw.size())) return {};
	for (int i = 0; i < kept.size(); ++i) bands.raw[size_t(i)] = float(kept[i].toDouble());
	bands.known = true;
	return snurra_balance_of(bands);
}
