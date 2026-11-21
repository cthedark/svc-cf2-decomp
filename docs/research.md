# Research notes (2026-11-21)

Sources found before any work on the ROM. Each entry says what it is, its
license, and how this project can use it.

## Target

- Game: SNK vs. Capcom: Card Fighters 2 Expand Edition (Japan), NGPC, 2001-09-13.
- File: `rom/SNK vs. Capcom - Card Fighters 2 - Expand Edition (Japan).ngc`, 2,097,152 bytes (16 Mbit).
- Expected hashes (from the translation listing on
  [Vimm's Lair](https://vimm.net/romhacking/translations/82)):
  CRC32 `CCBCFDA7`, MD5 `EBC0E8C33D1A5E5BE5457AD988233FEB`,
  SHA-1 `2C4FC8594F8BA2BF39E62FE8BCB79FC2DF5A83B6`. **Not yet checked against our copy.**

## Hardware summary

- CPU: Toshiba TLCS-900/H (TMP95C061 MCU), ~6.144 MHz, little-endian, 24-bit address bus.
- Sound: a Z80 at ~3.072 MHz drives a T6W28 PSG (SN76489-like, stereo) plus two 8-bit DACs.
- Video: K2GE, 160x152, two scroll planes + 64 sprites, 8x8 tiles at 2 bpp, 12-bit RGB palettes.
- Cartridge flash is used for saves; the BIOS provides system calls (games call it through a vector table).

## Existing work we can learn from

| Project | What it is | License | Use here |
|---|---|---|---|
| [GLITCHKISS/Sonic-Pocket](https://github.com/GLITCHKISS/Sonic-Pocket) | Static recompilation of Sonic Pocket Adventure to C++, with an NGPC runtime, an HLE BIOS and an interpreter-vs-recompiled lockstep checker | **None stated** (all rights reserved by default) | Copy the design, not the code |
| MAME `tlcs900` CPU core | Interpreter with opcode tables (Sonic-Pocket reuses the tables to drive its recompiler) | BSD-3 | Candidate CPU core |
| MAME `t6w28` | NGPC PSG | BSD-3 | Candidate sound chip |
| [superzazu/z80](https://github.com/superzazu/z80) | Small Z80 core | MIT | Candidate sound CPU |
| ares (NGP/NGPC core) | Accurate emulator, own TLCS-900/H core | ISC (permissive) | Reference oracle; alternative core |
| Mednafen / BizHawk NGP (from NeoPop) | Widely used emulator | GPL-2 | Oracle only (running it does not affect our license) |
| [nevesnunes/ghidra-tlcs900h](https://github.com/nevesnunes/ghidra-tlcs900h) | Ghidra processor module, verified against MAME disassembly and ares traces | see repo | Disassembly and decompilation |
| ghidra-neogeopocket-loader (same author) | Ghidra loader for NGP ROMs | see repo | Load the ROM with the right memory map |
| [jounikor/ngdis](https://github.com/jounikor/ngdis) | Standalone TLCS-900H disassembler | see repo | Cross-check |
| [vs-sr-dev/ngpc-homebrew-notes](https://github.com/vs-sr-dev/ngpc-homebrew-notes) | Homebrew toolchain and link-cable notes | MIT | Background (the game has a "Vs. Net" link mode) |

Sonic-Pocket's lessons, from its `docs/recomp-plan.md`: its first attempt hand-ported
routines and fitted them to emulator traces, and it stalled on endless small mismatches.
The rewrite translates the ROM's code mechanically, keeps the ROM's RAM layout, and
only then rewrites systems as readable code, each one checked in lockstep.

## English translation patch

- Our file: `english-patch-ips/cfc2english_5-03-08_fix-1.0.0.ips` (35,841 bytes).
  By its name it is the 2008-03-05 "Card Fighters Clash 2" release by Flavor / the CFC2
  Translation Team, plus "fix 1.0.0", likely the small fix patch listed as
  [romhacking.net #2703](https://www.romhacking.net/translations/2703/).
- A later release (2017-01-25) is listed as translating all in-game text except the card
  flavor text. Some graphics remain Japanese. The name entry and status screens have glitches.
- [RetroAchievements](https://retroachievements.org/forums/topic/18532) notes that the
  patch garbles the opponent's hand count on the status screen.
- Use: the byte ranges the patch changes point straight at the text, font, pointer tables
  and text-drawing code. The patch is the team's work, so it is not committed and its text
  is not reused in our translations.
