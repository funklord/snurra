#ifndef SNURRA_VIDEO_H
#define SNURRA_VIDEO_H

#include <QImage>
#include <QSize>
#include <QString>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <memory>
#include <thread>
#include <vector>

class snurra_bytes;
class snurra_subtitles;

/*
 * A decoded picture as the decoder gave it, YUV, for a view that turns it
 * into colour itself -- on the graphics card (video_gl.h) -- rather than a
 * picture converted here. Planar YUV (4:2:0, 4:2:2, 4:4:4) or NV12, in
 * bytes; with `deep`, 16-bit little-endian samples -- planar 10-bit, its
 * value in the low bits, or P010, NV12's 10-bit kin, in the high ones.
 * `keep` holds the decoder's buffers for as long as this is held.
 */
struct snurra_video_planes {
	enum layout_t { planar, nv12 } layout = planar;
	bool deep = false;                      /* 16-bit samples */
	int depth = 8;                          /* bits of each sample that count */
	bool high_bits = false;                 /* P010: those bits at the top of the 16 */
	int width = 0, height = 0;              /* the luma plane's */
	int chroma_shift_x = 1, chroma_shift_y = 1;
	const uint8_t *data[3] = { nullptr, nullptr, nullptr };
	int stride[3] = { 0, 0, 0 };            /* bytes a row */
	enum matrix_t { bt601, bt709, bt2020 } matrix = bt601;
	bool full_range = false;
	int rotation = 0;                       /* degrees clockwise to be shown */
	QSize shown;                            /* its shape shown: aspect and rotation taken */
	/* Still on the graphics card where it was decoded (CUDA): `data` are
	 * the card's addresses, NV12 or P010, and `card_context` the CUDA
	 * context they are in; a view copies them on the card (video_gl.h). */
	bool on_card = false;
	void *card_context = nullptr;
	std::shared_ptr<void> keep;
};

/* A picture and the time on the track it is shown from, in microseconds. */
struct snurra_video_frame {
	QImage image;
	int64_t pts_us = INT64_MIN;   /* none */
	/* Where asked for (set_planes_wanted) and the layout allows: the
	 * picture unconverted; `image` is then made only as wide as asked. */
	std::shared_ptr<const snurra_video_planes> planes;
	bool valid() const { return pts_us != INT64_MIN; }
};

/*
 * The picture of a track (project.md sec 3b: the drawer that opens upward),
 * decoded on a thread of its own, a few frames ahead of where it is asked
 * for. Times are the track's own, from the same zero as its sound -- the
 * audio stream's start, which is what a deck counts from -- so a picture
 * asked for at the deck's heard position is the one that belongs with what
 * is heard, whatever offset the container gives the video.
 *
 * frame_at(t) is the last frame whose time is not after t: what a screen
 * shows at t. Asked for a time the frames ahead do not reach -- a seek, or
 * a jump far ahead -- the reader seeks there itself; until it arrives the
 * frame shown before is given again, never one from the future. A track
 * with no picture, or only a cover image, has no video.
 */
class snurra_video {
public:
	explicit snurra_video(const QString &path);
	/* From a host's bytes, still arriving or not (embed.h), `name` hinting
	 * at their kind: the picture waits where they stop. */
	snurra_video(std::shared_ptr<snurra_bytes> bytes, const QString &name);
	~snurra_video();

	/* Known once the reader has opened the track (on its thread); until
	 * then, and for a track without a picture, false. */
	bool has_video() const { return m_has_video.load(std::memory_order_acquire); }
	/* Whether the reader has looked, picture or none. */
	bool opened() const { return m_opened.load(std::memory_order_acquire); }
	/* The picture's length, in microseconds from the sound's zero; 0 when
	 * the file does not say. */
	int64_t length_us() const { return m_length_us.load(std::memory_order_acquire); }
	QSize size() const;

