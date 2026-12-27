# ModuPlay

**An interactive 3D modular game controller** · C9 · C++11 · OpenGL / GLU / GLUT

Swap the left stick and D-pad, replace the OLED with a touchpad, or switch rear plates. Watch the latch release before each exchange, then separate the modules to see how the parts fit.

![ModuPlay with offset sticks, an OLED and four rear paddles](docs/images/front.png)

[Source](src/ModuPlay.cpp) · [Build on Windows](#build-on-windows) · [Controls](#controls)

## Build on Windows

Use a 64-bit MinGW-w64 toolchain with `g++` on PATH, a matching MinGW freeglut package and a driver with legacy OpenGL support. Open Command Prompt in the repository root and set the path to your freeglut installation.

```bat
set "FREEGLUT_ROOT=C:\libraries\freeglut"
build.bat
build\ModuPlay.exe
```

The script looks for `include\GL\glut.h`, `lib\libfreeglut.dll.a` and `bin\libfreeglut.dll`. It also supports the paired `lib\x64` and `bin\x64` layout. If the variable is unset, it checks `..\third_party\freeglut`. The build copies the runtime DLL beside the executable.

For an IDE project, compile only [src/ModuPlay.cpp](src/ModuPlay.cpp) as C++11 and link `freeglut`, `glu32` and `opengl32`. The program generates its geometry and textures at runtime. The images in this README are screenshots.

## Controls

| Input | Action |
| --- | --- |
| **1** | Swap the left stick and D-pad to alternate between offset and aligned sticks. |
| **2** | Exchange the OLED and touchpad. |
| **3** | Cycle the rear plate through four paddles, a flat plate and two paddles. |
| **Space** | Test the left stick, A button, center module and any installed paddles together. |
| **E** | Separate or reassemble the modules. Press again to reverse the motion. |
| **Arrow keys** or **left drag** | Orbit the camera. |
| **H** | Hide or show the guide. |
| **R** / **Esc** | Reset the scene / quit. |

Start with **R**. Try **1**, **2**, **Space**, then **3** twice and **Space** again. Wait for the control labels to return after each exchange. Press **E** and drag to inspect the sockets. Reassemble before starting another exchange.

| Rear plate | Exploded view |
| --- | --- |
| ![Four rear paddles and the orange latch](docs/images/rear.png) | ![Detached modules and exposed contacts](docs/images/exploded.png) |

## How it works

- [Animation and input](src/ModuPlay.cpp#L210) drive a shared pose. The left modules rise to different heights before crossing. The slot assignments change when the animation finishes.
- [Rendering](src/ModuPlay.cpp#L176) uses three lights, generated textures and planar shadows. Each shadow sample uses a separate stencil bit, up to eight samples.
- [The OLED waveform](src/ModuPlay.cpp#L1397) uses a cubic Bézier curve. [The grips](src/ModuPlay.cpp#L1894) use bicubic patches. [The shell](src/ModuPlay.cpp#L2916) combines tessellated openings and shaped surface strips.

Tested on Windows x64 with MinGW-w64 GCC 8.1.0 and freeglut.
