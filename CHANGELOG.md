# Changelog

## 0.3.0 — 2026-11-29

### Added — Flagship Sound Design, Modulation UX & DSP Overhaul
- **Live Modulation Rings, Drag-and-Drop & Context Menus**: Modulated rotary knobs now display real-time Serum/Vital-style outer range arcs and live animated value indicators. Drag any `ENV 1–4`, `LFO 1–8`, or `Macro 1–8` pill onto any knob to assign modulation instantly, or right-click any knob to add/remove modulations or reset to default.
- **Categorized Native Popup Menus (`NSMenu`)**: Instant dropdown pickers for Wavetables (grouped by category + **Load Custom `.wav`/`.aiff`/`.flac` Wavetable…**), Dual Warp slots (`W1` / `W2`) with FM/PD/AM/Ring modulator source selection, Filter modes, and the full Modulation Matrix (all 38 sources, all 29 targets, and every active FX slot parameter by name).
- **Upgraded DSP Engine**:
  - **2 New Iconic Filter Models + Serial `1→2` Routing**: Added a **4-pole Zero-Delay Feedback Ladder 24dB** filter (internal stage saturation & creamy resonance) and a **Dual-Formant Vowel (`A–E–I–O–U`)** filter, plus switchable Serial (`1→2`) vs Parallel (`1‖2`) dual-filter routing and interactive X/Y dragging directly on the filter response plot.
  - **True 2-Band RBJ Biquad EQ**: Replaced the 1-pole EQ with true RBJ Biquad filters supporting per-band `Shelf` / `Cut` (HP/LP) / `Peak` modes and variable `Q`.
  - **4-Channel Hadamard FDN Stereo Reverb**: Upgraded algorithmic reverb with pre-delay, 2-stage diffusion, 4 prime-length quadrature-modulated FDN lines, per-line high-cut damping, and sample-rate-independent DC blocking.
  - **Musical BPM Delay & Tape Damping**: Synced Delay `TIME L`/`R` knobs now snap to musical note divisions (`1/32` to `1/1`, dotted & triplets) with a dedicated feedback lowpass `DAMP` knob.
  - **Live OTT / Compressor Gain-Reduction Meters** (`L / M / H` 3-band meters) + **Distortion Post-Filter** controls + **Stereo Width** & **Freq Shift** added to the FX rack bar.
  - **6 New Built-In Multi-Frame Wavetables (18 Total)** (`Supersaw Cluster`, `Vocal Monster`, `Spectral Chords`, `Brass Ensemble`, `Sync Lead`, `Sub Harmonics`) and **5 New Factory Presets (32 Total)** with every named macro across all 32 presets fully wired.
  - **Pitched Built-In Noise & True Pink Noise**: Built-in White/Pink noise now responds to `PITCH` and `KEY` tracking with sample-rate-independent 3-pole pink filtering.
- **Oscillator, Envelope, LFO & Workflow Upgrades**:
  - **2D / 3D Wavetable View Toggle**, `FINE` cents tuning, `RND` phase control, and `W1`/`W2` dual warp editing.
  - **True Mathematical ADSR Curves & Draggable Curve Tension** on the envelope canvas; **LFOs 1–8** bank toggle, **Grid Snap** (`4` / `8` / `16` steps), and `DELAY` knob.
  - **Header Oscilloscope ↔ Real-Time 32-Band FFT Spectrum Analyzer** (click display to toggle).
  - **32-Step Undo / Redo** (`Cmd+Z` / `Cmd+Shift+Z`), **A/B Patch Compare**, **Polyphonic QWERTY Keyboard** (`A W S E D F…`, `Z`/`X` octave shift), and **Preset Browser Live Search + Persistent Favorites (`★`)**.
  - **Lossless `.elxp` v2 Format**: Embeds custom/imported wavetables (zlib-compressed PCM16 + base64), full 256-point LFO curves, sample/granular parameters, and filter/FX flags.

### Fixed — 20 DSP, UI & VST3 Bugfixes
- Fixed negative `SEMI` dragging plummeting oscillator pitch to `-96 st` (`std::trunc` vs `std::floor`).
- Fixed FX rack reordering (`↑`/`↓`) and deletion (`DEL`) breaking FX modulation indices in the matrix.
- Fixed EQ phase-inversion / boost bug at heavy cuts by replacing with RBJ biquads.
- Fixed ghost voices remaining frozen when lowering `POLY` or toggling `MONO` live, and added smooth anti-click crossfade for voice stealing and zero-attack envelopes.
- Fixed `Plugin::updateLive` prematurely clearing `pendingReset` before the audio thread consumed a pending `load()`.
- Fixed disabled Noise / Sample oscillators being skipped as FM/PD/AM/Ring warp sources.
- Fixed `FREE` LFO phase jumps, `LfoRate` modulation, and `ENV` one-shot playhead wrapping back to `0`.
- Fixed polyphonic portamento smearing simultaneous chords (added explicit `ALW` Always-glide toggle).
- Expanded Comb filter ring buffer from 2048 to 4096 samples for full bass range at 96/192 kHz.
- Fixed bypassed Filter Cutoff visually jumping to `20.0k`, FX Feedback knob scaling drops, Compressor `GAIN` bipolar center offset, double selection in Preset Browser after `Save`, excessive macOS trackpad scroll sensitivity, fragile `_activeDrag` vector indexing, Shift+horizontal drag jumps, VST3 trim parameter DAW desync, and per-note VST3 `tuning` support.
- Updated macOS installer to `dist/Elexerum-0.3.0-macOS.pkg`.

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
