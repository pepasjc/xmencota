# How the patch is tested

Testing runs in three automatic layers, driven by `uv run pepa check`, plus measurement routes and
hardware runs started by hand. The framework (layers, fixtures, golden values, emulator driver,
`pepa doctor`) comes from pepa-tools; the test files cited here are in the project's `tests/` folder,
which is not part of this repository.

## Contents

- [Running the tests](#running-the-tests)
- [Results for 1.0](#results-for-10)
- [Methods](#methods)
- [Layer 1: unit](#layer-1-unit)
- [Layer 2: build](#layer-2-build)
- [Layer 3: scenario](#layer-3-scenario)
- [Measurements](#measurements)
- [Hardware](#hardware)
- [What stays manual](#what-stays-manual)

## Running the tests

```bash
uv run pepa check                    # unit -> build -> scenario, one verdict table
uv run pepa check --fast             # unit + build only
uv run pepa check --strict           # a skipped layer counts as a failure (release gate)
uv run pepa doctor psx               # what is missing for the scenario layer (cores, BIOS)
```

| Layer | Needs |
|---|---|
| unit | nothing: synthetic data only |
| build | the user's disc dump and arcade set; the image is built once and shared by the tests |
| scenario | the built image, libretro cores (Beetle PSX, SwanStation, FBNeo), a PS1 BIOS |

A layer that cannot run is reported as SKIP with its reason. A skip is not a pass; the release gate
(`--strict`) fails on it.

## Results for 1.0

Last full run before the release, with no skip:

| Layer | Tests | Result |
|---|---:|---|
| unit | 43 | all pass |
| build | 18 | all pass |
| scenario | 34 | all pass |

## Methods

**Golden values.** Recorded expected values live in `tests/expected.json`: the SHA-1 of the built `.cue`
(`build.out_cue_sha1`) and pixel hashes of the title on 2 MB and 8 MB and of the select screen on 8 MB
(`image.title_2mb`, `image.title_8mb`, `image.charsel_8mb`). The SHA-1 of the release image is in the
builder's data. A golden changes only on purpose, after the new output has been checked by eye.

**Differential tests.** Where there is a reference, the test compares against it instead of against a
stored value:

- the native opening against the arcade, captured at test time from the user's own `xmcota.zip` in FBNeo;
- the 2 MB chase against the single-buffer drawing order, same savestate, pixel for pixel;
- the command-line builder, the numba kernels, the WebAssembly kernels and the browser page against
  each other and the release SHA-1;
- the PS2 / PS3 profile against the stock paths, the release build on a PS1 host against the custom paths;
- the release on a slow GPU against the stock disc on the same slow GPU, with and without the frame-end fix.

**Models of the game.** Some checks run a small model of a stock routine over the built image, for
example the title text writer, to prove the patched data does what the game's code will do with it.

**No game data in tests.** Arcade references and captures are made at test time from the user's files
and cached outside the repository; only metrics are compared.

**Reproducing bugs.** Every bug fixed during development got a test that failed before the fix (the
ARCADE FRAMES OFF freeze, NOW LOADING over the menu, the full-OT crash, the title text record, the branch
in a delay slot, the frame-end OT race).

## Layer 1: unit

No disc image, no emulator, no arcade set.

| File | Test | Checks |
|---|---|---|
| `test_unit.py` | `test_fast_rd_roundtrip` | row-delta tile mode round-trips |
| | `test_dsm1_and_dsx_hybrid_encode` | DSM1 and DSX encoders round-trip, mode selection |
| | `test_probe_desc_compact_roundtrip` | the port's compact sprite descriptors round-trip |
| | `test_avf_parser_synthetic` | `.AVF` sound bank parser |
| | `test_cue_msf_shift` | `.cue` track times move correctly when track 1 grows |
| | `test_fdx_stock_frame_tables_roundtrip` | ARCADE FRAMES OFF remap tables round-trip |
| | `test_fdx_c_layout_matches_packer` | the packed layout matches the C structs in `asm/cota_port.c` |
| `test_build.py` | `test_sound_banks_upload_by_dma` | the `SpuWrite` call goes to `spu_write_fast`, which fits before the ARCADE AI code |
| | `test_asm_has_no_branch_in_a_delay_slot` | no `tools/*.S` has a branch in a branch delay slot |
| `test_pops.py` | `test_pops_gate_names` | PS2 / PS3 gate names and aliases |
| | `test_xmovie_pops_stubs` | the two `XMOVIE_N.EXE` stubs, run in pepa's R3000 interpreter as on each host model (below): a safe host plays the stock movie and clears the stock BSS, a PS1 the restored opening; the forced variant only drops the PS1 branches |
| `test_opening_src.py` | `test_pen_luts_and_ps1_tiles_agree` | CPS2 pen tables agree with the PS1 tile layout |
| | `test_colours_brightness` | CPS2 colour and brightness conversion |
| | `test_find_rows_segments` | palette row lookup in the program ROM |
| | `test_compose_layer_and_sprite_order` | layer and sprite order when composing a frame |
| | `test_recipe_holds_references_only`, `test_track_holds_references_only` | the opening recipe and track hold references, no pixels or colours |
| `test_builder.py` | | toolchain program names and output positions; record keys ignore line endings; replay writes outputs and tokens; game-byte references round-trip; recorded array packing; the arcade scan accepts any file names, needs the parent set for a clone and refuses wrong sets; disc size refusals; `.cue` text; the builder's data holds no game files; every frozen tool has its data files; the virtual image equals a real copy (with and without growth); CPS2 tile pen table and packing; DSM1 kernels give the same bytes native, as WebAssembly and in numba |
| `test_video_tools.py` | | recording helpers: the banner-off flag address comes from the build symbols and is written only on the restored build; the restored build is detected once loaded; the banner detector finds the banner at any size and ignores look-alikes |

## Layer 2: build

Needs the user's own disc dump and arcade set; skips without them.

| File | Test | Checks |
|---|---|---|
| `test_build.py` | `test_cota_ex_and_core_patches_fit` | every patch and every code cave fits; the static safety checks pass ([architecture.md](architecture.md#safety-checks)) |
| | `test_build_iso_edc_ecc_and_sha1` | the image's SHA-1 equals the golden; every changed sector has valid MODE2 EDC/ECC |
| | `test_manifests_and_spu_budget` | fighter manifests; `MISC.AVF`, the largest stage bank and every pair of fighter banks fit in sound RAM |
| | `test_p2_stock_frame_remaps_follow_p2_layout` | player 2's remap tables follow player 2's own file layout |
| | `test_every_sprite_bank_uses_the_fast_codec` | every fighter bank, Sentinel's included, is DSM1; no DSX left |
| | `test_title_menu_text_record_stores_nothing` | a model of the stock text writer, run over the built title, writes nothing past the record header |
| | `test_every_frame_end_drawotag_goes_through_ot_draw_copy` | `ot_draw_copy` sits in dead libgpu code (nothing in the executable, its overlays or `.init_ovl` reaches `0x800BA19C..0x800BA580`) and every frame-end `DrawOTag` call (`0x80019E54`, `0x800B9920`, `0x800B99AC`) goes through it |
| `test_pops.py` | `test_release_image_has_pops_profile` | each gated hook in the release goes through a stub that calls `cota_safe_host`; `cota_safe_host` and every stub, run in the R3000 interpreter on each host model, take the stock path exactly on a safe host |
| | `test_pops_none_build_has_no_gate` | a build without the POPS profile has no gate code |
| | `test_release_xmovie_has_pops_opening_gate` | the release `XMOVIE_N.EXE` has the opening gate, and `DEMO4.STR`'s sectors hold the original opening |
| `test_opening_src.py` | `test_recipe_renders_the_emulator_files`, `test_track_renders_the_recorded_frames` | the recipe plus the user's `xmcota.zip` give exactly the frames the emulator gave (digests in the recipe), for the scenes and for every recorded frame |
| `test_builder.py` | `test_cli_matches_release_sha1` | the command-line builder gives the release SHA-1 |
| | `test_page_matches_release_sha1` | the patcher page, run under Node with Pyodide, gives the release SHA-1 |

## Layer 3: scenario

Each scenario test boots the built image in a libretro core and drives it with scripted pad input,
reading RAM, VRAM, SPU RAM and the picture. Beetle PSX (`mednafen_psx`) stands for a 2 MB console;
SwanStation runs 2 MB and 8 MB.

| File | Core | Checks |
|---|---|---|
| `test_scenario_boot.py` | SwanStation, Beetle | a hands-off cold boot shows both boot cards in order (the pepasoft logo, then the X-Men card held for its 270 frames, matched pixel for pixel against the card rendered from the disc), then the opening |
| `test_scenario_2mb.py` | Beetle 2 MB | title without the 8 MB badge (golden), select, Sentinel vs Psylocke and Sentinel vs Iceman with no crash; the memory card save is created, EX OPTIONS and ARCADE AI are saved and reload after a cold reboot |
| `test_scenario_swan2mb.py` | SwanStation 2 MB | no badge; Magneto vs Juggernaut runs cleanly |
| `test_scenario_8mb.py` | SwanStation 8 MB | badge (golden), pinned and LRU cache, RAW128 pools, sound, rematch, Sentinel |
| `test_scenario_saturn_modes.py` | SwanStation 8 MB | Survival, Group Battle and achievement unlocks end to end |
| `test_scenario_arcade_frames_off.py` | Beetle 2 MB, SwanStation 8 MB | VERSUS with ARCADE FRAMES OFF runs past ROUND 1 for several fighter pairs; NOW LOADING stays below the title menu |
| `test_scenario_attract_boat.py` | Beetle 2 MB | the attract cycle and the stage boat transition; CD-XA stops cleanly when the opening is skipped |
| `test_scenario_perf.py` | SwanStation | frame rate thresholds; chase pixel identity; full-OT no-crash (below) |
| `test_scenario_loads.py` | SwanStation 2 MB | sound banks land in SPU RAM byte-exact (with and without an I/O tail); select load under 440 frames and battle load under 1,220 (measured 411 and 1,156; 485 and 1,351 with I/O uploads) |
| `test_scenario_opening_match.py` | SwanStation, FBNeo | the native opening against the arcade, frame by frame (below) |
| `test_scenario_pops.py` | Beetle 2 MB | the PS2 / PS3 profile forced on: boot, both boot cards, title (golden) and a battle on the stock paths, and the original opening movie frame for frame; the release image on a PS1 host keeps every custom path, unlocks achievements and uses the memory card; the release on a BIOS re-dated as the PS3's (`0x20030623`) takes the whole safe profile (no card, no achievements, no chase, the original opening movie); the date boundary: 2000 is a PS1, 2001 is safe |
| `test_scenario_ot_race.py` | Beetle 2 MB, SwanStation 8 MB | the frame-end race on a slow GPU (below): the release draws the title, select and a fight on Beetle 2 MB, SwanStation 8 MB and the forced PS2 / PS3 profile, with every `DrawOTag` on the copied head; the stock disc goes black on the same slow GPU and is drawn with the release's `ot_draw_copy` words poked in |
| `test_scenario_popups.py` | SwanStation | the recording flag hides the banner but keeps the unlock |
| `test_opening_src.py` (scenario part) | FBNeo | recording the opening again from a fresh emulator session reproduces the recipe |

Emulators never report the POPS PRid, so the POPS paths run through a test variant built with
`COTA_FORCE_POPS=1`, which takes them on every host. The BIOS date path runs on the release image itself:
the test boots it on a copy of the user's PS1 BIOS with only the date word at `0x100` changed (kept in the
scratch directory, never in the repository).

**Host models.** The unit and build checks of the host test run the code in pepa's R3000 interpreter with
the PRid and BIOS date of a PS1 (1995, and the newest, 2000), PS2 POPS (PRid `0x200`, date 1995), the first
PS2 date (2001) and the PS3's ROM (`0x20030623`).

### Slow GPU

Emulators draw fast, so the frame-end race never shows there. `test_scenario_ot_race.py` puts a burner in
front of `DrawOTag` (in dead libgpu code at `0x800BA354`): it prepends two full-VRAM VRAM-to-VRAM copies
(GP0 `0x80`, source = destination, the picture is unchanged) to every list, so DMA channel 2 reaches the
caller's head word late, as on PS2 POPS without `$COMPATIBILITY_0x04`. It counts the `DrawOTag` calls whose
list does not start at `ot_head_copy` and checks that each screen is drawn. On RC4 (before the fix) the
title, select and 2 MB fight were black on Beetle and SwanStation, with uncopied calls; on 1.0 every screen
is drawn and no call is uncopied.

### Performance thresholds

Battle-live savestate, then 1,500 scripted frames:

| Scene | Minimum FPS | Maximum slow frames | Measured |
|---|---:|---:|---|
| 2 MB heavy: Silver Samurai vs Sentinel | 56.0 | 6% | 58.0, 3.2% |
| 2 MB hyper: Cyclops vs Sentinel, Hyper X | 53.5 | 11% | 55.7, 7.3% |
| 2 MB regular: Wolverine vs Storm | 59.0 | 1.5% | 59.5, 0.5% |
| 8 MB heavy | 55.5 | 7% | 57.1, 4.7% |

`test_2mb_chase_draws_the_same_picture` runs the heavy and hyper scenes with the chase on and off and
compares the picture at every checkpoint. `test_full_ot_does_not_crash` caps the OT at 12 KB so it fills
every frame, with and without the chase, and requires the fight to keep running (at least 200 logic
frames); before the delay-slot fix it ran 1 logic frame in 300.

### Opening against the arcade

The PS1 capture starts when the opening pack is in RAM; frame 0 is found from the black gaps between
scenes. For each opening frame:

- **exact**: at least 97% of its pixels within 16 levels of the arcade frame of that moment (BGR555
  colours; the INSERT COIN / PRESS START strip is left out);
- **held**: it shows the arcade's previous frame (a dropped frame), at most 2 in a row and 10% of a scene;
- **close**: 95% to 97%, the recording's own colour deviations, at most 5% of the opening;
- anything else fails: a wrong pose, a stand-in sprite, a misplaced layer, a wrong palette, a background
  out of sync.

Each scene's similarity must also be at least 0.95 and not lower than the previous build's score. A
second check compares the PS1 against the recording itself (98% drawn exactly), which tests the PS1 side
alone: tiles, cell maps, CLUTs, row scroll, sprite masks and stream timing.

## Measurements

Started by hand, not part of `pepa check`; their results are in [performance.md](performance.md).

- **Frame rate:** a battle savestate plus 1,500 scripted frames; FPS is logic frames over video time,
  "slow" the share of logic frames that took two or more video frames. A profiling mode gives per-stage
  times.
- **VERSUS benchmark:** the same picks and button presses on every version (1998 disc, restored 2 MB and
  8 MB, arcade, Saturn), timing each step and the frame rate over 25 seconds of three fights.
- **Loads:** every file read traced by polling `CdReadFile`'s `CdlFILE` (`0x800CCFC0`); frames at
  59.82 Hz.
- **Opening:** a PS1 capture compared with the arcade reference, scene by scene and frame by frame.

## Hardware

**PS1 with PSIO.** Used during development; release candidates passed a full play-test on it, and the
final image (SHA-1 `ba4b9778…`) was play-tested there. The patch writes no code below `0x80010000`, where
the BIOS and PSIO keep data, and keeps the loader's VBlank waits.

**MiSTer.** Boot, title and attract screens were checked during development.

**PS2 with POPStarter / OPL.** The final image plays without any `CHEATS.TXT` (the one in the release zip,
`$SAFEMODE` and `$COMPATIBILITY_0x04`, is optional). Occasional black lines in fights, as in the original
game on POPS; no slowdown. Up to RC4 the image needed `CHEATS.TXT`: without it the menu was black and the
picture blinked, the frame-end race ([patch.md](patch.md#the-black-screen-race)). Which custom hooks POPS
handles badly was found on the PS2 with a set of bisect images, one gate each.

**PS3 with webMAN (PSX ISO).** The final image takes the safe profile by the BIOS date and plays, with no
black lines in fights.

**PS Vita with Adrenaline.** A PS1 EBOOT of the final image made with pop-fe (which converts the CD audio
to ATRAC3) runs with every feature: achievements, memory card saves, the restored opening.

The image tested on the PS2 and PS3 was a prototype byte-identical to the release.

## What stays manual

Image and sound quality on real hardware, long play sessions, and anything a scripted route cannot
reach. The README and the release notes list the known issues.
