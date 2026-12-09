# 53 - The 21-pin Fenrir's DirectBoot; V35

8 Dec 2026. The owner: V34 "I still have to press restart at the Fenrir loading screen. So nothing changed for Fenrir."
"I dont have Saroo" - SAROO is not his; it is not to be talked about without changes to show.

## 1. What is known

- His video `2026-12-08_16-06-15.mp4` (V30): the 21-pin console boots the cart first (Pseudo Saturn Kai Lite V6.411a),
  which boots the Fenrir's menu; R-Type launched from that menu stays on the Fenrir's LOADING screen (its DirectBoot,
  which skips the BIOS). Our program never starts there - its loading picture never comes up. After a reset the cart
  boots the same disc through the BIOS and the game runs.
- The Fenrir's loader is not open source; nothing found says what DirectBoot reads that the BIOS does not.
  retrorgb: "a few games have issues with direct-boot" - the Fenrir's launch choices B (through the BIOS) and C (boot
  the cartridge) are the other ways. C is the owner's reset done by the Fenrir.
- An itch.io support thread: a game hung at its "now loading" on a Fenrir with Pseudo Saturn Kai in the cartridge
  port; taking it out and booting from the official Fenrir menu cured it. This console has Pseudo Saturn Kai in its
  port (it is also its 4 MB cart).
- Satiator's open menu (lifning/satiator-menu `jhloader.c`), a loader of the same kind: it reads the header, rewrites
  the area codes for the console, and calls the BIOS's boot. Our header is standard there (security code 0x100-0xDFF,
  four area segments from 0xE00, then Jo Engine's three-instruction jump to the first file).

## 2. V35

V34 with a product number in the header (`T-RTLEO01`, offset 0x20; Jo Engine leaves it blank) and the header's version
V0.035; the version on the stop report and CREDITS 35 (`tools/patch/v35_prodno.py`). A guess: a loader that keys on
the product number (a save of its own, a database) had nothing to key on. The BIOS does not read it. Ymir: the same
picture as V34 at frame 3,600. Kit `work_claude\game_v35` (`build\game.iso` md5 `0d43c661...`).

**What it will not do / not known:** whether DirectBoot then starts the game. If it does not, the launch choice C (or
B) is the way on that console.
