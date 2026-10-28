cmake_minimum_required(VERSION 3.22)

project(SEPTIC_SUITE VERSION 2.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Oldest macOS the plugins run on")
endif()

option(SEPTIC_BUILD_TESTS "Build the offline DSP test runner" ON)
option(SEPTIC_COPY_PLUGINS "macOS: copy each plugin into ~/Library/Audio/Plug-Ins after building" ON)

if(APPLE AND SEPTIC_COPY_PLUGINS)
    set(SEPTIC_COPY_AFTER_BUILD TRUE)
else()
    set(SEPTIC_COPY_AFTER_BUILD FALSE)
endif()

# JUCE is fetched at configure time. To build offline, point
# FETCHCONTENT_SOURCE_DIR_JUCE at a local checkout of the same tag.
include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.16-security
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

set(SEPTIC_COMPANY "Septic Audio")
set(SEPTIC_MANUFACTURER_CODE Sptc)
set(SEPTIC_BUNDLE_PREFIX com.lepromatous.septic)

if(APPLE)
    set(SEPTIC_FORMATS AU VST3 Standalone)
else()
    set(SEPTIC_FORMATS VST3 Standalone)
endif()

# Code shared by both plugins: DSP blocks, look and feel, presets.
add_library(septic_shared INTERFACE)
target_include_directories(septic_shared INTERFACE Source)
target_sources(septic_shared INTERFACE
    Source/Common/SepticLookAndFeel.cpp
    Source/Common/SepticWidgets.cpp
    Source/Common/PresetManager.cpp)

function(septic_configure target)
    target_link_libraries(${target}
        PRIVATE
            septic_shared
            juce::juce_audio_utils
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)
    target_compile_definitions(${target} PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0)
endfunction()

juce_add_plugin(SepticRig
    COMPANY_NAME "${SEPTIC_COMPANY}"
    PRODUCT_NAME "Septic Rig"
    BUNDLE_ID ${SEPTIC_BUNDLE_PREFIX}.rig
    PLUGIN_MANUFACTURER_CODE ${SEPTIC_MANUFACTURER_CODE}
    PLUGIN_CODE SRig
    DESCRIPTION "Extreme-gain guitar rig for death metal, sludge and crust"
    FORMATS ${SEPTIC_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    AU_MAIN_TYPE kAudioUnitType_Effect
    VST3_CATEGORIES Fx Distortion
    COPY_PLUGIN_AFTER_BUILD ${SEPTIC_COPY_AFTER_BUILD}
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Septic Rig plays your guitar through the audio interface input.")

target_sources(SepticRig PRIVATE
    Source/Rig/RigProcessor.cpp
    Source/Rig/RigEditor.cpp)
septic_configure(SepticRig)

juce_add_plugin(SepticThroat
    COMPANY_NAME "${SEPTIC_COMPANY}"
    PRODUCT_NAME "Septic Throat"
    BUNDLE_ID ${SEPTIC_BUNDLE_PREFIX}.throat
    PLUGIN_MANUFACTURER_CODE ${SEPTIC_MANUFACTURER_CODE}
    PLUGIN_CODE SThr
    DESCRIPTION "Extreme vocal processor: growls, gutturals, screams and filth"
    FORMATS ${SEPTIC_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    AU_MAIN_TYPE kAudioUnitType_Effect
    VST3_CATEGORIES Fx Distortion
    COPY_PLUGIN_AFTER_BUILD ${SEPTIC_COPY_AFTER_BUILD}
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Septic Throat processes your voice from the audio interface input.")

target_sources(SepticThroat PRIVATE
    Source/Throat/ThroatProcessor.cpp
    Source/Throat/ThroatEditor.cpp)
septic_configure(SepticThroat)

if(SEPTIC_BUILD_TESTS)
    juce_add_console_app(SepticTests PRODUCT_NAME "Septic Tests")
    target_sources(SepticTests PRIVATE
        Tests/TestMain.cpp
        Source/Rig/RigProcessor.cpp
        Source/Rig/RigEditor.cpp
        Source/Throat/ThroatProcessor.cpp
        Source/Throat/ThroatEditor.cpp)
    target_link_libraries(SepticTests PRIVATE
        septic_shared
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
    target_compile_definitions(SepticTests PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        SEPTIC_TESTS=1
        JucePlugin_Name="Septic Tests"
        JucePlugin_IsSynth=0
        JucePlugin_WantsMidiInput=0
        JucePlugin_ProducesMidiOutput=0
        JucePlugin_IsMidiEffect=0)
    enable_testing()
    add_test(NAME dsp COMMAND SepticTests --check)

    # Offline renderer for listening tests and A/B comparisons against other
    # plugins (see Tools/README.md).
    juce_add_console_app(SepticRender PRODUCT_NAME "Septic Render")
    target_sources(SepticRender PRIVATE
        Tools/RenderHost.cpp
        Source/Rig/RigProcessor.cpp
        Source/Rig/RigEditor.cpp
        Source/Throat/ThroatProcessor.cpp
        Source/Throat/ThroatEditor.cpp)
    target_link_libraries(SepticRender PRIVATE
        septic_shared
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_recommended_config_flags)
    target_compile_definitions(SepticRender PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_PLUGINHOST_AU=1
        JUCE_PLUGINHOST_VST3=1
        SEPTIC_TESTS=1
        JucePlugin_Name="Septic Render"
        JucePlugin_IsSynth=0
        JucePlugin_WantsMidiInput=0
        JucePlugin_ProducesMidiOutput=0
        JucePlugin_IsMidiEffect=0)
endif()
