cmake_minimum_required(VERSION 3.20)
project(LuaBridge C CXX)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")

# MinHook v1.3.3 ships no CMakeLists, so its sources are compiled here.
include(FetchContent)
FetchContent_Declare(minhook GIT_REPOSITORY https://github.com/TsudaKageyu/minhook GIT_TAG v1.3.3)
FetchContent_MakeAvailable(minhook)
set(MH ${minhook_SOURCE_DIR})
# MinHook looks for trampoline memory only within +-1 GB of the target (MAX_MEMORY_RANGE 0x40000000); TWW3's 229 MB
# Warhammer3.exe and its heaps can fill that window, so hooking lua_pcall failed with MH_ERROR_MEMORY_ALLOC (seen
# 2026-11-20 and 2026-11-28). Its rel32 jump reaches +-2 GB: compile buffer.c with the range just under that.
file(READ ${MH}/src/buffer.c MH_BUFFER)
string(REPLACE "#define MAX_MEMORY_RANGE 0x40000000" "#define MAX_MEMORY_RANGE 0x7FF00000" MH_BUFFER "${MH_BUFFER}")
if(NOT MH_BUFFER MATCHES "MAX_MEMORY_RANGE 0x7FF00000")
    message(FATAL_ERROR "MinHook buffer.c: MAX_MEMORY_RANGE line not found")
endif()
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/mh_buffer.c "${MH_BUFFER}")
add_library(minhook STATIC ${CMAKE_CURRENT_BINARY_DIR}/mh_buffer.c ${MH}/src/hook.c ${MH}/src/trampoline.c ${MH}/src/hde/hde32.c ${MH}/src/hde/hde64.c)
target_include_directories(minhook PUBLIC ${MH}/include PRIVATE ${MH}/src)

add_library(LuaBridge SHARED bridge.cpp pipe.cpp keys.cpp pdb.cpp absjmp.cpp)
target_include_directories(LuaBridge PRIVATE ${MH}/src/hde)
target_compile_features(LuaBridge PRIVATE cxx_std_17)
target_compile_definitions(LuaBridge PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN)
target_link_libraries(LuaBridge PRIVATE minhook)
