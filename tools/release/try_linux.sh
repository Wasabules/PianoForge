#!/bin/sh
# SPDX-License-Identifier: AGPL-3.0-or-later
# Installs each of a release's Linux files on a system that has nothing of PianoForge's, and starts what it holds:
#   tools/release/try_linux.sh <folder of the files> <version> [a Debian or Ubuntu's image] [a Fedora's]
# in containers (Docker). The application makes, sends and opens a mood, which reads what is installed beside it (a sound card or
# a display are not needed); the 3D piano's program says its numbers; no library may be missing; and the OBS plugin must find in
# that system's OBS every function it calls.
set -eu
files=$(cd "$1" && pwd)
version=$2
debian=${3:-debian:13}
fedora=${4:-fedora:latest}
arch=$(uname -m)
case "$arch" in x86_64) deb=amd64 ;; aarch64) deb=arm64 ;; *) deb=$arch ;; esac

tried='
tried() { # <what> <bin folder>
    "$2/pianoforge" --moods-check > /tmp/said 2>&1 || { cat /tmp/said; echo "$1: the application does not start, or its moods are wrong"; exit 1; }
    grep -q "4 of the gallery" /tmp/said || { cat /tmp/said; echo "$1: the gallery is not beside the application"; exit 1; }
    # What is installed with it, found by whatever name it is started: its path, its name alone (a terminal), a link to it.
    mkdir -p /tmp/links && ln -sf "$2/pianoforge" /tmp/links/piano
    for by in "$2/pianoforge" pianoforge /tmp/links/piano; do
        (cd / && PATH="$2:$PATH" "$by" --parts-check) > /tmp/said 2>&1 || { cat /tmp/said; echo "$1: started as $by, it misses what is installed with it"; exit 1; }
    done
    "$2/pianoforge-stage" --mood-numbers | grep -q video-start || { echo "$1: the 3D piano does not start"; exit 1; }
    echo "$1: starts"
}
whole() { # <what> <files...>
    what=$1; shift
    for f in "$@"; do
        ldd "$f" > /tmp/said 2>&1 || { cat /tmp/said; exit 1; }
        if grep "not found" /tmp/said; then echo "$what: $f misses a library"; exit 1; fi
    done
}
'
in_container() { # <image> <script>
    docker run --rm -v "$files:/files:ro" -e VERSION="$version" -e ARCH="$arch" -e DEB="$deb" -e DEBIAN_FRONTEND=noninteractive "$1" sh -euc "$tried$2"
}

echo "--- $debian"
in_container "$debian" '
apt-get update -qq
apt-get install -y -qq --no-install-recommends "/files/pianoforge_${VERSION}_$DEB.deb" > /tmp/apt 2>&1 || { tail -20 /tmp/apt; exit 1; }
whole ".deb" /usr/bin/pianoforge /usr/bin/pianoforge-stage $(dpkg -L pianoforge | grep "\.so$")
tried ".deb" /usr/bin
apt-get remove -y -qq pianoforge > /dev/null 2>&1
if [ -e /usr/bin/pianoforge ] || [ -e /usr/share/pianoforge ]; then echo ".deb: something stays once removed"; exit 1; fi
cd /tmp
tar xzf "/files/PianoForge-$VERSION-linux-$ARCH.tar.gz"
tried ".tar.gz" "/tmp/PianoForge-$VERSION-linux-$ARCH/bin"
cp "/files/PianoForge-$VERSION-$ARCH.AppImage" image && chmod +x image
./image --appimage-extract > /dev/null
squashfs-root/AppRun --moods-check > /tmp/said 2>&1 && grep -q "4 of the gallery" /tmp/said && squashfs-root/AppRun --parts-check > /tmp/said 2>&1 || { cat /tmp/said; echo "AppImage: does not start"; exit 1; }
echo "AppImage: starts"
plugin="/files/PianoForge-$VERSION-OBS-plugin-linux-$ARCH.tar.gz"
if [ -f "$plugin" ]; then
    apt-get install -y -qq --no-install-recommends "libobs0t64" > /tmp/apt 2>&1 || { tail -20 /tmp/apt; exit 1; }
    tar xzf "$plugin"
    ldd -r "PianoForge-$VERSION-OBS-plugin-linux-$ARCH/pianoforge-obs/bin/64bit/pianoforge-obs.so" > /tmp/said 2>&1
    if grep -E "not found|undefined symbol" /tmp/said; then echo "OBS plugin: not for this OBS"; exit 1; fi
    echo "OBS plugin: finds all it calls in OBS $(dpkg-query -W -f "\${Version}" libobs0t64)"
else
    echo "(no OBS plugin here)"
fi'

echo "--- $fedora"
in_container "$fedora" '
dnf install -y -q --setopt=install_weak_deps=False "/files/pianoforge-$VERSION-1.$ARCH.rpm" > /tmp/dnf 2>&1 || { tail -20 /tmp/dnf; exit 1; }
whole ".rpm" /usr/bin/pianoforge /usr/bin/pianoforge-stage $(rpm -ql pianoforge | grep "\.so$")
tried ".rpm" /usr/bin'
