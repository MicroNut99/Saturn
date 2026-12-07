// m92ref.cpp - R-Type Leo Saturn step 3 (docs/14): MAME 0.264's M92 picture (m92_v.cpp, tilemap.cpp, drawgfx's
// prio_transpen) re-done from tools/pic/capture.lua's video state, to check that the capture holds everything the
// picture needs. The same frames are then drawn the Saturn's way and compared with these.
//   m92ref <rom folder> <capture folder> [frames] [out.ppm]: per frame, the pixels that differ from MAME's.
// The ROMs are the owner's (never in the repository).
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <string>
#include <vector>
#include "m92state.h"
extern "C" {
#include "satconv.h"
}

static std::vector<uint8_t> load(const std::string &p)
{
	FILE *f = fopen(p.c_str(), "rb"); if (!f) { fprintf(stderr, "m92ref: no %s\n", p.c_str()); exit(2); }
	std::vector<uint8_t> v; uint8_t b[65536]; size_t n;
	while ((n = fread(b, 1, sizeof b, f)) > 0) v.insert(v.end(), b, b + n);
	fclose(f); return v;
}

// the graphics, decoded once: tiles 8x8 and sprites 16x16, a byte a pixel (MAME's charlayout / spritelayout: four
// planes, one ROM each, the last ROM the highest bit; a byte's 0x80 the leftmost pixel)
static std::vector<uint8_t> tiles, sprs;   // 65536 x 64, 32768 x 256
static void decode(const std::string &rd)
{
	const char *tn[4] = { "rtl_-c0-.ic9", "rtl_-c1-.ic10", "rtl_-c2-.ic11", "rtl_-c3-.ic12" };
	const char *sn[4] = { "rtl_-000-.ic38", "rtl_-010-.ic39", "rtl_-020-.ic40", "rtl_-030-.ic41" };
	std::vector<uint8_t> t[4], s[4];
	for (int i = 0; i < 4; i++) { t[i] = load(rd + "/" + tn[i]); s[i] = load(rd + "/" + sn[i]); }
	tiles.assign(65536 * 64, 0); sprs.assign(32768 * 256, 0);
	for (int c = 0; c < 65536; c++)
		for (int y = 0; y < 8; y++)
			for (int x = 0; x < 8; x++) {
				int v = 0;
				for (int p = 0; p < 4; p++) v |= ((t[p][c * 8 + y] >> (7 - x)) & 1) << p;
				tiles[c * 64 + y * 8 + x] = (uint8_t)v;
			}
	for (int c = 0; c < 32768; c++)
		for (int y = 0; y < 16; y++)
			for (int x = 0; x < 16; x++) {
				int v = 0, byte = c * 32 + y + (x >= 8 ? 16 : 0), bit = 7 - (x & 7);
				for (int p = 0; p < 4; p++) v |= ((s[p][byte] >> bit) & 1) << p;
				sprs[c * 256 + y * 16 + x] = (uint8_t)v;
			}
}

// the screen bitmap (512 x 256, MAME's: visible x 80-399, y 8-247), the priority bitmap
static uint16_t bmp[256][512];
static uint8_t pri[256][512];
// (for the statistics, M92_STATS: each pixel's source - 0 the backdrop, 1 + 2 * PF + front, 7 a sprite, 8 a sprite over
// everything - the tile priority there, and a sprite pixel hidden by a front tile)
static uint8_t srcl[256][512], tpri[256][512], shid[256][512], frontl[256][512];
static long grpseen[3][3];

