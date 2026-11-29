cmake_minimum_required(VERSION 3.21)
project(DAOModule C CXX)

# DAO.Module.dll (Win32): the DAO Cheat Menu's game script (cm_cmd.nss, embedded compiled from the mod's build), its engine
# calls (modbase\engine.h) and item database (modbase\itemdb.inl) on SeHost, started by the bootstrap's native route
# (trainer_start). The mod's DLL itself (dinput8 proxy, ImGui overlay) stays out.
# DAO.Module.Test.dll: the same plus an export that lists the row table (offline tests only, never packaged).
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "DAO.Module is 32-bit: configure with -A Win32")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")

get_filename_component(MOD "${CMAKE_CURRENT_LIST_DIR}/../../../../DAO CheatMenu/modbase" ABSOLUTE)
if(NOT EXISTS "${MOD}/build/cm_cmd_ncs.h")
    message(FATAL_ERROR "build the DAO Cheat Menu first (modbase\build.ps1 writes ${MOD}/build/cm_cmd_ncs.h)")
endif()

add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../../SeHost sehost)

add_library(DAO.Module SHARED adapter.cpp)
target_include_directories(DAO.Module PRIVATE "${MOD}")
target_compile_definitions(DAO.Module PRIVATE WIN32 NDEBUG _CRT_SECURE_NO_WARNINGS)
target_compile_options(DAO.Module PRIVATE /utf-8 /EHsc /W3)
target_link_libraries(DAO.Module PRIVATE SeHost)

add_library(DAO.Module.Test SHARED adapter.cpp test_rows.cpp)
target_include_directories(DAO.Module.Test PRIVATE "${MOD}")
target_compile_definitions(DAO.Module.Test PRIVATE WIN32 NDEBUG _CRT_SECURE_NO_WARNINGS SE_TEST)
target_compile_options(DAO.Module.Test PRIVATE /utf-8 /EHsc /W3)
target_link_libraries(DAO.Module.Test PRIVATE SeHost)
