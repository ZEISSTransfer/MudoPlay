@echo off
setlocal
cd /d "%~dp0" || exit /b 1
if not defined FREEGLUT_ROOT set "FREEGLUT_ROOT=%~dp0..\third_party\freeglut"
set "LIBDIR=%FREEGLUT_ROOT%\lib"
set "BINDIR=%FREEGLUT_ROOT%\bin"
if exist "%LIBDIR%\x64\libfreeglut.dll.a" (
    set "LIBDIR=%FREEGLUT_ROOT%\lib\x64"
    set "BINDIR=%FREEGLUT_ROOT%\bin\x64"
)
if not exist "%FREEGLUT_ROOT%\include\GL\glut.h" goto missing
if not exist "%LIBDIR%\libfreeglut.dll.a" goto missing
if not exist "%BINDIR%\libfreeglut.dll" goto missing
if not exist build mkdir build
echo Building ModuPlay C9...
g++ -std=c++11 -O2 -Wall -Wextra -Werror ^
    -I "%FREEGLUT_ROOT%\include" "src\ModuPlay.cpp" ^
    -L "%LIBDIR%" -lfreeglut -lglu32 -lopengl32 ^
    -static-libgcc -static-libstdc++ -o "build\ModuPlay.exe"
if errorlevel 1 exit /b 1
copy /Y "%BINDIR%\libfreeglut.dll" "build\libfreeglut.dll" >nul
if errorlevel 1 exit /b 1
echo Ready: build\ModuPlay.exe
exit /b 0

:missing
echo freeglut not found under "%FREEGLUT_ROOT%". 1>&2
echo Set FREEGLUT_ROOT to the folder containing include, lib and bin. 1>&2
exit /b 1
