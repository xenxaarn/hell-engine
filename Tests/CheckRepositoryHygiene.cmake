if (NOT DEFINED SOURCE_ROOT OR NOT DEFINED PROBE_ROOT OR NOT DEFINED GIT_EXECUTABLE)
    message(FATAL_ERROR "Repository hygiene check requires source, probe, and git paths.")
endif ()

file(MAKE_DIRECTORY "${PROBE_ROOT}")
execute_process(COMMAND "${GIT_EXECUTABLE}" init --quiet "${PROBE_ROOT}"
    RESULT_VARIABLE init_result)
if (NOT init_result EQUAL 0)
    message(FATAL_ERROR "Could not initialize isolated ignore-policy probe.")
endif ()

function(check_ignore path expected)
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" -C "${SOURCE_ROOT}"
            "--git-dir=${PROBE_ROOT}/.git" "--work-tree=${SOURCE_ROOT}"
            -c core.excludesFile=/dev/null check-ignore --quiet --no-index -- "${path}"
        RESULT_VARIABLE result)
    if (NOT result EQUAL expected)
        message(FATAL_ERROR "Unexpected ignore policy for ${path}: got ${result}, expected ${expected}")
    endif ()
endfunction()

foreach (generated
    hell-engine-native-editor-0.9.1.patch
    CMakeUserPresets.json
    CMakeCache.txt
    CMakeFiles/probe.o
    compile_commands.json
    cmake_install.cmake
    CTestTestfile.cmake
    Testing/Temporary/LastTest.log
    out/build/linux-hell-editor/bin/HellEditor
    Atomic.log)
    check_ignore("${generated}" 0)
endforeach ()

foreach (maintained
    CMakePresets.json
    CMakeLists.txt
    Build/CMake/Modules/AtomicCommon.cmake
    Source/Editor/Editor.cpp
    Tests/Editor/AuthoringTests.h
    Resources/CoreData/Materials/DefaultGrey.xml
    .github/workflows/linux-native.yml
    LICENSE.md
    gameplay-change.patch)
    check_ignore("${maintained}" 1)
endforeach ()
