// ghost.cpp - R-Type Leo Saturn (docs/17): the game build on the PC. The translated program (xlat.py's C of the whole
// game, its functions) runs from the reset on the board model of the game build (m92m.c: the interrupts at the wait
// loop), and is checked against MAME's whole run (gamelog.lua):
//   - the interrupts: MAME's order of vectors (8 vblank, 10 raster, ...) against the host's;
//   - at every vblank interrupt the state: the registers, page E (the stack's free 2 KB left out), VRAM, sprites and
//     palette (snaphash.c's checksums, 4 KB each);
//   - every write to a port, in its order a port.
// The pads and switches are MAME's reads, replayed port by port; play_inputs.lua's pokes are made where MAME made
// them (before the vblank interrupt of each frame past 1200). An instruction the translation lacks runs on MAME's
// core (v33.h).
//   ghost <rom folder> <gamelog folder: ev.bin, snap_mame.bin>
#include "v33.h"
#include <string>
#include <vector>
#include <deque>
#include <set>
#include <map>
#include <cstdlib>
extern "C" {
#include "rt.h"
#include "m92m.h"
struct v33_state v33;
volatile uint8_t v33_irq_flag;
extern const uint8_t v33_parity[256];
void v33_tables(void);
void v33_run(int (*stop)(void));
extern uint16_t v33_idle_ps, v33_idle_ip, v33_idle_ip2;
struct v33_ins { uint16_t ps, ip; void (*f)(void); };
extern const struct v33_ins v33_ins[]; extern const int v33_n_ins;
struct v33_blk { uint16_t ps, ip, n, irq_ok, live; void (*f)(void); };
extern const struct v33_blk v33_blk[]; extern const int v33_n_blk;
}
#include <algorithm>
extern "C" const uint8_t v33_parity[256] = {
#define P2(n) n, n ^ 1, n ^ 1, n
#define P4(n) P2(n), P2(n ^ 1), P2(n ^ 1), P2(n)
#define P6(n) P4(n), P4(n ^ 1), P4(n ^ 1), P4(n)
	P6(1), P6(0), P6(0), P6(1)
};

static std::vector<u8> load(const std::string &p)
{
	FILE *f = fopen(p.c_str(), "rb");
	if (!f) { fprintf(stderr, "ghost: no %s\n", p.c_str()); exit(2); }
	std::vector<u8> v; u8 b[65536]; size_t n;
	while ((n = fread(b, 1, sizeof b, f)) > 0) v.insert(v.end(), b, b + n);
	fclose(f); return v;
}

static struct m92m board;
// MAME's log
struct ev { u8 k, p; u16 d, m, line; u32 fr; };
static std::vector<ev> mirq;                     // the interrupts MAME took (vector, PS:IP returned to, frame)
static std::deque<std::pair<u16, u16>> rq[128];  // the reads of each port word: data, mask
static std::deque<std::pair<u16, u32>> wq[128];  // the writes: data, mask << 16 | frame
static std::vector<u8> msnap; static size_t msnap_n;   // (a snapshot for each of MAME's interrupts, mirq's order)
static size_t irq_i, n8, m8_total;   // (m8_total: MAME's vblanks - the end of its run)                         // interrupts given, vblank interrupts given
static long bad_irq, bad_rd, bad_wr, bad_snap, n_fallback, rd_short;
static int done;
static int verbose = 5;
static long model_snd_off;

