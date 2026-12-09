/* snd.c - R-Type Leo Saturn, the game build (docs/20): the M92's sound board done by the Saturn. The program's
   commands to the sound board (port 00h, a byte) go to a queue (glue.c, the master); the slave takes them once a loop
   (main.c) - a song is a CD audio track of the disc (the owner's soundtrack), an effect is MAME's recording of it
   alone in the SCSP's RAM (tools/snd: rec.sh, pack_snd.py -> SND.BIN), played by an SCSP slot the SH-2 sets itself.
   The SCSP's 68000 is kept stopped (no driver). The commands and tracks: R-Type Leo 32X MD+FX's docs/03 and docs/13. */
#include <jo/jo.h>
#include "game.h"

void __jo_smpc_command(const jo_smpc_command command);
void __jo_cd_pause(void);
int __jo_cd_get_status(unsigned int *fad);
void __jo_cd_play_tracks(const int from_track, const int to_track, const unsigned char play_mode);

#define NCV(p) ((volatile uint32_t *)((uint32_t)(p) | 0x20000000u))
/* ---- the queue: the master writes, the slave reads (both through cache-through addresses) */
static volatile uint8_t q_cmd[64];
static volatile uint32_t q_w, q_r;
/* (docs/38: the commands as the game sent them, the first 2,048 - tools/ymir/pgrun.py against MAME's,
   tools/snd/cmdlog.lua. The master's alone.) */
volatile uint8_t gm_snd_log[2048] __attribute__((used)); volatile uint32_t gm_snd_logn __attribute__((used));
void gm_snd_push(uint8_t c)
{
	if (gm_snd_logn < sizeof gm_snd_log) gm_snd_log[gm_snd_logn] = c;
	gm_snd_logn++;
	uint32_t w = *NCV(&q_w);
	if (w - *NCV(&q_r) >= 64) return;
	*(volatile uint8_t *)((uint32_t)&q_cmd[w & 63] | 0x20000000u) = c;
	*NCV(&q_w) = w + 1;
}

/* ---- the CD block: our own commands for a play by frame addresses (Jo's take tracks only) */
#define CD_HIRQ (*(volatile uint16_t *)0x25890008)
#define CD_CR(n) (*(volatile uint16_t *)(0x25890018 + 4 * (n)))
#define CD_INFO (*(volatile uint16_t *)0x25898000)
static int cd_cmd_do(uint16_t c1, uint16_t c2, uint16_t c3, uint16_t c4, uint16_t wait)
{
	uint32_t t;
	for (t = 0; !(CD_HIRQ & 1); t++) if (t > 0x100000) return -1;
	CD_HIRQ = (uint16_t)~(1 | wait);
	CD_CR(0) = c1; CD_CR(1) = c2; CD_CR(2) = c3; CD_CR(3) = c4;
	for (t = 0; !(CD_HIRQ & 1); t++) if (t > 0x100000) return -1;
	if (wait) for (t = 0; (CD_HIRQ & wait) != wait; t++) if (t > 0x100000) return -1;
	return 0;
}
/* (docs/35: the CD block is on the A-bus, as the cart - every command with the A-bus lock held, pgs.c) */
void gm_abus_lock(void); void gm_abus_unlock(void);
static int cd_cmd(uint16_t c1, uint16_t c2, uint16_t c3, uint16_t c4, uint16_t wait)
{
	gm_abus_lock(); int r = cd_cmd_do(c1, c2, c3, c4, wait); gm_abus_unlock(); return r;
}
static void cd_pause(void) { gm_abus_lock(); __jo_cd_pause(); gm_abus_unlock(); }
static void cd_tracks(int a, int b, unsigned char m) { gm_abus_lock(); __jo_cd_play_tracks(a, b, m); gm_abus_unlock(); }
static int cd_status(void) { gm_abus_lock(); int s = __jo_cd_get_status(0); gm_abus_unlock(); return s; }
static uint32_t toc[100];                   /* (each track's first frame address, from the table of contents) */
static void cd_toc(void)
{
	gm_abus_lock();
	if (cd_cmd_do(0x0200, 0, 0, 0, 2) >= 0) {            /* (Get TOC, then 102 longwords on the info port) */
		for (int i = 0; i < 102; i++) { uint32_t e = (uint32_t)CD_INFO << 16; e |= CD_INFO; if (i < 99) toc[i + 1] = e & 0xffffff; }
		cd_cmd_do(0x0600, 0, 0, 0, 0);                    /* (end the transfer) */
	}
	gm_abus_unlock();
}
/* a play from frame address fad, n sectors (75 a second), repeated without end or not */
static void cd_play_fad(uint32_t fad, uint32_t n, int rep)
{
	cd_cmd((uint16_t)(0x1000 | 0x80 | ((fad >> 16) & 0xff)), (uint16_t)fad,
	       (uint16_t)((rep ? 0x0f00 : 0) | 0x80 | ((n >> 16) & 0xff)), (uint16_t)n, 0);
}

