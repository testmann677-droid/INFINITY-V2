cmake_minimum_required(VERSION 3.24)
project(Infinity VERSION 1.1.0.0 LANGUAGES CXX RC)

if(NOT WIN32)
  message(FATAL_ERROR "Infinity is a Windows application.")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

include(FetchContent)

# Dear ImGui 1.93.2 WIP (19313) - the same version string the original exe reports.
FetchContent_Declare(
  imgui
  GIT_REPOSITORY https://github.com/ocornut/imgui.git
  GIT_TAG 34e18a4b854a19f7fe8bb4e1185d3e332ab0950f
)
FetchContent_MakeAvailable(imgui)

# nlohmann/json 3.12.0 single header - the version the original exe was compiled with.
set(JSON_HPP "${CMAKE_BINARY_DIR}/_deps/nlohmann/json.hpp")
file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/_deps/nlohmann")
file(DOWNLOAD
  "https://raw.githubusercontent.com/nlohmann/json/v3.12.0/single_include/nlohmann/json.hpp"
  "${JSON_HPP}"
  EXPECTED_HASH SHA256=AAF127C04CB31C406E5B04A63F1AE89369FCCDE6D8FA7CDDA1ED4F32DFC5DE63
  TLS_VERIFY ON
  SHOW_PROGRESS
)

configure_file(${CMAKE_CURRENT_SOURCE_DIR}/src/app.rc.in ${CMAKE_CURRENT_BINARY_DIR}/app.rc @ONLY)

set(IMGUI_DIR ${imgui_SOURCE_DIR})

add_executable(Infinity WIN32
  src/main.cpp
  src/app/data_keys.cpp
  src/app/data_features.cpp
  src/app/config.cpp
  src/app/engine.cpp
  src/platform/platform.cpp
  src/ui/ui_core.cpp
  src/ui/ui_features.cpp
  src/ui/ui_panels.cpp
  src/ui/ui_extra.cpp
  src/ui/ui_overlay.cpp
  src/selftest.cpp
  ${CMAKE_CURRENT_BINARY_DIR}/app.rc
  ${IMGUI_DIR}/imgui.cpp
  ${IMGUI_DIR}/imgui_draw.cpp
  ${IMGUI_DIR}/imgui_tables.cpp
  ${IMGUI_DIR}/imgui_widgets.cpp
  ${IMGUI_DIR}/backends/imgui_impl_win32.cpp
  ${IMGUI_DIR}/backends/imgui_impl_dx11.cpp
)

target_include_directories(Infinity PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/src
  ${CMAKE_BINARY_DIR}/_deps
  ${IMGUI_DIR}
  ${IMGUI_DIR}/backends
)

target_compile_definitions(Infinity PRIVATE
  UNICODE
  _UNICODE
  NOMINMAX
  WIN32_LEAN_AND_MEAN
  _CRT_SECURE_NO_WARNINGS
)

if(MSVC)
  target_compile_options(Infinity PRIVATE /utf-8 /W3)
  # Embed the manifest extracted from the original exe (linker merges it into resource 1).
  target_link_options(Infinity PRIVATE "/MANIFESTINPUT:\"${CMAKE_CURRENT_SOURCE_DIR}/src/assets/app.manifest\"")
endif()

target_link_libraries(Infinity PRIVATE
  d3d11 dxgi dcomp d3dcompiler dwmapi imm32
  user32 gdi32 shell32 crypt32 winhttp advapi32 winmm ole32
)