static void draw_layer(const M92State &st, int L, int y0, int y1, int pass)
{
	uint16_t mc = st.master(L);
	if (mc & 0x10) return;                                    // (disabled)
	bool wide = mc & 4;
	int W = wide ? 1024 : 512, TW = wide ? 128 : 64;
	int base = (mc & 3) * 0x2000;
	int dx = 2 * L - (wide ? 256 : 0), dy = -128;
	uint16_t fgmask[3] = { 0xffff, 0x00ff, 0x0001 }, bgmask[3];
	bgmask[0] = L == 2 ? 0x0000 : 0x0001; bgmask[1] = L == 2 ? 0xff00 : 0xff01; bgmask[2] = L == 2 ? 0xfffe : 0xffff;
	int scrolly = st.pf(L, 0), scrollx = st.pf(L, 2);
	bool rows = mc & 0x40;
	for (int sy = y0; sy <= y1; sy++) {
		int ty = (sy - dy + scrolly) & 511;
		int sx_ = rows ? st.vram[(0xf400 + 0x400 * L) / 2 + ty] : scrollx;
		for (int sx = 80; sx <= 399; sx++) {
			int tx = (sx - dx + sx_) & (W - 1);
			int ti = (ty >> 3) * TW + (tx >> 3);
			int w = (2 * ti + base) & 0x7fff;
			uint16_t attr = st.vram[(w + 1) & 0x7fff];
			int code = (st.vram[w] + ((attr & 0x8000) << 1)) & 0xffff;
			int fx = (attr >> 9) & 1, fy = (attr >> 10) & 1;
			int px = tx & 7, py = ty & 7;
			if (fx) px = 7 - px;
			if (fy) py = 7 - py;
			int pen = tiles[code * 64 + py * 8 + px];
			int grp = (attr & 0x100) ? 2 : (attr & 0x80) ? 1 : 0;
			uint16_t m = pass ? fgmask[grp] : bgmask[grp];
			if ((m >> pen) & 1) continue;
			bmp[sy][sx] = (uint16_t)((attr & 0x3f) * 16 + pen);
			pri[sy][sx] |= (uint8_t)pass;
			srcl[sy][sx] = (uint8_t)(1 + 2 * L + pass); tpri[sy][sx] = pri[sy][sx];
			if (sx >= 80 && sx < 400 && sy >= 8 && sy < 248) { grpseen[L][grp]++; if (pass) frontl[sy][sx] |= (uint8_t)(1 << L); }
		}
	}
}

static void draw_sprites(const M92State &st, int y0, int y1)
{
	const uint16_t *src = st.sbuf;
	for (int layer = 0; layer < 8; layer++)
		for (int offs = 0; offs < st.sprite_list;) {
			int x = src[offs + 3] & 0x1ff, y = src[offs + 0] & 0x1ff;
			int code = src[offs + 1], color = src[offs + 2] & 0x3f;
			int pm = (~src[offs + 2] >> 6) & 2;
			int cur = (src[offs + 0] >> 13) & 7;
			int flipx = (src[offs + 2] >> 8) & 1, flipy = (src[offs + 2] >> 9) & 1;
			int ncol = 1 << ((src[offs + 0] >> 11) & 3), nrow = 1 << ((src[offs + 0] >> 9) & 3);
			offs += 4 * ncol;
			if (layer != cur) continue;
			x = (x - 16) & 0x1ff; y = 384 - 16 - y;
			if (flipx) x += 16 * (ncol - 1);
			for (int col = 0; col < ncol; col++) {
				int s = 8 * col;
				if (!flipy) s += nrow - 1;
				for (int row = 0; row < nrow; row++) {
					int c = (code + s) & 0x7fff;
					for (int k = 0; k < 2; k++) {
						int ox = x - 512 * k, oy = y - row * 16;
						for (int py = 0; py < 16; py++) {
							int sy = oy + py;
							if (sy < y0 || sy > y1) continue;
							for (int pxx = 0; pxx < 16; pxx++) {
								int sx = ox + pxx;
								if (sx < 80 || sx > 399) continue;
								int gx = flipx ? 15 - pxx : pxx, gy = flipy ? 15 - py : py;
								int pen = sprs[c * 256 + gy * 16 + gx];
								if (!pen) continue;
								// (drawgfx's prio_transpen: the mask's bit 31 always on - a pixel another sprite has
								// covered, 31, keeps it: the first sprite drawn is in front)
								if (((1u << (pri[sy][sx] & 0x1f)) & ((uint32_t)pm | 0x80000000u)) == 0) { bmp[sy][sx] = (uint16_t)(color * 16 + pen); srcl[sy][sx] = (uint8_t)(pm ? 7 : 8); }
								else if (pri[sy][sx] != 31) shid[sy][sx] = 1;
								pri[sy][sx] = 31;
							}
						}
					}
					s += flipy ? 1 : -1;
				}
				x += flipx ? -16 : 16;
			}
		}
}

