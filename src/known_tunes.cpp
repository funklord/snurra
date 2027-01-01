#include "snurra/known_tunes.h"

#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLockFile>
#include <QLoggingCategory>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <thread>
#include <utility>

#include "snurra/beats.h"
#include "snurra/beside.h"
#include "snurra/clock.h"
#include "snurra/moved.h"
#include "snurra/source.h"
#include "snurra/app_state.h"

Q_LOGGING_CATEGORY(known_log, "snurra.known", QtInfoMsg)

namespace {
constexpr int RATE = SNURRA_LANDMARK_RATE, HOP = SNURRA_LANDMARK_HOP, WINDOW = 1024, BINS = WINDOW / 2;
/* A peak is the loudest within this many hops and bins about it; below 107
 * Hz and over 5 kHz a small speaker and a phone's microphone say little. */
constexpr int ROUND_HOPS = 7, ROUND_BINS = 12, LOW = 10, HIGH = 470;
/* Peaks a second and how many after it each is joined with: of a tune, and
 * of what is heard. The disk is the first two's, 21 numbers a second, and
 * the points', two bytes each: more of a tune's peaks, from its beginning
 * to its end, by which what the numbers propose is tried (fit_t). */
constexpr int KEPT_PEAKS = 7, KEPT_WITH = 3, KEPT_POINTS = 12;
constexpr int HEARD_PEAKS = 24, HEARD_WITH = 20, HEARD_POINTS = 40;
/* What is heard has more of them closer together: a tune mixed under
 * another, or with noise, has few of its own that are the loudest about. */
constexpr int HEARD_ROUND_HOPS = 4, HEARD_ROUND_BINS = 8;
constexpr int NEAR = 3, FAR = 95, APART = 110;   /* hops, hops, bins */

/* When, in the index: half hops from EARLY on, so that what began before the
 * tune did is no number of the one before it. A longer sound goes on in
 * another segment. */
constexpr int AT_BITS = 15;
constexpr uint32_t EARLY = 1024, SEGMENT = (1u << AT_BITS) - 2 * EARLY;
constexpr char MARK[] = "snurra-landmarks-3";   /* 2: how long each tune is; 3: its points */
constexpr int TABLE = (1 << 16) + 1;

/* How much likelier than chance a tune is to be there before it is told, in
 * nepers: if it is found again, and at once. A longer piece has more places
 * to be right by chance, and loops that go on being so (measured:
 * project.md #known-tunes). */
constexpr double LIKELY = 7, LIKELY_A_SECOND = 0.8, SURE = 1.9;
constexpr double LEAST_HEARD_S = 2;
constexpr int MOST_PER_CENT = 12;
constexpr size_t MOST_AT_ONCE = 4;
/* So much of the loudest heard explained, nothing is beside it. */
constexpr double ALONE = 0.85;
/* And over so much of what is heard, a tune's tempo is the right one. */
constexpr double THROUGHOUT = 0.7;

void fft(std::vector<std::complex<float>> &data) {
	static const std::vector<std::complex<float>> turns = [] {
		std::vector<std::complex<float>> all(BINS);
		for (size_t k = 0; k < all.size(); ++k) all[k] = std::polar(1.0f, float(-2 * M_PI * double(k) / WINDOW));
		return all;
	}();
	for (size_t i = 1, j = 0; i < WINDOW; ++i) {
		size_t bit = WINDOW >> 1;
		for (; j & bit; bit >>= 1) j ^= bit;
		j ^= bit;
		if (i < j) std::swap(data[i], data[j]);
	}
	for (size_t size = 2, step = WINDOW / 2; size <= WINDOW; size <<= 1, step >>= 1)
		for (size_t i = 0; i < WINDOW; i += size)
			for (size_t k = 0; k < size / 2; ++k) {
				const std::complex<float> a = data[i + k], c = data[i + k + size / 2], turn = turns[k * step];
				const std::complex<float> b(c.real() * turn.real() - c.imag() * turn.imag(), c.real() * turn.imag() + c.imag() * turn.real());
				data[i + k] = a + b;
				data[i + k + size / 2] = a - b;
			}
}

struct peak_t {
	int hop, bin;
	float over;   /* its band's mean, in nepers */
	int rank;     /* in its second, 0 the loudest */
	float pitch;  /* the bin, and how far between two of them it is */
};

/* The peaks of `mono`, whose hop 0 is hop `from` of the whole: those of hops
 * [take, end), the loudest `most` of each second. */
void peaks_of(const std::vector<float> &mono, int from, int take, int end, int most, int round_hops, int round_bins, std::vector<peak_t> &peaks) {
	const int hops = int(mono.size()) < WINDOW ? 0 : int((mono.size() - WINDOW) / HOP) + 1;
	if (hops == 0) return;
	static const std::array<float, WINDOW> window = [] {
		std::array<float, WINDOW> all{};
		for (int i = 0; i < WINDOW; ++i) all[size_t(i)] = float(0.5 - 0.5 * std::cos(2 * M_PI * i / (WINDOW - 1)));
		return all;
	}();
	std::vector<float> loud(size_t(hops) * BINS);
	std::vector<std::complex<float>> both(WINDOW);
	/* Two looks at a time, one in each half of a complex number. */
	for (int hop = 0; hop < hops; hop += 2) {
		const float *one = mono.data() + size_t(hop) * HOP, *other = hop + 1 < hops ? one + HOP : nullptr;
		for (size_t i = 0; i < WINDOW; ++i) both[i] = { one[i] * window[i], other ? other[i] * window[i] : 0.0f };
		fft(both);
		for (size_t k = 0; k < BINS; ++k) {
			const std::complex<float> a = both[k], b = both[(WINDOW - k) % WINDOW];
			const float plus = a.real() + b.real(), minus = a.imag() - b.imag(), up = a.imag() + b.imag(), down = b.real() - a.real();
			loud[size_t(hop) * BINS + k] = 0.5f * std::log((plus * plus + minus * minus) / 4 + 1e-8f);
			if (other) loud[size_t(hop + 1) * BINS + k] = 0.5f * std::log((up * up + down * down) / 4 + 1e-8f);
		}
	}
	std::array<double, BINS> mean{};
	for (int hop = 0; hop < hops; ++hop)
		for (size_t k = 0; k < BINS; ++k) mean[k] += double(loud[size_t(hop) * BINS + k]);
	for (double &one : mean) one /= hops;
	constexpr float FAINT = -6;   /* near silence every ripple is a peak */
	std::vector<peak_t> second;
	int now = -1;
	auto keep = [&] {
		if (int(second.size()) > most) {
			std::nth_element(second.begin(), second.begin() + most, second.end(), [](const peak_t &a, const peak_t &b) { return a.over > b.over; });
			second.resize(size_t(most));
		}
		std::sort(second.begin(), second.end(), [](const peak_t &a, const peak_t &b) { return a.over > b.over; });
		for (size_t i = 0; i < second.size(); ++i) second[i].rank = int(i);
		std::sort(second.begin(), second.end(), [](const peak_t &a, const peak_t &b) { return a.hop != b.hop ? a.hop < b.hop : a.bin < b.bin; });
		peaks.insert(peaks.end(), second.begin(), second.end());
		second.clear();
	};
	for (int hop = std::max(0, take - from); hop < std::min(hops, end - from); ++hop) {
		const int in = int(int64_t(from + hop) * HOP / RATE);
		if (in != now) keep();
		now = in;
		const float *row = loud.data() + size_t(hop) * BINS;
		for (int bin = LOW; bin < HIGH; ++bin) {
			const float value = row[bin];
			if (value < FAINT || value < row[bin - 1] || value < row[bin + 1]) continue;
			bool highest = true;
			for (int by = 0; by <= round_hops && highest; ++by) {
				for (const int at : { hop - by, hop + by }) {
					if (at < 0 || at >= hops) continue;
					const float *there = loud.data() + size_t(at) * BINS;
					for (int k = std::max(0, bin - round_bins); k <= std::min(BINS - 1, bin + round_bins); ++k)
						if (there[k] > value) {
							highest = false;
							break;
						}
					if (!highest) break;
				}
			}
			if (!highest) continue;
			/* The top of the curve through it and the two beside it. */
			const float bend = row[bin - 1] - 2 * value + row[bin + 1];
			second.push_back({ from + hop, bin, value - float(mean[size_t(bin)]), 0, float(bin) + (bend < -1e-6f ? std::clamp(0.5f * (row[bin - 1] - row[bin + 1]) / bend, -0.5f, 0.5f) : 0.0f) });
		}
	}
	keep();
}

/* The landmarks of the loudest `most` of each second. */
struct landmark_t {
	uint32_t what;   /* 24 bits: the first's bin, how far the second is above, the hops between */
	uint32_t at;     /* in hops */
};
std::vector<landmark_t> joined(const std::vector<peak_t> &every, int most, int with) {
	std::vector<peak_t> peaks;
	std::copy_if(every.begin(), every.end(), std::back_inserter(peaks), [&](const peak_t &one) { return one.rank < most; });
	std::vector<landmark_t> all;
	all.reserve(peaks.size() * size_t(with));
	for (size_t i = 0; i < peaks.size(); ++i) {
		int joined = 0;
		for (size_t j = i + 1; j < peaks.size() && joined < with; ++j) {
			const int after = peaks[j].hop - peaks[i].hop, above = peaks[j].bin - peaks[i].bin;
			if (after < NEAR || std::abs(above) > APART) continue;
			if (after > FAR) break;
			all.push_back({ uint32_t(peaks[i].bin) << 15 | uint32_t(above + 128) << 7 | uint32_t(after), uint32_t(peaks[i].hop) });
			++joined;
		}
	}
	return all;
}

/*
 * A tune's points, two bytes each: the bin above and the hops since the one
 * before it under. No peak is under LOW, so bin 0 is hops gone by alone.
 */
constexpr int GONE_BITS = 7, GONE_MOST = (1 << GONE_BITS) - 1;
std::vector<quint16> packed(const std::vector<peak_t> &peaks) {
	std::vector<quint16> all;
	int at = 0;
	for (const peak_t &one : peaks) {
		if (one.rank >= KEPT_POINTS) continue;
		for (; one.hop - at > GONE_MOST; at += GONE_MOST) all.push_back(GONE_MOST);
		all.push_back(quint16(one.bin << GONE_BITS | (one.hop - at)));
		at = one.hop;
	}
	return all;
}

/* One tune learnt, as its own file has it: its peaks, of which the index is
 * made when it is put into it. */
struct learnt_t {
	QString path, stamp;
	quint32 seconds = 0;
	std::vector<peak_t> peaks;
};
struct kept_peak_t {
	quint32 hop;
	quint16 bin, rank;
};

bool read_learnt(const QString &file, learnt_t &learnt, bool peaks) {
	QFile from(file);
	if (!from.open(QIODevice::ReadOnly)) return false;
	QDataStream in(&from);
	in.setVersion(QDataStream::Qt_6_0);
	QByteArray mark, body;
	in >> mark >> learnt.path >> learnt.stamp >> learnt.seconds;
	if (in.status() != QDataStream::Ok || mark != MARK) return false;
	if (!peaks) return true;
	in >> body;
	if (in.status() != QDataStream::Ok || body.size() % qsizetype(sizeof(kept_peak_t)) != 0) return false;
	std::vector<kept_peak_t> kept(size_t(body.size()) / sizeof(kept_peak_t));
	if (!body.isEmpty()) std::memcpy(kept.data(), body.constData(), size_t(body.size()));
	quint32 before = 0;
	for (const kept_peak_t &one : kept) {
		/* What the index has room for, whoever wrote the file. */
		if (one.bin < LOW || one.bin >= HIGH || one.hop < before || one.hop > quint32(INT32_MAX)) return false;
		before = one.hop;
		learnt.peaks.push_back({ int(one.hop), one.bin, 0, one.rank, float(one.bin) });
	}
	return true;
}

/* The peaks of all of it, from its beginning to its end; `stop` had it
 * given up: none. */
std::vector<peak_t> peaks_of_all(snurra_source &source, const std::function<bool()> &stop) {
	/* A minute and a half at a time, and what is about its edges twice. */
	constexpr int PIECE = 4096;
	std::vector<peak_t> peaks;
	std::vector<float> mono, block(2 * 8192);
	int from = 0, taken = 0;
	source.seek(0);
	for (bool more = true; more;) {
		if (stop && stop()) return {};
		const int n = source.read(block.data(), 8192);
		if (n > 0)
			for (int i = 0; i < n; ++i) mono.push_back(0.5f * (block[size_t(2 * i)] + block[size_t(2 * i + 1)]));
		more = n > 0;
		if (more && int(mono.size()) < (PIECE + 2 * ROUND_HOPS) * HOP + WINDOW) continue;
		/* Whole seconds: the loudest of each is of all of it. */
		int end = INT32_MAX;
		if (more) end = int(std::ceil(double(int64_t(from + PIECE) * HOP / RATE) * RATE / HOP));
		peaks_of(mono, from, taken, end, std::max(KEPT_PEAKS, KEPT_POINTS), ROUND_HOPS, ROUND_BINS, peaks);
		if (!more) break;
		taken = end;
		const int drop = std::max(0, end - ROUND_HOPS - from);
		mono.erase(mono.begin(), mono.begin() + std::ptrdiff_t(drop) * HOP);
		from += drop;
	}
	return peaks;
}
}

