#!/bin/bash
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
version="$(/usr/libexec/PlistBuddy -c 'Print :CFBundleShortVersionString' "$root/Info.plist")"
build_dir="${ELEXERUM_BUILD_DIR:-$root/build}"
dist_dir="${ELEXERUM_DIST_DIR:-$root/dist}"
bundle="$build_dir/Elexerum.vst3"

if [[ ! -d "$bundle" ]]; then
    "$root/build.sh"
fi

stage="$build_dir/pkg-stage"
rm -rf "$stage"
mkdir -p "$stage/payload" "$stage/resources" "$dist_dir"

cp -R "$bundle" "$stage/payload/Elexerum.vst3"

cat > "$stage/resources/welcome.txt" <<EOF
Welcome to the Elexerum $version Installer

Elexerum is a standalone VST3 wavetable synthesizer for macOS (Apple Silicon & Intel) that imports Serum 1 (.fxp) and Serum 2 (.SerumPreset) presets.

This installer places Elexerum.vst3 into:
  /Library/Audio/Plug-Ins/VST3/  (or ~/Library/Audio/Plug-Ins/VST3/ if installed for the current user only)

After installation, rescan VST3 plug-ins in your DAW (Ableton Live, Reaper, Bitwig, Cubase, FL Studio, etc.).
EOF

cp "$root/LICENSE" "$stage/resources/LICENSE.txt"

cat > "$stage/distribution.xml" <<EOF
<?xml version="1.0" encoding="utf-8"?>
<installer-gui-script minSpecVersion="2">
    <title>Elexerum $version</title>
    <organization>audio.elexerum</organization>
    <domains enable_localSystem="true" enable_currentUserHome="true" enable_anywhere="false"/>
    <options customize="never" require-scripts="false" hostArchitectures="arm64,x86_64"/>
    <volume-check>
        <allowed-os-versions>
            <os-version min="12.0"/>
        </allowed-os-versions>
    </volume-check>
    <welcome file="welcome.txt" mime-type="text/plain"/>
    <license file="LICENSE.txt" mime-type="text/plain"/>
    <choices-outline>
        <line choice="default">
            <line choice="audio.elexerum.vst3"/>
        </line>
    </choices-outline>
    <choice id="default"/>
    <choice id="audio.elexerum.vst3" visible="false" title="Elexerum VST3">
        <pkg-ref id="audio.elexerum.vst3"/>
    </choice>
    <pkg-ref id="audio.elexerum.vst3" version="$version" onConclusion="none">Elexerum-component.pkg</pkg-ref>
</installer-gui-script>
EOF

pkgbuild --analyze --root "$stage/payload" "$stage/components.plist"
/usr/libexec/PlistBuddy -c "Set :0:BundleIsRelocatable false" "$stage/components.plist" 2>/dev/null \
    || /usr/libexec/PlistBuddy -c "Add :0:BundleIsRelocatable bool false" "$stage/components.plist"

pkgbuild \
    --root "$stage/payload" \
    --component-plist "$stage/components.plist" \
    --identifier "audio.elexerum.vst3" \
    --version "$version" \
    --install-location "/Library/Audio/Plug-Ins/VST3" \
    "$stage/Elexerum-component.pkg"

pkg_out="$dist_dir/Elexerum-$version-macOS.pkg"
rm -f "$pkg_out"

productbuild \
    --distribution "$stage/distribution.xml" \
    --package-path "$stage" \
    --resources "$stage/resources" \
    "$pkg_out"

rm -rf "$stage"
printf '%s\n' "$pkg_out"
