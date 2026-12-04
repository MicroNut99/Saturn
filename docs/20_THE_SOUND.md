# 20 - the sound: game build V3 (4 Dec 2026)

The M92's sound board (a V35 with a YM2151 and the GA20 PCM chip) is not emulated. The program's commands to it
(port 00h, a byte) are done by the Saturn instead, as R-Type Leo 32X MD+FX does them on its cart (its docs/03, 08, 13):
**the songs are CD audio tracks** (the owner's soundtrack, `S:\!\Saturn\music\mdplus\Track02-11.wav`), **the effects
are MAME's own sound of each command**, recorded alone and played by the SCSP. Kit
`S:\!\Saturn\work_claude\game_v3\` (`game.cue` / `game.bin`, 312 MB; game data, never committed).

## 1. The commands (MD+FX docs/03, measured in MAME)

| Command | What | Here |
|---|---|---|
| 0x08 | the coin / start tune, once | track 2, once |
| 0x01, 0x02, 0x0A, 0x0C | Area 1, Area 2, the final area, the name entry | tracks 3, 4, 8, 11: the first 25 s + one loop once, then that loop again and again (the loop as MD+FX docs/13 found it in these files: 119.966, 179.956, 59.985, 31.467 s) |
| 0x03, 0x04, 0x09, 0x05 | Areas 3, 4, 5, the boss | tracks 5, 6, 7, 9, the whole track again and again (no clean loop in the file) |
| 0x0B | the ending, once | track 10, once |
| 0x20 | stop | the song stops, every effect keyed off (MAME silences both) |
| 0x21 | fade | the CD audio level down one step (-6 dB) a second, stopped after 7 s (MAME: ~7 s) |
| 0x06, 0x07, 0x28, 0x2F, 0x40-0x9F | effects and the two 2 s jingles | SCSP |

## 2. The effects (`tools/snd`)

- `rec.sh` + `eff.lua`: MAME 0.264 records each command alone (the main CPU suspended at frame 400, the command at 403,
  4 s), 11,025 Hz. 100 commands in 2.5 minutes; 98 sound (0x4D and 0x80 are silent).
- `pack_snd.py` -> `SND.BIN`: each cut to its sound (1 % of the loudest peak), one gain for all (the game's own
  balance), 8-bit. 57 s of effects at 11,025 Hz is 631 KB - more than the SCSP's 512 KB of RAM, and the cart and the
  work RAM are full (docs/18). **An effect longer than 0.54 s is resampled to 7,350 Hz** (2 % of the effects' energy
  is above 3.7 kHz): 40 of 98, 472 KB in all.
- On the Saturn (`snd.c`): `SND.BIN` is read first through the V33's memory and copied to the SCSP's RAM; the SCSP's
  68000 is stopped (no sound driver: the SH-2 sets the slots itself); the BIOS's DSP echo cleared. An effect takes one of
  12 slots (the same command again takes its own slot back), 8-bit, no loop, at 11,025 Hz (OCT -2) or 7,348 Hz (OCT -3,
  FNS 341).
- The level: MAME's song 0x01 is RMS 4,450, its effects' median RMS 5,959; the soundtrack's Track03 is RMS 4,770 (the
  owner's file, measured on his PC). SND.BIN is at 1.53 times MAME's effect level, so the slots play at -3.75 dB
  (TL 10) and the CD at 0 dB: the balance of MAME's mix. **Measured, not heard** - the console decides.

## 3. The songs (`snd.c`)

The program's commands are queued by the master (`glue.c`, the port write) and done by the slave once a loop (between
pictures: at most a frame late). The disc's table of contents is read at the start; a looping song is played by frame
addresses (Play Disc with a frame range, 0x0F: repeat without end) - the first 25 s + one loop once, then the loop's
range repeated, the change made when the CD block reports the first play ended (asked every quarter second).

The disc: `tools/snd/make_disc.sh` puts `game.iso` (the build's data track) and the ten WAV files into one
`game.bin` + `game.cue` with Jo Engine's own converter (built from the owner's `joengine-master`), on the owner's PC
where the tracks are: data track, 2 s, the songs as tracks 2-11.

## 4. In Ymir (`ymir_run YMIR_WAV=<file>`: the SCSP's output to a WAV, new)

- Effects in the attract mode: 3-13 a run (the demo sends few; MAME's attract has no song).
- A test build (`EXTRA=-DSND_TEST`: commands at set times, short test tones as tracks): 0x01 plays track 3 by frame
  range and runs on into tracks 4, 5 as a range past a short track should; 0x05 repeats track 9; 0x21 fades
  4,242 -> 2,745 -> 1,377 -> 691 -> 346 a second.
- Ymir starts each track about 2 s early (the end of the track before is heard) - Jo's own play by track number and our
  play by frame address alike, so it is Ymir's handling of the disc's gaps, not the program's. To watch for on the
  console: the first 2 s of a song.
- The pictures: 6,740 of 6,976 M92 frames with the console model (V2: 6,908 of 7,144); no change.

## 5. Not done

- The songs' loops were not heard in a test (they start 145-205 s in); the console will tell.
- The YM2151 / GA20 balance inside a song (the soundtrack's mix, not the arcade's).
- No pause, no menu yet.

## 6. Next

1. The console: game V3 - the music when a coin is put in and the game started, the effects in play, the balance.
2. The PC check (docs/17) to the end of MAME's run.
3. The menu, the save.
