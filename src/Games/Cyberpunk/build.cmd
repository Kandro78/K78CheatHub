@echo off
rem Builds out\x64\Cyberpunk.Module.dll (+ Cyberpunk.Module.Test.dll for the offline tests) with VS 2022 / CMake, x64.
rem The first configure downloads the pinned RED4ext.SDK (header-only) into build\x64\_deps.
setlocal
set CMAKE=D:\VS2022BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe
cd /d "%~dp0"
if not exist build\x64\CyberpunkModule.sln (
    "%CMAKE%" -S . -B build\x64 -G "Visual Studio 17 2022" -A x64 || exit /b 1
)
"%CMAKE%" --build build\x64 --config Release --target Cyberpunk.Module Cyberpunk.Module.Test || exit /b 1
if not exist out\x64 mkdir out\x64
copy /y build\x64\Release\Cyberpunk.Module.dll out\x64\ >nul || exit /b 1
copy /y build\x64\Release\Cyberpunk.Module.Test.dll out\x64\ >nul || exit /b 1
echo built out\x64\Cyberpunk.Module.dll
if /i not "%1"=="probe" exit /b 0
rem the in-game test build with the cp.probe row: copy it over the hub's Cyberpunk.Module.dll for a test, never package it
"%CMAKE%" -S . -B build\x64 >nul || exit /b 1
"%CMAKE%" --build build\x64 --config Release --target Cyberpunk.Module.Probe || exit /b 1
copy /y build\x64\Release\Cyberpunk.Module.Probe.dll out\x64\ >nul || exit /b 1
echo built out\x64\Cyberpunk.Module.Probe.dll
exit /b 0
