#include "snurra/recording.h"
#include "snurra/app_state.h"

#include <algorithm>
#include <chrono>

snurra_recording::snurra_recording(int rate) : m_rate(std::max(1, rate)), m_room(int64_t(m_rate) * 10) {}

snurra_recording::~snurra_recording() {
	stop();
}

QString snurra_recording::error() const {
	std::lock_guard<std::mutex> lock(m_error_mutex);
	return m_error;
}

bool snurra_recording::start(const QString &path) {
	if (going()) return false;
	{
		std::lock_guard<std::mutex> lock(m_error_mutex);
		m_error.clear();
	}
	if (!m_file.open(path, m_rate, true)) {
		std::lock_guard<std::mutex> lock(m_error_mutex);
		m_error = m_file.error();
		return false;
	}
	m_path = path;
	if (m_ring.empty()) m_ring.assign(size_t(2 * m_room), 0.0f);
	/* A period put as the last one was stopped is not this one's. */
	m_got.store(m_put.load(std::memory_order_acquire), std::memory_order_release);
	m_taken.store(0);
	m_lost.store(0);
	m_failed.store(false);
	m_end.store(false);
	m_held.store(false);
	m_going.store(true, std::memory_order_release);
	m_writer = std::thread([this] { snurra_name_thread("snurra record"); write_on(); });
	m_open.store(true, std::memory_order_release);
	return true;
}

bool snurra_recording::stop() {
	if (!going()) return true;
	m_open.store(false, std::memory_order_release);
	m_end.store(true, std::memory_order_release);
	if (m_writer.joinable()) m_writer.join();
	m_going.store(false, std::memory_order_release);
	return !failed();
}

void snurra_recording::put(const float *sound, int frames) {
	if (!m_open.load(std::memory_order_acquire)) return;
	if (m_held.load(std::memory_order_acquire)) {
		if (std::all_of(sound, sound + 2 * frames, [](float one) { return one == 0; })) return;
		m_held.store(false, std::memory_order_release);
	}
	const int64_t put = m_put.load(std::memory_order_relaxed);
	if (put + frames - m_got.load(std::memory_order_acquire) > m_room) {
		m_lost.fetch_add(frames, std::memory_order_relaxed);
		return;
	}
	const int64_t at = put % m_room;
	const int64_t first = std::min<int64_t>(frames, m_room - at);
	std::copy(sound, sound + 2 * first, m_ring.data() + 2 * at);
	std::copy(sound + 2 * first, sound + 2 * frames, m_ring.data());
	m_put.store(put + frames, std::memory_order_release);
	m_taken.fetch_add(frames, std::memory_order_relaxed);
}

/* The writer: all there is, a fiftieth of a second at a time, until told
 * to end; then what the callback may still have been putting. */
void snurra_recording::write_on() {
	bool last = false;
	for (;;) {
		const bool end = m_end.load(std::memory_order_acquire);
		if (end) {
			std::this_thread::sleep_for(std::chrono::milliseconds(20));
			last = true;
		}
		const int64_t put = m_put.load(std::memory_order_acquire);
		int64_t got = m_got.load(std::memory_order_relaxed);
		while (got < put && !failed()) {
			const int64_t at = got % m_room;
			const int frames = int(std::min<int64_t>({ put - got, m_room - at, 4608 }));
			if (!m_file.write(m_ring.data() + 2 * at, frames)) {
				/* A disk full, or gone: no more taken, and said. */
				m_open.store(false, std::memory_order_release);
				std::lock_guard<std::mutex> lock(m_error_mutex);
				m_error = m_file.error();
				m_failed.store(true, std::memory_order_release);
				break;
			}
			got += frames;
			m_got.store(got, std::memory_order_release);
		}
		if (last) break;
		if (!end) std::this_thread::sleep_for(std::chrono::milliseconds(20));
	}
	if (failed() || m_file.finish()) return;
	std::lock_guard<std::mutex> lock(m_error_mutex);
	m_error = m_file.error();
	m_failed.store(true, std::memory_order_release);
}
