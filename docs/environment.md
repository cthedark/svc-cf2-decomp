# Environment

How to set up the tools this project uses, with exact versions and every local patch.

## Ghidra (disassembly)

Set up on 2026-11-21 on macOS (Apple silicon).

### Versions

| Component | Version | Where | License |
|---|---|---|---|
| Ghidra | 12.1.4 PUBLIC, built 2026-09-21, revision `8b6bbb857acc` | `~/tools/ghidra_12.1.4_PUBLIC` | Apache-2.0 |
| Java | OpenJDK Corretto 25.0.3 (mise shim); Ghidra needs 21 or newer | `~/.local/share/mise/shims/java` | GPL-2.0 + CE |
| Gradle | 9.7.1, through Ghidra's own wrapper `support/gradle/gradlew` | downloaded by the wrapper | Apache-2.0 |
| TLCS-900/H processor module | [nevesnunes/ghidra-tlcs900h](https://github.com/nevesnunes/ghidra-tlcs900h) commit `4679796` (2026-10-27) | `work/thirdparty/ghidra-tlcs900h` | MIT (`LICENSE`, also reported by the GitHub API) |
| Neo Geo Pocket loader | [nevesnunes/ghidra-neogeopocket-loader](https://github.com/nevesnunes/ghidra-neogeopocket-loader) commit `88a637d` (2023-08-18) | `work/thirdparty/ghidra-neogeopocket-loader` | **None.** No license file; the GitHub API reports no license. The Java file carries the Apache-2.0 header from Ghidra's extension template, which is not a grant from the author. Treat it as all rights reserved: use it locally, do not copy its code into this repository. |
| ngdis (second disassembler, optional) | [jounikor/ngdis](https://github.com/jounikor/ngdis) commit `a16a231` (2019-10-13), v0.36 | `work/thirdparty/ngdis` | **None.** "(c) 2001 Jouni Korhonen", no license file. Local use only. |

`work/` is git-ignored, so the clones and builds stay out of the repository.

### Decompiler native (mac_arm_64)

`Ghidra/Features/Decompiler/os/mac_arm_64/decompile` already exists in this install: a Mach-O
arm64 binary, ad-hoc signed, dated 2026-10-14 (the rest of the install is dated 2026-09-21,
so it was built locally after unpacking). The `sleigh` native is not built for mac_arm_64.
It is not needed: `support/sleigh` runs the Java SLEIGH compiler. Evidence the decompiler
runs: the "Decompiler Switch Analysis" analyzer, which starts the `decompile` process,
recovered jump tables (for example 255 targets for the `jp XIX` at 0x21BC12).

If the binary is missing on another machine, build it with either:

```sh
# Gradle route (needs Xcode command line tools)
cd ~/tools/ghidra_12.1.4_PUBLIC/support/gradle && ./gradlew buildNatives

# make route
cd ~/tools/ghidra_12.1.4_PUBLIC/Ghidra/Features/Decompiler/src/decompile/cpp
make ghidra_opt
cp ghidra_opt ../../../os/mac_arm_64/decompile
```

I did not rebuild it; these commands are recorded from Ghidra's build layout, not run here.

### 1. Install the processor module

```sh
P=/Users/cthedark/projects/personal/cvs-cf2-decomp
G=~/tools/ghidra_12.1.4_PUBLIC
mkdir -p "$P/work/thirdparty" && cd "$P/work/thirdparty"
git clone https://github.com/nevesnunes/ghidra-tlcs900h.git
git -C ghidra-tlcs900h checkout 4679796

T="$G/Ghidra/Processors/TLCS900H"
mkdir -p "$T"
rsync -a --exclude .git --exclude '*.png' ghidra-tlcs900h/ "$T/"
rm "$T/data/languages/tlcs900h.sla"           # upstream ships a format-3 .sla (Ghidra 10.x)
python3 "$P/tools/ghidra/patch_tlcs900h.py" "$T/data/languages"
"$G/support/sleigh" "$T/data/languages/tlcs900h.slaspec"
```

The README's install step is a plain copy into `Ghidra/Processors/TLCS900H`. Two things are
added here:

- The `.sla` is recompiled. Upstream's `tlcs900h.sla` is the old XML format (`<sleigh
  version="3"`, from Ghidra 10.3.2); 12.1.4's compiler writes a different binary format. I
  recompiled rather than test whether 12.1.4 accepts the old file (not tested). The spec
  compiles on 12.1.4 with warnings only (unused tables `addr32`/`rel32`, unsigned-zero
  comparisons, one NOP constructor). The patches below need a recompile anyway.
- `tools/ghidra/patch_tlcs900h.py` applies two fixes. It only adds/replaces SLEIGH
  constructors and is idempotent.

#### Patch 1: unconditional branches (`cc = T`)

Upstream decodes `jr T,x`, `jrl T,x`, `jp T,(r)`, `call T,(r)` and `ret T` through the
generic condition constructors, whose p-code is `if (cc) goto ...`. With cc = T the condition
is constant 1, but Ghidra still types the instruction as a conditional flow and disassembles
the bytes after every `jr` (opcode 0x68, the normal short jump) as code. On this ROM that put
data into thousands of functions (for example, `0xFF` filler decoded as 31,593 `swi 7`).

The patch inserts before each of the 23 generic constructors (5 in `tlcs900h.sinc`, 18 in
`dst_mem.sinc`) a copy restricted to `flags_00_03=0x8` (or `w_flags_08_11=0x8`) with the
condition removed. The listing shows `jr 0x...` instead of `jr T,0x...`, as MAME does.

#### Patch 2: LDX is 6 bytes

Upstream decodes `ldx (n),#` (opcode 0xF7) as 3 bytes. MAME's TLCS-900 core (`op_LDX` in
`src/devices/cpu/tlcs900/900tbl.hxx`) reads five operand bytes, `F7 xx n xx # xx`, and uses the
2nd and 4th; ngdis prints the same 6-byte form. The patch replaces the constructor with
`op_00_07=0xf7 ; op_04_07 ; addr8 ; simm8 ; imm8 ; flags_00_03` (distinct unconstrained
fields for the padding bytes, since SLEIGH refuses the same field twice).

Installed file hashes after patching (SHA-256), for checking another setup:

```
83f3517db3f2b24dcc360088044267cf1c2d03f05676fe4538c9d1f55ac499fc  tlcs900h.sinc
4477cb2fd7361c02e07c91936ebb1490f325f9aed26d9384a39b63cf2f895878  dst_mem.sinc
7a1d224bd572051d63e32ed7ec02cbfd3e005314a464bbe101a60deb75299b17  reg.sinc      (unchanged)
ab8f1fdd6b8617630accf425f571faa1945835c774f0019caea94d447717196d  src_mem.sinc  (unchanged)
```

Known module issue not patched: the `ret cc,(mem)` constructors in `dst_mem.sinc` accept
byte pairs that MAME and ngdis treat as invalid. They only showed up in data decoded as code
(3 sites; see `docs/notes-disassembly.md`).

### 2. Build and install the loader

```sh
cd "$P/work/thirdparty"
git clone https://github.com/nevesnunes/ghidra-neogeopocket-loader.git
git -C ghidra-neogeopocket-loader checkout 88a637d
```

Two source changes are needed in
`src/main/java/neogeopocketloader/NeoGeoPocketLoader.java` (left as local, uncommitted edits
in the clone; described here instead of shipped as a patch because the loader has no license):

1. **Ghidra 12 loader API.** `AbstractLibrarySupportLoader.load` changed from
   `load(ByteProvider, LoadSpec, List<Option>, Program, TaskMonitor, MessageLog)` to
   `load(Program, Loader.ImporterSettings)`. Change the signature to
   `protected void load(Program program, ImporterSettings settings)` and take `provider`,
   `monitor` and `log` from `settings.provider()`, `settings.monitor()` and `settings.log()`
   at the top of the method. Without this, `javac` reports "is not abstract and does not
   override abstract method load(Program,ImporterSettings)".
2. **Headless BIOS prompt.** When `/tmp/ngpcbios.rom` does not exist the loader opens a
   Swing dialog asking for a BIOS file, which cannot work headless. Change the `else` before
   `OptionDialog.showOptionNoCancelDialog` to
   `else if (!ghidra.util.SystemUtilities.isInHeadlessMode())`. Headless, the BIOS block is
   then created uninitialized, which is what this project wants (no BIOS image is used).

Build with Ghidra's bundled Gradle wrapper (no separate Gradle install needed) and install:

```sh
cd "$P/work/thirdparty/ghidra-neogeopocket-loader"
"$G/support/gradle/gradlew" -PGHIDRA_INSTALL_DIR="$G" buildExtension
Z=$(ls dist/ghidra_12.1.4_PUBLIC_*_ghidra-neogeopocket-loader.zip)
cp "$Z" "$G/Extensions/Ghidra/"                 # what the README says
mkdir -p "$G/Ghidra/Extensions" && unzip -o -q "$Z" -d "$G/Ghidra/Extensions/"
```

The README stops at copying the zip into `Extensions/Ghidra`, after which the GUI's
File > Install Extensions unpacks it. Unpacking into `Ghidra/Extensions/` is the headless
equivalent; `analyzeHeadless -loader NeoGeoPocketLoader` then finds it.

Make sure no `/tmp/ngpcbios.rom` exists, or the loader maps it into the BIOS block.

### 3. Run the analysis

```sh
cd /Users/cthedark/projects/personal/cvs-cf2-decomp
tools/ghidra/run_analysis.sh            # about 30 s to 2.5 min
python3 tools/ghidra/crosscheck_ngdis.py   # optional, needs ngdis (below)
```

`run_analysis.sh` checks the ROM SHA-1, imports into the Ghidra project `work/ghidra/cf2`
(replacing it), and runs:

- `tools/ghidra/NgpcPrepare.java` (pre-analysis): checks the memory map, labels the vector
  table and BIOS jump table, and turns off two analyzers ("Create Address Tables" and
  "Non-Returning Functions - Discovered"; reasons in `docs/notes-disassembly.md`).
- Ghidra auto-analysis.
- `tools/ghidra/NgpcSeed.java`: seeds interrupt handlers, task continuations, callbacks and
  pointer tables, runs the address-table analyzer over the code area only, and finds BIOS
  call numbers.
- `tools/ghidra/NgpcExport.java`: writes the `config/` lists.

Outputs:

| File | Committable | Contents |
|---|---|---|
| `config/functions.txt` | yes | CPU address, size, name per function |
| `config/interrupt_handlers.txt` | yes | handler pointers written to 0x6FB8-0x6FFF |
| `config/bios_calls.txt` | yes | BIOS call numbers and call sites |
| `config/code_pointers.txt` | yes | stored code pointers (continuations, callbacks, tables) |
| `config/indirect_branches.txt` | yes | computed jumps/calls with resolved target counts |
| `work/ghidra/out/*` | no | logs and detail files that contain instruction text |
| `work/ghidra/cf2.gpr`, `cf2.rep/` | no | the Ghidra project |

Logs: `work/ghidra/logs/headless.log`. Ghidra also writes
`~/Library/ghidra/ghidra_12.1.4_PUBLIC/application.log` (its user settings directory, created
by the first run).

### ngdis (optional cross-check)

```sh
cd "$P/work/thirdparty"
git clone https://github.com/jounikor/ngdis.git && cd ngdis
make LOCAL_CFLAGS="-O -w -Wno-implicit-function-declaration -include stdlib.h -include string.h -include stdio.h"
```

The 2001 sources call `exit`, `atoi`, `free` and `strtoul` without including `stdlib.h`,
which current Apple clang rejects; the flags force the headers in instead of editing the
code. Produces `work/thirdparty/ngdis/ngd`.

The Ghidra install itself is not under version control. Everything above writes only to
`~/tools/ghidra_12.1.4_PUBLIC` (module, extension), `~/Library/ghidra` (Ghidra's own
settings) and this project's `work/`.
