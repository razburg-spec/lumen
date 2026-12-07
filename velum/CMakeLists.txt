cmake_minimum_required(VERSION 3.22)

# Must be set before project() to take effect.
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Universal binary")

project(Velum VERSION 0.2.2 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE is downloaded automatically (or point FETCHCONTENT_SOURCE_DIR_JUCE at a local copy)
include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

# JUCE 8 ships the AAX SDK; point VELUM_AAX_SDK_PATH at a newer Avid SDK to override it.
set(VELUM_AAX_SDK_PATH "" CACHE PATH "Path to an Avid AAX SDK (optional, overrides JUCE's copy)")
set(VELUM_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND VELUM_FORMATS AU)
endif()
if(VELUM_AAX_SDK_PATH)
    juce_set_aax_sdk_path("${VELUM_AAX_SDK_PATH}")
endif()
if(APPLE OR WIN32)
    list(APPEND VELUM_FORMATS AAX)
endif()
message(STATUS "Velum formats: ${VELUM_FORMATS}")

# CFBundleVersion: give every release build a unique value (e.g. -DRBA_BUILD_VERSION=1.0.0.202611191030)
# so hosts that cache plug-ins by version rescan after an update.
set(RBA_BUILD_VERSION "${PROJECT_VERSION}" CACHE STRING "CFBundleVersion of the built bundles")

juce_add_plugin(Velum
    BUILD_VERSION "${RBA_BUILD_VERSION}"
    COMPANY_NAME "Raz Burg AudioCrafts"
    BUNDLE_ID "com.razburgaudiocrafts.velum"
    PLUGIN_MANUFACTURER_CODE Rzau
    PLUGIN_CODE Vlum
    FORMATS ${VELUM_FORMATS}
    PRODUCT_NAME "Velum"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    AAX_CATEGORY AAX_ePlugInCategory_Dynamics
    VST3_CATEGORIES Fx Dynamics
    AU_MAIN_TYPE kAudioUnitType_Effect)

target_sources(Velum PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/Parameters.cpp
    Source/dsp/VelumEngine.cpp
    Source/gui/VelumScreen.cpp
    Source/gui/RbaLookAndFeel.cpp
    Source/gui/Widgets.cpp
    Source/gui/Toolbar.cpp
    Source/presets/FactoryPresets.cpp
    ../shared/obsidian/Obsidian.cpp
    ../shared/rba/UpdateChecker.cpp
    ../shared/rba/UpdateBanner.cpp
    ../shared/rba/Activation.cpp
    ../shared/rba/Licence.cpp
    ../shared/rba/Guard.cpp
    ../shared/rba/ActivationPanel.cpp)
target_include_directories(Velum PRIVATE ../shared)

# The built-in user guide (also published on the website).
file(GLOB VELUM_RENDERS ${CMAKE_CURRENT_SOURCE_DIR}/Resources/render/*.png ${CMAKE_CURRENT_SOURCE_DIR}/Resources/render/*.jpg)
juce_add_binary_data(VelumData SOURCES Resources/Manual.md
    ../shared/obsidian/fonts/InterDisplay-Light.otf ../shared/obsidian/fonts/Inter-SemiBold.otf
    ../shared/obsidian/fonts/Inter-Medium.otf ../shared/obsidian/fonts/JetBrainsMono-Regular.ttf
    ${VELUM_RENDERS})

# Until the Pro Partner Pack goes on sale (Paddle subscriptions live), test builds run without the
# evaluation gaps, since the pack cannot be activated on the site yet. Turn ON for the release.
option(PRO_PACK_EVALUATION "Insert evaluation gaps while not activated" OFF)
target_compile_definitions(Velum PUBLIC
    RBA_PRODUCT_SLUG=\"velum\"
    RBA_EVALUATION_GAPS=$<BOOL:${PRO_PACK_EVALUATION}>
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)
include(${CMAKE_CURRENT_SOURCE_DIR}/../shared/rba/Hardening.cmake)
rba_harden(Velum)

target_link_libraries(Velum
    PRIVATE VelumData juce::juce_audio_utils juce::juce_dsp juce::juce_cryptography
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# Optional: renders the interface to PNG/JPG (cmake -DVELUM_SCREENSHOT_TOOL=ON, target VelumScreenshot).
option(VELUM_SCREENSHOT_TOOL "Build the screenshot tool" OFF)
if(VELUM_SCREENSHOT_TOOL)
    juce_add_console_app(VelumScreenshot)
    target_sources(VelumScreenshot PRIVATE tools/Screenshot.cpp)
    target_compile_definitions(VelumScreenshot PRIVATE $<TARGET_PROPERTY:Velum,COMPILE_DEFINITIONS>)
    target_include_directories(VelumScreenshot PRIVATE $<TARGET_PROPERTY:Velum,INCLUDE_DIRECTORIES>)
    target_link_libraries(VelumScreenshot PRIVATE Velum VelumData juce::juce_audio_utils juce::juce_dsp juce::juce_cryptography)
endif()

# Backward-compatibility test: every golden state in test/state-fixtures must load
# correctly in this build (cmake -DVELUM_STATE_TEST=ON, target VelumStateTest).
option(VELUM_STATE_TEST "Build the saved-state compatibility test" OFF)
if(VELUM_STATE_TEST)
    juce_add_console_app(VelumStateTest)
    target_sources(VelumStateTest PRIVATE ../shared/rba/StateCompatTest.cpp)
    target_compile_definitions(VelumStateTest PRIVATE $<TARGET_PROPERTY:Velum,COMPILE_DEFINITIONS>
        RBA_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/test/state-fixtures")
    target_include_directories(VelumStateTest PRIVATE $<TARGET_PROPERTY:Velum,INCLUDE_DIRECTORIES>)
    target_link_libraries(VelumStateTest PRIVATE Velum VelumData)
endif()
