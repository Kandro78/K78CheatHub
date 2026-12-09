@echo off
cd /d "%~dp0" && call "%~dp0..\cmake-module.cmd" x64 DS3 %1
