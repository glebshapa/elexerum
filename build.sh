#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
build_dir="${ELEXERUM_BUILD_DIR:-$PWD/build}"
deps="${ELEXERUM_DEPS_DIR:-$PWD/deps}"
archs="${ELEXERUM_ARCHS:-arm64 x86_64}"
mkdir -p "$deps" "$build_dir"
deps="$(cd "$deps" && pwd)"
build_dir="$(cd "$build_dir" && pwd)"
if [[ ! -f "$deps/pluginterfaces/vst/ivstcomponent.h" ]]; then
    git clone --depth 1 --branch v3.8.0_build_66 https://github.com/steinbergmedia/vst3_pluginterfaces.git "$deps/pluginterfaces"
fi
if [[ ! -f "$deps/zstd/lib/zstd.h" ]]; then
    git clone --depth 1 --branch v1.5.7 https://github.com/facebook/zstd.git "$deps/zstd"
fi
if [[ ! -f "$deps/dr_libs/dr_flac.h" ]]; then
    mkdir -p "$deps/dr_libs"
    dr_revision=e381981afa52800b9a3864df548353ff67252fbc
    for file in dr_flac.h LICENSE; do
        curl --fail --location "https://raw.githubusercontent.com/mackron/dr_libs/$dr_revision/$file" -o "$deps/dr_libs/$file.tmp"
        mv "$deps/dr_libs/$file.tmp" "$deps/dr_libs/$file"
    done
fi
z="$deps/zstd/lib"
bundle="$build_dir/Elexerum.vst3"
rm -rf "$bundle"
mkdir -p "$bundle/Contents/MacOS" "$bundle/Contents/Resources"
cp Info.plist "$bundle/Contents/Info.plist"
cp "$deps/pluginterfaces/LICENSE.txt" "$bundle/Contents/Resources/Steinberg-LICENSE.txt"
cp "$deps/zstd/LICENSE" "$bundle/Contents/Resources/Zstandard-LICENSE.txt"
cp "$deps/dr_libs/LICENSE" "$bundle/Contents/Resources/dr_libs-LICENSE.txt"
binaries=()
for arch in $archs; do
    target="$build_dir/$arch"
    mkdir -p "$target"
    cflags=(-arch "$arch" -mmacosx-version-min=12.0 -O3 -fvisibility=hidden)
    cppflags=("${cflags[@]}" -std=c++20 -DNDEBUG -Wall -Wextra -Wno-unused-parameter
              -I "$deps" -I "$z" -I "$deps/dr_libs")
    objects=()
    for c in "$z"/common/*.c "$z"/decompress/*.c; do
        obj="$target/$(basename "$c" .c).o"
        if [[ ! -f "$obj" || "$c" -nt "$obj" || build.sh -nt "$obj" ]]; then
            xcrun clang "${cflags[@]}" -DZSTD_DISABLE_ASM -DZSTD_MULTITHREAD=0 -c "$c" -o "$obj"
        fi
        objects+=("$obj")
    done
    if [[ ! -f "$target/Flac.o" || src/Flac.c -nt "$target/Flac.o" || build.sh -nt "$target/Flac.o" ]]; then
        xcrun clang "${cflags[@]}" -I "$deps/dr_libs" -c src/Flac.c -o "$target/Flac.o"
    fi
    objects+=("$target/Flac.o")
    for c in src/Model.cpp src/Presets.mm src/FactoryPresets.cpp src/Import.cpp src/Engine.cpp src/Plugin.cpp src/Editor.mm src/Metadata.mm; do
        obj="$target/$(basename "${c%.*}").o"
        if [[ "$c" == *.mm ]]; then
            xcrun clang++ "${cppflags[@]}" -fobjc-arc -c "$c" -o "$obj"
        else
            xcrun clang++ "${cppflags[@]}" -c "$c" -o "$obj"
        fi
        objects+=("$obj")
    done
    xcrun clang++ "${cflags[@]}" -bundle "${objects[@]}" -o "$target/Elexerum" -lz \
        -framework Cocoa -framework CoreFoundation -framework AudioToolbox -framework Accelerate \
        -framework UniformTypeIdentifiers
    binaries+=("$target/Elexerum")
done
if [[ "${#binaries[@]}" -eq 1 ]]; then
    cp "${binaries[0]}" "$bundle/Contents/MacOS/Elexerum"
else
    xcrun lipo -create "${binaries[@]}" -output "$bundle/Contents/MacOS/Elexerum"
fi
codesign --force --sign - --timestamp=none "$bundle"
codesign --verify --strict "$bundle"
printf '%s\n' "$bundle"
