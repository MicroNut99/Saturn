// lock.cpp - runs the V33 (v33.h: MAME's nec core) on a window captured from MAME (tools/m1/capture.lua) and checks it
// instruction for instruction: every register before every instruction, every I/O access, and the memory at the end.
// The interrupts come where MAME's trace says it took them; the I/O reads return what MAME's did.
//   lock <rom folder> <capture folder>
// R-Type Leo Saturn, docs/03.
#include "v33.h"
#include <string>
#include <vector>
#include <cstdlib>

static std::vector<u8> load(const std::string &p, size_t need = 0)
{
	FILE *f = fopen(p.c_str(), "rb");
	if (!f) { fprintf(stderr, "lock: no %s\n", p.c_str()); exit(2); }
	std::vector<u8> v; u8 b[65536]; size_t n;
	while ((n = fread(b, 1, sizeof b, f)) > 0) v.insert(v.end(), b, b + n);
	fclose(f);
	if (need && v.size() != need) { fprintf(stderr, "lock: %s is %zu bytes, not %zu\n", p.c_str(), v.size(), need); exit(2); }
	return v;
}

struct io_ev { char k; unsigned port, mask, data; };

struct m92_bus : v33_bus {
	u8 mem[0x100000];
	std::vector<io_ev> io; size_t io_i = 0;
	long bad_io = 0, odd = 0;
	int vector = -1;
	u8 read_byte(offs_t a) override { a &= 0xfffff; return mem[a]; }
	void write_byte(offs_t a, u8 d) override {
		a &= 0xfffff;
		if (a < 0xc0000 || a >= 0xffff0) { if (odd++ < 10) fprintf(stderr, "lock: a write to ROM %05x\n", a); return; }
		if ((a >= 0xc0000 && a < 0xd0000) || (a >= 0xf0000 && a < 0xf8000) || (a >= 0xf9800 && a < 0xffff0 && a >= 0xfa000)) {
			if (odd++ < 10) fprintf(stderr, "lock: a write to %05x (nothing there?)\n", a);
		}
		mem[a] = d;
	}
	const io_ev *next(char k, unsigned port) {
		while (io_i < io.size() && io[io_i].k == 'F') io_i++;
		if (io_i >= io.size()) { if (bad_io++ < 10) fprintf(stderr, "lock: %c %02x past the log's end\n", k, port); return nullptr; }
		const io_ev *e = &io[io_i++];
		if (e->k != k || e->port != (port & ~1u)) { if (bad_io++ < 10) fprintf(stderr, "lock: I/O %c %02x, MAME's %c %02x\n", k, port, e->k, e->port); }
		return e;
	}
	u16 io_rw(offs_t a) override { const io_ev *e = next('R', a); return e ? e->data : 0xffff; }
	u8 io_rb(offs_t a) override { const io_ev *e = next('R', a); return e ? ((a & 1) ? e->data >> 8 : e->data & 0xff) : 0xff; }
	void io_ww(offs_t a, u16 d) override { const io_ev *e = next('W', a); if (e && (e->data & e->mask) != (d & e->mask) && bad_io++ < 10) fprintf(stderr, "lock: OUT %02x,%04x, MAME's %04x\n", a, d, e->data); }
	void io_wb(offs_t a, u8 d) override { const io_ev *e = next('W', a); unsigned v = (a & 1) ? d << 8 : d; if (e && (e->data & e->mask) != (v & e->mask) && bad_io++ < 10) fprintf(stderr, "lock: OUT %02x,%02x, MAME's %04x\n", a, d, e->data); }
	int irq_vector() override { return vector; }
};

