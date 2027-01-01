#include "snurra/stem_sum.h"
#include "snurra/flac_file.h"
#include "snurra/source.h"

#include <QLoggingCategory>

#include <algorithm>
#include <cmath>
#include <memory>

Q_LOGGING_CATEGORY(stem_sum_log, "snurra.stems.sum", QtInfoMsg)

namespace {
constexpr int BLOCK = 4096;
/* Demucs' way of not clipping: a stem over 1/1.01 divided by 1.01 times its
 * peak, which then is this: 32442 of 32768 as it writes it in 16 bits, by
 * 32767 and cut off, a step and a half less. */
constexpr double PEAK_STEP = 1.0 / 32768, TURNED_DOWN_PEAK = 32442 * PEAK_STEP, PEAK_OFF = 2.5 * PEAK_STEP;
/* Past this a stem was not merely turned down. */
constexpr double MOST_UP = 4;
/* An encoder's delay is looked for so far each way, over so much sound, and
 * taken only where it leaves so much less: a steady tone fits at each of
 * its own periods. */
constexpr int MOST_LATE = 2400, LATE_OVER = 1 << 16;
constexpr double LATE_SAVES = 0.25;
constexpr double NOTHING_DB = -200;

double db_of(double left, double whole) { return left <= 0 || whole <= 0 ? NOTHING_DB : std::max(NOTHING_DB, 10 * std::log10(left / whole)); }

std::unique_ptr<snurra_source> opened(const snurra_stem_sound &one) {
	std::unique_ptr<snurra_source> source = snurra_open_source(one.file, SNURRA_STEM_RATE, 0);
	if (!source || source->stand_in()) return nullptr;
	if (source->audio_track() != one.track && one.track > 0) {
		source->choose_audio_track(one.track);
		if (source->audio_track() != one.track) return nullptr;
	}
	source->seek(0);
	return source;
}

/* `frames` of it, silence past its end: whether there was any left. */
bool fill(snurra_source &source, std::vector<float> &into, int frames) {
	into.assign(size_t(2 * frames), 0.0f);
	int got = 0;
	while (got < frames) {
		const int n = source.read(into.data() + 2 * got, frames - got);
		if (n <= 0) break;   /* a file: no more to come */
		got += n;
	}
	return got > 0;
}

/* How many frames the sum of `stems` is behind the tune, by the loudest of
 * a few places in it. */
int late_of(snurra_source &tune, std::vector<std::unique_ptr<snurra_source>> &stems, const std::vector<snurra_stem_sound> &asked) {
	const int64_t length = tune.length();
	std::vector<float> mix, loudest;
	int64_t at = 0;
	double most = 0;
	for (const double part : { 0.5, 0.3, 0.7, 0.1 }) {
		const int64_t from = std::max<int64_t>(MOST_LATE, int64_t(part * double(length)) - LATE_OVER / 2);
		tune.seek(from);
		fill(tune, mix, LATE_OVER);
		double power = 0;
		for (const float v : mix) power += double(v) * v;
		if (power > 1.5 * most) {
			most = power;
			at = from;
			loudest = mix;
		}
	}
	if (most <= 0) return 0;
	const int wide = LATE_OVER + 2 * MOST_LATE;
	std::vector<float> sum(static_cast<size_t>(wide)), piece;
	for (size_t k = 0; k < stems.size(); ++k) {
		stems[k]->seek(at - MOST_LATE);
		fill(*stems[k], piece, wide);
		for (int i = 0; i < wide; ++i) sum[size_t(i)] += float(asked[k].level) * (piece[size_t(2 * i)] + piece[size_t(2 * i + 1)]);
	}
	std::vector<float> one(static_cast<size_t>(LATE_OVER));
	double whole = 0;
	for (int i = 0; i < LATE_OVER; ++i) {
		one[size_t(i)] = loudest[size_t(2 * i)] + loudest[size_t(2 * i + 1)];
		whole += double(one[size_t(i)]) * one[size_t(i)];
	}
	/* What is left where the sum, at its best level, is taken from it. */
	auto left = [&](int lag) {
		const float *const other = sum.data() + MOST_LATE + lag;
		float both[8] = {}, own[8] = {};
		double cross = 0, power = 0;
		for (int i = 0; i < LATE_OVER; i += 8) {
			for (int j = 0; j < 8; ++j) {
				both[j] += one[size_t(i + j)] * other[i + j];
				own[j] += other[i + j] * other[i + j];
			}
			if (i % 1024 == 1016)
				for (int j = 0; j < 8; ++j) {
					cross += both[j];
					power += own[j];
					both[j] = own[j] = 0;
				}
		}
		return cross > 0 && power > 0 ? whole - cross * cross / power : whole;
	};
	const double in_step = left(0);
	if (in_step < 0.01 * whole) return 0;
	int best = 0;
	double least = in_step * LATE_SAVES;
	for (int lag = -MOST_LATE; lag <= MOST_LATE; ++lag)
		if (const double now = left(lag); now < least) {
			least = now;
			best = lag;
		}
	return best;
}

/* `a` x = `b`, a few by a few; false where it says nothing. */
bool solve(std::vector<std::vector<double>> a, std::vector<double> b, std::vector<double> &x) {
	const size_t n = b.size();
	for (size_t i = 0; i < n; ++i) {
		size_t top = i;
		for (size_t j = i + 1; j < n; ++j)
			if (std::abs(a[j][i]) > std::abs(a[top][i])) top = j;
		if (std::abs(a[top][i]) < 1e-9) return false;
		std::swap(a[i], a[top]);
		std::swap(b[i], b[top]);
		for (size_t j = i + 1; j < n; ++j) {
			const double times = a[j][i] / a[i][i];
			for (size_t k = i; k < n; ++k) a[j][k] -= times * a[i][k];
			b[j] -= times * b[i];
		}
	}
	x.assign(n, 0);
	for (size_t i = n; i-- > 0;) {
		double left = b[i];
		for (size_t k = i + 1; k < n; ++k) left -= a[i][k] * x[k];
		x[i] = left / a[i][i];
	}
	return true;
}
}

