#include "snurra/beats.h"
#include "snurra/meter.h"

#include <QCryptographicHash>
#include <QHash>
#include <QLoggingCategory>
#include <QDir>
#include <QFileInfo>
#include <QMutex>
#include <QScopeGuard>
#include <QSettings>
#include <QStandardPaths>

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <memory>
#include <mutex>
#include <optional>
#include <vector>

#include "snurra/source.h"
#include "snurra/store.h"
#include "snurra/app_state.h"
#include "snurra/key_net.h"

Q_LOGGING_CATEGORY(beats_log, "snurra.beats", QtInfoMsg)

namespace {

constexpr int WINDOW = 1024;   /* frames an analysis looks at */
constexpr int HOP = 512;       /* and how far the next one is */
constexpr double SLOWEST = 70;
constexpr double FASTEST = 180;
constexpr double LIKELIEST = 120;   /* the prior's centre, BPM */
constexpr double PRIOR_WIDTH = 0.9; /* in octaves, one standard deviation */
/* A fold's peak over its mean, for a beat to count. Measured on made
 * signals: beats 17 to 24; white noise 1.4, a steady tone 2.4, hits at
 * random times 3.3 -- the best of many periods and phases searched, so
 * chance alone climbs above 1. */
constexpr double CLEAR = 6;
/* Onset strength a beat line, on average, for a beat to count. Measured:
 * made drums 1640 to 1770; a steady tone through AAC 6.3, MP3 4.8, Opus
 * 0.7; white noise 7. In log magnitude a rise is relative, so a quiet
 * track's beats score near a loud one's. */
constexpr double AUDIBLE = 50;
/* At half the tempo, the weaker of a beat's two lines under this share of
 * the stronger: the lines alternate strong and weak, and the strong ones
 * are the beat -- kick and snare on the quarters, hats alone between. */
constexpr double ALTERNATING = 0.5;
/* The range's edges, for the checks of a tempo against its double, half
 * or two thirds: a hair wide, since a tempo of exactly 70 or 180 is
 * measured a hundredth either side of it -- 70 BPM was read as 140 and
 * 180 as 120 (the bench, 2026-12-24) for want of it. No wider: at 2 % a
 * track Mixxx reads at 138 was halved to 68.99, out of the range. */
constexpr double EDGE = 1.001;
/* The line between two beats carries a beat of its own -- a snare
 * between kicks -- where in some band below 3.5 kHz it rises this many
 * times as far as the line it follows does there (OWN_BAND), that band
 * holding at least BAND_SHARE of what the five bands rise on both lines.
 * A hat between kicks rises in none: what it has below 3.5 kHz is less
 * than a kick's click. Measured on the bench's made drums, 70 to 180 BPM
 * (2026-12-24): a snare between kicks 1.31 to 1.46 of the kick's line in
 * the bands from 600 Hz to 3.5 kHz, a hat between beats 0.54 to 0.59 --
 * so more than the beat's line, the plain meaning, between the two. */
constexpr double OWN_BAND = 1.0;
constexpr double BAND_SHARE = 0.1;
/* At drum and bass's tempo, a kick every other time is enough
 * (#tempo-octave): its two-step has the snare on beats 2 and 4 and the
 * kick on 1 and the and of 3, so folded at half the tempo, where the
 * strongest line is the snare's, the line between has the kick only
 * every other time -- 0.58 to 2.1 of the snare line's rise in a band
 * under 250 Hz in the six of the holder's drum and bass tracks read at
 * their half (2026-12-25), where the rule above wants more than all of
 * it. Only where twice the tempo is from DNB_SLOWEST: breaks at 142 and
 * 163 have the same kicks between and the holder hears them slow
 * ("Vocoder Wave", "Beats Of Burden"); hip-hop at 90 has them too
 * (Wu-Tang's "C.R.E.A.M.", 0.52 to 0.82) and keeps its tempo only as its
 * double's fold is not clear (3.2 to 5.5, under CLEAR). And only in the
 * kick's bands, where a hat between has nothing (the bench's, 0.003 at
 * most). */
constexpr double DNB_SLOWEST = 168;
constexpr double DNB_KICK = 0.5;
constexpr double DNB_SHARE = 0.05;
constexpr size_t KICK_BANDS = 2;   /* up to 250 Hz */
/* The correlation with a key's profile under which no key is given: a
 * margin over what has none -- noise 0.27, a kick with a click 0.33, a
 * bare 55 Hz kick 0.40. Not higher: on the holder's tracks against
 * Mixxx (2026-11-13) the fit did not foretell agreement, those under
 * 0.5 agreeing as often as those over it, half. */
constexpr double KEY_FIT = 0.45;

/* |c|: a square root, where std::abs is hypotf, guarding against an
 * overflow no sample of sound can reach. */
inline float magnitude(const std::complex<float> &c) {
	return std::sqrt(c.real() * c.real() + c.imag() * c.imag());
}

/* In place, radix 2; `data` a power of two long. */
void fft(std::vector<std::complex<float>> &data) {
	const size_t n = data.size();
	for (size_t i = 1, j = 0; i < n; ++i) {
		size_t bit = n >> 1;
		for (; j & bit; bit >>= 1) j ^= bit;
		j ^= bit;
		if (i < j) std::swap(data[i], data[j]);
	}
	for (size_t length = 2; length <= n; length <<= 1) {
		const double angle = -2 * M_PI / double(length);
		const std::complex<float> step(float(std::cos(angle)), float(std::sin(angle)));
		for (size_t i = 0; i < n; i += length) {
			std::complex<float> turn(1, 0);
			for (size_t k = 0; k < length / 2; ++k) {
				const std::complex<float> even = data[i + k];
				/* The product written out: std::complex's operator* is
				 * C99's, which -Os leaves a call to libgcc's __mulsc3 for
				 * its infinities and NaNs -- 44 % of an analysis's time
				 * (perf, 2026-11-14), where none can arise. */
				const std::complex<float> b = data[i + k + length / 2];
				const std::complex<float> odd(b.real() * turn.real() - b.imag() * turn.imag(),
				                              b.real() * turn.imag() + b.imag() * turn.real());
				data[i + k] = even + odd;
				data[i + k + length / 2] = even - odd;
				turn = std::complex<float>(turn.real() * step.real() - turn.imag() * step.imag(),
				                           turn.real() * step.imag() + turn.imag() * step.real());
			}
		}
	}
}

/* Less the local mean (a third of a second each side), never below zero:
 * what stands out. */
std::vector<float> standing_out(const std::vector<float> &flux) {
	std::vector<float> strength(flux.size(), 0.0f);
	constexpr size_t AROUND = 16;
	std::vector<double> prefix(flux.size() + 1, 0.0);
	for (size_t i = 0; i < flux.size(); ++i) prefix[i + 1] = prefix[i] + flux[i];
	for (size_t i = 0; i < flux.size(); ++i) {
		const size_t low = i >= AROUND ? i - AROUND : 0;
		const size_t high = std::min(flux.size(), i + AROUND + 1);
		const double mean = (prefix[high] - prefix[low]) / double(high - low);
		strength[i] = float(std::max(0.0, double(flux[i]) - mean));
	}
	return strength;
}

/* Onset strength a hop: the summed rise of each bin's magnitude, made to
 * stand out. Hop n is centred on frame n * HOP + WINDOW / 2. `all` takes
 * every bin's log magnitude, for where onsets are, quiet ones too; `body`
 * the plain magnitude below 4 kHz, for which of them are strong -- in log
 * magnitude a quiet hat rises nearly as far as a kick (measured: hat-only
 * lines at 0.54 of the beats'), and has little below 4 kHz. */
constexpr int BANDS = 7;
/* Where each begins, in Hz; the last ends at 11 kHz. */
constexpr double BAND_FROM[BANDS + 1] = { 20, 110, 250, 600, 1500, 3500, 7000, 11025 };
struct onsets_t {
	std::vector<float> all;
	std::vector<float> body;
	std::array<std::vector<float>, BANDS> bands;   /* each band's own rises (on_the_beat) */
	double notes[12] = {};   /* chroma_t's, C first */
	std::vector<std::array<float, 12>> blocks;   /* and its blocks' */
	std::vector<std::array<float, 12>> key_blocks;   /* with the bass's */
	std::optional<snurra_key_ear> key_ear;   /* and what the network is asked by; none where nothing sounds like notes */
	double loudness = 0;     /* loudness_t's */
	bool loudness_known = false;
	double peak = 0;
};

/*
 * Loudness as ITU-R BS.1770-4 measures it, read in the same pass. Each
 * channel K-weighted -- a high shelf of about +4 dB above 1.5 kHz, as a
 * head shapes what it hears, then a high-pass at 38 Hz -- its two biquads
 * designed at the track's rate from their analogue prototypes, which at
 * 48 kHz gives the standard's own coefficients; the squares summed over
 * both channels a tenth of a second at a time, four of those a 400 ms
 * block. Integrated as EBU R128 says: the blocks over -70 LUFS, then of
 * those the ones within 10 LU of their mean, averaged as energy.
 */
struct loudness_t {
	struct biquad_t {
		double b0, b1, b2, a1, a2;
		double z1[2] = {}, z2[2] = {};
		double run(int channel, double x) {
			const double y = b0 * x + z1[channel];
			z1[channel] = b1 * x - a1 * y + z2[channel];
			z2[channel] = b2 * x - a2 * y;
			return y;
		}
	};
	biquad_t shelf{}, high_pass{};
	int step;               /* frames a tenth of a second */
	int in_step = 0;
	double sum = 0;         /* this tenth's squares, both channels */
	std::vector<double> tenths;
	double peak = 0;

