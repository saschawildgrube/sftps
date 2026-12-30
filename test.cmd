@echo off
setlocal
cd /d "%~dp0"
set "CONFIGURATION=%~1"
if not defined CONFIGURATION set "CONFIGURATION=Release"
call build.cmd "%CONFIGURATION%" tests
if errorlevel 1 exit /b 1
"build\%CONFIGURATION%\sftps-tests.exe"
exit /b %errorlevel%
