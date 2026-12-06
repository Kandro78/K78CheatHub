@echo off
rem JavaBridge.dll, x64 only (Project Zomboid is x64).
setlocal
call "%~dp0..\cmake-env.cmd"
cd /d "%~dp0"
"%CMAKE%" -S . -B build\x64 -G "Visual Studio 17 2022" -A x64 || exit /b 1
"%CMAKE%" --build build\x64 --config Release || exit /b 1
if not exist out\x64 mkdir out\x64
copy /y build\x64\Release\JavaBridge.dll out\x64\JavaBridge.dll >nul || exit /b 1
echo built out\x64\JavaBridge.dll
