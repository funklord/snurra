#ifndef SNURRA_SOURCE_H
#define SNURRA_SOURCE_H

#include <QString>
#include <QStringList>

class QMimeData;

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

/*
 * Bytes that may still be arriving (project.md sec 1, the library's
 * centre): read at an offset, without blocking, saying how many are here.
 * What a consumer implements to have snurra play from its own transport --
 * BeerSSH's SFTP, fuzznet's swarm -- and nothing above it knows which.
 * Called from a deck's reader thread only.
 *
 * fuzzypickles' contract, in this shape: a read that finds nothing yet is
 * a stall, not an end; playback waits for bytes rather than failing, and
 * what has not begun is deferred until it can.
 */
class snurra_bytes {
public:
	virtual ~snurra_bytes() = default;

	/* The whole size, or -1 while not known. */
	virtual int64_t size() const = 0;

	/* Up to `n` bytes at `offset` into `out`: how many are here now, 0 if
	 * none yet (a stall), -1 at or past the end. Never blocks. */
	virtual int64_t read(int64_t offset, uint8_t *out, int64_t n) = 0;

	/* Whether all of [offset, offset + n) is here. The default says no,
	 * which costs only what needs certainty: the length is then estimated
	 * rather than read from the last packets. */
	virtual bool has(int64_t offset, int64_t n) const {
		(void)offset;
		(void)n;
		return false;
	}

	/* The reader will want bytes from `offset` next: a fetch that follows
	 * the playhead asks for these first (fuzznet). A seek is one of these. */
	virtual void want(int64_t offset) { (void)offset; }

	/* Waits up to `ms` for more to arrive, anywhere. The default sleeps;
	 * a transport that can wake its reader should. */
	virtual void wait(int ms);
};

/*
 * A file's chapters -- a mix's tracklist, as hydra's saved mixes carry it
 * in Matroska and MP4 -- each from its start, in microseconds from the
 * sound's zero (the deck's), with its title. In order; none for a file
 * without.
 */
struct snurra_chapter {
	qint64 start_us = 0;
	QString title;
};

/*
 * Decoded audio, stereo float at the engine's rate, read in order from a
 * position. Used only by a deck's reader thread, never by the callback,
 * so it may block, allocate and do I/O (project.md sec 3a).
 */
class snurra_source {
public:
	virtual ~snurra_source() = default;

	/* Up to `frames` frames into `out` (interleaved L R). Returns how many;
	 * 0 with at_end() is the end, 0 without it is "not here yet" -- a
	 * source still arriving, which the deck waits out rather than ends. */
	virtual int read(float *out, int frames) = 0;
	virtual bool at_end() const = 0;

	/* The next read starts exactly at `frame`. */
	virtual void seek(int64_t frame) = 0;

	/* The frame the next read starts at. */
	virtual int64_t position() const = 0;

	/* In frames; 0 when unknown. */
	virtual int64_t length() const = 0;

	/* Asked while waiting for bytes: true gives up the wait -- a seek to
	 * somewhere else, or the deck closing. The read then returns 0 and
	 * the source is ready to seek. */
	virtual void set_interrupt(std::function<bool()> interrupted) { (void)interrupted; }

	/* The silence put in place of what could not be opened, so a tile for
	 * it still behaves as a tile: true for that alone. */
	virtual bool stand_in() const { return false; }
	/* A stand-in's length, told it from elsewhere -- a picture's, when the
	 * file has no sound. Nothing for a real source. */
	virtual void set_length(int64_t frames) { (void)frames; }

	/* The file's sound tracks -- a film's languages -- by name, and which
	 * plays; another chosen plays from where the next seek puts it. A
	 * source of one track, or none, lists none. */
	virtual QStringList audio_tracks() const { return {}; }
	virtual int audio_track() const { return -1; }
	virtual bool choose_audio_track(int track) {
		(void)track;
		return false;
	}
	/* The chapters its container says it has (snurra_chapter), as
	 * snurra_read_chapters reads a file's; none by default. */
	virtual std::vector<snurra_chapter> chapters() const { return {}; }
};

