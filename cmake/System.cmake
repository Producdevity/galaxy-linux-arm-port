add_library(petari_native_system STATIC "${CMAKE_CURRENT_LIST_DIR}/../src/platform/native_system.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../src/platform/native_nand_banner.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../src/platform/native_offline_nwc24.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../src/platform/native_lifecycle.cpp")
target_link_libraries(petari_native_system PUBLIC petari_headers)
target_compile_options(petari_native_system PRIVATE -ffunction-sections -fdata-sections)
if(BUILD_TESTING)
    add_executable(petari_native_system_test "${CMAKE_CURRENT_LIST_DIR}/../tests/platform/native_system_tests.cpp")
    target_link_libraries(petari_native_system_test PRIVATE petari_native_system)
    add_test(NAME petari_native_system COMMAND petari_native_system_test)
endif()
