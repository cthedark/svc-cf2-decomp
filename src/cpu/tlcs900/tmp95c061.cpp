// license:BSD-3-Clause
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
- save-state and disassembler symbol tables removed;
- recomp_quiet() added at the end of the file for the static recompiler (not
  produced by tools/vendor/adapt_tmp95c061.py; re-add it if the file is rebuilt).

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

void tmp95c061_device::device_reset()
{
	tlcs900h_device::device_reset();

	m_to1 = 0;
	m_to3 = 0;

	m_ad_cycles_left = 0;
	m_timer_pre = 0;
	m_timer_change[0] = 0;
	m_timer_change[1] = 0;
	m_timer_change[2] = 0;
	m_timer_change[3] = 0;

	m_port_latch[PORT_1] = 0x00;
	m_port_latch[PORT_2] = 0xff;
	m_port_latch[PORT_5] = 0x3d;
	m_port_latch[PORT_6] = 0x3b;
	m_port_latch[PORT_7] = 0xff;
	m_port_latch[PORT_8] = 0x3f;
	m_port_latch[PORT_A] = 0x0f;
	m_port_latch[PORT_B] = 0xff;
	std::fill_n(&m_port_control[0], NUM_PORTS, 0x00);
	std::fill_n(&m_port_function[0], NUM_PORTS, 0x00);
	m_port_control[PORT_A] = 0x0c; // HACK ngpc needs this but should be zero
	m_port_function[PORT_A] = 0x0c; // HACK ngpc needs this but should be zero
	m_trun = 0x00;
	std::fill_n(&m_t8_mode[0], 2, 0x00);
	m_t8_invert = 0xcc;
	m_trdc = 0x00;
	std::fill_n(&m_t16_mode[0], 2, 0x20);
	std::fill_n(&m_t16_invert[0], 2, 0x00);
	m_t45cr = 0x00;
	m_pgreg[0] &= 0x0f;
	m_pgreg[1] &= 0x0f;
	m_pg01cr = 0x00;
	m_watchdog_mode = 0x80;
	for (int i = 0; i < 2; i++)
	{
	}
	m_od_enable = 0x00;
	m_ad_mode = 0x00;
	std::fill_n(&m_int_reg[0], 0xb, 0x00);
	m_iimc = 0x00;
	std::fill_n(&m_dma_vector[0], 4, 0x00);
	m_block_cs[0] = 0x00;
	m_block_cs[1] = 0x00;
	m_block_cs[2] = 0x10;
	m_block_cs[3] = 0x00;
	m_external_cs = 0x00;
	std::fill_n(&m_mem_start_reg[0], 4, 0xff);
	std::fill_n(&m_mem_start_mask[0], 4, 0xff);
	m_dram_refresh = 0x00;
	m_dram_access = 0x80;
}

enum
{
	INTE0AD,
	INTE45,
	INTE67,
	INTET10,
	INTET32,
	INTET54,
	INTET76,
	INTES0,
	INTES1,
	INTETC10,
	INTETC32
};

static const struct {
	uint8_t reg;
	uint8_t iff;
	uint8_t vector;
} tmp95c061_irq_vector_map[] =
{
	{ INTETC32, 0x80, 0x80 },   // INTTC3
	{ INTETC32, 0x08, 0x7c },   // INTTC2
	{ INTETC10, 0x80, 0x78 },   // INTTC1
	{ INTETC10, 0x08, 0x74 },   // INTTC0
	{ INTE0AD,  0x80, 0x70 },   // INTAD
	{ INTES1,   0x80, 0x6c },   // INTTX1
	{ INTES1,   0x08, 0x68 },   // INTRX1
	{ INTES0,   0x80, 0x64 },   // INTTX0
	{ INTES0,   0x08, 0x60 },   // INTRX0
	{ INTET76,  0x80, 0x5c },   // INTTR7
	{ INTET76,  0x08, 0x58 },   // INTTR6
	{ INTET54,  0x80, 0x54 },   // INTTR5
	{ INTET54,  0x08, 0x50 },   // INTTR4
	{ INTET32,  0x80, 0x4c },   // INTT3
	{ INTET32,  0x08, 0x48 },   // INTT2
	{ INTET10,  0x80, 0x44 },   // INTT1
	{ INTET10,  0x08, 0x40 },   // INTT0
								// 0x3c - reserved
	{ INTE67,   0x80, 0x38 },   // INT7
	{ INTE67,   0x08, 0x34 },   // INT6
	{ INTE45,   0x80, 0x30 },   // INT5
	{ INTE45,   0x08, 0x2c },   // INT4
	{ INTE0AD,  0x08, 0x28 }    // INT0
};
static constexpr u8 NUM_MASKABLE_IRQS = sizeof(tmp95c061_irq_vector_map) / 3;


