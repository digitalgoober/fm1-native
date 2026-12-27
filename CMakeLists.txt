cmake_minimum_required(VERSION 3.22)
project(FM1Native VERSION 0.1.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")

# JUCE: a local checkout (JUCE_DIR) or fetched
if(DEFINED JUCE_DIR)
    add_subdirectory(${JUCE_DIR} juce)
else()
    include(FetchContent)
    FetchContent_Declare(juce GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.13 GIT_SHALLOW ON)
    FetchContent_MakeAvailable(juce)
endif()

# where the plugin looks for downloadable firmware builds (a GitHub release per platform)
set(FM1_PORTS_REPO "digitalgoober/fm1-native-builds" CACHE STRING "owner/repo whose releases hold the firmware builds")

juce_add_plugin(FM1Native
    PRODUCT_NAME "FM-1 Native"
    COMPANY_NAME "ayvat"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Source/Resources/icon.png"
    BUNDLE_ID "com.ayvat.fm1native"
    PLUGIN_MANUFACTURER_CODE Ayvt
    PLUGIN_CODE Fm1N
    FORMATS VST3 AU Standalone
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "FM-1 Native records your audio interface's inputs on the 4-track's channel 5."
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Instrument Synth
    AU_MAIN_TYPE kAudioUnitType_MusicDevice)

target_sources(FM1Native PRIVATE
    Source/FirmwareModule.cpp
    Source/Library.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/PanelComponent.cpp
    Source/HubComponent.cpp
    Source/Controller.cpp
    Source/Companion.cpp
    Source/App.cpp
    Source/FourTrack.cpp
    Source/TapePanel.cpp
    Source/FxChain.cpp
    Source/FxPanel.cpp
    Source/Generative.cpp
    Source/GenPanel.cpp
    Source/GenPresets.cpp)

target_compile_definitions(FM1Native PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=1
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP=1
    FM1_PORTS_REPO="${FM1_PORTS_REPO}")

target_include_directories(FM1Native PRIVATE porter-src)

# the 4-track's cassette (tools/render_cassette.py)
juce_add_binary_data(FM1Resources SOURCES Source/Resources/cassette.png Source/Resources/NothingYouCouldDo.ttf)

target_link_libraries(FM1Native
    PRIVATE FM1Resources juce::juce_audio_utils juce::juce_cryptography juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

if(UNIX AND NOT APPLE)
    find_package(CURL REQUIRED)
    target_link_libraries(FM1Native PRIVATE CURL::libcurl)
endif()

# a headless test of the processor and editor (Linux CI and local checks)
option(FM1_BUILD_TEST "Build the headless test host" OFF)
if(FM1_BUILD_TEST)
    juce_add_console_app(FM1NativeTest PRODUCT_NAME "fm1native-test")
    target_sources(FM1NativeTest PRIVATE test/host.cpp)
    # the plugin's shared code already holds JUCE: borrow its headers and settings only
    target_include_directories(FM1NativeTest PRIVATE $<TARGET_PROPERTY:FM1Native,INCLUDE_DIRECTORIES>)
    target_compile_definitions(FM1NativeTest PRIVATE $<TARGET_PROPERTY:FM1Native,COMPILE_DEFINITIONS>)
    target_link_libraries(FM1NativeTest PRIVATE FM1Native)
endif()