std::vector<float> snurra_at_landmark_rate(const std::vector<float> &mono, int rate) {
	/* A windowed sinc of eight of its own zeros either way, and steps of a
	 * 64th of a frame, which is enough for what is told apart by 11 Hz. */
	constexpr int ZEROS = 8, STEPS = 64;
	const double step = double(rate) / RATE, wide = std::max(1.0, step) * 1.05;
	const int half = int(std::ceil(ZEROS * wide));
	std::vector<float> shape(size_t(half * STEPS + 1));
	for (size_t i = 0; i < shape.size(); ++i) {
		const double x = double(i) / STEPS / wide, w = x < ZEROS ? 0.5 + 0.5 * std::cos(M_PI * x / ZEROS) : 0;
		shape[i] = float((x == 0 ? 1 : std::sin(M_PI * x) / (M_PI * x)) * w / wide);
	}
	std::vector<float> out(size_t(double(mono.size()) / step));
	for (size_t i = 0; i < out.size(); ++i) {
		const double place = double(i) * step;
		const int64_t at = int64_t(place);
		double sum = 0;
		for (int64_t k = std::max<int64_t>(0, at - half + 1); k <= std::min(int64_t(mono.size()) - 1, at + half); ++k)
			sum += double(mono[size_t(k)]) * double(shape[std::min(shape.size() - 1, size_t(std::abs(double(k) - place) * STEPS + 0.5))]);
		out[i] = float(sum);
	}
	return out;
}

/*
 * The one file, as it lies: a header, `table` -- where in the two lists
 * after it each upper 16 bits of a landmark begin -- the lower 8 bits of
 * each, in order, and where each was, a segment and a time; the points of
 * each tune, one after another; and the tunes.
 */
struct snurra_known_tunes::index_t {
	struct head_t {
		char mark[24];
		quint64 marks, points, tunes_at, tunes_size;
	};
	struct tune_t {
		QString path, stamp;
		quint32 first = 0, segments = 0, seconds = 0, points = 0;
		quint64 points_at = 0;
		QList<quint32> on_the_way;   /* the hop of every EVERY'th point: a set is hours long */
	};
	static constexpr int EVERY = 1024;
	QFile file;
	const uchar *bytes = nullptr;
	const quint32 *table = nullptr, *where = nullptr;
	const quint8 *low = nullptr;
	const quint16 *points = nullptr;
	quint64 marks = 0;
	std::vector<tune_t> tunes;
	QHash<QString, int> by_path;

	/* Where each EVERY of them have come to. */
	static QList<quint32> on_the_way(const std::vector<quint16> &points) {
		QList<quint32> all;
		quint32 hop = 0;
		for (size_t i = 0; i < points.size(); ++i) {
			hop += points[i] & GONE_MOST;
			if (i % EVERY == EVERY - 1) all << hop;
		}
		return all;
	}
	static quint64 where_at(quint64 marks) { return (sizeof(head_t) + TABLE * 4 + marks + 3) / 4 * 4; }
	static quint64 points_at(quint64 marks) { return where_at(marks) + marks * 4; }

