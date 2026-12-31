#include "snurra/stretch.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

constexpr int C = snurra_stretch::CHANNELS;
typedef float four_t __attribute__((vector_size(16)));
constexpr int MADE = C + 1;       /* a frame made: its channels and its share */
constexpr int CAPACITY = 32768;   /* track frames held */
constexpr int SHIFTS = 1024;      /* frames held for a pitch of its own */
/* What a hop makes up at most of the way the tempo asked went before the
 * vocoder followed it, a share of the hop: heard as a tempo 6 % off for some
 * tenths of a second, in pitch. */
constexpr double MADE_UP = 1.0 / 16;
constexpr float ATTACK = 0.5f;    /* the treble's rise from one spectrum to the next, against what it was */

/*
 * The sinc the frames are read by, 16 of its waves either side under a
 * Kaiser window, 512 points a wave: a tone at 10 kHz read at tempo 1.02 has
 * what it should not have 100 dB under it, where the cubic it replaced left
 * it 29 dB under (project.md {#stretch-sound}).
 */
constexpr int WAVES = 16;
constexpr int POINTS = 512;
constexpr double FASTEST = 4;     /* past this rate the kernel widens no more */

const std::vector<float> &kernel() {
	static const std::vector<float> table = [] {
		auto bessel = [](double x) {
			double sum = 1, term = 1;
			for (int k = 1; k < 40; ++k) {
				term *= (x / (2 * k)) * (x / (2 * k));
				sum += term;
			}
			return sum;
		};
		constexpr double BETA = 9.5;
		std::vector<float> made(size_t(WAVES * POINTS + 2), 0.0f);
		for (int i = 0; i < WAVES * POINTS; ++i) {
			const double x = double(i) / POINTS;
			const double across = x / WAVES;
			const double value = i == 0 ? 1.0 : i % POINTS == 0 ? 0.0 : std::sin(M_PI * x) / (M_PI * x);
			made[size_t(i)] = float(value * bessel(BETA * std::sqrt(1 - across * across)) / bessel(BETA));
		}
		return made;
	}();
	return table;
}

/* How far either side of a frame its reading reaches, at `rate`. */
int reach(double rate) { return int(std::ceil(WAVES * std::clamp(rate, 1.0, FASTEST))) + 1; }

}

void snurra_read_between(const float *stereo, size_t count, double place, double rate, float out[2]) {
	out[0] = out[1] = 0;
	if (count == 0) return;
	const int64_t last = int64_t(count) - 1, whole = int64_t(std::floor(place));
	const float *about = stereo + 2 * std::clamp<int64_t>(whole, 0, last);
	const double narrowed = 1 / std::clamp(rate, 1.0, FASTEST);
	if (place == double(whole) && narrowed == 1) {
		out[0] = about[0];
		out[1] = about[1];
		return;
	}
	const int around = reach(rate);
	const float *table = kernel().data();
	float left = 0, right = 0, weights = 0;
	for (int64_t i = whole - around + 1; i <= whole + around; ++i) {
		const double far = std::abs(double(i) - place) * narrowed * POINTS;
		const int point = int(far);
		if (point >= WAVES * POINTS) continue;
		const float between = float(far - point);
		const float weight = table[point] + between * (table[point + 1] - table[point]);
		const float *from = stereo + 2 * std::clamp<int64_t>(i, 0, last);
		left += weight * (from[0] - about[0]);
		right += weight * (from[1] - about[1]);
		weights += weight;
	}
	out[0] = about[0] + left / weights;
	out[1] = about[1] + right / weights;
}

