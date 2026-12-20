#include "snurra/tone.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "snurra/deck.h"
#include "snurra/source.h"

snurra_tone snurra_tone_of(snurra_source &source, int rate, const std::function<bool()> &stop) {
	constexpr int PLACES = 16, BLOCK = 4096;
	constexpr double QUIET = 0.03;   /* 15 dB under the loudest place */
	const int64_t length = source.length();
	struct place_t {
		double power[3] = {};
		double all() const { return power[0] + power[1] + power[2]; }
	};
	std::vector<place_t> places;
	std::vector<float> block(2 * BLOCK);
	if (length <= 0 || rate <= 0) return {};
	/* Each band by an isolator with the others killed. */
	snurra_isolator band[3];
	float gain[3][SNURRA_EQ_BANDS] = {};
	for (int i = 0; i < 3; ++i) {
		band[i].make(rate);
		gain[i][i] = 1;
	}
	for (int at = 0; at < PLACES; ++at) {
		source.seek(length * (2 * at + 1) / (2 * PLACES + 1));
		for (snurra_isolator &one : band) one.rest();
		place_t place;
		int heard = 0;
		while (heard < rate) {
			if (stop && stop()) return {};
			const int n = source.read(block.data(), std::min(BLOCK, rate - heard));
			if (n <= 0) break;
			for (int i = 0; i < n; ++i) {
				const float mono = 0.5f * (block[size_t(2 * i)] + block[size_t(2 * i) + 1]);
				for (int b = 0; b < 3; ++b) {
					const double one = band[b].run(mono, 0, gain[b]);
					place.power[b] += one * one;
				}
			}
			heard += n;
		}
		if (heard > 0) places.push_back(place);
	}
	double loudest = 0;
	for (const place_t &one : places) loudest = std::max(loudest, one.all());
	if (loudest / rate < 1e-7) return {};   /* -70 dB: nothing to match */
	double sum[3] = {};
	for (const place_t &one : places)
		if (one.all() >= QUIET * loudest)
			for (int b = 0; b < 3; ++b) sum[b] += one.power[b];
	snurra_tone tone;
	double mean = 0;
	for (int b = 0; b < 3; ++b) {
		/* A band with nothing in it is not a band 100 dB down to be raised. */
		tone.db[b] = 10 * std::log10(std::max(sum[b], 1e-5 * (sum[0] + sum[1] + sum[2])));
		mean += tone.db[b] / 3;
	}
	for (double &one : tone.db) one -= mean;
	tone.known = true;
	return tone;
}

void snurra_tone_match(const snurra_tone &mine, const snurra_tone &theirs, float add[3]) {
	for (int b = 0; b < 3; ++b)
		add[b] = mine.known && theirs.known ? float(std::clamp(theirs.db[b] - mine.db[b], -SNURRA_TONE_MOST, SNURRA_TONE_MOST)) : 0.0f;
}
