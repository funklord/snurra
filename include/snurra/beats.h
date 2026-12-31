#ifndef SNURRA_BEATS_H
#define SNURRA_BEATS_H

#include <QString>

#include <complex>
#include <atomic>
#include <memory>
#include <cstdint>
#include <functional>
#include <thread>
#include <utility>
#include <vector>

class snurra_bytes;
class snurra_source;

/*
 * Where the beats fall (project.md sec 3b, step 6): a constant tempo and
 * the first beat, in frames of the track at its rate. Not the downbeat --
 * a bar is counted as four beats from any beat, so a jump of whole bars
 * keeps the place in the beat, which is what a DJ hears.
 */
/* Where a track's key changes: from frame `from` (at the grid's rate) on,
 * `key`, as snurra_beat_grid::key. */
struct snurra_key_part {
	double from = 0;
	int key = -1;
	bool operator==(const snurra_key_part &other) const { return from == other.from && key == other.key; }
};

struct snurra_beat_grid {
	double period = 0;       /* frames a beat; 0: no beat found */
	double first = 0;        /* the first beat's frame */
	double confidence = 0;   /* how far the beat stands out of the rest: 1 is none */
	int rate = 0;
	/* And the key, found in the same reading (snurra_find_beats): 0 to 11
	 * C to B major, 12 to 23 C to B minor, -1 none; and how well a key's
	 * profile fits, a correlation. */
	int key = -1;
	double key_fit = 0;
	/* What the best profile calls the same notes, where that is known,
	 * else -1: the key is the network's (project.md #key-net), and a
	 * stretch held to profiles that reads so is in `key`, not gone from it. */
	int key_profile = -1;
	/* And how loud it is, in the same reading: the integrated loudness of
	 * EBU R128 / ITU-R BS.1770-4 in LUFS -- K-weighted, over 400 ms blocks
	 * a tenth of a second apart, gated at -70 LUFS and then 10 LU under
	 * the blocks' mean -- `loudness_known` false for silence; and the
	 * highest sample, 0 to 1 or over, so a boost can stop short of it. */
	double loudness = 0;
	bool loudness_known = false;
	double peak = 0;
	/* And how catchy it is (project.md sec 3i), the parts this reading
	 * hears, each 0 to 1, -1 not known: how much of it comes back
	 * (`repeat`: the share of its bars whose four-bar stretch is heard
	 * again elsewhere, as harmony), and how often its most repeated
	 * stretch comes (`hook`: once 0, four times and more 1) -- with where
	 * that stretch is first heard, `hook_at` in frames, -1 none. */
	float repeat = -1;
	float hook = -1;
	double hook_at = -1;
	/* How clearly a beat stands out, as `confidence`, but the middle of
	 * twenty-second stretches: a band's tempo drifts, and over a whole
	 * track its beat smears (James Brown's "I Got You" 0.0 whole, 0.34
	 * so). -1 not known. */
	float pulse = -1;
	/* How much of its beat is struck off the strong places with the strong
	 * place after left empty -- syncopation, after Longuet-Higgins and Lee
	 * -- below 3.5 kHz, a shuffle's late sixteenths allowed for: 0 none,
	 * 1 all. -1 not known. */
	float syncopation = -1;

	/* Where the key moves within it -- a mix of many tunes, a song's last
	 * chorus a step up -- each stretch of eight bars and more in a key of
	 * its own, in order; empty where it is `key` throughout. Found in
	 * full only (snurra_find_beats), not by a glance. */
	std::vector<snurra_key_part> key_parts = {};
	/* The key at `frame`: its part's, else `key`. */
	int key_at(double frame) const {
		int here = key;
		for (const snurra_key_part &part : key_parts) {
			if (part.from > frame) break;
			here = part.key;
		}
		return here;
	}

	/* Every value as the analysis now works it out; false where some were
	 * kept by an older version of theirs, unknown here, and want the
	 * reading again (snurra_cached_beats). */
	bool complete = true;

