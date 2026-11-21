# Machine model notes (Phase 1)

A dated evidence log for `src/ngpc/` and `src/cpu/tlcs900/`. Each claim gives the method
and a confidence: **confirmed** (checked against the game or the oracle), **likely**
(several sources agree, or the game works with it), **guess** (chosen, not checked).
Corrections go below the original entry; nothing is deleted.

## 2026-11-21

### Architecture

| Part | File(s) | Based on | License |
|---|---|---|---|
| TLCS-900/H core | `src/cpu/tlcs900/tlcs900.{h,cpp}`, `900tbl.hxx`, `900htbl.hxx` | MAME `src/devices/cpu/tlcs900/` at commit `6f9a2f023e1a` | BSD-3 (headers kept) |
| TMP95C061 MCU (timers, interrupt controller, micro-DMA, A/D, ports) | `src/cpu/tlcs900/tmp95c061.{h,cpp}` | MAME, same commit; built by `tools/vendor/adapt_tmp95c061.py` | BSD-3 |
| Disassembler | `src/cpu/tlcs900/dasm900.{h,cpp}` | MAME, same commit; only includes changed | BSD-3 |
| MAME type shims | `mame_compat.h`, `dasm_compat.h` | ours (same names only) | MIT |
| T6W28 PSG | `src/ngpc/t6w28.{h,cpp}` | MAME `src/devices/sound/t6w28.cpp`, built by `tools/vendor/adapt_t6w28.py` | BSD-3 |
| Z80 sound CPU | `third_party/z80/` | superzazu/z80 commit `d64fe10a2274`, unmodified | MIT |
| K2GE video | `src/ngpc/k2ge.{h,cpp}` | ours; register rules read from MAME `k1ge.cpp` (BSD-3) | MIT |
| Cart flash | `src/ngpc/flash.{h,cpp}` | ours; command set read from MAME `ngp.cpp` (BSD-3) | MIT |
| Machine (memory map, I/O, timing, Z80 glue, mixing) | `src/ngpc/machine.{h,cpp}` | ours; map read from MAME `ngp.cpp` | MIT |
| HLE BIOS | `src/ngpc/hle_bios.cpp` | ours, clean-room (see below) | MIT |
| System font | `src/ngpc/sysfont.cpp` | ours, hand-drawn 5x7 glyphs | MIT |
| PNG/PPM/WAV writers, input scripts | `src/ngpc/image.cpp`, `input_script.cpp` | ours | MIT |
| Headless runner | `src/apps/ngpc-run/` | ours | MIT |
| SDL3 frontend | `src/apps/ngpc-play/` | ours | MIT |

License texts: `third_party/mame/LICENSE` (BSD-3, covers every file with a
`license:BSD-3-Clause` header), `third_party/z80/LICENSE` (MIT).

GPL sources (NeoPop as shipped in libretro beetle-ngp, and Mednafen 1.32.1) were read
under `work/` to confirm behaviour. No code was copied from them. Mednafen is built
in `work/oracle/` and run only as an external program.

Changes to the MAME CPU files, all marked `cvs-cf2-decomp` in the source:
- The MAME device, state, debugger and address-space plumbing is removed, and `execute_run()` becomes `run(cycles)`.
- Bus access goes through `read_byte()`/`write_byte()` virtuals. Word and long accesses are built from bytes; the NGPC bus is 8-bit, as with MAME's `set_am8_16(1)`.
- Primary-table opcode 0x1F (undefined on the 900/H) goes to `op_HLE` → `hle_hook()`.
- An optional `trace_hook` runs before each instruction.
- A timer match or a DMA end now also sets `m_check_irqs`. Upstream, such a request was only seen at the next EI, RETI, INTE write or input-pin change. On the NGPC the per-line TI0 pulse hid this (method: reading `tlcs900_handle_timers`). Confidence: likely an upstream latency bug; no game-visible effect checked.
- The serial channels are plain registers. There is no link cable.

### Memory map (CPU)

