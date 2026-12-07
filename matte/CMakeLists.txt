cmake_minimum_required(VERSION 3.22)

# Must be set before project() to take effect.
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Universal binary")

project(Matte VERSION 0.1.1 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE is downloaded automatically (or point FETCHCONTENT_SOURCE_DIR_JUCE at a local copy)
include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

# JUCE 8 ships the AAX SDK; point MATTE_AAX_SDK_PATH at a newer Avid SDK to override it.
set(MATTE_AAX_SDK_PATH "" CACHE PATH "Path to an Avid AAX SDK (optional, overrides JUCE's copy)")
set(MATTE_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND MATTE_FORMATS AU)
endif()
if(MATTE_AAX_SDK_PATH)
    juce_set_aax_sdk_path("${MATTE_AAX_SDK_PATH}")
endif()
if(APPLE OR WIN32)
    list(APPEND MATTE_FORMATS AAX)
endif()
message(STATUS "Matte formats: ${MATTE_FORMATS}")

# CFBundleVersion: give every release build a unique value (e.g. -DRBA_BUILD_VERSION=1.0.0.202611191030)
# so hosts that cache plug-ins by version rescan after an update.
set(RBA_BUILD_VERSION "${PROJECT_VERSION}" CACHE STRING "CFBundleVersion of the built bundles")

juce_add_plugin(Matte
    BUILD_VERSION "${RBA_BUILD_VERSION}"
    COMPANY_NAME "Raz Burg AudioCrafts"
    BUNDLE_ID "com.razburgaudiocrafts.matte"
    PLUGIN_MANUFACTURER_CODE Rzau
    PLUGIN_CODE Mtte
    FORMATS ${MATTE_FORMATS}
    PRODUCT_NAME "Matte"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    AAX_CATEGORY AAX_ePlugInCategory_EQ
    VST3_CATEGORIES Fx EQ Dynamics
    AU_MAIN_TYPE kAudioUnitType_Effect)

target_sources(Matte PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/Parameters.cpp
    Source/dsp/MatteEngine.cpp
    ../eq/Source/dsp/LinearConvolver.cpp
    ../shared/resonance/ResonanceAnalyzer.cpp
    Source/gui/RbaLookAndFeel.cpp
    Source/gui/Widgets.cpp
    Source/gui/MatteScreen.cpp
    ../shared/obsidian/Obsidian.cpp
    Source/gui/Toolbar.cpp
    Source/presets/FactoryPresets.cpp
    ../shared/rba/UpdateChecker.cpp
    ../shared/rba/UpdateBanner.cpp
    ../shared/rba/Activation.cpp
    ../shared/rba/Licence.cpp
    ../shared/rba/Guard.cpp
    ../shared/rba/ActivationPanel.cpp)
target_include_directories(Matte PRIVATE ../shared)

# The built-in user guide (also published on the website).
file(GLOB MATTE_RENDERS ${CMAKE_CURRENT_SOURCE_DIR}/Resources/render/*.png ${CMAKE_CURRENT_SOURCE_DIR}/Resources/render/*.jpg)
juce_add_binary_data(MatteData SOURCES Resources/Manual.md
    ../shared/obsidian/fonts/InterDisplay-Light.otf ../shared/obsidian/fonts/Inter-SemiBold.otf
    ../shared/obsidian/fonts/Inter-Medium.otf ../shared/obsidian/fonts/JetBrainsMono-Regular.ttf
    ${MATTE_RENDERS})

# Matte is part of the Surgical Partner Pack, in the same subscription as the Pro Partner Pack. Until
# subscriptions are live, test builds run without the evaluation gaps. Turn ON for the release.
option(PRO_PACK_EVALUATION "Insert evaluation gaps while not activated" OFF)
target_compile_definitions(Matte PUBLIC
    RBA_PRODUCT_SLUG=\"matte\"
    RBA_EVALUATION_GAPS=$<BOOL:${PRO_PACK_EVALUATION}>
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)
include(${CMAKE_CURRENT_SOURCE_DIR}/../shared/rba/Hardening.cmake)
rba_harden(Matte)

target_link_libraries(Matte
    PRIVATE MatteData juce::juce_audio_utils juce::juce_dsp juce::juce_cryptography
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# Optional: renders the interface to PNG/JPG (cmake -DMATTE_SCREENSHOT_TOOL=ON, target MatteScreenshot).
option(MATTE_SCREENSHOT_TOOL "Build the screenshot tool" OFF)
if(MATTE_SCREENSHOT_TOOL)
    juce_add_console_app(MatteScreenshot)
    target_sources(MatteScreenshot PRIVATE tools/Screenshot.cpp)
    target_compile_definitions(MatteScreenshot PRIVATE $<TARGET_PROPERTY:Matte,COMPILE_DEFINITIONS>)
    target_include_directories(MatteScreenshot PRIVATE $<TARGET_PROPERTY:Matte,INCLUDE_DIRECTORIES>)
    target_link_libraries(MatteScreenshot PRIVATE Matte MatteData juce::juce_audio_utils juce::juce_dsp juce::juce_cryptography)
endif()

# Backward-compatibility test: every golden state in test/state-fixtures must load
# correctly in this build (cmake -DMATTE_STATE_TEST=ON, target MatteStateTest).
option(MATTE_STATE_TEST "Build the saved-state compatibility test" OFF)
if(MATTE_STATE_TEST)
    juce_add_console_app(MatteStateTest)
    target_sources(MatteStateTest PRIVATE ../shared/rba/StateCompatTest.cpp)
    target_compile_definitions(MatteStateTest PRIVATE $<TARGET_PROPERTY:Matte,COMPILE_DEFINITIONS>
        RBA_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/test/state-fixtures")
    target_include_directories(MatteStateTest PRIVATE $<TARGET_PROPERTY:Matte,INCLUDE_DIRECTORIES>)
    target_link_libraries(MatteStateTest PRIVATE Matte MatteData)
endif()