/* ---- the songs: the command, the disc's track, how it repeats (0 once, 1 the whole track again, 2 from 25 s for
   the loop's length - R-Type Leo 32X MD+FX docs/13: where the soundtrack's take repeats) */
struct song { uint8_t cmd, track, mode; uint16_t loop_cs; };   /* (the loop in hundredths of a second) */
static const struct song songs[] = {
	{ 0x08, 2, 0, 0 }, { 0x01, 3, 2, 11997 }, { 0x02, 4, 2, 17996 }, { 0x03, 5, 1, 0 }, { 0x04, 6, 1, 0 },
	{ 0x09, 7, 1, 0 }, { 0x0A, 8, 2, 5999 }, { 0x05, 9, 1, 0 }, { 0x0B, 10, 0, 0 }, { 0x0C, 11, 2, 3147 },
};
#define LOOP_FROM (25 * 75)                 /* (the loop's start: 25 s into the track) */
static const struct song *cur;              /* the song playing, 0 none */
volatile uint32_t gm_snd_cur;               /* (its command, 0 none: menu.c's music in the demo, docs/47) */
static const struct song *pl_keep; static int pl_on;   /* (the menu's player: the game's song to start again after it) */
static int pl_pend = -1, pl_chk; static uint32_t pl_t;   /* (docs/59: the player's track to start, when it was asked for, checked yet) */
static int cd_played, cd_poll, cd_volume = 7, fade_at;
static void cd_level(int lv)
{
	JO_SCSP_SLOT(16, JO_SCSP_SLOT_MIXER) = (uint16_t)(JO_SCSP_EFFECT_LEVEL(lv) | JO_SCSP_EFFECT_PAN(JO_SCSP_PAN_LEFT));
	JO_SCSP_SLOT(17, JO_SCSP_SLOT_MIXER) = (uint16_t)(JO_SCSP_EFFECT_LEVEL(lv) | JO_SCSP_EFFECT_PAN(JO_SCSP_PAN_RIGHT));
}
static uint32_t loop_n(const struct song *s) { return (uint32_t)s->loop_cs * 3 / 4; }   /* (sectors: 0.75 a hundredth) */
static void song_start(const struct song *s)
{
	cur = s; cd_played = 0; cd_poll = 0; fade_at = 0; *NCV(&gm_snd_cur) = s->cmd;
	if (cd_volume != 7) { cd_volume = 7; cd_level(7); }
	if (s->mode == 2 && toc[s->track]) {
		cd_pause();                                         /* (Jo's: any read stopped, the buffer emptied) */
		cd_play_fad(toc[s->track], LOOP_FROM + loop_n(s), 0);
	} else cd_tracks(s->track, s->track, s->mode ? 0x0f : 0);
}
static void song_stop(void) { if (cur) cd_pause(); cur = 0; fade_at = 0; *NCV(&gm_snd_cur) = 0; }

