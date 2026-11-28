cmake_minimum_required(VERSION 3.21)
project(KcdModule C CXX)

# KCD.Module.dll (x64): Lua through CryEngine's script system, on SeHost.
# KCD.Module.Test.dll: adapter.cpp again plus test_rows.cpp (offline tests only, never packaged).
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "KCD.Module is 64-bit: configure with -A x64")
endif()

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded") # static CRT, as SeHost
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../../SeHost sehost)

add_library(KCD.Module SHARED adapter.cpp)
target_compile_features(KCD.Module PRIVATE cxx_std_20)
target_compile_options(KCD.Module PRIVATE /utf-8 /W3)
target_link_libraries(KCD.Module PRIVATE SeHost)

add_library(KCD.Module.Test SHARED adapter.cpp test_rows.cpp)
target_compile_features(KCD.Module.Test PRIVATE cxx_std_20)
target_compile_options(KCD.Module.Test PRIVATE /utf-8 /W3)
target_compile_definitions(KCD.Module.Test PRIVATE SE_TEST)
target_link_libraries(KCD.Module.Test PRIVATE SeHost)