	explicit loudness_t(int rate) : step(std::max(1, rate / 10)) {
		/* The same weighting as the meters on what goes out (meter.h). */
		double k[5], h[5];
		snurra_k_weighting(rate, k, h);
		shelf = { k[0], k[1], k[2], k[3], k[4] };
		high_pass = { h[0], h[1], h[2], h[3], h[4] };
	}
	void add(float left, float right) {
		peak = std::max({ peak, double(std::abs(left)), double(std::abs(right)) });
		const double l = high_pass.run(0, shelf.run(0, double(left)));
		const double r = high_pass.run(1, shelf.run(1, double(right)));
		sum += l * l + r * r;
		if (++in_step == step) {
			tenths.push_back(sum / step);
			sum = 0;
			in_step = 0;
		}
	}
	static double lufs(double energy) { return -0.691 + 10 * std::log10(energy); }
	/* False where no block is over the absolute gate. */
	bool integrated(double &out) const {
		std::vector<double> blocks;
		for (size_t i = 3; i < tenths.size(); ++i)
			blocks.push_back((tenths[i - 3] + tenths[i - 2] + tenths[i - 1] + tenths[i]) / 4);
		const double absolute = std::pow(10.0, (-70 + 0.691) / 10);
		double total = 0;
		size_t count = 0;
		for (double block : blocks)
			if (block > absolute) {
				total += block;
				++count;
			}
		if (count == 0) return false;
		const double relative = total / double(count) * std::pow(10.0, -10.0 / 10);
		total = 0;
		count = 0;
		for (double block : blocks)
			if (block > absolute && block > relative) {
				total += block;
				++count;
			}
		out = lufs(total / double(count));
		return true;
	}
};

/*
 * The key's evidence, read in the same pass: how strongly each of the
 * twelve notes sounds over the track, a chromagram. Blocks of KEY_WINDOW
 * frames end to end, each bin from G2 to C7 counted to the note nearest
 * it, a block weighed by its own loudest note -- so a loud chorus does
 * not outvote a quiet verse -- and silence left out.
 */
constexpr int KEY_WINDOW = 8192;   /* 5.9 Hz a bin at 48 kHz: notes a bin apart from about 100 Hz */
/*
 * What tells a key better on real music (#key-bass): the notes of the
 * harmonic part alone, as median filtering parts it from the percussive
 * (Fitzgerald 2010) -- HARMONIC_SPAN frames of m_size a quarter of one
 * apart, and as many bins -- and the bass line's notes besides, E1 to
 * D#3, each block's added at BASS_WEIGHT of the upper notes' (each the
 * loudest 1): the root a bass plays tells a key where the chords above
 * it are the same notes in another order. The bass is a resonator a
 * semitone, BASS_Q, on what is kept low-passed again and brought to some
 * 1.5 kHz; a note counts as far as it is held through BASS_HELD_SECONDS
 * -- its least there, times its least over its most -- which a kick, at
 * its least a tenth of its most, is not; and in full only as far as it
 * is not under the block's own level (BASS_GATE of its RMS), so a kick's
 * remains or a hum alone do not make one.
 */
constexpr int HARMONIC_SPAN = 9;   /* median_of_9's */
constexpr double UPPER_GATE = 0.01;
/* Under this, a block, no key: a bare 55 Hz kick 0.10, the bench's
 * chords 0.64 to 1.0, a drum loop's clicks 0.49. */
constexpr double KEY_STRENGTH = 0.25;
constexpr double BASS_WEIGHT = 1.0, BASS_Q = 16, BASS_HELD_SECONDS = 0.7, BASS_GATE = 1.0, BASS_LOW_PASS = 400;
constexpr int BASS_LOWEST = 28, BASS_PAST = 52;   /* MIDI: E1, and E3 the first not taken -- two octaves, each note twice */

class chroma_t {
public:
	/* Notes up to C7 need no more than 12 kHz: at 32 kHz and over every
	 * fourth frame is kept, after a low pass at 3 kHz, so the FFT is a
	 * quarter the size for the same bins. Whole, it doubled the time a
	 * tune's analysis took -- five one-minute signals, 3.0 to 4.0 s without
	 * the chromagram, 6.3 to 7.0 s with it; so, 5.0 s. */
	explicit chroma_t(int rate) : ear(double(rate) / (rate >= 32000 ? 4 : rate >= 16000 ? 2 : 1)), m_every(rate >= 32000 ? 4 : rate >= 16000 ? 2 : 1), m_size(KEY_WINDOW / m_every) {
		m_window.resize(size_t(m_size));
		for (int i = 0; i < m_size; ++i) m_window[size_t(i)] = float(0.5 - 0.5 * std::cos(2 * M_PI * i / m_size));
		const double kept_rate = double(rate) / m_every;
		for (int k = 1; k < m_size / 2; ++k) {
			const double hz = double(k) * kept_rate / m_size;
			/* G2 to C7: a kick's 40 to 60 Hz, leaking into C2's bins, made a
			 * bare drum loop read as Db minor. */
			if (hz < 98 || hz > 2093) continue;
			const long midi = std::lround(69 + 12 * std::log2(hz / 440));
			m_bins.push_back({ k, int(midi % 12) });
		}
		/* A fourth-order Butterworth, two sections, at 3 kHz: what would
		 * fold onto the notes, from 9.9 kHz up at 48 kHz, is 40 dB down. */
		if (m_every > 1)
			for (int i = 0; i < 2; ++i) m_low[i] = low_pass(3000, rate, i);
		m_ring.assign(size_t(m_size), 0.0f);
		m_first.assign(size_t(m_size), 0.0f);
		m_harmonic_spectrum.resize(size_t(m_size));
		m_bottom = std::max(1, m_bins.front().k - HARMONIC_SPAN / 2);
		m_top = std::min(m_size / 2, m_bins.back().k + HARMONIC_SPAN / 2 + 1);
		/* The bass: low-passed again, so that what is kept of it, every
		 * m_bass_every-th, folds nothing onto its notes. */
		for (int i = 0; i < 2; ++i) m_bass_low[i] = low_pass(BASS_LOW_PASS, kept_rate, i);
		m_bass_every = std::max(1, int(std::lround(kept_rate / 1500)));
		m_powers.assign(size_t(std::ceil(BASS_HELD_SECONDS * kept_rate / m_size)), 0.0);
		const double bass_rate = kept_rate / m_bass_every;
		m_held_every = std::max(1, int(std::lround(bass_rate / 100)));
		const int held_length = std::max(1, int(std::lround(BASS_HELD_SECONDS * bass_rate / m_held_every)));
		for (int midi = BASS_LOWEST; midi < BASS_PAST; ++midi) {
			const double hz = 440 * std::pow(2.0, (midi - 69) / 12.0);
			const double w = 2 * M_PI * hz / bass_rate, alpha = std::sin(w) / (2 * BASS_Q), a0 = 1 + alpha;
			resonator_t one;
			one.note = midi % 12;
			for (section_t &section : one.sections) section = { float(alpha / a0), 0.0f, float(-alpha / a0), float(-2 * std::cos(w) / a0), float((1 - alpha) / a0) };
			one.scale = float(std::sqrt(80 / hz));   /* a resonator's share of noise grows with its width: noise as loud at every note */
			one.smooth = float(1 - std::exp(-1 / (0.02 * bass_rate)));
			one.held.assign(size_t(held_length), 0.0f);
			m_resonators.push_back(one);
		}
	}
	void add(float frame) {
		if (m_every > 1) {
			for (section_t &low : m_low) frame = low.run(frame);
			if (++m_skipped < m_every) return;
			m_skipped = 0;
		}
		float low_part = frame;
		for (section_t &low : m_bass_low) low_part = low.run(low_part);
		if (++m_bass_skipped >= m_bass_every) {
			m_bass_skipped = 0;
			bass_add(low_part);
		}
		m_block_power += double(frame) * frame;
		harmonic_add(frame);
		ear.add(frame);
		if (++m_in_block < m_size) return;
		m_in_block = 0;
		/* The block's own notes: its last frame is the block, windowed. */
		const std::vector<float> &last = m_magnitudes[size_t((m_frames - 1) % KEPT_FRAMES)];
		double block[12] = {};
		for (const bin_t &bin : m_bins) block[bin.note] += last[size_t(bin.k - m_bottom)];
		const double loudest = *std::max_element(block, block + 12);
		std::array<float, 12> kept{};
		pending_t one;
		one.silent = loudest < 1e-3 * m_size / KEY_WINDOW;   /* silence, or near it */
		if (!one.silent)
			for (int note = 0; note < 12; ++note) kept[size_t(note)] = float(block[note] / loudest);
		blocks.push_back(kept);
		/* The bass held up to where this block ends. */
		double bass[12] = {};
		for (const resonator_t &resonator : m_resonators) {
			const auto [least, most] = std::minmax_element(resonator.held.begin(), resonator.held.end());
			if (*most > 0) bass[resonator.note] += double(*least) * (*least / *most);
		}
		const double bass_loudest = *std::max_element(bass, bass + 12);
		one.level = std::sqrt(m_block_power / m_size);
		/* The bass against the level over as long as it was held for. */
		m_powers[m_power_at] = m_block_power / m_size;
		m_power_at = (m_power_at + 1) % m_powers.size();
		double power = 0;
		for (double p : m_powers) power += p / double(m_powers.size());
		const double bass_scale = std::max(bass_loudest, BASS_GATE * std::sqrt(power));
		m_block_power = 0;
		if (bass_loudest > 1e-6)
			for (int note = 0; note < 12; ++note) one.bass[size_t(note)] = float(bass[note] / bass_scale);
		m_pending.push_back(one);
	}
	/* The last blocks' harmonic part, which has had no frames after it:
	 * heard with nothing after. */
	void finish() {
		ear.finish();
		while (m_next_frame < m_frames) harmonic_frame(m_next_frame++);
		while (key_blocks.size() < m_pending.size()) {
			key_block(key_blocks.size(), m_harmonic_sum);
			m_harmonic_sum = {};
		}
		const size_t sounding = size_t(std::count_if(m_pending.begin(), m_pending.end(), [](const pending_t &one) { return !one.silent; }));
		strength = sounding ? *std::max_element(notes, notes + 12) / double(sounding) : 0.0;
	}
	/* The loudest note's evidence a block that sounds: 1 and more where
	 * chords are heard every block, under KEY_STRENGTH where nothing
	 * but what passes the gates is. */
	double strength = 0;
	/* The key's evidence summed: each block's harmonic notes and its
	 * bass's (finish() first). */
	double notes[12] = {};
	/* Each block's notes as weighed, silence all 0, in order: KEY_WINDOW
	 * frames of the track each, for the catchiness meter. */
	std::vector<std::array<float, 12>> blocks;
	/* Each block's key evidence, for the key's ends and parts. */
	std::vector<std::array<float, 12>> key_blocks;
	/* The spectrum as the network takes it (#key-net). */
	snurra_key_ear ear;

private:
	struct bin_t {
		int k;
		int note;
	};
	struct section_t {
		float b0, b1, b2, a1, a2;
		float z1 = 0, z2 = 0;
		float run(float x) {
			const float y = b0 * x + z1;
			z1 = b1 * x - a1 * y + z2;
			z2 = b2 * x - a2 * y;
			return y;
		}
	};
	/* Section `i` of a fourth-order Butterworth low pass at `hz`. */
	static section_t low_pass(double hz, double rate, int i) {
		const double q = 1 / (2 * std::cos((2 * i + 1) * M_PI / 8));
		const double w = 2 * M_PI * hz / rate, alpha = std::sin(w) / (2 * q), a0 = 1 + alpha;
		return { float((1 - std::cos(w)) / 2 / a0), float((1 - std::cos(w)) / a0), float((1 - std::cos(w)) / 2 / a0), float(-2 * std::cos(w) / a0), float((1 - alpha) / a0) };
	}
	struct resonator_t {
		section_t sections[2] = {};
		int note = 0;
		float scale = 1, smooth = 0, level = 0;
		std::vector<float> held;   /* its level, a hundredth of a second each, round */
	};
	struct pending_t {
		std::array<float, 12> bass{};
		double level = 0;   /* the block's RMS */
		bool silent = false;
	};
	void bass_add(float x) {
		const bool sample = ++m_held_skipped >= m_held_every;
		if (sample) m_held_skipped = 0;
		for (resonator_t &one : m_resonators) {
			float y = x;
			for (section_t &section : one.sections) y = section.run(y);
			one.level += one.smooth * (2 * y * y - one.level);   /* a sine's: its amplitude squared */
			if (sample) one.held[size_t(m_held_at)] = std::sqrt(std::max(0.0f, one.level)) * one.scale;
		}
		if (sample) m_held_at = (m_held_at + 1) % int(m_resonators.front().held.size());
	}
	/* Block n's evidence: its harmonic notes, the loudest 1, and its bass. */
	void key_block(size_t n, const std::array<float, 12> &upper) {
		const pending_t &one = m_pending[n];
		std::array<float, 12> key{};
		const float loudest = *std::max_element(upper.begin(), upper.end());
		/* Its four frames' magnitudes, a sine's A m_size / 4 each, as an
		 * amplitude; counted in full only from UPPER_GATE of the block's
		 * level, so a bare kick's skirt above G2, 70 dB under it, is no
		 * chord. */
		const double scale = std::max(double(loudest), UPPER_GATE * one.level * m_size);
		if (!one.silent && loudest > 0)
			for (int note = 0; note < 12; ++note) {
				key[size_t(note)] = float(upper[size_t(note)] / scale + BASS_WEIGHT * one.bass[size_t(note)]);
				notes[note] += key[size_t(note)];
			}
		key_blocks.push_back(key);
	}
	/* A frame of m_size every quarter of it, so a block's last ends where
	 * the block does; its bins kept for the median across time. Two
	 * frames to an FFT, the first as its real part and the second its
	 * imaginary, which the spectrum's symmetry parts again: half the
	 * transforms, and the block's own is the second of a pair. */
	void harmonic_add(float frame) {
		m_ring[size_t(m_ring_at)] = frame;
		m_ring_at = (m_ring_at + 1) % m_size;
		if (++m_since < m_size / 4) return;
		m_since = 0;
		if (!m_holding) {
			for (int i = 0; i < m_size; ++i) m_first[size_t(i)] = m_ring[size_t((m_ring_at + i) % m_size)] * m_window[size_t(i)];
			m_holding = true;
			return;
		}
		m_holding = false;
		for (int i = 0; i < m_size; ++i)
			m_harmonic_spectrum[size_t(i)] = std::complex<float>(m_first[size_t(i)], m_ring[size_t((m_ring_at + i) % m_size)] * m_window[size_t(i)]);
		fft(m_harmonic_spectrum);
		std::vector<float> &first = m_magnitudes[size_t(m_frames % KEPT_FRAMES)];
		std::vector<float> &second = m_magnitudes[size_t((m_frames + 1) % KEPT_FRAMES)];
		first.resize(size_t(m_top - m_bottom));
		second.resize(size_t(m_top - m_bottom));
		for (int k = m_bottom; k < m_top; ++k) {
			const std::complex<float> x = m_harmonic_spectrum[size_t(k)], y = std::conj(m_harmonic_spectrum[size_t(m_size - k)]);
			const std::complex<float> a = x + y, b = x - y;   /* twice each frame's, the second's turned a quarter */
			first[size_t(k - m_bottom)] = 0.5f * magnitude(a);
			second[size_t(k - m_bottom)] = 0.5f * magnitude(b);
		}
		m_frames += 2;
		while (m_next_frame + HARMONIC_SPAN / 2 < m_frames) harmonic_frame(m_next_frame++);
	}
	/* The median of p[0] to p[8], which it reorders: Paeth's network in
	 * Devillard's order, 19 exchanges and no branch. */
	static float median_of_9(float *p) {
		auto sort = [p](int a, int b) {
			const float low = std::min(p[a], p[b]);
			p[b] = std::max(p[a], p[b]);
			p[a] = low;
		};
		sort(1, 2); sort(4, 5); sort(7, 8); sort(0, 1); sort(3, 4); sort(6, 7); sort(1, 2); sort(4, 5); sort(7, 8);
		sort(0, 3); sort(5, 8); sort(4, 7); sort(3, 6); sort(1, 4); sort(2, 5); sort(4, 7); sort(4, 2); sort(6, 4); sort(4, 2);
		return p[4];
	}
	/* Frame u's notes, each bin as far as its median across time
	 * outweighs its median across bins (a Wiener mask). */
	void harmonic_frame(int64_t u) {
		constexpr int half = HARMONIC_SPAN / 2;
		const std::vector<float> &here = m_magnitudes[size_t(u % KEPT_FRAMES)];
		/* The frames about it, none before the first or after the last. */
		const float *frames[HARMONIC_SPAN];
		for (int i = 0; i < HARMONIC_SPAN; ++i) {
			const int64_t t = u - half + i;
			frames[i] = t >= 0 && t < m_frames ? m_magnitudes[size_t(t % KEPT_FRAMES)].data() : nullptr;
		}
		float around[HARMONIC_SPAN];
		for (const bin_t &bin : m_bins) {
			const int b = bin.k - m_bottom;
			for (int i = 0; i < HARMONIC_SPAN; ++i) around[i] = frames[i] ? frames[i][b] : 0.0f;
			const float across_time = median_of_9(around);
			for (int i = 0; i < HARMONIC_SPAN; ++i) {
				const int q = b - half + i;
				around[i] = q >= 0 && q < int(here.size()) ? here[size_t(q)] : 0.0f;
			}
			const float across_bins = median_of_9(around);
			const float h2 = across_time * across_time, p2 = across_bins * across_bins;
			if (h2 + p2 > 0) m_harmonic_sum[size_t(bin.note)] += here[size_t(b)] * h2 / (h2 + p2);
		}
		if (u % 4 == 3 && size_t(u / 4) < m_pending.size()) {
			key_block(size_t(u / 4), m_harmonic_sum);
			m_harmonic_sum = {};
		}
	}
	const int m_every;
	const int m_size;
	int m_skipped = 0;
	section_t m_low[2] = {};
	std::vector<bin_t> m_bins;
	int m_in_block = 0;
	double m_block_power = 0;
	std::vector<float> m_window;
	std::vector<pending_t> m_pending;
	/* the harmonic part's */
	std::vector<float> m_ring, m_first;
	bool m_holding = false;
	std::vector<std::complex<float>> m_harmonic_spectrum;
	/* the frames the median across time takes, and the one a pair
	 * brings past them */
	static constexpr int KEPT_FRAMES = HARMONIC_SPAN + 1;
	std::array<std::vector<float>, KEPT_FRAMES> m_magnitudes;
	std::array<float, 12> m_harmonic_sum{};
	int m_ring_at = 0, m_since = 0, m_bottom = 0, m_top = 0;
	int64_t m_frames = 0, m_next_frame = 0;
	/* the bass's */
	section_t m_bass_low[2] = {};
	int m_bass_every = 1, m_bass_skipped = 0;
	std::vector<resonator_t> m_resonators;
	int m_held_every = 1, m_held_skipped = 0, m_held_at = 0;
	std::vector<double> m_powers;   /* the last blocks' mean squares, round */
	size_t m_power_at = 0;
};

/* A band's rises from its energy a hop: in log magnitude, down to some
 * 40 dB under what it gets to, against the second around. */
std::vector<float> rises_of(const std::vector<float> &energy, int rate) {
	std::vector<float> rises(energy.size(), 0.0f);
	if (energy.size() < 3) return rises;
	std::vector<float> sorted = energy;
	const size_t high = std::min(sorted.size() - 1, size_t(0.95 * double(sorted.size())));
	std::nth_element(sorted.begin(), sorted.begin() + std::ptrdiff_t(high), sorted.end());
	const double loud = sorted[high];
	if (loud <= 0) return rises;
	double before = std::log10(1 + 1e4 * energy[0] / loud);
	std::vector<double> sum(energy.size() + 1, 0.0);
	for (size_t i = 0; i < energy.size(); ++i) {
		const double now = std::log10(1 + 1e4 * energy[i] / loud);
		rises[i] = float(std::max(0.0, now - before));
		before = now;
		sum[i + 1] = sum[i] + rises[i];
	}
	const size_t around = std::max<size_t>(1, size_t(rate / HOP / 2));
	for (size_t i = 0; i < rises.size(); ++i) {
		const size_t from = i > around ? i - around : 0, to = std::min(rises.size(), i + around + 1);
		rises[i] = float(std::max(0.0, double(rises[i]) - (sum[to] - sum[from]) / double(to - from)));
	}
	return rises;
}

onsets_t onsets(snurra_source &source, int rate, const std::function<bool()> &stop) {
	const int body_bins = int(4000.0 * WINDOW / rate);
	std::vector<float> window(WINDOW);
	for (int i = 0; i < WINDOW; ++i) window[size_t(i)] = float(0.5 - 0.5 * std::cos(2 * M_PI * i / WINDOW));
	std::vector<float> mono;   /* the frames not yet looked at, from the last window's start */
	std::vector<float> block(2 * 4096);
	std::vector<std::complex<float>> spectrum(WINDOW);
	std::vector<float> previous(WINDOW / 2 + 1, 0.0f);
	std::vector<float> previous_linear(WINDOW / 2 + 1, 0.0f);
	std::vector<float> flux;
	std::vector<float> body;
	std::array<std::vector<float>, BANDS> energy;
	std::array<int, BANDS + 1> band_from{};
	for (int b = 0; b <= BANDS; ++b) band_from[size_t(b)] = std::clamp(int(std::lround(BAND_FROM[b] * WINDOW / rate)), 1, WINDOW / 2);
	chroma_t chroma(rate);
	loudness_t loud(rate);
	source.seek(0);
	bool first = true;
	for (;;) {
		if (stop && stop()) return {};
		const int n = source.read(block.data(), 4096);
		if (n <= 0) break;
		for (int i = 0; i < n; ++i) {
			mono.push_back(0.5f * (block[2 * size_t(i)] + block[2 * size_t(i) + 1]));
			chroma.add(mono.back());
			loud.add(block[2 * size_t(i)], block[2 * size_t(i) + 1]);
		}
		size_t at = 0;
		while (mono.size() - at >= size_t(WINDOW)) {
			for (int i = 0; i < WINDOW; ++i) spectrum[size_t(i)] = std::complex<float>(mono[at + size_t(i)] * window[size_t(i)], 0);
			fft(spectrum);
			float rise = 0;
			float body_rise = 0;
			for (int k = 1; k <= WINDOW / 2; ++k) {
				const float linear = magnitude(spectrum[size_t(k)]);
				const float magnitude = std::log1p(100.0f * linear);
				if (!first) {
					rise += std::max(0.0f, magnitude - previous[size_t(k)]);
					if (k < body_bins) body_rise += std::max(0.0f, linear - previous_linear[size_t(k)]);
				}
				previous[size_t(k)] = magnitude;
				previous_linear[size_t(k)] = linear;
			}
			flux.push_back(rise);
			body.push_back(body_rise);
			for (int b = 0; b < BANDS; ++b) {
				float sum = 0;
				for (int k = band_from[size_t(b)]; k < std::max(band_from[size_t(b)] + 1, band_from[size_t(b) + 1]); ++k) sum += previous_linear[size_t(k)] * previous_linear[size_t(k)];
				energy[size_t(b)].push_back(sum);
			}
			first = false;
			at += HOP;
		}
		mono.erase(mono.begin(), mono.begin() + std::ptrdiff_t(at));
	}
	onsets_t found;
	found.all = standing_out(flux);
	found.body = standing_out(body);
	for (size_t b = 0; b < BANDS; ++b) found.bands[b] = rises_of(energy[b], rate);
	chroma.finish();
	if (chroma.strength < KEY_STRENGTH) {
		qCDebug(beats_log, "the notes heard too faint for a key: %.3f a block, under %.2f", chroma.strength, KEY_STRENGTH);
		std::fill(chroma.notes, chroma.notes + 12, 0.0);
		for (std::array<float, 12> &block : chroma.key_blocks) block.fill(0.0f);
	} else {
		found.key_ear = std::move(chroma.ear);
	}
	std::copy(chroma.notes, chroma.notes + 12, found.notes);
	found.blocks = std::move(chroma.blocks);
	found.key_blocks = std::move(chroma.key_blocks);
	found.loudness_known = loud.integrated(found.loudness);
	found.peak = loud.peak;
	return found;
}

/* Every onset folded at `period` hops into bins a tenth of a hop wide,
 * smoothed over about a hop: the best phase in hops, its height, and the
 * fold's mean. */
struct fold_t {
	double phase = 0;
	double peak = 0;
	double mean = 0;
};

fold_t fold_at(const std::vector<float> &strength, double period, double phase);

fold_t fold(const std::vector<float> &strength, double period) {
	const int bins = std::max(8, int(std::ceil(period / 0.1)));
	std::vector<double> histogram(size_t(bins), 0.0);
	for (size_t n = 0; n < strength.size(); ++n) {
		if (strength[n] <= 0) continue;
		const double place = std::fmod(double(n), period) / period * bins;
		histogram[size_t(std::min(bins - 1, int(place)))] += strength[n];
	}
	/* A triangle a hop either side, round the circle. */
	const int reach = std::max(1, int(std::lround(bins / period)));
	std::vector<double> smooth(size_t(bins), 0.0);
	for (int b = 0; b < bins; ++b)
		for (int d = -reach; d <= reach; ++d)
			smooth[size_t(b)] += histogram[size_t(((b + d) % bins + bins) % bins)] * double(reach + 1 - std::abs(d));
	fold_t best;
	int top = 0;
	double total = 0;
	for (int b = 0; b < bins; ++b) {
		total += smooth[size_t(b)];
		if (smooth[size_t(b)] > smooth[size_t(top)]) top = b;
	}
	best.peak = smooth[size_t(top)];
	best.mean = total / bins;
	/* Between bins, by the parabola through the top and its neighbours. */
	const double left = smooth[size_t((top + bins - 1) % bins)];
	const double right = smooth[size_t((top + 1) % bins)];
	const double curve = left - 2 * best.peak + right;
	const double shift = curve < 0 ? 0.5 * (left - right) / curve : 0;
	best.phase = (top + 0.5 + shift) / bins * period;
	return best;
}

/* The fold's height at a given phase, smoothed as above. */
fold_t fold_at(const std::vector<float> &strength, double period, double phase) {
	fold_t at;
	at.phase = phase;
	double total = 0;
	for (size_t n = 0; n < strength.size(); ++n) {
		total += strength[n];
		double distance = std::abs(std::fmod(double(n) - phase, period));
		distance = std::min(distance, period - distance);
		if (distance <= 1) at.peak += strength[n] * (1 - distance);
	}
	at.mean = total;
	return at;
}

}

