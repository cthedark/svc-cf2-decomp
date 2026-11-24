// SPDX-License-Identifier: MIT
// cf2 app saves: the cartridge's save flash in a file, written crash-safely.
//
// Format: the one FlashChip::save_dirty writes ("NGPCFLSH", u32 count, then per
// block {u32 offset, u32 length, bytes}, little-endian), so --save files of the
// other tools load here too. Every block in a file must be a whole flash block.
#pragma once

#include "ngpc/flash.h"

#include <cstdint>
#include <string>
#include <vector>

namespace cf2app {

std::vector<uint8_t> encode_save(const ngpc::FlashChip &f);

// Checks the whole file before changing the chip: a damaged file changes nothing.
bool apply_save(const std::vector<uint8_t> &file, ngpc::FlashChip &f, std::string *err);

// Loads `path`, or path.bak when `path` is missing or damaged. *used = the file
// that was loaded ("" = none existed).
bool load_save(const std::string &path, ngpc::FlashChip &f, std::string *used, std::string *err);

// Writes `bytes` to `path` (atomic). The file it replaces is kept as path.bak.
bool write_save(const std::string &path, const std::vector<uint8_t> &bytes, std::string *err);

// When to write: after the game has stopped writing flash for `quiet_frames`
// frames (a save is an erase plus many programs over several frames; writing in
// the middle would keep half of it), and the chip is not inside a command.
class AutoSave {
public:
	explicit AutoSave(int quiet_frames = 120) : m_quiet_needed(quiet_frames) {}
	void reset(const ngpc::FlashChip &f);  // after loading: nothing pending
	bool frame(const ngpc::FlashChip &f);  // once per emulated frame; true = write now
	bool pending() const { return m_pending; }
	bool busy() const { return m_pending && m_quiet < m_quiet_needed; }  // the game is saving
	void written() { m_pending = false; }

private:
	int m_quiet_needed;
	uint64_t m_last = 0;
	int m_quiet = 0;
	bool m_pending = false;
};

} // namespace cf2app
