@echo off
rem Builds out\x64\Kenshi.Cheats.dll (VS2010 v100 toolset: the game's classes have the VS2010 std layout) and
rem out\x64\Kenshi.Module.dll (+ Kenshi.Module.Test.dll for the offline tests) with VS 2022 / CMake, x64.
rem Needs VS2010's VC (the mod's own toolset), its Windows SDK 7.0A and the mod's KenshiLib deps (Kenshi Mod Sources\deps).
setlocal
cd /d "%~dp0"
set MOD=%~dp0..\..\..\..\Kenshi Mod Sources\CheatMenu
set DEPS=%~dp0..\..\..\..\Kenshi Mod Sources\deps\KenshiLib_Examples_deps
rem VS2010's VC folder from the registry (reinstalled to G: on 2026-12-10), else the default path
set VC10=
for /f "tokens=2,*" %%a in ('reg query "HKLM\SOFTWARE\WOW6432Node\Microsoft\VisualStudio\SxS\VC7" /v 10.0 2^>nul ^| find "10.0"') do set "VC10=%%b"
if not defined VC10 set VC10=C:\Program Files (x86)\Microsoft Visual Studio 10.0\VC
if "%VC10:~-1%"=="\" set "VC10=%VC10:~0,-1%"
set SDK7=C:\Program Files (x86)\Microsoft SDKs\Windows\v7.0A
if not exist "%VC10%\bin\amd64\cl.exe" goto :novc
if not exist "%DEPS%\KenshiLib\Include\Defines.h" goto :nodeps
if not exist build\cheats mkdir build\cheats
if not exist out\x64 mkdir out\x64

rem ---- Kenshi.Cheats.dll (v100) ----
setlocal
set "PATH=%VC10%\bin\amd64;%VC10%\..\Common7\IDE;%PATH%"
set "INCLUDE=%VC10%\include;%SDK7%\Include"
set "LIB=%VC10%\lib\amd64;%SDK7%\Lib\x64;%DEPS%\boost_1_60_0\stage\lib"
set CFLAGS=/nologo /c /O2 /Oi /GL- /Gy /MD /EHsc /W3 /Zi /DNDEBUG /D_CONSOLE /DUNICODE /D_UNICODE /DTRAINER /FIklib_shim.h /I. /I"%MOD%" /I"%DEPS%" /I"%DEPS%\KenshiLib\Include" /I"%DEPS%\KenshiLib\Include\ogre" /I"%DEPS%\boost_1_60_0" /Fdbuild\cheats\ /Fobuild\cheats\
cl %CFLAGS% shims.cpp "%MOD%\Items.cpp" "%MOD%\Money.cpp" || exit /b 1
ml64 /nologo /c /Fobuild\cheats\stubs.obj stubs.asm || exit /b 1
link /nologo /DLL /INCREMENTAL:NO /OPT:REF /OPT:ICF /DEBUG /MACHINE:X64 /OUT:build\cheats\Kenshi.Cheats.dll /PDB:build\cheats\Kenshi.Cheats.pdb ^
    build\cheats\shims.obj build\cheats\Items.obj build\cheats\Money.obj build\cheats\stubs.obj "%DEPS%\KenshiLib\Libraries\OgreMain_x64.lib" || exit /b 1
copy /y build\cheats\Kenshi.Cheats.dll out\x64\ >nul || exit /b 1
endlocal

rem ---- Kenshi.Module.dll (VS 2022) ----
call "%~dp0..\..\cmake-env.cmd"
if not exist build\x64\CMakeCache.txt (
    "%CMAKE%" -S . -B build\x64 -G "Visual Studio 17 2022" -A x64 || exit /b 1
)
"%CMAKE%" --build build\x64 --config Release --target Kenshi.Module Kenshi.Module.Test || exit /b 1
copy /y build\x64\Release\Kenshi.Module.dll out\x64\ >nul || exit /b 1
copy /y build\x64\Release\Kenshi.Module.Test.dll out\x64\ >nul || exit /b 1
echo built out\x64\Kenshi.Module.dll and Kenshi.Cheats.dll
exit /b 0
:novc
echo VS2010 x64 compiler missing: "%VC10%\bin\amd64\cl.exe"
exit /b 1
:nodeps
echo KenshiLib deps missing: "%DEPS%"
exit /b 1
