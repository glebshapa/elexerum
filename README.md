# Elexerum

[Русская версия](README.ru.md)

**Elexerum** is a standalone, native macOS VST3 wavetable synthesizer that imports **Serum 1 (`.fxp`)**, **Serum 2 (`.SerumPreset`)**, and native **Elexerum (`.elxp`)** presets — complete with a built-in 27-preset factory bank, 12 multi-frame wavetables, interactive 3D wavetable morphing, drawable LFOs, full FX rack with 3-band OTT multiband compression, and a live modulation matrix.

Built as a Universal Binary (`arm64` Apple Silicon + `x86_64` Intel) for macOS 12 and later, with zero external runtime dependencies.

![Elexerum OSC View](assets/elexerum-ui.png)

## Interface Overview

| FX Rack (10 Modules + Reorder + OTT) | Modulation Matrix |
| :---: | :---: |
| ![FX Rack](assets/elexerum-fx.png) | ![Modulation Matrix](assets/elexerum-matrix.png) |

![Preset Browser](assets/elexerum-presets.png)

## Features

- **Serum 1, Serum 2 & Native `.elxp` Preset Support**
  - Opens Serum 1 (`.fxp`) and Serum 2 (`.SerumPreset`) presets directly — wavetables, oscillators A–C, Sub, Noise/Sample, SFZ multisamples (including note names, `default_path`, velocity layers, and loop regions), granular oscillators, envelopes, dual filters, LFO curves, macros, modulation matrix, and FX chains.
  - **Built-in Factory Bank (27 Presets)** across Bass, Lead, Pad, Pluck, Keys, and FX — audition and switch instantly inside the **PRESETS** tab without needing any external files.
  - **Native `.elxp` JSON Preset Format** — tweak any Serum, Factory, or Init patch and click **Save** to export reusable `.elxp` presets, or scan entire folders of `.fxp`, `.SerumPreset`, and `.elxp` files directly in the browser.
- **Full Flagship Multi-Tab Interface (`OSC` / `FX` / `MATRIX` / `PRESETS`)**
  - **OSC**: 3D stacked wavetable displays (drag directly on the waveform to morph `WT POS`), 12 built-in multi-frame wavetables (*Basic Shapes, Analog Saw, PWM Pulse, FM Bell, Neuro Growl, Formant Choir, Acid 303, Metallic Ring, Organ Drawbars, Reese Stack, Glass Harmonics, Digital Grit*), per-oscillator unison (1–16), detune, octave/semitone, stacking, warp modes, routing (`F1` / `F2` / `Direct`), Sub & Noise modules, Dual Voice Filter with live frequency-response curve, 4 Envelopes, and 4 interactive **drawable LFOs**.
  - **FX**: Interactive 10-slot Serum-style effects rack with power bypass, `↑`/`↓` reordering, add/remove effects, and tailored rotary knobs for Distortion, Hyper/Dimension (4-voice), Chorus, Flanger, Phaser, **3-Band OTT Multiband Compressor**, EQ, FX Filter, Stereo Delay, and Diffused Stereo Reverb.
  - **MATRIX**: Full interactive modulation matrix with live bipolar amount bars, source/destination/aux selectors, and `+ Add Route`.
  - **Performance Dock**: Live header oscilloscope + stereo peak meter, 8 named automatable macros, Pitch/Mod wheels, and a 4-octave playable keyboard.
- **Real-Time Band-Limited DSP Engine**
  - 9-band FFT mipmapped wavetables (`Accelerate` / vDSP), live non-disruptive editing (tweaking knobs, LFOs, FX, or matrix never cuts off playing notes or delay/reverb tails), hardware FTZ/DAZ denormal protection, 32-bit/64-bit audio processing, and full DAW state persistence (including edits made on top of imported Serum presets).

## Installation

### Option 1: macOS Installer (`.pkg`)

1. Download or open [`dist/Elexerum-0.2.0-macOS.pkg`](dist/Elexerum-0.2.0-macOS.pkg).
2. Double-click the `.pkg` file (or right-click → **Open** if macOS Gatekeeper prompts for an unsigned installer).
3. Install `Elexerum.vst3` to `/Library/Audio/Plug-Ins/VST3/` (system-wide) or `~/Library/Audio/Plug-Ins/VST3/` (current user only).
4. In your DAW (Ableton Live, Reaper, Bitwig, Cubase, FL Studio, etc.), enable VST3 system folders and rescan plug-ins.

