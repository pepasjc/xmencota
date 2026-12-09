# X-Men: Children of the Atom Restored 1.0

Released December 09, 2026.

X-Men: Children of the Atom started Capcom's Marvel and VS series, and its 1998 PlayStation port by Probe
(Acclaim) was the weakest home version. To fit the fighters into 2 MB of RAM, Probe cut thousands of
animation frames; fights load for about 16 seconds and run well below 60 frames per second; the Saturn's
extra modes never made it over. Restored 1.0 fixes that on a stock 2 MB PlayStation, and uses the 8 MB
expansion when an emulator or MiSTer has it.

Video: https://youtu.be/Nm4XG9-uP2k

Patcher: https://pepasjc.github.io/xmencota/

## What's new compared to the 1998 disc

### Restored arcade animation

- **2,401 cut CPS2 frames restored for player 1 and 1,564 for player 2**, out of the 4,423 frames Probe
  cut from the 12 regular fighters. Player 2's overlay slot in RAM is smaller, so it gets fewer.
- The frames are converted from **your own CPS2 arcade set** when you build the image, and stored with
  a new sprite codec (DSM1) that a patched decoder in the game reads one 16x16 tile at a time.
- **EX OPTIONS → ARCADE FRAMES ON / OFF** switches back to the 1998 frames (from the next fight).

### Up to 60 FPS

Frames per second in VERSUS fights, 25 seconds of scripted play on SwanStation, 2 MB unless noted:

| Fight | 1998 disc | Restored 2 MB | Restored 8 MB |
|---|---:|---:|---:|
| Wolverine vs Storm | 37.1 | **59.5** | 59.7 |
| Cyclops vs Colossus | 38.4 | **59.8** | 59.8 |
| Juggernaut vs Spiral | 44.9 | **58.6** | 59.7 |
| Silver Samurai vs Sentinel | 27.5 | **57.8** | 57.0 |
| Cyclops vs Sentinel, Hyper X spam | 28.6 | **55.8** | 57.1 |

How: a hash table in place of Probe's tile cache table, a tile decoder that writes the PS1's own pixel
order, a palette converter that skips unchanged palettes, faster GPU primitive submission, and on 2 MB
"chasing the DMA": the next frame's drawing list is built behind the GPU while it still reads the current
one, instead of after it. That alone took the heaviest Sentinel fight from 41.5 to 58.0 FPS on 2 MB.

### Faster loading than the original, even on 2 MB

VERSUS, Wolverine vs Storm, the same scripted picks on each version (SwanStation):

| | 1998 disc | Restored 2 MB | Restored 8 MB |
|---|---:|---:|---:|
| PRESS START → fighter select | 7.56 s | 7.31 s | **1.50 s** |
| Fighters picked → fight | 16.50 s | 15.15 s | 13.02 s |
| Rematch: picked → fight | 16.50 s | 15.13 s | **6.90 s** |

The restored disc reads more data than the original (bigger fighters, bigger voice banks) and still
loads faster: duplicate directory searches and forced waits are gone from the CD loader, and the sound
banks go to the sound chip by DMA instead of 64 bytes at a time.

### 8 MB mode

On an emulator or MiSTer set up with 8 MB of RAM, the title screen shows **8MB RAM**. Menus, screens
and stages are kept in memory (compressed), fighters stay in memory between fights, and each
fighter's tiles are decoded only once. Menus open at once and rematches load in about 7 seconds.
On a stock 2 MB console the same image plays as the 2 MB version.

### The arcade opening, rebuilt

The arcade/Saturn attract opening plays after the Capcom logo: 17 scenes, 20.5 seconds at 60 FPS,
drawn by the PlayStation's GPU with its own music. START, X or O skips it.

### Better voices

