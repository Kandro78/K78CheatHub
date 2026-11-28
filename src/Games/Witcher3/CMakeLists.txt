cmake_minimum_required(VERSION 3.21)
project(Witcher3Module C CXX)

# Witcher3.Module.dll (x64): vanilla console exec functions run through the engine's own command runner, on SeHost.
# Witcher3.Module.Test.dll: adapter.cpp again plus test_rows.cpp (offline tests only, never packaged).
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "Witcher3.Module is 64-bit: configure with -A x64")
endif()

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded") # static CRT, as SeHost
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../../SeHost sehost)

add_library(Witcher3.Module SHARED adapter.cpp)
target_compile_features(Witcher3.Module PRIVATE cxx_std_20)
target_compile_options(Witcher3.Module PRIVATE /utf-8 /W3)
target_link_libraries(Witcher3.Module PRIVATE SeHost)

add_library(Witcher3.Module.Test SHARED adapter.cpp test_rows.cpp)
target_compile_features(Witcher3.Module.Test PRIVATE cxx_std_20)
target_compile_options(Witcher3.Module.Test PRIVATE /utf-8 /W3)
target_compile_definitions(Witcher3.Module.Test PRIVATE SE_TEST)
target_link_libraries(Witcher3.Module.Test PRIVATE SeHost)
