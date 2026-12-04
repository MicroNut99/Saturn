// xcheck.cpp - the translated instructions (xlat.py's C) checked against MAME, instruction for instruction, on a window
// captured from MAME (tools/m1/capture.lua): every register before every instruction, every I/O access, the memory at
// the end. Each instruction runs as its translated function; one the translator left out runs on MAME's core
// (v33.h). The interrupts are entered where MAME's trace took them, by MAME's core.
//   xcheck <rom folder> <capture folder>
// R-Type Leo Saturn, docs/03.
#include "v33.h"
#include <string>
#include <vector>
#include <unordered_map>
#include <cstdlib>
#include <map>
#include "sh2sim.h"

extern "C" {
#include "rt.h"
struct v33_state v33;
uint8_t v33_parity_init[256];
struct v33_ins { uint16_t ps, ip; void (*f)(void); };
extern const struct v33_ins v33_ins[];
extern const int v33_n_ins;
struct v33_blk { uint16_t ps, ip, n, irq_ok, live; void (*f)(void); };
extern const struct v33_blk v33_blk[] __attribute__((weak));
extern const int v33_n_blk __attribute__((weak));
}
const uint8_t *v33_parity_p;
extern "C" const uint8_t v33_parity[256] = {
#define P2(n) n, n ^ 1, n ^ 1, n
#define P4(n) P2(n), P2(n ^ 1), P2(n ^ 1), P2(n)
#define P6(n) P4(n), P4(n ^ 1), P4(n ^ 1), P4(n)
	P6(1), P6(0), P6(0), P6(1)
};

static std::vector<u8> load(const std::string &p, size_t need = 0)
{
	FILE *f = fopen(p.c_str(), "rb");
	if (!f) { fprintf(stderr, "xcheck: no %s\n", p.c_str()); exit(2); }
	std::vector<u8> v; u8 b[65536]; size_t n;
	while ((n = fread(b, 1, sizeof b, f)) > 0) v.insert(v.end(), b, b + n);
	fclose(f);
	if (need && v.size() != need) { fprintf(stderr, "xcheck: %s is %zu bytes, not %zu\n", p.c_str(), v.size(), need); exit(2); }
	return v;
}

struct io_ev { char k; unsigned port, mask, data; };
struct m92_bus : v33_bus {
	u8 mem[0x100000];
	std::vector<io_ev> io; size_t io_i = 0;
	long bad_io = 0;
	int vector = -1;
	u8 read_byte(offs_t a) override { return mem[a & 0xfffff]; }
	void write_byte(offs_t a, u8 d) override { a &= 0xfffff; if (a < 0xc0000 || a >= 0xffff0) return; mem[a] = d; }
	const io_ev *next(char k, unsigned port) {
		while (io_i < io.size() && io[io_i].k == 'F') io_i++;
		if (io_i >= io.size()) { if (bad_io++ < 10) fprintf(stderr, "xcheck: %c %02x past the log's end\n", k, port); return nullptr; }
		const io_ev *e = &io[io_i++];
		if (e->k != k || e->port != (port & ~1u)) { if (bad_io++ < 10) fprintf(stderr, "xcheck: I/O %c %02x, MAME's %c %02x\n", k, port, e->k, e->port); }
		return e;
	}
	u16 io_rw(offs_t a) override { const io_ev *e = next('R', a); return e ? e->data : 0xffff; }
	u8 io_rb(offs_t a) override { const io_ev *e = next('R', a); return e ? ((a & 1) ? e->data >> 8 : e->data & 0xff) : 0xff; }
	void io_ww(offs_t a, u16 d) override { const io_ev *e = next('W', a); if (e && (e->data & e->mask) != (d & e->mask) && bad_io++ < 10) fprintf(stderr, "xcheck: OUT %02x,%04x, MAME's %04x\n", a, d, e->data); }
	void io_wb(offs_t a, u8 d) override { const io_ev *e = next('W', a); unsigned v = (a & 1) ? d << 8 : d; if (e && (e->data & e->mask) != (v & e->mask) && bad_io++ < 10) fprintf(stderr, "xcheck: OUT %02x,%02x, MAME's %04x\n", a, d, e->data); }
	int irq_vector() override { return vector; }
};
static m92_bus bus;
static nec_common_device *core;
static long n_fallback = 0;