struct gbus : v33_bus {
	u8 mem[0x100000];
	u8 read_byte(offs_t a) override { return mem[a & 0xfffff]; }
	void write_byte(offs_t a, u8 d) override { a &= 0xfffff; if (a < 0xc0000 || a >= 0xffff0) return; mem[a] = d; }
	u16 rd(offs_t p, u16 mask) {
		std::deque<std::pair<u16, u16>> &q = rq[(p & 0xfe) >> 1];
		u16 v = 0xffff;
		if (q.empty()) { if (rd_short++ < verbose) fprintf(stderr, "ghost: read of port %02x past MAME's (frame %u)\n", p, board.frames); }
		else { v = q.front().first;
			{ uint16_t mv; if ((p & 0xfe) == 0x08 && m92m_in(&board, p, &mv) && ((mv ^ v) & mask & 0xff) && model_snd_off++ < verbose) fprintf(stderr, "ghost: the board model answers port 08 %02x, MAME %02x\n", mv & 0xff, v & 0xff); } if (q.front().second != mask && bad_rd++ < verbose) fprintf(stderr, "ghost: port %02x read with mask %04x, MAME's %04x\n", p & 0xfe, mask, q.front().second); q.pop_front(); }
		return v;
	}
	void wr(offs_t p, u16 d, u16 mask) {
		m92m_out(&board, p, d, mask);
		std::deque<std::pair<u16, u32>> &q = wq[(p & 0xfe) >> 1];
		if (q.empty()) { if (bad_wr++ < verbose) fprintf(stderr, "ghost: write to port %02x past MAME's\n", p); return; }
		u16 md = q.front().first, mm = (u16)(q.front().second >> 16); u32 fr = q.front().second & 0xffff;
		if (mm != mask || (md & mm) != (d & mask)) { if (bad_wr++ < verbose) fprintf(stderr, "ghost: port %02x written %04x/%04x at vblank %zu, MAME's %04x/%04x (its frame %u)\n", p & 0xfe, d, mask, n8, md, mm, fr); }
		q.pop_front();
	}
	u8 io_rb(offs_t a) override { u16 v = rd(a, (a & 1) ? 0xff00 : 0x00ff); return (a & 1) ? v >> 8 : v & 0xff; }
	u16 io_rw(offs_t a) override { return rd(a, 0xffff); }
	void io_wb(offs_t a, u8 d) override { if (a & 1) wr(a, (u16)(d << 8), 0xff00); else wr(a, d, 0x00ff); }
	void io_ww(offs_t a, u16 d) override { wr(a, d, 0xffff); }
	int irq_vector() override { return 0; }
};
static gbus bus;
static nec_common_device *core;
static int use_c;
extern "C" void v33c_step(struct v33_state *st);

