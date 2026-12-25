#ifndef SNURRA_OWN_SOUND_H
#define SNURRA_OWN_SOUND_H

#include <atomic>
#include <cstdint>
#include <vector>

/*
 * What the engine sent out, kept for two seconds and a half, with when: so
 * that an input which hears all this computer plays can take snurra's own
 * part out again (live_input.h), and a listener's headphones can hear the
 * room (dj.cpp). The callback writes, any thread reads.
 */
class snurra_own_sound {
public:
	static constexpr int64_t FRAMES = int64_t(1) << 17;
	snurra_own_sound() : m_ring(size_t(2 * FRAMES)) {}

	/* One more that reads it, or one fewer: kept while any does. */
	void set_on(bool on) {
		if (on) m_users.fetch_add(1, std::memory_order_relaxed);
		else if (m_users.fetch_sub(1, std::memory_order_relaxed) <= 0) m_users.fetch_add(1, std::memory_order_relaxed);
	}

	/* The callback's. */
	void put(const float *stereo, int frames, int rate, int64_t present_us) {
		if (m_users.load(std::memory_order_relaxed) <= 0) return;
		const int64_t at = m_put.load(std::memory_order_relaxed);
		for (int64_t i = 0; i < 2 * int64_t(frames); ++i) m_ring[size_t((2 * at + i) & (2 * FRAMES - 1))].store(stereo[i], std::memory_order_relaxed);
		m_version.fetch_add(1, std::memory_order_relaxed);
		std::atomic_thread_fence(std::memory_order_release);
		m_frame.store(at, std::memory_order_relaxed);
		m_us.store(present_us, std::memory_order_relaxed);
		m_rate.store(rate, std::memory_order_relaxed);
		m_version.fetch_add(1, std::memory_order_release);
		m_put.store(at + frames, std::memory_order_release);
	}

	int64_t newest() const { return m_put.load(std::memory_order_acquire); }
	int rate() const { return m_rate.load(std::memory_order_relaxed); }
	float sample(int64_t frame, int channel) const { return m_ring[size_t((2 * frame + channel) & (2 * FRAMES - 1))].load(std::memory_order_relaxed); }
	/* The frame heard at `us`, as the output tells it. */
	bool frame_at(int64_t us, double &frame) const {
		for (int tries = 0; tries < 8; ++tries) {
			const uint32_t before = m_version.load(std::memory_order_acquire);
			if (before == 0) return false;
			const int64_t at = m_frame.load(std::memory_order_relaxed), then = m_us.load(std::memory_order_relaxed);
			const int rate = m_rate.load(std::memory_order_relaxed);
			std::atomic_thread_fence(std::memory_order_acquire);
			if ((before & 1) || m_version.load(std::memory_order_relaxed) != before) continue;
			frame = double(at) + double(us - then) * rate / 1e6;
			return true;
		}
		return false;
	}

private:
	std::vector<std::atomic<float>> m_ring;
	std::atomic<int64_t> m_put{ 0 }, m_frame{ 0 }, m_us{ 0 };
	std::atomic<uint32_t> m_version{ 0 };
	std::atomic<int> m_rate{ 0 };
	std::atomic<int> m_users{ 0 };
};

#endif
