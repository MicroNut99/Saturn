#include <stdio.h>
#include <stdlib.h>
#include <string.h>
unsigned ghost_frame;
#define NW 96
#define HS 16384
static void *fn[HS]; static unsigned char seen[HS][NW]; static unsigned long cnt[HS];
void __cyg_profile_func_enter(void *f, void *c) __attribute__((no_instrument_function));
void __cyg_profile_func_exit(void *f, void *c) __attribute__((no_instrument_function));
static void out(void) __attribute__((no_instrument_function));
void __cyg_profile_func_enter(void *f, void *c) { (void)c; unsigned h = (unsigned)(((unsigned long)f >> 4) * 2654435761u) % HS; while (fn[h] && fn[h] != f) h = (h + 1) % HS; if (!fn[h]) { static int reg; fn[h] = f; if (!reg) { reg = 1; atexit(out); } } unsigned w = ghost_frame >> 10; if (w >= NW) w = NW - 1; seen[h][w] = 1; cnt[h]++; }
void __cyg_profile_func_exit(void *f, void *c) { (void)f; (void)c; }
static void out(void) { FILE *o = fopen(getenv("FPROF") ? getenv("FPROF") : "fprof.txt", "w"); for (int h = 0; h < HS; h++) if (fn[h]) { fprintf(o, "%lx %lu ", (unsigned long)fn[h], cnt[h]); for (int w = 0; w < NW; w++) fputc('0' + seen[h][w], o); fputc('\n', o); } fclose(o); }
