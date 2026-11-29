cmake_minimum_required(VERSION 3.22)

project(NominalGain VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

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
        src/plugin/PluginProcessor.cpp
        src/plugin/PluginProcessor.h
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
        JUCE_DISPLAY_SPLASH_SCREEN=0
)

target_link_libraries(NominalGain
    PRIVATE
        NominalGainDSP
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)
