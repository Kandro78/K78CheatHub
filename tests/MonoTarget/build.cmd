@echo off
setlocal
set CMAKE=D:\VS2022BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe
cd /d "%~dp0"
"%CMAKE%" -S . -B build -G "Visual Studio 17 2022" -A x64 || exit /b 1
"%CMAKE%" --build build --config Release || exit /b 1
if not exist out mkdir out
copy /y build\Release\MonoTarget.exe out\MonoTarget.exe >nul || exit /b 1
echo built out\MonoTarget.exe
