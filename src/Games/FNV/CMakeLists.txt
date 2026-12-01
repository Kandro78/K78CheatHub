cmake_minimum_required(VERSION 3.21)
project(FNVModule C CXX)

# FNV.Module.dll (Win32): the FNV Cheat Menu's cheats (Tabs.cpp through adapter.cpp, Game.cpp; compiled with TRAINER) on
# SeHost, started by the bootstrap's native route (trainer_start). xNVSE is not loaded: the module compiles the same
# xNVSE game-class sources the mod's FNVCheatMenu.vcxproj compiles, and its common library, from the mod's _ref copy.
# Menu.cpp, Lang.cpp, main.cpp and SelfTest.cpp (the XML panel, translations, plugin entry, self-test) stay out.
# FNV.Module.Test.dll: the same objects, adapter.cpp compiled again with SE_TEST (its self-test code), plus the test
# exports (offline tests only, never packaged); the release DLL has no test code.
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "FNV.Module is 32-bit: configure with -A Win32")
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")

get_filename_component(MOD "${CMAKE_CURRENT_LIST_DIR}/../../../../FNV Mod Sources/CheatMenu" ABSOLUTE)
get_filename_component(XNVSE "${MOD}/../_ref/xNVSE" ABSOLUTE)
if(NOT EXISTS "${XNVSE}/nvse/nvse/GameScript.cpp")
    message(FATAL_ERROR "the mod's xNVSE sources are missing in ${XNVSE}")
endif()

add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../../SeHost sehost)

# the mod's vcxproj list (Release|Win32) and xNVSE's common_vc9 project, built here with the module's runtime (/MT)
set(NVSE_SRC containers GameAPI GameBSExtraData GameData GameExtraData GameForms GameObjects GameOSDepend GameProcess
    GameRTTI GameScript GameSettings GameTasks GameTiles GameTypes NiTypes printf SafeWrite Utilities utility)
list(TRANSFORM NVSE_SRC PREPEND "${XNVSE}/nvse/nvse/")
list(TRANSFORM NVSE_SRC APPEND ".cpp")
set(COMMON_SRC IArchive IBufferStream IConsole IDatabase IDataStream IDebugLog IDirectoryIterator IDynamicCreate IErrors
    IEvent IFIFO IFileStream IInterlockedLong IMemPool IMutex IObjectPool IPipeClient IPipeServer IRangeMap IReadWriteLock
    ISegmentStream ISingleton ITextParser IThread ITimer ITypes)
list(TRANSFORM COMMON_SRC PREPEND "${XNVSE}/common/")
list(TRANSFORM COMMON_SRC APPEND ".cpp")

add_library(FNVCore OBJECT ${NVSE_SRC} ${COMMON_SRC} "${MOD}/src/Game.cpp" shims.cpp)
target_compile_definitions(FNVCore PUBLIC WIN32 NDEBUG _WINDOWS RUNTIME_VERSION=0x040020D0 RUNTIME TRAINER)
target_include_directories(FNVCore PUBLIC "${MOD}/src" "${XNVSE}" "${XNVSE}/nvse" "${XNVSE}/nvse/nvse")
target_compile_options(FNVCore PUBLIC /utf-8 /EHsc /FInvse/prefix.h /W3)
target_link_libraries(FNVCore PUBLIC SeHost winmm) # winmm: xNVSE's common ITimer

add_library(FNV.Module SHARED adapter.cpp)
target_link_libraries(FNV.Module PRIVATE FNVCore)

add_library(FNV.Module.Test SHARED adapter.cpp test_rows.cpp)
target_compile_definitions(FNV.Module.Test PRIVATE SE_TEST)
target_link_libraries(FNV.Module.Test PRIVATE FNVCore)

# in-game test build (build.cmd probe): loads the save named in probe-load.txt from the main menu; never packaged
add_library(FNV.Module.Probe SHARED EXCLUDE_FROM_ALL adapter.cpp)
target_compile_definitions(FNV.Module.Probe PRIVATE HUB_PROBE)
target_link_libraries(FNV.Module.Probe PRIVATE FNVCore)
