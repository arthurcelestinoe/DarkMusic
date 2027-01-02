# SPDX-FileCopyrightText: 2026 Arthur Celestino
# SPDX-License-Identifier: GPL-3.0-or-later

# Platform integration that QML/Kirigami cannot do on its own.
find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Gui Network)
find_package(KF6 ${KF_MIN_VERSION} REQUIRED COMPONENTS ColorScheme Config)

add_library(darkmusic_platform STATIC
    ColorSchemeWriter.h
    ColorSchemeWriter.cpp
    NetworkMonitor.h
    NetworkMonitor.cpp
    SystemTheme.h
    SystemTheme.cpp
)
if(ANDROID)
    target_sources(darkmusic_platform PRIVATE MaterialYou_android.cpp AndroidMediaControls.h AndroidMediaControls.cpp)
else()
    find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS DBus)
    target_sources(darkmusic_platform PRIVATE Portal_linux.cpp MprisMediaControls.h MprisMediaControls.cpp)
    target_link_libraries(darkmusic_platform PRIVATE Qt6::DBus)
endif()
target_include_directories(darkmusic_platform PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(darkmusic_platform PUBLIC darkmusic_core Qt6::Gui Qt6::Network PRIVATE KF6::ColorScheme KF6::ConfigCore)
