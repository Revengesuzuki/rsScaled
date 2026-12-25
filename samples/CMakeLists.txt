# The same two programs twice: once with planted layout bugs, once without.
enable_language(RC)

foreach(kind planted clean)
    add_executable(sample-${kind} WIN32 sample.cpp sample.rc)
    target_include_directories(sample-${kind} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(sample-${kind} PRIVATE warnings windows_version gdi32 user32 comctl32)
    if(kind STREQUAL "planted")
        target_compile_definitions(sample-${kind} PRIVATE PLANTED)
    endif()
    if(MSVC)
        target_link_options(sample-${kind} PRIVATE /MANIFEST:NO)
    elseif(MINGW)
        target_link_options(sample-${kind} PRIVATE -static -municode)
    endif()
endforeach()

# Every Windows has this compiler, so the Windows Forms samples need no extra SDK.
find_program(CSC csc.exe PATHS "$ENV{WINDIR}/Microsoft.NET/Framework64/v4.0.30319" NO_DEFAULT_PATH)
if(CSC)
    foreach(kind planted clean)
        set(out "${CMAKE_BINARY_DIR}/bin/forms-${kind}.exe")
        file(TO_NATIVE_PATH "${out}" native_out)
        file(TO_NATIVE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/forms.manifest" native_manifest)
        file(TO_NATIVE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/forms.cs" native_source)
        string(TOUPPER "${kind}" define)
        add_custom_command(OUTPUT "${out}"
            COMMAND "${CSC}" /nologo /target:winexe /platform:x64 /define:${define} "/win32manifest:${native_manifest}" "/out:${native_out}" "${native_source}"
            DEPENDS forms.cs forms.manifest VERBATIM)
        list(APPEND forms "${out}")
    endforeach()
    add_custom_target(forms-samples ALL DEPENDS ${forms})
endif()
