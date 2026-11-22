// license:BSD-3-Clause
// copyright-holders:Wilbert Pol
//
// Adapted for cvs-cf2-decomp from MAME src/devices/cpu/tlcs900/tmp95c061.h
// (commit 6f9a2f023e1a). Changes: MAME devcb callbacks become std::function;
// the internal register address map becomes internal_read()/internal_write();
// the serial channels are reduced to plain registers (no link cable);
// external bus access goes through ext_read/ext_write. Static recompiler support:
// tlcs900_access<N> is a friend, and recomp_quiet() is added.
#ifndef MAME_CPU_TLCS900_TMP95C061_H
#define MAME_CPU_TLCS900_TMP95C061_H

#pragma once

#include "tlcs900.h"

#include <functional>


class tmp95c061_device : public tlcs900h_device
{
	template <int N> friend struct tlcs900_access;  // cvs-cf2-decomp: static recompiler

public:
	static constexpr uint8_t PORT_1 = 0; // 8 bit I/O. Shared with D8-D15
	static constexpr uint8_t PORT_2 = 1; // 8 bit output only. Shared with A16-A23
	static constexpr uint8_t PORT_5 = 2; // 4 bit I/O. Shared with HWR, BUSRQ, BUSAK, RW
	static constexpr uint8_t PORT_6 = 3; // 6 bit I/O. Shared with CS0, CS1, CS3/LCAS, RAS, REFOUT
	static constexpr uint8_t PORT_7 = 4; // 8 bit I/O. Shared with PG0-OUT, PG1-OUT
	static constexpr uint8_t PORT_8 = 5; // 6 bit I/O. Shared with TXD0, TXD1, RXD0, RXD1, CTS0, SCLK0, SCLK1
	static constexpr uint8_t PORT_9 = 6; // 4 bit input only. Shared with AN0-AN3
	static constexpr uint8_t PORT_A = 7; // 4 bit I/O. Shared with WAIT, TI0, TO1, TO2
	static constexpr uint8_t PORT_B = 8; // 8 bit I/O. Shared with TI4/INT4, TI5/INT5, TI6/INT6, TI7/INT7, TO4, TO5, TO6
	static constexpr uint8_t NUM_PORTS = 9;

	tmp95c061_device();

	// machine hooks
	std::function<uint8_t(uint32_t)> ext_read;
	std::function<void(uint32_t, uint8_t)> ext_write;
	std::function<uint8_t(int)> port_read_cb;         // port index -> value
	std::function<void(int, uint8_t)> port_write_cb;  // port index, value
	std::function<uint16_t(int)> an_read_cb;          // A/D channel -> 10-bit value

	void device_start();
	virtual void device_reset() override;
	virtual void execute_set_input(int inputnum, int state) override;

	virtual uint8_t read_byte(uint32_t addr) override
	{
		return addr < 0x80 ? internal_read(addr) : ext_read(addr);
	}
	virtual void write_byte(uint32_t addr, uint8_t data) override
	{
		if (addr < 0x80)
			internal_write(addr, data);
		else
			ext_write(addr, data);
	}

	uint8_t internal_read(uint32_t offset);
	void internal_write(uint32_t offset, uint8_t data);

	// Raw access to the interrupt control registers 0x70-0x7A (priorities and flags),
	// for the HLE BIOS, which needs to change a priority nibble without a bus write.
	uint8_t int_reg(int index) const { return m_int_reg[index]; }
	void set_int_reg(int index, uint8_t value) { m_int_reg[index] = value; m_check_irqs = 1; }
	uint8_t dma_vector(int ch) const { return m_dma_vector[ch]; }
	uint32_t timer_pre() const { return m_timer_pre; }
	// cvs-cf2-decomp: no timer match, A/D end or micro-DMA within `cycles` states
	// of register-only code (used by the recompiler's --readable fast blocks).
	bool recomp_quiet(int cycles) const;

protected:
	virtual void tlcs900_check_hdma() override;
	virtual void tlcs900_check_irqs() override;
	virtual void tlcs900_handle_ad() override;
	virtual void tlcs900_handle_timers() override;

