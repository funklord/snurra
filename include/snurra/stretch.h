#ifndef SNURRA_STRETCH_H
#define SNURRA_STRETCH_H

#include <cstdint>
#include <functional>
#include <vector>

/*
 * A deck's tempo (project.md sec 4, key lock): track frames in, frames out
 * at `tempo` track frames per frame out. Run inside the output's callback,
 * so a tempo change is heard at once rather than after the half second a
 * reader decodes ahead -- and so it allocates nothing after construction.
 *
 * Without key lock, varispeed, as a turntable: each frame out read between
 * the track's frames by a cubic, so the pitch moves with the tempo. At
 * tempo 1 on a whole frame that cubic is the frame itself, exactly.
 *
 * With key lock, WSOLA -- SoundTouch's method, which Mixxx uses for its
 * cheaper key lock: segments of 40 ms are taken from the track a step of
 * `tempo` times the step out apart, each placed, within 15 ms, where its
 * first 8 ms best match the end of the last, and the two crossfaded there.
 * The pitch stays; the tempo moves. Written here, no library.
 *
 * A pitch of its own (`pitch`, a ratio; a DJ's key shift): WSOLA at the
 * tempo over the pitch heard, which keeps the pitch, then its frames read
 * by the same cubic at the pitch heard a frame, which raises it and gives
 * the tempo back. The pitch heard is `pitch` with key lock, the tempo
 * times it without. Where it comes to 1 the two ways above are taken, as
 * they were.
 */
class snurra_stretch {
public:
	/* A frame: the track's left and right, then a part of it carried
	 * beside it through the same segments -- a deck's stems sent to its
	 * effects (deck.h, set_stem_fx), 0 where there is none. The search
	 * reads the first two alone, so the part changes nothing chosen. */
	static constexpr int CHANNELS = 4;

	/* `pull` gives the track's next frame, false when there is none yet. */
	snurra_stretch(int rate, std::function<bool(float *frame)> pull);

	/* From track frame `frame`, nothing held. */
	void reset(int64_t frame);
	/*
	 * From track frame `frame` as another track's sound goes on where
	 * `before` is now, at its tempo and key (continuous play, deck.h): the
	 * next frame out `over` of a frame further, and with key lock the first
	 * segment placed where it best meets what `before` was about to play,
	 * and crossed into from it, as `before`'s own next would have been.
	 */
	void go_on(int64_t frame, const snurra_stretch &before, double over);

	/* The next frame out; false when the track has not enough in yet. */
	bool next(float *frame, double tempo, bool key_lock, double pitch = 1);

	/* The track frame the next frame out is from. */
	double position() const;

private:
	bool have(int64_t until);   /* the track in, up to frame `until` (exclusive) */
	float at(int64_t frame, int channel) const;
	bool step(double tempo);    /* one WSOLA segment into the queue out */
	void drop_before(int64_t frame);

	int m_seq;
	int m_overlap;
	int m_seek;
	std::function<bool(float *)> m_pull;

	std::vector<float> m_in;   /* track frames of CHANNELS from m_in_start, m_in_len of them */
	int64_t m_in_start = 0;
	int m_in_len = 0;

	double m_place = 0;        /* varispeed: the track frame of the next frame out */

	double m_nominal = 0;      /* WSOLA: where the next segment is taken from, before its search */
	double m_nominal_out = 0;  /* and the track frame of the next frame out of the queue */
	std::vector<float> m_middle;   /* the last segment's last overlap, CHANNELS a frame */
	bool m_have_middle = false;
	std::vector<float> m_out;      /* frames out of the last segment, CHANNELS a frame */
	std::vector<float> m_theirs;   /* the search window, its channels summed */
	std::vector<float> m_mine;     /* the last segment's end, its channels summed */
	int m_out_at = 0;
	int m_out_len = 0;
	double m_out_tempo = 1;

	/* The pitch of its own: the last four frames out of WSOLA,
	 * with the track frame each is from; the next frame out lies at
	 * m_shift_at between the second and the third. */
	enum mode_t { VARISPEED, WSOLA, SHIFTED };
	mode_t m_mode = VARISPEED;
	float m_shift[4][CHANNELS] = {};
	double m_shift_from[4] = {};
	double m_shift_at = 0;
	bool m_shift_primed = false;
	bool wsola(float *frame, double tempo, double &from);

	/* The next segment's search, begun and spread over the frames out
	 * before it (search, stretch.cpp): from m_search_base, the offset to
	 * score next, and the best so far. */
	bool search(int count);
	bool m_searching = false;
	int64_t m_search_base = 0;
	int m_search_next = 0;
	int m_search_best = 0;
	double m_search_score = 0;
};

#endif
