set(galaxy_setup_generated "${CMAKE_BINARY_DIR}/generated")
set(galaxy_setup_contract "${galaxy_setup_generated}/setup/embedded_contract.hpp")
add_custom_command(OUTPUT "${galaxy_setup_contract}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${galaxy_setup_generated}/setup"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/extract_embedded_assets.py" --emit-header "${galaxy_setup_contract}"
    DEPENDS "${CMAKE_SOURCE_DIR}/tools/extract_embedded_assets.py" "${CMAKE_SOURCE_DIR}/third_party/petari.lock.json"
        "${CMAKE_SOURCE_DIR}/third_party/petari/config/RMGE01/config.yml"
        "${CMAKE_SOURCE_DIR}/third_party/petari/config/RMGE01/symbols.txt"
        "${CMAKE_SOURCE_DIR}/third_party/petari/config/RMGP01/config.yml"
        "${CMAKE_SOURCE_DIR}/third_party/petari/config/RMGP01/symbols.txt"
    VERBATIM)
add_library(galaxy_setup STATIC
    "${CMAKE_CURRENT_LIST_DIR}/../src/setup/sha1.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../src/setup/wia.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../src/setup/prepare.cpp"
    "${galaxy_setup_contract}")
target_include_directories(galaxy_setup PUBLIC "${CMAKE_CURRENT_LIST_DIR}/../src" "${galaxy_setup_generated}")
target_link_libraries(galaxy_setup PUBLIC galaxy_disc)

# RVZ groups are Zstandard frames: the pinned decoder is linked statically, since
# firmware such as spruce on the Miyoo Flip ships no libzstd.
set(galaxy_zstd "${CMAKE_SOURCE_DIR}/third_party/zstd/lib")
if(NOT EXISTS "${galaxy_zstd}/zstd.h")
    message(FATAL_ERROR "third_party/zstd is missing; run git submodule update --init third_party/zstd")
endif()
file(GLOB galaxy_zstd_sources "${galaxy_zstd}/common/*.c" "${galaxy_zstd}/decompress/*.c")
add_library(galaxy_zstd_decompress STATIC ${galaxy_zstd_sources})
target_include_directories(galaxy_zstd_decompress SYSTEM PUBLIC "${galaxy_zstd}")
target_compile_definitions(galaxy_zstd_decompress PRIVATE ZSTD_DISABLE_ASM=1 ZSTD_LEGACY_SUPPORT=0)
set_target_properties(galaxy_zstd_decompress PROPERTIES C_STANDARD 99)
add_executable(galaxy-setup
    "${CMAKE_CURRENT_LIST_DIR}/../src/setup/galaxy_setup.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../src/setup/zstd_decompressor.cpp")
target_link_libraries(galaxy-setup PRIVATE galaxy_setup galaxy_zstd_decompress)

if(BUILD_TESTING)
    add_executable(galaxy_setup_tests "${CMAKE_CURRENT_LIST_DIR}/../tests/setup/setup_tests.cpp")
    target_link_libraries(galaxy_setup_tests PRIVATE galaxy_setup)
    add_test(NAME galaxy_setup COMMAND galaxy_setup_tests)
endif()