> **Note on ad-hoc signing:** Prebuilt binaries are ad-hoc signed rather than notarized with an Apple Developer ID. If macOS blocks loading after downloading from GitHub, run:
> ```bash
> xattr -dr com.apple.quarantine /Library/Audio/Plug-Ins/VST3/Elexerum.vst3
> ```

### Option 2: Build from Source

Requires macOS 12+ and Xcode Command Line Tools (`xcode-select --install`). All third-party dependencies (`pluginterfaces`, `zstd`, `dr_flac`) are vendored in `deps/`.

```bash
# Build Universal Binary (arm64 + x86_64) -> build/Elexerum.vst3
./build.sh

# Build Apple Silicon only
ELEXERUM_ARCHS=arm64 ./build.sh

# Build macOS installer -> dist/Elexerum-0.2.0-macOS.pkg
./scripts/build-pkg.sh
```

## Controls & Tips

- **Knobs**: Drag vertically to adjust · **Shift + Drag** for fine precision · **Scroll wheel** while hovering · **Double-click** to reset.
- **3D Wavetable Display**: Drag vertically directly on the wavetable canvas to morph `WT POS`.
- **LFO Canvas**: Click preset shape buttons (`△`, `∿`, `◺`, `◿`, `⊓`, `▥`) or click and drag directly across the graph to freehand-sculpt custom LFO shapes.
- **Preset Browser**: Click the preset name in the top bar (or the **PRESETS** tab) to browse the 27 factory presets by category, or click **Scan Folder…** to index any folder of Serum / `.elxp` presets.
- **Drag & Drop**: Drop any `.fxp`, `.SerumPreset`, or `.elxp` file anywhere on the window to import it immediately.

## Compatibility & Verification

- Elexerum uses its own DSP engine, so filter resonance, warp curves, granular synthesis, and effects can differ from Serum. Convolution reverb is approximated with diffused algorithmic reverb, parallel FX buses are folded into the main chain, and spectral oscillators play their source sample directly. Any skipped routes or missing assets are shown in **Import log**.
- Verified on Apple Silicon: **27/27** factory presets (`.elxp` roundtrip + audio), **66/66** Serum 1 & Serum 2 test presets, **47/47** Steinberg VST3 Validator tests, and headless host smoke tests (editor import, MIDI timing, bit-exact state roundtrip).

```bash
# Verify factory bank + any folder of Serum / .elxp presets
./verify.sh /path/to/presets
```

## Project Structure

```text
├── src/
│   ├── Model.hpp / Model.cpp      # Preset model & 12 multi-frame 9-band FFT wavetables
│   ├── Presets.mm                 # Native .elxp JSON preset serializer & parser
│   ├── FactoryPresets.cpp         # 27 built-in studio factory presets
│   ├── Import.cpp                 # Serum 1 (.fxp), Serum 2 (CBOR/Zstd), WAV/FLAC & SFZ importer
│   ├── Engine.hpp / Engine.cpp    # Polyphonic DSP engine, 3-band OTT, Hyper, Reverb & telemetry
│   ├── Plugin.hpp / Plugin.cpp    # Steinberg VST3 processor/controller & ELXRVST2 state
│   ├── Editor.mm                  # Native multi-tab Cocoa VST3 UI
│   ├── Metadata.mm                # Serum 2 JSON metadata reader
│   └── Flac.c                     # dr_flac compilation unit
├── tools/
│   ├── probe.cpp                  # Batch preset & factory bank verification CLI
│   └── host-smoke.mm              # Headless VST3 host round-trip & UI snapshot tool
├── scripts/
│   └── build-pkg.sh               # Non-relocatable macOS .pkg installer builder
├── deps/                          # Pinned dependencies (pluginterfaces, zstd, dr_libs)
├── assets/                        # UI screenshots (OSC, FX, Matrix, Presets)
├── dist/                          # Prebuilt macOS .pkg installer
├── build.sh                       # Universal macOS VST3 build script
├── verify.sh                      # Preset verification script
└── Info.plist                     # VST3 bundle metadata
```

## Disclaimer & Licenses

Elexerum is licensed under the [MIT License](LICENSE). See [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md) for vendored third-party licenses.

Elexerum is an independent, clean-room project and is not affiliated with or endorsed by Xfer Records. Commercial sound libraries and Serum installers are not included.