/* Folded at `period` hops, the line half a period after `phase`: does it
 * carry a beat of its own (OWN_BAND), or only what fills between beats?
 * False where the bands were not heard. */
static bool between_is_a_beat(const onsets_t &found, double period, double phase, int rate) {
	constexpr size_t LOW_BANDS = 5;   /* up to 3.5 kHz */
	/* A line's height in a band, all it rises within two hops of its
	 * place: a band's energy rises a hop or so from where the whole
	 * spectrum's does, and a hit between two hops splits its rise over
	 * both -- the most of one hop put a snare half a hop off the hops at
	 * 0.81 of the kick on them, at 150 BPM (2026-12-24). Each of the
	 * fold's triangles a hop wide, a hop apart, so every rise there
	 * counts once. */
	auto line = [period](const std::vector<float> &band, double at) {
		double sum = 0;
		for (int d = -2; d <= 2; ++d) sum += fold_at(band, period, std::fmod(at + d + period, period)).peak;
		return sum;
	};
	double on[LOW_BANDS] = {}, off[LOW_BANDS] = {}, total = 0;
	for (size_t b = 0; b < LOW_BANDS; ++b) {
		if (found.bands[b].empty()) return false;
		on[b] = line(found.bands[b], phase);
		off[b] = line(found.bands[b], std::fmod(phase + period / 2, period));
		total += on[b] + off[b];
	}
	if (total <= 0) return false;
	/* The tempo were the line a beat: twice the fold's. */
	const double faster = 2 * 60.0 * rate / HOP / period;
	const bool drum_and_bass = faster >= DNB_SLOWEST && faster <= FASTEST * EDGE;
	for (size_t b = 0; b < LOW_BANDS; ++b) {
		const double share = (on[b] + off[b]) / total;
		qCDebug(beats_log, "between beats at %.2f hops, band %zu: %.3f of the beat's rise, %.2f of all", period, b, on[b] > 0 ? off[b] / on[b] : 99.0, share);
		if (share >= BAND_SHARE && off[b] >= OWN_BAND * on[b]) return true;
		if (drum_and_bass && b < KICK_BANDS && share >= DNB_SHARE && off[b] >= DNB_KICK * on[b]) {
			qCDebug(beats_log, "between beats at %.2f BPM: a kick's low end every other beat, band %zu, %.3f of the beat's", faster, b, off[b] / on[b]);
			return true;
		}
	}
	return false;
}

/* The grid one run of onsets holds, at one tempo and phase; none with its
 * confidence where it is not clear. In hops: period and phase. */
static snurra_beat_grid grid_of(const onsets_t &found, int rate, const std::function<bool()> &stop) {
	snurra_beat_grid grid;
	grid.rate = rate;
	const std::vector<float> &strength = found.all;
	const double hops_a_second = double(rate) / HOP;
	const int shortest = int(std::floor(hops_a_second * 60 / FASTEST));
	const int longest = int(std::ceil(hops_a_second * 60 / SLOWEST));
	if (strength.size() < size_t(longest) * 8) return grid;   /* fewer than eight beats: no tempo to speak of */

	/* The tempo, roughly: the autocorrelation's best lag, weighted toward
	 * LIKELIEST so that a tempo wins over its double or half. */
	double best_lag = 0;
	double best_score = 0;
	std::vector<double> correlation(size_t(longest) + 2, 0.0);
	for (int lag = shortest - 1; lag <= longest + 1; ++lag) {
		double sum = 0;
		for (size_t n = 0; n + size_t(lag) < strength.size(); ++n) sum += double(strength[n]) * strength[n + size_t(lag)];
		correlation[size_t(lag)] = sum / double(strength.size() - size_t(lag));
	}
	for (int lag = shortest; lag <= longest; ++lag) {
		const double left = correlation[size_t(lag - 1)];
		const double here = correlation[size_t(lag)];
		const double right = correlation[size_t(lag + 1)];
		if (here < left || here < right) continue;
		const double curve = left - 2 * here + right;
		const double exact = lag + (curve < 0 ? 0.5 * (left - right) / curve : 0);
		const double bpm = 60 * hops_a_second / exact;
		const double octaves = std::log2(bpm / LIKELIEST) / PRIOR_WIDTH;
		const double score = here * std::exp(-0.5 * octaves * octaves);
		if (score > best_score) {
			best_score = score;
			best_lag = exact;
		}
	}
	if (best_lag <= 0) return grid;

	/* Then exactly: the period, within 2% of it, whose fold of the whole
	 * track stands highest -- finer each pass, so that over hundreds of
	 * beats the grid does not drift off them. */
	double period = best_lag;
	double span = 0.02 * best_lag;
	fold_t chosen = fold(strength, period);
	for (int pass = 0; pass < 3; ++pass) {
		constexpr int STEPS = 80;
		const double from = period - span;
		for (int i = 0; i <= STEPS; ++i) {
			if (stop && stop()) return snurra_beat_grid{};
			const double candidate = from + 2 * span * i / STEPS;
			const fold_t tried = fold(strength, candidate);
			if (tried.peak > chosen.peak) {
				chosen = tried;
				period = candidate;
			}
		}
		span = 4 * span / STEPS;
		chosen = fold(strength, period);
	}
	/* A beat or a dotted one: the autocorrelation can take a pulse every
	 * beat and a half for the beat -- 88 for 132, 92 for 138 in the
	 * holder's tracks measured against Mixxx (2026-11-13). Folded at two
	 * thirds of the period, a true beat puts a kick on its line every
	 * cycle, where at the period the kicks fall on three lines in turn,
	 * one each other cycle; so the stronger a cycle, in the body, is the
	 * beat. */
	if (60 * hops_a_second / (2 * period / 3) <= FASTEST * EDGE) {
		auto per_cycle = [&found](double at) {
			const fold_t folded = fold_at(found.body, at, fold(found.body, at).phase);
			return folded.peak / (double(found.body.size()) / at);
		};
		const double faster = 2 * period / 3;
		if (per_cycle(faster) > per_cycle(period)) {
			period = faster;
			double span_fast = 0.005 * faster;
			chosen = fold(strength, period);
			for (int pass = 0; pass < 3; ++pass) {
				constexpr int STEPS = 80;
				const double from = period - span_fast;
				for (int i = 0; i <= STEPS; ++i) {
					const double candidate = from + 2 * span_fast * i / STEPS;
					const fold_t tried = fold(strength, candidate);
					if (tried.peak > chosen.peak) {
						chosen = tried;
						period = candidate;
					}
				}
				span_fast = 4 * span_fast / STEPS;
				chosen = fold(strength, period);
			}
		}
	}
	/* A tempo or its half: folded at twice the period, are the beat's two
	 * lines equal, or one strong and one weak? Weak, unless the weak one
	 * has a band of its own: kick and snare in turn are two beats, a kick
	 * and the hat after it one (between_is_a_beat). Without that, drum
	 * and bass at 150 to 175 was read at its half wherever the snare's
	 * body came under half the kick's (the bench, 2026-12-24). */
	bool halved = false;
	if (60 * hops_a_second / (2 * period) >= SLOWEST / EDGE) {
		const fold_t slow = fold(strength, 2 * period);
		const double other = std::fmod(slow.phase + period, 2 * period);
		const double one = fold_at(found.body, 2 * period, slow.phase).peak;
		const double two = fold_at(found.body, 2 * period, other).peak;
		const double weaker = std::min(one, two);
		const double stronger = std::max(one, two);
		if (stronger > 0 && weaker / stronger < ALTERNATING && !between_is_a_beat(found, 2 * period, one >= two ? slow.phase : other, rate)) {
			qCDebug(beats_log, "%.2f BPM halved: its every other line is weak, %.2f of the other's body", 60 * hops_a_second / period, weaker / stronger);
			period = 2 * period;
			chosen = slow;
			halved = true;
		}
	}
	/* Or its double: the autocorrelation, weighted toward LIKELIEST, can
	 * take kick to kick for the beat where a snare stands between them --
	 * drum and bass at 175 read as 87.5. Where the line half a period on
	 * carries a beat of its own, it is one -- where the double is as
	 * clear and as loud a beat as the tempo was: a grid lost to a double
	 * that folds to nothing is worse than the half (a deck's own reading
	 * of a noise at 88 BPM found none, 2026-12-24). */
	if (!halved && 60 * hops_a_second / (period / 2) <= FASTEST * EDGE && between_is_a_beat(found, period, fold(found.body, period).phase, rate)) {
		const double single = period;
		const fold_t single_chosen = chosen;
		period = period / 2;
		double span_fast = 0.005 * period;
		chosen = fold(strength, period);
		for (int pass = 0; pass < 3; ++pass) {
			constexpr int STEPS = 80;
			const double from = period - span_fast;
			for (int i = 0; i <= STEPS; ++i) {
				const double candidate = from + 2 * span_fast * i / STEPS;
				const fold_t tried = fold(strength, candidate);
				if (tried.peak > chosen.peak) {
					chosen = tried;
					period = candidate;
				}
			}
			span_fast = 4 * span_fast / STEPS;
			chosen = fold(strength, period);
		}
		const double clear = chosen.mean > 0 ? chosen.peak / chosen.mean : 0;
		const double loud = fold_at(strength, period, chosen.phase).peak / (double(strength.size()) / period);
		if (clear < CLEAR || loud < AUDIBLE) {
			qCDebug(beats_log, "%.2f BPM kept, not doubled: the double's beat is not clear, %.2f, or loud, %.2f", 60 * hops_a_second / single, clear, loud);
			period = single;
			chosen = single_chosen;
		} else {
			qCDebug(beats_log, "%.2f BPM doubled: the line between its beats has a band of its own", 60 * hops_a_second / single);
		}
	}
	grid.confidence = chosen.mean > 0 ? chosen.peak / chosen.mean : 0;
	/* And loud enough to be a beat: the onset strength a line, on
	 * average. A codec's frames ripple a steady tone at their own period,
	 * which a fold finds as clearly as a drum (AAC 25, MP3 19) -- but
	 * faintly. */
	const double per_beat = fold_at(strength, period, chosen.phase).peak / (double(strength.size()) / period);
	if (grid.confidence < CLEAR || per_beat < AUDIBLE) return snurra_beat_grid{ 0, 0, grid.confidence, rate };
	grid.period = period * HOP;
	grid.first = std::fmod(chosen.phase * HOP + WINDOW / 2.0, grid.period);
	return grid;
}

