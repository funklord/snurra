#ifndef SNURRA_PEAKS_H
#define SNURRA_PEAKS_H

#include <QString>

#include <atomic>
#include <cmath>
#include <cstdint>
#include <functional>
#include <memory>
#include <thread>
#include <vector>

class snurra_bytes;
class snurra_source;

/*
 * A column of a waveform: `all` the loudest sample of either channel;
 * `low`, `mid` and `high` the loudest of the two channels' mean below
 * 250 Hz, between 250 Hz and 4 kHz, and above -- the EQ's three bands
 * (eq.h), so a low killed on the EQ is the low the waveform shows --
 * each a byte, the square root of its level times 255 (band(), level()):
 * what colours a waveform by what it sounds like (wave_style.h).
 */
struct snurra_peak {
	float all = 0;
	uint8_t low = 0, mid = 0, high = 0;
	static uint8_t band(float level) {
		return uint8_t(level <= 0 ? 0 : level >= 1 ? 255 : int(std::sqrt(level) * 255.0f + 0.5f));
	}
	static float level(uint8_t band) { return float(band) * float(band) / (255.0f * 255.0f); }
	/* The louder of two, band by band: a column standing for both. */
	static snurra_peak loudest(const snurra_peak &a, const snurra_peak &b) {
		snurra_peak made;
		made.all = a.all > b.all ? a.all : b.all;
		made.low = a.low > b.low ? a.low : b.low;
		made.mid = a.mid > b.mid ? a.mid : b.mid;
		made.high = a.high > b.high ? a.high : b.high;
		return made;
	}
	bool operator==(const snurra_peak &other) const {
		return all == other.all && low == other.low && mid == other.mid && high == other.high;
	}
};

/*
 * What a waveform draws (project.md sec 3c: a screen of tiles is a screen
 * of waveforms): a peak (above) for each of `columns` equal stretches of
 * a source at `rate`, column c covering frames [c * length /
 * columns, (c + 1) * length / columns). Read from the start in order, and
 * handed to `piece` as each read finishes some -- `first`, then the values
 * -- so a long file fills in left to right; `piece` returning false stops
 * it. A source still arriving is waited for where it stalls, and a read
 * that gives the wait up (set_interrupt) stops it there, not at the end.
 * Returns every column read.
 */
using snurra_peaks_piece = std::function<void(int first, const std::vector<snurra_peak> &values)>;
std::vector<snurra_peak> snurra_peaks_of(snurra_source &source, int64_t length, int columns,
                                         const std::function<bool(int first, const std::vector<snurra_peak> &values)> &piece,
                                         int rate = 48000);

/*
 * The same on a thread of its own, over a source of its own -- never the
 * deck's, whose reader must stay ahead of the output. `piece` is called on
 * that thread. Destroying it stops the work and waits for the thread.
 */
class snurra_peaks {
public:
	/* `audio_track`: which of the file's sound tracks, as a deck's (a
	 * stem's lane); -1 the file's own choice. `columns` may be
	 * per_second(n): n columns a second of the track, however long it
	 * turns out to be -- the deck view's scrolling waveform. */
	static constexpr int per_second(int n) { return -n; }
	snurra_peaks(const QString &source, int rate, int columns, snurra_peaks_piece piece, int audio_track = -1);

	/*
	 * From bytes of the consumer's own -- a second snurra_bytes, never the
	 * deck's, which is read from the deck's thread alone (source.h): a
	 * consumer for whom a second read is cheap (fuzzypickles, whose bytes
	 * are a local blob once fetched) hands one over, and the waveform
	 * fills in as far as they are here, waiting where they stop. `name`
	 * hints at their kind, as a deck's does.
	 */
	snurra_peaks(std::shared_ptr<snurra_bytes> bytes, const QString &name, int rate, int columns, snurra_peaks_piece piece);
	/* From a source `open` makes on the thread, given how to tell it to
	 * stop: a player's output (timeline.h), whose waveform is its whole
	 * mix (project.md sec 3f), at `rate`. */
	snurra_peaks(std::function<std::unique_ptr<snurra_source>(std::function<bool()> stopped)> open, int columns,
	             snurra_peaks_piece piece, int rate = 48000);
	~snurra_peaks();
	/* Nothing more to come: all read, or given up. */
	bool done() const { return m_done.load(std::memory_order_acquire); }

private:
	std::atomic<bool> m_done{ false };
	std::atomic<bool> m_stop{ false };
	std::thread m_thread;
};

#endif
