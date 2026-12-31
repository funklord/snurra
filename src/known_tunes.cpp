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

#include "snurra/beats.h"
#include "snurra/beside.h"
#include "snurra/clock.h"
#include "snurra/source.h"
#include "snurra/app_state.h"

Q_LOGGING_CATEGORY(known_log, "snurra.known", QtInfoMsg)

namespace {
constexpr int RATE = SNURRA_LANDMARK_RATE, HOP = SNURRA_LANDMARK_HOP, WINDOW = 1024, BINS = WINDOW / 2;
/* A peak is the loudest within this many hops and bins about it; below 107
 * Hz and over 5 kHz a small speaker and a phone's microphone say little. */
constexpr int ROUND_HOPS = 7, ROUND_BINS = 12, LOW = 10, HIGH = 470;
/* Peaks a second and how many after it each is kept with: of a tune, and
 * of what is heard. The disk is the first two's, 12 numbers a second. */
constexpr int KEPT_PEAKS = 4, KEPT_WITH = 3, HEARD_PEAKS = 24, HEARD_WITH = 20;
constexpr int NEAR = 3, FAR = 95, APART = 110;   /* hops, hops, bins */

/* When, in the index: half hops from EARLY on, so that what began before the
 * tune did is no number of the one before it. A longer sound goes on in
 * another segment. */
constexpr int AT_BITS = 15;
constexpr uint32_t EARLY = 1024, SEGMENT = (1u << AT_BITS) - 2 * EARLY;
constexpr char MARK[] = "snurra-landmarks-2";   /* 2: how long each tune is */
constexpr int TABLE = (1 << 16) + 1;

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
};

/* The peaks of `mono`, whose hop 0 is hop `from` of the whole: those of hops
 * [take, end), the loudest `most` of each second. */
void peaks_of(const std::vector<float> &mono, int from, int take, int end, int most, std::vector<peak_t> &peaks) {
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
			for (int by = 0; by <= ROUND_HOPS && highest; ++by) {
				for (const int at : { hop - by, hop + by }) {
					if (at < 0 || at >= hops) continue;
					const float *there = loud.data() + size_t(at) * BINS;
					for (int k = std::max(0, bin - ROUND_BINS); k <= std::min(BINS - 1, bin + ROUND_BINS); ++k)
						if (there[k] > value) {
							highest = false;
							break;
						}
					if (!highest) break;
				}
			}
			if (highest) second.push_back({ from + hop, bin, value - float(mean[size_t(bin)]) });
		}
	}
	keep();
}

std::vector<snurra_landmark> joined(const std::vector<peak_t> &peaks, int with) {
	std::vector<snurra_landmark> all;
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

std::vector<float> faster(const std::vector<float> &mono, double by) {
	std::vector<float> out(size_t(double(mono.size() - 1) / by));
	for (size_t i = 0; i < out.size(); ++i) {
		const double place = double(i) * by;
		const size_t at = std::min(size_t(place), mono.size() - 2);
		const float t = float(place - double(at));
		out[i] = mono[at] + t * (mono[at + 1] - mono[at]);
	}
	return out;
}

/* One tune learnt, as its own file has it. */
struct learnt_t {
	QString path, stamp;
	quint32 seconds = 0;
	std::vector<snurra_landmark> marks;
};

bool read_learnt(const QString &file, learnt_t &learnt, bool marks) {
	QFile from(file);
	if (!from.open(QIODevice::ReadOnly)) return false;
	QDataStream in(&from);
	in.setVersion(QDataStream::Qt_6_0);
	QByteArray mark, body;
	in >> mark >> learnt.path >> learnt.stamp >> learnt.seconds;
	if (in.status() != QDataStream::Ok || mark != MARK) return false;
	if (!marks) return true;
	in >> body;
	if (in.status() != QDataStream::Ok || body.size() % qsizetype(sizeof(snurra_landmark)) != 0) return false;
	learnt.marks.resize(size_t(body.size()) / sizeof(snurra_landmark));
	if (!body.isEmpty()) std::memcpy(learnt.marks.data(), body.constData(), size_t(body.size()));
	/* What the index has room for, whoever wrote the file. */
	for (const snurra_landmark &one : learnt.marks)
		if (one.what >> 24) return false;
	return true;
}
}