extern "C" {
uint8_t rb(uint32_t a) { return bus.mem[a & 0xfffff]; }
void wb(uint32_t a, uint8_t d) { bus.write_byte(a, d); }
uint16_t io_rw(uint32_t p) { return bus.io_rw(p); }
uint8_t io_rb(uint32_t p) { return bus.io_rb(p); }
void io_ww(uint32_t p, uint16_t d) { bus.io_ww(p, d); }
void io_wb(uint32_t p, uint8_t d) { bus.io_wb(p, d); }
}
// COVOUT=<prefix>: every instruction MAME's core ran and each way it went on (<prefix>.pcs / .flow, covpcs.py's form) -
// the translation's coverage made whole for this run
static long fb_ins, fb_hist[32]; static std::map<u32, long> fb_count; static bool fb_count_on;   // (FBCOUNT=<file>: each instruction the fallback ran, how often)   // instructions the fallback ran (not the placements' stepping), by 4,096 vblanks
static std::set<u32> cov_pcs; static std::set<uint64_t> cov_flow; static bool cov_on;
static void cov_note(u16 ps, u16 ip, u16 ps2, u16 ip2)
{
	if (!cov_on) return;
	u32 a = (u32)ps << 16 | ip, b = (u32)ps2 << 16 | ip2;
	cov_pcs.insert(a); cov_flow.insert((uint64_t)a << 32 | b);
}
static void cov_write(void)
{
	if (!cov_on) return;
	std::string pre = getenv("COVOUT");
	FILE *f = fopen((pre + ".pcs").c_str(), "w"); for (u32 a : cov_pcs) fprintf(f, "%04x:%04x\n", a >> 16, a & 0xffff); fclose(f);
	f = fopen((pre + ".flow").c_str(), "w"); for (uint64_t e : cov_flow) { u32 a = (u32)(e >> 32), b = (u32)e; fprintf(f, "%04x:%04x %04x:%04x\n", a >> 16, a & 0xffff, b >> 16, b & 0xffff); } fclose(f);
}
// a CALL (near, far, indirect) at PS:IP, after any prefixes
static bool is_call(u32 ps, u32 ip)
{
	u32 a = (ps << 4) + ip;
	for (int k = 0; k < 4; k++) {
		u8 op = bus.mem[(a + k) & 0xfffff];
		if (op == 0x26 || op == 0x2e || op == 0x36 || op == 0x3e) continue;
		if (op == 0xe8 || op == 0x9a) return true;
		if (op == 0xff) { u8 m = bus.mem[(a + k + 1) & 0xfffff]; return ((m >> 3) & 7) == 2 || ((m >> 3) & 7) == 3; }
		return false;
	}
	return false;
}
extern "C" {
extern "C" int v33_is_open(uint16_t, uint16_t);
extern "C" int v33_has_fn(uint16_t, uint16_t);
static std::set<u32> callees;
static struct CalleesOut { ~CalleesOut() { if (const char *f = getenv("CALLEES")) if (FILE *o = fopen(f, "w")) { for (u32 k : callees) fprintf(o, "%04x:%04x\n", k >> 16, k & 0xffff); fclose(o); } } } callees_out;
static u32 *fb_next;
void v33_fallback(uint32_t linear) {
	static const bool noopen_e = getenv("NOOPEN") != nullptr;
	(void)linear; n_fallback++;
	u16 cps = (u16)v33.s[PS], cip = v33.ip, fcps = cps, fcip = cip;

	// (FBFROM=<file>, docs/37: where each run on the core began - an instruction not reached from the one before it here)
	{ static std::map<u32, long> from; static u32 next = 0xffffffffu; static bool reg;
	  static const char *fbfrom_e = getenv("FBFROM");   // (docs/56: each getenv() read the whole environment - per instruction on the core)
	  if (fbfrom_e) { u32 k = (u32)cps << 16 | cip; if (k != next) from[k]++;
	    if (!reg) { reg = true; static struct O { std::map<u32, long> *m; ~O() { if (FILE *o = fopen(getenv("FBFROM"), "w")) { for (auto &e : *m) fprintf(o, "%04x:%04x %ld\n", e.first >> 16, e.first & 0xffff, e.second); fclose(o); } } } out{&from}; }
	    fb_next = &next; } }
	static std::set<u32> fb_seen;
	if (fb_seen.insert(linear).second && fb_seen.size() <= 40) fprintf(stderr, "ghost: on MAME's core: %05x (vblank %zu)\n", linear, n8);
	static const long stopfb_e = getenv("STOPFB") ? atol(getenv("STOPFB")) : -1;
	if (stopfb_e >= 0 && (long)n8 > stopfb_e) { fprintf(stderr, "ghost: stopped at %05x\n", linear); done = 1; v33_unwind = 1; return; }
	// a call made here runs on the core to its return: the subroutine's translation stores at its return only the
	// flags its known callers read, and this caller is not one of them (rt.h's rule for the Saturn too: v33c_step)
	// (docs/29) one instruction on the core; a call: into a subroutine the translation keeps every flag of at its
	// returns (xlat --open) or into code the translation lacks - back to the dispatcher (the translation runs the
	// first, this the second, an instruction a time); into any other subroutine of the translation - on the core to
	// its return, as before (CALLEES=<file> lists every subroutine called from here: the next --open list)
	bool call = is_call(v33.s[PS], v33.ip);
	u16 sp0 = (u16)v33.w[SP];
	long n = 0; bool whole = false;
	do {
		if (use_c) v33c_step(&v33);
		else {
			core->put_state(&v33);
			int prev = core->m_icount;
			(core->*nec_common_device::s_nec_instruction[core->fetchop()])();
			core->do_prefetch(prev);
			core->get_state(&v33);
		}
		n++; cov_note(cps, cip, (u16)v33.s[PS], v33.ip); if (fb_count_on) fb_count[(u32)cps << 16 | cip]++;
		cps = (u16)v33.s[PS]; cip = v33.ip;
		if (call && n == 1) { callees.insert((u32)cps << 16 | cip);
		                      whole = noopen_e || (v33_has_fn(cps, cip) && !v33_is_open(cps, cip)); }
	} while (whole && (int16_t)((u16)v33.w[SP] - sp0) < 0 && n < 2000000);
	if (n >= 100000) fprintf(stderr, "ghost: a call from %04x:%04x ran %ld instructions on MAME's core (vblank %zu)\n", fcps, fcip, n, n8);
	if (fb_next) *fb_next = (u32)(u16)v33.s[PS] << 16 | v33.ip;
	fb_ins += n; fb_hist[std::min<size_t>(n8 / 4096, 31)] += n;   // (the code the translation lacks, as the Saturn runs it)
}
// (V33C=1: the C core of nec_c.py - the Saturn's fallback - in place of MAME's C++ one, to check it)
uint8_t v33c_rb(uint32_t a) { return bus.read_byte(a); }
uint16_t v33c_rw(uint32_t a) { return bus.read_word_unaligned(a); }
void v33c_wb(uint32_t a, uint8_t d) { bus.write_byte(a, d); }
void v33c_ww(uint32_t a, uint16_t d) { bus.write_word_unaligned(a, d); }
uint8_t v33c_io_rb(uint32_t p) { return bus.io_rb(p); }
uint16_t v33c_io_rw(uint32_t p) { return bus.io_rw(p); }
void v33c_io_wb(uint32_t p, uint8_t d) { bus.io_wb(p, d); }
void v33c_io_ww(uint32_t p, uint16_t d) { bus.io_ww(p, d); }
}

