cmake_minimum_required(VERSION 3.22)
project(caligo_modeler_core CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(caligo_core STATIC
  src/mesh.cpp
  src/ops.cpp
  src/ops_phase3.cpp
  src/exact_boolean.cpp
  src/modifiers.cpp
  src/scene.cpp
  src/sculpt.cpp
  src/uv.cpp
  src/uv_document.cpp
  src/material.cpp
  src/paint.cpp
  src/io.cpp
  src/curve.cpp
)
target_include_directories(caligo_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_options(caligo_core PRIVATE -Wall -Wextra -Wpedantic)

if(ANDROID)
  add_library(caligo_modeler SHARED jni/jni_bridge.cpp)
  target_include_directories(caligo_modeler PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
  target_link_libraries(caligo_modeler PRIVATE caligo_core log)
  target_compile_options(caligo_modeler PRIVATE -Wall -Wextra)
endif()

option(CALIGO_BUILD_TESTS "Build host tests" OFF)
if(CALIGO_BUILD_TESTS AND NOT ANDROID)
  add_executable(caligo_tests tests/test_core.cpp)
  target_link_libraries(caligo_tests PRIVATE caligo_core)
  target_compile_options(caligo_tests PRIVATE -Wall -Wextra)
endif()
