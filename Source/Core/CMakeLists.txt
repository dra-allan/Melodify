# MelodifyCore — shared, JUCE-independent engine library
#
# MelodifyCore — shared voice-to-MIDI engine.
# Header include layout: Source/Core is the include root, so consumers
# include headers as "Melodify/Events/PitchFrame.h" etc.

set(MELODIFYCORE_SOURCES
        Pitch/YinDetector.cpp
        Pitch/PolyphonicDetector.cpp
        Notes/NoteStateMachine.cpp
        Streaming/StreamingPitchPipeline.cpp
        Takes/TakeMusicalizer.cpp
        Harmony/ScaleEngine.cpp
        Harmony/KeyDetector.cpp
        Expression/ExpressionEngine.cpp
        Percussion/TransientDetector.cpp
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
        Pitch/PolyphonicDetector.h
        Notes/NoteStateMachine.h
        Streaming/StreamingPitchPipeline.h
        Takes/TakeMusicalizer.h
        Harmony/ScaleEngine.h
        Harmony/KeyDetector.h
        Expression/ExpressionEngine.h
        Percussion/TransientDetector.h
)

# --- Neural transcription engines (optional, ONNX Runtime) -----------------
# ONNX Runtime is downloaded automatically on macOS only, so default ON there.
option(MELODIFY_NEURAL "Build neural transcription engines (ONNX Runtime)" ${APPLE})
option(MELODIFY_COREML "Enable the ONNX Runtime CoreML execution provider (Apple)" OFF)

list(APPEND MELODIFYCORE_SOURCES Neural/NeuralEngineFactory.cpp)
list(APPEND MELODIFYCORE_SOURCES Neural/NeuralStreamer.cpp)
list(APPEND MELODIFYCORE_HEADERS Neural/NeuralEngine.h)
list(APPEND MELODIFYCORE_HEADERS Neural/NeuralStreamer.h)

if (MELODIFY_NEURAL)
    # The model is gitignored, so fetch it (checksum-pinned) when it is missing.
    set(_bp_model "${CMAKE_CURRENT_SOURCE_DIR}/../../Models/basic_pitch/nmp.onnx")
    if (NOT EXISTS "${_bp_model}")
        file(DOWNLOAD
            "https://raw.githubusercontent.com/spotify/basic-pitch/v0.4.0/basic_pitch/saved_models/icassp_2022/nmp.onnx"
            "${_bp_model}"
            EXPECTED_HASH SHA256=2c3c1d144bfa61ad236e92e169c13535c880469a12a047d4e73451f2c059a0ec
            TLS_VERIFY ON)
    endif ()

    list(APPEND MELODIFYCORE_SOURCES Neural/BasicPitchEngine.cpp)
    list(APPEND MELODIFYCORE_HEADERS Neural/BasicPitchEngine.h)
    list(APPEND MELODIFYCORE_SOURCES Neural/KeyModelEngine.cpp)
    list(APPEND MELODIFYCORE_HEADERS Neural/KeyModelEngine.h)
    list(APPEND MELODIFYCORE_SOURCES Neural/DemucsEngine.cpp)
    list(APPEND MELODIFYCORE_HEADERS Neural/DemucsEngine.h)

    include(FetchContent)
    set(MELODIFY_ONNXRUNTIME_VERSION "1.20.1" CACHE STRING "ONNX Runtime version")
    set(_ort_root "${MELODIFY_ONNXRUNTIME_DIR}")

    if (_ort_root STREQUAL "" AND APPLE)
        if (MELODIFY_OSX_ARCH STREQUAL "arm64")
            set(_ort_archive "onnxruntime-osx-arm64-${MELODIFY_ONNXRUNTIME_VERSION}.tgz")
        elseif (MELODIFY_OSX_ARCH STREQUAL "x86_64")
            set(_ort_archive "onnxruntime-osx-x86_64-${MELODIFY_ONNXRUNTIME_VERSION}.tgz")
        else ()
            set(_ort_archive "onnxruntime-osx-universal2-${MELODIFY_ONNXRUNTIME_VERSION}.tgz")
        endif ()
        FetchContent_Declare(onnxruntime_prebuilt
            URL "https://github.com/microsoft/onnxruntime/releases/download/v${MELODIFY_ONNXRUNTIME_VERSION}/${_ort_archive}")
        FetchContent_GetProperties(onnxruntime_prebuilt)
        if (NOT onnxruntime_prebuilt_POPULATED)
            FetchContent_Populate(onnxruntime_prebuilt)
        endif ()
        set(_ort_root "${onnxruntime_prebuilt_SOURCE_DIR}")
    endif ()

    find_library(ONNXRUNTIME_LIBRARY
        NAMES onnxruntime
        PATHS "${_ort_root}/lib"
        NO_DEFAULT_PATH)

    if (NOT ONNXRUNTIME_LIBRARY)
        message(FATAL_ERROR
            "MELODIFY_NEURAL=ON but ONNX Runtime was not found. "
            "Pass -DMELODIFY_ONNXRUNTIME_DIR=/path/to/extracted/onnxruntime "
            "(a directory containing include/ and lib/).")
    endif ()

    set(ONNXRUNTIME_INCLUDE_DIR "${_ort_root}/include")
    add_library(onnxruntime SHARED IMPORTED GLOBAL)
    set_target_properties(onnxruntime PROPERTIES
        IMPORTED_LOCATION "${ONNXRUNTIME_LIBRARY}"
        INTERFACE_INCLUDE_DIRECTORIES "${ONNXRUNTIME_INCLUDE_DIR}")
    message(STATUS "Melodify neural engine: ONNX Runtime ${MELODIFY_ONNXRUNTIME_VERSION} at ${_ort_root}")