/*
 * Opens what a tile names, at `rate`:
 *
 *  - a file FFmpeg can decode, or a URL it can open (snurra_is_url:
 *    http, https, rtsp ...), as mplayer plays one -- `interrupted` gives
 *    up a network wait, for a close or a seek;
 *  - `tone:<hz>`, a quiet sine, for trying an output by ear;
 *  - `snurra-test:ramp`, which the tests use: the left channel is the
 *    frame's own index over 2^24 and the right is 1, so a capture of what
 *    was played says, sample by sample, which frame was heard and at
 *    what gain;
 *  - `snurra-test:wrapped-ramp`, the same with the index taken modulo
 *    2^16 over 2^16, and both channels at half scale: a frame is 2^-17
 *    of full scale rather than 2^-24, so it survives an output that mixes
 *    at 24 bits -- ALSA's dmix shifts a 32-bit sample right by 8 -- to
 *    1/64 of a frame, where the plain ramp is resolved to two frames; and
 *    two of them crossfading in a dmix do not clip, which at full scale
 *    they did, a period at a time, reading as a frame and a bit of error;
 *  - a name the host's resolver knows (snurra_set_bytes_resolver), as its
 *    bytes;
 *  - anything else: silence, `fallback_length` frames long, so a tile for
 *    something unplayable still behaves as a tile.
 */
std::unique_ptr<snurra_source> snurra_open_source(const QString &name, int rate, int64_t fallback_length,
                                                  std::function<bool()> interrupted = nullptr);

/*
 * Names a host opens as bytes of its own: asked before anything above but
 * the tests' names, with the name a tile was given; an empty pointer for a
 * name it does not know. The player's estate (app/estate.h) opens
 * "fuzznet:ROOT" this way, so the library itself knows nothing of where
 * those bytes come from (project.md sec 1). Set once, at start, before any
 * source is opened; every process the player starts sets its own.
 */
using snurra_bytes_resolver = std::function<std::shared_ptr<snurra_bytes>(const QString &name)>;
void snurra_set_bytes_resolver(snurra_bytes_resolver resolver);

/*
 * What to call `name` in a title: the host's own word for it where it has
 * one (snurra_set_title_resolver -- the estate's catalogued name for a
 * "fuzznet:ROOT"), else the file's name, else the name itself. Set once,
 * at start, as the bytes resolver is.
 */
using snurra_title_resolver = std::function<QString(const QString &name)>;
void snurra_set_title_resolver(snurra_title_resolver resolver);
QString snurra_title_of(const QString &name);

/*
 * Names whose content never changes -- named by its hash, as an estate's
 * "fuzznet:ROOT" is -- which a cache may keep by the name alone: the beat
 * cache keys a file by its size and time, which such a name has none of.
 * A host says which (snurra_set_lasting_names); none by default.
 */
void snurra_set_lasting_names(std::function<bool(const QString &name)> lasting);
bool snurra_name_lasts(const QString &name);

/* What a tile is given for `name`: a path made absolute, so another
 * process finds it; a URL, or a name with a scheme of its own --
 * "fuzznet:ROOT", "tone:440" -- as it is, which a path made absolute
 * would have turned into a file under the current folder. */
QString snurra_source_of(const QString &name);

/* Whether `name` is a URL (a scheme and "://"), which goes to FFmpeg as
 * it is, rather than a path. */
bool snurra_is_url(const QString &name);

/* The music folder: $SNURRA_MUSIC where set -- the test suite's own, so
 * it reads and records nothing in a person's -- else the desktop's. */
QString snurra_music_folder();

/*
 * What a drag brings that a tile could play (project.md sec 3b), in order:
 * a file of sound or video, or a set, by its name -- any other left out;
 * a playlist as its entries; a folder as the audio and video under it, sorted by
 * path as people count (2 before 10), at most `folder_most` of them; a
 * link (a browser's) as its URL. Empty when it brings none of these.
 */
