cmake_minimum_required(VERSION 3.21)
# Metal display links need macOS 14.
set(CMAKE_OSX_DEPLOYMENT_TARGET 14.0 CACHE STRING "")
project(mistlefoe LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

set(TP ${CMAKE_CURRENT_SOURCE_DIR}/third_party)
if(NOT EXISTS ${TP}/bgfx.cmake)
  message(FATAL_ERROR "third_party is missing. Run ./scripts/setup.sh first.")
endif()

# --- target platform ---------------------------------------------------------
# Everything outside client/src/platform is portable. A platform supplies one
# translation unit that implements platform.h, plus its shader profile.
if(EMSCRIPTEN)
  set(MF_PLATFORM web)
elseif(APPLE)
  set(MF_PLATFORM macos)
elseif(WIN32)
  set(MF_PLATFORM windows)
else()
  message(FATAL_ERROR "Unsupported platform")
endif()
option(MF_BUILD_GAME "Build the game executable" ON)
option(MF_BUILD_TESTS "Build native unit tests for the portable code" OFF)
if(MF_BUILD_GAME AND MF_PLATFORM STREQUAL "windows")
  message(WARNING "${MF_PLATFORM} has no platform layer yet (see client/src/platform/desktop/README.md); building the portable library only.")
  set(MF_BUILD_GAME OFF)
endif()

# --- dependencies ------------------------------------------------------------
set(BGFX_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
set(BGFX_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BGFX_INSTALL OFF CACHE BOOL "" FORCE)
set(BGFX_CUSTOM_TARGETS OFF CACHE BOOL "" FORCE)
set(BGFX_CONFIG_VIDEO OFF CACHE BOOL "" FORCE)
add_subdirectory(${TP}/bgfx.cmake ${CMAKE_BINARY_DIR}/bgfx EXCLUDE_FROM_ALL)

# --- embedded assets ---------------------------------------------------------
set(GEN ${CMAKE_BINARY_DIR}/gen)
file(MAKE_DIRECTORY ${GEN}/shaders)
set(EMBED shared/game.json shared/village.json client/assets/fonts/Jersey10-Regular.ttf)
list(TRANSFORM EMBED PREPEND ${CMAKE_CURRENT_SOURCE_DIR}/)
add_custom_command(
  OUTPUT ${GEN}/embedded.cpp
  COMMAND ${CMAKE_COMMAND} -DOUT=${GEN}/embedded.cpp "-DFILES=${EMBED}" -P ${CMAKE_CURRENT_SOURCE_DIR}/client/cmake/embed.cmake
  DEPENDS ${EMBED} client/cmake/embed.cmake VERBATIM)

include(client/cmake/shaders.cmake)
mf_compile_shaders(SHADER_HEADERS ${GEN}/shaders ${MF_PLATFORM})

# --- portable library --------------------------------------------------------
add_library(mistlefoe_core STATIC
  client/src/core/data.cpp
  client/src/world/village.cpp
  client/src/gfx/mesh.cpp
  client/src/gfx/props.cpp
  client/src/gfx/buildings.cpp
  client/src/gfx/renderer.cpp
  client/src/gfx/ui.cpp
  client/src/audio/audio.cpp
  client/src/net/client.cpp
  client/src/game/game.cpp
  client/src/game/scene.cpp
  client/src/game/screens.cpp
  ${GEN}/embedded.cpp
  ${SHADER_HEADERS})
target_include_directories(mistlefoe_core PUBLIC client/src PRIVATE ${GEN})
target_include_directories(mistlefoe_core SYSTEM PUBLIC ${TP}/entt ${TP}/json ${TP}/miniaudio ${TP}/stb)
target_link_libraries(mistlefoe_core PUBLIC bgfx bx)
target_compile_options(mistlefoe_core PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers)

# --- game --------------------------------------------------------------------
if(MF_BUILD_GAME AND MF_PLATFORM STREQUAL "macos")
  # scripts/package_macos.sh adds the server and icon and signs the result.
  enable_language(OBJCXX)
  add_executable(mistlefoe MACOSX_BUNDLE client/src/platform/desktop/platform_macos.mm)
  target_link_libraries(mistlefoe PRIVATE mistlefoe_core "-framework Cocoa" "-framework QuartzCore" "-framework Metal")
  target_compile_options(mistlefoe PRIVATE -fobjc-arc)
  set(MF_MIN_MACOS ${CMAKE_OSX_DEPLOYMENT_TARGET} CACHE STRING "Oldest macOS the app claims to run on")
  set_target_properties(mistlefoe PROPERTIES OUTPUT_NAME Mistlefoe
    MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/client/macos/Info.plist.in)
elseif(MF_BUILD_GAME)
  add_executable(mistlefoe client/src/platform/web/platform_web.cpp)
  target_link_libraries(mistlefoe PRIVATE mistlefoe_core)
  target_link_options(mistlefoe PRIVATE
    -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2 -sGL_ENABLE_GET_PROC_ADDRESS=1
    -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=134217728 -sSTACK_SIZE=1048576
    -sENVIRONMENT=web -sEXPORTED_RUNTIME_METHODS=ccall,HEAPF32
    -lwebsocket.js
    --shell-file ${CMAKE_CURRENT_SOURCE_DIR}/client/web/shell.html)
  set_target_properties(mistlefoe PROPERTIES SUFFIX ".html" LINK_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/client/web/shell.html)
endif()

if(MF_BUILD_TESTS)
  enable_testing()
  add_executable(mistlefoe_tests client/tests/tests.cpp)
  target_link_libraries(mistlefoe_tests PRIVATE mistlefoe_core)
  add_test(NAME core COMMAND mistlefoe_tests)
endif()
