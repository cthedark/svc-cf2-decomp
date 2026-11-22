// SPDX-License-Identifier: MIT
// Timer, micro-DMA and raster-position timing (docs/notes-machine.md, 2026-11-21 timing).
#include "test.h"

#include "ngpc/machine.h"

#include <vector>

namespace {

// A bare TMP95C061 on a flat 16 MiB bus, running `jr $` at 0x200000.
class BareCpu final : public tmp95c061_device {
public:
	std::vector<uint8_t> mem = std::vector<uint8_t>(0x1000000, 0);
	BareCpu()
	{
		ext_read = [this](uint32_t a) { return mem[a & 0xffffff]; };
		ext_write = [this](uint32_t a, uint8_t d) { mem[a & 0xffffff] = d; };
		mem[0xffff00] = 0x00;  // reset vector -> 0x200000
		mem[0xffff01] = 0x00;
		mem[0xffff02] = 0x20;
		mem[0x200000] = 0x68;  // jr T,$
		mem[0x200001] = 0xfe;
		device_start();
		device_reset();
		set_sr(0x8800);  // system mode, IFF 0, maximum mode: micro-DMA allowed
	}
	bool hle_hook() override { return false; }
	using tmp95c061_device::m_dmac;
	using tmp95c061_device::m_dmad;
	using tmp95c061_device::m_dmam;
	using tmp95c061_device::m_dmas;

	void pulse_ti0()
	{
		execute_set_input(TLCS900_TIO, ASSERT_LINE);
		execute_set_input(TLCS900_TIO, CLEAR_LINE);
	}
	// Timer 0 counts TI0 pulses and matches on every pulse; micro-DMA channel 0
	// copies one byte 0x4000 -> 0x5000+ on each timer 0 request when `dma` is set.
	void setup(bool dma)
	{
		internal_write(0x24, 0x00);  // T01MOD: timer 0 clock = TI0
		internal_write(0x22, 0x01);  // TREG0 = 1
		internal_write(0x20, 0x81);  // TRUN: prescaler + timer 0
		m_dmas[0].d = 0x4000;
		m_dmad[0].d = 0x5000;
		m_dmac[0].w.l = 100;
		m_dmam[0].b.l = 0x00;  // byte, destination +1
		if (dma)
			internal_write(0x7c, 0x10);  // DMA0V = INTT0
	}
};

} // namespace

TEST_SUITE(timer_mode_readback)
{
	// T01MOD/T23MOD read back in the CPU core itself (MAME maps them write-only).
	BareCpu c;
	c.internal_write(0x24, 0x5a);
	c.internal_write(0x28, 0xa5);
	CHECK_EQ(c.internal_read(0x24), 0x5a);
	CHECK_EQ(c.internal_read(0x28), 0xa5);
	// The read-modify-write CF2 does at 0x2564C2-0x2564D3 keeps the other bits.
	c.write_byte(0x28, uint8_t(c.read_byte(0x28) & 0xf3));
	c.write_byte(0x28, uint8_t(c.read_byte(0x28) | 0x04));
	CHECK_EQ(c.internal_read(0x28), 0xa5);
}

TEST_SUITE(dma_clocks_prescaler)
{
	// Every state the CPU spends, micro-DMA transfers included, clocks the prescaler.
	BareCpu c;
	c.setup(true);
	c.run(1000);
	const uint32_t pre0 = c.timer_pre();
	int total = 0;
	for (int i = 0; i < 10; ++i) {
		c.pulse_ti0();
		total += c.run(200);
	}
	CHECK_EQ(c.m_dmac[0].w.l, 90);           // one transfer per pulse
	CHECK_EQ(c.m_dmad[0].d, 0x500au);
	CHECK_EQ(c.timer_pre() - pre0, uint32_t(total));
}

TEST_SUITE(dma_latched_request)
{
	// A timer request latched while no micro-DMA channel points at it (priority 0, so
	// the CPU never takes it) starts a transfer as soon as a start vector names it,
	// as in MAME and ares. Mednafen only starts micro-DMA at the moment of the
	// request, which puts CF2's dialogue gradient 2 lines (one timer 0 match) later.
	BareCpu c;
	c.setup(false);
	c.pulse_ti0();
	c.run(100);
	CHECK((c.int_reg(0x3) & 0x08) != 0);  // INTET10: timer 0 request pending
	CHECK_EQ(c.m_dmac[0].w.l, 100);
	c.internal_write(0x7c, 0x10);
	c.run(20);
	CHECK_EQ(c.m_dmac[0].w.l, 99);
	CHECK((c.int_reg(0x3) & 0x08) == 0);
}

TEST_SUITE(raster_hpos)
{
	// RAS.H (0x8008) counts up from 0 to 128 within every line, VBlank lines
	// included, with the position of the reading instruction (not quarter lines).
	std::vector<uint8_t> rom(0x200, 0xff);
	rom[0x1c] = 0x40; rom[0x1d] = 0x00; rom[0x1e] = 0x20; rom[0x1f] = 0x00;
	rom[0x40] = 0x68; rom[0x41] = 0xfe;  // jr $
	ngpc::Machine m;
	std::string err;
	CHECK(m.load_rom(rom, &err));
	m.reset();
	m.run_frame();
	static ngpc::Machine *mp = nullptr;
	static std::vector<std::vector<int>> seen;
	mp = &m;
	seen.assign(ngpc::kLinesPerFrame, {});
	m.cpu().trace_hook = [](void *) { seen[size_t(mp->bus_read(0x8009))].push_back(mp->bus_read(0x8008)); };
	m.run_frame();
	m.cpu().trace_hook = nullptr;
	for (int line = 1; line < ngpc::kLinesPerFrame; ++line) {
		const auto &v = seen[size_t(line)];
		CHECK(v.size() > 40);
		if (v.empty())
			continue;
		CHECK(v.front() <= 4);
		CHECK(v.back() >= 124 && v.back() <= 128);
		int distinct = 1;
		for (size_t i = 1; i < v.size(); ++i) {
			CHECK(v[i] >= v[i - 1]);
			CHECK(v[i] - v[i - 1] <= 4);
			distinct += v[i] != v[i - 1];
		}
		CHECK(distinct > 32);
	}
	// Outside a CPU slice the register holds the end-of-line value.
	CHECK_EQ(m.bus_read(0x8008), 128);
}
