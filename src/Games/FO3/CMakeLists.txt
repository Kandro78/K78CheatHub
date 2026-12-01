cmake_minimum_required(VERSION 3.21)
project(FO3Module C CXX)

# FO3.Module.dll (Win32): the FO3 Cheat Menu's cheats (Tabs.cpp through adapter.cpp, Game.cpp; compiled with TRAINER) on
# SeHost, started by the bootstrap's native route (trainer_start). FOSE is not loaded: the module compiles the one FOSE
# source the mod's FO3CheatMenu.vcxproj compiles (GameRTTI.cpp) and its headers, from the mod's _ref copy.
# Menu.cpp, Lang.cpp, main.cpp and SelfTest.cpp (the XML panel, translations, plugin entry, self-test) stay out.
# FO3.Module.Test.dll: the same objects plus an export that lists the row table (offline tests only, never packaged).
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "FO3.Module is 32-bit: configure with -A Win32")
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")

get_filename_component(MOD "${CMAKE_CURRENT_LIST_DIR}/../../../../FO3 Mod Sources/CheatMenu" ABSOLUTE)
get_filename_component(FOSE "${MOD}/../_ref/FOSE/src" ABSOLUTE)
if(NOT EXISTS "${FOSE}/fose/fose/GameRTTI.cpp")
    message(FATAL_ERROR "the mod's FOSE sources are missing in ${FOSE}")
endif()

add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../../SeHost sehost)

# the mod's vcxproj settings (Release|Win32): its defines, include dirs, forced prefix.h and /permissive
add_library(FO3Core OBJECT "${FOSE}/fose/fose/GameRTTI.cpp" "${MOD}/src/Game.cpp" shims.cpp)
target_compile_definitions(FO3Core PUBLIC WIN32 NDEBUG _WINDOWS _CRT_SECURE_NO_WARNINGS RUNTIME=1 FALLOUT_VERSION=0x01070030 TRAINER)
target_include_directories(FO3Core PUBLIC "${MOD}/src" "${FOSE}" "${FOSE}/fose" "${FOSE}/fose/fose")
target_compile_options(FO3Core PUBLIC /utf-8 /EHsc /FIprefix.h /permissive /W3)
target_link_libraries(FO3Core PUBLIC SeHost)

add_library(FO3.Module SHARED adapter.cpp)
target_link_libraries(FO3.Module PRIVATE FO3Core)

add_library(FO3.Module.Test SHARED adapter.cpp test_rows.cpp) # adapter.cpp again, with its SE_TEST code
target_compile_definitions(FO3.Module.Test PRIVATE SE_TEST)
target_link_libraries(FO3.Module.Test PRIVATE FO3Core)

# in-game test build (build.cmd probe): loads the save named in probe-load.txt from the main menu; never packaged
add_library(FO3.Module.Probe SHARED EXCLUDE_FROM_ALL adapter.cpp)
target_compile_definitions(FO3.Module.Probe PRIVATE HUB_PROBE)
target_link_libraries(FO3.Module.Probe PRIVATE FO3Core)