/* ---- the effects: SND.BIN's table, the samples in the SCSP's RAM from FX_BASE (the 68000's loop below it) */
#define FX_BASE 0x1000
struct fx { uint8_t cmd, rate; uint16_t pad; uint32_t off, len; };
static struct fx fxt[128]; static int nfx;
static int16_t fx_of[256];                  /* command -> its entry, -1 none */
#define VOICES 12                           /* (slots 0-11; 16 and 17 take the CD audio) */
static uint8_t v_cmd[VOICES]; static int v_next;
static void fx_play(int e)
{
	const struct fx *f = &fxt[e];
	int s = -1;
	for (int i = 0; i < VOICES; i++) if (v_cmd[i] == f->cmd) { s = i; break; }   /* (the same effect again: its voice) */
	if (s < 0) { s = v_next; v_next = (v_next + 1) % VOICES; }
	uint16_t ctl = (uint16_t)(JO_SCSP_PCM_8BITS | JO_SCSP_START_ADDRESS_HIGH(f->off));
	JO_SCSP_SLOT(s, JO_SCSP_SLOT_CONTROL) = (uint16_t)(ctl | JO_SCSP_KEY_ON_EXECUTE);           /* (its key off first) */
	JO_SCSP_SLOT(s, JO_SCSP_SLOT_START_ADDRESS) = (uint16_t)JO_SCSP_START_ADDRESS_LOW(f->off);
	JO_SCSP_SLOT(s, JO_SCSP_SLOT_LOOP_START) = 0;
	JO_SCSP_SLOT(s, JO_SCSP_SLOT_LOOP_END) = (uint16_t)(f->len - 1);
	JO_SCSP_SLOT(s, JO_SCSP_SLOT_ENVELOPE_ATTACK) = JO_SCSP_ENVELOPE_ATTACK(JO_SCSP_ATTACK_RATE_MAX, 0, 0);
	JO_SCSP_SLOT(s, JO_SCSP_SLOT_ENVELOPE_RELEASE) = JO_SCSP_ENVELOPE_RELEASE(JO_SCSP_RELEASE_RATE_MAX);
	JO_SCSP_SLOT(s, JO_SCSP_SLOT_TOTAL_LEVEL) = 10;      /* (-3.75 dB: SND.BIN is at 1.53x MAME's level, docs/20 - the CD at 0 dB, as MAME's song to its effects) */
	JO_SCSP_SLOT(s, JO_SCSP_SLOT_MODULATION) = 0;
	JO_SCSP_SLOT(s, JO_SCSP_SLOT_PITCH) = f->rate ? JO_SCSP_PITCH(-3, 341) : JO_SCSP_PITCH(-2, 0);   /* (7,348 / 11,025 Hz) */
	JO_SCSP_SLOT(s, JO_SCSP_SLOT_LFO) = 0;
	JO_SCSP_SLOT(s, JO_SCSP_SLOT_DSP_INPUT) = 0;
	JO_SCSP_SLOT(s, JO_SCSP_SLOT_MIXER) = JO_SCSP_DIRECT_LEVEL(7);
	JO_SCSP_SLOT(s, JO_SCSP_SLOT_CONTROL) = (uint16_t)(ctl | JO_SCSP_KEY_ON | JO_SCSP_KEY_ON_EXECUTE);
	v_cmd[s] = f->cmd;
}
static void fx_stop_all(void)
{
	for (int i = 0; i < VOICES; i++) { JO_SCSP_SLOT(i, JO_SCSP_SLOT_CONTROL) = 0; v_cmd[i] = 0; }
	JO_SCSP_SLOT(0, JO_SCSP_SLOT_CONTROL) = JO_SCSP_KEY_ON_EXECUTE;
}

/* ---- the start (the master, before the game): the 68000 stopped, the SCSP set, SND.BIN's samples to its RAM (from
   <buf>, where main.c read the file), the disc's table of contents */
