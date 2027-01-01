#ifndef SNURRA_LYRICS_H
#define SNURRA_LYRICS_H

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

#include <cstdint>
#include <vector>

/*
 * A track's lyrics, timed (project.md sec 3h, the holder 2026-12-15: "a
 * subtitle/lyrics model that can create files that can be displayed on
 * the dancefloor screen while mixing"): lines, each its words with the
 * time each is sung, in the track's microseconds.
 *
 * Kept as an LRC file -- the form lyrics are shared in, a line's time in
 * brackets and, in its enhanced form, each word's in angle brackets --
 * so a file made here opens in other players, and one found beside a
 * track (song.lrc) is shown as it is. A SubRip file beside a track is
 * read too, its cues as lines.
 */

/* One push of the voice within a word (lyric_hits.h): when, how hard from
 * 0 to 1, and the letter it begins at -- a syllable's first. */
struct snurra_lyric_hit {
	int64_t at_us = 0;
	float strength = 0;
	int letter = 0;
};

struct snurra_lyric_word {
	int64_t start_us = 0;
	int64_t end_us = 0;
	QString text;
	std::vector<snurra_lyric_hit> hits = {};
};

struct snurra_lyric_line {
	int64_t start_us = 0;
	int64_t end_us = 0;   /* until the next line where nothing says */
	std::vector<snurra_lyric_word> words;   /* none: the line is untimed within */
	QString text;
	int voice = 0;   /* who sings it, by its place in snurra_lyrics::voices */
};

struct snurra_lyrics {
	std::vector<snurra_lyric_line> lines;   /* of every voice, by their starts */
	/* Their names, "lead" first; none, one voice alone. Each sings its own
	 * lines, at the same time as the others. */
	QStringList voices = {};
	bool empty() const { return lines.empty(); }
	/* The line sung at `us`: from its start to its end, and on through a
	 * gap of under two seconds to the next; -1 between lines. One voice's. */
	int line_at(int64_t us, int voice = 0) const;
	/* The line coming next after `us`, -1 for none. */
	int line_after(int64_t us, int voice = 0) const;
};

/* An LRC file's lines: [mm:ss.xx] before a line (several before one line
 * mean it is sung at each), <mm:ss.xx> before a word, [bg:...] the words of
 * the voices behind, [offset:ms] moving them all; an empty timed line ends the one before. Tags of other kinds
 * ([ar:], [ti:]) skipped. UTF-8, else Windows-1252. */
snurra_lyrics snurra_read_lrc(const QByteArray &data);
/* As enhanced LRC, each word timed and a line's end given as a time after
 * its last word; an empty line where the singing stops for two seconds or
 * more. */
QByteArray snurra_write_lrc(const snurra_lyrics &lyrics);
/* What `whisper --output_format json --word_timestamps True` writes: its
 * segments as lines, their words. A segment Whisper itself doubts is
 * speech -- it hears words in an instrumental -- is left out. `language`
 * is what it heard. */
snurra_lyrics snurra_lyrics_from_whisper(const QByteArray &json, QString *language = nullptr);
/*
 * What Whisper writes where nobody sings: the ends of the films it was
 * taught on -- "Thank you.", "Thanks for watching", "We'll be right back",
 * "Transcription by CastingWords" -- and bare punctuation. 5430 of the
 * lines in 413 tunes' lyrics were "Thank you." alone (2026-12-20).
 */
bool snurra_lyric_filler(const QString &line);

/* The share of its lines sung more than once -- a chorus's -- their
 * words compared without case or punctuation; -1 for none. The
 * catchiness meter's words (beats.h). */
double snurra_lyrics_repeat(const snurra_lyrics &lyrics);
/* The same for `track`, found cheaply -- song.lrc beside it or lyrics
 * snurra made, a look for two files and no listing of its folder, as a
 * list of thousands asks it of each; -1 where it has none. */
double snurra_lyrics_repeat_of(const QString &track);

/* Lyrics files beside `track`: song.lrc, then song.*.lrc, then the
 * SubRip files beside it (song.srt, song.*.srt), in that order. */
QStringList snurra_lyrics_beside(const QString &track);
/* Those snurra wrote beside it (snurra_put_lyrics_beside), which
 * snurra_lyrics_beside leaves out: an output, not a person's; empty for
 * none. */
QString snurra_lyrics_ours_beside(const QString &track);
/* What it shows now, written beside it as song.lrc for other players and
 * other machines (beside.h; the holder, 2026-12-18: "Write everything into
 * files next to the files"), where no file of a person's is there. Marked
 * as snurra's in its first line, so it is written over as it gets better. */
void snurra_put_lyrics_beside(const QString &track);
/* Read from `file`, by its suffix: .srt as SubRip, else LRC. */
snurra_lyrics snurra_read_lyrics(const QString &file);

/* A track's own place in snurra's cache, by its absolute path, size and
 * time, so a file changed is made again: the stems' and the lyrics'. */
QString snurra_track_key(const QString &track);
/* Where lyrics made for `track` are kept, made or not. */
QString snurra_lyrics_kept_file(const QString &track);
/* Where those fetched for it are (lrclib.h), timed ones or words alone. */
QString snurra_lyrics_fetched_file(const QString &track, bool timed);
/* Whether there are any; and takes them away, a wrong tune's. */
bool snurra_lyrics_fetched(const QString &track);
void snurra_forget_fetched(const QString &track);
/* The lyrics to show for `track`: a file beside it first, which somebody
 * put there to be shown, then ones fetched, which somebody asked for, else
 * ones made here. Empty where neither is. Judged against its voice
 * (lyric_fit.h), the mended ones instead; and none that are not its own. */
QString snurra_lyrics_file(const QString &track);
/* Those made here, where there are any; those mended, made or not. */
QString snurra_lyrics_made_file(const QString &track);
QString snurra_lyrics_mended_file(const QString &track);

/* What was judged of the lyrics it has now; another file come or gone, not
 * any more. Refused is a person's word: none are shown. */
enum snurra_lyrics_verdict { SNURRA_LYRICS_UNJUDGED, SNURRA_LYRICS_KEPT, SNURRA_LYRICS_MENDED, SNURRA_LYRICS_WRONG, SNURRA_LYRICS_REFUSED };
snurra_lyrics_verdict snurra_lyrics_judged_now(const QString &track);
void snurra_forget_verdict(const QString &track);
bool snurra_keep_verdict(const QString &track, snurra_lyrics_verdict verdict);

/* Copies LRCLIB had by that name, each with its recording's length, kept
 * so that the one that fits can be chosen without asking again. */
struct snurra_lyrics_offer {
	int id = 0;
	double seconds = 0;
	QString lrc;
};
QList<snurra_lyrics_offer> snurra_lyrics_offers(const QString &track);
bool snurra_keep_offers(const QString &track, const QList<snurra_lyrics_offer> &offers);
/* They, read; where there is no such file, the timed ones the track's own
 * tags carry. Opens the track, so not for every row of a list. */
snurra_lyrics snurra_lyrics_of(const QString &track);
/* The words without times fetched for `track`, else those its own tags carry, a row each, as most
 * files that carry any do: not when they are sung, only what. */
QStringList snurra_words_of(const QString &track);

#endif