	void tlcs900_change_tff(int which, int change);
	int tlcs900_process_hdma(int channel);
	// A micro-DMA channel that owns a vector consumes the request itself, so
	// the CPU must neither dispatch it nor leave HALT for it.
	bool hdma_owns_vector(uint8_t vector) const;
	void update_porta();

private:
	template <uint8_t> uint8_t port_r();
	template <uint8_t> void port_w(uint8_t data);
	template <uint8_t> void port_cr_w(uint8_t data);
	template <uint8_t> void port_fc_w(uint8_t data);
	uint8_t trun_r();
	void trun_w(uint8_t data);
	void treg01_w(offs_t offset, uint8_t data);
	void t01mod_w(uint8_t data);
	uint8_t tffcr_r();
	void tffcr_w(uint8_t data);
	void treg23_w(offs_t offset, uint8_t data);
	void t23mod_w(uint8_t data);
	uint8_t trdc_r();
	void trdc_w(uint8_t data);
	void treg45_w(offs_t offset, uint8_t data);
	uint8_t cap12_r(offs_t offset);
	uint8_t t4mod_r();
	void t4mod_w(uint8_t data);
	uint8_t t4ffcr_r();
	void t4ffcr_w(uint8_t data);
	uint8_t t45cr_r();
	void t45cr_w(uint8_t data);
	void treg67_w(offs_t offset, uint8_t data);
	uint8_t cap34_r(offs_t offset);
	uint8_t t5mod_r();
	void t5mod_w(uint8_t data);
	uint8_t t5ffcr_r();
	void t5ffcr_w(uint8_t data);
	uint8_t pgreg_r(offs_t offset);
	void pgreg_w(offs_t offset, uint8_t data);
	uint8_t pg01cr_r();
	void pg01cr_w(uint8_t data);
	uint8_t wdmod_r();
	void wdmod_w(uint8_t data);
	void wdcr_w(uint8_t data);
	uint8_t ode_r();
	void ode_w(uint8_t data);
	uint8_t adreg_r(offs_t offset);
	uint8_t admod_r();
	void admod_w(uint8_t data);
	uint8_t inte_r(offs_t offset);
	void inte_w(offs_t offset, uint8_t data);
	void iimc_w(uint8_t data);
	void dmav_w(offs_t offset, uint8_t data);
	void bcs_w(offs_t offset, uint8_t data);
	void bexcs_w(uint8_t data);
	uint8_t msar01_r(offs_t offset);
	void msar01_w(offs_t offset, uint8_t data);
	uint8_t msar23_r(offs_t offset);
	void msar23_w(offs_t offset, uint8_t data);
	uint8_t drefcr_r();
	void drefcr_w(uint8_t data);
	uint8_t dmemcr_r();
	void dmemcr_w(uint8_t data);

	// I/O Ports
	uint8_t   m_port_latch[NUM_PORTS];
	uint8_t   m_port_control[NUM_PORTS];
	uint8_t   m_port_function[NUM_PORTS];

	// Timer Control
	uint8_t   m_trun;
	uint8_t   m_t8_reg[4];
	uint8_t   m_t8_mode[2];
	uint8_t   m_t8_invert;
	uint8_t   m_trdc;
	uint8_t   m_to1;
	uint8_t   m_to3;
	uint16_t  m_t16_reg[4];
	uint16_t  m_t16_cap[4];
	uint8_t   m_t16_mode[2];
	uint8_t   m_t16_invert[2];
	uint8_t   m_t45cr;

	// Pattern Generator
	uint8_t   m_pgreg[2];
	uint8_t   m_pg01cr;

	// Watchdog Timer
	uint8_t   m_watchdog_mode;

	// Serial Channel registers (cvs-cf2-decomp: storage only, nothing is shifted)
	uint8_t   m_sc_buf[2];
	uint8_t   m_sc_cr[2];
	uint8_t   m_sc_mod[2];
	uint8_t   m_br_cr[2];
	uint8_t   m_od_enable;

	// A/D Converter Control
	uint16_t  m_ad_result[4];
	uint8_t   m_ad_mode;

	// Interrupt Control
	uint8_t   m_int_reg[0xb];
	uint8_t   m_iimc;
	uint8_t   m_dma_vector[4];

	// Chip Select/Wait Control
	uint8_t   m_block_cs[4];
	uint8_t   m_external_cs;
	uint8_t   m_mem_start_reg[4];
	uint8_t   m_mem_start_mask[4];

	// DRAM Control
	uint8_t   m_dram_refresh;
	uint8_t   m_dram_access;
};

#endif // MAME_CPU_TLCS900_TMP95C061_H