	bool valid() const { return period > 0; }
	double bpm() const { return valid() ? 60.0 * rate / period : 0; }
};

/*
 * A catchiness meter (project.md sec 3i, the holder 2026-12-15: "can we
 * create a catchiness meter?"; 2026-12-15: "objective catchiness rather
 * than one biased by me"), 0 to 100, -1 where nothing is known: a mean
 * of what is known of its parts, each weighed by the effect it was
 * measured to have on how fast 973 listeners recognised 321 songs'
 * sections (Van Balen, Burgoyne and others, "Corpus Analysis Tools for
 * Computational Hook Discovery", ISMIR 2015, Table 2): repetition 0.12
 * (the more of what comes back as harmony and, with lyrics, as words:
 * `lyrics_repeat`), the hook's recurrence 0.05, its harmony's fit to a
 * key 0.05. The voice, 0.14 there, is not a part a track without one
 * lacks (the holder, 2026-12-18: "Most dancefloor hits have no voice so
 * it needs to affect the total +-"): where stems say there is one, it
 * pulls the number toward 100 by its prominence and the study's share,
 * 0.14 of 0.36; where there is none, nothing. A bad voice spoiling a
 * track is not heard yet. `in_time`, 0 to 1 where it is known (a mix:
 * rating.h), how much of what was heard together kept to one beat: off
 * it, the number falls to as little as 60 of itself. How clear the beat
 * is, and the words alone, are told in `parts` and not counted.
 * `balance`, 0 to 1 where known, how whole its spectrum is beside finished
 * music of its kind (balance.h): boomy, muddy, harsh or dull, the number
 * falls to as little as 60 of itself. It
 * compares a song's sections; songs against each other, its authors
 * say, marketing and radio decide more than the sound. `parts`, where
 * given, has each 0 to 1. */
struct snurra_catchy_parts {
	float repeat = -1, hook = -1, pulse = -1, tonal = -1, words = -1, voice = -1, in_time = -1, groove = -1, sung = -1, balance = -1;
};
int snurra_catchiness(const snurra_beat_grid &grid, double lyrics_repeat = -1, snurra_catchy_parts *parts = nullptr, double voice = -1, double in_time = -1,
                      double sung = -1, double balance = -1);

/* The voice's part (the research's strongest: a voice that stands out),
 * where a track has stems: the stem named "vocals"'s share of the stems'
 * energy, 0 to 1 -- read from `stems`, a stem file, every stem decoded
 * (a second or two a tune, so off the GUI's thread); -1 where it has no
 * vocals stem or `stop` said to. Kept by the track, as its grid is, and
 * asked of what is kept without reading anything else. */
double snurra_measure_voice(const QString &stems, const std::function<bool()> &stop = {});
void snurra_cache_voice(const QString &track, double share, double sung = -1);

/*
 * How well the voice is sung (project.md sec 3i; the holder, 2026-12-18:
 * "a bad voice spoils an otherwise good track"): from the stem named
 * "vocals", its pitch followed (YIN) through the notes it holds.
 * `in_tune` how far held notes sit from a semitone, in cents, the song's
 * own tuning allowed for -- the median of them; `in_key` the share of
 * held time on the scale of `key` (as snurra_beat_grid's; -1 none: not
 * said); `in_time` how far notes start from the nearest sixteenth of
 * `grid`, in sixteenths, the median -- chance alone 0.25 (not said
 * without a grid). Each -1 where not heard; `notes` how many held notes
 * it heard, too few to say anything under a dozen.
 */
struct snurra_voice_judged {
	double in_tune = -1, in_key = -1, in_time = -1;
	int notes = 0;
};
snurra_voice_judged snurra_judge_voice(const QString &stems, const snurra_beat_grid &grid, const std::function<bool()> &stop = {});
/* The judgement as one number for the catchiness meter, 0 badly sung to 1
 * well: in tune from 25 cents (0) to 10 (1), and on the key's scale from
 * half (0) to 0.85 (1), the mean of what is known -- by fourteen stem
 * files, 2026-12-19 (project.md sec 3i). Not in time: the notes' starts
 * sat at chance, a sixteenth's quarter, for singers on the beat and off
 * it alike. -1 too few notes. */
