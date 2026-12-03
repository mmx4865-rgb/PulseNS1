cmake_minimum_required(VERSION 3.22)
project(PulseNS1 VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
# Windows: link the C++ runtime statically so the plug-in loads on PCs without
# the Visual C++ Redistributable installed.
if(MSVC)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

option(PULSENS1_BUILD_PLUGIN "Build the JUCE VST3 plugin" ON)
option(PULSENS1_BUILD_TOOLS  "Build the offline test tool" ON)
set(PULSENS1_RNNOISE_MODEL_TARBALL "" CACHE FILEPATH
    "Local rnnoise_data-<hash>.tar.gz (downloaded from media.xiph.org when empty)")

# ---------------------------------------------------------------------------
# RNNoise model weights (too large to keep in git): download + verify + unpack
file(READ ${CMAKE_CURRENT_SOURCE_DIR}/third_party/rnnoise/MODEL_VERSION RNN_MODEL_HASH)
string(STRIP "${RNN_MODEL_HASH}" RNN_MODEL_HASH)
set(RNN_MODEL_DIR ${CMAKE_BINARY_DIR}/rnnoise_model)
set(RNN_MODEL_TGZ ${RNN_MODEL_DIR}/rnnoise_data-${RNN_MODEL_HASH}.tar.gz)
if(NOT EXISTS ${RNN_MODEL_DIR}/src/rnnoise_data.c)
  file(MAKE_DIRECTORY ${RNN_MODEL_DIR})
  if(PULSENS1_RNNOISE_MODEL_TARBALL)
    file(COPY_FILE ${PULSENS1_RNNOISE_MODEL_TARBALL} ${RNN_MODEL_TGZ})
  else()
    message(STATUS "Downloading RNNoise model ${RNN_MODEL_HASH}")
    file(DOWNLOAD https://media.xiph.org/rnnoise/models/rnnoise_data-${RNN_MODEL_HASH}.tar.gz
         ${RNN_MODEL_TGZ} EXPECTED_HASH SHA256=${RNN_MODEL_HASH} SHOW_PROGRESS)
  endif()
  file(SHA256 ${RNN_MODEL_TGZ} _h)
  if(NOT _h STREQUAL RNN_MODEL_HASH)
    message(FATAL_ERROR "RNNoise model checksum mismatch")
  endif()
  file(ARCHIVE_EXTRACT INPUT ${RNN_MODEL_TGZ} DESTINATION ${RNN_MODEL_DIR} PATTERNS src/rnnoise_data.c src/rnnoise_data.h)
endif()

# ---------------------------------------------------------------------------
# RNNoise (vendored, BSD-3-Clause) — portable C build, no runtime CPU dispatch
set(RNN_SRC ${CMAKE_CURRENT_SOURCE_DIR}/third_party/rnnoise/src)
add_library(vk_rnnoise STATIC
  ${RNN_SRC}/denoise.c ${RNN_SRC}/rnn.c ${RNN_SRC}/pitch.c ${RNN_SRC}/kiss_fft.c
  ${RNN_SRC}/celt_lpc.c ${RNN_SRC}/nnet.c ${RNN_SRC}/nnet_default.c
  ${RNN_SRC}/parse_lpcnet_weights.c ${RNN_SRC}/rnnoise_tables.c
  ${RNN_MODEL_DIR}/src/rnnoise_data.c)
target_include_directories(vk_rnnoise
  PUBLIC  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/rnnoise/include
  PRIVATE ${RNN_SRC} ${RNN_MODEL_DIR}/src)
# DISABLE_DEBUG_FLOAT: use the quantized int8 kernels, as upstream's default build does.
target_compile_definitions(vk_rnnoise PRIVATE RNNOISE_BUILD DISABLE_DEBUG_FLOAT=1)

# x86-64: runtime CPU dispatch to SSE4.1 / AVX2 kernels (several times faster).
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$" AND NOT CMAKE_OSX_ARCHITECTURES MATCHES "arm64")
  target_sources(vk_rnnoise PRIVATE ${RNN_SRC}/x86/x86cpu.c ${RNN_SRC}/x86/x86_dnn_map.c
                                    ${RNN_SRC}/x86/nnet_sse4_1.c ${RNN_SRC}/x86/nnet_avx2.c)
  target_compile_definitions(vk_rnnoise PRIVATE RNN_ENABLE_X86_RTCD=1 CPU_INFO_BY_ASM=1)
  if(MSVC)
    # MSVC never defines __SSE4_1__; upstream's x86_arch_macros.h derives it from these.
    set_source_files_properties(${RNN_SRC}/x86/nnet_sse4_1.c PROPERTIES
      COMPILE_DEFINITIONS "OPUS_X86_MAY_HAVE_SSE;OPUS_X86_MAY_HAVE_SSE2;OPUS_X86_MAY_HAVE_SSE4_1")
    set_source_files_properties(${RNN_SRC}/x86/nnet_avx2.c PROPERTIES
      COMPILE_OPTIONS "/arch:AVX2"
      COMPILE_DEFINITIONS "OPUS_X86_MAY_HAVE_SSE;OPUS_X86_MAY_HAVE_SSE2;OPUS_X86_MAY_HAVE_SSE4_1")
  else()
    set_source_files_properties(${RNN_SRC}/x86/nnet_sse4_1.c PROPERTIES COMPILE_OPTIONS "-msse4.1")
    set_source_files_properties(${RNN_SRC}/x86/nnet_avx2.c PROPERTIES COMPILE_OPTIONS "-mavx;-mfma;-mavx2")
  endif()
endif()
if(MSVC)
  target_compile_definitions(vk_rnnoise PRIVATE _USE_MATH_DEFINES _CRT_SECURE_NO_WARNINGS)
  target_compile_options(vk_rnnoise PRIVATE /wd4244 /wd4305 /wd4996)
else()
  target_compile_options(vk_rnnoise PRIVATE -w)
  target_link_libraries(vk_rnnoise PUBLIC m)
endif()

# ---------------------------------------------------------------------------
# DSP core (framework independent)
add_library(vk_core STATIC core/vk_denoiser.cpp)
target_include_directories(vk_core PUBLIC core)
target_link_libraries(vk_core PUBLIC vk_rnnoise)
if(MSVC)
  target_compile_definitions(vk_core PUBLIC _USE_MATH_DEFINES)
endif()

if(PULSENS1_BUILD_TOOLS)
  add_executable(vk_offline tools/vk_offline.cpp)
  target_link_libraries(vk_offline PRIVATE vk_core)
endif()

if(PULSENS1_BUILD_PLUGIN)
  add_subdirectory(plugin)
endif()
