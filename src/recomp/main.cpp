// SPDX-License-Identifier: MIT
// cf2-recomp: static recompiler for the TLCS-900/H code of Card Fighters 2.
//
//   cf2-recomp --rom PATH --functions FILE [--functions FILE ...] [--entries FILE ...] --out DIR
//              [--hooks FILE ...] [--units N] [--self-check] [--readable --cpu-src PATH] [--quiet]
//
// --hooks: addresses inside routines (task steps) where the Phase 5 override
// check is emitted as at a routine entry (src/game/hooks.txt).
//
// Decodes the ROM with the interpreter's own opcode tables (through a sandbox CPU
// instance) and writes one C++ function per routine into DIR:
//   cf2_gen.h            declarations (tlcs900_access<1>)
//   cf2_gen_NN.cpp       N units of routines
//   cf2_gen_table.cpp    address -> routine dispatch table (cf2_gen_table)
//   cf2_gen_summary.txt  counts
// Files are only rewritten when their content changes. Nothing is written
// anywhere else; the output is derived from the ROM and must not be committed.
//
// Each instruction becomes: begin() (the interpreter step's interrupt check),
// the same operand setup execute_op() performs, a call of the same handler, the
// table's cycle count, end() (A/D, timers, micro-DMA, budget), then a branch on
// the PC the handler left. See docs/notes-recomp.md.
#include "decode.h"
#include "dasm900.h"
#include "tmp95c061.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

std::string hex(uint32_t v, int w = 6)
{
	char b[16];
	std::snprintf(b, sizeof(b), "%0*X", w, v);
	return b;
}
std::string lit(uint32_t v)
{
	char b[16];
	std::snprintf(b, sizeof(b), "0x%Xu", v);
	return b;
}
std::string lit16(uint32_t v)
{
	char b[16];
	std::snprintf(b, sizeof(b), "0x%X", v);
	return b;
}

uint32_t crc32(const uint8_t *p, size_t n)
{
	uint32_t crc = 0xffffffffu;
	for (size_t i = 0; i < n; ++i) {
		crc ^= p[i];
		for (int k = 0; k < 8; ++k)
			crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
	}
	return crc ^ 0xffffffffu;
}