double snurra_sung(const snurra_voice_judged &judged);
/* A track's voice heard from its stems and kept: its share and how well
 * it is sung, against the beats kept for the track. Off the GUI's thread;
 * the share, or -1. */
double snurra_hear_voice_of(const QString &track, const QString &stems, const std::function<bool()> &stop = {});
double snurra_cached_voice(const QString &track);
/* How well it is sung, 0 to 1 (snurra_sung), as kept with the share; -1
 * not known. */
double snurra_cached_sung(const QString &track);

/*
 * snurra's own detector, no third-party code (so none of sec 3e's
 * licences): onsets as spectral flux -- how much each frequency's log
 * magnitude rose from one hop of 512 frames to the next -- then the tempo
 * from their autocorrelation, weighted toward 120 BPM to choose between a
 * tempo and its double or half, between 70 and 180 BPM; then the period and
 * phase that fit the whole track best, by folding every onset at each
 * candidate period. A track whose fold shows no clear peak has no beat.
 * `stop` returning true gives up, returning no grid.
 */
/* The detector's transform, in place: a power of two of points. */
void snurra_fft(std::vector<std::complex<float>> &data);
snurra_beat_grid snurra_find_beats(snurra_source &source, int rate, const std::function<bool()> &stop = {});

/*
 * The same at a glance (project.md #scans): from two pieces of 24 s, a
 * quarter and three quarters in, whatever the length of the rest -- the
 * tempo to a hundredth of a beat a minute where it holds, the key and the
 * loudness nearly, what comes back roughly. Its grid is not `complete`: a
 * guess, for until all of the track has been heard. A track hardly longer
 * than the pieces is heard whole.
 */
snurra_beat_grid snurra_glance_beats(snurra_source &source, int rate, const std::function<bool()> &stop = {});
/* Where that listens: frames from, and how many. */
std::vector<std::pair<int64_t, int64_t>> snurra_glanced(int64_t length, int rate);

/*
 * The gain that brings `grid`'s tune to `reference` LUFS (snurra_tile, the
 * level match): cut as far as it takes, boosted only while the highest
 * sample stays under full scale and by 12 dB at most; 1 where its loudness
 * is not known.
 */
float snurra_loudness_gain(const snurra_beat_grid &grid, double reference);
/*
 * Where tunes are brought to unless the setting loudness/to says another:
 * -10 LUFS, near the middle of what music is mastered to, so that a set
 * comes out as loud as another player has it. It was -14 until 2026-12-31
 * and took 3 dB off a set, and 7 off a loud tune (project.md
 * {#stretch-sound}).
 */
constexpr double SNURRA_LOUDNESS_REFERENCE = -10;
/* The gain a tune is played at by the settings: 1 with loudness/match
 * false, else to loudness/to. Every deck, preview and render asks here. */
float snurra_loudness_trim(const snurra_beat_grid &grid);
/* Whether they are matched at all, before a grid is looked up for it. */
bool snurra_loudness_matched();

/*
 * A key as a DJ reads it: the Camelot wheel's number and letter, where
 * a step round or across is a key that mixes, then the key's own name --
 * "8A Am". Empty for none. Shifted by `semitones` first, as playing
 * faster without key lock raises it.
 */
QString snurra_key_name(int key, int semitones = 0);
/* The key whose profile `notes` (C first) match best, Krumhansl and
 * Kessler's, and how well, as a correlation; -1 where none fits well
 * enough to be said. And how well one key fits them. */
