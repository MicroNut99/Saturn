// sh2ymir.h - the SH-2 build on Ymir's master SH-2 (github.com/ymir-emu/Ymir, ymir-core), for xcheck built with
// -DXCHECK_YMIR: the same calls as sh2sim.h, but the code runs in Ymir's Saturn (its caches and its memory timings),
// so a run gives SH-2 cycles, not only instructions. The interrupts stay masked (SR = 0xF0); TRAPA #n still calls
// the host. Memory is Ymir's: the host reads and writes it through the bus's debug access (Peek / Poke) and purges
// the caches after it writes. R-Type Leo Saturn, docs/06.
#pragma once
#include <ymir/sys/saturn.hpp>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <cstdlib>

struct sh2ymir {
	std::unique_ptr<ymir::Saturn> sat;
	uint32_t *R = nullptr;            // Ymir's registers (the probe's)
	uint64_t n_ins = 0;               // cycles (Ymir's count) - the column xcheck's logs call instructions
	uint64_t n_steps = 0, n_mem = 0, n_purge = 0;  // instructions; (memory accesses: not counted)
	uint32_t *prof = nullptr, prof_base = 0, prof_n = 0;   // (a profile: cycles at each halfword address)
	std::function<void(int)> trap;
	FILE *tr = nullptr; uint64_t tr_n = 0;   // (SHTRACE=<n>: the first n instructions, PC and registers)
	bool *dirty = nullptr;            // set by the host when it wrote Ymir's memory: the caches are purged
	std::function<uint8_t(uint32_t)> rd8;                  // (unused: Ymir has the memory)
	std::function<void(uint32_t, uint8_t)> wr8;

	void init(const uint8_t *ipl, bool cache, bool slow) {
		sat = std::make_unique<ymir::Saturn>();
		if (ipl) { std::array<uint8, ymir::sys::kIPLSize> b; memcpy(b.data(), ipl, b.size()); sat->LoadIPL(b); }
		sat->InsertCartridge<ymir::cart::DRAM32MbitCartridge>();
		sat->Reset(true);
		if (slow) {   // ymir's slower table (its comment: passes misctest, slower than the machine in practice)
			auto &b = sat->mainBus;
			b.SetAccessCycles(0x000'0000, 0x7FF'FFFF, 4, 4, 4, 4, 8, 8);
			b.SetAccessCycles(0x020'0000, 0x02F'FFFF, 8, 8, 8, 8, 16, 16);
			b.SetAccessCycles(0x200'0000, 0x4FF'FFFF, 4, 4, 4, 4, 8, 8);
			b.SetAccessCycles(0x600'0000, 0x7FF'FFFF, 8, 8, 8, 8, 8, 8);
		}
		// YMIR_T="start-end:read:write,...": the console's memory model (docs/10), as tools/ymir/ymir_run
		if (const char *t = getenv("YMIR_T")) {
			std::string s(t); size_t i = 0;
			while (i < s.size()) {
				size_t j = s.find(',', i); if (j == std::string::npos) j = s.size();
				unsigned lo, hi, r, w;
				if (sscanf(s.substr(i, j - i).c_str(), "%x-%x:%u:%u", &lo, &hi, &r, &w) == 4)
					sat->mainBus.SetAccessCycles(lo, hi, r, w, r, w, r, w);
				i = j + 1;
			}
		}
		sat->EnableSH2CacheEmulation(cache);
		auto &p = sat->masterSH2.GetProbe();
		R = p.R().data();
		p.SR().u32 = 0xf0;
		if (cache) p.GetCache().WriteCCR<true>(0x01);     // cache on (CE), both ways
	}
	uint32_t PC() { return sat->masterSH2.GetProbe().PC(); }
	uint8_t peek8(uint32_t a) { return sat->mainBus.Peek<uint8>(a); }
	void poke8(uint32_t a, uint8_t v) { sat->mainBus.Poke<uint8>(a, v); }
	void purge() { sat->masterSH2.PurgeCache(); }

	// call the function at addr with r4, r5 = args; returns r0 when it returns
	uint32_t call(uint32_t addr, uint32_t a0 = 0, uint32_t a1 = 0) {
		const uint32_t MAGIC = 0x06003ff0;
		auto &p = sat->masterSH2.GetProbe();
		R[4] = a0; R[5] = a1; p.PR() = MAGIC; p.PC() = addr;
		purge();
		for (;;) {
			uint32_t pc = p.PC();
			if (pc == MAGIC) break;
			uint16_t op = sat->mainBus.Peek<uint16>(pc);
			if ((op & 0xff00) == 0xc300) {    // TRAPA #n: the host
				trap(op & 0xff); p.PC() = pc + 2;
				if (dirty && *dirty) { purge(); *dirty = false; n_purge++; }
				continue;
			}
			if (tr && tr_n) { tr_n--; fprintf(tr, "%08x", pc); for (int i = 0; i < 16; i++) fprintf(tr, " %x", R[i]); fprintf(tr, "\n"); }
			uint64_t c = sat->StepMasterSH2();
			n_ins += c; n_steps++;
			if (prof && (pc - prof_base) / 2 < prof_n) prof[(pc - prof_base) / 2] += (uint32_t)c;
		}
		return R[0];
	}
};
