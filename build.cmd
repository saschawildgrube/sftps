@echo off
setlocal
cd /d "%~dp0"

set "CONFIGURATION=%~1"
if not defined CONFIGURATION set "CONFIGURATION=Release"
if /i "%CONFIGURATION%"=="Release" goto configuration_ok
if /i "%CONFIGURATION%"=="Debug" goto configuration_ok
echo Usage: build.cmd [Release or Debug]
exit /b 1

:configuration_ok
set "PROJECT=sftps.vcxproj"
if /i "%~2"=="tests" set "PROJECT=tests.vcxproj"
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" (
    echo Install Microsoft C++ Build Tools, MFC x86/x64, and a Windows SDK first.
    exit /b 1
)
set "VSINSTALL="
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 Microsoft.VisualStudio.Component.VC.ATLMFC -property installationPath`) do set "VSINSTALL=%%i"
if not defined VSINSTALL (
    echo No completed installation with MSVC and MFC x86/x64 was found.
    echo Wait for Visual Studio Installer to finish, then run this script again.
    exit /b 1
)

"%VSINSTALL%\MSBuild\Current\Bin\MSBuild.exe" "%PROJECT%" /m /nologo /p:Configuration=%CONFIGURATION% /p:Platform=Win32 /verbosity:minimal
exit /b %errorlevel%