QStringList snurra_dropped(const QMimeData *mime, int folder_most = 64);
/*
 * A stem file's stems (project.md sec 3e): Native Instruments' .stem.mp4
 * (or .stem.m4a) holds the mix as its first sound track and four stems
 * after it, by default in this order -- drums, bass, other, vocals. The
 * names the file gives itself (its moov/udta/stem manifest) win, in their
 * order, and say how many stems there are. Empty for any other name. By
 * the name, as the format's own programs know one. And snurra's own
 * .stem.mka, a plain track separated (separate.h): the names its sound
 * tracks' titles give, after the first.
 */
QStringList snurra_stem_names(const QString &path);

/*
 * A playlist's entries (mplayer's -playlist): .m3u and .m3u8 a line each,
 * comments (#) skipped; .pls its FileN= lines in N's order. A path is
 * taken from the playlist's folder, a file:// URL as its path, another URL
 * as it is. Another playlist in it is left out -- no loops -- and so is
 * all past `most`. Empty for a name that is not a playlist's.
 */
bool snurra_is_playlist(const QString &path);
QStringList snurra_playlist(const QString &path, int most = 1000);

/* A drag of tunes from snurra's library (library.h): paths, a line each.
 * Its own type, not a URI list, so a desktop does not take it as a copy. */
#define SNURRA_FILES_MIME "application/x-snurra-files"
/* Beside it where the drag is one track of a mix, the mix being the file:
 * from and to, microseconds, a line each, -1 for the file's end. */
#define SNURRA_PART_MIME "application/x-snurra-part"
/* False, and both left, where `mime` is of whole files. */
bool snurra_dropped_part(const QMimeData *mime, qint64 &from_us, qint64 &to_us);

/* Whether a folder's file is one to play, by the name's type: audio or
 * video, and no playlist or cue sheet. */
bool snurra_playable_by_name(const QString &path);
/* By a file's extension alone, for kinds a type database may not know:
 * 1 plays, 0 cannot here (a tracker module where FFmpeg has no
 * libopenmpt), -1 not one of them -- ask the type. */
int snurra_playable_by_extension(const QString &suffix);

/*
 * A file's own title and artist, as its tags say (ID3, Vorbis comments,
 * MP4 and Matroska tags, through FFmpeg): the container's, else its first
 * stream's. Empty where it has none. Opens the file, so off the UI thread.
 */
struct snurra_tags {
	QString title;
	QString artist;
	/* When it came out, as far as its tags say: "1996", "1996-05" or
	 * "1996-05-20"; the first release's where they tell both. */
	QString released;
	QString album, genre;
	/* As the tags have them: a comment (ID3's COMM, Vorbis' COMMENT), the
	 * record label (TPUB, LABEL, ORGANIZATION) and who remixed it (TPE4,
	 * REMIXER, MIXARTIST). */
	QString comment, label, remixer;
	int bitrate_kbps = 0;   /* the sound's, as its header says; 0 unknown */
	QString genre_by_hand;   /* a genre a person gave it, beside it (beside.h); shown over `genre` */
	QString genre_heard;     /* the genre heard (genre.h), where one stands out; and by how much */
	double genre_heard_sure = 0;
	qint64 length_us = 0;   /* as its container says, 0 unknown */
	double bpm = 0;   /* not tags: the library's, from beats.h's cache */
	int key = -1;
	int catchy = -1;       /* and its catchiness meter's, 0 to 100 */
	bool catchy_sure = false;   /* its voice, the part that weighs most, known */
	QString catchy_said;   /* with its parts, for a tooltip */
	std::vector<snurra_chapter> chapters;   /* a mix's tracks, where it tells them */
	QString lyrics;        /* as its tags carry them, timed (LRC) or not */
	int sounds_like = 0;   /* the year it sounds like (year.h), 0 none, and how many years either way */
	int sounds_like_spread = 0;
	/* Where those move within it (scan_steps.h, snurra_sound_parts), said
	 * for a tooltip: "1968 from 0:00, 1994 from 3:20". Empty where one. */
	QString sounds_like_parts, genre_heard_parts;
	int energy = 0;        /* how much energy it has (energy.h), 1 to 10, 0 not known */
	QString energy_said;   /* with its parts, for a tooltip */
	int badges = 0;        /* what was scanned of it, and how (scan_badges.h) */
	enum guess_t { BPM = 1, KEY = 2, CATCHY = 4, LIKE = 8, ENERGY = 16 };
	int guessed = 0;       /* which of those a glance said, the full scan to come */
	int video = -1;        /* a picture that moves in it: 1, none: 0, not known: -1 */
	/* Not tags: when the file came into the folder -- its birth, else its
	 * last change where the file system keeps no birth -- ms since 1970,
	 * 0 not known. The library's "Added". */
	qint64 added_ms = 0;
	/* Not tags either: a person's stars, 0 none, and colour tag (beside.h). */
	int rating = 0;
	QString colour;
};
snurra_tags snurra_read_tags(const QString &path);
/* Whether a file so named is a film rather than music, by its type alone:
 * a .webm or .mp4 may hold sound only, which snurra_read_tags says. */
