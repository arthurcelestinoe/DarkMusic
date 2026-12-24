#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Arthur Celestino
# SPDX-License-Identifier: GPL-3.0-or-later

# DarkMusic development container (podman).
#
#   ./dev.sh image            build (or rebuild) the image
#   ./dev.sh shell            interactive shell in the container
#   ./dev.sh build            configure + build into ./build
#   ./dev.sh test             run the unit tests
#   ./dev.sh run <cmd...>     run any command, e.g. ./dev.sh run build/bin/darkmusic-cli search "daft punk"
#
# Android (KDE's CI image + Craft; Qt/KF for Android live in the podman volume
# "darkmusic-craft", so the host stays clean):
#   ./dev.sh android-setup    one-time Craft bootstrap and dependency build
#   ./dev.sh apk              build the APK into build-android/
#   ./dev.sh android-shell    shell with the Craft environment loaded
#
# The project is mounted at the same path as on the host, so build/compile_commands.json
# stays valid for a host-side clangd/IDE. Wayland, PipeWire/Pulse and the GPU are passed
# through so the GUI and audio work from inside the container.
set -euo pipefail

IMAGE=localhost/darkmusic-dev:latest
ANDROID_IMAGE=invent-registry.kde.org/sysadmin/ci-images/android-qt611:latest
CRAFT_VOLUME=darkmusic-craft
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

image() {
    podman build -t "$IMAGE" -f "$ROOT/container/Containerfile" "$ROOT/container"
}

run() {
    podman image exists "$IMAGE" || image

    local args=(
        --rm --init
        --userns=keep-id
        --security-opt label=disable
        -v "$ROOT:$ROOT" -w "$ROOT"
        --tmpfs /tmp/runtime:rw,mode=0700,U
        -e XDG_RUNTIME_DIR=/tmp/runtime
        -e QT_FORCE_STDERR_LOGGING=1
        -e XDG_CACHE_HOME="$ROOT/build/cache"
        -e XDG_DATA_HOME="$ROOT/build/xdg-data"
        -e TERM="${TERM:-xterm-256color}"
    )

    local rt="${XDG_RUNTIME_DIR:-/run/user/$(id -u)}"
    if [[ -n "${WAYLAND_DISPLAY:-}" && -S "$rt/$WAYLAND_DISPLAY" ]]; then
        args+=(-v "$rt/$WAYLAND_DISPLAY:/tmp/runtime/$WAYLAND_DISPLAY" -e WAYLAND_DISPLAY)
    fi
    if [[ -n "${DISPLAY:-}" && -d /tmp/.X11-unix ]]; then
        args+=(-v /tmp/.X11-unix:/tmp/.X11-unix:ro -e DISPLAY)
    fi
    [[ -S "$rt/pipewire-0" ]] && args+=(-v "$rt/pipewire-0:/tmp/runtime/pipewire-0")
    [[ -S "$rt/pulse/native" ]] && args+=(-v "$rt/pulse/native:/tmp/runtime/pulse/native" -e PULSE_SERVER=unix:/tmp/runtime/pulse/native)
    [[ -d /dev/dri ]] && args+=(--device /dev/dri)

    # Mirror the host's Qt theming (read-only) so the app looks like it would
    # installed on this desktop: platform theme, qt6ct palette, KDE colors, and
    # the session bus for the XDG portal's dark/light preference.
    [[ -n "${QT_QPA_PLATFORMTHEME:-}" ]] && args+=(-e QT_QPA_PLATFORMTHEME)
    # Same paths as on the host: qt6ct.conf refers to its palette by absolute path.
    [[ -d "$HOME/.config/qt6ct" ]] && args+=(-v "$HOME/.config/qt6ct:$HOME/.config/qt6ct:ro")
    [[ -f "$HOME/.config/kdeglobals" ]] && args+=(-v "$HOME/.config/kdeglobals:$HOME/.config/kdeglobals:ro")
    [[ -S "$rt/bus" ]] && args+=(-v "$rt/bus:/tmp/runtime/bus" -e DBUS_SESSION_BUS_ADDRESS=unix:path=/tmp/runtime/bus)
    args+=(-e XDG_CONFIG_HOME="$HOME/.config")
    [[ -t 0 && -t 1 ]] && args+=(-it)

    podman run "${args[@]}" "$IMAGE" "$@"
}

android() {
    local args=(
        --rm --init
        --userns=keep-id
        --security-opt label=disable
        -v "$CRAFT_VOLUME:/home/user/CraftRoot"
        -v "$ROOT:$ROOT" -w "$ROOT"
        -e DARKMUSIC_SRC="$ROOT"
    )
    [[ -t 0 && -t 1 ]] && args+=(-it)
    podman run "${args[@]}" "$ANDROID_IMAGE" "$@"
}

cmd="${1:-shell}"
shift || true
case "$cmd" in
    image) image ;;
    shell) run bash ;;
    build) run bash -c 'cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_EXPORT_COMPILE_COMMANDS=ON && cmake --build build' ;;
    test)  run ctest --test-dir build --output-on-failure ;;
    run)   run "$@" ;;
    android-setup) android bash "$ROOT/packaging/android/setup.sh" ;;
    apk)           android bash "$ROOT/packaging/android/build-apk.sh" ;;
    android-shell) android bash --rcfile "$ROOT/packaging/android/craftrc" ;;
    *) echo "uso: $0 {image|shell|build|test|run <cmd...>|android-setup|apk|android-shell}" >&2; exit 1 ;;
esac