// (XLAT_EACHK=1 builds, docs/32: one register + a byte's displacement passed 64 KB - where, how often)
static std::map<u32, long> eachk;
extern "C" void v33_eachk(uint32_t k) { eachk[k]++; }
static struct EachkOut { ~EachkOut() { long n = 0; for (auto &e : eachk) n += e.second; if (!eachk.empty() || getenv("EACHK")) { fprintf(stderr, "ghost: %ld address sums of a register and a byte passed 64 KB, at %zu instructions\n", n, eachk.size()); int k = 0; for (auto &e : eachk) if (k++ < 20) fprintf(stderr, "  %04x:%04x %ld\n", e.first >> 16, e.first & 0xffff, e.second); } } } eachk_out;
static bool place_regs;                  // (the interrupt given at MAME's very instruction: registers compared too)
static bool at_wait(const ev &e) { return e.m == 0x3000 && (e.d == 0x078c || e.d == 0x0792 || e.d == 0x070c || e.d == 0x0712); }
// the state at a vblank interrupt, as snaphash.c makes it from MAME's
static uint32_t crc_tab[256];
static uint32_t crc(const u8 *p, size_t n) { uint32_t c = 0xffffffffu; while (n--) c = crc_tab[(c ^ *p++) & 0xff] ^ (c >> 8); return ~c; }
static void snapshot(void)
{
	static u8 m[0x10000 + 0x10000 + 0x1000];
	memcpy(m, bus.mem + 0xe0000, 0x10000); memcpy(m + 0x10000, bus.mem + 0xd0000, 0x10000); memcpy(m + 0x20000, bus.mem + 0xf8000, 0x1000);
	u16 sp = (u16)(v33.w[SP] - 2);                  // (MAME's: after the flags are pushed)
	uint32_t top = (uint32_t)sp + 2, lo = top >= 0x800 ? top - 0x800 : 0; if (top > 0x10000) top = 0x10000;
	memset(m + lo, 0, top - lo);
	auto loop_ip = [](u16 ip) { return ip == 0x0792 ? (u16)0x078c : ip == 0x0712 ? (u16)0x070c : ip; };
	u16 r[13] = { (u16)v33.w[AW], (u16)v33.w[CW], (u16)v33.w[DW], (u16)v33.w[BW], sp, (u16)v33.w[BP], (u16)v33.w[IX], (u16)v33.w[IY],
		(u16)v33.s[DS1], (u16)v33.s[PS], (u16)v33.s[SS], (u16)v33.s[DS0], v33.ip };
	uint32_t c[33]; for (int i = 0; i < 33; i++) c[i] = crc(m + 0x1000 * i, 0x1000);
	if (irq_i >= msnap_n) return;
	const u8 *ms = &msnap[166 * irq_i];
	u16 mr[13]; memcpy(mr, ms + 8, 26); mr[12] = loop_ip(mr[12]); r[12] = loop_ip(r[12]); uint32_t mc[33]; memcpy(mc, ms + 34, 132);
	std::string what;
	if ((at_wait(mirq[irq_i]) || place_regs) && memcmp(r, mr, 26)) {
		static const char *const rn[13] = { "AW", "CW", "DW", "BW", "SP", "BP", "IX", "IY", "DS1", "PS", "SS", "DS0", "IP" };
		for (int i = 0; i < 13; i++) if (r[i] != mr[i]) { char b[48]; snprintf(b, sizeof b, " %s %04x/%04x", rn[i], r[i], mr[i]); what += b; }
	}
	int skip = at_wait(mirq[irq_i]) || place_regs ? -1 : (int)(v33.w[SP] >> 12);   // (MAME's place and the host's differ: the stack's page)
	for (int i = 0; i < 33; i++) if (c[i] != mc[i] && i != skip) { char b[32]; snprintf(b, sizeof b, " %s%x", i < 16 ? "E" : i < 32 ? "D" : "F8", i < 32 ? (i & 15) : 0); what += b; }
	static long run_bad;
	if (!what.empty()) { bad_snap++; if (++run_bad >= 200) { fprintf(stderr, "ghost: 200 vblanks in a row differ - stopped\n"); done = 1; v33_unwind = 1; } }
	else run_bad = 0;
	if (!what.empty() && bad_snap <= (getenv("SNAPV") ? atol(getenv("SNAPV")) : verbose)) {
		uint32_t mf; memcpy(&mf, ms + 4, 4);
		fprintf(stderr, "ghost: interrupt %zu (vblank %zu, MAME's frame %u, vector %d) differs:%s\n", irq_i, n8, mf, mirq[irq_i].p, what.c_str());
		if (getenv("DUMP") && (!getenv("DUMPAT") || (long)irq_i >= atol(getenv("DUMPAT")))) { FILE *f = fopen(getenv("DUMP"), "wb"); fwrite(m, 1, sizeof m, f); fclose(f); exit(1); }
	}
	if (getenv("STOPDIFF") && bad_snap >= atol(getenv("STOPDIFF"))) { done = 1; v33_unwind = 1; }
}

