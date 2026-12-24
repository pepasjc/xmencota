# X-Men: Children of the Atom Restored 1.1

Adds the arcade endings, a Training mode and more of the cut CPS2 animation to the restored PlayStation
port. Runs on a stock 2 MB PlayStation; uses 8 MB RAM when the emulator or MiSTer has it.

- Patcher: https://pepasjc.github.io/xmencota/ (or `xmencota-restored-patcher.html` from this release)
- Details: [README](https://github.com/pepasjc/xmencota#readme)

## Changes in 1.1

- The 13 arcade endings and the arcade staff roll, with the arcade's sound.
- TRAINING in the title menu: dummy settings, recording, input display, damage, frame data, hitboxes.
- More arcade animation on 2 MB: 3,334 of the 4,423 cut frames for player 1 and 2,758 for player 2.
- On 8 MB, all 4,423 cut frames for both players, in every mode.
- Sentinel has arcade frames: all of his poses on 8 MB, 80 of 1,458 on 2 MB.
- Poses that the arcade holds for more than 255 frames now last as long as in the arcade.
- New default buttons: Square, Triangle and R1 punch; Cross, Circle and R2 kick; L1 presses all three
  punches, L2 all three kicks.
- The title screen shows the version and the RAM mode: `1.1 2MB` or `1.1 8MB`.
- On an 8 MB console, 8MB MODE in EX OPTIONS (ON by default) set to OFF plays the 2 MB game. The choice is
  saved on the memory card.

### Spiral's Metamorphosis

- **2 MB, Versus and Arcade:** the complete arcade Metamorphosis, against every fighter. In Versus, fight on
  player 2's home stage. In Arcade, play on controller 1.
  Voices and effects in these fights play at a lower sample rate (8,000 Hz or more) to make room.
  With Spiral as player 1 against Sentinel the game slows down in busy moments.
- **2 MB, Training, Survival and Group Battle:** the PlayStation port's pictures.
- **8 MB:** the PlayStation port's pictures, in every mode.

### Fixes

- The game could hang on the VS screen when START was pressed.
- Akuma's box on the character select is empty, as in the arcade
  ([#2](https://github.com/pepasjc/xmencota/issues/2)).
- The next-opponent screen in Arcade shows the arcade's ten faces, without the hidden characters' row.
- Walking forward could show the backward walk when the pad reported both directions for a moment.
  Both players are fixed ([#5](https://github.com/pepasjc/xmencota/issues/5)).
- A failed disc read is tried again during loading.
- The memory card menu says NOT SAVED until the card has confirmed the write.
- UNCANNY MASTER no longer unlocks after a continue.

### Known issues

- On a 2 MB PlayStation, fights against Sentinel can run well below 60 FPS. A fix is planned for 1.2.
- On XStation, 1.0 could stop after the opening ([#1](https://github.com/pepasjc/xmencota/issues/1)). 1.1 changes how the opening
  leaves the CD drive. No XStation has confirmed the fix yet.

## What you need

No game data is included. You need these files:

- **Disc:** X-Men: Children of the Atom (USA) (SLUS-00044), Redump dump. Any of these works, and no merge
  tool is needed:

  | Your files | Size | SHA-1 |
  | --- | --- | --- |
  | Track 01 alone | 194,239,920 bytes | `d9f338a72183484fc96bcc643849c3a37fcb1bc0` |
  | All 19 track files, or their folder | | each track is checked |
  | One `.bin` with all 19 tracks | 532,198,800 bytes | `ef5e633f0f360d31ce610de54035ad436dfc83fd` |

- **Arcade set:** CPS2 `xmcota.zip` (MAME / FBNeo, Euro 950331). File names don't matter (matched by
  CRC-32). A clone zip works only together with its parent `xmcota.zip`.

## How to patch

1. Open the patcher page in a desktop browser (2 to 3 GB of free memory). Nothing is uploaded.
2. Pick the disc and `xmcota.zip`. The build takes 2 to 4 minutes.
3. Download the result:
   - From track files: a new Track 01 `.bin` and a `.cue`. Put both beside your original Track 02 to
     Track 19 files and open the new `.cue`. The audio tracks are not changed.
   - From one `.bin`, or from all 19 track files: one `.bin` with `.cue`, and the `.cu2` for a PSIO.

Result: `X-Men - Children of the Atom (USA) [Restored v1.1].bin` / `.cue` / `.cu2`

- Size: 658,164,864 bytes
- SHA-1: `dd58809792487e389eef3e0a4711d4d19f9ada9c`
- Track 01: SHA-1 `41cab79d016514eb6bb076456f179444261578e4`

The page checks the result against these hashes. Memory card saves from 1.0 keep working.

## Where it runs

1.1 has not been tested on PS2, PS3, PSP or PS Vita yet.

- **PS1** (PSIO), **MiSTer**, **emulators** (SwanStation, DuckStation, Beetle PSX). For 8 MB mode,
  turn on the emulator's 8 MB RAM option.
- **PS2** (POPStarter / OPL) and **PS3** (webMAN): no `CHEATS.TXT` needed. Achievements and memory card
  saves are off on these hosts, and the original opening movie plays.
- **PSP / PS Vita** (Adrenaline): PS1 EBOOT, e.g. made with pop-fe.

Not affiliated with or endorsed by Capcom, Marvel or Acclaim.
