#include "materials.h"
#include <vector>
#include <cmath>
#include <algorithm>

namespace ModuPlay {

TextureBank gTex;
static bool gClayOverride = false;

void setClayMaterialOverride(bool enabled) {
    gClayOverride = enabled;
}

bool isClayMaterialOverride() {
    return gClayOverride;
}

static GLuint uploadMipmapRGB(int w, int h, const std::vector<unsigned char>& rgb, GLint wrapMode) {
    GLuint id = 0;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrapMode);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrapMode);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    gluBuild2DMipmaps(GL_TEXTURE_2D, GL_RGB, w, h, GL_RGB, GL_UNSIGNED_BYTE, rgb.data());
    glBindTexture(GL_TEXTURE_2D, 0);
    return id;
}

void initTextures() {
    if (gTex.initialized) return;

    // 1. 256x256 Smooth neutral micro-diamond anti-slip grip pattern
    {
        const int W = 256, H = 256;
        std::vector<unsigned char> img(W * H * 3);
        for (int y = 0; y < H; ++y) {
            for (int x = 0; x < W; ++x) {
                int u = (x + y) & 15;
                int v = (x - y + 256) & 15;
                float du = std::fabs((float)u - 7.5f) / 7.5f;
                float dv = std::fabs((float)v - 7.5f) / 7.5f;
                float ridge = std::max(du, dv);
                float s = std::max(0.0f, std::min(1.0f, (ridge - 0.62f) / 0.34f));
                float sm = s * s * (3.0f - 2.0f * s);
                float shade = 0.99f - 0.11f * sm - 0.03f * ridge;
                unsigned char c = (unsigned char)std::max(0.0f, std::min(255.0f, shade * 255.0f));
                int idx = (y * W + x) * 3;
                img[idx + 0] = c;
                img[idx + 1] = c;
                img[idx + 2] = c;
            }
        }
        gTex.gripDiamond = uploadMipmapRGB(W, H, img, GL_REPEAT);
    }

    // 2. 256x256 Refined capacitive Gaussian micro-dot matrix
    {
        const int W = 256, H = 256;
        std::vector<unsigned char> img(W * H * 3);
        for (int y = 0; y < H; ++y) {
            for (int x = 0; x < W; ++x) {
                float dx = (float)(x % 16) - 7.5f;
                float dy = (float)(y % 16) - 7.5f;
                float dot = std::exp(-(dx * dx + dy * dy) / 3.0f);
                unsigned char c = (unsigned char)(196.0f + 56.0f * dot);
                int idx = (y * W + x) * 3;
                img[idx + 0] = c;
                img[idx + 1] = c;
                img[idx + 2] = (unsigned char)std::min(255, (int)c + 4);
            }
        }
        gTex.touchDots = uploadMipmapRGB(W, H, img, GL_REPEAT);
    }

    // 3. 512x256 Deep smoked-glass OLED backdrop (subtle reflection sheen & restrained amber glow)
    {
        const int W = 512, H = 256;
        std::vector<unsigned char> img(W * H * 3);
        for (int y = 0; y < H; ++y) {
            for (int x = 0; x < W; ++x) {
                float r = 16.0f, g = 17.5f, b = 21.0f;
                if (x < 10 || x >= W - 10 || y < 10 || y >= H - 10) {
                    r = 10.0f; g = 11.0f; b = 13.0f;
                } else if (x == 11 || x == W - 12 || y == 11 || y == H - 12) {
                    r = 115.0f; g = 62.0f; b = 26.0f;
                } else {
                    if (x % 32 == 0 || y % 32 == 0) { r += 5.0f; g += 6.0f; b += 7.0f; }
                    float nx = (float)x / W, ny = (float)y / H;
                    float sheen = std::exp(-std::pow((nx * 0.75f + (1.0f - ny) * 0.65f - 0.38f) / 0.22f, 2.0f)) * 18.0f
                                + std::max(0.0f, ny - 0.55f) * 14.0f;
                    r += sheen * 0.92f; g += sheen * 0.96f; b += sheen * 1.05f;
                    if (x >= 12 && x < W - 12 && y >= 12 && y < H - 12) {
                        float glow = std::exp(-std::max(0.0f, (float)(y - 12)) / 26.0f) * 0.34f;
                        r += glow * 205.0f; g += glow * 88.0f; b += glow * 20.0f;
                    }
                }
                int idx = (y * W + x) * 3;
                img[idx + 0] = (unsigned char)std::min(255.0f, r);
                img[idx + 1] = (unsigned char)std::min(255.0f, g);
                img[idx + 2] = (unsigned char)std::min(255.0f, b);
            }
        }
        gTex.oledBase = uploadMipmapRGB(W, H, img, GL_CLAMP);
    }

    // 4. 256x256 Clean satin brushed silver-grey anodized studio sphere map
    {
        const int W = 256, H = 256;
        std::vector<unsigned char> img(W * H * 3);
        for (int y = 0; y < H; ++y) {
            for (int x = 0; x < W; ++x) {
                float nx = ((float)x / (W - 1)) * 2.0f - 1.0f;
                float ny = ((float)y / (H - 1)) * 2.0f - 1.0f;
                float r2 = nx * nx + ny * ny;
                float base  = 0.78f + 0.13f * ny;
                float band1 = std::exp(-((ny - 0.44f) * (ny - 0.44f) * 10.0f + nx * nx * 1.2f)) * 0.22f;
                float band2 = std::exp(-(((nx - ny) * 0.7f + 0.35f) * ((nx - ny) * 0.7f + 0.35f) * 12.0f)) * 0.10f;
                float brush = 0.018f * std::sin((float)y * 1.45f);
                float v = std::max(0.66f, std::min(0.99f, base + band1 + band2 + brush - 0.06f * std::min(1.0f, r2)));
                int idx = (y * W + x) * 3;
                img[idx + 0] = (unsigned char)(v * 244.0f);
                img[idx + 1] = (unsigned char)(v * 246.0f);
                img[idx + 2] = (unsigned char)(v * 250.0f);
            }
        }
        gTex.sphereMetal = uploadMipmapRGB(W, H, img, GL_CLAMP);
    }

    gTex.initialized = true;
}

