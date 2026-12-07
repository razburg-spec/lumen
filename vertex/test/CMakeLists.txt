cmake_minimum_required(VERSION 3.22)
project(VertexRenderTest VERSION 0.1.0)
set(CMAKE_CXX_STANDARD 20)
add_subdirectory(${JUCE_DIR} juce)
juce_add_console_app(VertexRenderTest)
target_sources(VertexRenderTest PRIVATE RenderTest.cpp ../Source/Parameters.cpp ../Source/dsp/VertexEngine.cpp ../Source/dsp/Loudness.cpp)
target_compile_definitions(VertexRenderTest PRIVATE JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0)
target_include_directories(VertexRenderTest PRIVATE ../../shared)
target_link_libraries(VertexRenderTest PRIVATE juce::juce_audio_processors juce::juce_dsp
  juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

# Bit-exact fingerprint of the mono/stereo output (proves multichannel work leaves stereo untouched).
juce_add_console_app(VertexGolden)
target_sources(VertexGolden PRIVATE Golden.cpp ../Source/dsp/VertexEngine.cpp ../Source/dsp/Loudness.cpp)
target_compile_definitions(VertexGolden PRIVATE JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0)
target_include_directories(VertexGolden PRIVATE ../../shared)
target_link_libraries(VertexGolden PRIVATE juce::juce_audio_processors juce::juce_dsp juce::juce_recommended_config_flags)
