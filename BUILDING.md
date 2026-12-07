# Building Felucca for the M-VAVE FM-1

This repository builds firmware for the FM-1 only. Host-side tests are development tools, not supported application platforms.

The build makes three files in `build/`:

| File | What |
| --- | --- |
| `felucca.bin` | the firmware app |
| `loader/ota.bin` | the update loader |
| `felucca.fwsc` | the installable package (app + loader) |

## Get the source

Two parts are git submodules: six engines (`firmware/engines/`, [Felucca-Engines](https://github.com/hugelton/Felucca-Engines),
MIT) and the hardware layer (`firmware/bsp/`, [felucca-bsp](https://github.com/hugelton/felucca-bsp), MPL-2.0), so clone
with `--recurse-submodules`:

```
git clone --recurse-submodules https://github.com/hugelton/Felucca.git
```

In a clone made without it, run `git submodule update --init` once. GitHub's "Download ZIP" and the source archives
it adds to a release leave `firmware/engines/` and `firmware/bsp/` empty; each release also has
`felucca-X.Y.Z-source.tar.gz`, the whole source with the submodules' files in it. The build stops with
"firmware/engines is empty" or "firmware/bsp is empty" when they are missing.

## Prerequisites (macOS)

- Python 3 with Pillow and fontTools: `pip3 install Pillow fonttools` (the UI font and icons are
  rasterised at build time)
- Docker Desktop. The JieLi toolchain is Linux x86-64 only; the build runs each tool in a
  `linux/amd64` `debian:bookworm-slim` container (Rosetta on Apple silicon). Keep the source
  tree in a folder Docker can share, e.g. under `/Users`.
- The JieLi Linux toolchain (clang 4.0.1 for pi32v2, from JieLi's package server):

  ```
  tools/get_toolchain.sh            # installs to ~/.jieli/toolchain
  ```

- The JieLi AC79 SDK (Apache-2.0). The package uses three of its files
  (`cpu/wl82/tools/uboot.boot`, `cfg_tool.bin`, `cfg/eq_cfg_hw.bin`); they are not part of this tree.

  ```
  git clone --depth 1 --branch AC79NN_SDK_V1.2.1_2023-12-13 \
      https://gitee.com/Jieli-Tech/fw-AC79_AIoT_SDK.git ~/fw-AC79_AIoT_SDK
  ```

- Node.js (optional, for the web tests).
- Emscripten (optional, `emcc`: the browser demo, `web/emu/`).

On Linux x86-64 the toolchain runs natively and Docker is not needed.

## Experimental P5-style build

This optional build adds a basic five-voice subtractive engine inspired by the Prophet-5; it is not a
circuit-accurate emulation. Its oscillators have independent saw, square and triangle waves, detune,
mix and pulse width, with a resonant low-pass filter and key tracking. The existing ENV controls the
amplitude and can also modulate the filter; there is no separate filter envelope.

Its presets include P5 INIT, MODEL D BS, MICRO LEAD, MINI PAD, FREAK PLK, M1 KEYS
P08 BRASS, VCS SPACE, SH101 BASS, OB TWO PAD and MONOP LEAD. These are original patches
inspired by those instrument families, not replicas:
in particular, M1 KEYS uses subtractive oscillators rather than M1 samples, and FREAK PLK
does not reproduce the MicroFreak's digital oscillators.

WOBBLE BS, REESE BASS and DUB GROWL are subtractive dubstep-oriented sounds, not Serum
emulations: there is no wavetable oscillator. WOBBLE BS uses a tempo-synced LFO on the
filter; change LFO 2 > SYNC and LFO DEST > FLT to adjust its movement. DUSTY PAD,
DARK KEYS and TRIP PLUCK are darker patches for trip hop.

The engine browser offers P5 STYLE, WAVETABL, DRUM and SLICE. WAVETABL is an experimental
two-oscillator wavetable synth with four original interpolated single-cycle frames, not a Serum clone.
EDIT > WAVES sets each oscillator's position, detune and mix; EDIT > FILTER sets cutoff, resonance,
key tracking and modulation depth. LFO DEST > SHP modulates both positions, while LFO DEST > FLT
modulates the filter; LFO 2 > SYNC controls the wobble rate. The tables are not band-limited and may
alias at high notes. Actual processor cost on the FM-1 has not been measured.

For P5 STYLE and WAVETABL, ENV > FLT ENV provides an independent filter ADSR. ATK `LINK` keeps
the original amplitude-envelope modulation; move ATK to a time value to enable the independent
envelope. Set ENV DEST > FLT to a nonzero amount to hear it. The filter envelope times are in
milliseconds even when amplitude ENV SYNC is enabled. Its release cannot outlast a silent amplitude
envelope.

Experimental projects save the new parameters in an extended layout. Older projects load with the
filter envelope linked; older firmware cannot read newly saved extended projects. Back up projects
before upgrading or saving. User presets retain the same backward-loading behavior.

The old engines remain in the firmware to load
existing projects and user presets. DRUM adds the original synthesized 80 PUNCH, 10 SNAP, JUNGLE KIT,
DUST KIT, LOFI BREAK, DUB HEAVY and TR8S STYLE presets. These are synthesized kits, not sampled breaks
or Roland TR-8S emulation. Local preset browsing shows DRUM KIT, JUNGLE KIT, DUST KIT, DUB HEAVY and
TR8S STYLE; the other factory presets retain their indices and remain available to old projects and
user presets. The eight-voice budget is still shared across all parts.

The per-track FX > INSERT page also offers PREAMP (DRIVE, TONE, LEVEL) and TAPE (TIME, FDBK, WOW).
PREAMP is an asymmetric saturation, not a model of a specific preamp. TAPE is a lo-fi mono echo with
filtered, saturated feedback and slow modulation, inspired by tape delays rather than a model of the
Echoplex EP-4. TIME spans approximately 30-341 ms; INSERT 2 sets dry/wet MIX. Its tail runs for up to
three seconds after the last voice. The delay uses a reduced sample rate and reserves 30 KiB of pool RAM;
its performance with several tracks has not been validated on the FM-1.

```
FELUCCA_P5=1 FELUCCA_ADPCM=1 ./build.sh
```

ADPCM and SLICE must be enabled in this build to keep the existing engine numbers unchanged. Builds
without `FELUCCA_P5=1` retain the original engine selection and defaults. Projects and presets using the
new engine cannot be expected to load in older firmware. Back up your data and test on the browser
before considering a device install; this experimental build has not been validated on an FM-1.

To build the matching browser simulator after the firmware build, activate Emscripten and run:

```
EMU_CFLAGS="-DFELUCCA_P5=1 -DFELUCCA_ADPCM=1" sh web/emu/build.sh
python3 -m http.server -d build/emu 8790
```

## Build

```
./build.sh
```

`JIELI_TOOLCHAIN` and `AC79_SDK` override the default locations
(`~/.jieli/toolchain`, `~/fw-AC79_AIoT_SDK`).

`./build.sh --release 1.8.1` makes a release build: the package identity becomes `FM-1_918`
and the version string `v1.8.1`; the package is `build/felucca-1.8.1.fwsc`, and
`build/release-1.8.1/` holds what a release ships: the package, the app
(`felucca-1.8.1-app.bin`), `SHA256SUMS`, the sample attribution, `LICENSE`, `LICENSING.md` and
`LICENSES/` (the package contains Apache-2.0 SDK files, so the licence texts travel with it).

Build options (environment, `0` or `1`; defaults in `firmware/src/felucca.c`, `core.h` and `icons.c`):

| Flag | Default | |
| --- | --- | --- |
| `FELUCCA_FLASH` | 1 | settings, presets and projects in flash |
| `FELUCCA_OTA` | 1 | update entry (needs `FELUCCA_FLASH`) |
| `FELUCCA_CDC` | 1 | USB serial console |
| `FELUCCA_CDC_DEFAULT` | 1 | `0`: the console is built in but left out of USB from boot (as MENU > USB SERIAL OFF) |
| `FELUCCA_UAC` | 1 | USB audio input (the master output, stereo, 44.1 or 48 kHz) |
| `FELUCCA_UAC_48K` | 1 | `0`: the USB audio input at 44.1 kHz only, as up to 1.0.5.2 (`firmware/bsp/chip/usb.c`) |
| `FELUCCA_UAC_AS_FIRST` | 1 | the audio control header lists the audio streaming interface before the MIDI one, so the USB audio driver of older macOS (up to 15) finds it; `0`: 1.0 to 1.5's order, byte for byte (`firmware/bsp/chip/usb.c`) |
| `FELUCCA_UAC_MIDI_LAST` | 1 | the audio streaming interface right after audio control, MIDI last (#67: macOS 13 to 15 show no audio device while MIDI is interface 1). It replaces `FELUCCA_UAC_AS_FIRST`; `0`: 1.5.1 to 1.8's layout (`firmware/bsp/chip/usb.c`) |
| `FELUCCA_CPU2` | 1 | the second core is built in (MENU > SYSTEM > 2ND CORE, OFF by default); `0`: none of it, 1.6's one-core code and RAM (`firmware/bsp/chip/fm1_cpu1.h`, `firmware/src/fx.c`) |
| `FELUCCA_UART` | 1 | TRS MIDI IN |
| `FELUCCA_SLICE` | 1 | the SLICE engine |
| `FELUCCA_ICONS` | 1 | parameter icons on the knob cards |
| `FELUCCA_FM4` | 0 | the retired DIGITAL engine (4-operator FM) instead of its FM6 conversion |
| `FELUCCA_ADPCM` | 0 | the ADPCM engine (engine 14, `firmware/src/eng_adpcm.c`): kept in the tree, not built by default. On the FM-1 one of its voices costs about three ANALOG voices (8 voices on one part: 54 % CPU, against 17 % for ANALOG; on all four parts the audio drops out); the figures are in `eng_adpcm.c` |

`FELUCCA_USB_LAYOUT` (`0` to `3`, default `0`) picks other USB descriptor layouts for testing; see
`firmware/bsp/chip/usb.c`.

## Samples

The CC0 instrument samples that the SAMPLE engine uses are in `assets/samples-cc0/`
(Versilian Studios, see `ATTRIBUTION.txt` there). `tools/fetch_cc0.py` downloads them
again from the source repositories. Without that folder the build still works, with no
instrument sets in the SAMPLE engine and no PIANO in SLICE (the PIANO set's middle C): they play a plain sine
at the note's pitch instead, and the screen says NO SAMPLE.

## Browser demo

```
./build.sh
web/emu/build.sh
python3 -m http.server -d build/emu 8790     # open http://localhost:8790/
```

`web/emu/felucca_web.c` builds the firmware's sources as the host tests do, against a simulated FM-1, and
Emscripten compiles it to WebAssembly (`build/emu/felucca.wasm`, with `index.html`, `worklet.js` and the font in `fonts/`).
It is a demo: the page keeps the flash's storage sectors (projects, user presets, settings) in the browser; USB (audio,
MIDI out, the editor, updates), TRS MIDI and the user sample slots are not emulated. A build of it is on the site:
<https://hugelton.github.io/Felucca/webapp/try/>.

## Tests

```
tests/run_tests.sh
```

Runs the firmware's host-side unit and regression tests and, with Node.js, the installer/editor tests (and, with Emscripten too, the browser demo's). Run it after `./build.sh`
(it uses `build/` and needs `AC79_SDK` set as for the build). The suites cover flash storage,
user presets, projects of every format, backup, the keys and knobs, MIDI (USB, TRS, clock,
control), USB audio, the update entry and loader, the command-line installer, the UI (the real
drawing code against stubs: every screen in every palette is rendered and checked for clipped or
overlapping text; PNGs land in `build/ui_new/`), every engine (DRUM, NOISE, PHYS, FM6, SLICE, the
DIGITAL conversion), the chord keys, the modulation matrix, the FX layer, the reverbs, the SLICER
and swing. With `DAISYSP` pointing at a DaisySP checkout, the PHYS models are also compared with
their floating-point originals; without it that test is skipped. Likewise with `SNES_SPC` pointing at a
snes_spc 0.9.0 checkout, the ADPCM engine's voice is compared sample for sample with its `SPC_DSP.cpp`
(`tests/adpcm_ref.cpp`, needs `c++`); without it the rest of the ADPCM test runs. Felucca-Engines' own test
(`firmware/engines/tests/run.sh`) runs too, and its standalone host is built once more with Felucca's tables
against the same golden renders.

The regression suite (`tests/regress.c`) renders every engine and preset and compares a
hash of each render with `tests/golden.txt`; it also checks levels, voices and the CPU
cost (`tests/cpu_baseline.txt`, `tests/target_budget.txt`). After an intended change of
the sound, `GOLDEN_UPDATE=1 sh tests/run_tests.sh` rewrites the hashes; `BUDGET_UPDATE=1`
does the same for the cost files.

## Install

Use the web installer in Chrome or Edge:
<https://hugelton.github.io/Felucca/webapp/installer/>. It installs the released package.

From the command line (needs `pip3 install mido python-rtmidi`):

```
python3 tools/fm1_install.py build/felucca.fwsc
python3 tools/fm1_install.py --info          # identity of the connected FM-1
```

Or, to install your own build from the web installer, make a local copy of the site and open it from `localhost`
(Web MIDI needs a secure context):

```
python3 web/make_site.py build/felucca.fwsc dev /tmp/felucca-site
cd /tmp/felucca-site && python3 -m http.server 8000
# open http://localhost:8000/webapp/installer/
```

Installing firmware is at your own risk. If an install fails and the FM-1 no longer
starts, recovery needs [FM-1-transporter](https://github.com/kurogedelic/FM-1-transporter).
