#include "snurra/stretch.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

constexpr int CAPACITY = 16384;   /* track frames held: a segment, its search, and room */
constexpr int C = snurra_stretch::CHANNELS;

}

snurra_stretch::snurra_stretch(int rate, std::function<bool(float *)> pull)
    : m_seq(rate * 40 / 1000), m_overlap(rate * 8 / 1000), m_seek(rate * 15 / 1000), m_pull(std::move(pull)),
      m_in(size_t(C * CAPACITY)), m_middle(size_t(C * m_overlap)), m_out(size_t(C * m_seq)),
      m_theirs(size_t(m_seek + m_overlap)), m_mine(size_t(m_overlap)) {}

void snurra_stretch::reset(int64_t frame) {
	m_in_start = frame;
	m_in_len = 0;
	m_place = double(frame);
	m_nominal = double(frame);
	m_nominal_out = double(frame);
	m_have_middle = false;
	m_searching = false;
	m_out_at = m_out_len = 0;
	m_mode = VARISPEED;
	m_shift_primed = false;
}

void snurra_stretch::go_on(int64_t frame, const snurra_stretch &before, double over) {
	reset(frame);
	m_place = m_nominal = m_nominal_out = double(frame) + over;
	m_mode = before.m_mode;
	if (m_mode == VARISPEED || !before.m_have_middle) return;
	/* What it has made and not given out, then the end it kept for its next
	 * segment: these follow one another in the track. */
	for (int j = 0; j < m_overlap; ++j) {
		const int made = before.m_out_len - before.m_out_at;
		const float *from = j < made ? before.m_out.data() + size_t(C * (before.m_out_at + j)) : before.m_middle.data() + size_t(C * std::min(j - made, m_overlap - 1));
		std::copy_n(from, C, m_middle.data() + size_t(C * j));
	}
	m_have_middle = true;
	m_searching = false;
}

bool snurra_stretch::have(int64_t until) {
	while (m_in_start + m_in_len < until) {
		if (m_in_len >= CAPACITY) drop_before(m_in_start + m_in_len - CAPACITY / 2);
		float *frame = m_in.data() + size_t(C * m_in_len);
		std::fill(frame, frame + C, 0.0f);
		if (!m_pull(frame)) return false;
		++m_in_len;
	}
	return true;
}

void snurra_stretch::drop_before(int64_t frame) {
	const int drop = int(std::clamp<int64_t>(frame - m_in_start, 0, m_in_len));
	if (drop == 0) return;
	std::memmove(m_in.data(), m_in.data() + C * drop, sizeof(float) * size_t(C * (m_in_len - drop)));
	m_in_len -= drop;
	m_in_start += drop;
}

float snurra_stretch::at(int64_t frame, int channel) const {
	const int64_t i = std::clamp<int64_t>(frame - m_in_start, 0, std::max(0, m_in_len - 1));
	return m_in_len > 0 ? m_in[size_t(C * i + channel)] : 0.0f;
}

double snurra_stretch::position() const {
	if (m_mode == VARISPEED) return m_place;
	if (m_mode == WSOLA) return m_nominal_out;
	if (!m_shift_primed) return m_nominal_out;
	return m_shift_from[1] + m_shift_at * (m_shift_from[2] - m_shift_from[1]);
}

/* WSOLA's next frame, and the track frame it is from. */
bool snurra_stretch::wsola(float *frame, double tempo, double &from) {
	if (m_out_at >= m_out_len && !step(tempo)) return false;
	std::copy_n(m_out.data() + size_t(C * m_out_at), C, frame);
	++m_out_at;
	from = m_nominal_out;
	m_nominal_out += m_out_tempo;
	/* The next segment's search, a little each frame out, done by half
	 * this one's frames: see search(). */
	if (m_have_middle && !(m_searching && m_search_next >= m_seek)) {
		const int todo = m_searching ? m_seek - m_search_next : m_seek;
		const int left = std::max(1, (m_out_len - m_out_at) / 2);
		search((todo + left - 1) / left);
	}
	return true;
}

