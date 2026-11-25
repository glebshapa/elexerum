# Third-Party Licenses

Elexerum vendors minimal, pinned versions of the following open-source libraries under `deps/` so the project builds cleanly out of the box with Xcode Command Line Tools:

## Steinberg VST3 Plug-In Interfaces (`deps/pluginterfaces`)
- Source: https://github.com/steinbergmedia/vst3_pluginterfaces (tag `v3.8.0_build_66`)
- License: Dual-licensed under Steinberg VST3 License / GPLv3 (see `deps/pluginterfaces/LICENSE.txt`)
- Bundled into `Elexerum.vst3/Contents/Resources/Steinberg-LICENSE.txt`.

## Zstandard (`deps/zstd`)
- Source: https://github.com/facebook/zstd (tag `v1.5.7`)
- License: Dual-licensed under BSD-3-Clause / GPLv2 (see `deps/zstd/LICENSE`)
- Used under BSD-3-Clause for decoding Zstandard-compressed Serum 2 preset payloads.
- Bundled into `Elexerum.vst3/Contents/Resources/Zstandard-LICENSE.txt`.

## dr_libs — `dr_flac.h` (`deps/dr_libs`)
- Source: https://github.com/mackron/dr_libs (commit `e381981afa52800b9a3864df548353ff67252fbc`)
- License: Public Domain (Unlicense) or MIT-0 (see `deps/dr_libs/LICENSE`)
- Used for decoding FLAC audio assets referenced by Serum 2 presets.
- Bundled into `Elexerum.vst3/Contents/Resources/dr_libs-LICENSE.txt`.

## Format Research Acknowledgements
- Preset format parsing benefited from public technical notes in [serum2vital](https://github.com/btesser/serum2vital/blob/main/docs/FORMATS.md).
- Elexerum is an independent, clean-room synthesizer and is not affiliated with or endorsed by Xfer Records. "Serum" is a trademark of Xfer Records.