snurra_stretch::snurra_stretch(int rate, std::function<bool(float *)> pull)
    : m_size(rate > 64000 ? 8192 : 4096), m_hop(m_size / 4), m_treble(std::max(1, int(1500.0 * m_size / std::max(1, rate)))), m_pull(std::move(pull)),
      m_in(size_t(C * CAPACITY)), m_made(size_t(MADE * (m_size + m_hop))), m_window(size_t(m_size)), m_wave(size_t(m_size)),
      m_reversed(size_t(m_size)), m_now(size_t(2 * m_size)), m_was(size_t(2 * m_size)), m_out(size_t(2 * m_size)), m_beside(size_t(2 * m_size)),
      m_scratch(size_t(2 * m_size)), m_power(size_t(m_size / 2 + 1)), m_turn(size_t(m_size + 2)), m_peaks(size_t(m_size / 2 + 1)),
      m_tail(size_t(MADE * (m_size + m_hop))), m_shift(size_t(C * SHIFTS)), m_shift_from(size_t(SHIFTS)) {
	for (int i = 0; i < m_size; ++i) m_window[size_t(i)] = float(0.5 - 0.5 * std::cos(2 * M_PI * i / m_size));
	for (int k = 0; k < m_size / 2; ++k) {
		m_wave[size_t(2 * k)] = float(std::cos(2 * M_PI * k / m_size));
		m_wave[size_t(2 * k + 1)] = float(-std::sin(2 * M_PI * k / m_size));
	}
	for (int i = 0, j = 0; i < m_size; ++i) {
		m_reversed[size_t(i)] = j;
		int bit = m_size >> 1;
		for (; bit && (j & bit); bit >>= 1) j ^= bit;
		j |= bit;
	}
	kernel();   /* made here, not in the callback */
}

void snurra_stretch::reset(int64_t frame) {
	m_in_start = frame;
	m_in_len = 0;
	m_place = double(frame);
	m_begun = false;
	m_step = -1;
	m_tail_at = m_tail_len = 0;
	m_mode = VARISPEED;
	m_shift_primed = false;
}

