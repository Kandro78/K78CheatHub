@echo off
rem Builds out\x64\Witcher3.Module.dll (+ Witcher3.Module.Test.dll for the offline tests) with VS 2022 / CMake, x64.
setlocal
set CMAKE=D:\VS2022BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe
cd /d "%~dp0"
if not exist build\x64\Witcher3Module.sln (
    "%CMAKE%" -S . -B build\x64 -G "Visual Studio 17 2022" -A x64 || exit /b 1
)
"%CMAKE%" --build build\x64 --config Release --target Witcher3.Module Witcher3.Module.Test || exit /b 1
if not exist out\x64 mkdir out\x64
copy /y build\x64\Release\Witcher3.Module.dll out\x64\ >nul || exit /b 1
copy /y build\x64\Release\Witcher3.Module.Test.dll out\x64\ >nul || exit /b 1
echo built out\x64\Witcher3.Module.dll
exit /b 0