/*
 * A DJ set is one tempo with its phase moving at each track's join: the
 * whole of it folded smears to nothing (the holder's 42 minute set,
 * 2026-11-13: confidence 3.7 where 6 is clear, while each of its minutes
 * stood at 7.6 to 10.9, all 129 BPM). So a long track whose whole is not
 * clear is judged a minute at a time, at up to twelve places across it,
 * and where half of those minutes -- three at least -- agree on the tempo
 * within 1 %, the grid is that tempo, the middle of theirs, in the phase
 * of the first of them: Mixxx's constant grid for a set, right in tempo
 * throughout and in phase from that minute on until the next join moves
 * it.
 */
/*
 * The key whose profile the notes match best: how often each note of
 * the scale sounds in a major and a minor key, correlated with the
 * notes at all 24 rotations.
 * None where the best fit is weak -- noise, a drum loop -- since a key
 * shown is a key mixed by.
 */
double snurra_key_fit(const double notes[12], int key) {
	/* Faraldo's "braw" (2017, Essentia's), from electronic dance music
	 * (#key-bass): Krumhansl's read a fifth off and the other mode
	 * more often on the holder's music. */
	static const double MAJOR[12] = { 1.0000, 0.1573, 0.4200, 0.1570, 0.5296, 0.3669, 0.1632, 0.7711, 0.1676, 0.3827, 0.2113, 0.2965 };
	static const double MINOR[12] = { 1.0000, 0.2330, 0.3615, 0.3905, 0.2925, 0.3777, 0.1961, 0.7425, 0.2701, 0.2161, 0.4228, 0.2272 };
	if (key < 0 || key >= 24) return 0;
	const double *profile = key < 12 ? MAJOR : MINOR;
	const int tonic = key % 12;
	double profile_mean = 0, heard_mean = 0;
	for (int i = 0; i < 12; ++i) {
		profile_mean += profile[i] / 12;
		heard_mean += notes[i] / 12;
	}
	double both = 0, profile_spread = 0, heard_spread = 0;
	for (int i = 0; i < 12; ++i) {
		const double p = profile[i] - profile_mean;
		const double h = notes[(i + tonic) % 12] - heard_mean;
		both += p * h;
		profile_spread += p * p;
		heard_spread += h * h;
	}
	return heard_spread > 0 ? both / std::sqrt(profile_spread * heard_spread) : 0.0;
}

int snurra_key_of(const double notes[12], double &fit) {
	int best = -1;
	fit = 0;
	for (int key = 0; key < 24; ++key) {
		const double r = snurra_key_fit(notes, key);
		if (r > fit) {
			fit = r;
			best = key;
		}
	}
	return fit >= KEY_FIT ? best : -1;
}

static int key_of(const double notes[12], double &fit) { return snurra_key_of(notes, fit); }

namespace {
/*
 * A key or its relative: the same seven notes, told apart by where they
 * lean, which a whole track's notes summed do not keep. A minor key's
 * i VI III VII (Am F C G) is its relative major's vi IV I V begun on vi:
 * the same chords, as long each, round and round -- summed, the same
 * notes exactly, and Krumhansl's profiles give the major (all 24 of the
 * bench's minor pop progressions read as their relative major,
 * 2026-12-24). What tells them is where it starts and ends: a tune
 * begins and ends on its tonic far more often than on its relative's.
 * So the chord the harmony opens with and the one it closes on, each
 * the triad that best fits its first and last ENDS_SECONDS of blocks
 * with a triad in them, vote; where the relative has more votes than
 * the key, and is at least ENDS_SHARE as likely (#key-net), it is the
 * key. A drum intro, a silence, a fade are passed over: a block counts
 * only where a triad fits it (TRIAD_FIT). The network hears such a loop
 * as both, the major the likelier: the minor 0.19 to 2.2 times as likely
 * over the bench's 24.
 */
constexpr double ENDS_SECONDS = 1.5;
constexpr double ENDS_SHARE = 0.15;
constexpr double TRIAD_FIT = 0.6;

/* The triad that best fits `notes`, as a key's number: its root and
 * mode, 0 to 23; and how well. */
int triad_of(const double notes[12], double &fit) {
	int best = -1;
	fit = -1;
	double mean = 0;
	for (int i = 0; i < 12; ++i) mean += notes[i] / 12;
	double spread = 0;
	for (int i = 0; i < 12; ++i) spread += (notes[i] - mean) * (notes[i] - mean);
	if (spread <= 0) return -1;
	/* A triad's three notes 1, the rest 0: mean 0.25, spread 2.25. */
	for (int triad = 0; triad < 24; ++triad) {
		const int root = triad % 12, third = (root + (triad < 12 ? 4 : 3)) % 12, fifth = (root + 7) % 12;
		double both = 0;
		for (int i = 0; i < 12; ++i) both += (notes[i] - mean) * ((i == root || i == third || i == fifth ? 1.0 : 0.0) - 0.25);
		const double r = both / std::sqrt(spread * 2.25);
		if (r > fit) {
			fit = r;
			best = triad;
		}
	}
	return best;
}

/* The triad of the first (or last) stretch of blocks that has one. */
int end_triad(const std::vector<std::array<float, 12>> &blocks, int rate, bool last) {
	const size_t want = std::max<size_t>(1, size_t(ENDS_SECONDS * rate / KEY_WINDOW + 0.5));
	double sum[12] = {};
	size_t taken = 0;
	for (size_t n = 0; n < blocks.size() && taken < want; ++n) {
		const std::array<float, 12> &block = blocks[last ? blocks.size() - 1 - n : n];
		double notes[12];
		for (int i = 0; i < 12; ++i) notes[i] = block[size_t(i)];
		double fit = 0;
		if (triad_of(notes, fit) < 0 || fit < TRIAD_FIT) continue;   /* drums alone, a silence */
		for (int i = 0; i < 12; ++i) sum[i] += notes[i];
		++taken;
	}
	if (taken == 0) return -1;
	double fit = 0;
	return triad_of(sum, fit);
}

/* A key's relative: C major's A minor, A minor's C major. */
int relative_of(int key) { return key < 0 ? -1 : key < 12 ? 12 + (key + 9) % 12 : (key % 12 + 3) % 12; }
}   // namespace

/*
 * The key of what was heard: the likeliest by the network (#key-net), or
 * its relative where the harmony opens and closes there. None where the
 * notes fit no profile, noise or a drum loop, and the network is not sure
 * either: it was taught tunes, and a bare kick at 55 Hz is A minor to it by
 * 0.4 to 0.5. `fit` is the best profile's, whose key may be another: how
 * tonal it is, not how sure the key.
 */
constexpr float KEY_SURE = 0.6f;

static int likeliest_key(const onsets_t &found, std::array<float, 24> &keys, double &fit) {
	const bool fits = key_of(found.notes, fit) >= 0;
	if (!found.key_ear || !found.key_ear->likely(keys)) return -1;
	const int key = int(std::max_element(keys.begin(), keys.end()) - keys.begin());
	if (fits || keys[size_t(key)] >= KEY_SURE) return key;
	qCDebug(beats_log, "no key: no profile fits by more than %.3f, and %s is likely by %.3f only", fit, qPrintable(snurra_key_name(key)), double(keys[size_t(key)]));
	return -1;
}

/* The key whose profile the notes fit best, however badly. */
static int nearest_profile(const double notes[12]) {
	int best = 0;
	for (int key = 1; key < 24; ++key)
		if (snurra_key_fit(notes, key) > snurra_key_fit(notes, best)) best = key;
	return best;
}

static int key_heard(const onsets_t &found, int rate, double &fit) {
	std::array<float, 24> keys;
	const int key = likeliest_key(found, keys, fit), relative = relative_of(key);
	if (key < 0) return -1;
	const int opens = end_triad(found.key_blocks, rate, false), closes = end_triad(found.key_blocks, rate, true);
	int for_key = 0, for_relative = 0;
	for (int triad : { opens, closes }) {
		for_key += triad == key;
		for_relative += triad == relative;
	}
	qCDebug(beats_log, "the harmony opens on %s and closes on %s; %s is likely by %.3f, %s %.3f; a profile fits by %.3f", qPrintable(snurra_key_name(opens)),
	        qPrintable(snurra_key_name(closes)), qPrintable(snurra_key_name(key)), double(keys[size_t(key)]), qPrintable(snurra_key_name(relative)), double(keys[size_t(relative)]), fit);
	if (for_relative > for_key && double(keys[size_t(relative)]) >= ENDS_SHARE * double(keys[size_t(key)])) {
		qCInfo(beats_log, "the key is %s, not %s: its harmony opens and closes there (%d to %d)", qPrintable(snurra_key_name(relative)), qPrintable(snurra_key_name(key)),
		       for_relative, for_key);
		return relative;
	}
	return key;
}

static snurra_beat_grid find_grid(const onsets_t &found, int rate, const std::function<bool()> &stop);
static snurra_beat_grid grid_of(const onsets_t &found, int rate, const std::function<bool()> &stop);

/* The beat's clarity, the middle of twenty-second stretches' each; -1
 * for a track shorter than one. */
static float pulse_of(const onsets_t &found, int rate, const std::function<bool()> &stop) {
	const size_t each = size_t(double(rate) / HOP * 20);
	std::vector<double> clear;
	for (size_t from = 0; from + each <= found.all.size() && clear.size() < 64; from += each) {
		if (stop && stop()) return -1;
		onsets_t part;
		part.all.assign(found.all.begin() + long(from), found.all.begin() + long(from + each));
		part.body.assign(found.body.begin() + long(from), found.body.begin() + long(from + each));
		clear.push_back(grid_of(part, rate, stop).confidence);
	}
	if (clear.empty()) return -1;
	std::sort(clear.begin(), clear.end());
	return float(clear[clear.size() / 2]);
}