void setupStudioLighting(ThemeType theme) {
    glEnable(GL_LIGHTING);
    glEnable(GL_NORMALIZE);
    glLightModeli(GL_LIGHT_MODEL_LOCAL_VIEWER, GL_TRUE);

    const GLfloat globalAmb[4] = {0.20f, 0.20f, 0.21f, 1.0f};
    glLightModelfv(GL_LIGHT_MODEL_AMBIENT, globalAmb);

    // LIGHT0: Warm upper-left-front studio key (world space; canonical shadow light)
    glEnable(GL_LIGHT0);
    const GLfloat l0Amb[4]  = { 0.08f,  0.08f,   0.08f,  1.0f};
    const GLfloat l0Diff[4] = { 0.73f,  0.715f,  0.685f, 1.0f};
    const GLfloat l0Spec[4] = { 0.42f,  0.41f,   0.39f,  1.0f};
    glLightfv(GL_LIGHT0, GL_POSITION, KEY_LIGHT_POS);
    glLightfv(GL_LIGHT0, GL_AMBIENT,  l0Amb);
    glLightfv(GL_LIGHT0, GL_DIFFUSE,  l0Diff);
    glLightfv(GL_LIGHT0, GL_SPECULAR, l0Spec);

    // LIGHT1: Tabletop bounce + cool-neutral right-front-side fill (lifts lower front ceramic planes)
    glEnable(GL_LIGHT1);
    const GLfloat l1Pos[4]  = { 9.5f,  0.2f,  9.5f,  0.0f};
    const GLfloat l1Amb[4]  = { 0.04f, 0.045f, 0.05f, 1.0f};
    const GLfloat l1Diff[4] = { 0.46f, 0.46f,  0.48f, 1.0f};
    const GLfloat l1Spec[4] = { 0.22f, 0.23f,  0.25f, 1.0f};
    glLightfv(GL_LIGHT1, GL_POSITION, l1Pos);
    glLightfv(GL_LIGHT1, GL_AMBIENT,  l1Amb);
    glLightfv(GL_LIGHT1, GL_DIFFUSE,  l1Diff);
    glLightfv(GL_LIGHT1, GL_SPECULAR, l1Spec);

    // LIGHT2: Balanced upper-rear-right kicker / rear key (rim on front, clear modeling on rear)
    glEnable(GL_LIGHT2);
    const GLfloat l2Pos[4]  = { 5.5f,  8.5f, -11.5f, 0.0f};
    const GLfloat l2Amb[4]  = { 0.05f, 0.05f,  0.055f, 1.0f};
    const GLfloat l2Base    = (theme == THEME_STEALTH_DARK) ? 0.74f : 0.68f;
    const GLfloat l2DiffV[4]= { l2Base, l2Base * 0.99f, l2Base * 0.97f, 1.0f};
    const GLfloat l2Spec[4] = { 0.52f,  0.52f,  0.54f, 1.0f};
    glLightfv(GL_LIGHT2, GL_POSITION, l2Pos);
    glLightfv(GL_LIGHT2, GL_AMBIENT,  l2Amb);
    glLightfv(GL_LIGHT2, GL_DIFFUSE,  l2DiffV);
    glLightfv(GL_LIGHT2, GL_SPECULAR, l2Spec);
}

