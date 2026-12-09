# Changelog

## 1.0 (2026-12-09)

First public release. Everything in it is described in the [release notes](RELEASE_NOTES.md)
([português](RELEASE_NOTES.pt-br.md)):

- 2,401 cut CPS2 animation frames restored for player 1 and 1,564 for player 2, converted from your own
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
