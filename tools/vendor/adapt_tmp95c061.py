#!/usr/bin/env python3
"""One-off: build src/cpu/tlcs900/tmp95c061.cpp from MAME's file (work/mame/tmp95c061.cpp).

Keeps MAME's interrupt/timer/DMA logic verbatim and replaces only the MAME device
plumbing (constructor, address map, devcb, serial device, disassembler symbols).
"""
import pathlib

root = pathlib.Path(__file__).resolve().parents[2]
src = (root / "work/mame/tmp95c061.cpp").read_text().splitlines(keepends=True)


def lines(a, b):
    """1-based inclusive line range of the original file."""
    return "".join(src[a - 1:b])


head = r'''// license:BSD-3-Clause
// copyright-holders:Wilbert Pol, Felipe Sanches
/*******************************************************************

Toshiba TMP95C061 emulation

Adapted for cvs-cf2-decomp from MAME src/devices/cpu/tlcs900/tmp95c061.cpp
(commit 6f9a2f023e1a). The interrupt controller, micro-DMA, 8-bit timers and
A/D logic are MAME's. Changes, each marked "cvs-cf2-decomp":
- constructor/address map/devcb replaced by plain members, a switch-based
  internal_read()/internal_write() and std::function hooks;
- serial channels kept as storage only (no link cable);
- a timer, A/D or DMA-end interrupt request now also sets m_check_irqs, so it is
  taken after the next instruction instead of waiting for an unrelated event;
- save-state and disassembler symbol tables removed.

*******************************************************************/

#include "tmp95c061.h"

#include <algorithm>


tmp95c061_device::tmp95c061_device() :
	tlcs900h_device(),
	m_port_latch{ 0, 0, 0, 0, 0, 0, 0, 0, 0 },
	m_port_control{ 0, 0, 0, 0, 0, 0, 0, 0, 0 },
	m_port_function{ 0, 0, 0, 0, 0, 0, 0, 0, 0 },
	m_trun(0),
	m_t8_reg{ 0, 0, 0, 0 },
	m_t8_mode{ 0, 0 },
	m_t8_invert(0),
	m_trdc(0),
	m_to1(0),
	m_to3(0),
	m_t16_reg{ 0, 0, 0, 0 },
	m_t16_cap{ 0, 0, 0, 0 },
	m_t16_mode{ 0, 0 },
	m_t16_invert{ 0, 0 },
	m_t45cr(0),
	m_pgreg{ 0, 0 },
	m_pg01cr(0),
	m_watchdog_mode(0),
	m_sc_buf{ 0, 0 },
	m_sc_cr{ 0, 0 },
	m_sc_mod{ 0, 0 },
	m_br_cr{ 0, 0 },
	m_od_enable(0),
	m_ad_result{ 0, 0, 0, 0 },
	m_ad_mode(0),
	m_int_reg{ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
	m_iimc(0),
	m_dma_vector{ 0, 0, 0, 0 },
	m_block_cs{ 0, 0, 0, 0 },
	m_external_cs(0),
	m_mem_start_reg{ 0, 0, 0, 0 },
	m_mem_start_mask{ 0, 0, 0, 0 },
	m_dram_refresh(0),
	m_dram_access(0)
{
	set_am8_16(1);
}

template <uint8_t P>
void tmp95c061_device::port_w(uint8_t data)
{
	m_port_latch[P] = data;
	if (port_write_cb)
		port_write_cb(P, data);
}

template <uint8_t P>
uint8_t tmp95c061_device::port_r()
{
	return port_read_cb ? port_read_cb(P) : 0;
}

template <uint8_t P>
void tmp95c061_device::port_cr_w(uint8_t data)
{
	m_port_control[P] = data;
}

template <uint8_t P>
void tmp95c061_device::port_fc_w(uint8_t data)
{
	m_port_function[P] = data;
}

template <>
void tmp95c061_device::port_w<tmp95c061_device::PORT_A>(uint8_t data)
{
	m_port_latch[PORT_A] = data;
	update_porta();
}

template <>
void tmp95c061_device::port_cr_w<tmp95c061_device::PORT_A>(uint8_t data)
{
	m_port_control[PORT_A] = data;
	update_porta();
}

template <>
void tmp95c061_device::port_fc_w<tmp95c061_device::PORT_A>(uint8_t data)
{
	m_port_function[PORT_A] = data;
	update_porta();
}

void tmp95c061_device::update_porta()
{
	int fc = (m_to1 << 2) | (m_to3 << 3);

	if (port_write_cb)
		port_write_cb(PORT_A, ((fc & m_port_function[PORT_A]) | (m_port_latch[PORT_A] & ~m_port_function[PORT_A])) & m_port_control[PORT_A]);
}

/* cvs-cf2-decomp: the address map of MAME's internal_mem(), as a switch.
   Unlisted addresses read 0 (MAME's unmapped value) and ignore writes. */
uint8_t tmp95c061_device::internal_read(uint32_t offset)
{
	switch (offset)
	{
	case 0x01: return port_r<PORT_1>();
	case 0x06: return port_r<PORT_2>();
	case 0x0d: return port_r<PORT_5>();
	case 0x12: return port_r<PORT_6>();
	case 0x13: return port_r<PORT_7>();
	case 0x18: return port_r<PORT_8>();
	case 0x19: return port_r<PORT_9>();
	case 0x1e: return port_r<PORT_A>();
	case 0x1f: return port_r<PORT_B>();
	case 0x20: return trun_r();
	case 0x25: return tffcr_r();
	case 0x29: return trdc_r();
	case 0x34: case 0x35: case 0x36: case 0x37: return cap12_r(offset - 0x34);
	case 0x38: return t4mod_r();
	case 0x39: return t4ffcr_r();
	case 0x3a: return t45cr_r();
	case 0x3c: case 0x3d: case 0x3e: case 0x3f: return msar01_r(offset - 0x3c);
	case 0x44: case 0x45: case 0x46: case 0x47: return cap34_r(offset - 0x44);
	case 0x48: return t5mod_r();
	case 0x49: return t5ffcr_r();
	case 0x4c: case 0x4d: return pgreg_r(offset - 0x4c);
	case 0x4e: return pg01cr_r();
	case 0x50: return m_sc_buf[0];
	case 0x51: return m_sc_cr[0];
	case 0x52: return m_sc_mod[0];
	case 0x53: return m_br_cr[0];
	case 0x54: return m_sc_buf[1];
	case 0x55: return m_sc_cr[1];
	case 0x56: return m_sc_mod[1];
	case 0x57: return m_br_cr[1];
	case 0x58: return ode_r();
	case 0x5a: return drefcr_r();
	case 0x5b: return dmemcr_r();
	case 0x5c: case 0x5d: case 0x5e: case 0x5f: return msar23_r(offset - 0x5c);
	case 0x60: case 0x61: case 0x62: case 0x63:
	case 0x64: case 0x65: case 0x66: case 0x67: return adreg_r(offset - 0x60);
	case 0x6d: return admod_r();
	case 0x6e: return wdmod_r();
	default:
		if (offset >= 0x70 && offset <= 0x7a)
			return inte_r(offset - 0x70);
		return 0;
	}
}

void tmp95c061_device::internal_write(uint32_t offset, uint8_t data)
{
	switch (offset)
	{
	case 0x01: port_w<PORT_1>(data); break;
	case 0x04: port_cr_w<PORT_1>(data); break;
	case 0x06: port_w<PORT_2>(data); break;
	case 0x09: port_fc_w<PORT_2>(data); break;
	case 0x0d: port_w<PORT_5>(data); break;
	case 0x10: port_cr_w<PORT_5>(data); break;
	case 0x11: port_fc_w<PORT_5>(data); break;
	case 0x12: port_w<PORT_6>(data); break;
	case 0x13: port_w<PORT_7>(data); break;
	case 0x15: port_fc_w<PORT_6>(data); break;
	case 0x16: port_cr_w<PORT_7>(data); break;
	case 0x17: port_fc_w<PORT_7>(data); break;
	case 0x18: port_w<PORT_8>(data); break;
	case 0x1a: port_cr_w<PORT_8>(data); break;
	case 0x1b: port_fc_w<PORT_8>(data); break;
	case 0x1e: port_w<PORT_A>(data); break;
	case 0x1f: port_w<PORT_B>(data); break;
	case 0x20: trun_w(data); break;
	case 0x22: case 0x23: treg01_w(offset - 0x22, data); break;
	case 0x24: t01mod_w(data); break;
	case 0x25: tffcr_w(data); break;
	case 0x26: case 0x27: treg23_w(offset - 0x26, data); break;
	case 0x28: t23mod_w(data); break;
	case 0x29: trdc_w(data); break;
	case 0x2c: port_cr_w<PORT_A>(data); break;
	case 0x2d: port_fc_w<PORT_A>(data); break;
	case 0x2e: port_cr_w<PORT_B>(data); break;
	case 0x2f: port_fc_w<PORT_B>(data); break;
	case 0x30: case 0x31: case 0x32: case 0x33: treg45_w(offset - 0x30, data); break;
	case 0x38: t4mod_w(data); break;
	case 0x39: t4ffcr_w(data); break;
	case 0x3a: t45cr_w(data); break;
	case 0x3c: case 0x3d: case 0x3e: case 0x3f: msar01_w(offset - 0x3c, data); break;
	case 0x40: case 0x41: case 0x42: case 0x43: treg67_w(offset - 0x40, data); break;
	case 0x48: t5mod_w(data); break;
	case 0x49: t5ffcr_w(data); break;
	case 0x4c: case 0x4d: pgreg_w(offset - 0x4c, data); break;
	case 0x4e: pg01cr_w(data); break;
	case 0x50: m_sc_buf[0] = data; break;
	case 0x51: m_sc_cr[0] = data; break;
	case 0x52: m_sc_mod[0] = data; break;
	case 0x53: m_br_cr[0] = data; break;
	case 0x54: m_sc_buf[1] = data; break;
	case 0x55: m_sc_cr[1] = data; break;
	case 0x56: m_sc_mod[1] = data; break;
	case 0x57: m_br_cr[1] = data; break;
	case 0x58: ode_w(data); break;
	case 0x5a: drefcr_w(data); break;
	case 0x5b: dmemcr_w(data); break;
	case 0x5c: case 0x5d: case 0x5e: case 0x5f: msar23_w(offset - 0x5c, data); break;
	case 0x68: case 0x69: case 0x6a: case 0x6b: bcs_w(offset - 0x68, data); break;
	case 0x6c: bexcs_w(data); break;
	case 0x6d: admod_w(data); break;
	case 0x6e: wdmod_w(data); break;
	case 0x6f: wdcr_w(data); break;
	case 0x7b: iimc_w(data); break;
	case 0x7c: case 0x7d: case 0x7e: case 0x7f: dmav_w(offset - 0x7c, data); break;
	default:
		if (offset >= 0x70 && offset <= 0x7a)
			inte_w(offset - 0x70, data);
		break;
	}
}


void tmp95c061_device::device_start()
{
	tlcs900h_device::device_start();
	m_nmi_state = CLEAR_LINE;
	for (int i = 0; i < TLCS900_NUM_INPUTS; i++)
	{
		m_level[i] = CLEAR_LINE;
	}
}

'''

body = lines(240, 1172)
# A/D inputs: devcb -> std::function
for ch in ("m_ad_mode & 0x03", "3", "2", "1", "0"):
    body = body.replace(f"m_an_read[{ch}](0)", f"(an_read_cb ? an_read_cb({ch}) : 0x3ff)")
# NMI input name
body = body.replace("\tcase INPUT_LINE_NMI:\n", "")

# Interrupt requests raised by timers and DMA ends: also schedule an IRQ check.
def mark(old):
    global body
    n = body.count(old)
    assert n > 0, old
    body = body.replace(old, old + " m_check_irqs = 1; /* cvs-cf2-decomp */")

for reg in ("INTET10", "INTET32"):
    for bit in ("0x08", "0x80"):
        mark(f"m_int_reg[{reg}] |= {bit};")
for reg in ("INTETC10", "INTETC32"):
    for bit in ("0x08", "0x80"):
        mark(f"m_int_reg[{reg}] |= {bit};")

tail = lines(1218, 1354)

out = head + body + "\n" + tail
dst = root / "src/cpu/tlcs900/tmp95c061.cpp"
dst.write_text(out)
print("wrote", dst, len(out.splitlines()), "lines")
