# SPDX-FileCopyrightText: 2026 Arthur Celestino
# SPDX-License-Identifier: GPL-3.0-or-later

if(ANDROID)
    find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Quick QuickControls2 Svg)
    include(ECMAddAndroidApk)
else()
    find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Quick QuickControls2 Widgets)
endif()
find_package(KF6 ${KF_MIN_VERSION} REQUIRED COMPONENTS Kirigami I18n CoreAddons IconThemes)

# Modern QML module layout (:/qt/qml/...), which loadFromModule() expects.
qt_policy(SET QTP0001 NEW)
qt_policy(SET QTP0004 NEW)

add_executable(darkmusic
    main.cpp
    AppContext.h
    AppContext.cpp
    BackupManager.h
    BackupManager.cpp
    CatalogDetails.h
    CatalogDetails.cpp
    CatalogListModel.h
    CatalogListModel.cpp
    CatalogSearchModel.h
    CatalogSearchModel.cpp
    EnglishOnly.h
    EnglishOnly.cpp
    FilePicker.h
    FilePicker.cpp
    HomeModel.h
    HomeModel.cpp
    Files.h
    Files.cpp
    LyricsModel.h
    LyricsModel.cpp
    MediaControlsBridge.h
    MediaControlsBridge.cpp
    PlaylistListModel.h
    PlaylistListModel.cpp
    PlaylistManager.h
    PlaylistManager.cpp
    SearchModel.h
    SearchModel.cpp
    Settings.h
    Settings.cpp
    SingleInstance.h
    SingleInstance.cpp
    TrackListModel.h
    TrackListModel.cpp
)

qt_add_qml_module(darkmusic
    URI DarkMusic
    VERSION 1.0
    QML_FILES
        qml/AddToPlaylistDialog.qml
        qml/AlbumPage.qml
        qml/ArtistPage.qml
        qml/CatalogDelegate.qml
        qml/CatalogPlaylistPage.qml
        qml/CatalogShelf.qml
        qml/CollectionPage.qml
        qml/HomePage.qml
        qml/LibraryPage.qml
        qml/LibraryShelf.qml
        qml/LibraryTile.qml
        qml/LyricsView.qml
        qml/Main.qml
        qml/SearchPage.qml
        qml/SettingsPage.qml
        qml/AndroidFileDialogs.qml
        qml/NowPlayingPage.qml
        qml/PlayPauseButton.qml
        qml/PlayerBar.qml
        qml/PlaylistNameDialog.qml
        qml/PlaylistRow.qml
        qml/PlaylistsPage.qml
        qml/TrackDelegate.qml
        qml/TrackMenu.qml
        qml/TrackListPage.qml
)

# The logo of the About page: on Android there is no icon theme to find it in.
qt_add_resources(darkmusic app_logo
    PREFIX /darkmusic
    BASE ${CMAKE_SOURCE_DIR}/data
    FILES ${CMAKE_SOURCE_DIR}/data/darkmusic.svg
)

target_link_libraries(darkmusic PRIVATE
    darkmusic_audiocache
    darkmusic_innertube
    darkmusic_lrclib
    darkmusic_playback
    darkmusic_storage
    darkmusic_platform
    Qt6::Quick
    Qt6::QuickControls2
    KF6::I18n
    KF6::I18nQml
    KF6::CoreAddons
    KF6::IconThemes
)
if(ANDROID)
    # Kirigami resolves icons from the theme; on Android only the ones bundled
    # here exist. Keep this list in sync with the icon names used in qml/.
    kirigami_package_breeze_icons(ICONS
        go-home
        search
        starred-symbolic
        non-starred-symbolic
        view-history-symbolic
        view-media-album-cover
        view-media-artist
        view-media-playlist
        view-media-chart
        folder-library-symbolic
        dialog-error
        media-playlist-append
        overflow-menu
        list-add
        list-remove
        edit-rename
        edit-delete
        edit-clear-history
        dialog-cancel
        dialog-close
        media-playback-start
        media-playback-pause
        media-playback-stop
        media-skip-backward
        media-skip-forward
        media-playlist-shuffle
        media-playlist-repeat-song
        go-down-symbolic
        view-media-playlist-symbolic
        edit-undo
        application-menu
        go-previous
        go-next
        edit-clear
        open-menu-symbolic
        sidebar-collapse
        sidebar-expand
        view-refresh
        document-save
        view-sort
        download
        view-media-lyrics
        handle-sort
        settings-configure
        help-about
        globe
        tools-report-bug-symbolic
        open-link-symbolic
        applications-development-symbolic
        mail-sent
        arrow-up
        arrow-down
        document-export
        document-import
    )
    # The manifest carries the app id and version: generate it, then hand the
    # generated directory (manifest + resources) to androiddeployqt.
    # Android only installs a higher version code over an older one: derive it
    # from the version (0.1.0 -> 1000, 1.2.3 -> 1002003), so a release raises it.
    math(EXPR DARKMUSIC_VERSION_CODE "${PROJECT_VERSION_MAJOR} * 1000000 + ${PROJECT_VERSION_MINOR} * 1000 + ${PROJECT_VERSION_PATCH}")
    set(android_dir ${CMAKE_BINARY_DIR}/android)
    configure_file(${CMAKE_SOURCE_DIR}/android/AndroidManifest.xml.in ${android_dir}/AndroidManifest.xml @ONLY)
    file(COPY ${CMAKE_SOURCE_DIR}/android/res ${CMAKE_SOURCE_DIR}/android/src DESTINATION ${android_dir})
    ecm_add_android_apk(darkmusic ANDROID_DIR ${android_dir})
else()
    # QApplication is needed on desktop for the qqc2-desktop-style theme.
    target_link_libraries(darkmusic PRIVATE Qt6::Widgets)
endif()

target_compile_definitions(darkmusic PRIVATE DARKMUSIC_APP_ID="${DARKMUSIC_APP_ID}" DARKMUSIC_VERSION="${PROJECT_VERSION}")
set_target_properties(darkmusic PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
install(TARGETS darkmusic DESTINATION ${KDE_INSTALL_BINDIR})
