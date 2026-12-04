// ymir_run.cpp - Ymir (ymir-core) without a window: boots a disc with the owner's BIOS, runs it a number of frames,
// writes the last picture (PPM) and, if asked, words of the Saturn's memory. R-Type Leo Saturn, docs/07.
//
//   ymir_run <BIOS> <disc .cue/.iso> <frames> <out.ppm> [<address> <longwords> <dump.txt>] [--cart]
//
// --cart: the 4 MB RAM cart in the slot (the owner's console has one).
#include <ymir/sys/saturn.hpp>
#include <ymir/media/loader/loader.hpp>
#include <ymir/hw/cart/cart_impl_dram.hpp>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <fstream>
#include <vector>
#include <string>

static std::vector<uint32_t> last; static uint32_t lw, lh; static uint64_t nframes;
static FILE *wav; static uint64_t wav_n;
static void sample_out(sint16 l, sint16 r, void *) { if (wav) { int16_t s[2] = {l, r}; fwrite(s, 2, 2, wav); wav_n++; } }
static void frame_done(uint32_t *fb, uint32_t w, uint32_t h, void *) {
    last.assign(fb, fb + (size_t)w * h); lw = w; lh = h; nframes++;
}

int main(int argc, char **argv) {
    if (argc < 5) { fprintf(stderr, "usage: ymir_run <BIOS> <disc> <frames> <out.ppm> [<addr> <n> <dump>] [--cart]\n"); return 2; }
    bool cart = false; std::vector<std::string> a;
    for (int i = 1; i < argc; i++) { if (!strcmp(argv[i], "--cart")) cart = true; else a.push_back(argv[i]); }
    std::ifstream f(a[0], std::ios::binary);
    std::vector<uint8_t> ipl((std::istreambuf_iterator<char>(f)), {});
    if (ipl.size() != ymir::sys::kIPLSize) { fprintf(stderr, "ymir_run: the BIOS is %zu bytes, not 512 KB\n", ipl.size()); return 2; }
    auto sat = std::make_unique<ymir::Saturn>();
    std::array<uint8, ymir::sys::kIPLSize> b; memcpy(b.data(), ipl.data(), b.size()); sat->LoadIPL(b);
    if (cart) sat->InsertCartridge<ymir::cart::DRAM32MbitCartridge>();
    ymir::media::Disc disc;
    if (!ymir::media::LoadDisc(a[1], disc, true, [](auto, std::string m) { fprintf(stderr, "disc: %s\n", m.c_str()); })) {
        fprintf(stderr, "ymir_run: cannot load %s\n", a[1].c_str()); return 2;
    }
    sat->LoadDisc(std::move(disc));
    sat->EnableSH2CacheEmulation(true);
    sat->VDP.SetSoftwareRenderCallback({nullptr, frame_done});
    {   // the BIOS's settings as set once (else it stops at its language and clock screens)
        ymir::smpc::PersistentSMPCData pd{}; pd.STE = true; pd.SMEM = {0, 0, 0, 0};
        sat->SMPC.LoadPersistentData(pd);
    }
    // YMIR_WAV=<file>: the SCSP's output, 44,100 Hz stereo 16 bits (docs/20: the sound)
    if (const char *t = getenv("YMIR_WAV")) { wav = fopen(t, "wb"); fseek(wav, 44, SEEK_SET); sat->SCSP.SetSampleCallback({nullptr, sample_out}); }
    sat->Reset(true);
    // YMIR_T="start-end:read:write,..." (hex addresses): access cycles of a region, to model the console's memory
    // (docs/10: calibrated with the timing disc's own memory test against the console's photos)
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
    long frames = atol(a[2].c_str());
    // YMIR_SNAP=<address>,<prefix>: after each frame, the longword at the address; each time it changes to a value not
    // zero, the picture is written to <prefix>_<value in hex>.ppm (the picture replay disc, docs/16, asks so)
    uint32_t snap_at = 0, snap_last = 0; std::string snap_pre;
    if (const char *t = getenv("YMIR_SNAP")) { const char *c = strchr(t, ','); snap_at = strtoul(t, 0, 0); snap_pre = c ? c + 1 : "snap"; }
    for (long i = 0; i < frames; i++) {
        sat->RunFrame();
        if (snap_at) {
            uint32_t v = sat->mainBus.Peek<uint32>(snap_at);
            if (v != snap_last && v && !last.empty()) {
                char nm[512]; snprintf(nm, sizeof nm, "%s_%x.ppm", snap_pre.c_str(), v);
                FILE *o = fopen(nm, "wb"); fprintf(o, "P6\n%u %u\n255\n", lw, lh);
                for (uint32_t p : last) { uint8_t c[3] = {(uint8_t)p, (uint8_t)(p >> 8), (uint8_t)(p >> 16)}; fwrite(c, 1, 3, o); }   // (Ymir's pixels: R in the low byte)
                fclose(o);
            }
            snap_last = v;
        }
    }
    if (!last.empty()) {
        FILE *o = fopen(a[3].c_str(), "wb"); fprintf(o, "P6\n%u %u\n255\n", lw, lh);
        for (uint32_t p : last) { uint8_t c[3] = {(uint8_t)p, (uint8_t)(p >> 8), (uint8_t)(p >> 16)}; fwrite(c, 1, 3, o); }   // (Ymir's pixels: R in the low byte)
        fclose(o);
    }
    if (a.size() >= 7) {
        uint32_t ad = strtoul(a[4].c_str(), 0, 0); int n = atoi(a[5].c_str());
        FILE *o = fopen(a[6].c_str(), "w");
        for (int i = 0; i < n; i++) fprintf(o, "%08x %08x\n", ad + 4 * i, sat->mainBus.Peek<uint32>(ad + 4 * i));
        fclose(o);
    }
    if (wav) {
        uint32_t d = (uint32_t)(wav_n * 4); fseek(wav, 0, SEEK_SET);
        uint32_t h[11] = {0x46464952, 36 + d, 0x45564157, 0x20746d66, 16, 0x00020001, 44100, 44100 * 4, 0x00100004, 0x61746164, d};
        fwrite(h, 4, 11, wav); fclose(wav);
    }
    printf("ymir_run: %ld frames run, %llu pictures, the last %ux%u\n", frames, (unsigned long long)nframes, lw, lh);
    return 0;
}