bool write_if_changed(const fs::path &p, const std::string &text)
{
	{
		std::ifstream in(p, std::ios::binary);
		if (in) {
			std::string old((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
			if (old == text)
				return true;
		}
	}
	std::ofstream out(p, std::ios::binary);
	if (!out)
		return false;
	out << text;
	return bool(out);
}

void silent_log(void *, const char *) {}

} // namespace

template <>
struct tlcs900_access<3> {
	using Cpu = tmp95c061_device;
	using D = tlcs900_device;
	using ophandler = tlcs900_device::ophandler;
	using inst = tlcs900_device::tlcs900inst;
	using A2 = tlcs900_access<2>;

	static constexpr uint32_t kRomBase = 0x200000;

	enum EaKind { EA_NONE, EA_CUR, EA_CUR_D8, EA_CONST, EA_GPR, EA_GPR_D16, EA_GPR_R8, EA_GPR_R16, EA_PREDEC, EA_POSTINC };

	struct Opt {
		bool set = false;
		uint32_t v = 0;
	};

	struct Insn {
		uint32_t addr = 0, end = 0;
		bool ok = false;
		uint8_t first = 0, op = 0;
		EaKind ea = EA_NONE;
		uint8_t ea_r = 0, ea_s = 0;
		int32_t disp = 0;
		uint32_t ea_const = 0, step = 0;
		std::vector<const char *> cyc;  // cycle functions the prefix adds
		bool copy_ea1 = false;
		Opt reg1, reg2, ea1, ea2, imm1, imm2;
		uint32_t pc_handler = 0;
		ophandler h = nullptr;
		const char *hname = nullptr;
		int cycles = 0;
		HClass hc = HClass::Other;
		int cc = 8;
		bool has_target = false;
		uint32_t target = 0;
		std::string text;
	};

	std::vector<uint8_t> rom;
	std::vector<uint8_t> mem;  // sandbox address space (16 MiB)
	std::unique_ptr<Cpu> S;
	tlcs900_disassembler dis;
	std::map<uint32_t, Insn> cache;
	std::string error;

	bool in_rom(uint32_t a) const { return a >= kRomBase && a - kRomBase < rom.size(); }

	void init()
	{
		tlcs900_compat::set_log_sink(silent_log, nullptr);
		mem.assign(0x1000000, 0);
		std::copy(rom.begin(), rom.end(), mem.begin() + kRomBase);
		S = std::make_unique<Cpu>();
		S->ext_read = [this](uint32_t a) { return mem[a & 0xffffff]; };
		S->ext_write = [this](uint32_t a, uint8_t d) {
			// keep the ROM image intact for decoding
			if (!in_rom(a & 0xffffff))
				mem[a & 0xffffff] = d;
		};
		S->port_read_cb = [](int) -> uint8_t { return 0; };
		S->port_write_cb = [](int, uint8_t) {};
		S->an_read_cb = [](int) -> uint16_t { return 0x3ff; };
		S->device_start();
		S->device_reset();
	}

	struct Snap {
		uint32_t reg1, reg2, ea1, ea2, imm1, imm2, pc;
	};
	Snap prep(const inst &ins, uint8_t op, uint32_t pos, const Opt &r1, const Opt &r2, uint32_t seed)
	{
		Cpu &c = *S;
		c.m_pc.d = pos;
		c.m_prefetch_clear = true;
		c.m_op = op;
		c.m_reg1 = r1.set ? uint16_t(r1.v) : uint16_t(0x8000 + seed);
		c.m_reg2 = r2.set ? uint16_t(r2.v) : uint16_t(0x9000 + seed);
		c.m_ea1.d = 0xe1000000u + seed;
		c.m_ea2.d = 0xe2000000u + seed;
		c.m_imm1.d = 0xe3000000u + seed;
		c.m_imm2.d = 0xe4000000u + seed;
		c.prepare_operands(ins);
		return { c.m_reg1, c.m_reg2, c.m_ea1.d, c.m_ea2.d, c.m_imm1.d, c.m_imm2.d, c.m_pc.d };
	}

	std::string disasm(uint32_t a)
	{
		util::disasm_interface::data_buffer buf([this](offs_t x) { return mem[x & 0xffffff]; });
		std::ostringstream os;
		dis.disassemble(os, a, buf, buf);
		return os.str();
	}
	uint32_t dasm_len(uint32_t a)
	{
		util::disasm_interface::data_buffer buf([this](offs_t x) { return mem[x & 0xffffff]; });
		std::ostringstream os;
		return dis.disassemble(os, a, buf, buf) & util::disasm_interface::LENGTHMASK;
	}

	const Insn &decode(uint32_t a)
	{
		auto it = cache.find(a);
		if (it != cache.end())
			return it->second;
		Insn &d = cache[a];
		d.addr = a;
		if (!in_rom(a))
			return d;
		Cpu &c = *S;
		uint32_t pos = a;
		auto B = [&]() { return mem[pos++ & 0xffffff]; };
		const uint8_t p = B();
		d.first = p;
		const inst &pi = (*c.m_mnemonic)[p];
		const ophandler ph = pi.opfunc;
		const A2::table t = A2::prefix_table(c, ph);
		const inst *ins = &pi;
		uint8_t op = p;
		Opt r1, r2;
		if (t) {
			if (ph == &D::op_80 || ph == &D::op_88 || ph == &D::op_90) {
				r1 = { true, c.get_reg32_current_sel(uint8_t(p - 1)) };
				r2 = { true, c.get_reg32_current_sel(p) };
			}
			if (ph == &D::op_80 || ph == &D::op_90 || ph == &D::op_A0 || ph == &D::op_B0) {
				d.ea = EA_CUR;
				d.ea_r = p;
			} else if (ph == &D::op_88 || ph == &D::op_98 || ph == &D::op_A8 || ph == &D::op_B8) {
				d.ea = EA_CUR_D8;
				d.ea_r = p;
				d.disp = int8_t(B());
				d.cyc.push_back("tlcs900_mem_index_cycles");
			} else if (ph == &D::op_C0 || ph == &D::op_D0 || ph == &D::op_E0 || ph == &D::op_F0) {
				switch (p & 7) {
				case 0:
					d.ea = EA_CONST;
					d.ea_const = B();
					d.cyc.push_back("tlcs900_mem_absolute_8_cycles");
					break;
				case 1: {
					uint32_t v = B();
					v |= uint32_t(B()) << 8;
					d.ea = EA_CONST;
					d.ea_const = v;
					d.cyc.push_back("tlcs900_mem_absolute_16_cycles");
					break;
				}
				case 2: {
					uint32_t v = B();
					v |= uint32_t(B()) << 8;
					v |= uint32_t(B()) << 16;
					d.ea = EA_CONST;
					d.ea_const = v;
					d.cyc.push_back("tlcs900_mem_absolute_24_cycles");
					break;
				}
				case 3: {
					const uint8_t m = B();
					switch (m & 3) {
					case 0:
						d.ea = EA_GPR;
						d.ea_r = m;
						d.cyc.push_back("tlcs900_mem_gpr_indirect_cycles");
						break;
					case 1: {
						uint32_t v = B();
						v |= uint32_t(B()) << 8;
						d.ea = EA_GPR_D16;
						d.ea_r = m;
						d.disp = int16_t(v);
						d.cyc.push_back("tlcs900_mem_gpr_index_cycles");
						break;
					}
					case 2:
						break;  // unknown/illegal: ea2 left as it was
					case 3:
						if (m == 0x03 || m == 0x07) {
							d.ea = m == 0x03 ? EA_GPR_R8 : EA_GPR_R16;
							d.ea_r = B();
							d.ea_s = B();
							d.cyc.push_back("tlcs900_mem_gpr_reg_index_cycles");
						} else if (m == 0x13) {
							uint32_t v = B();
							v |= uint32_t(B()) << 8;
							d.ea = EA_CONST;
							d.ea_const = uint32_t(pos + uint32_t(int32_t(int16_t(v))));
							// op_D0 alone uses the register-index cycle count for (pc+d16)
							d.cyc.push_back(ph == &D::op_D0 ? "tlcs900_mem_gpr_reg_index_cycles"
							                                : "tlcs900_mem_gpr_index_cycles");
						}
						break;
					}
					break;
				}
				case 4:
				case 5: {
					const uint8_t m = B();
					d.ea = (p & 7) == 4 ? EA_PREDEC : EA_POSTINC;
					d.ea_r = m;
					d.step = 1u << (m & 0x03);
					d.cyc.push_back("tlcs900_mem_indirect_prepost_cycles");
					break;
				}
				default:
					break;
				}
			} else if (ph == &D::oC8) {
				r2 = { true, BIT(p, 3) ? c.get_reg8_current_sel(p) : B() };
			} else if (ph == &D::oD8) {
				r2 = { true, BIT(p, 3) ? c.get_reg16_current_sel(p) : B() };
			} else if (ph == &D::op_E8) {
				r2 = { true, BIT(p, 3) ? c.get_reg32_current_sel(p) : B() };
			}
			op = B();
			ins = &(*t)[op];
		}
		d.op = op;

		// prepare_operands() run twice in the sandbox with different sentinels:
		// a field equal in both runs was set from the instruction bytes.
		const Snap sa = prep(*ins, op, pos, r1, r2, 0x11);
		const Snap sb = prep(*ins, op, pos, r1, r2, 0x22);
		if (sa.pc != sb.pc) {
			error = "prepare_operands consumed a different byte count at " + hex(a);
			return d;
		}
		auto field = [&](Opt &o, uint32_t va, uint32_t vb, const char *name, uint32_t sent_a, uint32_t sent_b) {
			if (va == vb)
				o = { true, va };
			else if (va != sent_a || vb != sent_b)
				error = std::string("unexpected ") + name + " result from prepare_operands at " + hex(a);
		};
		field(d.reg1, sa.reg1, sb.reg1, "reg1", r1.set ? r1.v : 0x8011, r1.set ? r1.v : 0x8022);
		field(d.reg2, sa.reg2, sb.reg2, "reg2", r2.set ? r2.v : 0x9011, r2.set ? r2.v : 0x9022);
		if (sa.ea1 == 0xe2000011u && sb.ea1 == 0xe2000022u)
			d.copy_ea1 = true;  // p_M: ea1 = ea2 (computed at run time by the prefix)
		else
			field(d.ea1, sa.ea1, sb.ea1, "ea1", 0xe1000011u, 0xe1000022u);
		field(d.ea2, sa.ea2, sb.ea2, "ea2", 0xe2000011u, 0xe2000022u);
		field(d.imm1, sa.imm1, sb.imm1, "imm1", 0xe3000011u, 0xe3000022u);
		field(d.imm2, sa.imm2, sb.imm2, "imm2", 0xe4000011u, 0xe4000022u);
		if (!error.empty())
			return d;

		d.pc_handler = sa.pc;
		d.h = ins->opfunc;
		d.hname = A2::handler_name(d.h);
		d.cycles = ins->cycles;
		d.hc = A2::handler_class(d.h);
		d.end = d.pc_handler;
		if (d.hc == HClass::LDX)
			d.end = d.pc_handler + 5;  // op_LDX reads five more bytes itself
		if (!d.hname || d.hc == HClass::Prefix) {
			error = "no handler name at " + hex(a);
			return d;
		}
		for (uint32_t x = a; x < d.end; ++x)
			if (!in_rom(x))
				return d;  // runs off the ROM: leave to the interpreter

		switch (d.hc) {
		case HClass::JR:
		case HClass::DJNZ:
			d.has_target = d.ea2.set;
			d.target = d.ea2.v;
			if (d.hc == HClass::JR)
				d.cc = op & 0x0f;
			else
				d.cc = -1;  // register-dependent
			break;
		case HClass::JPI:
		case HClass::CALLI:
			d.has_target = d.imm1.set;
			d.target = d.imm1.v & 0xffffff;
			break;
		case HClass::CALR:
			d.has_target = d.ea1.set;
			d.target = d.ea1.v;
			break;
		case HClass::JPM:
		case HClass::CALLM:
			d.cc = op & 0x0f;
			if (d.ea == EA_CONST && !d.ea2.set) {
				d.has_target = true;
				d.target = d.ea_const;
			}
			break;
		case HClass::RETCC:
			d.cc = op & 0x0f;
			break;
		default:
			break;
		}
		d.text = disasm(a);
		d.ok = true;
		return d;
	}

	// --self-check: run each decoded instruction through the real execute_op()
	// in the sandbox and compare what the generated setup would have produced.
	int self_check(const std::vector<uint32_t> &addrs, bool verbose)
	{
		Cpu &c = *S;
		std::mt19937 rng(12345);
		int bad = 0;
		uint64_t checked = 0, len_mismatch_dasm = 0;
		for (uint32_t a : addrs) {
			const Insn &d = decode(a);
			if (!d.ok)
				continue;
			for (int round = 0; round < 3; ++round) {
				for (int b = 0; b < 4; ++b) {
					c.m_xwa[b].d = rng();
					c.m_xbc[b].d = rng();
					c.m_xde[b].d = rng();
					c.m_xhl[b].d = rng();
				}
				c.m_xix.d = rng();
				c.m_xiy.d = rng();
				c.m_xiz.d = rng();
				c.m_xssp.d = 0x5000 + (rng() & 0xffc);
				c.m_sr.w.l = uint16_t((rng() & 0x03ff) | 0xf800);
				c.m_regbank = (c.m_sr.b.h) & 3;
				c.m_halted = 0;
				// expected effective address (and register side effects) from the IR
				struct Regs {
					PAIR w[4], bc[4], de[4], hl[4], ix, iy, iz, sp;
				} saved;
				std::copy(c.m_xwa, c.m_xwa + 4, saved.w);
				std::copy(c.m_xbc, c.m_xbc + 4, saved.bc);
				std::copy(c.m_xde, c.m_xde + 4, saved.de);
				std::copy(c.m_xhl, c.m_xhl + 4, saved.hl);
				saved.ix = c.m_xix;
				saved.iy = c.m_xiy;
				saved.iz = c.m_xiz;
				saved.sp = c.m_xssp;
				c.m_ea2.d = 0xdeadbeef;
				eval_ea(d);
				const uint32_t prefix_ea2 = c.m_ea2.d;
				const uint32_t want_ea2 = d.ea2.set ? d.ea2.v : prefix_ea2;
				std::copy(saved.w, saved.w + 4, c.m_xwa);
				std::copy(saved.bc, saved.bc + 4, c.m_xbc);
				std::copy(saved.de, saved.de + 4, c.m_xde);
				std::copy(saved.hl, saved.hl + 4, c.m_xhl);
				c.m_xix = saved.ix;
				c.m_xiy = saved.iy;
				c.m_xiz = saved.iz;
				c.m_xssp = saved.sp;
				c.m_ea2.d = 0xdeadbeef;
				c.m_ea1.d = 0xfeedface;
				c.m_pc.d = a;
				c.m_prefetch_clear = true;
				c.m_cycles = 0;
				c.execute_op(*c.m_mnemonic);
				++checked;
				std::string why;
				if (c.m_op != d.op)
					why += " op";
				if (c.m_ea2.d != want_ea2)
					why += " ea2";
				if (d.copy_ea1 && c.m_ea1.d != prefix_ea2)
					why += " ea1(copy)";
				if (d.ea1.set && c.m_ea1.d != d.ea1.v)
					why += " ea1";
				if (d.reg1.set && c.m_reg1 != d.reg1.v)
					why += " reg1";
				if (d.reg2.set && c.m_reg2 != d.reg2.v)
					why += " reg2";
				if (d.imm1.set && c.m_imm1.d != d.imm1.v)
					why += " imm1";
				if (d.imm2.set && c.m_imm2.d != d.imm2.v)
					why += " imm2";
				const bool straight = d.hc == HClass::Other || d.hc == HClass::DB || d.hc == HClass::LDX;
				if (straight && c.m_pc.d != d.end)
					why += " length";
				if (!why.empty()) {
					if (bad < 40 || verbose)
						std::fprintf(stderr, "self-check: %06X %s:%s\n", a, d.text.c_str(), why.c_str());
					++bad;
					break;
				}
			}
			if (round_len_check(d))
				++len_mismatch_dasm;
		}
		std::fprintf(stderr, "self-check: %llu instruction runs, %d mismatches; %llu length differences vs dasm900\n",
		             (unsigned long long)checked, bad, (unsigned long long)len_mismatch_dasm);
		return bad;
	}

	bool round_len_check(const Insn &d)
	{
		const uint32_t l = dasm_len(d.addr);
		if (l != d.end - d.addr) {
			static int shown = 0;
			if (shown++ < 10)
				std::fprintf(stderr, "self-check: length %u vs dasm900 %u at %06X %s\n", d.end - d.addr, l, d.addr,
				             d.text.c_str());
			return true;
		}
		return false;
	}

	// ---- --readable: handler bodies inlined as plain C++ ----------------------
	//
	// The body of each handler is read from the interpreter's own source
	// (900tbl.hxx). A body is inlined only when every operand it uses is known
	// at generation time (registers by selector, immediates, constant effective
	// addresses) or is the prefix's effective address, and it uses no
	// interpreter state outside registers, flags and memory (no PC, cycles,
	// interrupt or prefetch state). Everything else keeps the handler call.

	struct Lifted {
		std::string code;     // statements (effective address + body)
		bool regonly = false;   // no memory access (fast-block candidate)
		bool blocksafe = false; // also leaves IFF/SR-high alone
		int cycles = 0;         // total cycle count (constant)
	};
	std::map<std::string, std::string> bodies;

	bool load_bodies(const std::string &path)
	{
		std::ifstream f(path);
		if (!f)
			return false;
		std::string line, name, body;
		bool in = false;
		while (std::getline(f, line)) {
			if (!in) {
				const std::string pre = "void tlcs900_device::";
				if (line.rfind(pre, 0) == 0 && line.size() > pre.size() + 2 && line.substr(line.size() - 2) == "()") {
					name = line.substr(pre.size(), line.size() - pre.size() - 2);
					body.clear();
					in = true;
				}
				continue;
			}
			if (line == "{")
				continue;
			if (line == "}") {
				bodies[name] = strip_comments(body);
				in = false;
				continue;
			}
			body += line + "\n";
		}
		return !bodies.empty();
	}

	static std::string strip_comments(const std::string &s)
	{
		std::string o;
		for (size_t i = 0; i < s.size(); ++i) {
			if (s.compare(i, 2, "/*") == 0) {
				const size_t e = s.find("*/", i + 2);
				i = e == std::string::npos ? s.size() : e + 1;
				continue;
			}
			if (s.compare(i, 2, "//") == 0) {
				const size_t e = s.find('\n', i);
				i = e == std::string::npos ? s.size() : e - 1;
				continue;
			}
			o += s[i];
		}
		return o;
	}

	static bool contains(const std::string &s, const char *t) { return s.find(t) != std::string::npos; }
	static void replace_all(std::string &s, const std::string &from, const std::string &to)
	{
		for (size_t p = s.find(from); p != std::string::npos; p = s.find(from, p + to.size()))
			s.replace(p, from.size(), to);
	}

	// Readable name of the register a selector names, at a width (8/16/32).
	static std::string reg_expr(int bits, uint32_t sel)
	{
		static const char *n32[4] = { "XWA", "XBC", "XDE", "XHL" }, *n16[4] = { "WA", "BC", "DE", "HL" },
		                  *q16[4] = { "QWA", "QBC", "QDE", "QHL" };
		static const char *n8[4][4] = { { "A", "W", "QA", "QW" }, { "C", "B", "QC", "QB" }, { "E", "D", "QE", "QD" },
			                            { "L", "H", "QL", "QH" } };
		static const char *i32[4] = { "XIX", "XIY", "XIZ", "XSP" }, *i16[4] = { "IX", "IY", "IZ", "SP" },
		                  *iq16[4] = { "QIX", "QIY", "QIZ", "QSP" };
		static const char *i8[4][4] = { { "IXL", "IXH", "QIXL", "QIXH" }, { "IYL", "IYH", "QIYL", "QIYH" },
			                            { "IZL", "IZH", "QIZL", "QIZH" }, { "SPL", "SPH", "QSPL", "QSPH" } };
		static const char *arr[4] = { "m_xwa", "m_xbc", "m_xde", "m_xhl" };
		const std::string fallback = "c.reg" + std::to_string(bits) + "(" + lit16(sel) + ")";
		if (sel >= 0x100) {
			if (sel == D::regsel_sr && bits == 8) return "F";
			if (sel == D::regsel_sr && bits == 16) return "SR";
			if (sel == D::regsel_f2 && bits == 8) return "c.m_f2.b.l";
			return fallback;
		}
		const uint32_t bank = sel & 0xf0, pair = (sel >> 2) & 3, part = sel & 3;
		static const char *f8[4] = { ".b.l", ".b.h", ".b.h2", ".b.h3" };
		const std::string field = bits == 32 ? ".d" : bits == 16 ? ((part & 2) ? ".w.h" : ".w.l") : f8[part];
		if (bank == 0xe0)
			return bits == 32 ? n32[pair] : bits == 16 ? ((part & 2) ? q16[pair] : n16[pair]) : n8[pair][part];
		if (bank == 0xf0)
			return bits == 32 ? i32[pair] : bits == 16 ? ((part & 2) ? iq16[pair] : i16[pair]) : i8[pair][part];
		if (bank <= 0x30)
			return std::string("c.") + arr[pair] + "[" + std::to_string(bank >> 4) + "]" + field;
		if (bank == 0xd0)
			return std::string("c.") + arr[pair] + "[(c.m_regbank - 1) & 3]" + field;
		return fallback;
	}

	static std::string plus_disp(const std::string &base, int32_t disp)
	{
		if (disp == 0)
			return base;
		return disp > 0 ? base + " + " + std::to_string(disp) + "u" : base + " - " + std::to_string(-int64_t(disp)) + "u";
	}

	// The prefix's effective address as `ea_` (readable form); "" if none.
	std::string ea_readable(const Insn &d)
	{
		static const char *cur[8] = { "XWA", "XBC", "XDE", "XHL", "XIX", "XIY", "XIZ", "XSP" };
		switch (d.ea) {
		case EA_NONE: return "";
		case EA_CUR: return std::string("const uint32_t ea_ = ") + cur[d.ea_r & 7] + ";";
		case EA_CUR_D8: return "const uint32_t ea_ = " + plus_disp(cur[d.ea_r & 7], d.disp) + ";";
		case EA_CONST: return "const uint32_t ea_ = " + lit(d.ea_const) + ";";
		case EA_GPR: return "const uint32_t ea_ = " + reg_expr(32, d.ea_r) + ";";
		case EA_GPR_D16: return "const uint32_t ea_ = " + plus_disp(reg_expr(32, d.ea_r), d.disp) + ";";
		case EA_GPR_R8:
			return "const uint32_t ea_ = " + reg_expr(32, d.ea_r) + " + uint32_t(int8_t(" + reg_expr(8, d.ea_s) + "));";
		case EA_GPR_R16:
			return "const uint32_t ea_ = " + reg_expr(32, d.ea_r) + " + uint32_t(int16_t(" + reg_expr(16, d.ea_s) + "));";
		case EA_PREDEC:
			return reg_expr(32, d.ea_r) + " -= " + std::to_string(d.step) + "u; const uint32_t ea_ = " +
			       reg_expr(32, d.ea_r) + ";";
		case EA_POSTINC:
			return "const uint32_t ea_ = " + reg_expr(32, d.ea_r) + "; " + reg_expr(32, d.ea_r) + " += " +
			       std::to_string(d.step) + "u;";
		}
		return "";
	}

	static std::string view(uint32_t v, const std::string &sub)
	{
		char b[48];
		if (sub == "d") std::snprintf(b, sizeof(b), "uint32_t(0x%Xu)", v);
		else if (sub == "sd") std::snprintf(b, sizeof(b), "int32_t(%d)", int32_t(v));
		else if (sub == "b.l") std::snprintf(b, sizeof(b), "uint8_t(0x%X)", v & 0xff);
		else if (sub == "b.h") std::snprintf(b, sizeof(b), "uint8_t(0x%X)", (v >> 8) & 0xff);
		else if (sub == "b.h2") std::snprintf(b, sizeof(b), "uint8_t(0x%X)", (v >> 16) & 0xff);
		else if (sub == "b.h3") std::snprintf(b, sizeof(b), "uint8_t(0x%X)", v >> 24);
		else if (sub == "w.l") std::snprintf(b, sizeof(b), "uint16_t(0x%X)", v & 0xffff);
		else if (sub == "w.h") std::snprintf(b, sizeof(b), "uint16_t(0x%X)", v >> 16);
		else if (sub == "sb.l") std::snprintf(b, sizeof(b), "int8_t(%d)", int(int8_t(v)));
		else if (sub == "sw.l") std::snprintf(b, sizeof(b), "int16_t(%d)", int(int16_t(v)));
		else return "";
		return b;
	}
	static std::string ea_view(const std::string &sub)
	{
		if (sub == "d") return "ea_";
		if (sub == "sd") return "int32_t(ea_)";
		if (sub == "b.l") return "uint8_t(ea_)";
		if (sub == "b.h") return "uint8_t(ea_ >> 8)";
		if (sub == "w.l") return "uint16_t(ea_)";
		if (sub == "w.h") return "uint16_t(ea_ >> 16)";
		if (sub == "sb.l") return "int8_t(ea_)";
		if (sub == "sw.l") return "int16_t(ea_)";
		return "";
	}

	// Replaces "<field>.<sub>" (e.g. "m_imm2.b.l") using `f(sub)`; false if a use cannot be resolved.
	template <typename Fn>
	static bool subst_field(std::string &s, const std::string &field, Fn f)
	{
		static const char *subs[] = { "b.h2", "b.h3", "sb.l", "sw.l", "b.l", "b.h", "w.l", "w.h", "sd", "d" };
		for (size_t p = s.find(field); p != std::string::npos; p = s.find(field, p)) {
			const size_t q = p + field.size();
			bool done = false;
			for (const char *sub : subs) {
				const size_t n = std::strlen(sub);
				if (s.compare(q, n, sub) == 0 && (q + n >= s.size() || !(std::isalnum(uint8_t(s[q + n])) || s[q + n] == '_'))) {
					const std::string r = f(std::string(sub));
					if (r.empty())
						return false;
					s.replace(p, field.size() + n, r);
					p += r.size();
					done = true;
					break;
				}
			}
			if (!done)
				return false;
		}
		return true;
	}

	bool lift(const Insn &d, Lifted &out)
	{
		if (d.hc != HClass::Other || !d.hname)
			return false;
		auto it = bodies.find(d.hname);
		if (it == bodies.end())
			return false;
		std::string s = it->second;
		static const char *reject[] = { "m_pc", "m_cycles", "m_check_irqs", "m_irq_inhibit", "m_halted", "m_prefetch",
			                            "m_intnest", "m_dummy", "RDOP", "logerror", "m_mnemonic", "m_dma", "execute_op",
			                            "prepare_operands", "return", "this", "tlcs900_", "m_nmi", "m_level", "m_timer",
			                            "m_icount", "hle_hook", "goto", "m_insn_pc", "m_xnsp", "m_ad", "get_reg" };
		for (const char *r : reject)
			if (contains(s, r))
				return false;
		// every regN( must be regN(m_reg1) or regN(m_reg2)
		for (const char *rn : { "reg8(", "reg16(", "reg32(" }) {
			for (size_t p = s.find(rn); p != std::string::npos; p = s.find(rn, p + 1)) {
				if (p > 0 && (std::isalnum(uint8_t(s[p - 1])) || s[p - 1] == '_'))
					continue;
				const size_t q = p + std::strlen(rn);
				if (s.compare(q, 7, "m_reg1)") != 0 && s.compare(q, 7, "m_reg2)") != 0)
					return false;
			}
		}
		out.regonly = !contains(s, "RDMEM") && !contains(s, "WRMEM") && !contains(s, "m_xssp");
		out.blocksafe = out.regonly && !contains(s, "m_sr.b.h") && !contains(s, "m_sr.w") && !contains(s, "m_sr.d");
		// the rotate/shift helpers add tlcs900_shift_cycles() to m_cycles themselves,
		// so the instruction's count is not the table constant: no fast block
		for (const char *sh : { "rl<", "rlc<", "rr<", "rrc<", "sla<", "sra<", "srl<" })
			if (contains(s, sh))
				out.blocksafe = false;

		// registers
		for (int bits : { 8, 16, 32 }) {
			for (int k : { 1, 2 }) {
				const Opt &r = k == 1 ? d.reg1 : d.reg2;
				const std::string pat = "reg" + std::to_string(bits) + "(m_reg" + std::to_string(k) + ")";
				if (contains(s, pat.c_str())) {
					if (!r.set)
						return false;
					replace_all(s, pat, reg_expr(bits, r.v));
				}
			}
		}
		// immediates, effective addresses, opcode
		if (!subst_field(s, "m_imm1.", [&](const std::string &sub) { return d.imm1.set ? view(d.imm1.v, sub) : std::string(); }))
			return false;
		if (!subst_field(s, "m_imm2.", [&](const std::string &sub) { return d.imm2.set ? view(d.imm2.v, sub) : std::string(); }))
			return false;
		const bool have_ea = d.ea != EA_NONE;
		if (!subst_field(s, "m_ea1.", [&](const std::string &sub) {
			    if (d.ea1.set) return view(d.ea1.v, sub);
			    if (d.copy_ea1 && have_ea) return ea_view(sub);
			    return std::string();
		    }))
			return false;
		if (!subst_field(s, "m_ea2.", [&](const std::string &sub) {
			    if (d.ea2.set) return view(d.ea2.v, sub);
			    if (have_ea) return ea_view(sub);
			    return std::string();
		    }))
			return false;
		for (size_t p = s.find("m_op"); p != std::string::npos; p = s.find("m_op", p)) {
			const size_t q = p + 4;
			if (q < s.size() && (std::isalnum(uint8_t(s[q])) || s[q] == '_'))
				return false;
			char b[16];
			std::snprintf(b, sizeof(b), "uint8_t(0x%X)", d.op);
			s.replace(p, 4, b);
		}
		if (contains(s, "m_reg") || contains(s, "m_imm") || contains(s, "m_ea"))
			return false;
		// remaining members: c.m_X; member functions: c.f(...)
		std::string o;
		static const std::set<std::string> member_fns = { "RDMEM", "RDMEMW", "RDMEML", "WRMEM", "WRMEMW", "WRMEML",
			                                              "adc", "add", "sbc", "sub", "and_", "or_", "xor_", "parity",
			                                              "ldcf", "andcf", "orcf", "xorcf", "rl", "rlc", "rr", "rrc",
			                                              "sla", "sra", "srl", "div8", "div16", "divs8", "divs16",
			                                              "condition_true" };
		static const std::set<std::string> free_ok = { "uint8_t", "uint16_t", "uint32_t", "int8_t", "int16_t",
			                                            "int32_t", "BIT", "sizeof", "if", "for", "while", "switch" };
		for (size_t i = 0; i < s.size();) {
			if (std::isalpha(uint8_t(s[i])) || s[i] == '_') {
				size_t j = i;
				while (j < s.size() && (std::isalnum(uint8_t(s[j])) || s[j] == '_'))
					++j;
				const std::string id = s.substr(i, j - i);
				const char prev = i > 0 ? s[i - 1] : ' ';
				size_t k = j;
				while (k < s.size() && s[k] == ' ')
					++k;
				const bool callish = k < s.size() && (s[k] == '(' || s[k] == '<');
				const bool qualified = prev == '.' || prev == ':' || (i >= 2 && s.compare(i - 2, 2, "->") == 0);
				if (!qualified && id.rfind("m_", 0) == 0) {
					o += "c." + id;
				} else if (!qualified && callish && member_fns.count(id)) {
					o += "c." + id;
				} else {
					if (!qualified && callish && s[k] == '(' && !free_ok.count(id) && id.rfind("FLAG_", 0) != 0)
						return false;  // a call we do not know to be side-effect equivalent
					if (!qualified && callish && s[k] == '<') {
						const size_t gt = s.find('>', k);
						if (gt != std::string::npos && gt + 1 < s.size() && s[gt + 1] == '(')
							return false;  // an unknown template call (e.g. ldxx<>)
					}
					o += id;
				}
				i = j;
				continue;
			}
			o += s[i++];
		}
		// collapse whitespace into one line
		std::string body;
		bool sp = false;
		for (char ch : o) {
			if (ch == '\n' || ch == '\t' || ch == ' ') {
				sp = !body.empty();
				continue;
			}
			if (sp)
				body += ' ';
			sp = false;
			body += ch;
		}
		std::string ea = ea_readable(d);
		if (!ea.empty() && !contains(body, "ea_"))
			ea += " (void)ea_;";  // only the register side effect of the address mode is needed
		out.code = ea.empty() ? body : ea + " " + body;
		if (out.code.empty())
			out.code = ";";
		out.cycles = d.cycles;
		for (const char *cf : d.cyc)
			out.cycles += cycle_value(cf);
		return true;
	}

	// Cycle count of a cycle function the prefix handlers call (900/H values).
	int cycle_value(const char *name)
	{
		Cpu &c = *S;
		const std::string n = name;
		if (n == "tlcs900_mem_index_cycles") return c.tlcs900_mem_index_cycles();
		if (n == "tlcs900_mem_absolute_8_cycles") return c.tlcs900_mem_absolute_8_cycles();
		if (n == "tlcs900_mem_absolute_16_cycles") return c.tlcs900_mem_absolute_16_cycles();
		if (n == "tlcs900_mem_absolute_24_cycles") return c.tlcs900_mem_absolute_24_cycles();
		if (n == "tlcs900_mem_gpr_indirect_cycles") return c.tlcs900_mem_gpr_indirect_cycles();
		if (n == "tlcs900_mem_gpr_index_cycles") return c.tlcs900_mem_gpr_index_cycles();
		if (n == "tlcs900_mem_gpr_reg_index_cycles") return c.tlcs900_mem_gpr_reg_index_cycles();
		if (n == "tlcs900_mem_indirect_prepost_cycles") return c.tlcs900_mem_indirect_prepost_cycles();
		std::fprintf(stderr, "unknown cycle function %s\n", name);
		std::exit(1);
	}

	// The generated setup, evaluated on the sandbox CPU (for --self-check).
	void eval_ea(const Insn &d)
	{
		Cpu &c = *S;
		switch (d.ea) {
		case EA_NONE: break;
		case EA_CUR: c.m_ea2.d = c.get_reg32_current(d.ea_r); break;
		case EA_CUR_D8: c.m_ea2.d = c.get_reg32_current(d.ea_r) + uint32_t(d.disp); break;
		case EA_CONST: c.m_ea2.d = d.ea_const; break;
		case EA_GPR: c.m_ea2.d = c.get_reg32(d.ea_r); break;
		case EA_GPR_D16: c.m_ea2.d = c.get_reg32(d.ea_r) + uint32_t(d.disp); break;
		case EA_GPR_R8: c.m_ea2.d = c.get_reg32(d.ea_r) + uint32_t(int32_t(int8_t(c.get_reg8(d.ea_s)))); break;
		case EA_GPR_R16: c.m_ea2.d = c.get_reg32(d.ea_r) + uint32_t(int32_t(int16_t(c.get_reg16(d.ea_s)))); break;
		case EA_PREDEC: {
			uint32_t &r = c.get_reg32(d.ea_r);
			r -= d.step;
			c.m_ea2.d = r;
			break;
		}
		case EA_POSTINC: {
			uint32_t &r = c.get_reg32(d.ea_r);
			c.m_ea2.d = r;
			r += d.step;
			break;
		}
		}
	}
};

namespace {

using G = tlcs900_access<3>;
using Insn = G::Insn;

struct Func {
	uint32_t entry = 0;
	std::string name;
	std::set<uint32_t> body;  // instruction starts
};

void usage()
{
	std::fprintf(stderr,
	             "usage: cf2-recomp --rom PATH --functions FILE [--functions FILE ...] [--entries FILE ...] --out DIR\n"
	             "                  [--hooks FILE ...] [--units N] [--self-check] [--readable --cpu-src 900tbl.hxx] [--quiet]\n");
}

// Reads "addr [size] [name]" lines (hex addresses, '#' comments).
bool read_functions(const std::string &path, std::map<uint32_t, std::string> &out, std::string *err)
{
	std::ifstream f(path);
	if (!f) {
		*err = "cannot open " + path;
		return false;
	}
	std::string line;
	while (std::getline(f, line)) {
		const auto hash = line.find('#');
		if (hash != std::string::npos)
			line.resize(hash);
		std::istringstream is(line);
		std::string a, size, name;
		if (!(is >> a))
			continue;
		if (a.rfind("0x", 0) == 0 || a.rfind("0X", 0) == 0)
			a = a.substr(2);
		char *endp = nullptr;
		const unsigned long v = std::strtoul(a.c_str(), &endp, 16);
		if (!endp || *endp)
			continue;
		is >> size >> name;
		if (name.empty())
			name = "sub_" + hex(uint32_t(v));
		out.emplace(uint32_t(v), name);
	}
	return true;
}

class Emitter {
public:
	G &g;
	std::map<uint32_t, Func> &funcs;
	bool readable = false;
	std::map<uint32_t, G::Lifted> lifted;              // this routine's lifted instructions
	std::map<uint32_t, std::vector<uint32_t>> blocks;  // fast block start -> its instructions
	size_t n_lifted = 0, n_blocks = 0, n_block_insns = 0;
	static constexpr size_t kMaxBlock = 6;
	explicit Emitter(G &gg, std::map<uint32_t, Func> &f) : g(gg), funcs(f) {}

	bool is_entry(uint32_t a) const { return funcs.count(a) != 0; }
	// Phase 5: --hooks addresses (task steps inside routines) get the override check too.
	std::set<uint32_t> hooks;
	bool has_ov_check(uint32_t a) const { return is_entry(a) || hooks.count(a) != 0; }

	std::string jump_to(const Func &f, uint32_t t) const
	{
		if (f.body.count(t))
			return "goto L_" + hex(t) + ";";
		if (is_entry(t))
			return "CF2_TAIL(G::f_" + hex(t) + ", " + lit(t) + ");";  // rt.h: musttail or trampoline
		return "goto redispatch;";
	}

	std::string fall(const Func &f, uint32_t F, uint32_t next) const
	{
		if (F == next)
			return "";
		return "\t" + jump_to(f, F) + "\n";
	}

	std::string ea_code(const Insn &d) const
	{
		const std::string r = lit16(d.ea_r), s = lit16(d.ea_s);
		auto disp = [&]() { return "uint32_t(" + std::to_string(d.disp) + ")"; };
		switch (d.ea) {
		case G::EA_NONE: return "";
		case G::EA_CUR: return "\tc.m_ea2.d = c.get_reg32_current(" + r + ");\n";
		case G::EA_CUR_D8: return "\tc.m_ea2.d = c.get_reg32_current(" + r + ") + " + disp() + ";\n";
		case G::EA_CONST: return "\tc.m_ea2.d = " + lit(d.ea_const) + ";\n";
		case G::EA_GPR: return "\tc.m_ea2.d = c.get_reg32(" + r + ");\n";
		case G::EA_GPR_D16: return "\tc.m_ea2.d = c.get_reg32(" + r + ") + " + disp() + ";\n";
		case G::EA_GPR_R8:
			return "\tc.m_ea2.d = c.get_reg32(" + r + ") + uint32_t(int32_t(int8_t(c.get_reg8(" + s + "))));\n";
		case G::EA_GPR_R16:
			return "\tc.m_ea2.d = c.get_reg32(" + r + ") + uint32_t(int32_t(int16_t(c.get_reg16(" + s + "))));\n";
		case G::EA_PREDEC:
			return "\t{ uint32_t &r_ = c.get_reg32(" + r + "); r_ -= " + std::to_string(d.step) +
			       "; c.m_ea2.d = r_; }\n";
		case G::EA_POSTINC:
			return "\t{ uint32_t &r_ = c.get_reg32(" + r + "); c.m_ea2.d = r_; r_ += " + std::to_string(d.step) +
			       "; }\n";
		}
		return "";
	}

	void emit_insn(std::string &o, const Func &f, const Insn &d, uint32_t next)
	{
		const std::string A = hex(d.addr);
		o += "L_" + A + ":  // " + d.text + "\n";
		if (has_ov_check(d.addr)) {
			// Phase 5: a hand-written routine may replace this one (rt.h ov_enter)
			o += "\tif (CF2_UNLIKELY(R::ov_on(c))) { const int ov_ = R::ov_enter(c, " + lit(d.addr) +
			     "); if (ov_ == 1) return; if (ov_ == 2) goto unwound; }\n";
		}
		auto bl = blocks.find(d.addr);
		if (bl != blocks.end()) {
			// fast block: the same instructions with one batched step (see R::block)
			int total = 0;
			for (uint32_t a : bl->second)
				total += lifted.at(a).cycles;
			const Insn &last = g.decode(bl->second.back());
			o += "\tif (R::block(c, " + std::to_string(total) + ")) {\n";
			for (uint32_t a : bl->second)
				o += "\t\t{ " + lifted.at(a).code + " }  // " + g.decode(a).text + "\n";
			o += "\t\tR::block_end(c, " + lit(last.addr) + ", " + lit(last.end) + ", " + std::to_string(total) + ", " +
			     std::to_string(lifted.at(last.addr).cycles) + ", " + std::to_string(bl->second.size()) + ");\n";
			o += "\t\t" + jump_to(f, last.end) + "\n\t}\n";
		}
		o += "\tif (R::begin(c, " + lit(d.addr) + ")) goto unwound;\n";
		auto li = lifted.find(d.addr);
		if (li != lifted.end()) {
			o += "\t{ " + li->second.code + " }\n";
			o += "\tR::end(c, " + std::to_string(li->second.cycles) + ", " + lit(d.end) + ");\n";
			const uint32_t F = d.end;
			if (F != next) {
				if (f.body.count(F))
					o += "\tgoto L_" + hex(F) + ";\n";
				else
					o += "\tc.m_pc.d = " + lit(F) + ";\n\t" + jump_to(f, F) + "\n";
			}
			return;
		}
		o += ea_code(d);
		for (const char *cf : d.cyc)
			o += std::string("\tc.m_cycles += c.tlcs900h_device::") + cf + "();\n";
		if (d.copy_ea1)
			o += "\tc.m_ea1.d = c.m_ea2.d;\n";
		if (d.reg1.set) o += "\tc.m_reg1 = " + lit16(d.reg1.v) + ";\n";
		if (d.reg2.set) o += "\tc.m_reg2 = " + lit16(d.reg2.v) + ";\n";
		if (d.ea1.set) o += "\tc.m_ea1.d = " + lit(d.ea1.v) + ";\n";
		if (d.ea2.set) o += "\tc.m_ea2.d = " + lit(d.ea2.v) + ";\n";
		if (d.imm1.set) o += "\tc.m_imm1.d = " + lit(d.imm1.v) + ";\n";
		if (d.imm2.set) o += "\tc.m_imm2.d = " + lit(d.imm2.v) + ";\n";
		o += "\tc.m_op = " + lit16(d.op) + ";\n";
		o += "\tc.m_pc.d = " + lit(d.pc_handler) + ";\n";
		if (d.hc == HClass::LDX)
			o += "\tc.m_prefetch_clear = true;\n";
		const bool cond_sp = (d.hc == HClass::CALLM || d.hc == HClass::RETCC) && d.cc != 0 && d.cc != 8;
		if (cond_sp)
			o += "\tsp0 = c.m_xssp.d;\n";
		o += std::string("\tc.") + d.hname + "();\n";
		if (d.cycles)
			o += "\tc.m_cycles += " + std::to_string(d.cycles) + ";\n";
		o += "\tR::end(c);\n";

		const uint32_t F = d.end;
		switch (d.hc) {
		case HClass::Other:
		case HClass::DB:
		case HClass::LDX:
			o += fall(f, F, next);
			break;
		case HClass::JR:
		case HClass::JPI:
		case HClass::DJNZ:
		case HClass::JPM: {
			const bool never = d.cc == 0;
			const bool always = d.hc == HClass::JPI || d.cc == 8;
			if (never) {
				o += fall(f, F, next);
			} else if (d.has_target) {
				o += "\tif (c.m_pc.d == " + lit(d.target) + ") { " + jump_to(f, d.target) + " }\n";
				o += always ? "\tgoto redispatch;\n" : fall(f, F, next);
			} else {
				// computed jump
				if (always) {
					o += "\tgoto redispatch;\n";
				} else {
					o += "\tif (c.m_pc.d != " + lit(F) + ") goto redispatch;\n";
					o += fall(f, F, next);
				}
			}
			break;
		}
		case HClass::CALLI:
		case HClass::CALR:
		case HClass::CALLM:
		case HClass::SWI: {
			if (d.hc == HClass::CALLM && d.cc == 0) {
				o += fall(f, F, next);
				break;
			}
			std::string call;
			if (d.hc != HClass::SWI && d.has_target && is_entry(d.target))
				call = "R::call(c, &G::f_" + hex(d.target) + ", " + lit(d.target) + ");";
			else
				call = "R::call(c);";
			if (cond_sp)
				o += "\tif (c.m_xssp.d != sp0) { " + call + " }\n";
			else
				o += "\t" + call + "\n";
			o += "\tif (c.m_pc.d != " + lit(F) + ") goto unwound;\n";
			o += fall(f, F, next);
			break;
		}
		case HClass::RET:
			o += "\treturn;\n";
			break;
		case HClass::RETCC:
			if (d.cc == 0) {
				o += fall(f, F, next);
			} else if (d.cc == 8) {
				o += "\treturn;\n";
			} else {
				o += "\tif (c.m_xssp.d != sp0) return;\n";
				o += fall(f, F, next);
			}
			break;
		case HClass::Repeat:
			o += "\tif (c.m_pc.d == " + lit(d.addr) + ") goto L_" + A + ";\n";
			o += fall(f, F, next);
			break;
		case HClass::HALT:
			o += "\tR::halt_wait(c);\n";
			o += "\tif (c.m_pc.d != " + lit(F) + ") goto unwound;\n";
			o += fall(f, F, next);
			break;
		case HClass::HLE:
		case HClass::Prefix:
			o += "\tgoto redispatch;\n";
			break;
		}
	}

	void emit_function(std::string &o, const Func &f)
	{
		lifted.clear();
		blocks.clear();
		if (readable) {
			for (uint32_t a : f.body) {
				G::Lifted l;
				if (g.lift(g.decode(a), l))
					lifted.emplace(a, l);
			}
			n_lifted += lifted.size();
			std::vector<uint32_t> run;
			auto flush = [&]() {
				for (size_t i = 0; i + 1 < run.size(); i += kMaxBlock) {
					std::vector<uint32_t> part(run.begin() + long(i), run.begin() + long(std::min(run.size(), i + kMaxBlock)));
					if (part.size() >= 2) {
						n_block_insns += part.size();
						++n_blocks;
						blocks.emplace(part.front(), std::move(part));
					}
				}
				run.clear();
			};
			for (uint32_t a : f.body) {
				auto it = lifted.find(a);
				const bool ok = it != lifted.end() && it->second.blocksafe;
				if (!ok) {
					flush();
					continue;
				}
				if (!run.empty() && (g.decode(run.back()).end != a || has_ov_check(a)))
					flush();  // a routine entry starts its own block (override check at its label)
				run.push_back(a);
			}
			flush();
		}
		const std::string E = hex(f.entry);
		o += "// " + f.name + "\n";
		o += "void G::f_" + E + "(Cpu &c, uint32_t entry)\n{\n";
		o += "\tbool prop = false;\n\tuint32_t sp0 = 0;\n\t(void)sp0;\n";
		o += "\tif (entry == " + lit(f.entry) + ") goto L_" + E + ";\n";
		o += "top:\n\tswitch (entry) {\n";
		for (uint32_t a : f.body)
			o += "\tcase " + lit(a) + ": goto L_" + hex(a) + ";\n";
		o += "\tdefault: break;\n\t}\n";
		o += "\tif (prop) return;  // a callee left the emulated frame: let the caller re-dispatch\n";
		o += "\tCF2_TAIL(R::run_at, entry);\n";
		o += "unwound:\n\tprop = true;\n\tentry = c.m_pc.d;\n\tgoto top;\n";
		o += "redispatch:\n\tprop = false;\n\tentry = c.m_pc.d;\n\tgoto top;\n";
		for (auto it = f.body.begin(); it != f.body.end(); ++it) {
			auto nx = std::next(it);
			const uint32_t next = nx == f.body.end() ? 0xffffffffu : *nx;
			emit_insn(o, f, g.decode(*it), next);
		}
		o += "}\n\n";
	}
};

} // namespace

int main(int argc, char **argv)
{
	std::string rom_path, out_dir;
	std::vector<std::string> fn_files, entry_files, hook_files;
	int units = 32;
	bool self_check = false, quiet = false, readable = false;
	std::string cpu_src;
	for (int i = 1; i < argc; ++i) {
		const std::string a = argv[i];
		auto next = [&]() -> std::string {
			if (i + 1 >= argc) {
				std::fprintf(stderr, "missing value for %s\n", a.c_str());
				std::exit(1);
			}
			return argv[++i];
		};
		if (a == "--rom") rom_path = next();
		else if (a == "--functions") fn_files.push_back(next());
		else if (a == "--entries") entry_files.push_back(next());
		else if (a == "--hooks") hook_files.push_back(next());  // Phase 5: extra override-check addresses
		else if (a == "--out") out_dir = next();
		else if (a == "--units") units = std::max(1, std::atoi(next().c_str()));
		else if (a == "--self-check") self_check = true;
		else if (a == "--readable") readable = true;
		else if (a == "--cpu-src") cpu_src = next();
		else if (a == "--quiet") quiet = true;
		else {
			usage();
			return 1;
		}
	}
	if (rom_path.empty() || fn_files.empty() || (out_dir.empty() && !self_check)) {
		usage();
		return 1;
	}

	G g;
	{
		std::ifstream f(rom_path, std::ios::binary);
		if (!f) {
			std::fprintf(stderr, "cannot open %s\n", rom_path.c_str());
			return 1;
		}
		g.rom.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
		if (g.rom.size() > 0x200000)
			g.rom.resize(0x200000);  // chip 0 only (0x200000-0x3FFFFF)
	}
	g.init();
	if (readable && !g.load_bodies(cpu_src)) {
		std::fprintf(stderr, "--readable needs --cpu-src PATH/900tbl.hxx (handler bodies); cannot read '%s'\n", cpu_src.c_str());
		return 1;
	}

	// --functions: routine entry points. --entries: code addresses seen at run time
	// (config/runtime_functions.txt, cf2-verify --write-entries); each one that no
	// routine already contains becomes a routine of its own, so a jump target
	// inside a known routine does not split it.
	std::map<uint32_t, std::string> seeds, weak;
	for (int pass = 0; pass < 2; ++pass) {
		for (const auto &p : pass ? entry_files : fn_files) {
			std::string err;
			if (!fs::exists(p))
				continue;  // optional list not there yet
			if (!read_functions(p, pass ? weak : seeds, &err)) {
				std::fprintf(stderr, "%s\n", err.c_str());
				return 1;
			}
		}
	}

	// Routines: every seed in ROM, plus every static call target found while decoding.
	std::map<uint32_t, Func> funcs;
	std::vector<uint32_t> queue;
	size_t skipped_seeds = 0;
	for (const auto &[a, name] : seeds) {
		if (!g.in_rom(a)) {
			++skipped_seeds;
			continue;
		}
		funcs[a] = Func{ a, name, {} };
		queue.push_back(a);
	}
	size_t call_added = 0, weak_added = 0;
	const size_t kMaxBody = 40000;
	size_t qi = 0;
	auto descend_all = [&]() -> bool {
	for (; qi < queue.size(); ++qi) {
		const uint32_t entry = queue[qi];
		Func &fn = funcs[entry];
		std::vector<uint32_t> work{ entry };
		std::set<uint32_t> calls;
		while (!work.empty()) {
			const uint32_t a = work.back();
			work.pop_back();
			if (fn.body.count(a) || !g.in_rom(a))
				continue;
			if (a != entry && funcs.count(a))
				continue;  // another routine's entry: reached by a tail jump
			const Insn &d = g.decode(a);
			if (!g.error.empty()) {
				std::fprintf(stderr, "decode error: %s\n", g.error.c_str());
				return false;
			}
			if (!d.ok || fn.body.size() >= kMaxBody)
				continue;
			fn.body.insert(a);
			bool fallthrough = true, target = false;
			switch (d.hc) {
			case HClass::JR: fallthrough = d.cc != 8; target = d.cc != 0; break;
			case HClass::JPI: fallthrough = false; target = true; break;
			case HClass::JPM: fallthrough = d.cc != 8; target = d.cc != 0; break;
			case HClass::DJNZ: target = true; break;
			case HClass::RET: fallthrough = false; break;
			case HClass::RETCC: fallthrough = d.cc != 8; break;
			case HClass::HLE: fallthrough = false; break;
			case HClass::CALLI:
			case HClass::CALR:
			case HClass::CALLM:
				if (d.has_target && !(d.hc == HClass::CALLM && d.cc == 0))
					calls.insert(d.target);
				break;
			default: break;
			}
			if (fallthrough)
				work.push_back(d.end);
			if (target && d.has_target)
				work.push_back(d.target);
		}
		for (uint32_t t : calls) {
			if (g.in_rom(t) && !funcs.count(t)) {
				funcs[t] = Func{ t, "sub_" + hex(t), {} };
				queue.push_back(t);
				++call_added;
			}
		}
	}
	return true;
	};
	if (!descend_all())
		return 1;
	{
		std::set<uint32_t> covered;
		for (const auto &[e, f] : funcs)
			covered.insert(f.body.begin(), f.body.end());
		for (const auto &[a, name] : weak) {
			if (!g.in_rom(a) || covered.count(a) || funcs.count(a))
				continue;
			funcs[a] = Func{ a, "rt_" + hex(a) + " (" + name + ")", {} };
			queue.push_back(a);
			++weak_added;
		}
	}
	if (!descend_all())
		return 1;
	// Drop routines whose entry did not decode (data seeded as code at a bad spot).
	size_t empty_funcs = 0;
	for (auto it = funcs.begin(); it != funcs.end();) {
		if (it->second.body.empty()) {
			++empty_funcs;
			it = funcs.erase(it);
		} else {
			++it;
		}
	}

	// Owners: an instruction start belongs to the routine it begins, else to the
	// first routine (by entry) that contains it.
	std::map<uint32_t, uint32_t> owner;
	for (const auto &[e, f] : funcs)
		for (uint32_t a : f.body)
			owner.emplace(a, e);
	for (const auto &[e, f] : funcs)
		owner[e] = e;
	size_t insn_total = 0;
	for (const auto &[e, f] : funcs)
		insn_total += f.body.size();

	if (self_check) {
		std::vector<uint32_t> addrs;
		for (const auto &[a, o] : owner)
			addrs.push_back(a);
		const int bad = g.self_check(addrs, !quiet);
		if (out_dir.empty())
			return bad ? 2 : 0;
		if (bad)
			return 2;
	}

	fs::create_directories(out_dir);
	std::vector<const Func *> order;
	for (const auto &[e, f] : funcs)
		order.push_back(&f);

	// Header
	std::string h;
	h += "// Generated by cf2-recomp from the game ROM. Do not edit: regenerate (docs/building.md).\n#pragma once\n";
	h += "#include \"rt.h\"\n\ntemplate <>\nstruct tlcs900_access<1> {\n\tusing Cpu = cf2rt::Cpu;\n\tusing R = tlcs900_access<0>;\n\tusing G = tlcs900_access<1>;\n";
	for (const Func *f : order)
		h += "\tstatic void f_" + hex(f->entry) + "(Cpu &c, uint32_t entry);\n";
	h += "};\n";
	bool ok = write_if_changed(fs::path(out_dir) / "cf2_gen.h", h);

	// Units: split routines in address order into `units` files of similar size.
	Emitter em(g, funcs);
	em.readable = readable;
	for (const auto &p : hook_files) {
		std::map<uint32_t, std::string> hk;
		std::string err;
		if (fs::exists(p) && !read_functions(p, hk, &err)) {
			std::fprintf(stderr, "%s\n", err.c_str());
			return 1;
		}
		for (const auto &kv : hk)
			em.hooks.insert(kv.first);
	}
	std::vector<std::string> unit_text(static_cast<size_t>(units));
	{
		size_t done = 0;
		for (const Func *f : order) {
			size_t u = std::min(size_t(units) - 1, done * size_t(units) / std::max<size_t>(1, insn_total));
			std::string &o = unit_text[u];
			if (o.empty())
				o = std::string("// Generated by cf2-recomp from the game ROM. Do not edit: regenerate (docs/building.md).\n#include "
				                "\"cf2_gen.h\"\n") +
				    (readable ? "#include \"readable.h\"\n" : "") +
				    "\nusing G = tlcs900_access<1>;\nusing Cpu = cf2rt::Cpu;\n\n";
			em.emit_function(o, *f);
			done += f->body.size();
		}
	}
	size_t gen_bytes = h.size();
	for (int u = 0; u < units; ++u) {
		std::string &o = unit_text[size_t(u)];
		if (o.empty())
			o = "// Generated by cf2-recomp: empty unit.\n";
		gen_bytes += o.size();
		char name[32];
		std::snprintf(name, sizeof(name), "cf2_gen_%02d.cpp", u);
		ok &= write_if_changed(fs::path(out_dir) / name, o);
	}

	// Dispatch table
	{
		std::map<uint32_t, uint32_t> index;
		uint32_t n = 0;
		for (const Func *f : order)
			index[f->entry] = n++;
		const uint32_t lo = owner.empty() ? 0 : owner.begin()->first;
		const uint32_t hi = owner.empty() ? 0 : owner.rbegin()->first + 1;
		std::string t;
		t += "// Generated by cf2-recomp from the game ROM. Do not edit: regenerate (docs/building.md).\n#include \"cf2_gen.h\"\n\n";
		t += "using G = tlcs900_access<1>;\n\nstatic const cf2rt::GenFunction k_functions[] = {\n";
		for (const Func *f : order)
			t += "\t{ " + lit(f->entry) + ", &G::f_" + hex(f->entry) + " },\n";
		t += "};\n\nstatic const cf2rt::GenEntry k_entries[] = {\n";
		for (const auto &[a, e] : owner)
			t += "\t{ " + lit(a) + ", " + std::to_string(index[e]) + " },\n";
		t += "};\n\n";
		const uint32_t crc = crc32(g.rom.data() + (lo - G::kRomBase), hi - lo);
		t += "extern const cf2rt::GenTable cf2_gen_table;\n";
		t += "const cf2rt::GenTable cf2_gen_table = {\n\tk_functions, " + std::to_string(order.size()) +
		     ",\n\tk_entries, " + std::to_string(owner.size()) + ",\n\t" + lit(lo) + ", " + lit(hi) + ",\n\t" +
		     lit(crc) + ",\n\t" + (readable ? "true" : "false") + ",\n};\n";
		gen_bytes += t.size();
		ok &= write_if_changed(fs::path(out_dir) / "cf2_gen_table.cpp", t);
	}

	std::ostringstream sum;
	sum << "seeds read: " << seeds.size() << " (" << skipped_seeds << " outside ROM skipped)\n";
	sum << "run-time entries read: " << weak.size() << " (" << weak_added << " not inside a routine became routines)\n";
	sum << "routines: " << funcs.size() << " (" << call_added << " added from static call targets, " << empty_funcs
	    << " seeds that did not decode dropped)\n";
	sum << "instructions emitted (with overlap): " << insn_total << "\n";
	sum << "distinct instruction starts: " << owner.size() << "\n";
	sum << "generated source bytes: " << gen_bytes << " in " << units << " units\n";
	if (readable)
		sum << "readable: " << em.n_lifted << " instructions lifted to C++, " << em.n_blocks << " fast blocks ("
		    << em.n_block_insns << " instructions)\n";
	ok &= write_if_changed(fs::path(out_dir) / "cf2_gen_summary.txt", sum.str());
	if (!quiet)
		std::fprintf(stderr, "%s", sum.str().c_str());
	if (!ok) {
		std::fprintf(stderr, "cf2-recomp: could not write all files in %s\n", out_dir.c_str());
		return 1;
	}
	return 0;
}
