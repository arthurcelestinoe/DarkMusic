#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Arthur Celestino
# SPDX-License-Identifier: GPL-3.0-or-later

# Builds DarkMusic for Android (arm64) from this checkout and copies a
# debug-signed APK to build-android/. Run through `./dev.sh apk`.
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

# Debug signature only: fine for sideloading on your own devices, not for stores.
keystore="$OUT/debug.keystore"
if [[ ! -f "$keystore" ]]; then
    keytool -genkey -noprompt -keystore "$keystore" -keypass android -storepass android \
        -dname "CN=DarkMusic Debug, C=XY" -alias debug -keyalg RSA -keysize 2048 -validity 10000
fi
tools="$ANDROID_HOME/build-tools/$ANDROID_BUILD_TOOLS_REVISION"
signed="$OUT/darkmusic-arm64-debug.apk"
"$tools/zipalign" -p -f 4 "$apk" "$signed"
"$tools/apksigner" sign --ks "$keystore" --ks-pass pass:android --key-pass pass:android "$signed"

echo ">> APK: $signed"
