#ifndef MODUPLAY_PARAMS_H
#define MODUPLAY_PARAMS_H

#include <cmath>
#include <cstdio>
#include <vector>
#include <algorithm>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace ModuPlay {

struct Vec2 {
    float x, y;
};

struct Vec3 {
    float x, y, z;
};

inline Vec3 v3Sub(const Vec3& a, const Vec3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 v3Cross(const Vec3& a, const Vec3& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline Vec3 v3Norm(const Vec3& v) {
    float len = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    if (len < 1e-6f) return {0.0f, 0.0f, 1.0f};
    return {v.x / len, v.y / len, v.z / len};
}

// ============================================================================
// Frozen M0 Engineering Parameters (Units: mm, Player Front View: +X right, +Y up, +Z front)
// ============================================================================
constexpr float WORLD_SCALE    = 0.045f; // 160 mm -> 7.2 GL units

constexpr float Z_FRONT         =   0.0f;
constexpr float Z_REAR_DECK     = -29.0f; // R20 center rear planar bridge (tunnel, rear bay, plate)

// Unified R20 Chamfered-Octagonal Front Module Socket (S = 24 mm, c = 5.4 mm)
constexpr float SOCK_HALF           = 12.0f;
constexpr float SOCK_CHAMFER        =  5.4f;
constexpr float SOCK_DEPTH          =  5.15f;
constexpr float SOCK_RIM_BEVEL      =  0.30f;
constexpr float SOCK_THROAT_HALF    = SOCK_HALF - SOCK_RIM_BEVEL;          // 11.70 mm
constexpr float SOCK_THROAT_CHAMFER = SOCK_CHAMFER - 0.15f;                //  5.25 mm
constexpr float CART_GAP            =  0.25f;
constexpr float CART_HALF           = SOCK_THROAT_HALF - CART_GAP;         // 11.45 mm
constexpr float CART_CHAMFER        = SOCK_THROAT_CHAMFER - 0.13f;         //  5.12 mm
constexpr float CART_TOP_Z          =  0.30f;
constexpr float CART_SHOULDER_Z     = -0.05f;
constexpr float CART_BOTTOM_Z       = -4.20f;

// 4 Front Bay Centers (R20 frozen): [0]=Top-Left, [1]=Bottom-Left, [2]=Top-Right, [3]=Bottom-Right
constexpr Vec2 BAY_CENTERS[4] = {
    {-45.7f,  19.7f},
    {-28.8f,  -3.9f},
    { 45.7f,  19.7f},
    { 28.8f,  -3.9f}
};

// Center Trapezoid Bay (OLED / Touchpad, R20 bridge)
constexpr float CTR_Y_TOP      = 36.2f;
constexpr float CTR_Y_BOT      = 10.2f;
constexpr float CTR_HALF_TOP   = 23.5f;
constexpr float CTR_HALF_BOT   = 17.0f;
constexpr float CTR_DEPTH      =  5.0f;
constexpr float CTR_RIM_BEVEL  =  0.40f;
constexpr float CTR_CART_GAP   =  0.30f;
constexpr float CTR_TOP_Z      =  0.35f;
// Side bevel slope angle: atan((23.5-17.0)/(36.2-10.2)) = atan(6.5/26.0) = 14.0362 deg
constexpr float CTR_SLOPE_DEG  = 14.0362f;

// R20 straight front 46.92 deg diagonal fold: |X| = FRONT_FOLD_K + FRONT_FOLD_B * Y
constexpr float FRONT_FOLD_K   = 54.9f;
constexpr float FRONT_FOLD_B   =  0.935f;

// Glowing Amber LED Slit directly below center trapezoid
constexpr float LED_HALF_W     = 13.5f;
constexpr float LED_Y_BOT      =  5.4f;
constexpr float LED_Y_TOP      =  7.0f;

// Flush Home Micro-Bar between LED slit and through-duct
constexpr float HOME_HALF_W    =  5.5f;
constexpr float HOME_Y_BOT     =  0.0f;
constexpr float HOME_Y_TOP     =  2.6f;

// True Through-Duct Air-Gap (R20 duct: pierces Z = 0.0 all the way to Z = -29.0)
constexpr float TUNNEL_Y_TOP    = -11.45f;
constexpr float TUNNEL_Y_BOT    = -15.90f;
constexpr float TUNNEL_HALF_TOP =  10.55f;
constexpr float TUNNEL_HALF_BOT =  12.30f;

// PS5-Style Oblique Flanking Function Keys (Left Capture / Right Menu, R20 keys)
constexpr float FKEY_CX        = 24.85f;
constexpr float FKEY_CY        = 27.95f;
constexpr float FKEY_LEN       = 10.0f;
constexpr float FKEY_WID       =  3.1f;
constexpr float FKEY_PROUD     =  1.25f;

// Detachable Rear Pro Bay (strictly above tunnel!)
constexpr float REAR_PULL_MAX_MM   = 32.0f;
constexpr float REAR_SLIDE_MAX_MM  =  2.25f;

// Staggered-height safe swap elevations (mm, R20 stick peak <= 11.0 mm)
constexpr float STICK_TOP_Z    = 11.5f;
constexpr float SWAP_DZ_LOW    = 20.5f; // clears stick peak + 4.8 mm
constexpr float SWAP_DZ_HIGH   = 41.0f; // clears lower lifted module + 4.8 mm

// Center & rear dual-piece continuous handoff lanes and off-stage staging bounds (mm)
constexpr float CTR_LIFT_OLD_Z      =  26.0f;
constexpr float CTR_LIFT_NEW_Z      =  36.0f;
constexpr float CTR_STAGE_X         = 255.0f;
constexpr float CTR_STAGE_Y         =  14.0f;
constexpr float REAR_LIFT_OLD_Z     =  38.0f;
constexpr float REAR_LIFT_NEW_Z     =  68.0f;
constexpr float REAR_STAGE_X        = 270.0f;
constexpr float REAR_STAGE_Y        =  12.0f;
constexpr float STICK_TILT_MAX_DEG  =  22.0f;
constexpr float PADDLE_FLEX_MAX_DEG =   4.8f;
constexpr float FACE_BTN_TRAVEL_MM  =   1.15f;

// Ground shadow plane Y in mm & canonical world-space studio key light (shared by lighting + planar shadow)
constexpr float GROUND_Y          = -60.0f;
constexpr float KEY_LIGHT_POS[4]  = {-4.2f, 15.0f, 7.8f, 1.0f};

// ============================================================================
// Module & Theme Enums + Three-Layer State Model
// ============================================================================
enum ModuleType {
    MOD_LSTICK = 0,
    MOD_DPAD   = 1,
    MOD_ABXY   = 2,
    MOD_RSTICK = 3
};

enum CenterType {
    CENTER_OLED     = 0,
    CENTER_TOUCHPAD = 1
};

enum RearType {
    REAR_FLUSH    = 0,
    REAR_PADDLE_2 = 1,
    REAR_PADDLE_4 = 2
};

enum ThemeType {
    THEME_AERO_CERAMIC = 0, // v05-A default warm ceramic white + dark titanium + cyber orange
    THEME_STEALTH_DARK = 1  // optional dark anodized graphite + warm titanium + amber
};

enum SwapPhase {
    SWAP_IDLE     = 0,
    SWAP_UNLOCK   = 1,
    SWAP_LIFT     = 2,
    SWAP_TRANSFER = 3,
    SWAP_LOWER    = 4,
    SWAP_LOCK     = 5
};

enum TxKind {
    TX_NONE        = 0,
    TX_FRONT_PAIR  = 1,
    TX_CENTER_SWAP = 2,
    TX_REAR_SWAP   = 3
};

struct Configuration {
    ModuleType slots[4] = {MOD_LSTICK, MOD_DPAD, MOD_ABXY, MOD_RSTICK}; // Xbox Asymmetric default
    CenterType center   = CENTER_OLED;
    RearType   rear     = REAR_PADDLE_4;
    ThemeType  theme    = THEME_AERO_CERAMIC;
};

enum LayoutPreset { LAYOUT_XBOX_ASYM = 0, LAYOUT_PS5_SYM = 1, LAYOUT_CUSTOM = 2 };

inline LayoutPreset classifyFrontLayout(const Configuration& cfg) {
    if (cfg.slots[2] == MOD_ABXY && cfg.slots[3] == MOD_RSTICK) {
        if (cfg.slots[0] == MOD_LSTICK && cfg.slots[1] == MOD_DPAD) return LAYOUT_XBOX_ASYM;
        if (cfg.slots[0] == MOD_DPAD   && cfg.slots[1] == MOD_LSTICK) return LAYOUT_PS5_SYM;
    }
    return LAYOUT_CUSTOM;
}

enum BusyReason { BUSY_NONE = 0, BUSY_SWAP = 1, BUSY_EXPLODED = 2 };

struct SwapTransaction {
    TxKind    kind       = TX_NONE;
    SwapPhase phase      = SWAP_IDLE;
    int       slotA      = 0;
    int       slotB      = 1;
    CenterType nextCenter= CENTER_OLED;
    RearType   nextRear  = REAR_PADDLE_4;
    float     phaseTime  = 0.0f;
    float     exitSign   = 1.0f; // screen edge for the +X lane during transfer
    float     lockSlide  = 0.0f; // 0 = locked, 1 = unlocked
};

struct PresentationState {
    float camYaw         = -22.0f;
    float camPitch       =  14.0f;
    float camDist        =  15.5f;
    float targetYaw      = -22.0f;
    float targetPitch    =  14.0f;
    float targetDist     =  15.5f;
    bool  camLerpActive  = false;

    bool  autoRotate     = false;
    float explodeAmount  = 0.0f;
    float explodeTarget  = 0.0f;

    bool  wireframe      = false;
    bool  showControlNet = false;
    bool  showNormals    = false;
    bool  flatShading    = false;
    bool  showHUD        = true;
    bool  softShadow     = false;

    // Interactive demo feedback
    float stickX[2]      = {0.0f, 0.0f}; // [0]=L-Stick, [1]=R-Stick
    float stickY[2]      = {0.0f, 0.0f};
    float touchU         = 0.0f;         // [-1, 1]
    float touchV         = 0.0f;         // [-1, 1]
    float touchPress     = 0.0f;         // [0, 1]
    float touchRipple    = 0.0f;         // [0, 1]
    float paddlePress[4] = {0, 0, 0, 0};
    float triggerDeg[2]  = {0.0f, 0.0f}; // [0]=LT, [1]=RT (0..16 deg)
    float funcPress[3]   = {0, 0, 0};    // [0]=Capture, [1]=Menu, [2]=Home
    float faceBtnPress   = 0.0f;         // [0, 1] ABXY 'A' physical press + auto-rebound
    float busyNoticeTimer= 0.0f;         // Brief HUD busy feedback countdown (s)
    BusyReason busyReason= BUSY_NONE;
    float captureFlash   = 0.0f;
    float animClock      = 0.0f;

    // Debug/verification overrides (< 0 / < -50 = driven by transaction/explode state)
    float rearPullOverrideMm  = -1.0f;
    float rearSlideOverrideMm = -99.0f;

    // Optional slot selection for M5 free swap
    int   selectedSlot   = -1;
};

// ============================================================================
// Octagon & Convex Polygon SAT Clearance Self-Check
// ============================================================================
inline std::vector<Vec2> makeChamferOctagon(float cx, float cy, float halfSize, float chamfer) {
    float a = halfSize - chamfer;
    float b = halfSize;
    return {
        {cx - a, cy - b}, {cx + a, cy - b},
        {cx + b, cy - a}, {cx + b, cy + a},
        {cx + a, cy + b}, {cx - a, cy + b},
        {cx - b, cy + a}, {cx - b, cy - a}
    };
}

inline std::vector<Vec2> makeRotatedRect(float cx, float cy, float w, float h, float deg) {
    float rad = deg * (float)M_PI / 180.0f;
    float cs = std::cos(rad), sn = std::sin(rad);
    float hw = w * 0.5f, hh = h * 0.5f;
    Vec2 local[4] = {{-hw, -hh}, {hw, -hh}, {hw, hh}, {-hw, hh}};
    std::vector<Vec2> out;
    out.reserve(4);
    for (int i = 0; i < 4; ++i) {
        out.push_back({cx + local[i].x * cs - local[i].y * sn,
                       cy + local[i].x * sn + local[i].y * cs});
    }
    return out;
}

// Returns signed separation distance between two convex 2D polygons (>0 = separated, <=0 = overlapping)
inline float satConvexDistance(const std::vector<Vec2>& A, const std::vector<Vec2>& B) {
    float maxSep = -1e9f;
    auto testAxes = [&](const std::vector<Vec2>& P) {
        size_t n = P.size();
        for (size_t i = 0; i < n; ++i) {
            Vec2 e = {P[(i + 1) % n].x - P[i].x, P[(i + 1) % n].y - P[i].y};
            float len = std::sqrt(e.x * e.x + e.y * e.y);
            if (len < 1e-6f) continue;
            Vec2 ax = {-e.y / len, e.x / len};
            float minA = 1e9f, maxA = -1e9f, minB = 1e9f, maxB = -1e9f;
            for (const auto& p : A) {
                float d = p.x * ax.x + p.y * ax.y;
                if (d < minA) minA = d;
                if (d > maxA) maxA = d;
            }
            for (const auto& p : B) {
                float d = p.x * ax.x + p.y * ax.y;
                if (d < minB) minB = d;
                if (d > maxB) maxB = d;
            }
            float sep = std::max(minB - maxA, minA - maxB);
            if (sep > maxSep) maxSep = sep;
        }
    };
    testAxes(A);
    testAxes(B);
    return maxSep;
}

inline bool runGeometryClearanceAudit(bool verbose = true) {
    std::vector<Vec2> bays[4];
    for (int i = 0; i < 4; ++i) {
        bays[i] = makeChamferOctagon(BAY_CENTERS[i].x, BAY_CENTERS[i].y, SOCK_HALF, SOCK_CHAMFER);
    }
    std::vector<Vec2> ctr = {
        {-CTR_HALF_BOT, CTR_Y_BOT}, {CTR_HALF_BOT, CTR_Y_BOT},
        { CTR_HALF_TOP, CTR_Y_TOP}, {-CTR_HALF_TOP, CTR_Y_TOP}
    };
    std::vector<Vec2> tunnel = {
        {-TUNNEL_HALF_BOT, TUNNEL_Y_BOT}, {TUNNEL_HALF_BOT, TUNNEL_Y_BOT},
        { TUNNEL_HALF_TOP, TUNNEL_Y_TOP}, {-TUNNEL_HALF_TOP, TUNNEL_Y_TOP}
    };
    std::vector<Vec2> fkeyL = makeRotatedRect(-FKEY_CX, FKEY_CY, FKEY_WID, FKEY_LEN,  CTR_SLOPE_DEG);
    std::vector<Vec2> fkeyR = makeRotatedRect( FKEY_CX, FKEY_CY, FKEY_WID, FKEY_LEN, -CTR_SLOPE_DEG);

    // Minimum signed distance from a polygon to the core side of R20 diagonal fold: |X| = K + B*Y
    auto minDistToDiagFold = [](const std::vector<Vec2>& poly, float sideSign) {
        float norm = std::sqrt(1.0f + FRONT_FOLD_B * FRONT_FOLD_B);
        float minD = 1e9f;
        for (const auto& p : poly) {
            float d = (FRONT_FOLD_K + FRONT_FOLD_B * p.y - sideSign * p.x) / norm;
            if (d < minD) minD = d;
        }
        return minD;
    };

    struct PairCheck { const char* name; float sep; float minReq; };
    PairCheck checks[] = {
        {"Bay0 (TL) <-> Bay1 (BL)",      satConvexDistance(bays[0], bays[1]), 2.0f},
        {"Bay2 (TR) <-> Bay3 (BR)",      satConvexDistance(bays[2], bays[3]), 2.0f},
        {"Bay1 (BL) <-> Duct",           satConvexDistance(bays[1], tunnel),  2.0f},
        {"Bay3 (BR) <-> Duct",           satConvexDistance(bays[3], tunnel),  2.0f},
        {"FuncKey-L <-> CenterBay",      satConvexDistance(fkeyL, ctr),       1.5f},
        {"FuncKey-L <-> Bay0 (TL)",      satConvexDistance(fkeyL, bays[0]),   1.5f},
        {"FuncKey-L <-> Bay1 (BL)",      satConvexDistance(fkeyL, bays[1]),   1.5f},
        {"FuncKey-R <-> CenterBay",      satConvexDistance(fkeyR, ctr),       1.5f},
        {"FuncKey-R <-> Bay2 (TR)",      satConvexDistance(fkeyR, bays[2]),   1.5f},
        {"FuncKey-R <-> Bay3 (BR)",      satConvexDistance(fkeyR, bays[3]),   1.5f},
        {"Bay0 (TL) <-> DiagFold-L",     minDistToDiagFold(bays[0], -1.0f),   2.0f},
        {"Bay1 (BL) <-> DiagFold-L",     minDistToDiagFold(bays[1], -1.0f),   2.0f},
        {"Bay2 (TR) <-> DiagFold-R",     minDistToDiagFold(bays[2],  1.0f),   2.0f},
        {"Bay3 (BR) <-> DiagFold-R",     minDistToDiagFold(bays[3],  1.0f),   2.0f}
    };

    bool allOk = true;
    if (verbose) std::printf("[SAT Geometry Clearance Audit]\n");
    for (const auto& c : checks) {
        bool ok = c.sep >= c.minReq;
        if (!ok) allOk = false;
        if (verbose) {
            std::printf("  %-26s : %5.2f mm (min %.1f mm) -> %s\n",
                        c.name, c.sep, c.minReq, ok ? "PASS" : "FAIL");
        }
    }
    return allOk;
}

} // namespace ModuPlay

#endif // MODUPLAY_PARAMS_H