/*
 * Scores up to `count` more offsets of the next segment's search -- from
 * m_nominal, where its first overlap best matches the last segment's end
 * (normalised cross-correlation, on the sum of the channels) -- begun
 * where it is not. False when the window is not all in yet.
 *
 * Spread over the frames out of the segment before (wsola) rather than
 * made whole when the segment is due (step): the whole is 720 offsets of
 * 384 frames, and four decks at one tempo reach theirs in the same
 * period. At a period of 480 frames that fitted;
 * at dj-box's 128, 2.67 ms, four decks with key lock rendered a period in
 * up to 3.6 ms and underran 631 times a minute (project.md {#period}).
 * The same sums in the same order, so the same segment is chosen.
 */
bool snurra_stretch::search(int count) {
	const int64_t base = int64_t(std::floor(m_nominal));
	if (!m_searching || m_search_base != base) {
		if (!m_have_middle || !have(base + m_seek + m_overlap)) return false;
		const int64_t window = base - m_in_start;
		if (window < 0 || window + m_seek + m_overlap > m_in_len) return false;
		/*
		 * The window all here: its frames summed once, and the last
		 * segment's end, rather than each read through at() -- which -Os
		 * leaves a call, clamping its index -- for every sample of every
		 * offset: key lock took 7.9 % of a core at -Os, 2.8 % at -O2
		 * (perf, 2026-11-14).
		 */
		const float *in = m_in.data() + C * window;
		for (int j = 0; j < m_seek + m_overlap; ++j) m_theirs[size_t(j)] = in[C * j] + in[C * j + 1];
		for (int j = 0; j < m_overlap; ++j) m_mine[size_t(j)] = m_middle[size_t(C * j)] + m_middle[size_t(C * j + 1)];
		m_searching = true;
		m_search_base = base;
		m_search_next = 0;
		m_search_best = 0;
		m_search_score = -1e300;
	}
	for (; count > 0 && m_search_next < m_seek; --count, ++m_search_next) {
		double cross = 0;
		double energy = 1e-9;
		const float *theirs = m_theirs.data() + m_search_next;
		for (int j = 0; j < m_overlap; ++j) {
			cross += double(m_mine[size_t(j)]) * theirs[j];
			energy += double(theirs[j]) * theirs[j];
		}
		const double score = cross / std::sqrt(energy);
		if (score > m_search_score) {
			m_search_score = score;
			m_search_best = m_search_next;
		}
	}
	return true;
}

bool snurra_stretch::next(float *frame, double tempo, bool key_lock, double pitch) {
	/* At the track's own tempo there is no tempo to lock the pitch
	 * against: read it straight, not through WSOLA (key lock is on by
	 * default since 2026-11-25). */
	if (std::abs(tempo - 1.0) < 1e-9) key_lock = false;
	const double heard = key_lock ? pitch : tempo * pitch;
	const mode_t mode = std::abs(heard - (key_lock ? 1.0 : tempo)) < 1e-9 ? (key_lock ? WSOLA : VARISPEED) : SHIFTED;
	if (mode != m_mode) {
		/* Switched: go on from where the sound is, the other way. */
		const double from = position();
		m_mode = mode;
		m_place = m_nominal = m_nominal_out = from;
		m_have_middle = false;
		m_searching = false;
		m_out_at = m_out_len = 0;
		m_shift_primed = false;
	}
	if (mode == VARISPEED) {
		const int64_t whole = int64_t(std::floor(m_place));
		const float t = float(m_place - double(whole));
		if (!have(whole + 3)) return false;
		for (int channel = 0; channel < C; ++channel) {
			const float p0 = at(whole - 1, channel);
			const float p1 = at(whole, channel);
			const float p2 = at(whole + 1, channel);
			const float p3 = at(whole + 2, channel);
			/* Catmull-Rom: through p1 at t = 0 exactly, p2 at t = 1. */
			frame[channel] = p1 + 0.5f * t * (p2 - p0 + t * (2 * p0 - 5 * p1 + 4 * p2 - p3 + t * (3 * (p1 - p2) + p3 - p0)));
		}
		m_place += tempo;
		drop_before(int64_t(std::floor(m_place)) - 2);
		return true;
	}
	if (mode == WSOLA) {
		double from = 0;
		return wsola(frame, tempo, from);
	}
	const double kept = tempo / heard;   /* WSOLA's tempo, at the pitch it keeps */
	if (!m_shift_primed) {
		/* The first frame twice behind it, so the first out is it. */
		double from = 0;
		for (int i = 1; i < 4; ++i) {
			if (!wsola(m_shift[i], kept, from)) return false;
			m_shift_from[i] = from;
		}
		std::copy_n(m_shift[1], C, m_shift[0]);
		m_shift_from[0] = m_shift_from[1];
		m_shift_at = 0;
		m_shift_primed = true;
	}
	while (m_shift_at >= 1) {
		float next_one[C];
		double from = 0;
		if (!wsola(next_one, kept, from)) return false;
		for (int i = 0; i < 3; ++i) {
			std::copy_n(m_shift[i + 1], C, m_shift[i]);
			m_shift_from[i] = m_shift_from[i + 1];
		}
		std::copy_n(next_one, C, m_shift[3]);
		m_shift_from[3] = from;
		m_shift_at -= 1;
	}
	const float t = float(m_shift_at);
	for (int channel = 0; channel < C; ++channel) {
		const float p0 = m_shift[0][channel];
		const float p1 = m_shift[1][channel];
		const float p2 = m_shift[2][channel];
		const float p3 = m_shift[3][channel];
		frame[channel] = p1 + 0.5f * t * (p2 - p0 + t * (2 * p0 - 5 * p1 + 4 * p2 - p3 + t * (3 * (p1 - p2) + p3 - p0)));
	}
	m_shift_at += heard;
	return true;
}

