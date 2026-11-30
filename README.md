# Elexerum

[Русская версия](README.ru.md)

**Elexerum** is a standalone, native macOS VST3 wavetable synthesizer that imports **Serum 1 (`.fxp`)**, **Serum 2 (`.SerumPreset`)**, and native **Elexerum (`.elxp`)** presets — complete with a built-in **80-preset factory bank** (iconic world-hit synths + expressive acoustic & electric instruments), **30 multi-frame wavetables** (+ custom `.wav` wavetable loading), interactive 2D/3D wavetable morphing, live modulation rings with drag-and-drop assignment, **4-pole ZDF Ladder 24** & **Formant Vowel** filters with Serial (`1→2`) routing, drawable step-snap LFOs (1–8), a 12-module FX rack with **3-band OTT + live GR meters**, **RBJ Biquad EQ**, **4-channel Hadamard FDN Reverb**, and a switchable **Oscilloscope / FFT Spectrum Analyzer**.

Built as a Universal Binary (`arm64` Apple Silicon + `x86_64` Intel) for macOS 12 and later, with zero external runtime dependencies.

![Elexerum OSC View](assets/elexerum-ui.png)

## Interface Overview

| FX Rack (12 Modules + OTT GR + Biquad EQ) | Modulation Matrix (Live Telemetry & Menus) |
| :---: | :---: |
| ![FX Rack](assets/elexerum-fx.png) | ![Modulation Matrix](assets/elexerum-matrix.png) |

![Preset Browser](assets/elexerum-presets.png)

## Features

- **Serum 1, Serum 2 & Lossless `.elxp` v2 Preset Support**
  - Opens Serum 1 (`.fxp`) and Serum 2 (`.SerumPreset`) presets directly — wavetables, oscillators A–C, Sub, Noise/Sample, SFZ multisamples (including note names, `default_path`, velocity layers, and loop regions), granular oscillators, envelopes, dual filters, LFO curves, macros, modulation matrix, and FX chains.
  - **Built-in Factory Bank (80 Presets)** across **Bass, Lead, Pad, Pluck, Keys, Brass, Strings, and FX** — spanning iconic world-hit synth timbres (DX7 EP, TX81Z Lately Bass, M1 House Organ, Juno-106, OB-Xa Jump, CS-80 Blade Runner, D-50 Fantasia, Solina Strings, G-Funk Whistle, Deadmau5 Pluck, Acid 303, Hard Sync, 8-bit NES) and expressive instrument imitations (Grand Piano, Hammond B3, Wurlitzer, Clavinet, Accordion, Nylon & Funk Guitar, Slap & Upright Bass, Symphonic Strings, Solo Cello, Sax, Flute, Trumpet, French Horns, Sitar, Marimba, Steelpan) — with all 8 named macros wired on every preset, instant live search, and persistent **★ Favorites**.
  - **Lossless Native `.elxp` v2 Format** — embeds custom/imported wavetables (zlib-compressed), full 256-point LFO curves, sample/granular fields, and filter/FX routing so tweaking and saving any Serum or custom patch preserves its exact sound.
