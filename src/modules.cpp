#include "modules.h"
#include "geometry_hull.h"
#include "materials.h"
#include <cmath>
#include <cstdio>

namespace ModuPlay {

static void drawCartridgeBase(ThemeType theme, bool isSelected, bool shadowPass) {
    // Strictly descending Z layers derived from CART_TOP_Z (0.35 mm) down to CART_BOTTOM_Z (-4.50 mm)
    auto bodyPoly = makeChamferOctagon(0.0f, 0.0f, CART_HALF, CART_CHAMFER);
    auto topBevel = makeChamferOctagon(0.0f, 0.0f, CART_HALF - 0.35f, CART_CHAMFER - 0.18f);
    auto botBevel = makeChamferOctagon(0.0f, 0.0f, CART_HALF - 0.70f, CART_CHAMFER - 0.35f);

    const float zSkirtBot = -3.80f;

    // Lower dark-titanium cartridge housing (seats flush inside 12.65 mm socket throat with 0.30 mm radial gap)
    if (!shadowPass) applyTitaniumMaterial(theme);
    drawConvexCap(botBevel, CART_BOTTOM_Z, true);
    drawExtrudedPolyWalls(bodyPoly, zSkirtBot, botBevel, CART_BOTTOM_Z, false);
    drawExtrudedPolyWalls(bodyPoly, CART_SHOULDER_Z, bodyPoly, zSkirtBot, false);

    // Single razor-crisp ceramic top micro-bevel (lights orange only when selected for M5 free swap)
    if (!shadowPass) {
        if (isSelected) {
            applyOrangeAccentMaterial();
            beginEmission(0.32f, 0.12f, 0.03f);
        } else {
            applyCeramicBevelMaterial(theme);
        }
    }
    drawExtrudedPolyWalls(topBevel, CART_TOP_Z, bodyPoly, CART_SHOULDER_Z, false);
    if (!shadowPass && isSelected) endEmission();

    if (!shadowPass) applyCeramicMaterial(theme);
    drawConvexCap(topBevel, CART_TOP_Z, false);

    if (shadowPass) return;

    // Subtle recessed orange alignment tab on cartridge side wall (visible when lifted or exploded)
    applyOrangeAccentMaterial();
    glPushMatrix();
    glTranslatef(0.0f, CART_HALF - 0.25f, -1.65f);
    drawBeveledBox(3.6f, 0.45f, 1.15f, 0.10f);
    glPopMatrix();

    // Bottom 4 gold contact pads (Z = -4.50 -> -4.75; 0.15 mm clearance above socket pogo pins at -4.90)
    applyGoldContactMaterial();
    for (int p = 0; p < 4; ++p) {
        float px = -4.2f + p * 2.8f;
        glPushMatrix();
        glTranslatef(px, -3.5f, CART_BOTTOM_Z - 0.125f);
        drawBeveledBox(1.35f, 1.35f, 0.25f, 0.06f);
        glPopMatrix();
    }
}

static void drawStickCap(int stickIdx, const PresentationState& pres, bool shadowPass) {
    GLUquadric* q = gluNewQuadric();
    gluQuadricNormals(q, GLU_SMOOTH);

    // Low-profile brushed metallic anti-friction trim ring (scaled for R20 24x24 socket)
    if (!shadowPass) beginMetalReflection();
    glPushMatrix();
    glTranslatef(0.0f, 0.0f, CART_TOP_Z + 0.06f);
    glutSolidTorus(0.30, 7.85, 14, 32);
    glPopMatrix();
    if (!shadowPass) endMetalReflection();

    // Dark recessed circular well & smooth dome base
    if (!shadowPass) applyDarkSeamMaterial();
    glPushMatrix();
    glTranslatef(0.0f, 0.0f, CART_TOP_Z - 0.14f);
    gluCylinder(q, 7.75, 7.75, 0.20, 28, 1);
    glTranslatef(0.0f, 0.0f, 0.20f);
    gluDisk(q, 0.0, 7.75, 28, 1);
    glPopMatrix();

    glPushMatrix();
    glTranslatef(0.0f, 0.0f, CART_TOP_Z - 0.60f);
    glScalef(1.0f, 1.0f, 0.45f);
    glutSolidSphere(6.5, 22, 14);
    glPopMatrix();

    // Tilting analog stem + rubber concave thumb cap (peak Z <= 10.8 mm < 11.0 mm R20 limit!)
    float dx = pres.stickX[stickIdx];
    float dy = pres.stickY[stickIdx];
    float mag = std::hypot(dx, dy);
    if (mag > 1.0f) { dx /= mag; dy /= mag; mag = 1.0f; }
    glPushMatrix();
    glTranslatef(0.0f, 0.0f, CART_TOP_Z + 0.30f);
    if (mag > 1e-4f) {
        glRotatef(mag * STICK_TILT_MAX_DEG, -dy / mag, dx / mag, 0.0f);
    }

    if (!shadowPass) applyTitaniumMaterial(THEME_AERO_CERAMIC);
    gluCylinder(q, 2.45, 2.05, 7.0, 18, 2);

    glTranslatef(0.0f, 0.0f, 7.0f);
    if (!shadowPass) {
        applyRubberMaterial();
        beginTexturedSurface(gTex.gripDiamond, GL_MODULATE);
        gluQuadricTexture(q, GL_TRUE);
    }
    gluCylinder(q, 6.7, 7.2, 2.5, 26, 2);
    glTranslatef(0.0f, 0.0f, 2.5f);
    glutSolidTorus(0.68, 6.55, 12, 28);
    gluDisk(q, 0.0, 6.40, 24, 2);
    if (!shadowPass) {
        gluQuadricTexture(q, GL_FALSE);
        endTexturedSurface();
    }
    glPopMatrix();

    gluDeleteQuadric(q);
}

static void drawDPadCap(bool shadowPass) {
    GLUquadric* q = gluNewQuadric();
    gluQuadricNormals(q, GLU_SMOOTH);

    // Shallow dark circular dish inside cartridge face (scaled for R20 24x24 socket)
    if (!shadowPass) applyDarkSeamMaterial();
    glPushMatrix();
    glTranslatef(0.0f, 0.0f, CART_TOP_Z + 0.02f);
    gluCylinder(q, 8.2, 8.05, 0.42, 28, 1);
    glTranslatef(0.0f, 0.0f, 0.42f);
    gluDisk(q, 0.0, 8.05, 28, 1);
    glPopMatrix();

    // Sculpted dark-titanium cross arms with crisp directional ramps
    if (!shadowPass) applyButtonCapMaterial(false);
    glPushMatrix();
    glTranslatef(0.0f, 0.0f, CART_TOP_Z + 1.45f);
    drawBeveledBox(15.4f, 4.8f, 2.1f, 0.56f);
    drawBeveledBox(4.8f, 15.4f, 2.1f, 0.56f);
    glPopMatrix();

    // Subtle concave thumb center dimple
    if (!shadowPass) applyDarkSeamMaterial();
    glPushMatrix();
    glTranslatef(0.0f, 0.0f, CART_TOP_Z + 2.52f);
    gluDisk(q, 0.0, 1.7, 16, 1);
    glPopMatrix();

    gluDeleteQuadric(q);
}

static void drawABXYLetter(char ch, float press = 0.0f) {
    glDisable(GL_LIGHTING);
    glColor3f(0.92f + 0.08f * press, 0.90f - 0.28f * press, 0.86f - 0.64f * press);
    glLineWidth(1.6f);
    float s = 0.023f;
    float w = (float)glutStrokeWidth(GLUT_STROKE_ROMAN, ch) * s;
    glPushMatrix();
    glTranslatef(-w * 0.5f, -1.05f, 0.0f);
    glScalef(s, s, 1.0f);
    glutStrokeCharacter(GLUT_STROKE_ROMAN, ch);
    glPopMatrix();
    glLineWidth(1.0f);
    glEnable(GL_LIGHTING);
}

static void drawABXYCap(const PresentationState& pres, bool shadowPass) {
    GLUquadric* q = gluNewQuadric();
    gluQuadricNormals(q, GLU_SMOOTH);

    struct Btn { float x, y; char label; };
    const Btn btns[4] = {
        { 0.0f,  5.4f, 'Y'},
        {-5.4f,  0.0f, 'X'},
        { 5.4f,  0.0f, 'B'},
        { 0.0f, -5.4f, 'A'}
    };
    for (int i = 0; i < 4; ++i) {
        float p = (i == 3) ? pres.faceBtnPress : 0.0f;
        glPushMatrix();
        glTranslatef(btns[i].x, btns[i].y, CART_TOP_Z + 0.02f - FACE_BTN_TRAVEL_MM * p);
        if (!shadowPass) applyButtonCapMaterial(false);
        // Tapered crown dome button
        gluCylinder(q, 2.65, 2.28, 2.05, 22, 1);
        glTranslatef(0.0f, 0.0f, 2.05f);
        gluDisk(q, 0.0, 2.28, 22, 1);
        if (!shadowPass && !isClayMaterialOverride()) {
            glTranslatef(0.0f, 0.0f, 0.09f);
            drawABXYLetter(btns[i].label, p);
        }
        glPopMatrix();
    }
    gluDeleteQuadric(q);
}

void drawFrontModule(ModuleType type,
                     ThemeType theme,
                     const PresentationState& pres,
                     bool isSelected,
                     bool shadowPass) {
    drawCartridgeBase(theme, isSelected, shadowPass);
    switch (type) {
        case MOD_LSTICK: drawStickCap(0, pres, shadowPass); break;
        case MOD_RSTICK: drawStickCap(1, pres, shadowPass); break;
        case MOD_DPAD:   drawDPadCap(shadowPass);           break;
        case MOD_ABXY:   drawABXYCap(pres, shadowPass);     break;
    }
}

void drawCenterModule(CenterType type,
                      const Configuration& cfg,
                      const PresentationState& pres,
                      bool shadowPass) {
    // Inset strictly inside the vertical throat (CTR_RIM_BEVEL + CTR_CART_GAP = 0.80 mm)
    const float inset = CTR_RIM_BEVEL + CTR_CART_GAP;
    std::vector<Vec2> body = {
        {-(CTR_HALF_BOT - inset), CTR_Y_BOT + inset}, { (CTR_HALF_BOT - inset), CTR_Y_BOT + inset},
        { (CTR_HALF_TOP - inset), CTR_Y_TOP - inset}, {-(CTR_HALF_TOP - inset), CTR_Y_TOP - inset}
    };
    std::vector<Vec2> topFace = {
        {-(CTR_HALF_BOT - inset - 0.65f), CTR_Y_BOT + inset + 0.65f},
        { (CTR_HALF_BOT - inset - 0.65f), CTR_Y_BOT + inset + 0.65f},
        { (CTR_HALF_TOP - inset - 0.65f), CTR_Y_TOP - inset - 0.65f},
        {-(CTR_HALF_TOP - inset - 0.65f), CTR_Y_TOP - inset - 0.65f}
    };

    // Touchpad travel 0.70 mm inside deep 5.5 mm cavity (bottom at -4.20 -> -4.90, 0.60 mm clearance!)
    float pressDz = (type == CENTER_TOUCHPAD) ? (-0.70f * pres.touchPress) : 0.0f;
    glPushMatrix();
    glTranslatef(0.0f, 0.0f, pressDz);

    if (!shadowPass) applyTitaniumMaterial(cfg.theme);
    drawConvexCap(body, -4.20f, true);
    drawExtrudedPolyWalls(body, 0.02f, body, -4.20f, false);

    if (!shadowPass) applyDarkSeamMaterial();
    drawExtrudedPolyWalls(topFace, CTR_TOP_Z, body, 0.02f, false);

    if (type == CENTER_TOUCHPAD) {
        if (!shadowPass) {
            applyButtonCapMaterial(false);
            beginTexturedSurface(gTex.touchDots, GL_MODULATE);
        }
        glBegin(GL_QUADS);
        glNormal3f(0.0f, 0.0f, 1.0f);
        glTexCoord2f(0.0f, 0.0f);  glVertex3f(topFace[0].x, topFace[0].y, CTR_TOP_Z);
        glTexCoord2f(3.0f, 0.0f);  glVertex3f(topFace[1].x, topFace[1].y, CTR_TOP_Z);
        glTexCoord2f(3.0f, 2.25f); glVertex3f(topFace[2].x, topFace[2].y, CTR_TOP_Z);
        glTexCoord2f(0.0f, 2.25f); glVertex3f(topFace[3].x, topFace[3].y, CTR_TOP_Z);
        glEnd();
        if (!shadowPass) endTexturedSurface();

        if (!shadowPass && !isClayMaterialOverride()) {
            bool active = (pres.touchPress > 0.02f || pres.touchRipple > 0.01f ||
                           std::fabs(pres.touchU) > 0.02f || std::fabs(pres.touchV) > 0.02f);
            float tx = pres.touchU * 10.5f;
            float ty = (CTR_Y_BOT + CTR_Y_TOP) * 0.5f + pres.touchV * 8.5f;
            float dotR = active ? 1.5f : 1.0f;
            glDisable(GL_LIGHTING);
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glColor4f(1.0f, 0.52f, 0.16f, active ? 0.85f : 0.28f);
            glBegin(GL_TRIANGLE_FAN);
            glVertex3f(tx, ty, CTR_TOP_Z + 0.14f);
            for (int i = 0; i <= 20; ++i) {
                float ang = i * 2.0f * (float)M_PI / 20.0f;
                glVertex3f(tx + std::cos(ang) * dotR, ty + std::sin(ang) * dotR, CTR_TOP_Z + 0.14f);
            }
            glEnd();
            if (pres.touchRipple > 0.01f) {
                float rad = 2.0f + (1.0f - pres.touchRipple) * 6.5f;
                glColor4f(1.0f, 0.52f, 0.16f, pres.touchRipple * 0.75f);
                glLineWidth(2.0f);
                glBegin(GL_LINE_LOOP);
                for (int i = 0; i < 24; ++i) {
                    float ang = i * 2.0f * (float)M_PI / 24.0f;
                    glVertex3f(tx + std::cos(ang) * rad, ty + std::sin(ang) * rad, CTR_TOP_Z + 0.18f);
                }
                glEnd();
            }
            glLineWidth(1.0f);
            glDisable(GL_BLEND);
            glEnable(GL_LIGHTING);
        }
    } else {
        bool oledInk = (!shadowPass && !isClayMaterialOverride());
        if (oledInk) {
            glDisable(GL_LIGHTING);
            beginTexturedSurface(gTex.oledBase, GL_REPLACE);
            glColor3f(1.0f, 1.0f, 1.0f);
        } else if (!shadowPass) {
            applyDarkSeamMaterial();
        }
        glBegin(GL_QUADS);
        glNormal3f(0.0f, 0.0f, 1.0f);
        glTexCoord2f(0.0f, 0.0f); glVertex3f(topFace[0].x, topFace[0].y, CTR_TOP_Z);
        glTexCoord2f(1.0f, 0.0f); glVertex3f(topFace[1].x, topFace[1].y, CTR_TOP_Z);
        glTexCoord2f(1.0f, 1.0f); glVertex3f(topFace[2].x, topFace[2].y, CTR_TOP_Z);
        glTexCoord2f(0.0f, 1.0f); glVertex3f(topFace[3].x, topFace[3].y, CTR_TOP_Z);
        glEnd();
        if (oledInk) {
            endTexturedSurface();

            LayoutPreset lp = classifyFrontLayout(cfg);
            const char* layoutStr = (lp == LAYOUT_XBOX_ASYM) ? "ASYM" : ((lp == LAYOUT_PS5_SYM) ? "SYM" : "CUST");
            const char* rearStr = (cfg.rear == REAR_FLUSH) ? "0P" : ((cfg.rear == REAR_PADDLE_2) ? "2P" : "4P");
            char oledLine[32];
            if (pres.captureFlash > 0.05f) {
                std::snprintf(oledLine, sizeof(oledLine), "CAPTURED");
            } else {
                std::snprintf(oledLine, sizeof(oledLine), "%s // %s", layoutStr, rearStr);
            }

            // Exact mathematical centering using glutStrokeWidth!
            float scX = 0.028f, scY = 0.031f;
            float strW = 0.0f;
            for (const char* p = oledLine; *p; ++p) {
                strW += (float)glutStrokeWidth(GLUT_STROKE_ROMAN, *p);
            }
            glColor3f(1.0f, 0.72f, 0.34f);
            glLineWidth(1.5f);
            glPushMatrix();
            glTranslatef(-0.5f * strW * scX, 26.2f, CTR_TOP_Z + 0.16f);
            glScalef(scX, scY, 1.0f);
            for (const char* p = oledLine; *p; ++p) {
                glutStrokeCharacter(GLUT_STROKE_ROMAN, *p);
            }
            glPopMatrix();

            // Ch 7 glMap1f dynamic amber Bezier telemetry wave
            float t = pres.animClock;
            float amp = 2.2f + 1.8f * std::fabs(pres.stickX[0] + pres.stickY[0]);
            GLfloat curveCtrl[4][3] = {
                {-11.8f, 17.6f, CTR_TOP_Z + 0.16f},
                { -4.0f, 17.6f + std::sin(t * 3.1f) * amp, CTR_TOP_Z + 0.16f},
                {  4.0f, 17.6f - std::cos(t * 2.7f) * amp, CTR_TOP_Z + 0.16f},
                { 11.8f, 17.6f, CTR_TOP_Z + 0.16f}
            };
            glColor3f(1.0f, 0.52f, 0.14f);
            glLineWidth(1.9f);
            glMap1f(GL_MAP1_VERTEX_3, 0.0f, 1.0f, 3, 4, &curveCtrl[0][0]);
            glEnable(GL_MAP1_VERTEX_3);
            glMapGrid1f(24, 0.0f, 1.0f);
            glEvalMesh1(GL_LINE, 0, 24);
            glDisable(GL_MAP1_VERTEX_3);

            glLineWidth(1.0f);
            glEnable(GL_LIGHTING);
        }
    }

    glPopMatrix();
}

// ============================================================================
// R20 Whole Removable L-Shaped Rear Plate (rear + lock + slide + 0/2/4 wings)
// ============================================================================
static std::vector<Vec2> makeStadiumXZ(float cx, float cz, float lenX, float widZ, int segs) {
    float halfW = widZ * 0.5f;
    float a = std::max(0.0f, (lenX - widZ) * 0.5f);
    std::vector<Vec2> pts;
    pts.reserve((segs + 1) * 2);
    for (int i = 0; i <= segs; ++i) {
        float ang = -(float)M_PI * 0.5f + (float)M_PI * (float)i / segs;
        pts.push_back({cx + a + halfW * std::cos(ang), cz + halfW * std::sin(ang)});
    }
    for (int i = 0; i <= segs; ++i) {
        float ang = (float)M_PI * 0.5f + (float)M_PI * (float)i / segs;
        pts.push_back({cx - a + halfW * std::cos(ang), cz + halfW * std::sin(ang)});
    }
    return pts;
}

static void drawStadiumCapY(const std::vector<Vec2>& xz, float y, bool upNormal) {
    float ny = upNormal ? 1.0f : -1.0f;
    glBegin(GL_TRIANGLE_FAN);
    glNormal3f(0.0f, ny, 0.0f);
    float cx = 0.0f, cz = 0.0f;
    for (const auto& p : xz) { cx += p.x; cz += p.y; }
    cx /= (float)xz.size(); cz /= (float)xz.size();
    glVertex3f(cx, y, cz);
    if (upNormal) {
        for (int i = (int)xz.size() - 1; i >= 0; --i) glVertex3f(xz[i].x, y, xz[i].y);
        glVertex3f(xz.back().x, y, xz.back().y);
    } else {
        for (size_t i = 0; i < xz.size(); ++i) glVertex3f(xz[i].x, y, xz[i].y);
        glVertex3f(xz[0].x, y, xz[0].y);
    }
    glEnd();
}

static void drawStadiumWallsY(const std::vector<Vec2>& xzA, float yA,
                              const std::vector<Vec2>& xzB, float yB, bool inward) {
    size_t n = xzA.size();
    glBegin(GL_TRIANGLES);
    for (size_t i = 0; i < n; ++i) {
        size_t j = (i + 1) % n;
        Vec3 a = {xzA[i].x, yA, xzA[i].y}, b = {xzA[j].x, yA, xzA[j].y};
        Vec3 c = {xzB[j].x, yB, xzB[j].y}, d = {xzB[i].x, yB, xzB[i].y};
        // makeStadiumXZ is CW in (x,z), so (b-a)x(c-a) points INWARD; swap when !inward
        Vec3 fn = v3Norm(v3Cross(v3Sub(b, a), v3Sub(c, a)));
        if (inward) {
            glNormal3f(fn.x, fn.y, fn.z);
            glVertex3f(a.x, a.y, a.z); glVertex3f(b.x, b.y, b.z); glVertex3f(c.x, c.y, c.z);
            glVertex3f(a.x, a.y, a.z); glVertex3f(c.x, c.y, c.z); glVertex3f(d.x, d.y, d.z);
        } else {
            glNormal3f(-fn.x, -fn.y, -fn.z);
            glVertex3f(a.x, a.y, a.z); glVertex3f(c.x, c.y, c.z); glVertex3f(b.x, b.y, b.z);
            glVertex3f(a.x, a.y, a.z); glVertex3f(d.x, d.y, d.z); glVertex3f(c.x, c.y, c.z);
        }
    }
    glEnd();
}

static void drawLockSliderPill(bool shadowPass) {
    // 4-tier R20 amber lock thumb button centered at (0, y, -19.05)
    const float yT[4] = {38.16f, 39.32f, 39.82f, 40.08f};
    const float lT[4] = { 7.85f,  7.85f,  7.42f,  6.68f};
    const float wT[4] = { 5.00f,  5.00f,  4.57f,  3.83f};
    std::vector<Vec2> rings[4];
    for (int k = 0; k < 4; ++k) rings[k] = makeStadiumXZ(0.0f, -19.05f, lT[k], wT[k], 8);
    if (!shadowPass) applyOrangeAccentMaterial();
    for (int k = 0; k < 3; ++k) drawStadiumWallsY(rings[k], yT[k], rings[k + 1], yT[k + 1], false);
    drawStadiumCapY(rings[3], yT[3], true);
}

static void drawR20Wing(float sideSign, int wingIdx, ThemeType theme, float press, bool shadowPass) {
    // Exact R20 analytical sculptural bent wing (constant normal thickness 1.25 mm)
    const float kStartX = 20.77f, kRootX = 23.92f, kBendX = 33.6f;
    const float kRadius = 6.5f, kThick = 1.25f, kFlatD = 31.16f, kCoreD = 29.0f;
    const float kPhi    = 40.0f * (float)M_PI / 180.0f;
    const float kSlope  = std::tan(kPhi);

    const float cy   = (wingIdx == 0) ?  4.0f   : -6.15f;
    const float arcR = (wingIdx == 0) ?  6.0f   :  6.6f;
    const float half = (wingIdx == 0) ?  2.86f  :  3.05f;
    const float tipX = (wingIdx == 0) ? 38.95f  : 40.6f;
    const float tipY = (wingIdx == 0) ? -2.25f  : -17.15f;
    const float arcX = 31.5f;
    const float arcY = cy - arcR;

    auto lift = [&](float x, float r) -> float {
        float t = std::max(0.0f, x - kBendX);
        float q = std::min(t, r * std::sin(kPhi));
        return r - std::sqrt(std::max(0.0f, r * r - q * q)) + (t - q) * kSlope;
    };
    auto zIn  = [&](float x) -> float { return -(kFlatD + lift(x, kRadius)); };
    auto zOut = [&](float x) -> float { return -(kFlatD + kThick + lift(x, kRadius - kThick)); };

    // Integral root foot + curved blade share one unified satin brushed silver-grey metal
    bool mir = (sideSign < 0.0f);
    if (!shadowPass) { (void)theme; beginMetalReflection(); }
    {
        float cx = sideSign * (kStartX + kRootX) * 0.5f;
        float w  = (kRootX - kStartX);
        float d  = (kFlatD + kThick - kCoreD);
        glPushMatrix();
        glTranslatef(cx, cy, -(kCoreD + d * 0.5f));
        drawBeveledBox(w, half * 2.0f, d, 0.25f);
        glPopMatrix();
    }

    // Centerline ribbon: straight -> circular arc -> straight to tip center (flexes about root hinge)
    if (press > 1e-4f) {
        glPushMatrix();
        glTranslatef(sideSign * kRootX, cy, -kFlatD);
        glRotatef(-sideSign * press * PADDLE_FLEX_MAX_DEG, 0.0f, 1.0f, 0.0f);
        glTranslatef(-sideSign * kRootX, -cy, kFlatD);
    }
    float dx = tipX - arcX, dy = tipY - arcY;
    float dist = std::hypot(dx, dy);
    float angEnd = std::atan2(dx, dy) - std::acos(std::max(-1.0f, std::min(1.0f, arcR / dist)));

    std::vector<Vec2> cpts;
    cpts.push_back({kRootX - 0.15f, cy});
    cpts.push_back({(kRootX + arcX) * 0.5f, cy});
    const int nArc = 8;
    for (int i = 0; i <= nArc; ++i) {
        float a = angEnd * (float)i / nArc;
        cpts.push_back({arcX + arcR * std::sin(a), arcY + arcR * std::cos(a)});
    }
    const int nTail = 4;
    Vec2 tail0 = cpts.back();
    for (int i = 1; i <= nTail; ++i) {
        float t = (float)i / nTail;
        cpts.push_back({tail0.x + (tipX - tail0.x) * t, tail0.y + (tipY - tail0.y) * t});
    }

    // Build top/bottom edge rails (plus semicircular tip cap)
    std::vector<Vec3> topOut, botOut, topIn, botIn;
    auto pushStation = [&](float px, float py, float nx, float ny, float wHalf) {
        float x0 = std::max(kStartX, px + nx * wHalf);
        float y0 = py + ny * wHalf;
        float x1 = std::max(kStartX, px - nx * wHalf);
        float y1 = py - ny * wHalf;
        topOut.push_back({sideSign * x0, y0, zOut(x0)});
        botOut.push_back({sideSign * x1, y1, zOut(x1)});
        topIn.push_back ({sideSign * x0, y0, zIn(x0)});
        botIn.push_back ({sideSign * x1, y1, zIn(x1)});
    };
    for (size_t i = 0; i < cpts.size(); ++i) {
        Vec2 p0 = cpts[(i == 0) ? 0 : i - 1];
        Vec2 p1 = cpts[(i + 1 < cpts.size()) ? i + 1 : cpts.size() - 1];
        float tx = p1.x - p0.x, ty = p1.y - p0.y;
        float tl = std::max(1e-5f, std::hypot(tx, ty));
        pushStation(cpts[i].x, cpts[i].y, -ty / tl, tx / tl, half);
    }

    // Rounded tip semicircle
    Vec2 tipDir = {cpts.back().x - cpts[cpts.size() - 2].x, cpts.back().y - cpts[cpts.size() - 2].y};
    float tipAng0 = std::atan2(tipDir.y, tipDir.x);
    std::vector<Vec3> tipRimOut, tipRimIn;
    const int nTip = 8;
    for (int i = 0; i <= nTip; ++i) {
        float a = tipAng0 + (float)M_PI * 0.5f - (float)M_PI * (float)i / nTip;
        float vx = tipX + half * std::cos(a);
        float vy = tipY + half * std::sin(a);
        tipRimOut.push_back({sideSign * vx, vy, zOut(vx)});
        tipRimIn.push_back ({sideSign * vx, vy, zIn(vx)});
    }

    // Outer (-Z) & Inner (+Z) ribbon faces (mir=false for +X right, true for -X left)
    drawLoftStrip(topOut, botOut, false,  mir, true);
    drawLoftStrip(topIn,  botIn,  false, !mir, true);
    // Side walls along top & bottom edges
    drawLoftStrip(topOut, topIn, false, !mir, false);
    drawLoftStrip(botOut, botIn, false,  mir, false);
    // Semicircular tip cap (front/back fans + rim wall)
    Vec3 tipCOut = {sideSign * tipX, tipY, zOut(tipX)};
    Vec3 tipCIn  = {sideSign * tipX, tipY, zIn(tipX)};
    glBegin(GL_TRIANGLES);
    for (size_t i = 0; i + 1 < tipRimOut.size(); ++i) {
        Vec3 a = tipCOut, b = tipRimOut[i], c = tipRimOut[i + 1];
        Vec3 n = v3Cross(v3Sub(b, a), v3Sub(c, a));
        if (n.z > 0.0f) { std::swap(b, c); n = {-n.x, -n.y, -n.z}; }
        n = v3Norm(n);
        glNormal3f(n.x, n.y, n.z);
        glVertex3f(a.x, a.y, a.z); glVertex3f(b.x, b.y, b.z); glVertex3f(c.x, c.y, c.z);

        Vec3 ai = tipCIn, bi = tipRimIn[i], ci = tipRimIn[i + 1];
        Vec3 ni = v3Cross(v3Sub(bi, ai), v3Sub(ci, ai));
        if (ni.z < 0.0f) { std::swap(bi, ci); ni = {-ni.x, -ni.y, -ni.z}; }
        ni = v3Norm(ni);
        glNormal3f(ni.x, ni.y, ni.z);
        glVertex3f(ai.x, ai.y, ai.z); glVertex3f(bi.x, bi.y, bi.z); glVertex3f(ci.x, ci.y, ci.z);
    }
    glEnd();
    drawLoftStrip(tipRimOut, tipRimIn, false, !mir, true);
    if (press > 1e-4f) glPopMatrix();
    if (!shadowPass) endMetalReflection();
}

void drawRearModule(RearType type,
                    ThemeType theme,
                    const PresentationState& pres,
                    float slideOffsetMm,
                    bool shadowPass) {
    // 1. Exact R20 vertical back panel contour (rearXY, Z_out = -29.0, Z_in = -25.2)
    static const float kHalfRearXY[][2] = {
        { 0.00f, 32.85f}, {27.55f, 32.85f}, {27.55f, 13.40f}, {27.35f, 12.30f},
        {26.80f, 11.55f}, {24.25f,  9.45f}, {23.65f,  8.72f}, {23.50f,  7.80f},
        {23.50f,-10.75f}, {22.60f,-11.10f}, {15.60f,-11.10f}, {14.60f,-10.10f},
        {14.60f, -4.00f}, {13.40f, -2.80f}, { 0.00f, -2.80f}
    };
    const int nHalf = (int)(sizeof(kHalfRearXY) / sizeof(kHalfRearXY[0]));
    std::vector<Vec2> backPoly;
    for (int i = 0; i < nHalf; ++i) backPoly.push_back({kHalfRearXY[i][0], kHalfRearXY[i][1]});
    for (int i = nHalf - 2; i >= 1; --i) backPoly.push_back({-kHalfRearXY[i][0], kHalfRearXY[i][1]});

    // Reverse backPoly to strict CCW (+Z) and use GLU tessellator (handles bottom duct notch!)
    std::vector<Vec2> backCCW(backPoly.rbegin(), backPoly.rend());
    if (!shadowPass) applyTitaniumMaterial(theme);
    drawConcaveCapZ(backCCW, -29.0f, true);  // outer rear face (-Z)
    drawConcaveCapZ(backCCW, -25.2f, false); // inner mating face (+Z)
    drawExtrudedPolyWalls(backCCW, -25.2f, backCCW, -29.0f, false);

    // 2. Smooth 6.0 mm quarter-round top-rear bend (|X| <= 27.55)
    const int nArc = 8;
    const float wHalf = 27.55f;
    std::vector<Vec3> arcOutL, arcOutR, arcInL, arcInR;
    for (int i = 0; i <= nArc; ++i) {
        float a = ((float)M_PI * 0.5f) * (float)i / nArc;
        float dOut = 23.0f + 6.0f * std::sin(a);
        float yOut = 32.85f + 6.0f * std::cos(a);
        float dIn  = 25.2f;
        float yIn  = 35.9f;
        arcOutL.push_back({-wHalf, yOut, -dOut});
        arcOutR.push_back({ wHalf, yOut, -dOut});
        arcInL.push_back ({-wHalf, yIn,  -dIn});
        arcInR.push_back ({ wHalf, yIn,  -dIn});
    }
    drawLoftStrip(arcOutL, arcOutR, false, true, true);
    drawLoftStrip(arcInL,  arcInR,  false, false, false);
    // Side end caps on the bend
    glBegin(GL_TRIANGLE_FAN);
    glNormal3f(-1.0f, 0.0f, 0.0f);
    glVertex3f(-wHalf, 32.85f, -25.2f);
    for (int i = 0; i <= nArc; ++i) glVertex3f(arcOutL[i].x, arcOutL[i].y, arcOutL[i].z);
    glVertex3f(-wHalf, 35.9f, -25.2f);
    glEnd();
    glBegin(GL_TRIANGLE_FAN);
    glNormal3f(1.0f, 0.0f, 0.0f);
    glVertex3f(wHalf, 32.85f, -25.2f);
    glVertex3f(wHalf, 35.9f, -25.2f);
    for (int i = nArc; i >= 0; --i) glVertex3f(arcOutR[i].x, arcOutR[i].y, arcOutR[i].z);
    glEnd();

    // 3. Horizontal top wrap-around flange (|X| <= 27.55, Z in [-23.0, -14.5], Y in [35.9, 38.85])
    // Built cleanly around the stadium lock track slot (14.8 x 5.90 mm centered at Z = -19.05)!
    std::vector<Vec2> trackXZ = makeStadiumXZ(0.0f, -19.05f, 14.8f, 5.90f, 8);
    auto topBox = [&](float x0, float x1, float z0, float z1) {
        if (x1 <= x0 + 1e-4f || z1 <= z0 + 1e-4f) return;
        std::vector<Vec2> xz = {{x0, z0}, {x1, z0}, {x1, z1}, {x0, z1}};
        drawStadiumCapY(xz, 38.85f, true);
    };
    topBox(-wHalf, wHalf, -16.10f, -14.50f); // front strip
    topBox(-wHalf, wHalf, -23.00f, -22.00f); // rear strip
    topBox(-wHalf, -7.40f, -22.00f, -16.10f);// left strip
    topBox( 7.40f,  wHalf, -22.00f, -16.10f);// right strip
    // Fill tiny corners between rectangular window [-7.4..7.4] x [-22.0..-16.1] and stadium slot
    for (int q = 0; q < 2; ++q) {
        float sx = (q == 0) ? -1.0f : 1.0f;
        for (int s = 0; s < 2; ++s) {
            float sz = (s == 0) ? -1.0f : 1.0f;
            float cx = sx * 4.45f, cz = -19.05f;
            float cornerX = sx * 7.40f, cornerZ = cz + sz * 2.95f;
            glBegin(GL_TRIANGLES);
            glNormal3f(0.0f, 1.0f, 0.0f);
            for (int k = 0; k < 8; ++k) {
                float a0 = (float)M_PI * 0.5f * (float)k / 8.0f;
                float a1 = (float)M_PI * 0.5f * (float)(k + 1) / 8.0f;
                Vec3 c = {cornerX, 38.85f, cornerZ};
                Vec3 p0 = {cx + sx * 2.95f * std::cos(a0), 38.85f, cz + sz * 2.95f * std::sin(a0)};
                Vec3 p1 = {cx + sx * 2.95f * std::cos(a1), 38.85f, cz + sz * 2.95f * std::sin(a1)};
                if (v3Cross(v3Sub(p0, c), v3Sub(p1, c)).y < 0.0f) std::swap(p0, p1);
                glVertex3f(c.x, c.y, c.z); glVertex3f(p0.x, p0.y, p0.z); glVertex3f(p1.x, p1.y, p1.z);
            }
            glEnd();
        }
    }
    // Flange bottom, front wall, side walls
    std::vector<Vec2> flangeOuter = {{-wHalf, -23.0f}, {wHalf, -23.0f}, {wHalf, -14.5f}, {-wHalf, -14.5f}};
    drawStadiumCapY(flangeOuter, 35.9f, false);
    drawStadiumWallsY({{-wHalf, -14.5f}, {wHalf, -14.5f}}, 35.9f, {{-wHalf, -14.5f}, {wHalf, -14.5f}}, 38.85f, false);
    // Side walls at X = +-wHalf
    glBegin(GL_QUADS);
    glNormal3f(-1.0f, 0.0f, 0.0f);
    glVertex3f(-wHalf, 35.9f, -23.0f); glVertex3f(-wHalf, 35.9f, -14.5f);
    glVertex3f(-wHalf, 38.85f, -14.5f); glVertex3f(-wHalf, 38.85f, -23.0f);
    glNormal3f(1.0f, 0.0f, 0.0f);
    glVertex3f(wHalf, 35.9f, -14.5f); glVertex3f(wHalf, 35.9f, -23.0f);
    glVertex3f(wHalf, 38.85f, -23.0f); glVertex3f(wHalf, 38.85f, -14.5f);
    glEnd();

    // Recessed dark lock track bed (Y = 37.75..38.85)
    if (!shadowPass) applyDarkSeamMaterial();
    drawStadiumWallsY(trackXZ, 37.75f, trackXZ, 38.85f, true);
    drawStadiumCapY(trackXZ, 38.16f, true);

    // 4. Child slide thumb button (moves locally along X within [-2.25, +2.25] mm!)
    glPushMatrix();
    glTranslatef(slideOffsetMm, 0.0f, 0.0f);
    drawLockSliderPill(shadowPass);
    glPopMatrix();

    // 5. Integral sculptural bent wings (0, 2, or 4)
    if (type == REAR_PADDLE_2 || type == REAR_PADDLE_4) {
        drawR20Wing(-1.0f, 0, theme, pres.paddlePress[0], shadowPass);
        drawR20Wing( 1.0f, 0, theme, pres.paddlePress[2], shadowPass);
    }
    if (type == REAR_PADDLE_4) {
        drawR20Wing(-1.0f, 1, theme, pres.paddlePress[1], shadowPass);
        drawR20Wing( 1.0f, 1, theme, pres.paddlePress[3], shadowPass);
    }
}

void drawExplodeGuides(float explodeAmount) {
    if (explodeAmount < 0.02f) return;
    glDisable(GL_LIGHTING);
    glEnable(GL_LINE_STIPPLE);
    glLineStipple(2, 0xAAAA);
    glLineWidth(1.3f);
    glColor3f(0.88f, 0.44f, 0.16f);

    glBegin(GL_LINES);
    for (int i = 0; i < 4; ++i) {
        glVertex3f(BAY_CENTERS[i].x, BAY_CENTERS[i].y, 0.0f);
        glVertex3f(BAY_CENTERS[i].x, BAY_CENTERS[i].y, explodeAmount * 42.0f);
    }
    glVertex3f(-14.0f, 23.0f, 0.0f); glVertex3f(-14.0f, 23.0f, explodeAmount * 50.0f);
    glVertex3f( 14.0f, 23.0f, 0.0f); glVertex3f( 14.0f, 23.0f, explodeAmount * 50.0f);
    glVertex3f(-18.0f, 10.5f, Z_REAR_DECK); glVertex3f(-18.0f, 10.5f, Z_REAR_DECK - explodeAmount * REAR_PULL_MAX_MM);
    glVertex3f( 18.0f, 10.5f, Z_REAR_DECK); glVertex3f( 18.0f, 10.5f, Z_REAR_DECK - explodeAmount * REAR_PULL_MAX_MM);
    glEnd();

    glDisable(GL_LINE_STIPPLE);
    glEnable(GL_LIGHTING);
}

} // namespace ModuPlay
