#ifndef SNURRA_TEST_FOLLOWER_BARS_H
#define SNURRA_TEST_FOLLOWER_BARS_H

/*
 * What the followers' composers are given in the tests that hold a
 * pattern to what it composed before (project.md #follower-patterns):
 * bars heard made by hand rather than by hearing audio, so the bars
 * composed depend on the composer alone, and a digest of what they
 * composed, written as text first so it says the same on every build.
 */
#include <QCryptographicHash>
#include <QString>

#include <array>
#include <cstdint>

#include "snurra/bass_follower.h"
#include "snurra/drum_follower.h"

namespace follower_bars {
/* Am F C G, then Dm G C E, the pattern of chords bar by bar; each beat
 * its triad's chroma with a little of its neighbours', and a kick on the
 * beat, the low end a little on the off sixteenth too. */
inline void harmony_of(int64_t bar, snurra_bass_beat beats[4]) {
	static const int roots[8] = { 9, 5, 0, 7, 2, 7, 0, 4 };
	static const bool minor[8] = { true, false, false, false, true, false, false, false };
	for (int b = 0; b < 4; ++b) {
		const int at = int((bar * 4 + b) % 8);
		const int root = roots[at];
		snurra_bass_beat &beat = beats[b];
		beat = {};
		beat.chroma[size_t(root)] = 1.0f;
		beat.chroma[size_t((root + (minor[at] ? 3 : 4)) % 12)] = 0.8f;
		beat.chroma[size_t((root + 7) % 12)] = 0.7f;
		beat.chroma[size_t((root + 2) % 12)] += 0.1f * float((bar + b) % 3);
		beat.low = { 1.0f, 0.1f, 0.35f, 0.1f };
		beat.bass = 0.2f + 0.1f * float(b % 2);
		beat.heard = true;
	}
}

/* A track's drums: a kick on the beats, a snare on two and four, hats on
 * the eighths, a little louder each bar, a kick before the fourth beat
 * every other bar. */
inline void drums_of(int64_t bar, snurra_drum_beat beats[4]) {
	for (int b = 0; b < 4; ++b) {
		snurra_drum_beat &beat = beats[b];
		beat = {};
		beat.band[SNURRA_DRUM_KICK] = { 0.9f, 0.05f, 0.1f, b == 2 && bar % 2 ? 0.7f : 0.05f };
		beat.band[SNURRA_DRUM_SNARE] = { b % 2 ? 0.8f : 0.05f, 0.05f, 0.1f, 0.05f };
		beat.band[SNURRA_DRUM_HAT] = { 0.2f, 0.1f, 0.5f + 0.05f * float(bar % 4), 0.1f };
		beat.heard = true;
	}
}

inline QString digest(const QString &text) {
	return QString::fromLatin1(QCryptographicHash::hash(text.toUtf8(), QCryptographicHash::Sha256).toHex().left(16));
}

/* A number as the text holds it: hundredths, so a float's last bit does
 * not count. */
inline QString hundredths(float v) { return QString::number(int(std::lround(double(v) * 100))); }
}

#endif
