add_executable(innertube_test innertube_test.cpp)
target_link_libraries(innertube_test PRIVATE darkmusic_innertube Qt6::Test)
add_test(NAME innertube_test COMMAND innertube_test)
