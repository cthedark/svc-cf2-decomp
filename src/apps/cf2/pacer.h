// SPDX-License-Identifier: MIT
// cf2 app timing: the game runs at the NGPC's own rate (about 59.95 frames per
// second) by the wall clock, whatever the display does (VSync on or off, 60, 120
// or 144 Hz). Audio is not allowed to drift: the playback rate is nudged by at
// most 0.5% so the device's queue stays near a target (dynamic rate control).
// No SDL here (ROM-free tests).
#pragma once

#include <algorithm>
#include <cstdint>

namespace cf2app {

class Pacer {
public:
	explicit Pacer(uint64_t frame_ns) : m_frame_ns(frame_ns) {}
	uint64_t frame_ns() const { return m_frame_ns; }

	void start(uint64_t now) { m_next = now; }
	// How many frames are due at `now` (at most `max_burst`; after a stall of more
	// than 100 ms the clock restarts instead of racing to catch up). Each frame
	// the caller runs must be followed by done().
	int due(uint64_t now, int max_burst = 4)
	{
		if (now > m_next + 100000000ull) {
			m_next = now;
			++resyncs;
		}
		if (now < m_next)
			return 0;
		const uint64_t n = (now - m_next) / m_frame_ns + 1;
		return int(std::min<uint64_t>(n, uint64_t(max_burst)));
	}
	void done() { m_next += m_frame_ns; }
	uint64_t next() const { return m_next; }  // when the next frame is due
	uint64_t resyncs = 0;

private:
	uint64_t m_frame_ns;
	uint64_t m_next = 0;
};

// Playback rate for an audio queue holding `queued` bytes with `target` the
// wanted amount: >1 plays faster (the queue shrinks), <1 slower.
inline float drc_ratio(int64_t queued, int64_t target, float max_dev = 0.005f)
{
	if (target <= 0)
		return 1.0f;
	const float e = float(queued - target) / float(target);
	return 1.0f + std::clamp(e * max_dev, -max_dev, max_dev);
}

} // namespace cf2app
