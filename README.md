# ModuPlay · Interactive 3D Modular Game Controller

Explore a modular controller in real time. The mechanical lock opens, parts lift and exchange places, then the lock closes. The program draws every step in C++ using fixed-function OpenGL, GLU and GLUT.

![ModuPlay running with the keyboard guide visible](docs/controls.png)

## Try it in one minute

1. Press `1` to swap the two left modules. Watch the orange lock and wait for the guide to return before the next swap.
2. Press `I`, then use the arrow keys to tilt the left stick. Tap `J` to press the A button.
3. Press `2` to replace the OLED with a touchpad. Move the touch point with the arrows and press `Space` to see the ripple.
4. Press `F3` for a rear view. Tap `Space` to flex the paddles. Press `3` to exchange the entire rear plate. Press `3` again after the swap to try the next plate.
5. Press `E` and drag to inspect the separated parts. Press `E` again to reassemble or `R` to reset.

## Controls

The guide opens at startup. It clears the path during a swap and returns when the parts lock in place. Press `H` to hide or restore it, or right-click for a menu.

| Key | Action |
| --- | --- |
| `1` | Exchange the two left slots. From the default layout this swaps the stick and D-pad. |
| `2` / `3` | Exchange OLED and touchpad / cycle the rear plate through 4, 0 and 2 paddles. |
| `5` – `8` | Choose two front slots. Top row `5` and `7`, bottom row `6` and `8`, from left to right. Repeat a key to cancel. |
| `E` | Separate or reassemble the modules. Reassemble before swapping. |
| `I` | Switch between camera and input modes. |
| Arrows / `J` | Orbit in camera mode. In input mode, arrows move the left stick or touch point, and `J` presses A. |
| `Space` / `G` / `P` | Press Home and activate installed touchpad and paddles / cycle trigger travel / flash the capture button. |
| Drag / `+` / `-` / `A` | Orbit / zoom in / zoom out / toggle automatic rotation. |
| `F1` – `F4` | Three-quarter, front, rear and side views. |
| `T` / `S` | Switch the finish / toggle single and soft shadows. |
| `W` / `C` / `N` / `F` | Toggle wireframe, Bézier control net, normals and flat shading. |
| `R` / `Esc` | Reset at any time / quit. |

## Build on Windows

Use MinGW-w64 with a C++17 compiler on PATH and a matching freeglut package. The build expects `include\GL\glut.h`, the MinGW import library under `lib`, and `bin\libfreeglut.dll`. By default it searches `..\third_party\freeglut` relative to the repository. To use another location, run these commands in Command Prompt from the repository root, substituting your local path.

```bat
set "FREEGLUT_ROOT=C:\libraries\freeglut"
build.bat
build\moduplay.exe
```

The program requests multisampling when available and prints the actual sample count at launch. Use `build\moduplay.exe --no-msaa` to disable it. Tested with MinGW-w64 GCC 8.1.0 and NVIDIA OpenGL on Windows. No external model, texture or video files are required at runtime.

## Implementation and reference

- [Interaction and rendering](src/main.cpp) handles the GLUT callbacks, animation phases, camera, HUD, stencil shadows and capture modes.
- [Hull](src/geometry_hull.cpp), [modules](src/modules.cpp) and [materials](src/materials.cpp) implement the surfaces, detachable parts, lighting and procedural textures. [Parameters](src/params.h) use millimetres for the model geometry.
- [R20 orthographic views](design/v06/R20/v06-engineering-blueprint-4view.png) and [sections](design/v06/R20/v06-engineering-sections.png) document the geometry reference. The final grip facets and shoulder details were refined in C++.
- [Design concept](design/v06/v06-ortho-visual-concept.jpg) and [exploded concept](design/v06/v06-hero-exploded-concept.jpg) show the original visual direction. The first image on this page is from the running program.

For repeatable stills, create a destination directory, then run `build\moduplay.exe --capture out` for six studio views or `build\moduplay.exe --capture-ortho out` for four orthographic views. Additional inspection modes are `--capture-m1c`, `--capture-m1d-swap`, `--capture-m1e` and `--dump-hull-tris`, each followed by a destination directory. Startup clearance checks use sampled geometry and do not prove continuous collision freedom.
