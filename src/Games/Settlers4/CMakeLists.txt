cmake_minimum_required(VERSION 3.21)
project(Settlers4Module C CXX)

# Settlers4.Module.dll (Win32): the Settlers IV Cheat Menu's cheats (its src\main.cpp through adapter.cpp, compiled with
# TRAINER: no popup menu, no F8, no DllMain) on SeHost, started by the bootstrap's native route (trainer_start).
# S4ModApi is never linked: adapter.cpp binds the S4ModApi.dll the game already loaded (GetModuleHandle + GetProcAddress),
# so only the mod's sdk header is used, not sdk\S4ModApi.lib.
# Settlers4.Module.Test.dll: adapter.cpp again with SE_TEST plus test_rows.cpp (offline tests only, never packaged).
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "Settlers4.Module is 32-bit: configure with -A Win32")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")

get_filename_component(MOD "${CMAKE_CURRENT_LIST_DIR}/../../../../Settlers4 Mod Sources/CheatMenu" ABSOLUTE)
if(NOT EXISTS "${MOD}/src/main.cpp")
    message(FATAL_ERROR "the Settlers IV Cheat Menu sources are missing in ${MOD}")
endif()

add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../../SeHost sehost)

# the mod's build.cmd flags: /O2 /MT /EHsc /W3 /std:c++17 /utf-8 UNICODE (C++20 here for SeHost)
function(s4_module name)
    add_library(${name} SHARED adapter.cpp ${ARGN})
    target_compile_definitions(${name} PRIVATE UNICODE _UNICODE TRAINER)
    target_include_directories(${name} PRIVATE "${MOD}/src" "${MOD}/sdk")
    target_compile_options(${name} PRIVATE /utf-8 /EHsc /W3)
    target_link_libraries(${name} PRIVATE SeHost)
endfunction()

s4_module(Settlers4.Module)
s4_module(Settlers4.Module.Test test_rows.cpp)
target_compile_definitions(Settlers4.Module.Test PRIVATE SE_TEST)
