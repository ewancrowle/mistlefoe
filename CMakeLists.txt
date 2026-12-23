cmake_minimum_required(VERSION 3.21)
# Metal display links need macOS 14.
set(CMAKE_OSX_DEPLOYMENT_TARGET 14.0 CACHE STRING "")
file(STRINGS VERSION MF_VERSION LIMIT_COUNT 1)
project(mistlefoe VERSION ${MF_VERSION} LANGUAGES C CXX)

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
elseif(ANDROID)
  set(MF_PLATFORM android)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  set(MF_PLATFORM linux)
else()
  message(FATAL_ERROR "Unsupported platform")
endif()
option(MF_BUILD_GAME "Build the game executable" ON)
option(MF_BUILD_TESTS "Build native unit tests for the portable code" OFF)
if(MF_PLATFORM STREQUAL "android" AND ANDROID_ABI STREQUAL "armeabi-v7a")
  # Read the thread pointer directly: Android has no helper function for it.
  add_compile_options(-mtp=tpidruro)
endif()
if(MF_PLATFORM STREQUAL "windows")
  # Nothing to install first: the C++ runtime is linked in.
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
  add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE _WIN32_WINNT=0x0A00)
  add_compile_options(/utf-8)
endif()

# --- dependencies ------------------------------------------------------------
set(BGFX_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
set(BGFX_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BGFX_INSTALL OFF CACHE BOOL "" FORCE)
set(BGFX_CUSTOM_TARGETS OFF CACHE BOOL "" FORCE)
set(BGFX_CONFIG_VIDEO OFF CACHE BOOL "" FORCE)
set(BGFX_WITH_WAYLAND OFF CACHE BOOL "" FORCE)
add_subdirectory(${TP}/bgfx.cmake ${CMAKE_BINARY_DIR}/bgfx EXCLUDE_FROM_ALL)
if(MF_PLATFORM MATCHES "linux|android")
  # OpenGL ES 3 only: the same shaders as the web build.
  target_compile_definitions(bgfx PRIVATE BGFX_CONFIG_RENDERER_OPENGLES=30)
endif()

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
  client/src/game/touch.cpp
  ${GEN}/embedded.cpp
  ${SHADER_HEADERS})
target_include_directories(mistlefoe_core PUBLIC client/src PRIVATE ${GEN})
target_include_directories(mistlefoe_core SYSTEM PUBLIC ${TP}/entt ${TP}/json ${TP}/miniaudio ${TP}/stb)
target_link_libraries(mistlefoe_core PUBLIC bgfx bx)
if(NOT MSVC)
  target_compile_options(mistlefoe_core PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers)
endif()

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
elseif(MF_BUILD_GAME AND MF_PLATFORM STREQUAL "windows")
  # scripts/package_windows.ps1 adds the server.
  enable_language(RC)
  configure_file(client/windows/app.rc.in ${GEN}/app.rc @ONLY)
  add_executable(mistlefoe WIN32 client/src/platform/desktop/platform_windows.cpp ${GEN}/app.rc client/windows/app.manifest)
  target_include_directories(mistlefoe PRIVATE client/windows)
  target_link_libraries(mistlefoe PRIVATE mistlefoe_core winhttp ws2_32 iphlpapi bcrypt shell32 ole32 advapi32)
  set_target_properties(mistlefoe PROPERTIES OUTPUT_NAME Mistlefoe)
elseif(MF_BUILD_GAME AND MF_PLATFORM STREQUAL "linux")
  # scripts/package_linux.sh adds the server.
  foreach(off SDL_SHARED SDL_TEST_LIBRARY SDL_TESTS SDL_AUDIO SDL_CAMERA SDL_GPU SDL_RENDER SDL_WAYLAND SDL_INSTALL
              USE_ZLIB IXWEBSOCKET_INSTALL)
    set(${off} OFF CACHE BOOL "" FORCE)
  endforeach()
  foreach(on SDL_STATIC USE_TLS USE_OPEN_SSL)
    set(${on} ON CACHE BOOL "" FORCE)
  endforeach()
  add_subdirectory(${TP}/SDL3 ${CMAKE_BINARY_DIR}/SDL3 EXCLUDE_FROM_ALL)
  add_subdirectory(${TP}/IXWebSocket ${CMAKE_BINARY_DIR}/IXWebSocket EXCLUDE_FROM_ALL)
  add_executable(mistlefoe client/src/platform/desktop/platform_linux.cpp)
  target_link_libraries(mistlefoe PRIVATE mistlefoe_core SDL3::SDL3-static ixwebsocket)
  target_link_options(mistlefoe PRIVATE -static-libstdc++ -static-libgcc)
elseif(MF_BUILD_GAME AND MF_PLATFORM STREQUAL "android")
  # Gradle runs this, once for each processor type. See client/android.
  add_library(mistlefoe SHARED client/src/platform/android/platform_android.cpp)
  target_link_libraries(mistlefoe PRIVATE mistlefoe_core EGL GLESv3 android log)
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
