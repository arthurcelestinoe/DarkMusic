#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Arthur Celestino
# SPDX-License-Identifier: GPL-3.0-or-later

# Builds the AppImage of this checkout with KDE Craft, the way KDE's own CI
# does (sysadmin/craft-ci, appimage-qt6.yml): inside KDE's AlmaLinux 9 image
# (invent-registry.kde.org/sysadmin/ci-images/craft-appimage-alma9), with Qt
# and KDE Frameworks from KDE's binary cache. The old glibc of AlmaLinux 9 is
# what lets the AppImage run on older distributions, Debian 13 among them.
#
# CRAFT_WORK (default /craft) holds Craft and its packages; keep it between
# runs to save the downloads. Output goes to dist/.
set -euo pipefail

SRC="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
OUT="$SRC/dist"
WORK="${CRAFT_WORK:-/craft}"
TARGET=linux-64-gcc

export LANG=C.UTF-8
export PKG_CONFIG_PATH="$(/usr/bin/pkg-config --variable pc_path pkg-config)"
set +u
source /opt/rh/gcc-toolset-14/enable
set -u

mkdir -p "$WORK"
cd "$WORK"
for repo in packaging/craftmaster sysadmin/craft-ci; do
    dir=$(basename "$repo")
    if [[ -d "$dir/.git" ]]; then
        git -C "$dir" pull --ff-only -q
    else
        git clone -q --depth=1 "https://invent.kde.org/$repo.git" "$dir"
    fi
done

# Our blueprint, and no code signing: that is KDE's own service.
cat > override.ini <<INI
[GeneralSettings]
Blueprints/Locations = $SRC/packaging/craft
CodeSigning/Enabled = False
ContinuousIntegration/UpdateRepository = False
${JOBS:+Compile/Jobs = $JOBS}

[$TARGET]
Paths/DownloadDir = $WORK/downloads
INI

craftmaster() {
    python3.11 craftmaster/CraftMaster.py --config craft-ci/qt6/CraftConfig.ini \
        --config-override override.ini --targets "$TARGET" "$@"
}

src=(--options "darkmusic.srcDir=$SRC")
ffmpeg_blueprint=blueprints/craft-blueprints-kde/libs/ffmpeg/ffmpeg.py
# Undo the edit below before Craft updates its blueprints with git.
[[ -f "$ffmpeg_blueprint" ]] && git -C blueprints/craft-blueprints-kde checkout -- libs/ffmpeg/ffmpeg.py
craftmaster --setup
craftmaster -c -i --options virtual.ignored=True --update craft
# KDE's FFmpeg is configured with --enable-nonfree, though none of the parts
# that need it (fdk-aac, decklink, CUDA SDK...) is enabled; FFmpeg then calls
# itself "nonfree and unredistributable", which a GPL release cannot ship.
# Without the flag it is the same build, licensed GPL 3 or later.
sed -i '/"--enable-nonfree",/d' "$ffmpeg_blueprint"
if grep -q -- '--enable-nonfree' "$ffmpeg_blueprint"; then
    echo "The FFmpeg blueprint still enables nonfree: update $0" >&2
    exit 1
fi
craftmaster -c --install-deps darkmusic
# Built here, not taken from the cache, without nonfree (see above).
craftmaster -c -i --no-cache libs/ffmpeg
# -i: the source changes under an installed package; always rebuild it.
craftmaster -c "${src[@]}" -i --no-cache darkmusic
craftmaster -c -i --update linuxdeploy
craftmaster -c "${src[@]}" --package darkmusic

packageDir=$(craftmaster -c -q --get "packageDestinationDir()" virtual/base | tail -1)
appimage=$(ls -t "$packageDir"/*.AppImage | head -1)
version=$(sed -n 's/^project(DarkMusic VERSION \([0-9.]*\).*/\1/p' "$SRC/CMakeLists.txt")
mkdir -p "$OUT"
cp -v "$appimage" "$OUT/DarkMusic-$version-x86_64.AppImage"