namespace {
/* Four bars compared with four bars -- sixteen beats, or eight seconds
 * where there is no beat: a phrase, as a chorus's lines are. */
constexpr int STRETCH = 16;
/* Two stretches the same harmony, with the track's own average taken out
 * of both, so being in one key is not being alike; and, between them,
 * the music gone somewhere unlike it -- so a drone that changes slowly
 * does not come back, never having left. Set against the collection
 * (project.md sec 3i). */
constexpr float ALIKE = 0.6f;
/* Gone somewhere: what came between at least this much less alike than
 * the return is. A verse sharing chords with its chorus is still 0.3
 * like it (the test's song); an absolute line there missed a chorus. */
constexpr float LEFT = 0.3f;
/* More than this many units -- a set, not a tune -- nothing is said: the
 * two tables of likeness are units squared each, 9 MB at 1500 (twelve
 * minutes and a half at 120 BPM, an extended mix), where 4000 was 128 MB
 * together, too much for a phone. */
constexpr int MOST_UNITS = 1500;

/* How much of it comes back, and how often its hook does, from the
 * chromagram's blocks laid into beats where there is a beat, else half
 * seconds, which a tempo that drifts (a band, not a machine) keeps to
 * better than bars of a grid it does not have. */
void catchy_of(const std::vector<std::array<float, 12>> &blocks, snurra_beat_grid &grid, int rate) {
	const double unit = grid.valid() ? grid.period : 0.5 * rate;
	const double from = grid.valid() ? std::fmod(grid.first, unit) : 0;
	/* A block, KEY_WINDOW frames, is longer than a fast beat: each unit
	 * takes every block it overlaps. */
	const int n = int((double(blocks.size()) * KEY_WINDOW - from) / unit);
	if (n < 3 * STRETCH || n > MOST_UNITS) {
		qCDebug(beats_log, "catchiness: %d units, too few or too many to say", n);
		return;
	}
	std::vector<std::array<float, 12>> units(size_t(n), std::array<float, 12>{});
	for (int u = 0; u < n; ++u) {
		const double start = from + u * unit, end = start + unit;
		for (size_t i = size_t(start / KEY_WINDOW); i < blocks.size() && double(i) * KEY_WINDOW < end; ++i)
			for (int k = 0; k < 12; ++k) units[size_t(u)][size_t(k)] += blocks[i][size_t(k)];
	}
	/* The track's own average out of each, then each made unit length; a
	 * silent one stays all 0 and is like nothing. */
	std::array<double, 12> mean{};
	for (const auto &one : units) {
		double size = 0;
		for (float v : one) size += double(v) * v;
		if (size <= 0) continue;
		for (int k = 0; k < 12; ++k) mean[size_t(k)] += one[size_t(k)] / std::sqrt(size);
	}
	for (double &v : mean) v /= n;
	std::vector<std::array<float, 12>> unit_vector(size_t(n), std::array<float, 12>{});
	for (int u = 0; u < n; ++u) {
		double size = 0;
		for (float v : units[size_t(u)]) size += double(v) * v;
		if (size <= 0) continue;
		std::array<double, 12> centred{};
		double length = 0;
		for (int k = 0; k < 12; ++k) {
			centred[size_t(k)] = units[size_t(u)][size_t(k)] / std::sqrt(size) - mean[size_t(k)];
			length += centred[size_t(k)] * centred[size_t(k)];
		}
		if (length <= 1e-12) continue;
		for (int k = 0; k < 12; ++k) unit_vector[size_t(u)][size_t(k)] = float(centred[size_t(k)] / std::sqrt(length));
	}
	/* Each unit's likeness to each, then a stretch's to a stretch's: the
	 * mean along their diagonal, summed once for all. */
	std::vector<float> like(size_t(n) * size_t(n));
	for (int a = 0; a < n; ++a)
		for (int b = a; b < n; ++b) {
			float sum = 0;
			for (int k = 0; k < 12; ++k) sum += unit_vector[size_t(a)][size_t(k)] * unit_vector[size_t(b)][size_t(k)];
			like[size_t(a) * size_t(n) + size_t(b)] = like[size_t(b) * size_t(n) + size_t(a)] = sum;
		}
	const int starts = n - STRETCH + 1;
	std::vector<float> stretch(size_t(starts) * size_t(starts));
	for (int a = 0; a < starts; ++a)
		for (int b = a; b < starts; ++b) {
			float sum = 0;
			for (int k = 0; k < STRETCH; ++k) sum += like[size_t(a + k) * size_t(n) + size_t(b + k)];
			stretch[size_t(a) * size_t(starts) + size_t(b)] = stretch[size_t(b) * size_t(starts) + size_t(a)] = sum / STRETCH;
		}
	auto alike = [&](int a, int b) { return stretch[size_t(a) * size_t(starts) + size_t(b)]; };
	std::vector<bool> back(size_t(starts), false);
	std::vector<int> times(size_t(starts), 1);
	std::vector<float> sums(size_t(starts), 0.0f);
	for (int a = 0; a < starts; ++a) {
		/* Its other places, later or earlier, none overlapping it or each
		 * other, each come to from somewhere unlike it. */
		int last = -STRETCH;
		for (int side = -1; side <= 1; side += 2) {
			float least = 1;
			for (int b = a + side; b >= 0 && b < starts; b += side) {
				const float here = alike(a, b);
				if (std::abs(a - b) >= STRETCH && here >= ALIKE && least <= here - LEFT && !(side > 0 && b - last < STRETCH)) {
					back[size_t(a)] = true;
					++times[size_t(a)];
					sums[size_t(a)] += here;
					if (side > 0) last = b;
					/* Earlier ones counted once each, a stretch apart. */
					if (side < 0) b -= STRETCH - 1;
					continue;
				}
				least = std::min(least, here);
			}
		}
	}
	/* Where sections start: how unlike the four units before each are to
	 * the four after, at its highest for four units either way. */
	std::vector<float> novelty(size_t(starts), 0.0f);
	for (int u = 4; u < starts && u + 4 <= n; ++u) {
		float sum = 0;
		for (int i = 1; i <= 4; ++i)
			for (int j = 0; j < 4; ++j) sum += like[size_t(u - i) * size_t(n) + size_t(u + j)];
		novelty[size_t(u)] = 1 - sum / 16;
	}
	std::vector<float> sorted(novelty);
	std::sort(sorted.begin(), sorted.end());
	const float usual = sorted[sorted.size() / 2];
	std::vector<bool> starts_section(size_t(starts), false);
	int sections = 0;
	for (int u = 0; u < starts; ++u) {
		bool peak = novelty[size_t(u)] > usual + 0.2f;
		for (int v = std::max(0, u - 4); peak && v <= std::min(starts - 1, u + 4); ++v)
			if (novelty[size_t(v)] > novelty[size_t(u)]) peak = false;
		starts_section[size_t(u)] = peak || u == 0;
		sections += peak;
	}
	/* The hook: of the stretches starting a section -- any, in a loop with
	 * none -- the one most comes back to, its returns' likeness summed,
	 * and of those within a twentieth of it the first: where it is first
	 * heard, which a DJ jumps to. A stretch half over the chorus comes as
	 * often, but starts no section. */
	auto candidate = [&](int a) { return sections < 2 || starts_section[size_t(a)]; };
	float most = 0;
	for (int a = 0; a < starts; ++a)
		if (candidate(a)) most = std::max(most, sums[size_t(a)]);
	int best = 0;
	for (int a = 0; a < starts; ++a)
		if (candidate(a) && sums[size_t(a)] >= most * 0.95f) {
			best = a;
			break;
		}
	const int best_times = times[size_t(best)];
	/* Its material where first heard: the earliest stretch clearly like
	 * it, moved to the most like of the units about it. */
	int first = best;
	for (int b = 0; b < best; ++b)
		if (alike(best, b) >= 0.8f) {
			first = b;
			for (int c = std::max(0, b - 2); c <= std::min(starts - 1, b + 2); ++c)
				if (c != best && alike(best, c) > alike(best, first)) first = c;
			break;
		}
	grid.repeat = float(std::count(back.begin(), back.end(), true)) / float(starts);
	grid.hook = std::clamp(float(best_times - 1) / 3.0f, 0.0f, 1.0f);
	grid.hook_at = best_times > 1 ? from + first * unit : -1;
	qCDebug(beats_log, "catchiness: %d units, %.0f%% come back, the hook %d times from unit %d", n, 100.0 * grid.repeat, best_times, best);
}

/*
 * Where the key moves within a track (the holder, 2026-12-23: "of course
 * we rescan for any additional benefit"): one key for a whole file is
 * wrong for a mix of many tunes and a song gone up a step. A bar at a
 * time (two seconds where there is no beat), the chromagram's blocks of
 * the eight bars about it, each block counted alike; its key changes only
 * where another fits those bars KEY_OVER better than the one it is in,
 * four bars running -- a key and its relative minor have the same notes
 * -- and a stretch under eight bars is the one before's. Empty where all
 * of it is the track's key. The bars are held to the profiles, which may
 * read the whole as another key than the network's (`whole`): that one is
 * the track's own under another name, and bars in it have not moved.
 */
constexpr double KEY_OVER = 0.05;
constexpr int KEY_AROUND = 4, KEY_HELD = 4, KEY_SHORTEST = 8;

std::vector<snurra_key_part> key_parts_of(const onsets_t &found, const snurra_beat_grid &grid, int rate) {
	const std::vector<std::array<float, 12>> &blocks = found.key_blocks;
	std::vector<snurra_key_part> parts;
	const double unit = grid.valid() ? 4 * grid.period : 2.0 * rate;
	const double from = grid.valid() ? std::fmod(grid.first, unit) : 0;
	const int n = int((double(blocks.size()) * KEY_WINDOW - from) / unit);
	if (n < 4 * KEY_SHORTEST) return parts;
	/* Each block made unit length, and summed along. */
	std::vector<std::array<double, 12>> sums(blocks.size() + 1, std::array<double, 12>{});
	for (size_t i = 0; i < blocks.size(); ++i) {
		double size = 0;
		for (float v : blocks[i]) size += double(v) * v;
		sums[i + 1] = sums[i];
		if (size > 0)
			for (int k = 0; k < 12; ++k) sums[i + 1][size_t(k)] += blocks[i][size_t(k)] / std::sqrt(size);
	}
	auto notes_about = [&](int u, double notes[12]) {
		const double start = from + (u - KEY_AROUND) * unit, end = from + (u + 1 + KEY_AROUND) * unit;
		const size_t a = size_t(std::clamp(start / KEY_WINDOW, 0.0, double(blocks.size()))), b = size_t(std::clamp(end / KEY_WINDOW, 0.0, double(blocks.size())));
		for (int k = 0; k < 12; ++k) notes[k] = sums[b][size_t(k)] - sums[a][size_t(k)];
	};
	/* Each bar's key, the one it is in held over one barely better. */
	std::vector<int> in(size_t(n), -1);
	const int whole = grid.key_profile;
	int now = grid.key >= 0 ? whole : -1, wanted = -1, wanted_for = 0;
	for (int u = 0; u < n; ++u) {
		double notes[12];
		notes_about(u, notes);
		double fit = 0;
		const int here = snurra_key_of(notes, fit);
		if (now < 0 && here >= 0) now = here;
		/* Not to its relative: the same notes, which a few bars cannot
		 * tell apart, and the whole's mode was chosen by more than its
		 * notes (key_heard). */
		const bool better = here >= 0 && here != now && here != relative_of(now) && fit - snurra_key_fit(notes, now) >= KEY_OVER;
		if (!better) {
			wanted_for = 0;
		} else if (here == wanted) {
			++wanted_for;
		} else {
			wanted = here;
			wanted_for = 1;
		}
		if (wanted_for >= KEY_HELD) {
			now = wanted;
			wanted_for = 0;
			for (int back = std::max(0, u - KEY_HELD + 1); back <= u; ++back) in[size_t(back)] = now;
		}
		in[size_t(u)] = now;
	}
	if (grid.key >= 0) std::replace(in.begin(), in.end(), whole, grid.key);
	/* Runs of one key; one too short is the one before's. */
	std::vector<std::pair<int, int>> runs;   /* first bar, key */
	for (int u = 0; u < n; ++u)
		if (runs.empty() || runs.back().second != in[size_t(u)]) runs.push_back({ u, in[size_t(u)] });
	std::vector<std::pair<int, int>> kept;
	for (size_t r = 0; r < runs.size(); ++r) {
		const int length = (r + 1 < runs.size() ? runs[r + 1].first : n) - runs[r].first;
		if (length < KEY_SHORTEST && !kept.empty()) continue;
		if (!kept.empty() && kept.back().second == runs[r].second) continue;
		kept.push_back(runs[r]);
	}
	if (kept.size() < 2 && (kept.empty() || kept.front().second == grid.key)) return parts;
	for (const auto &[bar, key] : kept) parts.push_back({ bar == 0 ? 0.0 : from + bar * unit, key });
	QStringList said;
	for (const snurra_key_part &part : parts) said << QStringLiteral("%1 from %2 s").arg(snurra_key_name(part.key)).arg(part.from / rate, 0, 'f', 1);
	qCInfo(beats_log, "the key moves within it: %s", qPrintable(said.join(QStringLiteral(", "))));
	return parts;
}
}

static void on_the_beat(const onsets_t &found, snurra_beat_grid &grid);
static float syncopation_of(const onsets_t &found, const snurra_beat_grid &grid);

void snurra_fft(std::vector<std::complex<float>> &data) { fft(data); }

snurra_beat_grid snurra_find_beats(snurra_source &source, int rate, const std::function<bool()> &stop) {
	const onsets_t found = onsets(source, rate, stop);
	double fit = 0;
	const int key = key_heard(found, rate, fit);
	snurra_beat_grid grid = find_grid(found, rate, stop);
	on_the_beat(found, grid);
	grid.key = key;
	grid.key_fit = fit;
	if (key >= 0) grid.key_profile = nearest_profile(found.notes);
	grid.loudness = found.loudness;
	grid.loudness_known = found.loudness_known;
	grid.peak = found.peak;
	if (!(stop && stop())) catchy_of(found.blocks, grid, rate);
	if (!(stop && stop())) grid.key_parts = key_parts_of(found, grid, rate);
	grid.pulse = pulse_of(found, rate, stop);
	grid.syncopation = syncopation_of(found, grid);
	return grid;
}

namespace {
/* Frames [from, from + frames) of a source, as one of its own. */
class stretch_source : public snurra_source {
public:
	stretch_source(snurra_source &of, int64_t from, int64_t frames) : m_of(of), m_from(from), m_frames(frames) {}
	int read(float *out, int frames) override {
		const int n = m_at < m_frames ? m_of.read(out, int(std::min<int64_t>(frames, m_frames - m_at))) : 0;
		m_at += std::max(0, n);
		return std::max(0, n);
	}
	bool at_end() const override { return m_at >= m_frames; }
	void seek(int64_t frame) override {
		m_at = std::clamp<int64_t>(frame, 0, m_frames);
		m_of.seek(m_from + m_at);
	}
	int64_t position() const override { return m_at; }
	int64_t length() const override { return m_frames; }

private:
	snurra_source &m_of;
	const int64_t m_from, m_frames;
	int64_t m_at = 0;
};
}

/*
 * On the beat, or half a beat off it. The fold above takes the line where
 * most rises, and in a house track that is the open hat between two kicks,
 * in log magnitude as loud as they are and over every high bin: in some
 * twenty of 55 of the holder's club tracks the grid stood on the hats, and
 * what keeps to it, the followers' drums first, half a beat out (the
 * holder, 2026-12-17: "very often the followers, especially the drums seem
 * to be in the wrong time"). So each of seven bands is asked by itself
 * where it rises more, on the line or halfway to the next, and they count
 * alike however many bins they have. On the 523 clips of the Ballroom set
 * in four time, their beats marked by hand, right for 95 in a hundred.
 */
/*
 * Syncopation (snurra_beat_grid::syncopation): in each band below 3.5 kHz
 * -- the kick, the bass, the snare's body, what plays the riff; not the
 * hats, whose offbeats are no syncopation -- each beat's sixteenths, a
 * strike on a weak one with the stronger after it empty: the "and" or the
 * "a" with the next beat empty, the "e" with the "and" empty, weighed by
 * how much weaker (Longuet-Higgins and Lee's metric weights: beat 0,
 * "and" -1, "e" and "a" -2). As a share of all that is struck. A shuffle
 * plays its "e" and "a" late, up to a triplet's: they are looked for that
 * far on.
 */