int main(int argc, char **argv)
{
	if (argc < 3) { fprintf(stderr, "usage: lock <rom folder> <capture folder>\n"); return 2; }
	std::string R = argv[1], C = argv[2];
	static m92_bus bus;
	memset(bus.mem, 0xff, sizeof bus.mem);
	auto h0 = load(R + "/rtl_-h0-c.ic28", 0x40000), l0 = load(R + "/rtl_-l0-c.ic25", 0x40000);
	auto h1 = load(R + "/rtl_-h1-.ic27", 0x20000), l1 = load(R + "/rtl_-l1-.ic26", 0x20000);
	for (int i = 0; i < 0x40000; i++) { bus.mem[2 * i] = l0[i]; bus.mem[2 * i + 1] = h0[i]; }
	for (int i = 0; i < 0x20000; i++) { bus.mem[0x80000 + 2 * i] = l1[i]; bus.mem[0x80001 + 2 * i] = h1[i]; }
	memcpy(bus.mem + 0xffff0, bus.mem + 0x7fff0, 16);                   // the reset vector's mirror
	auto st = load(C + "/state.bin", 0x21000);
	memcpy(bus.mem + 0xd0000, st.data(), 0x20000); memcpy(bus.mem + 0xf8000, st.data() + 0x20000, 0x1000);
	// the I/O log
	{ FILE *f = fopen((C + "/io.txt").c_str(), "r"); char k; unsigned a, b, c; char line[128];
	  while (fgets(line, sizeof line, f)) {
		if (line[0] == 'F') { bus.io.push_back({'F', 0, 0, 0}); continue; }
		if (sscanf(line, "%c %x %x %x", &k, &a, &b, &c) == 4) bus.io.push_back({k, a, b, c});
	  } fclose(f); }
	static nec_common_device cpu(&bus);
	{ FILE *f = fopen((C + "/regs.txt").c_str(), "r"); char n[8]; unsigned v;
	  while (fscanf(f, "%7s %x", n, &v) == 2) {
		std::string s = n;
		if (s == "AW") cpu.m_regs.w[0] = v; else if (s == "CW") cpu.m_regs.w[1] = v; else if (s == "DW") cpu.m_regs.w[2] = v;
		else if (s == "BW") cpu.m_regs.w[3] = v; else if (s == "SP") cpu.m_regs.w[4] = v; else if (s == "BP") cpu.m_regs.w[5] = v;
		else if (s == "IX") cpu.m_regs.w[6] = v; else if (s == "IY") cpu.m_regs.w[7] = v;
		else if (s == "DS1") cpu.m_sregs[0] = v; else if (s == "PS") cpu.m_sregs[1] = v; else if (s == "SS") cpu.m_sregs[2] = v;
		else if (s == "DS0") cpu.m_sregs[3] = v; else if (s == "PC") cpu.m_ip = v; else if (s == "PSW") cpu.set_psw(v);
	  } fclose(f); }
	// the trace, instruction by instruction
	FILE *t = fopen((C + "/trace.txt").c_str(), "r");
	char line[512]; bool irq = false; long n = 0, bad = 0, irqs = 0;
	static const char *rn[13] = {"AW","BW","CW","DW","SP","BP","IX","IY","DS0","DS1","SS","PS","PSW"};
	while (fgets(line, sizeof line, t)) {
		if (strstr(line, "(interrupted at")) { irq = true; continue; }
		unsigned r[13], pc;
		if (sscanf(line, "%x %x %x %x %x %x %x %x %x %x %x %x %x %x:", &r[0], &r[1], &r[2], &r[3], &r[4], &r[5], &r[6], &r[7], &r[8], &r[9], &r[10], &r[11], &r[12], &pc) != 14) continue;
		if (irq) {                                      // MAME took an interrupt here: the vector that leads to this line
			bus.vector = -1;
			for (int v = 0; v < 256; v++) {
				unsigned off = bus.mem[v * 4] | bus.mem[v * 4 + 1] << 8, seg = bus.mem[v * 4 + 2] | bus.mem[v * 4 + 3] << 8;
				if (((seg << 4) + off) == pc) { bus.vector = v; break; }
			}
			if (bus.vector < 0) { fprintf(stderr, "lock: no vector leads to %05x\n", pc); return 1; }
			cpu.set_int_line(ASSERT_LINE);
			if (!cpu.m_IF) { fprintf(stderr, "lock: MAME took an interrupt with IF clear here (%05x)\n", pc); }
			cpu.external_int();
			irq = false; irqs++;
		}
		unsigned ours[13] = { cpu.m_regs.w[0], cpu.m_regs.w[3], cpu.m_regs.w[1], cpu.m_regs.w[2], cpu.m_regs.w[4], cpu.m_regs.w[5],
		                      cpu.m_regs.w[6], cpu.m_regs.w[7], cpu.m_sregs[3], cpu.m_sregs[0], cpu.m_sregs[2], cpu.m_sregs[1], cpu.psw() };
		unsigned our_pc = ((unsigned)cpu.m_sregs[1] << 4) + cpu.m_ip;
		bool same = our_pc == pc;
		for (int i = 0; i < 13; i++) if (ours[i] != r[i]) same = false;
		if (!same) {
			if (bad++ < 5) {
				fprintf(stderr, "lock: instruction %ld at MAME's %05x (ours %05x):", n, pc, our_pc);
				for (int i = 0; i < 13; i++) if (ours[i] != r[i]) fprintf(stderr, " %s %04X/%04X", rn[i], ours[i], r[i]);
				fprintf(stderr, "\n  %s", line);
			}
			if (bad == 5) { fprintf(stderr, "lock: stopped\n"); break; }
			// take MAME's registers and go on
			cpu.m_regs.w[0] = r[0]; cpu.m_regs.w[3] = r[1]; cpu.m_regs.w[1] = r[2]; cpu.m_regs.w[2] = r[3]; cpu.m_regs.w[4] = r[4];
			cpu.m_regs.w[5] = r[5]; cpu.m_regs.w[6] = r[6]; cpu.m_regs.w[7] = r[7]; cpu.m_sregs[3] = r[8]; cpu.m_sregs[0] = r[9];
			cpu.m_sregs[2] = r[10]; cpu.m_sregs[1] = r[11]; cpu.set_psw(r[12]); cpu.m_ip = pc - (r[11] << 4);
		}
		// the instruction (the interrupt was dispatched above, as MAME's loop does before it)
		cpu.m_prev_ip = cpu.m_ip;
		if (cpu.m_no_interrupt) cpu.m_no_interrupt--;
		int prev = cpu.m_icount;
		(cpu.*nec_common_device::s_nec_instruction[cpu.fetchop()])();
		cpu.do_prefetch(prev);
		n++;
	}
	fclose(t);
	// the memory at the window's end
	long frames = 0; for (auto &e : bus.io) if (e.k == 'F') frames++;
	auto last = load(C + "/mem_" + std::to_string(frames) + ".bin", 0x21000);
	long diff = 0; unsigned first = 0;
	for (int i = 0; i < 0x20000; i++) if (bus.mem[0xd0000 + i] != last[i]) { if (!diff++) first = 0xd0000 + i; }
	for (int i = 0; i < 0x1000; i++) if (bus.mem[0xf8000 + i] != last[0x20000 + i]) { if (!diff++) first = 0xf8000 + i; }
	printf("lock: %ld instructions, %ld interrupts, %ld registers off, %ld I/O off (%zu of %zu used), memory after %ld frames: %ld bytes off%s",
	       n, irqs, bad, bus.bad_io, bus.io_i, bus.io.size(), frames, diff, diff ? "" : "\n");
	if (diff) printf(" (the first at %05x)\n", first);
	return (bad || bus.bad_io || diff) ? 1 : 0;
}
