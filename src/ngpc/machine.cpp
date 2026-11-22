// SPDX-License-Identifier: MIT
// NGPC machine: memory map, custom I/O (0x80-0xBF), frame timing and the Z80.
//
// The memory map and I/O assignments follow MAME's BSD-3 ngp.cpp (read for
// reference) and public NGPC hardware notes; the GPL NeoPop/Mednafen sources
// were read only to confirm behaviour. Evidence is in docs/notes-machine.md.
#include "machine.h"

#include <cstdio>
#include <cstring>

namespace ngpc {

namespace {
uint8_t to_bcd(int v) { return uint8_t(((v / 10) % 10) << 4 | (v % 10)); }
int from_bcd(uint8_t v) { return (v >> 4) * 10 + (v & 0xf); }

void cpu_log_sink(void *ctx, const char *msg)
{
	auto *m = static_cast<Machine *>(ctx);
	char buf[600];
	std::snprintf(buf, sizeof(buf), "cpu: %s (insn at %06X)", msg, m->cpu().insn_pc());
	std::string s(buf);
	while (!s.empty() && (s.back() == '\n'))
		s.pop_back();
	// strip the newline that MAME messages carry in the middle
	for (auto &c : s)
		if (c == '\n')
			c = ' ';
	m->log_event(s);
}
} // namespace

bool Cpu::hle_hook() { return m_machine->hle_hook(); }

void Cpu::write_byte(uint32_t addr, uint8_t data)
{
	if (addr < 0x80 && m_machine->reg_trace && addr != 0x6f) {  // 0x6F: watchdog, written constantly
		char buf[96];
		std::snprintf(buf, sizeof(buf), "reg: write %02X to %02X (insn at %06X)", data, addr, insn_pc());
		m_machine->log_event(buf);
	}
	tmp95c061_device::write_byte(addr, data);
}

Machine::Machine(const Options &opt) : m_opt(opt)
{
	m_cpu = std::make_unique<Cpu>(this);
	m_cpu->ext_read = [this](uint32_t a) { return bus_read(a); };
	m_cpu->ext_write = [this](uint32_t a, uint8_t d) { bus_write(a, d); };
	m_cpu->port_write_cb = [this](int port, uint8_t v) {
		if (port == tmp95c061_device::PORT_A)
			porta_write(v);
	};
	// AN0 is the main battery level: report full (0x3FF), as MAME does.
	m_cpu->an_read_cb = [](int) -> uint16_t { return 0x3ff; };
	m_psg = std::make_unique<t6w28_device>(kCpuClock / 2);
	m_psg->sync = [this]() { sound_sync(); };
	m_frame.assign(kScreenW * kScreenH, 0);
	m_line12.assign(kScreenW, 0);
	bios_build_rom();
}

Machine::~Machine()
{
	tlcs900_compat::set_log_sink(nullptr, nullptr);
}

void Machine::log_event(const std::string &text)
{
	auto it = m_log_index.find(text);
	if (it != m_log_index.end()) {
		++m_log[it->second].count;
		return;
	}
	m_log_index[text] = m_log.size();
	m_log.push_back(LogEntry{ text, m_frame_no, 1 });
	if (text.find("invalid") != std::string::npos || text.find("unimplemented") != std::string::npos)
		++m_problems;
}

bool Machine::load_rom(std::vector<uint8_t> rom, std::string *err)
{
	if (rom.size() < 0x100 || rom.size() > 0x400000) {
		if (err)
			*err = "ROM size must be between 256 bytes and 4 MiB";
		return false;
	}
	m_rom = rom;
	// Pad to a supported flash size: 4, 8 or 16 Mbit per chip (32 Mbit = 2 chips).
	auto chip_size = [](size_t n) -> size_t {
		if (n <= 0x80000) return 0x80000;
		if (n <= 0x100000) return 0x100000;
		return 0x200000;
	};
	std::vector<uint8_t> lo(rom.begin(), rom.begin() + std::min<size_t>(rom.size(), 0x200000));
	lo.resize(chip_size(lo.size()), 0xff);
	m_flash[0].attach(std::move(lo));
	if (rom.size() > 0x200000) {
		std::vector<uint8_t> hi(rom.begin() + 0x200000, rom.end());
		hi.resize(0x200000, 0xff);
		m_flash[1].attach(std::move(hi));
	} else {
		m_flash[1] = FlashChip();
	}
	return true;
}

void Machine::reset()
{
	tlcs900_compat::set_log_sink(cpu_log_sink, this);
	m_cpu->device_start();
	m_cpu->device_reset();
	m_ram.fill(0);
	m_io.fill(0);
	m_k2ge.reset();
	m_frame_no = 0;
	m_shutdown = false;
	m_cpu_debt = 0;
	m_cpu_time = 0;
	m_slice_end = 0;
	m_in_cpu = false;
	m_z80_running = false;
	m_z80_budget = 0;
	m_old_porta = 0;
	m_dac[0] = m_dac[1] = 0x80;
	m_psg = std::make_unique<t6w28_device>(kCpuClock / 2);
	m_psg->sync = [this]() { sound_sync(); };
	m_psg_samples_done = 0;
	m_audio.clear();
	m_resample_acc = 0;
	m_resample_sum[0] = m_resample_sum[1] = 0;
	m_resample_n = 0;
	z80_init(&m_z80);
	m_z80.read_byte = z80_read;
	m_z80.write_byte = z80_write;
	m_z80.port_in = z80_in;
	m_z80.port_out = z80_out;
	m_z80.userdata = this;
	m_rtc_cycles = 0;
	bios_boot_state();
}

// ---------------------------------------------------------------------------
// Main CPU bus

uint8_t Machine::bus_read(uint32_t addr)
{
	addr &= 0xffffff;
	if (!m_opt.pin_read_pcs.empty() && (addr == 0x8008 || addr == 0x8009 || (addr >= 0x91 && addr <= 0x97))) {
		for (uint32_t pc : m_opt.pin_read_pcs)
			if (pc == m_cpu->insn_pc())
				return 0;
	}
	if (addr < 0x80)
		return m_cpu->internal_read(addr);
	if (addr < 0xc0)
		return io_read(uint8_t(addr - 0x80));
	if (addr >= 0x4000 && addr < 0x8000)
		return m_ram[addr - 0x4000];
	if (addr >= 0x8000 && addr < 0xc000) {
		if (addr == 0x8008 && m_in_cpu)
			m_k2ge.raster_hpos = raster_hpos();
		return m_k2ge.read(uint16_t(addr - 0x8000));
	}
	if (addr >= 0x200000 && addr < 0x400000)
		return m_flash[0].present() ? m_flash[0].read(addr - 0x200000) : 0xff;
	if (addr >= 0x800000 && addr < 0xa00000)
		return m_flash[1].present() ? m_flash[1].read(addr - 0x800000) : 0xff;
	if (addr >= 0xff0000)
		return m_bios[addr - 0xff0000];
	char buf[96];
	std::snprintf(buf, sizeof(buf), "bus: read from unmapped %06X (insn at %06X)", addr, m_cpu->insn_pc());
	log_event(buf);
	return 0;
}

void Machine::bus_write(uint32_t addr, uint8_t data)
{
	addr &= 0xffffff;
	if (addr < 0x80) {
		m_cpu->internal_write(addr, data);
		return;
	}
	if (addr < 0xc0) {
		io_write(uint8_t(addr - 0x80), data);
		return;
	}
	if (addr >= 0x4000 && addr < 0x8000) {
		m_ram[addr - 0x4000] = data;
		return;
	}
	if (addr >= 0x8000 && addr < 0xc000) {
		const uint16_t off = uint16_t(addr - 0x8000);
		m_k2ge.write(off, data);
		if (off == 0x000) {
			// Enabling VBlank IRQs during VBlank raises INT4 (MAME k1ge.cpp behaviour).
			const bool in_vblank = m_k2ge.vram[0x010] & 0x40;
			m_cpu->execute_set_input(TLCS900_INT4, (m_k2ge.vblank_irq_enabled() && in_vblank) ? ASSERT_LINE : CLEAR_LINE);
		}
		return;
	}
	if (addr >= 0x200000 && addr < 0x400000) {
		if (flash_trace) {
			char buf[96];
			std::snprintf(buf, sizeof(buf), "flash: write %02X to %06X (insn at %06X)", data, addr, m_cpu->insn_pc());
			log_event(buf);
		}
		m_flash[0].write(addr - 0x200000, data);
		return;
	}
	if (addr >= 0x800000 && addr < 0xa00000) {
		m_flash[1].write(addr - 0x800000, data);
		return;
	}
	char buf[96];
	std::snprintf(buf, sizeof(buf), "bus: write %02X to unmapped %06X (insn at %06X)", data, addr, m_cpu->insn_pc());
	log_event(buf);
}

uint8_t Machine::peek(uint32_t addr) const
{
	addr &= 0xffffff;
	if (addr >= 0x4000 && addr < 0x8000)
		return m_ram[addr - 0x4000];
	if (addr >= 0x8000 && addr < 0xc000)
		return m_k2ge.vram[addr - 0x8000];
	if (addr >= 0x80 && addr < 0xc0)
		return m_io[addr - 0x80];
	if (addr >= 0x200000 && addr < 0x400000 && m_flash[0].present())
		return m_flash[0].data()[addr - 0x200000];
	if (addr >= 0x800000 && addr < 0xa00000 && m_flash[1].present())
		return m_flash[1].data()[addr - 0x800000];
	if (addr >= 0xff0000)
		return m_bios[addr - 0xff0000];
	return 0;
}

// ---------------------------------------------------------------------------
// Custom I/O at 0x80-0xBF (offsets 0x00-0x3F)

uint8_t Machine::io_read(uint8_t off)
{
	switch (off) {
	case 0x30:  // 0xB0 joypad
		return m_pad;
	case 0x31:  // 0xB1 bit0 power button (0 = not pressed), bit1 sub-battery OK
		return 0x02;
	case 0x3c:  // 0xBC Z80 communication byte
		return m_io[0x3c];
	default:
		return m_io[off];
	}
}

void Machine::io_write(uint8_t off, uint8_t data)
{
	switch (off) {
	case 0x20:  // 0xA0 / 0xA1: PSG right/left, writable by the main CPU only
	case 0x21:  // while sound is on and the Z80 is stopped (MAME ngp.cpp)
		if (m_io[0x38] == 0x55 && m_io[0x39] == 0xaa)
			m_psg->write(off & 1, data), ++stats.psg_writes_main;
		break;
	case 0x22:  // 0xA2 DAC right
		sound_sync();
		m_dac[1] = data;
		break;
	case 0x23:  // 0xA3 DAC left
		sound_sync();
		m_dac[0] = data;
		break;
	case 0x38:  // 0xB8 sound chip enable: 0x55 on, 0xAA off
		if (data == 0x55)
			m_psg->set_enable(true);
		else if (data == 0xaa)
			m_psg->set_enable(false);
		break;
	case 0x39:  // 0xB9 Z80 control: 0x55 reset+run, 0xAA stop
		if (data == 0x55) {
			++stats.z80_starts;
			z80_reset();
			m_z80_running = true;
		} else if (data == 0xaa) {
			m_z80_running = false;
		}
		break;
	case 0x3a:  // 0xBA Z80 NMI
		z80_gen_nmi(&m_z80);
		break;
	default:
		break;
	}
	m_io[off] = data;
}

void Machine::porta_write(uint8_t data)
{
	// TO3 (port A bit 3, timer 3 flip-flop) drives the Z80 INT pin; rising edge.
	const uint8_t to3 = data & 0x08;
	if (to3 && !(m_old_porta & 0x08))
		++stats.to3_edges;
	if (to3 && !(m_old_porta & 0x08) && m_z80_running)
		z80_gen_int(&m_z80, 0xff), ++stats.z80_irqs;
	m_old_porta = data;
}

// ---------------------------------------------------------------------------
// Z80 sound CPU: 4 KiB shared RAM at its 0x0000 (main CPU 0x7000)

void Machine::z80_reset()
{
	auto rb = m_z80.read_byte;
	auto wb = m_z80.write_byte;
	auto pi = m_z80.port_in;
	auto po = m_z80.port_out;
	void *ud = m_z80.userdata;
	z80_init(&m_z80);
	m_z80.read_byte = rb;
	m_z80.write_byte = wb;
	m_z80.port_in = pi;
	m_z80.port_out = po;
	m_z80.userdata = ud;
}

uint8_t Machine::z80_read(void *ud, uint16_t addr)
{
	auto *m = static_cast<Machine *>(ud);
	if (addr < 0x1000)
		return m->m_ram[0x3000 + addr];
	if (addr == 0x8000)
		return m->m_io[0x3c];
	return 0;
}

void Machine::z80_write(void *ud, uint16_t addr, uint8_t data)
{
	auto *m = static_cast<Machine *>(ud);
	if (addr < 0x1000)
		m->m_ram[0x3000 + addr] = data;
	else if (addr == 0x4000 || addr == 0x4001)
		m->m_psg->write(addr & 1, data), ++m->stats.psg_writes_z80;
	else if (addr == 0x8000)
		m->m_io[0x3c] = data;
	else if (addr == 0xc000) {
		// Each write requests INT5 on the main CPU (pulse: the line is edge-triggered).
		++m->stats.int5_requests;
		m->m_cpu->execute_set_input(TLCS900_INT5, ASSERT_LINE);
		m->m_cpu->execute_set_input(TLCS900_INT5, CLEAR_LINE);
	}
}

uint8_t Machine::z80_in(z80 *, uint8_t) { return 0; }

void Machine::z80_out(z80 *, uint8_t, uint8_t)
{
	// MAME: any Z80 port write acknowledges the Z80's interrupt. superzazu/z80
	// latches INT until accepted, so nothing to clear here.
}

// ---------------------------------------------------------------------------
// Sound mixing: the PSG runs at clock/16 = 192 kHz (one sample per 32 CPU
// states); samples are averaged down to Options::audio_rate.

void Machine::sound_sync()
{
	if (!m_opt.audio)
		return;
	const uint64_t target = m_cpu_time / 32;
	if (target <= m_psg_samples_done)
		return;
	const int n = int(target - m_psg_samples_done);
	m_psg_buf.resize(size_t(n) * 2);
	sound_stream st;
	st.out[0] = m_psg_buf.data();
	st.out[1] = m_psg_buf.data() + n;
	st.count = n;
	m_psg->sound_stream_update(st);
	const int psg_rate = kCpuClock / 32;
	for (int i = 0; i < n; ++i) {
		// stream 0 is "right" in MAME's routing (offset 0), stream 1 "left"
		const int32_t l = int32_t(m_opt.psg_gain * float(m_psg_buf[size_t(n + i)]) + m_opt.dac_gain * float(int32_t(m_dac[0]) - 0x80));
		const int32_t r = int32_t(m_opt.psg_gain * float(m_psg_buf[size_t(i)]) + m_opt.dac_gain * float(int32_t(m_dac[1]) - 0x80));
		m_resample_sum[0] += l;
		m_resample_sum[1] += r;
		++m_resample_n;
		m_resample_acc += m_opt.audio_rate;
		if (m_resample_acc >= psg_rate) {
			m_resample_acc -= psg_rate;
			for (int c = 0; c < 2; ++c) {
				int32_t v = m_resample_sum[c] / m_resample_n;
				m_audio.push_back(int16_t(v > 32767 ? 32767 : (v < -32768 ? -32768 : v)));
				m_resample_sum[c] = 0;
			}
			m_resample_n = 0;
		}
	}
	m_psg_samples_done = target;
}

// ---------------------------------------------------------------------------
// Timing

int Machine::raster_hpos() const
{
	// RAS.H (0x8008): states since the start of the line, divided by 4, counting
	// up from 0 to 128 on every line (VBlank lines included), as of the start of
	// the instruction that reads it. Decided by MAME (k1ge.cpp: screen hpos >> 2)
	// and ares (kge: hcounter >> 2, counting up) against Mednafen (counting down);
	// see docs/notes-machine.md, 2026-11-21 timing.
	const int pos = m_slice_end - m_cpu->icount();
	return (pos < 0 ? 0 : (pos >= kCyclesPerLine ? kCyclesPerLine - 1 : pos)) >> 2;
}

void Machine::rtc_tick_second()
{
	// Plain BCD clock in 0x91-0x96 (year, month, day, hour, minute, second).
	static const int mdays[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
	int s = from_bcd(m_io[0x16]) + 1, mi = from_bcd(m_io[0x15]), h = from_bcd(m_io[0x14]);
	int d = from_bcd(m_io[0x13]), mo = from_bcd(m_io[0x12]), y = from_bcd(m_io[0x11]);
	if (s >= 60) { s = 0; ++mi; }
	if (mi >= 60) { mi = 0; ++h; }
	if (h >= 24) {
		h = 0;
		++d;
		m_io[0x17] = uint8_t((m_io[0x17] & 0xf0) | (((m_io[0x17] & 0x0f) + 1) % 7));
	}
	int dim = mdays[(mo - 1 + 12) % 12] + ((mo == 2 && (y % 4) == 0) ? 1 : 0);
	if (d > dim) { d = 1; ++mo; }
	if (mo > 12) { mo = 1; y = (y + 1) % 100; }
	m_io[0x16] = to_bcd(s);
	m_io[0x15] = to_bcd(mi);
	m_io[0x14] = to_bcd(h);
	m_io[0x13] = to_bcd(d);
	m_io[0x12] = to_bcd(mo);
	m_io[0x11] = to_bcd(y);
}

void Machine::run_cpu(int cycles)
{
	// Run the main CPU for `cycles` states (carrying over any overshoot), then
	// let the Z80 catch up at half the rate.
	int want = cycles - m_cpu_debt;
	int ran = 0;
	if (want > 0) {
		m_in_cpu = true;
		ran = m_cpu->run(want);
		m_in_cpu = false;
		m_cpu_debt = ran - want;
	} else {
		m_cpu_debt = -want;
	}
	const int done = cycles;  // logical time advanced
	m_cpu_time += uint64_t(done);
	if (m_z80_running) {
		m_z80_budget += done / 2;
		while (m_z80_budget > 0) {
			const unsigned long before = m_z80.cyc;
			z80_step(&m_z80);
			m_z80_budget -= int64_t(m_z80.cyc - before);
		}
	}
	m_rtc_cycles += uint64_t(done);
	if (m_rtc_cycles >= uint64_t(kCpuClock)) {
		m_rtc_cycles -= uint64_t(kCpuClock);
		rtc_tick_second();
	}
}

void Machine::run_frame()
{
	if (m_shutdown)
		return;
	for (int line = 0; line < kLinesPerFrame; ++line) {
		m_k2ge.raster_line = line;
		// Four slices per line so the Z80 and the CPU stay within ~130 states.
		for (int q = 0; q < 4; ++q) {
			m_slice_end = q == 3 ? kCyclesPerLine : (q + 1) * (kCyclesPerLine / 4);
			run_cpu(q == 3 ? kCyclesPerLine - 3 * (kCyclesPerLine / 4) : kCyclesPerLine / 4);
		}
		m_k2ge.raster_hpos = kCyclesPerLine >> 2;

		// End of line: draw it, then the HBlank pulse (TI0) for lines 0-150 and
		// 198, so anything an HBlank handler or micro-DMA changes shows from the
		// next line on (matches NeoPop/Mednafen ordering).
		if (line < kScreenH) {
			m_k2ge.render_line(line, m_line12.data());
			uint32_t *dst = &m_frame[size_t(line) * kScreenW];
			for (int x = 0; x < kScreenW; ++x)
				dst[x] = rgb12_to_rgb24(m_line12[size_t(x)]);
		}
		if ((line < kScreenH - 1 || line == kLinesPerFrame - 1) && m_k2ge.hblank_irq_enabled()) {
			m_cpu->execute_set_input(TLCS900_TIO, ASSERT_LINE);
			m_cpu->execute_set_input(TLCS900_TIO, CLEAR_LINE);
		}
		if (line == kScreenH - 1) {
			// The BIOS keeps the joypad state at 0x6F82 for games (they read it there,
			// e.g. CF2 at 0x20080B). Real hardware updates it from the BIOS VBlank
			// handler; Mednafen writes it at the same point, the start of VBlank.
			if (on_vblank_start)
				on_vblank_start();
			m_ram[0x6f82 - 0x4000] = m_pad;
			m_k2ge.set_vblank(true);
			if (m_k2ge.vblank_irq_enabled())
				m_cpu->execute_set_input(TLCS900_INT4, ASSERT_LINE);
		}
		if (line == kLinesPerFrame - 1) {
			m_k2ge.set_vblank(false);
			m_cpu->execute_set_input(TLCS900_INT4, CLEAR_LINE);
		}
		if (m_shutdown)
			break;
	}
	sound_sync();
	++m_frame_no;
}

} // namespace ngpc
