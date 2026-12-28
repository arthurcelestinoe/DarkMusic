#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Arthur Celestino
# SPDX-License-Identifier: GPL-3.0-or-later

# Signs an APK from build-apk.sh with the release key: sign-apk.sh <in> <out>.
# Kept apart from the build, so that the key and its passwords meet nothing but
# zipalign and apksigner, never Craft, Gradle or what they download: in CI a job
# of its own, locally `./dev.sh sign-apk`, in a container without network.
#
# DARKMUSIC_KEYSTORE is the keystore's path; DARKMUSIC_KEYSTORE_PASSWORD,
# DARKMUSIC_KEY_ALIAS and DARKMUSIC_KEY_PASSWORD come from the environment, and
# the passwords never reach a command line. ANDROID_BUILD_TOOLS overrides
# where zipalign and apksigner are.
set -euo pipefail

in=$1
out=$2
: "${DARKMUSIC_KEYSTORE:?the release keystore}" "${DARKMUSIC_KEY_ALIAS:?its key alias}"
: "${DARKMUSIC_KEYSTORE_PASSWORD:?}" "${DARKMUSIC_KEY_PASSWORD:?}"
tools=${ANDROID_BUILD_TOOLS:-$ANDROID_HOME/build-tools/$ANDROID_BUILD_TOOLS_REVISION}

"$tools/zipalign" -p -f 4 "$in" "$out"
"$tools/apksigner" sign --ks "$DARKMUSIC_KEYSTORE" \
    --ks-pass env:DARKMUSIC_KEYSTORE_PASSWORD \
    --ks-key-alias "$DARKMUSIC_KEY_ALIAS" \
    --key-pass env:DARKMUSIC_KEY_PASSWORD "$out"
"$tools/apksigner" verify "$out"
echo ">> Signed: $out"
