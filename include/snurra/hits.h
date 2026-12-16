#ifndef SNURRA_HITS_H
#define SNURRA_HITS_H

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>

/*
 * The kicks heard in a sound as it goes out, for the beat lights
 * (deck_waves.h; the holder 2026-12-16: "so we can tell if something is
 * acting up or not following the right tempo"). From the sound and not
 * from any grid, or a wrong grid would look right. A hit is the bass --
 * under some 150 Hz -- rising well over what it has been the last tenth of
 * a second; not before a tenth since the last. The callback hears, any
 * other thread reads: the last few, by when each is heard on the shared
 * clock.
 */
class snurra_hits {
public:
	/* The callback's: `frames` of stereo, the first heard at `present_us`. */
	void hear(const float *stereo, int frames, int rate, int64_t present_us) {
		if (rate <= 0) return;
		const float low = 1 - std::exp(-6.2832f * 150 / float(rate));
		const float fast = 1 - std::exp(-1.0f / (0.004f * float(rate))), slow = 1 - std::exp(-1.0f / (0.1f * float(rate)));
		const float fall = std::exp(-1.0f / (4.0f * float(rate)));
		for (int i = 0; i < frames; ++i) {
			const float mono = 0.5f * (stereo[2 * i] + stereo[2 * i + 1]);
			m_low += (mono - m_low) * low;
			m_lower += (m_low - m_lower) * low;
			const float power = m_lower * m_lower;
			m_fast += (power - m_fast) * fast;
			const float over = m_fast - 2.5f * m_slow;
			m_slow += (power - m_slow) * slow;
			m_most = std::max(m_most * fall, m_fast);
			++m_since;
			if (over > 0 && m_fast > 0.08f * m_most && m_fast > 1e-7f && m_since > rate / 10) {
				m_since = 0;
				const uint32_t at = m_count.load(std::memory_order_relaxed);
				m_at[at % KEPT].store(present_us + int64_t(i) * 1000000 / rate, std::memory_order_relaxed);
				m_count.store(at + 1, std::memory_order_release);
			}
		}
	}

	/* When the last hit heard by `now_us` was heard: one that has gone out
	 * and is not yet at the loudspeaker is still to come. INT64_MIN none. */
	int64_t last(int64_t now_us) const {
		const uint32_t count = m_count.load(std::memory_order_acquire);
		for (uint32_t back = 1; back <= KEPT - 1 && back <= count; ++back) {
			const int64_t at = m_at[(count - back) % KEPT].load(std::memory_order_relaxed);
			if (at <= now_us) return at;
		}
		return INT64_MIN;
	}

private:
	static constexpr uint32_t KEPT = 16;
	float m_low = 0, m_lower = 0, m_fast = 0, m_slow = 0, m_most = 0;
	int m_since = 1 << 20;
	std::array<std::atomic<int64_t>, KEPT> m_at{};
	std::atomic<uint32_t> m_count{ 0 };
};

#endif
