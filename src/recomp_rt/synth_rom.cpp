// SPDX-License-Identifier: MIT
// cf2-synth-rom: writes a tiny cartridge of our own code (no game data) and its
// function list, so CI can run the whole recompiler pipeline without the game ROM:
// cf2-recomp -> generated C++ -> cf2-verify lockstep (ctest "recomp_synth").
//
//   cf2-synth-rom OUT.ngc OUT_functions.txt
//
// The program: init enables interrupts (VBlank then runs through the HLE BIOS
// stubs, i.e. the interpreter fallback) and jumps to A; A calls B (a djnz loop)
// and jumps to C; C jumps back to A. A and C are different routines, so every
// pass makes two tail jumps between generated functions: a few thousand per frame.
// Without musttail or the trampoline the C++ stack grows on each one and
// overflows within a few hundred frames.
#include <cstdint>
#include <cstdio>
#include <vector>

namespace {

constexpr uint32_t kBase = 0x200000;
constexpr uint32_t kInit = 0x200040, kA = 0x200050, kB = 0x200070, kC = 0x200090;

void put(std::vector<uint8_t> &rom, uint32_t addr, std::vector<uint8_t> bytes)
{
	for (size_t i = 0; i < bytes.size(); ++i)
		rom[addr - kBase + i] = bytes[i];
}

std::vector<uint8_t> jp(uint32_t t) { return { 0x1B, uint8_t(t), uint8_t(t >> 8), uint8_t(t >> 16) }; }
std::vector<uint8_t> call(uint32_t t) { return { 0x1D, uint8_t(t), uint8_t(t >> 8), uint8_t(t >> 16) }; }
std::vector<uint8_t> cat(std::vector<uint8_t> a, const std::vector<uint8_t> &b)
{
	a.insert(a.end(), b.begin(), b.end());
	return a;
}

} // namespace

int main(int argc, char **argv)
{
	if (argc != 3) {
		std::fprintf(stderr, "usage: cf2-synth-rom OUT.ngc OUT_functions.txt\n");
		return 1;
	}
	std::vector<uint8_t> rom(0x1000, 0xff);
	const char hdr[] = " LICENSED BY SNK CORPORATION";
	for (size_t i = 0; i + 1 < sizeof(hdr); ++i)
		rom[i] = uint8_t(hdr[i]);
	rom[0x1c] = uint8_t(kInit);
	rom[0x1d] = uint8_t(kInit >> 8);
	rom[0x1e] = uint8_t(kInit >> 16);
	rom[0x1f] = 0;
	rom[0x23] = 0x10;  // colour
	const char title[] = "CF2 SYNTH   ";
	for (size_t i = 0; i < 12; ++i)
		rom[0x24 + i] = uint8_t(title[i]);

	put(rom, kInit, cat({ 0x06, 0x00 }, jp(kA)));                       // ei 0 ; jp A
	put(rom, kA, cat(cat({ 0xD8, 0x61, 0xF1, 0x00, 0x40, 0x50 }, call(kB)), jp(kC)));
	//            inc 1,WA ; ld (0x4000),WA ; call B ; jp C
	put(rom, kB, { 0x22, 0x03, 0xDB, 0x61, 0xCA, 0x1C, 0xFB, 0xD9, 0x61, 0x0E });
	//            ld B,3 ; L: inc 1,HL ; djnz B,L ; inc 1,BC ; ret
	put(rom, kC, cat({ 0xEA, 0x61 }, jp(kA)));                          // inc 1,XDE ; jp A

	std::FILE *f = std::fopen(argv[1], "wb");
	if (!f || std::fwrite(rom.data(), 1, rom.size(), f) != rom.size() || std::fclose(f) != 0) {
		std::fprintf(stderr, "cannot write %s\n", argv[1]);
		return 1;
	}
	f = std::fopen(argv[2], "w");
	if (!f) {
		std::fprintf(stderr, "cannot write %s\n", argv[2]);
		return 1;
	}
	std::fprintf(f, "# cf2-synth-rom routines. Columns: cpu_addr size name\n"
	                "%06x 0 synth_init\n%06x 0 synth_a\n%06x 0 synth_b\n%06x 0 synth_c\n",
	             kInit, kA, kB, kC);
	return std::fclose(f) == 0 ? 0 : 1;
}
