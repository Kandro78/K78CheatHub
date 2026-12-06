@echo off
cd /d "%~dp0" && call "%~dp0..\cmake-module.cmd" x64 EU4 %1
