# SPDX-FileCopyrightText: 2026 Arthur Celestino
# SPDX-License-Identifier: GPL-3.0-or-later

cmake_minimum_required(VERSION 3.22)

project(DarkMusic VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

# The CLI and the tests are host tools: no point in cross-compiling them.
if(ANDROID)
    set(_host_tools OFF)
else()
    set(_host_tools ON)
endif()
option(DARKMUSIC_BUILD_CLI "Build the darkmusic-cli diagnostic tool" ${_host_tools})
option(DARKMUSIC_BUILD_APP "Build the Kirigami application" ON)
option(DARKMUSIC_BUILD_TESTS "Build unit tests" ${_host_tools})

# Reverse-DNS application id: .desktop/metainfo/icon names and the Android
# package name (which can never change once published). Set it here only.
set(DARKMUSIC_APP_ID "io.github.arthurcelestinoe.DarkMusic" CACHE STRING "Application id")

# 6.9: SafeArea, which keeps the UI clear of the Android system bars.
set(QT_MIN_VERSION 6.9)
set(KF_MIN_VERSION 6.0)

find_package(ECM ${KF_MIN_VERSION} REQUIRED NO_MODULE)
list(APPEND CMAKE_MODULE_PATH ${ECM_MODULE_PATH})
include(KDEInstallDirs)
include(KDECMakeSettings)
include(KDECompilerSettings NO_POLICY_SCOPE)

add_compile_definitions(
    QT_NO_CAST_FROM_ASCII
    QT_NO_CAST_TO_ASCII
    QT_NO_CAST_FROM_BYTEARRAY
    QT_NO_URL_CAST_FROM_STRING
    QT_USE_QSTRINGBUILDER
    QT_NO_KEYWORDS
)

find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Core Network)

add_subdirectory(src)
add_subdirectory(data)

if(DARKMUSIC_BUILD_TESTS)
    find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Test)
    enable_testing()
    add_subdirectory(tests)
endif()
