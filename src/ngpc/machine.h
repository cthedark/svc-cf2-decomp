// SPDX-License-Identifier: MIT
// Neo Geo Pocket Color machine model: memory map, I/O, K2GE, flash cart,
// Z80 sound CPU + T6W28 + DACs, and the HLE BIOS.
#pragma once

#include "flash.h"
#include "k2ge.h"
#include "t6w28.h"

#include "../cpu/tlcs900/tmp95c061.h"

extern "C" {
#include "z80.h"
}

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace ngpc {

// Joypad bits as read from 0xB0.
enum Pad : uint8_t {
	PAD_UP = 0x01, PAD_DOWN = 0x02, PAD_LEFT = 0x04, PAD_RIGHT = 0x08,
	PAD_A = 0x10, PAD_B = 0x20, PAD_OPTION = 0x40,
};

// Frame timing (see docs/notes-machine.md): 6.144 MHz CPU states, 515 per line,
// 199 lines per frame (152 visible), Z80 at half the CPU clock.
constexpr int kCyclesPerLine = 515;
constexpr int kLinesPerFrame = 199;
constexpr int kCpuClock = 6144000;

class Machine;

class Cpu final : public tmp95c061_device {
public:
	explicit Cpu(Machine *m) : m_machine(m) {}
	bool hle_hook() override;
	void write_byte(uint32_t addr, uint8_t data) override;
	// T01MOD (0x24) and T23MOD (0x28) read back what was written. The MAME core
	// treats them as write-only (reads return 0), but CF2 changes T23MOD with a
	// read-modify-write and its music stops when the read returns 0 (see
	// docs/notes-coverage.md). Kept here so src/cpu/ stays as vendored.
	uint8_t read_byte(uint32_t addr) override;
	void reset_shadow() { m_timer_mode[0] = m_timer_mode[1] = 0; }
	using tmp95c061_device::m_xwa;
	using tmp95c061_device::m_xbc;
	using tmp95c061_device::m_xde;
	using tmp95c061_device::m_xhl;

private:
	Machine *m_machine;
	uint8_t m_timer_mode[2] = { 0, 0 };  // last values written to 0x24, 0x28
};

struct Options {
	int language = 0;          // 0x6F87: 0 = Japanese, 1 = English
	bool audio = false;        // generate audio samples
	int audio_rate = 48000;    // output rate when audio is on (PSG runs at 192 kHz)
	// Mix levels (see docs/notes-coverage.md, audio): output = psg_gain * PSG sample
	// + dac_gain * (DAC byte - 0x80), per channel.
	float psg_gain = 0.26f;
	float dac_gain = 100.0f;
	// Fixed RTC start time (BCD-free, plain values) so runs are reproducible.
	int rtc_year = 2001, rtc_month = 9, rtc_day = 13, rtc_hour = 12, rtc_minute = 0, rtc_second = 0;
	// Oracle comparisons only: reads of the raster position (0x8008/0x8009) or the
	// RTC (0x91-0x97) by an instruction starting at one of these addresses return 0,
	// so a game's timing-seeded random numbers do not depend on CPU cycle counts.
	std::vector<uint32_t> pin_read_pcs;
};

class Machine {
public:
	explicit Machine(const Options &opt = Options());
	~Machine();

	bool load_rom(std::vector<uint8_t> rom, std::string *err);
	void reset();
	void run_frame();

	void set_pad(uint8_t bits) { m_pad = bits; }

	// Last completed frame, 160x152 pixels of 0x00RRGGBB.
	const uint32_t *framebuffer() const { return m_frame.data(); }

	// Side-effect-free view of memory as the CPU would read it (no I/O reads).
	uint8_t peek(uint32_t addr) const;

	uint64_t frame_number() const { return m_frame_no; }
	bool shutdown_requested() const { return m_shutdown; }
	Cpu &cpu() { return *m_cpu; }
	K2GE &video() { return m_k2ge; }
	FlashChip &flash(int i) { return m_flash[i]; }
	std::array<uint8_t, 0x4000> &ram() { return m_ram; }  // 0x4000-0x7FFF

	// Diagnostics. Each distinct message is counted; first occurrence is kept
	// with the frame number.
	struct LogEntry { std::string text; uint64_t first_frame; uint64_t count; };
	const std::vector<LogEntry> &log() const { return m_log; }
	void log_event(const std::string &text);
	unsigned problem_count() const { return m_problems; }  // unimplemented op/BIOS call
	// BIOS call usage: call number -> count.
	const std::map<int, uint64_t> &bios_calls() const { return m_bios_calls; }

	// Called at the start of VBlank (line 151 drawn, before the BIOS joypad copy to
	// 0x6F82), the point where Mednafen ends a frame. Used for oracle comparisons.
	std::function<void()> on_vblank_start;

	bool flash_trace = false;  // log every write to cart space
	bool reg_trace = false;    // log every write to CPU internal registers 0x00-0x7F

	struct Stats {
		uint64_t z80_starts = 0, z80_irqs = 0, psg_writes_z80 = 0, psg_writes_main = 0, int5_requests = 0, to3_edges = 0;
	} stats;
	bool z80_running() const { return m_z80_running; }
	uint16_t z80_pc() const { return m_z80.pc; }

	// Interleaved stereo int16 at Options::audio_rate, appended each frame.
	std::vector<int16_t> &audio() { return m_audio; }

	// Bus (used by the CPU core).
	uint8_t bus_read(uint32_t addr);
	void bus_write(uint32_t addr, uint8_t data);

	// HLE BIOS entry from opcode 0x1F (see hle_bios.cpp).
	bool hle_hook();

private:
	friend class Cpu;
	Options m_opt;
	std::unique_ptr<Cpu> m_cpu;
	K2GE m_k2ge;
	FlashChip m_flash[2];
	std::vector<uint8_t> m_rom;  // original image (header)
	std::array<uint8_t, 0x4000> m_ram{};
	std::array<uint8_t, 0x40> m_io{};
	std::array<uint8_t, 0x10000> m_bios{};
	std::vector<uint32_t> m_frame;
	std::vector<uint16_t> m_line12;
	uint8_t m_pad = 0;
	uint64_t m_frame_no = 0;
	bool m_shutdown = false;
	int m_cpu_debt = 0;      // CPU states run past the end of the previous slice
	uint64_t m_cpu_time = 0; // total CPU states

	// Z80 + sound
	z80 m_z80{};
	bool m_z80_running = false;
	int64_t m_z80_budget = 0;  // in Z80 cycles
	uint8_t m_old_porta = 0;
	std::unique_ptr<t6w28_device> m_psg;
	uint8_t m_dac[2] = { 0x80, 0x80 };
	uint64_t m_psg_samples_done = 0;
	std::vector<int16_t> m_psg_buf;
	std::vector<int16_t> m_audio;
	int m_resample_acc = 0;
	int32_t m_resample_sum[2] = { 0, 0 };
	int m_resample_n = 0;
	void sound_sync();

	// RTC: seconds counter advanced from emulated time
	uint64_t m_rtc_cycles = 0;
	void rtc_tick_second();

	std::vector<LogEntry> m_log;
	std::map<std::string, size_t> m_log_index;
	unsigned m_problems = 0;
	std::map<int, uint64_t> m_bios_calls;

	void run_cpu(int cycles);
	uint8_t io_read(uint8_t off);
	void io_write(uint8_t off, uint8_t data);
	void porta_write(uint8_t data);
	void z80_reset();

	static uint8_t z80_read(void *ud, uint16_t addr);
	static void z80_write(void *ud, uint16_t addr, uint8_t data);
	static uint8_t z80_in(z80 *z, uint8_t port);
	static void z80_out(z80 *z, uint8_t port, uint8_t data);

	// HLE BIOS
	void bios_build_rom();
	void bios_boot_state();
	void bios_call(int number, bool via_swi);
	uint32_t caller_pc(bool via_swi);
};

} // namespace ngpc
