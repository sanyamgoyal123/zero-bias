cmake_minimum_required(VERSION 3.22)
project(ZeroBias VERSION 2.0.0)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        9.0.7
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(ZeroBias
    COMPANY_NAME "ZeroBias"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD TRUE
    PLUGIN_MANUFACTURER_CODE Zbia
    PLUGIN_CODE Zb01
    FORMATS AU VST3 Standalone
    PRODUCT_NAME "ZeroBias"
)

target_include_directories(ZeroBias PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_sources(ZeroBias PRIVATE
    src/core/PluginProcessor.cpp
    src/core/UserSettings.cpp
    src/ui/PluginEditor.cpp
    src/ui/SettingsModal.cpp
    src/ui/HintsOverlay.cpp
    src/dsp/ABSwitcher.cpp
    src/dsp/LufsMeter.cpp
    src/dsp/MonitorProcessor.cpp
    src/dsp/TruePeakMeter.cpp
    src/analysis/ReferenceLoader.cpp
    src/analysis/HintTracker.cpp
)

target_compile_definitions(ZeroBias PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(ZeroBias
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

include(FetchContent)
FetchContent_Declare(
    Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG        v3.7.1
)
FetchContent_MakeAvailable(Catch2)

add_executable(ZeroBiasTests
    tests/DspTests.cpp
    src/dsp/ABSwitcher.cpp
    src/dsp/LufsMeter.cpp
    src/dsp/MonitorProcessor.cpp
    src/dsp/TruePeakMeter.cpp
    src/analysis/HintTracker.cpp
)

target_include_directories(ZeroBiasTests PRIVATE src)
target_link_libraries(ZeroBiasTests PRIVATE
    Catch2::Catch2WithMain
    juce::juce_audio_basics
    juce::juce_dsp
)
target_compile_definitions(ZeroBiasTests PRIVATE
    JUCE_STANDALONE_APPLICATION=0
)