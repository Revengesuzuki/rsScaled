cmake_minimum_required(VERSION 3.24)
project(rsScaled VERSION 3.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(RSSCALED_BIN "${CMAKE_BINARY_DIR}/bin" CACHE PATH "Where the programs go")
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${RSSCALED_BIN}$<0:>")   # the same place in every configuration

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
add_library(core STATIC src/apart.cpp src/elements.cpp src/longer.cpp src/options.cpp src/report.cpp src/rules.cpp src/snapshot.cpp)
target_include_directories(core PUBLIC src)
target_link_libraries(core PRIVATE warnings)

if(WIN32 AND CMAKE_SIZEOF_VOID_P EQUAL 4)
    set(RSSCALED_32 32)     # a 32-bit build has only what goes into 32-bit programs
endif()

if(WIN32)
    add_library(windows_version INTERFACE)
    target_compile_definitions(windows_version INTERFACE
        UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN WINVER=0x0A00 _WIN32_WINNT=0x0A00 NTDDI_VERSION=0x0A000006 _CRT_SECURE_NO_WARNINGS)

    include(FetchContent)
    FetchContent_Declare(minhook
        GIT_REPOSITORY https://github.com/TsudaKageyu/minhook.git
        GIT_TAG c3fcafdc10146beb5919319d0683e44e3c30d537)
    FetchContent_MakeAvailable(minhook)

    add_library(rsscaled-probe SHARED src/probe.cpp src/draw_watch.cpp src/fake_scale.cpp src/long_text.cpp)
    target_include_directories(rsscaled-probe PRIVATE "${minhook_SOURCE_DIR}/src/hde")
    target_link_libraries(rsscaled-probe PRIVATE core minhook warnings windows_version gdi32 user32)
    set_target_properties(rsscaled-probe PROPERTIES PREFIX "" OUTPUT_NAME "rsscaled-probe${RSSCALED_32}")
    if(MINGW)
        target_link_options(rsscaled-probe PRIVATE -static)
    endif()

    option(RSSCALED_SAMPLES "Build the sample programs" ON)
    if(RSSCALED_SAMPLES)
        add_subdirectory(samples)
    endif()
endif()

if(RSSCALED_32)
    add_executable(rsscaled-load32 src/load32.cpp)
    target_link_libraries(rsscaled-load32 PRIVATE warnings windows_version)
    if(MINGW)
        target_link_options(rsscaled-load32 PRIVATE -static -municode)
    endif()
    return()
endif()

if(WIN32)
    add_executable(rsscaled src/main.cpp src/display.cpp src/inside.cpp src/picture.cpp src/press.cpp src/program.cpp)
    target_compile_definitions(rsscaled PRIVATE RSSCALED_VERSION="${PROJECT_VERSION}")
    target_link_libraries(rsscaled PRIVATE core warnings windows_version gdi32 user32 ole32 oleaut32 uuid dwmapi windowscodecs)
    add_dependencies(rsscaled rsscaled-probe)
    if(MSVC)
        target_link_options(rsscaled PRIVATE /DEPENDENTLOADFLAG:0x800)      # its libraries come from Windows, not from its own folder
    endif()

    if(MINGW)
        target_link_options(rsscaled PRIVATE -static -municode)
    endif()

    # The part for 32-bit programs needs the other compiler, so it is a build of its own.
    if(CMAKE_GENERATOR MATCHES "Visual Studio")
        option(RSSCALED_WITH_32 "Also build the part for 32-bit programs" ON)
    endif()
    if(RSSCALED_WITH_32)
        include(ExternalProject)
        ExternalProject_Add(for-32-bit
            SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}"
            BINARY_DIR "${CMAKE_BINARY_DIR}/32"
            INSTALL_DIR "${CMAKE_BINARY_DIR}/32"
            CMAKE_GENERATOR "${CMAKE_GENERATOR}"
            CMAKE_GENERATOR_PLATFORM Win32
            CMAKE_ARGS "-DCMAKE_INSTALL_PREFIX=<INSTALL_DIR>" "-DRSSCALED_BIN=${RSSCALED_BIN}" -DRSSCALED_SAMPLES=${RSSCALED_SAMPLES} "-DFETCHCONTENT_SOURCE_DIR_MINHOOK=${minhook_SOURCE_DIR}"
            BUILD_COMMAND "${CMAKE_COMMAND}" --build <BINARY_DIR> --config $<CONFIG>
            BUILD_ALWAYS ON
            INSTALL_COMMAND "")
    endif()
endif()

include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
