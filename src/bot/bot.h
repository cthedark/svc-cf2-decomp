// SPDX-License-Identifier: MIT
// Input providers for ngpc-run --bot: called once before every frame with read
// access to the emulated memory, they return the joypad bits for that frame.
//
//   watch          pass the --input script through and log every change of the
//                  perceived game state (for mapping RAM)
//   story          play the story from wherever the game is: title, dialogue,
//                  name entry, town map, duels (see policy.h)
//   duel           only play duels; other screens get the --input script
//
// Options after a colon, comma-separated: e.g. "story:goal=shop,seed=3".
#pragma once

#include "memory.h"

#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>

namespace cf2bot {

class Bot {
public:
	virtual ~Bot() = default;
	// frame: 0-based number of the frame about to run; scripted: what the --input
	// script holds for it. Returns the pad bits (ngpc::Pad layout).
	virtual uint8_t next(const Memory &mem, uint64_t frame, uint8_t scripted) = 0;
	// The bot reached its goal or gave up; the runner stops.
	virtual bool done() const { return false; }
	// Final report line(s).
	virtual std::string report() const { return {}; }
};

// log may be null. Returns null with *err set on a bad spec.
std::unique_ptr<Bot> make_bot(const std::string &spec, std::FILE *log, std::string *err);

// Writes pad changes as an input script ("FRAME BUTTONS", tests/inputs format).
class ScriptRecorder {
public:
	bool open(const std::string &path, const std::string &header);
	void frame(uint64_t frame, uint8_t pad);
	void close(uint64_t frames);
	~ScriptRecorder() { close(m_last_frame + 1); }

private:
	std::FILE *m_f = nullptr;
	int m_last = -1;
	uint64_t m_last_frame = 0;
};

} // namespace cf2bot