static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
int gm_snd_init(const uint8_t *buf, int len)
{
	/* the 68000 in a loop of its own (Jo Engine's way, known to play on the console: stopped only while its program is
	   loaded - V4 left it stopped, and the console played nothing, docs/22): reset vectors, then bra.s * */
	/* (docs/35, the SCSP manual: the main CPU reads and writes the SCSP by 16 bits only; MEM4MB = 1 and DAC18B = 0
	   are set before the sound RAM is written; no access in the 30 us after the reset is let go. Up to V15: two byte
	   writes, after the RAM. The word: MEM4MB, the master volume 15) */
	__jo_smpc_command(DisableSoundCPU);
	*(volatile uint16_t *)0x25B00400 = 0x020F;
	for (int i = 0; i < FX_BASE; i += 4) *(volatile uint32_t *)(JO_SOUND_RAM + i) = 0;
	{ static const uint8_t idle[10] = { 0x00, 0x00, 0x10, 0x00, 0x00, 0x00, 0x00, 0x08, 0x60, 0xFE };
	  for (int i = 0; i < 10; i += 2) *(volatile uint16_t *)(JO_SOUND_RAM + i) = (uint16_t)(idle[i] << 8 | idle[i + 1]); }
	__jo_smpc_command(EnableSoundCPU);
	for (volatile int w = 0; w < 2000; w++) { }            /* (well over 30 us) */
	*(volatile uint16_t *)0x25B00400 = 0x020F;
	for (int i = 0; i < JO_SCSP_DSP_AREA_SIZE; i += 2) *(volatile uint16_t *)(JO_SCSP_DSP_AREA + i) = 0;   /* (the BIOS's echo off) */
	JO_SCSP_COMMON(JO_SCSP_COMMON_RING_BUFFER) = 0;
	for (int i = 0; i < 32; i++) {
		JO_SCSP_SLOT(i, JO_SCSP_SLOT_CONTROL) = 0; JO_SCSP_SLOT(i, JO_SCSP_SLOT_ENVELOPE_RELEASE) = JO_SCSP_RELEASE_RATE_MAX;
		JO_SCSP_SLOT(i, JO_SCSP_SLOT_MIXER) = 0; JO_SCSP_SLOT(i, JO_SCSP_SLOT_DSP_INPUT) = 0;
	}
	JO_SCSP_SLOT(0, JO_SCSP_SLOT_CONTROL) = JO_SCSP_KEY_ON_EXECUTE;
	cd_level(7);
	for (int i = 0; i < 256; i++) fx_of[i] = -1;
	nfx = 0;
	if (buf && len >= 8 && be32(buf) == 0x5254534E) {      /* 'RTSN' */
		int n = buf[4] << 8 | buf[5];
		const uint8_t *t = buf + 8, *d = t + 12 * n;
		for (int i = 0; i < n && i < 128; i++, t += 12) {
			fxt[i].cmd = t[0]; fxt[i].rate = t[1]; fxt[i].off = be32(t + 4); fxt[i].len = be32(t + 8);
			fxt[i].off += FX_BASE;
			if (fxt[i].off + fxt[i].len > 0x80000 || d + fxt[i].off - FX_BASE + fxt[i].len > buf + len) break;
			fx_of[t[0]] = (int16_t)i; nfx = i + 1;
		}
		uint32_t dl = (uint32_t)(buf + len - d); if (dl > 0x80000 - FX_BASE) dl = 0x80000 - FX_BASE;
		for (uint32_t i = 0; i < dl; i += 2) *(volatile uint16_t *)(JO_SOUND_RAM + FX_BASE + i) = (uint16_t)(d[i] << 8 | d[i + 1]);
	}
	cd_toc();
	return nfx;
}