	bool open(const QString &name) {
		file.setFileName(name);
		if (!file.open(QIODevice::ReadOnly) || file.size() < qint64(sizeof(head_t))) return false;
		const quint64 size = quint64(file.size());
		bytes = file.map(0, file.size());
		if (!bytes) return false;
		head_t head;
		std::memcpy(&head, bytes, sizeof head);
		if (std::strncmp(head.mark, MARK, sizeof head.mark) != 0) return false;
		if (head.marks > size || head.points > size || head.tunes_at != points_at(head.marks) + head.points * 2 || head.tunes_at > size || head.tunes_size != size - head.tunes_at) return false;
		marks = head.marks;
		table = reinterpret_cast<const quint32 *>(bytes + sizeof head);
		low = bytes + sizeof head + TABLE * 4;
		where = reinterpret_cast<const quint32 *>(bytes + where_at(marks));
		points = reinterpret_cast<const quint16 *>(bytes + points_at(marks));
		if (table[TABLE - 1] != marks) return false;
		for (int i = 1; i < TABLE; ++i)
			if (table[i] < table[i - 1]) return false;
		const QByteArray said = QByteArray::fromRawData(reinterpret_cast<const char *>(bytes + head.tunes_at), qsizetype(head.tunes_size));
		QDataStream in(said);
		in.setVersion(QDataStream::Qt_6_0);
		quint32 count = 0, segment = 0;
		quint64 point = 0;
		in >> count;
		for (quint32 i = 0; i < count && in.status() == QDataStream::Ok; ++i) {
			tune_t one;
			in >> one.path >> one.stamp >> one.segments >> one.seconds >> one.points >> one.on_the_way;
			one.first = segment;
			segment += one.segments;
			one.points_at = point;
			point += one.points;
			if (point > head.points || quint32(one.on_the_way.size()) != one.points / EVERY) return false;
			by_path.insert(one.path, int(tunes.size()));
			tunes.push_back(one);
		}
		return in.status() == QDataStream::Ok;
	}
	/* Whose segment it is. */
	int tune_of(quint32 segment) const {
		const auto after = std::upper_bound(tunes.begin(), tunes.end(), segment, [](quint32 s, const tune_t &one) { return s < one.first; });
		return after == tunes.begin() ? -1 : int(after - tunes.begin()) - 1;
	}
};

snurra_known_tunes &snurra_known_tunes::shared() {
	static snurra_known_tunes one(QFileInfo(snurra_kept_file()).absolutePath());
	return one;
}

snurra_known_tunes::snurra_known_tunes(const QString &folder) : m_folder(folder) {}
snurra_known_tunes::~snurra_known_tunes() = default;

QString snurra_known_tunes::loose(const QString &path) const { return m_folder + QStringLiteral("/landmarks/") + snurra_kept_key(path, -1); }

/* The file as it is now: another snurra may have put a new one there. */
std::shared_ptr<const snurra_known_tunes::index_t> snurra_known_tunes::index() {
	const std::lock_guard<std::mutex> hold(m_lock);
	const QString name = m_folder + QStringLiteral("/landmarks.idx");
	const QFileInfo now(name);
	const QString stamp = now.exists() ? QStringLiteral("%1 %2").arg(now.size()).arg(now.lastModified().toMSecsSinceEpoch()) : QString();
	if (m_index && stamp == m_index_stamp) return m_index;
	auto made = std::make_shared<index_t>();
	if (!stamp.isEmpty() && !made->open(name)) {
		qCWarning(known_log, "%s is not a whole index of landmarks of this form (%s): the tunes in it are to be learnt again", qUtf8Printable(name), MARK);
		made = std::make_shared<index_t>();
	}
	m_index = made;
	m_index_stamp = stamp;
	return m_index;
}

int snurra_known_tunes::count() { return int(index()->tunes.size()); }

bool snurra_known_tunes::knows(const QString &path) {
	const QString stamp = snurra_kept_stamp(path);
	const std::shared_ptr<const index_t> all = index();
	const auto it = all->by_path.constFind(QFileInfo(path).absoluteFilePath());
	if (it != all->by_path.constEnd() && all->tunes[size_t(*it)].stamp == stamp) return true;
	/* Learnt where it was before it moved (moved.h): found as it is now. */
	if (const QString was = snurra_moved_from(QFileInfo(path).absoluteFilePath()); !was.isEmpty())
		if (const auto there = all->by_path.constFind(was); there != all->by_path.constEnd() && all->tunes[size_t(*there)].stamp == stamp) return true;
	learnt_t learnt;
	return read_learnt(loose(path), learnt, false) && learnt.stamp == stamp;
}

bool snurra_known_tunes::learn(const QString &path, const std::function<bool()> &stop) {
	if (knows(path)) return true;
	const QString stamp = snurra_kept_stamp(path);
	const std::unique_ptr<snurra_source> source = snurra_open_source(path, RATE, 0, stop);
	if (!source || source->stand_in()) {
		qCInfo(known_log, "%s does not open, and is not learnt", qUtf8Printable(path));
		return false;
	}
	const std::vector<peak_t> peaks = peaks_of_all(*source, stop);
	if (stop && stop()) return false;
	std::vector<kept_peak_t> kept;
	kept.reserve(peaks.size());
	for (const peak_t &one : peaks) kept.push_back({ quint32(one.hop), quint16(one.bin), quint16(one.rank) });
	QDir().mkpath(m_folder + QStringLiteral("/landmarks"));
	QSaveFile file(loose(path));
	if (file.open(QIODevice::WriteOnly)) {
		QDataStream out(&file);
		out.setVersion(QDataStream::Qt_6_0);
		out << QByteArray(MARK) << QFileInfo(path).absoluteFilePath() << stamp << quint32(std::max<int64_t>(source->position(), 0) / RATE)
		    << QByteArray::fromRawData(reinterpret_cast<const char *>(kept.data()), qsizetype(kept.size() * sizeof(kept_peak_t)));
	}
	if (!file.commit()) {
		qCWarning(known_log, "the landmarks of %s could not be kept in %s: %s", qUtf8Printable(path), qUtf8Printable(file.fileName()), qUtf8Printable(file.errorString()));
		return false;
	}
	qCDebug(known_log, "%s learnt by %zu peaks over %lld s of it", qUtf8Printable(path), kept.size(), (long long)(std::max<int64_t>(source->position(), 0) / RATE));
	/* A library's thousands are not left as a file each. */
	constexpr int MANY = 500;
	if (m_learnt.fetch_add(1) % MANY == MANY - 1) gather();
	return true;
}

/* The old file and the new tunes run together, both in order: the old one
 * is read once through and nothing of it held. */
