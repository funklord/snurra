#ifndef SNURRA_BALANCE_H
#define SNURRA_BALANCE_H

#include <QString>

#include <array>

#include "snurra/eq.h"
#include "snurra/scan.h"
#include "snurra/year.h"

/*
 * How far a sound's spectrum lies from what finished music of its kind has
 * (project.md #balance; the holder, 2026-12-31: "snurras catchiness
 * algorithm isn't good enough to detect frequency problems in music", "You
 * should apply mastering theory to this"): a mastering engineer's tonal
 * balance. What is right is no one curve -- commercial recordings fall some
 * 5 dB an octave from 100 Hz to 4 kHz, but how far each departs from that
 * goes with its percussion and its kind -- so it is asked of a small network that
 * hears, besides the balance, how each band moves, which an EQ does not
 * change. Taught by spoiling the spectra of released recordings with an EQ
 * and asking what had been done.
 */
constexpr int SNURRA_BALANCE_BANDS = 25;   /* the Bark bands to 12 kHz: above lies the codec's cut, not the engineer's */

struct snurra_balance {
	bool known = false;
	/* What each band has too much of, in dB; under 0, too little. */
	std::array<float, SNURRA_BALANCE_BANDS> off{};
	/* All of it as one number, dB: half of released music is under 0.6,
	 * nine in ten under 1.4. */
	float fault = 0;
};
snurra_balance snurra_balance_of(const snurra_bands_heard &bands);

/* The meter's part, 0 to 1 (beats.h): 1 where nothing sure is amiss, to
 * SNURRA_BALANCE_LEAST; 0 at SNURRA_BALANCE_WORST; -1 not known. */
constexpr float SNURRA_BALANCE_LEAST = 1.0f, SNURRA_BALANCE_WORST = 3.5f;
double snurra_balance_part(const snurra_balance &balance);

/*
 * The EQ that would mend it, as a mastering engineer goes about it: in
 * octaves, not narrow notches; cutting sooner than raising, 3 dB at the
 * most and 1.5 up; nothing where the fault is not sure. False where it is
 * best left alone.
 */
constexpr float SNURRA_MEND_CUT = 3.0f, SNURRA_MEND_RAISE = 1.5f;
bool snurra_balance_mend(const snurra_balance &balance, snurra_eq &eq);

/* In words, the one or two worst places as an engineer names them:
 * "muddy, +4 dB around 300 Hz"; empty where nothing sure is amiss. */
QString snurra_balance_said(const snurra_balance &balance);

/* A tune's, from what the scan kept of it (the year step's bands): no
 * sound is read. */
snurra_balance snurra_balance_known(const snurra_scans &scans);

#endif