std::vector<snurra_landmark> snurra_landmarks_of(snurra_source &source, const std::function<bool()> &stop) {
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
		peaks_of(mono, from, taken, end, KEPT_PEAKS, peaks);
		if (!more) break;
		taken = end;
		const int drop = std::max(0, end - ROUND_HOPS - from);
		mono.erase(mono.begin(), mono.begin() + std::ptrdiff_t(drop) * HOP);
		from += drop;
	}
	return joined(peaks, KEPT_WITH);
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

std::vector<snurra_landmark> snurra_landmarks_heard(const std::vector<float> &mono) {
	std::vector<peak_t> peaks;
	peaks_of(mono, 0, 0, INT32_MAX, HEARD_PEAKS, peaks);
	return joined(peaks, HEARD_WITH);
}

/*
 * The one file, as it lies: a header, `table` -- where in the two lists
 * after it each upper 16 bits of a landmark begin -- the lower 8 bits of
 * each, in order, and where each was, a segment and a time; and the tunes.
 */
struct snurra_known_tunes::index_t {
	struct head_t {
		char mark[24];
		quint64 marks, tunes_at, tunes_size;
	};
	struct tune_t {
		QString path, stamp;
		quint32 first = 0, segments = 0, seconds = 0;
	};
	QFile file;
	const uchar *bytes = nullptr;
	const quint32 *table = nullptr, *where = nullptr;
	const quint8 *low = nullptr;
	quint64 marks = 0;
	std::vector<tune_t> tunes;
	QHash<QString, int> by_path;

	static quint64 where_at(quint64 marks) { return (sizeof(head_t) + TABLE * 4 + marks + 3) / 4 * 4; }

