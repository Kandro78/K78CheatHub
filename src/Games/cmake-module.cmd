@echo off
rem Shared CMake builder for SeHost game modules: cmake-module.cmd <x86|x64> <Name> [probe]
setlocal
call "%~dp0..\cmake-env.cmd"
set "ARCH=%~1"
set "NAME=%~2"
set "VSARCH=x64"
if /i "%ARCH%"=="x86" set "VSARCH=Win32"
if not exist "build\%ARCH%\CMakeCache.txt" (
    "%CMAKE%" -S . -B "build\%ARCH%" -G "Visual Studio 17 2022" -A %VSARCH% || exit /b 1
)
"%CMAKE%" --build "build\%ARCH%" --config Release --target %NAME%.Module %NAME%.Module.Test || exit /b 1
if not exist "out\%ARCH%" mkdir "out\%ARCH%"
copy /y "build\%ARCH%\Release\%NAME%.Module.dll" "out\%ARCH%\" >nul || exit /b 1
copy /y "build\%ARCH%\Release\%NAME%.Module.Test.dll" "out\%ARCH%\" >nul || exit /b 1
echo built out\%ARCH%\%NAME%.Module.dll
if /i not "%~3"=="probe" exit /b 0
"%CMAKE%" -S . -B "build\%ARCH%" >nul || exit /b 1
"%CMAKE%" --build "build\%ARCH%" --config Release --target %NAME%.Module.Probe || exit /b 1
copy /y "build\%ARCH%\Release\%NAME%.Module.Probe.dll" "out\%ARCH%\" >nul || exit /b 1
echo built out\%ARCH%\%NAME%.Module.Probe.dll
exit /b 0
