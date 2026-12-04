/* bench.h - the Saturn timing build (docs/07) */
#define BENCH_MAXIRQ 64
#define BENCH_MAXWIN 16
/* bench_out: what the build leaves in memory for a run under Ymir to read (tools/ymir/ymir_run's dump) */
struct bench_win { uint32_t id, frames, worst, mean, total, ok, bad, nirq; };
struct bench_out { uint32_t magic, done, nwin; struct bench_win w[BENCH_MAXWIN]; uint32_t mb[10]; };   /* mb: the memory test, x100 */