// the pokes of play_inputs.lua (made by MAME at a frame's end, before that frame's vblank interrupt)
static void pokes(u32 fr)
{
	if (fr <= 1200 || getenv("NOPOKE")) return;   // (NOPOKE=1: a log of another play, without play_inputs' cheats)
	{ static long pf = getenv("POKE_FROM") ? atol(getenv("POKE_FROM")) : 0; if ((long)fr <= pf) return; }   // (POKE_FROM=<frame>: play_late.lua's cheats begin after it - docs/56)
	if (getenv("ODDINV")) { bus.mem[0xe0000] |= 0x80; bus.mem[0xe2855] = 0x38; return; }   // (ODDINV=1: play_odd.lua ODD_INV=1's two pokes - docs/56)
	{ static long from = getenv("NOPOKE_FROM") ? atol(getenv("NOPOKE_FROM")) : 0; if (from && (long)fr >= from) return; }   // (NOPOKE_FROM=<frame>: the play's pokes end there - docs/37's logs)
	bus.mem[0xe229a] = 6; bus.mem[0xe286a] = 0x60; bus.mem[0xe27fd] = 0x80; if (!getenv("NOPOWER")) bus.mem[0xe2855] = 0x38;
	if (getenv("TWOPLAYER")) { bus.mem[0xe229b] = 6; bus.mem[0xe28ea] = 0x60; bus.mem[0xe287d] = 0x80; }   // (TWOPLAYER=1 with NOPOWER=1: g2p/play_2p.lua's pokes, docs/25)   // (NOPOWER=1: the run without MAXIMUM POWER, docs/25)
}

// where MAME took an interrupt: at a wait loop (the game build's way: the host gives it when the program waits there),
// or elsewhere - a vblank interrupt in the boot's ROM check or in a long scene change, a sound CPU's answer. For one of
// those the host leaves the translated code at its next interrupt point after the interrupt before (an "interrupt" that
// only goes back to the dispatcher) and MAME's core runs the program on, instruction by instruction, to MAME's place:
// its PS:IP with its registers (a vblank's snapshot; SP there is after the flags' push). The interrupt is given at that
// very instruction, and the dispatcher goes on from there (blocks, or the core to the next one).
static long placed, placed_exact, placed_late;
static int core_want, unwind_req;
static long force_lo = -1, force_hi = -1;      // (FORCECORE=a,b: interrupts a-b reached on MAME's core - to tell a
                                                // translation fault from the rest)
