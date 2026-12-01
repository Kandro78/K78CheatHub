cmake_minimum_required(VERSION 3.21)
project(FO4Module C CXX)

# FO4.Module.dll (x64): the FO4 Cheat Menu's cheats (Game.cpp through adapter.cpp, compiled with TRAINER) on SeHost,
# started by the bootstrap's native route (trainer_start). F4SE is not loaded: the module links F4SE 0.7.9's static
# library (types and 1.11.240 addresses) as the mod's own CMakeLists does. Menu.cpp, Lang.cpp, Preview.cpp and main.cpp
# (the menu movie, translations, 3D preview, plugin entry) stay out; shims.cpp stands in for what Game.cpp uses of them.
# FO4.Module.Test.dll: the same objects, adapter.cpp compiled again with SE_TEST (its self-test code), plus the
# row-table, record and site exports (offline tests only, never packaged); the release DLL has no test code.
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "FO4.Module is 64-bit: configure with -A x64")
endif()

get_filename_component(MOD "${CMAKE_CURRENT_LIST_DIR}/../../../../FO4 Mod Sources/CheatMenu" ABSOLUTE)
if(NOT EXISTS "${MOD}/../f4se-src/f4se/CMakeLists.txt")
    message(FATAL_ERROR "the mod's F4SE sources are missing in ${MOD}/../f4se-src")
endif()

# the mod's CMakeLists.txt: its prebuilt common library, F4SE as a static library
list(APPEND CMAKE_PREFIX_PATH "${MOD}/../extern")
set(F4SE_STATIC_LIB ON CACHE BOOL "" FORCE)
set(F4SE_COPY_OUTPUT OFF CACHE BOOL "" FORCE)
add_subdirectory("${MOD}/../f4se-src/f4se" f4se EXCLUDE_FROM_ALL)
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../../SeHost sehost)

add_library(FO4Core OBJECT shims.cpp)
target_compile_features(FO4Core PUBLIC cxx_std_20)
target_compile_definitions(FO4Core PUBLIC TRAINER)
target_compile_options(FO4Core PUBLIC /utf-8 /W3)
target_include_directories(FO4Core PUBLIC "${MOD}/src" "${MOD}/../f4se-src" ${CMAKE_CURRENT_LIST_DIR})
target_link_libraries(FO4Core PUBLIC f4se::f4se SeHost)

add_library(FO4.Module SHARED adapter.cpp)
target_link_libraries(FO4.Module PRIVATE FO4Core)

add_library(FO4.Module.Test SHARED adapter.cpp test_rows.cpp)
target_compile_definitions(FO4.Module.Test PRIVATE SE_TEST)
target_link_libraries(FO4.Module.Test PRIVATE FO4Core)

# in-game test build (build.cmd probe): loads the save named in probe-load.txt from the main menu; never packaged
add_library(FO4.Module.Probe SHARED EXCLUDE_FROM_ALL adapter.cpp)
target_compile_definitions(FO4.Module.Probe PRIVATE HUB_PROBE)
target_link_libraries(FO4.Module.Probe PRIVATE FO4Core)
