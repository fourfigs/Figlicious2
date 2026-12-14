cmake_minimum_required(VERSION 3.16)
project(figlicious_core VERSION 0.1.0 LANGUAGES CXX)

# Header-only, platform-independent core. The include root is "src" so that
# every header is addressed as "core/...", matching PlatformIO's default src
# include root.
add_library(figlicious_core INTERFACE)
add_library(figlicious::core ALIAS figlicious_core)

target_include_directories(
  figlicious_core
  INTERFACE $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
            $<INSTALL_INTERFACE:include>)

target_compile_features(figlicious_core INTERFACE cxx_std_17)

find_package(Threads REQUIRED)

add_executable(figlicious_runner tools/runner.cpp)
target_link_libraries(figlicious_runner PRIVATE figlicious_core Threads::Threads)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
  target_compile_options(figlicious_runner PRIVATE -Wall -Wextra)
endif()

option(FIGLICIOUS_BUILD_TESTS "Build the headless core smoke test" ON)

if(FIGLICIOUS_BUILD_TESTS)
  enable_testing()
  add_executable(figlicious_core_smoke test/compile_smoke.cpp)
  target_link_libraries(figlicious_core_smoke PRIVATE figlicious_core)
  if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(figlicious_core_smoke PRIVATE -Wall -Wextra)
  endif()
  add_test(NAME figlicious_core_smoke COMMAND figlicious_core_smoke)
  add_test(NAME figlicious_runner_integration
    COMMAND ${CMAKE_COMMAND}
      -DRUNNER=$<TARGET_FILE:figlicious_runner>
      -DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/runner-test
      -P ${CMAKE_CURRENT_SOURCE_DIR}/test/runner_test.cmake)
endif()