94 voice and effect samples are replaced with versions taken from the arcade's QSound sound ROM at up to
22,050 Hz (the port's were lower quality). Also built from your arcade set.

### New modes and options

- **Survival** and **Group Battle**, modeled on the Saturn version. Survival: one-round fights in a
  row, life carries over with a small refill, best record saved. Group Battle: 1P vs CPU or 1P vs 2P,
  teams of up to 5, picked by hand or AUTO.
- **Juggernaut, Magneto and Akuma** on a new third row of the character select, for both players, in Arcade
  and Versus (EX OPTIONS → HIDDEN CHARACTERS).
- **ARCADE AI: FAIR** (the default) makes the CPU react less often in the early Arcade and Survival
  stages, rising stage by stage; the HARD and HARDEST difficulty settings and ARCADE AI: ARCADE keep
  Capcom's AI exactly as it is.
- **EX OPTIONS** in the title menu: ARCADE FRAMES, HIDDEN CHARACTERS, ARCADE AI, INFINITE X-POWER,
  ACHIEVEMENT POPUP, FPS METER. Saved to the memory card.
- **40 built-in achievements worth 600 points**, with unlock banners and an ACHIEVEMENTS page in the
  title menu, saved to the memory card. They unlock only in real matches (not in the demo, not with
  INFINITE X-POWER on).
- The title menu now has seven entries: ARCADE MODE, VERSUS MODE, SURVIVAL MODE, GROUP BATTLE,
  ACHIEVEMENTS, EX OPTIONS, OPTIONS. The Acclaim / Probe / legal screens are skipped.

### Bug fixes

- **Sprite parser:** a signed byte load (`lb`) where an unsigned one (`lbu`) belongs made sprite parts
  more than 8 tiles tall come out wrong; fixed in all three descriptor paths.
- **ARCADE FRAMES OFF froze the match on ROUND 1** when player 2 used a fighter: player 2's BIN has its
  own frame layout, so it now gets its own frame table.
- **NOW LOADING** was drawn over the new title menu when a load started from the title; it is moved
  below the menu there (and left out in 8 MB mode).
- **INFINITE X-POWER / X-POWER OVERDRIVE** set the gauge one step past its true maximum (142): Hyper X
  moves were blocked and Magneto's aura looped until the game ran out of objects. Fixed.
- **A crash when the drawing list filled up** with a flipped sprite next: a branch sat in another
  branch's delay slot in the patched sprite code. Fixed, and the build now checks every assembly file
  for it.

## How to get it

No game data is included. You build the image from your own disc and your own arcade set with the
browser patcher: https://pepasjc.github.io/xmencota/, or the `xmencota-restored-patcher.html` attached to
this release (the same page as one file). It runs on your computer and nothing is uploaded.

You need:

- **The disc:** X-Men: Children of the Atom (USA) (SLUS-00044), a Redump dump: the `.bin` of all 19
  tracks in one file, 532,198,800 bytes, SHA-1 `ef5e633f0f360d31ce610de54035ad436dfc83fd`. Redump's
  split-track dump has to be merged into one `.bin` first. An `.iso`, another release or an already
  patched image is refused, with the reason.
- **The arcade set:** CPS2 `xmcota.zip` (MAME / FBNeo, Euro 950331). Its 20 files are found by CRC-32 and
  size, so their names do not matter. A clone zip (such as `xmcotau`) works only together with its
  parent `xmcota.zip`.

Open the patcher page, pick the two files, download the `.bin` and `.cue`. It needs a desktop browser
with about 1 GB of free memory; the build takes about a minute and a half.

The result is `X-Men - Children of the Atom (USA) [Restored v1.0].bin` / `.cue`, one image for 2 MB
and 8 MB consoles. The page checks it against the release: SHA-1
`ba4b97786e7f5d3f9563d8893ee407215c1a1120` (541,185,792 bytes).

A command-line builder that makes the same image will be published together with pepa-tools, the
toolkit it is built on.

## Compatibility

- **Emulators:** checked by the project's automatic tests on SwanStation (2 MB and 8 MB) and Beetle PSX
  (2 MB). DuckStation should behave like SwanStation (the same emulator family) but is not in the
  automatic tests. 8 MB mode needs an emulator option such as "Enable 8MB RAM" (SwanStation,
  DuckStation) or a MiSTer set up for it.
- **MiSTer:** boot, title and attract screens were checked during development.
- **PS1 hardware:** the final image was play-tested on a PS1 with a PSIO.
- **PS2 (POPStarter / OPL):** tested, plays without any `CHEATS.TXT` (see below). On PS2 the disc's
  original opening movie plays instead of the restored one.
- **PS3 (webMAN, PSX ISO):** tested, plays with the same safe profile as on PS2 POPS (see below), with
  no black lines in fights. A PS2 playing the disc in its PS1 mode takes the same profile.
- **PSP / PS Vita (Adrenaline):** tested as a PS1 EBOOT (e.g. made with pop-fe, which converts the
  CD audio to ATRAC3) on a PS Vita: every feature works (achievements, saves, restored opening).

## PS2 (POPStarter / OPL) and PS3

- PS2 POPS needs no `CHEATS.TXT`. The release zip still has one in `PS2 OPL/` (two lines,
  `$SAFEMODE` and `$COMPATIBILITY_0x04`); you can put it (name in upper case) in the game's
  POPStarter folder, `POPS/<VCD name without .VCD>/`, but it is optional. (The original game ends each
  frame with a race that POPS loses without `$COMPATIBILITY_0x04`: a black menu and a blinking picture.
  This image fixes the race, on every console.)
- The image detects PS2 POPS, and the PS1 mode of a PS2 or PS3 (by its BIOS date), when it starts and
  then turns off what those hosts handle badly or what has no use there: achievements (no checks, no
  unlock banners; the ACHIEVEMENTS page says NOT AVAILABLE ON PS2/PS3),
  memory card saves (EX OPTIONS work but are not saved), and three of the 2 MB speed-ups in favour of
  the original game's code (the screen flip, the order of drawing and waiting for the GPU, and how
  graphics are uploaded). The restored frames, the 60 FPS mode, hidden characters, Survival and Group
  Battle stay on. The FPS meter (EX OPTIONS) stays available.
- The opening is the disc's original opening movie: the restored opening plays in slow motion under
  POPS.
- On PS3 nothing needs to be set up: the image takes this profile by itself. Tested with webMAN
  (PSX ISO): no black lines in fights.
- Known on PS2 POPS: occasional black lines in fights, as in the original game on POPS. No slowdown.

## Known issues

- Hyper X moves in Sentinel fights still drop below 60 FPS on 2 MB at times (55.8 FPS average in the
  test above).
- Player 2 has fewer restored frames than player 1 (1,564 against 2,401); Sentinel uses the port's frames.
- A few files that grew (some fighters, their sound banks, the select screen) now sit after the movies
  on the disc, so loading them costs a longer seek. Loading is still faster than the original overall.
- With 8 MB, the boot to the title screen takes longer (51.3 s against 41.5 s on 2 MB in the test
  above, measured from power-on) because menus and stages are loaded into memory
  then.

How it all works: [docs/patch.md](https://github.com/pepasjc/xmencota/blob/main/docs/patch.md) and
[docs/architecture.md](https://github.com/pepasjc/xmencota/blob/main/docs/architecture.md).

Not affiliated with or endorsed by Capcom, Marvel or Acclaim. The patch contains no game data.
