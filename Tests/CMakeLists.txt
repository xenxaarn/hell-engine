add_executable(AtomicCoreTests CoreTests.cpp)
target_link_libraries(AtomicCoreTests PRIVATE Atomic)
add_test(NAME Atomic.CoreSmoke COMMAND AtomicCoreTests)