| Range | What | Confidence |
|---|---|---|
| 000000-00007F | TMP95C061 internal registers | confirmed (MAME map; game boots) |
| 000080-0000BF | NGPC I/O: RTC 0x90-0x97, PSG 0xA0/0xA1, DACs 0xA2/0xA3, pad 0xB0, power 0xB1, sound/Z80 control 0xB8/0xB9, Z80 NMI 0xBA, Z80 comm 0xBC | likely (MAME `ngp.cpp`) |
| 004000-006FFF | work RAM (BIOS area 0x6C00-0x6FFF) | confirmed |
| 007000-007FFF | Z80 shared RAM (Z80 0x0000-0x0FFF) | likely |
| 008000-00BFFF | K2GE | confirmed (title renders pixel-exact vs Mednafen) |
| 200000-3FFFFF | cart flash chip 0 | confirmed |
| 800000-9FFFFF | cart flash chip 1 (32 Mbit carts) | likely |
| FF0000-FFFFFF | our HLE BIOS ROM (stubs only) | ours |

The Z80 bus (likely, from MAME): writes to 0x4000/0x4001 go to the PSG, 0x8000 is the
comm byte, and a write to 0xC000 requests INT5 on the main CPU. The INT5 request is
pulsed (assert, then clear) so that every write counts. That is our choice: MAME clears
INT5 on a Z80 port write instead. The Z80 INT is raised on the rising edge of TO3
(port A bit 3).

### Timing constants

- CPU 6.144 MHz states; 515 states per line; 199 lines per frame (152 visible), so
  102,485 states per frame = 59.95 Hz. Source: MAME `ngp.cpp` screen raw parameters and
  NeoPop's 515-tick HBlank. Confidence: confirmed (fade-in and blink timing match Mednafen
  frame for frame, see below).
- Each line runs in 4 CPU slices; the Z80 then catches up at half the CPU rate
  (3.072 MHz). Confidence: likely.
- End of line L: render line L, then pulse TI0 (HBlank) for L = 0-150 and 198, so
  HBlank work shows from the next line. VBlank (INT4, status bit 6) is raised after
  line 151 and cleared after line 198. The ordering follows NeoPop/Mednafen.
  Confidence: confirmed for the title screen (pixel-exact).
- 8-bit timer prescaler taps: T1 = 128, T4 = 512, T16 = 2048, T256 = 32768 states.
  These are MAME's values, whose comment says the databook values make NGP music 16x
  too fast; Mednafen's are 2x MAME's. Confidence: likely. The title jingle's
  timing matches Mednafen per 100 ms window (`work/tools/cmp_audio.py`).
- PSG at clock/16 = 192 kHz (one sample per 32 CPU states), box-averaged to 48 kHz.
- RTC: a fixed start time (2001-09-13 12:00:00) so runs repeat exactly; it advances
  from emulated time. 0x97 holds the day of week in the low nibble and year mod 4 in
  the high nibble (guess).

### HLE BIOS

Clean-room design: our 64 KiB ROM holds stubs only. The undefined opcode 0x1F plus a
code byte hands control to C++ (layout in the `hle_bios.cpp` header comment). The jump
table at 0xFFFE00 points at call stubs (`1F n; RET`). The SWI 1 vector runs call RW3
(`1F E1; RETI`). Interrupt vectors jump through the user table at 0x6FB8 (18 entries,
all set to a RETI stub at boot). Unhandled vectors are logged.

Calls implemented (number, name, behaviour):