/*
 * One segment: from the nominal place, searched forward up to m_seek frames
 * for where its first overlap best matches the last segment's end
 * (normalised cross-correlation, on the sum of the channels); then the
 * last end crossfaded into it, its body out, and its own end kept for the
 * next. m_seq - m_overlap frames out, and the nominal place moves on by
 * that times the tempo.
 */
bool snurra_stretch::step(double tempo) {
	const int64_t base = int64_t(std::floor(m_nominal));
	if (!have(base + m_seek + m_seq)) return false;
	int best = 0;
	const int64_t window = base - m_in_start;
	if (m_have_middle && window >= 0 && window + m_seek + m_overlap <= m_in_len && search(m_seek)) {
		/* What is left of the search spread over the segment before. */
		best = m_search_best;
	} else if (m_have_middle) {
		double best_score = -1e300;
		for (int offset = 0; offset < m_seek; ++offset) {
			double cross = 0;
			double energy = 1e-9;
			for (int j = 0; j < m_overlap; ++j) {
				const float mine = m_middle[size_t(C * j)] + m_middle[size_t(C * j + 1)];
				const int64_t frame = base + offset + j;
				const float theirs = at(frame, 0) + at(frame, 1);
				cross += double(mine) * theirs;
				energy += double(theirs) * theirs;
			}
			const double score = cross / std::sqrt(energy);
			if (score > best_score) {
				best_score = score;
				best = offset;
			}
		}
	}
	const int64_t start = base + best;
	const int body = m_seq - m_overlap;
	for (int j = 0; j < body; ++j) {
		for (int channel = 0; channel < C; ++channel) {
			float value = at(start + j, channel);
			if (j < m_overlap && m_have_middle) {
				const float w = float(j) / float(m_overlap);
				value = m_middle[size_t(C * j + channel)] * (1 - w) + value * w;
			}
			m_out[size_t(C * j + channel)] = value;
		}
	}
	for (int j = 0; j < m_overlap; ++j)
		for (int channel = 0; channel < C; ++channel)
			m_middle[size_t(C * j + channel)] = at(start + body + j, channel);
	m_have_middle = true;
	m_searching = false;   /* the next segment's, from here */
	m_out_at = 0;
	m_out_len = body;
	m_out_tempo = tempo;
	m_nominal_out = m_nominal;
	m_nominal += double(body) * tempo;
	/* Kept from where the frames out stand, not from the next segment's
	 * start a segment on: a switch of way (next) goes on from position(),
	 * and with that dropped read the first frame kept again and again
	 * until it caught up -- some 32 ms held, a click, as key lock is let
	 * go at tempo 1 or a key shift is put back to 0. A few frames before
	 * it for the shift's, which lag by up to three out. */
	drop_before(int64_t(std::floor(m_nominal_out)) - 8);
	return true;
}
