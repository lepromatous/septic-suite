cmake_minimum_required(VERSION 3.22)

project(SEPTIC_SUITE VERSION 2.1.0 LANGUAGES C CXX)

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

# Neural Amp Modeler core (MIT) plays NAM captures, from TONE3000 or anywhere
# else. Built here as a plain static library; its own CMake project builds
# test tools we don't need. Eigen comes as a checksummed archive.
FetchContent_Declare(
    nam_core
    GIT_REPOSITORY https://github.com/sdatkinson/NeuralAmpModelerCore.git
    GIT_TAG d3189ed482ded880c128bf312941266c4fa5ceec
    GIT_SUBMODULES ""
    SOURCE_SUBDIR not-a-cmake-project)
FetchContent_Declare(
    eigen
    URL https://gitlab.com/libeigen/eigen/-/archive/bc3b39870ecb690a623a3f49149a358b95c5781d/eigen-bc3b39870ecb690a623a3f49149a358b95c5781d.tar.gz
    URL_HASH SHA256=5f6557d1aca6e959a4b955c55f2935261fd30de59c0c79e35bc6d5cbe1de22d1
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SOURCE_SUBDIR not-a-cmake-project)
FetchContent_MakeAvailable(nam_core eigen)

file(GLOB SEPTIC_NAM_SOURCES CONFIGURE_DEPENDS
    "${nam_core_SOURCE_DIR}/NAM/*.cpp"
    "${nam_core_SOURCE_DIR}/NAM/wavenet/*.cpp")
# An object library, not a static one: NAM registers each model architecture
# from a static initialiser, which a static-library link would drop.
add_library(septic_nam OBJECT ${SEPTIC_NAM_SOURCES})
target_include_directories(septic_nam SYSTEM PUBLIC
    "${nam_core_SOURCE_DIR}"
    "${nam_core_SOURCE_DIR}/NAM"
    "${nam_core_SOURCE_DIR}/Dependencies/nlohmann"
    "${eigen_SOURCE_DIR}")
target_compile_definitions(septic_nam PUBLIC NAM_SAMPLE_FLOAT NAM_ENABLE_A2_FAST)
set_target_properties(septic_nam PROPERTIES POSITION_INDEPENDENT_CODE ON CXX_STANDARD 20)
if(NOT MSVC)
    target_compile_options(septic_nam PRIVATE -O3 -w)
endif()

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
    Source/Common/PresetManager.cpp
    Source/Capture/CaptureSlot.cpp
    Source/Tone3000/Tone3000Api.cpp
    Source/Tone3000/LoopbackReceiver.cpp)

# TONE3000's publishable key identifies this app in sign-in flows. It is
# designed to ship inside apps (the secret key never does).
set(SEPTIC_T3K_CLIENT_ID "t3k_pub_aL-AGJnnpQcuHVHfRPjXDI2C54V2eBjs" CACHE STRING "TONE3000 publishable key")
target_compile_definitions(septic_shared INTERFACE SEPTIC_T3K_CLIENT_ID="${SEPTIC_T3K_CLIENT_ID}")

# Official TONE3000 logo assets, used unaltered as their brand rules require.
juce_add_binary_data(septic_assets SOURCES
    Resources/Tone3000/TONE3000-logo.png
    Resources/Tone3000/T3K-logo.png)
set_target_properties(septic_assets PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_link_libraries(septic_shared INTERFACE septic_assets)

function(septic_configure target)
    target_link_libraries(${target}
        PRIVATE
            septic_shared
            septic_nam
            juce::juce_audio_utils
            juce::juce_cryptography
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)
    target_compile_definitions(${target} PUBLIC
        JUCE_WEB_BROWSER=0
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
    NEEDS_CURL TRUE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    AU_MAIN_TYPE kAudioUnitType_Effect
    VST3_CATEGORIES Fx Distortion
    COPY_PLUGIN_AFTER_BUILD ${SEPTIC_COPY_AFTER_BUILD}
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Septic Rig plays your guitar through the audio interface input.")

target_sources(SepticRig PRIVATE
    Source/Rig/RigProcessor.cpp
    Source/Rig/RigEditor.cpp
    Source/Rig/ToneBrowser.cpp)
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
    NEEDS_CURL TRUE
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
    juce_add_console_app(SepticTests PRODUCT_NAME "Septic Tests" NEEDS_CURL TRUE)
    target_sources(SepticTests PRIVATE
        Tests/TestMain.cpp
        Source/Rig/RigProcessor.cpp
        Source/Rig/RigEditor.cpp
        Source/Rig/ToneBrowser.cpp
        Source/Throat/ThroatProcessor.cpp
        Source/Throat/ThroatEditor.cpp)
    target_link_libraries(SepticTests PRIVATE
        septic_shared
        septic_nam
        juce::juce_audio_utils
        juce::juce_cryptography
        juce::juce_dsp
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
    target_compile_definitions(SepticTests PRIVATE
        JUCE_WEB_BROWSER=0
        SEPTIC_TESTS=1
        JUCE_MODAL_LOOPS_PERMITTED=1
        SEPTIC_NAM_EXAMPLES="${nam_core_SOURCE_DIR}/example_models"
        JucePlugin_Name="Septic Tests"
        JucePlugin_IsSynth=0
        JucePlugin_WantsMidiInput=0
        JucePlugin_ProducesMidiOutput=0
        JucePlugin_IsMidiEffect=0)
    enable_testing()
    add_test(NAME dsp COMMAND SepticTests --check)

    # Offline renderer for listening tests and A/B comparisons against other
    # plugins (see Tools/README.md).
    juce_add_console_app(SepticRender PRODUCT_NAME "Septic Render" NEEDS_CURL TRUE)
    target_sources(SepticRender PRIVATE
        Tools/RenderHost.cpp
        Source/Rig/RigProcessor.cpp
        Source/Rig/RigEditor.cpp
        Source/Rig/ToneBrowser.cpp
        Source/Throat/ThroatProcessor.cpp
        Source/Throat/ThroatEditor.cpp)
    target_link_libraries(SepticRender PRIVATE
        septic_shared
        septic_nam
        juce::juce_cryptography
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_recommended_config_flags)
    target_compile_definitions(SepticRender PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_PLUGINHOST_AU=1
        JUCE_PLUGINHOST_VST3=1
        SEPTIC_TESTS=1
        JucePlugin_Name="Septic Render"
        JucePlugin_IsSynth=0
        JucePlugin_WantsMidiInput=0
        JucePlugin_ProducesMidiOutput=0
        JucePlugin_IsMidiEffect=0)
endif()
