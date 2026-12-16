cmake_minimum_required(VERSION 3.16.0)
if(FIGLICIOUS_ARDUINO_COMPAT)
  list(APPEND EXTRA_COMPONENT_DIRS
    "${CMAKE_CURRENT_LIST_DIR}/src"
    "${CMAKE_CURRENT_LIST_DIR}/optional/arduino_foundation"
  )
endif()
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(figlicious_cyd)
