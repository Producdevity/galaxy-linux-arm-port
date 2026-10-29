add_library(galaxy_gx_draw STATIC "${CMAKE_CURRENT_LIST_DIR}/../src/graphics/gx_draw.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../src/graphics/gx_indirect.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../src/graphics/gx_sampling.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../src/graphics/gx_direct.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../src/graphics/gx_fast_shader.cpp")
target_link_libraries(galaxy_gx_draw PUBLIC galaxy_gx_vertex galaxy_gx_transform galaxy_gx_tev galaxy_gx_texture galaxy_gx_raster galaxy_gx_pixel)
if(BUILD_TESTING)
    add_executable(galaxy_gx_draw_tests "${CMAKE_CURRENT_LIST_DIR}/../tests/graphics/gx_draw_tests.cpp")
    target_link_libraries(galaxy_gx_draw_tests PRIVATE galaxy_gx_draw)
    add_test(NAME galaxy_gx_draw COMMAND galaxy_gx_draw_tests)
endif()
