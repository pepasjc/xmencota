# X-Men: Children of the Atom (PlayStation) Restored v1.0

[![X-Men: Children of the Atom (PlayStation) Restored trailer](https://img.youtube.com/vi/Nm4XG9-uP2k/maxresdefault.jpg)](https://youtu.be/Nm4XG9-uP2k)

A restoration and performance patch for the PlayStation release of X-Men: Children of the Atom, USA
(`SLUS-00044`). Probe's 1998 port cut thousands of arcade animation frames to fit in 2 MB of RAM, ran
its fights at 27 to 45 frames per second and took about 16 seconds to load one. Restored 1.0 puts 2,401
of the cut frames back, runs most fights at 58 to 60 FPS on a stock 2 MB PlayStation, loads faster than
the original, and adds the arcade opening, the Saturn's Survival and Group Battle modes, the hidden
characters on the select screen, EX OPTIONS and 40 built-in achievements. On emulators and FPGA cores
with the 8 MB RAM expansion it keeps menus, stages and fighters in memory.

- **Patch in your browser:** https://pepasjc.github.io/xmencota/
- **Download (offline patcher page and release notes):** https://github.com/pepasjc/xmencota/releases/tag/v1.0
- **Video:** https://youtu.be/Nm4XG9-uP2k

## What it does

- **Restored arcade animation.** 2,401 of the 4,423 CPS2 frames Probe cut from the 12 regular fighters
  are back for player 1, and 1,564 for player 2, whose overlay slot in RAM is smaller. The frames are
  converted from your own CPS2 arcade set when you build the image, and stored with a new sprite codec
  (DSM1) that a patched decoder in the game reads one 16x16 tile at a time. **EX OPTIONS → ARCADE
  FRAMES OFF** switches back to the 1998 frames.
- **Up to 60 FPS.** A hash table in place of Probe's tile cache table, a tile decoder that writes the
  PS1's own pixel order, a palette converter that skips unchanged palettes, faster GPU primitive
  submission, and on 2 MB "chasing the DMA": the next frame's drawing list is built behind the GPU
  while it still reads the current one.
- **Faster loading than the 1998 disc**, on 2 MB too, although the restored disc reads more data: no
  duplicate directory searches or forced waits in the CD loader, and the sound banks go to the sound
  chip by DMA instead of 64 bytes at a time.
- **8 MB mode.** With the RAM expansion, menus, screens and stages are kept in memory (LZ4), fighters
  stay in memory between fights, and each fighter's tiles are decoded only once. The title screen shows
  `8MB RAM`. The same image plays as the 2 MB version on a stock console.
- **The arcade opening, rebuilt.** The arcade/Saturn attract opening plays after the Capcom logo: 17
  scenes, 20.5 seconds at 60 FPS, drawn by the PlayStation's GPU over the disc's own opening music.
  START, X or O skips it.
- **Upgraded voices.** 94 voice and effect samples taken from the arcade's QSound sound ROM at up to
  22,050 Hz, also converted from your arcade set.
- **Survival and Group Battle**, modeled on the Saturn version. Survival: one-round fights in a row, life
  carries over with a small refill, best record saved. Group Battle: 1P vs CPU or 1P vs 2P, teams of up
  to 5, picked by hand or AUTO.
- **Hidden characters.** Juggernaut, Magneto and Akuma on a new third row of the character select, for
  both players, in Arcade and Versus.
- **EX OPTIONS:** ARCADE FRAMES, HIDDEN CHARACTERS, ARCADE AI (FAIR / ARCADE), INFINITE X-POWER,
  ACHIEVEMENT POPUP, FPS METER, saved to the memory card (`BASLUS-00044ACH`). ARCADE AI FAIR (the
  default) makes the CPU react less often in the early Arcade and Survival stages; the HARD and HARDEST
  settings and ARCADE AI: ARCADE keep Capcom's AI as it is.
- **40 built-in achievements worth 600 points**, with unlock banners and an ACHIEVEMENTS page in the
  title menu, saved to the memory card. They unlock only in real matches (not in the demo, not with
  INFINITE X-POWER on).
- **Title menu** with seven entries: ARCADE MODE, VERSUS MODE, SURVIVAL MODE, GROUP BATTLE,
  ACHIEVEMENTS, EX OPTIONS, OPTIONS. The Acclaim / Probe / legal screens are skipped.
- **Bug fixes** in the original port: sprite parts more than 8 tiles tall were drawn wrong (a signed
  byte load where an unsigned one belongs). Bugs found and fixed during the restoration are listed in the
  [release notes](RELEASE_NOTES.md#bug-fixes).

How each part works: see [Documentation](#documentation).

## Frame rate

VERSUS fights, 25 seconds of scripted play on SwanStation, average frames per second:

| Fight | 1998 disc | Restored 2 MB | Restored 8 MB |
|---|---:|---:|---:|
| Wolverine vs Storm | 37.1 | **59.5** | 59.7 |
| Cyclops vs Colossus | 38.4 | **59.8** | 59.8 |
| Juggernaut vs Spiral | 44.9 | **58.6** | 59.7 |
| Silver Samurai vs Sentinel | 27.5 | **57.8** | 57.0 |
| Cyclops vs Sentinel, Hyper X spam | 28.6 | **55.8** | 57.1 |

The 2 MB frame pipeline alone ("chase the DMA", measured with 1,500 scripted frames from a battle
savestate, restored 2 MB before and after):

| Scene | Before | After |
|---|---:|---:|
| Silver Samurai vs Sentinel, normals | 41.5 FPS, 44% slow frames | **58.0 FPS, 3.2%** |
| Cyclops vs Sentinel, Hyper X spam | 44.4 FPS, 34% slow frames | **55.7 FPS, 7.3%** |
| Wolverine vs Storm | 59.5 FPS, 0.5% slow frames | 59.5 FPS, 0.5% |

## Load times

VERSUS, Wolverine vs Storm, the same scripted picks on each version (SwanStation):

| Transition | 1998 disc | Restored 2 MB | Restored 8 MB |
|---|---:|---:|---:|
| PRESS START → fighter select | 7.56 s | 7.31 s | **1.50 s** |
| Fighters picked → fight | 16.50 s | 15.15 s | 13.02 s |
| Rematch: picked → fight | 16.50 s | 15.13 s | **6.90 s** |

With 8 MB the boot to the title screen takes longer, 51.3 s against 41.5 s on 2 MB from power-on,
because the menus, screens and stages are loaded into memory then.

## Where it runs

- **PS1 with 2 MB RAM**: a burned disc or an optical drive emulator such as PSIO (the final image was
  play-tested on a PS1 with PSIO), and emulators without the RAM expansion (SwanStation, DuckStation,
  Beetle PSX).
- **8 MB RAM emulators and FPGA** (SwanStation and DuckStation with "Enable 8MB RAM", MiSTer set up for
  it): detected at boot. The title screen then shows `8MB RAM`. On MiSTer, boot, title and attract were
  checked during development.
- **PS2 with POPStarter / OPL**: tested, plays as it is, no `CHEATS.TXT` needed. (The release zip still
  has one in `PS2 OPL/`, `$SAFEMODE` and `$COMPATIBILITY_0x04`, as an option for the game's POPStarter
  folder `POPS/<VCD name without .VCD>/`.) The image detects PS2 POPS when it starts and turns off
  achievements (the ACHIEVEMENTS page says NOT AVAILABLE ON PS2/PS3), memory card saves (EX OPTIONS work
  but are not saved) and three of the 2 MB speed-ups (the screen flip, the order of drawing and waiting
  for the GPU, and how graphics are uploaded), in favour of the original game's code. The disc's original
  opening movie plays instead of the restored opening, which runs in slow motion under POPS. The restored
  frames, the 60 FPS mode, the hidden characters, Survival and Group Battle stay on. Known: occasional
  black lines in fights, as in the original game on POPS.
- **PS3 (webMAN, PSX ISO)**: tested; nothing to set up. The image recognises the PS3's PS1 mode by its
  BIOS date and takes the same safe profile as on PS2 POPS. No black lines in fights. A PS2 playing the
  disc in its own PS1 mode takes the same profile.
- **PSP / PS Vita (Adrenaline)**: tested on a PS Vita as a PS1 EBOOT made with pop-fe (which converts the
  CD audio to ATRAC3): every feature works, achievements, saves and the restored opening included.

Up to RC4 the PS2 needed `CHEATS.TXT` and the PS3 showed a black menu: the 1998 game ends each frame with
a race that a slow GPU loses. 1.0 fixes the race on every console ([docs/patch.md](docs/patch.md#the-black-screen-race)).

## What you need

Two things of your own. Neither is included in the patch, and nothing is uploaded.

**The disc**, a Redump dump, `.bin` in `MODE2/2352`, all 19 tracks in one file:

| Disc | Redump name | Size | SHA-1 |
|---|---|---:|---|
| USA `SLUS-00044` | X-Men - Children of the Atom (USA) | 532,198,800 bytes | `ef5e633f0f360d31ce610de54035ad436dfc83fd` |

Redump's split-track dump (19 `.bin` files) has to be merged into one `.bin` first. An `.iso`, another
release or an already patched image is refused, with the reason.

**The arcade set**, CPS2 `xmcota.zip` (MAME / FBNeo, Euro 950331). Its 20 files are found by CRC-32 and
size, so their names do not matter: program `xmne.03f xmne.04f xmne.05b xmn.06a xmn.07a xmn.08a xmn.09a
xmne.10b`, sound program `xmn.01a xmn.02a`, QSound samples `xmn.11m xmn.12m`, graphics
`xmn.13m`–`xmn.20m`. A clone zip (such as `xmcotau`) holds only its own program ROMs and works only
together with its parent `xmcota.zip`. No separate `qsound.zip` is needed.

The patched result:

| Image | Size | SHA-1 |
|---|---:|---|
| `X-Men - Children of the Atom (USA) [Restored v1.0].bin` | 541,185,792 bytes | `ba4b97786e7f5d3f9563d8893ee407215c1a1120` |

There is one image for 2 MB and 8 MB consoles.

## How to patch

There is no xdelta patch: an xdelta of the finished image would carry data converted from the arcade
set. The image is built on your computer from your two files.

- **In your browser:** open https://pepasjc.github.io/xmencota/ (or the `xmencota-restored-patcher.html`
  attached to the [release](https://github.com/pepasjc/xmencota/releases/tag/v1.0), the same page as
  one file), pick the disc `.bin` and the arcade zip (both zips for a clone
  set), and download the `.bin` and `.cue`. It needs a desktop browser (Chrome, Edge, Firefox, Safari)
  with about 1 GB of free memory, and takes about a minute and a half. The page downloads its Python
  runtime (Pyodide, numpy, Pillow) once from the jsDelivr CDN; your files are never uploaded, and the page
  contains no game data. It checks the result against the SHA-1 above.
- **Command line:** the command-line builder will be published together with
  [pepa-tools](https://github.com/pepasjc), the shared toolkit it is built on. It makes the same image as
  the page.

Burn or load the `.cue`. Converting the result to CHD with `chdman createcd` works too.

## Documentation

| Document | Contents |
|---|---|
| [docs/engine.md](docs/engine.md) | the original 1998 engine: executable and overlays, memory map, game state, frame loop, drawing and its frame-end race, palettes, sprite banks and tile cache, CD and sound loading, disc layout, the arcade data |
| [docs/architecture.md](docs/architecture.md) | how the patch is built into the game: hooks, where the new code lives, patched sites, overlays patched at load time, 2 MB and 8 MB pipelines, 8 MB memory layout, memory card save, PS2 and PS3, the frame-end race fix, the restored disc, build pipeline and browser patcher |
| [docs/patch.md](docs/patch.md) | every feature end to end: restored frames, ARCADE FRAMES OFF, DSM1, tile cache, 60 FPS, the 2 MB DMA chase, loading, voices, the arcade opening, menus, hidden characters, modes, ARCADE AI, 8 MB mode, PS2 / PS3, the black-screen race and how it was found, bugs found |
| [docs/achievements.md](docs/achievements.md) | the 40 achievements with their exact conditions, how they are checked and saved |
| [docs/ai.md](docs/ai.md) | the CPU AI: rank system, cap tables by region, reaction rolls, why stage 1 is hard, ARCADE AI: FAIR |
| [docs/performance.md](docs/performance.md) | frame rates, frame-time profiles and load times, against the 1998 disc, the arcade and the Saturn |
| [docs/testing.md](docs/testing.md) | the automatic tests (unit, build, scenario), their methods and thresholds, measurements and hardware runs |

## Source code

This repository has the patch's own code, the C and MIPS assembly that runs on the console:

| Path | Contents |
|---|---|
| `asm/cota_port.c` | the main runtime: hooks on the loader and overlays, title menu, hidden characters, 8 MB RAM cache and RAW128 tile arenas, ARCADE FRAMES OFF remap, achievement checks |
| `asm/cota_modes.c`, `asm/cota_modes.h` | Survival, Group Battle, the attract cycle and the title art |
| `asm/cota_ach_data.h` | the 40 achievements (compressed strings, points) and the memory card icon |
| `asm/cota_opening.c` | the native arcade opening player (linked into `XMOVIE_N.EXE`) |
| `asm/cota_pops.c` | PS2 / PS3 gates: stock code paths on PS2 POPS and in the PS1 mode of a PS2 or PS3 |
| `common/ex_ach/` | EX OPTIONS, the ACHIEVEMENTS page, unlock banners, the FPS meter and the memory card save, drawn as GPU primitives in the game's own font (`ex_ach.c`, `psx_osd.c`) |
| `common/ps1/` | PS1 helpers shared with other pepasoft patches: host detection (`psx_host.h`, the C form of `cota_host.S`'s test), the 8 MB RAM probe (`psx_ram8.h`), the LZ4 decoder (`lz4_dec.S`, `lz4_dec.h`) |
| `tools/cota_dsm.S` | DSM1 sprite tile decoder and GP0 tile upload |
| `tools/cota_ht.S` | 2,048-bucket VRAM tile hash table |
| `tools/cota_speed.S` | dirty-palette converter and uploader, `ovl_flush_ot` (frame end) |
| `tools/cota_overlap.S` | CPU/GPU overlap and staged tile uploads |
| `tools/cota_ot_chase.S` | 2 MB "chase the DMA" drawing list build |
| `tools/cota_ot_fast.S`, `tools/cota_ot_turbo.S`, `tools/cota_sprlist.S` | faster sprite and background primitive emitters |
| `tools/cota_spu_dma.S` | sound bank upload by DMA |
| `tools/cota_fair_ai.S` | ARCADE AI FAIR |
| `tools/cota_host.S` | `cota_safe_host`: the PS2 / PS3 check behind every gate (PRid `0x200` or a BIOS dated 2001 or later) |
| `tools/cota_ot_copy.S` | `ot_draw_copy`: the frame-end race fix, `DrawOTag` on a copy of the list head |
| `tools/cota_dsx.S` | the retired DSX decoder (no 1.0 bank uses it; kept for reference) |

The build tools (Python), the patcher sources and the tests will be published here together with
pepa-tools. The [documentation](#documentation) describes them and cites their file paths.

No game data is in this repository: no disc images, extracted files, arcade ROMs or data converted from
them, graphics, audio, saves or screenshots.

## Credits

- Restoration, engine work, tools and patcher: pepa. Follow me @pepasjc.
- Reverse engineering, design and testing were done by hand; AI tools were used for parts of the coding, documentation and troubleshooting.

## License

- Source code (`asm/`, `common/`, `tools/`): [MIT](LICENSE).
- Documentation: [CC BY-NC-SA 4.0](LICENSE-DATA).

This is a free fan project. It must not be sold or bundled with a disc image or ROM set. Not affiliated
with or endorsed by Capcom, Marvel or Acclaim. X-Men: Children of the Atom is © Capcom; Marvel characters
© Marvel.
