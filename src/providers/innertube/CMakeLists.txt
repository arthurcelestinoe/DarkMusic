# SPDX-FileCopyrightText: 2026 Arthur Celestino
# SPDX-License-Identifier: GPL-3.0-or-later

# YouTube / YouTube Music backend over the InnerTube API.
# Implements the core interfaces; nothing outside this folder knows about YouTube.
add_library(darkmusic_innertube STATIC
    CatalogParser.h
    CatalogParser.cpp
    ClientProfile.h
    ClientProfile.cpp
    Http.h
    Http.cpp
    JsonPath.h
    JsonPath.cpp
    PlayerResponse.h
    PlayerResponse.cpp
    SearchParser.h
    SearchParser.cpp
    InnerTubeStreamResolver.h
    InnerTubeStreamResolver.cpp
    VisitorData.h
    VisitorData.cpp
    YTMusicProvider.h
    YTMusicProvider.cpp
)
qt_add_resources(darkmusic_innertube innertube_data
    PREFIX /darkmusic/innertube
    FILES clients.json
)
target_include_directories(darkmusic_innertube PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../..)
target_link_libraries(darkmusic_innertube PUBLIC darkmusic_core Qt6::Network)
