#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Arthur Celestino
# SPDX-License-Identifier: GPL-3.0-or-later

# Builds the .rpm of this checkout inside a Fedora or openSUSE container, as
# root, into dist/. Used by CI and by `./dev.sh package rpm <image>`.
set -euo pipefail

SRC="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
OUT="$SRC/dist"

if command -v zypper >/dev/null; then
    zypper --non-interactive refresh
    # --force-resolution: Tumbleweed's image has busybox replacements (e.g.
    # busybox-gawk) that conflict with the real tools rpm-build needs; take those.
    pkg_install() { zypper --non-interactive install -y --force-resolution "$@"; }
    pkg_install rpm-build git tar gzip
else
    dnf install -y rpm-build git tar gzip 'dnf-command(builddep)'
fi

version=$(sed -n 's/^project(DarkMusic VERSION \([0-9.]*\).*/\1/p' "$SRC/CMakeLists.txt")
top=$(mktemp -d)
mkdir -p "$top"/{SOURCES,SPECS}
sed -e "s/@VERSION@/$version/g" -e "s/@DATE@/$(LC_ALL=C date '+%a %b %d %Y')/" \
    "$SRC/packaging/rpm/darkmusic.spec" > "$top/SPECS/darkmusic.spec"

git config --global --add safe.directory "$SRC"
# What git tracks or would track, uncommitted changes included, and no build
# trees from the host.
tree="$top/darkmusic-$version"
mkdir -p "$tree"
git -C "$SRC" ls-files -z --cached --others --exclude-standard | (cd "$SRC" && xargs -0 cp --parents -t "$tree")
tar -C "$top" -czf "$top/SOURCES/darkmusic-$version.tar.gz" "darkmusic-$version"

if command -v zypper >/dev/null; then
    deps=$(rpmspec -q --buildrequires "$top/SPECS/darkmusic.spec" | sed 's/ >= .*//')
    mapfile -t deps <<<"$deps"
    pkg_install "${deps[@]}"
else
    dnf builddep -y "$top/SPECS/darkmusic.spec"
fi

# Fedora's packages carry the release in their name (.fc44); openSUSE's do
# not, so name them here to keep Leap's and Tumbleweed's apart.
dist=()
. /etc/os-release
case "$ID" in
    opensuse-leap) dist=(--define "dist .leap$VERSION_ID") ;;
    opensuse-tumbleweed) dist=(--define "dist .tumbleweed") ;;
esac

rpmbuild -bb "${dist[@]}" --define "_topdir $top" --define "_smp_mflags -j${JOBS:-$(nproc)}" "$top/SPECS/darkmusic.spec"

mkdir -p "$OUT"
find "$top/RPMS" -name 'darkmusic-[0-9]*.rpm' -exec cp -v {} "$OUT/" \;
