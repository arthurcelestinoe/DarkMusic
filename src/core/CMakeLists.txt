# SPDX-FileCopyrightText: 2026 Arthur Celestino
# SPDX-License-Identifier: GPL-3.0-or-later

# Domain layer: plain data types, the interfaces the rest of the app depends
# on, and backend-independent logic. Qt Core only: no network, SQL, GUI or
# platform code.
add_library(darkmusic_core STATIC
    Error.h
    Track.h
    Catalog.h
    StreamManifest.h
    StreamManifest.cpp
    StreamResolver.h
    MusicProvider.h
    MediaControls.h
    KeyValueStore.h
    StreamCacheStore.h
    CachingStreamResolver.h
    CachingStreamResolver.cpp
    Library.h
    Lyrics.h
    Lyrics.cpp
    OfflineTracks.h
    Playlist.h
    PlaylistFile.h
    PlaylistFile.cpp
    Backup.h
    BackupFile.h
    BackupFile.cpp
    HomeFeed.h
    HomeFeed.cpp
    PlayQueue.h
    PlayQueue.cpp
)
target_include_directories(darkmusic_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(darkmusic_core PUBLIC Qt6::Core)
