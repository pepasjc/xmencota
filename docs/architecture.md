# Architecture of the restoration

This page describes how the Restored patch is put together: what it changes on the disc, how its code
gets control inside the 1998 executable, where that code lives in a RAM that had no free space, how the
2 MB and 8 MB consoles and the PS2 / PS3 hosts are told apart, and how the image is built from the user's own disc
and arcade set. The features themselves (restored frames, codecs, 60 FPS, loading, voices, opening,
menus, modes) are described end to end in [patch.md](patch.md). The original engine is in
[engine.md](engine.md).

The C and assembly sources cited are in this repository. The Python tools named here (`tools/*.py`,
`builder/`, `patcher/`) are the build side; they are not part of this repository.

## Contents

- [The four layers](#the-four-layers)
- [How the code gets control](#how-the-code-gets-control)
- [Where the code lives](#where-the-code-lives)
- [Patched sites](#patched-sites)
- [Overlays patched at load time](#overlays-patched-at-load-time)
- [Shared state words](#shared-state-words)
- [Frame pipelines: 2 MB and 8 MB](#frame-pipelines-2-mb-and-8-mb)
- [8 MB memory layout](#8-mb-memory-layout)
- [Memory card save](#memory-card-save)
- [PS2 and PS3](#ps2-and-ps3)
- [The restored disc](#the-restored-disc)
- [Build pipeline](#build-pipeline)
- [The browser patcher](#the-browser-patcher)
- [Safety checks](#safety-checks)

## The four layers

| Layer | What changes | Where |
|---|---|---|
| Data | every fighter file rebuilt with restored frames and DSM1 tile banks; sound banks with arcade voices; the opening pack; title art and portraits | `P1\`, `P2\`, `S\`, `VIDEO\DEMO1.STR`, `VIDEO\DEMO2.STR`, `B\INIT.BIN`, `B\SEL.BIN` |
| Executable | patched words that jump into new code, and the new code itself, in space freed inside the executable's own image | `SLUS_000.44` |
| Overlays | title, select screen and attract overlays patched in RAM each time they load | `B\INIT.BIN`, `B\SEL.BIN`, `B\DEMO.BIN` |
| Disc | files that grew moved past the old end of the data, an 8 MB preload archive added, track 1 grown by 3,746 sectors | the image and its `.cue` |

The engine itself is kept: its frame loop, its game logic, its CD and sound libraries and its menus all
still run. The patch replaces inner loops and adds hooks around them; it never moves a stock routine.

## How the code gets control

There are four kinds of entry:

1. **Static hooks in `SLUS_000.44`.** A `jal` or `j` written over a stock call or branch. The patch writer
   (`tools/cota_patch_exe.py`) writes them when the image is built. The full list is in
   [Patched sites](#patched-sites).
2. **The render hook.** The call at `0x800B4A3C`, the last step of the frame before the OT is flushed,
   becomes `jal chase_final`. `chase_final` (`tools/cota_ot_chase.S`) waits for DMA2 if the 2 MB chase
   is on, then calls `ex_ach_render_hook` (`common/ex_ach/ex_ach.c`), which:
   - counts the FPS meter (logic frames per 60 VBlanks),
   - reads the pad and drives the EX OPTIONS and ACHIEVEMENTS pages,
   - calls `port_tick` (`asm/cota_port.c`), which patches the select screen if it just loaded, moves the
     `NOW LOADING` text while the title is live, and calls `modes_tick` (`asm/cota_modes.c`): Survival,
     Group Battle and every achievement check,
   - runs one step of the memory card state machine,
   - appends its own primitives (menus, banners, meter, HUD boxes) to the game's OT,
   - and calls the stock flush (`0x800B9970`) through `port_orig_flush_ot`.

   Everything the patch shows on screen is in the game's own OT, so it costs no extra frame and never
   flickers.
3. **Load hooks.** `0x800B3EE0` (the overlay loader call) goes to `cota_on_overlay_load`, which runs the
   stock loader and then patches the overlay that arrived ([below](#overlays-patched-at-load-time)).
   `0x800B8570` and `0x800B85B8` (the fighter loader calls) go to `cota_on_char_load`, which applies the
   ARCADE FRAMES OFF remap and arms the 8 MB tile pool for that slot. `0x800B6E34`, `0x800B70A8`,
   `0x800B8090`, `0x800B81B4` (file reads) go to `cota_cd_load_file`, and `0x800B802C` (the loader's
   status check) to `cota_cd_stat`: the 8 MB cache.
4. **New entry points.** The executable's entry becomes the boot card stub at `0x8012B800`
   (`tools/cota_bootcards.py`), which jumps to the stock entry `0x800B9C4C` when done. `XMOVIE_N.EXE`'s
   call at `0x800F146C` goes to the native opening player (`asm/cota_opening.c`).

Game-logic hooks (round start `0x800487C8`, end of match `0x8004ED6C`, AI `0x80060B68`, `0x80072EA8`,
`0x80060C0C`) only set flags or adjust one value; the work happens in `modes_tick` on the next frame. They
keep no stack, because they run inside translated code that uses fixed registers.

## Where the code lives

The 1998 executable fills the 2 MB during a fight. The patch makes room inside its own image:

- **The tile table.** The 32 KB direct VRAM tile lookup table at `0x80014360` becomes an 8 KB hash table
  (`tools/cota_ht.S`), and the 24 KB behind it holds the ARCADE FRAMES OFF tables, the LZ4 decoder and
  more code.
- **Dead emitter code.** The `-O0` sprite and background emitters that the fast versions replace are dead
  code once hooked; the new emitters are written into some of them in place, the rest is reused.
- **A title-only overlay.** 33 KB of code that only runs on the title screen (title menu, EX OPTIONS and
  ACHIEVEMENTS pages, Group Battle setup, memory card I/O) is appended to `B\INIT.BIN`, which is only in
  RAM on the title screen.
- **Other programs' BSS.** The opening player lives in `XMOVIE_N.EXE`'s unused BSS at `0x80116000`; the
  two boot cards after the end of the executable at `0x800E0800` (up to `0x8012BD18`), wiped before the game starts.

Resident map (from `tools/cota_patch_exe.py`, whose build checks each end):

| Range | Size | Contents | Source |
|---|---:|---|---|
| `0x8001011C..0x800102FC` | 480 B | staged tile uploads, deferred sync | `tools/cota_overlap.S` |
| `0x80010348..0x80010858` | 1,296 B | `CAVE_BG1`: resident mode helpers | `asm/*.c` (`.text.bg1`) |
| `0x800109B0`, `0x80011490`, `0x80011D44` | 1,224 + 952 + 720 B | BG3, BG1, BG2 emitters, in place | `tools/cota_ot_turbo.S` |
| `0x80010F10`..`0x80012824` | | 8x8 / 16x16 / flip / transparency tile emitters, in place | `tools/cota_ot_fast.S` |
| `0x80012D3C..0x80013D3C` | 4 KB | stock single-tile buffer and reverse slot table, kept | |
| `0x80014360..0x80016360` | 8 KB | tile hash table | `tools/cota_ht.S` |
| `0x80016360..0x80018950` | 9,712 B | `.fdx`: ARCADE FRAMES OFF code (up to 384 B) and remap tables | `asm/cota_port.c` |
| `0x80018950..0x80018AA0` | 336 B | LZ4 decoder | `common/ps1/lz4_dec.S` |
| `0x80018AA0..0x80018B40` | 160 B | memory card sector buffer | `common/ex_ach/ex_ach.c` |
| `0x80018B40..0x800196E0` | 2,976 B | `CAVE_LOW2`: achievement strings, result screens | `asm/cota_ach_data.h`, `asm/cota_modes.c` |
| `0x800196E0..0x80019940` | 608 B | hash table code | `tools/cota_ht.S` |
| `0x80019940..0x80019C78` | 824 B | DSX stub, 2 MB chase, SPU DMA | `tools/cota_ot_chase.S`, `tools/cota_spu_dma.S` |
| `0x80019C78..0x80019D38` | 192 B | ARCADE AI reaction roll, then `cota_safe_host` (40 B, the PS2 / PS3 host check) | `tools/cota_fair_ai.S`, `tools/cota_host.S` |
| `0x80019D38..0x80019E04` | 204 B | sprite list cold path | `tools/cota_sprlist.S` |
| `0x80019E04..0x80019F00` | 252 B | `ovl_flush_ot`, sprite pass priority helper | `tools/cota_speed.S` |
| `0x80019F00..0x80019F48` | 72 B | CD helpers (single directory search) | `tools/cota_patch_exe.py` |
| `0x80019F60..0x80019FF0` | 144 B | RAW128 control blocks, preload archive descriptor | `asm/cota_port.c` |
| `0x80019FF0..0x8001A000` | 16 B | shared flags ([below](#shared-state-words)) | |
| `0x8001A000..0x8001B000` | 4 KB | palette shadow | `tools/cota_speed.S` |
| `0x8001B000..0x8001B9C0` | 2,496 B | DSM1 decoder and tile upload | `tools/cota_dsm.S` |
| `0x8001B9C0..0x8001C35C` | 2,460 B | sprite OT pass | `tools/cota_ot_turbo.S` |
| `0x8001C35C..0x80020360` | 16 KB | Sentinel's buffer: used only at run time as the tile staging area, never written by static patches | `tools/cota_overlap.S` |
| `0x80020EC0..0x80025A90` | 19,408 B | `CAVE_MAIN`: the C program | `asm/*.c`, `common/ex_ach/*.c` |
| `0x80025A90..0x80025CD4` | 580 B | palette conversion and upload | `tools/cota_speed.S` |
| `0x800BA19C..0x800BA1B8` | 28 B | `ot_draw_copy` and its head-word copy `ot_head_copy` (`0x800BA1B4`), in libgpu's never-called `SetDrawMode` | `tools/cota_ot_copy.S` |
| `0x800260F0`, `0x80026B00` | 440 + 276 B | Sentinel and normal sprite list loops, in place | `tools/cota_sprlist.S` |
| `0x800DAB00..0x800DC700` | 7 KB | sprite scratch (used-tile list, miss queue, Huffman buffer), moved to the unused top of the OT buffer | |
| `0x800EBC00..0x800F4000` | 33 KB | `.init_ovl`, in `B\INIT.BIN` | `asm/*.c`, `common/ex_ach/*.c` |
| `0x800E0800`–`0x8012BD18` | | the two boot cards: pictures and stubs (wiped before the game starts) | `tools/cota_bootcards.py` |
| `0x80116000` | | opening player, in `XMOVIE_N.EXE` | `asm/cota_opening.c` |

The C sources (`asm/cota_port.c`, `asm/cota_modes.c`, `common/ex_ach/*.c`, `common/ps1/lz4_dec.S`) are
linked as one program, with a linker script that sends each section to its cave: `.text.bg1` to
`CAVE_BG1`; `.rodata.ach*`, `.rodata.resgrp*` and `.text.low2` to `CAVE_LOW2`; `.text.fdx` to `.fdx`; the
title-only functions to `.init_ovl`; everything else to `CAVE_MAIN`, with `--gc-sections`. Resident code
must not point into `.init_ovl`: the build rejects any `lui 0x800F` in resident code. Assembly files are
assembled and linked one by one at their fixed addresses; each `.S` exports the symbols the C side and the
patch writer need.

Compilers: MIPS GCC (`mipsel-none-elf`), C with `-Os -ffreestanding -march=r3000 -EL -G0 -fno-builtin
-fno-pic -mno-abicalls -ffunction-sections -fdata-sections`, assembly with `-march=r3000 -EL -G0`, linked
and cut out with `objcopy -O binary`. The opening player is built with `-O2`.

## Patched sites

Grouped by purpose. "Code" is where the new code is.

| Site | Stock | Change | Code |
|---|---|---|---|
| entry point | `0x800B9C4C` | boot card stub at `0x8012B800` | `tools/cota_bootcards.py` |
| `0x80027260` | bank dispatch | `j` into the DSM1 / RAW128 decoder (`lw $v1, 0xC($t4)` in the delay slot reads the bank magic) | `tools/cota_dsm.S` |
| `0x80027030`, `0x80027120` | Sentinel chunk decode, nibble swap | Sentinel tiles decoded one at a time | `tools/cota_dsm.S` |
| `0x80026CE8` | clear of the 32 KB table | `b 0x80026D08`: skipped | |
| `0x80026D54` | | `ht_reset` | `tools/cota_ht.S` |
| `0x80026F24`, `0x8002713C` | table lookups (Sentinel, normal) | hash lookups | `tools/cota_ht.S` |
| `0x80026F94`, `0x800271CC` | table updates | evict old tile, insert new | `tools/cota_ht.S` |
| `0x80026F64`, `0x8002719C` | `divu` by 768 | `sltiu`/`subu`/`and` wrap | |
| `0x80026E18`, `0x80026E34`, `0x80026E84`, `0x80026F58`, `0x8002715C`, `0x80027164`, `0x80027190`, `0x80027718`, `0x8002781C` | scratch addresses | moved to `0x800DAB00..0x800DC700` | |
| `0x800273C4` | `LoadImage` of one tile | `ovl_stage_tile`: staged | `tools/cota_overlap.S` |
| `0x80026E7C`, `0x80026EF0` | | staging start and finish | `tools/cota_overlap.S` |
| `0x800B49B0` | palette upload and `DrawSync` in the render routine | `ovl_b49b0`: deferred | `tools/cota_overlap.S` |
| `0x800203D0` | `DrawSync(0)` before sprite decode | removed (release: `pops_drawsync`) | `asm/cota_pops.c` |
| `0x800B9884` | `LoadImage` | `pio_upload_tile`: GP0 `0xA0` by CPU (release: `pops_tile`) | `tools/cota_dsm.S` |
| `0x800B9974` | flush | `ovl_flush_ot` | `tools/cota_speed.S` |
| `0x800B99FC` | VBlank flip | `ovl_vblank`: flip only when DMA2 and the GPU are idle (release: `pops_vblank`) | `tools/cota_overlap.S` |
| `0x800B9920`, `0x800B99AC` | `jal DrawOTag` of the stock frame ends | `jal ot_draw_copy` ([frame-end race fix](#the-frame-end-race-fix)) | `tools/cota_ot_copy.S` |
| `0x80019E54` | | `ovl_flush_ot`'s `DrawOTag` call is `jal ot_draw_copy` | `tools/cota_speed.S` |
| `0x800B5D28`, `0x800B5DF0` | palette convert, upload | `fast_palconv`, `fast_palup` | `tools/cota_speed.S` |
| `0x80012014` | sprite pass | `turbo_sprot` | `tools/cota_ot_turbo.S` |
| `0x8001003C`, `0x80010044`, `0x800113B8`, `0x800108F8` | background emitters | `turbo_bg1`, `turbo_bg2`, `turbo_bg3` | `tools/cota_ot_turbo.S` |
| `0x80012338` | `POLY_FT4` limit `0x800DC717` | limit read from scratchpad `0x1F800160` | |
| `0x800B47B0`, `0x800B47D0`, `0x800B47F0`, `0x800B4810` | OT builder calls | `chase_*` wrappers | `tools/cota_ot_chase.S` |
| `0x800B4A3C` | flush call | `chase_final` → render hook | `tools/cota_ot_chase.S` |
| `0x800263BC`, `0x80026534`, `0x8002654C` | `lb` part size | `lbu` | |
| `0x800B7A98` | `CdSearchFile` | `jal 0x80019F00`: search once | |
| `0x800B7AC4` | `CdReadFile(path)` | `jal 0x80019F10`: keep the found position and size, `CdReadFile(NULL)` | |
| `0x800B92C4` | `jal SpuWrite` | `spu_write_fast`: DMA4 | `tools/cota_spu_dma.S` |
| `0x800B3EE0` | overlay load | `cota_on_overlay_load` | `asm/cota_port.c` |
| `0x800B8570`, `0x800B85B8` | fighter loads P1, P2 | `cota_on_char_load` | `asm/cota_port.c` |
| `0x800B6E34`, `0x800B70A8`, `0x800B8090`, `0x800B81B4` | file reads | `cota_cd_load_file` (8 MB cache) | `asm/cota_port.c` |
| `0x800B802C` | status check (`0x800B79B0`) | `cota_cd_stat` | `asm/cota_port.c` |
| `0x800487C8` | round-start life 143 | `cota_init_hp1`/`2` (Survival, Group Battle) | `asm/cota_modes.c` |
| `0x8004ED6C` | end of match | sets the post-match flag | `asm/cota_modes.c` |
| `0x80060B68` | AI reaction roll | `fair_ai_roll` | `tools/cota_fair_ai.S` |
| `0x80072EA8` | AI rank cap | `cota_fair_ai_cap` | `asm/cota_port.c` |
| `0x80060C0C` | AI action delay store | `cota_fair_ai_delay` | `asm/cota_port.c` |
| `0x800B63E4`, `0x800B644C`, `0x800B64B4`, `0x800B64E8` | bank tables | bank addresses of the restored files (written by `tools/mkcotadisc.py`) | |

The loader's own waits, `VSync(3)` at `0x800B76A4` and `VSync(0)` at `0x800B7AF0`, are kept, for stability
on real hardware and on PSIO.

The CD helpers at `0x80019F00` are two short stubs: the first calls `CdSearchFile(0x800CCFC0, name)` and
tail-jumps into it, so the result lands in `CdReadFile`'s own `CdlFILE`; the second saves that position
and size (to `0x80019F40` and `0x80019F44`, for the 8 MB cache) and calls `CdReadFile(NULL, dst, 0)`, which
reads the file found by the first without searching again.

## Overlays patched at load time

`cota_on_overlay_load` recognises the overlay that just arrived by a few known instruction words and
patches it in RAM. Code changes are made this way; only data the overlays need (title art, `.init_ovl`,
portraits) is added to the files on the disc.

**Title, `B\INIT.BIN` at `0x800E0600`** (recognised by the word at `0x800E7EE4`):

| Address | Change |
|---|---|
| `0x800E7EE0`, `0x800E7EE4` | text record pointer → `cota_title_menu`: the seven-entry menu |
| `0x800E7E80` | `jr $ra`: the stock `>` cursor tile is not drawn |
| `0x800E7F14` | idle time before the attract demo: 900 frames |
| `0x800E7F50`, `0x800E7F8C` | cursor range 0..6 |
| `0x800E7F28` | `jal cota_title_pad_hook`: menu input and dispatch |
| `0x800E8290` | X-MEN logo scroll 32 → 41 (9 pixels up, to make room for seven rows) |

The title art (subtitle 320x28 and MARVEL COMICS badge 48x30, 5,264 bytes) sits at `0x800EA620` and goes to
VRAM at x = 832, y = 256. The menu rows are drawn at y = 139 + 10 × row; `8MB RAM` is drawn at (284, 208)
when the expansion is found. The stock text writer reads a record's 3-byte header before it looks for the
`@` terminator, so the menu record is `"\x00\x00\x00@"`.

**Select screen, `B\SEL.BIN` at `0x800E0600`** (recognised at `0x801BB9C4`, also checked every frame by
`port_tick` because the select screen has more than one load path):

| Address | Change |
|---|---|
| `0x801BB9C4` | `j cota_sel_nav_hook`: three-row navigation |
| `0x801BC26A` | cursor positions of row 2: x `0xE0`, `0x100`, `0x120` at y `0x70` |
| `0x800E16B8` | Group Battle: `jr $ra` skips the select screen; otherwise the stock word is put back |
| `0x801C0F50` | portraits of Juggernaut, Magneto and Akuma (written into the file on disc) |

**Attract, `B\DEMO.BIN` at `0x801EAE00`**: the attract cycle is redirected so that a cold boot goes to the
title, odd phases play a CPU vs CPU demo and even phases the native opening. The words at
`0x801EAF14..0x801EAF30` (the `MISC.AVF` load) are never touched.

## Shared state words

Small fixed words between the C program, the assembly and the hooks:

| Address | Contents |
|---|---|
| `0x80019F40`, `0x80019F44` | last file position and size found by the CD helper |
| `0x80019F60`, `0x80019F80` | RAW128 control blocks, player 1 and player 2 |
| `0x80019FB0` | preload archive descriptor: LBA, sector count, fingerprint |
| `0x80019FF0` | ARCADE AI flag (1 = FAIR, the default) |
| `0x80019FF4` | palette initialised |
| `0x80019FF8` | sprite pass priority mask |
| `0x80019FFC` | palette dirty bits |
| `0x1F800160` | OT limit: emitters refuse primitives past it |
| `0x1F800168` | OT mode: 0 single buffer, 1 = 8 MB `OT_B`, 2 = 2 MB chase |

## Frame pipelines: 2 MB and 8 MB

The stock frame waits for the GPU (`DrawSync`) before building the next OT ([engine.md](engine.md#the-frame)).
The patch runs the CPU's work and the GPU's drawing at the same time. How depends on the RAM:

**2 MB.** There is no room for a second OT (it would need about 55 KB; Sentinel's file leaves 45 KB of
slack). So the next frame's OT is written into the same buffer behind the DMA that is still sending the
current one ("chase", `tools/cota_ot_chase.S`):

```
CPU:  game logic → sprite list + DSM1 decode (staged) → OT build, call by call, behind DMA2 → flush
GPU:  ...........drawing frame N-1 from the OT..................... → drawing frame N
```

Each OT builder call waits until DMA2 has passed what that call wrote last frame plus 1 KB, sets the
limit to DMA2's address minus 128 bytes and builds. If the call ended within 64 bytes of the limit, it
may have refused a primitive, so it is run again from its saved state once DMA2 is idle. Tile uploads are
staged (up to 120 per frame, in Sentinel's old buffer) and sent after the GPU is done. Details in
[patch.md](patch.md#chase-the-dma).

**8 MB.** The OT is double-buffered: the frame builds into `OT_B` (`0x807D0000..0x807E0000`) while the GPU
draws the other. Decoded tiles are kept uncompressed in RAW128 pools, so most frames decode nothing.

Both modes write the same pictures: the test scenes compare them pixel for pixel with the single-buffer
path ([testing.md](testing.md)). Measured results are in [performance.md](performance.md).

## 8 MB memory layout

`psx_probe_8mb` (`common/ps1/psx_ram8.h`) writes the RAM size register (`0x1F801060`, value `0xB88`) and
checks that the upper 6 MB is real RAM and not a mirror: it compares 32 words, writes test patterns at
+2, +4 and +6 MB with a read of the BIOS ROM in between (to drain the write buffer) and reads them back.
On a 2 MB console nothing above 2 MB is written and every 8 MB path stays off.

| Range | Size | Contents |
|---|---:|---|
| `0x80200000..0x80201000` | 4 KB | cache header `ram8_cache_t` |
| `0x80201000..0x80209000` | 32 KB | player 1 RAW128 table: 16,384 × `u16`, tile id → pool slot |
| `0x80209000..0x80211000` | 32 KB | player 2 RAW128 table |
| `0x80211000..0x80630000` | 4.1 MB max | zone A: the preload archive, never evicted |
| `..0x80730000` | | zone B: player 1 fighter at `pin_head`, player 2 fighter at +568 KB, other files in a ring from +1,080 KB |
| `0x80730000..0x80780000` | 320 KB | player 1 RAW128 pool: 2,560 tiles of 128 B |
| `0x80780000..0x807D0000` | 320 KB | player 2 RAW128 pool |
| `0x807D0000..0x807E0000` | 64 KB | `OT_B` |

Cache header (`asm/cota_port.c`):

```
ram8_cache_t: u32 magic 'COT8', head, seq, hits, misses, evicts, ck_fail, pin_head
              ram8_ent_t ent[64]
ram8_ent_t:   u32 magic 'ENT8', pos_bcd, dst_va, size, data_va, cksum, lru; char path[24]
```

Every load asks the cache first, by disc position:

1. **Archive hit.** The file is in the preload archive: LZ4-decoded (`psx_lz4_dec`) straight to its
   destination and checked.
2. **Cache hit.** The file was read before and is still in zone B: copied, checked (rotate-xor checksum
   from `0x811C9DC5`).
3. **Miss.** The file is read from the disc as before, with `NOW LOADING` suppressed, and kept if it is
   at most 1.5 MB.

On a hit the loader's `CdlFILE` (`0x800CCFC0`, `+4`) is filled in as the stock read would leave it, and
`cota_cd_stat` answers the loader's status polling from the cache.

The preload archive (93 files: menus, screens, stages, shared sound banks; 7,846,528 bytes raw, 4,053,778
compressed, 1,982 sectors) is read once at boot, 64 sectors at a time through a bounce buffer at
`0x80180000` (CD DMA cannot write above 2 MB), with a progress bar drawn by GP0 fills. Holding SELECT
stops it after the first 64 sectors. On a soft reset with a valid header and fingerprint it is not read
again.

## Memory card save

Options and unlocks go in their own save, so no other save is ever touched:

| | |
|---|---|
| file | `bu00:BASLUS-00044ACH` (or `bu10:` for slot 2), 1 block |
| title | `COTA ACHIEVEMENTS`, with an icon |
| data | at offset `0x200` of the file (the 5th sector) |

```
+0x00 u32 'ACHV' (0x56484341)
+0x04 u16 number of achievements
+0x06 u16 version
+0x08 u8  bits[8]          unlocked achievements
+0x10 u8  opts[6]          EX OPTIONS (INFINITE X-POWER is never saved)
+0x16 u8  opts_valid
      ...
      u32 checksum
+0x40      Survival best (extension)
```

The code calls the BIOS directly (`InitCARD2`, `StartCARD2`, `_bu_init`, `open`, `read`, `write`,
`close`, `firstfile`, `_card_write`). A write is one 128-byte sector through `_card_write`, done in the
background a step per frame: freely on the title screen and menus, and during a fight only while no CD
read is in flight. A failed step is retried after 60 frames, three times; a missing card is checked again
every 240 frames. A save from the earlier 32-achievement build is upgraded in place. Card I/O that needs
a big buffer uses `0x801C0000`, which is free only on the title screen.

## PS2 and PS3

POPS is the PS1 emulator on PS2 (used through POPStarter and OPL); a PS2 also plays PS1 discs in its own
PS1 mode, and a PS3 through its PS1 emulator (`ps1_netemu`, e.g. a PSX ISO started with webMAN). These
hosts take one profile, the *safe host* profile, decided by one routine, `cota_safe_host`
(`tools/cota_host.S`, 40 B after `cota_fair_ai.S` in the ARCADE AI cave, linked into the C program as an
absolute symbol). It returns 1 when:

- COP0 PRid reads `0x200`: PS2 POPS (a PS1, PS1 emulators and FPGA cores read `0x2`), or
- the BCD BIOS date word at `0xBFC00100` is `0x20010000` or later: a PS2 or PS3 PS1-mode ROM. Every PS1
  BIOS is dated 2000 or earlier; the PS3's `ps1_rom.bin` is dated `0x20030623`. POPS itself reports
  `0x19951204`, so the PRid test is still needed.

It is one `mfc0` and one BIOS ROM read, clobbers only `$v0` and `$v1`, uses no stack and stores nothing, so
it can be called from the VBlank callback. A PSP or PS Vita (Adrenaline) running a PS1 EBOOT passes
neither test and runs the full PS1 profile. The same rule is in `common/ps1/psx_host.h` (`psx_on_pops()`,
`psx_on_ps23_rom()`) for other pepasoft patches.

`asm/cota_pops.c` puts a gate in front of each hook these hosts handle badly. Each asm stub saves `$ra` in
`$t9`, calls `cota_safe_host` and branches (`SAFE_HOST_TEST_NOT`, 5 words, the size of the RC3 PRid-only
test, because `.main` and `.fdx` are nearly full); the C gates in `common/ex_ach/ex_ach.c` call it through
`safe_host()`:

| Gate | Sites | On a safe host |
|---|---|---|
| flip | `0x800B99FC` (`pops_vblank`) | stock VBlank flip |
| sync | `0x800B49B0` (`pops_b49b0`), `0x800203D0` (`pops_drawsync`) | stock palette upload and `DrawSync` every frame: no staging, no chase, no `OT_B` |
| pio | `0x800B9884` (`pops_tile`) | stock `LoadImage` tile upload |
| card | `common/ex_ach/ex_ach.c` | no memory card I/O; EX OPTIONS says NOT SAVED ON PS2/PS3 |
| ach | `common/ex_ach/ex_ach.c` | no achievement checks or banners; the page says NOT AVAILABLE ON PS2/PS3 |

On every other host the gates jump straight to the custom code. The release profile gates all five
(`.main` keeps 12 bytes free with it). The native opening runs in slow motion under POPS, so
`XMOVIE_N.EXE` has two stubs too, written into the PROBE / MARVEL logo code that the opening patch skips
(`0x800F11E0..0x800F1290`). They are hand-assembled by the build, as `XMOVIE_N.EXE` is not linked with the
C program, and carry their own copy of the same date and PRid test:

- `pops_open` (`0x800F11E0`, 13 words), called from `0x800F146C` instead of the stock `DEMO1.STR` call:
  on a safe host it tail-jumps to the stock movie player (`0x800F12B0`) with entry 3 (`DEMO4.STR`, whose
  sectors hold a copy of the original `DEMO1.STR`), otherwise to the opening player at `0x80116000`;
- `pops_crt0` (`0x800F1214`, 14 words), jumped to from CRT0's BSS clear (`0x800F1560`): on a safe host
  the BSS is cleared up to the stock player's end (`0x8013CE38`), otherwise only up to the opening player
  at `0x80116000`.

`CHEATS.TXT` is no longer needed on POPStarter since [the frame-end race fix](#the-frame-end-race-fix).

### The frame-end race fix

`tools/cota_ot_copy.S` (every host, no gate). The 1998 frame ends call `DrawOTag` on the list head and then
clear that head at once ([engine.md](engine.md#the-frame-end-race)); on a slow GPU the deferred
`DrawOTag` finds an empty list. `ot_draw_copy` copies the head word into `ot_head_copy` and calls
`DrawOTag` on the copy:

```
ot_draw_copy:              # 0x800BA19C (libgpu SetDrawMode, never called)
    lw    $t1, 0($a0)      # head word: next pointer, length 0
    lui   $t0, 0x800C
    addiu $t0, $t0, -0x5E4C  # ot_head_copy = 0x800BA1B4
    sw    $t1, 0($t0)
    j     0x800BB020       # DrawOTag(&ot_head_copy)
    move  $a0, $t0
ot_head_copy: .word 0x00FFFFFF   # terminator until the first frame
```

Nothing in the executable, its `B\*.BIN` overlays or the `.init_ovl` reaches `0x800BA19C..0x800BA580`
(checked by the build tests). The three frame-end `jal DrawOTag` call it instead: `0x80019E54` in
`ovl_flush_ot` (`tools/cota_speed.S`) and the stock `0x800B9920` and `0x800B99AC`. There are no other
`DrawOTag` calls; the opening player writes GP0 directly. The full story is in
[patch.md](patch.md#the-black-screen-race).

## The restored disc

| What | Where |
|---|---|
| player 1 fighters, restored | repacked from LBA 3702 (stock `P1\` area) |
| player 2 fighters | stock `P2\` area, except `STO`, `WOL`, `YAB` (LBA 82435, 82687, 82939) |
| sound banks | stock `S\` area, except `STO.AVF` (83123) and `WOL.AVF` (83184) |
| `B\INIT.BIN` | LBA 83227, 54,912 B (title art and `.init_ovl` added) |
| `B\SEL.BIN` | LBA 83254, 922,864 B (portraits added) |
| 8 MB preload archive | LBA 83705, 1,982 sectors (4,059,136 B), 93 files |
| `SLUS_000.44` | LBA 85687, 1,165,312 B (boot cards appended) |
| `VIDEO\DEMO2.STR` sectors | `OPENING.PAK`, 399,732 B |
| `VIDEO\DEMO1.STR` | video sectors (7 of 8) carry the opening's tile stream; the music sectors are untouched |
| `VIDEO\DEMO4.STR` sectors | a copy of the original `DEMO1.STR`, for PS2 / PS3 |

Files that moved past the old end of the data are relocated in the ISO 9660 directory; every rewritten
sector gets its MODE2 Form 1 EDC/ECC. Track 1 grows by 3,821 sectors (track 2 moves from 18:21:10 to
19:12:06 in the `.cue`) and the 18 CD audio tracks are copied unchanged after it. The image is 541,185,792
bytes and every build gives the same SHA-1, `ba4b97786e7f5d3f9563d8893ee407215c1a1120`.

## Build pipeline

Nothing from the game is distributed. The image is built from the user's disc (USA, checked by SHA-1) and
the CPS2 set `xmcota` (Euro 950331, files found by CRC-32 and size), by a fixed pipeline:

| Stage | What it does |
|---|---|
| verify | checks the disc and finds the 20 arcade files |
| extract | extracts track 1's files |
| tiles | turns the CPS2 graphics ROMs into PlayStation 4bpp tiles (262,144) with the pen map of [engine.md](engine.md#palettes) |
| chars | matches the animation trees, picks the restored frames, rebuilds every fighter file in both slots with DSM1 banks |
| sentinel | re-encodes Sentinel's bank in DSM1 inside his original size |
| audio | matches, resamples and ADPCM-encodes the arcade voices into the `.AVF` banks |
| disc | patches the executable and overlays, builds title art, portraits, opening pack and preload archive, writes the image and `.cue` |

What the builder ships is code and structure only: which arcade frame goes where, which sample replaces
which voice, the opening's per-frame layout (tilemap cells, scroll, sprite lists, palette row offsets in
the program ROM), and checksums. A test scans the builder's data for game bytes.

### Recorded decisions and toolchain

The browser cannot run GCC, and the build must not depend on the machine. Two things are recorded once by
the developer and replayed by every build:

- **The MIPS toolchain.** Each gcc, ld, objcopy or nm command is keyed by its arguments and the SHA-1 of
  its inputs, and its outputs are stored. An output that contains bytes of the game (a link against the
  executable's addresses copies some) stores those bytes as references into the user's disc files,
  filled in at build time.
- **The searches.** How many restored frames fit each slot, the encoder's model tables, and the arcade
  sample for each PlayStation voice. These are decisions (counts, sample numbers, code lengths) keyed by
  the SHA-1 of their inputs, so floating-point differences between machines cannot change the result.

A command or search with no record stops the build. Other recorded data: the files to take from the
disc's root and their known hashes.

The hot loops (DSM1 parse and emit, the CPS2 graphics unshuffle, LZ4, SPU ADPCM, the resampler, CD
EDC/ECC) are C kernels, native on the command line and WebAssembly in the browser; the plain and numba
versions of the same loops give the same bytes and serve as the reference.

| | Build time |
|---|---:|
| command line, C kernels | 49 s |
| command line, numba | 76 s |
| browser page | 86 s |

Measured on Windows 11.

## The browser patcher

The release page runs the same pipeline in Pyodide (0.25.1) inside a Web Worker. It reads the user's
files in slices, and writes the download from slices of the user's own disc plus the new sectors, so the
image is never whole in memory. The page is 6.8 MB. The user's files are read locally and are not uploaded.

## Safety checks

The patch writer refuses to build an executable that:

- writes below `0x80010000` (kernel RAM),
- writes into Sentinel's buffer `0x8001C35C..0x80020360` statically,
- writes into libetc's interrupt stack `0x800C7B04..0x800C8AE4`,
- overflows any cave,
- has a load-delay hazard (an R3000 load whose result is used by the next instruction) in any assembly
  blob,
- has resident code pointing into `.init_ovl`.

A test also scans every `tools/*.S` for a branch in another branch's delay slot (the cause of one crash,
[patch.md](patch.md#bugs-worth-knowing)).
