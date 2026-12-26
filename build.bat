@echo off
setlocal
set "ROOT=%~dp0"
if not defined FREEGLUT_ROOT set "FREEGLUT_ROOT=%ROOT%..\third_party\freeglut"
set "FREEGLUT_INC=%FREEGLUT_ROOT%\include"
set "FREEGLUT_LIB=%FREEGLUT_ROOT%\lib"
set "FREEGLUT_DLL=%FREEGLUT_ROOT%\bin\libfreeglut.dll"

if not exist "%ROOT%build" mkdir "%ROOT%build"

echo [ModuPlay] Compiling with pure standard GLUT/GLU headers...
g++ -std=c++17 -O2 -Wall -Wextra ^
    -I "%FREEGLUT_INC%" ^
    "%ROOT%src\materials.cpp" ^
    "%ROOT%src\geometry_hull.cpp" ^
    "%ROOT%src\modules.cpp" ^
    "%ROOT%src\main.cpp" ^
    -L "%FREEGLUT_LIB%" ^
    -lfreeglut -lopengl32 -lglu32 ^
    -static-libgcc -static-libstdc++ ^
    -o "%ROOT%build\moduplay.exe"

if errorlevel 1 (
    echo [ModuPlay] BUILD FAILED!
    exit /b 1
)

copy /Y "%FREEGLUT_DLL%" "%ROOT%build\libfreeglut.dll" >nul
if errorlevel 1 exit /b 1
echo [ModuPlay] Build succeeded: %ROOT%build\moduplay.exe
endlocal
