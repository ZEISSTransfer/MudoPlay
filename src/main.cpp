#ifdef _WIN32
#include <windows.h>
#endif
#include <GL/gl.h>
#include <GL/glu.h>
#include <GL/glut.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <iterator>
#include <algorithm>

#include "params.h"
#include "materials.h"
#include "geometry_hull.h"
#include "modules.h"

using namespace ModuPlay;

// ============================================================================
// Global App State
// ============================================================================
static Configuration     gCfg;
static SwapTransaction   gTx;
static PresentationState gPres;

static int   gWinW         = 1280;
static int   gWinH         = 720;
static int   gLastTimeMs   = 0;
static bool  gHasStencil   = false;
static constexpr float FOV_Y = 34.0f, TARGET_Y = -0.15f;
static constexpr float MODEL_LIFT = 0.28f, MODEL_TILT = -10.0f, SOFT_RADIUS = 0.26f;
static bool  gInputMode    = false; // false: arrows orbit camera; true: arrows drive stick/touchpad

static bool  gDragging     = false;
static int   gLastMouseX   = 0;
static int   gLastMouseY   = 0;

// Built-in verification screenshot capture mode (--capture / --capture-ortho / --capture-m1c / --capture-m1d-swap)
struct CaptureShot {
    const char* filename;
    float yaw, pitch, dist;
    bool  orthoSideProfile;
    bool  noTilt;
    bool  symExploded;
    bool  debugBezier;
    bool  orthoClay;
    float eyeX, eyeY, eyeZ;
    float upX,  upY,  upZ;
    float trigDeg;
    int   rearType;   // -1 = keep default (4-wing)
    float pullMm;     // -1 = default
    float slideMm;    // -99 = default
    float focusX, focusY, focusZ;
    bool  hasFocus;
    int   swapMid;    // 1 = freeze staggered TL/BL swap mid-transfer
    bool  wireMode;
    bool  noFrontMod  = false;
    bool  customCam   = false;
    float camHalfH_mm = 0.0f;
    float fovDeg      = 0.0f;
};

static const CaptureShot kCaptureShots[] = {
    {"01_hero_34.bmp",        -24.0f, 14.0f, 15.0f, false, false, false, false, false, 0,0,0, 0,1,0, 0, -1, -1, -99, 0,0,0, false, 0, false},
    {"02_front_flat.bmp",       0.0f,  0.0f, 14.2f, false, true,  false, false, false, 0,0,0, 0,1,0, 0, -1, -1, -99, 0,0,0, false, 0, false},
    {"03_rear_34.bmp",        150.0f, 15.0f, 14.8f, false, false, false, false, false, 0,0,0, 0,1,0, 0, -1, -1, -99, 0,0,0, false, 0, false},
    {"04_side_profile.bmp",    90.0f,  0.0f, 14.0f, true,  true,  false, false, false, 0,0,0, 0,1,0, 0, -1, -1, -99, 0,0,0, false, 0, false},
    {"05_exploded_sym.bmp",   -30.0f, 22.0f, 18.2f, false, false, true,  false, false, 0,0,0, 0,1,0, 0, -1, -1, -99, 0,0,0, false, 0, false},
    {"06_bezier_normals.bmp", 146.0f, 14.0f, 14.5f, false, false, false, true,  false, 0,0,0, 0,1,0, 0, -1, -1, -99, 0,0,0, false, 0, false}
};

static const CaptureShot kOrthoCaptureShots[] = {
    {"01_ortho_front.bmp", 0, 0, 0, false, true, false, false, true,  0.0f, 0.0f,  1.0f, 0.0f, 1.0f,  0.0f, 0, 2, 0.0f, 0.0f, 0,0,0, false, 0, false},
    {"02_ortho_rear.bmp",  0, 0, 0, false, true, false, false, true,  0.0f, 0.0f, -1.0f, 0.0f, 1.0f,  0.0f, 0, 2, 0.0f, 0.0f, 0,0,0, false, 0, false},
    {"03_ortho_right.bmp", 0, 0, 0, false, true, false, false, true,  1.0f, 0.0f,  0.0f, 0.0f, 1.0f,  0.0f, 0, 2, 0.0f, 0.0f, 0,0,0, false, 0, false},
    {"04_ortho_top.bmp",   0, 0, 0, false, true, false, false, true,  0.0f, 1.0f,  0.0f, 0.0f, 0.0f, -1.0f, 0, 2, 0.0f, 0.0f, 0,0,0, false, 0, false}
};

static const CaptureShot kM1CDebugShots[] = {
    {"01_trigger_0deg.bmp",       90.0f,  0.0f,  6.2f, false, true, false, false, true, 0,0,0, 0,1,0,  0.0f, 2,  0.0f, 0.0f, 45.0f, 32.0f, -22.0f, true, 0, false},
    {"02_trigger_8deg.bmp",       90.0f,  0.0f,  6.2f, false, true, false, false, true, 0,0,0, 0,1,0,  8.0f, 2,  0.0f, 0.0f, 45.0f, 32.0f, -22.0f, true, 0, false},
    {"03_trigger_16deg.bmp",      90.0f,  0.0f,  6.2f, false, true, false, false, true, 0,0,0, 0,1,0, 16.0f, 2,  0.0f, 0.0f, 45.0f, 32.0f, -22.0f, true, 0, false},
    {"04_rear_0wing.bmp",        150.0f, 18.0f, 13.6f, false, true, false, false, true, 0,0,0, 0,1,0,  0.0f, 0,  0.0f, 0.0f, 0,0,0, false, 0, false},
    {"05_rear_2wing.bmp",        150.0f, 18.0f, 13.6f, false, true, false, false, true, 0,0,0, 0,1,0,  0.0f, 1,  0.0f, 0.0f, 0,0,0, false, 0, false},
    {"06_rear_4wing_pull32.bmp", 142.0f, 38.0f, 14.5f, false, true, false, false, true, 0,0,0, 0,1,0,  0.0f, 2, 32.0f, 2.25f, 0.0f, 8.0f, -34.0f, true, 0, false}
};

static const CaptureShot kM1DSwapShots[] = {
    {"01_swap_xbox_rest.bmp",    -28.0f, 16.0f, 15.2f, false, false, false, false, false, 0,0,0, 0,1,0, 0, 2, 0.0f, 0.0f, 0,0,0, false, 0, false},
    {"02_swap_staggered_mid.bmp",-32.0f, 18.0f, 16.2f, false, false, false, false, false, 0,0,0, 0,1,0, 0, 2, 0.0f, -99.0f, 0,0,0, false, 1, false},
    {"03_swap_ps5_rest.bmp",     -28.0f, 16.0f, 15.2f, false, false, false, false, false, 0,0,0, 0,1,0, 0, 2, 0.0f, 0.0f, 0,0,0, false, 2, false},
    {"04_wireframe_rear.bmp",    148.0f, 16.0f, 14.8f, false, false, false, true,  false, 0,0,0, 0,1,0, 0, 2, 0.0f, 0.0f, 0,0,0, false, 0, true}
};

static const CaptureShot kM1EShots[] = {
    {"01_front_full.bmp",          0,0,0, false, true, false, false, true,    0.0f,    0.0f,    1.0f,  0.0f,  1.0f,   0.0f, 0, 2, 0,0,   0.0f,   0.0f,   0.0f, false, 0, false, false, false,  0.0f,   0.0f},
    {"02_front_bare_panel.bmp",    0,0,0, true,  true, false, false, true,   24.0f,    6.0f,  300.0f,  0.0f,  1.0f,   0.0f, 0, 2, 0,0,  24.0f,   6.0f, -14.2f, true,  0, false, true,  true,  34.0f,   0.0f},
    {"03_front_oblique_panel.bmp", 0,0,0, false, true, false, false, true,   62.0f,  -26.0f,  130.0f,  0.0f,  1.0f,   0.0f, 0, 2, 0,0,  22.0f,   6.0f,  -4.0f, true,  0, false, true,  true,   0.0f,  28.0f},
    {"04_rear_low.bmp",            0,0,0, false, true, false, false, true, -153.277f,-177.920f,-308.964f, -0.2140f, 0.8860f, -0.4115f, 0, 2, 0,0, 0.0f, -4.009f, -14.2f, true, 0, false, false, true, 0.0f, 21.083f},
    {"05_rear_low_rib.bmp",        0,0,0, false, true, false, false, true,  -60.0f, -105.0f, -145.0f,  0.0f,  1.0f,   0.0f, 0, 2, 0,0,   0.0f, -16.0f, -20.0f, true,  0, false, false, true,   0.0f,  24.0f},
    {"06_shoulder_cup.bmp",        0,0,0, true,  true, false, false, true,   43.0f,   30.0f, -435.0f,  0.0f,  1.0f,   0.0f, 0, 2, 0,0,  43.0f,  30.0f, -25.0f, true,  0, false, false, true,  20.076f, 0.0f},
    {"07_shoulder_angle.bmp",      0,0,0, true,  true, false, false, true,  455.0f,   29.0f,  -15.0f,  0.0f,  1.0f,   0.0f, 0, 2, 0,0,  45.0f,  29.0f, -15.0f, true,  0, false, false, true,  19.048f, 0.0f},
    {"08_shoulder_waist.bmp",      0,0,0, false, true, false, false, true,  325.799f,  22.543f,-187.154f, -0.0710f, 0.9966f,  0.0430f, 0, 2, 0,0, 53.0f, -4.0f, -22.0f, true, 0, false, false, true, 0.0f, 18.260f}
};