static float syncopation_of(const onsets_t &found, const snurra_beat_grid &grid) {
	if (!grid.valid()) return -1;
	const double period = grid.period / HOP, first = (grid.first - WINDOW / 2.0) / HOP;
	if (period < 8) return -1;
	double off = 0, all = 0;
	for (size_t b = 0; b < 5; ++b) {
		const std::vector<float> &band = found.bands[b];
		if (band.size() < 64) continue;
		/* Each band by its own strong strikes. */
		std::vector<float> sorted(band);
		std::nth_element(sorted.begin(), sorted.begin() + std::ptrdiff_t(sorted.size() * 95 / 100), sorted.end());
		const double strong = std::max(1e-9, double(sorted[sorted.size() * 95 / 100]));
		auto at = [&band, strong](double from, double to) {
			float most = 0;
			for (int i = std::max(0, int(std::floor(from))); i <= std::min(int(band.size()) - 1, int(std::ceil(to))); ++i) most = std::max(most, band[size_t(i)]);
			return std::min(1.0, double(most) / strong);
		};
		const double sixteenth = period / 4, swing = period / 12;
		for (double place = first; place + 2 * period < double(band.size()); place += period) {
			if (place < 1) continue;
			const double one = at(place - 1, place + 1);
			const double e = at(place + sixteenth - 1, place + sixteenth + swing);
			const double and_ = at(place + 2 * sixteenth - 1, place + 2 * sixteenth + 1);
			const double a = at(place + 3 * sixteenth - 1, place + 3 * sixteenth + swing);
			const double next = at(place + period - 1, place + period + 1);
			off += and_ * (1 - next) * 1 + a * (1 - next) * 2 + e * (1 - and_) * 1;
			all += one + e + and_ + a;
		}
	}
	return all > 0 ? float(std::min(1.0, off / all)) : -1.0f;
}

static void on_the_beat(const onsets_t &found, snurra_beat_grid &grid) {
	if (!grid.valid()) return;
	const double period = grid.period / HOP, first = (grid.first - WINDOW / 2.0) / HOP;
	double sum = 0;
	for (const std::vector<float> &band : found.bands) {
		double on = 0, off = 0;
		/* The most within some 30 ms of a place. */
		auto at = [&band](double place) {
			const int middle = int(std::lround(place));
			float most = 0;
			for (int i = std::max(0, middle - 1); i <= std::min(int(band.size()) - 1, middle + 1); ++i) most = std::max(most, band[size_t(i)]);
			return double(most);
		};
		for (double place = first; place + period < double(band.size()); place += period) {
			on += at(place);
			off += at(place + period / 2);
		}
		if (on + off > 0) sum += (on - off) / (on + off);
	}
	qCDebug(beats_log, "on the beat rather than between by %.2f of %d", sum, BANDS);
	if (sum < 0) grid.first = std::fmod(grid.first + grid.period / 2, grid.period);
}

std::vector<std::pair<int64_t, int64_t>> snurra_glanced(int64_t length, int rate) {
	const int64_t piece = 24 * int64_t(rate);
	if (length < 3 * piece) return { { 0, length } };
	return { { length / 4 - piece / 2, piece }, { length * 3 / 4 - piece / 2, piece } };
}

snurra_beat_grid snurra_glance_beats(snurra_source &source, int rate, const std::function<bool()> &stop) {
	const std::vector<std::pair<int64_t, int64_t>> where = snurra_glanced(source.length(), rate);
	if (where.size() < 2) return snurra_find_beats(source, rate, stop);   /* all of it: no guess */
	std::vector<onsets_t> heard;
	for (const auto &[from, frames] : where) {
		stretch_source piece(source, from, frames);
		heard.push_back(onsets(piece, rate, stop));
		if (stop && stop()) return snurra_beat_grid{};
	}
	/* The key, the loudness and what comes back, of both together; the
	 * beat of each, for where they meet there is none. */
	onsets_t together = heard[0];
	for (int note = 0; note < 12; ++note) together.notes[note] += heard[1].notes[note];
	together.blocks.insert(together.blocks.end(), heard[1].blocks.begin(), heard[1].blocks.end());
	snurra_beat_grid grid;
	grid.rate = rate;
	if (together.key_ear && heard[1].key_ear) together.key_ear->join(*heard[1].key_ear);
	else if (heard[1].key_ear) together.key_ear = heard[1].key_ear;
	std::array<float, 24> keys;
	grid.key = likeliest_key(together, keys, grid.key_fit);
	if (grid.key >= 0) grid.key_profile = nearest_profile(together.notes);
	grid.loudness_known = heard[0].loudness_known || heard[1].loudness_known;
	const double loud[2] = { heard[0].loudness_known ? std::pow(10, heard[0].loudness / 10) : 0, heard[1].loudness_known ? std::pow(10, heard[1].loudness / 10) : 0 };
	if (grid.loudness_known) grid.loudness = 10 * std::log10((loud[0] + loud[1]) / 2);
	/* The loudest of what was not heard is not known: no boost past it. */
	grid.peak = std::max({ heard[0].peak, heard[1].peak, 1.0 });
	catchy_of(together.blocks, grid, rate);
	grid.hook_at = -1;   /* a place in the pieces is none in the track */
	snurra_beat_grid found[2];
	for (size_t i = 0; i < 2; ++i) {
		found[i] = find_grid(heard[i], rate, stop);
		on_the_beat(heard[i], found[i]);
		found[i].first += double(where[i].first);
		grid.pulse = std::max(grid.pulse, pulse_of(heard[i], rate, stop));
	}
	grid.complete = false;
	const snurra_beat_grid &a = found[0], &b = found[1];
	grid.confidence = 1;
	if (!a.valid() && !b.valid()) return grid;
	if (a.valid() && b.valid() && std::abs(a.period / b.period - 1) < 0.01) {
		/* One tempo, two beats far apart: the whole number of beats between
		 * them says the period as finely as their distance. */
		const double mean = (a.period + b.period) / 2, beats = std::round((b.first - a.first) / mean);
		grid.period = beats > 0 ? (b.first - a.first) / beats : mean;
		grid.first = a.first;
		grid.confidence = std::min(a.confidence, b.confidence);
	} else {
		const snurra_beat_grid &clearer = !b.valid() || (a.valid() && a.confidence >= b.confidence) ? a : b;
		grid.period = clearer.period;
		grid.first = clearer.first;
		grid.confidence = clearer.confidence;
	}
	grid.first = std::fmod(grid.first, grid.period);
	return grid;
}

int snurra_catchiness(const snurra_beat_grid &grid, double lyrics_repeat, snurra_catchy_parts *parts, double voice, double in_time, double sung, double balance) {
	snurra_catchy_parts got;
	got.repeat = grid.repeat;
	got.hook = grid.hook;
	/* A beat that stands out: none at all 0, the detector's "clear" (6)
	 * a third of the way, 12 and over 1. */
	/* Measured where no grid was laid as well: a band's drifting tempo
	 * has none, its beat still heard. */
	if (grid.repeat >= 0) got.pulse = float(std::clamp(((grid.pulse >= 0 ? grid.pulse : grid.confidence) - 3) / 9, 0.0, 1.0));
	/* In a key: the profile's fit, from 0.3 (none to speak of) to 0.9. */
	if (grid.repeat >= 0) got.tonal = float(std::clamp((grid.key_fit - 0.3) / 0.6, 0.0, 1.0));
	got.words = lyrics_repeat >= 0 ? float(std::clamp(lyrics_repeat, 0.0, 1.0)) : -1.0f;
	/* The vocals' share of the energy: Demucs leaves an instrumental some
	 * 0.05 of leakage, a song's voice is a third and more of it. */
	got.voice = voice >= 0 ? float(std::clamp((voice - 0.05) / 0.3, 0.0, 1.0)) : -1.0f;
	got.in_time = in_time >= 0 ? float(std::clamp(in_time, 0.0, 1.0)) : -1.0f;
	got.sung = sung >= 0 && got.voice > 0 ? float(std::clamp(sung, 0.0, 1.0)) : -1.0f;
	/* Syncopation's groove: none at 0.12 and under (four on the floor),
	 * most at 0.27 (2-step garage, breakbeats), none again from 0.42 -- by
	 * ten tracks of the collection, 2026-12-18 (project.md sec 3i). */
	if (grid.syncopation >= 0) got.groove = float(std::clamp(1 - std::abs(double(grid.syncopation) - 0.27) / 0.15, 0.0, 1.0));
	if (parts) *parts = got;
	/* The effects measured (beats.h): vocal prominence, melodic
	 * repetitivity, timbral recurrence, harmonic conventionality. What
	 * snurra hears of each is a stand-in: repetition by harmony or by
	 * words -- a line sung again is nearly always its melody again -- and
	 * recurrence by how often the hook's passage comes. */
	const std::pair<float, double> weighed[] = { { std::max(got.repeat, got.words), 0.12 }, { got.hook, 0.05 }, { got.tonal, 0.05 } };
	double sum = 0, weights = 0;
	for (const auto &[value, weight] : weighed) {
		if (value < 0) continue;
		sum += double(value) * weight;
		weights += weight;
	}
	if (grid.repeat < 0 || weights <= 0) return -1;
	double score = 100 * sum / weights;
	/* A voice that stands out, toward the top by the study's share for it;
	 * none, or the leakage Demucs leaves, nothing either way. */
	constexpr double VOICE_SHARE = 0.14 / (0.14 + 0.12 + 0.05 + 0.05);
	if (got.voice > 0) score += VOICE_SHARE * double(got.voice) * (100 - score);
	/* A bad voice spoils it (the holder, 2026-12-18): sung out of tune or
	 * off the key, as much as 40 of it gone, the more as the voice stands
	 * out. */
	if (got.sung >= 0) score *= 1 - 0.4 * double(got.voice) * (1 - double(got.sung));
	/* Groove, the holder's (2026-12-18: syncopation "often actually
	 * increase[s] catchiness substantially rather than reducing" it): up
	 * to a quarter of the way to the top, never down. */
	if (got.groove > 0) score += 0.25 * double(got.groove) * (100 - score);
	/* Off each other's beat, as much as 40 of it gone. */
	if (got.in_time >= 0) score *= 0.6 + 0.4 * double(got.in_time);
	/* A spectrum out of balance, the same (the holder, 2026-12-31: the
	 * meter "isn't good enough to detect frequency problems in music"):
	 * the study compares sections of finished records, so it has no
	 * effect for it. */
	got.balance = balance >= 0 ? float(std::clamp(balance, 0.0, 1.0)) : -1.0f;
	if (got.balance >= 0) score *= 0.6 + 0.4 * double(got.balance);
	if (parts) parts->balance = got.balance;
	return int(std::lround(score));
}

static snurra_beat_grid find_grid(const onsets_t &found, int rate, const std::function<bool()> &stop) {
	const snurra_beat_grid whole = grid_of(found, rate, stop);
	const double hops_a_second = double(rate) / HOP;
	const size_t minute = size_t(hops_a_second * 60);
	constexpr size_t LONG_MINUTES = 8;
	constexpr size_t PLACES = 12;
	/* Tried and not kept, 2026-12-15 and 16: doubling a tempo whose half-
	 * beat line is a snare ("Vocoder Wave", "Beats Of Burden"). Their
	 * half-beat lines have neither a kick's body nor a snare's crack to
	 * speak of (10 to 60 % of one, 15 to 30 % of the other): the sound's
	 * beat is the slow one, and twice it is a DJ's convention, which
	 * "Twice the BPM" sets and keeps.
	 * And a tune's, not only a set's: breakbeats clear in any twenty
	 * seconds of them (confidence 9.4 for one of BREAKBEAT 09's) and
	 * smeared over the whole, where the breaks move their accents --
	 * eight of that album's nine had no grid (2026-12-16). Pieces of an
	 * eighth of the tune, twenty seconds at least. */
	const size_t size = found.all.size();
	if (whole.valid() || size < size_t(hops_a_second * 80)) return whole;
	const size_t piece = size >= minute * LONG_MINUTES ? minute : std::clamp(size / 8, size_t(hops_a_second * 20), minute);
	const size_t step = std::max(piece / 2, (size - piece) / (PLACES - 1));
	struct place_t {
		size_t from;
		snurra_beat_grid grid;
	};
	std::vector<place_t> clear;
	size_t looked = 0;
	for (size_t from = 0; from + piece <= size; from += step) {
		if (stop && stop()) return snurra_beat_grid{};
		onsets_t part;
		part.all.assign(found.all.begin() + long(from), found.all.begin() + long(from + piece));
		part.body.assign(found.body.begin() + long(from), found.body.begin() + long(from + piece));
		for (size_t b = 0; b < BANDS; ++b)
			if (found.bands[b].size() >= from + piece) part.bands[b].assign(found.bands[b].begin() + long(from), found.bands[b].begin() + long(from + piece));
		++looked;
		const snurra_beat_grid grid = grid_of(part, rate, stop);
		if (grid.valid()) clear.push_back({ from, grid });
	}
	if (clear.size() < 3 || clear.size() * 2 < looked) return whole;
	std::vector<double> periods;
	for (const place_t &place : clear) periods.push_back(place.grid.period);
	std::sort(periods.begin(), periods.end());
	const double middle = periods[periods.size() / 2];
	std::vector<const place_t *> agreeing;
	std::vector<double> confidences;
	for (const place_t &place : clear)
		if (std::abs(place.grid.period / middle - 1) <= 0.01) {
			agreeing.push_back(&place);
			confidences.push_back(place.grid.confidence);
		}
	if (agreeing.size() < 3 || agreeing.size() * 2 < looked) return whole;
	std::sort(confidences.begin(), confidences.end());
	snurra_beat_grid grid;
	grid.rate = rate;
	grid.period = middle;
	grid.confidence = confidences[confidences.size() / 2];
	const double first = double(agreeing.front()->from) * HOP + agreeing.front()->grid.first;
	grid.first = std::fmod(first, grid.period);
	/* A tune's tempo held from end to end: the period nearest the
	 * pieces', within half a per cent, whose fold of the whole stands
	 * highest, and its phase -- a piece's alone, a thousandth off, is a
	 * beat late after a thousand. Where no such fold is clearer than the
	 * pieces' place in it, a set whose phase moves keeps theirs. */
	if (size < minute * LONG_MINUTES) {
		const double period = middle / HOP;
		const fold_t before = fold(found.all, period);
		fold_t best = before;
		double best_period = period;
		constexpr int STEPS = 400;
		for (int i = 0; i <= STEPS; ++i) {
			if (stop && stop()) return snurra_beat_grid{};
			const double candidate = period * (0.995 + 0.01 * i / STEPS);
			const fold_t tried = fold(found.all, candidate);
			if (tried.peak > best.peak) {
				best = tried;
				best_period = candidate;
			}
		}
		grid.period = best_period * HOP;
		grid.first = std::fmod(best.phase * HOP + WINDOW / 2.0, grid.period);
	}
	qCInfo(beats_log, "a beat from pieces: %zu of %zu agree on %.2f BPM (the whole %.1f)", agreeing.size(), looked, grid.bpm(), whole.confidence);
	return grid;
}

