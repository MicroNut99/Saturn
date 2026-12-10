# 60 - The final build: V42

9 Dec 2026, the owner: "V.30 isnt the final build anymore. V.42 is".

**V42** (kit `work_claude\game_v42`, `build\game.iso` md5 `62d717f2...`) is the final build, and this repository's
source is V42's. It is V30 (docs/55) with:

| | what | notes |
|---|---|---|
| V37 | CREDIT LIMIT in the options (FREE / 1-9) | docs/56 (the build workspace rebuilt from the V30 disc and MAME) |
| V39 | SAROO's fix built in: the 4 MB cart's A-bus timing (0x23301FF0) not written on a SAROO. SAROO is found by its save code at 0x06000358 (0x02xxxxxx), then its ID register 0x25807000 = "SR" | docs/57 |
| V40 | the initials entry: A / B / C a letter, START walks to END; the entry's record found by its bytes | docs/58 |
| V41 | the music player: the drive stopped, then the track asked for and checked | docs/59 |
| V40-V42 | CREDITS: the SH-2 by Fable; the SAROO fix by @yzbyu76, Analog Memories TV, Giufa_Online and TrekkiesUnite118; the run's figures gone | docs/58-59 |

What runs it (README):
- Fenrir 20-pin: works.
- Fenrir 21-pin: start with Z or C (DirectBoot, A, is the Fenrir's and never hands over, docs/54).
- CD-R: V30 reported working; V42 not reported yet.
- SAROO: the fix is built in; not reported yet (the owner, 19:32: "nothing except the PR from saroo has been
  reported yet" - a pull request to SAROO to make its 4 MB cart take Sega's own A-bus timing).

The build: docs/56 section 3 (`rtwork`, backed up in `work_claude\rtwork_backup`).
