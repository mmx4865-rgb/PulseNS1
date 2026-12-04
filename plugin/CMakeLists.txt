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

# AU (Logic Pro / GarageBand) on macOS. Formats must be known to juce_add_plugin:
# appending to JUCE_FORMATS afterwards does not create the AU target.
set(PULSENS1_FORMATS VST3 Standalone)
if(APPLE)
  list(APPEND PULSENS1_FORMATS AU)
endif()

juce_add_plugin(PulseNS1
  COMPANY_NAME "PulseNS1"
  BUNDLE_ID "com.pulsens1.denoiser"
  PLUGIN_MANUFACTURER_CODE Plns
  PLUGIN_CODE Pns1
  PRODUCT_NAME "PulseNS1"
  FORMATS ${PULSENS1_FORMATS}
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT FALSE
  NEEDS_MIDI_OUTPUT FALSE
  IS_MIDI_EFFECT FALSE
  VST3_CATEGORIES Fx Restoration
  COPY_PLUGIN_AFTER_BUILD FALSE)

# Fonts (SIL Open Font License, see Resources/fonts/OFL-*.txt).
# IBM Plex Sans KR is subset to ASCII + the 2,350 KS X 1001 Hangul syllables.
juce_add_binary_data(PulseNS1Fonts SOURCES
  Resources/fonts/BarlowCondensed-SemiBold.ttf
  Resources/fonts/BarlowCondensed-Bold.ttf
  Resources/fonts/IBMPlexMono-Regular.ttf
  Resources/fonts/IBMPlexMono-Medium.ttf
  Resources/fonts/IBMPlexSansKR-Regular.ttf
  Resources/fonts/IBMPlexSansKR-SemiBold.ttf
  Resources/fonts/Inter-Light.ttf
  Resources/fonts/Inter-Regular.ttf
  Resources/fonts/Inter-Medium.ttf)

set(PULSENS1_UI_SOURCES
  Source/PluginEditor.cpp
  Source/ConsoleUI.cpp
  Source/ThemeVintage.cpp
  Source/ThemeGlass.cpp
  Source/ThemeCream.cpp
  Source/ThemeNeon.cpp)

target_sources(PulseNS1 PRIVATE
  Source/PluginProcessor.cpp
  ${PULSENS1_UI_SOURCES})

target_compile_definitions(PulseNS1 PUBLIC
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_VST3_CAN_REPLACE_VST2=0
  JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(PulseNS1
  PRIVATE vk_core PulseNS1Fonts juce::juce_audio_utils juce::juce_dsp
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags
         juce::juce_recommended_warning_flags)

# Host-side test: loads the built VST3 through JUCE's VST3 hosting.
option(PULSENS1_BUILD_HOST_TEST "Build the VST3 host test" OFF)
if(PULSENS1_BUILD_HOST_TEST)
  juce_add_console_app(vk_host_test PRODUCT_NAME "vk_host_test")
  target_sources(vk_host_test PRIVATE ${CMAKE_SOURCE_DIR}/tests/host_test/main.cpp)
  target_compile_definitions(vk_host_test PRIVATE
    JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
  target_link_libraries(vk_host_test PRIVATE juce::juce_audio_processors juce::juce_gui_basics
                        PUBLIC juce::juce_recommended_config_flags)
endif()

# UI test: builds the processor + editor directly (no plugin wrapper), renders
# the editor to PNG and drives the type-in readouts.
if(PULSENS1_BUILD_HOST_TEST)
  juce_add_console_app(vk_ui_test PRODUCT_NAME "vk_ui_test")
  target_sources(vk_ui_test PRIVATE
    ${CMAKE_SOURCE_DIR}/tests/ui_test/main.cpp
    Source/PluginProcessor.cpp ${PULSENS1_UI_SOURCES})
  target_include_directories(vk_ui_test PRIVATE Source)
  target_compile_definitions(vk_ui_test PRIVATE
    JucePlugin_Name="PulseNS1" JucePlugin_VersionString="${PROJECT_VERSION}"
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1 PULSENS1_UI_TEST=1)
  target_link_libraries(vk_ui_test PRIVATE vk_core PulseNS1Fonts juce::juce_audio_utils juce::juce_dsp juce::juce_audio_formats
                        PUBLIC juce::juce_recommended_config_flags)
endif()

# StudioPulse (OBS obs-vst3) host test: loads the VST3 with the Steinberg SDK
# hosting classes in the same order as StudioPulse and checks layouts, latency,
# state, bypass and re-activation while processing. Linux only (module_linux).
if(PULSENS1_BUILD_HOST_TEST AND UNIX AND NOT APPLE)
  include(FetchContent)
  set(_vst3tag v3.8.1_build_84)
  foreach(_part base pluginterfaces public.sdk)
    string(REPLACE "." "_" _repo ${_part})
    FetchContent_Declare(vst3_${_repo}
      GIT_REPOSITORY https://github.com/steinbergmedia/vst3_${_repo}.git
      GIT_TAG ${_vst3tag}
      GIT_SHALLOW TRUE
      SOURCE_DIR ${CMAKE_BINARY_DIR}/vst3sdk/${_part}
      SOURCE_SUBDIR do-not-build)
    FetchContent_MakeAvailable(vst3_${_repo})
  endforeach()
  set(_s ${CMAKE_BINARY_DIR}/vst3sdk)
  add_executable(vk_obs_host_test
    ${CMAKE_SOURCE_DIR}/tests/obs_host_test/main.cpp
    ${_s}/pluginterfaces/base/coreiids.cpp ${_s}/pluginterfaces/base/funknown.cpp
    ${_s}/public.sdk/source/common/commonstringconvert.cpp ${_s}/public.sdk/source/common/memorystream.cpp
    ${_s}/public.sdk/source/common/threadchecker_linux.cpp
    ${_s}/public.sdk/source/vst/hosting/connectionproxy.cpp ${_s}/public.sdk/source/vst/hosting/eventlist.cpp
    ${_s}/public.sdk/source/vst/hosting/hostclasses.cpp ${_s}/public.sdk/source/vst/hosting/module.cpp
    ${_s}/public.sdk/source/vst/hosting/module_linux.cpp ${_s}/public.sdk/source/vst/hosting/parameterchanges.cpp
    ${_s}/public.sdk/source/vst/hosting/pluginterfacesupport.cpp ${_s}/public.sdk/source/vst/hosting/plugprovider.cpp
    ${_s}/public.sdk/source/vst/hosting/processdata.cpp ${_s}/public.sdk/source/vst/moduleinfo/moduleinfoparser.cpp
    ${_s}/public.sdk/source/vst/utility/stringconvert.cpp ${_s}/public.sdk/source/vst/vstinitiids.cpp)
  target_include_directories(vk_obs_host_test PRIVATE ${_s} ${CMAKE_SOURCE_DIR}/tools)
  target_compile_definitions(vk_obs_host_test PRIVATE RELEASE=1)
  find_package(Threads REQUIRED)
  target_link_libraries(vk_obs_host_test PRIVATE ${CMAKE_DL_LIBS} Threads::Threads)
endif()
