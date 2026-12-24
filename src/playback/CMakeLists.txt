# SPDX-FileCopyrightText: 2026 Arthur Celestino
# SPDX-License-Identifier: GPL-3.0-or-later

# Playback: queue + QMediaPlayer (FFmpeg backend on Linux and Android).
find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Multimedia)

add_library(darkmusic_playback STATIC
    Player.h
    Player.cpp
)
target_include_directories(darkmusic_playback PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(darkmusic_playback PUBLIC darkmusic_core Qt6::Multimedia)
