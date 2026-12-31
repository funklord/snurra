#ifndef SNURRA_KEY_NET_H
#define SNURRA_KEY_NET_H

#include <array>
#include <complex>
#include <cstdint>
#include <vector>

/*
 * The key by a small network that hears the spectrum over time (project.md
 * #key-net): a third of a semitone from E1 up six octaves, three frames a
 * second. What it hears is the same at every pitch -- its weights are slid
 * along the notes, first in place and then round the octave -- so a tune
 * taught in one key is known in all twelve. It weighs the stretches of a
 * tune by how much they tell of its key, and says how likely each of the 24
 * is.
 */
class snurra_key_ear {
public:
	static constexpr int BINS = 216;   /* six octaves of thirds of a semitone */

	/* `rate`: of the frames add() is given, near 12 kHz. */
	explicit snurra_key_ear(double rate);
	void add(float frame);
	/* All given: the last window, with silence after it. */
	void finish();
	/* Another stretch of the same tune, heard after this one. */
	void join(const snurra_key_ear &after);
	/* Each key's likelihood, C major to B minor (beats.h's numbers), in
	 * all 1. False where nothing was heard. */
	bool likely(std::array<float, 24> &keys) const;

private:
	struct band_t {
		int from;                     /* its first bin */
		std::vector<float> weights;   /* in all 1 */
	};
	void hear();
	void keep(const std::vector<float> &magnitude);
	std::vector<band_t> m_bands;
	std::vector<float> m_window, m_ring, m_first;
	std::vector<std::complex<float>> m_spectrum;
	std::vector<uint8_t> m_heard;   /* BINS a frame, in steps of 1/2.2 dB */
	float m_scale = 1;
	int64_t m_given = 0;
	int m_at = 0, m_since = 0;
	bool m_holding = false;
};

#endif
