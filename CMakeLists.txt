cmake_minimum_required(VERSION 3.22)
project(FractalShift VERSION 0.3.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")

# JUCE: use a local checkout if given (-DJUCE_DIR=...), otherwise download 8.0.4
set(JUCE_DIR "" CACHE PATH "Path to a JUCE 8.0.4 checkout")
if(JUCE_DIR AND EXISTS "${JUCE_DIR}/CMakeLists.txt")
    add_subdirectory(${JUCE_DIR} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

set(FS_FORMATS VST3)
if(APPLE)
    list(APPEND FS_FORMATS AU)
endif()

juce_add_plugin(FractalShift
    COMPANY_NAME "Fractaluc"
    COMPANY_WEBSITE "https://github.com/Fractaluc98"
    PLUGIN_MANUFACTURER_CODE Frlc
    PLUGIN_CODE FShf
    FORMATS ${FS_FORMATS}
    PRODUCT_NAME "FractalShift"
    BUNDLE_ID "com.fractaluc.fractalshift"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Pitch Shift
    AU_MAIN_TYPE kAudioUnitType_MusicEffect)

set(FS_SOURCES Source/PluginProcessor.cpp Source/PluginEditor.cpp)
set(FS_DEFS
    FS_VERSION_STRING="${PROJECT_VERSION}"
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)
if(UNIX AND NOT APPLE)
    # local test builds on a headless Linux box without the X extension headers
    list(APPEND FS_DEFS JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0 JUCE_USE_XCURSOR=0 JUCE_USE_XRENDER=0 JUCE_ALSA=0 JUCE_JACK=0)
endif()

set(FS_INCLUDES ${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/signalsmith-stretch/include
                ${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/signalsmith-linear/include)
target_sources(FractalShift PRIVATE ${FS_SOURCES})
target_include_directories(FractalShift PRIVATE ${FS_INCLUDES})
target_compile_definitions(FractalShift PUBLIC ${FS_DEFS})
target_link_libraries(FractalShift
    PRIVATE juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# Offline tests (engine timing, pitch, clicks, presets, state, UI snapshot)
option(FS_BUILD_TESTS "Build offline tests" OFF)
if(FS_BUILD_TESTS)
    juce_add_console_app(FractalShiftTests PRODUCT_NAME "FractalShiftTests")
    target_sources(FractalShiftTests PRIVATE tests/Tests.cpp ${FS_SOURCES})
    target_include_directories(FractalShiftTests PRIVATE ${FS_INCLUDES})
    target_compile_definitions(FractalShiftTests PRIVATE ${FS_DEFS} JucePlugin_Name="FractalShift"
        JucePlugin_IsSynth=0 JucePlugin_WantsMidiInput=1 JucePlugin_ProducesMidiOutput=0 JucePlugin_IsMidiEffect=0)
    target_link_libraries(FractalShiftTests PRIVATE juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)
endif()
