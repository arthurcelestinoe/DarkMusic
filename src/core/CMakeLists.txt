# Domain layer: plain data types and the interfaces the rest of the app
# depends on. Qt Core only: no network, no GUI, no platform code.
add_library(darkmusic_core STATIC
    Error.h
    Track.h
    StreamManifest.h
    StreamManifest.cpp
    StreamResolver.h
    MusicProvider.h
)
target_include_directories(darkmusic_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(darkmusic_core PUBLIC Qt6::Core)
