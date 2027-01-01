#ifndef SNURRA_LYRIC_HITS_H
#define SNURRA_LYRIC_HITS_H

#include <QString>

#include <functional>
#include <vector>

#include "snurra/lyrics.h"
#include "snurra/sexpr.h"

class snurra_source;

/*
 * Lyrics as they are performed rather than read along with (project.md
 * #lyric-hits; the holder, 2027-01-01: "We want multiple lyrics to be
 * active simultaneously (like front singer and simultaneous chorus/backing)
 * and their sub word hits and intensity to be encoded alongside the
 * words"): each voice its own lines, each word the hits it is sung with --
 * when, how hard, and from which of its letters. Written as a form
 * (sexpr.h), a voice's lines and each word with its start, its end and its
 * hits of (letter at strength):
 *
 *     (lyrics (of "1f0c...")
 *       (voice "lead"
 *         (line 12.3 14.1 ("music" 12.3 13 (0 12.3 0.9) (2 12.6 0.4)) ("up" 13.2 14.1 (0 13.2 1))))
 *       (voice "backing"
 *         (line 12.9 14 ("ooh" 12.9 14 (0 12.9 0.3)))))
 */

/* What stands in round brackets is sung by others, as lyrics are written:
 * lines of their own, of the voice "backing", at the same time. */
snurra_lyrics snurra_split_voices(const snurra_lyrics &lyrics);

/* Where each syllable of a word begins among its letters, by its vowels;
 * always one at 0. */
std::vector<int> snurra_syllables_of(const QString &word);

/* One attack in a voice. */
struct snurra_attack {
	int64_t at_us = 0;
	float strength = 0;   /* 0 to 1, against the loud of the whole voice */
};
/* Those of a source that sounds the vocals alone, from its start to its
 * end; none where nobody sings. */
std::vector<snurra_attack> snurra_voice_attacks(snurra_source &vocals, int rate, const std::function<bool()> &stop = {});

/*
 * Each word given its hits: the attacks within it, a syllable each and
 * what is left over on its last, a note held and pushed again. A line
 * whose words have no times gets them first, by their syllables, each
 * drawn to an attack near it. With no attacks at all, spread so, and as
 * hard as words are spoken: a line's first and its long ones more.
 */
void snurra_place_hits(snurra_lyrics &lyrics, const std::vector<snurra_attack> &attacks);

snurra_form snurra_lyrics_form(const snurra_lyrics &lyrics, const QString &of = {});
/* False where it is none; `of` what it was made from. */
bool snurra_lyrics_of_form(const snurra_form &form, snurra_lyrics &lyrics, QString *of = nullptr);

/* What `track` shows (snurra_lyrics_of), its voices apart and with its
 * hits: those heard, where they have been, else as spoken. */
snurra_lyrics snurra_lyrics_performed(const QString &track);
/* Whether its hits are yet to be heard, and there are stems to hear them
 * in; and hears them, a few seconds, and keeps them: in the cache, and with
 * the tune's own notes (beside.h). Any thread. */
bool snurra_hits_unheard(const QString &track);
bool snurra_hear_hits(const QString &track, const std::function<bool()> &stop = {});

#endif
