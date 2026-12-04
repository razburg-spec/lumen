cmake_minimum_required(VERSION 3.22)

# Must be set before project() to take effect.
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Universal binary")

project(Lumen VERSION 0.5.5 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE is downloaded automatically (or point FETCHCONTENT_SOURCE_DIR_JUCE at a local copy)
include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

# JUCE 8 ships the AAX SDK; point LUMEN_AAX_SDK_PATH at a newer Avid SDK to override it.
set(LUMEN_AAX_SDK_PATH "" CACHE PATH "Path to an Avid AAX SDK (optional, overrides JUCE's copy)")
set(LUMEN_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND LUMEN_FORMATS AU)
endif()
if(LUMEN_AAX_SDK_PATH)
    juce_set_aax_sdk_path("${LUMEN_AAX_SDK_PATH}")
endif()
if(APPLE OR WIN32)
    list(APPEND LUMEN_FORMATS AAX)
endif()
message(STATUS "Lumen formats: ${LUMEN_FORMATS}")

# CFBundleVersion: give every release build a unique value (e.g. -DRBA_BUILD_VERSION=1.2.3.202611181930)
# so hosts that cache plug-ins by version rescan after an update.
set(RBA_BUILD_VERSION "${PROJECT_VERSION}" CACHE STRING "CFBundleVersion of the built bundles")

juce_add_plugin(Lumen
    BUILD_VERSION "${RBA_BUILD_VERSION}"
    COMPANY_NAME "Raz Burg AudioCrafts"
    BUNDLE_ID "com.razburgaudiocrafts.lumen"
    PLUGIN_MANUFACTURER_CODE Rzau
    PLUGIN_CODE Lumn
    FORMATS ${LUMEN_FORMATS}
    PRODUCT_NAME "Lumen"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    AAX_CATEGORY AAX_ePlugInCategory_Reverb
    VST3_CATEGORIES Fx Reverb Delay
    AU_MAIN_TYPE kAudioUnitType_Effect)

target_sources(Lumen PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/Parameters.cpp
    Source/dsp/DelayEngine.cpp
    Source/dsp/ShimmerEngine.cpp
    Source/dsp/ReverbEngine.cpp
    Source/dsp/FdnReverb.cpp
    Source/dsp/ChamberReverb.cpp
    Source/dsp/RingHall.cpp
    Source/dsp/Router.cpp
    Source/gui/LumenLookAndFeel.cpp
    Source/gui/Widgets.cpp
    Source/gui/Display.cpp
    Source/gui/Sections.cpp
    Source/gui/Toolbar.cpp
    Source/presets/FactoryPresets.cpp
    shared/rba/UpdateChecker.cpp
    shared/rba/UpdateBanner.cpp
    shared/rba/Activation.cpp
    shared/rba/Licence.cpp
    shared/rba/Guard.cpp
    shared/rba/ActivationPanel.cpp)
target_include_directories(Lumen PRIVATE shared)

# The built-in user guide (also published on the website).
juce_add_binary_data(LumenData SOURCES Resources/Manual.md)

target_compile_definitions(Lumen PUBLIC
    RBA_PRODUCT_SLUG=\"lumen\"
    RBA_LEGACY_ACTIVATION_UNTIL=1803859200000LL   # 2027-03-01: activations from before signed licences
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)
include(${CMAKE_CURRENT_SOURCE_DIR}/shared/rba/Hardening.cmake)
rba_harden(Lumen)

target_link_libraries(Lumen
    PRIVATE LumenData juce::juce_audio_utils juce::juce_dsp juce::juce_cryptography
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# Optional: renders the interface to JPG (cmake -DLUMEN_SCREENSHOT_TOOL=ON, target LumenScreenshot).
option(LUMEN_SCREENSHOT_TOOL "Build the screenshot tool" OFF)
if(LUMEN_SCREENSHOT_TOOL)
    juce_add_console_app(LumenScreenshot)
    target_sources(LumenScreenshot PRIVATE tools/Screenshot.cpp)
    target_compile_definitions(LumenScreenshot PRIVATE $<TARGET_PROPERTY:Lumen,COMPILE_DEFINITIONS>)
    target_include_directories(LumenScreenshot PRIVATE $<TARGET_PROPERTY:Lumen,INCLUDE_DIRECTORIES>)
    target_link_libraries(LumenScreenshot PRIVATE Lumen LumenData juce::juce_audio_utils juce::juce_dsp juce::juce_cryptography)
endif()

# Backward-compatibility test: every golden state in test/state-fixtures must load
# correctly in this build (cmake -DLUMEN_STATE_TEST=ON, target LumenStateTest).
option(LUMEN_STATE_TEST "Build the saved-state compatibility test" OFF)
if(LUMEN_STATE_TEST)
    juce_add_console_app(LumenStateTest)
    target_sources(LumenStateTest PRIVATE shared/rba/StateCompatTest.cpp)
    target_compile_definitions(LumenStateTest PRIVATE $<TARGET_PROPERTY:Lumen,COMPILE_DEFINITIONS>
        RBA_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/test/state-fixtures")
    target_include_directories(LumenStateTest PRIVATE $<TARGET_PROPERTY:Lumen,INCLUDE_DIRECTORIES>)
    target_link_libraries(LumenStateTest PRIVATE Lumen LumenData)
endif()