void snurra_known_tunes::gather() {
	const QDir folder(m_folder + QStringLiteral("/landmarks"));
	if (folder.entryList(QDir::Files).isEmpty()) return;
	QLockFile lock(m_folder + QStringLiteral("/landmarks.lock"));
	lock.setStaleLockTime(0);   /* its holder's end alone frees it */
	if (!lock.tryLock(0)) {
		qCInfo(known_log, "another snurra gathers the landmarks");
		return;
	}
	const int64_t began = snurra_clock_us();
	const std::shared_ptr<const index_t> old = index();
	/* Some at a time, for the memory they take. */
	constexpr size_t AT_ONCE = 8000000;
	std::vector<learnt_t> news;
	QStringList files;
	size_t many = 0;
	QHash<QString, int> newest;
	for (const QString &name : folder.entryList(QDir::Files)) {
		learnt_t one;
		const QString file = folder.filePath(name);
		if (!read_learnt(file, one, true)) {
			qCInfo(known_log, "%s holds no landmarks of this version, and goes", qUtf8Printable(file));
			QFile::remove(file);
			continue;
		}
		many += one.peaks.size();
		files << file;
		newest.insert(one.path, int(news.size()));
		news.push_back(std::move(one));
		if (many > AT_ONCE) break;
	}
	if (news.empty()) return;
	/* The segments anew: the old tunes' still theirs, then the new ones'. */
	constexpr quint32 GONE = UINT32_MAX;
	std::vector<quint32> now_is;
	std::vector<quint16> new_points;
	quint64 old_points = 0;
	QByteArray said;
	quint32 segment = 0, tunes = 0;
	{
		QByteArray list;
		QDataStream out(&list, QIODevice::WriteOnly);
		out.setVersion(QDataStream::Qt_6_0);
		for (const index_t::tune_t &one : old->tunes) {
			const bool replaced = newest.contains(one.path);
			for (quint32 i = 0; i < one.segments; ++i) now_is.push_back(replaced ? GONE : segment++);
			if (replaced) continue;
			out << one.path << one.stamp << one.segments << one.seconds << one.points << one.on_the_way;
			old_points += one.points;
			++tunes;
		}
		std::vector<uint64_t> all;
		all.reserve(many * KEPT_WITH);
		for (learnt_t &one : news) {
			const std::vector<landmark_t> found = joined(one.peaks, KEPT_PEAKS, KEPT_WITH);
			const quint32 segments = found.empty() ? 1 : found.back().at / 2 / SEGMENT + 1;
			if (segment + segments >= 1u << (32 - AT_BITS)) {
				qCWarning(known_log, "the index holds %u tunes and no more", tunes);
				break;
			}
			for (const landmark_t &mark : found) {
				const quint32 half = mark.at / 2, in = segment + half / SEGMENT;
				all.push_back(uint64_t(mark.what) << 32 | in << AT_BITS | (half % SEGMENT + EARLY));
			}
			const std::vector<quint16> points = packed(one.peaks);
			new_points.insert(new_points.end(), points.begin(), points.end());
			out << one.path << one.stamp << segments << one.seconds << quint32(points.size()) << index_t::on_the_way(points);
			segment += segments;
			++tunes;
			one.peaks = {};
		}
		std::sort(all.begin(), all.end());
		QDataStream head(&said, QIODevice::WriteOnly);
		head << tunes;
		said += list;

		/* Twice round: the lower bits and the table, then the places. */
		auto each = [&](auto &&take) {
			size_t next = 0;
			for (quint32 upper = 0; upper + 1 < quint32(TABLE); ++upper) {
				const quint64 from = old->table ? old->table[upper] : 0, to = old->table ? old->table[upper + 1] : 0;
				for (quint64 i = from; i < to; ++i) {
					const quint32 in = old->where[i] >> AT_BITS;
					if (in >= now_is.size() || now_is[in] == GONE) continue;
					const uint32_t what = upper << 8 | old->low[i];
					while (next < all.size() && uint32_t(all[next] >> 32) < what) {
						take(uint32_t(all[next] >> 32), uint32_t(all[next]));
						++next;
					}
					take(what, now_is[in] << AT_BITS | (old->where[i] & ((1u << AT_BITS) - 1)));
				}
				while (next < all.size() && uint32_t(all[next] >> 40) == upper) {
					take(uint32_t(all[next] >> 32), uint32_t(all[next]));
					++next;
				}
			}
		};
		std::vector<quint32> table(TABLE, 0);
		quint64 marks = 0;
		each([&](uint32_t what, uint32_t) {
			++table[(what >> 8) + 1];
			++marks;
		});
		for (int i = 1; i < TABLE; ++i) table[size_t(i)] += table[size_t(i - 1)];
		QSaveFile file(m_folder + QStringLiteral("/landmarks.idx"));
		if (!file.open(QIODevice::WriteOnly)) {
			qCWarning(known_log, "the landmarks cannot be gathered in %s: %s", qUtf8Printable(file.fileName()), qUtf8Printable(file.errorString()));
			return;
		}
		index_t::head_t top{};
		std::strncpy(top.mark, MARK, sizeof top.mark - 1);
		top.marks = marks;
		top.points = old_points + new_points.size();
		top.tunes_at = index_t::points_at(marks) + top.points * 2;
		top.tunes_size = quint64(said.size());
		file.write(reinterpret_cast<const char *>(&top), sizeof top);
		file.write(reinterpret_cast<const char *>(table.data()), TABLE * 4);
		QByteArray block;
		constexpr qsizetype BLOCK = 1 << 20;
		block.reserve(BLOCK + 8);
		each([&](uint32_t what, uint32_t) {
			block.append(char(what & 0xff));
			if (block.size() < BLOCK) return;
			file.write(block);
			block.resize(0);
		});
		block.append(qsizetype(index_t::where_at(marks) - (sizeof top + TABLE * 4 + marks)), '\0');
		each([&](uint32_t, uint32_t place) {
			block.append(reinterpret_cast<const char *>(&place), 4);
			if (block.size() < BLOCK) return;
			file.write(block);
			block.resize(0);
		});
		file.write(block);
		for (const index_t::tune_t &one : old->tunes)
			if (!newest.contains(one.path)) file.write(reinterpret_cast<const char *>(old->points + one.points_at), qint64(one.points) * 2);
		file.write(reinterpret_cast<const char *>(new_points.data()), qint64(new_points.size() * 2));
		file.write(said);
		if (!file.commit()) {
			qCWarning(known_log, "the landmarks were not gathered in %s: %s", qUtf8Printable(file.fileName()), qUtf8Printable(file.errorString()));
			return;
		}
		qCInfo(known_log, "%zu tunes learnt put with the others, %u in all by %llu landmarks and %llu points, in %lld ms", news.size(), tunes, (unsigned long long)marks, (unsigned long long)top.points,
		       (long long)(snurra_clock_us() - began) / 1000);
	}
	/* One learnt again meanwhile has another stamp, and stays. */
	for (int i = 0; i < files.size(); ++i) {
		learnt_t one;
		if (read_learnt(files[i], one, false) && one.stamp == news[size_t(i)].stamp) QFile::remove(files[i]);
	}
	lock.unlock();
	if (!folder.entryList(QDir::Files).isEmpty() && many > AT_ONCE) gather();
}

namespace {
/*
 * What is heard, as points a tune's can be laid on: which of them are
 * there, a hop and a bin either way, a bit each, and how likely one of a
 * tune's would be there by chance.
 */
struct heard_t {
	static constexpr int WORDS = BINS / 64, BAND = 32;
	std::vector<peak_t> peaks;
	std::vector<char> gone;   /* explained by a tune found already */
	int hops = 0;
	std::vector<uint64_t> there;
	/* The same, a pitch at a time: the hops of each bin, with room before
	 * and after for what lies past the ends. */
	static constexpr int ASIDE = 64;
	std::vector<uint64_t> along;
	int long_words = 0;
	std::array<float, BINS / BAND> chance{};
	std::array<float, BINS> of_bin{};   /* and at its pitch, two bins either way */

