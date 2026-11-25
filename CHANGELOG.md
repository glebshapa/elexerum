# Changelog

## 0.1.0 — 2026-11-25

### Added
- Standalone macOS VST3 wavetable synthesizer (`arm64` + `x86_64` Universal Binary, macOS 12+) importing Serum 1 (`.fxp`) and Serum 2 (`.SerumPreset`) presets.
- Band-limited 9-band FFT mipmapped wavetable oscillators (A, B, C), Sub oscillator, Noise/Sample oscillator, SFZ multisample engine (with note names, `default_path`, and SFZ loop opcodes), and granular engine.
- Modulation matrix, 4 envelopes, 10 LFOs, 8 macro controls, dual voice filters, and insert FX chain (distortion, delay, reverb, chorus, flanger, phaser, compressor, EQ, filter, width, frequency shift).
- Native Cocoa GUI with waveform displays, interactive preview keyboard, output meter, drag-and-drop import with visual drop highlight, Shift fine-drag, scroll-wheel control, sample library selector, and import report log.
- macOS `.pkg` installer (`dist/Elexerum-0.1.0-macOS.pkg`) and reproducible packaging script (`scripts/build-pkg.sh`).
- Verification suite: batch preset probe (`verify.sh`), VST3 host smoke test (`tools/host-smoke.mm`), and Steinberg VST3 Validator compliance (47/47 tests passed).

### Fixed & Improved (Code Review)
- Fixed reverb feedback tap gain summation (`> 1.0` at long decay) by normalizing alternating-sign taps, adding DC blocking, and soft-limiting feedback paths.
- Fixed `Warp::Lowpass` crosstalk across unison voices by giving each unison voice its own filter state.
- Fixed Serum 2 disabled oscillators referenced as FM/PD/AM/RM warp modulators so their wavetables still load and modulate carriers.
- Fixed instant-attack envelope modulation lag by stepping envelopes before control-rate voice modulation updates.
- Enlarged comb filter delay buffer to 2048 samples with fractional linear interpolation for smooth bass pitch tracking.
- Made compressor attack, reverb damping, downsample distortion, output gain smoothing, and meter decay sample-rate independent.
- Improved voice stealing priority and added polyphonic glide support.
- Added hardware FTZ/DAZ denormal protection during audio rendering (`x86_64` and `arm64`).
- Hardened VST3 patch lifecycle so retired presets are reclaimed outside the mutex on non-realtime threads.
- Fixed WAV `clm ` chunk parser to walk all RIFF chunks (supporting end-of-file chunks) and safely constructed `UTType` filters in `NSOpenPanel`.
- Eliminated unnecessary idle 24fps UI repaints when audio and parameters are static.
