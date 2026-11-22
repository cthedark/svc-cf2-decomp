// SPDX-License-Identifier: MIT
#include "test.h"

#include "ngpc/machine.h"

#include <vector>

TEST_SUITE(timer_mode)
{
	// A minimal cartridge: header entry point 0x200040, code = jr $ (68 FE).
	std::vector<uint8_t> rom(0x200, 0xff);
	rom[0x1c] = 0x40; rom[0x1d] = 0x00; rom[0x1e] = 0x20; rom[0x1f] = 0x00;
	rom[0x40] = 0x68; rom[0x41] = 0xfe;
	ngpc::Machine m;
	std::string err;
	CHECK(m.load_rom(rom, &err));
	m.reset();
	// The boot state's T01MOD/T23MOD values read back (MAME's core returns 0).
	CHECK_EQ(m.cpu().read_byte(0x24), 0x03);
	CHECK_EQ(m.cpu().read_byte(0x28), 0x05);
	m.cpu().write_byte(0x28, 0x01);
	CHECK_EQ(m.cpu().read_byte(0x28), 0x01);
	// Pinned raster reads: only from the listed instruction addresses.
	ngpc::Options o;
	o.pin_read_pcs = { 0x123456 };
	ngpc::Machine p(o);
	CHECK(p.load_rom(rom, &err));
	p.reset();
	p.run_frame();
	p.cpu().m_insn_pc = 0x123456;
	CHECK_EQ(p.bus_read(0x8009), 0);
	p.cpu().m_insn_pc = 0x200040;
	CHECK_EQ(p.bus_read(0x8009), ngpc::kLinesPerFrame - 1);  // not pinned: the raster line (last line of the frame)
}
