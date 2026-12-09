#include <tuple>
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
#include <set>
#include <unordered_map>
#include <ymir/debug/sh2_tracer_base.hpp>

static std::vector<uint32_t> last; static uint32_t lw, lh; static uint64_t nframes;
// YMIR_PAD="<from>-<to>:<keys>,...": pad 1's keys held over those frames (S start, A B C X Y Z, U D L R) - the tests
// of the menu and the game without a person (docs/21)
// YMIR_PAD2: the same for pad 2 (player 2, docs/25)
struct PadSpan { long a, b; uint16_t k; }; static std::vector<PadSpan> pad_spans, pad2_spans; static long cur_frame;
static void pad_report(ymir::peripheral::PeripheralReport &r, void *ctx) {
    using B = ymir::peripheral::Button;
    uint16_t down = 0;
    for (auto &s : *(std::vector<PadSpan> *)ctx) if (cur_frame >= s.a && cur_frame <= s.b) down |= s.k;
    if (r.type == ymir::peripheral::PeripheralType::ControlPad) r.report.controlPad.buttons = (B)((uint16_t)B::All & ~down);
}
// YMIR_PROF=<file>,<from frame>[,<to frame>]: the master SH-2's instructions counted by address from that frame (the
// profile of the game build, docs/22; the picture: tools/ymir/prof.py)
struct Prof : ymir::debug::ISH2Tracer {
    std::unordered_map<uint32_t, uint64_t> n; bool on = false; bool cyc = false; uint32_t last = 0;
    void ExecuteInstruction(uint32 pc, uint16, bool) override { if (on) { if (cyc) last = pc; else n[pc]++; } }
    void InstructionCycles(uint64 c) override { if (on && cyc) n[last] += c; }   // (YMIR_PROF_CYC=1: cycles by address, not instructions - docs/46)
};
static Prof prof; static long prof_from = -1, prof_to = 1L << 60; static std::string prof_file;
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
    // YMIR_BUP=<file>: the internal backup RAM kept in a file (32 KB; made if missing) - the save between runs (docs/21)
    if (const char *t = getenv("YMIR_BUP")) {
        if (FILE *e = fopen(t, "rb")) fclose(e); else { FILE *n = fopen(t, "wb"); std::vector<char> z(32768); fwrite(z.data(), 1, z.size(), n); fclose(n); }
        std::error_code ec; sat->LoadInternalBackupMemoryImage(t, false, ec);
        if (ec) fprintf(stderr, "ymir_run: backup RAM %s: %s\n", t, ec.message().c_str());
    }
    sat->EnableSH2CacheEmulation(true);
    sat->VDP.SetSoftwareRenderCallback({nullptr, frame_done});
    {   // the BIOS's settings as set once (else it stops at its language and clock screens)
        ymir::smpc::PersistentSMPCData pd{}; pd.STE = true; pd.SMEM = {0, 0, 0, 0};
        sat->SMPC.LoadPersistentData(pd);
    }
    // YMIR_WAV=<file>: the SCSP's output, 44,100 Hz stereo 16 bits (docs/20: the sound)
    if (const char *t = getenv("YMIR_WAV")) { wav = fopen(t, "wb"); fseek(wav, 44, SEEK_SET); sat->SCSP.SetSampleCallback({nullptr, sample_out}); }
    for (int pn = 1; pn <= 2; pn++) if (const char *t = getenv(pn == 1 ? "YMIR_PAD" : "YMIR_PAD2")) {
        using B = ymir::peripheral::Button;
        std::string s(t); size_t i = 0;
        while (i < s.size()) {
            size_t j = s.find(',', i); if (j == std::string::npos) j = s.size();
            std::string e = s.substr(i, j - i); long a, b; char ks[32];
            if (sscanf(e.c_str(), "%ld-%ld:%31s", &a, &b, ks) == 3) {
                uint16_t k = 0;
                for (char *p = ks; *p; p++) switch (*p) {
                case 'S': k |= (uint16_t)B::Start; break; case 'A': k |= (uint16_t)B::A; break; case 'B': k |= (uint16_t)B::B; break;
                case 'C': k |= (uint16_t)B::C; break; case 'X': k |= (uint16_t)B::X; break; case 'Y': k |= (uint16_t)B::Y; break;
                case 'Z': k |= (uint16_t)B::Z; break; case 'U': k |= (uint16_t)B::Up; break; case 'D': k |= (uint16_t)B::Down; break;
                case 'L': k |= (uint16_t)B::Left; break; case 'R': k |= (uint16_t)B::Right; break; }
                (pn == 1 ? pad_spans : pad2_spans).push_back({a, b, k});
            }
            i = j + 1;
        }
        auto &port = pn == 1 ? sat->SMPC.GetPeripheralPort1() : sat->SMPC.GetPeripheralPort2();
        port.ConnectControlPad();
        port.SetPeripheralReportCallback({pn == 1 ? (void *)&pad_spans : (void *)&pad2_spans, pad_report});
    }
    if (const char *t = getenv("YMIR_PROF")) {
        std::string s(t); size_t k = s.find(','); prof_file = s.substr(0, k);
        if (k != std::string::npos) { prof_from = atol(s.c_str() + k + 1); size_t k2 = s.find(',', k + 1); if (k2 != std::string::npos) prof_to = atol(s.c_str() + k2 + 1); }
        sat->EnableDebugTracing(true); if (getenv("YMIR_PROF_SLAVE")) sat->slaveSH2.UseTracer(&prof); else sat->masterSH2.UseTracer(&prof); prof.cyc = getenv("YMIR_PROF_CYC") != nullptr;   // (YMIR_PROF_SLAVE=1: the slave instead)
    }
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
    std::set<long> shots;
    if (const char *t = getenv("YMIR_SHOT")) { const char *p = t; while (*p) { shots.insert(strtol(p, (char **)&p, 10)); if (*p == ',') p++; else break; } }
    // YMIR_SNAP=<address>,<prefix>: after each frame, the longword at the address; each time it changes to a value not
    // zero, the picture is written to <prefix>_<value in hex>.ppm (the picture replay disc, docs/16, asks so)
    uint32_t snap_at = 0, snap_last = 0; std::string snap_pre;
    if (const char *t = getenv("YMIR_SNAP")) { const char *c = strchr(t, ','); snap_at = strtoul(t, 0, 0); snap_pre = c ? c + 1 : "snap"; }
    // YMIR_POKE="<frame>:<addr>=<byte>,...": a byte written on the main bus after that frame (tests: a score, the lives)
    // YMIR_WATCH="<addr>,...": those bytes after every frame, a line a frame, to watch.txt
    std::vector<std::tuple<long, uint32_t, uint8_t>> pokes; std::vector<uint32_t> watch; FILE *wf = nullptr;
    if (const char *t = getenv("YMIR_POKE")) { const char *p = t; while (*p) { long f = strtol(p, (char **)&p, 10); if (*p == ':') p++; uint32_t ad = strtoul(p, (char **)&p, 0); if (*p == '=') p++; uint8_t v = (uint8_t)strtoul(p, (char **)&p, 0); pokes.emplace_back(f, ad, v); if (*p == ',') p++; else break; } }
    if (const char *t = getenv("YMIR_WATCH")) { const char *p = t; while (*p) { watch.push_back(strtoul(p, (char **)&p, 0)); if (*p == ',') p++; else break; } wf = fopen("watch.txt", "w"); }
    for (long i = 0; i < frames; i++) {
        cur_frame = i;
        if (!prof_file.empty()) prof.on = i >= prof_from && i < prof_to;
        sat->RunFrame();
        for (auto &pk : pokes) if (std::get<0>(pk) == i) sat->mainBus.Poke<uint8>(std::get<1>(pk), std::get<2>(pk));
        if (wf) { fprintf(wf, "%ld", i); for (uint32_t ad : watch) fprintf(wf, " %02x", sat->mainBus.Peek<uint8>(ad)); fprintf(wf, "\n"); }
        if (!shots.empty() && shots.count(i) && !last.empty()) {   // (YMIR_SHOT=<frame>,...: the picture at those frames)
            char nm[512]; snprintf(nm, sizeof nm, "shot_%ld.ppm", i);
            FILE *o = fopen(nm, "wb"); fprintf(o, "P6\n%u %u\n255\n", lw, lh);
            for (uint32_t p : last) { uint8_t c[3] = {(uint8_t)p, (uint8_t)(p >> 8), (uint8_t)(p >> 16)}; fwrite(c, 1, 3, o); }
            fclose(o);
        }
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
    if (!prof_file.empty()) { FILE *o = fopen(prof_file.c_str(), "w"); for (auto &e : prof.n) fprintf(o, "%08x %llu\n", e.first, (unsigned long long)e.second); fclose(o); }
    if (wav) {
        uint32_t d = (uint32_t)(wav_n * 4); fseek(wav, 0, SEEK_SET);
        uint32_t h[11] = {0x46464952, 36 + d, 0x45564157, 0x20746d66, 16, 0x00020001, 44100, 44100 * 4, 0x00100004, 0x61746164, d};
        fwrite(h, 4, 11, wav); fclose(wav);
    }
    printf("ymir_run: %ld frames run, %llu pictures, the last %ux%u\n", frames, (unsigned long long)nframes, lw, lh);
    return 0;
}
