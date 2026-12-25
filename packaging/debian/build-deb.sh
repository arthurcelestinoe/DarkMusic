#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Arthur Celestino
# SPDX-License-Identifier: GPL-3.0-or-later

# Builds the .deb of this checkout inside a Debian or Ubuntu container, as
# root, into dist/. Used by CI and by `./dev.sh package deb <image>`.
set -euo pipefail

SRC="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
OUT="$SRC/dist"
export DEBIAN_FRONTEND=noninteractive

apt-get update -q
apt-get install -y -q --no-install-recommends build-essential devscripts equivs git ca-certificates

. /etc/os-release
version=$(sed -n 's/^project(DarkMusic VERSION \([0-9.]*\).*/\1/p' "$SRC/CMakeLists.txt")
# One build per distribution: the suffix keeps their packages apart, and a
# distribution's own package (if one ever exists) sorts above ours.
debversion="$version-1~${ID}${VERSION_ID:-${VERSION_CODENAME:-sid}}"

git config --global --add safe.directory "$SRC"
work=$(mktemp -d)
# Only what git tracks: no build trees from the host.
git -C "$SRC" ls-files -z --cached --others --exclude-standard | (cd "$SRC" && xargs -0 cp --parents -t "$work")
mkdir -p "$work/debian" && cp -r "$SRC/packaging/debian/." "$work/debian/"
rm "$work/debian/build-deb.sh"
sed -i -e "s/@VERSION@/$debversion/" -e "s/@DIST@/${VERSION_CODENAME:-unstable}/" \
       -e "s/@UPSTREAM@/$version/" -e "s/@DATE@/$(date -R)/" "$work/debian/changelog"

cd "$work"
mk-build-deps --install --remove --tool 'apt-get -y -q --no-install-recommends' debian/control
dpkg-buildpackage -b -us -uc

mkdir -p "$OUT"
for deb in ../darkmusic_*.deb; do
    cp -v "$deb" "$OUT/"
done
