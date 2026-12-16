cmake_minimum_required(VERSION 3.24)
project(Melodify VERSION 2.4.1 LANGUAGES CXX C)

# C++ settings
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_EXPORT_COMPILE_COMMANDS TRUE)
set(CMAKE_POSITION_INDEPENDENT_CODE TRUE)

# Minimum macOS target
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS deployment version" FORCE)

if (APPLE)
  if (CMAKE_OSX_ARCHITECTURES)
    set(MELODIFY_OSX_ARCH ${CMAKE_OSX_ARCHITECTURES})
  else ()
    set(MELODIFY_OSX_ARCH ${CMAKE_HOST_SYSTEM_PROCESSOR})
  endif ()
  message(STATUS "Building for macOS ${MELODIFY_OSX_ARCH}")
endif ()

option(MELODIFY_MUSCRIPTOR_DEBUG "Build muscriptor.cpp in Debug even when the plugin is Debug" OFF)
option(LTO "Enable Link Time Optimization" ON)
option(MELODIFY_ASIO "Enable ASIO devices on Windows (requires Steinberg ASIO license)" ON)
option(MELODIFY_SYMBOLS "Build Release with debug info" ON)
option(BUILD_UNIT_TESTS "Build MelodifyCore unit tests" ON)

# Static linking on Windows
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Release debug info
if (MELODIFY_SYMBOLS)
  if (NOT WIN32)
    add_compile_options($<$<CONFIG:Release>:-g>)
  else ()
    if (CMAKE_CXX_COMPILER_ID STREQUAL "MSVC" OR CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
      add_compile_options($<$<CONFIG:Release>:/Z7>)
      set(melodify_release_link_flags "/DEBUG:FULL /OPT:REF /OPT:ICF /PDBALTPATH:%_PDB%")
    else ()
      add_compile_options($<$<CONFIG:Release>:-g> $<$<CONFIG:Release>:-gcodeview>)
      set(melodify_release_link_flags "-Xlinker /DEBUG:FULL -Xlinker /OPT:REF -Xlinker /OPT:ICF -Xlinker /PDBALTPATH:%_PDB%")
    endif ()
    foreach (kind EXE SHARED MODULE)
      string(APPEND CMAKE_${kind}_LINKER_FLAGS_RELEASE " ${melodify_release_link_flags}")
    endforeach ()
  endif ()
endif ()

# JUCE submodule
add_subdirectory(ThirdParty/JUCE)

# Third-party dependencies
add_subdirectory(ThirdParty/TinySoundFont)
add_subdirectory(ThirdParty/minimp3)

# MelodifyCore — voice-to-MIDI engine
add_subdirectory(Source/Core)

# Plugin and standalone
if (TARGET juce::juce_audio_utils)
    # Copy plugin after build on native Mac architecture
    if (APPLE AND MELODIFY_OSX_ARCH STREQUAL CMAKE_HOST_SYSTEM_PROCESSOR)
        set(COPY_PLUGIN_AFTER_BUILD TRUE)
    else ()
        set(COPY_PLUGIN_AFTER_BUILD FALSE)
    endif ()

    juce_add_plugin(Melodify
        VERSION ${PROJECT_VERSION}
        COMPANY_NAME "AUDYO MACHINE"
        BUNDLE_ID "com.audyomachine.melodify"
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT FALSE
        NEEDS_MIDI_OUTPUT TRUE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE  # enabled below, after bundling
        MICROPHONE_PERMISSION_ENABLED TRUE
        MICROPHONE_PERMISSION_TEXT "Melodify needs microphone access for voice-to-MIDI"
        HARDENED_RUNTIME_ENABLED TRUE
        PLUGIN_MANUFACTURER_CODE AuMa
        PLUGIN_CODE MLDF
        FORMATS AU VST3 Standalone
        PRODUCT_NAME "Melodify"
    )

    # Link MelodifyCore
    target_link_libraries(Melodify PRIVATE MelodifyCore juce::juce_audio_utils juce::juce_dsp juce::juce_audio_devices)

    # Plugin sources
    target_sources(Melodify PRIVATE
        Source/Plugin/MelodifyAudioProcessor.cpp
        Source/Plugin/MelodifyAudioProcessorEditor.cpp
        Source/Plugin/MelodifyParameters.cpp
        Source/Plugin/MelodifyLookAndFeel.cpp
        Source/Plugin/MelodifyTheme.cpp
        Source/Plugin/PlayView.cpp
        Source/Plugin/TriggersView.cpp
        Source/Plugin/ScaleKeyView.cpp
        Source/Plugin/MidiMatrixView.cpp
        Source/Plugin/SettingsView.cpp
        Source/Plugin/TranscriptionView.cpp
        Source/Plugin/StandaloneMidiSink.cpp
    )

    target_include_directories(Melodify PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/Source/Core
        ${CMAKE_CURRENT_SOURCE_DIR}/Source/Plugin
    )

    target_compile_features(Melodify PRIVATE cxx_std_23)
    target_compile_definitions(Melodify PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0)
    if (MELODIFY_NEURAL)
        target_compile_definitions(Melodify PRIVATE MELODIFY_NEURAL=1)
    endif ()
endif ()

# --- Bundle the neural runtime and the live model with each plugin format ---
# The piano / guitar models are installed system-wide by the installer; only the
# tiny Basic Pitch model ships inside the plugins so live transcription always
# has a working default.
if (MELODIFY_NEURAL AND TARGET Melodify AND ONNXRUNTIME_LIBRARY)
    get_filename_component(_melodify_ort_real "${ONNXRUNTIME_LIBRARY}" REALPATH)
    get_filename_component(_melodify_ort_name "${_melodify_ort_real}" NAME)
    set(_melodify_basic_pitch "${CMAKE_CURRENT_SOURCE_DIR}/Models/basic_pitch/nmp.onnx")

    foreach (_format Standalone AU VST3)
        if (TARGET Melodify_${_format})
            set(_content "$<TARGET_FILE_DIR:Melodify_${_format}>/..")
            set(_bundle "$<TARGET_FILE_DIR:Melodify_${_format}>/../..")

            add_custom_command(TARGET Melodify_${_format} POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E make_directory "${_content}/Frameworks"
                COMMAND ${CMAKE_COMMAND} -E make_directory "${_content}/Resources/Models/basic_pitch"
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        "${_melodify_ort_real}" "${_content}/Frameworks/${_melodify_ort_name}"
                COMMAND install_name_tool -change "@rpath/${_melodify_ort_name}"
                        "@loader_path/../Frameworks/${_melodify_ort_name}"
                        "$<TARGET_FILE:Melodify_${_format}>"
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        "${_melodify_basic_pitch}" "${_content}/Resources/Models/basic_pitch/nmp.onnx"
                COMMAND codesign --force --deep --sign - "${_bundle}"
                VERBATIM)
        endif ()
    endforeach ()
endif ()

# Must come after the bundling steps above: POST_BUILD commands run in the order
# they are added, so an earlier copy installs a plugin without the model/runtime.
if (TARGET Melodify AND COPY_PLUGIN_AFTER_BUILD)
    juce_enable_copy_plugin_step(Melodify)
endif ()

# Processor-level tests
if (BUILD_UNIT_TESTS AND TARGET Catch2::Catch2WithMain AND TARGET Melodify)
    add_executable(MelodifyPluginTests
        Source/Plugin/Tests/TransposeNoteOffTests.cpp
        Source/Plugin/Tests/TakeRecordingTests.cpp
        Source/Plugin/MelodifyAudioProcessor.cpp
        Source/Plugin/MelodifyAudioProcessorEditor.cpp
        Source/Plugin/MelodifyParameters.cpp
        Source/Plugin/MelodifyLookAndFeel.cpp
        Source/Plugin/MelodifyTheme.cpp
        Source/Plugin/PlayView.cpp
        Source/Plugin/TriggersView.cpp
        Source/Plugin/ScaleKeyView.cpp
        Source/Plugin/MidiMatrixView.cpp
        Source/Plugin/SettingsView.cpp
    )
    target_include_directories(MelodifyPluginTests PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/Source/Core
        ${CMAKE_CURRENT_SOURCE_DIR}/Source/Plugin
    )
    target_link_libraries(MelodifyPluginTests PRIVATE
        MelodifyCore
        Catch2::Catch2WithMain
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_audio_devices
        juce::juce_gui_basics
        juce::juce_dsp
    )
    target_compile_definitions(MelodifyPluginTests PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0)
endif ()

# macOS dSYM generation for Release builds
if (MELODIFY_SYMBOLS AND APPLE AND CMAKE_BUILD_TYPE STREQUAL "Release")
    foreach (format Standalone VST3 AU)
        if (TARGET Melodify_${format})
            if (LTO)
                file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/lto")
                target_link_options(Melodify_${format} PRIVATE
                    "LINKER:-object_path_lto,${CMAKE_CURRENT_BINARY_DIR}/lto/Melodify_${format}.o")
            endif ()
            add_custom_command(TARGET Melodify_${format} POST_BUILD
                COMMAND dsymutil "$<TARGET_FILE:Melodify_${format}>"
                    -o "${CMAKE_CURRENT_BINARY_DIR}/Melodify_artefacts/${CMAKE_BUILD_TYPE}/${format}/Melodify.${format}.dSYM"
                VERBATIM)
        endif ()
    endforeach ()
endif ()

# Linux static linking
if (CMAKE_SYSTEM_NAME STREQUAL "Linux")
    if (TARGET Melodify)
        target_link_options(Melodify PUBLIC -static-libstdc++ -static-libgcc)
        if (TARGET Melodify_VST3)
            set(melodify_vst3_exports "${CMAKE_CURRENT_BINARY_DIR}/vst3_exports.map")
            file(WRITE "${melodify_vst3_exports}" "{ global: GetPluginFactory; ModuleEntry; ModuleExit; local: *; };\n")
            target_link_options(Melodify_VST3 PRIVATE "-Wl,--version-script=${melodify_vst3_exports}" -Wl,-z,defs)
        endif ()
    endif ()
endif ()

if (LTO)
    if (TARGET Melodify)
        target_link_libraries(Melodify PUBLIC juce_recommended_lto_flags)
        message(STATUS "Link Time Optimization (LTO) enabled")
    endif ()
endif ()

# Installers/packaging
add_subdirectory(Installers)

# Tools (snapshot, etc.)
add_subdirectory(Tools)

# Offscreen UI snapshot tool (design review only; not part of the plugin).
option(MELODIFY_SNAPSHOT "Build the offscreen Melodify UI snapshot tool" OFF)
if (MELODIFY_SNAPSHOT AND TARGET Melodify)
    juce_add_console_app(MelodifySnapshot PRODUCT_NAME "Melodify Snapshot")
    target_sources(MelodifySnapshot PRIVATE Tools/Snapshot/SnapshotMain.cpp)
    target_include_directories(MelodifySnapshot PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/Source/Plugin
        ${CMAKE_CURRENT_SOURCE_DIR}/Source/Core)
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
