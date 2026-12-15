find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Quick QuickControls2 Widgets)
find_package(KF6 ${KF_MIN_VERSION} REQUIRED COMPONENTS Kirigami I18n CoreAddons)

# Modern QML module layout (:/qt/qml/...), which loadFromModule() expects.
qt_policy(SET QTP0001 NEW)
qt_policy(SET QTP0004 NEW)

add_executable(darkmusic
    main.cpp
    AppContext.h
    AppContext.cpp
    SearchModel.h
    SearchModel.cpp
)

qt_add_qml_module(darkmusic
    URI org.kde.darkmusic
    VERSION 1.0
    QML_FILES
        qml/Main.qml
        qml/SearchPage.qml
        qml/PlayerBar.qml
)

target_link_libraries(darkmusic PRIVATE
    darkmusic_innertube
    darkmusic_playback
    Qt6::Quick
    Qt6::QuickControls2
    KF6::I18n
    KF6::I18nQml
    KF6::CoreAddons
)
if(NOT ANDROID)
    # QApplication is needed on desktop for the qqc2-desktop-style theme.
    target_link_libraries(darkmusic PRIVATE Qt6::Widgets)
endif()

set_target_properties(darkmusic PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
install(TARGETS darkmusic DESTINATION ${KDE_INSTALL_BINDIR})
