#!/usr/bin/env python3
"""Mutation check of the readable game code (src/game/) against cf2-fntest.

Each mutation is a one-line change to a file in src/game/. For each one this
copies the source tree to a scratch tree (work/game/mut/tree, so no file another
worker or the user is editing is ever touched), applies the change there, builds
cf2-fntest in work/build-game-mut, runs it on the mutation's script (plus the
synthetic cases when the script is `reload`) and reports CAUGHT (cf2-fntest
found a mismatch), MISSED, "does not build" or "pattern not found".

  tools/game/mutate.py [--rom ROM] [--only NAME ...] [--list] [--jobs N]
  tools/game/mutate.py --muts FILE     # extra mutations, one per line:
                                       #   path|old|new|name|script|routines

Mutations are applied to the scratch tree one at a time; never run two copies of
this tool at once (they share the scratch tree and build directory)."""
import argparse
import os
import subprocess
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
# MUT_TREE / MUT_BUILD: where the scratch tree and its build go
TREE = os.environ.get("MUT_TREE", os.path.join(ROOT, "work", "game", "mut", "tree"))
BUILD = os.environ.get("MUT_BUILD", os.path.join(ROOT, "work", "build-game-mut"))
SAVES = os.path.join(ROOT, "work", "game", "cov")

# (file, old, new, name, script, routines)
MUTS = [
    # text and cards (the first set, 2026-11-21)
    ("src/game/text_render.cpp", "m_a.count = uint8_t(m_a.count + x);", "m_a.count = uint8_t(m_a.count + x + 1);", "choice width +2", "reload", "all"),
    ("src/game/text_render.cpp", "first_row = m_win.width;", "first_row = 0;", "2 choices one row lower", "reload", "all"),
    ("src/game/text_render.cpp", "kIdsInsert17 + (arg & 0xFF)", "kIdsInsert16 + (arg & 0xFF)", "code 17 base", "reload", "all"),
    ("src/game/text_render.cpp", "number(uint32_t(high) << 16 | arg);", "number(arg);", "24-bit number", "reload", "all"),
    ("src/game/text_render.cpp", "m_a.column = uint8_t(area - pos);", "m_a.column = 0;", "menu abort column", "reload", "all"),
    ("src/game/text_render.cpp", "row_start = y == 1 ? m_win.width : uint8_t(m_win.width * 2);", "row_start = y == 1 ? m_win.width : uint8_t(m_win.width * 3);", "menu row 2", "reload", "all"),
    ("src/game/text_render.cpp", "m_win.cursor = cursor;\n\tm_win.menu_c = 1;", "m_win.cursor = 0;\n\tm_win.menu_c = 1;", "yes/no cursor", "reload", "all"),
    ("src/game/text_render.cpp", "if (c >= FIRST_GLYPH || c == 0x0F)", "if (c >= FIRST_GLYPH)", "glyph 0F", "reload", "all"),
    ("src/game/text.cpp", "const bool ink = ((row >> shift) & 2) != 0;", "const bool ink = ((row >> shift) & 1) != 0;", "recolour bit", "reload", "all"),
    # display queue
    ("src/game/display.cpp", "if (ptr > kQueueLast) {", "if (ptr >= kQueueLast) {", "queue full limit", "world_map", "dialogue,window"),
    ("src/game/display.cpp", "high = uint8_t(high + 8);", "high = uint8_t(high + 4);", "plane 2 map", "story_duel2", "dialogue,window"),
    ("src/game/display.cpp", "out.high = uint8_t((addr >> 8) & 0x98);", "out.high = uint8_t((addr >> 8) & 0x90);", "map high bits", "world_map", "dialogue,window"),
    ("src/game/display.cpp", "offset = uint16_t(offset - 0x40);", "offset = uint16_t(offset - 0x20);", "scroll row wrap", "world_map", "dialogue,window"),
    # dialogue box (register-exact steps, wave 5)
    ("src/game/dialogue.cpp", "w(r, A(r) == 0x20 ? 1 : 4);", "w(r, A(r) == 0x20 ? 1 : 3);", "reveal speed", "story_duel", "dialogue,window"),
    ("src/game/dialogue.cpp", "v.reveal_entry = uint16_t(v.reveal_entry + 1);", "v.reveal_entry = uint16_t(v.reveal_entry + 2);", "reveal next tile", "world_map", "dialogue,window"),
    ("src/game/dialogue.cpp", "if (v.rows == 2)\n\t\treturn after_page();", "if (v.rows != 0)\n\t\treturn after_page();", "3-row reveal", "story_duel2", "dialogue,window"),
    ("src/game/dialogue.cpp", "a(r, uint8_t(A(r) + 0x11));", "a(r, uint8_t(A(r) + 0x10));", "arrow column", "world_map", "dialogue,window"),
    ("src/game/dialogue.cpp", "draw_arrow((A(r) & 0x10) ?", "draw_arrow((A(r) & 0x08) ?", "arrow blink period", "world_map", "dialogue,window"),
    ("src/game/dialogue.cpp", "if (m_bus.read8(r.xde) == text::SPEAKER)", "if (m_bus.read8(r.xde) == text::END)", "speaker line flag", "world_map", "dialogue,window"),
    ("src/game/dialogue.cpp", "} else if (C(r) == 0x17) {", "} else if (C(r) == 0x16) {", "scan code 17 quirk", "world_map", "dialogue,window"),
    ("src/game/dialogue.cpp", "a(r, uint8_t(v.cursor + 1));", "a(r, v.cursor);", "yes/no answer", "deck_save", "dialogue,window"),
    ("src/game/dialogue.cpp", "m_slot.timer = kAnswerFrames;", "m_slot.timer = 0x0F;", "answer delay", "reload", "dialogue,window"),
    ("src/game/dialogue.cpp", "c(r, uint8_t(C(r) * 2));", "c(r, C(r));", "cursor row", "reload", "dialogue,window"),
    ("src/game/dialogue.cpp", "if (v.mode == A(r))\n\t\tm_rom.sound(SND_PAGE);", "if (v.mode != A(r))\n\t\tm_rom.sound(SND_PAGE);", "open sound", "deck_save", "dialogue,window"),
    ("src/game/dialogue.cpp", "v.text_tiles = 0x24;", "v.text_tiles = 0x25;", "2-row tile count", "reload", "dialogue,window"),
    ("src/game/dialogue.cpp", "if ((mode & field) == 0)", "if ((mode & field) != 0)", "say_mode merge", "world_map", "dialogue,window"),
    ("src/game/dialogue.cpp", "if (count >= 8)", "if (count >= 7)", "queue size", "world_map", "dialogue,window"),
    ("src/game/dialogue.cpp", "bc(r, uint16_t(lo16(r.xhl) + 2));  // the arrow", "bc(r, uint16_t(lo16(r.xhl) + 1));  // the arrow", "arrow glyph", "reload", "dialogue,window"),
    ("src/game/dialogue.cpp", "if (v.status == text::TEXT_END) {", "if (v.status == text::TEXT_FULL_AT_BREAK) {", "next id at text end", "world_map", "dialogue,window"),
    # registers the steps leave (read by later ROM code)
    ("src/game/dialogue.cpp", "de(r, uint16_t(lo16(r.xde) - 1));", "de(r, uint16_t(lo16(r.xde) - 2));", "label corner tile (DE)", "world_map", "dialogue,window"),
    ("src/game/dialogue.cpp", "\t} while (--n);\n\th(r, 0);", "\t} while (--n);", "tile fill leaves H = 0", "reload", "dialogue,window"),
    ("src/game/dialogue.cpp", "w(r, v.flags & 0x1F);", "w(r, uint8_t(v.flags & 0x1F) | 0x40);", "done: W", "reload", "dialogue,window"),
    ("src/game/dialogue.cpp", "a(r, v.mode & WAIT_MASK);\n\tresume_at(WAIT_KEY_ONLY);", "a(r, v.mode & REVEAL_MASK);\n\tresume_at(WAIT_KEY_ONLY);", "after page: A", "world_map", "dialogue,window"),
    ("src/game/dialogue.cpp", "\tr.xix = s;\n\t\tm_slot.resume_at(s);", "\tm_slot.resume_at(s);", "continuation in XIX", "reload", "dialogue,window"),
    ("src/game/dialogue.cpp", "c(r, uint8_t(C(r) + A(r) - 1));  // right column", "c(r, uint8_t(C(r) + A(r)));  // right column", "backdrop: C", "story_duel", "dialogue,window"),
    ("src/game/dialogue.cpp", "r.xix = text::kCharRam + 16;", "r.xix = text::kCharRam;", "frame glyphs: XIX", "reload", "dialogue,window"),
    ("src/game/routines_dialogue.cpp", "\tset_byte0(r.xhl, o.high);", "", "fill: L", "reload", "display"),
    ("src/game/routines_dialogue.cpp", "\tset_byte1(r.xhl, cols);", "\tset_byte1(r.xhl, 0);", "fill at once: H", "story_duel", "display"),
    ("src/game/routines_dialogue.cpp", "\tr.set_carry(o.queued);", "\tr.set_carry(true);", "fill: carry", "story_duel", "display"),
    ("src/game/display.cpp", "\tout.last = e;", "\tout.last = first;", "fill at once: E", "story_duel", "display"),
    # task list
    ("src/game/task.cpp", "if (next >= ring_bytes)", "if (next > ring_bytes)", "pool ring wrap", "tutorial", "task"),
    ("src/game/task.cpp", "run = !(pause & 0x8000);", "run = !(pause & 0x4000);", "pause bit", "tutorial", "task"),
    ("src/game/task.cpp", "bus.write16(uint32_t(next) + 4, prev);", "bus.write16(uint32_t(next) + 4, next);", "unlink prev", "tutorial", "task"),
    # card list cells
    ("src/game/screens.cpp", "bus.write8(p++, blank);", "bus.write8(p++, digit0);", "leading blank", "reload", "list,text"),
    ("src/game/screens.cpp", "for (uint32_t i = 0; i <= w; ++i)", "for (uint32_t i = 0; i < w; ++i)", "number terminator", "reload", "list,text"),
    ("src/game/screens.cpp", "uint8_t(bus.read8(r.xix + int16_t(lo16(r.xde))) & 0x7F)", "uint8_t(bus.read8(r.xix + int16_t(lo16(r.xde))) & 0xFF)", "owned flag bit", "reload", "list,text"),
    ("src/game/routines_screens.cpp", "set_byte0(r.xwa, uint8_t(bus.read8(r.xhl) & 3));", "set_byte0(r.xwa, uint8_t(bus.read8(r.xhl) & 1));", "kind icon index", "reload", "list,text"),
    # card list page (wave 5)
    ("src/game/screens.cpp", "set_lo16(r.xde, bus.read8(r.xix + int16_t(lo16(r.xwa))));", "set_lo16(r.xde, bus.read8(r.xix + int16_t(lo16(r.xwa)) + 1));", "page: display order", "deck_save", "list.page"),
    ("src/game/screens.cpp", "if (lo16(r.xbc) >= kRows)", "if (lo16(r.xbc) > kRows)", "page: 8 rows", "deck_save", "list.page"),
    ("src/game/screens.cpp", "r.xiy = record + (queued ? kRecordSize : 8);", "r.xiy = record + (queued ? kRecordSize - 1 : 8);", "page: XIY past the record", "deck_save", "list.page"),
    ("src/game/screens.cpp", "0x2000 | kKindTiles", "0x0000 | kKindTiles", "page: kind map entry", "deck_save", "list.page"),
    ("src/game/screens.cpp", "h(r, kCountWidth * kRows);", "h(r, kCountWidth * kRows - 1);", "page: count tiles cleared", "deck_save", "list.page"),
    ("src/game/screens.cpp", "bc(r, uint16_t(byte0(r.xbc) * tiles + kNameTiles));", "bc(r, uint16_t(byte0(r.xbc) * 7 + kNameTiles));", "page: name tile stride", "deck_save", "list.page"),
    ("src/game/display.cpp", "\t} while (left >= cols);", "\t} while (left > cols);", "panel rows", "deck_save", "list.page"),
]