bool snurra_video_by_name(const QString &path);

std::vector<snurra_chapter> snurra_read_chapters(const QString &path);
/* One for a tooltip: "3. Name, 12:34 to 17:20", `index` from 0. */
QString snurra_chapter_said(int index, const QString &title, double from_s, double to_s);

/*
 * The chapters of a name no file has -- a host's (snurra_set_bytes_resolver)
 * -- for a tile that would show them: a tracklist the host keeps beside it
 * (snurra_set_chapters_resolver: the estate's tracklist companion), else
 * the container's own, read from a second reader of the host's bytes.
 * Blocks while the bytes arrive, until `stop` says to give up; call it off
 * the UI thread. None for a file or a URL, whose are read as before.
 */
std::vector<snurra_chapter> snurra_chapters_of_name(const QString &name, const std::function<bool()> &stop);
using snurra_chapters_resolver = std::function<std::vector<snurra_chapter>(const QString &name, const std::function<bool()> &stop)>;
void snurra_set_chapters_resolver(snurra_chapters_resolver resolver);

/* A cue sheet's tracks for the file `audio` names, as chapters: INDEX 01
 * (minutes:seconds:frames, 75 a second), titled "PERFORMER - TITLE" (or
 * the one there is). snurra_read_chapters takes the sheet beside a file
 * -- its name with .cue -- where the file has no chapters of its own, as
 * hydra writes one beside a saved mix. */
std::vector<snurra_chapter> snurra_read_cue(const QString &cue, const QString &audio);
/* Where a file's cue sheet is: beside it, or in the cache where snurra
 * worked it out and it could not be put there; empty for none. */
QString snurra_cue_beside(const QString &path);
QString snurra_cue_kept(const QString &path);
QString snurra_cue_of(const QString &path);

/* Whether a drag might bring any, cheaply -- a folder not looked into, a
 * file judged by its name -- for a drag still moving. */
bool snurra_drop_offers(const QMimeData *mime);

/*
 * Opens `bytes` through FFmpeg, `name` only a hint at its kind (an
 * extension). Blocks, on the reader's thread, until enough has arrived to
 * know the format -- the deferred start -- or `interrupted` says to stop;
 * nullptr if it is not audio FFmpeg can read.
 */
std::unique_ptr<snurra_source> snurra_open_source(std::shared_ptr<snurra_bytes> bytes, const QString &name, int rate,
                                                  std::function<bool()> interrupted);

/* The ramp's scale: an index this size or more no longer fits a float. */
constexpr double SNURRA_RAMP_SCALE = 16777216.0;
constexpr double SNURRA_WRAPPED_RAMP_SCALE = 65536.0;

#endif
