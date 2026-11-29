cmake_minimum_required(VERSION 3.22)

project(MU50Emu VERSION 0.5.1)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")

include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(MU50Emu
    COMPANY_NAME "Venus Audio"
    BUNDLE_ID "org.mu50emu.plugin"
    PLUGIN_MANUFACTURER_CODE Mu5e
    PLUGIN_CODE Mu50
    FORMATS AU Standalone
    PRODUCT_NAME "MU50 Emu"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    COPY_PLUGIN_AFTER_BUILD TRUE)

target_sources(MU50Emu PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/SysExMonitor.cpp
    Source/Mu50Engine.cpp
    Source/Mu50Effects.cpp
    Source/Mu50Panel.cpp
    Source/FrontPanel.cpp)

target_compile_definitions(MU50Emu PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(MU50Emu
    PRIVATE
        juce::juce_audio_utils
        juce::juce_audio_devices
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
