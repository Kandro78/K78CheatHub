@echo off
rem Builds out\x64\Enderal.Module.dll (+ Enderal.Module.Test.dll for the offline tests) and copies the mod's English
rem texts beside them. Needs the Enderal Cheat Menu's release build tree (its fetched dependencies) and its
rem build\Interface\Translations (python translations\build_translations.py in the mod).
setlocal
cd /d "%~dp0"
set "MOD=%~dp0..\..\..\..\Enderal Mod Sources\EnderalCheatMenu"
set "TEXTS=%MOD%\build\Interface\Translations\EnderalCheatMenu_english.txt"
if not exist "%TEXTS%" (echo missing %TEXTS%: run python translations\build_translations.py in the mod & exit /b 1)
call "%~dp0..\..\cmake-env.cmd"
call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
rem MinHook for SeHost: LuaBridge's fetched copy (nothing downloaded twice).
set "MHDIR=%~dp0..\..\LuaBridge\build\x64\_deps\minhook-src"
if not exist build\x64\build.ninja (
    cmake -S . -B build\x64 -G Ninja -DCMAKE_BUILD_TYPE=Release "-DFETCHCONTENT_SOURCE_DIR_MINHOOK=%MHDIR%" || exit /b 1
)
cmake --build build\x64 --target Enderal.Module Enderal.Module.Test || exit /b 1
if not exist out\x64 mkdir out\x64
copy /y build\x64\Enderal.Module.dll out\x64\ >nul || exit /b 1
copy /y build\x64\Enderal.Module.Test.dll out\x64\ >nul || exit /b 1
copy /y "%TEXTS%" out\x64\ >nul || exit /b 1
echo built out\x64\Enderal.Module.dll
exit /b 0
