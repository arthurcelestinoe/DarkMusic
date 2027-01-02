# SPDX-FileCopyrightText: 2026 Arthur Celestino
# SPDX-License-Identifier: GPL-3.0-or-later

add_executable(innertube_test innertube_test.cpp)
target_link_libraries(innertube_test PRIVATE darkmusic_innertube Qt6::Test)

add_executable(lrclib_test lrclib_test.cpp)
target_link_libraries(lrclib_test PRIVATE darkmusic_lrclib Qt6::Test)
add_test(NAME lrclib_test COMMAND lrclib_test)
add_test(NAME innertube_test COMMAND innertube_test)

add_executable(core_test core_test.cpp)
target_link_libraries(core_test PRIVATE darkmusic_core Qt6::Test)
add_test(NAME core_test COMMAND core_test)

add_executable(storage_test storage_test.cpp)
target_link_libraries(storage_test PRIVATE darkmusic_storage Qt6::Test)
add_test(NAME storage_test COMMAND storage_test)

# KF6 ColorScheme links to Qt6::Gui, and not every distribution's KF6 finds it.
find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Gui)
find_package(KF6 ${KF_MIN_VERSION} REQUIRED COMPONENTS ColorScheme Config CoreAddons)
add_executable(platform_test platform_test.cpp)
find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS DBus)
target_link_libraries(platform_test PRIVATE darkmusic_platform KF6::ColorScheme KF6::ConfigCore Qt6::DBus Qt6::Test)
add_test(NAME platform_test COMMAND platform_test)

# The app is an executable, so its testable classes are compiled in again.
find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Qml)
add_executable(app_test app_test.cpp
    ${CMAKE_SOURCE_DIR}/src/app/AppContext.cpp
    ${CMAKE_SOURCE_DIR}/src/app/CatalogDetails.cpp
    ${CMAKE_SOURCE_DIR}/src/app/CatalogListModel.cpp
    ${CMAKE_SOURCE_DIR}/src/app/CatalogSearchModel.cpp
    ${CMAKE_SOURCE_DIR}/src/app/EnglishOnly.cpp
    ${CMAKE_SOURCE_DIR}/src/app/HomeModel.cpp
    ${CMAKE_SOURCE_DIR}/src/app/LyricsModel.cpp
    ${CMAKE_SOURCE_DIR}/src/app/MediaControlsBridge.cpp
    ${CMAKE_SOURCE_DIR}/src/app/PlaylistListModel.cpp
    ${CMAKE_SOURCE_DIR}/src/app/PlaylistManager.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SearchModel.cpp
    ${CMAKE_SOURCE_DIR}/src/app/Settings.cpp
    ${CMAKE_SOURCE_DIR}/src/app/BackupManager.cpp
    ${CMAKE_SOURCE_DIR}/src/app/Files.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SingleInstance.cpp
    ${CMAKE_SOURCE_DIR}/src/app/TrackListModel.cpp
)
target_include_directories(app_test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(app_test PRIVATE darkmusic_storage darkmusic_playback KF6::CoreAddons Qt6::Gui Qt6::Network Qt6::Qml Qt6::Test)
add_test(NAME app_test COMMAND app_test)

add_executable(playback_test playback_test.cpp)
target_link_libraries(playback_test PRIVATE darkmusic_playback Qt6::Test)
add_test(NAME playback_test COMMAND playback_test)

add_executable(audiocache_test audiocache_test.cpp)
target_link_libraries(audiocache_test PRIVATE darkmusic_audiocache darkmusic_playback Qt6::Test)
add_test(NAME audiocache_test COMMAND audiocache_test)