static const CaptureShot* gCaptureShots  = nullptr;
static int                gCaptureCount  = 0;
static bool               gCaptureMode   = false;
static std::string        gCaptureDir;
static int                gCaptureStep   = 0;
static int                gCaptureWarmup = 0;
static CaptureShot        gShot{};
static bool               gHullOnly      = false;
static bool               gNoFrontModules= false;
static bool               gDumpTrisMode  = false;
static std::string        gDumpTrisDir;

static void applyCaptureShot(const CaptureShot& s) {
    gPres.camYaw         = s.yaw;
    gPres.camPitch       = s.pitch;
    gPres.camDist        = s.dist;
    gShot = s;
    gPres.showHUD = false;
    gPres.triggerDeg[0]  = s.trigDeg;
    gPres.triggerDeg[1]  = s.trigDeg;
    gPres.rearPullOverrideMm  = s.pullMm;
    gPres.rearSlideOverrideMm = s.slideMm;
    if (s.rearType >= 0) gCfg.rear = (RearType)s.rearType;
    gPres.explodeAmount  = s.symExploded ? 1.0f : 0.0f;
    gPres.explodeTarget  = s.symExploded ? 1.0f : 0.0f;
    gTx = SwapTransaction{};
    if (s.swapMid == 1) {
        gCfg.slots[0] = MOD_LSTICK; gCfg.slots[1] = MOD_DPAD;
        gTx.kind = TX_FRONT_PAIR; gTx.phase = SWAP_TRANSFER;
        gTx.slotA = 0; gTx.slotB = 1; gTx.phaseTime = 0.5f;
        gTx.lockSlide = 1.0f;
    } else if (s.swapMid == 2 || s.symExploded) {
        gCfg.slots[0] = MOD_DPAD; gCfg.slots[1] = MOD_LSTICK;
        gCfg.center   = s.symExploded ? CENTER_TOUCHPAD : CENTER_OLED;
    } else {
        gCfg.slots[0] = MOD_LSTICK; gCfg.slots[1] = MOD_DPAD;
        gCfg.center   = CENTER_OLED;
    }
    gPres.showControlNet = s.debugBezier;
    gPres.showNormals    = s.debugBezier;
    gPres.wireframe      = s.wireMode;
}

static inline float smoothstep(float t) {
    t = std::max(0.0f, std::min(1.0f, t));
    return t * t * (3.0f - 2.0f * t);
}

static void saveFramebufferBMP(const std::string& path, int w, int h) {
    glFinish();
    glReadBuffer(GL_BACK);
    std::vector<unsigned char> rgb(w * h * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, rgb.data());

    int rowStride = (w * 3 + 3) & ~3;
    int imgSize   = rowStride * h;
    unsigned char hdr[54] = {'B', 'M'};
    auto put32 = [&](int offset, unsigned value) {
        for (int i = 0; i < 4; ++i) hdr[offset + i] = (unsigned char)(value >> (8 * i));
    };
    put32(2, 54 + imgSize);
    hdr[10] = 54;
    hdr[14] = 40;
    put32(18, w);
    put32(22, h);
    hdr[26] = 1;
    hdr[28] = 24;
    put32(34, imgSize);

    std::FILE* fp = std::fopen(path.c_str(), "wb");
    if (!fp) {
        std::fprintf(stderr, "[Capture] Failed to open %s\n", path.c_str());
        return;
    }
    std::fwrite(hdr, 1, 54, fp);
    std::vector<unsigned char> row(rowStride, 0);
    for (int y = 0; y < h; ++y) {
        const unsigned char* src = &rgb[y * w * 3];
        for (int x = 0; x < w; ++x) {
            row[x * 3 + 0] = src[x * 3 + 2]; // B
            row[x * 3 + 1] = src[x * 3 + 1]; // G
            row[x * 3 + 2] = src[x * 3 + 0]; // R
        }
        std::fwrite(row.data(), 1, rowStride, fp);
    }
    std::fclose(fp);
    std::printf("[Capture] Saved %s (%dx%d)\n", path.c_str(), w, h);
    std::fflush(stdout);
}

// ============================================================================
// Camera Presets & Transaction Triggers (Guardrailed State Machine)
// ============================================================================
static void setCameraPreset(float yaw, float pitch, float dist) {
    gPres.targetYaw     = yaw;
    gPres.targetPitch   = pitch;
    gPres.targetDist    = dist;
    gPres.camLerpActive = true;
    gPres.autoRotate    = false;
}

static float swapPhaseDuration(TxKind kind, SwapPhase phase) {
    if (phase == SWAP_UNLOCK || phase == SWAP_LOCK) return 0.28f;
    if (phase == SWAP_TRANSFER) return (kind == TX_FRONT_PAIR) ? 0.55f : 0.72f;
    return 0.38f;
}

static float explodeLockFraction() {
    return smoothstep(std::min(1.0f, gPres.explodeAmount / 0.25f));
}

static float explodeSeparation() {
    return smoothstep(std::max(0.0f, (gPres.explodeAmount - 0.25f) / 0.75f));
}

static void setBusyNotice(BusyReason r) {
    gPres.busyReason      = r;
    gPres.busyNoticeTimer = (r == BUSY_NONE) ? 0.0f : 1.35f;
}

static bool rejectIfBusy() {
    if (gTx.phase != SWAP_IDLE) {
        setBusyNotice(BUSY_SWAP);
        return true;
    }
    if (gPres.explodeAmount > 0.0f || gPres.explodeTarget > 0.0f) {
        setBusyNotice(BUSY_EXPLODED);
        return true;
    }
    return false;
}

static void clearTransientInputs() {
    gPres.stickX[0] = gPres.stickY[0] = gPres.stickX[1] = gPres.stickY[1] = 0.0f;
    gPres.faceBtnPress = 0.0f;
    gPres.touchU = gPres.touchV = gPres.touchPress = gPres.touchRipple = 0.0f;
    for (int i = 0; i < 4; ++i) gPres.paddlePress[i] = 0.0f;
    for (int i = 0; i < 3; ++i) gPres.funcPress[i]   = 0.0f;
    gPres.selectedSlot = -1;
}

static bool beginSwap(TxKind kind) {
    if (rejectIfBusy()) return false;
    clearTransientInputs();
    gTx = SwapTransaction{};
    gTx.kind = kind;
    gTx.phase = SWAP_UNLOCK;
    return true;
}

static void startFrontSwap(int a, int b) {
    if (a == b || a < 0 || a > 3 || b < 0 || b > 3 || !beginSwap(TX_FRONT_PAIR)) return;
    gTx.slotA = a;
    gTx.slotB = b;
}

static void toggleCenterModule() {
    if (beginSwap(TX_CENTER_SWAP))
        gTx.nextCenter = (gCfg.center == CENTER_OLED) ? CENTER_TOUCHPAD : CENTER_OLED;
}

static void cycleRearModule() {
    if (!beginSwap(TX_REAR_SWAP)) return;
    gTx.nextRear = (RearType)(((int)gCfg.rear + 1) % 3);
    // Gently swing camera to rear if looking from front so user sees the rear bay swap
    if (std::fabs(gPres.camYaw) < 90.0f) {
        setCameraPreset(152.0f, 16.0f, 15.8f);
    }
}

static void toggleExplodedView() {
    if (gTx.phase != SWAP_IDLE) {
        setBusyNotice(BUSY_SWAP);
        return;
    }
    clearTransientInputs();
    setBusyNotice(BUSY_NONE);
    gPres.explodeTarget = (gPres.explodeTarget > 0.5f) ? 0.0f : 1.0f;
}

static void resetAll() {
    gCfg  = Configuration();
    gTx   = SwapTransaction();
    gPres = PresentationState();
    gInputMode = false;
}

// ============================================================================
// Scene Drawing Helpers: Backdrop, Stage, Shadow Matrix, Controller Assembly
// ============================================================================
static void drawStudioBackdrop() {
    beginHUD(gWinW, gWinH);
    glBegin(GL_QUADS);
    if (gCfg.theme == THEME_AERO_CERAMIC) {
        // Airy v06 warm off-white cyclorama gradient
        glColor3f(0.895f, 0.890f, 0.875f); glVertex2f(0.0f, 0.0f);
        glColor3f(0.895f, 0.890f, 0.875f); glVertex2f((float)gWinW, 0.0f);
        glColor3f(0.955f, 0.952f, 0.942f); glVertex2f((float)gWinW, (float)gWinH);
        glColor3f(0.955f, 0.952f, 0.942f); glVertex2f(0.0f, (float)gWinH);
    } else {
        glColor3f(0.10f, 0.11f, 0.13f); glVertex2f(0.0f, 0.0f);
        glColor3f(0.10f, 0.11f, 0.13f); glVertex2f((float)gWinW, 0.0f);
        glColor3f(0.17f, 0.185f, 0.215f); glVertex2f((float)gWinW, (float)gWinH);
        glColor3f(0.17f, 0.185f, 0.215f); glVertex2f(0.0f, (float)gWinH);
    }
    glEnd();
    endHUD();
}

