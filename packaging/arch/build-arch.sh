#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Arthur Celestino
# SPDX-License-Identifier: GPL-3.0-or-later

# Builds the reference PKGBUILD from this checkout inside an Arch Linux
# container, as root, into dist/. The tarball is made locally under the name
# the PKGBUILD would download, so this works before the tag exists.
set -euo pipefail

SRC="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
OUT="$SRC/dist"

pacman -Syu --noconfirm --needed base-devel git
# makepkg refuses to run as root.
id builder >/dev/null 2>&1 || useradd -m builder
echo 'builder ALL=(ALL) NOPASSWD: ALL' > /etc/sudoers.d/builder

version=$(sed -n 's/^pkgver=//p' "$SRC/packaging/arch/PKGBUILD")
work=$(mktemp -d)
tree="$work/DarkMusic-$version"
mkdir -p "$tree"
git config --global --add safe.directory "$SRC"
git -C "$SRC" ls-files -z --cached --others --exclude-standard | (cd "$SRC" && xargs -0 cp --parents -t "$tree")
tar -C "$work" -czf "$work/darkmusic-$version.tar.gz" "DarkMusic-$version"
rm -rf "$tree"
cp "$SRC/packaging/arch/PKGBUILD" "$work/"
chown -R builder "$work"

cd "$work"
# Ninja ignores MAKEFLAGS; cmake --build reads this one.
sudo -u builder env CMAKE_BUILD_PARALLEL_LEVEL="${JOBS:-$(nproc)}" makepkg --syncdeps --noconfirm --cleanbuild
mkdir -p "$OUT"
# Not the -debug package.
find "$work" -maxdepth 1 -name "darkmusic-[0-9]*.pkg.tar.zst" -exec cp -v {} "$OUT/" \;
cp -v "$SRC/packaging/arch/PKGBUILD" "$OUT/PKGBUILD"
