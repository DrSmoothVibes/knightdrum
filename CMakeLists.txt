cmake_minimum_required(VERSION 3.22)

set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
if(APPLE AND NOT CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Universal binary" FORCE)
endif()

project(KnightDrum VERSION 1.0.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE 8.0.4: use a local copy if present (./JUCE or -DJUCE_DIR=...), otherwise fetch it
if(DEFINED JUCE_DIR AND EXISTS "${JUCE_DIR}/CMakeLists.txt")
    add_subdirectory("${JUCE_DIR}" JUCE)
elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt")
    add_subdirectory(JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

set(KD_FORMATS AU VST3)
if(NOT APPLE)
    set(KD_FORMATS VST3 ${KD_EXTRA_FORMATS})
endif()

juce_add_plugin(KnightDrum
    COMPANY_NAME "Knightsnare"
    BUNDLE_ID "com.knightsnare.knightdrum"
    PLUGIN_MANUFACTURER_CODE Ksnr
    PLUGIN_CODE KdrM
    FORMATS ${KD_FORMATS}
    PRODUCT_NAME "KnightDrum"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    VST3_CATEGORIES Instrument Drum
    HARDENED_RUNTIME_ENABLED TRUE)

juce_generate_juce_header(KnightDrum)

juce_add_binary_data(KnightDrumAssets SOURCES
    Assets/background.jpg
    Assets/cap_pan.png
    Assets/cap_level.png
    Assets/led_on.png
    Assets/knob_master.png
    Assets/seq_panel.jpg
    Assets/led_song.png
    Assets/led_pattern.png
    Assets/led_bpm.png
    Assets/led_perc.png
    Assets/led_play.png
    Assets/ShareTechMono.ttf
    Assets/seg0a.png
    Assets/seg0b.png
    Assets/seg0c.png
    Assets/seg0d.png
    Assets/seg0e.png
    Assets/seg0f.png
    Assets/seg0g.png
    Assets/seg1a.png
    Assets/seg1b.png
    Assets/seg1c.png
    Assets/seg1d.png
    Assets/seg1e.png
    Assets/seg1f.png
    Assets/seg1g.png)

target_sources(KnightDrum PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/Presets.cpp)

target_compile_definitions(KnightDrum PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(KnightDrum
    PRIVATE KnightDrumAssets juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# ---- developer test host (not part of the plugin)
if(KD_BUILD_TEST_HOST)
    juce_add_console_app(KnightDrumHostRender PRODUCT_NAME "KnightDrumHostRender")
    target_sources(KnightDrumHostRender PRIVATE tools/host_render.cpp)
    target_compile_definitions(KnightDrumHostRender PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    juce_generate_juce_header(KnightDrumHostRender)
    target_link_libraries(KnightDrumHostRender PRIVATE juce::juce_audio_utils juce::juce_audio_processors juce::juce_recommended_config_flags)
endif()
if(KD_BUILD_TEST_HOST)
    juce_add_console_app(KnightDrumWorkflowTest PRODUCT_NAME "KnightDrumWorkflowTest")
    target_sources(KnightDrumWorkflowTest PRIVATE tools/workflow_test.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/Presets.cpp)
    target_compile_definitions(KnightDrumWorkflowTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JucePlugin_Name="KnightDrum" JucePlugin_IsSynth=1 JucePlugin_WantsMidiInput=1 JucePlugin_ProducesMidiOutput=1 JucePlugin_IsMidiEffect=0)
    juce_generate_juce_header(KnightDrumWorkflowTest)
    target_link_libraries(KnightDrumWorkflowTest PRIVATE KnightDrumAssets juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)
endif()