static bool want_place(void) { return irq_i < mirq.size() && (!at_wait(mirq[irq_i]) || ((long)irq_i >= force_lo && (long)irq_i <= force_hi)); }
extern "C" void v33_host_at(uint16_t ps, uint16_t ip)
{
	static long td = getenv("TRACEDISP") ? atol(getenv("TRACEDISP")) : -1; static int tn;
	if ((long)irq_i == td && tn++ < 400) fprintf(stderr, "at %04x:%04x flag %d IF %d uw %d want %d AW %04x CW %04x [0032] %02x%02x\n", ps, ip, v33_irq_flag, v33.IF, unwind_req, core_want, (unsigned)v33.w[AW], (unsigned)v33.w[CW], bus.mem[0xe0033], bus.mem[0xe0032]);
	if (core_want && !v33_irq_flag && !done) { v33_irq_flag = 1; unwind_req = 1; }
}
extern "C" int v33_host_step(void)
{
	if (!core_want || done) return 0;
	if (getenv("TRACEDISP") && (long)irq_i == atol(getenv("TRACEDISP"))) fprintf(stderr, "step from %04x:%04x\n", (unsigned)v33.s[PS], v33.ip);
	core_want = 0; unwind_req = 0; v33_irq_flag = 0;   // (a request to come back here not used yet: done with)
	const ev &e = mirq[irq_i];
	u16 mr[13] = {0}; bool snap = irq_i < msnap_n; if (snap) memcpy(mr, &msnap[166 * irq_i + 8], 26);
	if (!use_c) core->put_state(&v33);
	struct v33_state t = v33;
	bool found = false;
	for (long k = 0; k < 200000000; k++) {
		if (!use_c) core->get_state(&t);
		bool same = t.s[PS] == e.m && t.ip == e.d && (!snap || (u16)(t.w[SP] - 2) == mr[4]);
		for (int i = 0; same && snap && i < 8; i++) if (i != SP && (u16)t.w[i] != mr[i]) same = false;
		for (int i = 0; same && snap && i < 4; i++) if ((u16)t.s[i] != mr[8 + i]) same = false;
		// (and page E's first 4 KB - the game's own variables - as MAME's: the same registers at the same place can
		// come earlier, in another frame, where only memory tells them apart)
		if (same && snap) { uint32_t c0; memcpy(&c0, &msnap[166 * irq_i + 34], 4); if (crc(bus.mem + 0xe0000, 0x1000) != c0) same = false; }
		if (same) { found = true; break; }
		u16 cps = (u16)t.s[PS], cip = t.ip;
		if (use_c) { v33c_step(&t); cov_note(cps, cip, (u16)t.s[PS], t.ip); }
		else {
			int prev = core->m_icount;
			(core->*nec_common_device::s_nec_instruction[core->fetchop()])();
			core->do_prefetch(prev);
			if (cov_on) { core->get_state(&t); cov_note(cps, cip, (u16)t.s[PS], t.ip); }
		}
		n_fallback++;
	}
	if (use_c) v33 = t; else core->get_state(&v33);
	placed++; if (found) placed_exact++;
	else if (placed - placed_exact <= verbose) fprintf(stderr, "ghost: interrupt %zu (vector %d, MAME's frame %u at %04x:%04x): MAME's place not found\n", irq_i, e.p, e.fr, e.m, e.d);
	place_regs = found;
	board.pending = e.p - board.pic_base; v33_irq_flag = 1;
	v33_irq();
	return 1;
}
static long idle_spins, model_off;
extern "C" void v33_idle(void)
{
	{ static long td = getenv("TRACEDISP") ? atol(getenv("TRACEDISP")) : -1; static int tn;
	  if ((long)irq_i == td && tn++ < 50) fprintf(stderr, "idle %04x flag %d IF %d uw %d want %d [0032] %02x%02x\n", v33.ip, v33_irq_flag, v33.IF, unwind_req, core_want, bus.mem[0xe0033], bus.mem[0xe0032]); }
	if (v33_irq_flag || done) return;
	// the wait loops (xlat.py --idle): 3000:078C waits while the word at E0032 is 2 or more (the main loop a frame
	// ahead), 3000:070C while it is not 0 (every frame shown)
	unsigned w32 = bus.mem[0xe0032] | bus.mem[0xe0033] << 8;
	if (v33.ip == 0x078c ? w32 < 2 : v33.ip == 0x070c ? w32 == 0 : 1) return;
	if (irq_i >= mirq.size()) { done = 1; v33_unwind = 1; return; }
	if (want_place()) {           // (MAME's place not reached before a wait: given here)
		core_want = 0; board.pending = mirq[irq_i].p - board.pic_base; v33_irq_flag = 1; placed_late++;
		if (placed_late <= verbose) fprintf(stderr, "ghost: interrupt %zu (vector %d, MAME's frame %u at %04x:%04x) given at the wait\n", irq_i, mirq[irq_i].p, mirq[irq_i].fr, mirq[irq_i].m, mirq[irq_i].d);
		return;
	}
	// (MAME's next interrupt is given, so the run keeps with MAME's; what the board model would give is counted)
	int mw = m92m_wait(&board);
	if (!mw) board.pending = -1;
	const ev &e = mirq[irq_i];
	int ir = e.p - board.pic_base;
	if (board.pending != ir && model_off++ < verbose) fprintf(stderr, "ghost: interrupt %zu: the board model gives IR%d, MAME IR%d (its frame %u, line %u)\n", irq_i, board.pending, ir, e.fr, e.line);
	board.pending = ir; v33_irq_flag = 1; idle_spins = 0;
}
extern "C" int v33_irq_vector(void)
{
	v33_irq_flag = 0;
	if (unwind_req) { unwind_req = 0; return -1; }
	const ev &e = mirq[irq_i];
	int vec = m92m_vector(&board);
	if (e.p != vec && bad_irq++ < verbose)
		fprintf(stderr, "ghost: interrupt %zu: vector %d, MAME's %d (its frame %u, line %u; returning to %04x:%04x)\n", irq_i, vec, e.p, e.fr, e.line, e.m, e.d);
	static long tr_from = getenv("TRACEIRQ") ? atol(getenv("TRACEIRQ")) : -1;
	if (tr_from >= 0 && (long)irq_i >= tr_from && (long)irq_i < tr_from + 40)
		fprintf(stderr, "irq %zu: vec %d (MAME %d at %04x:%04x fr %u line %u) host at %04x:%04x raster %d line %d\n", irq_i, vec, e.p, e.m, e.d, e.fr, e.line, v33.s[PS], v33.ip, board.raster, board.line);
	if (vec != 8 && place_regs) snapshot();      // (a sound interrupt given at MAME's very instruction: its state too)
	if (vec == 8) {   // (GLOGIC=<file>: the game's own frames - a vblank that finds the word at E0032 above 0 shows a new one, docs/32 - by 64 vblanks)
		static long gl, gl64; static FILE *gf = getenv("GLOGIC") ? fopen(getenv("GLOGIC"), "w") : nullptr;
		if ((int16_t)(bus.mem[0xe0032] | bus.mem[0xe0033] << 8) > 0) { gl++; gl64++; }
		if (gf && (n8 & 63) == 63) { fprintf(gf, "%zu %ld %ld\n", n8 + 1, gl64, gl); fflush(gf); gl64 = 0; }
	}
	if (vec == 8) { pokes(e.fr); snapshot(); n8++; if (n8 >= m8_total || (getenv("STOPAT") && (long)n8 >= atol(getenv("STOPAT")))) { done = 1; v33_unwind = 1; }   /* (MAME's last vblank: its run ends in that frame) */ static long prog = getenv("PROGRESS") ? atol(getenv("PROGRESS")) : 0; if (prog > 0 && n8 % (prog > 1 ? prog : 4096) == 0) fprintf(stderr, "ghost: vblank %zu\n", n8); }
	place_regs = false;
	irq_i++;
	if (want_place()) core_want = 1;      // (the next one is MAME's place: from here the core)
	return vec;
}
static int stop_fn(void) { return done; }

