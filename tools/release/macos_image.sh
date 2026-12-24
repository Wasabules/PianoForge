#!/bin/sh
# SPDX-License-Identifier: AGPL-3.0-or-later
# The disk image a release has for macOS, for the machine it is made on, then opened and tried as its user would:
#   tools/release/macos_image.sh <build folder> <version> <output folder>
#   PianoForge-<version>-macOS-<arm64|x86_64>.dmg        the application, a link to Applications, the VST3 and the AU
# No Apple certificate: each bundle is signed "ad hoc", the whole of it (the linker signs the programs alone, and macOS then calls
# damaged a bundle that has other files), so that Privacy & Security offers to open it.
set -eu
build=$(cd "$1" && pwd)
version=$2
mkdir -p "$3"
out=$(cd "$3" && pwd)
source=$(cd "$(dirname "$0")/../.." && pwd)
name="PianoForge-$version-macOS-$(uname -m)"
work=$(mktemp -d)
mounted=
trap '[ -z "$mounted" ] || hdiutil detach "$mounted" -force > /dev/null 2>&1 || true; rm -rf "$work"' EXIT

mkdir -p "$work/image/Plugins"
cp -R "$build/app/PianoForgeApp_artefacts/Release/PianoForge.app" "$work/image/"
cp -R "$build/plugin/PianoForgePlugin_artefacts/Release/VST3/PianoForge.vst3" "$work/image/Plugins/"
cp -R "$build/plugin/PianoForgePlugin_artefacts/Release/AU/PianoForge.component" "$work/image/Plugins/"
cp "$source/LICENSE" "$source/NOTICE.md" "$work/image/Plugins/"
ln -s /Applications "$work/image/Applications"
cat > "$work/image/Read me first.txt" <<'EOF'
Drag PianoForge onto Applications.

The first time, macOS refuses to open it: PianoForge is free software, not signed by an Apple developer. Open System Settings >
Privacy & Security, and choose "Open Anyway" at the bottom (or, in a terminal:
xattr -dr com.apple.quarantine /Applications/PianoForge.app).

The plugins are in the folder Plugins:
  PianoForge.vst3       goes to ~/Library/Audio/Plug-Ins/VST3
  PianoForge.component  goes to ~/Library/Audio/Plug-Ins/Components

A piano to play: https://github.com/Wasabules/PianoForge/releases (salamander-grand-v3.modal-profile.bin, then
Engine > Profile B... in PianoForge).
EOF
codesign --force --sign - "$work/image/PianoForge.app/Contents/MacOS/pianoforge-stage"
for bundle in "$work/image/PianoForge.app" "$work/image/Plugins/PianoForge.vst3" "$work/image/Plugins/PianoForge.component"; do
    codesign --force --sign - "$bundle"
    codesign --verify --deep --strict "$bundle"
done

rm -f "$out/$name.dmg"
tries=0
until hdiutil create -quiet -volname "PianoForge $version" -srcfolder "$work/image" -fs HFS+ -format UDZO "$out/$name.dmg"; do
    tries=$((tries + 1)) # (macOS's own services sometimes hold the volume for a moment: "Resource busy")
    [ "$tries" -lt 5 ] || exit 1
    rm -f "$out/$name.dmg"
    sleep 5
done

# Opened, the application copied out of it and started.
mounted="$work/mounted"
hdiutil attach -quiet -nobrowse -readonly -mountpoint "$mounted" "$out/$name.dmg"
cp -R "$mounted/PianoForge.app" "$work/"
app="$work/PianoForge.app/Contents/MacOS"
codesign --verify --deep --strict "$work/PianoForge.app"
"$app/PianoForge" --moods-check > "$work/said" || { cat "$work/said"; exit 1; }
grep -q "4 of the gallery" "$work/said" || { cat "$work/said"; echo "the gallery is not in the application"; exit 1; }
"$app/PianoForge" --parts-check > "$work/said" || { cat "$work/said"; echo "what is installed with the application is not found"; exit 1; }
"$app/pianoforge-stage" --mood-numbers | grep -q video-start
echo "$name.dmg: opens, its application starts"
ls -l "$out/$name.dmg"
