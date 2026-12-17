cmake_minimum_required(VERSION 3.20)
project(shogobot VERSION 0.1.2 LANGUAGES CXX)

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
  message(FATAL_ERROR "shogobot targets the 32-bit game: configure with the x86 MSVC toolset (tools\\build.cmd)")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_compile_options(/W4 /WX /utf-8 /Zi /permissive- /EHsc)
add_compile_definitions(WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE _CRT_SECURE_NO_WARNINGS
  SHOGOBOT_VERSION="${PROJECT_VERSION}")
add_link_options(/DEBUG /OPT:REF /OPT:ICF /PDBALTPATH:%_PDB%)

# Navigation ported from OpenBlood2 (Apache-2.0, NOTICE.md).
add_library(shogonav STATIC
  src/nav/collision.cpp
  src/nav/navigation.cpp
  src/nav/sha256.cpp
  src/nav/shogoworld.cpp src/nav/shogonav.cpp)
target_include_directories(shogonav PUBLIC src)
target_link_libraries(shogonav PUBLIC shell32)

add_executable(shogobot-nav src/navtool/navtool.cpp)
target_link_libraries(shogobot-nav PRIVATE shogonav)

add_library(shogobot SHARED
  src/common/inject.cpp
  src/dll/main.cpp
  src/dll/log.cpp
  src/dll/hook.cpp
  src/dll/build.cpp
  src/dll/world.cpp
  src/dll/bots.cpp
  src/dll/brain.cpp
  src/dll/message.cpp
  src/dll/nav.cpp
  src/dll/shell.cpp
  src/dll/frames.cpp
  src/dll/net.cpp)
target_include_directories(shogobot PRIVATE src)
target_link_libraries(shogobot PRIVATE shogonav bcrypt)

add_executable(shogobot-launch src/launcher/launch.cpp src/common/inject.cpp)
target_include_directories(shogobot-launch PRIVATE src)
target_link_libraries(shogobot-launch PRIVATE advapi32)
