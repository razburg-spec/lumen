cmake_minimum_required(VERSION 3.22)
project(MatteRenderTest VERSION 0.1.0)
set(CMAKE_CXX_STANDARD 20)
add_subdirectory(${JUCE_DIR} juce)
juce_add_console_app(MatteRenderTest)
target_sources(MatteRenderTest PRIVATE RenderTest.cpp ../Source/Parameters.cpp ../Source/dsp/MatteEngine.cpp
  ../../eq/Source/dsp/LinearConvolver.cpp ../../shared/resonance/ResonanceAnalyzer.cpp)
target_include_directories(MatteRenderTest PRIVATE ../../shared)
target_compile_definitions(MatteRenderTest PRIVATE JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0)
target_link_libraries(MatteRenderTest PRIVATE juce::juce_audio_processors juce::juce_dsp
  juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
