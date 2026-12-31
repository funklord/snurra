#ifndef SNURRA_SCANNER_H
#define SNURRA_SCANNER_H

#include <QObject>
#include <QSet>
#include <QStringList>

#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

#include "snurra/scan.h"

/*
 * The scans run in the background (project.md #scans): a thread of its own
 * for the quick ones, so what is looked at fills in at once whatever the
 * slow ones are at, and a few, behind everything else on the machine, for
 * those in full. One for the process. What is made is kept as it is made,
 * and said; quick and full may work on one tune at once, the better kept.
 */
class snurra_scanner : public QObject {
	Q_OBJECT
public:
	static snurra_scanner &shared();
	~snurra_scanner() override;

	/* Quickly, these before any asked before: what is in sight now. Those
	 * with all a quick scan gives are passed over. */
	void glance(const QStringList &paths);
	/* In full, after those asked before: every step not asked_only, or
	 * `wanted` and all they take from (scan.h). */
	void scan(const QStringList &paths, const QStringList &wanted = {});
	/*
	 * `name` of `path` (scan.h) found again at a person's word, before
	 * all else asked, however good what is there -- a grid set by hand and
	 * one refused too -- which is kept where it cannot be found again.
	 * And what was found said to be wrong, or right after all: it is not
	 * gone by any more, nor found so again (snurra_refuse_scan), and what
	 * was made of it is made again. False where there is nothing to refuse.
	 */
	void again(const QString &path, const QString &name);
	bool refuse(const QString &path, const QString &name, bool wrong);
	/* Whether `name` can be found here at all: no stems without Demucs. */
	static bool can(const QString &name);
	/* In full before anything else asked: the tunes on the decks. */
	void first(const QStringList &paths);
	/*
	 * Ahead, behind everything asked: a whole library in full, all but
	 * what is asked for by name (the holder, 2026-12-18: "we run the
	 * heavy one on the library in advance"); and after all of those, last,
	 * each one's lyrics heard by Whisper where it has none ("Whisper
	 * probably should run last on every track"), one at a time and only
	 * while quiet() says nothing is playing. The vocals are separated for
	 * that alone and not kept: stems of every tune would be terabytes.
	 * Where scan/ahead or scan/lyrics_ahead are off, not those.
	 */
	void ahead(const QStringList &paths);
	static bool ahead_on();
	/* Whether what is in sight and what is put on a deck are scanned
	 * unasked (scan/quick): not on a phone, unless told to. */
	static bool quick_on();
	static bool lyrics_ahead_on();
	/*
	 * Last of all, behind the lyrics: `path` separated again, its stems
	 * out of date -- of an older version, or of its sound as it was --
	 * and `stale` removed only once the new are kept (separate.h, sweep).
	 * One at a time, only while quiet() and not paused, and only where
	 * remake_on(): on the desktop, not on a phone.
	 */
	void remake_stems(const QString &path, const QStringList &stale);
	static bool remake_on();
	int remakes_left() const;
	/* `names` of `path` found by another than this: the beats and key by a
	 * deck it was put on, or set there by hand. Kept already; said on, so
	 * that a list shows it (made()). From any thread. */
	void found_elsewhere(const QString &path, const QStringList &names);
	/* Whether nothing plays now, asked of the program; true if none says. */
	void set_quiet(std::function<bool()> quiet);
	/* How many lyrics are still to be heard ahead. */
	int lyrics_left() const;
	/* No more of those in full; what is being made is given up. */
	void stop_scans();
	/* Paused, all of it, the tunes being scanned given up and put back
	 * first in their lanes; or going on (app_state.h: behind, with
	 * nothing playing, nobody waits for it). */
	void set_paused(bool paused);
	bool paused() const { return m_paused.load(); }
	/* Everything given up and its threads ended, for good. */
	void stop();
	/* How many are still to be done in full. */
	int left() const;

signals:
	/* `name` of `path` was found again or refused at a person's word: who
	 * goes by it looks again. As made(), from any thread. */
	void corrected(const QString &path, const QString &name);
	/* `names` of `path` have been made, or made better. From a thread of
	 * the scanner's: connect as any other, and it comes in your own. */
	void made(const QString &path, const QStringList &names);
	/* One done in full, `left` still to do; and 0 left, all. */
	void scanned(const QString &path, int left);

private:
	struct job_t {
		QString path;
		QStringList wanted;
		QStringList anew;   /* of those, made whatever is kept */
	};
	snurra_scanner();
	void glancing();
	void scanning();
	void hearing_lyrics();
	void remaking();
	void start_full();
	bool quiet() const;
	void keep(const QString &path, const snurra_scans &known, const QStringList &names, const QStringList &anew = {});

	mutable std::mutex m_lock;
	std::condition_variable m_wake;
	std::vector<QString> m_glances;   /* the last is next */
	QSet<QString> m_glanced;          /* asked this run, so a list shown again is not */
	std::vector<job_t> m_jobs;        /* the first is next */
	std::vector<QString> m_ahead;     /* the first is next, after every job */
	QSet<QString> m_ahead_asked;      /* this run, so a library shown again is not asked again */
	std::vector<QString> m_lyrics;    /* scanned ahead, their words to hear, the first next */
	struct remake_t {
		QString path;
		QStringList stale;
	};
	std::vector<remake_t> m_remakes;   /* the first is next, after everything else */
	std::function<bool()> m_quiet;
	bool m_lyrics_started = false, m_remaking_started = false;
	int m_ahead_busy = 0;   /* tunes ahead being scanned now */
	int m_busy = 0;
	std::atomic<bool> m_stop{ false };
	std::atomic<bool> m_paused{ false };
	std::atomic<uint64_t> m_batch{ 0 };   /* raised by stop_scans */
	std::mutex m_keeping;
	std::vector<std::thread> m_threads;
	bool m_full_started = false, m_quick_started = false;
};

#endif
