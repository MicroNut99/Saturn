// sh2sim.h - a small SH-2 interpreter for the PC checker: it runs the sh-elf-gcc build of the translated code, so the
// code the Saturn will run is checked (big-endian, the SH-2's instructions) and its instructions are counted exactly.
// The SH-2's integer instructions (Hitachi SH-1/SH-2 programming manual); no cache, no interrupts, no timing beyond a
// count of instructions and of memory accesses. TRAPA #n calls the host (trap(n)) and goes on.
// R-Type Leo Saturn, docs/03.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>

struct sh2sim {
	uint32_t R[16], PC, PR, GBR, VBR, MACH, MACL, SR;     // SR: T bit 0, S 1, Q 8, M 9
	uint64_t n_ins = 0, n_mem = 0, n_branch = 0;
	uint32_t *prof = nullptr, prof_base = 0, prof_n = 0;  // (a profile: the instructions run at each halfword address)
	// memory: the host gives byte access to the SH-2's addresses
	std::function<uint8_t(uint32_t)> rd8;
	std::function<void(uint32_t, uint8_t)> wr8;
	std::function<void(int)> trap;                       // TRAPA #n
	uint16_t rd16(uint32_t a) { n_mem++; return (uint16_t)(rd8(a) << 8 | rd8(a + 1)); }
	uint32_t rd32(uint32_t a) { n_mem++; return (uint32_t)rd8(a) << 24 | rd8(a + 1) << 16 | rd8(a + 2) << 8 | rd8(a + 3); }
	uint8_t r8(uint32_t a) { n_mem++; return rd8(a); }
	void w8(uint32_t a, uint8_t v) { n_mem++; wr8(a, v); }
	void w16(uint32_t a, uint16_t v) { n_mem++; wr8(a, v >> 8); wr8(a + 1, (uint8_t)v); }
	void w32(uint32_t a, uint32_t v) { n_mem++; wr8(a, v >> 24); wr8(a + 1, (uint8_t)(v >> 16)); wr8(a + 2, (uint8_t)(v >> 8)); wr8(a + 3, (uint8_t)v); }
	uint16_t fetch(uint32_t a) { return (uint16_t)(rd8(a) << 8 | rd8(a + 1)); }

	bool T() const { return SR & 1; }
	void setT(bool t) { SR = (SR & ~1u) | (t ? 1 : 0); }

	// call the function at addr with r4..r7 = args; returns r0 when it returns (rts to the magic address)
	uint32_t call(uint32_t addr, uint32_t a0 = 0, uint32_t a1 = 0) {
		const uint32_t MAGIC = 0xfffffff0;
		R[4] = a0; R[5] = a1; PR = MAGIC; PC = addr;
		while (PC != MAGIC) step();
		return R[0];
	}

	void exec_slot(uint32_t addr) {   // the instruction in a delay slot (it may not branch)
		uint32_t save = PC; PC = addr; one(fetch(addr), true); PC = save;
	}
	FILE *tr = nullptr; uint64_t tr_n = 0;
	void step() { if (tr && tr_n) { tr_n--; fprintf(tr, "%08x", PC); for (int i = 0; i < 16; i++) fprintf(tr, " %x", R[i]); fprintf(tr, "\n"); } if (prof && (PC - prof_base) / 2 < prof_n) prof[(PC - prof_base) / 2]++; uint16_t op = fetch(PC); one(op, false); }

	void bad(uint16_t op) { fprintf(stderr, "sh2sim: an instruction %04x at %08x not done\n", op, PC); exit(3); }

