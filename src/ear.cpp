#include "snurra/ear.h"

#include <QHash>
#include <QMutex>

#include <algorithm>
#include <cmath>
#include <complex>
#include <iterator>
#include <mutex>

#include "snurra/beats.h"
#include "snurra/source.h"

namespace {

constexpr int RATE = SNURRA_EAR_RATE, HOP = SNURRA_EAR_HOP, WINDOW = 1024, BANDS = SNURRA_EAR_RISES;
constexpr double BAND_FROM[BANDS + 1] = { 20, 110, 250, 600, 1500, 3500, 7000, 11025 };
constexpr int NOTE_HOP = SNURRA_EAR_NOTE_HOP, NOTE_WINDOW = 4096;
constexpr double NOTE_BAND_FROM[SNURRA_EAR_BANDS + 1] = { 30, 60, 120, 200, 300, 450, 700, 1100, 1700, 2600, 4000, 6000, 9000, 11000 };

/* A spectrum of a size made ready once: its turns and its order are the
 * same for each of the tens of thousands of looks a track is. */
class looks_t {
public:
	explicit looks_t(size_t size) : m_turns(size / 2), m_order(size), m_both(size) {
		for (size_t k = 0; k < m_turns.size(); ++k) m_turns[k] = std::polar(1.0f, float(-2 * M_PI * double(k) / double(size)));
		for (size_t i = 1, j = 0; i < size; ++i) {
			size_t bit = size >> 1;
			for (; j & bit; bit >>= 1) j ^= bit;
			j ^= bit;
			m_order[i] = uint32_t(j);
		}
	}
	/* Two looks at once, one in each half of a complex number, and the
	 * energy in each bin of either. */
	void energies(const float *first, const float *second, const std::vector<float> &window, std::vector<float> &one, std::vector<float> &other) {
		const size_t n = m_both.size();
		for (size_t i = 0; i < n; ++i) m_both[m_order[i]] = { first[i] * window[i], second[i] * window[i] };
		for (size_t half = 1, step = n / 2; half < n; half <<= 1, step >>= 1)
			for (size_t i = 0; i < n; i += 2 * half)
				for (size_t k = 0; k < half; ++k) {
					std::complex<float> &a = m_both[i + k], &b = m_both[i + k + half];
					const std::complex<float> turn = m_turns[k * step];
					const float real = b.real() * turn.real() - b.imag() * turn.imag(), imag = b.real() * turn.imag() + b.imag() * turn.real();
					b = { a.real() - real, a.imag() - imag };
					a = { a.real() + real, a.imag() + imag };
				}
		for (size_t k = 0; k <= n / 2; ++k) {
			const std::complex<float> a = m_both[k], b = m_both[(n - k) % n];
			const float plus = a.real() + b.real(), minus = a.imag() - b.imag(), up = a.imag() + b.imag(), down = b.real() - a.real();
			one[k] = (plus * plus + minus * minus) / 4;
			other[k] = (up * up + down * down) / 4;
		}
	}

private:
	std::vector<std::complex<float>> m_turns;
	std::vector<uint32_t> m_order;
	std::vector<std::complex<float>> m_both;
};

/* The sound once through; false where it was stopped. */
}

