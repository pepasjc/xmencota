# How the patch is tested

Testing runs in three automatic layers, driven by `uv run pepa check`, plus measurement routes and
hardware runs started by hand. The test framework (layers, fixtures, golden values, `pepa doctor`)
comes from pepa-tools, which will be published together with this project's tests and tools; the test
files cited below are in `tests/` of the project.

## `pepa check`

```bash
uv run pepa check                    # unit -> build -> scenario, one verdict table
uv run pepa check --fast             # unit + build only
uv run pepa check --strict           # a skipped layer counts as a failure (release gate)
uv run pepa doctor psx               # what is missing for the scenario layer (cores, BIOS)
```

A layer that cannot run is reported as SKIP with its reason. A skip is not a pass.

Recorded values ("goldens") are in `tests/expected.json`: the SHA-1 of the built `.cue` and pixel hashes
of the title and select screens on 2 MB and 8 MB. The SHA-1 of the release image is kept in
`builder/data/known.json`. A golden changes only on purpose, after the new output has been checked.

Last full run before the 1.0 release, all with no skip:

| Layer | Tests | Result |
|---|---:|---|
| unit | 42 | all pass |
| build | 17 | all pass |
| scenario | 24 | all pass |

### Layer 1: unit

No disc image, no emulator, no arcade set. Synthetic data only.

- `tests/test_unit.py`: the DSM1 and DSX encoders round-trip (`tools/cota_codec.py`); the port's compact
  sprite descriptors round-trip; the `.AVF` sample bank parser; `.cue` MSF shifting when track 1 grows;
  the ARCADE FRAMES OFF remap tables round-trip, and their packed layout matches the C structs in
  `asm/cota_port.c`.
- `tests/test_build.py` (unit part): the sound bank upload goes to `spu_write_fast` and fits before the
  ARCADE AI code; no `tools/*.S` has a branch in a branch delay slot.
- `tests/test_pops.py` (unit part): the POPS gate names and aliases; the `XMOVIE_N.EXE` stubs read COP0
  PRid and compare with `0x200`, and the forced test variant only drops the branch.
- `tests/test_opening_src.py` (unit part): the CPS2 pen tables agree with the PS1 tile layout; colour
  brightness; palette row lookup; layer and sprite order when composing a frame; the opening recipe and
  track hold references only (no pixels, no colours).
- `tests/test_builder.py` (unit part): toolchain program names and output positions; record keys ignore
  line endings; replay writes outputs and tokens; game-byte references round-trip; the arcade scan
  accepts any file names, needs the parent zip for a clone set and refuses wrong sets; disc size
  refusals; `.cue` text; the builder's data holds no game files; every frozen tool has its data files;
  the virtual image equals a real copy; the CPS2 tile pen tables and packing.
- `tests/test_video_tools.py`: the recording helpers turn achievement banners off on the restored build
  only, and the banner detector finds the banner at any size and ignores look-alikes.

### Layer 2: build

Needs your own Redump dump and arcade set; skips without them.

