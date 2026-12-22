cmake_minimum_required(VERSION 3.20)
project(fashion LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

option(FASHION_FETCH_DEPS "Download and build SDL3 from source instead of using an installed package" OFF)
# Development: build only some of the part files in src/scenes (e.g. -DFASHION_PARTS="p03;p04");
# parts that are not built show a placeholder.
set(FASHION_PARTS "" CACHE STRING "part sources (basenames in src/scenes) to build; empty = all")
include(FetchContent)

# ---------------------------------------------------------------- SDL3
if(NOT FASHION_FETCH_DEPS)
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
# src/*.cpp: the framework, the program's files and the music; src/fashion/*.cpp: the core library shared by the parts (the
# running order, the 3D engine); src/scenes/*.cpp: one port per part.
set(SRC ${CMAKE_CURRENT_SOURCE_DIR}/src)
file(GLOB APP_SOURCES CONFIGURE_DEPENDS ${SRC}/*.cpp)
file(GLOB CORE_SOURCES CONFIGURE_DEPENDS ${SRC}/fashion/*.cpp)
if(FASHION_PARTS STREQUAL "")
  file(GLOB SCENE_SOURCES CONFIGURE_DEPENDS ${SRC}/scenes/*.cpp)
else()
  set(SCENE_SOURCES "")
  foreach(p IN LISTS FASHION_PARTS)
    file(GLOB PART_FILES CONFIGURE_DEPENDS ${SRC}/scenes/${p}.cpp ${SRC}/scenes/${p}_*.cpp)
    if(PART_FILES)
      list(APPEND SCENE_SOURCES ${PART_FILES})
    else()
      message(STATUS "FASHION_PARTS: no src/scenes/${p}.cpp")
    endif()
  endforeach()
endif()

# The soundtrack (src/music.*, src/vrfplay.*, src/gf1.*): part of APP_SOURCES.
set(MUSIC_SOURCES music.cpp vrfplay.cpp gf1.cpp)

if(MSVC)
  set(FASHION_WARNINGS /W3 /utf-8)
  set(FASHION_DEFINES _CRT_SECURE_NO_WARNINGS _USE_MATH_DEFINES)
else()
  set(FASHION_WARNINGS -Wall -Wno-unused-function -Wno-missing-field-initializers)
  set(FASHION_DEFINES "")
endif()

add_executable(fashion WIN32 ${APP_SOURCES} ${CORE_SOURCES} ${SCENE_SOURCES})
# The program is "fashion-remake", after the demo's folder (the original is FASHION.EXE).
set_target_properties(fashion PROPERTIES OUTPUT_NAME fashion-remake)
target_include_directories(fashion PRIVATE src third_party)
target_link_libraries(fashion PRIVATE SDL3::SDL3 Threads::Threads)
target_compile_options(fashion PRIVATE ${FASHION_WARNINGS})
target_compile_definitions(fashion PRIVATE ${FASHION_DEFINES})
if(MINGW)
  target_link_options(fashion PRIVATE -static -static-libgcc -static-libstdc++)
endif()
# SDL3 built from source on Windows: its DLL next to the program
if(WIN32 AND TARGET SDL3::SDL3-shared)
  add_custom_command(TARGET fashion POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:SDL3::SDL3-shared> $<TARGET_FILE_DIR:fashion>)
endif()

# Sources whose floating point must be evaluated as written (no contraction into FMAs), so that the results are the
# same with every compiler: the player and the GF1 mix, and anything a part wants to keep bit-exact (add it here).
set(FASHION_EXACT_FP_SOURCES ${SRC}/music.cpp ${SRC}/vrfplay.cpp ${SRC}/gf1.cpp)
foreach(f IN LISTS FASHION_EXACT_FP_SOURCES)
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
  target_compile_options(test_music PRIVATE ${FASHION_WARNINGS})
  target_compile_definitions(test_music PRIVATE ${FASHION_DEFINES} FASHION_RE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../re")
endif()
