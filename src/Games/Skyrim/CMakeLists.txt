cmake_minimum_required(VERSION 3.21)
project(SkyrimModule C CXX)

# Skyrim.Module.dll: the Skyrim Cheat Menu's cheat code (Cheats.cpp, Lang.cpp, compiled with TRAINER) on SeHost,
# started by the bootstrap's native route (trainer_start). No SKSE: the shims replace what SKSE gave the cheats.
# Skyrim.Module.Test.dll: the same objects plus an export that lists the row table (offline tests only, never packaged).

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")
add_compile_definitions(NOMINMAX _USE_MATH_DEFINES WIN32_LEAN_AND_MEAN UNICODE _UNICODE)
add_compile_options(/permissive- /Zc:preprocessor /EHsc /utf-8)

# The mod's sources and its pinned dependencies, as its own release build fetched them (nothing is downloaded here).
get_filename_component(MOD "${CMAKE_CURRENT_LIST_DIR}/../../../../Skyrim Mod Sources/CheatMenu" ABSOLUTE)
set(DEPS "${MOD}/build/release-msvc/_deps")
if(NOT EXISTS "${DEPS}/commonlibsse-src/CMakeLists.txt")
    message(FATAL_ERROR "the mod's dependencies are missing in ${DEPS}: build the Skyrim Cheat Menu's release preset once")
endif()
foreach(dep directxmath directxtk simpleini rapidcsv spdlog xbyak commonlibsse)
    string(TOUPPER ${dep} DEP)
    set(FETCHCONTENT_SOURCE_DIR_${DEP} "${DEPS}/${dep}-src")
endforeach()

# Same declarations as the mod's CMakeLists.txt (the source dirs above take the place of the downloads).
include(FetchContent)
FetchContent_Declare(DirectXMath URL "https://github.com/microsoft/DirectXMath/archive/refs/tags/apr2025.tar.gz" OVERRIDE_FIND_PACKAGE EXCLUDE_FROM_ALL SYSTEM)
FetchContent_MakeAvailable(DirectXMath)
add_library("Microsoft::DirectXMath" ALIAS "DirectXMath")
FetchContent_Declare(DirectXTK URL "https://github.com/microsoft/DirectXTK/archive/refs/tags/jul2025.tar.gz" OVERRIDE_FIND_PACKAGE EXCLUDE_FROM_ALL SYSTEM)
FetchContent_MakeAvailable(DirectXTK)
add_library("Microsoft::DirectXTK" ALIAS "DirectXTK")
FetchContent_Declare(simpleini URL "https://github.com/brofield/simpleini/archive/refs/tags/v4.25.tar.gz")
FetchContent_MakeAvailable(simpleini)
include_directories(${simpleini_SOURCE_DIR})
FetchContent_Declare(rapidcsv URL "https://github.com/d99kris/rapidcsv/archive/refs/tags/v8.90.tar.gz" OVERRIDE_FIND_PACKAGE)
FetchContent_MakeAvailable(rapidcsv)
set(RAPIDCSV_INCLUDE_DIRS ${rapidcsv_SOURCE_DIR}/src)
set(SPDLOG_INSTALL ON CACHE BOOL " " FORCE) # CommonLibSSE's install(EXPORT) needs spdlog in an export set
set(SPDLOG_USE_STD_FORMAT ON CACHE BOOL " " FORCE)
FetchContent_Declare(spdlog URL "https://github.com/gabime/spdlog/archive/refs/tags/v1.17.0.tar.gz" OVERRIDE_FIND_PACKAGE)
FetchContent_MakeAvailable(spdlog)
FetchContent_Declare(xbyak URL "https://github.com/herumi/xbyak/archive/v7.30.tar.gz")
FetchContent_MakeAvailable(xbyak)
set(SKSE_SUPPORT_XBYAK ON CACHE BOOL " " FORCE)
set(ENABLE_SKYRIM_SE ON CACHE BOOL " " FORCE)
set(ENABLE_SKYRIM_AE ON CACHE BOOL " " FORCE)
set(ENABLE_SKYRIM_VR ON CACHE BOOL " " FORCE)
set(BUILD_TESTS OFF CACHE BOOL " " FORCE)
set(COMMONLIB_ENABLE_IPO OFF CACHE BOOL " " FORCE) # no LTCG: a module build, not a release of the mod
FetchContent_Declare(CommonLibSSE GIT_REPOSITORY https://github.com/eddoursul/CommonLibSSE-GG GIT_TAG 3aa704ee2de9fdba3a2e77cc08e3d3ed8ea6e00f)
FetchContent_MakeAvailable(CommonLibSSE)
target_link_libraries(CommonLibSSE PUBLIC DirectXTK xbyak)

add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../../SeHost sehost)

# The mod's cheat sources by path (Menu, Main, Risa, SelfTest and Screenshot stay out: they are the SKSE plugin and its UI).
add_library(SkyrimCore OBJECT "${MOD}/src/Cheats.cpp" "${MOD}/src/Lang.cpp" shims.cpp ../SkseShared/shims_common.cpp)
target_compile_definitions(SkyrimCore PUBLIC TRAINER)
target_include_directories(SkyrimCore PUBLIC "${MOD}/src" ${CMAKE_CURRENT_LIST_DIR})
target_precompile_headers(SkyrimCore PRIVATE "${MOD}/src/PCH.h")
target_link_libraries(SkyrimCore PUBLIC CommonLibSSE::CommonLibSSE spdlog xbyak SeHost Version.lib)

add_library(Skyrim.Module SHARED adapter.cpp)
target_precompile_headers(Skyrim.Module REUSE_FROM SkyrimCore)
target_link_libraries(Skyrim.Module PRIVATE SkyrimCore)

add_library(Skyrim.Module.Test SHARED adapter.cpp test_rows.cpp)
target_precompile_headers(Skyrim.Module.Test REUSE_FROM SkyrimCore)
target_link_libraries(Skyrim.Module.Test PRIVATE SkyrimCore)

add_library(Skyrim.Module.Probe SHARED EXCLUDE_FROM_ALL adapter.cpp)
target_compile_definitions(Skyrim.Module.Probe PRIVATE HUB_PROBE)
target_precompile_headers(Skyrim.Module.Probe REUSE_FROM SkyrimCore)
target_link_libraries(Skyrim.Module.Probe PRIVATE SkyrimCore)
