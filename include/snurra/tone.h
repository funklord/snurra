#ifndef SNURRA_TONE_H
#define SNURRA_TONE_H

#include <functional>

class snurra_source;

/*
 * How a tune is balanced between bass, middle and treble -- a DJ mixer's
 * three, split where the EQ splits them (eq.h) -- so that one can be evened
 * to another (the holder, 2026-12-19: "a switch for tone matching ... per
 * channel"). Heard in sixteen places through it, each a second long; the
 * quiet ones, an intro's or a breakdown's, are left out, since what is
 * matched is how the two sound where both are in full.
 */
struct snurra_tone {
	/* In dB against their own mean, so how loud the tune is has no part in
	 * it: that is the loudness match's (beats.h). */
	double db[3] = {};
	bool known = false;
};

snurra_tone snurra_tone_of(snurra_source &source, int rate, const std::function<bool()> &stop = {});

/* What to add to each of `mine`, in dB, for it to be balanced as `theirs`:
 * no more than SNURRA_TONE_MOST either way, as an ear for the whole of it
 * would turn the knobs, and nothing where either is not known. */
constexpr double SNURRA_TONE_MOST = 6;
void snurra_tone_match(const snurra_tone &mine, const snurra_tone &theirs, float add[3]);

#endif
