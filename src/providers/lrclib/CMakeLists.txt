# SPDX-FileCopyrightText: 2026 Arthur Celestino
# SPDX-License-Identifier: GPL-3.0-or-later

# Lyrics from LRCLIB (lrclib.net), a free database of synced lyrics.
add_library(darkmusic_lrclib STATIC
    LrcLibParser.h
    LrcLibParser.cpp
    LrcLibProvider.h
    LrcLibProvider.cpp
)
target_include_directories(darkmusic_lrclib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../..)
target_link_libraries(darkmusic_lrclib PUBLIC darkmusic_core Qt6::Network)