void snurra_stretch::go_on(int64_t frame, const snurra_stretch &before, double over) {
	reset(frame);
	m_place = double(frame) + over;
	if (before.m_size != m_size) return;
	m_mode = before.m_mode;
	const double moved = m_place - before.position();
	/* The frames before this one are the other track's. */
	const int64_t shifted = std::llround(moved);
	const int64_t start = before.m_in_start + shifted;
	if (start < frame && before.m_in_len > 0) {
		m_in_start = start;
		m_in_len = int(std::min<int64_t>(frame - start, before.m_in_len));
		std::copy_n(before.m_in.data(), size_t(C * m_in_len), m_in.data());
		/* Short of it: what is held must end where the track goes on. */
		m_in_start = frame - m_in_len;
	}
	m_tail = before.m_tail;
	m_tail_at = before.m_tail_at;
	m_tail_len = before.m_tail_len;
	if (m_mode == VARISPEED || !before.m_begun) return;
	m_made = before.m_made;
	m_made_at = before.m_made_at;
	for (int i = 0; i < 3; ++i) m_centre[i] = before.m_centre[i] + moved;
	m_asked = before.m_asked + moved;
	m_begun = true;
	m_out = before.m_out;
	m_fresh = before.m_fresh;
	m_fresh_centre = before.m_fresh_centre + shifted;
	m_since_attack = before.m_since_attack;
	if (before.m_step >= 0) {
		/* The spectrum it was making, as far as it had come. */
		m_step = before.m_step;
		m_steps = before.m_steps;
		m_next_centre = before.m_next_centre + moved;
		m_carried = before.m_carried;
		m_now = before.m_now;
		m_was = before.m_was;
		m_beside = before.m_beside;
		m_scratch = before.m_scratch;
		m_turn = before.m_turn;
	}
	if (m_mode == SHIFTED && before.m_shift_primed) {
		m_shift = before.m_shift;
		m_shift_len = before.m_shift_len;
		m_shift_at = before.m_shift_at;
		for (int i = 0; i < m_shift_len; ++i) m_shift_from[size_t(i)] = before.m_shift_from[size_t(i)] + moved;
		m_shift_primed = true;
	}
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

/* Let go only once there is much to let go of, so that what is held is
 * moved down once in thousands of frames, not at each. */
void snurra_stretch::drop_before(int64_t frame) {
	const int drop = int(std::clamp<int64_t>(frame - m_in_start, 0, m_in_len));
	if (drop < CAPACITY / 4) return;
	std::memmove(m_in.data(), m_in.data() + C * drop, sizeof(float) * size_t(C * (m_in_len - drop)));
	m_in_len -= drop;
	m_in_start += drop;
}

float snurra_stretch::at(int64_t frame, int channel) const {
	const int64_t i = std::clamp<int64_t>(frame - m_in_start, 0, std::max(0, m_in_len - 1));
	return m_in_len > 0 ? m_in[size_t(C * i + channel)] : 0.0f;
}

double snurra_stretch::vocoder_place() const {
	return m_begun ? m_centre[0] + (m_centre[1] - m_centre[0]) * double(m_made_at) / m_hop : m_place;
}

double snurra_stretch::position() const {
	if (m_mode == VARISPEED) return m_place;
	if (m_mode == VOCODER || !m_shift_primed) return vocoder_place();
	const int whole = std::clamp(int(std::floor(m_shift_at)), 0, m_shift_len - 2);
	return m_shift_from[size_t(whole)] + (m_shift_at - whole) * (m_shift_from[size_t(whole + 1)] - m_shift_from[size_t(whole)]);
}

/* The frame at `place` among `count` frames, for a reading that moves on by
 * `rate` a frame: above 1 the kernel is widened, so that what would fold
 * back under the top of hearing is left out. Before the first, them turned
 * about it, so that a line stays a line where a tempo begins to move. */
void snurra_stretch::sinc(const float *in, int count, double place, double rate, float *frame) const {
	const double narrowed = 1 / std::clamp(rate, 1.0, FASTEST);
	const int whole = int(std::floor(place));
	if (place == double(whole) && narrowed == 1 && whole >= 0 && whole < count) {
		std::copy_n(in + size_t(C * whole), C, frame);
		return;
	}
	const int around = reach(rate);
	const float *table = kernel().data();
	/* Its channels at once: -Os does not find that by itself. */
	static_assert(C == 4);
	/* What each differs from the one read about by: a sum of small things,
	 * so that rounding stays under the frame's own last bit. */
	four_t sum = {}, first, about;
	std::memcpy(&first, in, sizeof first);
	std::memcpy(&about, in + size_t(C) * size_t(std::clamp(whole, 0, count - 1)), sizeof about);
	float weights = 0;
	for (int i = whole - around + 1; i <= whole + around; ++i) {
		const double far = std::abs(double(i) - place) * narrowed * POINTS;
		const int point = int(far);
		if (point >= WAVES * POINTS) continue;
		const float between = float(far - point);
		const float weight = table[point] + between * (table[point + 1] - table[point]);
		four_t from;
		std::memcpy(&from, in + size_t(C) * size_t(std::clamp(std::abs(i), 0, count - 1)), sizeof from);
		if (i < 0) from = 2 * first - from;
		sum += weight * (from - about);
		weights += weight;
	}
	const four_t read = about + sum / weights;
	std::memcpy(frame, &read, sizeof read);
}

/*
 * The vocoder from track frame `place`: its first hops the track as it is,
 * each spectrum there a copy of the track's, so that nothing is waited for
 * and nothing jumps. Their windows summed fall away over the last two
 * hops, where the first spectrum turned takes over; what was sounding
 * before (m_tail) keeps the share it had.
 */
void snurra_stretch::begin(double place) {
	const int64_t first = std::llround(place);
	std::fill(m_made.begin(), m_made.end(), 0.0f);
	for (int i = 0; i < m_size; ++i) {
		float share = 0;
		for (int centre = 2 * m_hop; centre > i - m_size / 2; centre -= m_hop) {
			const int within = i - centre + m_size / 2;
			if (within < 0 || within >= m_size) continue;
			share += m_window[size_t(within)] * m_window[size_t(within)] / 1.5f;
		}
		float *made = m_made.data() + size_t(MADE * i);
		const float *tail = m_tail_at + i < m_tail_len ? m_tail.data() + size_t(MADE * (m_tail_at + i)) : nullptr;
		/* No more of what was than the windows leave room for. */
		const float left = tail && tail[C] > share ? share / tail[C] : 1.0f;
		const float own = tail ? std::max(0.0f, share - tail[C]) : share;
		for (int channel = 0; channel < C; ++channel) made[channel] = own * at(first + i, channel) + (tail ? left * tail[channel] : 0.0f);
		made[C] = own + (tail ? left * tail[C] : 0.0f);
	}
	m_tail_at = m_tail_len = 0;
	m_made_at = 0;
	m_begun = true;
	m_fresh = true;
	m_fresh_centre = first + 2 * m_hop;
	m_since_attack = 0;
	m_step = -1;
}

/* `side` 0, the track's two sides; 2, the part carried beside them. In the
 * transform's order. */
void snurra_stretch::fill(std::vector<float> &to, int64_t centre, int side) {
	const int64_t first = centre - m_size / 2;
	for (int i = 0; i < m_size; ++i) {
		const size_t place = size_t(2 * m_reversed[size_t(i)]);
		const float w = m_window[size_t(i)];
		to[place] = w * at(first + i, side);
		to[place + 1] = w * at(first + i, side + 1);
	}
}

/* One pass of the transform (radix 2, in place): the first is 0. Two at
 * once from the second on, which -Os does not find by itself. */
void snurra_stretch::pass(std::vector<float> &data, int which) const {
	const int half = 1 << which;
	const int stride = m_size / (2 * half);
	float *a = data.data();
	const float *wave = m_wave.data();
	if (half == 1) {
		for (int i = 0; i < 2 * m_size; i += 4) {
			const float real = a[i + 2], imaginary = a[i + 3];
			a[i + 2] = a[i] - real;
			a[i + 3] = a[i + 1] - imaginary;
			a[i] += real;
			a[i + 1] += imaginary;
		}
		return;
	}
	for (int k = 0; k < half; k += 2) {
		const float *w = wave + 2 * k * stride, *x = w + 2 * stride;
		const four_t c = { w[0], w[0], x[0], x[0] }, s = { -w[1], w[1], -x[1], x[1] };
		for (int from = k; from < m_size; from += 2 * half) {
			four_t one, other;
			std::memcpy(&one, a + 2 * from, sizeof one);
			std::memcpy(&other, a + 2 * (from + half), sizeof other);
			const four_t turned = other * c + __builtin_shufflevector(other, other, 1, 0, 3, 2) * s;
			const four_t up = one + turned, down = one - turned;
			std::memcpy(a + 2 * from, &up, sizeof up);
			std::memcpy(a + 2 * (from + half), &down, sizeof down);
		}
	}
}

/*
 * How far each bin of m_now is turned: a peak by as much as takes it on
 * from the phase last given it (m_out), counted over one hop of the track
 * (m_was to m_now), and the bins down to the dip on either side with it.
 * Both sides of the sound are in one spectrum, left + i right, so what a
 * side holds at bin k is in k and in its mirror; the power and the turn are
 * the two sides' together.
 */
void snurra_stretch::turn() {
	const int top = m_size / 2;
	const float *now = m_now.data(), *was = m_was.data(), *out = m_out.data();
	float risen = 0, before = 1e-9f;
	for (int k = 0; k <= top; ++k) {
		const int mirror = (m_size - k) % m_size;
		m_power[size_t(k)] = now[2 * k] * now[2 * k] + now[2 * k + 1] * now[2 * k + 1] + now[2 * mirror] * now[2 * mirror] + now[2 * mirror + 1] * now[2 * mirror + 1];
		if (k < m_treble) continue;
		const float old = std::sqrt(was[2 * k] * was[2 * k] + was[2 * k + 1] * was[2 * k + 1] + was[2 * mirror] * was[2 * mirror] + was[2 * mirror + 1] * was[2 * mirror + 1]);
		risen += std::max(0.0f, std::sqrt(m_power[size_t(k)]) - old);
		before += old;
	}
	int peaks = 0;
	for (int k = 1; k < top; ++k) {
		const float here = m_power[size_t(k)];
		if (here > m_power[size_t(k - 1)] && here >= m_power[size_t(k + 1)] && (k < 2 || here > m_power[size_t(k - 2)]) && (k + 2 > top || here >= m_power[size_t(k + 2)]))
			m_peaks[size_t(peaks++)] = k;
	}
	if (peaks == 0) m_peaks[size_t(peaks++)] = 1;
	int from = 0;
	for (int i = 0; i < peaks; ++i) {
		const int peak = m_peaks[size_t(i)];
		int to = top + 1;
		if (i + 1 < peaks) {
			to = peak;
			for (int k = peak; k <= m_peaks[size_t(i + 1)]; ++k)
				if (m_power[size_t(k)] < m_power[size_t(to)]) to = k;
		}
		float real = 0, imaginary = 0;
		for (int k = std::max(1, peak - 1); k <= std::min(top - 1, peak + 1); ++k) {
			const float *y = out + 2 * k, *p = was + 2 * k;
			const float *y_mirror = out + 2 * (m_size - k), *p_mirror = was + 2 * (m_size - k);
			real += y[0] * p[0] + y[1] * p[1] + y_mirror[0] * p_mirror[0] + y_mirror[1] * p_mirror[1];
			imaginary += y[1] * p[0] - y[0] * p[1] + y_mirror[0] * p_mirror[1] - y_mirror[1] * p_mirror[0];
		}
		const float size = std::sqrt(real * real + imaginary * imaginary);
		if (size > 1e-20f) {
			real /= size;
			imaginary /= size;
		} else {
			real = 1;
			imaginary = 0;
		}
		for (int k = from; k < to; ++k) {
			m_turn[size_t(2 * k)] = real;
			m_turn[size_t(2 * k + 1)] = imaginary;
		}
		from = to;
	}
	++m_since_attack;
	if (risen > ATTACK * before && m_since_attack > 3) {
		m_since_attack = 0;
		for (int k = m_treble; k <= top; ++k) {
			m_turn[size_t(2 * k)] = 1;
			m_turn[size_t(2 * k + 1)] = 0;
		}
	}
	for (int k : { 0, top }) {
		m_turn[size_t(2 * k)] = 1;
		m_turn[size_t(2 * k + 1)] = 0;
	}
}

/* `from` turned, in place, and put in m_scratch ready to be transformed
 * back: as its conjugate, by the same transform. */
void snurra_stretch::put_back(std::vector<float> &from) {
	auto one = [&](int k, float c, float s) {
		float *v = from.data() + 2 * k;
		const float real = v[0] * c - v[1] * s;
		const float imaginary = v[0] * s + v[1] * c;
		v[0] = real;
		v[1] = imaginary;
		const size_t to = size_t(2 * m_reversed[size_t(k)]);
		m_scratch[to] = real;
		m_scratch[to + 1] = -imaginary;
	};
	for (int k = 0; k <= m_size / 2; ++k) {
		const float c = m_turn[size_t(2 * k)], s = m_turn[size_t(2 * k + 1)];
		one(k, c, s);
		if (k > 0 && k < m_size / 2) one(m_size - k, c, -s);
	}
}

/* The next spectrum begun: the track in for it, and its steps counted.
 * False while the track is not in. */
bool snurra_stretch::begin_work(double tempo) {
	/* Its middle is three hops into what is made, two of them made before
	 * a tempo asked since. Without what those came to being made up, a
	 * bend's last tenths of a second went on past its end, and a sync left
	 * the beats 5 to 7 ms apart. */
	double owed = m_asked + tempo * (3 * m_hop - m_made_at) - (m_centre[2] + tempo * m_hop);
	if (std::abs(owed) < 1e-6) owed = 0;
	const double most = m_hop * std::min(MADE_UP, std::abs(tempo) / 2);
	const double centre = m_centre[2] + tempo * m_hop + std::clamp(owed, -most, most);
	const int64_t whole = std::llround(centre);
	if (!have(whole + m_size / 2)) return false;
	m_next_centre = centre;
	m_carried = false;
	for (int64_t frame = std::max(m_in_start, whole - m_size / 2); frame < whole + m_size / 2 && !m_carried; ++frame) {
		const float *v = m_in.data() + size_t(C * (frame - m_in_start));
		m_carried = v[2] != 0 || v[3] != 0;
	}
	int passes = 0;
	while ((1 << passes) < m_size) ++passes;
	/* Four transforms and the turn -- the last given, now, a hop before,
	 * and back -- and two for the part beside. */
	m_steps = 4 * (passes + 1) + 2 + (m_carried ? 2 * (passes + 1) + 1 : 0);
	m_step = m_fresh ? 0 : passes + 1;
	return true;
}

/* The next of its steps. */
void snurra_stretch::work() {
	int passes = 0;
	while ((1 << passes) < m_size) ++passes;
	const int each = passes + 1;
	const int64_t now = std::llround(m_next_centre);
	int step = m_step++;
	/* A transform of the track there, the first of its steps the fill. */
	auto forward = [&](std::vector<float> &to, int64_t centre, int side) {
		if (step == 0) fill(to, centre, side);
		else pass(to, step - 1);
	};
	/* Back in time, windowed again, onto what is made: its middle is a hop
	 * past the last one's. */
	auto back = [&](std::vector<float> &from, int side) {
		if (step == 0) return put_back(from);
		if (step <= passes) return pass(m_scratch, step - 1);
		const float whole = 1.0f / (1.5f * float(m_size));
		for (int i = 0; i < m_size; ++i) {
			float *made = m_made.data() + size_t(MADE * (m_hop + i));
			const float w = m_window[size_t(i)];
			made[side] += m_scratch[size_t(2 * i)] * w * whole;
			made[side + 1] -= m_scratch[size_t(2 * i + 1)] * w * whole;
			if (side == 0) made[C] += w * w / 1.5f;
		}
	};
	if (step < each) return forward(m_out, m_fresh_centre, 0);
	step -= each;
	if (step < each) return forward(m_now, now, 0);
	step -= each;
	if (step < each) return forward(m_was, now - m_hop, 0);
	step -= each;
	if (step == 0) return turn();
	--step;
	if (step <= each) {
		back(m_now, 0);
		if (step == each) {
			std::swap(m_now, m_out);   /* as given: what the next goes on from */
			m_fresh = false;
		}
		return;
	}
	step -= each + 1;
	if (step < each) return forward(m_beside, now, 2);
	step -= each;
	back(m_beside, 2);
}

/* The vocoder's next frame, and the track frame it is from. */
bool snurra_stretch::vocode(float *frame, double tempo, double &from) {
	if (!m_begun) {
		if (!have(std::llround(m_place) + m_size)) return false;
		begin(m_place);
		m_asked = m_place;
		for (int i = 0; i < 3; ++i) m_centre[i] = m_place + i * tempo * m_hop;
	}
	if (m_made_at >= m_hop) {
		if (m_step < 0 && !begin_work(tempo)) return false;
		while (m_step < m_steps) work();
		m_step = -1;
		std::memmove(m_made.data(), m_made.data() + MADE * m_hop, sizeof(float) * size_t(MADE * m_size));
		std::fill(m_made.begin() + MADE * m_size, m_made.end(), 0.0f);
		m_centre[0] = m_centre[1];
		m_centre[1] = m_centre[2];
		m_centre[2] = m_next_centre;
		m_made_at = 0;
		/* The spectrum a hop before the next is the furthest back read. */
		drop_before(int64_t(std::floor(m_centre[0])) - m_hop - m_size / 2 - 1);
	}
	std::copy_n(m_made.data() + size_t(MADE * m_made_at), C, frame);
	from = vocoder_place();
	++m_made_at;
	m_asked += tempo;
	/* The next spectrum's work, done by three quarters of this hop. */
	if (m_step < 0) begin_work(tempo);
	if (m_step >= 0) {
		const int due = int(std::min<int64_t>(m_steps, int64_t(m_steps) * m_made_at * 4 / (3 * m_hop) + 1));
		while (m_step < due) work();
	}
	return true;
}

bool snurra_stretch::next(float *frame, double tempo, bool key_lock, double pitch) {
	/* At the track's own tempo there is no tempo to lock the pitch
	 * against: read it straight, not through the vocoder (key lock is on
	 * by default since 2026-11-25). */
	if (std::abs(tempo - 1.0) < 1e-9) key_lock = false;
	const double heard = key_lock ? pitch : tempo * pitch;
	const mode_t mode = std::abs(heard - (key_lock ? 1.0 : tempo)) < 1e-9 ? (key_lock ? VOCODER : VARISPEED) : SHIFTED;
	if (mode != m_mode) {
		/* Switched: go on from where the sound is, the other way. The
		 * vocoder itself goes on where both ways are read from it. */
		const double from = position();
		m_place = from;
		if (mode == VARISPEED) {
			if (m_mode == VOCODER && m_begun) {
				/* What it had made, falling away under what comes. */
				m_tail_at = 0;
				m_tail_len = m_size + m_hop - m_made_at;
				std::copy_n(m_made.data() + size_t(MADE * m_made_at), size_t(MADE * m_tail_len), m_tail.data());
			}
			m_begun = false;
			m_step = -1;
		} else if (mode == SHIFTED) {
			m_tail_at = m_tail_len = 0;   /* at another pitch */
		}
		m_mode = mode;
		m_shift_primed = false;
	}
	if (mode == VARISPEED) {
		const int around = reach(tempo);
		if (!have(int64_t(std::floor(m_place)) + around + 1)) return false;
		sinc(m_in.data(), m_in_len, m_place - double(m_in_start), tempo, frame);
		if (m_tail_at < m_tail_len) {
			const float *tail = m_tail.data() + size_t(MADE * m_tail_at++);
			for (int channel = 0; channel < C; ++channel) frame[channel] = tail[channel] + std::max(0.0f, 1 - tail[C]) * frame[channel];
		}
		m_place += tempo;
		/* A spectrum's length kept behind, for the vocoder to start from. */
		drop_before(int64_t(std::floor(m_place)) - m_size);
		return true;
	}
	double from = 0;
	if (mode == VOCODER) return vocode(frame, tempo, from);

	const double kept = tempo / heard;   /* the vocoder's tempo, at the pitch it keeps */
	const int around = reach(heard);
	if (!m_shift_primed) {
		float first[C];
		if (!vocode(first, kept, from)) return false;
		/* Held behind it too, for the kernel's one side. */
		m_shift_len = reach(FASTEST);
		for (int i = 0; i < m_shift_len; ++i) {
			std::copy_n(first, C, m_shift.data() + size_t(C * i));
			m_shift_from[size_t(i)] = from;
		}
		m_shift_at = m_shift_len - 1;
		m_shift_primed = true;
	}
	while (int(std::floor(m_shift_at)) + around >= m_shift_len) {
		if (m_shift_len >= SHIFTS) {
			const int drop = std::max(1, int(std::floor(m_shift_at)) - reach(FASTEST));
			std::memmove(m_shift.data(), m_shift.data() + C * drop, sizeof(float) * size_t(C * (m_shift_len - drop)));
			std::memmove(m_shift_from.data(), m_shift_from.data() + drop, sizeof(double) * size_t(m_shift_len - drop));
			m_shift_len -= drop;
			m_shift_at -= drop;
		}
		if (!vocode(m_shift.data() + size_t(C * m_shift_len), kept, from)) return false;
		m_shift_from[size_t(m_shift_len++)] = from;
	}
	sinc(m_shift.data(), m_shift_len, m_shift_at, heard, frame);
	m_shift_at += heard;
	return true;
}
