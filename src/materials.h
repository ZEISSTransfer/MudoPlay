#ifndef MODUPLAY_MATERIALS_H
#define MODUPLAY_MATERIALS_H

#ifdef _WIN32
#include <windows.h>
#endif
#include <GL/gl.h>
#include <GL/glu.h>
#include <GL/glut.h>

#include "params.h"

namespace ModuPlay {

struct TextureBank {
    GLuint gripDiamond  = 0;
    GLuint touchDots    = 0;
    GLuint oledBase     = 0;
    GLuint sphereMetal  = 0;
    bool   initialized  = false;
};

extern TextureBank gTex;

void initTextures();
void setupStudioLighting(ThemeType theme);
void setupClayLighting();

void setClayMaterialOverride(bool enabled);
bool isClayMaterialOverride();

// Paired / clean material helpers (zero fixed-function state leakage)
void applyCeramicMaterial(ThemeType theme);
void applyCeramicBevelMaterial(ThemeType theme);
void applyTitaniumMaterial(ThemeType theme);
void applyDarkSeamMaterial();
void applySocketFloorMaterial();
void applyRubberMaterial();
void applyMetalAccentMaterial();
void applyGoldContactMaterial();
void applyOrangeAccentMaterial();
void applyButtonCapMaterial(bool lightFace);

void beginTexturedSurface(GLuint texId, GLenum envMode = GL_MODULATE);
void endTexturedSurface();

void beginMetalReflection();
void endMetalReflection();

void beginEmission(float r, float g, float b);
void endEmission();

void beginHUD(int winW, int winH);
void endHUD();

} // namespace ModuPlay

#endif // MODUPLAY_MATERIALS_H
