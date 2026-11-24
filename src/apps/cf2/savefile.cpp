// SPDX-License-Identifier: MIT
#include "savefile.h"

#include "fileutil.h"

#include <cstring>
#include <system_error>

namespace cf2app {

namespace {

void put32(std::vector<uint8_t> &v, uint32_t x)
{
	for (int i = 0; i < 4; ++i)
		v.push_back(uint8_t(x >> (8 * i)));
}

uint32_t get32(const uint8_t *p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }

uint64_t activity(const ngpc::FlashChip &f) { return uint64_t(f.erase_count) + f.program_count; }

} // namespace

std::vector<uint8_t> encode_save(const ngpc::FlashChip &f)
{
	std::vector<uint8_t> v = { 'N', 'G', 'P', 'C', 'F', 'L', 'S', 'H' };
	uint32_t count = 0;
	for (bool d : f.dirty_blocks())
		count += d;
	put32(v, count);
	for (int b = 0; b < f.block_count(); ++b) {
		if (!f.dirty_blocks()[size_t(b)])
			continue;
		uint32_t s, l;
		f.block_range(b, &s, &l);
		put32(v, s);
		put32(v, l);
		v.insert(v.end(), f.data().begin() + s, f.data().begin() + s + l);
	}
	return v;
}

bool apply_save(const std::vector<uint8_t> &file, ngpc::FlashChip &f, std::string *err)
{
	auto bad = [&](const char *why) {
		if (err)
			*err = why;
		return false;
	};
	if (file.size() < 12 || std::memcmp(file.data(), "NGPCFLSH", 8) != 0)
		return bad("not a save file");
	const uint32_t count = get32(&file[8]);
	struct Block {
		int block;
		size_t at;
	};
	std::vector<Block> blocks;
	size_t p = 12;
	for (uint32_t i = 0; i < count; ++i) {
		if (p + 8 > file.size())
			return bad("save file is cut short");
		const uint32_t s = get32(&file[p]), l = get32(&file[p + 4]);
		p += 8;
		const int b = f.block_of(s);
		uint32_t bs = 0, bl = 0;
		if (b < 0 || !f.block_range(b, &bs, &bl) || bs != s || bl != l)
			return bad("save file block does not match the cartridge's flash");
		if (p + l > file.size())
			return bad("save file is cut short");
		blocks.push_back({ b, p });
		p += l;
	}
	if (p != file.size())
		return bad("save file has extra bytes");
	for (const Block &x : blocks) {
		uint32_t s, l;
		f.block_range(x.block, &s, &l);
		f.erase_block(x.block);
		for (uint32_t i = 0; i < l; ++i)
			f.program(s + i, file[x.at + i]);
	}
	return true;
}

bool load_save(const std::string &path, ngpc::FlashChip &f, std::string *used, std::string *err)
{
	used->clear();
	std::string first_err;
	for (const std::string &p : { path, path + ".bak" }) {
		std::vector<uint8_t> bytes;
		if (!read_file(p, &bytes))
			continue;
		std::string e;
		if (apply_save(bytes, f, &e)) {
			*used = p;
			if (err && !first_err.empty())
				*err = first_err;
			return true;
		}
		if (first_err.empty())
			first_err = p + ": " + e;
	}
	if (err)
		*err = first_err;
	return first_err.empty();  // no file at all is fine (new game)
}

bool write_save(const std::string &path, const std::vector<uint8_t> &bytes, std::string *err)
{
	std::vector<uint8_t> old;
	if (read_file(path, &old) && old != bytes) {
		std::string e;
		write_file_atomic(path + ".bak", old.data(), old.size(), &e);  // best effort
	}
	return write_file_atomic(path, bytes.data(), bytes.size(), err);
}

void AutoSave::reset(const ngpc::FlashChip &f)
{
	m_last = activity(f);
	m_quiet = 0;
	m_pending = false;
}

bool AutoSave::frame(const ngpc::FlashChip &f)
{
	const uint64_t a = activity(f);
	if (a != m_last) {
		m_last = a;
		m_quiet = 0;
		m_pending = true;
		return false;
	}
	if (m_quiet < m_quiet_needed)
		++m_quiet;
	return m_pending && m_quiet >= m_quiet_needed && f.state() == ngpc::FlashChip::State::Read;
}

} // namespace cf2app
