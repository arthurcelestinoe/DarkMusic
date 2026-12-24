# SPDX-FileCopyrightText: 2026 Arthur Celestino
# SPDX-License-Identifier: GPL-3.0-or-later

add_subdirectory(core)
add_subdirectory(providers/innertube)
add_subdirectory(providers/lrclib)
add_subdirectory(storage)
add_subdirectory(audiocache)

if(DARKMUSIC_BUILD_CLI)
    add_subdirectory(cli)
endif()

if(DARKMUSIC_BUILD_APP)
    add_subdirectory(playback)
    add_subdirectory(platform)
    add_subdirectory(app)
endif()
