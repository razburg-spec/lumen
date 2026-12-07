cmake_minimum_required(VERSION 3.22)

set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Universal binary")

project(ProPartnerRack VERSION 0.3.2 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

set(RACK_AAX_SDK_PATH "" CACHE PATH "Path to an Avid AAX SDK (optional, overrides JUCE's copy)")
set(RACK_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND RACK_FORMATS AU)
endif()
if(RACK_AAX_SDK_PATH)
    juce_set_aax_sdk_path("${RACK_AAX_SDK_PATH}")
endif()
if(APPLE OR WIN32)
    list(APPEND RACK_FORMATS AAX)
endif()
set(RBA_BUILD_VERSION "${PROJECT_VERSION}" CACHE STRING "CFBundleVersion of the built bundles")

# The Pro Partner Rack hosts no plug-in binaries: it compiles the pack's plug-ins' own sources,
# so every unit sounds exactly like the standalone plug-in.
juce_add_plugin(ProPartnerRack
    BUILD_VERSION "${RBA_BUILD_VERSION}"
    COMPANY_NAME "Raz Burg AudioCrafts"
    BUNDLE_ID "com.razburgaudiocrafts.propartnerrack"
    PLUGIN_MANUFACTURER_CODE Rzau
    PLUGIN_CODE Pprk
    FORMATS ${RACK_FORMATS}
    PRODUCT_NAME "Pro Partner Rack"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    AAX_CATEGORY AAX_ePlugInCategory_Dynamics
    VST3_CATEGORIES Fx Dynamics
    AU_MAIN_TYPE kAudioUnitType_Effect)

set(PACK_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/..)

# One binary-data target per unit, each in its own namespace.
macro(rack_unit_resources NAME DIR)
    file(GLOB _res ${PACK_ROOT}/${DIR}/Resources/render/*.jpg ${PACK_ROOT}/${DIR}/Resources/render/*.png)
    juce_add_binary_data(${NAME}Bin NAMESPACE ${NAME}Bin HEADER_NAME ${NAME}BinaryData.h
        SOURCES ${PACK_ROOT}/${DIR}/Resources/Manual.md
                ${PACK_ROOT}/${DIR}/Resources/fonts/GreatVibes-Regular.ttf
                ${PACK_ROOT}/${DIR}/Resources/fonts/Michroma-Regular.ttf
                ${_res})
    set_target_properties(${NAME}Bin PROPERTIES POSITION_INDEPENDENT_CODE TRUE)
endmacro()
rack_unit_resources(Gravity gravity)
rack_unit_resources(Vertex vertex)
rack_unit_resources(Razor razor)

# Each unit source file is compiled through a small generated wrapper that puts it in its namespace.
set(UNIT_WRAPPERS)
function(rack_unit NS BIN DIR)
    set(wrappers ${UNIT_WRAPPERS})
    foreach(src ${ARGN})
        set(SRC ${PACK_ROOT}/${DIR}/Source/${src})
        string(REPLACE "/" "_" flat ${src})
        set(out ${CMAKE_CURRENT_BINARY_DIR}/units/${NS}_${flat})
        configure_file(${CMAKE_CURRENT_SOURCE_DIR}/cmake/unit_wrapper.cpp.in ${out} @ONLY)
        list(APPEND wrappers ${out})
    endforeach()
    set(UNIT_WRAPPERS ${wrappers} PARENT_SCOPE)
endfunction()
rack_unit(gravity GravityBin gravity
    PluginProcessor.cpp PluginEditor.cpp CompactView.cpp Parameters.cpp dsp/GravityEngine.cpp
    gui/RbaLookAndFeel.cpp gui/Widgets.cpp gui/RackWidgets.cpp gui/Toolbar.cpp presets/FactoryPresets.cpp)
rack_unit(vertex VertexBin vertex
    PluginProcessor.cpp PluginEditor.cpp CompactView.cpp Parameters.cpp dsp/VertexEngine.cpp dsp/Loudness.cpp
    gui/RbaLookAndFeel.cpp gui/Widgets.cpp gui/RackWidgets.cpp gui/Toolbar.cpp gui/LoudnessScreen.cpp presets/FactoryPresets.cpp)
rack_unit(razor RazorBin razor
    PluginProcessor.cpp PluginEditor.cpp CompactView.cpp Parameters.cpp dsp/RazorEngine.cpp
    gui/RbaLookAndFeel.cpp gui/Widgets.cpp gui/RackWidgets.cpp gui/Toolbar.cpp gui/ClipScreen.cpp presets/FactoryPresets.cpp)

target_sources(ProPartnerRack PRIVATE
    Source/RackProcessor.cpp
    Source/RackEditor.cpp
    Source/GravityUnit.cpp
    Source/VertexUnit.cpp
    Source/RazorUnit.cpp
    ${UNIT_WRAPPERS}
    ${PACK_ROOT}/shared/rba/UpdateChecker.cpp
    ${PACK_ROOT}/shared/rba/UpdateBanner.cpp
    ${PACK_ROOT}/shared/rba/Activation.cpp
    ${PACK_ROOT}/shared/rba/Licence.cpp
    ${PACK_ROOT}/shared/rba/Guard.cpp
    ${PACK_ROOT}/shared/rba/ActivationPanel.cpp)
target_include_directories(ProPartnerRack PRIVATE Source Source/shim ${PACK_ROOT}/shared)

# Until the Pro Partner Pack goes on sale (Paddle subscriptions live), test builds run without the
# evaluation gaps, since the pack cannot be activated on the site yet. Turn ON for the release.
option(PRO_PACK_EVALUATION "Insert evaluation gaps while not activated" OFF)
target_compile_definitions(ProPartnerRack PUBLIC
    RBA_PRODUCT_SLUG=\"propartnerrack\"
    RBA_EVALUATION_GAPS=$<BOOL:${PRO_PACK_EVALUATION}>
    RBA_IN_RACK=1
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)
include(${PACK_ROOT}/shared/rba/Hardening.cmake)
rba_harden(ProPartnerRack)

target_link_libraries(ProPartnerRack
    PRIVATE GravityBin VertexBin RazorBin juce::juce_audio_utils juce::juce_dsp juce::juce_cryptography
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

option(RACK_SCREENSHOT_TOOL "Build the screenshot tool" OFF)
if(RACK_SCREENSHOT_TOOL)
    juce_add_console_app(RackScreenshot)
    target_sources(RackScreenshot PRIVATE tools/Screenshot.cpp)
    target_compile_definitions(RackScreenshot PRIVATE $<TARGET_PROPERTY:ProPartnerRack,COMPILE_DEFINITIONS>)
    target_include_directories(RackScreenshot PRIVATE $<TARGET_PROPERTY:ProPartnerRack,INCLUDE_DIRECTORIES>)
    target_link_libraries(RackScreenshot PRIVATE ProPartnerRack GravityBin VertexBin RazorBin juce::juce_audio_utils juce::juce_dsp juce::juce_cryptography)
endif()