static void drawGroundStagePlane(bool stencilOnly = false) {
    float gy = GROUND_Y * WORLD_SCALE;
    const float rIn = 6.5f, rOut = 18.0f;
    const int kSeg = 48;
    if (stencilOnly) {
        glBegin(GL_TRIANGLE_FAN);
        glNormal3f(0.0f, 1.0f, 0.0f);
        glVertex3f(0.0f, gy, 0.0f);
        for (int i = kSeg; i >= 0; --i) {
            float ang = i * 2.0f * (float)M_PI / kSeg;
            glVertex3f(std::cos(ang) * rOut, gy, std::sin(ang) * rOut);
        }
        glEnd();
        return;
    }
    bool darkBg = (gCfg.theme == THEME_STEALTH_DARK);
    const float cIn[4]  = {darkBg ? 0.145f : 0.905f, darkBg ? 0.155f : 0.900f, darkBg ? 0.178f : 0.886f, darkBg ? 0.92f : 0.94f};
    const float cMid[4] = {darkBg ? 0.115f : 0.898f, darkBg ? 0.125f : 0.893f, darkBg ? 0.145f : 0.878f, darkBg ? 0.55f : 0.68f};
    const float cOut[4] = {darkBg ? 0.100f : 0.895f, darkBg ? 0.110f : 0.890f, darkBg ? 0.130f : 0.875f, 0.0f};
    glDisable(GL_LIGHTING);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glNormal3f(0.0f, 1.0f, 0.0f);
    // Inner seamless tabletop sweep + outer feather to zero alpha (CCW from +Y)
    glBegin(GL_TRIANGLE_FAN);
    glColor4fv(cIn);  glVertex3f(0.0f, gy, 0.0f);
    glColor4fv(cMid);
    for (int i = kSeg; i >= 0; --i) {
        float ang = i * 2.0f * (float)M_PI / kSeg;
        glVertex3f(std::cos(ang) * rIn, gy, std::sin(ang) * rIn);
    }
    glEnd();
    glBegin(GL_QUAD_STRIP);
    for (int i = kSeg; i >= 0; --i) {
        float ang = i * 2.0f * (float)M_PI / kSeg;
        float c = std::cos(ang), s = std::sin(ang);
        glColor4fv(cMid); glVertex3f(c * rIn,  gy, s * rIn);
        glColor4fv(cOut); glVertex3f(c * rOut, gy, s * rOut);
    }
    glEnd();
    glDisable(GL_BLEND);
    glEnable(GL_LIGHTING);
}

static void buildPlanarShadowMatrix(GLfloat out[16], const GLfloat plane[4], const GLfloat light[4]) {
    GLfloat dot = plane[0]*light[0] + plane[1]*light[1] + plane[2]*light[2] + plane[3]*light[3];
    // OpenGL column-major projection: (plane . light) I - light * plane^T
    for (int col = 0; col < 4; ++col)
        for (int row = 0; row < 4; ++row)
            out[4 * col + row] = (row == col ? dot : 0.0f) - light[row] * plane[col];
}

struct DualHandoffPose {
    bool  oldVis = false, newVis = false;
    float oldX = 0.0f, oldY = 0.0f, oldZ = 0.0f;
    float newX = 0.0f, newY = 0.0f, newZ = 0.0f;
};

static DualHandoffPose computeDualHandoff(SwapPhase phase, float phaseTime,
                                          float zSign, float dirX,
                                          float liftOldZ, float liftNewZ,
                                          float stageX, float stageY) {
    DualHandoffPose p;
    float s = smoothstep(phaseTime);
    if (phase == SWAP_UNLOCK) {
        p.oldVis = true;
    } else if (phase == SWAP_LIFT) {
        p.oldVis = true;
        p.oldZ = zSign * liftOldZ * s;
    } else if (phase == SWAP_TRANSFER) {
        // Aim each outer leg at its viewport edge. In camera space a point
        // clears that edge when edge * right >= depth * tan(horizontal FOV/2).
        float yaw = gPres.camYaw * (float)M_PI / 180.0f;
        float pitch = gPres.camPitch * (float)M_PI / 180.0f;
        float tilt = (gShot.noTilt || gShot.orthoClay) ? 0.0f : MODEL_TILT * (float)M_PI / 180.0f;
        float c = std::cos(yaw), sn = std::sin(yaw), ct = std::cos(tilt), st = std::sin(tilt);
        float slope = std::tan(FOV_Y * (float)M_PI / 360.0f) * gWinW / gWinH;
        float cp = std::cos(pitch), sp = std::sin(pitch);
        // In profile, turn earlier so the nearer lane does not fly at the lens.
        stageX = 175.0f + (stageX-175.0f)*std::fabs(c);
        auto leg = [&](float time, float side, float lift, float& x, float& y, float& z) {
            float edge = side * gTx.exitSign;
            auto gap = [&](float X, float Y, float Z) {
                float depth = gPres.camDist - cp*(sn*X + c*Z) - sp*(Y - TARGET_Y);
                return slope * depth - edge * (c*X - sn*Z);
            };
            // Perspective shadow expands from the key light. Include its outer soft sample.
            const float* L = KEY_LIGHT_POS;
            float lightGap = std::min(0.0f, gap(L[0], L[1], L[2]) - SOFT_RADIUS * std::hypot(1.0f, slope));
            float extra = 0.0f;
            bool rear = zSign < 0;
            for (float dx : {-1.f, 1.f}) for (float dy : {-1.f, 1.f}) for (float dz : {-1.f, 1.f}) {
                // Conservative local bounds including the OLED overlay or all four wings.
                float X = (side*stageX + dx*(rear ? 44.f : 24.f)) * WORLD_SCALE;
                float Y = stageY + (rear ? 11.f + 32.f*dy : 23.f + 14.f*dy);
                float Z = zSign*lift + (rear ? -27.f + 14.f*dz : -2.f + 3.f*dz);
                float wy = MODEL_LIFT + (ct*Y - st*Z)*WORLD_SCALE;
                float wz = (st*Y + ct*Z)*WORLD_SCALE;
                float h = (wy - GROUND_Y*WORLD_SCALE) / (L[1] - GROUND_Y*WORLD_SCALE);
                extra = std::max(extra, (gap(X,wy,wz) - h*lightGap)/WORLD_SCALE + 5.f);
            }
            // Ease the first/last 18%, with constant travel speed in between.
            constexpr float a = 0.18f;
            float ramp = std::min(time, 1.0f-time);
            float u = (ramp < a ? ramp*ramp/(2*a) : ramp-a/2) / (1-a);
            if (time > 0.5f) u = 1.0f-u;
            // Round the turn only beyond the grips. Undo model tilt to stay level.
            float travel = (stageX + extra) * u;
            float bend = travel - 150.0f;
            float lead = std::max(0.f, bend + 20.f);
            float tail = bend > 20.f ? bend : lead*lead / 80.f;
            float shift = edge * tail * extra / (stageX + extra - 150.0f);
            x = side*(travel - edge*shift) + shift*c;
            y = stageY*u*u - shift*sn*st;
            z = zSign*lift - shift*sn*ct;
        };
        p.oldVis = p.newVis = true;
        leg(phaseTime, -dirX, liftOldZ, p.oldX, p.oldY, p.oldZ);
        leg(1.0f-phaseTime, dirX, liftNewZ, p.newX, p.newY, p.newZ);
    } else if (phase == SWAP_LOWER) {
        p.newVis = true;
        p.newZ = zSign * liftNewZ * (1.0f - s);
    } else if (phase == SWAP_LOCK) {
        p.newVis = true;
    }
    return p;
}

// Compute live world-local pose of each front module (handles Exploded View + Staggered-Height Swap!)
static void getFrontSlotPose(int slotIdx, float& outX, float& outY, float& outZ) {
    outX = BAY_CENTERS[slotIdx].x;
    outY = BAY_CENTERS[slotIdx].y;
    outZ = explodeSeparation() * 42.0f;

    if (gTx.kind != TX_FRONT_PAIR || gTx.phase == SWAP_IDLE) return;
    if (slotIdx != gTx.slotA && slotIdx != gTx.slotB) return;

    bool isA   = (slotIdx == gTx.slotA);
    int  other = isA ? gTx.slotB : gTx.slotA;
    float liftH = isA ? SWAP_DZ_LOW : SWAP_DZ_HIGH; // Guaranteed collision-free staggered planes!
    float s = smoothstep(gTx.phaseTime);

    switch (gTx.phase) {
        case SWAP_UNLOCK:
            outZ = 0.0f;
            break;
        case SWAP_LIFT:
            outZ = liftH * s;
            break;
        case SWAP_TRANSFER:
            outX = BAY_CENTERS[slotIdx].x + (BAY_CENTERS[other].x - BAY_CENTERS[slotIdx].x) * s;
            outY = BAY_CENTERS[slotIdx].y + (BAY_CENTERS[other].y - BAY_CENTERS[slotIdx].y) * s;
            outZ = liftH;
            break;
        case SWAP_LOWER:
            outX = BAY_CENTERS[other].x;
            outY = BAY_CENTERS[other].y;
            outZ = liftH * (1.0f - s);
            break;
        case SWAP_LOCK:
            outX = BAY_CENTERS[other].x;
            outY = BAY_CENTERS[other].y;
            outZ = 0.0f;
            break;
        default: break;
    }
}