bool snurra_stem_sum::as_it_is() const {
	return late == 0 && std::all_of(levels.begin(), levels.end(), [](double level) { return level == 1; })
	       && std::all_of(peaks.begin(), peaks.end(), [](double peak) { return peak <= 1; });
}

snurra_stem_sum snurra_weigh_stems(const QString &tune, const std::vector<snurra_stem_sound> &stems) {
	snurra_stem_sum sum;
	const size_t count = stems.size();
	sum.levels.assign(count, 1.0);
	sum.peaks.assign(count, 0.0);
	const std::unique_ptr<snurra_source> whole = opened({ tune, 0, 1 });
	std::vector<std::unique_ptr<snurra_source>> parts;
	for (const snurra_stem_sound &one : stems) parts.push_back(opened(one));
	if (!whole || std::any_of(parts.begin(), parts.end(), [](const auto &part) { return !part; })) {
		sum.why = QStringLiteral("%1 could not be read").arg(whole ? QStringLiteral("a stem of it") : tune);
		return sum;
	}
	sum.late = late_of(*whole, parts, stems);
	/* All of it once, as it is and in step: every product of two of them,
	 * from which what is left at any levels follows. */
	auto weigh = [&](int late, std::vector<std::vector<double>> &own, std::vector<double> &cross, double &power) {
		own.assign(count, std::vector<double>(count, 0.0));
		cross.assign(count, 0.0);
		power = 0;
		whole->seek(std::max(0, -late));
		for (auto &part : parts) part->seek(std::max(0, late));
		std::vector<float> mix;
		std::vector<std::vector<float>> piece(count);
		for (;;) {
			bool any = fill(*whole, mix, BLOCK);
			for (size_t k = 0; k < count; ++k) any = fill(*parts[k], piece[k], BLOCK) || any;
			if (!any) break;
			for (int i = 0; i < 2 * BLOCK; ++i) {
				const double m = mix[size_t(i)];
				power += m * m;
			}
			for (size_t k = 0; k < count; ++k) {
				const float *const one = piece[k].data();
				double with_mix = 0;
				float peak = 0;
				for (int i = 0; i < 2 * BLOCK; ++i) {
					with_mix += double(one[i]) * mix[size_t(i)];
					peak = std::max(peak, std::abs(one[i]));
				}
				cross[k] += with_mix;
				sum.peaks[k] = std::max(sum.peaks[k], double(peak));
				for (size_t j = k; j < count; ++j) {
					double product = 0;
					for (int i = 0; i < 2 * BLOCK; ++i) product += double(one[i]) * piece[j][size_t(i)];
					own[k][j] += product;
					if (j != k) own[j][k] += product;
				}
			}
		}
	};
	auto left = [&](const std::vector<std::vector<double>> &own, const std::vector<double> &cross, double power, const std::vector<double> &levels) {
		double rest = power;
		for (size_t k = 0; k < count; ++k) {
			rest -= 2 * levels[k] * cross[k];
			for (size_t j = 0; j < count; ++j) rest += levels[k] * levels[j] * own[k][j];
		}
		return db_of(std::max(0.0, rest), power > 0 ? power : 1);
	};
	std::vector<double> asked(count);
	for (size_t k = 0; k < count; ++k) asked[k] = stems[k].level;
	std::vector<std::vector<double>> own;
	std::vector<double> cross;
	double power = 0;
	weigh(0, own, cross, power);
	sum.left_db = left(own, cross, power, asked);
	if (sum.late != 0) weigh(sum.late, own, cross, power);
	/* Those turned down, by what of the tune the rest leave to them; and
	 * the rest all by one level, where that leaves far less: a tune of one
	 * channel is played 3 dB lower in two than Demucs writes it. */
	std::vector<size_t> down, rest;
	for (size_t k = 0; k < count; ++k) (std::abs(sum.peaks[k] - TURNED_DOWN_PEAK) <= PEAK_OFF ? down : rest).push_back(k);
	auto fitted = [&](bool together, std::vector<double> &levels) {
		/* The unknowns: each turned down, then the rest as one. */
		const size_t n = down.size() + (together ? 1 : 0);
		std::vector<std::vector<double>> parts_of(n, std::vector<double>(count, 0.0));
		for (size_t i = 0; i < down.size(); ++i) parts_of[i][down[i]] = asked[down[i]];
		std::vector<double> held(count, 0.0);
		for (const size_t k : rest) (together ? parts_of[n - 1] : held)[k] = asked[k];
		auto product = [&](const std::vector<double> &one, const std::vector<double> &other) {
			double all = 0;
			for (size_t k = 0; k < count; ++k)
				for (size_t j = 0; j < count; ++j) all += one[k] * other[j] * own[k][j];
			return all;
		};
		std::vector<std::vector<double>> a(n, std::vector<double>(n, 0.0));
		std::vector<double> b(n, 0.0), x;
		for (size_t i = 0; i < n; ++i) {
			for (size_t k = 0; k < count; ++k) b[i] += parts_of[i][k] * cross[k];
			b[i] -= product(parts_of[i], held);
			for (size_t j = 0; j < n; ++j) a[i][j] = product(parts_of[i], parts_of[j]);
		}
		levels.assign(count, 1.0);
		if (n == 0 || !solve(a, b, x)) return n == 0;
		const double all = together ? x[n - 1] : 1;
		if (all < 0.5 || all > 2) return false;
		for (const size_t k : rest) levels[k] = all;
		for (size_t i = 0; i < down.size(); ++i) {
			/* Turned down, never up; the last half hundredth is the fit's own. */
			const double up = x[i] / all;
			if (up > MOST_UP || up < 0.9)
				qCInfo(stem_sum_log, "%s: stem %d would be turned up by %.3f to fit, which is no level of Demucs': left as it is", qUtf8Printable(tune), int(down[i]), up);
			levels[down[i]] = up > 1.005 && up <= MOST_UP ? x[i] : all;
		}
		return true;
	};
	auto left_at = [&](const std::vector<double> &levels) {
		std::vector<double> at(count);
		for (size_t k = 0; k < count; ++k) at[k] = asked[k] * levels[k];
		return left(own, cross, power, at);
	};
	std::vector<double> levels_of;
	if (fitted(false, levels_of)) sum.levels = levels_of;
	constexpr double TOGETHER_SAVES_DB = 6;
	if (!rest.empty() && fitted(true, levels_of) && left_at(levels_of) < left_at(sum.levels) - TOGETHER_SAVES_DB) sum.levels = levels_of;
	sum.right_db = left_at(sum.levels);
	sum.read = true;
	QStringList levels, peaks;
	for (const double level : sum.levels) levels << QString::number(level, 'f', 3);
	for (const double peak : sum.peaks) peaks << QString::number(peak, 'f', 5);
	qCInfo(stem_sum_log, "%s: its stems leave %.1f dB of it as they are, %.1f dB turned up by %s and moved %d frames; their peaks %s", qUtf8Printable(tune), sum.left_db, sum.right_db,
	       qUtf8Printable(levels.join(QLatin1Char(' '))), -sum.late, qUtf8Printable(peaks.join(QLatin1Char(' '))));
	return sum;
}

