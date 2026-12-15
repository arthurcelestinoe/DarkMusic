#!/usr/bin/env bash
# DarkMusic development container (podman).
#
#   ./dev.sh image            build (or rebuild) the image
#   ./dev.sh shell            interactive shell in the container
#   ./dev.sh build            configure + build into ./build
#   ./dev.sh test             run the unit tests
#   ./dev.sh run <cmd...>     run any command, e.g. ./dev.sh run build/bin/darkmusic-cli search "daft punk"
#
# The project is mounted at the same path as on the host, so build/compile_commands.json
# stays valid for a host-side clangd/IDE. Wayland, PipeWire/Pulse and the GPU are passed
# through so the GUI and audio work from inside the container.
set -euo pipefail

IMAGE=localhost/darkmusic-dev:latest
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
    [[ -t 0 && -t 1 ]] && args+=(-it)

    podman run "${args[@]}" "$IMAGE" "$@"
}

cmd="${1:-shell}"
shift || true
case "$cmd" in
    image) image ;;
    shell) run bash ;;
    build) run bash -c 'cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_EXPORT_COMPILE_COMMANDS=ON && cmake --build build' ;;
    test)  run ctest --test-dir build --output-on-failure ;;
    run)   run "$@" ;;
    *) echo "uso: $0 {image|shell|build|test|run <cmd...>}" >&2; exit 1 ;;
esac