- `tests/test_build.py`: the executable patches and every code cave fit; the image's SHA-1 and valid
  MODE2 EDC/ECC on every changed sector; the fighter manifests and the sound RAM budget for every fighter
  pair and stage; player 2's remap tables follow player 2's own layout; every fighter bank, Sentinel's
  included, is DSM1 and the DSX decoder is gone; the title text record writes nothing past its header (a
  model of the game's text writer runs over the built image).
- `tests/test_pops.py`: the release image carries the POPS profile (each gated hook goes through a PRid
  stub); a `COTA_POPS=none` build has no gate code; the release `XMOVIE_N.EXE` has the opening gate and
  the original opening movie in `DEMO4.STR`'s sectors.
- `tests/test_opening_src.py`: the recipe and your `xmcota.zip` give exactly the files the emulator frames
  gave (digests in the recipe), for the scenes and for every recorded frame of the track.
- `tests/test_builder.py`: the command-line builder gives the release SHA-1; the DSM1 kernels give the
  same bytes native, as WebAssembly and in numba; the patcher page, run under Node with Pyodide, gives the
  release SHA-1.

### Layer 3: scenario

Each scenario test boots the built image in a libretro core and drives it with scripted pad input,
reading RAM, VRAM, SPU RAM and the picture. Beetle PSX (`mednafen_psx`) stands for a 2 MB console,
SwanStation for 2 MB and 8 MB.

| Test | Core | What it checks |
|---|---|---|
| `test_scenario_boot.py` | SwanStation | a hands-off cold boot shows exactly one boot card, then the game |
| `test_scenario_2mb.py` | Beetle 2 MB | title without the 8 MB badge, select, Sentinel vs Psylocke and Sentinel vs Iceman with no crash; the memory card save is created, EX OPTIONS and ARCADE AI are saved and reload after a cold reboot |
| `test_scenario_swan2mb.py` | SwanStation 2 MB | no badge, Magneto vs Juggernaut runs cleanly |
| `test_scenario_8mb.py` | SwanStation 8 MB | badge, pinned and LRU cache, RAW128 pools, audio, rematch, Sentinel |
| `test_scenario_saturn_modes.py` | SwanStation 8 MB | Survival, Group Battle and achievement unlocks end to end |
| `test_scenario_arcade_frames_off.py` | Beetle 2 MB, SwanStation 8 MB | VERSUS matches with ARCADE FRAMES OFF run past ROUND 1; NOW LOADING stays below the title menu |
| `test_scenario_attract_boat.py` | Beetle 2 MB | the attract cycle and the Mutant Hunting boat transition; CD-XA stops cleanly when the opening is skipped |
| `test_scenario_perf.py` | SwanStation | 2 MB frame rate in the heaviest fights; 8 MB heavy fight; the chase draws pixel-identical frames to the old order; a fight keeps running with a 12 KB OT that fills every frame |
| `test_scenario_loads.py` | SwanStation 2 MB | sound banks land in SPU RAM byte-exact (with and without an I/O tail) and the select and battle loads stay within their frame counts |
| `test_scenario_opening_match.py` | SwanStation, FBNeo | the native opening is the arcade opening frame by frame: every PS1 frame shows the arcade frame of that moment, or holds the previous one within limits; the arcade reference is captured at test time from your `xmcota.zip` |
| `test_scenario_pops.py` | Beetle 2 MB | the POPS profile forced on (`COTA_FORCE_POPS`): boot, title and a battle on the stock paths, the original opening movie frame for frame; the release image on a PS1 host keeps every custom path, unlocks achievements and uses the memory card |
| `test_scenario_popups.py` | SwanStation | `ex_rec_hide_popups` hides the banner but keeps the unlock |
| `test_opening_src.py` (scenario part) | FBNeo | recording the opening again from a fresh FBNeo session reproduces the recipe |

Emulators never report the POPS PRid, so the POPS paths run through a test variant built with
`COTA_FORCE_POPS=1`, which takes them on every host.

## Measurements

- **Frame rate:** `tools/perf_2mb.py` loads a battle savestate and plays 1,500 scripted frames with fixed
  inputs; FPS is logic frames over wall time, "slow" the share of logic frames that took two or more video
  frames. `--prof` gives the per-stage times in [patch.md](patch.md#60-fps). The VERSUS table in the README
  comes from 25 seconds of scripted play per fight on the 1998 disc and on both restored modes.
- **Loads:** the route of `tools/video/chart_loads.py` plays the same picks on each version and traces
  every file read by polling `CdReadFile`'s `CdlFILE` (`0x800CCFC0`); times are frames at 59.82 Hz.
- **Opening:** `tools/opening_compare.py` compares a PS1 capture of the opening with the arcade reference,
  scene by scene and frame by frame.

## Hardware

**PS1 with PSIO.** Used during development; the problems found there were fixed. The patch writes no
code below `0x80010000`, where the BIOS and PSIO keep data.

**MiSTer.** Boot, title and attract screens were checked during development.

**PS2 with POPStarter / OPL.** Playable with `CHEATS.TXT` (`$SAFEMODE`, `$COMPATIBILITY_0x04`). Without it
the menu is black and the picture blinks. With it: occasional black lines in fights, slightly more often
than in the original game, which shows them on POPS too; no slowdown. Which custom hooks POPS handles
badly was found on the PS2 with a set of bisect images, one gate each.

## What stays manual

Image and sound quality on real hardware, long play sessions, and anything a scripted route cannot reach.
The README and the release notes list the known issues.
