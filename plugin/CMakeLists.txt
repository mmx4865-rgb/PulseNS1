include(FetchContent)

# JUCE: use a local checkout if JUCE_DIR is given, otherwise fetch a pinned tag.
set(JUCE_DIR "" CACHE PATH "Path to a local JUCE checkout (optional)")
if(JUCE_DIR)
  add_subdirectory(${JUCE_DIR} ${CMAKE_BINARY_DIR}/juce EXCLUDE_FROM_ALL)
else()
  FetchContent_Declare(juce
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.9
    GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(juce)
endif()

juce_add_plugin(PulseNS1
  COMPANY_NAME "PulseNS1"
  BUNDLE_ID "com.pulsens1.denoiser"
  PLUGIN_MANUFACTURER_CODE Plns
  PLUGIN_CODE Pns1
  PRODUCT_NAME "PulseNS1"
  FORMATS VST3 Standalone
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT FALSE
  NEEDS_MIDI_OUTPUT FALSE
  IS_MIDI_EFFECT FALSE
  VST3_CATEGORIES Fx Restoration
  COPY_PLUGIN_AFTER_BUILD FALSE)

if(APPLE)
  # AU as well on macOS
  set_property(TARGET PulseNS1 APPEND PROPERTY JUCE_FORMATS AU)
endif()

target_sources(PulseNS1 PRIVATE
  Source/PluginProcessor.cpp
  Source/PluginEditor.cpp)

target_compile_definitions(PulseNS1 PUBLIC
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_VST3_CAN_REPLACE_VST2=0
  JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(PulseNS1
  PRIVATE vk_core juce::juce_audio_utils juce::juce_dsp
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags
         juce::juce_recommended_warning_flags)

# Host-side test: loads the built VST3 through JUCE's VST3 hosting.
option(PULSENS1_BUILD_HOST_TEST "Build the VST3 host test" OFF)
if(PULSENS1_BUILD_HOST_TEST)
  juce_add_console_app(vk_host_test PRODUCT_NAME "vk_host_test")
  target_sources(vk_host_test PRIVATE ${CMAKE_SOURCE_DIR}/tests/host_test/main.cpp)
  target_compile_definitions(vk_host_test PRIVATE
    JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
  target_link_libraries(vk_host_test PRIVATE juce::juce_audio_processors juce::juce_gui_basics
                        PUBLIC juce::juce_recommended_config_flags)
endif()
