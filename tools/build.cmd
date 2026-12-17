@echo off
rem Configure and build with MSVC x86 from VS 2022 Build Tools: tools\build.cmd [RelWithDebInfo|Debug|Release]
setlocal
set CONFIG=%1
set OUT=build
if not "%SHOGOBOT_BUILD_DIR%"=="" set OUT=%SHOGOBOT_BUILD_DIR%
if "%CONFIG%"=="" set CONFIG=RelWithDebInfo
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath`) do set VS=%%i
call "%VS%\VC\Auxiliary\Build\vcvars32.bat" >nul || exit /b 1
cd /d "%~dp0.."
cmake -S . -B %OUT% -G Ninja -DCMAKE_BUILD_TYPE=%CONFIG% || exit /b 1
cmake --build %OUT% || exit /b 1
