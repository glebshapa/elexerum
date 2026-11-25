#!/bin/bash
set -euo pipefail
if [[ "$#" -eq 0 ]]; then
    printf 'Usage: %s preset-file-or-directory [...]\n' "$0" >&2
    exit 2
fi
root="$(cd "$(dirname "$0")" && pwd)"
output="${ELEXERUM_BUILD_DIR:-$root/build}"
deps="${ELEXERUM_DEPS_DIR:-$root/deps}"
arch="$(uname -m)"
target="$output/$arch"
if [[ ! -f "$target/Import.o" ]]; then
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
