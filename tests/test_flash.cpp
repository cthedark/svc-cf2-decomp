// SPDX-License-Identifier: MIT
// Cartridge flash command state machine and block geometry.
#include "test.h"

#include "ngpc/flash.h"

#include <cstdio>
#include <filesystem>

using ngpc::FlashChip;

namespace {
FlashChip make16()
{
	FlashChip f;
	std::vector<uint8_t> d(0x200000);
	for (size_t i = 0; i < d.size(); ++i)
		d[i] = uint8_t(i * 7);
	f.attach(std::move(d));
	return f;
}

void unlock(FlashChip &f)
{
	f.write(0x5555, 0xaa);
	f.write(0x2aaa, 0x55);
}
} // namespace

TEST_SUITE(flash)
{
	// Geometry of a 16 Mbit part: 31 x 64K, then 32K, 8K, 8K, 16K.
	{
		FlashChip f = make16();
		CHECK_EQ(f.device_id(), 0x2f);
		CHECK_EQ(f.block_count(), 35);
		uint32_t s = 0, l = 0;
		CHECK(f.block_range(30, &s, &l));
		CHECK_EQ(s, 0x1e0000u);
		CHECK_EQ(l, 0x10000u);
		CHECK(f.block_range(31, &s, &l));
		CHECK_EQ(s, 0x1f0000u);
		CHECK_EQ(l, 0x8000u);
		CHECK(f.block_range(34, &s, &l));
		CHECK_EQ(s, 0x1fc000u);
		CHECK_EQ(l, 0x4000u);
		CHECK_EQ(f.block_of(0x1fb000), 33);
		CHECK(!f.block_range(35, &s, &l));
	}

	// ID read (AA/55/90), then reset with F0.
	{
		FlashChip f = make16();
		const uint8_t orig0 = f.read(0);
		unlock(f);
		f.write(0x5555, 0x90);
		CHECK(f.state() == FlashChip::State::IdRead);
		CHECK_EQ(f.read(0), 0x98);
		CHECK_EQ(f.read(1), 0x2f);
		f.write(0, 0xf0);
		CHECK(f.state() == FlashChip::State::Read);
		CHECK_EQ(f.read(0), orig0);
	}

	// Program (AA/55/A0, addr/data) can only clear bits.
	{
		FlashChip f = make16();
		unlock(f);
		f.write(0x5555, 0x80);
		unlock(f);
		f.write(0x1f0000, 0x30);  // erase block 31
		CHECK_EQ(f.read(0x1f0000), 0xff);
		CHECK_EQ(f.read(0x1f7fff), 0xff);
		CHECK_EQ(f.read(0x1f8000), uint8_t(0x1f8000 * 7));  // next block untouched
		CHECK_EQ(f.read(0x1effff), uint8_t(0x1effff * 7));
		CHECK_EQ(f.erase_count, 1u);

		unlock(f);
		f.write(0x5555, 0xa0);
		CHECK(f.state() == FlashChip::State::Program);
		f.write(0x1f0010, 0x3c);
		CHECK(f.state() == FlashChip::State::Read);
		CHECK_EQ(f.read(0x1f0010), 0x3c);
		CHECK_EQ(f.program_conflicts, 0u);

		unlock(f);
		f.write(0x5555, 0xa0);
		f.write(0x1f0010, 0xc3);  // 0x3c & 0xc3 = 0x00
		CHECK_EQ(f.read(0x1f0010), 0x00);
		CHECK_EQ(f.program_conflicts, 1u);

		// A plain write outside a command does nothing.
		f.write(0x1f0020, 0x00);
		CHECK_EQ(f.read(0x1f0020), 0xff);
	}

	// A wrong second unlock cycle drops back to read mode.
	{
		FlashChip f = make16();
		f.write(0x5555, 0xaa);
		f.write(0x1234, 0x55);
		CHECK(f.state() == FlashChip::State::Read);
		f.write(0x5555, 0xaa);
		f.write(0x2aaa, 0x55);
		f.write(0x5555, 0x77);  // unknown command
		CHECK(f.state() == FlashChip::State::Read);
	}

	// Save file holds only changed blocks and restores them.
	{
		FlashChip f = make16();
		f.erase_block(33);
		f.program(0x1fa000, 0x12);
		const auto path = (std::filesystem::temp_directory_path() / "ngpc_flash_test.sav").string();
		CHECK(f.save_dirty(path));
		CHECK_EQ(std::filesystem::file_size(path), uintmax_t(8 + 4 + 8 + 0x2000));
		FlashChip g = make16();
		CHECK(g.load_dirty(path));
		CHECK_EQ(g.read(0x1fa000), 0x12);
		CHECK_EQ(g.read(0x1fa001), 0xff);
		CHECK_EQ(g.read(0x1f9fff), uint8_t(0x1f9fff * 7));
		std::remove(path.c_str());
	}
}
