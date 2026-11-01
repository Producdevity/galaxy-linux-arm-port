option(GALAXY_GLES "Build the GLES3.1 renderer" OFF)
if(GALAXY_GLES OR BUILD_TESTING)
    find_path(GLES_INCLUDE_DIR GLES3/gl31.h)
endif()
if(GALAXY_GLES)
    if(NOT GLES_INCLUDE_DIR)
        message(FATAL_ERROR "GLES3.1 headers are required")
    endif()
    find_library(GLES_LIBRARY GLESv2 REQUIRED)
    find_package(Threads REQUIRED)
    add_library(galaxy_gles_renderer STATIC "${CMAKE_CURRENT_LIST_DIR}/../src/graphics/gles_renderer.cpp"
        "${CMAKE_CURRENT_LIST_DIR}/../src/graphics/gles_direct.cpp"
        "${CMAKE_CURRENT_LIST_DIR}/../src/graphics/gles_program_builder.cpp"
        "${CMAKE_CURRENT_LIST_DIR}/../src/graphics/gles_program_cache.cpp"
        "${CMAKE_CURRENT_LIST_DIR}/../src/graphics/program_list.cpp")
    target_include_directories(galaxy_gles_renderer PRIVATE "${GLES_INCLUDE_DIR}")
    target_link_libraries(galaxy_gles_renderer PUBLIC galaxy_gx_draw galaxy_efb_clear galaxy_display_copy galaxy_texture_copy "${GLES_LIBRARY}" Threads::Threads ${CMAKE_DL_LIBS})
endif()
if(BUILD_TESTING AND GLES_INCLUDE_DIR)
    find_package(Threads REQUIRED)
    add_executable(galaxy_gles_renderer_tests
        "${CMAKE_CURRENT_LIST_DIR}/../tests/graphics/gles_renderer_tests.cpp"
        "${CMAKE_CURRENT_LIST_DIR}/../tests/graphics/gles_fake.cpp"
        "${CMAKE_CURRENT_LIST_DIR}/../src/graphics/gles_renderer.cpp"
        "${CMAKE_CURRENT_LIST_DIR}/../src/graphics/gles_direct.cpp"
        "${CMAKE_CURRENT_LIST_DIR}/../src/graphics/gles_program_builder.cpp"
        "${CMAKE_CURRENT_LIST_DIR}/../src/graphics/gles_program_cache.cpp"
        "${CMAKE_CURRENT_LIST_DIR}/../src/graphics/program_list.cpp")
    target_include_directories(galaxy_gles_renderer_tests PRIVATE "${GLES_INCLUDE_DIR}")
    target_link_libraries(galaxy_gles_renderer_tests PRIVATE galaxy_gx_draw galaxy_efb_clear galaxy_display_copy galaxy_texture_copy Threads::Threads ${CMAKE_DL_LIBS})
    add_test(NAME galaxy_gles_renderer_boundary COMMAND galaxy_gles_renderer_tests)
    add_executable(galaxy_gles_program_cache_tests
        "${CMAKE_CURRENT_LIST_DIR}/../tests/graphics/gles_program_cache_tests.cpp"
        "${CMAKE_CURRENT_LIST_DIR}/../tests/graphics/gles_fake.cpp"
        "${CMAKE_CURRENT_LIST_DIR}/../src/graphics/gles_program_cache.cpp"
        "${CMAKE_CURRENT_LIST_DIR}/../src/graphics/program_list.cpp")
    target_include_directories(galaxy_gles_program_cache_tests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../src" "${GLES_INCLUDE_DIR}")
    target_link_libraries(galaxy_gles_program_cache_tests PRIVATE galaxy_gx_draw)
    add_test(NAME galaxy_gles_program_cache COMMAND galaxy_gles_program_cache_tests)
endif()
