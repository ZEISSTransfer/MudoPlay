#ifndef MODUPLAY_MODULES_H
#define MODUPLAY_MODULES_H

#ifdef _WIN32
#include <windows.h>
#endif
#include <GL/gl.h>
#include <GL/glu.h>
#include <GL/glut.h>

#include "params.h"

namespace ModuPlay {

// Draw one of the 4 interchangeable chamfered-octagonal front modules at its local origin (Z=0 = deck plane)
void drawFrontModule(ModuleType type,
                     ThemeType theme,
                     const PresentationState& pres,
                     bool isSelected,
                     bool shadowPass = false);

// Draw the swappable Center Trapezoid module (OLED Display or Clickable Touchpad) at local origin
void drawCenterModule(CenterType type,
                      const Configuration& cfg,
                      const PresentationState& pres,
                      bool shadowPass = false);

// Draw the swappable whole R20 L-shaped Rear Plate (rear + lock + slide + 0/2/4 wings) at local origin
void drawRearModule(RearType type,
                    ThemeType theme,
                    const PresentationState& pres,
                    float slideOffsetMm,
                    bool shadowPass = false);

// Draw dashed glLineStipple assembly guide lines during Exploded View or Swap animation
void drawExplodeGuides(float explodeAmount);

} // namespace ModuPlay

#endif // MODUPLAY_MODULES_H
