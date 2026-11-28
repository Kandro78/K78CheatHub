@echo off
rem Builds out\x86\FNV.Module.dll (+ FNV.Module.Test.dll for the offline tests), Win32: FalloutNV.exe is 32-bit.
rem Needs the FNV Cheat Menu's xNVSE sources (FNV Mod Sources\_ref\xNVSE) and its common_vc9.lib.
setlocal
set CMAKE=D:\VS2022BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe
cd /d "%~dp0"
if not exist build\x86\FNVModule.sln (
    "%CMAKE%" -S . -B build\x86 -G "Visual Studio 17 2022" -A Win32 || exit /b 1
)
"%CMAKE%" --build build\x86 --config Release --target FNV.Module FNV.Module.Test || exit /b 1
if not exist out\x86 mkdir out\x86
copy /y build\x86\Release\FNV.Module.dll out\x86\ >nul || exit /b 1
copy /y build\x86\Release\FNV.Module.Test.dll out\x86\ >nul || exit /b 1
echo built out\x86\FNV.Module.dll
exit /b 0