def sync_tree(head_files):
    os.makedirs(TREE, exist_ok=True)
    subprocess.run(["rsync", "-a", "--delete", "--exclude", "/work", "--exclude", "/build", "--exclude", "/rom",
                    "--exclude", "/.git", "--exclude", "/english-patch-ips", "--exclude", ".DS_Store",
                    ROOT + "/", TREE + "/"], check=True)
    # files another worker is in the middle of editing can be taken from git HEAD
    for f in head_files:
        data = subprocess.run(["git", "-C", ROOT, "show", "HEAD:" + f], capture_output=True, check=True).stdout
        open(os.path.join(TREE, f), "wb").write(data)


_stamp = [0.0]


def bump(path):
    """Gives `path` a modification time later than anything built so far, so make
    always recompiles it (a mutation and its restore can land in the same tick)."""
    import time
    _stamp[0] = max(_stamp[0] + 2, time.time() + 2)
    os.utime(path, (_stamp[0], _stamp[0]))


def build():
    if not os.path.exists(os.path.join(BUILD, "CMakeCache.txt")):
        subprocess.run(["cmake", "-S", TREE, "-B", BUILD, "-DCMAKE_PREFIX_PATH=/opt/homebrew"], capture_output=True)
    b = subprocess.run(["cmake", "--build", BUILD, "--target", "cf2-fntest", "cf2-game-tests", "cf2-menu-tests", "-j10"],
                       capture_output=True, text=True)
    return b.returncode == 0


