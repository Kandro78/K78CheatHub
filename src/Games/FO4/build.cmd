@echo off
rem Builds out\x64\FO4.Module.dll (+ FO4.Module.Test.dll for the offline tests), x64: Fallout4.exe (1.11.240) is 64-bit.
rem Needs the FO4 Cheat Menu's F4SE sources and prebuilt common library (FO4 Mod Sources\f4se-src, extern).
setlocal
set CMAKE=D:\VS2022BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe
cd /d "%~dp0"
if not exist build\x64\FO4Module.sln (
    "%CMAKE%" -S . -B build\x64 -G "Visual Studio 17 2022" -A x64 || exit /b 1
)
"%CMAKE%" --build build\x64 --config Release --target FO4.Module FO4.Module.Test || exit /b 1
if not exist out\x64 mkdir out\x64
copy /y build\x64\Release\FO4.Module.dll out\x64\ >nul || exit /b 1
copy /y build\x64\Release\FO4.Module.Test.dll out\x64\ >nul || exit /b 1
echo built out\x64\FO4.Module.dll
if /i not "%1"=="probe" exit /b 0
rem the in-game test build (HUB_PROBE): copied over the hub's module for a pass by testing\hub-pass.ps1, never packaged
"%CMAKE%" -S . -B build\x64 >nul || exit /b 1
"%CMAKE%" --build build\x64 --config Release --target FO4.Module.Probe || exit /b 1
copy /y build\x64\Release\FO4.Module.Probe.dll out\x64\ >nul || exit /b 1
echo built out\x64\FO4.Module.Probe.dll
exit /b 0
