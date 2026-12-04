// m92state.h - the M92's video state as tools/pic/capture.lua writes it (start.bin, writes.bin), and the replay of
// the video writes up to a beam position (docs/14). Shared by m92ref.cpp (MAME's way) and the Saturn's way.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

struct M92State {
	uint16_t vram[0x8000];      // D0000-DFFFF
	uint16_t spr[0x400];        // F8000-F87FF (live)
	uint16_t pal[0x400];        // F8800-F8FFF (bank 0: R-Type Leo has 1,024 colours)
	uint16_t sbuf[0x400];       // the sprite buffer (copied from spr at a write of F9008)
	uint16_t ports[16];         // I/O 0x80-0x9F: PF1-3 control (4 words each), the master control (4 words)
	uint16_t sctl[8];           // F9000-F900F
	uint16_t vctl;              // F9800
	int sprite_list;            // words of the sprite buffer drawn (MAME's m_sprite_list)
	uint16_t pf(int L, int i) const { return ports[4 * L + i]; }
	uint16_t master(int i) const { return ports[12 + i]; }
	int raster() const { return (int)master(3) - 128; }
	void sprite_list_from_ctl() { sprite_list = (sctl[2] & 0xff) == 8 ? ((0x100 - sctl[0]) & 0xff) * 4 : 0x400; }
	void load_start(const std::string &p) {
		FILE *f = fopen(p.c_str(), "rb"); if (!f) { fprintf(stderr, "no %s\n", p.c_str()); exit(2); }
		auto rd = [&](uint16_t *d, size_t n) { if (fread(d, 2, n, f) != n) { fprintf(stderr, "short %s\n", p.c_str()); exit(2); } };
		uint16_t spare[16];        // (capture.lua writes 32 port words, 0x80-0xBF: the last 16 unused)
		rd(vram, 0x8000); rd(spr, 0x400); rd(pal, 0x400); rd(sbuf, 0x400); rd(ports, 16); rd(spare, 16); rd(sctl, 8); rd(&vctl, 1);
		fclose(f);
		sprite_list_from_ctl();
	}
	// one write (the capture's kinds): the data is the bus word, the mask its lanes
	void write(int kind, uint32_t a, uint16_t d, uint16_t m) {
		auto comb = [&](uint16_t &w) { w = (uint16_t)((w & ~m) | (d & m)); };
		if (kind == 1) comb(vram[(a - 0xd0000) >> 1 & 0x7fff]);
		else if (kind == 2) { uint32_t i = (a - 0xf8000) >> 1; if (i < 0x400) comb(spr[i]); else comb(pal[(i - 0x400) & 0x3ff]); }
		else if (kind == 3) comb(ports[((a - 0x80) >> 1) & 15]);
		else if (kind == 4) {
			uint32_t i = ((a - 0xf9000) >> 1) & 7; comb(sctl[i]);
			if (i == 2 && (m & 0xff)) sprite_list_from_ctl();
			if (i == 4) for (int k = 0; k < 0x400; k++) sbuf[k] = spr[k];
		} else if (kind == 5) comb(vctl);
	}
};

struct M92Writes {
	struct W { int32_t beam; uint16_t kind; uint32_t a; uint16_t d, m; };
	std::vector<std::vector<W>> frames;   // frames[n]: the writes up to the end of frame n (beam: from the frame's line 0)
	size_t pos = 0; int cur = -1;
	void load(const std::string &p) {
		FILE *f = fopen(p.c_str(), "rb"); if (!f) { fprintf(stderr, "no %s\n", p.c_str()); exit(2); }
		frames.assign(1, {});
		uint8_t b[14]; bool low = false;
		while (fread(b, 1, 14, f) == 14) {
			uint32_t beam = b[0] | b[1] << 8 | b[2] << 16 | (uint32_t)b[3] << 24;
			uint16_t kind = (uint16_t)(b[4] | b[5] << 8);
			uint32_t a = b[6] | b[7] << 8 | b[8] << 16 | (uint32_t)b[9] << 24;
			uint16_t d = (uint16_t)(b[10] | b[11] << 8), m = (uint16_t)(b[12] | b[13] << 8);
			if (beam == 0xffffffffu) { frames.push_back({}); low = false; continue; }
			// (a frame's writes start in the VBLANK after the last one's end, lines 248-255: before its line 0)
			int32_t bm = (int32_t)beam;
			if (bm < 248 * 512) low = true;
			else if (!low) bm -= 256 * 512;
			frames.back().push_back({ bm, kind, a, d, m });
		}
		fclose(f);
	}
	// frame n (1-based: the capture's frame_<n>): apply its writes before beam position b
	void apply_until(M92State &st, int n, int32_t b) {
		if (cur != n) { cur = n; pos = 0; }
		auto &v = frames[n - 1];
		while (pos < v.size() && v[pos].beam < b) { st.write(v[pos].kind, v[pos].a, v[pos].d, v[pos].m); pos++; }
	}
	void apply_frame_end(M92State &st, int n) { apply_until(st, n, 0x7fffffff); }
};
