# Changelog

## 1.1 (2026-12-23)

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

Image SHA-1 `dd58809792487e389eef3e0a4711d4d19f9ada9c` (658,164,864 bytes).

## 1.0 (2026-12-09)

First public release. Everything in it is described in the [release notes](RELEASE_NOTES.md)
([português](RELEASE_NOTES.pt-br.md)):

- 2,401 cut CPS2 animation frames restored for player 1 and 1,564 for player 2, converted from your
  arcade set at build time, with a new sprite codec (DSM1); EX OPTIONS → ARCADE FRAMES OFF plays with the
  1998 frames.
- Up to 60 FPS on a stock 2 MB console (most fights 58–60 FPS; the 1998 disc runs at 27–45).
- Faster loading than the 1998 disc on 2 MB; 8 MB mode with menus, stages and fighters kept in memory
  (rematch 6.9 s instead of 16.5 s).
- The arcade opening rebuilt for the PlayStation GPU (17 scenes, 60 FPS).
- 94 voices and effects upgraded from the arcade's QSound ROM.
- Survival and Group Battle; Juggernaut, Magneto and Akuma on a third select row.
- EX OPTIONS (ARCADE FRAMES, HIDDEN CHARACTERS, ARCADE AI, INFINITE X-POWER, ACHIEVEMENT POPUP, FPS
  METER) and 40 built-in achievements (600 points), saved to the memory card.
- PS2 / PS3 safe profile: PS2 POPStarter / OPL (COP0 PRid `0x200`) and the PS1 mode of a PS2 or PS3 (BIOS
  date 2001 or later) are detected at boot and take the stock code for the hooks they handle badly; no
  memory card saves or achievements there, the original opening movie.
- The 1998 frame end's `DrawOTag` / `ClearOTag` race fixed on every console (`ot_draw_copy`): PS2 OPL
  plays without `CHEATS.TXT`, the PS3 shows the menu and plays with no black lines in fights.
- Fixes: the port's signed sprite-size load, ARCADE FRAMES OFF player-2 freeze, NOW LOADING over the
  title menu, the X-Power maximum (142), a branch in a delay slot in the sprite code.
- Tested on a PS1 with PSIO, a PS2 with OPL (no `CHEATS.TXT`), a PS3 with webMAN (PSX ISO) and a PS Vita
  with Adrenaline (a pop-fe EBOOT, every feature). Image SHA-1 `ba4b97786e7f5d3f9563d8893ee407215c1a1120`
  (541,185,792 bytes).
