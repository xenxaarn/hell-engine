add_executable(HellPlayer Player.cpp)
target_link_libraries(HellPlayer PRIVATE Atomic)
set_target_properties(HellPlayer PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
add_dependencies(HellPlayer HellResources)
