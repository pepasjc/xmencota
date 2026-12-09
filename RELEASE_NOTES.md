# X-Men: Children of the Atom Restored 1.0

Released December 09, 2026.

Restores the cut CPS2 animation frames to the PlayStation port, with fights at up to 60 FPS, faster
loading, the arcade opening, arcade voices, Survival and Group Battle, the hidden characters, EX OPTIONS
and 40 achievements. Runs on a stock 2 MB PlayStation; uses 8 MB RAM when the emulator or MiSTer has it.

- Patcher: https://pepasjc.github.io/xmencota/ (or `xmencota-restored-patcher.html` from this release)
- Video: https://youtu.be/Nm4XG9-uP2k
- Details: [README](https://github.com/pepasjc/xmencota#readme)

## What you need

No game data is included. You need your own files:

- **Disc:** X-Men: Children of the Atom (USA) (SLUS-00044), Redump dump with all 19 tracks merged into
  one `.bin`.
  - Size: 532,198,800 bytes
  - SHA-1: `ef5e633f0f360d31ce610de54035ad436dfc83fd`
- **Arcade set:** CPS2 `xmcota.zip` (MAME / FBNeo, Euro 950331). File names don't matter (matched by
  CRC-32). A clone zip works only together with its parent `xmcota.zip`.

## How to patch

1. Open the patcher page in a desktop browser (about 1 GB of free memory). Nothing is uploaded.
2. Pick the disc `.bin` and `xmcota.zip`.
3. Download the `.bin` and `.cue` (the build takes about a minute and a half).

Result: `X-Men - Children of the Atom (USA) [Restored v1.0].bin` / `.cue`

- Size: 541,185,792 bytes
- SHA-1: `ba4b97786e7f5d3f9563d8893ee407215c1a1120`

The page checks the result against this hash.

## Where it runs

- **PS1** (PSIO), **MiSTer**, **emulators** (SwanStation, DuckStation, Beetle PSX). For 8 MB mode,
  turn on the emulator's 8 MB RAM option.
- **PS2** (POPStarter / OPL) and **PS3** (webMAN): no `CHEATS.TXT` needed. Achievements and memory card
  saves are off on these hosts, and the original opening movie plays.
- **PSP / PS Vita** (Adrenaline): PS1 EBOOT, e.g. made with pop-fe. All features work.

Not affiliated with or endorsed by Capcom, Marvel or Acclaim.
