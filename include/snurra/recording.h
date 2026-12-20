#ifndef SNURRA_RECORDING_H
#define SNURRA_RECORDING_H

#include <QString>

#include <atomic>
#include <cstdint>
#include <mutex>
#include <thread>
#include <vector>

#include "snurra/flac_file.h"

/*
 * The main output as it is played, into a FLAC file (the holder,
 * 2026-12-10: "add the record button for the main output"): what a render
 * (render.h) cannot hold, since nothing writes it down -- pads, scratches,
 * loops, a filter swept. An engine's (engine.h), fed by its callback the
 * very samples it sends out; they wait in a ring of ten seconds for a
 * thread that writes them, so a disk that is slow is never heard.
 *
 * The file is written as it comes: cut off -- the program gone, the
 * machine -- what there is of it plays.
 */
class snurra_recording {
public:
	explicit snurra_recording(int rate);
	~snurra_recording();

	/* Begins `path`, made now, so one that cannot be is said now: false,
	 * with the reason in error(). One at a time. */
	bool start(const QString &path);
	/* Ends it, and waits for the last of it to be written -- a moment.
	 * False where it was not all written: why in error(). What was
	 * stays, whatever came of it. */
	bool stop();

	/* ---- any thread ---- */
	/* Until stopped; also once it has failed, which failed() says, so
	 * whoever shows it can tell. */
	bool going() const { return m_going.load(std::memory_order_acquire); }
	bool failed() const { return m_failed.load(std::memory_order_acquire); }
	/* Frames heard into it so far, and those lost to a full ring. */
	int64_t frames() const { return m_taken.load(std::memory_order_relaxed); }
	int64_t lost() const { return m_lost.load(std::memory_order_relaxed); }
	QString path() const { return m_path; }   /* the last one's, after it too */
	QString error() const;

	/* Paused with what it records (the holder, 2026-12-19: space pauses
	 * "all playback, metering etc."): silence is left out until something
	 * sounds again, so the file has no gap where the pause was. */
	void hold() { m_held.store(true, std::memory_order_release); }

	/* ---- the callback ---- */
	void put(const float *sound, int frames);

private:
	void write_on();
	const int m_rate;
	QString m_path;
	std::vector<float> m_ring;   /* made at the first start, kept since the callback may hold it */
	const int64_t m_room;        /* frames of it */
	std::atomic<bool> m_open{ false };   /* the callback's leave to put */
	std::atomic<bool> m_going{ false };
	std::atomic<bool> m_failed{ false };
	std::atomic<bool> m_end{ false };
	std::atomic<bool> m_held{ false };
	std::atomic<int64_t> m_put{ 0 }, m_got{ 0 };   /* frames ever, in and out of the ring */
	std::atomic<int64_t> m_taken{ 0 }, m_lost{ 0 };
	std::thread m_writer;
	snurra_flac_file m_file;     /* the writer's, while it runs */
	mutable std::mutex m_error_mutex;
	QString m_error;
};

#endif