static void drawControllerAssembly(bool shadowPass) {
    glPushMatrix();
    float expSep = explodeSeparation();
    // Gently elevate controller slightly in studio frame + extra lift when exploded
    float liftY = gShot.orthoClay ? 0.0f : (MODEL_LIFT + expSep * 1.05f);
    glTranslatef(0.0f, liftY, 0.0f);
    // Slight heroic presentation tilt (removed during true orthographic side profile & flat front checks!)
    if (!gShot.noTilt && !gShot.orthoClay) {
        glRotatef(MODEL_TILT, 1.0f, 0.0f, 0.0f);
    }
    glScalef(WORLD_SCALE, WORLD_SCALE, WORLD_SCALE);

    // 1. Fixed Architectural Hull + 4 True Sockets + True Tunnel + Bezier Grips + Flanking Keys + Lock
    drawControllerHull(gCfg, gTx, gPres, shadowPass);

    if (gHullOnly) {
        glPopMatrix();
        return;
    }

    // 2. Four Front Modular Cartridges (skipped when --no-front-modules or shot noFrontMod)
    bool skipFrontMods = (gNoFrontModules || gShot.noFrontMod);
    if (!skipFrontMods) {
        for (int i = 0; i < 4; ++i) {
            float mx, my, mz;
            getFrontSlotPose(i, mx, my, mz);
            glPushMatrix();
            glTranslatef(mx, my, mz);
            drawFrontModule(gCfg.slots[i], gCfg.theme, gPres, (gPres.selectedSlot == i), shadowPass);
            glPopMatrix();
        }
    }

    // 3. Center Swappable Module (OLED <-> Touchpad, dual-piece continuous handoff)
    if (!skipFrontMods) {
        if (gTx.kind == TX_CENTER_SWAP && gTx.phase != SWAP_IDLE) {
            float dirX = (gTx.nextCenter == CENTER_TOUCHPAD) ? 1.0f : -1.0f;
            DualHandoffPose hp = computeDualHandoff(gTx.phase, gTx.phaseTime, 1.0f, dirX,
                                                    CTR_LIFT_OLD_Z, CTR_LIFT_NEW_Z,
                                                    CTR_STAGE_X, CTR_STAGE_Y);
            if (hp.oldVis) {
                glPushMatrix();
                glTranslatef(hp.oldX, hp.oldY, hp.oldZ);
                drawCenterModule(gCfg.center, gCfg, gPres, shadowPass);
                glPopMatrix();
            }
            if (hp.newVis) {
                glPushMatrix();
                glTranslatef(hp.newX, hp.newY, hp.newZ);
                drawCenterModule(gTx.nextCenter, gCfg, gPres, shadowPass);
                glPopMatrix();
            }
        } else {
            glPushMatrix();
            glTranslatef(0.0f, 0.0f, expSep * 50.0f);
            drawCenterModule(gCfg.center, gCfg, gPres, shadowPass);
            glPopMatrix();
        }
    }

    // 4. Whole Removable R20 L-Shaped Rear Plate (master lock linked to ALL swap types!)
    {
        float slideMm = 0.0f;
        if (gPres.rearSlideOverrideMm > -50.0f) {
            slideMm = gPres.rearSlideOverrideMm;
        } else if (gTx.phase != SWAP_IDLE) {
            slideMm = gTx.lockSlide * REAR_SLIDE_MAX_MM;
        } else if (gPres.explodeAmount > 0.0f) {
            slideMm = explodeLockFraction() * REAR_SLIDE_MAX_MM;
        }

        if (gPres.rearPullOverrideMm >= 0.0f) {
            glPushMatrix();
            glTranslatef(0.0f, 0.0f, -gPres.rearPullOverrideMm);
            drawRearModule(gCfg.rear, gCfg.theme, gPres, slideMm, shadowPass);
            glPopMatrix();
        } else if (gTx.kind == TX_REAR_SWAP && gTx.phase != SWAP_IDLE) {
            DualHandoffPose hp = computeDualHandoff(gTx.phase, gTx.phaseTime, -1.0f, 1.0f,
                                                    REAR_LIFT_OLD_Z, REAR_LIFT_NEW_Z,
                                                    REAR_STAGE_X, REAR_STAGE_Y);
            if (hp.oldVis) {
                glPushMatrix();
                glTranslatef(hp.oldX, hp.oldY, hp.oldZ);
                drawRearModule(gCfg.rear, gCfg.theme, gPres, slideMm, shadowPass);
                glPopMatrix();
            }
            if (hp.newVis) {
                glPushMatrix();
                glTranslatef(hp.newX, hp.newY, hp.newZ);
                drawRearModule(gTx.nextRear, gCfg.theme, gPres, slideMm, shadowPass);
                glPopMatrix();
            }
        } else {
            glPushMatrix();
            glTranslatef(0.0f, 0.0f, -expSep * REAR_PULL_MAX_MM);
            drawRearModule(gCfg.rear, gCfg.theme, gPres, slideMm, shadowPass);
            glPopMatrix();
        }
    }

    // 5. Dashed glLineStipple assembly guides during Exploded View
    if (!shadowPass && !gShot.orthoClay) {
        drawExplodeGuides(expSep);
    }

    glPopMatrix();
}

static void renderPlanarShadows(bool camAboveGround) {
    if (!camAboveGround) return;
    float gy = GROUND_Y * WORLD_SCALE;
    const GLfloat groundPlane[4] = {0.0f, 1.0f, 0.0f, -gy};
    bool darkBg = (gCfg.theme == THEME_STEALTH_DARK);
    bool useSoft = (gPres.softShadow && gHasStencil);

    // Single canonical shadow (default) or coherent tight 7-sample hex ring penumbra [S]
    const int numSamples = useSoft ? 7 : 1;
    const float alpha = useSoft ? (darkBg ? 0.056f : 0.026f)
                                : (darkBg ? 0.34f  : (gHasStencil ? 0.16f : 0.13f));
    const float sCol[3] = {darkBg ? 0.02f : 0.16f, darkBg ? 0.02f : 0.16f, darkBg ? 0.03f : 0.18f};

    glDisable(GL_TEXTURE_2D);
    glDepthMask(GL_FALSE);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(-2.5f, -2.5f);

    for (int s = 0; s < numSamples; ++s) {
        if (gHasStencil) {
            glClear(GL_STENCIL_BUFFER_BIT);
            glEnable(GL_STENCIL_TEST);
            glEnable(GL_CULL_FACE);
            glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
            glStencilFunc(GL_ALWAYS, 1, 0xFF);
            glStencilOp(GL_REPLACE, GL_REPLACE, GL_REPLACE);
            drawGroundStagePlane(true);

            glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
            glStencilFunc(GL_EQUAL, 1, 0xFF);
            glStencilOp(GL_KEEP, GL_KEEP, GL_INCR);
        }

        glDisable(GL_CULL_FACE);
        glDisable(GL_LIGHTING);
        glDisable(GL_TEXTURE_2D);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        float ox = 0.0f, oz = 0.0f;
        if (s > 0) {
            float a = (s - 1) * (float)M_PI / 3.0f;
            ox = std::cos(a) * SOFT_RADIUS;
            oz = std::sin(a) * SOFT_RADIUS;
        }
        GLfloat lPos[4] = {KEY_LIGHT_POS[0] + ox, KEY_LIGHT_POS[1], KEY_LIGHT_POS[2] + oz, 1.0f};
        GLfloat shadowMat[16];
        buildPlanarShadowMatrix(shadowMat, groundPlane, lPos);

        glColor4f(sCol[0], sCol[1], sCol[2], alpha);
        glPushMatrix();
        glMultMatrixf(shadowMat);
        drawControllerAssembly(true);
        glPopMatrix();

        if (gHasStencil) glDisable(GL_STENCIL_TEST);
    }

    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glEnable(GL_CULL_FACE);
    glEnable(GL_LIGHTING);
}

// ============================================================================
// Product Poster Main Title (GLUT_STROKE_ROMAN) & Clean Collapsible HUD
// ============================================================================
static void drawBitmapText(float x, float y, void* font, const char* text) {
    glRasterPos2f(x, y);
    for (const char* p = text; *p; ++p) glutBitmapCharacter(font, *p);
}

static void drawBitmapRight(float rightX, float y, void* font, const char* text) {
    drawBitmapText(rightX - glutBitmapLength(font, (const unsigned char*)text), y, font, text);
}

static const char* slotShortTag(ModuleType m) {
    switch (m) {
        case MOD_LSTICK: return "LS";
        case MOD_DPAD:   return "DP";
        case MOD_ABXY:   return "AB";
        default:         return "RS";
    }
}

static float drawStrokeTextBold(float x, float y, float scale, const char* text) {
    const float off[3][2] = {{0.0f, 0.0f}, {0.9f, 0.0f}, {0.0f, 0.8f}};
    glLineWidth(2.4f);
    float w = 0.0f;
    for (const char* p = text; *p; ++p) w += (float)glutStrokeWidth(GLUT_STROKE_ROMAN, *p);
    for (int k = 0; k < 3; ++k) {
        glPushMatrix();
        glTranslatef(x + off[k][0], y + off[k][1], 0.0f);
        glScalef(scale, scale, 1.0f);
        for (const char* p = text; *p; ++p) glutStrokeCharacter(GLUT_STROKE_ROMAN, *p);
        glPopMatrix();
    }
    glLineWidth(1.0f);
    return w * scale;
}

