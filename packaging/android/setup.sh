#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Arthur Celestino
# SPDX-License-Identifier: GPL-3.0-or-later

# One-time setup of the Android toolchain, run inside KDE's android CI image
# by `./dev.sh android-setup`. Everything lands in the darkmusic-craft volume.
set -euo pipefail

CRAFT_ROOT=/home/user/CraftRoot
BLUEPRINTS="$DARKMUSIC_SRC/packaging/craft"

if [[ ! -f "$CRAFT_ROOT/craft/craftenv.sh" ]]; then
    echo ">> Bootstrapping Craft (android-clang-arm64, MinSizeRel)"
    curl -sSfL -o /tmp/CraftBootstrap.py https://invent.kde.org/packaging/craft/-/raw/master/setup/CraftBootstrap.py
    python3 /tmp/CraftBootstrap.py --prefix "$CRAFT_ROOT" --use-defaults
fi

# craftenv.sh reads unset variables: relax -u while sourcing it.
set +u
source "$CRAFT_ROOT/craft/craftenv.sh"
set -u

# Make Craft also look for blueprints in this checkout (packaging/craft).
SETTINGS="$CRAFT_ROOT/etc/CraftSettings.ini"
if ! grep -q "^Locations = $BLUEPRINTS" "$SETTINGS"; then
    echo ">> Registering DarkMusic blueprints from $BLUEPRINTS"
    sed -i "s|^#Locations = .*|Locations = $BLUEPRINTS|" "$SETTINGS"
fi

echo ">> Installing dependencies (from KDE's binary cache where available)"
craft --install-deps darkmusic
echo ">> Done"
