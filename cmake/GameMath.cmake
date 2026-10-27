add_library(petari_native_game_math STATIC "${PETARI_SOURCE_DIR}/src/Game/Util/MathUtil.cpp")
target_link_libraries(petari_native_game_math PUBLIC petari_native_math)
target_compile_options(petari_native_game_math PRIVATE -ffunction-sections -fdata-sections -ffp-contract=off)
