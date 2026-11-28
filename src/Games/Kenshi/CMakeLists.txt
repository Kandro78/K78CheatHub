cmake_minimum_required(VERSION 3.21)
project(KenshiModule C CXX)

# Kenshi.Module.dll (x64): the app rows and the SeHost frame hook. The Kenshi Cheat Menu's cheats live in
# Kenshi.Cheats.dll, built by build.cmd with the VS2010 v100 toolset (the game's classes have VS2010's std layout);
# this DLL loads it from its own folder and talks to it only through the plain C API in cheats_api.h.
# Kenshi.Module.Test.dll: adapter.cpp again with SE_TEST plus test_rows.cpp (offline tests only, never packaged).
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "Kenshi.Module is 64-bit: configure with -A x64")
endif()

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded") # static CRT, as SeHost: the module imports no VC runtime
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../../SeHost sehost)

add_library(Kenshi.Module SHARED adapter.cpp)
target_compile_features(Kenshi.Module PRIVATE cxx_std_20)
target_compile_options(Kenshi.Module PRIVATE /utf-8 /W3)
target_link_libraries(Kenshi.Module PRIVATE SeHost)

add_library(Kenshi.Module.Test SHARED adapter.cpp test_rows.cpp)
target_compile_features(Kenshi.Module.Test PRIVATE cxx_std_20)
target_compile_options(Kenshi.Module.Test PRIVATE /utf-8 /W3)
target_compile_definitions(Kenshi.Module.Test PRIVATE SE_TEST)
target_link_libraries(Kenshi.Module.Test PRIVATE SeHost)
