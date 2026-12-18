/*
 * How loud something going out is, as it goes (meter.h).
 */
#include "snurra/meter.h"

#include <algorithm>
#include <cmath>

void snurra_k_weighting(int rate, double shelf[5], double high_pass[5]) {
	{
		const double f0 = 1681.974450955533, gain_db = 3.999843853973347, q = 0.7071752369554196;
		const double k = std::tan(M_PI * f0 / rate);
		const double vh = std::pow(10.0, gain_db / 20);
		const double vb = std::pow(vh, 0.4996667741545416);
		const double a0 = 1 + k / q + k * k;
		shelf[0] = (vh + vb * k / q + k * k) / a0;
		shelf[1] = 2 * (k * k - vh) / a0;
		shelf[2] = (vh - vb * k / q + k * k) / a0;
		shelf[3] = 2 * (k * k - 1) / a0;
		shelf[4] = (1 - k / q + k * k) / a0;
	}
	{
		const double f0 = 38.13547087602444, q = 0.5003270373238773;
		const double k = std::tan(M_PI * f0 / rate);
		const double a0 = 1 + k / q + k * k;
		high_pass[0] = 1;
		high_pass[1] = -2;
		high_pass[2] = 1;
		high_pass[3] = 2 * (k * k - 1) / a0;
		high_pass[4] = (1 - k / q + k * k) / a0;
	}
}

namespace {
double lufs(double energy) {
	return energy > 1e-20 ? -0.691 + 10 * std::log10(energy) : -200;
}

/* One biquad, transposed direct form II, its state z[0] and z[1]. */
double run(const double c[5], double *z, double x) {
	const double y = c[0] * x + z[0];
	z[0] = c[1] * x - c[3] * y + z[1];
	z[1] = c[2] * x - c[4] * y;
	return y;
}
} // namespace

void snurra_loudness_meter::measure(const float *stereo, int frames, int rate) {
	if (rate <= 0) return;
	if (rate != m_rate) {
		m_rate = rate;
		snurra_k_weighting(rate, m_shelf, m_high_pass);
		/* A new rate: what was measured at the old one is gone. */
		for (auto &one : m_z) std::fill(std::begin(one), std::end(one), 0.0);
		m_step = std::max(1, rate / 10);
		m_in_step = 0;
		m_sum = m_plain = 0;
		m_tenths.fill(0);
		m_plain_tenths.fill(0);
		m_count = 0;
		m_reset.store(true, std::memory_order_relaxed);
	}
	if (m_reset.exchange(false, std::memory_order_relaxed)) {
		m_blocks.fill(0);
		m_block_energy.fill(0);
		m_integrated.store(-200, std::memory_order_relaxed);
	}
	for (int i = 0; i < frames; ++i) {
		double square = 0, plain = 0;
		for (int side = 0; side < 2; ++side) {
			const double x = double(stereo[2 * i + side]);
			const double y = run(m_high_pass, m_z[side] + 2, run(m_shelf, m_z[side], x));
			square += y * y;
			plain += x * x;
		}
		m_sum += square;
		m_plain += plain / 2;
		if (++m_in_step >= m_step) tenth();
	}
}

/* A tenth of a second ends: the windows moved on, what is read set. */
void snurra_loudness_meter::tenth() {
	const double energy = m_sum / m_step, plain = m_plain / m_step;
	m_sum = m_plain = 0;
	m_in_step = 0;
	m_tenths[m_count % m_tenths.size()] = energy;
	m_plain_tenths[m_count % m_plain_tenths.size()] = plain;
	++m_count;
	auto mean = [this](size_t tenths) {
		const size_t have = std::min<size_t>(tenths, m_count);
		double sum = 0;
		for (size_t k = 0; k < have; ++k) sum += m_tenths[(m_count - 1 - k) % m_tenths.size()];
		return have ? sum / double(tenths) : 0.0;
	};
	double plain_sum = 0;
	for (double one : m_plain_tenths) plain_sum += one;
	const double rms = plain_sum / double(m_plain_tenths.size());
	m_rms.store(rms > 1e-20 ? float(10 * std::log10(rms)) : -200.0f, std::memory_order_relaxed);
	const double block = mean(4);
	m_momentary.store(float(lufs(block)), std::memory_order_relaxed);
	m_short.store(float(lufs(mean(30))), std::memory_order_relaxed);
	/* The block into the histogram, then the gates (EBU R128): over -70
	 * LUFS, then within 10 LU of their mean. */
	if (m_count < 4) return;
	const double loud = lufs(block);
	if (loud < -70) return;
	const size_t bin = size_t(std::clamp(std::lround((loud + 70) * 10), 0L, long(m_blocks.size()) - 1));
	++m_blocks[bin];
	m_block_energy[bin] += block;
	double total = 0;
	uint64_t count = 0;
	for (size_t i = 0; i < m_blocks.size(); ++i) {
		total += m_block_energy[i];
		count += m_blocks[i];
	}
	if (count == 0) return;
	const double gate = lufs(total / double(count)) - 10;
	total = 0;
	count = 0;
	for (size_t i = 0; i < m_blocks.size(); ++i)
		if (double(i) / 10 - 70 >= gate) {
			total += m_block_energy[i];
			count += m_blocks[i];
		}
	if (count) m_integrated.store(float(lufs(total / double(count))), std::memory_order_relaxed);
}

snurra_loudness snurra_loudness_meter::read() const {
	snurra_loudness now;
	now.rms_db = m_rms.load(std::memory_order_relaxed);
	now.momentary = m_momentary.load(std::memory_order_relaxed);
	now.short_term = m_short.load(std::memory_order_relaxed);
	now.integrated = m_integrated.load(std::memory_order_relaxed);
	return now;
}
