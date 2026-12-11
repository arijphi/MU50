cmake_minimum_required(VERSION 3.22)

# Universal (Apple silicon and Intel): must be set before project(), and forced
# so that an existing build folder with an empty value picks it up.
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "" FORCE)

project(MU50Emu VERSION 1.7.1)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

# Small patch of JUCE's AU wrapper: tell the plugin whether Logic has connected
# something to its Side Chain input (so the INPUT jack can show a plug even
# when no sound is playing). JUCE does not expose this.
set(MU50_AU_WRAPPER "${juce_SOURCE_DIR}/modules/juce_audio_plugin_client/juce_audio_plugin_client_AU_1.mm")
file(READ "${MU50_AU_WRAPPER}" MU50_AU_TEXT)
set(MU50_AU_CALL "            if (i == 0) mu50SideChainPulled (succeeded, (flags & kAudioUnitRenderAction_OutputIsSilence) != 0);")
if(NOT MU50_AU_TEXT MATCHES "mu50SideChainPulled")
    # Older version of this patch (0.6.1): remove it first.
    string(REPLACE "void mu50InputPulled (bool) noexcept;\n" "" MU50_AU_TEXT "${MU50_AU_TEXT}")
    string(REPLACE "\n            if (i == 0) mu50InputPulled (succeeded);" "" MU50_AU_TEXT "${MU50_AU_TEXT}")

    string(REPLACE "            const bool succeeded = (input.PullInput (flags, timestamp, i, nFrames) == noErr);\n"
                   "            const bool succeeded = (input.PullInput (flags, timestamp, i, nFrames) == noErr);\n${MU50_AU_CALL}\n"
                   MU50_AU_TEXT "${MU50_AU_TEXT}")
    if(NOT MU50_AU_TEXT MATCHES "mu50SideChainPulled")
        message(FATAL_ERROR "MU50: could not patch the JUCE AU wrapper (JUCE version changed?)")
    endif()
    file(WRITE "${MU50_AU_WRAPPER}" "void mu50SideChainPulled (bool, bool) noexcept;\n${MU50_AU_TEXT}")
endif()

juce_add_plugin(MU50Emu
    COMPANY_NAME "Venus Audio"
    BUNDLE_ID "org.mu50emu.plugin"
    PLUGIN_MANUFACTURER_CODE Mu5e
    PLUGIN_CODE Mu50
    FORMATS AU VST3 AAX Standalone
    VST3_CATEGORIES Instrument Synth
    AAX_IDENTIFIER org.mu50emu.plugin
    AAX_CATEGORY AAX_ePlugInCategory_SWGenerators
    PRODUCT_NAME "MU50"
    ICON_BIG Resources/logo/VenusAudio-icon.png
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    # No automatic install: JUCE would delete the installed plugin for good.
    # Install by hand (old copy to the Trash first).
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(MU50Emu PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/SysExMonitor.cpp
    Source/Mu50Engine.cpp
    Source/Mu50Effects.cpp
    Source/Mu50Panel.cpp
    Source/FrontPanel.cpp
    Source/MasterKeyboard.cpp
    Source/ControlMixer.cpp
    Source/RpnPanel.cpp
    Source/Mu50Manual.cpp
    Source/Skin.cpp)

# The user manual in English and French, built into the plugin (MANUAL button), and the Nunito Sans
# typeface of the panels (SIL Open Font License, see Resources/fonts/OFL.txt), and the Venus Audio logo and icon
juce_add_binary_data(MU50Data SOURCES
    docs/MU50-Manual.html
    docs/MU50-Manuel.html
    Resources/fonts/NunitoSans-Medium.ttf
    Resources/fonts/NunitoSans-SemiBold.ttf
    Resources/fonts/NunitoSans-Bold.ttf
    Resources/fonts/NunitoSans-ExtraBold.ttf
    Resources/logo/VenusAudio-logo.png
    Resources/logo/VenusAudio-icon.png)

target_compile_definitions(MU50Emu PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(MU50Emu
    PRIVATE
        MU50Data
        juce::juce_audio_utils
        juce::juce_audio_devices
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
