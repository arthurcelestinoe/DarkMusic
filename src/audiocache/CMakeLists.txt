# Keeps the audio of recently played tracks on disk, recorded while it plays.
add_library(darkmusic_audiocache STATIC
    AudioCache.h
    AudioCache.cpp
    AudioProxy.h
    AudioProxy.cpp
    CachedAudioResolver.h
    CachedAudioResolver.cpp
)
target_include_directories(darkmusic_audiocache PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(darkmusic_audiocache PUBLIC darkmusic_core Qt6::Network)
