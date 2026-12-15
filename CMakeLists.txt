cmake_minimum_required(VERSION 3.22)

project(DarkMusic VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

option(DARKMUSIC_BUILD_CLI "Build the darkmusic-cli diagnostic tool" ON)
option(DARKMUSIC_BUILD_APP "Build the Kirigami application" ON)
option(DARKMUSIC_BUILD_TESTS "Build unit tests" ON)

set(QT_MIN_VERSION 6.6)
set(KF_MIN_VERSION 6.0)

# ECM is optional for now: when present we use the standard KDE settings,
# otherwise plain GNU install dirs. Either way the code is built with the
# same strict string-cast rules KDE uses, so both paths compile the same.
find_package(ECM ${KF_MIN_VERSION} NO_MODULE QUIET)
if(ECM_FOUND)
    list(APPEND CMAKE_MODULE_PATH ${ECM_MODULE_PATH})
    include(KDEInstallDirs)
    include(KDECMakeSettings)
    include(KDECompilerSettings NO_POLICY_SCOPE)
else()
    include(GNUInstallDirs)
    set(KDE_INSTALL_BINDIR ${CMAKE_INSTALL_BINDIR})
endif()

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

if(DARKMUSIC_BUILD_TESTS)
    find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Test)
    enable_testing()
    add_subdirectory(tests)
endif()
