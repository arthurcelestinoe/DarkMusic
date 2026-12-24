# SPDX-FileCopyrightText: 2026 Arthur Celestino
# SPDX-License-Identifier: GPL-3.0-or-later

# Desktop integration files, named after DARKMUSIC_APP_ID.
configure_file(app.desktop.in ${DARKMUSIC_APP_ID}.desktop @ONLY)
configure_file(app.metainfo.xml.in ${DARKMUSIC_APP_ID}.metainfo.xml @ONLY)

if(ANDROID)
    # Craft reads the metainfo to generate store metadata.
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/${DARKMUSIC_APP_ID}.metainfo.xml DESTINATION ${KDE_INSTALL_METAINFODIR})
    return()
endif()

install(FILES ${CMAKE_CURRENT_BINARY_DIR}/${DARKMUSIC_APP_ID}.desktop DESTINATION ${KDE_INSTALL_APPDIR})
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/${DARKMUSIC_APP_ID}.metainfo.xml DESTINATION ${KDE_INSTALL_METAINFODIR})
install(FILES darkmusic.svg DESTINATION ${KDE_INSTALL_FULL_ICONDIR}/hicolor/scalable/apps RENAME ${DARKMUSIC_APP_ID}.svg)