/* ---- the SCSP's sample clock, measured (docs/38). V18 on the console: every sound at 1/7.83 of its speed and
   drifting (0.3 % in 50 s) - the SCSP's clock, which the program does not set. The SCSP's timer A counts samples; its
   overflow is a bit of MCIPD whatever MCIEB allows (the manual, 4.3: no interrupt is asked for here).
   gm_snd_clock: the master, at the load - two periods of 4,096 samples against its FRT (clock / 128: 209,954 ticks a
   second in the 320-pixel modes), 0.3 s; 0 if no overflow comes in 7 s. Then the timer is left at 32,768 samples a
   period for the slave: gm_snd_service times 8 periods in blanks (355.6 at 44,100 Hz, +-0.3 %). */
#define SCSP_TIMA (*(volatile uint16_t *)0x25B00418)
#define SCSP_MCIPD (*(volatile uint16_t *)0x25B0042C)
#define SCSP_MCIRE (*(volatile uint16_t *)0x25B0042E)
volatile uint32_t gm_snd_hz[4];             /* (at the load; the slave's last; its counts off by over 10 %; its least) */
uint32_t gm_snd_clock(void)
{
	uint32_t hz = 0, t = 0, t0 = 0; int n = 0;
	*(volatile uint8_t *)0xfffffe16 = (uint8_t)((*(volatile uint8_t *)0xfffffe16 & ~3) | 2);   /* (the master's FRT at clock / 128, as gm_run sets it) */
	SCSP_TIMA = 0x0400; SCSP_MCIRE = 0x40;
	uint16_t tl = (uint16_t)(*(volatile uint8_t *)0xfffffe12 << 8); tl |= *(volatile uint8_t *)0xfffffe13;
	while (t < 1470000) {
		uint16_t now = (uint16_t)(*(volatile uint8_t *)0xfffffe12 << 8); now |= *(volatile uint8_t *)0xfffffe13;
		t += (uint16_t)(now - tl); tl = now;
		if (SCSP_MCIPD & 0x40) {
			SCSP_MCIRE = 0x40;
			if (n == 0) t0 = t; else if (n == 2) { hz = 8192u * 209954u / (t - t0); break; }
			n++;
		}
	}
	SCSP_TIMA = 0x0700; SCSP_MCIRE = 0x40;
	gm_snd_hz[0] = hz; gm_snd_hz[3] = 0xffffffffu;
	return hz;
}

