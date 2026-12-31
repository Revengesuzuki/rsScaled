# Not part of rsScaled, and never in a release. The test of the finished package builds this on its own.
cmake_minimum_required(VERSION 3.24)
project(planted LANGUAGES CXX)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}$<0:>")
set(CMAKE_MSVC_RUNTIME_LIBRARY MultiThreaded)
add_library(planted SHARED dwmapi.cpp)
set_target_properties(planted PROPERTIES PREFIX "" OUTPUT_NAME dwmapi ARCHIVE_OUTPUT_NAME planted)
add_executable(loads loads.cpp)
target_link_libraries(loads PRIVATE dwmapi)
