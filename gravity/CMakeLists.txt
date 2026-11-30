cmake_minimum_required(VERSION 3.22)

# Must be set before project() to take effect.
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Universal binary")

project(Gravity VERSION 0.1.1 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE is downloaded automatically (or point FETCHCONTENT_SOURCE_DIR_JUCE at a local copy)
include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

# JUCE 8 ships the AAX SDK; point GRAVITY_AAX_SDK_PATH at a newer Avid SDK to override it.
set(GRAVITY_AAX_SDK_PATH "" CACHE PATH "Path to an Avid AAX SDK (optional, overrides JUCE's copy)")
set(GRAVITY_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND GRAVITY_FORMATS AU)
endif()
if(GRAVITY_AAX_SDK_PATH)
    juce_set_aax_sdk_path("${GRAVITY_AAX_SDK_PATH}")
endif()
if(APPLE OR WIN32)
    list(APPEND GRAVITY_FORMATS AAX)
endif()
message(STATUS "Gravity formats: ${GRAVITY_FORMATS}")

# CFBundleVersion: give every release build a unique value (e.g. -DRBA_BUILD_VERSION=1.0.0.202611191030)
# so hosts that cache plug-ins by version rescan after an update.
set(RBA_BUILD_VERSION "${PROJECT_VERSION}" CACHE STRING "CFBundleVersion of the built bundles")

juce_add_plugin(Gravity
    BUILD_VERSION "${RBA_BUILD_VERSION}"
    COMPANY_NAME "Raz Burg AudioCrafts"
    BUNDLE_ID "com.razburgaudiocrafts.gravity"
    PLUGIN_MANUFACTURER_CODE Rzau
    PLUGIN_CODE Grvt
    FORMATS ${GRAVITY_FORMATS}
    PRODUCT_NAME "Gravity"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    AAX_CATEGORY AAX_ePlugInCategory_Dynamics
    VST3_CATEGORIES Fx Dynamics
    AU_MAIN_TYPE kAudioUnitType_Effect)

target_sources(Gravity PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/CompactView.cpp
    Source/Parameters.cpp
    Source/dsp/GravityEngine.cpp
    Source/gui/RbaLookAndFeel.cpp
    Source/gui/Widgets.cpp
    Source/gui/RackWidgets.cpp
    Source/gui/Toolbar.cpp
    Source/presets/FactoryPresets.cpp
    ../shared/rba/UpdateChecker.cpp
    ../shared/rba/UpdateBanner.cpp
    ../shared/rba/Activation.cpp
    ../shared/rba/Licence.cpp
    ../shared/rba/Guard.cpp
    ../shared/rba/ActivationPanel.cpp)
target_include_directories(Gravity PRIVATE ../shared)

# The built-in user guide (also published on the website).
juce_add_binary_data(GravityData SOURCES Resources/Manual.md Resources/fonts/GreatVibes-Regular.ttf Resources/fonts/Michroma-Regular.ttf
    Resources/render/panel.jpg Resources/render/strip.jpg Resources/render/knob96.png Resources/render/knob66.png Resources/render/knob46.png
    Resources/render/toggle_up.png Resources/render/toggle_down.png Resources/render/key_up.png Resources/render/key_down.png)

# Until the Pro Partner Pack goes on sale (Paddle subscriptions live), test builds run without the
# evaluation gaps, since the pack cannot be activated on the site yet. Turn ON for the release.
option(PRO_PACK_EVALUATION "Insert evaluation gaps while not activated" OFF)
target_compile_definitions(Gravity PUBLIC
    RBA_PRODUCT_SLUG=\"gravity\"
    RBA_EVALUATION_GAPS=$<BOOL:${PRO_PACK_EVALUATION}>
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)
include(${CMAKE_CURRENT_SOURCE_DIR}/../shared/rba/Hardening.cmake)
rba_harden(Gravity)

target_link_libraries(Gravity
    PRIVATE GravityData juce::juce_audio_utils juce::juce_dsp juce::juce_cryptography
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# Optional: renders the interface to PNG/JPG (cmake -DGRAVITY_SCREENSHOT_TOOL=ON, target GravityScreenshot).
option(GRAVITY_SCREENSHOT_TOOL "Build the screenshot tool" OFF)
if(GRAVITY_SCREENSHOT_TOOL)
    juce_add_console_app(GravityScreenshot)
    target_sources(GravityScreenshot PRIVATE tools/Screenshot.cpp)
    target_compile_definitions(GravityScreenshot PRIVATE $<TARGET_PROPERTY:Gravity,COMPILE_DEFINITIONS>)
    target_include_directories(GravityScreenshot PRIVATE $<TARGET_PROPERTY:Gravity,INCLUDE_DIRECTORIES>)
    target_link_libraries(GravityScreenshot PRIVATE Gravity GravityData juce::juce_audio_utils juce::juce_dsp juce::juce_cryptography)
endif()

# Backward-compatibility test: every golden state in test/state-fixtures must load
# correctly in this build (cmake -DGRAVITY_STATE_TEST=ON, target GravityStateTest).
option(GRAVITY_STATE_TEST "Build the saved-state compatibility test" OFF)
if(GRAVITY_STATE_TEST)
    juce_add_console_app(GravityStateTest)
    target_sources(GravityStateTest PRIVATE ../shared/rba/StateCompatTest.cpp)
    target_compile_definitions(GravityStateTest PRIVATE $<TARGET_PROPERTY:Gravity,COMPILE_DEFINITIONS>
        RBA_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/test/state-fixtures")
    target_include_directories(GravityStateTest PRIVATE $<TARGET_PROPERTY:Gravity,INCLUDE_DIRECTORIES>)
    target_link_libraries(GravityStateTest PRIVATE Gravity GravityData)
endif()
