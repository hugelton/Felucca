# AGENTS.md: working on Topo (a fork of Felucca for the M-VAVE FM-1)

Read this before you change anything. These are the rules that broke the build on 2026-12-18, and how this repo fits together.

## What this repo is

- **Felucca** (upstream: github.com/hugelton/Felucca, 1.8.5, commit `f5b8b5d`) is replacement firmware for the M-VAVE FM-1 synth.
- **Topo** adds one engine on top: **TOPO**, a drone pad, engine number **15**, picked per track like any Felucca engine. A track on another engine never runs it, and a TOPO track with no note sounding is exactly silent. (There is no always-on drone any more: `audio.c` is Felucca 1.8.5's.)
  - `firmware/src/drone_dsp.c` / `drone_dsp.h`: the DSP layer (`TopoDroneDSP`, `topo_dsp_init`, `set_chord`, `set_voice_levels`, `set_knobs`, `set_bpm`, `set_engine`, `process_block`). Float, no libm, no mutable globals. Its knob fields are `detune`, `warb`, `flt`, `chor`; there are no fields called `filter_cutoff`, `warble` or `chorus_mix`. `TOPO_MAX_ECHO_SAMPLES` defaults to 0 (no echo).
  - `firmware/src/eng_topo.c`: the `engine_t` adapter. The part's voices carry the notes and the ADSR but render nothing; `topo_render` puts each voice's pitch and amplitude in one of four slots, `topo_post` renders the drone once a block into the part. State per part in the part's engine memory (`engines.c` `eng_mem`, at most `ENG_MEM_PART` = 12,888 B; TOPO uses about 330 B).
  - Registration: `core.h` (`FELUCCA_TOPO`, `ENGI_TOPO`, `NENGINES` 16), `engines.c` (`ENGINES[]`, `ENGINE_ORDER`, `eng_ok`, and `ENG_ADPCM_GONE`, the placeholder for 14 when ADPCM is not built), and one entry each in `params.c` `N_ENGNAME`, `midi_control.c` `MIDI_CC_ENG`, `fx.c` `ENG_VCOST`, `category.c` `PRESET_CAT`, `favorites.c` (TOPO's favourites live in `factory[13][30..31]`), `web/editor.html` (`ENG`, `ENGINE_ORDER`).
  - `firmware/src/ui_draw.c` `topo_draw_contours`: the contour overlay, from the selected track's drone (`topo_dsp_of`), only while that track plays TOPO.
- **Submodules** (do not edit them): `firmware/bsp` (felucca-bsp, the hardware layer incl. USB) and `firmware/engines`.

## How the firmware is built (one big file)

`firmware/src/felucca.c` `#include`s every `.c` file into **one compilation unit**. Consequences:

1. **Order matters.** A function must appear before it is first called, or be declared earlier. "implicit declaration of function X" means X is defined later in the include order, or not at all.
2. **All names share one namespace.** `fx.c` has `#define mix_l (mx[0].l)` and `mix_r`, `send_c`, `send_d`. A local variable with one of these names anywhere after `fx.c` breaks the build. Search for `#define <name>` before you introduce a new short name.
3. Everything is `static`. There is no linker to resolve names across files.

The host tests (`tests/*.c`) do the same thing: they `#include "../firmware/src/xxx.c"` directly.

## Engine numbers are stored: append, never reorder

Projects, user presets, favourites and the editor protocol store engine numbers. A new engine gets the next number (TOPO took 15) and keeps it forever. A number that is not built in a given configuration gets a silent placeholder named `-` that `eng_ok` refuses (DIGITAL's 1, ADPCM's 14 in Topo). Adding an engine touches every table listed above, plus the tests that spell out the engine list (`tests/ui_test.c`, `web/test_web.mjs`): update those on purpose, with a comment.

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

- **TOPO's own test** is `tests/topo_test.c` (also run under ASan/UBSan). TOPO has no golden hashes in `tests/golden.txt` on purpose: its float output is not guaranteed bit-identical between arm64 (a Mac) and x86 (CI). `regress` still runs its health checks on every TOPO preset, and every other engine's golden must stay unchanged.
- **CI** (`.github/workflows/topo-ci.yml`) has two jobs:
  - `host-check`: generates the headers and runs `tests/run_tests.sh`. A failing test prints `!! FAILED: <name>`, and the final line lists every failure. Search the log for `!! FAILED` and for the first `error:`.
  - `firmware`: downloads JieLi's toolchain and the AC79 SDK and builds the real FM-1 package. Download it from the run's **topo-firmware** artifact (`felucca.fwsc`).
- **Locally** (Mac, from the repo root), with `pip3 install Pillow fonttools`: run the same commands as the "Generate headers & run host tests" step in the workflow. The full suite takes about 10–15 minutes.
- Before every push: `git diff --stat` (no file unexpectedly shrunk), then the build, then the tests.

## Putting it on the FM-1

1. Back up your projects and presets first (the web installer or editor has a backup).
2. Get `felucca.fwsc` from the `topo-firmware` artifact of a green CI run (or build it locally with `./build.sh`, see BUILDING.md).
3. Install it over USB: `pip3 install mido python-rtmidi`, then `python3 tools/fm1_install.py felucca.fwsc`. The official firmware can be restored with the stock `FM-1.fwsc` from M-VAVE (see README.md).

## Known open risks (not yet verified on the device)

- **RAM:** ordinary RAM (`.data` + `.bss`) is only 72 KB on the FM-1 (`firmware/app.ld`), and `build.py` wants 4 KB of it spare. Large buffers go in the pool (`__attribute__((section(".pool")))`, 360 KB, 8 KB spare required). Never put a large `static` buffer in `.bss`. TOPO's state is in the engines' pool region, so it adds no RAM; do not turn the echo back on in the firmware (`TOPO_MAX_ECHO_SAMPLES` would put 2 × 96 KB in every part's region).
- **CPU:** TOPO renders in float (the pi32v2 has an FPU; Felucca's own engines use fixed point) once per block per TOPO part, up to 4 voices. Its cost on the FM-1 is not measured. `fx.c` `ENG_VCOST` has a guess (250) for the second core's split. After the first `firmware` CI build, add `topo_post` and `topo_dsp_process_block` to `tests/target_budget.txt` (`BUDGET_UPDATE=1`). If audio drops out on the device with TOPO playing, that's the first place to look.
- The drone's tempo is `song.g[G_BPM]` (SYNC ON; Felucca keeps the tempo there, and `midi_clock.c` sets it from an external clock; `song_t` has no `bpm` field).
- A Topo project with a TOPO track cannot be opened by stock Felucca (engine 15 is unknown there), and a project with engine 14 from an ADPCM build loads in Topo with that track silent.
