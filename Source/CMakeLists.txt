option(ATOMIC_DATABASE_SQLITE "Enable SQLite database subsystem" OFF)
option(ATOMIC_DATABASE_ODBC "Enable ODBC database subsystem" OFF)
option(ATOMIC_IK "Enable inverse kinematics subsystem" OFF)
option(ATOMIC_PROFILING "Enable profiler" OFF)

add_subdirectory(ThirdParty)
add_subdirectory(Atomic)

if (HELL_BUILD_ASSET_TOOLS)
    add_subdirectory(Tools)
    add_subdirectory(ToolCore)
endif ()
