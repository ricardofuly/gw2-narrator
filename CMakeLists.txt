cmake_minimum_required(VERSION 3.25)
project(GW2Narrador VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")  # CRT estático: sem VC redist
if(MSVC)
  add_compile_options(/utf-8)
endif()

set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
include(FetchContent)
FetchContent_Declare(json URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz)
FetchContent_Declare(doctest GIT_REPOSITORY https://github.com/doctest/doctest.git GIT_TAG v2.4.11)
# ImGui na versão que a Nexus usa (precisa bater com o contexto que ela entrega)
FetchContent_Declare(imgui GIT_REPOSITORY https://github.com/RaidcoreGG/imgui18000.git
                     GIT_TAG 58075c4414b985b352d10718b02a8c43f25efd7c)
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(json doctest)
FetchContent_GetProperties(imgui)
if(NOT imgui_POPULATED)
  FetchContent_Populate(imgui)
endif()

# ---- núcleo: C++ puro, sem Windows/Nexus/ImGui ----
add_library(narr_core STATIC core/content.cpp core/narrator.cpp core/subtitles.cpp)
target_include_directories(narr_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(narr_core PUBLIC nlohmann_json::nlohmann_json)

# ---- testes ----
add_executable(narr_tests tests/narrator_tests.cpp tests/subtitles_tests.cpp)
target_link_libraries(narr_tests PRIVATE narr_core doctest::doctest)
target_compile_definitions(narr_tests PRIVATE NARR_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")
if(MSVC)
  target_compile_options(narr_tests PRIVATE /wd5285)
endif()

# ---- DLL do addon ----
if(WIN32)
  add_library(imgui STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp ${imgui_SOURCE_DIR}/imgui_widgets.cpp)
  target_include_directories(imgui PUBLIC ${imgui_SOURCE_DIR})

  file(GLOB PLUGIN_SRC CONFIGURE_DEPENDS plugin/*.cpp)
  add_library(GW2Narrador SHARED ${PLUGIN_SRC})
  target_include_directories(GW2Narrador PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/third_party ${CMAKE_CURRENT_SOURCE_DIR}/plugin)
  target_link_libraries(GW2Narrador PRIVATE narr_core imgui sapi ole32 xaudio2 mfplat mfreadwrite mfuuid)
  target_compile_definitions(GW2Narrador PRIVATE
    NARR_VERSION_MAJOR=${PROJECT_VERSION_MAJOR} NARR_VERSION_MINOR=${PROJECT_VERSION_MINOR}
    NARR_VERSION_PATCH=${PROJECT_VERSION_PATCH} WIN32_LEAN_AND_MEAN NOMINMAX)

  # teste manual do motor de voz, fora do jogo
  add_executable(narr_ttsprobe tools/tts_probe.cpp plugin/tts_sapi.cpp)
  target_include_directories(narr_ttsprobe PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/plugin)
  target_link_libraries(narr_ttsprobe PRIVATE sapi ole32)
  target_compile_definitions(narr_ttsprobe PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)

  # teste manual do player de áudio gravado, fora do jogo
  add_executable(narr_playerprobe tools/player_probe.cpp plugin/audio_player.cpp)
  target_include_directories(narr_playerprobe PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/plugin)
  target_link_libraries(narr_playerprobe PRIVATE ole32 xaudio2 mfplat mfreadwrite mfuuid)
  target_compile_definitions(narr_playerprobe PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
endif()
