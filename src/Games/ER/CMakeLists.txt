cmake_minimum_required(VERSION 3.21)
project(ERModule C CXX)

# ER.Module.dll (x64): the Elden Ring Cheat Menu's own cheats (pages.h and what it includes, compiled with TRAINER: no dinput8
# loader, keys or native dialog) on SeHost, started by the bootstrap's native route (trainer_start).
# ER.Module.Test.dll: the same plus exports that list the row table (offline tests only, never packaged).
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "ER.Module is 64-bit: configure with -A x64")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")

get_filename_component(MOD "${CMAKE_CURRENT_LIST_DIR}/../../../../EldenRing CheatMenu/CheatMenu" ABSOLUTE)
if(NOT EXISTS "${MOD}/pages.h")
    message(FATAL_ERROR "the Elden Ring Cheat Menu sources are missing: ${MOD}")
endif()

add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../../SeHost sehost)

foreach(T ER.Module ER.Module.Test)
    if(T STREQUAL "ER.Module")
        add_library(${T} SHARED adapter.cpp)
    else()
        add_library(${T} SHARED adapter.cpp test_rows.cpp)
    endif()
    target_include_directories(${T} PRIVATE "${MOD}")
    target_compile_definitions(${T} PRIVATE TRAINER NDEBUG _CRT_SECURE_NO_WARNINGS)
    target_compile_options(${T} PRIVATE /utf-8 /EHsc /W3)
    target_link_libraries(${T} PRIVATE SeHost)
endforeach()