static void drawPosterHUD() {
    beginHUD(gWinW, gWinH);
    bool darkBg = (gCfg.theme == THEME_STEALTH_DARK);
    const float ink[3] = {darkBg ? 0.92f : 0.14f, darkBg ? 0.91f : 0.14f, darkBg ? 0.89f : 0.15f};
    const float sub[3] = {darkBg ? 0.65f : 0.40f, darkBg ? 0.65f : 0.40f, darkBg ? 0.68f : 0.42f};
    float pad = std::max(20.0f, std::min(36.0f, (float)gWinW * 0.026f));
    bool narrow = (gWinW < 1000);
    float titleScale = narrow ? 0.25f : 0.30f;
    void* fontMain  = narrow ? GLUT_BITMAP_HELVETICA_12 : GLUT_BITMAP_HELVETICA_18;
    void* fontSmall = GLUT_BITMAP_HELVETICA_12;
    float topY = (float)gWinH - pad;

    // 1. Always-on Product Poster Title (Top-Left, no internal version strings)
    glColor3fv(ink);
    float titleW = drawStrokeTextBold(pad, topY - (narrow ? 28.0f : 32.0f), titleScale, "MODUPLAY");
    glColor3f(0.94f, 0.40f, 0.12f);
    glLineWidth(2.2f);
    glBegin(GL_LINES);
    glVertex2f(pad, topY - (narrow ? 37.0f : 42.0f));
    glVertex2f(pad + std::min(titleW, 240.0f), topY - (narrow ? 37.0f : 42.0f));
    glEnd();
    glLineWidth(1.0f);
    glColor3fv(sub);
    drawBitmapText(pad, topY - (narrow ? 54.0f : 63.0f), fontMain, "Modular Game Controller");

    // 2. Top-Right Right-Aligned Accurate 4-Slot Spec & Live State
    LayoutPreset lp = classifyFrontLayout(gCfg);
    char layoutBuf[48], specBuf[48];
    if (lp == LAYOUT_XBOX_ASYM)    std::snprintf(layoutBuf, sizeof(layoutBuf), "XBOX ASYMMETRIC");
    else if (lp == LAYOUT_PS5_SYM) std::snprintf(layoutBuf, sizeof(layoutBuf), "PS5 SYMMETRIC");
    else std::snprintf(layoutBuf, sizeof(layoutBuf), "CUSTOM  %s-%s / %s-%s",
                       slotShortTag(gCfg.slots[0]), slotShortTag(gCfg.slots[1]),
                       slotShortTag(gCfg.slots[2]), slotShortTag(gCfg.slots[3]));
    std::snprintf(specBuf, sizeof(specBuf), "%s  |  %s",
                  (gCfg.center == CENTER_OLED) ? "OLED" : "TOUCHPAD",
                  (gCfg.rear == REAR_FLUSH) ? "FLUSH COVER" : ((gCfg.rear == REAR_PADDLE_2) ? "2-PADDLE" : "4-PADDLE"));

    float rx = (float)gWinW - pad;
    glColor3fv(ink); drawBitmapRight(rx, topY - 14.0f, fontMain, layoutBuf);
    glColor3fv(sub); drawBitmapRight(rx, topY - (narrow ? 32.0f : 38.0f), fontMain, specBuf);

    if (gTx.phase != SWAP_IDLE) {
        static const char* kPhaseNames[] = {"IDLE", "UNLOCKING", "LIFTING", "TRANSFERRING", "SEATING", "LOCKING"};
        char txMsg[48];
        if (gPres.busyNoticeTimer > 0.0f) {
            std::snprintf(txMsg, sizeof(txMsg), "BUSY: %s (WAIT)", kPhaseNames[(int)gTx.phase]);
        } else {
            std::snprintf(txMsg, sizeof(txMsg), "SWAP: %s", kPhaseNames[(int)gTx.phase]);
        }
        glColor3f(0.94f, 0.40f, 0.12f);
        drawBitmapRight(rx, topY - (narrow ? 50.0f : 61.0f), fontSmall, txMsg);
    } else if (gPres.busyNoticeTimer > 0.0f) {
        glColor3f(0.94f, 0.40f, 0.12f);
        drawBitmapRight(rx, topY - (narrow ? 50.0f : 61.0f), fontSmall,
                        gPres.explodeTarget > 0.0f ? "BUSY: EXIT EXPLODED [E]" : "BUSY: REASSEMBLING");
    } else if (gPres.selectedSlot >= 0) {
        char selMsg[48];
        std::snprintf(selMsg, sizeof(selMsg), "KEY %d SELECTED   /   PICK ANOTHER [5-8]", gPres.selectedSlot + 5);
        glColor3f(0.94f, 0.40f, 0.12f);
        drawBitmapRight(rx, topY - (narrow ? 50.0f : 61.0f), fontSmall, selMsg);
    } else {
        std::string tags;
        auto addTag = [&](bool on, const char* t) { if (on) { if (!tags.empty()) tags += "  |  "; tags += t; } };
        addTag(gPres.explodeAmount > 0.05f, "EXPLODED");
        addTag(gInputMode, "INPUT [I]");
        addTag(gPres.autoRotate, "TURNTABLE");
        addTag(gPres.triggerDeg[0] > 0.5f, "TRIG");
        addTag(gPres.wireframe, "WIRE");
        addTag(gPres.showControlNet, "NET");
        addTag(gPres.showNormals, "NORM");
        addTag(gPres.flatShading, "FLAT");
        if (!tags.empty()) { glColor3f(0.94f, 0.40f, 0.12f); drawBitmapRight(rx, topY - (narrow ? 50.0f : 61.0f), fontSmall, tags.c_str()); }
    }

    // Keep the path clear while parts travel across the window.
    if (!gPres.showHUD) {
        glColor3fv(sub);
        drawBitmapText(pad, pad * 0.72f, fontSmall, "[H] Controls   |   [Right-Click] Menu");
    } else if (gTx.phase != SWAP_IDLE || gPres.explodeAmount > 0.0f) {
        glColor3fv(ink);
        drawBitmapText(pad, pad, fontSmall, gTx.phase != SWAP_IDLE ?
            "Swapping modules...     [R] Reset" : "[E] Reassemble     Drag to orbit     [+/-] Zoom     [R] Reset");
    } else {
        const bool side = gWinH >= 620 && gWinW > gWinH * 0.95f * 15.5f / gPres.camDist + 500;
        const bool compact = !side && gWinW < 960;
        const char* arrowAction = !gInputMode ? "Orbit camera" :
            (gCfg.center == CENTER_OLED ? "Tilt left stick" : "Move touch point");
        const char* spaceAction = gCfg.center == CENTER_TOUCHPAD ?
            (gCfg.rear == REAR_FLUSH ? "Home + Touch" : (compact ? "Touch + Paddles" : "Home + Touch + Paddles")) :
            (gCfg.rear == REAR_FLUSH ? "Press Home" : "Home + Paddles");
        struct Hint { const char* key; const char* action; };
        const Hint groups[][7] = {
            {{"SWAP MODULES", nullptr}, {"1", "Swap left slots"}, {"2", "OLED / Touchpad"},
             {"3", compact ? "Rear: 0/2/4" : "Rear plate: 0 / 2 / 4 paddles"}, {"5 - 8", "Pick two to swap"},
             {"", compact ? "Top 5/7   Low 6/8" : "Top: 5   7      Bottom: 6   8"}, {"E", compact ? "Explode / Close" : "Explode / Reassemble"}},
            {{"TEST INPUT", nullptr}, {"I", gInputMode ? "Camera mode" : "Input mode"},
             {"Arrows", arrowAction}, {"J", gInputMode ? "Press A" : "Input: press A"},
             {"Space", spaceAction}, {"G", "Pull triggers"}, {"P", "Capture flash"}},
            {{"CAMERA", nullptr}, {"Drag", "Orbit camera"}, {"+ / -", "Zoom in / out"},
             {"F1/F2", "Hero / Front"}, {"F3/F4", "Rear / Side"},
             {"A", "Auto-rotate"}, {"R", "Reset all"}},
            {{"DISPLAY", nullptr}, {"T / S", "Theme / Shadow"}, {"W / C", compact ? "Wire / Net" : "Wireframe / Control net"},
             {"N / F", compact ? "Normals / Flat" : "Normals / Flat shading"}, {compact ? "RMB" : "Right click", "Open menu"}, {"H", "Hide this guide"}, {"Esc", "Exit"}}
        };
        const int cols = side ? 1 : (gWinW >= 610 ? 4 : 2);
        float step = side ? std::min(25.0f, (topY - pad - 98) / 30) : 15.0f;
        float y0 = side ? topY - 105 : 11 + (cols == 4 ? 6 : 14) * step;
        if (!side) {
            glColor3f(darkBg ? 0.13f : 0.95f, darkBg ? 0.14f : 0.94f, darkBg ? 0.16f : 0.93f);
            glRectf(0, 0, (float)gWinW, y0 + 17);
        }
        for (int i = 0; i < 4; ++i) {
            float x = side ? pad : 9 + (i % cols) * gWinW / cols;
            float y = y0 - (i / cols) * 8 * step;
            for (const Hint& hint : groups[i]) {
                if (!hint.action) {
                    glColor3f(darkBg ? 1.0f : 0.72f, darkBg ? 0.55f : 0.26f, 0.08f);
                } else {
                    glColor3fv(sub);
                    drawBitmapText(x + (compact ? 47 : 69), y, fontSmall, hint.action);
                    glColor3fv(ink);
                }
                drawBitmapText(x, y, side && !hint.action ? fontMain : fontSmall, hint.key);
                y -= step;
            }
        }
    }

    glLineWidth(1.0f);
    endHUD();
}

// ============================================================================
// Main Display & Timer Update Loop
// ============================================================================
static float orbitCamera(float x, float y, float z) {
    float yaw = gPres.camYaw * (float)M_PI / 180.0f;
    float pitch = gPres.camPitch * (float)M_PI / 180.0f;
    float radius = gPres.camDist * std::cos(pitch);
    float eyeY = y + gPres.camDist * std::sin(pitch);
    gluLookAt(x + radius * std::sin(yaw), eyeY,
              z + radius * std::cos(yaw), x, y, z, 0.0, 1.0, 0.0);
    return eyeY;
}

