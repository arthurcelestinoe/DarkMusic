add_executable(innertube_test innertube_test.cpp)
target_link_libraries(innertube_test PRIVATE darkmusic_innertube Qt6::Test)
add_test(NAME innertube_test COMMAND innertube_test)

add_executable(core_test core_test.cpp)
target_link_libraries(core_test PRIVATE darkmusic_core Qt6::Test)
add_test(NAME core_test COMMAND core_test)

add_executable(storage_test storage_test.cpp)
target_link_libraries(storage_test PRIVATE darkmusic_storage Qt6::Test)
add_test(NAME storage_test COMMAND storage_test)

find_package(KF6 ${KF_MIN_VERSION} REQUIRED COMPONENTS ColorScheme Config)
add_executable(platform_test platform_test.cpp)
target_link_libraries(platform_test PRIVATE darkmusic_platform KF6::ColorScheme KF6::ConfigCore Qt6::Test)
add_test(NAME platform_test COMMAND platform_test)