void setupClayLighting() {
    glEnable(GL_LIGHTING);
    glEnable(GL_NORMALIZE);
    glDisable(GL_COLOR_MATERIAL);
    glLightModeli(GL_LIGHT_MODEL_LOCAL_VIEWER, GL_FALSE);

    const GLfloat globalAmb[4] = {0.16f, 0.16f, 0.17f, 1.0f};
    glLightModelfv(GL_LIGHT_MODEL_AMBIENT, globalAmb);

    glEnable(GL_LIGHT0);
    const GLfloat l0Pos[4]  = {-0.45f, 0.60f, 0.85f, 0.0f};
    const GLfloat l0Amb[4]  = { 0.06f, 0.06f, 0.06f, 1.0f};
    const GLfloat l0Diff[4] = { 0.72f, 0.72f, 0.73f, 1.0f};
    const GLfloat l0Spec[4] = { 0.14f, 0.14f, 0.14f, 1.0f};
    glLightfv(GL_LIGHT0, GL_POSITION, l0Pos);
    glLightfv(GL_LIGHT0, GL_AMBIENT,  l0Amb);
    glLightfv(GL_LIGHT0, GL_DIFFUSE,  l0Diff);
    glLightfv(GL_LIGHT0, GL_SPECULAR, l0Spec);

    glEnable(GL_LIGHT1);
    const GLfloat l1Pos[4]  = { 0.65f, -0.35f, 0.55f, 0.0f};
    const GLfloat l1Amb[4]  = { 0.03f,  0.03f, 0.03f, 1.0f};
    const GLfloat l1Diff[4] = { 0.30f,  0.30f, 0.32f, 1.0f};
    const GLfloat l1Spec[4] = { 0.04f,  0.04f, 0.04f, 1.0f};
    glLightfv(GL_LIGHT1, GL_POSITION, l1Pos);
    glLightfv(GL_LIGHT1, GL_AMBIENT,  l1Amb);
    glLightfv(GL_LIGHT1, GL_DIFFUSE,  l1Diff);
    glLightfv(GL_LIGHT1, GL_SPECULAR, l1Spec);

    glEnable(GL_LIGHT2);
    const GLfloat l2Pos[4]  = {0.15f, 0.50f, -0.75f, 0.0f};
    const GLfloat l2Amb[4]  = {0.0f,  0.0f,   0.0f,  1.0f};
    const GLfloat l2Diff[4] = {0.14f, 0.14f,  0.16f, 1.0f};
    const GLfloat l2Spec[4] = {0.0f,  0.0f,   0.0f,  1.0f};
    glLightfv(GL_LIGHT2, GL_POSITION, l2Pos);
    glLightfv(GL_LIGHT2, GL_AMBIENT,  l2Amb);
    glLightfv(GL_LIGHT2, GL_DIFFUSE,  l2Diff);
    glLightfv(GL_LIGHT2, GL_SPECULAR, l2Spec);
}

static void setMat4(float rA, float gA, float bA,
                    float rD, float gD, float bD,
                    float rS, float gS, float bS, float shininess) {
    const float zeroE[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    if (gClayOverride) {
        const float clayA[4] = {0.22f, 0.22f, 0.23f, 1.0f};
        const float clayD[4] = {0.68f, 0.68f, 0.69f, 1.0f};
        const float clayS[4] = {0.10f, 0.10f, 0.10f, 1.0f};
        glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT,   clayA);
        glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE,   clayD);
        glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR,  clayS);
        glMaterialf (GL_FRONT_AND_BACK, GL_SHININESS, 14.0f);
        glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION,  zeroE);
        return;
    }
    const float amb[4]  = {rA, gA, bA, 1.0f};
    const float diff[4] = {rD, gD, bD, 1.0f};
    const float spec[4] = {rS, gS, bS, 1.0f};
    glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT,   amb);
    glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE,   diff);
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR,  spec);
    glMaterialf (GL_FRONT_AND_BACK, GL_SHININESS, shininess);
    glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION,  zeroE);
}

void applyCeramicMaterial(ThemeType theme) {
    if (theme == THEME_AERO_CERAMIC)
        setMat4(0.38f, 0.37f, 0.35f, 0.89f, 0.875f, 0.84f, 0.27f, 0.265f, 0.25f, 24.0f);
    else
        setMat4(0.14f, 0.145f, 0.16f, 0.28f, 0.29f, 0.32f, 0.36f, 0.37f, 0.40f, 40.0f);
}

