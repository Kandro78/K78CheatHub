cmake_minimum_required(VERSION 3.20)
project(JavaBridge CXX)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")
set(JDK_HOME "$ENV{USERPROFILE}/Tools/jdk-21.0.13+9" CACHE PATH "JDK whose jni.h is used (headers only, nothing linked)")

# The pipe server and key names are LuaBridge's own files, compiled in here, not copied.
add_library(JavaBridge SHARED bridge_jni.cpp ../LuaBridge/pipe.cpp ../LuaBridge/keys.cpp)
target_compile_features(JavaBridge PRIVATE cxx_std_17)
target_compile_definitions(JavaBridge PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN)
target_include_directories(JavaBridge PRIVATE ${JDK_HOME}/include ${JDK_HOME}/include/win32)