	void lay() {
		there.assign(size_t(hops) * WORDS, 0);
		long_words = (hops + 2 * ASIDE) / 64 + 2;
		along.assign(size_t(long_words) * BINS, 0);
		for (size_t i = 0; i < peaks.size(); ++i) {
			if (gone[i]) continue;
			for (int hop = std::max(0, peaks[i].hop - 1); hop <= std::min(hops - 1, peaks[i].hop + 1); ++hop)
				for (int bin = peaks[i].bin - 1; bin <= peaks[i].bin + 1; ++bin) {
					there[size_t(hop) * WORDS + size_t(bin / 64)] |= uint64_t(1) << (bin % 64);
					along[size_t(bin) * size_t(long_words) + size_t((hop + ASIDE) / 64)] |= uint64_t(1) << ((hop + ASIDE) % 64);
				}
		}
		std::array<int, BINS / BAND> many{};
		for (int hop = 0; hop < hops; ++hop)
			for (int band = 0; band < BINS / BAND; ++band) many[size_t(band)] += __builtin_popcount(uint32_t(there[size_t(hop) * WORDS + size_t(band / 2)] >> (band % 2 * 32)));
		std::array<int, BINS> each{};
		for (int hop = 0; hop < hops; ++hop)
			for (int bin = LOW; bin <= HIGH; ++bin) each[size_t(bin)] += at(hop, bin);
		for (int bin = 2; bin < BINS - 2; ++bin) of_bin[size_t(bin)] = float(each[size_t(bin - 2)] + each[size_t(bin - 1)] + each[size_t(bin)] + each[size_t(bin + 1)] + each[size_t(bin + 2)]) / float(5 * std::max(1, hops));
		for (size_t band = 0; band < many.size(); ++band) chance[band] = float(many[band]) / float(std::max(1, hops) * BAND);
	}
	bool at(int hop, int bin) const { return there[size_t(hop) * WORDS + size_t(bin / 64)] >> (bin % 64) & 1; }
	/* Whether it is there at eight hops from `hop` on, a byte each, 0 or 1. */
	uint64_t eight(int hop, int bin) const {
		static const std::array<uint64_t, 256> apart = [] {
			std::array<uint64_t, 256> all{};
			for (size_t i = 0; i < 256; ++i)
				for (int k = 0; k < 8; ++k) all[i] |= uint64_t(i >> k & 1) << (8 * k);
			return all;
		}();
		if (hop <= -ASIDE || hop >= hops) return 0;
		const uint64_t *row = along.data() + size_t(bin) * size_t(long_words) + size_t((hop + ASIDE) / 64);
		const int shift = (hop + ASIDE) % 64;
		const uint64_t bits = row[0] >> shift | (shift > 56 ? row[1] << (64 - shift) : 0);
		return apart[size_t(bits & 0xff)];
	}
	/* By chance: as many as its band has over all of it, more at a moment
	 * that has many about it, as a beat has, and more at a pitch that is
	 * there again and again, as a drum's or a bass note's is. Without those
	 * two, two tunes on one drum machine's beat were taken for each other. */
	float by_chance(int hop, int bin) const {
		const int from = std::clamp(bin - 24, 0, BINS - 49), word = from / 64, shift = from % 64;
		const uint64_t *row = there.data() + size_t(hop) * WORDS;
		uint64_t bits = row[word] >> shift;
		if (shift > 0 && word + 1 < WORDS) bits |= row[word + 1] << (64 - shift);
		const float about = float(__builtin_popcountll(bits & ((uint64_t(1) << 49) - 1))) / 49;
		const float band = std::max(0.005f, chance[size_t(bin / BAND)]);
		return std::clamp(band * std::pow(about / band * (of_bin[size_t(bin)] / band), 0.875f), 0.01f, 0.6f);
	}
};

/* In order of their upper halves, eight bits at a time: a library's are a
 * few hundred thousand at each tempo tried. */
void sort_votes(std::vector<quint64> &votes, std::vector<quint64> &other) {
	constexpr int BITS = 8, PASSES = 4;
	other.resize(votes.size());
	for (int pass = 0; pass < PASSES; ++pass) {
		const int shift = 32 + pass * BITS;
		std::array<size_t, 1 << BITS> from{};
		for (const quint64 one : votes) ++from[size_t(one >> shift & ((1 << BITS) - 1))];
		size_t sum = 0;
		for (size_t &one : from) sum += std::exchange(one, sum);
		for (const quint64 one : votes) other[from[size_t(one >> shift & ((1 << BITS) - 1))]++] = one;
		votes.swap(other);
	}
}

/* std::lround's call is most of what laying a tune on costs. */
int nearest(double value) {
	constexpr int UP = 1 << 24;   /* above nothing: a cast rounds towards it */
	return int(value + UP + 0.5) - UP;
}

/* A tune laid on what is heard: `at` its hop at the middle of it. */
struct fit_t {
	int tune = -1;
	double at = 0, tempo = 1, pitch = 1;
	double score = 0;        /* in nepers, how much likelier it is there than by chance */
	int from = 0, to = 0;    /* which of the hops heard */
	int hits = 0, of = 0;    /* its points there, and how many it has */
};
}

snurra_known_tunes::found_t snurra_known_tunes::find(const std::vector<float> &mono, double tempo, const std::function<bool()> &stop) {
	const std::vector<found_t> all = find_in(*index(), mono, tempo, {}, false, stop);
	return all.empty() ? found_t{} : all.front();
}

std::vector<snurra_known_tunes::found_t> snurra_known_tunes::find_all(const std::vector<float> &mono, double tempo, const std::function<bool()> &stop) {
	return find_in(*index(), mono, tempo, {}, true, stop);
}

