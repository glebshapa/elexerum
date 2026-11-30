# Changelog

## 0.4.0 — 2026-11-30

### Added — 80-Preset Iconic & Instrument Factory Bank + 30 Multi-Frame Wavetables
- **12 New Multi-Frame Wavetables (30 Total, 7 Categories)** including a new **Acoustic & Winds** category:
  - `DX Tine EP` (Yamaha DX7 14:1 tine chime + warm FM body), `FM Slap / Lately` (TX81Z 90s house/funk bass), `Bowed Strings` (Helmholtz violin/cello wooden body formants), `Plucked String` (Karplus/guitar pluck-point comb, nylon to steel), `Breath Flute` (overblown bamboo/concert flute chiff), `Reed & Clarinet` (hollow odd-harmonic clarinet to conical sax), `Acoustic Piano` (hammer-struck concert grand harmonic envelope), `Sitar & Koto` (jawari curved-bridge buzz), `Vintage Juno / OB` (Juno-106 / OB-Xa saw + sub-square + PWM), `Airy Vox & Fairlight` (80s Fairlight/D-50 breathy choir), `Retro 8-Bit Bank` (4-bit NES triangle, duty pulses, SID saw+pulse, arcade DAC), and `Mallet & Steelpan` (marimba, vibraphone, Trinidad steel drum).
  - Wavetable selector menu now dynamically discovers all built-in categories.
- **48 New Studio-Crafted Factory Presets (80 Total across 8 Categories)** — every preset has all 8 named macros wired, expressive envelopes/velocity, and distinct sound design:
  - **World-Hit Iconic Synths**: `M1 Organ House Bass`, `Lately FM Funk Bass`, `Daft Funky Talkbox Bass`, `80s Synthwave Arp Bass`, `Phonk Cowbell Sub`, `Future Garage Donk`, `80s Van Halen Jump Lead`, `G-Funk West Coast Whistle`, `Hard Sync Classic Rock`, `EDM Festival Big Room`, `Hyperpop Glitch Lead`, `Trance Acid Screamer`, `DX7 80s Ballad EP`, `Hammond B3 Rotary Organ`, `Wurlitzer Soul Reed`, `Funk Clavinet D6`, `Juno-106 Poly Keys`, `Deadmau5 Progressive Pluck`, `Kygo Tropical Marimba`, `Blade Runner CS-80 Pad`, `D-50 Fantasia Air Pad`, `Stranger Things Analog Pad`, `Fairlight Breath Choir`, `Lo-Fi Tape Clouds`, `80s Jump OB-Xa Brass`, `Hans Zimmer Braaam`, `70s Solina String Machine`, `80s Stranger Arp Pulse`, `8-Bit Arcade Powerup`, `Berlin Techno Chord Stab`, `Cyberpunk Laser Sweep`.
  - **Expressive Acoustic & Electric Instrument Imitations**: `Slap Electric Bass`, `Upright Acoustic Bass`, `Expressive Synth Sax`, `Celtic Breath Flute`, `Concert Grand Piano`, `Gothic Pipe Organ`, `Parisian Accordion`, `Nylon Acoustic Guitar`, `Electric Funk Guitar`, `Trinidad Steelpan`, `Mystic Indian Sitar`, `Pizzicato Concert Strings`, `Jazz Trumpet Solo`, `Epic French Horns`, `Symphonic String Ensemble`, `Solo Expressive Cello`, `Cinematic Tremolo Strings`.
- **Expanded Preset Browser Categories**: Added dedicated **Brass** and **Strings** category filters (12 filter pills total).

### Fixed — 15 DSP, Importer, UI & Tooling Bugfixes
- **ZDF Ladder 24dB Filter Feedback Math**: Added the missing `(1 - G)` integrator factor in the 4-pole ZDF state sum (`S`), fixing inaccurate cutoff/resonance and gain distortion at medium-to-high cutoffs.
- **Bipolar LFO Delay / Rise Pitch Offset**: Applied LFO delay/rise fade *after* unipolar-to-bipolar conversion (and synced live UI telemetry), so delayed bipolar vibrato stays dead in tune (`0.0`) instead of pulling pitch flat during delay.
- **Analog Mono Glide Tuning Bug**: Fixed a miswired bipolar `ModWheel -> Master Tuning` route that pulled every note 60 cents flat when ModWheel was at 0 (now routes `LFO 1` vibrato scaled by `ModWheel`).
- **Serum 1 & Serum 2 Custom Wavetable Data Loss on Save/Reload**: Reset `builtinTableIndex = -1` when importing Serum 1/2 oscillators so saving as `.elxp` or persisting edited DAW state (`ELXRVST2` overlay) preserves imported wavetables instead of overwriting them with built-in defaults.
- **QWERTY Keyboard Stuck Notes on Octave Shift**: Mapped pressed keys to their exact triggered MIDI notes so pressing `Z`/`X` while holding notes releases cleanly.
- **Downsample (`Distortion` Crush) Transparency at 48/96 kHz**: Sample-rate-normalized the hold step so `drive = 0` is bit-transparent across all host sample rates.
- **OTT Upward Compression Silence Gate & GR Meter Reset**: Added a smooth noise-floor gate below `-54 dB` so quiet reverb tails aren't boosted by `+10 dB`, and cleared GR meters when `MIX` is `0%`.
- **RBJ Biquad EQ Shelf `Q` & Bypass State**: Made the `Q` knob active in Low/High Shelf modes and cleared biquad filter state when a band is flat/bypassed.
- **Oscillator `Warp::Off` Bandwidth Penalty**: Stopped unused `Warp::Off` slots with leftover amounts from needlessly rolling off FFT wavetable harmonics.
- **Mono/Poly Switching & Legato Glide**: Cleared stale mono `held` note entries when switching polyphony, pruned `held` safely on `noteOff`, and updated `glissFrom` when returning to a held mono note.
- **Live Modulation Ring Scaling**: Fixed 2× over-scaling on bipolar `Pan`, `Warp1`, `Warp2`, `FxWidth`, and `FxGain` knobs and added LFO fade awareness.
- **Undo / Redo / A|B Macro Sync**: Restored VST3 Macro 1–8 parameter values when undoing/redoing or A/B switching between patches with different macros.
- **Defensive DSP Guards & Importer/Tooling**: Added bounds checks in `sourceValue()`, `tempo` clamping in `Engine::tick()`, Serum 1 disabled-noise `kFM_NOISE` sample loading, full source-file staleness checks in `verify.sh`, and expanded `tools/probe.cpp` to audit all 30 wavetables, all 80 factory presets (wired macros + FX indices), and 0.4.0 DSP regressions.
- Updated macOS installer to `dist/Elexerum-0.4.0-macOS.pkg`.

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
