// SPDX-License-Identifier: MIT
// High-level-emulated NGPC BIOS.
//
// Clean-room: written from the public description of the BIOS call interface
// (jump table at 0xFFFE00, VECT_* numbers, SWI 1 with the call number in RW3,
// user interrupt vectors at 0x6FB8+) and of the post-boot machine state. The
// GPL NeoPop/Mednafen HLE was read to confirm behaviour; no code was taken from
// it. Our 64 KiB "BIOS ROM" holds only stubs that hand control to C++:
//
//   0x1F nn   undefined TLCS-900/H opcode, caught by Cpu::hle_hook(), with nn =
//             0x00-0x3F  BIOS call nn (stub entered by CALL, followed by RET)
//             0x80-0x91  jump through user vector nn-0x80 at 0x6FB8 + 4*(nn-0x80)
//             0xE1       BIOS call number RW3 (SWI 1 handler, followed by RETI)
//             0xE2       interrupt with no handler (logged, followed by RETI)
//             0xE3       reset: jump to the cartridge entry point
//
// Layout (all our own): call stubs at 0xFF1000 + 4n, SWI 1 at 0xFF1200, user
// vector stubs at 0xFF1300 + 4k, RETI at 0xFF1400, unhandled-vector stubs at
// 0xFF1500 + vector, reset at 0xFF1600, idle loop at 0xFF1700.
#include "machine.h"
#include "sysfont.h"

#include <cstdio>

