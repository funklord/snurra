#include "snurra/arrange.h"

#include <algorithm>
#include <cmath>

namespace {
/* Of a bar, what it starts with and what its second half does, each held
 * until the next: the harmony and no rhythm. */
template <typename bar_t> void hold_halves(bar_t &bar, float velocity) {
	int first = -1, second = -1;
	for (int s = 15; s >= 0; --s)
		if (bar[size_t(s)].on) (s < 8 ? first : second) = s;
	for (int s = 0; s < 16; ++s) {
		if (s != first && s != second) {
			bar[size_t(s)] = {};
			continue;
		}
		bar[size_t(s)].steps = float((s == first && second >= 0 ? second : 16) - s);
		bar[size_t(s)].velocity *= velocity;
	}
}
}

snurra_playing snurra_playing_of(const snurra_structure &structure, int part) {
	if (part < 0 || part >= int(structure.parts.size())) return SNURRA_PLAY_FULL;
	const snurra_section &one = structure.parts[size_t(part)];
	switch (one.kind) {
	case SNURRA_DROP:
	case SNURRA_HOOK:
	case SNURRA_CHORUS: return SNURRA_PLAY_FULL;
	case SNURRA_BREAKDOWN:
	case SNURRA_INTRO: return SNURRA_PLAY_THIN;
	case SNURRA_BRIDGE: return one.energy < 0.5f ? SNURRA_PLAY_THIN : SNURRA_PLAY_HELD;
	case SNURRA_FIRST_BEAT:
		/* The only part there is says nothing of how it is made. */
		return structure.parts.size() > 1 ? SNURRA_PLAY_HELD : SNURRA_PLAY_FULL;
	case SNURRA_VERSE:
	case SNURRA_OUTRO: return SNURRA_PLAY_HELD;
	case SNURRA_PART: break;
	}
	return one.energy > 0.6f ? SNURRA_PLAY_FULL : one.energy > 0.25f ? SNURRA_PLAY_HELD : SNURRA_PLAY_THIN;
}

std::vector<int64_t> snurra_part_bars(const snurra_structure &structure, const std::function<double(qint64 us)> &bar_of) {
	std::vector<int64_t> starts;
	for (const snurra_section &part : structure.parts) {
		int64_t at = std::llround(bar_of(part.at_us));
		if (!starts.empty()) {
			const int64_t length = at - starts.back();
			const int64_t phrase = std::llround(double(length) / 4) * 4;
			if (phrase >= 4 && std::llabs(length - phrase) <= 1) at = starts.back() + phrase;
			at = std::max(at, starts.back() + 1);
		}
		starts.push_back(at);
	}
	return starts;
}

snurra_place snurra_place_in_bars(const snurra_structure &structure, const std::vector<int64_t> &starts, int64_t bar, int every) {
	/* A part this short is no place to lead out of: it is one already. */
	constexpr int LEAST_BARS = 4;
	snurra_place place;
	int part = -1;
	for (size_t i = 0; i < starts.size() && i < structure.parts.size(); ++i)
		if (starts[i] <= bar) part = int(i);
	const int64_t from = part >= 0 ? starts[size_t(part)] : 0;
	if (part >= 0) {
		place.playing = snurra_playing_of(structure, part);
		const size_t next = size_t(part) + 1;
		if (next < starts.size() && next < structure.parts.size() && starts[next] == bar + 1 && starts[next] - from >= LEAST_BARS) {
			const snurra_playing then = snurra_playing_of(structure, int(next));
			place.leads = true;
			/* Up into a fuller one, a roll through half the bar; down, the
			 * floor taken away on its last beat; on as it was, a turn of a
			 * beat. */
			if (then > place.playing) place.fill = { 8, SNURRA_FILL_ROLL };
			else if (then < place.playing) place.fill = { 12, SNURRA_FILL_BREAK };
			else place.fill = { 12, part % 2 ? SNURRA_FILL_HITS : SNURRA_FILL_LINEAR };
			return place;
		}
	}
	/* The phrase's last bar, counted from where its part begins. */
	if (every > 0 && bar >= from && (bar - from + 1) % every == 0) {
		place.leads = true;
		place.fill = { 8, int(((bar - from) / every) % SNURRA_FILLS) };
	}
	return place;
}

void snurra_arrange_drums(snurra_drum_bar &bar, snurra_playing playing) {
	if (playing == SNURRA_PLAY_FULL) return;
	for (size_t s = 0; s < 16; ++s) {
		std::array<float, SNURRA_DRUM_PARTS> &hit = bar[s].velocity;
		if (s % 2) hit[SNURRA_DRUM_HAT] = 0;
		if (playing == SNURRA_PLAY_THIN) {
			hit[SNURRA_DRUM_KICK] = hit[SNURRA_DRUM_SNARE] = 0;
			hit[SNURRA_DRUM_HAT] *= 0.6f;
			continue;
		}
		/* The ghost notes and the kicks between the eighths. */
		if (hit[SNURRA_DRUM_SNARE] < 0.5f) hit[SNURRA_DRUM_SNARE] = 0;
		if (s % 2) hit[SNURRA_DRUM_KICK] = 0;
		hit[SNURRA_DRUM_HAT] *= 0.8f;
	}
}

void snurra_arrange_bass(snurra_bass_bar &bar, snurra_playing playing) {
	if (playing == SNURRA_PLAY_FULL) return;
	for (size_t s = 0; s < 16; ++s) {
		if (bar[s].ghost || (s % 2 && bar[s].on)) bar[s] = {};
		bar[s].glide = false;
	}
	if (playing == SNURRA_PLAY_THIN) hold_halves(bar, 0.7f);
}

void snurra_arrange_chords(snurra_chord_bar &bar, snurra_playing playing) {
	if (playing == SNURRA_PLAY_THIN) hold_halves(bar, 0.7f);
	if (playing == SNURRA_PLAY_HELD)
		for (snurra_chord_step &one : bar) one.velocity *= 0.85f;
}

void snurra_arrange_guitar(snurra_guitar_bar &bar, snurra_playing playing) {
	if (playing == SNURRA_PLAY_FULL) return;
	for (snurra_guitar_step &one : bar)
		if (one.dead) one = {};
	if (playing == SNURRA_PLAY_THIN) {
		hold_halves(bar, 0.7f);
		return;
	}
	for (snurra_guitar_step &one : bar) one.velocity *= 0.85f;
}
