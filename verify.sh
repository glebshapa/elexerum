#!/bin/bash
set -euo pipefail
root="$(cd "$(dirname "$0")" && pwd)"
output="${ELEXERUM_BUILD_DIR:-$root/build}"
deps="${ELEXERUM_DEPS_DIR:-$root/deps}"
arch="$(uname -m)"
target="$output/$arch"
needs_build=0
if [[ ! -f "$target/Import.o" ]]; then
    needs_build=1
else
    for src in "$root"/src/*.cpp "$root"/src/*.hpp "$root"/src/*.mm "$root"/src/*.c; do
        if [[ "$src" -nt "$target/FactoryPresets.o" || "$src" -nt "$target/Engine.o" || "$src" -nt "$target/Model.o" || "$src" -nt "$target/Import.o" || "$src" -nt "$target/Presets.o" ]]; then
            needs_build=1
            break
        fi
    done
fi
if [[ "$needs_build" -eq 1 ]]; then
    ELEXERUM_ARCHS="$arch" "$root/build.sh"
fi
objs=()
for name in Engine Import Model Presets FactoryPresets Metadata Flac debug entropy_common error_private fse_decompress \
    huf_decompress pool threading xxhash zstd_common zstd_ddict zstd_decompress zstd_decompress_block; do
    objs+=("$target/$name.o")
done
xcrun clang++ -std=c++20 -O3 -I "$root/src" "$root/tools/probe.cpp" "${objs[@]}" \
    -framework AudioToolbox -framework CoreFoundation -framework Foundation -framework Accelerate \
    -lz -o "$output/probe"
"$output/probe" "$@"