static void display() {
    double aspect = (gWinH > 0) ? ((double)gWinW / (double)gWinH) : (16.0 / 9.0);

    if (gShot.orthoClay) {
        bool isOrthoDir = !gShot.customCam && (std::fabs(gShot.eyeX) + std::fabs(gShot.eyeY) + std::fabs(gShot.eyeZ)) > 0.01f;
        glClearColor(0.88f, 0.88f, 0.89f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);

        glMatrixMode(GL_PROJECTION);
        glLoadIdentity();
        if (gShot.customCam) {
            if (gShot.orthoSideProfile) {
                double hh = gShot.camHalfH_mm * WORLD_SCALE;
                glOrtho(-hh * aspect, hh * aspect, -hh, hh, 0.5, 120.0);
            } else {
                gluPerspective(gShot.fovDeg, aspect, 0.5, 120.0);
            }
        } else if (isOrthoDir) {
            double halfH_mm = std::max(57.0, 90.0 / aspect);
            double halfW_mm = halfH_mm * aspect;
            glOrtho(-halfW_mm * WORLD_SCALE, halfW_mm * WORLD_SCALE,
                    -halfH_mm * WORLD_SCALE, halfH_mm * WORLD_SCALE, 0.5, 120.0);
        } else {
            gluPerspective(FOV_Y, aspect, 0.5, 120.0);
        }

        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();
        setupClayLighting();

        const float tx = 0.0f * WORLD_SCALE;
        const float ty = -4.0094f * WORLD_SCALE;
        const float tz = -14.2f * WORLD_SCALE;
        if (gShot.customCam) {
            gluLookAt(gShot.eyeX * WORLD_SCALE, gShot.eyeY * WORLD_SCALE, gShot.eyeZ * WORLD_SCALE,
                      gShot.focusX * WORLD_SCALE, gShot.focusY * WORLD_SCALE, gShot.focusZ * WORLD_SCALE,
                      gShot.upX, gShot.upY, gShot.upZ);
        } else if (isOrthoDir) {
            const float camDist = 20.0f;
            gluLookAt(tx + gShot.eyeX * camDist, ty + gShot.eyeY * camDist, tz + gShot.eyeZ * camDist,
                      tx, ty, tz,
                      gShot.upX, gShot.upY, gShot.upZ);
        } else {
            orbitCamera(gShot.hasFocus ? gShot.focusX * WORLD_SCALE : tx,
                        gShot.hasFocus ? gShot.focusY * WORLD_SCALE : ty,
                        gShot.hasFocus ? gShot.focusZ * WORLD_SCALE : tz);
        }

        setClayMaterialOverride(true);
        glShadeModel(GL_SMOOTH);
        glEnable(GL_CULL_FACE);
        glCullFace(GL_BACK);
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
        drawControllerAssembly(false);
        setClayMaterialOverride(false);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    } else {
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);

        // 1. Studio gradient backdrop
        drawStudioBackdrop();

        // 2. 3D Camera Projection (Perspective normally; Orthographic during true Side Profile shot)
        glMatrixMode(GL_PROJECTION);
        glLoadIdentity();
        if (gShot.orthoSideProfile) {
            double hh = 3.2;
            glOrtho(-hh * aspect, hh * aspect, -hh, hh, 0.5, 120.0);
        } else {
            gluPerspective(FOV_Y, aspect, 0.5, 120.0);
        }

        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();

        float eyeY = orbitCamera(0.0f, TARGET_Y, 0.0f);

        // 3. Lighting & Shading mode
        setupStudioLighting(gCfg.theme);
        glShadeModel(gPres.flatShading ? GL_FLAT : GL_SMOOTH);
        glEnable(GL_CULL_FACE);
        glCullFace(GL_BACK);

        // 4. Stage plane & Stencil Planar Shadows
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
        drawGroundStagePlane();
        if (!gPres.wireframe) {
            renderPlanarShadows(eyeY > GROUND_Y * WORLD_SCALE + 0.02f);
        }

        // 5. Controller Assembly (respect wireframe toggle)
        glPolygonMode(GL_FRONT_AND_BACK, gPres.wireframe ? GL_LINE : GL_FILL);
        drawControllerAssembly(false);
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);

        // 6. Product Poster Main Title & HUD
        drawPosterHUD();
    }

    // Automated multi-angle verification capture: read GL_BACK BEFORE glutSwapBuffers()!
    if (gCaptureMode && gCaptureShots != nullptr && gCaptureCount > 0) {
        gCaptureWarmup++;
        if (gCaptureWarmup >= 2) {
            gCaptureWarmup = 0;
            const CaptureShot& cur = gCaptureShots[gCaptureStep];
            saveFramebufferBMP(gCaptureDir + "/" + cur.filename, gWinW, gWinH);
            gCaptureStep++;
            if (gCaptureStep >= gCaptureCount) {
                std::printf("[Capture] All %d verification frames saved.\n", gCaptureCount);
                std::fflush(stdout);
                std::exit(0);
            }
            applyCaptureShot(gCaptureShots[gCaptureStep]);
        }
        glutPostRedisplay();
    }

    glutSwapBuffers();
}

static void updateState(float dt) {
    gPres.animClock += dt;

    // Smooth camera preset interpolation
    if (gPres.camLerpActive) {
        float k = std::min(1.0f, dt * 6.5f);
        gPres.camYaw   += (gPres.targetYaw   - gPres.camYaw)   * k;
        gPres.camPitch += (gPres.targetPitch - gPres.camPitch) * k;
        gPres.camDist  += (gPres.targetDist  - gPres.camDist)  * k;
        if (std::fabs(gPres.targetYaw - gPres.camYaw) < 0.15f &&
            std::fabs(gPres.targetPitch - gPres.camPitch) < 0.15f) {
            gPres.camLerpActive = false;
        }
    } else if (gPres.autoRotate) {
        gPres.camYaw += dt * 26.0f;
        if (gPres.camYaw > 180.0f) gPres.camYaw -= 360.0f;
    }

    // Smooth Exploded View interpolation (unlocks first [0..0.25], separates [0.25..1.0])
    float expDiff = gPres.explodeTarget - gPres.explodeAmount;
    float expStep = dt * 1.25f;
    if (std::fabs(expDiff) <= expStep + 1e-5f) gPres.explodeAmount = gPres.explodeTarget;
    else gPres.explodeAmount += (expDiff > 0.0f ? expStep : -expStep);

    // Swap Transaction Finite State Machine (carry leftover dt across boundaries)
    float rem = dt;
    while (rem > 1e-6f && gTx.phase != SWAP_IDLE) {
        float dur = swapPhaseDuration(gTx.kind, gTx.phase);
        float need = (1.0f - gTx.phaseTime) * dur;
        if (rem < need) {
            gTx.phaseTime += rem / dur;
            rem = 0.0f;
        } else {
            rem -= need;
            gTx.phaseTime = 0.0f;
            if (gTx.phase == SWAP_UNLOCK) gTx.phase = SWAP_LIFT;
            else if (gTx.phase == SWAP_LIFT) {
                gTx.phase = SWAP_TRANSFER;
                // Keep the same exit edge while orbiting across a side view.
                gTx.exitSign = std::cos(gPres.camYaw * (float)M_PI / 180.0f) < 0 ? -1.0f : 1.0f;
            }
            else if (gTx.phase == SWAP_TRANSFER) gTx.phase = SWAP_LOWER;
            else if (gTx.phase == SWAP_LOWER)    gTx.phase = SWAP_LOCK;
            else if (gTx.phase == SWAP_LOCK) {
                // Atomic configuration commit strictly once upon lock completion!
                if (gTx.kind == TX_FRONT_PAIR) {
                    std::swap(gCfg.slots[gTx.slotA], gCfg.slots[gTx.slotB]);
                } else if (gTx.kind == TX_CENTER_SWAP) {
                    gCfg.center = gTx.nextCenter;
                } else if (gTx.kind == TX_REAR_SWAP) {
                    gCfg.rear = gTx.nextRear;
                }
                gTx.lockSlide = 0.0f;
                gTx.kind      = TX_NONE;
                gTx.phase     = SWAP_IDLE;
            }
        }
    }
    if (gTx.phase == SWAP_UNLOCK) {
        gTx.lockSlide = smoothstep(gTx.phaseTime);
    } else if (gTx.phase == SWAP_LOCK) {
        gTx.lockSlide = smoothstep(1.0f - gTx.phaseTime);
    } else if (gTx.phase != SWAP_IDLE) {
        gTx.lockSlide = 1.0f;
    } else {
        gTx.lockSlide = 0.0f;
    }

    // Spring-return decay for interactive demos (no key-up callback needed!)
    auto clampZero = [](float& v) { if (std::fabs(v) < 1e-4f) v = 0.0f; };
    float decay = std::exp(-dt * 5.0f);
    for (int i = 0; i < 2; ++i) {
        gPres.stickX[i] *= decay; clampZero(gPres.stickX[i]);
        gPres.stickY[i] *= decay; clampZero(gPres.stickY[i]);
    }
    gPres.faceBtnPress *= std::exp(-dt * 7.5f); clampZero(gPres.faceBtnPress);
    gPres.touchPress   *= std::exp(-dt * 8.0f); clampZero(gPres.touchPress);
    gPres.touchRipple   = std::max(0.0f, gPres.touchRipple - dt * 1.8f);
    gPres.captureFlash  = std::max(0.0f, gPres.captureFlash - dt * 0.9f);
    for (int i = 0; i < 4; ++i) { gPres.paddlePress[i] *= std::exp(-dt * 8.5f); clampZero(gPres.paddlePress[i]); }
    for (int i = 0; i < 3; ++i) { gPres.funcPress[i]   *= std::exp(-dt * 8.5f); clampZero(gPres.funcPress[i]); }
    if (gPres.busyReason != BUSY_NONE) {
        bool blocked = gPres.busyReason == BUSY_SWAP ? gTx.phase != SWAP_IDLE
                       : gPres.explodeAmount > 0.0f || gPres.explodeTarget > 0.0f;
        gPres.busyNoticeTimer -= dt;
        if (!blocked || gPres.busyNoticeTimer <= 0.0f) setBusyNotice(BUSY_NONE);
    }
}

