add_library(galaxy_gx_vertex STATIC "${CMAKE_CURRENT_LIST_DIR}/../src/graphics/gx_vertex.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../src/graphics/gx_vertex_stream.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../src/graphics/gx_line_point.cpp")
target_link_libraries(galaxy_gx_vertex PUBLIC galaxy_gx_core)
target_compile_features(galaxy_gx_vertex PUBLIC cxx_std_17)
set_target_properties(galaxy_gx_vertex PROPERTIES CXX_EXTENSIONS OFF)

if(BUILD_TESTING)
    add_executable(galaxy_gx_vertex_tests "${CMAKE_CURRENT_LIST_DIR}/../tests/graphics/gx_vertex_tests.cpp")
    target_link_libraries(galaxy_gx_vertex_tests PRIVATE galaxy_gx_vertex)
    add_test(NAME galaxy_gx_vertex COMMAND galaxy_gx_vertex_tests)
    add_executable(galaxy_gx_vertex_stream_tests "${CMAKE_CURRENT_LIST_DIR}/../tests/graphics/gx_vertex_stream_tests.cpp")
    target_link_libraries(galaxy_gx_vertex_stream_tests PRIVATE galaxy_gx_vertex)
    add_test(NAME galaxy_gx_vertex_stream COMMAND galaxy_gx_vertex_stream_tests)
    add_executable(galaxy_gx_line_point_tests "${CMAKE_CURRENT_LIST_DIR}/../tests/graphics/gx_line_point_tests.cpp")
    target_link_libraries(galaxy_gx_line_point_tests PRIVATE galaxy_gx_vertex)
    add_test(NAME galaxy_gx_line_point COMMAND galaxy_gx_line_point_tests)
endif()
