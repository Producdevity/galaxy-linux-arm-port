add_library(petari_native_audio_pools STATIC
    "${PETARI_SOURCE_DIR}/src/JSystem/JAudio2/JASMemPool.cpp")
target_link_libraries(petari_native_audio_pools PUBLIC petari_native_heap)
if(BUILD_TESTING)
    add_executable(petari_audio_pool_test "${CMAKE_CURRENT_LIST_DIR}/../tests/abi/audio_pool_tests.cpp")
    target_link_libraries(petari_audio_pool_test PRIVATE petari_native_audio_pools)
    add_test(NAME petari_audio_pool COMMAND petari_audio_pool_test)
    set_tests_properties(petari_audio_pool PROPERTIES TIMEOUT 60)
endif()
