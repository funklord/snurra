#ifndef SNURRA_STRETCH_H
#define SNURRA_STRETCH_H

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

/*
 * The frame at `place` among `count` stereo frames, by a windowed sinc 32
 * frames long, for a reading that moves on by `rate` a frame: above 1 it is
 * widened, so that what would fold back under the top of hearing is left
 * out. On a whole frame at 1 or under it is the frame. No allocation.
 */
void snurra_read_between(const float *stereo, size_t count, double place, double rate, float out[2]);

/*
 * A deck's tempo (project.md sec 4, key lock): track frames in, frames out
 * at `tempo` track frames per frame out. Run inside the output's callback,
 * so a tempo change is heard at once rather than after the half second a
 * reader decodes ahead -- and so it allocates nothing after construction.
 *
 * Without key lock, varispeed, as a turntable: each frame out read between
 * the track's frames by a windowed sinc 32 frames long, so the pitch moves
 * with the tempo. At tempo 1 on a whole frame that is the frame itself,
 * exactly.
 *
 * With key lock, a phase vocoder: the track's spectrum over 85 ms taken
 * every 21 ms out, a step of `tempo` times that apart in the track, and
 * each peak of it, with the bins about it, turned to follow on from the
 * phase it was last given. Where the treble rises at once, an attack, its
 * phase is taken from the track again, so the attack stays sharp. The two
 * sides are turned alike, so the picture between them holds. The pitch
 * stays; the tempo moves, heard 43 to 64 ms after it is asked, and what
 * that came to is made up over the hops after. Written
 * here, no library. It took the place of segments cut and crossfaded
 * (WSOLA), 2026-12-31: they were matched within 15 ms, less than one wave
 * of a 40 Hz bass, and of chords only one note could match
 * (project.md {#stretch-sound} has what each measured).
 *
 * A pitch of its own (`pitch`, a ratio; a DJ's key shift): the vocoder at
 * the tempo over the pitch heard, which keeps the pitch, then its frames
 * read by the same sinc at the pitch heard a frame, which raises it and
 * gives the tempo back. The pitch heard is `pitch` with key lock, the
 * tempo times it without. Where it comes to 1 the two ways above are
 * taken, as they were.
 */
class snurra_stretch {
public:
	/* A frame: the track's left and right, then a part of it carried
	 * beside it through the same spectra -- a deck's stems sent to its
	 * effects (deck.h, set_stem_fx), 0 where there is none. It is turned
	 * as the first two are, and changes nothing in them. */
	static constexpr int CHANNELS = 4;

	/* `pull` gives the track's next frame, false when there is none yet. */
	snurra_stretch(int rate, std::function<bool(float *frame)> pull);

	/* From track frame `frame`, nothing held. */
	void reset(int64_t frame);
	/*
	 * From track frame `frame` as another track's sound goes on where
	 * `before` is now, at its tempo and key (continuous play, deck.h): the
	 * next frame out `over` of a frame further. All `before` holds is
	 * taken over -- what it has made, the phases it had come to and the
	 * frames before this one -- so the sound goes on as its own would.
	 */
	void go_on(int64_t frame, const snurra_stretch &before, double over);

	/* The next frame out; false when the track has not enough in yet. */
	bool next(float *frame, double tempo, bool key_lock, double pitch = 1);

	/* The track frame the next frame out is from. */
	double position() const;

private:
	bool have(int64_t until);   /* the track in, up to frame `until` (exclusive) */
	float at(int64_t frame, int channel) const;
	void drop_before(int64_t frame);
	void sinc(const float *in, int count, double place, double rate, float *frame) const;

	const int m_size;      /* the spectrum's frames, a power of two */
	const int m_hop;       /* a quarter of them: how often one is taken */
	const int m_treble;    /* the first bin an attack is looked for in */
	std::function<bool(float *)> m_pull;

	std::vector<float> m_in;   /* track frames of CHANNELS from m_in_start, m_in_len of them */
	int64_t m_in_start = 0;
	int m_in_len = 0;

	enum mode_t { VARISPEED, VOCODER, SHIFTED };
	mode_t m_mode = VARISPEED;
	double m_place = 0;        /* varispeed: the track frame of the next frame out */

	/*
	 * The vocoder. m_made is what it has made, CHANNELS and the share of
	 * the whole made so far (1 where a frame is finished) a frame, m_size
	 * frames and a hop; the first m_hop are finished, and m_made_at is the next out.
	 * m_centre are the track frames at its start, a hop on and two on.
	 */
	void begin(double place);
	bool vocode(float *frame, double tempo, double &from);
	bool begin_work(double tempo);
	void work();
	void fill(std::vector<float> &to, int64_t centre, int side);
	void pass(std::vector<float> &data, int which) const;
	void turn();
	void put_back(std::vector<float> &from);
	double vocoder_place() const;
	std::vector<float> m_made;
	int m_made_at = 0;
	double m_centre[3] = {};
	double m_asked = 0;        /* the track frame the next out would be from, had each tempo asked been heard at once */
	bool m_begun = false;
	bool m_fresh = false;      /* its phases still to be taken from the track, there */
	int64_t m_fresh_centre = 0;
	/* The next spectrum's making, a step at a time over the hop before it
	 * is due: all at once, four decks at one tempo fall due in the same
	 * period, which at dj-box's 128 frames is 2.67 ms (project.md
	 * {#period}). */
	int m_step = -1;           /* the step to do next; -1, none begun */
	int m_steps = 0;
	double m_next_centre = 0;
	bool m_carried = false;    /* a part beside it in this window */
	int m_since_attack = 0;
	std::vector<float> m_window;
	std::vector<float> m_wave;     /* the transform's cosines and sines */
	std::vector<int> m_reversed;   /* and its order in */
	std::vector<float> m_now, m_was, m_out, m_beside, m_scratch;   /* spectra, both sides in one: left + i right */
	std::vector<float> m_power;
	std::vector<float> m_turn;     /* how far each bin is turned, a unit complex */
	std::vector<int> m_peaks;

	/* What the vocoder had made as another way took over, falling away as
	 * that rises: CHANNELS and the share, as m_made. */
	std::vector<float> m_tail;
	int m_tail_at = 0;
	int m_tail_len = 0;

	/* The pitch of its own: frames out of the vocoder, with the track
	 * frame each is from; the next out lies at m_shift_at among them. */
	std::vector<float> m_shift;
	std::vector<double> m_shift_from;
	int m_shift_len = 0;
	double m_shift_at = 0;
	bool m_shift_primed = false;
};

#endif