- **Flagship Multi-Tab Interface (`OSC` / `FX` / `MATRIX` / `PRESETS`)**
  - **Live Modulation Rings & Drag-and-Drop**: Modulated knobs display outer range arcs + live animated value indicators. Drag any `ENV 1–4`, `LFO 1–8`, or `Macro 1–8` pill onto a knob — or right-click any knob — to assign or clear modulations instantly.
  - **OSC**: 2D/3D wavetable displays (drag vertically to morph `WT POS`), **30 built-in multi-frame wavetables** (7 categories including Acoustic & Winds) + **Load Custom `.wav` Wavetable…**, per-oscillator unison (1–16), detune, `OCT`/`SEMI`/`FINE`, `RND` phase, stacking, **Dual Warp (`W1`/`W2`)** with FM/PD/AM/Ring source menus, routing (`F1` / `F2` / `D`), Sub & pitched Noise modules, **Dual Voice Filter (`1→2` Serial / `1‖2` Parallel)** with **Ladder 24**, **Formant Vowel**, **Comb**, and interactive X/Y response plot, 4 Envelopes with draggable curve tension, and **8 drawable LFOs** with step Grid Snap (`4`/`8`/`16`).
  - **FX**: Interactive 12-module Serum-style FX rack with power bypass, mod-safe `↑`/`↓` reordering, add/remove, **Distortion** (+ post-filter), **Hyper/Dimension (4-voice)**, **Chorus**, **Flanger**, **Phaser**, **3-Band OTT Multiband Compressor** (+ live L/M/H GR meters), **2-Band RBJ Biquad EQ** (Shelf/Cut/Peak + Q), **FX Filter**, **Musical BPM Stereo Delay** (+ tape damping), **4-Channel Hadamard FDN Reverb** (+ pre-delay & damping), **Stereo Width**, and **Freq Shift**.
  - **MATRIX**: Full categorized `NSMenu` pickers for all 38 sources, all 29 targets, and every active FX slot parameter, with live animated modulation activity bars.
  - **Workflow & Performance Dock**: **32-step Undo/Redo** (`Cmd+Z` / `Cmd+Shift+Z`), **A/B Compare**, switchable **Oscilloscope ↔ 32-band FFT Spectrum Analyzer**, stereo peak meter, 8 named automatable macros, Pitch/Mod wheels, and a 4-octave keyboard with **polyphonic QWERTY playing** (`A W S E D F…`, `Z`/`X` octave shift).
- **Real-Time Band-Limited DSP Engine**
  - 9-band FFT mipmapped wavetables (`Accelerate` / vDSP), click-free voice stealing crossfade, live non-disruptive editing, hardware FTZ/DAZ denormal protection, per-note VST3 tuning, 32-bit/64-bit audio processing, and full DAW state persistence (`ELXRVST2`).

## Installation

### Option 1: macOS Installer (`.pkg`)

1. Download or open [`dist/Elexerum-0.4.0-macOS.pkg`](dist/Elexerum-0.4.0-macOS.pkg).
2. Double-click the `.pkg` file (or right-click → **Open** if macOS Gatekeeper prompts for an unsigned installer).
3. Install `Elexerum.vst3` to `/Library/Audio/Plug-Ins/VST3/` (system-wide) or `~/Library/Audio/Plug-Ins/VST3/` (current user only).
4. In your DAW (Ableton Live, Reaper, Bitwig, Cubase, FL Studio, etc.), enable VST3 system folders and rescan plug-ins.

> **Note on ad-hoc signing:** Prebuilt binaries are ad-hoc signed rather than notarized with an Apple Developer ID. If macOS blocks loading after downloading from GitHub, run:
> ```bash
> xattr -dr com.apple.quarantine /Library/Audio/Plug-Ins/VST3/Elexerum.vst3
> ```

### Option 2: Build from Source

Requires macOS 12+ and Xcode Command Line Tools (`xcode-select --install`). All third-party dependencies (`pluginterfaces`, `zstd`, `dr_libs`) are vendored in `deps/`.

```bash
# Build Universal Binary (arm64 + x86_64) -> build/Elexerum.vst3
./build.sh

# Build Apple Silicon only
ELEXERUM_ARCHS=arm64 ./build.sh

# Build macOS installer -> dist/Elexerum-0.4.0-macOS.pkg
./scripts/build-pkg.sh
```

## Controls & Tips

