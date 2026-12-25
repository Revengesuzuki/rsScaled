cmake_minimum_required(VERSION 3.24)
project(rsScaled VERSION 0.2.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin$<0:>")  # the same place in every configuration

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

add_library(warnings INTERFACE)
if(MSVC)
    target_compile_options(warnings INTERFACE /W4 /utf-8 /permissive-)
else()
    target_compile_options(warnings INTERFACE -Wall -Wextra)
endif()

# Rules and reports know nothing about Windows, so they are built and tested everywhere.
add_library(core STATIC src/options.cpp src/report.cpp src/rules.cpp src/snapshot.cpp)
target_include_directories(core PUBLIC src)
target_link_libraries(core PRIVATE warnings)

if(WIN32)
    add_library(windows_version INTERFACE)
    target_compile_definitions(windows_version INTERFACE
        UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN WINVER=0x0A00 _WIN32_WINNT=0x0A00 NTDDI_VERSION=0x0A000006 _CRT_SECURE_NO_WARNINGS)

    include(FetchContent)
    FetchContent_Declare(minhook
        GIT_REPOSITORY https://github.com/TsudaKageyu/minhook.git
        GIT_TAG c3fcafdc10146beb5919319d0683e44e3c30d537)
    FetchContent_MakeAvailable(minhook)

    add_library(rsscaled-probe SHARED src/probe.cpp src/draw_watch.cpp src/fake_scale.cpp)
    target_link_libraries(rsscaled-probe PRIVATE core minhook warnings windows_version gdi32 user32)
    set_target_properties(rsscaled-probe PROPERTIES PREFIX "")

    add_executable(rsscaled src/main.cpp src/display.cpp src/picture.cpp src/press.cpp src/program.cpp)
    target_compile_definitions(rsscaled PRIVATE RSSCALED_VERSION="${PROJECT_VERSION}")
    target_link_libraries(rsscaled PRIVATE core warnings windows_version gdi32 user32 ole32 oleaut32 uuid dwmapi windowscodecs)
    add_dependencies(rsscaled rsscaled-probe)

    if(MINGW)
        target_link_options(rsscaled PRIVATE -static -municode)
        target_link_options(rsscaled-probe PRIVATE -static)
    endif()

    option(RSSCALED_SAMPLES "Build the sample programs" ON)
    if(RSSCALED_SAMPLES)
        add_subdirectory(samples)
    endif()
endif()

include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