void applyCeramicBevelMaterial(ThemeType theme) {
    if (theme == THEME_AERO_CERAMIC)
        setMat4(0.36f, 0.35f, 0.335f, 0.91f, 0.89f, 0.85f, 0.42f, 0.41f, 0.39f, 42.0f);
    else
        setMat4(0.16f, 0.165f, 0.18f, 0.34f, 0.35f, 0.38f, 0.46f, 0.47f, 0.50f, 52.0f);
}

void applyTitaniumMaterial(ThemeType theme) {
    // Neutral velvety matte graphite rear shell, shoulders & cradle
    if (theme == THEME_AERO_CERAMIC)
        setMat4(0.18f, 0.185f, 0.195f, 0.44f, 0.45f, 0.47f, 0.30f, 0.30f, 0.32f, 28.0f);
    else
        setMat4(0.12f, 0.125f, 0.14f, 0.28f, 0.29f, 0.31f, 0.38f, 0.38f, 0.40f, 38.0f);
}

void applyDarkSeamMaterial() {
    setMat4(0.09f, 0.092f, 0.098f, 0.19f, 0.195f, 0.205f, 0.14f, 0.14f, 0.15f, 18.0f);
}

void applySocketFloorMaterial() {
    setMat4(0.11f, 0.115f, 0.125f, 0.23f, 0.24f, 0.26f, 0.20f, 0.20f, 0.22f, 26.0f);
}

void applyRubberMaterial() {
    setMat4(0.10f, 0.10f, 0.105f, 0.23f, 0.235f, 0.245f, 0.16f, 0.16f, 0.17f, 18.0f);
}

void applyMetalAccentMaterial() {
    // Satin brushed silver-grey anodized paddles & stick trim ring
    setMat4(0.44f, 0.45f, 0.47f, 0.86f, 0.87f, 0.89f, 0.88f, 0.89f, 0.91f, 64.0f);
}

void applyGoldContactMaterial() {
    setMat4(0.30f, 0.22f, 0.07f, 0.84f, 0.64f, 0.22f, 0.92f, 0.80f, 0.46f, 88.0f);
}

void applyOrangeAccentMaterial() {
    setMat4(0.34f, 0.13f, 0.04f, 0.94f, 0.38f, 0.11f, 0.34f, 0.24f, 0.18f, 32.0f);
}

void applyButtonCapMaterial(bool lightFace) {
    if (lightFace)
        setMat4(0.26f, 0.26f, 0.25f, 0.72f, 0.71f, 0.69f, 0.35f, 0.35f, 0.35f, 40.0f);
    else
        setMat4(0.11f, 0.115f, 0.125f, 0.25f, 0.26f, 0.28f, 0.34f, 0.34f, 0.36f, 38.0f);
}

void beginTexturedSurface(GLuint texId, GLenum envMode) {
    if (gClayOverride) return;
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, texId);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, envMode);
}

void endTexturedSurface() {
    if (gClayOverride) return;
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glBindTexture(GL_TEXTURE_2D, 0);
    glDisable(GL_TEXTURE_2D);
}

void beginMetalReflection() {
    applyMetalAccentMaterial();
    if (gClayOverride) return;
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, gTex.sphereMetal);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glTexGeni(GL_S, GL_TEXTURE_GEN_MODE, GL_SPHERE_MAP);
    glTexGeni(GL_T, GL_TEXTURE_GEN_MODE, GL_SPHERE_MAP);
    glEnable(GL_TEXTURE_GEN_S);
    glEnable(GL_TEXTURE_GEN_T);
}

void endMetalReflection() {
    if (gClayOverride) return;
    glDisable(GL_TEXTURE_GEN_S);
    glDisable(GL_TEXTURE_GEN_T);
    glBindTexture(GL_TEXTURE_2D, 0);
    glDisable(GL_TEXTURE_2D);
}

void beginEmission(float r, float g, float b) {
    if (gClayOverride) return;
    const float em[4] = {r, g, b, 1.0f};
    glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, em);
}

void endEmission() {
    const float zero[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, zero);
}

void beginHUD(int winW, int winH) {
    glDisable(GL_LIGHTING);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_CULL_FACE);

    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    gluOrtho2D(0.0, (double)winW, 0.0, (double)winH);

    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();
}

void endHUD() {
    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();

    glMatrixMode(GL_PROJECTION);
    glPopMatrix();

    glMatrixMode(GL_MODELVIEW);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_LIGHTING);
}

} // namespace ModuPlay