int tmp95c061_device::tlcs900_process_hdma(int channel)
{
	uint8_t vector = (m_dma_vector[channel] & 0x1f) << 2;

	/* Check if any HDMA actions should be performed */
	if (vector >= 0x28 && vector != 0x3c && vector < 0x74)
	{
		int irq = 0;

		while (irq < NUM_MASKABLE_IRQS && tmp95c061_irq_vector_map[irq].vector != vector)
			irq++;

		/* Check if our interrupt flip-flop is set */
		if (irq < NUM_MASKABLE_IRQS && m_int_reg[tmp95c061_irq_vector_map[irq].reg] & tmp95c061_irq_vector_map[irq].iff)
		{
			switch (m_dmam[channel].b.l & 0x1f)
			{
			case 0x00:
				WRMEM(m_dmad[channel].d, RDMEM(m_dmas[channel].d));
				m_dmad[channel].d += 1;
				m_cycles += 8;
				break;
			case 0x01:
				WRMEMW(m_dmad[channel].d, RDMEMW(m_dmas[channel].d));
				m_dmad[channel].d += 2;
				m_cycles += 8;
				break;
			case 0x02:
				WRMEML(m_dmad[channel].d, RDMEML(m_dmas[channel].d));
				m_dmad[channel].d += 4;
				m_cycles += 12;
				break;
			case 0x04:
				WRMEM(m_dmad[channel].d, RDMEM(m_dmas[channel].d));
				m_dmad[channel].d -= 1;
				m_cycles += 8;
				break;
			case 0x05:
				WRMEMW(m_dmad[channel].d, RDMEMW(m_dmas[channel].d));
				m_dmad[channel].d -= 2;
				m_cycles += 8;
				break;
			case 0x06:
				WRMEML(m_dmad[channel].d, RDMEML(m_dmas[channel].d));
				m_dmad[channel].d -= 4;
				m_cycles += 12;
				break;
			case 0x08:
				WRMEM(m_dmad[channel].d, RDMEM(m_dmas[channel].d));
				m_dmas[channel].d += 1;
				m_cycles += 8;
				break;
			case 0x09:
				WRMEMW(m_dmad[channel].d, RDMEMW(m_dmas[channel].d));
				m_dmas[channel].d += 2;
				m_cycles += 8;
				break;
			case 0x0a:
				WRMEML(m_dmad[channel].d, RDMEML(m_dmas[channel].d));
				m_dmas[channel].d += 4;
				m_cycles += 12;
				break;
			case 0x0c:
				WRMEM(m_dmad[channel].d, RDMEMW(m_dmas[channel].d));
				m_dmas[channel].d -= 1;
				m_cycles += 8;
				break;
			case 0x0d:
				WRMEMW(m_dmad[channel].d, RDMEMW(m_dmas[channel].d));
				m_dmas[channel].d -= 2;
				m_cycles += 8;
				break;
			case 0x0e:
				WRMEML(m_dmad[channel].d, RDMEML(m_dmas[channel].d));
				m_dmas[channel].d -= 4;
				m_cycles += 12;
				break;
			case 0x10:
				WRMEM(m_dmad[channel].d, RDMEMW(m_dmas[channel].d));
				m_cycles += 8;
				break;
			case 0x11:
				WRMEMW(m_dmad[channel].d, RDMEMW(m_dmas[channel].d));
				m_cycles += 8;
				break;
			case 0x12:
				WRMEML(m_dmad[channel].d, RDMEML(m_dmas[channel].d));
				m_cycles += 12;
				break;
			case 0x14:
				m_dmas[channel].d += 1;
				m_cycles += 5;
				break;
			}

			m_dmac[channel].w.l -= 1;

			if (m_dmac[channel].w.l == 0)
			{
				m_dma_vector[channel] = 0;
				switch (channel)
				{
				case 0:
					m_int_reg[INTETC10] |= 0x08; m_check_irqs = 1; /* cvs-cf2-decomp */
					break;
				case 1:
					m_int_reg[INTETC10] |= 0x80; m_check_irqs = 1; /* cvs-cf2-decomp */
					break;
				case 2:
					m_int_reg[INTETC32] |= 0x08; m_check_irqs = 1; /* cvs-cf2-decomp */
					break;
				case 3:
					m_int_reg[INTETC32] |= 0x80; m_check_irqs = 1; /* cvs-cf2-decomp */
					break;
				}
			}

			/* Clear the interrupt flip-flop */
			m_int_reg[tmp95c061_irq_vector_map[irq].reg] &= ~tmp95c061_irq_vector_map[irq].iff;

			return 1;
		}
	}
	return 0;
}