namespace ngpc {

namespace {
constexpr uint32_t kBiosBase = 0xff0000;
constexpr uint32_t kCallStubs = 0xff1000;
constexpr uint32_t kSwi1Stub = 0xff1200;
constexpr uint32_t kVectorStubs = 0xff1300;
constexpr uint32_t kRetiStub = 0xff1400;
constexpr uint32_t kUnhandledStubs = 0xff1500;
constexpr uint32_t kResetStub = 0xff1600;
constexpr uint32_t kIdleLoop = 0xff1700;
constexpr uint32_t kUserVectors = 0x6fb8;  // 18 x 32-bit addresses
constexpr int kNumUserVectors = 18;
constexpr int kNumCalls = 0x40;

enum : uint8_t { OP_HLE = 0x1f, OP_RET = 0x0e, OP_RETI = 0x07, OP_JR = 0x68 };

// User vector index for each CPU vector offset (0xFFFF00 + offset), -1 = none.
// Index order of the 0x6FB8 table: SWI3, SWI4, SWI5, SWI6, RTC alarm (INT0),
// VBlank (INT4), Z80 (INT5), timer 0-3, serial TX, serial RX, (reserved),
// DMA end 0-3.
int user_vector_for(int vec)
{
	switch (vec) {
	case 0x0c: return 0;   // SWI 3
	case 0x10: return 1;   // SWI 4
	case 0x14: return 2;   // SWI 5
	case 0x18: return 3;   // SWI 6
	case 0x28: return 4;   // INT0: RTC alarm
	case 0x2c: return 5;   // INT4: VBlank
	case 0x30: return 6;   // INT5: Z80
	case 0x40: return 7;   // INTT0
	case 0x44: return 8;   // INTT1
	case 0x48: return 9;   // INTT2
	case 0x4c: return 10;  // INTT3
	case 0x64: return 11;  // INTTX0: serial transmit
	case 0x60: return 12;  // INTRX0: serial receive
	case 0x74: return 14;  // INTTC0
	case 0x78: return 15;  // INTTC1
	case 0x7c: return 16;  // INTTC2
	case 0x80: return 17;  // INTTC3
	default: return -1;
	}
}

const char *call_name(int n)
{
	static const char *const names[0x1b] = {
		"SHUTDOWN", "CLOCKGEARSET", "RTCGET", "(0x03)", "INTLVSET", "SYSFONTSET",
		"FLASHWRITE", "FLASHALLERS", "FLASHERS", "ALARMSET", "(0x0A)", "ALARMDOWNSET",
		"(0x0C)", "FLASHPROTECT", "GEMODESET", "(0x0F)", "COMINIT", "COMSENDSTART",
		"COMRECIVESTART", "COMCREATEDATA", "COMGETDATA", "COMONRTS", "COMOFFRTS",
		"COMSENDSTATUS", "COMRECIVESTATUS", "COMCREATEBUFDATA", "COMGETBUFDATA",
	};
	return (n >= 0 && n < 0x1b) ? names[n] : "(unknown)";
}

int day_of_week(int y, int m, int d)  // 0 = Sunday
{
	static const int t[12] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
	if (m < 3)
		y -= 1;
	return (y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7;
}

uint8_t bcd(int v) { return uint8_t(((v / 10) % 10) << 4 | (v % 10)); }
} // namespace

void Machine::bios_build_rom()
{
	m_bios.fill(0);
	auto put = [this](uint32_t addr, std::initializer_list<uint8_t> bytes) {
		uint32_t a = addr - kBiosBase;
		for (uint8_t b : bytes)
			m_bios[a++] = b;
	};
	auto put32 = [this](uint32_t addr, uint32_t v) {
		uint32_t a = addr - kBiosBase;
		for (int i = 0; i < 4; ++i)
			m_bios[a + uint32_t(i)] = uint8_t(v >> (8 * i));
	};

	for (int n = 0; n < kNumCalls; ++n) {
		put(kCallStubs + uint32_t(n) * 4, { OP_HLE, uint8_t(n), OP_RET });
		put32(0xfffe00 + uint32_t(n) * 4, kCallStubs + uint32_t(n) * 4);
	}
	put(kSwi1Stub, { OP_HLE, 0xe1, OP_RETI });
	for (int k = 0; k < kNumUserVectors; ++k)
		put(kVectorStubs + uint32_t(k) * 4, { OP_HLE, uint8_t(0x80 + k) });
	put(kRetiStub, { OP_RETI });
	put(kResetStub, { OP_HLE, 0xe3 });
	put(kIdleLoop, { OP_JR, 0xfe });

	// CPU vector table at 0xFFFF00: 4 bytes per vector, offsets 0x00-0x80.
	for (int vec = 0; vec <= 0x80; vec += 4) {
		uint32_t target;
		const int uv = user_vector_for(vec);
		if (vec == 0x00)
			target = kResetStub;
		else if (vec == 0x04)
			target = kSwi1Stub;
		else if (uv >= 0)
			target = kVectorStubs + uint32_t(uv) * 4;
		else {
			target = kUnhandledStubs + uint32_t(vec);
			put(target, { OP_HLE, 0xe2, OP_RETI });
		}
		put32(0xffff00 + uint32_t(vec), target);
	}
}

void Machine::bios_boot_state()
{
	// State the real BIOS leaves when it jumps to the cartridge. Values below
	// were confirmed against NeoPop's HLE reset (read, not copied); the timer
	// set-up is what that BIOS leaves running for the sound and HBlank timers.
	Cpu &c = *m_cpu;
	const auto rd16 = [this](size_t o) { return uint16_t(m_rom[o] | (m_rom[o + 1] << 8)); };
	const uint32_t entry = (rd16(0x1c) | (uint32_t(rd16(0x1e)) << 16)) & 0xffffff;

	// Internal registers
	c.internal_write(0x22, 0x01);  // TREG0
	c.internal_write(0x23, 0x90);  // TREG1
	c.write_byte(0x24, 0x03);      // T01MOD (through Cpu: readable shadow)
	c.internal_write(0x25, 0xb0);  // TFFCR
	c.internal_write(0x26, 0x90);  // TREG2
	c.internal_write(0x27, 0x62);  // TREG3
	c.write_byte(0x28, 0x05);      // T23MOD (through Cpu: readable shadow)
	c.internal_write(0x20, 0x80);  // TRUN: prescaler on, all timers stopped
	c.set_int_reg(0x0, 0x02);      // INTE0AD: RTC alarm (INT0) at level 2
	c.set_int_reg(0x1, 0x32);      // INTE45: VBlank (INT4) level 2, Z80 (INT5) level 3

	// Custom I/O: sound chip and Z80 off, RTC set.
	m_io[0x38] = 0xaa;
	m_io[0x39] = 0xaa;
	m_io[0x10] = 0x00;
	m_io[0x11] = bcd(m_opt.rtc_year % 100);
	m_io[0x12] = bcd(m_opt.rtc_month);
	m_io[0x13] = bcd(m_opt.rtc_day);
	m_io[0x14] = bcd(m_opt.rtc_hour);
	m_io[0x15] = bcd(m_opt.rtc_minute);
	m_io[0x16] = bcd(m_opt.rtc_second);
	// 0x97: low nibble day of week, high nibble years since a leap year (guess).
	m_io[0x17] = uint8_t(((m_opt.rtc_year % 4) << 4) | day_of_week(m_opt.rtc_year, m_opt.rtc_month, m_opt.rtc_day));

	// BIOS work area 0x6C00-0x6FFF
	auto w8 = [this](uint32_t a, uint8_t v) { m_ram[a - 0x4000] = v; };
	auto w16 = [&](uint32_t a, uint16_t v) { w8(a, uint8_t(v)); w8(a + 1, uint8_t(v >> 8)); };
	auto w32 = [&](uint32_t a, uint32_t v) { w16(a, uint16_t(v)); w16(a + 2, uint16_t(v >> 16)); };
	w32(0x6c00, entry);                  // cartridge entry point
	w16(0x6c04, rd16(0x20));             // software ID (catalog)
	w8(0x6c06, m_rom[0x22]);             // sub-catalog (version)
	for (int i = 0; i < 12; ++i)
		w8(0x6c08 + uint32_t(i), m_rom[0x24 + size_t(i)]);  // title
	w8(0x6c55, 0x01);                    // commercial cartridge
	// Flash size code of each chip: 1 = 4 Mbit, 2 = 8 Mbit, 3 = 16 Mbit, 0 = absent.
	// Confirmed from CF2's save code (0x2566C8-0x2566F1): it does DEC on this byte
	// and indexes block tables ordered 4/8/16 Mbit. NeoPop stores 1 here, which
	// would make a 16 Mbit game erase its own code blocks.
	auto size_code = [](const FlashChip &f) -> uint8_t {
		if (!f.present()) return 0;
		return f.size() <= 0x80000 ? 1 : (f.size() <= 0x100000 ? 2 : 3);
	};
	w8(0x6c58, size_code(m_flash[0]));
	w8(0x6c59, size_code(m_flash[1]));
	w16(0x6e82, rd16(0x20));
	w8(0x6e84, m_rom[0x22]);
	w8(0x6f80, 0xff);                    // battery level: full
	w8(0x6f81, 0x03);
	w8(0x6f84, 0x40);                    // power-on start
	w8(0x6f85, 0x00);                    // no shutdown request
	w8(0x6f86, 0x00);                    // user answer
	w8(0x6f87, uint8_t(m_opt.language)); // 0 = Japanese, 1 = English
	w8(0x6f91, m_rom[0x23]);             // colour mode from the header (0x10 = colour)
	w8(0x6f95, m_rom[0x23]);
	for (int k = 0; k < kNumUserVectors; ++k)
		w32(kUserVectors + uint32_t(k) * 4, kRetiStub);

	// K2GE as the BIOS leaves it
	K2GE &v = m_k2ge;
	v.vram[0x000] = 0xc0;  // VBlank + HBlank interrupts enabled
	v.vram[0x002] = 0x00;
	v.vram[0x003] = 0x00;
	v.vram[0x004] = 0xff;
	v.vram[0x005] = 0xff;
	v.vram[0x006] = 0xc6;
	v.vram[0x012] = 0x00;
	v.vram[0x118] = 0x80;  // background colour on, entry 0
	v.vram[0x3e0] = 0xff;  // background colour: white
	v.vram[0x3e1] = 0x0f;
	v.vram[0x3f0] = 0xff;  // outside-window colour: white
	v.vram[0x3f1] = 0x0f;
	v.vram[0x400] = 0xff;
	v.vram[0x402] = 0x80;
	v.vram[0x7e2] = (m_rom[0x23] & 0x10) ? 0x00 : 0x80;  // mono carts run in K1GE mode

	// CPU: system mode, IFF 7 (interrupts off), maximum mode, bank 0.
	c.set_sr(0xf800);
	c.xsp() = 0x6c00;
	c.set_pc(entry);
}

uint32_t Machine::caller_pc(bool via_swi)
{
	const uint32_t sp = m_cpu->xsp();
	const uint32_t at = via_swi ? sp + 2 : sp;
	return uint32_t(bus_read(at) | (bus_read(at + 1) << 8) | (bus_read(at + 2) << 16));
}

bool Machine::hle_hook()
{
	Cpu &c = *m_cpu;
	const uint32_t at = c.insn_pc();
	if (at < kBiosBase)
		return false;  // 0x1F outside our BIOS: a real illegal opcode
	const uint8_t code = m_bios[(at + 1) - kBiosBase];
	c.set_pc(at + 2);

	if (code < kNumCalls) {
		bios_call(code, false);
	} else if (code >= 0x80 && code < 0x80 + kNumUserVectors) {
		const uint32_t a = kUserVectors + uint32_t(code - 0x80) * 4;
		const uint32_t target = uint32_t(bus_read(a) | (bus_read(a + 1) << 8) | (bus_read(a + 2) << 16));
		c.set_pc(target);
	} else if (code == 0xe1) {
		bios_call((c.xwa(3) >> 8) & 0xff, true);
	} else if (code == 0xe2) {
		char buf[96];
		std::snprintf(buf, sizeof(buf), "bios: interrupt with no handler, vector 0x%02X", unsigned(at - kUnhandledStubs));
		log_event(buf);
	} else if (code == 0xe3) {
		const uint32_t entry = uint32_t(m_rom[0x1c] | (m_rom[0x1d] << 8) | (m_rom[0x1e] << 16));
		c.set_pc(entry);
	} else {
		return false;
	}
	return true;
}

void Machine::bios_call(int n, bool via_swi)
{
	Cpu &c = *m_cpu;
	++m_bios_calls[n];
	auto ra3 = [&]() -> uint8_t { return uint8_t(c.xwa(3)); };
	auto set_ra3 = [&](uint8_t v) { c.xwa(3) = (c.xwa(3) & 0xffffff00u) | v; };
	auto rb3 = [&]() -> uint8_t { return uint8_t(c.xbc(3) >> 8); };
	auto rc3 = [&]() -> uint8_t { return uint8_t(c.xbc(3)); };
	auto set_rb3 = [&](uint8_t v) { c.xbc(3) = (c.xbc(3) & 0xffff00ffu) | (uint32_t(v) << 8); };
	auto note = [&](const char *what) {
		char buf[160];
		std::snprintf(buf, sizeof(buf), "bios: %s %s (call 0x%02X) from %06X", what, call_name(n), n, caller_pc(via_swi));
		log_event(buf);
	};

	switch (n) {
	case 0x00:  // SHUTDOWN: power off. Stop the machine.
		note("called");
		m_shutdown = true;
		c.set_pc(kIdleLoop);
		break;

	case 0x01:  // CLOCKGEARSET: RB3 = gear (0 = full speed), RC3 = auto-restore on input
		if (rb3() != 0) {
			char buf[128];
			std::snprintf(buf, sizeof(buf), "bios: CLOCKGEARSET gear %d ignored (always full speed)", rb3());
			log_event(buf);
		}
		break;

	case 0x02: {  // RTCGET: XHL3 -> 7 bytes: year, month, day, hour, minute, second, (0x97)
		const uint32_t dst = c.xhl(3) & 0xffffff;
		if (dst < 0x4000 || dst >= 0x7000) {
			char buf[200];
			std::snprintf(buf, sizeof(buf), "bios: RTCGET destination %06X outside work RAM (from %06X, bank %d, XWA3 %08X XBC3 %08X)",
			              dst, caller_pc(via_swi), c.regbank(), c.xwa(3), c.xbc(3));
			log_event(buf);
		}
		for (int i = 0; i < 7; ++i)
			bus_write(dst + uint32_t(i), m_io[0x11 + i]);
		break;
	}

	case 0x04: {  // INTLVSET: RC3 = source, RB3 = priority level
		struct Map { int reg; bool high; };
		static const Map map[10] = {
			{ 0x0, false },  // 0 RTC alarm (INT0)
			{ 0x1, true },   // 1 Z80 (INT5)
			{ 0x3, false },  // 2 timer 0
			{ 0x3, true },   // 3 timer 1
			{ 0x4, false },  // 4 timer 2
			{ 0x4, true },   // 5 timer 3
			{ 0x9, false },  // 6 DMA end 0
			{ 0x9, true },   // 7 DMA end 1
			{ 0xa, false },  // 8 DMA end 2
			{ 0xa, true },   // 9 DMA end 3
		};
		const int src = rc3();
		const uint8_t lvl = rb3() & 7;
		if (src >= 10) {
			note("bad source for");
			break;
		}
		uint8_t v = c.int_reg(map[src].reg);
		v = map[src].high ? uint8_t((v & 0x8f) | (lvl << 4)) : uint8_t((v & 0xf8) | lvl);
		c.set_int_reg(map[src].reg, v);
		break;
	}

	case 0x05: {  // SYSFONTSET: RA3 bits 0-1 = ink colour, bits 4-5 = paper colour
		uint8_t font[256 * 8];
		build_system_font(font);
		const int ink = ra3() & 3, paper = (ra3() >> 4) & 3;
		for (int ch = 0; ch < 256; ++ch) {
			for (int row = 0; row < 8; ++row) {
				const uint8_t bits = font[ch * 8 + row];
				uint16_t w = 0;
				for (int px = 0; px < 8; ++px)
					w = uint16_t(w | (((bits & (0x80 >> px)) ? ink : paper) << (14 - 2 * px)));
				const uint16_t o = uint16_t(0x2000 + ch * 16 + row * 2);
				m_k2ge.vram[o] = uint8_t(w);
				m_k2ge.vram[o + 1] = uint8_t(w >> 8);
			}
		}
		break;
	}

	case 0x06: {  // FLASHWRITE: RA3 chip, BC3 = 256-byte units, XHL3 = source, XDE3 = offset
		FlashChip &f = m_flash[ra3() & 1];
		const uint32_t len = uint32_t(c.xbc(3) & 0xffff) * 256;
		const uint32_t src = c.xhl(3) & 0xffffff, dst = c.xde(3) & 0x1fffff;
		if (!f.present() || dst + len > f.size()) {
			note("out-of-range");
			set_ra3(0xff);
			break;
		}
		const unsigned before = f.program_conflicts;
		for (uint32_t i = 0; i < len; ++i)
			f.program(dst + i, bus_read(src + i));
		if (f.program_conflicts != before) {
			char buf[160];
			std::snprintf(buf, sizeof(buf), "bios: FLASHWRITE to %06X len %X over unerased bytes", dst, len);
			log_event(buf);
		}
		set_ra3(0);  // SYS_SUCCESS
		break;
	}

	case 0x07:  // FLASHALLERS: would erase every user block; accepted, not done.
		note("ignored");
		set_ra3(0);
		break;

	case 0x08: {  // FLASHERS: RA3 chip, RB3 block number
		FlashChip &f = m_flash[ra3() & 1];
		set_ra3(f.present() && f.erase_block(rb3()) ? 0 : 0xff);
		break;
	}

	case 0x09:  // ALARMSET
	case 0x0b:  // ALARMDOWNSET
	case 0x0d:  // FLASHPROTECT
		set_ra3(0);
		break;

	case 0x0e:  // GEMODESET: nothing to do for a colour cart
		break;

	// Link cable ("Vs. Net"): no cable attached.
	case 0x10:  // COMINIT
		set_ra3(0);  // COM_BUF_OK
		break;
	case 0x11:  // COMSENDSTART
	case 0x12:  // COMRECIVESTART
		break;
	case 0x13:  // COMCREATEDATA: RB3 = byte to send; dropped
		set_ra3(0);
		break;
	case 0x14:  // COMGETDATA: nothing received
		set_ra3(1);  // COM_BUF_EMPTY
		break;
	case 0x15:  // COMONRTS
		m_io[0x32] = 0;
		break;
	case 0x16:  // COMOFFRTS
		m_io[0x32] = 1;
		break;
	case 0x17:  // COMSENDSTATUS: WA3 = bytes still to send
	case 0x18:  // COMRECIVESTATUS: WA3 = bytes received
		c.xwa(3) &= 0xffff0000u;
		break;
	case 0x19:  // COMCREATEBUFDATA: send RB3 bytes from XHL3; all dropped
		c.xhl(3) += rb3();
		set_rb3(0);
		break;
	case 0x1a:  // COMGETBUFDATA: nothing received (RB3 left = count still wanted)
		break;

	default:
		note("unimplemented");
		break;
	}
}

} // namespace ngpc
