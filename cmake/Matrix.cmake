target_sources(petari_native_math PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/../src/compat/native_matrix.cpp"
    "${PETARI_SOURCE_DIR}/src/RVL_SDK/mtx/mtx.c"
    "${PETARI_SOURCE_DIR}/src/RVL_SDK/mtx/mtx44.c")
target_compile_options(petari_native_math PRIVATE
    "$<$<COMPILE_LANG_AND_ID:C,Clang,AppleClang,GNU>:-ffp-contract=off>")

if(BUILD_TESTING)
    add_executable(petari_native_matrix_test
        "${CMAKE_CURRENT_LIST_DIR}/../tests/abi/native_matrix_tests.cpp"
        "${CMAKE_CURRENT_LIST_DIR}/../tests/abi/native_matrix_c_contract.c")
    target_link_libraries(petari_native_matrix_test PRIVATE petari_native_math)
    target_compile_options(petari_native_matrix_test PRIVATE -ffp-contract=off)
    add_test(NAME petari_native_matrix COMMAND petari_native_matrix_test)
endif()
