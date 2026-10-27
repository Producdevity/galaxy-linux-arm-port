add_library(petari_native_system STATIC "${CMAKE_CURRENT_LIST_DIR}/../src/platform/native_system.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../src/platform/native_nand_banner.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../src/platform/native_nand.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../src/platform/native_offline_nwc24.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../src/platform/native_lifecycle.cpp")
target_link_libraries(petari_native_system PUBLIC petari_headers petari_native_threads)
target_compile_options(petari_native_system PRIVATE -ffunction-sections -fdata-sections)
if(BUILD_TESTING)
    add_executable(petari_native_nand_async_test "${CMAKE_CURRENT_LIST_DIR}/../tests/platform/native_nand_async_tests.cpp")
    target_link_libraries(petari_native_nand_async_test PRIVATE petari_native_system)
    add_test(NAME petari_native_nand_async COMMAND petari_native_nand_async_test)
    set_tests_properties(petari_native_nand_async PROPERTIES TIMEOUT 30)
    add_executable(petari_native_nand_test "${CMAKE_CURRENT_LIST_DIR}/../tests/platform/native_nand_tests.cpp")
    target_link_libraries(petari_native_nand_test PRIVATE petari_native_system)
    add_test(NAME petari_native_nand COMMAND petari_native_nand_test)
    set_tests_properties(petari_native_nand PROPERTIES TIMEOUT 30)
    add_executable(petari_native_system_test "${CMAKE_CURRENT_LIST_DIR}/../tests/platform/native_system_tests.cpp")
    target_link_libraries(petari_native_system_test PRIVATE petari_native_system)
    add_test(NAME petari_native_system COMMAND petari_native_system_test)
endif()
