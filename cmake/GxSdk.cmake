find_package(Threads REQUIRED)
add_library(galaxy_native_gx_sdk STATIC
    "${CMAKE_CURRENT_LIST_DIR}/../src/graphics/native_gx_sdk.cpp"
    "${PETARI_SOURCE_DIR}/src/RVL_SDK/gx/GXAttr.c")
target_link_libraries(galaxy_native_gx_sdk PUBLIC petari_headers galaxy_gx_core Threads::Threads)
target_compile_definitions(galaxy_native_gx_sdk PUBLIC GALAXY_NATIVE_GX=1)
target_compile_features(galaxy_native_gx_sdk PUBLIC cxx_std_17)
set_property(TARGET galaxy_native_gx_sdk PROPERTY C_STANDARD 11)

if(BUILD_TESTING)
    add_executable(galaxy_native_gx_sdk_tests
        "${CMAKE_CURRENT_LIST_DIR}/../tests/graphics/native_gx_sdk_tests.cpp"
        "${CMAKE_CURRENT_LIST_DIR}/../tests/graphics/native_gx_sdk_c_contract.c")
    target_link_libraries(galaxy_native_gx_sdk_tests PRIVATE galaxy_native_gx_sdk galaxy_gx_vertex)
    add_test(NAME galaxy_native_gx_sdk COMMAND galaxy_native_gx_sdk_tests)
    set_tests_properties(galaxy_native_gx_sdk PROPERTIES TIMEOUT 30)
endif()