| # | Name | Behaviour | Confidence |
|---|---|---|---|
| 0x00 | SHUTDOWN | stop the machine | likely |
| 0x01 | CLOCKGEARSET | ignored (always full speed); logs a non-zero gear | likely |
| 0x02 | RTCGET | 7 bytes from 0x91-0x97 to (XHL3) | likely (NeoPop) |
| 0x04 | INTLVSET | RC3 source 0-9 → priority nibble of INTE0AD/INTE45/INTET10/INTET32/INTETC10/INTETC32 = RB3 | likely (NeoPop list) |
| 0x05 | SYSFONTSET | our font into tiles 0-255 at 0xA000; RA3 bits 0-1 ink, bits 4-5 paper | likely |
| 0x06 | FLASHWRITE | RA3 chip, BC3 × 256 bytes from XHL3 to offset XDE3; AND-programs like the chip and logs unerased bytes | confirmed (CF2 save writes 256 bytes and reads it back) |
| 0x07 | FLASHALLERS | accepted, nothing erased (logged) | guess |
| 0x08 | FLASHERS | erase block RB3 of chip RA3 | likely |
| 0x09/0x0B/0x0D | ALARMSET / ALARMDOWNSET / FLASHPROTECT | return RA3 = 0 | guess |
| 0x0E | GEMODESET | no-op | guess |
| 0x10-0x1A | COM* (link cable) | no cable: sends dropped, receives empty, RTS in 0xB2 | likely |
| 0x03, 0x0A, 0x0C, 0x0F, ≥0x1B | unknown | logged as "unimplemented" with the caller PC | — |

Post-boot state written by `bios_boot_state()` (values confirmed by reading NeoPop's
HLE reset; the game boots and matches Mednafen):
- XSP = 0x6C00; SR = 0xF800 (system mode, IFF 7, max mode, bank 0); PC = header entry.
- Timers: TREG0 01, TREG1 90, T01MOD 03, TFFCR B0, TREG2 90, TREG3 62, T23MOD 05,
  TRUN 80. INTE0AD 02, INTE45 32. 0xB8 = 0xB9 = 0xAA (sound and Z80 off).
- RAM: 0x6C00 entry point, 0x6C04 software ID, 0x6C06 sub-ID, 0x6C08 title,
  0x6C55 = 1, 0x6E82/0x6E84 IDs again, 0x6F80 = FF (battery), 0x6F81 = 03,
  0x6F84 = 40 (power-on), 0x6F85 = 0, 0x6F86 = 0 (user answer), 0x6F87 language
  (0 = Japanese, `--lang en` = 1), 0x6F91 = 0x6F95 = header colour byte, 0x6FB8+ vectors.
- **0x6C58/0x6C59 = flash size code of chip 0/1: 1 = 4 Mbit, 2 = 8 Mbit, 3 = 16 Mbit,
  0 = none.** Confirmed from CF2's save routine. At 0x2566C8 it does `ld C,(0x6c58)`,
  `dec 1,C` and indexes three block-address tables at 0x256700/0x25672C/0x256778
  (4/8/16 Mbit layouts). NeoPop writes 1 here; with that value CF2 erased its own
  code at 0x220000 and 0x230000 (seen with `--flash-trace` before the fix). With 3 it
  erases 0x3F8000 and 0x3FA000 (blocks 32 and 33, the 8 KiB save blocks).
- **0x6F82 = joypad**, copied from the pad at VBlank start. Confirmed: CF2 reads it at
  0x20080B and does not respond to input without it; Mednafen writes it once per frame
  (`neopop.cpp`).
- K2GE: 0x8000 = C0, window 0/0/FF/FF, REF C6, 0x8118 = 80, BG and window colour
  0x0FFF, LED FF/80, MODE 00 for colour carts.

### K2GE

- Tile rows: 16-bit little-endian, leftmost pixel in bits 15-14 (unit tests).
- Map entry: bit 15 H flip, 14 V flip, 12-9 palette (colour mode), 13 mono palette
  select, 8-0 tile.
- Sprite: bits 15/14 flip, 13 mono palette, 12-11 priority (0 = hidden), 10 X chain,
  9 Y chain, 8-0 tile; X, Y bytes; colour palette code at 0x8C00 + n.
