@echo off
setlocal
set CMAKE=D:\VS2022BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe
cd /d "%~dp0"
call :build Win32 x86 || exit /b 1
call :build x64 x64 || exit /b 1
exit /b 0

:build
"%CMAKE%" -S . -B build\%2 -G "Visual Studio 17 2022" -A %1 || exit /b 1
"%CMAKE%" --build build\%2 --config Release || exit /b 1
if not exist out\%2 mkdir out\%2
copy /y build\%2\Release\LuaTarget.exe out\%2\LuaTarget.exe >nul || exit /b 1
copy /y build\%2\Release\PdbProbe.exe out\%2\PdbProbe.exe >nul || exit /b 1
echo built out\%2\LuaTarget.exe
exit /b 0