std::vector<snurra_known_tunes::found_t> snurra_known_tunes::find_in(const index_t &all, const std::vector<float> &mono, double tempo_given, const among_t &among, bool several,
                                                                     const std::function<bool()> &stop) const {
	if (all.marks == 0 || int(mono.size()) < LEAST_HEARD_S * RATE) return {};
	const int64_t began = snurra_clock_us();
	heard_t heard;
	peaks_of(mono, 0, 0, INT32_MAX, HEARD_POINTS, HEARD_ROUND_HOPS, HEARD_ROUND_BINS, heard.peaks);
	if (heard.peaks.empty()) return {};
	heard.hops = int((mono.size() - WINDOW) / HOP) + 1;
	heard.gone.assign(heard.peaks.size(), 0);
	heard.lay();
	const double middle = heard.hops / 2.0, likely = LIKELY + LIKELY_A_SECOND * double(mono.size()) / RATE, sure = SURE * likely;

	/* A tune's points about where it is thought to be. */
	std::vector<peak_t> near;
	auto points_near = [&](int tune, double at, double tempo) {
		near.clear();
		const index_t::tune_t &one = all.tunes[size_t(tune)];
		const quint16 *from = all.points + one.points_at, *to = from + one.points;
		const double first = at - middle * tempo - 40, last = at + middle * tempo + 40;
		int hop = 0;
		if (const auto next = std::lower_bound(one.on_the_way.begin(), one.on_the_way.end(), quint32(std::max(0.0, first))); next != one.on_the_way.begin()) {
			from += (next - one.on_the_way.begin()) * index_t::EVERY;
			hop = int(*(next - 1));
		}
		for (; from != to; ++from) {
			hop += *from & GONE_MOST;
			if (hop > last) break;
			if (const int bin = *from >> GONE_BITS; bin && hop >= first) near.push_back({ hop, bin, 0, 0, float(bin) });
		}
	};
	/*
	 * How well it fits there. Each of its points tells for it where it was
	 * heard, the more the fewer would be by chance, and against it where it
	 * was not; and it is there for the stretch over which that comes to
	 * most, as it may come in or go out in the middle of what is heard.
	 */
	auto weigh = [&](fit_t &fit) {
		constexpr float HEARD = 0.4f;   /* of its points, through a noise as loud as it */
		double sum = 0;
		int start = -1, hits = 0, of = 0;
		fit.score = 0;
		for (const peak_t &one : near) {
			const int hop = int(std::lround((one.hop - fit.at) / fit.tempo + middle)), bin = int(std::lround(one.bin * fit.pitch));
			if (hop < 0 || hop >= heard.hops || bin >= HIGH || bin < LOW) continue;
			const float chance = heard.by_chance(hop, bin);
			const bool hit = heard.at(hop, bin);
			if (sum <= 0) {
				sum = 0;
				start = hop;
				hits = of = 0;
			}
			sum += double(hit ? std::max(0.0f, std::log(HEARD / chance)) : std::min(0.0f, std::log((1 - HEARD) / (1 - chance))));
			hits += hit;
			++of;
			if (sum > fit.score) {
				fit.score = sum;
				fit.from = start;
				fit.to = hop;
				fit.hits = hits;
				fit.of = of;
			}
		}
	};
	/* The landmarks place it within a tenth of a second and a half per cent:
	 * to where the most of its points are heard. Whether that is at the very
	 * edge, and more of them may be past it. */
	auto shift = [&](fit_t &fit, bool pitch_kept) {
		constexpr int EITHER = 5;   /* hops either way */
		const double tempo = fit.tempo, at = fit.at, pitch = fit.pitch;
		int most = -1;
		bool edge = false;
		for (int by = -6; by <= 6; ++by) {
			const double here = tempo * (1 + 0.001 * by);
			/* Eight hops at once, a byte each. */
			std::array<int, 16> hits{};
			uint64_t low = 0, high = 0;
			int added = 0;
			auto add = [&] {
				for (size_t k = 0; k < 8; ++k) {
					hits[k] += int(low >> (8 * k) & 0xff);
					hits[k + 8] += int(high >> (8 * k) & 0xff);
				}
				low = high = 0;
				added = 0;
			};
			for (const peak_t &one : near) {
				const int bin = nearest(one.bin * (pitch_kept ? pitch : pitch * here / tempo));
				if (bin >= HIGH || bin < LOW) continue;
				const int hop = nearest((one.hop - at) / here + middle);
				low += heard.eight(hop - EITHER, bin);
				high += heard.eight(hop - EITHER + 8, bin);
				if (++added == 255) add();
			}
			add();
			for (int k = 0; k <= 2 * EITHER; ++k) {
				/* The nearest of those as good. */
				const int off = EITHER - k, good = hits[size_t(k)] * 64 - std::abs(off) - std::abs(by);
				if (good <= most) continue;
				most = good;
				fit.tempo = here;
				fit.at = at + off * here;
				fit.pitch = pitch_kept ? pitch : pitch * here / tempo;
				edge = std::abs(by) == 6 || std::abs(off) == EITHER;
			}
		}
		return edge;
	};
	auto lay_on = [&](fit_t &fit, bool pitch_kept) {
		points_near(fit.tune, fit.at, fit.tempo);
		for (int again = 0; again < 4; ++again) {
			const bool edge = shift(fit, pitch_kept);
			weigh(fit);
			/* Most places tried are nothing, and not worth another. */
			if (!edge || fit.score < likely / 2) break;
		}
	};

	struct place_t {
		int score;
		quint32 key;
		int tune;
	};
	std::vector<fit_t> fits, told;
	std::vector<quint64> votes, votes_too;   /* a tune and distance, and which landmark heard */
	/* A chord held or a drum's one stroke is many landmarks at once, and
	 * another tune's may agree with all of them: moments are counted, of a
	 * third of a second, not landmarks. */
	constexpr int MOMENT = 16;
	std::vector<int> moments;
	double best = 0;
	/* Played `tempo` as fast as it is kept, at `pitch` times its pitch: the
	 * same on a turntable; 1 with its pitch kept, as decks do. */
	auto look = [&](double tempo, double pitch) {
		/* What is heard as it is kept: each peak's hop and its pitch, which is
		 * known closer than its bin, put back. No second look at the sound. */
		std::vector<peak_t> peaks;
		for (size_t i = 0; i < heard.peaks.size(); ++i)
			if (!heard.gone[i]) peaks.push_back(heard.peaks[i]);
		if (tempo != 1 || pitch != 1) {
			for (peak_t &one : peaks) {
				one.hop = int(std::lround(one.hop * tempo));
				one.bin = int(std::lround(double(one.pitch) / pitch));
			}
			peaks.erase(std::remove_if(peaks.begin(), peaks.end(), [](const peak_t &one) { return one.bin < LOW || one.bin >= HIGH; }), peaks.end());
		}
		const std::vector<landmark_t> marks = joined(peaks, HEARD_PEAKS, HEARD_WITH);
		votes.clear();
		/* What every tune has says nothing. */
		const quint64 common = 64 + all.marks / 50000;
		for (size_t which = 0; which < marks.size(); ++which) {
			const landmark_t &mark = marks[which];
			const quint32 upper = mark.what >> 8;
			const quint8 *from = all.low + all.table[upper], *to = all.low + all.table[upper + 1];
			const auto same = std::equal_range(from, to, quint8(mark.what & 0xff));
			if (quint64(same.second - same.first) > common) continue;
			for (const quint8 *one = same.first; one != same.second; ++one) votes.push_back(quint64(all.where[one - all.low] - mark.at / 2) << 32 | which);
		}
		sort_votes(votes, votes_too);
		/* How many within a tenth of a second or so of one distance. */
		std::vector<place_t> here;
		constexpr quint32 WIDE = 3;
		constexpr int LEAST = 3;
		constexpr size_t TRIED = 32;
		moments.assign(size_t(marks.empty() ? 0 : marks.back().at / MOMENT + 1), 0);
		int score = 0;
		for (size_t i = 0, j = 0; i < votes.size(); ++i) {
			const quint32 key = quint32(votes[i] >> 32);
			while (j < votes.size() && quint32(votes[j] >> 32) - key < WIDE) score += moments[marks[quint32(votes[j++])].at / MOMENT]++ == 0;
			if (score >= LEAST) {
				const int tune = all.tune_of(key >> AT_BITS);
				if (tune >= 0 && (among.except.isEmpty() || (all.tunes[size_t(tune)].path != among.except && (among.longest_s == 0 || all.tunes[size_t(tune)].seconds <= among.longest_s)))) {
					/* Once for each place in it, but its best. */
					if (here.empty() || here.back().tune != tune || key - here.back().key > 2 * WIDE) here.push_back({ score, key, tune });
					else if (score > here.back().score) here.back() = { score, key, tune };
				}
			}
			score -= --moments[marks[quint32(votes[i])].at / MOMENT] == 0;
		}
		if (here.size() > TRIED) {
			std::nth_element(here.begin(), here.begin() + TRIED, here.end(), [](const place_t &a, const place_t &b) { return a.score > b.score; });
			here.resize(TRIED);
		}
		for (const place_t &one : here) {
			fit_t fit;
			fit.tune = one.tune;
			fit.tempo = tempo;
			fit.pitch = pitch;
			const double began_at = (double(one.key & ((1u << AT_BITS) - 1)) - EARLY + double((one.key >> AT_BITS) - all.tunes[size_t(one.tune)].first) * SEGMENT) * 2;
			fit.at = began_at + 2 + middle * tempo;
			if (std::any_of(told.begin(), told.end(), [&](const fit_t &had) { return had.tune == fit.tune; })) continue;
			lay_on(fit, tempo != pitch);
			if (fit.score < likely) continue;
			best = std::max(best, fit.score);
			fits.push_back(fit);
		}
	};
	/* From the likeliest on: its own tempo, those given, a per cent slower
	 * and faster at a time, and a key or two up and down among them, which is
	 * as usual as a tempo far off. Until one is sure, and over nearly all of
	 * what is heard: at 8 % of a tune played 11 % slower a few seconds of it
	 * fit as surely, and its place in it is wrong; and on while the next step
	 * finds more. */
	std::vector<double> known_tempos{ tempo_given };
	auto search = [&] {
		look(1, 1);
		for (const double tempo : known_tempos)
			if (tempo != 1) {
				look(tempo, tempo);
				look(tempo, 1);
			}
		auto done = [&] {
			return best >= sure && std::any_of(fits.begin(), fits.end(), [&](const fit_t &one) { return one.score == best && one.to - one.from > THROUGHOUT * heard.hops; });
		};
		double before = best;
		for (int by = 1; by <= MOST_PER_CENT && !(done() && best <= before); ++by) {
			before = best;
			for (const double at : { 1 + 0.01 * by, 1 - 0.01 * by }) {
				if (stop && stop()) return false;
				if (std::any_of(known_tempos.begin(), known_tempos.end(), [&](double had) { return std::abs(at - had) < 0.001; })) continue;
				look(at, at);
				look(at, 1);
			}
			if (by == 4 && !done())
				for (const int key : { 1, -1, 2, -2 }) look(1, std::pow(2, key / 12.0));
		}
		return true;
	};
	/* What `one` explains of what is heard is taken out of it, and how much
	 * of the loudest that was. */
	auto take_out = [&](const fit_t &one) {
		points_near(one.tune, one.at, one.tempo);
		/* Its points, a little wider than they were looked for. */
		std::vector<uint64_t> its(size_t(heard.hops) * heard_t::WORDS, 0);
		for (const peak_t &point : near) {
			const int hop = int(std::lround((point.hop - one.at) / one.tempo + middle)), bin = int(std::lround(point.bin * one.pitch));
			if (bin >= HIGH || bin < LOW) continue;
			for (int h = std::max(0, hop - 2); h <= std::min(heard.hops - 1, hop + 2); ++h)
				for (int b = bin - 2; b <= bin + 2; ++b) its[size_t(h) * heard_t::WORDS + size_t(b / 64)] |= uint64_t(1) << (b % 64);
		}
		int loud = 0, explained = 0;
		for (size_t i = 0; i < heard.peaks.size(); ++i) {
			const peak_t &peak = heard.peaks[i];
			if (peak.hop >= one.from && peak.hop <= one.to && its[size_t(peak.hop) * heard_t::WORDS + size_t(peak.bin / 64)] >> (peak.bin % 64) & 1) heard.gone[i] = 1;
			loud += peak.rank < KEPT_POINTS / 2;
			explained += peak.rank < KEPT_POINTS / 2 && heard.gone[i];
		}
		heard.lay();
		return double(explained) / std::max(1, loud);
	};
	for (;;) {
		if (best < sure && !search()) return {};
		const auto first = std::max_element(fits.begin(), fits.end(), [](const fit_t &a, const fit_t &b) { return a.score < b.score; });
		if (first == fits.end()) break;
		/* A repeating figure fits nearly as well half a per cent off, for
		 * most of what is heard: the best of those about it. */
		fit_t one = *first;
		for (const int by : { -12, -8, -4, 4, 8, 12 }) {
			fit_t other = *first;
			const bool kept = std::abs(one.pitch - one.tempo) > 1e-9;
			other.tempo *= 1 + 0.001 * by;
			if (!kept) other.pitch = other.tempo;
			lay_on(other, kept);
			if (other.score > one.score) one = other;
		}
		told.push_back(one);
		if (!several || told.size() == MOST_AT_ONCE) break;
		/* What it leaves: a copy of the same recording explains nothing more,
		 * and another tune mixed with it, or after it, still does. */
		const double explained = take_out(told.back());
		if (explained > ALONE) break;
		known_tempos.push_back(told.back().tempo);
		std::vector<fit_t> left;
		std::swap(left, fits);
		best = 0;
		for (fit_t &other : left) {
			if (std::any_of(told.begin(), told.end(), [&](const fit_t &had) { return had.tune == other.tune; })) continue;
			points_near(other.tune, other.at, other.tempo);
			weigh(other);
			if (other.score < likely) continue;
			best = std::max(best, other.score);
			fits.push_back(other);
		}
	}
	std::vector<found_t> found;
	for (const fit_t &one : told) {
		const index_t::tune_t &tune = all.tunes[size_t(one.tune)];
		found_t is;
		is.path = snurra_moved_to(tune.path);
		is.tempo = one.tempo;
		is.pitch = one.pitch;
		is.at_s = (one.at + (double(mono.size()) / HOP - middle) * one.tempo) * HOP / RATE;
		is.from_s = double(one.from) * HOP / RATE;
		is.to_s = std::min(double(mono.size()), double(one.to) * HOP + WINDOW) / RATE;
		is.score = int(std::lround(one.score));
		is.hits = one.hits;
		is.of = one.of;
		is.sure = one.score >= sure;
		found.push_back(is);
		qCDebug(known_log, "%.0f s heard: %s from %.1f to %.1f s, %d of its %d points there (%d nepers over chance), at %.3f of its tempo and %.3f of its pitch", double(mono.size()) / RATE,
		        qUtf8Printable(is.path), is.from_s, is.to_s, is.hits, is.of, is.score, is.tempo, is.pitch);
	}
	qCDebug(known_log, "%.0f s heard: %zu of the tunes known in it, of %zu places tried, in %lld ms", double(mono.size()) / RATE, found.size(), fits.size(), (long long)(snurra_clock_us() - began) / 1000);
	return found;
}

