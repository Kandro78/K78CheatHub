cmake_minimum_required(VERSION 3.21)
project(Eu4Module C CXX)

# EU4.Module.dll (x64): console commands through the game's own console executor, on SeHost.
# EU4.Module.Test.dll: adapter.cpp again plus test_rows.cpp (offline tests only, never packaged).
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "EU4.Module is 64-bit: configure with -A x64")
endif()

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded") # static CRT, as SeHost
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../../SeHost sehost)

add_library(EU4.Module SHARED adapter.cpp)
target_compile_features(EU4.Module PRIVATE cxx_std_20)
target_compile_options(EU4.Module PRIVATE /utf-8 /W3)
target_link_libraries(EU4.Module PRIVATE SeHost)

add_library(EU4.Module.Test SHARED adapter.cpp test_rows.cpp)
target_compile_features(EU4.Module.Test PRIVATE cxx_std_20)
target_compile_options(EU4.Module.Test PRIVATE /utf-8 /W3)
target_compile_definitions(EU4.Module.Test PRIVATE SE_TEST)
target_link_libraries(EU4.Module.Test PRIVATE SeHost)