int main(int argc, char **argv)
{
	if (argc < 3) { fprintf(stderr, "usage: ghost <rom folder> <gamelog folder>\n"); return 2; }
	if (getenv("VERBOSE")) verbose = atoi(getenv("VERBOSE"));
	use_c = getenv("V33C") != nullptr;
	cov_on = getenv("COVOUT") != nullptr;
	fb_count_on = getenv("FBCOUNT") != nullptr;
	if (getenv("FORCECORE")) sscanf(getenv("FORCECORE"), "%ld,%ld", &force_lo, &force_hi);
	for (uint32_t i = 0; i < 256; i++) { uint32_t c = i; for (int k = 0; k < 8; k++) c = (c >> 1) ^ (c & 1 ? 0xedb88320u : 0); crc_tab[i] = c; }
	std::string R = argv[1], G = argv[2];
	memset(bus.mem, 0xff, sizeof bus.mem);
	auto h0 = load(R + "/rtl_-h0-c.ic28"), l0 = load(R + "/rtl_-l0-c.ic25"), h1 = load(R + "/rtl_-h1-.ic27"), l1 = load(R + "/rtl_-l1-.ic26");
	for (int i = 0; i < 0x40000; i++) { bus.mem[2 * i] = l0[i]; bus.mem[2 * i + 1] = h0[i]; }
	for (int i = 0; i < 0x20000; i++) { bus.mem[0x80000 + 2 * i] = l1[i]; bus.mem[0x80001 + 2 * i] = h1[i]; }
	memcpy(bus.mem + 0xffff0, bus.mem + 0x7fff0, 16);
	memset(bus.mem + 0xd0000, 0, 0x20000); memset(bus.mem + 0xf8000, 0, 0x1000);   // (MAME's RAM starts zeroed)
	// MAME's log: the interrupts (less the program's own reads of the vector table: its ROM check at frame 245),
	// the reads and writes of each port, the snapshots (the same, less those)
	auto evb = load(G + "/ev.bin");
	msnap = load(G + "/snap_mame.bin");
	std::vector<u8> keep; size_t k8 = 0;
	std::set<u32> fake_fr;            // (frames where the program read the whole table: a read of vector 9 there - IR1 is masked)
	for (size_t i = 0; i + 12 <= evb.size(); i += 12) if (evb[i] == 2 && evb[i + 1] == 9) { u32 f; memcpy(&f, &evb[i + 8], 4); fake_fr.insert(f); }
	for (size_t i = 0; i + 12 <= evb.size(); i += 12) {
		ev e; e.k = evb[i]; e.p = evb[i + 1]; memcpy(&e.d, &evb[i + 2], 2); memcpy(&e.m, &evb[i + 4], 2); memcpy(&e.line, &evb[i + 6], 2); memcpy(&e.fr, &evb[i + 8], 4);
		if (e.k == 0) rq[e.p >> 1].push_back({e.d, e.m});
		else if (e.k == 1) wq[e.p >> 1].push_back({e.d, (u32)e.m << 16 | (e.fr & 0xffff)});
		else if (e.k == 2) {
			bool fake = fake_fr.count(e.fr) != 0;
			if (!fake && 166 * (k8 + 1) <= msnap.size()) keep.insert(keep.end(), msnap.begin() + 166 * k8, msnap.begin() + 166 * (k8 + 1));
			k8++;
			if (!fake) mirq.push_back(e);
		}
	}
	msnap = keep; msnap_n = msnap.size() / 166;
	size_t m8 = 0; for (auto &e : mirq) m8 += e.p == 8;
	m8_total = m8;
	fprintf(stderr, "ghost: MAME's run: %zu interrupts (%zu vblank), %zu snapshots\n", mirq.size(), m8, msnap_n);
	core = new nec_common_device(&bus);
	m92m_reset(&board);
	core->reset(); core->get_state(&v33);
	v33_tables();
	if (want_place()) core_want = 1;
	v33_idle_ps = 0x3000; v33_idle_ip = 0x078c; v33_idle_ip2 = 0x070c;
	v33_run(stop_fn);
	cov_write();
	if (fb_count_on) { FILE *f = fopen(getenv("FBCOUNT"), "w"); for (auto &c : fb_count) fprintf(f, "%04x:%04x %ld\n", c.first >> 16, c.first & 0xffff, c.second); fclose(f); }
	fprintf(stderr, "ghost: the fallback ran %ld instructions; by 4,096 vblanks:", fb_ins); for (int i = 0; i < 17; i++) fprintf(stderr, " %ld", fb_hist[i]); fprintf(stderr, "\n");
	size_t lr = 0, lw = 0; for (int i = 0; i < 128; i++) { lr += rq[i].size(); lw += wq[i].size(); }
	printf("ghost: %zu of %zu interrupts (%zu vblank; %ld placed as MAME's - %ld at its very instruction -, %ld at a wait instead), %ld vectors off (the board model: %ld, its sound answers %ld), %ld states off, reads off %ld (short %ld, %zu left), writes off %ld (%zu left), %ld instructions on MAME's core\n",
	       irq_i, mirq.size(), n8, placed, placed_exact, placed_late, bad_irq, model_off, model_snd_off, bad_snap, bad_rd, rd_short, lr, bad_wr, lw, n_fallback);
	return bad_irq || bad_snap || bad_rd || bad_wr;
}
