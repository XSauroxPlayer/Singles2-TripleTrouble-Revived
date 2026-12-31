@echo off
rem Builds wrapper\build\out\Release\d3d9.dll (32-bit) and launcher\build\Release\Singles2TripleTrouble.exe and copies
rem them into game\ (made by tools\build.py), with the default Singles2Revived.ini. Needs Visual Studio 2022 with the
rem C++ desktop tools; Python 3 with pefile for the launcher's icon.
setlocal
set "CMAKE=%ProgramFiles%\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
if not exist "%CMAKE%" set CMAKE=cmake
cd /d "%~dp0"
if not exist wrapper\build\CMakeCache.txt (
    "%CMAKE%" -S wrapper -B wrapper\build -A Win32 || exit /b 1
)
"%CMAKE%" --build wrapper\build --config Release -- /m:4 /v:minimal || exit /b 1
if not exist launcher\build mkdir launcher\build
if not exist launcher\build\singles2.ico if exist decomp\singles2\Singles2.exe python -I tools\icon.py decomp\singles2\Singles2.exe launcher\build\singles2.ico
if not exist launcher\build\CMakeCache.txt (
    "%CMAKE%" -S launcher -B launcher\build -A Win32 || exit /b 1
)
"%CMAKE%" --build launcher\build --config Release -- /m:4 /v:minimal || exit /b 1
if exist game\Singles2.exe (
    copy /y wrapper\build\out\Release\d3d9.dll game\ >nul
    copy /y launcher\build\Release\Singles2TripleTrouble.exe game\ >nul
    if not exist game\Singles2Revived.ini copy /y wrapper\Singles2Revived.ini game\ >nul
    echo game\d3d9.dll and game\Singles2TripleTrouble.exe updated
) else (
    echo game\ not built yet: run python tools\build.py
)
