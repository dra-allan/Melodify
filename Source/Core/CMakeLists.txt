# MelodifyCore — shared, JUCE-independent engine library
#
# Integrated alongside NeuralNote's targets without modifying them.
# Header include layout: Source/Core is the include root, so consumers
# include headers as "Melodify/Events/PitchFrame.h" etc.

set(MELODIFYCORE_SOURCES
        Pitch/YinDetector.cpp
        Notes/NoteStateMachine.cpp
        Streaming/StreamingPitchPipeline.cpp
        Takes/TakeMusicalizer.cpp
)

set(MELODIFYCORE_HEADERS
        MelodifyCore.h
        Events/PitchFrame.h
        Events/NoteEvent.h
        Events/ExpressionFrame.h
        Events/MelodifyMidiEvent.h
        Events/AudioFrameMetadata.h
        Events/EngineConfiguration.h
        Pitch/PitchDetector.h
        Pitch/YinDetector.h
        Notes/NoteStateMachine.h
        Streaming/StreamingPitchPipeline.h
        Takes/TakeMusicalizer.h
)

add_library(MelodifyCore STATIC ${MELODIFYCORE_SOURCES} ${MELODIFYCORE_HEADERS})

target_include_directories(MelodifyCore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

target_compile_features(MelodifyCore PUBLIC cxx_std_23)

# Real-time safety: suppress only noise for numeric DSP code.
if (CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(MelodifyCore PRIVATE -Wall -Wextra -Wpedantic)
endif()

# --- Command-line runner --------------------------------------------------

add_executable(melodify_cli Tools/melodify_cli.cpp)
target_link_libraries(melodify_cli PRIVATE MelodifyCore)

add_executable(latency_probe Tools/latency_probe.cpp)
target_link_libraries(latency_probe PRIVATE MelodifyCore)

# --- Tests ---------------------------------------------------------------

if (BUILD_UNIT_TESTS AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/Tests")
    add_subdirectory(Tests)
endif()
