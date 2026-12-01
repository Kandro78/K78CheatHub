cmake_minimum_required(VERSION 3.21)
project(CyberpunkModule C CXX)

# Cyberpunk.Module.dll (x64): the game's own script functions through its RTTI (RED4ext SDK headers, addresses from the
# game's cyberpunk2077_addresses.json), on SeHost. Cyberpunk.Module.Test.dll: the same sources plus test_rows.cpp (offline
# tests only, never packaged). Cyberpunk.Module.Probe.dll (build.cmd probe; in-game tests only, never packaged): the
# module plus the cp.probe row (probe.inl).
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "Cyberpunk.Module is 64-bit: configure with -A x64")
endif()

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded") # static CRT, as SeHost
set(CMAKE_CXX_STANDARD 20)
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../../SeHost sehost)

# RED4ext.SDK, header-only, pinned (2026-11-13, has the 2.5 RTTI layout); its resolver is replaced in red.h.
include(FetchContent)
set(RED4EXT_HEADER_ONLY ON CACHE BOOL "" FORCE)
FetchContent_Declare(red4ext_sdk
    URL https://github.com/wopss/RED4ext.SDK/archive/a34f0ad0a9e4f37cbe1fe001e4ff68c2949d0665.zip
    URL_HASH SHA256=b954502de7680f7eb785cfb96d7650afcfc60a89fd62afb7de8364d3f6bbce71)
FetchContent_MakeAvailable(red4ext_sdk)

set(SOURCES adapter.cpp addresses.cpp rtti.cpp)
foreach(t Cyberpunk.Module Cyberpunk.Module.Test Cyberpunk.Module.Probe)
    if(t STREQUAL "Cyberpunk.Module.Test")
        add_library(${t} SHARED ${SOURCES} test_rows.cpp)
        target_compile_definitions(${t} PRIVATE SE_TEST)
    else()
        add_library(${t} SHARED ${SOURCES})
    endif()
    if(t STREQUAL "Cyberpunk.Module.Probe")
        target_compile_definitions(${t} PRIVATE CP_PROBE)
        set_target_properties(${t} PROPERTIES EXCLUDE_FROM_ALL TRUE)
    endif()
    target_compile_features(${t} PRIVATE cxx_std_20)
    target_compile_options(${t} PRIVATE /utf-8 /W3 /bigobj)
    target_compile_definitions(${t} PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_link_libraries(${t} PRIVATE SeHost RED4ext.SDK)
endforeach()
