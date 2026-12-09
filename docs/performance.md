# Performance

Measured frame rates, frame-time profiles and load times of the restored build, on 2 MB and 8 MB, against
the 1998 disc, the arcade and the Saturn version. How each optimisation works is in
[patch.md](patch.md#60-fps); the stock frame is described in [engine.md](engine.md#the-frame).

## How it is measured

- **Emulator.** SwanStation with 2 MB (or 8 MB) RAM, run headless and scripted.
- **Frame rate.** A battle-live savestate, then 1,500 frames with fixed scripted inputs. FPS = logic
  frames (the game's own frame counter, `0x1F50($s8)`) per second of video time. A "slow" frame is a logic
  frame that stayed on screen for two video frames or more.
- **Profile.** The same run with probes around the frame's stages (sprites, OT build, GPU wait, menus,
  decode), in milliseconds per logic frame.
- **Loads.** VERSUS, Wolverine vs Storm, first load, traced per file by watching `CdReadFile`'s
  `CdlFILE` at `0x800CCFC0`; frames at 59.82 Hz.

The scenes are part of the automatic tests ([testing.md](testing.md)), with thresholds, so a regression
fails the build.

## Two steps

The 1998 disc runs Silver Samurai vs Sentinel at about 27.5 FPS and Wolverine vs Storm at 37 FPS (see the
[benchmark](#versus-benchmark-five-versions) below). The patch got to 60 in two steps:

1. **Codec and drawing.** DSM1 tile decoding, the tile hash table, CPU tile uploads, palettes converted
   and uploaded only when changed, register-based emitters. With these most fights ran
   near 60 FPS on 2 MB, but Sentinel fights still ran at about 41.
2. **The 2 MB pipeline.** Deferring the tile and palette uploads until the GPU is done, and building
   the next OT behind the DMA (the chase), so the CPU and the GPU work at the same time. (8 MB already
   deferred them and had a second OT.)

The test scenes and the profile below measure the second step: "before" is the restored build with
step 1 only, "after" the release.

## Frame rate on 2 MB

| Scene | Before | After |
|---|---:|---:|
| heavy: Silver Samurai vs Sentinel, normal moves | 41.5 FPS, 44% slow | **58.0 FPS, 3.2% slow** |
| hyper: Cyclops vs Sentinel, Hyper X moves | 44.4 FPS, 34% slow | **55.7 FPS, 7.3% slow** |
| regular: Wolverine vs Storm | 59.5 FPS, 0.5% slow | 59.5 FPS, 0.5% slow |

On 8 MB, which already had a second OT, the heavy scene ran at 58.1 FPS (3.0% slow) before and 57.1
(4.7%) after. The chase is off on 8 MB, and the same result comes back with its wrappers disabled, so the
difference is the savestate (re-made for each build), not the change. The hyper scene on 8 MB: 57.1
before, 57.2 after.

## Where the time went

Heavy scene, ms per logic frame (16.7 ms is one video frame):

| Stage | 2 MB before | 2 MB after | 8 MB before |
|---|---:|---:|---:|
| sprites (list, decode, VRAM and palette uploads) | 11.68 | 2.76 | 2.02 |
| OT build (sprite passes and backgrounds) | 7.63 | 10.99 | 8.00 |
| waiting for the GPU (flush) | 8.34 | 0.32 | 0.44 |
| menus, banners and VSync | 3.33 | 2.35 | 5.68 |
| of which tile decode (DSM1) | 1.06 | 0.82 | 0.15 |
| whole frame | 24.08 | 17.31 | 16.96 |

Reading it:

- **The decoder was not the problem:** DSM1 takes about 1 ms per frame, and in fights the stock chunk
  decoders make no calls at all.
- **The single OT was.** Frame N+1's OT could only be built after the GPU had finished frame N, and the
  tile and palette uploads (counted under "sprites") had to wait for the GPU too. So the GPU's drawing
  (about 11 ms in Sentinel fights) and the OT build (7.6 ms) ran one after the other.
- **After,** the uploads are deferred and the OT build runs while the GPU draws. The build itself looks
  slower (7.6 → 11.0 ms) because it now includes waiting on DMA2 when it catches up, but that time is no
  longer added to the GPU's: the wait for the GPU fell from 8.3 to 0.3 ms.
- **8 MB** decodes almost nothing (RAW128 pools) and builds into a second OT. Its larger "menus and VSync"
  row is mostly the frame waiting for the next VBlank: it finished early.

## VERSUS benchmark, five versions

The same VERSUS route on every version: same button presses, same fighters. The PlayStation builds on
SwanStation, the arcade on FBNeo, the Saturn version on Beetle Saturn; seconds at each machine's own
refresh rate.

| Seconds | PS1 1998 | CPS2 | Saturn | Restored 2 MB | Restored 8 MB |
|---|---:|---:|---:|---:|---:|
| power-on → title | 42.41 | 8.22 | 34.43 | 41.47 | 51.30 |
| PRESS START → fighter select | 7.56 | 0.20 | 6.00 | 7.31 | 1.50 |
| fighters confirmed → fight | 16.50 | 2.87 | 12.75 | 15.15 | 13.02 |
| the same load, second time | 16.50 | 2.87 | 11.62 | 15.13 | 6.90 |

Frame rate over 25 seconds of scripted play (average / 1% low). On the PlayStation builds a new frame
means the logic counter moved; on CPS2, the arcade's counter; on the Saturn, that the picture changed
(so its numbers are a lower bound). Juggernaut cannot be picked on the original disc, the arcade or the
Saturn; there his character number is written into RAM while the fight loads.

| FPS | PS1 1998 | CPS2 | Saturn | Restored 2 MB | Restored 8 MB |
|---|---:|---:|---:|---:|---:|
| Wolverine vs Storm | 37.1 / 20 | 59.6 / 60 | 57.8 / 30 | 59.5 / 60 | 59.7 / 60 |
| Juggernaut vs Spiral | 44.9 / 30 | 59.6 / 60 | 52.0 / 15 | 58.6 / 30 | 59.7 / 60 |
| Cyclops vs Colossus | 38.4 / 30 | 59.6 / 60 | 58.9 / 30 | 59.8 / 60 | 59.8 / 60 |
| Silver Samurai vs Sentinel | 27.5 / 15 | 59.6 / 60 | 56.9 / 30 | 57.8 / 30 | 57.0 / 30 |
| Cyclops vs Sentinel | 28.6 / 15 | 59.6 / 60 | 58.0 / 30 | 55.8 / 30 | 57.1 / 30 |

On 2 MB, Juggernaut vs Spiral drops 31 frames out of 1,487; on 8 MB, four in the whole match. These runs
are full matches with different scripts from the 1,500-frame test scenes above, so the Sentinel numbers
differ slightly.

## Load times

Wolverine vs Storm in VERSUS on 2 MB, in frames:

| | 1998 disc | restored files, stock loader | restored |
|---|---:|---:|---:|
| fighters picked → fight | 985 (16.5 s) | 1,071 (17.9 s) | **904 (15.1 s)** |
| title → select screen | 452 (7.6 s) | 511 (8.5 s) | **437 (7.3 s)** |

The restored fighter files are larger and read at CD speed (Wolverine's player 1 file is 81 KB larger,
about 15 frames), but most of the load was the sound banks: the game uploads them to sound RAM by I/O at
about 1.2 KB per frame. Wolverine's stock bank took 54 frames, Storm's 88; the upgraded banks (20 and
15 KB larger) took 71 and 101. By DMA each takes about one frame. With one directory search per file
instead of two, the restored build loads faster than the 1998 disc.

The test scene that checks this (select screen load and battle load) measures 485 and 1,351 frames with
I/O uploads and 411 and 1,156 with DMA.

Some files that grew (three player 2 fighters, two sound banks, `B\INIT.BIN`, `B\SEL.BIN`) were moved
past the movies, near LBA 82,400 to 83,300, and pay a longer seek: a few frames each.

On 8 MB the menus, screens and stages come from the preload archive, and a rematch loads its fighters
from RAM (6.90 s instead of 16.50). The price is the boot: the archive read makes power-on to title
51.30 s instead of 41.47.

The restored power-on times include the two boot cards (pepasoft logo, then the X-Men card): measured on
SwanStation, the game's own code starts 301 frames (5.03 s) later than on a build with the logo card only,
on 2 MB and 8 MB alike. Pressing START or X on the cards skips most of that.

## What was tried and dropped

- **Culling blank tiles** before the OT: under 0.2 ms saved.
- **A second OT on 2 MB:** it needs about 55 KB of RAM; there is none free in a fight (Sentinel's file
  leaves 45 KB).
- **Building player 2's OT earlier, or splitting the passes:** no gain.
- **DSX**, a denser codec for fighters that did not fit in DSM1: retired; every bank is DSM1 and the build
  fails instead of falling back.
