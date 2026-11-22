// SPDX-License-Identifier: MIT
// Names used by cf2-recomp --readable output. Included last by generated code
// only (the single-letter register macros would collide with anything after).
// Every name expands to the CPU member the interpreter's handlers use, with the
// current register bank looked up at the point of use, as get_reg() does.
#pragma once

#include "rt.h"

// Flag bits of F (the low byte of SR), as in tlcs900.cpp.
static constexpr uint8_t FLAG_CF = 0x01;
static constexpr uint8_t FLAG_NF = 0x02;
static constexpr uint8_t FLAG_VF = 0x04;
static constexpr uint8_t FLAG_HF = 0x10;
static constexpr uint8_t FLAG_ZF = 0x40;
static constexpr uint8_t FLAG_SF = 0x80;

#define CF2_BANKREG(r) (c.r[c.m_regbank])
#define XWA (CF2_BANKREG(m_xwa).d)
#define XBC (CF2_BANKREG(m_xbc).d)
#define XDE (CF2_BANKREG(m_xde).d)
#define XHL (CF2_BANKREG(m_xhl).d)
#define WA (CF2_BANKREG(m_xwa).w.l)
#define BC (CF2_BANKREG(m_xbc).w.l)
#define DE (CF2_BANKREG(m_xde).w.l)
#define HL (CF2_BANKREG(m_xhl).w.l)
#define QWA (CF2_BANKREG(m_xwa).w.h)
#define QBC (CF2_BANKREG(m_xbc).w.h)
#define QDE (CF2_BANKREG(m_xde).w.h)
#define QHL (CF2_BANKREG(m_xhl).w.h)
#define A (CF2_BANKREG(m_xwa).b.l)
#define W (CF2_BANKREG(m_xwa).b.h)
#define QA (CF2_BANKREG(m_xwa).b.h2)
#define QW (CF2_BANKREG(m_xwa).b.h3)
#define C (CF2_BANKREG(m_xbc).b.l)
#define B (CF2_BANKREG(m_xbc).b.h)
#define QC (CF2_BANKREG(m_xbc).b.h2)
#define QB (CF2_BANKREG(m_xbc).b.h3)
#define E (CF2_BANKREG(m_xde).b.l)
#define D (CF2_BANKREG(m_xde).b.h)
#define QE (CF2_BANKREG(m_xde).b.h2)
#define QD (CF2_BANKREG(m_xde).b.h3)
#define L (CF2_BANKREG(m_xhl).b.l)
#define H (CF2_BANKREG(m_xhl).b.h)
#define QL (CF2_BANKREG(m_xhl).b.h2)
#define QH (CF2_BANKREG(m_xhl).b.h3)
#define XIX (c.m_xix.d)
#define XIY (c.m_xiy.d)
#define XIZ (c.m_xiz.d)
#define XSP (c.m_xssp.d)
#define IX (c.m_xix.w.l)
#define IY (c.m_xiy.w.l)
#define IZ (c.m_xiz.w.l)
#define SP (c.m_xssp.w.l)
#define QIX (c.m_xix.w.h)
#define QIY (c.m_xiy.w.h)
#define QIZ (c.m_xiz.w.h)
#define QSP (c.m_xssp.w.h)
#define IXL (c.m_xix.b.l)
#define IXH (c.m_xix.b.h)
#define IYL (c.m_xiy.b.l)
#define IYH (c.m_xiy.b.h)
#define IZL (c.m_xiz.b.l)
#define IZH (c.m_xiz.b.h)
#define SPL (c.m_xssp.b.l)
#define SPH (c.m_xssp.b.h)
#define QIXL (c.m_xix.b.h2)
#define QIXH (c.m_xix.b.h3)
#define QIYL (c.m_xiy.b.h2)
#define QIYH (c.m_xiy.b.h3)
#define QIZL (c.m_xiz.b.h2)
#define QIZH (c.m_xiz.b.h3)
#define QSPL (c.m_xssp.b.h2)
#define QSPH (c.m_xssp.b.h3)
#define F (c.m_sr.b.l)
#define SR (c.m_sr.w.l)