static void update(const M92State &st, int y0, int y1)      // (MAME's screen_update_m92 on lines y0-y1)
{
	if (y0 > y1) return;
	for (int y = y0; y <= y1; y++) for (int x = 0; x < 512; x++) { bmp[y][x] = 0; pri[y][x] = 0; srcl[y][x] = 0; tpri[y][x] = 0; shid[y][x] = 0; frontl[y][x] = 0; }
	const char *only = getenv("M92_ONLY");     // (a debugging aid: "s" sprites only, "0".."2" one playfield)
	for (int L = 2; L >= 0; L--) if (!only || only[0] == '0' + L) { draw_layer(st, L, y0, y1, 0); draw_layer(st, L, y0, y1, 1); }
	if (!only || only[0] == 's') draw_sprites(st, y0, y1);
}

static inline uint32_t rgb(const M92State &st, int i)
{
	uint16_t c = st.pal[i & 0x3ff];
	int r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
	r = (r << 3) | (r >> 2); g = (g << 3) | (g >> 2); b = (b << 3) | (b >> 2);
	return (uint32_t)(r << 16 | g << 8 | b);
}

// ---- the Saturn's way (M92_SAT=1, docs/15): satconv.c's output drawn by a model of the VDP1 / VDP2 features it uses
static std::vector<uint8_t> ptiles, psprs;      // the graphics as the Saturn holds them: 4 bits a pixel, left pixel high
static void pack()
{
	ptiles.assign(65536 * 32, 0); psprs.assign(32768 * 128, 0);
	for (size_t i = 0; i < 65536 * 64; i += 2) ptiles[i / 2] = (uint8_t)(tiles[i] << 4 | tiles[i + 1]);
	for (size_t i = 0; i < 32768 * 256; i += 2) psprs[i / 2] = (uint8_t)(sprs[i] << 4 | sprs[i + 1]);
}
static uint16_t sat_idx[SC_LINES][320];         // colour RAM index a pixel (0x8000: the back screen)
static uint16_t sat_fb[SC_LINES][320];          // VDP1's frame buffer (sprite type 0: priority bit 14, colour 10-0)
static void sat_draw(const sc_out *o)
{
	for (int n = 0; n < 4; n++) sc_fill_lines(const_cast<sc_layer *>(&o->nbg[n]));   // (docs/44: lazy lines - the parts made into lines)
	memset(sat_fb, 0, sizeof sat_fb);
	for (int i = 0; i < o->ncmd; i++) {          // VDP1: in order, the last pixel stays; pen 0 not drawn; clipped to 320 x 240
		const sc_cmd &c = o->cmds[i];
		const uint8_t *cell = o->scell + (size_t)c.cell * 128;
		for (int py = 0; py < 16; py++) {
			int y = c.y + py; if (y < 0 || y >= SC_LINES) continue;
			int gy = (c.flip & 2) ? 15 - py : py;
			for (int px = 0; px < 16; px++) {
				int x = c.x + px; if (x < 0 || x >= 320) continue;
				int gx = (c.flip & 1) ? 15 - px : px;
				int pen = (cell[gy * 8 + gx / 2] >> ((gx & 1) ? 0 : 4)) & 15;
				if (pen) sat_fb[y][x] = (uint16_t)(c.colr | pen);
			}
		}
	}
	for (int y = 0; y < SC_LINES; y++)
		for (int x = 0; x < 320; x++) {
			// VDP2: the highest priority number shows; at equal numbers sprite > NBG0 > NBG1 > NBG2 > NBG3
			int best = 0, col = 0x8000;
			uint16_t f = sat_fb[y][x];
			if (f) { best = o->sprio[(f >> 14) & 1]; col = f & 0x7ff; }
			for (int n = 0; n < 4; n++) {
				const sc_layer &ly = o->nbg[n];
				const sc_line &ln = ly.line[y];
				if (!ln.on) continue;
				int mx = (ln.x + x) & 511, my = ln.y & 511;
				uint32_t nm = ly.name[ln.map][(my >> 3) * 64 + (mx >> 3)];
				int gx = mx & 7, gy = my & 7;
				if (nm & (1u << 30)) gx = 7 - gx;
				if (nm & (1u << 31)) gy = 7 - gy;
				const uint8_t *cell = o->tcell + (size_t)(nm & 0x7fff) * 32;
				int pen = (cell[gy * 4 + gx / 2] >> ((gx & 1) ? 0 : 4)) & 15;
				if (!pen && !ly.opaque) continue;
				int pr = ly.prio;
				if (ly.special) pr = (pr & ~1) | (((nm >> 29) & 1) && (ly.special == 1 || pen >= 8));
				if (pr > best) { best = pr; col = (int)(((nm >> 16) & 0x7f) * 16 + pen); }
			}
			sat_idx[y][x] = (uint16_t)col;
		}
}

