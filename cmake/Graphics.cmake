add_library(galaxy_gx_core STATIC
    "${CMAKE_CURRENT_LIST_DIR}/../src/graphics/gx_state.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../src/graphics/gx_decoder.cpp"
)
target_include_directories(galaxy_gx_core PUBLIC "${CMAKE_CURRENT_LIST_DIR}/../src")
target_compile_features(galaxy_gx_core PUBLIC cxx_std_17)
set_target_properties(galaxy_gx_core PROPERTIES CXX_EXTENSIONS OFF)

if(BUILD_TESTING)
    add_executable(galaxy_gx_core_tests "${CMAKE_CURRENT_LIST_DIR}/../tests/graphics/gx_core_tests.cpp")
    target_link_libraries(galaxy_gx_core_tests PRIVATE galaxy_gx_core)
    add_test(NAME galaxy_gx_core COMMAND galaxy_gx_core_tests)
endif()

add_library(galaxy_display_copy STATIC "${CMAKE_CURRENT_LIST_DIR}/../src/graphics/display_copy.cpp")
target_link_libraries(galaxy_display_copy PUBLIC galaxy_gx_core galaxy_efb_clear)

add_library(galaxy_texture_copy STATIC "${CMAKE_CURRENT_LIST_DIR}/../src/graphics/texture_copy.cpp")
target_link_libraries(galaxy_texture_copy PUBLIC galaxy_gx_core galaxy_efb_clear)
