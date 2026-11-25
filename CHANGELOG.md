# Changelog

## 0.2.0 — 2026-11-25

### Added — Flagship Synthesizer Upgrade
- **Multi-Tab Serum-Style UI (`1060 × 704`)**: Complete redesign with `OSC`, `FX`, `MATRIX`, and `PRESETS` tabs, precision rotary knobs with glowing value arcs, live header stereo oscilloscope, vertical LED peak meter, Pitch/Mod wheels, and 8 named macro bars.
- **3D Stacked Wavetable Displays & 12 Built-In Multi-Frame Wavetables**: Interactive 3D perspective slices with live warp preview and direct vertical drag morphing (`Basic Shapes`, `Analog Saw`, `PWM Pulse`, `FM Bell`, `Neuro Growl`, `Formant Choir`, `Acid 303`, `Metallic Ring`, `Organ Drawbars`, `Reese Stack`, `Glass Harmonics`, `Digital Grit`).
- **Native `.elxp` Preset Format & Built-In Factory Bank (27 Presets)**: Human-readable JSON preset format with Save/Load support plus 27 studio-crafted built-in presets across Bass, Lead, Pad, Pluck, Keys, and FX categories, browsable directly in the new **PRESETS** tab alongside scanned folders of `.fxp`, `.SerumPreset`, and `.elxp` files.
- **Interactive Drawable LFOs & Dual Filter Frequency-Response Curve**: Freehand-sculptable LFO canvas with quick shape presets, BPM sync, and live animated playhead; dual voice filter (`F1` / `F2`) with real-time magnitude curve plotting.
- **Interactive 10-Module FX Rack & Upgraded DSP**: Add, remove, bypass, reorder (`↑`/`↓`), and tweak effects live; added true **3-band OTT multiband upward/downward compressor**, **4-voice Hyper/Dimension expander**, and **2-stage diffused stereo reverb**.
- **Interactive Modulation Matrix**: View, edit depth, flip unipolar/bipolar, change sources/destinations/aux, and add/delete modulation routes live.
- **Seamless Live Patch Editing & `ELXRVST2` State**: Editing any knob, wavetable, filter, LFO, FX, or modulation route updates the audio engine live without cutting off playing voices or effect tails, and saves edits cleanly inside DAW projects (even on top of imported Serum presets).
- Updated macOS installer to `dist/Elexerum-0.2.0-macOS.pkg`.

## 0.1.0 — 2026-11-25

- Initial standalone macOS Universal VST3 release renamed from Contour to Elexerum.
- Full code review and DSP/VST3/Importer hardening (reverb stability, unison warp lowpass isolation, Serum 2 disabled FM modulator loading, 9-band FFT tables, 2048-sample interpolated comb filter, FTZ/DAZ denormal guard, SFZ extensions, WAV `clm ` chunk walker).
