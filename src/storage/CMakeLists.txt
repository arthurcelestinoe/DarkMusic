# SPDX-FileCopyrightText: 2026 Arthur Celestino
# SPDX-License-Identifier: GPL-3.0-or-later

# Local persistence in SQLite. Implements the core storage interfaces.
find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Sql)

add_library(darkmusic_storage STATIC
    Database.h
    Database.cpp
    SqliteKeyValueStore.h
    SqliteKeyValueStore.cpp
    SqliteStreamCache.h
    SqliteStreamCache.cpp
    SqliteLibrary.h
    SqliteLibrary.cpp
)
target_include_directories(darkmusic_storage PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(darkmusic_storage PUBLIC darkmusic_core Qt6::Sql)
