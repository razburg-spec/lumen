cmake_minimum_required(VERSION 3.22)

# Must be set before project() to take effect.
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Universal binary")

project(Keel VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE is downloaded automatically (or point FETCHCONTENT_SOURCE_DIR_JUCE at a local copy)
include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

# JUCE 8 ships the AAX SDK; point KEEL_AAX_SDK_PATH at a newer Avid SDK to override it.
set(KEEL_AAX_SDK_PATH "" CACHE PATH "Path to an Avid AAX SDK (optional, overrides JUCE's copy)")
set(KEEL_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND KEEL_FORMATS AU)
endif()
if(KEEL_AAX_SDK_PATH)
    juce_set_aax_sdk_path("${KEEL_AAX_SDK_PATH}")
endif()
if(APPLE OR WIN32)
    list(APPEND KEEL_FORMATS AAX)
endif()
message(STATUS "Keel formats: ${KEEL_FORMATS}")

# CFBundleVersion: give every release build a unique value (e.g. -DRBA_BUILD_VERSION=1.0.0.202611191030)
# so hosts that cache plug-ins by version rescan after an update.
set(RBA_BUILD_VERSION "${PROJECT_VERSION}" CACHE STRING "CFBundleVersion of the built bundles")

juce_add_plugin(Keel
    BUILD_VERSION "${RBA_BUILD_VERSION}"
    COMPANY_NAME "Raz Burg AudioCrafts"
    BUNDLE_ID "com.razburgaudiocrafts.keel"
    PLUGIN_MANUFACTURER_CODE Rzau
    PLUGIN_CODE Keel
    FORMATS ${KEEL_FORMATS}
    PRODUCT_NAME "Keel"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    AAX_CATEGORY AAX_ePlugInCategory_Dynamics
    VST3_CATEGORIES Fx Dynamics EQ
    AU_MAIN_TYPE kAudioUnitType_Effect)

target_sources(Keel PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/Parameters.cpp
    Source/dsp/KeelEngine.cpp
    Source/gui/RbaLookAndFeel.cpp
    Source/gui/Widgets.cpp
    Source/gui/KeelScreen.cpp
    ../shared/obsidian/Obsidian.cpp
    Source/gui/Toolbar.cpp
    Source/presets/FactoryPresets.cpp
    ../shared/rba/UpdateChecker.cpp
    ../shared/rba/UpdateBanner.cpp
    ../shared/rba/Activation.cpp
    ../shared/rba/Licence.cpp
    ../shared/rba/Guard.cpp
    ../shared/rba/ActivationPanel.cpp)
target_include_directories(Keel PRIVATE ../shared)

# The built-in user guide (also published on the website).
file(GLOB KEEL_RENDERS ${CMAKE_CURRENT_SOURCE_DIR}/Resources/render/*.png ${CMAKE_CURRENT_SOURCE_DIR}/Resources/render/*.jpg)
juce_add_binary_data(KeelData SOURCES Resources/Manual.md
    ../shared/obsidian/fonts/InterDisplay-Light.otf ../shared/obsidian/fonts/Inter-SemiBold.otf
    ../shared/obsidian/fonts/Inter-Medium.otf ../shared/obsidian/fonts/JetBrainsMono-Regular.ttf
    ${KEEL_RENDERS})

# Keel is part of the Surgical Partner Pack (with Velum and Matte), in the same subscription as the Pro Partner Pack. Until
# subscriptions are live, test builds run without the evaluation gaps. Turn ON for the release.
option(PRO_PACK_EVALUATION "Insert evaluation gaps while not activated" OFF)
target_compile_definitions(Keel PUBLIC
    RBA_PRODUCT_SLUG=\"keel\"
    RBA_EVALUATION_GAPS=$<BOOL:${PRO_PACK_EVALUATION}>
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)
include(${CMAKE_CURRENT_SOURCE_DIR}/../shared/rba/Hardening.cmake)
rba_harden(Keel)

target_link_libraries(Keel
    PRIVATE KeelData juce::juce_audio_utils juce::juce_dsp juce::juce_cryptography
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# Optional: renders the interface to PNG/JPG (cmake -DKEEL_SCREENSHOT_TOOL=ON, target KeelScreenshot).
option(KEEL_SCREENSHOT_TOOL "Build the screenshot tool" OFF)
if(KEEL_SCREENSHOT_TOOL)
    juce_add_console_app(KeelScreenshot)
    target_sources(KeelScreenshot PRIVATE tools/Screenshot.cpp)
    target_compile_definitions(KeelScreenshot PRIVATE $<TARGET_PROPERTY:Keel,COMPILE_DEFINITIONS>)
    target_include_directories(KeelScreenshot PRIVATE $<TARGET_PROPERTY:Keel,INCLUDE_DIRECTORIES>)
    target_link_libraries(KeelScreenshot PRIVATE Keel KeelData juce::juce_audio_utils juce::juce_dsp juce::juce_cryptography)
endif()

# Backward-compatibility test: every golden state in test/state-fixtures must load
# correctly in this build (cmake -DKEEL_STATE_TEST=ON, target KeelStateTest).
option(KEEL_STATE_TEST "Build the saved-state compatibility test" OFF)
if(KEEL_STATE_TEST)
    juce_add_console_app(KeelStateTest)
    target_sources(KeelStateTest PRIVATE ../shared/rba/StateCompatTest.cpp)
    target_compile_definitions(KeelStateTest PRIVATE $<TARGET_PROPERTY:Keel,COMPILE_DEFINITIONS>
        RBA_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/test/state-fixtures")
    target_include_directories(KeelStateTest PRIVATE $<TARGET_PROPERTY:Keel,INCLUDE_DIRECTORIES>)
    target_link_libraries(KeelStateTest PRIVATE Keel KeelData)
endif()