int main(int argc, char **argv)
{
	if (argc < 3) { fprintf(stderr, "m92ref <roms> <capture> [frames] [out.ppm]\n"); return 2; }
	decode(argv[1]);
	std::string cd = argv[2];
	int nf = argc > 3 ? atoi(argv[3]) : 4;
	M92State st; st.load_start(cd + "/start.bin");
	M92Writes wr; wr.load(cd + "/writes.bin");
	int bad_total = 0;
	bool sat = getenv("M92_SAT") != nullptr; long sat_off = 0;
	static sc_out *sc = nullptr;
	if (sat) {
		pack(); sc = (sc_out *)calloc(1, sizeof(sc_out));
		sc->tcell = (uint8_t *)calloc(SC_TCELLS, 32); sc->scell = (uint8_t *)calloc(SC_SCELLS, 128);
		for (int n = 0; n < 4; n++) for (int m = 0; m < SC_MAPS; m++) sc->nbg[n].name[m] = (uint32_t *)calloc(64 * 64, 4);
		if (getenv("M92_SRC")) for (int n = 0; n < 4; n++) for (int m = 0; m < SC_MAPS; m++) sc->nbg[n].src[m] = (uint32_t *)calloc(64 * 64, 4);   // (names made again only where changed)
		sc_init(sc);
	}
	// MAME's picture at a frame's end (capture.lua's frame_<n>) is the one drawn during the frame before (its screen
	// keeps two bitmaps), in pen numbers made colours with the palette as it is then: frame_<n> is compared with what
	// the writes of frame n - 1 drew, coloured with the palette after frame n's writes
	static uint16_t prev[256][512]; bool have = false;
	for (int n = 1; n <= nf; n++) {
		// the frame's lines: at each line's start the raster position is compared (MAME's scanline timer); a match, and
		// line 248 (the VBLANK), draw the lines since the last one with the state as it is then
		int last = 0, nseg = 0;
		static sc_in in; in.nseg = 0;
		auto seg = [&](int y0, int y1) { if (y0 > y1 || in.nseg == 8) return; sc_seg &g = in.seg[in.nseg++]; g.y0 = y0; g.y1 = y1; memcpy(g.ports, st.ports, sizeof g.ports); };
		for (int line = 0; line <= 248; line++) {
			wr.apply_until(st, n, line * 512);
			if (line == 248) { update(st, last, 247); seg(last, 247); last = 248; nseg++; break; }
			if (line == st.raster()) { update(st, last, line); seg(last, line); last = line + 1; nseg++; }
		}
		if (sat) {
			in.vram = st.vram; in.pal = st.pal; in.sbuf = st.sbuf; in.sprite_list = st.sprite_list;
			in.tiles = ptiles.data(); in.sprs = psprs.data(); in.tidx = in.sidx = nullptr; in.soff = nullptr;
			if (const char *gp = getenv("M92_GPACK")) {   // (the game disc's G.BIN + G2.BIN, tools/game/pack_game.py's RTG2: what the Saturn has)
				static std::vector<uint8_t> g, g2;
				auto ld = [](const std::string &p) { std::vector<uint8_t> v; FILE *f = fopen(p.c_str(), "rb"); uint8_t b[65536]; size_t k; while ((k = fread(b, 1, sizeof b, f)) > 0) v.insert(v.end(), b, b + k); fclose(f); return v; };
				if (g.empty()) { std::string p(gp); g = ld(p); g2 = ld(p.substr(0, p.rfind('/') + 1) + "G2.BIN"); }
				auto be32 = [&](size_t o) { return (uint32_t)g[o] << 24 | g[o + 1] << 16 | g[o + 2] << 8 | g[o + 3]; };
				uint32_t nt = be32(4), ns = be32(8);
				size_t o = 16; in.tbm = &g[o]; o += 8192; in.trk = &g[o]; o += 4096; in.tiles = &g[o]; o += (size_t)nt * 32; in.sprs = &g[o];
				size_t q = 0; in.sbm = &g2[q]; q += 4096; in.srk = &g2[q]; q += 2048; in.smap = &g2[q];
				size_t nsc = 0; for (int i = 0; i < 1024; i++) { uint32_t w = (uint32_t)g2[4 * i] << 24 | g2[4 * i + 1] << 16 | g2[4 * i + 2] << 8 | g2[4 * i + 3]; nsc += __builtin_popcount(w); }
				q += 2 * nsc; q = (q + 3) & ~(size_t)3; in.soff2 = &g2[q]; (void)ns;
				{ static std::vector<uint8_t> g3; static bool t3; std::string p(gp); p = p.substr(0, p.rfind('/') + 1) + "G3.BIN";
				  if (!t3) { t3 = true; if (FILE *f3 = fopen(p.c_str(), "rb")) { fclose(f3); g3 = ld(p); } }
				  if (!g3.empty()) { in.sprs_over = g3.data(); in.sprs_cut = (long)g.size() - (long)(in.sprs - g.data()); } }
				in.tidx = in.sidx = nullptr; in.soff = nullptr;
				// (G4.BIN, docs/39: the cells' sums - satconv built with SC_VERIFY holds each new cell's source against them.
				//  M92_GFLIP=<n>: n bits of the pack's graphics changed first, as the console's cart does - they must be found)
				{ static std::vector<uint8_t> g4; static bool t4; std::string p(gp); p = p.substr(0, p.rfind('/') + 1) + "G4.BIN";
				  if (!t4) { t4 = true; if (FILE *f4 = fopen(p.c_str(), "rb")) { fclose(f4); g4 = ld(p); }
				    if (const char *fl = getenv("M92_GFLIP")) { uint32_t x = 12345; size_t lo = 16 + 8192 + 4096;
				      for (int i = 0; i < atoi(fl); i++) { x = x * 1664525u + 1013904223u; size_t a = lo + (x >> 4) % (g.size() - lo); g[a] ^= (uint8_t)(1 << (x & 7)); } } }
				  if (g4.size() >= ((nt + 3) & ~3u) + ns) { in.tsum = g4.data(); in.ssum = g4.data() + ((nt + 3) & ~3u); } }
			}
			sc_frame(sc, &in);
			sat_draw(sc);
			int off = 0;
			for (int y = 0; y < SC_LINES; y++) for (int x = 0; x < 320; x++) {
				int a = sat_idx[y][x] == 0x8000 ? 0 : sat_idx[y][x];
				if (a != bmp[y + 8][x + 80]) off++;
			}
			{ int used = 0; for (int i = 1; i < SC_TCELLS; i++) used += sc->tuse[i] != 0;      // (the tile cells names hold)
			printf("sat %d: %d of 76800 pixels differ from MAME's way; %d new tile cells, %d new sprite cells, %d commands, %d cells held%s%s\n", n, off, sc->tnew, sc->snew, sc->ncmd, used,
				sc->warn ? " WARN" : "", sc->tmiss_full || sc->smiss_full ? " CACHE FULL" : ""); }
			sat_off += off;
			if (const char *pp = getenv("M92_SATPPM")) {      // (the model's picture in the colour RAM's colours: <prefix>_<n>.ppm)
				FILE *f = fopen((std::string(pp) + "_" + std::to_string(n) + ".ppm").c_str(), "wb"); fprintf(f, "P6\n320 240\n255\n");
				for (int y = 0; y < SC_LINES; y++) for (int x = 0; x < 320; x++) {
					uint16_t c = sat_idx[y][x] == 0x8000 ? sc->back : sc->cram[sat_idx[y][x] & 0x3ff];
					int r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
					fputc((r << 3) | (r >> 2), f); fputc((g << 3) | (g >> 2), f); fputc((b << 3) | (b >> 2), f);
				}
				fclose(f);
			}
			if (const char *cf = getenv("M92_SATCODES")) {     // (the graphics a replay needs: every tile and sprite code cached)
				FILE *f = fopen(cf, "a");
				for (int i = 0; i < SC_TCELLS; i++) if (sc->tkey[i] != 0xffffffffu) fprintf(f, "t %u\n", sc->tkey[i] >> 2);
				for (int i = 0; i < SC_SCELLS; i++) if (sc->skey[i] != 0xffffffffu) fprintf(f, "s %u\n", sc->skey[i]);
				fclose(f);
			}
		}
		wr.apply_frame_end(st, n);
		if (have && !getenv("M92_NOPIC")) {      // (M92_NOPIC=1: a long capture without MAME's pictures - satconv against m92ref's own, docs/37)
			auto px = load(cd + "/frame_" + std::to_string(n) + ".rgb");
			int w = px[0] | px[1] << 8, h = px[2] | px[3] << 8, bad = 0;
			for (int y = 0; y < h; y++)
				for (int x = 0; x < w; x++) {
					const uint8_t *p = &px[4 + 4 * (y * w + x)];
					uint32_t m = (uint32_t)(p[2] << 16 | p[1] << 8 | p[0]);
					if (m != rgb(st, prev[y + 8][x + 80])) bad++;
				}
			printf("frame %d: %d of %d pixels differ\n", n, bad, w * h);
			bad_total += bad;
			if (argc > 4 && n == nf) {
				FILE *f = fopen(argv[4], "wb"); fprintf(f, "P6\n%d %d\n255\n", w * 2, h);
				for (int y = 0; y < h; y++) {
					for (int x = 0; x < w; x++) { uint32_t c = rgb(st, prev[y + 8][x + 80]); fputc(c >> 16, f); fputc(c >> 8 & 255, f); fputc(c & 255, f); }
					for (int x = 0; x < w; x++) { const uint8_t *p = &px[4 + 4 * (y * w + x)]; fputc(p[2], f); fputc(p[1], f); fputc(p[0], f); }
				}
				fclose(f);
			}
		}
		if (getenv("M92_STATS")) {
			int c[9] = {}, quirk = 0, hidden = 0;
			for (int y = 8; y < 248; y++) for (int x = 80; x < 400; x++) {
				c[srcl[y][x]]++;
				if (shid[y][x]) { hidden++; if (srcl[y][x] >= 1 && srcl[y][x] <= 6 && !((srcl[y][x] - 1) & 1)) quirk++; }
			}
			int pf1b_over_front = 0;
			for (int y = 8; y < 248; y++) for (int x = 80; x < 400; x++) if (srcl[y][x] == 1 && (frontl[y][x] & 6)) pf1b_over_front++;
			printf("groups (pixels drawn) PF1 %ld %ld %ld PF2 %ld %ld %ld PF3 %ld %ld %ld | PF1 back over a lower front %d | rows %d %d %d wide %d %d %d\n",
				grpseen[0][0], grpseen[0][1], grpseen[0][2], grpseen[1][0], grpseen[1][1], grpseen[1][2], grpseen[2][0], grpseen[2][1], grpseen[2][2], pf1b_over_front,
				!!(st.master(0) & 0x40), !!(st.master(1) & 0x40), !!(st.master(2) & 0x40), !!(st.master(0) & 4), !!(st.master(1) & 4), !!(st.master(2) & 4));
			for (auto &g : grpseen) for (auto &v : g) v = 0;
			printf("stats %d: backdrop %d | PF3 b %d f %d | PF2 b %d f %d | PF1 b %d f %d | spr %d top %d | spr hidden %d, under a back pixel %d | segments %d\n",
				n, c[0], c[5], c[6], c[3], c[4], c[1], c[2], c[7], c[8], hidden, quirk, nseg);
		}
		if (sat && (sc->rderr || sc->rdbad)) printf("sums %d: reads made again %u, cells from a source not its sum's %u\n", n, sc->rderr, sc->rdbad);   // (docs/39)
		memcpy(prev, bmp, sizeof prev); have = true;
	}
	if (sat) printf("sat: %ld pixels off in all; reads made again %u, cells from a source not its sum's %u\n", sat_off, sc->rderr, sc->rdbad);
	return bad_total ? 1 : 0;
}