QString snurra_kept_file() {
	QString dir = qEnvironmentVariable("SNURRA_CACHE");
	if (dir.isEmpty()) dir = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/snurra");
	const QString file = dir + QStringLiteral("/beats.ini");
	/* One of them held open for good: Qt reads such a file once for all that
	 * are open at a time, and lets a large one go with the last. Opened and
	 * closed for each tune it was read for each, 4 MB of it, and a library of
	 * 10714 stood empty for minutes (the holder, 2026-12-20: "Snurra shows no
	 * music now?"). */
	static QMutex lock;
	static QHash<QString, QSettings *> held;
	QMutexLocker hold(&lock);
	if (!held.contains(file)) {
		QDir().mkpath(dir);
		held.insert(file, new QSettings(file, QSettings::IniFormat));
	}
	return file;
}

/* The key: a hash of the path and the track, so any path is a plain key --
 * a lasting name as it is, which made absolute would change with the
 * folder snurra was started in. */
QString snurra_kept_key(const QString &path, int audio_track) {
	const QString who = snurra_name_lasts(path) ? path : QFileInfo(path).absoluteFilePath();
	const QByteArray what = (who + QLatin1Char('|') + QString::number(audio_track)).toUtf8();
	return QString::fromLatin1(QCryptographicHash::hash(what, QCryptographicHash::Sha1).toHex());
}

QString snurra_kept_stamp(const QString &path) {
	/* A lasting name's content is its name: nothing to compare. */
	if (snurra_name_lasts(path)) return QStringLiteral("0 0");
	const QFileInfo info(path);
	return snurra_stamp_before(path, info.size(), info.lastModified().toMSecsSinceEpoch());
}

namespace {

/* Each value worked out, its own version (the holder, 2026-12-15: "a
 * tiny 16bit version next to each type of calculated value, so that
 * when we improve an algorithm we invalidate old scans"): raised when
 * that value would come out differently, so what an older one kept is
 * worked out again -- and only it; the others kept stay good. Until then
 * one number stood for them all, and a change to one -- the catchiness
 * meter's -- threw away every grid, those set by hand with them. Kept as
 * a letter and the number before each group of a line: t tempo, k key,
 * l loudness, c catchiness. A line of the one-number form "a6" is of
 * version 1 of each, what that analysis made. */
/* 2: on the beat, not between (on_the_beat); 3: the tempo against its
 * half and double by whether the line between has a beat of its own,
 * and 70 and 180 BPM themselves inside the range (between_is_a_beat);
 * 4: drum and bass's two-step not halved (DNB_SLOWEST). */
constexpr uint16_t TEMPO_VERSION = 4;
/* One more for Matroska and WebM alone: until 2026-12-20 their Opus was
 * read 6.5 ms later than it plays (source.cpp, learn_packets). */
int tempo_version(const QString &path) {
	const QString ending = QFileInfo(path).suffix().toLower();
	return ending == QLatin1String("webm") || ending == QLatin1String("mkv") || ending == QLatin1String("mka") ? TEMPO_VERSION + 1 : TEMPO_VERSION;
}
/* 2: where it moves within the track, its parts after the fit; 3: a key
 * or its relative by where its harmony opens and closes
 * (key_heard), and no part moving to its relative; 5: by the network
 * (#key-net). */
constexpr uint16_t KEY_VERSION = 5;
constexpr uint16_t LOUDNESS_VERSION = 1;
constexpr uint16_t CATCHY_VERSION = 1;
constexpr uint16_t SYNCOPATION_VERSION = 1;
constexpr uint16_t VOICE_VERSION = 2;   /* 2: how well it is sung kept beside the share */

}   // namespace

float snurra_loudness_gain(const snurra_beat_grid &grid, double reference) {
	if (!grid.loudness_known) return 1;
	double db = reference - grid.loudness;
	if (db > 0) {
		/* A boost only as far as the highest sample has room, 12 dB at most. */
		const double room = grid.peak > 0 ? -20 * std::log10(grid.peak) : 12;
		db = std::min({ db, std::max(0.0, room), 12.0 });
	}
	return float(std::pow(10.0, db / 20));
}

/* On unless set false -- as Mixxx's ReplayGain is on from the start, so a
 * mix's next tune comes in at the level of the one playing rather than at
 * whatever level it was mastered to. */
bool snurra_loudness_matched() {
	return QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("loudness/match"), true).toBool();
}

float snurra_loudness_trim(const snurra_beat_grid &grid) {
	if (!snurra_loudness_matched()) return 1;
	const QVariant asked = QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("loudness/to"));
	bool number = false;
	const double to = asked.toDouble(&number);
	return snurra_loudness_gain(grid, number && std::isfinite(to) ? std::clamp(to, -30.0, -5.0) : SNURRA_LOUDNESS_REFERENCE);
}

int snurra_key_shifted(int key, int semitones) {
	if (key < 0 || key > 23) return -1;
	return (key / 12) * 12 + ((key % 12 + semitones) % 12 + 12) % 12;
}

/* A major key's place on the Camelot wheel: C is 8, each fifth up one
 * more; a minor key's is its relative major's, three semitones up. */
static int camelot_number(int key) {
	const int major = key < 12 ? key : (key + 3) % 12;
	return (major * 7 + 7) % 12 + 1;
}

int snurra_key_order(int key) {
	if (key < 0 || key > 23) return 1000;
	return camelot_number(key) * 2 + (key < 12 ? 1 : 0);
}

bool snurra_keys_mix(int a, int b) {
	if (a < 0 || a > 23 || b < 0 || b > 23) return false;
	const int x = camelot_number(a), y = camelot_number(b);
	if (x == y) return true;   /* the same, or its relative across */
	const int apart = (x - y + 12) % 12;
	return (a < 12) == (b < 12) && (apart == 1 || apart == 11);
}

QString snurra_key_name(int key, int semitones) {
	key = snurra_key_shifted(key, semitones);
	if (key < 0) return QString();
	static const char *const NOTES[12] = { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };
	return QStringLiteral("%1%2 %3%4")
	        .arg(camelot_number(key))
	        .arg(key < 12 ? QLatin1Char('B') : QLatin1Char('A'))
	        .arg(QLatin1String(NOTES[key % 12]))
	        .arg(key < 12 ? QString() : QStringLiteral("m"));
}

int snurra_key_parse(const QString &name) {
	/* The Camelot part decides, the name after it being the same key. */
	const QString camelot = name.trimmed().section(QLatin1Char(' '), 0, 0).toUpper();
	for (int key = 0; key < 24; ++key)
		if (camelot == QStringLiteral("%1%2").arg(camelot_number(key)).arg(key < 12 ? QLatin1Char('B') : QLatin1Char('A')))
			return key;
	return -1;
}

namespace {

std::mutex heard_lock;
snurra_heard_grids heard_set;

bool kept_beats(const QString &path, int audio_track, int rate, snurra_beat_grid &grid) {
	if (!QFileInfo(path).isFile() && !snurra_name_lasts(path)) return false;
	QSettings kept(snurra_kept_file(), QSettings::IniFormat);
	QStringList value = kept.value(snurra_kept_key(path, audio_track)).toString().split(QLatin1Char(' '));
	if (value.size() < 3 || QStringList(value.mid(0, 2)).join(QLatin1Char(' ')) != snurra_kept_stamp(path)) return false;
	/* The one-number form, analysis 6: size time a6 period first
	 * confidence rate key fit loudness peak repeat hook hook_at pulse --
	 * read as version 1 of each. Older ones are found again. */
	if (value.at(2) == QLatin1String("a6") && value.size() == 15)
		value = QStringList(value.mid(0, 2)) << QStringLiteral("t1") << value.mid(3, 4) << QStringLiteral("k1") << value.mid(7, 2)
		                                      << QStringLiteral("l1") << value.mid(9, 2) << QStringLiteral("c1") << value.mid(11, 4);
	/* size time, then each group: its letter and version, its fields. */
	QHash<QChar, QStringList> groups;
	QHash<QChar, int> versions;
	QChar at;
	for (int i = 2; i < value.size(); ++i) {
		const QString &one = value.at(i);
		if (!one.isEmpty() && one.at(0).isLetter() && one.size() > 1 && one.mid(1).toInt() > 0) {
			at = one.at(0);
			versions.insert(at, one.mid(1).toInt());
			groups.insert(at, {});
		} else if (!at.isNull()) {
			groups[at] << one;
		}
	}
	auto current = [&](QChar letter, uint16_t version, int fields) {
		return versions.value(letter) == version && groups.value(letter).size() == fields;
	};
	/* Without the tempo, nothing: every other value is read in its pass. */
	if (!current(QLatin1Char('t'), tempo_version(path), 4)) return false;
	const QStringList tempo = groups.value(QLatin1Char('t'));
	const int found_at = tempo.at(3).toInt();
	if (found_at <= 0) return false;
	const double scale = double(rate) / found_at;
	grid.period = tempo.at(0).toDouble() * scale;
	grid.first = tempo.at(1).toDouble() * scale;
	grid.confidence = tempo.at(2).toDouble();
	grid.rate = rate;
	grid.complete = true;
	/* key fit, the profile's key, then how many parts and each one's
	 * frame and key */
	const QStringList key = groups.value(QLatin1Char('k'));
	if (versions.value(QLatin1Char('k')) == KEY_VERSION && key.size() >= 4 && key.size() == 4 + 2 * key.at(3).toInt()) {
		grid.key = std::clamp(key.at(0).toInt(), -1, 23);
		grid.key_fit = key.at(1).toDouble();
		grid.key_profile = std::clamp(key.at(2).toInt(), -1, 23);
		for (int i = 0; i < key.at(3).toInt(); ++i)
			grid.key_parts.push_back({ key.at(4 + 2 * i).toDouble() * scale, std::clamp(key.at(5 + 2 * i).toInt(), -1, 23) });
	} else if (versions.value(QLatin1Char('k')) == 1 && key.size() == 2) {
		/* The whole's key, from before its parts were looked for: still
		 * right as the whole's, and shown until it is found again. */
		grid.key = std::clamp(key.at(0).toInt(), -1, 23);
		grid.key_fit = key.at(1).toDouble();
		grid.complete = false;
	} else {
		grid.complete = false;
	}
	if (current(QLatin1Char('l'), LOUDNESS_VERSION, 2)) {
		const QStringList loud = groups.value(QLatin1Char('l'));
		grid.loudness = loud.at(0).toDouble(&grid.loudness_known);
		grid.peak = loud.at(1).toDouble();
	} else {
		grid.complete = false;
	}
	if (current(QLatin1Char('c'), CATCHY_VERSION, 4)) {
		const QStringList catchy = groups.value(QLatin1Char('c'));
		grid.repeat = catchy.at(0).toFloat();
		grid.hook = catchy.at(1).toFloat();
		grid.hook_at = catchy.at(2).toDouble();
		if (grid.hook_at >= 0) grid.hook_at *= scale;
		grid.pulse = catchy.at(3).toFloat();
	} else {
		grid.complete = false;
	}
	if (current(QLatin1Char('s'), SYNCOPATION_VERSION, 1)) grid.syncopation = groups.value(QLatin1Char('s')).at(0).toFloat();
	else grid.complete = false;
	if (!grid.complete) qCDebug(beats_log, "%s: kept from an older analysis in part, worked out again", qPrintable(path));
	return true;
}

}   // namespace

void snurra_set_heard_grids(snurra_heard_grids heard) {
	std::lock_guard<std::mutex> hold(heard_lock);
	heard_set = std::move(heard);
}

bool snurra_cached_beats(const QString &path, int audio_track, int rate, snurra_beat_grid &grid) {
	if (kept_beats(path, audio_track, rate, grid)) {
		snurra_hand_over(path, audio_track, grid);
		return true;
	}
	/* What a host heard is of the file's default sound. */
	if (audio_track > 0) return false;
	snurra_heard_grids heard;
	{
		std::lock_guard<std::mutex> hold(heard_lock);
		heard = heard_set;
	}
	if (!heard || !heard(path, rate, grid)) return false;
	snurra_hand_over(path, audio_track, grid);
	return true;
}

void snurra_keep_hand_beats(const QString &path, int audio_track, const snurra_beat_grid &grid) {
	if ((!QFileInfo(path).isFile() && !snurra_name_lasts(path)) || !grid.valid() || grid.rate <= 0) return;
	QSettings kept(snurra_kept_file(), QSettings::IniFormat);
	kept.setValue(QStringLiteral("hand/") + snurra_kept_key(path, audio_track),
	              QStringLiteral("%1 %2 %3 %4").arg(snurra_kept_stamp(path)).arg(grid.period, 0, 'g', 17).arg(grid.first, 0, 'g', 17).arg(grid.rate));
	qCInfo(beats_log, "%s: a grid set by hand kept, %.2f BPM", qPrintable(path), grid.bpm());
}

void snurra_forget_hand_beats(const QString &path, int audio_track) {
	QSettings(snurra_kept_file(), QSettings::IniFormat).remove(QStringLiteral("hand/") + snurra_kept_key(path, audio_track));
	qCInfo(beats_log, "%s: the grid set by hand let go of, what is found stands again", qPrintable(path));
}

bool snurra_hand_over(const QString &path, int audio_track, snurra_beat_grid &grid) {
	if (grid.rate <= 0) return false;
	QSettings kept(snurra_kept_file(), QSettings::IniFormat);
	const QStringList value = kept.value(QStringLiteral("hand/") + snurra_kept_key(path, audio_track)).toString().split(QLatin1Char(' '));
	/* size time period first rate */
	if (value.size() != 5 || QStringList(value.mid(0, 2)).join(QLatin1Char(' ')) != snurra_kept_stamp(path)) return false;
	const int at = value.at(4).toInt();
	if (at <= 0) return false;
	const double scale = double(grid.rate) / at;
	grid.period = value.at(2).toDouble() * scale;
	grid.first = value.at(3).toDouble() * scale;
	return grid.period > 0;
}

void snurra_cache_beats(const QString &path, int audio_track, const snurra_beat_grid &grid) {
	if ((!QFileInfo(path).isFile() && !snurra_name_lasts(path)) || grid.rate <= 0) return;
	QStringList parts{ QString::number(grid.key_profile), QString::number(grid.key_parts.size()) };
	for (const snurra_key_part &part : grid.key_parts) parts << QString::number(part.from, 'f', 0) << QString::number(part.key);
	QSettings kept(snurra_kept_file(), QSettings::IniFormat);
	kept.setValue(snurra_kept_key(path, audio_track),
	              QStringLiteral("%1 t%2 %3 %4 %5 %6 k%7 %8 %9 %20 l%10 %11 %12 c%13 %14 %15 %16 %17 s%18 %19")
	                      .arg(snurra_kept_stamp(path))
	                      .arg(tempo_version(path))
	                      .arg(grid.period, 0, 'g', 17)
	                      .arg(grid.first, 0, 'g', 17)
	                      .arg(grid.confidence, 0, 'g', 6)
	                      .arg(grid.rate)
	                      .arg(KEY_VERSION)
	                      .arg(grid.key)
	                      .arg(grid.key_fit, 0, 'g', 4)
	                      .arg(LOUDNESS_VERSION)
	                      .arg(grid.loudness_known ? QString::number(grid.loudness, 'f', 2) : QStringLiteral("-"))
	                      .arg(grid.peak, 0, 'g', 4)
	                      .arg(CATCHY_VERSION)
	                      .arg(grid.repeat, 0, 'g', 4)
	                      .arg(grid.hook, 0, 'g', 4)
	                      .arg(grid.hook_at, 0, 'g', 12)
	                      .arg(grid.pulse, 0, 'g', 4)
	                      .arg(SYNCOPATION_VERSION)
	                      .arg(grid.syncopation, 0, 'g', 4)
	                      .arg(parts.join(QLatin1Char(' '))));
}