QStringList snurra_right_stems(const std::vector<snurra_stem_sound> &stems, const snurra_stem_sum &sum, const QStringList &names,
                               const QString &folder, double &kept_at, QString &why) {
	double loudest = 0;
	for (size_t k = 0; k < stems.size(); ++k) loudest = std::max(loudest, sum.peaks[k] * stems[k].level * sum.levels[k]);
	kept_at = loudest > 1 - PEAK_STEP ? (1 - PEAK_STEP) / loudest : 1;
	QStringList made;
	std::vector<float> piece;
	for (size_t k = 0; k < stems.size(); ++k) {
		const std::unique_ptr<snurra_source> source = opened(stems[k]);
		const QString to = folder + QLatin1Char('/') + names.at(int(k)) + QStringLiteral(".right.flac");
		snurra_flac_file file;
		if (!source || !file.open(to, SNURRA_STEM_RATE, false, 16)) {
			why = source ? file.error() : QStringLiteral("%1 could not be read").arg(stems[k].file);
			return {};
		}
		const float level = float(stems[k].level * sum.levels[k] * kept_at);
		/* Begun too early, silence before them. */
		if (sum.late < 0) {
			piece.assign(size_t(-2 * sum.late), 0.0f);
			if (!file.write(piece.data(), -sum.late)) {
				why = file.error();
				return {};
			}
		}
		source->seek(std::max(0, sum.late));
		piece.resize(size_t(2 * BLOCK));
		for (;;) {
			const int n = source->read(piece.data(), BLOCK);
			if (n <= 0) break;
			for (int i = 0; i < 2 * n; ++i) piece[size_t(i)] *= level;
			if (!file.write(piece.data(), n)) {
				why = file.error();
				return {};
			}
		}
		if (!file.finish()) {
			why = file.error();
			return {};
		}
		made << to;
	}
	return made;
}
