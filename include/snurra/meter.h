#ifndef SNURRA_METER_H
#define SNURRA_METER_H

#include <array>
#include <atomic>
#include <cstdint>

/*
 * How loud something going out is, as it goes (the holder, 2026-12-18:
 * "we want RMS/LUFS measurement on the outputs of total and each
 * channel"): its RMS over 300 ms, and its loudness as EBU R128 has it --
 * K-weighted (ITU-R BS.1770-4), momentary over 400 ms, short-term over
 * 3 s, and integrated since it was last reset, gated at -70 LUFS and 10 LU
 * under its own mean. Measured on the callback, which neither locks nor
 * allocates here; read from any thread.
 */
struct snurra_loudness {
	float rms_db = -200;        /* dBFS, both channels' mean square */
	float momentary = -200;     /* LUFS; -200 for silence */
	float short_term = -200;
	float integrated = -200;    /* -200 until a block is over the gate */
};

/* The K-weighting's two biquads at `rate`, b0 b1 b2 a1 a2 each: a high
 * shelf of about +4 dB from 1.5 kHz, then a high-pass at 38 Hz. */
void snurra_k_weighting(int rate, double shelf[5], double high_pass[5]);

class snurra_loudness_meter {
public:
	/* The callback's: `frames` stereo frames at `rate`. */
	void measure(const float *stereo, int frames, int rate);
	/* Any thread. */
	snurra_loudness read() const;
	/* Its integrated loudness from now; any thread, done on the next
	 * measure. */
	void reset() { m_reset.store(true, std::memory_order_relaxed); }

private:
	void tenth();
	int m_rate = 0;
	double m_shelf[5] = {}, m_high_pass[5] = {};
	double m_z[2][4] = {};      /* each channel's two biquads' state */
	int m_step = 0, m_in_step = 0;
	double m_sum = 0, m_plain = 0;
	std::array<double, 30> m_tenths{};       /* K-weighted mean squares, the last 3 s */
	std::array<double, 3> m_plain_tenths{};  /* unweighted, the last 300 ms */
	uint32_t m_count = 0;
	/* Every 400 ms block's loudness since the reset, in tenths of an LU
	 * from -70 to +5 LUFS: the integrated loudness without keeping them. */
	std::array<uint32_t, 751> m_blocks{};
	std::array<double, 751> m_block_energy{};
	std::atomic<bool> m_reset{ false };
	std::atomic<float> m_rms{ -200 }, m_momentary{ -200 }, m_short{ -200 }, m_integrated{ -200 };
};

#endif