extern "C" {
uint8_t rb(uint32_t a) { return bus.read_byte(a); }
void wb(uint32_t a, uint8_t d) { bus.write_byte(a, d); }
uint16_t io_rw(uint32_t p) { return bus.io_rw(p); }
uint8_t io_rb(uint32_t p) { return bus.io_rb(p); }
void io_ww(uint32_t p, uint16_t d) { bus.io_ww(p, d); }
void io_wb(uint32_t p, uint8_t d) { bus.io_wb(p, d); }
}
// the state between the translated code's struct and MAME's core
static void to_core() { core->put_state(&v33); }
static void from_core() { core->get_state(&v33); }
extern "C" void v33_fallback(uint32_t linear) {
	(void)linear; n_fallback++;
	to_core();
	int prev = core->m_icount;
	(core->*nec_common_device::s_nec_instruction[core->fetchop()])();
	core->do_prefetch(prev);
	from_core();
}

// SH=<dir with gen_sh.bin / gen_sh.sym> (tools/v33/sh_build.sh): the blocks run as the SH-2 build, on sh2sim
static sh2sim sh;
static std::vector<uint8_t> shmem;                      // 0x06000000.. : the program, its data, its stack
static const uint32_t SH_BASE = 0x06000000, SH_SIZE = 0x400000, V33_AT = 0x02000000;
static std::map<std::string, uint32_t> shsym;
static uint32_t sh_v33, sh_page;
static uint64_t sh_ins_blocks = 0, sh_mem_blocks = 0;
static uint8_t sh_rd8(uint32_t a) {
	if (a - SH_BASE < SH_SIZE) return shmem[a - SH_BASE];
	if (a - V33_AT < 0x100000) return bus.mem[(a - V33_AT) ^ 1];    // (rt.h: the bytes of each word swapped)
	fprintf(stderr, "xcheck: the SH-2 read %08x (PC %08x)\n", a, sh.PC); exit(3);
}
static void sh_wr8(uint32_t a, uint8_t v) {
	if (a - SH_BASE < SH_SIZE) { shmem[a - SH_BASE] = v; return; }
	if (a - V33_AT < 0x100000) { bus.write_byte((a - V33_AT) ^ 1, v); return; }
	fprintf(stderr, "xcheck: the SH-2 wrote %08x (PC %08x)\n", a, sh.PC); exit(3);
}
static void put16(uint32_t a, uint16_t v) { sh_wr8(a, v >> 8); sh_wr8(a + 1, (uint8_t)v); }
static void put32(uint32_t a, uint32_t v) { put16(a, v >> 16); put16(a + 2, (uint16_t)v); }
static uint16_t get16(uint32_t a) { return (uint16_t)(sh_rd8(a) << 8 | sh_rd8(a + 1)); }
static uint32_t get32(uint32_t a) { return (uint32_t)get16(a) << 16 | get16(a + 2); }
static void state_to_sh() {          // the host's struct -> the SH-2's (big-endian, the same layout: v33state.h)
	uint32_t b = sh_v33;
	for (int i = 0; i < 8; i++) put16(b + 2 * i, v33.w[i]);
	for (int i = 0; i < 4; i++) put16(b + 16 + 2 * i, v33.s[i]);
	put16(b + 24, v33.ip); put32(b + 28, (uint32_t)v33.SignVal); put32(b + 32, v33.AuxVal); put32(b + 36, v33.OverVal);
	put32(b + 40, v33.ZeroVal); put32(b + 44, v33.CarryVal); put32(b + 48, v33.ParityVal);
	sh_wr8(b + 52, v33.TF); sh_wr8(b + 53, v33.IF); sh_wr8(b + 54, v33.DF); sh_wr8(b + 55, v33.MF); sh_wr8(b + 56, v33.no_int);
}
static void state_from_sh() {
	uint32_t b = sh_v33;
	for (int i = 0; i < 8; i++) v33.w[i] = get16(b + 2 * i);
	for (int i = 0; i < 4; i++) v33.s[i] = get16(b + 16 + 2 * i);
	v33.ip = get16(b + 24); v33.SignVal = (int32_t)get32(b + 28); v33.AuxVal = get32(b + 32); v33.OverVal = get32(b + 36);
	v33.ZeroVal = get32(b + 40); v33.CarryVal = get32(b + 44); v33.ParityVal = get32(b + 48);
	v33.TF = sh_rd8(b + 52); v33.IF = sh_rd8(b + 53); v33.DF = sh_rd8(b + 54); v33.MF = sh_rd8(b + 55); v33.no_int = sh_rd8(b + 56);
}
static void sh_trap(int n) {
	uint32_t a = sh.R[4], d = sh.R[5];
	switch (n) {
	case 1: bus.write_byte(a, (uint8_t)d); break;
	case 2: sh.R[0] = bus.io_rw(a); break;
	case 3: sh.R[0] = bus.io_rb(a); break;
	case 4: bus.io_ww(a, (uint16_t)d); break;
	case 5: bus.io_wb(a, (uint8_t)d); break;
	case 6: state_from_sh(); v33_fallback(a); state_to_sh(); break;
	default: fprintf(stderr, "xcheck: TRAPA #%d\n", n); exit(3);
	}
}
static bool sh_load(const std::string &d) {
	auto bin = load(d + "/gen_sh.bin");
	shmem.assign(SH_SIZE, 0);
	memcpy(shmem.data() + 0x4000, bin.data(), bin.size());
	FILE *f = fopen((d + "/gen_sh.sym").c_str(), "r"); char line[256];
	while (fgets(line, sizeof line, f)) { unsigned a; char t, nm[200]; if (sscanf(line, "%x %c %199s", &a, &t, nm) == 3) shsym[nm] = a; }
	fclose(f);
	sh_v33 = shsym["_v33"]; sh_page = shsym["_v33_mem"];
	put32(sh_page, V33_AT);
	sh.rd8 = sh_rd8; sh.wr8 = sh_wr8; sh.trap = sh_trap;
	memset(sh.R, 0, sizeof sh.R); sh.R[15] = SH_BASE + SH_SIZE - 16; sh.SR = 0xf0; sh.GBR = sh.VBR = sh.MACH = sh.MACL = 0;
	return sh_v33 && sh_page;
}
static uint32_t sh_addr_of(uint16_t ps, uint16_t ip) {
	char nm[64]; snprintf(nm, sizeof nm, "_B_%05x_%04x", ((ps << 4) + ip) & 0xfffff, ps);
	auto it = shsym.find(nm); return it == shsym.end() ? 0 : it->second;
}

