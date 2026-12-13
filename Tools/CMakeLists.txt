# Offscreen UI snapshot tool
option(MELODIFY_SNAPSHOT "Build the offscreen Melodify UI snapshot tool" OFF)
if (MELODIFY_SNAPSHOT AND TARGET Melodify)
    juce_add_console_app(MelodifySnapshot PRODUCT_NAME "Melodify Snapshot")
    target_sources(MelodifySnapshot PRIVATE Tools/Snapshot/SnapshotMain.cpp)
    target_include_directories(MelodifySnapshot PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/Source/Plugin
        ${CMAKE_SOURCE_DIR}/Source/Core)
    target_link_libraries(MelodifySnapshot PRIVATE
        Melodify
        MelodifyCore
        juce::juce_gui_basics
        juce::juce_audio_utils
        juce::juce_audio_devices
        juce::juce_dsp)
    target_compile_definitions(MelodifySnapshot PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0)
    target_compile_features(MelodifySnapshot PRIVATE cxx_std_23)
endif ()

# Live neural stream probe: feeds a WAV through NeuralStreamer and prints the
# note events, so the plugin's streaming path can be checked without a host.
if (MELODIFY_NEURAL)
    juce_add_console_app(MelodifyStreamProbe PRODUCT_NAME "Melodify Stream Probe")
    target_sources(MelodifyStreamProbe PRIVATE ${CMAKE_SOURCE_DIR}/Tools/NeuralProbe/NeuralStreamProbe.cpp)
    target_include_directories(MelodifyStreamProbe PRIVATE
        ${CMAKE_SOURCE_DIR}/Source/Core)
    target_link_libraries(MelodifyStreamProbe PRIVATE MelodifyCore onnxruntime)
    target_compile_features(MelodifyStreamProbe PRIVATE cxx_std_17)
endif ()

# Soundfont fetch/build helper (run at configure time via CMake)
if (MELODIFY_FETCH_SOUNDFONT)
    add_custom_target(fetch_soundfont
        COMMAND ${CMAKE_COMMAND} -E env PYTHONPATH="" ${CMAKE_CURRENT_SOURCE_DIR}/Tools/fetch_soundfont.py
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/Tools
        COMMENT "Fetching and building Melodify soundfont"
    )
endif()
