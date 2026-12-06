cmake_minimum_required(VERSION 3.21)
project(ORModule C CXX)

# OR.Module.dll (x64): Oblivion Remastered cheats through UE5 ProcessEvent and synchronous Gamebryo console reads, on SeHost.
# OR.Module.Test.dll: adapter.cpp plus test_rows.cpp (offline tests only, never packaged).
# OR.Module.Probe.dll: adapter.cpp with HUB_PROBE auto-continue for unattended hidden-desktop verification (never packaged).
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "OR.Module is 64-bit: configure with -A x64")
endif()

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../../SeHost sehost)

add_library(OR.Module SHARED adapter.cpp)
target_compile_features(OR.Module PRIVATE cxx_std_20)
target_compile_options(OR.Module PRIVATE /utf-8 /W3)
target_link_libraries(OR.Module PRIVATE SeHost)

add_library(OR.Module.Test SHARED adapter.cpp test_rows.cpp)
target_compile_features(OR.Module.Test PRIVATE cxx_std_20)
target_compile_options(OR.Module.Test PRIVATE /utf-8 /W3)
target_compile_definitions(OR.Module.Test PRIVATE SE_TEST)
target_link_libraries(OR.Module.Test PRIVATE SeHost)

add_library(OR.Module.Probe SHARED EXCLUDE_FROM_ALL adapter.cpp)
target_compile_features(OR.Module.Probe PRIVATE cxx_std_20)
target_compile_options(OR.Module.Probe PRIVATE /utf-8 /W3)
target_compile_definitions(OR.Module.Probe PRIVATE HUB_PROBE)
target_link_libraries(OR.Module.Probe PRIVATE SeHost)