int main(int argc, char **argv)
{
	if (argc < 3) { fprintf(stderr, "usage: xcheck <rom folder> <capture folder>\n"); return 2; }
	std::string R = argv[1], C = argv[2];
	memset(bus.mem, 0xff, sizeof bus.mem);
	auto h0 = load(R + "/rtl_-h0-c.ic28", 0x40000), l0 = load(R + "/rtl_-l0-c.ic25", 0x40000);
	auto h1 = load(R + "/rtl_-h1-.ic27", 0x20000), l1 = load(R + "/rtl_-l1-.ic26", 0x20000);
	for (int i = 0; i < 0x40000; i++) { bus.mem[2 * i] = l0[i]; bus.mem[2 * i + 1] = h0[i]; }
	for (int i = 0; i < 0x20000; i++) { bus.mem[0x80000 + 2 * i] = l1[i]; bus.mem[0x80001 + 2 * i] = h1[i]; }
	memcpy(bus.mem + 0xffff0, bus.mem + 0x7fff0, 16);
	auto st = load(C + "/state.bin", 0x21000);
	memcpy(bus.mem + 0xd0000, st.data(), 0x20000); memcpy(bus.mem + 0xf8000, st.data() + 0x20000, 0x1000);
	{ FILE *f = fopen((C + "/io.txt").c_str(), "r"); char k; unsigned a, b, c; char line[128];
	  while (fgets(line, sizeof line, f)) {
		if (line[0] == 'F') { bus.io.push_back({'F', 0, 0, 0}); continue; }
		if (sscanf(line, "%c %x %x %x", &k, &a, &b, &c) == 4) bus.io.push_back({k, a, b, c});
	  } fclose(f); }
	core = new nec_common_device(&bus);
	{ FILE *f = fopen((C + "/regs.txt").c_str(), "r"); char n[8]; unsigned v;
	  while (fscanf(f, "%7s %x", n, &v) == 2) {
		std::string s = n;
		if (s == "AW") m_w[AW] = v; else if (s == "CW") m_w[CW] = v; else if (s == "DW") m_w[DW] = v; else if (s == "BW") m_w[BW] = v;
		else if (s == "SP") m_w[SP] = v; else if (s == "BP") m_w[BP] = v; else if (s == "IX") m_w[IX] = v; else if (s == "IY") m_w[IY] = v;
		else if (s == "DS1") m_s[DS1] = v; else if (s == "PS") m_s[PS] = v; else if (s == "SS") m_s[SS] = v; else if (s == "DS0") m_s[DS0] = v;
		else if (s == "PC") m_ip = v; else if (s == "PSW") v33_set_psw(v);
	  } fclose(f); }
	std::unordered_map<uint32_t, void (*)(void)> fn;
	for (int i = 0; i < v33_n_ins; i++) fn[(uint32_t)v33_ins[i].ps << 16 | v33_ins[i].ip] = v33_ins[i].f;
	// the trace: each instruction's registers before it, and whether MAME took an interrupt just before it
	struct rec { bool irq; unsigned r[13], pc; };
	std::vector<rec> tr;
	{ FILE *t = fopen((C + "/trace.txt").c_str(), "r"); char line[512]; bool irq = false;
	  while (fgets(line, sizeof line, t)) {
		if (strstr(line, "(interrupted at")) { irq = true; continue; }
		rec x; x.irq = irq;
		if (sscanf(line, "%x %x %x %x %x %x %x %x %x %x %x %x %x %x:", &x.r[0], &x.r[1], &x.r[2], &x.r[3], &x.r[4], &x.r[5], &x.r[6], &x.r[7], &x.r[8], &x.r[9], &x.r[10], &x.r[11], &x.r[12], &x.pc) != 14) continue;
		tr.push_back(x); irq = false;
	  } fclose(t); }
	// BLOCKS=1: a block where one starts and MAME took no interrupt inside it (checked at its end), else one instruction
	bool use_blk = getenv("BLOCKS") && v33_blk;
	std::unordered_map<uint32_t, const struct v33_blk *> bl;
	std::unordered_map<const struct v33_blk *, long> blk_count;      // BLKCOUNT=<file>: how often each block ran
	std::unordered_map<const struct v33_blk *, uint64_t> blk_sh;     // (SH=1) the SH-2 instructions each block took
	bool use_sh = use_blk && getenv("SH");
	if (use_sh && !sh_load(getenv("SH"))) { fprintf(stderr, "xcheck: no SH-2 build in %s\n", getenv("SH")); return 2; }
	if (use_blk) for (int i = 0; i < v33_n_blk; i++) bl[(uint32_t)v33_blk[i].ps << 16 | v33_blk[i].ip] = &v33_blk[i];
	long n = 0, bad = 0, irqs = 0, missing = 0, nblk = 0, nblk_ins = 0;
	bool last_was_ins = true;
	static const char *rn[13] = {"AW","BW","CW","DW","SP","BP","IX","IY","DS0","DS1","SS","PS","PSW"};
	for (size_t k = 0; k < tr.size(); ) {
		const rec &x = tr[k];
		const unsigned *r = x.r; unsigned pc = x.pc;
		// with blocks: a flag the code here does not need (dead: written before it is read) may differ; it takes MAME's
		// value (any value is right there), so an interrupt's push of the flags writes what MAME's did
		unsigned live = 0x0fd5;
		if (use_blk) {
			auto b = bl.find((uint32_t)m_s[PS] << 16 | m_ip);
			if (b != bl.end()) live = b->second->live | ~0x08d5u;
		}
		{ unsigned want = (v33_psw() & live) | (r[12] & ~live & 0x08d5u); v33_set_psw(want); }
		if (x.irq) {
			bus.vector = -1;
			for (int v = 0; v < 256; v++) {
				unsigned off = bus.mem[v * 4] | bus.mem[v * 4 + 1] << 8, seg = bus.mem[v * 4 + 2] | bus.mem[v * 4 + 3] << 8;
				if (((seg << 4) + off) == pc) { bus.vector = v; break; }
			}
			to_core(); core->set_int_line(ASSERT_LINE); core->external_int(); from_core();
			irqs++;
		}
		unsigned ours[13] = { m_w[AW], m_w[BW], m_w[CW], m_w[DW], m_w[SP], m_w[BP], m_w[IX], m_w[IY], m_s[DS0], m_s[DS1], m_s[SS], m_s[PS], v33_psw() };
		unsigned our_pc = ((unsigned)m_s[PS] << 4) + m_ip;
		bool same = our_pc == pc;
		for (int i = 0; i < 13; i++) if (ours[i] != r[i]) same = false;
		if (!same) {
			if (bad++ < 8) {
				fprintf(stderr, "xcheck: before instruction %zu at MAME's %05x (ours %05x):", k, pc, our_pc);
				for (int i = 0; i < 13; i++) if (ours[i] != r[i]) fprintf(stderr, " %s %04X/%04X", rn[i], ours[i], r[i]);
				fprintf(stderr, "\n");
			}
			if (bad == 8) { fprintf(stderr, "xcheck: stopped\n"); break; }
			m_w[AW] = r[0]; m_w[BW] = r[1]; m_w[CW] = r[2]; m_w[DW] = r[3]; m_w[SP] = r[4]; m_w[BP] = r[5]; m_w[IX] = r[6]; m_w[IY] = r[7];
			m_s[DS0] = r[8]; m_s[DS1] = r[9]; m_s[SS] = r[10]; m_s[PS] = r[11]; v33_set_psw(r[12]); m_ip = pc - (r[11] << 4);
		}
		if (m_no_interrupt) m_no_interrupt--;
		uint32_t key = (uint32_t)m_s[PS] << 16 | m_ip;
		if (use_blk) {
			auto b = bl.find(key);
			if (b != bl.end()) {
				unsigned nn = b->second->n; bool clean = k + nn <= tr.size();
				for (unsigned j = 1; clean && j < nn; j++) if (tr[k + j].irq) clean = false;
				if (clean) {
					if (use_sh) {
						uint32_t fa = sh_addr_of(b->second->ps, b->second->ip);
						uint64_t i0 = sh.n_ins, m0 = sh.n_mem;
						state_to_sh(); sh.call(fa); state_from_sh();
						sh_ins_blocks += sh.n_ins - i0; sh_mem_blocks += sh.n_mem - m0;
						blk_sh[b->second] += sh.n_ins - i0;
					} else b->second->f();
					k += nn; n += nn; nblk++; nblk_ins += nn; blk_count[b->second]++; last_was_ins = false; continue; }
			}
		}
		auto it = fn.find(key);
		if (it != fn.end()) it->second();
		else { missing++; v33_fallback(our_pc); }
		n++; k++; last_was_ins = true;
	}

	long frames = 0; for (auto &e : bus.io) if (e.k == 'F') frames++;
	if (getenv("BLKCOUNT")) {
		FILE *f = fopen(getenv("BLKCOUNT"), "w");
		fprintf(f, "frames %ld\n", frames);
		for (auto &c : blk_count) fprintf(f, "%04x:%04x %d %ld %llu\n", c.first->ps, c.first->ip, c.first->n, c.second, (unsigned long long)blk_sh[c.first]);
		fclose(f);
	}
	auto last = load(C + "/mem_" + std::to_string(frames) + ".bin", 0x21000);
	long diff = 0; unsigned first = 0;
	for (int i = 0; i < 0x20000; i++) if (bus.mem[0xd0000 + i] != last[i]) { if (!diff++) first = 0xd0000 + i; }
	for (int i = 0; i < 0x1000; i++) if (bus.mem[0xf8000 + i] != last[0x20000 + i]) { if (!diff++) first = 0xf8000 + i; }
	printf("xcheck: %ld instructions (%ld in %ld blocks; %ld not translated, %ld not in the list: MAME's core), %ld interrupts, %ld registers off, %ld I/O off, "
	       "memory after %ld frames: %ld bytes off", n, nblk_ins, nblk, n_fallback - missing, missing, irqs, bad, bus.bad_io, frames, diff);
	if (diff) printf(" (the first at %05x)", first);
	printf("\n");
	if (use_sh) printf("xcheck: the SH-2 ran the blocks in %llu instructions (%llu memory accesses), %.1f a V33 instruction\n",
	                   (unsigned long long)sh_ins_blocks, (unsigned long long)sh_mem_blocks, (double)sh_ins_blocks / std::max<long>(nblk_ins, 1));
	return (bad || bus.bad_io || diff) ? 1 : 0;
}
