@echo off
rem Builds out\x86\Settlers4.Module.dll (+ Settlers4.Module.Test.dll for the offline tests), Win32: S4_Main.exe is 32-bit.
rem Needs the Settlers IV Cheat Menu's sources (Settlers4 Mod Sources\CheatMenu\src and sdk\S4ModApi.h).
setlocal
set CMAKE=D:\VS2022BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe
cd /d "%~dp0"
if not exist build\x86\Settlers4Module.sln (
    "%CMAKE%" -S . -B build\x86 -G "Visual Studio 17 2022" -A Win32 || exit /b 1
)
"%CMAKE%" --build build\x86 --config Release --target Settlers4.Module Settlers4.Module.Test || exit /b 1
if not exist out\x86 mkdir out\x86
copy /y build\x86\Release\Settlers4.Module.dll out\x86\ >nul || exit /b 1
copy /y build\x86\Release\Settlers4.Module.Test.dll out\x86\ >nul || exit /b 1
echo built out\x86\Settlers4.Module.dll
exit /b 0
