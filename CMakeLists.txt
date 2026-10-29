cmake_minimum_required(VERSION 3.24)
project(GalaxyLinuxArm VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
include(CTest)
find_package(Python3 3.9 REQUIRED COMPONENTS Interpreter)
option(GALAXY_SANITIZE "Enable address and undefined-behavior sanitizers" OFF)
if(GALAXY_SANITIZE)
  if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    message(FATAL_ERROR "Sanitizer configuration requires Clang or GCC")
  endif()
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()
set(PETARI_SOURCE_DIR "${CMAKE_BINARY_DIR}/petari")
execute_process(
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/prepare_petari.py"
    --output "${PETARI_SOURCE_DIR}"
  RESULT_VARIABLE prepare_result)
if(NOT prepare_result EQUAL 0)
  message(FATAL_ERROR "Could not prepare the pinned Petari source")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${CMAKE_SOURCE_DIR}/third_party/petari.lock.json"
  "${CMAKE_SOURCE_DIR}/tools/prepare_petari.py"
  "${CMAKE_SOURCE_DIR}/patches/petari/series")
file(GLOB petari_patches CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/patches/petari/*.patch")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${petari_patches})
foreach(module PetariSources Matrix J3DTransform Threads Clock Video Alarm NativeGameDeclarations NativeGameDeclarations2 NativeText Heap ExpHeap SolidHeap UnitHeap GameMemory AramCommands Memory AsyncExecutor AudioPools AudioTaskPayloads AudioIdentity AudioHeap AudioMemory AudioStreams SequenceReport NativeDsp NativeAi Graphics Vertex Transform Tev Texture Raster Pixel Depth Draw Gles SdlAudio GxSdk HomeMenu GxStartup NativeGd J3DSkinning NativeGameCpp Assets Disc Dvd Archive AudioArchive WaveBanks InstrumentBanks J3DAnimations RhythmResources SpeakerResources SoundNames SoundAnimations NativeDiagnostics FileRipper FileLoader Arc NativeFonts NativeCharWriter NativeMessages NativeLayout NativeStream SaveData JMap Embedded DrawSyncMessages System Input SdlInput RuntimeTextures NativeModels GameMath Particles NativeCollision NativeRfl J3DShapeCommands SdlVideo Thp CameraAnimations NativeGame Application Setup)
  if(EXISTS "${CMAKE_SOURCE_DIR}/cmake/${module}.cmake")
    include("${CMAKE_SOURCE_DIR}/cmake/${module}.cmake")
  endif()
endforeach()
if(BUILD_TESTING)
  add_test(NAME embedded_assets
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/assets/test_extract_embedded.py")
  add_test(NAME upstream_workflow
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/upstream/test_prepare_petari.py")
endif()
