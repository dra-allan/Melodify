# MelodifyCore unit tests

if (NOT BUILD_UNIT_TESTS)
    message(STATUS "MelodifyCore tests disabled (BUILD_UNIT_TESTS=OFF)")
    return()
endif()

# Fetch Catch2 via CMake's FetchContent (no external dependency required)
include(FetchContent)
FetchContent_Declare(
    Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG v3.5.3
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(Catch2)

# Pitch detection tests
add_executable(MelodifyCoreTests
    Pitch/PitchDetectionTests.cpp
    Notes/NoteStateMachineTests.cpp
    Streaming/StreamingPipelineTests.cpp
    Streaming/StreamingBlockSizeTests.cpp
    Streaming/SensitivityTests.cpp
    Takes/TakeMusicalizerTests.cpp
    Harmony/ScaleEngineTests.cpp
    Harmony/KeyAndPolyTests.cpp
    Expression/ExpressionEngineTests.cpp
)

target_include_directories(MelodifyCoreTests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/..
    ${catch2_SOURCE_DIR}/src
    ${catch2_BINARY_DIR}
)

target_link_libraries(MelodifyCoreTests PRIVATE MelodifyCore Catch2::Catch2WithMain)

target_compile_features(MelodifyCoreTests PRIVATE cxx_std_23)

add_test(NAME MelodifyCoreTests COMMAND MelodifyCoreTests)