/* By their names: "03 - DJ Pied Piper - Do You Really Like It (Radio Edit)"
 * and "Do_U_Really_Like_It_(DJ Pied Piper)", most of whose words are the
 * same. What is in brackets is which version, and a number its place. */
static bool same_tune(const QString &one, const QString &other) {
	if (one == other) return true;
	auto words = [](const QString &path) {
		static const QRegularExpression brackets(QStringLiteral("\\([^)]*\\)|\\[[^\\]]*\\]")), between(QStringLiteral("[^\\p{L}\\p{N}]+"));
		QSet<QString> all;
		for (const QString &word : QFileInfo(path).completeBaseName().toLower().remove(brackets).split(between, Qt::SkipEmptyParts)) {
			bool number = false;
			word.toInt(&number);
			if (!number) all << word;
		}
		return all;
	};
	const QSet<QString> a = words(one), b = words(other);
	const qsizetype least = std::min(a.size(), b.size());
	return least >= 2 && double((a & b).size()) >= 0.75 * double(least);
}

std::vector<snurra_known_tunes::part_t> snurra_known_tunes::parts_of(const QString &path, const std::function<bool()> &stop, const std::function<void(double)> &told) {
	constexpr int HEARD = 20 * RATE, EVERY = 10 * RATE;
	constexpr size_t WAITING = 8;
	const std::unique_ptr<snurra_source> source = snurra_open_source(path, RATE, 0, stop);
	if (!source || source->stand_in()) return {};
	gather();
	const std::shared_ptr<const index_t> all = index();
	if (all->marks == 0) return {};
	const int64_t began = snurra_clock_us();
	const among_t among{ QFileInfo(path).absoluteFilePath(), LONGEST_TUNE_S };
	struct look_t {
		int at;
		std::vector<float> mono;
	};
	std::mutex lock;
	std::condition_variable wake;
	std::deque<look_t> looks;
	std::vector<std::vector<found_t>> found;
	bool ended = false;
	std::atomic<bool> given_up{ false };
	std::vector<std::thread> threads;
	const int many = std::clamp(int(std::thread::hardware_concurrency()) / 4, 1, 6);
	for (int i = 0; i < many; ++i) {
		threads.emplace_back([&] {
			snurra_name_thread("snurra matches");
			for (;;) {
				look_t one;
				{
					std::unique_lock<std::mutex> hold(lock);
					wake.wait(hold, [&] { return ended || !looks.empty(); });
					if (looks.empty()) return;
					one = std::move(looks.front());
					looks.pop_front();
				}
				wake.notify_all();
				/* Each by itself, so that what is found is the same however the
				 * threads come to run. */
				std::vector<found_t> here = find_in(*all, one.mono, 1, among, true, [&] { return given_up.load(); });
				const std::lock_guard<std::mutex> hold(lock);
				found[size_t(one.at)] = std::move(here);
			}
		});
	}
	std::vector<float> mono, block(2 * 8192);
	source->seek(0);
	int count = 0;
	for (bool more = true; more;) {
		if (stop && stop()) {
			given_up = true;
			break;
		}
		const int n = source->read(block.data(), 8192);
		more = n > 0;
		for (int i = 0; i < n; ++i) mono.push_back(0.5f * (block[size_t(2 * i)] + block[size_t(2 * i + 1)]));
		/* The last of it is heard as far as it goes, where that is more than
		 * was heard already. */
		const bool last = !more && (count == 0 || int(mono.size()) > HEARD - EVERY);
		if (last) mono.resize(size_t(HEARD), 0.0f);
		if (int(mono.size()) < HEARD) continue;
		{
			std::unique_lock<std::mutex> hold(lock);
			wake.wait(hold, [&] { return looks.size() < WAITING; });
			found.emplace_back();
			looks.push_back({ count++, std::vector<float>(mono.begin(), mono.begin() + HEARD) });
		}
		wake.notify_all();
		mono.erase(mono.begin(), mono.begin() + EVERY);
		if (told && source->length() > 0) told(std::min(1.0, double(source->position()) / double(source->length())));
	}
	{
		const std::lock_guard<std::mutex> hold(lock);
		ended = true;
		if (given_up) looks.clear();
	}
	wake.notify_all();
	for (std::thread &one : threads) one.join();
	if (given_up) return {};

	/* The looks that go on from one another; a break or a voice over it may
	 * hide some between, and in a mix two tunes take turns. */
	constexpr double APART_S = 1, HIDDEN_S = 90;
	constexpr double EVERY_S = double(EVERY) / RATE, HEARD_S = double(HEARD) / RATE;
	struct run_t {
		part_t part;
		double last_s, last_at;
		bool sure;
		std::vector<size_t> looks;
	};
	std::vector<run_t> runs;
	for (size_t i = 0; i < found.size(); ++i) {
		for (const found_t &one : found[i]) {
			const double from = double(i) * EVERY_S + one.from_s, to = double(i) * EVERY_S + one.to_s;
			const double at = one.at_s - (HEARD_S - one.from_s) * one.tempo;
			auto run = std::find_if(runs.rbegin(), runs.rend(), [&](const run_t &had) {
				return had.part.path == one.path && from - had.part.to_s < HIDDEN_S && std::abs(at - had.last_at - (from - had.last_s) * one.tempo) < APART_S;
			});
			if (run == runs.rend()) {
				runs.push_back({ { one.path, from, to, at, one.tempo, 1, one.score }, from, at, one.sure, { i } });
				continue;
			}
			run->part.to_s = std::max(run->part.to_s, to);
			run->last_s = from;
			run->last_at = at;
			run->sure = run->sure || one.sure;
			run->part.score = std::max(run->part.score, one.score);
			++run->part.looks;
			run->looks.push_back(i);
		}
	}
	/* A library holds a tune in several copies and versions, which take
	 * turns: what lies mostly under one with more looks is that one, unless
	 * both were heard at once, which is one mixed over the other. */
	std::sort(runs.begin(), runs.end(), [](const run_t &a, const run_t &b) { return a.part.looks != b.part.looks ? a.part.looks > b.part.looks : a.part.score > b.part.score; });
	std::vector<part_t> parts;
	std::vector<const run_t *> kept;
	for (const run_t &run : runs) {
		if (run.part.looks < 2 && !run.sure) continue;
		double covered = 0, most = 0;
		size_t beside = 0, by = 0;
		for (size_t k = 0; k < kept.size(); ++k) {
			const run_t *had = kept[k];
			const double both = std::min(had->part.to_s, run.part.to_s) - std::max(had->part.from_s, run.part.from_s);
			if (both <= 0) continue;
			covered += both;
			if (both > most) {
				most = both;
				by = k;
			}
			beside += size_t(std::count_if(run.looks.begin(), run.looks.end(), [&](size_t i) { return std::find(had->looks.begin(), had->looks.end(), i) != had->looks.end(); }));
		}
		if (covered >= 0.5 * (run.part.to_s - run.part.from_s) && 2 * beside < run.looks.size()) {
			qCDebug(known_log, "%s from %.0f to %.0f s lies under what more was heard of: taken for a copy of it", qUtf8Printable(run.part.path), run.part.from_s, run.part.to_s);
			/* One recording, then, and it goes on for as long as either was
			 * heard; but not to before its own beginning. */
			part_t &had = parts[by];
			const double sooner = std::min(had.from_s - run.part.from_s, had.at_s / had.tempo);
			if (sooner > 0) {
				had.from_s -= sooner;
				had.at_s -= sooner * had.tempo;
			}
			had.to_s = std::max(had.to_s, run.part.to_s);
			continue;
		}
		parts.push_back(run.part);
		kept.push_back(&run);
	}
	std::sort(parts.begin(), parts.end(), [](const part_t &a, const part_t &b) { return a.from_s < b.from_s; });
	/* Looped, cut back in it, or gone on in another version of it; also
	 * while the next was already mixed in, but not after a piece of that. */
	constexpr double AT_ONCE_S = 5;
	std::vector<part_t> whole;
	for (const part_t &part : parts) {
		const auto same = std::find_if(whole.rbegin(), whole.rend(), [&](const part_t &had) {
			return part.from_s - had.to_s <= (&had == &whole.back() ? HIDDEN_S : AT_ONCE_S) && same_tune(had.path, part.path);
		});
		if (same == whole.rend()) {
			whole.push_back(part);
			continue;
		}
		part_t &had = *same;
		if (part.looks > had.looks) had.path = part.path;
		had.to_s = std::max(had.to_s, part.to_s);
		had.looks += part.looks;
		had.score = std::max(had.score, part.score);
	}
	parts = std::move(whole);
	qCInfo(known_log, "%s: %zu tunes known in %.0f minutes of it, in %.1f s", qUtf8Printable(path), parts.size(), double(source->position()) / RATE / 60, double(snurra_clock_us() - began) / 1e6);
	return parts;
}

