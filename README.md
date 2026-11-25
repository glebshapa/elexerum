# Elexerum

[Русская версия](README.ru.md)

**Elexerum** is a standalone, native macOS VST3 wavetable synthesizer that imports **Serum 1 (`.fxp`)** and **Serum 2 (`.SerumPreset`)** presets directly — with zero external runtime dependencies.

Built as a Universal Binary (`arm64` Apple Silicon + `x86_64` Intel) for macOS 12 and later.

![Elexerum VST3 UI](assets/elexerum-ui.png)

## Features

- **Serum 1 & Serum 2 Preset Import**
  - Reads embedded and external wavetables, oscillators A–C, Sub, and Noise/Sample oscillators.
  - Supports WAV and FLAC samples, SFZ multisamples (including note names, `default_path`, velocity layers, and loop regions), and a built-in granular engine for Serum 2 granular oscillators.
  - Imports modulation routes, 4 envelopes, 10 LFOs with custom curves, 8 named macros, dual voice filters, and insert effects.
  - Automatically resolves external assets from standard Serum library directories or a custom **Sample library…** folder — no running Serum installation required.
- **Clean-Room Band-Limited DSP Engine**
  - 9-band FFT mipmapped wavetables (`Accelerate` / vDSP) with warp modes (Sync, Bend, PWM, Asym, Mirror, Quantize, FM, PD, AM, Ring, EvenOdd, Lowpass, Tube, Fold), including disabled FM/AM/RM/PD carrier modulators.
  - Up to 32 voices, unison detune/blend/stereo width/stacking, mono legato & polyphonic glide, zero-delay feedback SVF & interpolated comb filters, and 11 insert effects (Distortion, Delay, Reverb, Chorus, Flanger, Phaser, Compressor, EQ, Filter, Stereo Width, Frequency Shift).
  - Full 32-bit and 64-bit audio processing, sample-accurate MIDI & parameter automation, hardware denormal protection, and DAW project state serialization (including embedded original preset data and edits).
- **Native macOS Cocoa Interface**
  - Real-time wavetable/sample waveform displays, ADSR envelope curve, stereo output peak meter, and 4-octave interactive preview keyboard.
  - Drag-and-drop preset import, folder bank navigation (`‹` / `›`), **Shift**-drag fine control, scroll-wheel slider adjustment, double-click reset, and a detailed **Import log** showing missing assets or DSP approximations.

## Installation

### Option 1: macOS Installer (`.pkg`)

1. Download or locate [`dist/Elexerum-0.1.0-macOS.pkg`](dist/Elexerum-0.1.0-macOS.pkg).
2. Double-click the `.pkg` file (or right-click → **Open** if macOS Gatekeeper prompts for an unsigned installer).
3. Follow the installer to place `Elexerum.vst3` into `/Library/Audio/Plug-Ins/VST3/` (or `~/Library/Audio/Plug-Ins/VST3/` if installing for the current user only).
4. In your DAW (Ableton Live, Reaper, Bitwig, Cubase, FL Studio, etc.), enable VST3 system folders and rescan plug-ins.

> **Note on ad-hoc signing:** Prebuilt binaries are ad-hoc signed rather than notarized with an Apple Developer ID. If macOS blocks loading the plug-in after download, run:
> ```bash
> xattr -dr com.apple.quarantine /Library/Audio/Plug-Ins/VST3/Elexerum.vst3
> ```

### Option 2: Build from Source

Requires macOS 12+ and Xcode Command Line Tools (`xcode-select --install`). All third-party headers/sources (`pluginterfaces`, `zstd`, `dr_flac`) are vendored in `deps/`.

```bash
# Build Universal Binary (arm64 + x86_64) -> build/Elexerum.vst3
./build.sh

# Build Apple Silicon only
ELEXERUM_ARCHS=arm64 ./build.sh

# Build macOS installer -> dist/Elexerum-0.1.0-macOS.pkg
./scripts/build-pkg.sh
```

