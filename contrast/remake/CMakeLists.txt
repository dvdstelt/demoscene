cmake_minimum_required(VERSION 3.20)
project(contrast LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

option(CONTRAST_FETCH_DEPS "Download and build SDL3 from source instead of using an installed package" OFF)
# Development: build only some of the part files in src/scenes (e.g. -DCONTRAST_PARTS="intro;twirl");
# parts that are not built show a placeholder.
set(CONTRAST_PARTS "" CACHE STRING "part sources (basenames in src/scenes) to build; empty = all")
include(FetchContent)

# ---------------------------------------------------------------- SDL3
if(NOT CONTRAST_FETCH_DEPS)
  find_package(SDL3 CONFIG QUIET)
endif()
if(NOT TARGET SDL3::SDL3)
  message(STATUS "SDL3: building from source")
  set(SDL_SHARED OFF CACHE BOOL "" FORCE)
  set(SDL_STATIC ON CACHE BOOL "" FORCE)
  set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
  set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(SDL3
    URL https://github.com/libsdl-org/SDL/releases/download/release-3.2.24/SDL3-3.2.24.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
  FetchContent_MakeAvailable(SDL3)
endif()
find_package(Threads REQUIRED)

# ---------------------------------------------------------------- sources
# src/*.cpp: the framework, the release's files and the music; src/contrast/*.cpp: the core library shared by the parts
# (the running order, palettes and fades, indexed pictures, the 3D engine); src/scenes/*.cpp: one port per part.
set(SRC ${CMAKE_CURRENT_SOURCE_DIR}/src)
file(GLOB APP_SOURCES CONFIGURE_DEPENDS ${SRC}/*.cpp)
file(GLOB CORE_SOURCES CONFIGURE_DEPENDS ${SRC}/contrast/*.cpp)
if(CONTRAST_PARTS STREQUAL "")
  file(GLOB SCENE_SOURCES CONFIGURE_DEPENDS ${SRC}/scenes/*.cpp)
else()
  set(SCENE_SOURCES "")
  foreach(p IN LISTS CONTRAST_PARTS)
    if(EXISTS ${SRC}/scenes/${p}.cpp)
      list(APPEND SCENE_SOURCES ${SRC}/scenes/${p}.cpp)
    else()
      message(STATUS "CONTRAST_PARTS: no src/scenes/${p}.cpp")
    endif()
  endforeach()
endif()

# The soundtrack (src/music.*, src/xmplay.*, src/gusdev.*, src/gf1.*): part of APP_SOURCES.
set(MUSIC_SOURCES music.cpp xmplay.cpp gusdev.cpp gf1.cpp)

if(MSVC)
  set(CONTRAST_WARNINGS /W3 /utf-8)
  set(CONTRAST_DEFINES _CRT_SECURE_NO_WARNINGS _USE_MATH_DEFINES)
else()
  set(CONTRAST_WARNINGS -Wall -Wno-unused-function -Wno-missing-field-initializers)
  set(CONTRAST_DEFINES "")
endif()

add_executable(contrast WIN32 ${APP_SOURCES} ${CORE_SOURCES} ${SCENE_SOURCES})
# The program is "contrast-remake", after the demo's folder (the original is CONTRAST.EXE).
set_target_properties(contrast PROPERTIES OUTPUT_NAME contrast-remake)
target_include_directories(contrast PRIVATE src third_party)
target_link_libraries(contrast PRIVATE SDL3::SDL3 Threads::Threads)
target_compile_options(contrast PRIVATE ${CONTRAST_WARNINGS})
target_compile_definitions(contrast PRIVATE ${CONTRAST_DEFINES})
if(MINGW)
  target_link_options(contrast PRIVATE -static -static-libgcc -static-libstdc++)
endif()
# SDL3 built from source on Windows: its DLL next to the program
if(WIN32 AND TARGET SDL3::SDL3-shared)
  add_custom_command(TARGET contrast POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:SDL3::SDL3-shared> $<TARGET_FILE_DIR:contrast>)
endif()

# Sources whose floating point must be evaluated as written (no contraction into FMAs), so that the results are the
# same with every compiler: the module synthesis, the player and the GF1 mix, and anything a part wants to keep
# bit-exact (add it here).
set(CONTRAST_EXACT_FP_SOURCES ${SRC}/music.cpp ${SRC}/xmplay.cpp ${SRC}/gusdev.cpp ${SRC}/gf1.cpp)
foreach(f IN LISTS CONTRAST_EXACT_FP_SOURCES)
  if(EXISTS ${f})
    set_source_files_properties(${f} PROPERTIES
      COMPILE_OPTIONS "$<IF:$<CXX_COMPILER_ID:MSVC>,/fp:precise,-ffp-contract=off>")
  endif()
endforeach()

# tools/test_music: checks the soundtrack against the capture and the Python model (not built by default)
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tools/test_music.cpp)
  set(TEST_MUSIC_SOURCES tools/test_music.cpp ${SRC}/exe.cpp)
  foreach(f IN LISTS MUSIC_SOURCES)
    if(EXISTS ${SRC}/${f})
      list(APPEND TEST_MUSIC_SOURCES ${SRC}/${f})
    endif()
  endforeach()
  add_executable(test_music EXCLUDE_FROM_ALL ${TEST_MUSIC_SOURCES})
  target_include_directories(test_music PRIVATE src)
  target_link_libraries(test_music PRIVATE Threads::Threads)
  target_compile_options(test_music PRIVATE ${CONTRAST_WARNINGS})
  target_compile_definitions(test_music PRIVATE ${CONTRAST_DEFINES} CONTRAST_RE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../re")
endif()