void tmp95c061_device::tlcs900_check_hdma()
{
	/* HDMA can only be performed if interrupts are allowed */
	if ((m_sr.b.h & 0x70) != 0x70)
	{
		if (! tlcs900_process_hdma(0))
		{
			if (! tlcs900_process_hdma(1))
			{
				if (! tlcs900_process_hdma(2))
				{
					tlcs900_process_hdma(3);
				}
			}
		}
	}
}


/* Databook 3.4: a micro-DMA start consumes the interrupt request, so the CPU
   does not dispatch that vector and the HALT state is not released by it.
   Vectors below 0x28 are not micro-DMA capable, and 0x3c (INTRTC) is not. */
bool tmp95c061_device::hdma_owns_vector(uint8_t vector) const
{
	if (!(vector >= 0x28 && vector != 0x3c && vector < 0x74))
		return false;

	for (int ch = 0; ch < 4; ch++)
		if (((m_dma_vector[ch] & 0x1f) << 2) == vector)
			return true;

	return false;
}

void tmp95c061_device::tlcs900_check_irqs()
{
	/* Check for NMI */
	if (m_nmi_state == ASSERT_LINE)
	{
		tlcs900_intnest_accept();

		m_xssp.d -= 4;
		WRMEML(m_xssp.d, m_pc.d);
		m_xssp.d -= 2;
		WRMEMW(m_xssp.d, m_sr.w.l);
		m_pc.d = RDMEML(0xff'ff00 + 0x20);
		m_cycles += 18;
		m_prefetch_clear = true;

		m_halted = 0;

		m_nmi_state = CLEAR_LINE;

		return;
	}

	/* Check regular irqs */
	int irq_vectors[9] = { -1, -1, -1, -1, -1, -1, -1, -1, -1 };
	for (int i = 0; i < NUM_MASKABLE_IRQS; i++)
	{
		if (m_int_reg[tmp95c061_irq_vector_map[i].reg] & tmp95c061_irq_vector_map[i].iff)
		{
			if (hdma_owns_vector(tmp95c061_irq_vector_map[i].vector))
				continue;

			switch (tmp95c061_irq_vector_map[i].iff)
			{
			case 0x80:
				irq_vectors[(m_int_reg[tmp95c061_irq_vector_map[i].reg] >> 4) & 0x07] = i;
				break;
			case 0x08:
				irq_vectors[m_int_reg[tmp95c061_irq_vector_map[i].reg] & 0x07] = i;
				break;
			}
		}
	}

	/* Check highest allowed priority irq */
	int irq = -1;
	int level = 0;
	for (int i = std::max(1, ((m_sr.b.h & 0x70) >> 4)); i < 7; i++)
	{
		if (irq_vectors[i] >= 0)
		{
			irq = irq_vectors[i];
			level = i + 1;
		}
	}

	/* Take irq */
	if (irq >= 0)
	{
		uint8_t vector = tmp95c061_irq_vector_map[irq].vector;

		tlcs900_intnest_accept();

		m_xssp.d -= 4;
		WRMEML(m_xssp.d, m_pc.d);
		m_xssp.d -= 2;
		WRMEMW(m_xssp.d, m_sr.w.l);

		/* Mask off any lower priority interrupts  */
		m_sr.b.h = (m_sr.b.h & 0x8f) | (level << 4);

		m_pc.d = RDMEML(0xff'ff00 + vector);
		m_cycles += 18;
		m_prefetch_clear = true;

		m_halted = 0;

		/* Clear taken IRQ */
		m_int_reg[tmp95c061_irq_vector_map[irq].reg] &= ~tmp95c061_irq_vector_map[irq].iff;
	}
}


void tmp95c061_device::tlcs900_handle_ad()
{
	if (m_ad_cycles_left > 0)
	{
		m_ad_cycles_left -= m_cycles;
		if (m_ad_cycles_left <= 0)
		{
			/* Store A/D converted value */
			if (!BIT(m_ad_mode, 4))
			{
				/* conversion channel fixed */
				m_ad_result[m_ad_mode & 0x03] = (an_read_cb ? an_read_cb(m_ad_mode & 0x03) : 0x3ff) & 0x3ff;
			}
			else
			{
				/* conversion channel sweep */
				switch (m_ad_mode & 0x03)
				{
				case 0x03:  /* AN3 */
					m_ad_result[3] = (an_read_cb ? an_read_cb(3) : 0x3ff) & 0x3ff;
					[[fallthrough]];
				case 0x02:  /* AN2 */
					m_ad_result[2] = (an_read_cb ? an_read_cb(2) : 0x3ff) & 0x3ff;
					[[fallthrough]];
				case 0x01:  /* AN1 */
					m_ad_result[1] = (an_read_cb ? an_read_cb(1) : 0x3ff) & 0x3ff;
					[[fallthrough]];
				case 0x00:  /* AN0 */
					m_ad_result[0] = (an_read_cb ? an_read_cb(0) : 0x3ff) & 0x3ff;
					break;
				}
			}

			/* Clear BUSY flag, set END flag */
			m_ad_mode &= ~0x40;
			m_ad_mode |= 0x80;

			m_int_reg[INTE0AD] |= 0x80;
			m_check_irqs = 1;

			/* AD repeat mode */
			if (BIT(m_ad_mode, 5))
				m_ad_cycles_left = BIT(m_ad_mode, 3) ? 320 : 160;
		}
	}
}


enum ff_change
{
	FF_CLEAR,
	FF_SET,
	FF_INVERT
};


void tmp95c061_device::tlcs900_change_tff(int which, int change)
{
	switch (which)
	{
	case 1:
		switch (change)
		{
		case FF_CLEAR:
			m_to1 = 0;
			break;
		case FF_SET:
			m_to1 = 1;
			break;
		case FF_INVERT:
			m_to1 ^= 1;
			break;
		}
		break;

	case 3:
		switch (change)
		{
		case FF_CLEAR:
			m_to3 = 0;
			break;
		case FF_SET:
			m_to3 = 1;
			break;
		case FF_INVERT:
			m_to3 ^= 1;
			break;
		}
		break;
	}

	update_porta();
}


// 8-bit timer prescaler taps, as the original core has always had them, and
// as tmp95c063 still has them.  Taking the databook's phiT1 = fc/8 literally
// puts all four four bits lower, which runs every 8-bit timer sixteen times
// faster and garbles ngp/ngpc music -- do not change these without testing
// the machines that use this CPU.
static constexpr int PRESCALE_T1   = 7;
static constexpr int PRESCALE_T4   = 9;
static constexpr int PRESCALE_T16  = 11;
static constexpr int PRESCALE_T256 = 15;

void tmp95c061_device::tlcs900_handle_timers()
{
	uint32_t  old_pre = m_timer_pre;

	/* Is the pre-scaler active */
	if (BIT(m_trun, 7))
		m_timer_pre += m_cycles;

	/* Timer 0 */
	if (BIT(m_trun, 0))
	{
		switch (m_t8_mode[0] & 0x03)
		{
		case 0x00:  /* TIO */
			break;
		case 0x01:  /* T1 */
			m_timer_change[0] += (m_timer_pre >> PRESCALE_T1) - (old_pre >> PRESCALE_T1);
			break;
		case 0x02:  /* T4 */
			m_timer_change[0] += (m_timer_pre >> PRESCALE_T4) - (old_pre >> PRESCALE_T4);
			break;
		case 0x03:  /* T16 */
			m_timer_change[0] += (m_timer_pre >> PRESCALE_T16) - (old_pre >> PRESCALE_T16);
			break;
		}

		for (; m_timer_change[0] > 0; m_timer_change[0]--)
		{
			m_timer_8[0] += 1;
			if (m_timer_8[0] == m_t8_reg[0])
			{
				if (BIT(m_trun, 1) && (m_t8_mode[0] & 0x0c) == 0x00)
				{
					m_timer_change[1] += 1;
				}

				/* In 16bit timer mode the timer should not be reset */
				if ((m_t8_mode[0] & 0xc0) != 0x40)
				{
					m_timer_8[0] = 0;
					m_int_reg[INTET10] |= 0x08; m_check_irqs = 1; /* cvs-cf2-decomp */
				}
			}
		}
	}

	/* Timer 1 */
	if (BIT(m_trun, 1))
	{
		switch ((m_t8_mode[0] >> 2) & 0x03)
		{
		case 0x00:  /* TO0TRG */
			break;
		case 0x01:  /* T1 */
			m_timer_change[1] += (m_timer_pre >> PRESCALE_T1) - (old_pre >> PRESCALE_T1);
			break;
		case 0x02:  /* T16 */
			m_timer_change[1] += (m_timer_pre >> PRESCALE_T16) - (old_pre >> PRESCALE_T16);
			break;
		case 0x03:  /* T256 */
			m_timer_change[1] += (m_timer_pre >> PRESCALE_T256) - (old_pre >> PRESCALE_T256);
			break;
		}

		for (; m_timer_change[1] > 0; m_timer_change[1]--)
		{
			m_timer_8[1] += 1;
			if (m_timer_8[1] == m_t8_reg[1])
			{
				m_timer_8[1] = 0;
				m_int_reg[INTET10] |= 0x80; m_check_irqs = 1; /* cvs-cf2-decomp */

				if (BIT(m_t8_invert, 1))
				{
					tlcs900_change_tff(1, FF_INVERT);
				}

				/* In 16bit timer mode also reset timer 0 */
				if ((m_t8_mode[0] & 0xc0) == 0x40)
				{
					m_timer_8[0] = 0;
				}
			}
		}
	}

	/* Timer 2 */
	if (BIT(m_trun, 2))
	{
		switch (m_t8_mode[1] & 0x03)
		{
		case 0x00:  /* invalid */
		case 0x01:  /* T1 */
			m_timer_change[2] += (m_timer_pre >> PRESCALE_T1) - (old_pre >> PRESCALE_T1);
			break;
		case 0x02:  /* T4 */
			m_timer_change[2] += (m_timer_pre >> PRESCALE_T4) - (old_pre >> PRESCALE_T4);
			break;
		case 0x03:  /* T16 */
			m_timer_change[2] += (m_timer_pre >> PRESCALE_T16) - (old_pre >> PRESCALE_T16);
			break;
		}

		for (; m_timer_change[2] > 0; m_timer_change[2]--)
		{
			m_timer_8[2] += 1;
			if (m_timer_8[2] == m_t8_reg[2])
			{
				if (BIT(m_trun, 3) && (m_t8_mode[1] & 0x0c) == 0x00)
				{
					m_timer_change[3] += 1;
				}

				/* In 16bit timer mode the timer should not be reset */
				if ((m_t8_mode[1] & 0xc0) != 0x40)
				{
					m_timer_8[2] = 0;
					m_int_reg[INTET32] |= 0x08; m_check_irqs = 1; /* cvs-cf2-decomp */
				}
			}
		}
	}

	/* Timer 3 */
	if (BIT(m_trun, 3))
	{
		switch ((m_t8_mode[1] >> 2) & 0x03)
		{
		case 0x00:  /* TO2TRG */
			break;
		case 0x01:  /* T1 */
			m_timer_change[3] += (m_timer_pre >> PRESCALE_T1) - (old_pre >> PRESCALE_T1);
			break;
		case 0x02:  /* T16 */
			m_timer_change[3] += (m_timer_pre >> PRESCALE_T16) - (old_pre >> PRESCALE_T16);
			break;
		case 0x03:  /* T256 */
			m_timer_change[3] += (m_timer_pre >> PRESCALE_T256) - (old_pre >> PRESCALE_T256);
			break;
		}

		for (; m_timer_change[3] > 0; m_timer_change[3]--)
		{
			m_timer_8[3] += 1;
			if (m_timer_8[3] == m_t8_reg[3])
			{
				m_timer_8[3] = 0;
				m_int_reg[INTET32] |= 0x80; m_check_irqs = 1; /* cvs-cf2-decomp */

				if (BIT(m_t8_invert, 5))
				{
					tlcs900_change_tff(3, FF_INVERT);
				}

				/* In 16bit timer mode also reset timer 2 */
				if ((m_t8_mode[1] & 0xc0) == 0x40)
				{
					m_timer_8[2] = 0;
				}
			}
		}
	}

	m_timer_pre &= 0xff'ffff;
}


void tmp95c061_device::execute_set_input(int input, int level)
{
	switch (input)
	{
	case TLCS900_NMI:
		if (m_level[TLCS900_NMI] == CLEAR_LINE && level == ASSERT_LINE)
		{
			m_nmi_state = level;
		}
		m_level[TLCS900_NMI] = level;
		break;

	case TLCS900_INTWD:
		break;

	case TLCS900_INT0:
		/* Is INT0 functionality enabled? */
		if (BIT(m_iimc, 2))
		{
			if (BIT(m_iimc, 1))
			{
				/* Rising edge detect */
				if (m_level[TLCS900_INT0] == CLEAR_LINE && level == ASSERT_LINE)
				{
					/* Leave HALT state */
					if (! hdma_owns_vector(0x28))
						m_halted = 0;
					m_int_reg[INTE0AD] |= 0x08;
				}
			}
			else
			{
				/* Level detect */
				if (level == ASSERT_LINE)
					m_int_reg[INTE0AD] |= 0x08;
				else
					m_int_reg[INTE0AD] &= ~0x08;
			}
		}
		m_level[TLCS900_INT0] = level;
		break;

	case TLCS900_INT4:
		if (!BIT(m_port_control[PORT_B], 0))
		{
			if (m_level[TLCS900_INT4] == CLEAR_LINE && level == ASSERT_LINE)
			{
				m_int_reg[INTE45] |= 0x08;
			}
		}
		m_level[TLCS900_INT4] = level;
		break;

	case TLCS900_INT5:
		if (!BIT(m_port_control[PORT_B], 1))
		{
			if (m_level[TLCS900_INT5] == CLEAR_LINE && level == ASSERT_LINE)
			{
				m_int_reg[INTE45] |= 0x80;
			}
		}
		m_level[TLCS900_INT5] = level;
		break;

	// INT6 and INT7 are rising-edge inputs whose enable bits and vectors are
	// already in the table above; only the pin side was missing, so
	// set_input_line() on either was a no-op.  Ungated: which port B pin
	// carries them is not settled here, and no driver gated them before.
	case TLCS900_INT6:
		if (m_level[TLCS900_INT6] == CLEAR_LINE && level == ASSERT_LINE)
			m_int_reg[INTE67] |= 0x08;
		m_level[TLCS900_INT6] = level;
		break;

	case TLCS900_INT7:
		if (m_level[TLCS900_INT7] == CLEAR_LINE && level == ASSERT_LINE)
			m_int_reg[INTE67] |= 0x80;
		m_level[TLCS900_INT7] = level;
		break;

	case TLCS900_TIO:   /* External timer input for timer 0 */
		if (BIT(m_trun, 0) && (m_t8_mode[0] & 0x03) == 0x00)
		{
			if (m_level[TLCS900_TIO] == CLEAR_LINE && level == ASSERT_LINE)
			{
				m_timer_change[0] += 1;
			}
		}
		m_level[TLCS900_TIO] = level;
		break;
	}
	m_check_irqs = 1;
}

uint8_t tmp95c061_device::trun_r()
{
	return m_trun;
}

void tmp95c061_device::trun_w(uint8_t data)
{
	if (!BIT(data, 0))
	{
		m_timer_8[0] = 0;
		m_timer_change[0] = 0;
	}
	if (!BIT(data, 1))
	{
		m_timer_8[1] = 0;
		m_timer_change[1] = 0;
	}
	if (!BIT(data, 2))
	{
		m_timer_8[2] = 0;
		m_timer_change[2] = 0;
	}
	if (!BIT(data, 3))
	{
		m_timer_8[3] = 0;
		m_timer_change[3] = 0;
	}
	if (!BIT(data, 4))
		m_timer_8[4] = 0;
	if (!BIT(data, 5))
		m_timer_8[5] = 0;

	m_trun = data;
}

void tmp95c061_device::treg01_w(offs_t offset, uint8_t data)
{
	m_t8_reg[offset] = data;
}

void tmp95c061_device::t01mod_w(uint8_t data)
{
	m_t8_mode[0] = data;
}

uint8_t tmp95c061_device::tffcr_r()
{
	return m_t8_invert;
}

void tmp95c061_device::tffcr_w(uint8_t data)
{
	switch (data & 0x0c)
	{
	case 0x00:
		tlcs900_change_tff(1, FF_INVERT);
		break;
	case 0x04:
		tlcs900_change_tff(1, FF_SET);
		break;
	case 0x08:
		tlcs900_change_tff(1, FF_CLEAR);
		break;
	}
	switch (data & 0xc0)
	{
	case 0x00:
		tlcs900_change_tff(3, FF_INVERT);
		break;
	case 0x40:
		tlcs900_change_tff(3, FF_SET);
		break;
	case 0x80:
		tlcs900_change_tff(3, FF_CLEAR);
		break;
	}

	m_t8_invert = data | 0xcc;
}

void tmp95c061_device::treg23_w(offs_t offset, uint8_t data)
{
	m_t8_reg[offset + 2] = data;
}

void tmp95c061_device::t23mod_w(uint8_t data)
{
	m_t8_mode[1] = data;
}

uint8_t tmp95c061_device::trdc_r()
{
	return m_trdc;
}

void tmp95c061_device::trdc_w(uint8_t data)
{
	m_trdc = data;
}

void tmp95c061_device::treg45_w(offs_t offset, uint8_t data)
{
	if (BIT(offset, 0))
		m_t16_reg[offset >> 1] = (m_t16_reg[offset >> 1] & 0x00ff) | uint16_t(data) << 8;
	else
		m_t16_reg[offset >> 1] = (m_t16_reg[offset >> 1] & 0xff00) | data;
}

uint8_t tmp95c061_device::cap12_r(offs_t offset)
{
	if (BIT(offset, 0))
		return m_t16_cap[offset >> 1] >> 8;
	else
		return m_t16_cap[offset >> 1] & 0x00ff;
}

uint8_t tmp95c061_device::t4mod_r()
{
	return m_t16_mode[0];
}

void tmp95c061_device::t4mod_w(uint8_t data)
{
	m_t16_mode[0] = data | 0x20;
}

uint8_t tmp95c061_device::t4ffcr_r()
{
	return m_t16_invert[0];
}

void tmp95c061_device::t4ffcr_w(uint8_t data)
{
	m_t16_invert[0] = data | 0xc3;
}

uint8_t tmp95c061_device::t45cr_r()
{
	return m_t45cr;
}

void tmp95c061_device::t45cr_w(uint8_t data)
{
	m_t45cr = data;
}

void tmp95c061_device::treg67_w(offs_t offset, uint8_t data)
{
	if (BIT(offset, 0))
		m_t16_reg[(offset >> 1) + 2] = (m_t16_reg[(offset >> 1) + 2] & 0x00ff) | uint16_t(data) << 8;
	else
		m_t16_reg[(offset >> 1) + 2] = (m_t16_reg[(offset >> 1) + 2] & 0xff00) | data;
}

uint8_t tmp95c061_device::cap34_r(offs_t offset)
{
	if (BIT(offset, 0))
		return m_t16_cap[(offset >> 1) + 2] >> 8;
	else
		return m_t16_cap[(offset >> 1) + 2] & 0x00ff;
}

uint8_t tmp95c061_device::t5mod_r()
{
	return m_t16_mode[1];
}

void tmp95c061_device::t5mod_w(uint8_t data)
{
	m_t16_mode[1] = data | 0x20;
}

uint8_t tmp95c061_device::t5ffcr_r()
{
	return m_t16_invert[1];
}

void tmp95c061_device::t5ffcr_w(uint8_t data)
{
	m_t16_invert[1] = data | 0xc3;
}


uint8_t tmp95c061_device::pgreg_r(offs_t offset)
{
	return m_pgreg[offset];
}

void tmp95c061_device::pgreg_w(offs_t offset, uint8_t data)
{
	m_pgreg[offset] = data;
}

uint8_t tmp95c061_device::pg01cr_r()
{
	return m_pg01cr;
}

void tmp95c061_device::pg01cr_w(uint8_t data)
{
	m_pg01cr = data;
}


uint8_t tmp95c061_device::wdmod_r()
{
	return m_watchdog_mode;
}

void tmp95c061_device::wdmod_w(uint8_t data)
{
	m_watchdog_mode = data;
}

void tmp95c061_device::wdcr_w(uint8_t data)
{
}



uint8_t tmp95c061_device::ode_r()
{
	return m_od_enable;
}

void tmp95c061_device::ode_w(uint8_t data)
{
	m_od_enable = data;
}


uint8_t tmp95c061_device::adreg_r(offs_t offset)
{
	// ADMOD EOCF is cleared to 0 when reading any ADREG0..3
	m_ad_mode &= ~0x80;

	if (BIT(offset, 0))
		return m_ad_result[offset >> 1] >> 2;

	// Reading data from the upper 8 bits clears INTE0AD IADC
	m_int_reg[INTE0AD] &= ~0x80;
	return m_ad_result[offset >> 1] << 6 | 0x3f;
}

uint8_t tmp95c061_device::admod_r()
{
	return m_ad_mode;
}

void tmp95c061_device::admod_w(uint8_t data)
{
	// Preserve read-only bits
	data = (m_ad_mode & 0xc0) | (data & 0x3f);

	// Check for A/D request start */
	if (BIT(data, 2))
	{
		data &= ~0x04;
		data |= 0x40;
		m_ad_cycles_left = BIT(data, 3) ? 320 : 160;
	}

	m_ad_mode = data;
}


uint8_t tmp95c061_device::inte_r(offs_t offset)
{
	return m_int_reg[offset];
}

void tmp95c061_device::inte_w(offs_t offset, uint8_t data)
{
	if (BIT(data, 7))
		data = (data & 0x7f) | (m_int_reg[offset] & 0x80);
	if (BIT(data, 3))
		data = (data & 0xf7) | (m_int_reg[offset] & 0x08);

	m_int_reg[offset] = data;
	m_check_irqs = 1;
}

void tmp95c061_device::iimc_w(uint8_t data)
{
	m_iimc = data;
	m_check_irqs = 1;
}

void tmp95c061_device::dmav_w(offs_t offset, uint8_t data)
{
	m_dma_vector[offset] = data;
}


void tmp95c061_device::bcs_w(offs_t offset, uint8_t data)
{
	m_block_cs[offset] = data;
}

void tmp95c061_device::bexcs_w(uint8_t data)
{
	m_external_cs = data;
}

uint8_t tmp95c061_device::msar01_r(offs_t offset)
{
	if (BIT(offset, 0))
		return m_mem_start_mask[offset >> 1];
	else
		return m_mem_start_reg[offset >> 1];
}

void tmp95c061_device::msar01_w(offs_t offset, uint8_t data)
{
	if (BIT(offset, 0))
		m_mem_start_mask[offset >> 1] = data;
	else
		m_mem_start_reg[offset >> 1] = data;
}

uint8_t tmp95c061_device::msar23_r(offs_t offset)
{
	if (BIT(offset, 0))
		return m_mem_start_mask[(offset >> 1) + 2];
	else
		return m_mem_start_reg[(offset >> 1) + 2];
}

void tmp95c061_device::msar23_w(offs_t offset, uint8_t data)
{
	if (BIT(offset, 0))
		m_mem_start_mask[(offset >> 1) + 2] = data;
	else
		m_mem_start_reg[(offset >> 1) + 2] = data;
}


uint8_t tmp95c061_device::drefcr_r()
{
	return m_dram_refresh;
}

void tmp95c061_device::drefcr_w(uint8_t data)
{
	m_dram_refresh = data;
}

uint8_t tmp95c061_device::dmemcr_r()
{
	return m_dram_access;
}

void tmp95c061_device::dmemcr_w(uint8_t data)
{
	m_dram_access = data;
}



/* cvs-cf2-decomp: for the static recompiler's --readable fast blocks.
   True if running the next `cycles` states as several steps that touch no
   memory would change nothing but the timer counters and the prescaler: no
   timer reaches its match value, no A/D conversion ends and no micro-DMA
   channel has a transfer pending.  Then one tlcs900_handle_timers() call over
   the sum gives the same state as one call per step.  Conservative: 16-bit
   cascade mode answers false. */
bool tmp95c061_device::recomp_quiet(int cycles) const
{
	if (m_ad_cycles_left > 0)
		return false;

	if ((m_sr.b.h & 0x70) != 0x70)
	{
		for (int ch = 0; ch < 4; ch++)
		{
			const uint8_t vector = (m_dma_vector[ch] & 0x1f) << 2;
			if (vector >= 0x28 && vector != 0x3c && vector < 0x74)
			{
				for (int irq = 0; irq < NUM_MASKABLE_IRQS; irq++)
				{
					if (tmp95c061_irq_vector_map[irq].vector == vector &&
						(m_int_reg[tmp95c061_irq_vector_map[irq].reg] & tmp95c061_irq_vector_map[irq].iff))
						return false;
				}
			}
		}
	}

	const uint32_t pre0 = m_timer_pre;
	const uint32_t pre1 = BIT(m_trun, 7) ? pre0 + uint32_t(cycles) : pre0;
	auto ticks = [&](int shift) -> int { return int((pre1 >> shift) - (pre0 >> shift)); };
	auto quiet = [&](int t, int incs) {
		if (m_timer_change[t] > 0)
			incs += m_timer_change[t];
		const int distance = uint8_t(m_t8_reg[t] - m_timer_8[t]) ? uint8_t(m_t8_reg[t] - m_timer_8[t]) : 256;
		return incs < distance;
	};
	for (int pair = 0; pair < 2; pair++)
		if ((m_t8_mode[pair] & 0xc0) == 0x40)
			return false;

	if (BIT(m_trun, 0))
	{
		static const int tap0[4] = { -1, PRESCALE_T1, PRESCALE_T4, PRESCALE_T16 };
		const int s = tap0[m_t8_mode[0] & 0x03];
		/* TIO: counts TI0 pulses, which only the machine raises between slices */
		if (!quiet(0, s < 0 ? 0 : ticks(s)))
			return false;
	}
	if (BIT(m_trun, 1))
	{
		static const int tap1[4] = { -1, PRESCALE_T1, PRESCALE_T16, PRESCALE_T256 };
		const int s = tap1[(m_t8_mode[0] >> 2) & 0x03];
		/* TO0TRG counts timer 0 matches, and timer 0 is quiet if running */
		if (!quiet(1, s < 0 ? 0 : ticks(s)))
			return false;
	}
	if (BIT(m_trun, 2))
	{
		static const int tap2[4] = { PRESCALE_T1, PRESCALE_T1, PRESCALE_T4, PRESCALE_T16 };
		if (!quiet(2, ticks(tap2[m_t8_mode[1] & 0x03])))
			return false;
	}
	if (BIT(m_trun, 3))
	{
		static const int tap3[4] = { -1, PRESCALE_T1, PRESCALE_T16, PRESCALE_T256 };
		const int s = tap3[(m_t8_mode[1] >> 2) & 0x03];
		if (!quiet(3, s < 0 ? 0 : ticks(s)))
			return false;
	}
	return true;
}
