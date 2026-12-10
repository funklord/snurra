#include "snurra/ride.h"

#include <algorithm>
#include <cmath>

#include "snurra/clock.h"
#include "snurra/deck.h"

namespace {

using points_t = std::vector<std::pair<int64_t, double>>;

/* Along `points`, straight between two and held past either end. */
double along(const points_t &points, double frame) {
	if (points.empty()) return 1;
	if (frame <= double(points.front().first)) return points.front().second;
	if (frame >= double(points.back().first)) return points.back().second;
	const auto after = std::upper_bound(points.begin(), points.end(), frame,
	                                    [](double at, const std::pair<int64_t, double> &point) { return at < double(point.first); });
	const auto before = after - 1;
	const double t = (frame - double(before->first)) / double(after->first - before->first);
	return before->second + (after->second - before->second) * t;
}

/* The points a line through needs to stay within `most` of all of them. */
points_t thinned(const points_t &points, double most) {
	if (points.size() < 3) return points;
	std::vector<bool> keep(points.size(), false);
	keep.front() = keep.back() = true;
	std::vector<std::pair<size_t, size_t>> spans{ { 0, points.size() - 1 } };
	while (!spans.empty()) {
		const auto [from, to] = spans.back();
		spans.pop_back();
		double worst = 0;
		size_t at = from;
		for (size_t i = from + 1; i < to; ++i) {
			const double off = std::abs(points[i].second - along({ points[from], points[to] }, double(points[i].first)));
			if (off > worst) {
				worst = off;
				at = i;
			}
		}
		if (worst <= most) continue;
		keep[at] = true;
		spans.emplace_back(from, at);
		spans.emplace_back(at, to);
	}
	points_t made;
	for (size_t i = 0; i < points.size(); ++i)
		if (keep[i]) made.push_back(points[i]);
	return made;
}

}   // namespace

void snurra_ride::at(int64_t frame, double gain) {
	auto add = [this](int64_t at, double value) {
		if (!m_points.empty() && m_points.back().first >= at) m_points.back().second = value;
		else m_points.emplace_back(at, value);
	};
	if (frame < m_last_frame) {
		/* Gone back: the rest is this hand's again, from here. */
		const double before = gain_at(double(frame) - 1);
		while (!m_points.empty() && m_points.back().first >= frame) m_points.pop_back();
		if (!m_points.empty() || before != gain) add(frame - 1, before);
		if (!m_points.empty() || gain != 1) add(frame, gain);
	} else if (gain != m_last_gain) {
		if (m_last_frame >= 0) add(m_last_frame, m_last_gain);
		add(frame, gain);
	}
	m_last_frame = frame;
	m_last_gain = gain;
}

bool snurra_ride::silent_from(int64_t &frame) const {
	constexpr double SILENT = 0.005;   /* under the fader's first step */
	if (m_points.empty() || m_points.back().second > SILENT) return false;
	for (auto point = m_points.rbegin(); point != m_points.rend() && point->second <= SILENT; ++point) frame = point->first;
	return true;
}

double snurra_ride::gain_at(double frame) const {
	return along(m_points, frame);
}

std::vector<int64_t> snurra_ride::frames() const {
	std::vector<int64_t> all;
	for (const auto &point : m_points) all.push_back(point.first);
	return all;
}

void snurra_shape_level(snurra_tile_state &state, const std::function<double(double frame)> &gain, std::vector<int64_t> frames, int rate) {
	points_t was;
	for (const auto &point : state.envelope) was.emplace_back(snurra_us_to_frames(point.first, rate), double(point.second));
	for (const auto &point : was) frames.push_back(point.first);
	if (frames.empty()) return;
	std::sort(frames.begin(), frames.end());
	frames.erase(std::unique(frames.begin(), frames.end()), frames.end());
	points_t made;
	double most = 0;
	for (int64_t frame : frames) {
		made.emplace_back(frame, along(was, double(frame)) * gain(double(frame)));
		most = std::max(most, made.back().second);
	}
	/* Over the track's level: the level raised to hold it. */
	const int base = std::max(1, state.level);
	const int level = most > 1 ? std::min(100, int(std::ceil(base * most - 1e-6))) : base;
	for (auto &point : made) point.second = std::clamp(point.second * base / level, 0.0, 1.0);
	points_t kept = made;
	for (double off = 0.002; int(kept.size()) > snurra_deck::ENVELOPE_POINTS; off *= 1.5) kept = thinned(made, off);
	kept = kept.size() == made.size() ? thinned(made, 0.0005) : kept;
	state.level = level;
	state.envelope.clear();
	for (const auto &point : kept) state.envelope << qMakePair(qint64(snurra_frames_to_us(point.first, rate)), float(point.second));
}
