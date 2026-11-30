add_executable(AtomicCoreTests CoreTests.cpp)
target_link_libraries(AtomicCoreTests PRIVATE Atomic)
add_test(NAME Atomic.CoreSmoke COMMAND AtomicCoreTests)

foreach (unsupported_platform Windows Darwin)
    add_test(NAME Hell.BuildReject${unsupported_platform}
        COMMAND "${CMAKE_COMMAND}" -S "${ATOMIC_SOURCE_DIR}"
            -B "${CMAKE_CURRENT_BINARY_DIR}/Reject${unsupported_platform}"
            "-DCMAKE_SYSTEM_NAME=${unsupported_platform}")
    set_tests_properties(Hell.BuildReject${unsupported_platform} PROPERTIES WILL_FAIL TRUE TIMEOUT 15)
endforeach ()
