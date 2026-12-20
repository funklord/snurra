#ifndef SNURRA_LYRIC_FIT_H
#define SNURRA_LYRIC_FIT_H

#include <QString>
#include <QStringList>

#include <functional>
#include <vector>

#include "snurra/lyrics.h"

class snurra_source;

/*
 * Whether a track's lyrics are its own and in time, judged by its voice
 * (project.md #lyrics-judged; the holder, 2026-12-17: "when we download
 * lyrics/subtitles we should evaluate them for quality and even attempt to
 * fix them. Else we scan the data ourselves. The process should be fairly
 * automatic"). A line is sung where a voice comes in, so right ones laid
 * over the vocals fit at one place and much worse at any other; another
 * song's fit nowhere. Needs the vocals stem: by the mix alone another
 * song's words pass nearly as often.
 */

/* How loud the voice is, twenty looks a second, 0 to 1: from a source that
 * sounds the vocals alone, read from its start. */
constexpr int SNURRA_VOICE_LOOKS = 20;
std::vector<float> snurra_voice_level(snurra_source &vocals, int rate, const std::function<bool()> &stop = {});
/*
 * Whether anyone sings in a tune at all, and where: `over_db` is how loud
 * the loud of its vocals is against the loud of the whole tune. A
 * separation of an instrumental is not silent but what leaks, some 40 dB
 * under it, and Whisper hears words in that too.
 */
struct snurra_voice {
	std::vector<float> level;   /* snurra_voice_level; empty for none */
	double over_db = -100;
	bool known = false;
	static constexpr double LEAST_DB = -30;
	bool sung() const { return over_db >= LEAST_DB; }
};
snurra_voice snurra_voice_in(snurra_source &vocals, snurra_source &whole, int rate, const std::function<bool()> &stop = {});
/* The lines of what Whisper heard that were sung: those where there is a
 * voice for the most of them, and no filler (lyrics.h) -- but for "Thank
 * you" between lines that stand, which is a song's own as often as not. */
snurra_lyrics snurra_lyrics_sung(const snurra_lyrics &heard, const snurra_voice &voice);

struct snurra_lyric_fit {
	double move_s = 0;   /* how much later every line is sung than said */
	double sure = 0;     /* how far over chance it fits there, in spreads of it */
};
/* Sure from here, moved by no more than three seconds: one of a hundred of
 * other songs' words comes so far. Moved by up to twenty, from the second,
 * which none of 350 did. Under the third, they are not its words. */
constexpr double SNURRA_FIT_SURE = 3.5, SNURRA_FIT_SURE_FAR = 5, SNURRA_FIT_WRONG = 2.5;
snurra_lyric_fit snurra_fit_lyrics(const std::vector<float> &voice, const snurra_lyrics &lyrics, double within_s = 3);

/* Every time in them later by `by_s`. */
snurra_lyrics snurra_moved(snurra_lyrics lyrics, double by_s);
/* Rows with no times given those of the words heard, which follow them
 * loosely: Whisper mishears, and is right about when. None where less than
 * half the rows have a word of theirs heard in its place. */
snurra_lyrics snurra_time_words(const QStringList &rows, const snurra_lyrics &heard);

/*
 * Judges what `track` has, once for each set of files it has: kept as they
 * are; moved into time, or changed for another copy offered that fits
 * (lrclib.h), or untimed words given the times heard, all in a file of its
 * own in the cache; or found not to be its words and shown no more, unless
 * a person put them beside it. True where what snurra_lyrics_of() gives is
 * another than before. Reads the track's stems through, a few seconds; with
 * none, nothing is judged.
 */
bool snurra_judge_lyrics(const QString &track, const std::function<bool()> &stop = {});
/* Whether there is something to judge and stems to judge it by. */
bool snurra_lyrics_unjudged(const QString &track);

#endif