	// execute op at PC; advances PC (a delay slot does not change PC)
	void one(uint16_t op, bool slot) {
		n_ins++;
		const int n = (op >> 8) & 15, m = (op >> 4) & 15;
		uint32_t next = PC + 2, tgt = 0; bool br = false, delayed = false;
		switch (op >> 12) {
		case 0x0:
			switch (op & 0xf) {
			case 0x2: if (m == 0) R[n] = SR; else if (m == 1) R[n] = GBR; else if (m == 2) R[n] = VBR; else bad(op); break;
			case 0x3: if (m == 0) { tgt = PC + 4 + R[n]; PR = PC + 4; br = delayed = true; } else if (m == 2) { tgt = PC + 4 + R[n]; br = delayed = true; } else bad(op); break;
			case 0x4: w8(R[0] + R[n], (uint8_t)R[m]); break;
			case 0x5: w16(R[0] + R[n], (uint16_t)R[m]); break;
			case 0x6: w32(R[0] + R[n], R[m]); break;
			case 0x7: MACL = R[n] * R[m]; break;
			case 0x8: if (op == 0x0008) setT(0); else if (op == 0x0018) setT(1); else if (op == 0x0028) { MACH = MACL = 0; } else bad(op); break;
			case 0x9: if (op == 0x0009) {} else if (op == 0x0019) { SR &= ~(0x301u); } else if (m == 2) R[n] = T(); else bad(op); break;
			case 0xa: if (m == 0) R[n] = MACH; else if (m == 1) R[n] = MACL; else if (m == 2) R[n] = PR; else bad(op); break;
			case 0xb: if (op == 0x000b) { tgt = PR; br = delayed = true; } else bad(op); break;
			case 0xc: R[n] = (uint32_t)(int32_t)(int8_t)r8(R[0] + R[m]); break;
			case 0xd: R[n] = (uint32_t)(int32_t)(int16_t)rd16(R[0] + R[m]); break;
			case 0xe: R[n] = rd32(R[0] + R[m]); break;
			case 0xf: { int64_t a = (int64_t)(int32_t)rd32(R[n]); R[n] += 4; int64_t b = (int64_t)(int32_t)rd32(R[m]); R[m] += 4;
				int64_t acc = (int64_t)((uint64_t)MACH << 32 | MACL) + a * b; MACH = (uint32_t)((uint64_t)acc >> 32); MACL = (uint32_t)acc; break; }
			default: bad(op);
			}
			break;
		case 0x1: w32(R[n] + (op & 15) * 4, R[m]); break;
		case 0x2:
			switch (op & 0xf) {
			case 0x0: w8(R[n], (uint8_t)R[m]); break;
			case 0x1: w16(R[n], (uint16_t)R[m]); break;
			case 0x2: w32(R[n], R[m]); break;
			case 0x4: w8(R[n] - 1, (uint8_t)R[m]); R[n] -= 1; break;
			case 0x5: w16(R[n] - 2, (uint16_t)R[m]); R[n] -= 2; break;
			case 0x6: w32(R[n] - 4, R[m]); R[n] -= 4; break;
			case 0x7: { bool q = R[n] >> 31, mm = R[m] >> 31; SR = (SR & ~0x301u) | (q << 8) | (mm << 9) | (q != mm); break; }
			case 0x8: setT((R[n] & R[m]) == 0); break;
			case 0x9: R[n] &= R[m]; break;
			case 0xa: R[n] ^= R[m]; break;
			case 0xb: R[n] |= R[m]; break;
			case 0xc: { uint32_t t = R[n] ^ R[m]; setT(!(t & 0xff000000) || !(t & 0xff0000) || !(t & 0xff00) || !(t & 0xff)); break; }
			case 0xd: R[n] = (R[n] >> 16) | (R[m] << 16); break;
			case 0xe: MACL = (uint32_t)(uint16_t)R[n] * (uint16_t)R[m]; break;
			case 0xf: MACL = (uint32_t)((int32_t)(int16_t)R[n] * (int16_t)R[m]); break;
			default: bad(op);
			}
			break;
		case 0x3:
			switch (op & 0xf) {
			case 0x0: setT(R[n] == R[m]); break;
			case 0x2: setT(R[n] >= R[m]); break;
			case 0x3: setT((int32_t)R[n] >= (int32_t)R[m]); break;
			case 0x4: div1(n, m); break;
			case 0x5: { uint64_t r = (uint64_t)R[n] * R[m]; MACH = r >> 32; MACL = (uint32_t)r; break; }
			case 0x6: setT(R[n] > R[m]); break;
			case 0x7: setT((int32_t)R[n] > (int32_t)R[m]); break;
			case 0x8: R[n] -= R[m]; break;
			case 0xa: { uint32_t t1 = R[n] - R[m], t0 = R[n]; R[n] = t1 - T(); setT(t0 < t1 || t1 < R[n]); break; }
			case 0xb: { int32_t a = (int32_t)R[n], b = (int32_t)R[m]; int32_t r = (int32_t)((uint32_t)a - (uint32_t)b);
				setT(((a ^ b) & (a ^ r)) >> 31); R[n] = (uint32_t)r; break; }
			case 0xc: R[n] += R[m]; break;
			case 0xd: { int64_t r = (int64_t)(int32_t)R[n] * (int32_t)R[m]; MACH = (uint32_t)((uint64_t)r >> 32); MACL = (uint32_t)r; break; }
			case 0xe: { uint32_t t1 = R[n] + R[m], t0 = R[n]; R[n] = t1 + T(); setT(t0 > t1 || t1 > R[n]); break; }
			case 0xf: { int32_t a = (int32_t)R[n], b = (int32_t)R[m]; int32_t r = (int32_t)((uint32_t)a + (uint32_t)b);
				setT((~(a ^ b) & (a ^ r)) >> 31); R[n] = (uint32_t)r; break; }
			default: bad(op);
			}
			break;
		case 0x4:
			switch (op & 0xff) {
			case 0x00: setT(R[n] >> 31); R[n] <<= 1; break;
			case 0x10: R[n]--; setT(R[n] == 0); break;
			case 0x20: setT(R[n] >> 31); R[n] <<= 1; break;
			case 0x01: setT(R[n] & 1); R[n] >>= 1; break;
			case 0x11: setT((int32_t)R[n] >= 0); break;
			case 0x21: setT(R[n] & 1); R[n] = (uint32_t)((int32_t)R[n] >> 1); break;
			case 0x02: w32(R[n] - 4, MACH); R[n] -= 4; break;
			case 0x12: w32(R[n] - 4, MACL); R[n] -= 4; break;
			case 0x22: w32(R[n] - 4, PR); R[n] -= 4; break;
			case 0x03: w32(R[n] - 4, SR); R[n] -= 4; break;
			case 0x13: w32(R[n] - 4, GBR); R[n] -= 4; break;
			case 0x23: w32(R[n] - 4, VBR); R[n] -= 4; break;
			case 0x04: { bool t = R[n] >> 31; R[n] = (R[n] << 1) | t; setT(t); break; }
			case 0x24: { bool t = R[n] >> 31; R[n] = (R[n] << 1) | T(); setT(t); break; }
			case 0x05: { bool t = R[n] & 1; R[n] = (R[n] >> 1) | ((uint32_t)t << 31); setT(t); break; }
			case 0x15: setT((int32_t)R[n] > 0); break;
			case 0x25: { bool t = R[n] & 1; R[n] = (R[n] >> 1) | ((uint32_t)T() << 31); setT(t); break; }
			case 0x06: MACH = rd32(R[n]); R[n] += 4; break;
			case 0x16: MACL = rd32(R[n]); R[n] += 4; break;
			case 0x26: PR = rd32(R[n]); R[n] += 4; break;
			case 0x07: SR = rd32(R[n]) & 0x3f3; R[n] += 4; break;
			case 0x17: GBR = rd32(R[n]); R[n] += 4; break;
			case 0x27: VBR = rd32(R[n]); R[n] += 4; break;
			case 0x08: R[n] <<= 2; break;
			case 0x18: R[n] <<= 8; break;
			case 0x28: R[n] <<= 16; break;
			case 0x09: R[n] >>= 2; break;
			case 0x19: R[n] >>= 8; break;
			case 0x29: R[n] >>= 16; break;
			case 0x0a: MACH = R[n]; break;
			case 0x1a: MACL = R[n]; break;
			case 0x2a: PR = R[n]; break;
			case 0x0b: tgt = R[n]; PR = PC + 4; br = delayed = true; break;
			case 0x1b: { uint8_t v = r8(R[n]); setT(v == 0); w8(R[n], v | 0x80); break; }
			case 0x2b: tgt = R[n]; br = delayed = true; break;
			case 0x0e: SR = R[n] & 0x3f3; break;
			case 0x1e: GBR = R[n]; break;
			case 0x2e: VBR = R[n]; break;
			default:
				if ((op & 0xf) == 0xf) {    // MAC.W
					int32_t a = (int16_t)rd16(R[n]); R[n] += 2; int32_t b = (int16_t)rd16(R[m]); R[m] += 2;
					int64_t acc = (int64_t)((uint64_t)MACH << 32 | MACL) + (int64_t)a * b; MACH = (uint32_t)((uint64_t)acc >> 32); MACL = (uint32_t)acc;
				} else bad(op);
			}
			break;
		case 0x5: R[n] = rd32(R[m] + (op & 15) * 4); break;
		case 0x6:
			switch (op & 0xf) {
			case 0x0: R[n] = (uint32_t)(int32_t)(int8_t)r8(R[m]); break;
			case 0x1: R[n] = (uint32_t)(int32_t)(int16_t)rd16(R[m]); break;
			case 0x2: R[n] = rd32(R[m]); break;
			case 0x3: R[n] = R[m]; break;
			case 0x4: { uint32_t v = (uint32_t)(int32_t)(int8_t)r8(R[m]); if (n != m) R[m] += 1; R[n] = v; break; }
			case 0x5: { uint32_t v = (uint32_t)(int32_t)(int16_t)rd16(R[m]); if (n != m) R[m] += 2; R[n] = v; break; }
			case 0x6: { uint32_t v = rd32(R[m]); if (n != m) R[m] += 4; R[n] = v; break; }
			case 0x7: R[n] = ~R[m]; break;
			case 0x8: R[n] = (R[m] & 0xffff0000) | ((R[m] & 0xff) << 8) | ((R[m] >> 8) & 0xff); break;
			case 0x9: R[n] = (R[m] >> 16) | (R[m] << 16); break;
			case 0xa: { uint32_t t = 0 - R[m]; uint32_t r = t - T(); setT(0 < t || t < r); R[n] = r; break; }
			case 0xb: R[n] = 0 - R[m]; break;
			case 0xc: R[n] = R[m] & 0xff; break;
			case 0xd: R[n] = R[m] & 0xffff; break;
			case 0xe: R[n] = (uint32_t)(int32_t)(int8_t)R[m]; break;
			case 0xf: R[n] = (uint32_t)(int32_t)(int16_t)R[m]; break;
			}
			break;
		case 0x7: R[n] += (uint32_t)(int32_t)(int8_t)(op & 0xff); break;
		case 0x8: {
			const int d = op & 0xf;
			switch (n) {
			case 0x0: w8(R[m] + d, (uint8_t)R[0]); break;
			case 0x1: w16(R[m] + d * 2, (uint16_t)R[0]); break;
			case 0x4: R[0] = (uint32_t)(int32_t)(int8_t)r8(R[m] + d); break;
			case 0x5: R[0] = (uint32_t)(int32_t)(int16_t)rd16(R[m] + d * 2); break;
			case 0x8: setT(R[0] == (uint32_t)(int32_t)(int8_t)(op & 0xff)); break;
			case 0x9: if (T()) { tgt = PC + 4 + (int8_t)(op & 0xff) * 2; br = true; } break;
			case 0xb: if (!T()) { tgt = PC + 4 + (int8_t)(op & 0xff) * 2; br = true; } break;
			case 0xd: if (T()) { tgt = PC + 4 + (int8_t)(op & 0xff) * 2; br = true; } delayed = true; break;
			case 0xf: if (!T()) { tgt = PC + 4 + (int8_t)(op & 0xff) * 2; br = true; } delayed = true; break;
			default: bad(op);
			}
			break; }
		case 0x9: R[n] = (uint32_t)(int32_t)(int16_t)rd16(PC + 4 + (op & 0xff) * 2); break;
		case 0xa: { int32_t d = op & 0xfff; if (d & 0x800) d -= 0x1000; tgt = PC + 4 + d * 2; br = delayed = true; break; }
		case 0xb: { int32_t d = op & 0xfff; if (d & 0x800) d -= 0x1000; tgt = PC + 4 + d * 2; PR = PC + 4; br = delayed = true; break; }
		case 0xc: {
			const uint32_t d = op & 0xff;
			switch (n) {
			case 0x0: w8(GBR + d, (uint8_t)R[0]); break;
			case 0x1: w16(GBR + d * 2, (uint16_t)R[0]); break;
			case 0x2: w32(GBR + d * 4, R[0]); break;
			case 0x3: if (trap) trap((int)d); break;
			case 0x4: R[0] = (uint32_t)(int32_t)(int8_t)r8(GBR + d); break;
			case 0x5: R[0] = (uint32_t)(int32_t)(int16_t)rd16(GBR + d * 2); break;
			case 0x6: R[0] = rd32(GBR + d * 4); break;
			case 0x7: R[0] = ((PC & ~3u) + 4) + d * 4; break;
			case 0x8: setT((R[0] & d) == 0); break;
			case 0x9: R[0] &= d; break;
			case 0xa: R[0] ^= d; break;
			case 0xb: R[0] |= d; break;
			case 0xc: setT((r8(GBR + R[0]) & d) == 0); break;
			case 0xd: w8(GBR + R[0], r8(GBR + R[0]) & d); break;
			case 0xe: w8(GBR + R[0], r8(GBR + R[0]) ^ d); break;
			case 0xf: w8(GBR + R[0], r8(GBR + R[0]) | d); break;
			}
			break; }
		case 0xd: R[n] = rd32((PC & ~3u) + 4 + (op & 0xff) * 4); break;
		case 0xe: R[n] = (uint32_t)(int32_t)(int8_t)(op & 0xff); break;
		case 0xf: bad(op);
		}
		if (slot) { if (br || delayed) { fprintf(stderr, "sh2sim: a branch in a delay slot at %08x\n", PC); exit(3); } return; }
		if (delayed) { exec_slot(PC + 2); n_branch++; PC = br ? tgt : PC + 4; return; }
		if (br) { n_branch++; PC = tgt; return; }
		PC = next;
	}

	void div1(int n, int m) {        // DIV1 Rm,Rn (the manual's algorithm)
		bool Q = (SR >> 8) & 1, M = (SR >> 9) & 1, old_q = Q;
		Q = R[n] >> 31;
		uint32_t tmp2 = R[m];
		R[n] = (R[n] << 1) | T();
		uint32_t tmp0, tmp1;
		if (!old_q) {
			if (!M) { tmp0 = R[n]; R[n] -= tmp2; tmp1 = R[n] > tmp0; Q = Q ? tmp1 == 0 : tmp1; }
			else { tmp0 = R[n]; R[n] += tmp2; tmp1 = R[n] < tmp0; Q = Q ? tmp1 : tmp1 == 0; }
		} else {
			if (!M) { tmp0 = R[n]; R[n] += tmp2; tmp1 = R[n] < tmp0; Q = Q ? tmp1 == 0 : tmp1; }
			else { tmp0 = R[n]; R[n] -= tmp2; tmp1 = R[n] > tmp0; Q = Q ? tmp1 : tmp1 == 0; }
		}
		SR = (SR & ~0x101u) | ((uint32_t)Q << 8) | (Q == M);
	}
};
