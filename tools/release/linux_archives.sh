#!/bin/sh
# SPDX-License-Identifier: AGPL-3.0-or-later
# What a release has for Linux besides the .deb and the .rpm (cpack's), from a build folder:
#   tools/release/linux_archives.sh <build folder> <version> <output folder>
#   PianoForge-<version>-<arch>.AppImage                 the application in one file, for any distribution
#   PianoForge-<version>-linux-<arch>.tar.gz             the application, the VST3 and LV2 plugins, to unpack anywhere
#   PianoForge-<version>-OBS-plugin-linux-<arch>.tar.gz  the OBS plugin, when it was built (against the oldest OBS: 30.0)
# All of them ask for the C library of the machine they are made on: Ubuntu 24.04's. Needs mksquashfs (squashfs-tools).
set -eu
build=$(cd "$1" && pwd)
version=$2
mkdir -p "$3"
out=$(cd "$3" && pwd)
source=$(cd "$(dirname "$0")/../.." && pwd)
arch=$(uname -m) # x86_64, aarch64
work=$(mktemp -d "$build/archives.XXXXXX")
trap 'rm -rf "$work"' EXIT

# --- The archive: what a package puts in /usr, in one folder.
name="PianoForge-$version-linux-$arch"
for component in pianoforge vst3 lv2; do
    cmake --install "$build" --component "$component" --prefix "$work/$name" > /dev/null
done
cat > "$work/$name/INSTALL.txt" <<EOF
PianoForge $version for Linux ($arch), nothing to install: unpack this folder where you like and run bin/pianoforge.
It needs what Ubuntu 24.04, Debian 13 or Fedora 40 have, or anything newer.

The plugins:        cp -r lib/vst3/PianoForge.vst3 ~/.vst3/
                    cp -r lib/lv2/PianoForge.lv2 ~/.lv2/
In the menus too:   cp -r bin share ~/.local/
A piano to play:    https://github.com/Wasabules/PianoForge/releases (salamander-grand-v3.modal-profile.bin, then
                    Engine > Profile B... in PianoForge)
Videos:             need FFmpeg, from your distribution
EOF
tar -C "$work" --owner=0 --group=0 --sort=name -czf "$out/$name.tar.gz" "$name"

# --- The AppImage: a small program that mounts the squashfs that follows it and runs its AppRun. That program is AppImage's
# runtime, static (no libfuse2 to install), fetched once and checked.
runtime=20251108
case "$arch" in
    x86_64) sum=2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d ;;
    aarch64) sum=00cbdfcf917cc6c0ff6d3347d59e0ca1f7f45a6df1a428a0d6d8a78664d87444 ;;
    *) echo "No AppImage runtime known for $arch" >&2; exit 1 ;;
esac
kept="$build/appimage-runtime-$runtime-$arch"
if [ ! -f "$kept" ] || ! echo "$sum  $kept" | sha256sum -c --status; then
    curl -fsSL --retry 3 -o "$kept" "https://github.com/AppImage/type2-runtime/releases/download/$runtime/runtime-$arch"
    echo "$sum  $kept" | sha256sum -c --status || { echo "The AppImage runtime is not the one expected" >&2; rm -f "$kept"; exit 1; }
fi
dir="$work/AppDir"
cmake --install "$build" --component pianoforge --prefix "$dir/usr" > /dev/null
id=org.pianoforge.PianoForge
cp "$dir/usr/share/applications/$id.desktop" "$dir/"
cp "$dir/usr/share/icons/hicolor/512x512/apps/$id.png" "$dir/"
ln -s "$id.png" "$dir/.DirIcon"
# The 3D piano's program is found beside the application, the MIDI library and the moods from where it is: nothing to set.
cat > "$dir/AppRun" <<'EOF'
#!/bin/sh
exec "${APPDIR:-$(dirname "$(readlink -f "$0")")}/usr/bin/pianoforge" "$@"
EOF
chmod +x "$dir/AppRun"
mksquashfs "$dir" "$work/image" -root-owned -noappend -no-progress -comp zstd -quiet > /dev/null
image="$out/PianoForge-$version-$arch.AppImage"
cat "$kept" "$work/image" > "$image"
chmod +x "$image"

# --- The OBS plugin, with what installs it.
plugin="$build/obs/pianoforge-obs.so"
if [ -f "$plugin" ]; then
    name="PianoForge-$version-OBS-plugin-linux-$arch"
    cmake -DDLL="$plugin" -DLOCALES="$source/obs/data/locale" -DDEST="$work/$name/pianoforge-obs" -P "$source/obs/cmake/install_plugin.cmake" > /dev/null
    install -m 755 "$source/obs/linux/install.sh" "$work/$name/install.sh"
    install -m 644 "$source/LICENSE" "$work/$name/LICENSE"
    cat > "$work/$name/INSTALL.txt" <<EOF
PianoForge's plugin for OBS Studio 30.0 and later on Linux ($arch): the sound, the keyboard, the 3D piano, the text.

Unpack it and run ./install.sh (no administrator rights): it serves your distribution's OBS and Flathub's.
Then restart OBS: the sources are under + > PianoForge. ./install.sh --remove takes it away.
EOF
    tar -C "$work" --owner=0 --group=0 --sort=name -czf "$out/$name.tar.gz" "$name"
fi
ls -l "$out"
