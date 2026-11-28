cmake_minimum_required(VERSION 3.20)
project(SeHost C CXX)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")

# MinHook v1.3.3 (no CMakeLists upstream): LuaBridge's fetched copy when it exists, else CMake fetches it.
if(NOT FETCHCONTENT_SOURCE_DIR_MINHOOK)
    if(CMAKE_SIZEOF_VOID_P EQUAL 8)
        set(_arch x64)
    else()
        set(_arch x86)
    endif()
    set(_mh ${CMAKE_CURRENT_LIST_DIR}/../LuaBridge/build/${_arch}/_deps/minhook-src)
    if(EXISTS ${_mh}/include/MinHook.h)
        set(FETCHCONTENT_SOURCE_DIR_MINHOOK ${_mh})
    endif()
endif()
include(FetchContent)
FetchContent_Declare(minhook GIT_REPOSITORY https://github.com/TsudaKageyu/minhook GIT_TAG v1.3.3)
FetchContent_MakeAvailable(minhook)
set(MH ${minhook_SOURCE_DIR})

# One static library with MinHook inside, so a module links only SeHost (add_subdirectory, or out\<arch>\SeHost.lib).
# The LuaBridge pipe and key names are compiled in from their own files, not copied.
add_library(SeHost STATIC host.cpp frame.cpp guard.cpp ../LuaBridge/pipe.cpp ../LuaBridge/keys.cpp
    ${MH}/src/buffer.c ${MH}/src/hook.c ${MH}/src/trampoline.c ${MH}/src/hde/hde32.c ${MH}/src/hde/hde64.c)
target_compile_features(SeHost PUBLIC cxx_std_17)
target_compile_definitions(SeHost PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN)
target_include_directories(SeHost PUBLIC ${CMAKE_CURRENT_LIST_DIR} PRIVATE ${MH}/include)
target_link_libraries(SeHost PUBLIC version)