To install manually after building:

```bash
mkdir -p ~/Library/Audio/Plug-Ins/VST3
cp -R build/Elexerum.vst3 ~/Library/Audio/Plug-Ins/VST3/
```

## Usage

1. Add **Elexerum** to a MIDI track in your DAW.
2. Click **Open preset…** or drag and drop a `.fxp` or `.SerumPreset` file directly onto the window.
3. Use `‹` and `›` to step through neighboring presets in the same folder.
4. If **Import log** reports missing external wavetables, samples, or SFZ files, click **Sample library…** and point Elexerum to your Serum Presets / Tables / Samples / Multisamples directory.
5. Horizontal sliders adjust oscillator levels, wavetable positions, amplitude ADSR, filter cutoff/resonance, output gain, and all 8 macros:
   - **Drag** to adjust
   - **Shift + Drag** for 4× fine precision
   - **Scroll wheel** while hovering a slider
   - **Double-click** to reset to the preset's initial value

## Compatibility & Limitations

- Elexerum uses its own DSP engine, so filter resonance, warp curves, granular synthesis, and effects can sound different from Serum.
- Convolution reverb is approximated with an algorithmic stereo reverb; parallel Serum 2 FX buses and crossover splits are folded into the main insert chain; spectral oscillators play their source sample without spectral resynthesis.
- Arpeggiator, clips, MPE, and some specialized filter modes or modulation destinations are not mapped (any skipped items are listed in **Import log**).
- Verified on Apple Silicon: **66/66** Serum 1 & Serum 2 test presets imported and rendered cleanly, **47/47** Steinberg VST3 Validator tests passed, and host smoke tests confirmed UI import, sample-accurate MIDI rendering, and bit-exact state round-trips.

## Testing & Verification

```bash
# Batch-import and render a folder of .fxp / .SerumPreset files
./verify.sh /path/to/presets

# Compile and run the VST3 host smoke test (also captures a UI screenshot)
xcrun clang++ -std=c++20 -O2 -fobjc-arc -I src -I deps tools/host-smoke.mm \
    -framework Cocoa -o build/host-smoke
./build/host-smoke build/Elexerum.vst3 /path/to/preset.SerumPreset build/preview.png
```

## Project Structure

```text
├── src/
│   ├── Model.hpp / Model.cpp    # Preset model & 9-band vDSP FFT wavetables
│   ├── Import.cpp               # Serum 1 (.fxp), Serum 2 (CBOR/Zstd), WAV/FLAC & SFZ importer
│   ├── Engine.hpp / Engine.cpp  # Polyphonic wavetable/sample/granular DSP & FX engine
│   ├── Plugin.hpp / Plugin.cpp  # Steinberg VST3 IComponent / IAudioProcessor / IEditController
│   ├── Editor.mm                # Native macOS Cocoa VST3 UI
│   ├── Metadata.mm              # Serum 2 JSON metadata reader
│   └── Flac.c                   # dr_flac compilation unit
├── tools/
│   ├── probe.cpp                # Batch preset verification CLI
│   └── host-smoke.mm            # Headless VST3 host round-trip & UI snapshot test
├── scripts/
│   └── build-pkg.sh             # macOS .pkg installer builder
├── deps/                        # Pinned third-party dependencies (pluginterfaces, zstd, dr_libs)
├── assets/                      # UI screenshots
├── dist/                        # Prebuilt macOS .pkg installer
├── build.sh                     # Universal macOS VST3 build script
├── verify.sh                    # Preset collection verification script
└── Info.plist                   # VST3 bundle metadata
```

## Disclaimer & Licenses

Elexerum is licensed under the [MIT License](LICENSE). See [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md) for third-party licenses (`vst3_pluginterfaces`, `zstd`, `dr_libs`).

Elexerum is an independent, clean-room project and is not affiliated with or endorsed by Xfer Records. Commercial sound libraries and Serum installers are not included.
