cmake_minimum_required(VERSION 3.20)
project(LuaTarget CXX)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")
add_executable(LuaTarget main.cpp)
target_compile_features(LuaTarget PRIVATE cxx_std_17)
target_compile_definitions(LuaTarget PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN)

# The bridge's PDB lookup on a module file (read only), for the Hades x64 symbol test.
add_executable(PdbProbe pdbprobe.cpp ../../src/LuaBridge/pdb.cpp)
target_compile_features(PdbProbe PRIVATE cxx_std_17)
target_compile_definitions(PdbProbe PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN)
target_include_directories(PdbProbe PRIVATE ../../src/LuaBridge)
