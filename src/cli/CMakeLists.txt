# SPDX-FileCopyrightText: 2026 Arthur Celestino
# SPDX-License-Identifier: GPL-3.0-or-later

add_executable(darkmusic-cli main.cpp)
target_link_libraries(darkmusic-cli PRIVATE darkmusic_innertube darkmusic_lrclib darkmusic_storage)
set_target_properties(darkmusic-cli PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
install(TARGETS darkmusic-cli DESTINATION ${KDE_INSTALL_BINDIR})