	bool open(const QString &name) {
		file.setFileName(name);
		if (!file.open(QIODevice::ReadOnly) || file.size() < qint64(sizeof(head_t))) return false;
		const quint64 size = quint64(file.size());
		bytes = file.map(0, file.size());
		if (!bytes) return false;
		head_t head;
		std::memcpy(&head, bytes, sizeof head);
		if (std::strncmp(head.mark, MARK, sizeof head.mark) != 0) return false;
		if (head.marks > size || head.tunes_at != where_at(head.marks) + head.marks * 4 || head.tunes_at > size || head.tunes_size != size - head.tunes_at) return false;
		marks = head.marks;
		table = reinterpret_cast<const quint32 *>(bytes + sizeof head);
		low = bytes + sizeof head + TABLE * 4;
		where = reinterpret_cast<const quint32 *>(bytes + where_at(marks));
		if (table[TABLE - 1] != marks) return false;
		for (int i = 1; i < TABLE; ++i)
			if (table[i] < table[i - 1]) return false;
		const QByteArray said = QByteArray::fromRawData(reinterpret_cast<const char *>(bytes + head.tunes_at), qsizetype(head.tunes_size));
		QDataStream in(said);
		in.setVersion(QDataStream::Qt_6_0);
		quint32 count = 0, segment = 0;
		in >> count;
		for (quint32 i = 0; i < count && in.status() == QDataStream::Ok; ++i) {
			tune_t one;
			in >> one.path >> one.stamp >> one.segments >> one.seconds;
			one.first = segment;
			segment += one.segments;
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
		qCWarning(known_log, "%s is not a whole index of landmarks: the tunes in it are to be learnt again", qUtf8Printable(name));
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
	const std::vector<snurra_landmark> marks = snurra_landmarks_of(*source, stop);
	if (stop && stop()) return false;
	QDir().mkpath(m_folder + QStringLiteral("/landmarks"));
	QSaveFile file(loose(path));
	if (file.open(QIODevice::WriteOnly)) {
		QDataStream out(&file);
		out.setVersion(QDataStream::Qt_6_0);
		out << QByteArray(MARK) << QFileInfo(path).absoluteFilePath() << stamp << quint32(std::max<int64_t>(source->position(), 0) / RATE)
		    << QByteArray::fromRawData(reinterpret_cast<const char *>(marks.data()), qsizetype(marks.size() * sizeof(snurra_landmark)));
	}
	if (!file.commit()) {
		qCWarning(known_log, "the landmarks of %s could not be kept in %s: %s", qUtf8Printable(path), qUtf8Printable(file.fileName()), qUtf8Printable(file.errorString()));
		return false;
	}
	qCDebug(known_log, "%s learnt by %zu landmarks", qUtf8Printable(path), marks.size());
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
		many += one.marks.size();
		files << file;
		newest.insert(one.path, int(news.size()));
		news.push_back(std::move(one));
		if (many > AT_ONCE) break;
	}
	if (news.empty()) return;
	/* The segments anew: the old tunes' still theirs, then the new ones'. */
	constexpr quint32 GONE = UINT32_MAX;
	std::vector<quint32> now_is;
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
			out << one.path << one.stamp << one.segments << one.seconds;
			++tunes;
		}
		std::vector<uint64_t> all;
		all.reserve(many);
		for (learnt_t &one : news) {
			const quint32 segments = one.marks.empty() ? 1 : one.marks.back().at / 2 / SEGMENT + 1;
			if (segment + segments >= 1u << (32 - AT_BITS)) {
				qCWarning(known_log, "the index holds %u tunes and no more", tunes);
				break;
			}
			for (const snurra_landmark &mark : one.marks) {
				const quint32 half = mark.at / 2, in = segment + half / SEGMENT;
				all.push_back(uint64_t(mark.what) << 32 | in << AT_BITS | (half % SEGMENT + EARLY));
			}
			out << one.path << one.stamp << segments << one.seconds;
			segment += segments;
			++tunes;
			one.marks = {};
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
		top.tunes_at = index_t::where_at(marks) + marks * 4;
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
		file.write(said);
		if (!file.commit()) {
			qCWarning(known_log, "the landmarks were not gathered in %s: %s", qUtf8Printable(file.fileName()), qUtf8Printable(file.errorString()));
			return;
		}
		qCInfo(known_log, "%zu tunes learnt put with the others, %u in all by %llu landmarks, in %lld ms", news.size(), tunes, (unsigned long long)marks,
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

snurra_known_tunes::found_t snurra_known_tunes::find(const std::vector<float> &mono, double tempo, const std::function<bool()> &stop) {
	const std::shared_ptr<const index_t> all = index();
	return find_in(*all, mono, tempo, {}, stop);
}

snurra_known_tunes::found_t snurra_known_tunes::find_in(const index_t &all, const std::vector<float> &mono, double tempo, const among_t &among, const std::function<bool()> &stop) const {
	if (all.marks == 0 || int(mono.size()) < 4 * RATE) return {};
	const int64_t began = snurra_clock_us();
	struct place_t {
		int score;
		quint32 key;
		double tempo;
		int tune;
	};
	std::vector<place_t> best;
	std::vector<quint64> votes;   /* a tune and distance, and which landmark heard */
	/* A chord held or a drum's one stroke is many landmarks at once, and
	 * another tune's may agree with all of them: moments are counted, of a
	 * third of a second, not landmarks. */
	constexpr int MOMENT = 16;
	std::vector<int> moments;
	std::vector<uint32_t> different;
	const std::vector<snurra_landmark> as_it_is = snurra_landmarks_heard(mono);
	/* Played `at` as fast as it is kept: on a turntable, pitch and all; or
	 * its pitch kept, as decks do, and then the landmarks are the ones it
	 * has with only their times others. */
	auto look = [&](double at, bool pitch_kept) {
		std::vector<snurra_landmark> heard = at == 1 || pitch_kept ? as_it_is : snurra_landmarks_heard(faster(mono, 1 / at));
		if (pitch_kept)
			for (snurra_landmark &mark : heard) {
				const uint32_t after = std::min(127u, uint32_t(std::lround((mark.what & 0x7f) * at)));
				mark = { (mark.what & ~0x7fu) | after, uint32_t(std::lround(mark.at * at)) };
			}
		votes.clear();
		/* What every tune has says nothing. */
		const quint64 common = 64 + all.marks / 50000;
		for (size_t which = 0; which < heard.size(); ++which) {
			const snurra_landmark &mark = heard[which];
			const quint32 upper = mark.what >> 8;
			const quint8 *from = all.low + all.table[upper], *to = all.low + all.table[upper + 1];
			const auto same = std::equal_range(from, to, quint8(mark.what & 0xff));
			if (quint64(same.second - same.first) > common) continue;
			for (const quint8 *one = same.first; one != same.second; ++one) votes.push_back(quint64(all.where[one - all.low] - mark.at / 2) << 32 | which);
		}
		std::sort(votes.begin(), votes.end());
		/* How many within a tenth of a second or so of one distance. */
		std::vector<place_t> here;
		constexpr quint32 WIDE = 3;
		moments.assign(size_t(heard.empty() ? 0 : heard.back().at / MOMENT + 1), 0);
		int score = 0;
		for (size_t i = 0, j = 0; i < votes.size(); ++i) {
			const quint32 key = quint32(votes[i] >> 32);
			while (j < votes.size() && quint32(votes[j] >> 32) - key < WIDE) score += moments[heard[quint32(votes[j++])].at / MOMENT]++ == 0;
			if (score >= 4) {
				const int tune = all.tune_of(key >> AT_BITS);
				if (tune >= 0 && !among.except.isEmpty() && (all.tunes[size_t(tune)].path == among.except || (among.longest_s > 0 && all.tunes[size_t(tune)].seconds > among.longest_s))) {
					score -= --moments[heard[quint32(votes[i])].at / MOMENT] == 0;
					continue;
				}
				if (here.empty() || here.back().tune != tune) here.push_back({ score, key, at, tune });
				else if (score > here.back().score) here.back() = { score, key, at, tune };
			}
			score -= --moments[heard[quint32(votes[i])].at / MOMENT] == 0;
		}
		/* A loop's one stroke comes round with every beat, at as many
		 * moments as there are beats, and is still one landmark: so no more
		 * than there are different pairs of pitches, and those four bins
		 * wide, as one that wavers is a few. */
		std::sort(here.begin(), here.end(), [](const place_t &a, const place_t &b) { return a.score > b.score; });
		if (here.size() > 16) here.resize(16);
		for (place_t &one : here) {
			different.clear();
			for (auto vote = std::lower_bound(votes.begin(), votes.end(), quint64(one.key) << 32); vote != votes.end() && quint32(*vote >> 32) - one.key < WIDE; ++vote) {
				const uint32_t what = heard[quint32(*vote)].what, first = what >> 15, second = first + (what >> 7 & 0xff) - 128;
				different.push_back((first / 4) << 16 | second / 4);
			}
			std::sort(different.begin(), different.end());
			one.score = std::min(one.score, int(std::unique(different.begin(), different.end()) - different.begin()));
			best.push_back(one);
		}
	};
	/* The best first, and one of each tune. */
	auto settle = [&] {
		std::sort(best.begin(), best.end(), [](const place_t &a, const place_t &b) { return a.score > b.score; });
		std::vector<place_t> each;
		for (const place_t &one : best) {
			if (each.size() >= 8) break;
			if (std::none_of(each.begin(), each.end(), [&](const place_t &had) { return had.tune == one.tune; })) each.push_back(one);
		}
		best = each;
	};
	/* The library may hold one recording a few times over, all as good: chance
	 * is what the fifth has. */
	auto said = [&] {
		found_t found;
		settle();
		if (best.empty() || best[0].tune < 0) return found;
		const int others = best.size() > 4 ? std::max(4, best[4].score) : 4;
		found.score = best[0].score;
		found.others = others;
		found.sure = found.score >= 12 && found.score >= 2 * others;
		if (found.score < 8 || double(found.score) < 1.4 * others) return found;
		const index_t::tune_t &tune = all.tunes[size_t(best[0].tune)];
		found.path = tune.path;
		found.tempo = best[0].tempo;
		const double half = double(best[0].key & ((1u << AT_BITS) - 1)) - EARLY + double((best[0].key >> AT_BITS) - tune.first) * SEGMENT;
		found.at_s = half * 2 * HOP / RATE + double(mono.size()) / RATE * found.tempo;
		return found;
	};
	look(1, false);
	if (tempo != 1) {
		look(tempo, false);
		look(tempo, true);
	}
	found_t found = said();
	/* Sure at 2 % of a tune played 4 % faster (12 moments, 24 to come), and
	 * so its place in it wrong: on while the next step finds more. */
	int score = 0;
	for (int by = 1; by <= 6 && (!found.sure || (by > 1 && found.score > score)); ++by) {
		score = found.score;
		for (const double at : { 1 + 0.01 * by, 1 - 0.01 * by }) {
			if (stop && stop()) return {};
			if (std::abs(at - tempo) < 0.001) continue;
			look(at, false);
			look(at, true);
		}
		found = said();
	}
	qCDebug(known_log, "%.0f s heard: %s, %d moments against %d, at %.2f of its tempo; in %lld ms", double(mono.size()) / RATE,
	        found.path.isEmpty() ? "none of the tunes known" : qUtf8Printable(found.path), found.score, found.others, found.tempo, (long long)(snurra_clock_us() - began) / 1000);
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
	std::vector<found_t> found;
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
				const found_t here = find_in(*all, one.mono, 1, among, [&] { return given_up.load(); });
				const std::lock_guard<std::mutex> hold(lock);
				found[size_t(one.at)] = here;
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
	constexpr double HEARD_S = double(HEARD) / RATE, EVERY_S = double(EVERY) / RATE;
	struct run_t {
		part_t part;
		double last_s, last_at;
		bool sure;
	};
	std::vector<run_t> runs;
	for (size_t i = 0; i < found.size(); ++i) {
		const found_t &one = found[i];
		if (one.path.isEmpty()) continue;
		const double end = double(i) * EVERY_S + HEARD_S;
		auto run = std::find_if(runs.rbegin(), runs.rend(), [&](const run_t &had) {
			return had.part.path == one.path && end - had.last_s < HIDDEN_S && std::abs(one.at_s - had.last_at - (end - had.last_s) * one.tempo) < APART_S;
		});
		if (run == runs.rend()) {
			runs.push_back({ { one.path, end - HEARD_S, end, one.at_s - HEARD_S * one.tempo, one.tempo, 1, one.score }, end, one.at_s, one.sure });
			continue;
		}
		run->part.to_s = run->last_s = end;
		run->last_at = one.at_s;
		run->sure = run->sure || one.sure;
		run->part.score = std::max(run->part.score, one.score);
		++run->part.looks;
	}
	/* A library holds a tune in several copies and versions, which take
	 * turns: what lies mostly under one with more looks is that one. */
	std::sort(runs.begin(), runs.end(), [](const run_t &a, const run_t &b) { return a.part.looks != b.part.looks ? a.part.looks > b.part.looks : a.part.score > b.part.score; });
	std::vector<part_t> parts;
	for (const run_t &run : runs) {
		if (run.part.looks < 2 && !run.sure) continue;
		double covered = 0;
		for (const part_t &had : parts) covered += std::max(0.0, std::min(had.to_s, run.part.to_s) - std::max(had.from_s, run.part.from_s));
		if (covered < 0.5 * (run.part.to_s - run.part.from_s)) parts.push_back(run.part);
	}
	std::sort(parts.begin(), parts.end(), [](const part_t &a, const part_t &b) { return a.from_s < b.from_s; });
	/* Looped, cut back in it, or gone on in another version of it. */
	std::vector<part_t> whole;
	for (const part_t &part : parts) {
		if (whole.empty() || part.from_s - whole.back().to_s > HIDDEN_S || !same_tune(whole.back().path, part.path)) {
			whole.push_back(part);
			continue;
		}
		part_t &had = whole.back();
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
