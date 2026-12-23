# AGENTS.md: working on Topo (a fork of Felucca for the M-VAVE FM-1)

Read this before you change anything. These are the rules that broke the build on 2026-12-18, and how this repo fits together.

## What this repo is

- **Felucca** (upstream: github.com/hugelton/Felucca, 1.8.5, commit `f5b8b5d`) is replacement firmware for the M-VAVE FM-1 synth.
- **Topo** adds a drone engine on top, **TOPO** (`firmware/src/eng_topo.c`): a normal Felucca engine (engine 15, `ENGI_TOPO`; 14 in a build without ADPCM). Each note is a voice, so a held chord is the drone. EDIT 1: MODE (11 oscillator modes) DTN WARB CUT, which are also KNOB 1..4; EDIT 2: DRFT TONE SUB HISS. Each MODE has its own voice and TONE is that mode's character knob (ORGAN drawbars + key click, unfiltered and steady; GLASS FM ratio; SAWS twin detune; STRNG ensemble spread; CHOIR vowel OO-OH-AH-EH through three formant band-passes; BRASS how far the filter follows the envelope; NOISE band-pass resonance; OBPAD saw-tri; SUB sine-square; TRI octave; PD brightness). ORGAN, CHOIR and NOISE skip the 4-pole low-pass. The tape wow and flutter follow the song tempo (`song.g[G_BPM]`) every block. The echo is Felucca's DELAY and REVERB sends, not its own buffer. It is fixed-point like the other engines.
- **Topo's other changes**: the splash and version say Topo (`FELUCCA_VERSION` "v1.8.5-topo1" in `firmware/src/felucca.c`, `SPLASH_LINES` in `ui_draw.c`, checked by `tests/ui_render.c`; `PRODUCT` in `tools/build.py` stays "FM-1_900", the installers' identity). **MENU > AUDIO > KEY HOLD** (`seq.c` `kb_hold_*`, run in the audio ISR): the FM-1's keys keep their notes when let go; a key with none down starts a new chord, OCT- alone ends the held notes; OFF, REC on the selected track and the DRUM grid act as before. Its setting is bit 0 of `topo_prefs` (`ui.c`: `favorites.factory[11][29]`, a spare byte, saved with the settings), editor id 33. The CONTROL tab is full (8 rows, `MTAB_ROWS`), so new menu rows go to AUDIO (7 rows) or need a tab redesign. Tests: `test_key_hold` in `tests/ui_test.c`.
- **Topo's ambient layer** (ideas after AMB-1, `CREDITS.md`; Topo's own code):
  - **Engine order** (`engines.c` `ENGINE_ORDER`): TOPO GRAIN PHYS ANALOG FM6 PHASE VOICE TRIO WHEEL NOISE LOFI SLICE DRUM (the EDIT layer's last key), then ADPCM and SAMPLE (PRESETS' ENG knob only). The web editor's `ENGINE_ORDER` (`web/editor.html`) must match; `tests/ui_test.c` and `web/test_web.mjs` check it.
  - **The garden** (`firmware/src/topo_garden.c`, called at the end of `main.c` `felucca_init`): TOPO TAPE PD in C major (you play it), GRAIN SHIMMER on 13 quarter notes, TOPO LOW ANCHOR on 23, PHYS KALIMBA on 17 eighth notes, with per-step PROB; 72 BPM. RESTORE LAST's autosave replaces it as before. The host tests keep Felucca's power-on (their own copy, `ui_power_on`); `test_garden` calls `topo_garden()`. It is also included by `web/emu/felucca_web.c`.
  - **Breathing** (`eng_topo.c`): each voice's level follows its drift LFO a quarter turn on; DRFT above 32 sets the depth (to -95 %). The drift LFO's block step is BPM x 12985 (was 1000x too slow before Topo 1: the drift barely moved on the device).
  - **CHORD DRIFT** (MENU > AUDIO, bits 1..3 of `topo_prefs`, editor id 34; `seq.c` `chord_lead`, `kb_chord_drift`, in the audio ISR): with KEY HOLD and no key down, every 30 s .. 5 min the held chord moves to another chord of the track's scale (CHR: major), the bass to the new root, the others to the nearest tones. AUDIO now has 8 rows: the menu has no room left without a tab redesign.
  - **REV FREEZE** (FX layer, F5 by default; `perform.c` `PF_RFRZ`, appended before `PF_M1`; `pf.rf`): the reverb takes no input and its feedback goes towards 0.998, undamped (`fx.c` `rev_room` / `rev_spring` / `rev_hall`, `HL_GFRZ`). HALL and ROOM ring on for a minute or so; SPRING only doubles its tail (its loop's low cut drains it).
  - `firmware/src/drone_dsp.c` / `drone_dsp.h` are the original float prototype, kept as a reference only: nothing compiles them.
  - TOPO has SAMPLE's white key on the EDIT layer (`engines.c` ENGINE_ORDER); SAMPLE moved to the end, reachable with PRESETS' ENG knob. Its preset categories are in `category.c`, its favourites in `favorites.factory[11][30..31]` (`favorites.c`).
  - The browser page "Topo drone" (a claude.ai artifact) plays the same sound for trying out settings; "Copy code" there gives values to turn into TOPO presets.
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

- **CPU:** TOPO costs about what ANALOG costs on the host build. Its per-sample cost on the FM-1 itself is not measured yet; if audio drops out with many TOPO voices, look at `topo_render` first.
- Felucca keeps the tempo in `song.g[G_BPM]` (`song_t` has no `bpm` field).
