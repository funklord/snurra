#ifndef SNURRA_KNOWN_TUNES_H
#define SNURRA_KNOWN_TUNES_H

#include <QHash>
#include <QString>

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <vector>

class snurra_source;

/*
 * The person's own tunes known by ear (project.md #known-tunes): a few
 * seconds of one, out of the middle of it, through a microphone and a
 * room's noise, at a DJ's tempo or in another key, alone or with another
 * mixed over it, and which it is, and where. Nothing is asked of
 * anybody: what is compared with is worked out here, once a tune.
 *
 * A sound's landmarks are the loudest points of its spectrum, a few a
 * second, and each is kept with some that follow it: the two pitches and
 * the time between them, one number, and when it was. Noise takes some
 * away and adds others and leaves the rest as they were, so the tunes with
 * several of those heard at one distance in time are the ones that may be
 * it. Whether one is, its points say: all of the loudest, from its
 * beginning to its end, laid on what is heard, and how many of them are
 * there against how many would be by chance. AcoustID's fingerprint (fingerprint.h) cannot do it: it knows a tune
 * from its beginning, and not through a room.
 */
constexpr int SNURRA_LANDMARK_RATE = 11025, SNURRA_LANDMARK_HOP = 256;

/* `mono` at SNURRA_LANDMARK_RATE, with nothing of what is above folded in. */
std::vector<float> snurra_at_landmark_rate(const std::vector<float> &mono, int rate);

/*
 * Every tune whose landmarks are kept, in the cache: one file for all of
 * them (landmarks.idx), read where it lies and not into memory, and one for each
 * learnt since (landmarks/), put into it when the next listening begins.
 */
class snurra_known_tunes {
public:
	static snurra_known_tunes &shared();
	/* Of a cache of its own, for the tests; else shared()'s. */
	explicit snurra_known_tunes(const QString &folder);
	~snurra_known_tunes();

	/* Whether `path`, as it is now, is there. */
	bool knows(const QString &path);
	/* Heard through and kept, where it is not there; false where it could
	 * not be, or was stopped. Any thread. */
	bool learn(const QString &path, const std::function<bool()> &stop = {});
	/* What has been learnt since, by any snurra, put into the one file. */
	void gather();
	int count();

	struct found_t {
		QString path;        /* empty: none of them, or not to be told */
		double at_s = 0;     /* where in it the end of what was heard is */
		double tempo = 1;    /* how much faster than it is kept */
		double pitch = 1;    /* and higher: the tempo on a turntable, 1 where it is kept */
		double from_s = 0, to_s = 0;   /* of what was heard, where it is there */
		int hits = 0, of = 0;          /* how many of its points there were heard */
		int score = 0;       /* how much likelier than chance, in nepers */
		bool sure = false;   /* beyond chance by itself; else only if found again */
	};
	/* `mono` at SNURRA_LANDMARK_RATE, three to thirty seconds. `tempo` is
	 * tried first beside its own, and the others up to 12 % off where that
	 * says nothing. */
	found_t find(const std::vector<float> &mono, double tempo = 1, const std::function<bool()> &stop = {});
	/* Every tune there is in it, one after another or mixed, the plainest
	 * first; of one recording kept in several files, one of them. */
	std::vector<found_t> find_all(const std::vector<float> &mono, double tempo = 1, const std::function<bool()> &stop = {});

	/*
	 * The tunes known that are in a file -- a DJ set, an edit of several, a
	 * part of one -- in the order they come: `path` listened to from end to
	 * end, twenty seconds at a time and every ten.
	 * One counts where two of those agree on where in it they are, or one is
	 * sure. Not the set itself, nor anything longer than a tune is, which
	 * would be another set or this one again. On threads of its own, a
	 * quarter of the cores; `told` hears how far, 0 to 1, on the caller's.
	 */
	struct part_t {
		QString path;
		double from_s = 0, to_s = 0;   /* of the file, as far as it was heard */
		double at_s = 0, tempo = 1;    /* where in it, at from_s */
		int looks = 0, score = 0;      /* how many agreed, and the best of them */
	};
	std::vector<part_t> parts_of(const QString &path, const std::function<bool()> &stop = {}, const std::function<void(double)> &told = {});
	static constexpr double LONGEST_TUNE_S = 20 * 60;

private:
	struct index_t;
	/* Which tunes are looked for: all but `except` and those longer. */
	struct among_t {
		QString except;
		double longest_s = 0;   /* 0, however long */
	};
	std::vector<found_t> find_in(const index_t &all, const std::vector<float> &mono, double tempo_given, const among_t &among, bool several, const std::function<bool()> &stop) const;
	std::shared_ptr<const index_t> index();
	QString loose(const QString &path) const;
	const QString m_folder;
	std::mutex m_lock;
	std::shared_ptr<const index_t> m_index;
	QString m_index_stamp;
	std::atomic<int> m_learnt{ 0 };
};

/*
 * What parts_of found in `set`, as its cue sheet, which snurra_read_chapters
 * reads and other programs too: beside it, or in the cache where that is
 * not allowed (beside.h) or cannot be written. Where nothing is known for a
 * while there is a track called "?". A sheet somebody else wrote is never
 * written over. Its file, empty for none.
 */
QString snurra_put_tracks(const QString &set, const std::vector<snurra_known_tunes::part_t> &parts);
/* Whether `set` has a tracklist that is not one of those. */
bool snurra_has_own_tracks(const QString &set);

#endif