snurra_beats::snurra_beats(const QString &source, int rate, std::function<void(const snurra_beat_grid &)> done,
                           int audio_track) {
	m_thread = std::thread([this, source, rate, done, audio_track] {
		snurra_name_thread("snurra beats");
		const auto through = qScopeGuard([this] { m_done.store(true, std::memory_order_release); });
		/* Kept from before: at once, where a set took 27 s to find. */
		snurra_beat_grid kept;
		if (snurra_cached_beats(source, audio_track, rate, kept) && kept.complete) {
			if (!m_stop.load()) done(kept);
			return;
		}
		std::unique_ptr<snurra_source> reader = snurra_open_source(source, rate, 0);
		if (!reader || reader->length() <= 0) return;
		if (audio_track >= 0 && reader->choose_audio_track(audio_track)) reader->seek(0);
		const auto stopped = [this] { return m_stop.load(std::memory_order_relaxed); };
		/* At a glance first, for who plays it now: the rest takes several
		 * seconds of a long one. */
		if (const snurra_beat_grid glance = snurra_glance_beats(*reader, rate, stopped); !glance.complete && glance.valid() && !m_stop.load()) done(glance);
		if (m_stop.load()) return;
		snurra_beat_grid grid = snurra_find_beats(*reader, rate, stopped);
		if (m_stop.load()) return;
		grid.rate = rate;
		snurra_cache_beats(source, audio_track, grid);
		snurra_hand_over(source, audio_track, grid);
		done(grid);
	});
}

snurra_beats::snurra_beats(std::shared_ptr<snurra_bytes> bytes, const QString &name, int rate,
                           std::function<void(const snurra_beat_grid &)> done) {
	m_thread = std::thread([this, bytes, name, rate, done] {
		snurra_name_thread("snurra beats");
		const auto through = qScopeGuard([this] { m_done.store(true, std::memory_order_release); });
		auto stopped = [this] { return m_stop.load(std::memory_order_relaxed); };
		std::unique_ptr<snurra_source> reader = snurra_open_source(bytes, name, rate, stopped);
		if (!reader || reader->length() <= 0) return;
		const snurra_beat_grid grid = snurra_find_beats(*reader, rate, stopped);
		if (!m_stop.load()) done(grid);
	});
}

snurra_beats::~snurra_beats() {
	m_stop.store(true);
	if (m_thread.joinable()) m_thread.join();
}

double snurra_measure_voice(const QString &stems, const std::function<bool()> &stop) {
	const QStringList names = snurra_stem_names(stems);
	const int vocals = int(names.indexOf(QStringLiteral("vocals")));
	if (vocals < 0) return -1;
	constexpr int RATE = 22050;   /* energy, not detail: half the decoding */
	double all = 0, voice = 0;
	std::vector<float> block(2 * 4096);
	for (int stem = 0; stem < names.size(); ++stem) {
		std::unique_ptr<snurra_source> source = snurra_open_source(stems, RATE, 0, stop);
		/* The mix is the first sound track, the stems after it. */
		if (!source || source->stand_in() || (!source->choose_audio_track(stem + 1) && source->audio_track() != stem + 1)) {
			qCWarning(beats_log, "the voice of %s: stem %d cannot be read", qPrintable(stems), stem);
			return -1;
		}
		source->seek(0);
		double energy = 0;
		for (int n; (n = source->read(block.data(), 4096)) > 0;) {
			if (stop && stop()) return -1;
			for (int i = 0; i < 2 * n; ++i) energy += double(block[size_t(i)]) * block[size_t(i)];
		}
		all += energy;
		if (stem == vocals) voice = energy;
	}
	const double share = all > 0 ? voice / all : -1;
	qCInfo(beats_log, "the voice of %s: %.2f of its stems' energy", qPrintable(stems), share);
	return share;
}

/* A frame's pitch by YIN (de Cheveigne and Kawahara, 2002): the
 * cumulative mean normalised difference's first dip under the threshold,
 * refined by a parabola; 0 where none -- breath, noise, a chord. */
static double yin_pitch(const float *x, int size, int rate, double low, double high) {
	const int shortest = std::max(2, int(rate / high)), longest = std::min(size / 2, int(rate / low));
	if (longest <= shortest + 2) return 0;
	std::vector<double> d(size_t(longest) + 2, 0.0);
	const int span = size - longest - 1;
	for (int tau = 1; tau <= longest + 1; ++tau) {
		double sum = 0;
		for (int i = 0; i < span; ++i) {
			const double diff = double(x[i]) - double(x[i + tau]);
			sum += diff * diff;
		}
		d[size_t(tau)] = sum;
	}
	double running = 0;
	std::vector<double> normal(d.size(), 1.0);
	for (size_t tau = 1; tau < d.size(); ++tau) {
		running += d[tau];
		normal[tau] = running > 0 ? d[tau] * double(tau) / running : 1;
	}
	constexpr double THRESHOLD = 0.12;
	for (int tau = shortest; tau <= longest; ++tau) {
		if (normal[size_t(tau)] >= THRESHOLD) continue;
		while (tau + 1 <= longest && normal[size_t(tau) + 1] < normal[size_t(tau)]) ++tau;
		const double a = normal[size_t(tau) - 1], b = normal[size_t(tau)], c = normal[size_t(tau) + 1];
		const double bend = a - 2 * b + c, shift = bend > 0 ? std::clamp(0.5 * (a - c) / bend, -1.0, 1.0) : 0;
		return double(rate) / (tau + shift);
	}
	return 0;
}

snurra_voice_judged snurra_judge_voice(const QString &stems, const snurra_beat_grid &grid, const std::function<bool()> &stop) {
	snurra_voice_judged judged;
	const int vocals = int(snurra_stem_names(stems).indexOf(QStringLiteral("vocals")));
	if (vocals < 0) return judged;
	constexpr int RATE = 22050, SIZE = 1024, HOP = 512;
	std::unique_ptr<snurra_source> source = snurra_open_source(stems, RATE, 0, stop);
	if (!source || source->stand_in() || (!source->choose_audio_track(vocals + 1) && source->audio_track() != vocals + 1)) {
		qCWarning(beats_log, "the voice of %s: its vocals stem cannot be read", qPrintable(stems));
		return judged;
	}
	source->seek(0);
	/* Every frame's loudness and pitch, mono. */
	std::vector<float> mono, block(2 * 4096);
	for (int n; (n = source->read(block.data(), 4096)) > 0;) {
		if (stop && stop()) return judged;
		for (int i = 0; i < n; ++i) mono.push_back(0.5f * (block[size_t(2 * i)] + block[size_t(2 * i + 1)]));
	}
	const size_t frames = mono.size() >= SIZE ? (mono.size() - SIZE) / HOP + 1 : 0;
	std::vector<double> level(frames), pitch(frames, 0.0);
	for (size_t f = 0; f < frames; ++f) {
		double sum = 0;
		for (int i = 0; i < SIZE; ++i) sum += double(mono[f * HOP + size_t(i)]) * mono[f * HOP + size_t(i)];
		level[f] = sum / SIZE;
	}
	/* Sung where it is within 25 dB of the voice's loud frames: Demucs
	 * leaves the rest a whisper of the instruments. */
	std::vector<double> sorted = level;
	std::sort(sorted.begin(), sorted.end());
	const double loud = sorted.empty() ? 0 : sorted[sorted.size() * 95 / 100];
	if (loud <= 1e-9) {
		qCInfo(beats_log, "the voice of %s: nothing sung to judge", qPrintable(stems));
		return judged;
	}
	for (size_t f = 0; f < frames; ++f) {
		if (stop && stop()) return judged;
		if (level[f] > loud * 0.003) pitch[f] = yin_pitch(mono.data() + f * HOP, SIZE, RATE, 80, 1000);
	}
	/* Notes held: runs of frames whose pitch stays within 50 cents of the
	 * run's start for a tenth of a second and more -- a glide or a
	 * vibrato's swing ends one. A note's pitch is its middle frames'
	 * median, in semitones from A 440. */
	struct note_t {
		double semitone, start, seconds;
	};
	std::vector<note_t> notes;
	auto semitone = [](double hz) { return 12 * std::log2(hz / 440); };
	const size_t least = size_t(0.1 * RATE / HOP);
	for (size_t f = 0; f < frames;) {
		if (pitch[f] <= 0) {
			++f;
			continue;
		}
		size_t end = f + 1;
		while (end < frames && pitch[end] > 0 && std::abs(semitone(pitch[end]) - semitone(pitch[f])) < 0.5) ++end;
		if (end - f >= least) {
			std::vector<double> held;
			for (size_t i = f + (end - f) / 4; i < end - (end - f) / 4; ++i) held.push_back(semitone(pitch[i]));
			std::nth_element(held.begin(), held.begin() + long(held.size() / 2), held.end());
			notes.push_back({ held[held.size() / 2], double(f * HOP) / RATE, double((end - f) * HOP) / RATE });
		}
		f = end;
	}
	judged.notes = int(notes.size());
	if (notes.size() < 12) {
		qCInfo(beats_log, "the voice of %s: %zu held notes, too few to judge", qPrintable(stems), notes.size());
		return judged;
	}
	/* The song's tuning, the circular mean of where in a semitone its
	 * notes sit, weighed by how long; then each note's distance from the
	 * nearest semitone of it. */
	double c = 0, s = 0;
	for (const note_t &note : notes) {
		c += note.seconds * std::cos(2 * M_PI * note.semitone);
		s += note.seconds * std::sin(2 * M_PI * note.semitone);
	}
	const double tuning = std::atan2(s, c) / (2 * M_PI);
	std::vector<double> off;
	double on_scale = 0, all = 0;
	static const int MAJOR[] = { 0, 2, 4, 5, 7, 9, 11 }, MINOR[] = { 0, 2, 3, 5, 7, 8, 10 };
	for (const note_t &note : notes) {
		const double tuned = note.semitone - tuning, nearest = std::round(tuned);
		off.push_back(100 * std::abs(tuned - nearest));
		if (grid.key >= 0) {
			/* Semitones from A; the key's tonic from C. */
			const int pitch_class = ((int(nearest) + 9) % 12 + 12) % 12, from_tonic = ((pitch_class - grid.key % 12) % 12 + 12) % 12;
			const int *scale = grid.key < 12 ? MAJOR : MINOR;
			if (std::find(scale, scale + 7, from_tonic) != scale + 7) on_scale += note.seconds;
			all += note.seconds;
		}
	}
	std::nth_element(off.begin(), off.begin() + long(off.size() / 2), off.end());
	judged.in_tune = off[off.size() / 2];
	if (all > 0) judged.in_key = on_scale / all;
	/* Where notes start against the grid's sixteenths. */
	if (grid.valid() && grid.rate > 0) {
		const double sixteenth = grid.period / grid.rate / 4, first = grid.first / grid.rate;
		std::vector<double> late;
		for (const note_t &note : notes) {
			const double at = (note.start - first) / sixteenth;
			late.push_back(std::abs(at - std::round(at)));
		}
		std::nth_element(late.begin(), late.begin() + long(late.size() / 2), late.end());
		judged.in_time = late[late.size() / 2];
	}
	qCInfo(beats_log, "the voice of %s: %d held notes, %.0f cents from a semitone, %.2f on the key's scale, %.2f of a sixteenth from one (tuning %+.0f cents)",
	       qPrintable(stems), judged.notes, judged.in_tune, judged.in_key, judged.in_time, 100 * tuning);
	return judged;
}

void snurra_cache_voice(const QString &track, double share, double sung) {
	if (share < 0 || (!QFileInfo(track).isFile() && !snurra_name_lasts(track))) return;
	QSettings kept(snurra_kept_file(), QSettings::IniFormat);
	kept.setValue(QStringLiteral("voice/") + snurra_kept_key(track, -1),
	              QStringLiteral("%1 v%2 %3 %4").arg(snurra_kept_stamp(track)).arg(VOICE_VERSION).arg(share, 0, 'g', 4).arg(sung, 0, 'g', 4));
}

double snurra_sung(const snurra_voice_judged &judged) {
	if (judged.notes < 12 || judged.in_tune < 0) return -1;
	const double tune = std::clamp((25 - judged.in_tune) / 15, 0.0, 1.0);
	if (judged.in_key < 0) return tune;
	return (tune + std::clamp((judged.in_key - 0.5) / 0.35, 0.0, 1.0)) / 2;
}

double snurra_hear_voice_of(const QString &track, const QString &stems, const std::function<bool()> &stop) {
	const double share = snurra_measure_voice(stems, stop);
	if (share < 0) return -1;
	snurra_beat_grid grid;
	if (!snurra_cached_beats(track, -1, 48000, grid)) qCDebug(beats_log, "the voice of %s: no beats kept, so not judged against its key", qPrintable(track));
	const double sung = share > 0.05 ? snurra_sung(snurra_judge_voice(stems, grid, stop)) : -1;
	if (stop && stop()) return -1;
	snurra_cache_voice(track, share, sung);
	return share;
}

static QStringList kept_voice(const QString &track) {
	QSettings kept(snurra_kept_file(), QSettings::IniFormat);
	const QStringList value = kept.value(QStringLiteral("voice/") + snurra_kept_key(track, -1)).toString().split(QLatin1Char(' '));
	/* size time version share sung */
	if (value.size() != 5 || QStringList(value.mid(0, 2)).join(QLatin1Char(' ')) != snurra_kept_stamp(track) || value.at(2) != QStringLiteral("v%1").arg(VOICE_VERSION))
		return {};
	return value;
}

double snurra_cached_sung(const QString &track) {
	const QStringList value = kept_voice(track);
	bool read = false;
	const double sung = value.isEmpty() ? -1 : value.at(4).toDouble(&read);
	return read ? sung : -1;
}

double snurra_cached_voice(const QString &track) {
	const QStringList value = kept_voice(track);
	bool read = false;
	const double share = value.isEmpty() ? -1 : value.at(3).toDouble(&read);
	return read ? share : -1;
}
