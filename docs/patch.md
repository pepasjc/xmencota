# How the Restored patch works

This page follows the patch from the build to what runs on the console. It assumes the game structure
described in [architecture.md](architecture.md). The C and assembly sources cited are in this
repository; the Python tools (`tools/*.py`, `builder/`, `patcher/`) will be published with pepa-tools.

## Overview

The patch changes four things:

1. **The fighters.** Every fighter file (`P1\*.BIN`, `P2\*.BIN`) is rebuilt from the arcade set: the
   animation frames Probe cut are put back as far as the RAM slot allows, and every tile bank, Sentinel's
   included, is re-encoded with a fast codec (DSM1).
2. **The executable.** Several dozen sites in `SLUS_000.44` are patched to jump into new code: a new tile
   decoder and VRAM tile cache, faster drawing, the 2 MB frame pipeline, a faster CD loader and sound
   upload, the menus, modes, achievements and the 8 MB cache. All of it lives inside the executable's own
   RAM, in space the patch frees (see [The executable](#the-executable)).
3. **New content built from your files.** The arcade opening, the upgraded voices, the title art and the
   select-screen portraits of the hidden characters are made at build time from your disc and your arcade
   set.
4. **The disc layout.** Files that grew are moved, an 8 MB preload archive is added, and track 1 grows
   by 3,746 sectors; the 18 audio tracks are copied unchanged after it.

Nothing from the arcade set or the disc is stored in the patch: the builder holds only code, structure
(which arcade frame goes where, which sample replaces which voice) and checksums.

## Build pipeline

The image is built by a fixed pipeline of tools, run by the browser patcher (and, later, the command-line
builder) in a scratch directory:

| Stage | Tool | What it does |
|---|---|---|
| verify | `builder/cotab/inputs.py` | checks the disc's SHA-1 and finds the 20 arcade files by CRC-32 and size |
| extract | `pepa.disc.iso` | extracts the files of track 1 |
| tiles | `tools/cps2_tiles.py` | the CPS2 graphics ROMs as PS1 4bpp tiles (262,144 tiles) |
| chars | `tools/restore_all.py` | restored frames and re-encoded fighter files, both slots |
| sentinel | `tools/restore_sentinel.py` | Sentinel's bank re-encoded in DSM1 |
| audio | `tools/upgrade_audio.py` | QSound voices into the `.AVF` banks |
| disc | `tools/mkcotadisc.py` | executable patches, menus, achievements, the opening, the new image and `.cue` |

The C and assembly in this repository are compiled with a MIPS GCC (`mipsel-none-elf`): C with
`-Os -ffreestanding -march=r3000 -EL -G0 -fno-builtin -fno-pic -mno-abicalls -ffunction-sections
-fdata-sections`, assembly with `-march=r3000 -EL -G0`, each linked at a fixed address and cut out with
`objcopy -O binary` (`tools/cota_patch_exe.py`). The opening player (`asm/cota_opening.c`) is built with
`-O2` and linked at `0x80116000` (`tools/cota_opening.py`).

### No compiler needed

The browser cannot run GCC, and the build must not depend on the machine it runs on. So two things are
recorded once by the developer and replayed by every build (`builder/record.py`):

- **The MIPS toolchain.** Each gcc / ld / objcopy / nm command is keyed by its arguments and the SHA-1 of
  its input files, and its outputs are stored (`builder/data/toolchain.json`). Outputs that contain bytes
  of the game (a link against the executable's addresses copies some) store those bytes as references to
  the disc's files, filled in from the user's disc (`builder/cotab/gameref.py`).
- **The searches.** How many restored frames fit each slot, the encoder's code tables, and which arcade
  sample matches each PlayStation voice (`builder/data/memo.json`). These are decisions (counts, sample
  numbers, code lengths), keyed by the SHA-1 of their inputs. Replaying them makes the build fast enough
  for a browser and independent of floating-point differences between machines.

A command or search with no record stops the build. The builder scans its own data for disc bytes, and a
test checks it holds no game files.

### Deterministic output

Every build gives the same image, SHA-1 `7ce6bed71cc2123bdef99aa0f958f876f208ac68`. The hot loops (the
DSM1 encoder's parse and emit, the CPS2 unshuffle, LZ4, SPU ADPCM, the resampler and CD sector EDC/ECC)
are C kernels from pepa-tools: native on the command line, WebAssembly in the page. The Python and numba
versions of the same loops are the reference and give the same bytes. The page runs the pipeline in
Pyodide inside a Web Worker, reads the user's files in slices, and assembles the download from slices of
the user's own disc and the new sectors, so the whole image is never in memory.

| | time |
|---|---:|
| command line, C kernels | 49 s |
| command line, numba | 76 s |
| page (Pyodide, C kernels in WebAssembly) | 86 s |

Measured 2026-12-08 on Windows 11.

## Restored frames

`tools/restore_all.py` matches each fighter's PlayStation animation tables (`0x800A8EA0`) against the
arcade's (`0x0C14EA`) node by node, so every PlayStation frame is tied to its arcade frame and every cut
arcade frame has a place between two kept ones. The fighter file is then rebuilt:

- **One tile bank** with every tile the restored frames use, from the arcade graphics, deduplicated, plus
  the PlayStation-only tiles (portraits, projectiles, Metamorphosis).
- **Compact descriptors** for the new frames, written into the old descriptor area first.
- **Priority packing.** The frames are added by tier until the slot is full: idle, crouch and walks
  first (all 12 fighters get these 1:1), then jumps, guard and normals, then specials and hypers, then
  throws, hit reactions and the rest. Player 1's slot ends at 560 KB (2 KB below player 2's slot),
  player 2's at 508 KB (below the first stage overlay), so player 2 gets fewer frames.
- **The tail stays put.** The hitbox and script data after the bank keeps its exact address, so the
  598 + 534 pointers to it in the executable stay valid; new data goes around it.

Cut = arcade frames the 1998 port dropped; restored = put back for player 1 / player 2:

| Fighter | Cut | Restored P1 | Restored P2 | Stock tiles | P1 tiles |
|---|---:|---:|---:|---:|---:|
| Wolverine (`WOL`) | 431 | 159 | 117 | 7,999 | 11,624 |
| Psylocke (`PSY`) | 268 | 268 | 209 | 7,897 | 11,629 |
| Colossus (`COL`) | 420 | 204 | 164 | 6,254 | 10,846 |
| Cyclops (`CYC`) | 399 | 311 | 195 | 7,254 | 10,936 |
| Storm (`STO`) | 455 | 215 | 126 | 8,146 | 11,330 |
| Iceman (`ICE`) | 407 | 292 | 134 | 7,356 | 10,284 |
| Spiral (`SPR`) | 347 | 211 | 129 | 6,897 | 10,468 |
| Silver Samurai (`SIL`) | 360 | 131 | 78 | 6,645 | 9,879 |
| Omega Red (`RED`) | 413 | 227 | 129 | 7,803 | 11,302 |
| Juggernaut (`JUG`) | 333 | 105 | 84 | 7,738 | 13,260 |
| Magneto (`MAG`) | 553 | 241 | 162 | 8,350 | 11,436 |
| Akuma (`YAB`) | 37 | 37 | 37 | 4,216 | 4,216 |
| **Total** | **4,423** | **2,401** | **1,564** | **86,555** | **127,210** |

Sentinel keeps the port's frames: `tools/restore_sentinel.py` re-encodes its 9,901 tiles in DSM1 inside
the original file's 574,888 bytes, and keeps its 40,916-byte AI and data tail byte for byte.

### ARCADE FRAMES OFF

With the option off, each fighter plays its 1998 frames from the restored file. The player 1 and player 2
files of a fighter have different descriptor layouts, so each slot has its own remap table, packed at
`0x800164E0` and applied by `apply_stock_frames_slot` (`asm/cota_port.c`, section `.fdx`) when a fighter
loads. During development player 1's table was applied to player 2 too, which froze every VERSUS match
on ROUND 1; a scenario test covers it now.

## The DSM1 codec

Fighter tiles are stored in DSM1 (`tools/cota_codec.py`), decoded one 16x16 tile at a time straight into
the PlayStation's 4bpp nibble order, 128 bytes per tile, so no conversion pass is needed
(`tools/cota_dsm.S`, hooked at `0x80027260`). A bank keeps the port's 8-byte header, then:

```
+0x08  u32  magic         'DSM1' (0x314D5344)
+0x0C  u32  idx_off       offset from +0x08 to the index
... model ...
+0x08 + idx_off: ceil(ntiles / 8) records of (u32 stream offset, u8 len[8])
... tile streams, then 4 zero bytes ...
```

A bank with another magic falls through to the port's own decoder (`0x8002726C`), which still decodes
the common banks `CMN0` and `CMN1`. A denser codec, DSX (`'DSH1'`, `tools/cota_dsx.S`), was used for
fighters that did not fit in DSM1 during development; in 1.0 every bank is DSM1, the build fails instead
of falling back, and the DSX decoder's space holds other code. The decoder was first written for the
pepasoft X-Men vs. Street Fighter patch and adapted to this game's fixed 16x16 tiles.

## The executable

`SLUS_000.44` loads at `0x80010000`. The patch never writes below it (kernel RAM), into Sentinel's
decompression buffer (`0x8001C35C..0x80020360`) or into libetc's interrupt stack
(`0x800C7B04..0x800C8AE4`); `tools/cota_patch_exe.py` asserts it for every write.

### Freed space

The port's direct VRAM tile lookup table (32 KB at `0x80014360`) is replaced with an 8 KB hash table
(`tools/cota_ht.S`: 2,048 buckets, `(tid ^ (tid >> 9)) & 0x7FF`, linear probing, backward-shift deletion,
at most 768 live tiles), which frees 24 KB. Dead code in the `-O0` emitters the patch replaces is reused
too:

| Range | Size | Contents |
|---|---:|---|
| `0x80010348..0x80010858` | 1,296 B | `CAVE_BG1`: a dead BG1 emitter; resident mode helpers, ARCADE AI delay |
| `0x80014360..0x80016360` | 8 KB | tile hash table |
| `0x80016360..0x80018950` | 9,712 B | `.fdx`: ARCADE FRAMES OFF remap code and tables |
| `0x80018950..0x80018B40` | 496 B | `psx_lz4_dec` (`common/ps1/lz4_dec.S`), memory card sector buffer |
| `0x80018B40..0x800196E0` | 2,976 B | `CAVE_LOW2`: achievement strings, Survival / Group Battle result screens |
| `0x800196E0..0x80019940` | 608 B | `tools/cota_ht.S` |
| `0x80019940..0x80019C78` | 824 B | `tools/cota_ot_chase.S`, `tools/cota_spu_dma.S` |
| `0x80019C78..0x80019D38` | 192 B | `tools/cota_fair_ai.S` |
| `0x80019D38..0x80019F48` | 528 B | sprite OT cold path, `ovl_flush_ot`, CD helpers |
| `0x80019F60..0x80019FC0` | 96 B | 8 MB RAW128 control blocks, preload archive descriptor |
| `0x8001A000..0x8001B000` | 4 KB | palette shadow (`tools/cota_speed.S`) |
| `0x8001B000..0x8001B9C0` | 2,496 B | `tools/cota_dsm.S` |
| `0x8001B9C0..0x8001C35C` | 2,460 B | `tools/cota_ot_turbo.S` |
| `0x80020EC0..0x80025A90` | 19,408 B | `CAVE_MAIN`: `asm/cota_port.c`, `asm/cota_modes.c`, `common/ex_ach/` |
| `0x80025A90..0x80025CD4` | 580 B | `tools/cota_speed.S` |
| `0x800EBC00..0x800F4000` | 32 KB | `.init_ovl`, appended to `B\INIT.BIN`: title-only code (title menu, EX OPTIONS, ACHIEVEMENTS page, Group Battle setup, memory card) |

The C code (`asm/cota_port.c`, `asm/cota_modes.c`, `common/ex_ach/*.c`, `common/ps1/lz4_dec.S`) is linked
as one program with a linker script that sends each section to its cave: `.text.bg1` to `CAVE_BG1`,
`.rodata.ach*`, `.rodata.resgrp*` and `.text.low2` to `CAVE_LOW2`, `.text.fdx` to `.fdx`, the title-only
functions and their data to `.init_ovl`, and everything else to `CAVE_MAIN`, with `--gc-sections`. The
build checks each cave's end, and that resident code holds no pointer into `.init_ovl` (which is only in
RAM on the title screen).

### Patched sites

| Site | Change | Code |
|---|---|---|
| `0x80026CE8`, `0x80026D54`, `0x80026F24`, `0x80026F94`, `0x8002713C`, `0x800271CC` | tile cache reset, lookups and evictions go to the hash table | `tools/cota_ht.S` |
| `0x80027260`, `0x80027030`, `0x80027120` | tile decode: DSM1 / RAW128 dispatch, Sentinel | `tools/cota_dsm.S` |
| `0x800273C4`, `0x80026E7C`, `0x80026EF0`, `0x800B49B0`, `0x800B99FC` | staged tile uploads, deferred `DrawSync`, VBlank flip only when the GPU is idle | `tools/cota_overlap.S` |
| `0x800203D0` | the `DrawSync(0)` before the sprite decode removed | |
| `0x800B9884` | tile upload by GP0 `0xA0` from the CPU instead of `LoadImage` | `tools/cota_dsm.S` |
| `0x80026F64`, `0x8002719C` | VRAM slot wrap-around without `divu` | |
| `0x800B5D28`, `0x800B5DF0` | palettes converted and uploaded only when changed, in blocks of 32 | `tools/cota_speed.S` |
| `0x80012014`, `0x80010044`, `0x800113B8`, `0x800108F8` | sprite OT and background loops | `tools/cota_ot_turbo.S`, `tools/cota_ot_fast.S`, `tools/cota_sprlist.S` |
| `0x800B47B0`, `0x800B47D0`, `0x800B47F0`, `0x800B4810`, `0x800B4A3C` | OT builder calls wrapped for the 2 MB chase | `tools/cota_ot_chase.S` |
| `0x80012338` | `POLY_FT4` allocator reads the OT limit from the scratchpad | |
| `0x800263BC`, `0x80026534`, `0x8002654C` | `lb` → `lbu` in all three descriptor paths | |
| `0x800B7A98`, `0x800B7AC4`, `0x800B76A4`, `0x800B7AF0` | one directory search per file, no forced `VSync` | |
| `0x800B92C4` | `SpuWrite` → `spu_write_fast` | `tools/cota_spu_dma.S` |
| `0x800B3EE0`, `0x800B8570`, `0x800B85B8` | overlay and fighter load hooks | `asm/cota_port.c` |
| `0x800B6E34`, `0x800B70A8`, `0x800B8090`, `0x800B81B4`, `0x800B802C` | file loads through the 8 MB cache | `asm/cota_port.c` |
| `0x800487C8`, `0x8004ED6C` | round-start life and end of match, for Survival and Group Battle | `asm/cota_modes.c` |
| `0x80060B68`, `0x80072EA8`, `0x80060C0C` | ARCADE AI FAIR: reaction roll, rank cap, action delay | `tools/cota_fair_ai.S`, `asm/cota_port.c` |
| `0x800E7EE0` (in `B\INIT.BIN`) | the title's text call draws the seven-entry menu | `asm/cota_port.c` |
| entry point | boot card, then `0x800B9C4C` | `tools/cota_bootcards.py` |

The sprite scratch buffers (the frame's used-tile list, the miss queue and a Huffman buffer) are moved to
the unused top of the OT area (`0x800DAB00..0x800DC700`), so the sprite list build and decode can run
while the GPU still draws the previous frame from the OT below.

## 60 FPS

Measured in a Silver Samurai vs Sentinel fight on 2 MB (ms per logic frame):

| | 1998 port | Restored |
|---|---:|---:|
| sprites (decode + VRAM uploads) | 11.68 | 2.76 |
| OT build | 7.63 | 10.99 (now overlaps the GPU) |
| waiting for the GPU | 8.34 | 0.32 |
| menus, popups + VSync | 3.33 | 2.35 |
| whole frame | 24.08 | 17.31 |

- **Decode.** DSM1 decodes one tile in place of a chunk, into the PlayStation's pixel order; tiles go to
  VRAM by GP0 `0xA0` writes from the CPU (with interrupts masked, polling only GPUSTAT bit 26).
- **Tile cache.** The hash table replaces the direct table and is probed inline from the sprite list
  loops (`tools/cota_sprlist.S`).
- **Palettes.** `fast_palconv` compares all 128 palettes with a 4 KB shadow copy and converts only the
  changed ones; `fast_palup` uploads only the dirty 32-palette blocks.
- **Primitives.** The sprite and background emitters keep their state in registers, emit `SPRT_8`,
  `SPRT_16` or `POLY_FT4` (flipped sprites) inline, and skip the port's per-tile calls.
- **CPU/GPU overlap.** `tools/cota_overlap.S` lets the sprite list build and decode run while the GPU
  draws the previous frame: tile uploads are staged (up to 120 per frame) and flushed after `DrawSync`,
  and the VBlank flip happens only when DMA and the GPU are idle.

### Chase the DMA (2 MB)

8 MB double-buffers the OT (`OT_B` in the upper RAM). 2 MB has no 55 KB of free RAM for a second buffer,
so `tools/cota_ot_chase.S` builds the next frame's OT in the same buffer while the GPU's DMA still reads
the current one. Every emitter appends at the primitive pointer, so the OT is a list in strictly
increasing addresses (checked: no back-link over 1,104 frames), and everything below DMA2's current
address has already been sent:

- Each of the frame's 11 OT builder calls first waits until DMA2 has consumed what this call emitted last
  frame plus 1 KB (or until DMA2 is idle), sets the OT limit (scratchpad `0x1F800160`) to DMA2's address
  minus 128, and calls the emitter. Every emitter refuses primitives past that limit.
- If a call ended within 64 bytes of the limit, it may have refused a primitive: the wrapper waits for
  DMA2 to go idle, restores the OT state saved before the call and runs it again with the whole buffer.
  Emitters are pure functions of the game state, so the redo emits the same primitives. This happens 7 to
  41 times in 1,500 frames.
- `chase_final` waits for DMA2 to go idle before the HUD, the menus and the flush.

The chase is on only for 2 MB battle frames (scratchpad `0x1F800168` = 2). Its pictures are
pixel-identical to the old order at every checkpoint of the test scenes. It took the Sentinel scene from
41.5 to 58.0 FPS.

While making the OT limits reproducible, a crash turned up in `turbo_sprot`: its "OT full" exit had a
branch in another branch's delay slot, so as soon as the OT filled up with a flipped sprite next, the CPU
ran into garbage. It is fixed, and a test scans every `tools/*.S` for branches in delay slots.

## Loading

- **One directory search per file.** The loader's two calls are changed to fill `CdReadFile`'s
  `CdlFILE` at `0x800CCFC0` and pass `NULL`, so `CdReadFile` does not search again; the two forced
  `VSync` waits are removed.
- **Sound banks by DMA.** `spu_write_fast` replaces the `jal SpuWrite` at `0x800B92C4`. The 64-byte-aligned
  body of each bank goes by DMA4, driven directly (DPCR, transfer address, SPUCNT DMA write,
  MADR/BCR/CHCR, wait for idle, libspu's delay so the SPU drains its FIFO); the tail under 64 bytes goes by
  the stock I/O path, because DMA moves whole blocks and would overwrite the start of the next bank.
  libspu's own DMA path cannot be used from this I/O-mode game: its end-of-DMA bookkeeping lives in an
  interrupt handler the game never installs. Upload now takes about 1 frame per bank, against 54 to 101.

Wolverine vs Storm, picked to fight, 2 MB: 985 frames on the 1998 disc, 1,071 with the restored files
and the stock loader, 904 with these changes.

## Upgraded voices

`tools/upgrade_audio.py` reads the arcade's QSound sample ROMs, finds the arcade sample for each
PlayStation voice and effect (the matches are recorded decisions), resamples it to at most 22,050 Hz and
encodes it to SPU ADPCM with a beam search. 94 samples are replaced. The banks are sized so that
`MISC.AVF` (at most 250 KB), the largest stage bank, and two fighter banks (at most 120 KB each) always
fit in the 508 KB of usable sound RAM.

## The arcade opening

`XMOVIE_N.EXE` normally plays `DEMO1.STR` after the Capcom logo. The patch calls `cota_opening_main`
(`asm/cota_opening.c`) from `0x800F146C` instead. The player is linked at `0x80116000` in the movie
program's free BSS space and:

1. loads `OPENING.PAK` (stored in the sectors of `DEMO2.STR`, an attract movie the restored image never
   plays) to `0x80140000`,
2. uploads the first blocks' tiles and starts the CD-XA music of `DEMO1.STR`,
3. receives the rest of the tiles and draw data from `DEMO1.STR`'s video sectors, which the patch
   rewrites (7 of every 8 sectors), through libcd's ready callback, while the music plays,
4. replays the arcade's attract frames one per VBlank: the CPS2 palettes as CLUTs, the three scroll layers
   from their tilemaps and scroll values, the objects as sprite runs.

START, X or O stops the music and returns to the game. The pack is built from your arcade set:
`tools/opening_recipe.json` and `tools/opening_track.json.gz` hold only the structure of each arcade
frame (tilemap cells, scroll, sprite list, layer order, and for each palette row the offsets of its
colours in the program ROM), recorded once from FBNeo, and `tools/cps2_scene.py` draws them with the
pens of your graphics ROMs and the colours of your program ROMs. `tools/opening_stream.py` plans which
sector carries which chunk so that every chunk arrives before the frame that needs it.

## Title, select screen and hidden characters

- `B\INIT.BIN` gets the title art at `0x800EA620`: a CHILDREN OF THE ATOM subtitle drawn by the build
  (`tools/cota_title_art.py`) and the MARVEL COMICS badge taken from the disc's `VIDEO\MARVEL.TIM`. The
  title's text record is pointed at the seven-entry menu (`cota_title_menu`). The stock text writer
  reads the record's header before it checks for the `@` terminator, so the record is
  `"\x00\x00\x00@"`; a bare `"@"` printed program data into RAM (see [Bugs worth knowing](#bugs-worth-knowing)).
- `B\SEL.BIN` gets the third select row's portraits at `0x801C0F50` (`tools/cota_portraits.py`), taken
  from the disc: Juggernaut and Magneto from their `D\FA.DAT` / `D\FB.DAT` portraits, Akuma from his
  fighter file, with the executable's palettes.
- The Acclaim, Probe and legal screens and the cold-boot intro demo are skipped.
- While the title is on screen, `port_tick` moves the loader's `NOW LOADING` text below the menu
  (y = `0xE2`) and puts it back elsewhere.

## EX OPTIONS, achievements and the memory card

`common/ex_ach/` draws the EX OPTIONS page, the ACHIEVEMENTS page, the unlock banners and the FPS meter
as GPU primitives appended to the game's own OT right before `DrawOTag` (render hook `0x800B4A3C`), in
the game's `XFONT.DAT` font, so they cost no extra frame and never blink (`psx_osd.c`).

- **Achievements.** 40 entries, 600 points. Their names and descriptions are dictionary-compressed
  (`asm/cota_ach_data.h`). `port_tick` (`asm/cota_port.c`) and `modes_tick` (`asm/cota_modes.c`) check
  the conditions every frame from the game state; they are off in the demo and while INFINITE X-POWER is
  on.
- **Memory card.** Options and unlocks are saved in their own save, `BASLUS-00044ACH`, with its own
  icon. Writes go through the BIOS one 128-byte card sector at a time, in the background: on the title
  screen and menus, or during a fight while no CD read is in flight.
- **INFINITE X-POWER and X-POWER OVERDRIVE** hold the gauge at its true maximum, 142.
- `ex_rec_hide_popups` (in `ex_ach.c`) hides the banners for video recording without stopping unlocks.

## Survival and Group Battle

`asm/cota_modes.c` hooks the round start (`0x800487C8`, life) and the end of a match (`0x8004ED6C`).
Survival is a run of one-round fights where life carries over with a small refill, with the best record
saved. Group Battle sets up teams of up to five (by hand or AUTO), 1P vs CPU or 1P vs 2P, and plays them
as a series of matches. Their setup screens are in `.init_ovl`; their result screens in `CAVE_LOW2`.

## ARCADE AI

`tools/cota_fair_ai.S` hooks the CPU's reaction roll (`0x80060B68`); `asm/cota_port.c` adds the rank cap
(`0x80072EA8`) and an action delay (`0x80060C0C`). With FAIR (the default), in Arcade and Survival on
difficulties 1 to 6, each reaction probability (out of 32) is scaled to 25% of its value on stage 1,
37.5% on stage 2, 50% on stages 3 and 4, 75% on 5 and 6, and 87.5% after. HARD, HARDEST and ARCADE AI: ARCADE run Capcom's
AI unchanged (flag byte `0x80019FF0`).

## 8 MB mode

At boot, `psx_probe_8mb` (`common/ps1/psx_ram8.h`) sets the RAM size register to the 8 MB window and
checks whether the upper RAM mirrors the lower 2 MB; on a 2 MB console it returns without writing above
2 MB, and every 8 MB path is skipped. With 8 MB the upper RAM is laid out as (`asm/cota_port.c`):

| Range | Size | Contents |
|---|---:|---|
| `0x80200000..0x80201000` | 4 KB | cache header (64 LRU entries, archive data) |
| `0x80201000..0x80211000` | 64 KB | player 1 / player 2 RAW128 tile-to-slot tables |
| `0x80211000..` | ~3.9 MB | zone A: the preload archive, never evicted |
| `..0x80730000` | ~1.3 MB | zone B: fighters and their sound banks, least recently used first out |
| `0x80730000..0x807D0000` | 640 KB | RAW128 pools: 2,560 decoded tiles per player |
| `0x807D0000..0x807E0000` | 64 KB | the second OT buffer, `OT_B` |

- **Preload archive.** `tools/mkcotadisc.py` packs every menu, screen, stage and the shared sound banks
  into one LZ4 archive on the disc; its location and fingerprint are written to `0x80019FB0`. The game
  reads it once at boot (which is why the 8 MB boot takes 46 s instead of 36 s) and every later load of
  those files is served from RAM.
- **Fighter cache.** Every other file load asks the cache first. Fighters and their banks stay in zone B
  between fights; a rematch loads in 6.9 s instead of 16.5 s.
- **RAW128.** A tile decoded once is kept uncompressed (128 bytes) in its player's pool, and staged to
  VRAM from there with no copy.
- **Double-buffered OT.** The 8 MB frame builds into `OT_B` while the GPU draws `OT_A`.
- The loader's `NOW LOADING` splash is not drawn with 8 MB.

## Boot card

`tools/cota_bootcards.py` appends a pepasoft logo card (156 frames; START or X skips it after 30) to
`SLUS_000.44` after `0x800E0800` and points the entry point at its stub. The stub draws the card, clears
its own code back to zero and jumps to the game's entry `0x800B9C4C`.

## Disc layout

The restored fighter files are packed back into the fighter area of track 1 where they fit, the
upgraded sound banks into the sound area. What does not fit (some player 2 fighters, two sound banks,
`B\INIT.BIN` and `B\SEL.BIN`, which grew) goes after the original end of the data, followed by the 8 MB
preload archive and the patched `SLUS_000.44`. Track 1 grows by 3,746 sectors, and the 18 CD audio
tracks are copied unchanged after it with a new `.cue`. Every sector written gets its MODE2 Form 1
EDC/ECC, and the ISO 9660 directory entries are updated. The files moved past the movies cost a longer
seek; loading is still faster than the original.

## PS2 (POPStarter / OPL)

`psx_on_pops()` (`common/ps1/psx_host.h`) reads the COP0 PRid register: `0x200` under POPS, `0x2` on a
PS1, a MiSTer or an emulator. `asm/cota_pops.c` puts a stub in front of each custom hook that POPS
handles badly:

| Gate | Site | On POPS |
|---|---|---|
| flip | `0x800B99FC` | stock "flip when a swap is pending" VBlank handler |
| sync | `0x800B49B0`, `0x800203D0` | stock palette upload and `DrawSync` every frame: no deferred sync, no staged tiles, no chase, no `OT_B` |
| pio | `0x800B9884` | stock `LoadImage` tile upload |
| card | `common/ex_ach/ex_ach.c` | no memory card I/O; EX OPTIONS says NOT SAVED ON PS2 |
| ach | `common/ex_ach/ex_ach.c` | no achievement checks, unlocks or banners; the ACHIEVEMENTS page says NOT AVAILABLE ON PS2 |

On every other host the stubs jump to the custom code, so the release image behaves exactly as without
them. The native opening runs in slow motion under POPS, so `XMOVIE_N.EXE` gets a gate too: on POPS
`pops_open` jumps to the stock movie player with entry 3 (`DEMO4.STR`), into whose sectors the build
copies the original `DEMO1.STR`, and `pops_crt0` clears the BSS up to the player's stock end. POPStarter
also needs `CHEATS.TXT` with `$SAFEMODE` and `$COMPATIBILITY_0x04`.

## Bugs worth knowing

- **ARCADE FRAMES OFF froze VERSUS on ROUND 1:** player 2 got player 1's remap table, its frame table
  pointed into the middle of descriptors, and the game took an address error at `0x80020E64` every frame.
- **NOW LOADING over the title menu:** a load started from the title keeps the title's last frame on
  screen, and the loader drew its text over the EX OPTIONS / OPTIONS rows.
- **X-Power one step past its maximum:** INFINITE X-POWER wrote 143; the game's maximum is 142, Hyper X
  moves were refused and Magneto's aura spawned objects until the game ran out of them.
- **Branch in a delay slot** in `turbo_sprot` (above).
- **The title text record** (above): a bare `"@"` wrote 29 words of program data into RAM on every title
  load in one build, and 2,321 in another link layout (a black title in Beetle PSX, and the lead suspect
  for the black or faint title seen on PS2).
