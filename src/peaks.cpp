#include "snurra/peaks.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>

#include "snurra/source.h"
#include "snurra/beats.h"
#include "snurra/app_state.h"

#include <QScopeGuard>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

namespace {
/* A Butterworth section, RBJ's: two in a row make the Linkwitz-Riley
 * slope the EQ splits with. In double, as the EQ's (deck.h). */
struct section {
	double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
	section(int rate, double hz, bool high) {
		const double w = 2 * M_PI * std::min(hz, 0.45 * rate) / std::max(1, rate);
		const double alpha = std::sin(w) / (2 * M_SQRT1_2);
		const double c = std::cos(w);
		const double a0 = 1 + alpha;
		b0 = (high ? (1 + c) / 2 : (1 - c) / 2) / a0;
		b1 = (high ? -(1 + c) : 1 - c) / a0;
		b2 = b0;
		a1 = -2 * c / a0;
		a2 = (1 - alpha) / a0;
	}
	double run(double x) {
		const double y = b0 * x + z1;
		z1 = b1 * x - a1 * y + z2;
		z2 = b2 * x - a2 * y;
		return y;
	}
};

/* The EQ's three bands of one stream (eq.h's DJ splits). */
struct band_split {
	section low[2], mid_up[2], mid_down[2], high[2];
	explicit band_split(int rate)
	    : low{ { rate, 250, false }, { rate, 250, false } }, mid_up{ { rate, 250, true }, { rate, 250, true } },
	      mid_down{ { rate, 4000, false }, { rate, 4000, false } }, high{ { rate, 4000, true }, { rate, 4000, true } } {}
	void run(double x, float &l, float &m, float &h) {
		l = float(std::abs(low[1].run(low[0].run(x))));
		m = float(std::abs(mid_down[1].run(mid_down[0].run(mid_up[1].run(mid_up[0].run(x))))));
		h = float(std::abs(high[1].run(high[0].run(x))));
	}
};
}

std::vector<snurra_peak> snurra_peaks_of(snurra_source &source, int64_t length, int columns,
                                         const std::function<bool(int first, const std::vector<snurra_peak> &values)> &piece,
                                         int rate) {
	std::vector<snurra_peak> peaks;
	if (length <= 0 || columns <= 0) return peaks;
	peaks.reserve(size_t(columns));
	constexpr int BLOCK = 4096;

	std::vector<float> block(2 * BLOCK);
	source.seek(0);
	band_split bands(rate);
	int column = 0;
	int run_from = 0;
	float loudest = 0, low = 0, mid = 0, high = 0;
	int64_t frame = 0;
	auto column_end = [&](int c) { return (int64_t(c) + 1) * length / columns; };
	auto close_column = [&] {
		snurra_peak made;
		made.all = loudest;
		made.low = snurra_peak::band(low);
		made.mid = snurra_peak::band(mid);
		made.high = snurra_peak::band(high);
		peaks.push_back(made);
		loudest = low = mid = high = 0;
		++column;
	};
	while (column < columns) {
		/* A source still arriving waits inside its read; nothing read and
		 * not at the end is that wait given up -- stopped. */
		const int n = source.read(block.data(), BLOCK);
		if (n <= 0 && !source.at_end()) break;
		for (int i = 0; i < n && column < columns; ++i, ++frame) {
			while (column < columns && frame >= column_end(column)) close_column();
			const float left = block[2 * size_t(i)], right = block[2 * size_t(i) + 1];
			loudest = std::max({ loudest, std::abs(left), std::abs(right) });
			float l, m, h;
			bands.run(0.5 * (double(left) + double(right)), l, m, h);
			low = std::max(low, l);
			mid = std::max(mid, m);
			high = std::max(high, h);
		}
		/* At the end, what is left: the last column, and any the source
		 * was shorter than its length said. */
		if (n <= 0)
			while (column < columns) close_column();
		/* Whatever a read finished, at once: the next read may wait for
		 * bytes, and the columns before the wait are to be seen during it.
		 * At most one piece a column. */
		if (column > run_from) {
			const std::vector<snurra_peak> run(peaks.begin() + run_from, peaks.begin() + column);
			if (!run.empty() && !piece(run_from, run)) break;
			run_from = column;
		}
	}
	return peaks;
}