/* ---- once a loop of the slave's: the commands queued, the song's loop and fade */
volatile uint32_t gm_snd_stat[4];           /* (main.c's figures: commands, effects played, songs started, the last) */
void gm_snd_service(void)
{
	{ static uint32_t ck_v0; static int ck_n;         /* (the sample clock, 8 periods of 32,768 samples in blanks) */
	  if (SCSP_MCIPD & 0x40) {
		SCSP_MCIRE = 0x40;
		uint32_t vb = *NCV(&gm_vbl);
		if (vb < 300) ck_n = 0;                         /* (the game's first blanks are not all counted) */
		else if (ck_n == 8) { uint32_t dv = vb - ck_v0, hz = dv ? 15683373u / dv : 0;
			gm_snd_hz[1] = hz; if (hz < 39690 || hz > 48510) gm_snd_hz[2]++; if (hz < gm_snd_hz[3]) gm_snd_hz[3] = hz; ck_n = 0; }
		if (vb >= 300) { if (ck_n == 0) ck_v0 = vb; ck_n++; }
	  } }
	/* (docs/35: the master reads the disc - a piece of the cart put right, pgs.c: nothing to the CD block until it
	   has done; then the song from its start again) */
	{ extern volatile uint32_t gm_cd_hold, gm_cd_ack; uint32_t h = *NCV(&gm_cd_hold);
	  if (h == 1) { *NCV(&gm_cd_ack) = 1; return; }
	  if (h == 2) { *NCV(&gm_cd_hold) = 0; *NCV(&gm_cd_ack) = 0; if (cur) song_start(cur); } }
	uint32_t w = *NCV(&q_w), r = *NCV(&q_r);
	while (r != w) {
		uint8_t c = *(volatile uint8_t *)((uint32_t)&q_cmd[r & 63] | 0x20000000u);
		r++;
		gm_snd_stat[0]++; gm_snd_stat[3] = c;
		if (c == 0xFE) { cd_level(0); fx_stop_all(); continue; }      /* (the menu: paused - menu.c) */
		if (c == 0xFF) {                                              /* (the menu left: the game's song again if the player played) */
			pl_pend = -1;
			if (pl_on) { pl_on = 0; if (pl_keep && pl_keep->mode) song_start(pl_keep); else song_stop(); }
			cd_level(cd_volume); continue; }
		/* (docs/47: the menu's MUSIC PLAYER - E0h + n songs[n], EFh its stop; at the menu's level, the effects off) */
		if (c >= 0xE0 && c <= 0xEF) {
			if (!pl_on) { pl_on = 1; pl_keep = fade_at ? 0 : cur; }
			/* (docs/59: the drive stopped first and the new track asked for 8 blanks later, then checked once after 1.5 s -
			   on the console the player played no track or the one asked for before; in Ymir every track was right) */
			song_stop(); pl_pend = -1;
			if (c != 0xEF && c - 0xE0u < sizeof songs / sizeof songs[0]) { pl_pend = c - 0xE0; pl_t = *NCV(&gm_vbl); pl_chk = 0; }
			continue; }
		if (c == 0x20) { song_stop(); fx_stop_all(); continue; }      /* (stop: the song and the effects - MAME) */
		if (c == 0x21) { if (cur) fade_at = (int)*NCV(&gm_vbl); continue; }   /* (the song fades out over ~7 s) */
		int k = -1;
		for (unsigned i = 0; i < sizeof songs / sizeof songs[0]; i++) if (songs[i].cmd == c) k = (int)i;
		if (k >= 0) { song_start(&songs[k]); gm_snd_stat[2]++; continue; }
		if (fx_of[c] >= 0) { fx_play(fx_of[c]); gm_snd_stat[1]++; }
	}
	*NCV(&q_r) = r;
	uint32_t now = *NCV(&gm_vbl);
#ifdef SND_TEST                             /* (a test in Ymir without a pad: songs and a fade at set times) */
	{ static int st; static const uint16_t at[] = { 600, 1500, 2400, 3300 }; static const uint8_t cm[] = { 0x01, 0x05, 0x21, 0x0B };
	  if (st < 4 && now >= at[st]) gm_snd_push(cm[st++]); }
#endif
	if (pl_pend >= 0 && pl_on) {                 /* (docs/59: the player's track, 8 blanks after the drive was stopped) */
		if (!pl_chk && now - pl_t >= 8) { song_start(&songs[pl_pend]); cd_level(7); pl_chk = 1; pl_t = now; }
		else if (pl_chk == 1 && now - pl_t >= 90) { pl_chk = 2; if (cd_status() != JO_CD_DRIVE_PLAY && cur == &songs[pl_pend]) { song_start(cur); cd_level(7); } pl_pend = -1; }
	} else pl_pend = -1;
	if (fade_at) {
		int lv = 7 - (int)(now - (uint32_t)fade_at) / 60;
		if (lv < 0) { song_stop(); cd_volume = 0; }
		else if (lv != cd_volume) { cd_volume = lv; cd_level(lv); }
	}
	/* a song with a loop: its first pass ends - the loop, repeated (the status asked every quarter second) */
	if (cur && cur->mode == 2 && (int)(now - (uint32_t)cd_poll) >= 15) {
		cd_poll = (int)now;
		int st = cd_status();
		if (st == JO_CD_DRIVE_PLAY) cd_played = 1;
		else if (cd_played && (st == JO_CD_DRIVE_PAUSE || st == 0x02)) {
			cd_played = 0;
			cd_play_fad(toc[cur->track] + LOOP_FROM, loop_n(cur), 1);
		}
	}
}
