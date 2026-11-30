
cmake_minimum_required(VERSION 3.21)

if (CMAKE_VERSION VERSION_GREATER_EQUAL "4.0" AND
    NOT DEFINED CMAKE_POLICY_VERSION_MINIMUM)
    set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
endif ()

if (NOT CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux" OR
    (DEFINED CMAKE_SYSTEM_NAME AND NOT CMAKE_SYSTEM_NAME STREQUAL "Linux") OR
    ANDROID OR IOS OR WEB)
    message(FATAL_ERROR "Hell Engine supports desktop Linux with OpenGL only.")
endif ()

project(Atomic LANGUAGES C CXX)

option(HELL_NATIVE_EDITOR "Build the native ImGui editor and player" ON)
if (HELL_BUILD_ASSET_TOOLS)
    message(FATAL_ERROR "Inherited asset tooling is not supported yet; its importers require retired bindings. Use the native editor build.")
endif ()
foreach (removed_feature ATOMIC_EDITOR ATOMIC_WEBVIEW ATOMIC_JAVASCRIPT ATOMIC_DOTNET ATOMIC_CPLUSPLUS_EXAMPLES ATOMIC_D3D9 ATOMIC_D3D11)
    if (${removed_feature})
        message(FATAL_ERROR "${removed_feature} is not supported by the Linux native build.")
    endif ()
    set(${removed_feature} OFF CACHE BOOL "Unsupported legacy feature" FORCE)
endforeach ()

set(ATOMIC_SOURCE_DIR ${Atomic_SOURCE_DIR})
set(CMAKE_MODULE_PATH ${ATOMIC_SOURCE_DIR}/Build/CMake/Modules)

include(AtomicGit)
include(AtomicUtils)
include(AtomicCommon)

if ("${CMAKE_BUILD_TYPE}" STREQUAL "Release")
    set (ATOMIC_RELEASE_OFF OFF)
    set (ATOMIC_RELEASE_ON ON)
else ()
    set (ATOMIC_RELEASE_OFF ON)
    set (ATOMIC_RELEASE_ON OFF)
endif ()

add_definitions(-DATOMIC_ROOT_SOURCE_DIR="${ATOMIC_SOURCE_DIR}" -DATOMIC_ROOT_BUILD_DIR="${CMAKE_BINARY_DIR}")

if (NOT DEFINED ATOMIC_DEV_BUILD)
    set(ATOMIC_DEV_BUILD 1)
ENDIF ()

if (ATOMIC_DEV_BUILD)
    add_definitions("-DATOMIC_DEV_BUILD=1")
endif ()

if (CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT ANDROID AND NOT WEB)
    set(LINUX TRUE)
endif ()

include(AtomicPlatform)

find_program(CLDOC cldoc)
if (CLDOC)
    add_custom_target(docs DEPENDS AtomicEngineDocs)
endif ()

add_subdirectory(Source)

option(ATOMIC_BUILD_TESTS "Build native engine smoke tests" OFF)
if (ATOMIC_BUILD_TESTS)
    enable_testing()
    add_subdirectory(Tests)
endif ()

if (HELL_NATIVE_EDITOR)
    add_custom_target(HellResources
        COMMAND "${CMAKE_COMMAND}" -E copy_directory
            "${ATOMIC_SOURCE_DIR}/Resources/CoreData" "${CMAKE_BINARY_DIR}/bin/Resources/CoreData"
        COMMAND "${CMAKE_COMMAND}" -E copy_directory
            "${ATOMIC_SOURCE_DIR}/Resources/Editor" "${CMAKE_BINARY_DIR}/bin/Resources/Editor")
    add_subdirectory(Source/Player)
    add_subdirectory(Source/Editor)
endif ()
