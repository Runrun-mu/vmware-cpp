cmake_minimum_required(VERSION 3.20)
project(hotvm_poc LANGUAGES CXX ASM)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(hotvm
  src/abi/arm64/wrappers.S
  src/abi/arm64/adapter.S
  src/runtime/wrapper_table.cpp
  src/runtime/runtime.cpp
  src/vm/interpreter.cpp
  src/patch/function_patch.cpp
  src/patch/patch_manifest.cpp
  src/patch/vtable_patch.cpp
  src/eh/exception_bridge.cpp
)

target_include_directories(hotvm PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

if(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
  target_compile_options(hotvm PRIVATE -Wall -Wextra -Werror)
else()
  target_compile_options(hotvm PRIVATE -Wall -Wextra)
endif()

add_executable(example_hotpatch examples/example_hotpatch.cpp)
target_link_libraries(example_hotpatch PRIVATE hotvm)

add_executable(example_exception examples/example_exception.cpp)
target_link_libraries(example_exception PRIVATE hotvm)

enable_testing()
include(FetchContent)
FetchContent_Declare(
  googletest
  URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip
)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

add_executable(hotvm_tests
  tests/test_runtime.cpp
  tests/test_patch_and_vtable.cpp
  tests/test_exception_unwind.cpp
)
target_link_libraries(hotvm_tests PRIVATE hotvm GTest::gtest_main)

include(GoogleTest)
gtest_discover_tests(hotvm_tests)

