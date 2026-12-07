cmake_minimum_required(VERSION 3.22)
project(GravityRenderTest VERSION 0.1.0)
set(CMAKE_CXX_STANDARD 20)
add_subdirectory(${JUCE_DIR} juce)
juce_add_console_app(GravityRenderTest)
target_sources(GravityRenderTest PRIVATE RenderTest.cpp ../Source/Parameters.cpp ../Source/dsp/GravityEngine.cpp)
target_compile_definitions(GravityRenderTest PRIVATE JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0)
target_include_directories(GravityRenderTest PRIVATE ../../shared)
target_link_libraries(GravityRenderTest PRIVATE juce::juce_audio_processors juce::juce_dsp
  juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

# Bit-exact stereo/mono fingerprint (proves the Immersive work leaves stereo and mono unchanged).
juce_add_console_app(GravityGolden)
target_sources(GravityGolden PRIVATE Golden.cpp ../Source/dsp/GravityEngine.cpp)
target_compile_definitions(GravityGolden PRIVATE JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0)
target_include_directories(GravityGolden PRIVATE ../../shared)
target_link_libraries(GravityGolden PRIVATE juce::juce_audio_processors juce::juce_dsp juce::juce_recommended_config_flags)
