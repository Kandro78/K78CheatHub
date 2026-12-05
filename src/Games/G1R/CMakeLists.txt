cmake_minimum_required(VERSION 3.21)
project(G1RModule C CXX)

# G1R.Module.dll (x64): the game's own script and helper functions through ProcessEvent, on SeHost.
# G1R.Module.Test.dll: adapter.cpp again plus test_rows.cpp (offline tests only, never packaged).
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "G1R.Module is 64-bit: configure with -A x64")
endif()

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded") # static CRT, as SeHost
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../../SeHost sehost)

add_library(G1R.Module SHARED adapter.cpp)
target_compile_features(G1R.Module PRIVATE cxx_std_20)
target_compile_options(G1R.Module PRIVATE /utf-8 /W3)
target_link_libraries(G1R.Module PRIVATE SeHost)

add_library(G1R.Module.Test SHARED adapter.cpp test_rows.cpp)
target_compile_features(G1R.Module.Test PRIVATE cxx_std_20)
target_compile_options(G1R.Module.Test PRIVATE /utf-8 /W3)
target_compile_definitions(G1R.Module.Test PRIVATE SE_TEST)
target_link_libraries(G1R.Module.Test PRIVATE SeHost)