	/* Called on the reader's thread once it has opened, with or without a
	 * picture. Set it before the reader can be done: in the constructor's
	 * caller, straight away. */
	void set_on_open(std::function<void(bool has_video)> on_open);

	/* How wide the picture is shown, in device pixels: frames are made
	 * no wider (nor wider than the film), so a picture in a small drawer
	 * costs little and one full screen is sharp. 1280 until told. */
	void set_shown_width(int width);
	/* A view that draws the planes itself is showing it: frames carry
	 * them, and their picture is made only `image_width` wide -- for the
	 * drawer, the screen -- or none at 0. A layout with no planes is
	 * made at the shown width as before. `deep`: the view takes 16-bit
	 * samples too (10-bit films); `on_card`: it takes a frame decoded on
	 * the card where it is, with no picture beside it asked for. */
	void set_planes_wanted(bool wanted, int image_width, bool deep = false, bool on_card = false);

	snurra_video_frame frame_at(int64_t us);
	/* Pictures decoded so far, shown or not: what a seek cost. */
	int64_t decoded() const { return m_decoded.load(std::memory_order_relaxed); }
	/* The reader's own processor time making the frames shown -- each
	 * converted to the width shown and turned -- in ns, of its thread's
	 * clock, which another program's load hardly moves; and how many. */
	int64_t convert_ns() const { return m_convert_ns.load(std::memory_order_relaxed); }
	int64_t converted() const { return m_converted.load(std::memory_order_relaxed); }
	/* When the frame after the one shown for `us` begins, from those
	 * decoded ahead; one frame's length on, by the stream's rate, where
	 * none is decoded yet (mplayer's . steps by it). */
	int64_t next_frame_after(int64_t us) const;

	/* The subtitle streams in the file, each gathering its cues as the
	 * picture is read past them (a cue that began before a seek's key frame
	 * is not seen until read again). Known once opened. */
	std::vector<std::shared_ptr<snurra_subtitles>> subtitle_tracks() const;
	/* The stream marked to be shown (default or forced), or -1. */
	int subtitle_default() const;

private:
	void run(const QString &path, std::shared_ptr<snurra_bytes> bytes);
	bool want_seek(int64_t target) const;

	std::thread m_thread;
	mutable std::mutex m_mutex;
	std::condition_variable m_wake;
	std::deque<snurra_video_frame> m_frames;   /* in time order, ahead of the target */
	snurra_video_frame m_shown;                 /* the last given, given again while waiting */
	int64_t m_target = 0;
	std::chrono::steady_clock::time_point m_target_moved;   /* when it last changed: still, it is paused */
	int64_t m_floor = INT64_MIN;    /* every frame for a time from here on is here, or coming */
	int64_t m_newest = INT64_MIN;   /* the last frame decoded */
	bool m_ended = false;
	bool m_seeking = false;         /* decoding toward a seek's target, not there yet */
	int64_t m_seek_asked = 0;       /* that target, as asked */
	std::chrono::steady_clock::time_point m_seek_began;
	std::atomic<bool> m_stop{ false };   /* read in the read loop without the lock too */
	QSize m_size;
	int64_t m_frame_us = 40000;     /* one frame's length, from the stream's rate */
	std::function<void(bool)> m_on_open;
	std::atomic<bool> m_has_video{ false };
	std::atomic<bool> m_opened{ false };
	std::atomic<int64_t> m_length_us{ 0 };
	std::atomic<int> m_widest{ 1280 };
	std::atomic<bool> m_planes_wanted{ false };
	std::atomic<bool> m_deep_wanted{ false };
	std::atomic<bool> m_on_card_wanted{ false };
	std::atomic<int> m_image_width{ 0 };   /* with planes: how wide the picture beside them */
	std::atomic<int64_t> m_decoded{ 0 };
	std::atomic<int64_t> m_convert_ns{ 0 };
	std::atomic<int64_t> m_converted{ 0 };
	std::vector<std::shared_ptr<snurra_subtitles>> m_subtitles;
	int m_subtitle_default = -1;
};

#endif