static void timerFunc(int) {
    int now = glutGet(GLUT_ELAPSED_TIME);
    float dt = (now - gLastTimeMs) * 0.001f;
    gLastTimeMs = now;
    if (dt < 0.0f) dt = 0.0f;
    if (dt > 0.05f) dt = 0.05f; // Clamp timestep against stalls

    if (!gCaptureMode) {
        updateState(dt);
    }
    glutPostRedisplay();
    glutTimerFunc(16, timerFunc, 0);
}

static void reshape(int w, int h) {
    gWinW = (w > 1) ? w : 1;
    gWinH = (h > 1) ? h : 1;
    glViewport(0, 0, gWinW, gWinH);
}

// ============================================================================
// Keyboard, Arrow Keys (glutSpecialFunc), Mouse & Right-Click Menu
// ============================================================================
static void handleFreeSlotKey(int slotIdx) {
    if (rejectIfBusy()) return;
    if (gPres.selectedSlot == -1) {
        gPres.selectedSlot = slotIdx;
    } else if (gPres.selectedSlot == slotIdx) {
        gPres.selectedSlot = -1; // Pressing same slot cancels selection
    } else {
        startFrontSwap(gPres.selectedSlot, slotIdx);
    }
}

static void keyboard(unsigned char key, int, int) {
    if (key >= 'A' && key <= 'Z') key += 'a' - 'A';
    switch (key) {
        case 27: std::exit(0);
        case '1': startFrontSwap(0, 1); break;
        case '2': toggleCenterModule(); break;
        case '3': cycleRearModule(); break;
        case '5': case '6': case '7': case '8': handleFreeSlotKey(key - '5'); break;
        case 'e': toggleExplodedView(); break;
        case 'a': gPres.autoRotate = !gPres.autoRotate; gPres.camLerpActive = false; break;
        case 't': gCfg.theme = (gCfg.theme == THEME_AERO_CERAMIC) ? THEME_STEALTH_DARK : THEME_AERO_CERAMIC; break;
        case 'w': gPres.wireframe = !gPres.wireframe; break;
        case 'c': gPres.showControlNet = !gPres.showControlNet; break;
        case 'n': gPres.showNormals = !gPres.showNormals; break;
        case 'f': gPres.flatShading = !gPres.flatShading; break;
        case 's': gPres.softShadow = !gPres.softShadow; break;
        case 'h': gPres.showHUD = !gPres.showHUD; gPres.funcPress[1] = 1.0f; break;
        case 'p': gPres.funcPress[0] = 1.0f; gPres.captureFlash = 1.5f; break;
        case 'g': {
            float next = (gPres.triggerDeg[0] < 4.0f) ? 8.0f : ((gPres.triggerDeg[0] < 12.0f) ? 16.0f : 0.0f);
            gPres.triggerDeg[0] = next;
            gPres.triggerDeg[1] = next;
            break;
        }
        case 'i': gInputMode = !gInputMode; break;
        case 'j':
            if (gInputMode && !rejectIfBusy()) {
                gPres.faceBtnPress = 1.0f;
            }
            break;
        case 'r': resetAll(); break;
        case ' ':
            if (!rejectIfBusy()) {
                if (gCfg.center == CENTER_TOUCHPAD) {
                    gPres.touchPress  = 1.0f;
                    gPres.touchRipple = 1.0f;
                }
                if (gCfg.rear == REAR_PADDLE_2) {
                    gPres.paddlePress[0] = 1.0f;
                    gPres.paddlePress[2] = 1.0f;
                } else if (gCfg.rear == REAR_PADDLE_4) {
                    for (int i = 0; i < 4; ++i) gPres.paddlePress[i] = 1.0f;
                }
                gPres.funcPress[2] = 1.0f;
            }
            break;
        case '+': case '=': gPres.camDist = std::max(9.5f, gPres.camDist - 0.8f); gPres.camLerpActive = false; break;
        case '-': case '_': gPres.camDist = std::min(26.0f, gPres.camDist + 0.8f); gPres.camLerpActive = false; break;
        default: break;
    }
    glutPostRedisplay();
}

static void specialKeys(int key, int, int) {
    switch (key) {
        case GLUT_KEY_F1: setCameraPreset(-22.0f,  14.0f, 15.5f); break; // Hero 3/4
        case GLUT_KEY_F2: setCameraPreset(  0.0f,   2.0f, 14.5f); break; // Front
        case GLUT_KEY_F3: setCameraPreset(152.0f,  16.0f, 15.5f); break; // Rear 3/4
        case GLUT_KEY_F4: setCameraPreset( 88.0f,   4.0f, 14.2f); break; // Side Profile
        default: {
            int dx = (key == GLUT_KEY_RIGHT) - (key == GLUT_KEY_LEFT);
            int dy = (key == GLUT_KEY_UP) - (key == GLUT_KEY_DOWN);
            if (!dx && !dy) return;
            if (!gInputMode) {
                gPres.camYaw += 6.0f * dx;
                gPres.camPitch = std::clamp(gPres.camPitch + 5.0f * dy, -45.0f, 72.0f);
                gPres.camLerpActive = false;
                if (dx) gPres.autoRotate = false;
            } else if (!rejectIfBusy()) {
                if (gCfg.center == CENTER_TOUCHPAD) {
                    gPres.touchU = std::clamp(gPres.touchU + 0.22f * dx, -1.0f, 1.0f);
                    gPres.touchV = std::clamp(gPres.touchV + 0.22f * dy, -1.0f, 1.0f);
                } else {
                    float& x = gPres.stickX[0];
                    float& y = gPres.stickY[0];
                    if (dx) x = (float)dx;
                    if (dy) y = (float)dy;
                    float length = std::max(1.0f, std::hypot(x, y));
                    x /= length;
                    y /= length;
                }
            }
        }
    }
    glutPostRedisplay();
}

static void mouseFunc(int button, int state, int x, int y) {
    if (button == GLUT_LEFT_BUTTON) {
        gDragging   = (state == GLUT_DOWN);
        gLastMouseX = x;
        gLastMouseY = y;
        if (gDragging) {
            gPres.camLerpActive = false;
            gPres.autoRotate    = false;
        }
    }
}

static void motionFunc(int x, int y) {
    if (!gDragging) return;
    int dx = x - gLastMouseX;
    int dy = y - gLastMouseY;
    gLastMouseX = x;
    gLastMouseY = y;

    gPres.camYaw   += dx * 0.45f;
    gPres.camPitch += dy * 0.35f;
    gPres.camPitch  = std::max(-45.0f, std::min(75.0f, gPres.camPitch));
    glutPostRedisplay();
}

// Share the keyboard callbacks so menu actions and button feedback stay in sync.
struct MenuItem { const char* label; int key; };
static const MenuItem menuItems[] = {
    {"Swap left slots [1]", '1'}, {"OLED / Touchpad [2]", '2'},
    {"Rear plate: 0 / 2 / 4 paddles [3]", '3'}, {"Exploded view [E]", 'e'},
    {"Ceramic / Stealth [T]", 't'}, {"Single / Soft shadow [S]", 's'},
    {"Bezier control net [C]", 'c'}, {"Wireframe [W]", 'w'},
    {"Hero view [F1]", GLUT_KEY_F1}, {"Rear view [F3]", GLUT_KEY_F3},
    {"Reset [R]", 'r'}, {"Controls [H]", 'h'}, {"Input mode [I]", 'i'}
};

static void menuHandler(int id) {
    if (id < 1 || id > (int)std::size(menuItems)) return;
    int key = menuItems[id - 1].key;
    if (key == GLUT_KEY_F1 || key == GLUT_KEY_F3) specialKeys(key, 0, 0);
    else keyboard((unsigned char)key, 0, 0);
}

static void buildRightClickMenu() {
    glutCreateMenu(menuHandler);
    for (int i = 0; i < (int)std::size(menuItems); ++i)
        glutAddMenuEntry(menuItems[i].label, i + 1);
    glutAttachMenu(GLUT_RIGHT_BUTTON);
}

