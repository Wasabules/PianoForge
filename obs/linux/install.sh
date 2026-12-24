#!/bin/sh
# SPDX-License-Identifier: AGPL-3.0-or-later
# PianoForge's plugin for OBS Studio on Linux, already built: puts it where OBS looks for the plugins of this user, that of the
# distribution, Flathub's, or both, whichever are here. No administrator rights. Run again, it replaces the plugin.
#   ./install.sh            ./install.sh --remove
set -e
here=$(cd "$(dirname "$0")" && pwd)
flathub=com.obsproject.Studio
found=no

put() { # <OBS's folder of plugins>
    found=yes
    rm -rf "$1/pianoforge-obs.new"
    if [ "$remove" = yes ]; then
        rm -rf "$1/pianoforge-obs"
        echo "Removed from $1"
        return
    fi
    mkdir -p "$1"
    cp -R "$here/pianoforge-obs" "$1/pianoforge-obs.new" # (whole, then in one move: OBS may be running)
    rm -rf "$1/pianoforge-obs"
    mv "$1/pianoforge-obs.new" "$1/pianoforge-obs"
    echo "Installed in $1"
}

remove=no
[ "$1" = --remove ] && remove=yes
if command -v obs > /dev/null 2>&1; then
    put "${XDG_CONFIG_HOME:-$HOME/.config}/obs-studio/plugins"
fi
if command -v flatpak > /dev/null 2>&1 && flatpak info "$flathub" > /dev/null 2>&1; then
    put "$HOME/.var/app/$flathub/config/obs-studio/plugins"
    # A Flatpak has a /dev/shm of its own, where PianoForge's sound and pictures are not: this gives it the system's.
    [ "$remove" = yes ] || flatpak override --user --device=shm "$flathub"
fi
if [ "$found" = no ]; then
    echo "OBS Studio was not found here, neither the distribution's nor Flathub's ($flathub)." >&2
    exit 1
fi
[ "$remove" = yes ] || echo "Restart OBS: the sources are under + > PianoForge, PianoForge keyboard, PianoForge 3D piano, PianoForge text."
