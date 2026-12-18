cmake_minimum_required(VERSION 3.22)

project(NominalGain VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(NOMINALGAIN_ENABLE_LTO "Enable Link-Time Optimization (use for final release builds)" OFF)

# Keep parallel compiles and links bounded so builds stay responsive on 14 GiB RAM.
set_property(GLOBAL PROPERTY JOB_POOLS
    compile=3
    link=1
)
set(CMAKE_JOB_POOL_COMPILE compile)
set(CMAKE_JOB_POOL_LINK link)

include(FetchContent)

FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.17-security
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(JUCE)

add_library(NominalGainDSP INTERFACE)

target_sources(NominalGainDSP
    INTERFACE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/dsp/Ladder24Filter.h
        ${CMAKE_CURRENT_SOURCE_DIR}/src/dsp/PolyBlepOscillator.h
        ${CMAKE_CURRENT_SOURCE_DIR}/src/dsp/SequenceRenderer.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/src/dsp/SequenceRenderer.h
        ${CMAKE_CURRENT_SOURCE_DIR}/src/dsp/SynthParameters.h
        ${CMAKE_CURRENT_SOURCE_DIR}/src/dsp/Voice.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/src/dsp/Voice.h
        ${CMAKE_CURRENT_SOURCE_DIR}/src/dsp/SynthEngine.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/src/dsp/SynthEngine.h
)

target_include_directories(NominalGainDSP
    INTERFACE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(NominalGainDSP
    INTERFACE
        juce::juce_audio_basics
        juce::juce_dsp
)

target_compile_features(NominalGainDSP INTERFACE cxx_std_20)

set(NOMINALGAIN_LTO_FLAG "")
if(NOMINALGAIN_ENABLE_LTO)
    set(NOMINALGAIN_LTO_FLAG juce::juce_recommended_lto_flags)
endif()

juce_add_plugin(NominalGain
    COMPANY_NAME "NominalGain"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE NmGn
    PLUGIN_CODE NmG1
    FORMATS VST3 LV2 Standalone
    LV2URI "https://nominalgain.local/plugins/NominalGain"
    PRODUCT_NAME "NominalGain"
)

target_sources(NominalGain
    PRIVATE
        src/plugin/MidiFilePlayer.cpp
        src/plugin/MidiFilePlayer.h
        src/plugin/NogSequence.cpp
        src/plugin/NogSequence.h
        src/plugin/PresetFile.cpp
        src/plugin/PresetFile.h
        src/plugin/Chords.h
        src/ui/ChordKeyboardComponent.h
        src/plugin/OfflineWavRenderer.cpp
        src/plugin/OfflineWavRenderer.h
        src/plugin/PluginProcessor.cpp
        src/plugin/PluginProcessor.h
        src/ui/PianoRollComponent.cpp
        src/ui/PianoRollComponent.h
        src/ui/PluginEditor.cpp
        src/ui/PluginEditor.h
)

target_include_directories(NominalGain
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_definitions(NominalGain
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(NominalGain
    PRIVATE
        NominalGainDSP
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        ${NOMINALGAIN_LTO_FLAG}
        juce::juce_recommended_warning_flags
)

add_executable(NominalGainRender
    tools/render/main.cpp
    src/plugin/NogSequence.cpp
    src/plugin/NogSequence.h
    src/plugin/OfflineWavRenderer.cpp
    src/plugin/OfflineWavRenderer.h
)

target_include_directories(NominalGainRender
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_definitions(NominalGainRender
    PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
)

target_link_libraries(NominalGainRender
    PRIVATE
        NominalGainDSP
        juce::juce_audio_formats
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)

add_executable(NominalGainTests
    tests/SynthEngineTests.cpp
    tests/MidiFilePlayerTests.cpp
    tests/OfflineRenderTests.cpp
    tests/NogSequenceTests.cpp
    tests/ChordTests.cpp
    tests/PresetFileTests.cpp
    src/plugin/MidiFilePlayer.cpp
    src/plugin/NogSequence.cpp
    src/plugin/PresetFile.cpp
    src/plugin/OfflineWavRenderer.cpp
)

target_include_directories(NominalGainTests
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_definitions(NominalGainTests
    PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
)

target_link_libraries(NominalGainTests
    PRIVATE
        NominalGainDSP
        juce::juce_audio_formats
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)

enable_testing()
add_test(NAME NominalGainTests COMMAND NominalGainTests)
