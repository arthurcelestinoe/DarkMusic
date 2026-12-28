#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Arthur Celestino
# SPDX-License-Identifier: GPL-3.0-or-later

# Builds DarkMusic for Android (arm64) from this checkout into build-android/:
# DarkMusic-<version>-arm64-unsigned.apk, for sign-apk.sh to sign with the
# release key, and darkmusic-arm64-debug.apk, signed with a debug key to try on
# your own devices. Run through `./dev.sh apk`, or by CI. The release key is
# never given to this script: see sign-apk.sh.
set -euo pipefail

CRAFT_ROOT=/home/user/CraftRoot
OUT="$DARKMUSIC_SRC/build-android"

set +u
source "$CRAFT_ROOT/craft/craftenv.sh"
set -u

opts=(--options "darkmusic.srcDir=$DARKMUSIC_SRC")

echo ">> Building"
# -i: Craft would otherwise call the already-installed package "up to date" and
# skip compile and install; the source changes under it, so always redo them.
craft "${opts[@]}" -i darkmusic
echo ">> Packaging"
rm -f "$CRAFT_ROOT"/tmp/darkmusic*.apk
craft "${opts[@]}" --package darkmusic

apk=$(ls -t "$CRAFT_ROOT"/tmp/darkmusic*.apk | head -1)
mkdir -p "$OUT"

tools="$ANDROID_HOME/build-tools/$ANDROID_BUILD_TOOLS_REVISION"
version=$(sed -n 's/^project(DarkMusic VERSION \([0-9.]*\).*/\1/p' "$DARKMUSIC_SRC/CMakeLists.txt")

cp "$apk" "$OUT/DarkMusic-$version-arm64-unsigned.apk"

# Debug signature: fine for sideloading on your own devices, not for release.
keystore="$OUT/debug.keystore"
if [[ ! -f "$keystore" ]]; then
    keytool -genkey -noprompt -keystore "$keystore" -keypass android -storepass android \
        -dname "CN=DarkMusic Debug, C=XY" -alias debug -keyalg RSA -keysize 2048 -validity 10000
fi
signed="$OUT/darkmusic-arm64-debug.apk"
"$tools/zipalign" -p -f 4 "$apk" "$signed"
"$tools/apksigner" sign --ks "$keystore" --ks-pass pass:android --key-pass pass:android "$signed"
"$tools/apksigner" verify "$signed"

echo ">> APK: $signed"
