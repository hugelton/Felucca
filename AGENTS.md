# AGENTS.md: working on Topo (a fork of Felucca for the M-VAVE FM-1)

Read this before you change anything. These are the rules that broke the build on 2026-12-18, and how this repo fits together.

## What this repo is

- **Felucca** (upstream: github.com/hugelton/Felucca, 1.8.5, commit `f5b8b5d`) is replacement firmware for the M-VAVE FM-1 synth.
- **Topo** adds a drone engine on top:
  - `firmware/src/drone_dsp.c` / `drone_dsp.h`: the engine (`TopoDroneDSP`). Its knob fields are `detune`, `warb`, `flt`, `chor`. There are no fields called `filter_cutoff`, `warble` or `chorus_mix`.
  - `firmware/src/audio.c`: includes `drone_dsp.c`, owns `topo_dsp` and `topo_initialized`, and mixes the drone into the output (`topo_mix_into_q15`).
  - `firmware/src/ui_draw.c` `topo_draw_contours`: draws the contour overlay from `topo_dsp`.
- **Submodules** (do not edit them): `firmware/bsp` (felucca-bsp, the hardware layer incl. USB) and `firmware/engines`.

## How the firmware is built (one big file)

`firmware/src/felucca.c` `#include`s every `.c` file into **one compilation unit**. Consequences:

1. **Order matters.** A function must appear before it is first called, or be declared earlier. "implicit declaration of function X" means X is defined later in the include order, or not at all.
2. **All names share one namespace.** `fx.c` has `#define mix_l (mx[0].l)` and `mix_r`, `send_c`, `send_d`. A local variable with one of these names anywhere after `fx.c` breaks the build. Search for `#define <name>` before you introduce a new short name.
3. Everything is `static`. There is no linker to resolve names across files.

The host tests (`tests/*.c`) do the same thing: they `#include "../firmware/src/xxx.c"` directly.

## Hard rules

1. **Never paste a partial file.** On 2026-12-18 a commit titled "commit" cut `firmware/src/ui_input.c` from 1,991 lines to 212. The missing functions (`ui_input`, `ui_leds`, `key_leds`, `rec_tap`, `page_tap`, `edit_param`, `act_do`, `arp_led`, `live_rec_sel`, ...) then looked like "missing symbols" in the tests. After editing any file, check that its line count is close to what it was: `git diff --stat`.
2. **Don't stub out a missing function in a test.** If a test says a firmware function is missing, find out why (`git log -- <file>`, `grep -rn "name(" firmware/src`). A stub that returns 0 makes the test meaningless.
3. **Don't loosen a test's check to make it pass** (for example changing `>` to `>=`, or defining a missing constant as 0). Find out what changed. If the behaviour really changed on purpose, update the check *and* say why in a comment.
4. **Read the FIRST error in a C compile log, not the last.** One missing `{` or one duplicated line produces hundreds of "expected '=', ',', ';' ... before '{'" errors. Only the first few lines matter.
5. **Generated headers are not in git.** They're made by `tools/gen_*.py` into `build/gen/`: `felucca_tables.h`, `felucca_samples.h`, `felucca_fm6.h`, `felucca_adpcm.h`, `ui_fonts.h`, `ui_icons.h`, `ui_keycaps.h`, `ui_palettes.h`. "fatal error: X.h: No such file" means a generator isn't run; add it to `.github/workflows/topo-ci.yml`.
6. Commit with a real message that says what changed and why. Never just "commit" or "Update file.c".

## The BSP changed under the upstream tests (already handled)

Felucca 1.8.5 moved `firmware/bsp` to `34a15b9` but didn't update all of its tests. Two behaviours changed, and the tests have been updated to match:

- **USB SysEx frames now queue** instead of being dropped while one waits. Use `ota_frame_get(&p, &n)` / `ota_frame_done()`, and check "anything waiting" with `sx_made != sx_taken`. `sx_ready` and `sx_frame_len` no longer exist. Call `ota_frame_done()` only after a successful `ota_frame_get()`: each call counts as one frame taken.
- **The USB audio rate loop follows the FM-1 clock** (`fm1_ticks()`, `UA_TPF` ticks per I2S frame; nominal I2S is 44117.6 Hz). In `tests/uac_test.c`, `fm1_ticks()` is driven from the simulated time, so it must never be stubbed to return 0. The loop handles about ±630 ppm of clock error.

## Checking your work

- **CI** (`.github/workflows/topo-ci.yml`) has two jobs:
  - `host-check`: generates the headers and runs `tests/run_tests.sh`. A failing test prints `!! FAILED: <name>`, and the final line lists every failure. Search the log for `!! FAILED` and for the first `error:`.
  - `firmware`: downloads JieLi's toolchain and the AC79 SDK and builds the real FM-1 package. Download it from the run's **topo-firmware** artifact (`felucca.fwsc`).
  - `browser`: publishes the browser emulator (`web/emu/`: the whole firmware compiled to WebAssembly, with an on-screen FM-1) to https://apelley42-blip.github.io/Topo/. It is rebuilt on every push, even when a test fails. GitHub Pages must be switched on once: Settings > Pages > Source: GitHub Actions. Try changes there before flashing the FM-1.
- **Locally** (Mac, from the repo root), with `pip3 install Pillow fonttools`: run the same commands as the "Generate headers & run host tests" step in the workflow. The full suite takes about 10–15 minutes.
- Before every push: `git diff --stat` (no file unexpectedly shrunk), then the build, then the tests.

## Putting it on the FM-1

1. Back up your projects and presets first (the web installer or editor has a backup).
2. Get `felucca.fwsc` from the `topo-firmware` artifact of a green CI run (or build it locally with `./build.sh`, see BUILDING.md).
3. Install it over USB: `pip3 install mido python-rtmidi`, then `python3 tools/fm1_install.py felucca.fwsc`. The official firmware can be restored with the stock `FM-1.fwsc` from M-VAVE (see README.md).

## Known open risks (not yet verified on the device)

- **RAM:** `TopoDroneDSP` holds a 1-second stereo echo (`TOPO_MAX_ECHO_SAMPLES` 48000 × 2 × int16 ≈ 192 KB). If the `firmware` job fails at link time with a RAM/section overflow, shrink `TOPO_MAX_ECHO_SAMPLES`.
- **CPU:** the drone renders in float every audio block on top of Felucca's mix. If audio drops out on the device, that's the first place to look (Felucca's own engines use fixed-point; see the CPU figures in BUILDING.md).
- `audio.c` uses `topo_mix_gain = 0.45f`, and the drone starts at `song.g[G_BPM]` (Felucca keeps the tempo there; `song_t` has no `bpm` field).
