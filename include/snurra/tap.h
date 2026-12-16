#ifndef SNURRA_TAP_H
#define SNURRA_TAP_H

#include <atomic>
#include <cstdint>
#include <vector>

/*
 * What the engine sends out, for one that listens to it (rating.h): the
 * callback puts each block in, as mono, and never waits; one other thread
 * takes what has come since it last did. Some ten seconds are held at 48
 * kHz: one that takes slower loses the oldest. Off, nothing is put.
 */
class snurra_tap {
public:
	snurra_tap() : m_ring(new std::atomic<float>[FRAMES]) {
		for (size_t i = 0; i < FRAMES; ++i) m_ring[i].store(0, std::memory_order_relaxed);
	}
	~snurra_tap() { delete[] m_ring; }
	snurra_tap(const snurra_tap &) = delete;
	snurra_tap &operator=(const snurra_tap &) = delete;

	void set_on(bool on) { m_on.store(on, std::memory_order_relaxed); }

	/* The callback's. */
	void put(const float *stereo, int frames) {
		if (!m_on.load(std::memory_order_relaxed)) return;
		const uint64_t at = m_put.load(std::memory_order_relaxed);
		for (int i = 0; i < frames; ++i)
			m_ring[(at + uint64_t(i)) % FRAMES].store(0.5f * (stereo[2 * i] + stereo[2 * i + 1]), std::memory_order_relaxed);
		m_put.store(at + uint64_t(frames), std::memory_order_release);
	}

	/* The listener's: what has come, added to `into`. */
	void take(std::vector<float> &into) {
		const uint64_t to = m_put.load(std::memory_order_acquire);
		/* A quarter kept clear of the callback, which may be writing. */
		uint64_t at = m_taken.load(std::memory_order_relaxed);
		if (to - at > FRAMES * 3 / 4) at = to - FRAMES * 3 / 4;
		for (; at < to; ++at) into.push_back(m_ring[at % FRAMES].load(std::memory_order_relaxed));
		m_taken.store(to, std::memory_order_release);
	}
	/* What is there let go of, unheard: before listening anew. */
	void skip() { m_taken.store(m_put.load(std::memory_order_acquire), std::memory_order_release); }
	/* Frames put and not yet taken, for any thread. */
	uint64_t waiting() const { return m_put.load(std::memory_order_acquire) - m_taken.load(std::memory_order_acquire); }

private:
	static constexpr size_t FRAMES = size_t(1) << 19;
	std::atomic<float> *m_ring;
	std::atomic<uint64_t> m_put{ 0 };
	std::atomic<uint64_t> m_taken{ 0 };
	std::atomic<bool> m_on{ false };
};

#endif