namespace {
/*
 * A file's waveform, kept beside its beat grid (beats.h): reading it
 * decodes the whole of the sound, and a three hour DJ set -- the holder's
 * own use, a downloaded .webm opened bare -- took some 100 s of a core
 * each time it was opened (2026-11-24), where its beats came back from
 * the cache at once. A file of its own a track, under the cache's
 * peaks/: a line with the file's stamp and the column count, then each
 * column's loudest as a 32-bit float and its three bands as bytes and a
 * byte to spare (eight bytes; before the bands, four, under a name
 * without "b", let go of when the new is kept). Only for a file, or a lasting name, whose
 * stamp says when it has changed.
 */
/* One file a resolution: the deck view's scrolling waveform reads the
 * same track at a hundred columns a second beside the overview's 1024. */
QString kept_peaks_path(const QString &source, int audio_track, int columns, bool bands = true) {
	return QFileInfo(snurra_kept_file()).absolutePath() + QStringLiteral("/peaks/") + snurra_kept_key(source, audio_track)
	       + QStringLiteral("-%1").arg(columns) + (bands ? QStringLiteral("b") : QString());
}

constexpr int KEPT_COLUMN = 8;

QByteArray kept_peaks_head(const QString &source, int columns) {
	return (snurra_kept_stamp(source) + QStringLiteral(" %1\n").arg(columns)).toUtf8();
}

bool keeps_peaks(const QString &source) {
	return QFileInfo(source).isFile() || snurra_name_lasts(source);
}

bool kept_peaks(const QString &source, int audio_track, int columns, std::vector<snurra_peak> &peaks) {
	if (!keeps_peaks(source)) return false;
	QFile file(kept_peaks_path(source, audio_track, columns));
	if (!file.open(QIODevice::ReadOnly)) return false;
	if (file.readLine(256) != kept_peaks_head(source, columns)) return false;
	const QByteArray body = file.readAll();
	if (body.size() != qsizetype(columns) * KEPT_COLUMN) return false;
	peaks.resize(size_t(columns));
	const char *at = body.constData();
	for (snurra_peak &one : peaks) {
		std::memcpy(&one.all, at, sizeof(float));
		one.low = uint8_t(at[4]);
		one.mid = uint8_t(at[5]);
		one.high = uint8_t(at[6]);
		at += KEPT_COLUMN;
	}
	return true;
}

void keep_peaks(const QString &source, int audio_track, const std::vector<snurra_peak> &peaks) {
	if (!keeps_peaks(source) || peaks.empty()) return;
	const QString path = kept_peaks_path(source, audio_track, int(peaks.size()));
	QDir().mkpath(QFileInfo(path).absolutePath());
	QSaveFile file(path);
	if (!file.open(QIODevice::WriteOnly)) return;
	file.write(kept_peaks_head(source, int(peaks.size())));
	QByteArray body(qsizetype(peaks.size()) * KEPT_COLUMN, '\0');
	char *at = body.data();
	for (const snurra_peak &one : peaks) {
		std::memcpy(at, &one.all, sizeof(float));
		at[4] = char(one.low);
		at[5] = char(one.mid);
		at[6] = char(one.high);
		at += KEPT_COLUMN;
	}
	file.write(body);
	if (file.commit()) QFile::remove(kept_peaks_path(source, audio_track, int(peaks.size()), false));
}
}

snurra_peaks::snurra_peaks(const QString &source, int rate, int columns, snurra_peaks_piece piece, int audio_track) {
	m_thread = std::thread([this, source, rate, columns, piece, audio_track] {
		snurra_name_thread("snurra waveform");
		const auto through = qScopeGuard([this] { m_done.store(true, std::memory_order_release); });
		std::vector<snurra_peak> kept;
		/* A fixed count is known before the file is opened. */
		if (columns > 0 && kept_peaks(source, audio_track, columns, kept)) {
			if (!m_stop.load(std::memory_order_relaxed)) piece(0, kept);
			return;
		}
		std::unique_ptr<snurra_source> reader = snurra_open_source(source, rate, 0);
		if (!reader || reader->length() <= 0) return;
		const int count = columns > 0 ? columns : int(std::max<int64_t>(1, reader->length() * -columns / std::max(1, rate)));
		if (columns <= 0 && kept_peaks(source, audio_track, count, kept)) {
			if (!m_stop.load(std::memory_order_relaxed)) piece(0, kept);
			return;
		}
		if (audio_track >= 0 && reader->choose_audio_track(audio_track)) reader->seek(0);
		const std::vector<snurra_peak> peaks = snurra_peaks_of(
		        *reader, reader->length(), count,
		        [this, &piece](int first, const std::vector<snurra_peak> &values) {
			        if (m_stop.load(std::memory_order_relaxed)) return false;
			        piece(first, values);
			        return !m_stop.load(std::memory_order_relaxed);
		        },
		        rate);
		/* Kept only whole: a read stopped, or given up waiting, leaves
		 * columns short, and is not the file's waveform. One stopped as
		 * its last column came is whole. */
		if (int(peaks.size()) == count) keep_peaks(source, audio_track, peaks);
	});
}

snurra_peaks::snurra_peaks(std::shared_ptr<snurra_bytes> bytes, const QString &name, int rate, int columns, snurra_peaks_piece piece) {
	m_thread = std::thread([this, bytes, name, rate, columns, piece] {
		snurra_name_thread("snurra waveform");
		const auto through = qScopeGuard([this] { m_done.store(true, std::memory_order_release); });
		auto stopped = [this] { return m_stop.load(std::memory_order_relaxed); };
		std::unique_ptr<snurra_source> reader = snurra_open_source(bytes, name, rate, stopped);
		if (!reader || reader->length() <= 0) return;
		snurra_peaks_of(
		        *reader, reader->length(), columns,
		        [&stopped, &piece](int first, const std::vector<snurra_peak> &values) {
			        if (stopped()) return false;
			        piece(first, values);
			        return !stopped();
		        },
		        rate);
	});
}

snurra_peaks::snurra_peaks(std::function<std::unique_ptr<snurra_source>(std::function<bool()> stopped)> open, int columns,
                           snurra_peaks_piece piece, int rate) {
	m_thread = std::thread([this, open, columns, piece, rate] {
		snurra_name_thread("snurra waveform");
		const auto through = qScopeGuard([this] { m_done.store(true, std::memory_order_release); });
		auto stopped = [this] { return m_stop.load(std::memory_order_relaxed); };
		std::unique_ptr<snurra_source> reader = open(stopped);
		if (!reader || reader->length() <= 0) return;
		snurra_peaks_of(
		        *reader, reader->length(), columns,
		        [&stopped, &piece](int first, const std::vector<snurra_peak> &values) {
			        if (stopped()) return false;
			        piece(first, values);
			        return !stopped();
		        },
		        rate);
	});
}

snurra_peaks::~snurra_peaks() {
	m_stop.store(true);
	if (m_thread.joinable()) m_thread.join();
}
