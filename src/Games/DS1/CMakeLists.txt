cmake_minimum_required(VERSION 3.21)
project(DS1Module C CXX)

# DS1.Module.dll (x64): the DS1 Cheat Menu's dllmain.cpp compiled with TRAINER (cheats, item list, offline start; no
# dinput8 loader, menu or settings file) on SeHost, started by the bootstrap's native route (trainer_start).
# DS1.Module.Test.dll: the same plus exports that list the row table (offline tests only, never packaged).
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "DS1.Module is 64-bit: configure with -A x64")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")

get_filename_component(MOD "${CMAKE_CURRENT_LIST_DIR}/../../../../DS1 CheatMenu/src" ABSOLUTE)
if(NOT EXISTS "${MOD}/dllmain.cpp")
    message(FATAL_ERROR "the DS1 Cheat Menu sources are missing: ${MOD}")
endif()

add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../../SeHost sehost)

foreach(T DS1.Module DS1.Module.Test)
    if(T STREQUAL "DS1.Module")
        add_library(${T} SHARED adapter.cpp)
    else()
        add_library(${T} SHARED adapter.cpp test_rows.cpp)
        target_compile_definitions(${T} PRIVATE SE_TEST)
    endif()
    target_include_directories(${T} PRIVATE "${MOD}")
    target_compile_definitions(${T} PRIVATE TRAINER NDEBUG _CRT_SECURE_NO_WARNINGS UNICODE _UNICODE)
    target_compile_options(${T} PRIVATE /utf-8 /EHa /W3)
    target_link_libraries(${T} PRIVATE SeHost dinput8 dxguid ws2_32)
endforeach()