- Layer order: BG, sprites prio 1, back plane, prio 2, front plane, prio 3. Plane 1
  is in front unless 0x8030 bit 7 is set. A lower sprite index is on top. Window
  clip uses 0x8002-0x8005 with colour 0x83F0 + 2×OOWC. NEG (0x8012 bit 7) inverts.
  Confidence: confirmed for the screens checked (title, menus, story intro).
- BG colour when 0x8118 bits 7-6 != 10: entry 0 of 0x83E0 (MAME). Guess; NeoPop always
  uses the selected entry.
- K1GE compatibility mode (mono carts) maps the 3-bit shades through 0x8380. Not
  exercised by CF2. Guess.

### Cart flash

AMD/Toshiba command set: AA@5555, 55@2AAA, then A0 (program one byte), 90 (ID: 0x98,
then device 0xAB/0x2C/0x2F by size), 80+AA+55+30@block (block erase), 80+AA+55+10@5555
(chip erase), 9A (protect, accepted and ignored), F0 (reset). Command addresses are
compared on A14-A0. Program only clears bits. Blocks are 64 KiB except the top 64 KiB:
32K + 8K + 8K + 16K. Confirmed: CF2's own table at 0x256778 lists exactly these
offsets for 16 Mbit. CF2 programs its save through BIOS FLASHWRITE but erases
through its own RAM routine copied to 0x6E00 (from ROM 0x256804) that issues the
command sequence directly. Saves: `--save PATH` stores only changed blocks.

### Oracle comparison

- Mednafen 1.32.1, built from source with only the NGP module
  (`work/oracle/build-mednafen.sh`; `brew install mednafen` failed because Homebrew's
  sandbox cannot start inside this sandbox). It ran headless with
  `SDL_VIDEODRIVER=dummy`, `-video.driver softfb` and `-qtrecord` (PNG codec), and
  ffmpeg extracted the frames.
- Result: our frames 1-860 equal Mednafen's frames 3-862 **pixel for pixel**
  (`work/tools/cmp_frames.py`). This covers the blank boot frames, the title fade-in
  and the "PRESS A BUTTON" blink. Mednafen's movie starts 2 frames earlier; this is
  likely its own boot frames, not a machine difference.
- Audio: the title jingle (0.2-2.1 s) matches in timing and pitch per 100 ms window.
  Our peak level is about 0.6× Mednafen's (mixing gain, not tuned). After the jingle
  both are silent; ours sits at a small DC offset from the DACs.
- RAM frame-by-frame comparison: not done. Mednafen has no headless RAM dump; this
  needs its debugger build or a save-state parser.

### Known gaps

- No link cable; the COM* calls behave as if no cable is attached.
- The system font covers ASCII only. The BIOS half-width katakana is blank. CF2 did
  not call SYSFONTSET in the paths run so far.
- The watchdog, A/D (fixed full battery), 16-bit timers 4/5, pattern generator,
  power button NMI and RTC alarm interrupts are not emulated.
- The clock gear is ignored (always full speed).
- Sprite-per-line limits and the C.OVR status bit are not emulated. Window registers
  and other K2GE settings are read live when each line is drawn, not latched.
- A write to unmapped 0x6FDC06 when A is pressed at the title is the game's own
  off-by-one, not an emulation error. At 0x25661D-0x25662F CF2 runs
  `ld XIY,0x25650F`, `ld XIY,(XIY+W)` (W = 8) and `ld XIY,(XIY+8)`, then
  `ld (XIY),XDE` with XDE = 0x25663D (a RETI). The pointer table at 0x25650F holds
  16-byte records at 0x25651F/0x25652F/0x25653F/0x25654F. Each record carries a user
  vector address (0x6FD4/0x6FD8/0x6FDC/0x6FE0, the timer 0-3 vectors) at +9, but the
  code reads 4 bytes at +8 and gets 0x006FDC06. So the intended "point the timer 2
  vector at RETI" never happens on hardware either. The write is dropped; Mednafen also
  drops writes to unmapped space. Method: hand-decoding the ROM bytes and the
  instruction trace. Confidence: confirmed (bytes); hardware effect of the stray write:
  likely none.