bool snurra_hear(snurra_source &source, snurra_heard &heard, const std::function<bool()> &stop) {
	std::vector<float> window(WINDOW), note_window(NOTE_WINDOW);
	for (int i = 0; i < WINDOW; ++i) window[size_t(i)] = float(0.5 - 0.5 * std::cos(2 * M_PI * i / (WINDOW - 1)));
	for (int i = 0; i < NOTE_WINDOW; ++i) note_window[size_t(i)] = float(0.5 - 0.5 * std::cos(2 * M_PI * i / (NOTE_WINDOW - 1)));
	std::array<int, BANDS + 1> from{};
	for (int b = 0; b <= BANDS; ++b) from[size_t(b)] = std::clamp(int(std::ceil(BAND_FROM[b] * WINDOW / RATE)), 1, WINDOW / 2 + 1);
	/* A bin's share in each note: near the note's own pitch, all; a
	 * quarter tone off, little. */
	struct share_t {
		int bin, note;
		float share;
	};
	std::vector<share_t> shares;
	for (int k = 1; k < NOTE_WINDOW / 2; ++k) {
		const double hz = double(k) * RATE / NOTE_WINDOW;
		if (hz <= 65 || hz >= 2100) continue;
		const double midi = 69 + 12 * std::log2(hz / 440);
		const int nearest = int(std::lround(midi));
		for (int note = nearest - 1; note <= nearest + 1; ++note) {
			const double off = (midi - note) / 0.3;
			shares.push_back({ k, ((note % 12) + 12) % 12, float(std::exp(-0.5 * off * off)) });
		}
	}
	std::array<int, SNURRA_EAR_BANDS + 1> band_from{};
	for (int b = 0; b <= SNURRA_EAR_BANDS; ++b) band_from[size_t(b)] = std::clamp(int(std::ceil(NOTE_BAND_FROM[b] * NOTE_WINDOW / RATE)), 1, NOTE_WINDOW / 2 + 1);
	/* Centred looks: half a window of silence before the start. */
	std::vector<float> mono(NOTE_WINDOW / 2, 0.0f);
	int64_t base = -NOTE_WINDOW / 2;   /* the frame mono[0] is */
	int64_t next = -WINDOW / 2, next_note = -NOTE_WINDOW / 2;
	std::vector<float> block(2 * 8192);
	looks_t rises(WINDOW), sounds(NOTE_WINDOW);
	std::vector<float> one(NOTE_WINDOW / 2 + 1), other(NOTE_WINDOW / 2 + 1);
	const std::vector<float> silence(NOTE_WINDOW, 0.0f);
	source.seek(0);
	bool more = true;
	while (more) {
		if (stop && stop()) return false;
		const int n = source.read(block.data(), 8192);
		if (n > 0) {
			for (int i = 0; i < n; ++i) mono.push_back(0.5f * (block[size_t(2 * i)] + block[size_t(2 * i + 1)]));
		} else {
			more = false;
			mono.insert(mono.end(), NOTE_WINDOW, 0.0f);
		}
		const int64_t have = base + int64_t(mono.size());
		/* A look without a second waits for the next block, or at the end
		 * goes with silence. */
		auto each_two = [&](int64_t &at, int size, int hop, looks_t &looks, const std::vector<float> &shape, auto &&take) {
			while (at + size + (more ? hop : 0) <= have) {
				const bool pair = at + hop + size <= have;
				looks.energies(mono.data() + (at - base), pair ? mono.data() + (at + hop - base) : silence.data(), shape, one, other);
				take(one);
				if (pair) take(other);
				at += pair ? 2 * hop : hop;
			}
		};
		each_two(next, WINDOW, HOP, rises, window, [&](const std::vector<float> &energy) {
			for (int b = 0; b < BANDS; ++b) {
				float sum = 0;
				for (int k = from[size_t(b)]; k < from[size_t(b) + 1]; ++k) sum += energy[size_t(k)];
				heard.energy[size_t(b)].push_back(sum);
			}
		});
		each_two(next_note, NOTE_WINDOW, NOTE_HOP, sounds, note_window, [&](const std::vector<float> &energy) {
			std::array<float, 12> notes{};
			/* The root of a bin's strength, so a loud note does not drown the rest. */
			for (const share_t &share : shares) notes[size_t(share.note)] += share.share * std::sqrt(std::sqrt(energy[size_t(share.bin)]));
			std::array<float, SNURRA_EAR_BANDS> bands{};
			for (int b = 0; b < SNURRA_EAR_BANDS; ++b)
				for (int k = band_from[size_t(b)]; k < band_from[size_t(b) + 1]; ++k) bands[size_t(b)] += energy[size_t(k)];
			heard.notes.push_back(notes);
			heard.bands.push_back(bands);
		});
		const int64_t done = std::min(next, next_note) - base;
		if (done > 1 << 16) {
			mono.erase(mono.begin(), mono.begin() + std::ptrdiff_t(done));
			base += done;
		}
	}
	return true;
}

std::shared_ptr<const snurra_heard> snurra_heard_of(const QString &path, int audio_track, const std::function<bool()> &stop) {
	/* One hearing of each file at a time, others side by side: the second
	 * to ask for a file finds the first's. */
	struct one_t {
		QMutex lock;
		std::weak_ptr<const snurra_heard> heard;
	};
	static QMutex all_lock;
	static QHash<QString, std::shared_ptr<one_t>> all;
	const QString key = snurra_kept_key(path, audio_track) + QLatin1Char(' ') + snurra_kept_stamp(path);
	std::shared_ptr<one_t> one;
	{
		const QMutexLocker hold(&all_lock);
		for (auto it = all.begin(); it != all.end();) it = it.value().use_count() == 1 && it.value()->heard.expired() ? all.erase(it) : std::next(it);
		std::shared_ptr<one_t> &slot = all[key];
		if (!slot) slot = std::make_shared<one_t>();
		one = slot;
	}
	while (!one->lock.tryLock(50))
		if (stop && stop()) return nullptr;
	const std::unique_lock<QMutex> hold(one->lock, std::adopt_lock);
	if (std::shared_ptr<const snurra_heard> known = one->heard.lock()) return known;
	const std::unique_ptr<snurra_source> source = snurra_open_source(path, RATE, 0, stop);
	if (!source || source->stand_in()) return nullptr;
	if (audio_track >= 0) source->choose_audio_track(audio_track);
	auto heard = std::make_shared<snurra_heard>();
	if (!snurra_hear(*source, *heard, stop)) return nullptr;
	one->heard = heard;
	return heard;
}
