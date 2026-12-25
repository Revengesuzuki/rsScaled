add_executable(core-tests core_tests.cpp)
add_test(NAME core COMMAND core-tests)

# Tools for looking at saved snapshots, not part of the tests.
add_executable(agree agree.cpp)
add_executable(replay replay.cpp)

foreach(target core-tests agree replay)
    target_link_libraries(${target} PRIVATE core warnings)
    if(MINGW)
        target_link_options(${target} PRIVATE -static)
    endif()
endforeach()