- **Knobs**: Drag vertically · **Shift + Drag** for fine precision · **Scroll wheel** while hovering · **Double-click** to reset · **Right-click** to modulate, remove routes, or reset.
- **Drag-and-Drop Modulation**: Drag any `ENV 1–4`, `LFO 1–8`, or `Macro 1–8` pill onto any knob to create a modulation route immediately.
- **Interactive Graphs**: Drag vertically on the 2D/3D Wavetable to morph `WT POS`; drag X/Y on the Filter graph for Cutoff/Resonance; drag Attack/Decay/Release segments on the Envelope graph to bend curve tension; draw freehand or with `4S`/`8S`/`16S` Grid Snap on the LFO canvas.
- **Header Tools**: Click the Oscilloscope to toggle **FFT Spectrum Analyzer**; use `↩`/`↪` (`Cmd+Z`/`Cmd+Shift+Z`) for Undo/Redo and `A|B` to compare edits.
- **QWERTY Keyboard**: Play polyphonic chords directly with `A W S E D F T G Y H U J K`, and shift octaves with `Z`/`X`.
- **Drag & Drop Presets**: Drop any `.fxp`, `.SerumPreset`, or `.elxp` file anywhere on the window to import it immediately.

## Compatibility & Verification

- Elexerum uses its own DSP engine, so filter resonance, warp curves, granular synthesis, and effects can differ from Serum. Convolution reverb is approximated with 4-channel Hadamard FDN reverb, parallel FX buses are folded into the main chain, and spectral oscillators play their source sample directly. Any skipped routes or missing assets are shown in **Import log**.
- Verified on Apple Silicon: **80/80** factory presets (`.elxp` roundtrip, macro/FX audit + audio), **30/30** multi-frame wavetables, **6/6** DSP regression tests (custom wavetable roundtrip, polyphony voice release, ZDF Ladder/Formant/Biquad/FDN stability, bipolar LFO delay neutrality, 48kHz Downsample transparency), **66/66** Serum 1 & Serum 2 test presets, **47/47** Steinberg VST3 Validator tests, and headless host smoke tests (editor import, MIDI timing, bit-exact state roundtrip).

```bash
# Verify factory bank + DSP regression suite (optionally pass a folder of Serum / .elxp presets)
./verify.sh
./verify.sh /path/to/presets
```

## Project Structure

```text
├── src/
│   ├── Model.hpp / Model.cpp      # Preset model & 30 multi-frame 9-band FFT wavetables
│   ├── Presets.mm                 # Lossless .elxp v2 JSON serializer & custom wavetable codec
│   ├── FactoryPresets.cpp         # 80 built-in iconic & instrument factory presets (all macros wired)
│   ├── Import.cpp                 # Serum 1 (.fxp), Serum 2 (CBOR/Zstd), WAV/FLAC & SFZ importer
│   ├── Engine.hpp / Engine.cpp    # Polyphonic DSP, Ladder 24, Formant, Biquad EQ, OTT, FDN Reverb
│   ├── Plugin.hpp / Plugin.cpp    # Steinberg VST3 processor/controller, telemetry & ELXRVST2 state
│   ├── Editor.mm                  # Native multi-tab Cocoa VST3 UI (mod rings, menus, FFT, Undo/A-B)
│   ├── Metadata.mm                # Serum 2 JSON metadata reader
│   └── Flac.c                     # dr_flac compilation unit
├── tools/
│   ├── probe.cpp                  # Batch preset, factory bank & DSP regression verification CLI
│   └── host-smoke.mm              # Headless VST3 host round-trip & UI snapshot tool
├── scripts/
│   └── build-pkg.sh               # Non-relocatable macOS .pkg installer builder
├── deps/                          # Pinned dependencies (pluginterfaces, zstd, dr_libs)
├── assets/                        # UI screenshots (OSC, FX, Matrix, Presets)
├── dist/                          # Prebuilt macOS .pkg installer
├── build.sh                       # Universal macOS VST3 build script
├── verify.sh                      # Preset & DSP verification script
└── Info.plist                     # VST3 bundle metadata
```

## Disclaimer & Licenses

Elexerum is licensed under the [MIT License](LICENSE). See [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md) for vendored third-party licenses.

Elexerum is an independent, clean-room project and is not affiliated with or endorsed by Xfer Records. Commercial sound libraries and Serum installers are not included.