namespace {
constexpr char WRITTEN_HERE[] = "REM COMMENT \"The tunes snurra knew in it, by ear\"";

bool written_here(const QString &cue) {
	QFile file(cue);
	return file.open(QIODevice::ReadOnly) && file.read(4096).contains(WRITTEN_HERE);
}
}

bool snurra_has_own_tracks(const QString &set) {
	return !snurra_read_chapters(set).empty() && !written_here(snurra_cue_of(set));
}

QString snurra_put_tracks(const QString &set, const std::vector<snurra_known_tunes::part_t> &parts) {
	if (parts.empty() || snurra_has_own_tracks(set)) return QString();
	/* Between two, what is not known: past so long it is a track. */
	constexpr double GAP_S = 60;
	struct track_t {
		double from_s;
		QString title, artist;
	};
	std::vector<track_t> tracks;
	double to = 0;
	const QString unknown = QStringLiteral("?");
	for (const snurra_known_tunes::part_t &part : parts) {
		if (part.from_s - to > GAP_S) tracks.push_back({ to, unknown, QString() });
		const snurra_tags tags = snurra_read_tags(part.path);
		track_t one{ part.from_s, tags.title, tags.title.isEmpty() ? QString() : tags.artist };
		if (one.title.isEmpty()) one.title = snurra_title_of(part.path);
		/* Two copies of one recording, taking turns. */
		if (tracks.empty() || tracks.back().title != one.title || tracks.back().artist != one.artist) tracks.push_back(one);
		to = std::max(to, part.to_s);
	}
	if (const snurra_tags tags = snurra_read_tags(set); double(tags.length_us) / 1e6 - to > GAP_S) tracks.push_back({ to, unknown, QString() });
	auto quoted = [](QString text) { return QLatin1Char('"') + text.replace(QLatin1Char('"'), QLatin1Char('\'')).simplified() + QLatin1Char('"'); };
	QString sheet = QLatin1String(WRITTEN_HERE) + QStringLiteral("\nFILE ") + quoted(QFileInfo(set).fileName()) + QStringLiteral(" WAVE\n");
	for (size_t i = 0; i < tracks.size(); ++i) {
		const int64_t frames = std::llround(tracks[i].from_s * 75);
		sheet += QStringLiteral("  TRACK %1 AUDIO\n    TITLE %2\n").arg(int(i) + 1, 2, 10, QLatin1Char('0')).arg(quoted(tracks[i].title));
		if (!tracks[i].artist.isEmpty()) sheet += QStringLiteral("    PERFORMER %1\n").arg(quoted(tracks[i].artist));
		sheet += QStringLiteral("    INDEX 01 %1:%2:%3\n").arg(frames / 75 / 60, 2, 10, QLatin1Char('0')).arg(frames / 75 % 60, 2, 10, QLatin1Char('0')).arg(frames % 75, 2, 10, QLatin1Char('0'));
	}
	const QByteArray bytes = sheet.toUtf8();
	const QString beside = snurra_cue_beside(set), kept = snurra_cue_kept(set);
	for (const QString &to_file : { snurra_beside_on() ? beside : QString(), kept }) {
		if (to_file.isEmpty() || (QFileInfo::exists(to_file) && !written_here(to_file))) continue;
		QDir().mkpath(QFileInfo(to_file).absolutePath());
		QSaveFile file(to_file);
		if (file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit()) {
			qCInfo(known_log, "the tunes in %s written in %s", qUtf8Printable(set), qUtf8Printable(to_file));
			return to_file;
		}
		qCInfo(known_log, "the tunes in %s cannot be written in %s: %s", qUtf8Printable(set), qUtf8Printable(to_file), qUtf8Printable(file.errorString()));
	}
	return QString();
}