endif ()

add_library(MelodifyCore STATIC ${MELODIFYCORE_SOURCES} ${MELODIFYCORE_HEADERS})

target_include_directories(MelodifyCore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

target_compile_features(MelodifyCore PUBLIC cxx_std_23)

if (MELODIFY_NEURAL)
    target_compile_definitions(MelodifyCore PRIVATE MELODIFY_NEURAL=1)
    target_link_libraries(MelodifyCore PUBLIC onnxruntime)
    target_include_directories(MelodifyCore PUBLIC "${ONNXRUNTIME_INCLUDE_DIR}")
    if (MELODIFY_COREML)
        target_compile_definitions(MelodifyCore PRIVATE MELODIFY_COREML=1)
    endif ()
endif ()

# Real-time safety: suppress only noise for numeric DSP code.
if (CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(MelodifyCore PRIVATE -Wall -Wextra -Wpedantic)
endif()

# JUCE compiles the plugin with hidden symbol visibility. Keep the static core
# consistent: ONNX Runtime's C++ API has weak inline globals, and exposing them
# from the core while hiding the plugin copies lets a DAW interpose the wrong
# Ort::Global<void>::api_ instance (observed as a null dereference in Ort::Env).
if (APPLE AND CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(MelodifyCore PRIVATE -fvisibility=hidden -fvisibility-inlines-hidden)
endif()

# --- Command-line runner --------------------------------------------------

add_executable(melodify_cli Tools/melodify_cli.cpp)
target_link_libraries(melodify_cli PRIVATE MelodifyCore)

if (MELODIFY_NEURAL)
    get_filename_component(_ort_libdir "${ONNXRUNTIME_LIBRARY}" DIRECTORY)
    set_target_properties(melodify_cli PROPERTIES
        BUILD_RPATH "${_ort_libdir}"
        INSTALL_RPATH "${_ort_libdir}")
endif ()

add_executable(latency_probe Tools/latency_probe.cpp)
target_link_libraries(latency_probe PRIVATE MelodifyCore)

# --- Tests ---------------------------------------------------------------

if (BUILD_UNIT_TESTS AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/Tests")
    add_subdirectory(Tests)
endif()
