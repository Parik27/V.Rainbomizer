cmake_minimum_required(VERSION 3.15)
project(V.Rainbomizer)

include(cmake/Minhook.cmake)

option(ENABLE_DEBUG_MENU "Enables an imgui-menu for debugging purposes")
option(GENERATE_PATTERN_DEPS "Build with .pat_ids sections and add update_pattern_deps target (use with Clang)" OFF)

# C++20
if (MSVC_VERSION GREATER_EQUAL "1900")
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
  if (CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    add_compile_options(/Zc:preprocessor)
  endif()
  add_definitions(-D_CRT_SECURE_NO_WARNINGS)
endif()

set (CMAKE_CXX_STANDARD 23)

# Sources
include_directories(include lib src)
file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS
  src/common/*.cc
  src/exceptions/*.cc
  src/colours/*.cc
  src/misc/*.cc
  src/mission/*.cc
  src/sounds/*.cc
  src/peds/*.cc
  src/vehicles/*.cc
  src/weapons/*.cc
  lib/*.cc
  lib/Patterns/*.cpp)

find_package(Python3 REQUIRED COMPONENTS Interpreter)

set(PATTERN_FILES
  ${CMAKE_CURRENT_SOURCE_DIR}/data/patterns_legacy.bin
  ${CMAKE_CURRENT_SOURCE_DIR}/data/patterns_enhanced.bin)
set(GENERATED_PATTERN_INIT "${CMAKE_CURRENT_BINARY_DIR}/GeneratedPatternInit.cpp")

add_custom_command(
  OUTPUT ${GENERATED_PATTERN_INIT}
  COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/scripts/generate_pattern_init.py
          --output ${GENERATED_PATTERN_INIT}
          --patterns ${PATTERN_FILES}
  DEPENDS ${PATTERN_FILES} ${CMAKE_CURRENT_SOURCE_DIR}/scripts/generate_pattern_init.py
  COMMENT "Generating GameAddress initializer from pattern files..."
  VERBATIM
)

if (GENERATE_PATTERN_DEPS)
  add_library(RainbomizerObjects OBJECT ${SOURCES})
  target_compile_definitions(RainbomizerObjects PUBLIC NOMINMAX ENABLE_PATTERN_TRACKING)
  target_link_libraries(RainbomizerObjects PUBLIC dbghelp minhook)

  add_custom_target(update_pattern_deps
      COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/scripts/extract_patterns.py
              --patterns ${PATTERN_FILES}
              --objs $<TARGET_OBJECTS:RainbomizerObjects>
      DEPENDS RainbomizerObjects ${CMAKE_CURRENT_SOURCE_DIR}/scripts/extract_patterns.py
      COMMENT "Updating pattern dependency annotations from object files..."
      VERBATIM
      COMMAND_EXPAND_LISTS
  )

  add_library(${PROJECT_NAME} SHARED $<TARGET_OBJECTS:RainbomizerObjects> ${GENERATED_PATTERN_INIT})
  target_link_libraries(${PROJECT_NAME} PUBLIC RainbomizerObjects)
else()
  add_library(${PROJECT_NAME} SHARED ${SOURCES} ${GENERATED_PATTERN_INIT})
  target_link_libraries(${PROJECT_NAME} PUBLIC dbghelp minhook)
  target_compile_definitions(${PROJECT_NAME} PUBLIC NOMINMAX)
endif()

if (ENABLE_DEBUG_MENU)
  include(cmake/DebugImgui.cmake)
endif()

# Properties
set_target_properties(${PROJECT_NAME} PROPERTIES SUFFIX ".asi")