static int dumpFeedbackTrisToFile(const std::string& outPath, int cullMode, bool fixedHullOnly,
                                  int shoulderPart = 0, float overrideTrigDeg = -1.0f) {
    // cullMode: 0 = disable cull, 1 = cull BACK (front-facing visible), 2 = cull FRONT (rear-facing visible)
    constexpr GLsizei kBufSize = 4000000;
    std::vector<GLfloat> buf(kBufSize);
    glFeedbackBuffer(kBufSize, GL_3D, buf.data());

    const float S = WORLD_SCALE;
    glPushAttrib(GL_ALL_ATTRIB_BITS);
    glDisable(GL_LIGHTING);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_DEPTH_TEST);
    glViewport(0, 0, 1000, 1000);
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrtho(-95.0 * S, 95.0 * S, -60.0 * S, 55.0 * S, 10.0 * S, 190.0 * S);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();
    gluLookAt(0.0, 0.0, 100.0 * S, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0);
    glScalef(S, S, S);
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    glFrontFace(GL_CCW);
    if (cullMode == 0) {
        glDisable(GL_CULL_FACE);
    } else {
        glEnable(GL_CULL_FACE);
        glCullFace(cullMode == 1 ? GL_BACK : GL_FRONT);
    }

    glRenderMode(GL_FEEDBACK);
    if (fixedHullOnly) {
        drawControllerHull(gCfg, gTx, gPres, true, false, false);
    } else {
        drawControllerShouldersOnly(gCfg, gPres, shoulderPart, overrideTrigDeg);
    }
    GLint count = glRenderMode(GL_RENDER);

    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
    glPopAttrib();

    if (count <= 0) {
        std::fprintf(stderr, "[DumpTris] ERROR: glRenderMode returned %d for %s\n", (int)count, outPath.c_str());
        return -1;
    }

    FILE* fp = std::fopen(outPath.c_str(), "w");
    if (!fp) {
        std::fprintf(stderr, "[DumpTris] ERROR: cannot open %s\n", outPath.c_str());
        return -1;
    }

    int triCount = 0;
    GLint idx = 0;
    auto unproj = [](float wx, float wy, float wz, float& xMm, float& yMm, float& dMm) {
        xMm = -95.0f + (wx / 1000.0f) * 190.0f;
        yMm = -60.0f + (wy / 1000.0f) * 115.0f;
        dMm = (10.0f + wz * 180.0f) - 100.0f;
    };
    while (idx < count) {
        GLfloat token = buf[idx++];
        if (token == GL_POLYGON_TOKEN) {
            int n = (int)buf[idx++];
            if (n >= 3 && idx + n * 3 <= count) {
                float x0, y0, d0;
                unproj(buf[idx], buf[idx + 1], buf[idx + 2], x0, y0, d0);
                for (int k = 1; k + 1 < n; ++k) {
                    float x1, y1, d1, x2, y2, d2;
                    unproj(buf[idx + k * 3], buf[idx + k * 3 + 1], buf[idx + k * 3 + 2], x1, y1, d1);
                    unproj(buf[idx + (k + 1) * 3], buf[idx + (k + 1) * 3 + 1], buf[idx + (k + 1) * 3 + 2], x2, y2, d2);
                    std::fprintf(fp, "%.6f %.6f %.6f %.6f %.6f %.6f %.6f %.6f %.6f\n",
                                 x0, y0, d0, x1, y1, d1, x2, y2, d2);
                    triCount++;
                }
            }
            idx += n * 3;
        } else if (token == GL_LINE_TOKEN || token == GL_LINE_RESET_TOKEN) {
            idx += 6;
        } else if (token == GL_POINT_TOKEN || token == GL_BITMAP_TOKEN ||
                   token == GL_DRAW_PIXEL_TOKEN || token == GL_COPY_PIXEL_TOKEN) {
            idx += 3;
        } else if (token == GL_PASS_THROUGH_TOKEN) {
            idx += 1;
        } else {
            break;
        }
    }
    std::fclose(fp);
    std::printf("[DumpTris] Saved %s: %d triangles (feedback floats=%d)\n", outPath.c_str(), triCount, (int)count);
    return triCount;
}

int main(int argc, char** argv) {
    bool requestAA = true;
    auto setCap = [&](const char* dir, const CaptureShot* shots, int count) {
        gCaptureMode = true; gCaptureDir = dir; gCaptureShots = shots; gCaptureCount = count;
        gCaptureStep = 0; applyCaptureShot(shots[0]);
    };
    for (int i = 1; i < argc; ++i) {
        if      (std::strcmp(argv[i], "--no-msaa") == 0) requestAA = false;
        else if (std::strcmp(argv[i], "--capture") == 0 && i + 1 < argc)          setCap(argv[++i], kCaptureShots,      (int)(sizeof(kCaptureShots)/sizeof(CaptureShot)));
        else if (std::strcmp(argv[i], "--capture-ortho") == 0 && i + 1 < argc)    setCap(argv[++i], kOrthoCaptureShots, (int)(sizeof(kOrthoCaptureShots)/sizeof(CaptureShot)));
        else if (std::strcmp(argv[i], "--capture-m1c") == 0 && i + 1 < argc)      setCap(argv[++i], kM1CDebugShots,     (int)(sizeof(kM1CDebugShots)/sizeof(CaptureShot)));
        else if (std::strcmp(argv[i], "--capture-m1d-swap") == 0 && i + 1 < argc) setCap(argv[++i], kM1DSwapShots,      (int)(sizeof(kM1DSwapShots)/sizeof(CaptureShot)));
        else if (std::strcmp(argv[i], "--capture-m1e") == 0 && i + 1 < argc)      setCap(argv[++i], kM1EShots,          (int)(sizeof(kM1EShots)/sizeof(CaptureShot)));
        else if (std::strcmp(argv[i], "--dump-hull-tris") == 0 && i + 1 < argc) { gDumpTrisMode = true; gDumpTrisDir = argv[++i]; }
        else if (std::strcmp(argv[i], "--hull-only") == 0)                      { gHullOnly = true; }
        else if (std::strcmp(argv[i], "--no-front-modules") == 0)               { gNoFrontModules = true; }
    }

    // Startup SAT clearance audit (verifies zero socket/tunnel/flanking-key overlaps!)
    bool auditOk = runGeometryClearanceAudit(true);
    if (!auditOk) {
        std::fprintf(stderr, "[ModuPlay] WARNING: SAT clearance check reported an overlap!\n");
    }

    glutInit(&argc, argv);
    const unsigned baseMode = GLUT_DOUBLE | GLUT_RGB | GLUT_DEPTH | GLUT_STENCIL;
    unsigned mode = baseMode;
#if defined(GLUT_MULTISAMPLE) && defined(GLUT_DISPLAY_MODE_POSSIBLE)
    if (requestAA && !gDumpTrisMode) {
        glutInitDisplayMode(baseMode | GLUT_MULTISAMPLE);
        if (glutGet(GLUT_DISPLAY_MODE_POSSIBLE)) mode |= GLUT_MULTISAMPLE;
    }
#else
    (void)requestAA;
#endif
    glutInitDisplayMode(mode);
    glutInitWindowSize(gWinW, gWinH);
    glutInitWindowPosition(80, 50);
    glutCreateWindow("ModuPlay - Interactive 3D Modular Game Controller");

    // Read the real framebuffer. GLUT_WINDOW_NUM_SAMPLES may report zero on Windows.
    GLint samples = 0, depth = 0, stencilBits = 0;
    glGetIntegerv(GL_DEPTH_BITS, &depth);
    if (mode != baseMode) {
        glGetIntegerv(0x80A9 /* GL_SAMPLES, not in Win32 GL 1.1 headers */, &samples);
        if (samples > 1) glEnable(0x809D /* GL_MULTISAMPLE */);
    }
    std::printf("[ModuPlay] MSAA samples: %d | Depth bits: %d\n", samples, depth);
    glGetIntegerv(GL_STENCIL_BITS, &stencilBits);
    gHasStencil = (stencilBits > 0);
    std::printf("[ModuPlay] OpenGL %s | Renderer: %s | Stencil bits: %d\n",
                (const char*)glGetString(GL_VERSION),
                (const char*)glGetString(GL_RENDERER),
                (int)stencilBits);

    glClearDepth(1.0);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glHint(GL_PERSPECTIVE_CORRECTION_HINT, GL_NICEST);

    initTextures();
    initHullGeometry();
    if (gDumpTrisMode) {
        int c1 = dumpFeedbackTrisToFile(gDumpTrisDir + "/front_visible.tri", 1, true);
        int c2 = dumpFeedbackTrisToFile(gDumpTrisDir + "/rear_visible.tri",  2, true);
        int c3 = dumpFeedbackTrisToFile(gDumpTrisDir + "/all_unculled.tri",  0, true);
        int cb = dumpFeedbackTrisToFile(gDumpTrisDir + "/bumper_only.tri",   0, false, 1, -1.0f);
        bool trigOk = true;
        for (int deg = 0; deg <= 16; ++deg) {
            char name[64];
            std::snprintf(name, sizeof(name), "/trigger_deg%02d.tri", deg);
            if (dumpFeedbackTrisToFile(gDumpTrisDir + name, 0, false, 2, (float)deg) <= 0) trigOk = false;
        }
        cleanupHullGeometry();
        return (c1 > 0 && c2 > 0 && c3 > 0 && cb > 0 && trigOk) ? 0 : 1;
    }
    bool sculptOk = runSculptedClearanceAudit(true);
    if (!sculptOk) {
        std::fprintf(stderr, "[ModuPlay] WARNING: Sculpted 3D clearance audit reported an issue!\n");
    }
    buildRightClickMenu();

    gLastTimeMs = glutGet(GLUT_ELAPSED_TIME);
    glutDisplayFunc(display);
    glutReshapeFunc(reshape);
    glutKeyboardFunc(keyboard);
    glutSpecialFunc(specialKeys);
    glutMouseFunc(mouseFunc);
    glutMotionFunc(motionFunc);
    glutTimerFunc(16, timerFunc, 0);

    glutMainLoop();
    cleanupHullGeometry();
    return 0;
}
