add_subdirectory(core)
add_subdirectory(providers/innertube)

if(DARKMUSIC_BUILD_CLI)
    add_subdirectory(cli)
endif()

if(DARKMUSIC_BUILD_APP)
    add_subdirectory(playback)
    add_subdirectory(app)
endif()