int snurra_key_of(const double notes[12], double &fit);
double snurra_key_fit(const double notes[12], int key);
/* The key raised by `semitones` (or lowered), its mode kept; -1 stays. */
int snurra_key_shifted(int key, int semitones);
/* Where a key sorts: by its Camelot number, A before B; none last. */
int snurra_key_order(int key);
/* Two keys that mix, as the Camelot wheel has it: the same, its
 * relative (8A and 8B), or a step round on the same letter (7A, 9A). */
bool snurra_keys_mix(int a, int b);

/*
 * Beat grids worked out before, kept in the user's cache --
 * $SNURRA_CACHE, else the desktop's (~/.cache/snurra) -- in beats.ini: by
 * the file's path and sound track, and good only while its size and time
 * are the same -- a lasting name (source.h) by the name alone -- and the
 * analysis that kept it is this one's. "No beat" is kept too, and the key
 * with the grid; one an older analysis kept is not given, so it is found
 * again. A grid is given at `rate`, from whatever rate it was found at.
 * False where none is kept.
 */
/* Where things worked out are kept (the grids here, identities in
 * fingerprint.h): the file, a name's key in it, and the stamp a kept thing
 * must match -- a file's size and time, "0 0" for a lasting name. */
QString snurra_kept_file();
QString snurra_kept_key(const QString &path, int audio_track);
QString snurra_kept_stamp(const QString &path);

bool snurra_cached_beats(const QString &path, int audio_track, int rate, snurra_beat_grid &grid);

/*
 * Grids heard somewhere else (project.md sec 3, the estate): a host
 * answering for names it knows -- the player, for a fuzznet:ROOT, from the
 * catalogue the host holding the file heard it into. Asked by
 * snurra_cached_beats where nothing is kept, for a name's default sound
 * only; true with `grid` at `rate` where it knows one. None by default,
 * so a consumer of the library analyses as before.
 */
using snurra_heard_grids = std::function<bool(const QString &name, int rate, snurra_beat_grid &grid)>;
void snurra_set_heard_grids(snurra_heard_grids heard);

/* A key as snurra_key_name writes it -- "8A Am", or the Camelot part
 * alone -- back to 0 to 23; -1 for anything else. */
int snurra_key_parse(const QString &name);
void snurra_cache_beats(const QString &path, int audio_track, const snurra_beat_grid &grid);
/* A grid set by hand -- twice or half the BPM, the beat moved -- kept
 * apart from what the analysis found: a choice, which a new analysis
 * must not undo. Kept by the file's size and time but no analysis, its
 * period and first beat laid over every grid snurra_cached_beats gives
 * and over one snurra_find_beats' caller found anew (snurra_hand_over).
 * Until 2026-12-15 a hand's grid was kept as the analysis's and lost at
 * every change of the analysis. */
void snurra_keep_hand_beats(const QString &path, int audio_track, const snurra_beat_grid &grid);
/* It no more: what was found stands again. */
void snurra_forget_hand_beats(const QString &path, int audio_track);
/* `grid`'s period and first beat the hand's, where one is kept; true
 * then. At `grid.rate`. */
bool snurra_hand_over(const QString &path, int audio_track, snurra_beat_grid &grid);

/* The same on a thread of its own, over a source of its own, as
 * snurra_peaks reads the waveform; `done` is called on that thread. */
class snurra_beats {
public:
	snurra_beats(const QString &source, int rate, std::function<void(const snurra_beat_grid &)> done,
	             int audio_track = -1);   /* as snurra_peaks' */
	/* From a host's bytes (embed.h), `name` hinting at their kind. */
	snurra_beats(std::shared_ptr<snurra_bytes> bytes, const QString &name, int rate,
	             std::function<void(const snurra_beat_grid &)> done);
	~snurra_beats();
	/* All of it heard, or given up. */
	bool done() const { return m_done.load(std::memory_order_acquire); }

private:
	std::atomic<bool> m_done{ false };
	std::atomic<bool> m_stop{ false };
	std::thread m_thread;
};

#endif
