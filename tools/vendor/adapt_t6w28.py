#!/usr/bin/env python3
"""One-off: build src/ngpc/t6w28.cpp from MAME's sound/t6w28.cpp (BSD-3).

The register-write and sample-generation code is MAME's, unchanged; only the
device plumbing (stream allocation, save states, device type) is replaced.
"""
import pathlib
import re

root = pathlib.Path(__file__).resolve().parents[2]
text = (root / "work/mame/t6w28.cpp").read_text()

text = text.replace('#include "emu.h"\n#include "t6w28.h"\n', '#include "t6w28.h"\n\n#include <algorithm>\n')
text = text.replace("m_channel->update();", "if (sync) sync(); /* cvs-cf2-decomp: catch the stream up first */")
text = text.replace("\tm_channel = stream_alloc(0, 2, m_sample_rate);\n", "")
text = re.sub(r"\n\tsave_item\(NAME\([a-z_]+\)\);", "", text)
text = text.replace("m_sample_rate = clock() / 16;", "m_sample_rate = m_clock / 16;")
# drop the MAME device type / constructor at the end
cut = text.index("DEFINE_DEVICE_TYPE(T6W28")
text = text[:cut] + """t6w28_device::t6w28_device(uint32_t clock)
	: m_clock(clock)
{
	device_start();
}
"""
text = text.replace(
    "  t6w28.c (based on sn74696.c)",
    "  t6w28.c (based on sn74696.c)\n\n"
    "  Adapted for cvs-cf2-decomp from MAME src/devices/sound/t6w28.cpp\n"
    "  (commit 6f9a2f023e1a): stream/device plumbing replaced by a small\n"
    "  sound_stream stand-in (see t6w28.h); sound logic unchanged.",
)
(root / "src/ngpc/t6w28.cpp").write_text(text)
print("ok")