def bot_save(script):
    """The save a bot script starts from (its "# save: PATH" header), or None."""
    for line in open(os.path.join(ROOT, "tests", "inputs", script + ".txt")):
        if line.startswith("# save:"):
            return os.path.join(ROOT, line.split()[2])
        if not line.startswith("#"):
            break
    return None


def run(rom, script, routines):
    # (wave 7) "SCRIPT@N": only the first N frames (the long bot scripts)
    script, _, frames = script.partition("@")
    args = [os.path.join(BUILD, "cf2-fntest"), "--rom", rom, "--input", os.path.join(ROOT, "tests", "inputs", script + ".txt"),
            "--routines", routines, "--quiet", "--max-report", "0"]
    if frames:
        args += ["--frames", frames]
    # as tools/game/verify_all.sh: the later scripts start from deck_save's save,
    # a bot script from the save its header names, or a fresh cart without one
    sav = os.path.join(SAVES, "deck_save.sav")
    if script.startswith("bot_"):
        b = bot_save(script)
        if b:
            args += ["--save", b]  # cf2-fntest only reads the save
    elif script not in ("story_duel", "deck_save", "capcom_duel", "name_entry_rom"):  # (name_entry_rom: names worker)
        args += ["--save", sav]
    if script == "free_battle_win":
        args += ["--pin-reads", "2006e3,2006e7,200712,200716,20293f,202945"]
    if script == "reload":
        args += ["--synthetic"]
    return subprocess.run(args, capture_output=True, text=True).returncode


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--rom", default=os.path.join(ROOT, "work", "cf2.ngc"))
    ap.add_argument("--only", nargs="*", default=[])
    ap.add_argument("--muts")
    ap.add_argument("--list", action="store_true")
    ap.add_argument("--head", nargs="*", default=[],
                    help="files to take from git HEAD in the scratch tree (e.g. a shared file mid-edit)")
    a = ap.parse_args()
    muts = list(MUTS)
    if a.muts:
        for line in open(a.muts):
            if line.strip() and not line.startswith("#"):
                muts.append(tuple(line.rstrip("\n").split("|")))
    if a.list:
        for m in muts:
            print(f"{m[3]:28} {m[0]} ({m[4]}, {m[5]})")
        return
    sync_tree(a.head)
    caught = missed = 0
    for path, old, new, name, script, routines in muts:
        if a.only and name not in a.only:
            continue
        full = os.path.join(TREE, path)
        src = open(full).read()
        if old not in src:
            print(f"{name}: pattern not found", flush=True)
            continue
        try:
            open(full, "w").write(src.replace(old, new, 1))
            bump(full)
            if not build():
                print(f"{name}: does not build", flush=True)
                continue
            # the ROM-free unit tests first (cheap), then the differential test
            unit = any(subprocess.run([os.path.join(BUILD, t)], capture_output=True).returncode != 0
                       for t in ("cf2-game-tests", "cf2-menu-tests"))  # (cf2-menu-tests: menus worker, wave 6)
            rc = 0 if unit else run(a.rom, script, routines)
            ok = unit or rc == 3
            caught += ok
            missed += not ok
            how = "unit tests" if unit else f"{script}, exit {rc}"
            print(f"{name}: {'CAUGHT' if ok else 'MISSED'} ({how})", flush=True)
        finally:
            open(full, "w").write(src)
            bump(full)
    build()
    print(f"caught {caught}, missed {missed}")


if __name__ == "__main__":
    sys.exit(main())
