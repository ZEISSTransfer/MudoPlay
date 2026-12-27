#include <windows.h>
#include <GL/glut.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <algorithm>
#include <vector>

using std::vector;
const double PI = acos(-1.0);

int windowWidth = 1280, windowHeight = 720;
bool hasStencil = false;
int shadowSamples = 1;
int lastX, lastY;
bool dragging = false;

void initGL();
void display();
void reshape(int width, int height);
void keyboard(unsigned char key, int x, int y);
void specialKey(int key, int x, int y);
void mouse(int button, int state, int x, int y);
void drag(int x, int y);
void timer(int value);

int main(int argc, char** argv) {
    glutInit(&argc, argv);
    unsigned mode = GLUT_DOUBLE | GLUT_RGB | GLUT_DEPTH | GLUT_STENCIL;
#if defined(GLUT_MULTISAMPLE) && defined(GLUT_DISPLAY_MODE_POSSIBLE)
    glutInitDisplayMode(mode | GLUT_MULTISAMPLE);
    if (glutGet(GLUT_DISPLAY_MODE_POSSIBLE)) mode |= GLUT_MULTISAMPLE;
#endif
    glutInitDisplayMode(mode);
    glutInitWindowSize(windowWidth, windowHeight);
    glutCreateWindow("ModuPlay - Modular Game Controller");
    initGL();

    glutDisplayFunc(display);
    glutReshapeFunc(reshape);
    glutKeyboardFunc(keyboard);
    glutSpecialFunc(specialKey);
    glutMouseFunc(mouse);
    glutMotionFunc(drag);
    glutTimerFunc(16, timer, 0);
    glutMainLoop();
    return 0;
}

void initLighting();
void initTextures();
void buildShell();

GLUquadric* quadric;

void releaseQuadric() {
    gluDeleteQuadric(quadric);
}

void initGL() {
    quadric = gluNewQuadric();
    atexit(releaseQuadric);
    GLint bits = 0;
    glGetIntegerv(GL_STENCIL_BITS, &bits);
    hasStencil = bits > 0;
    shadowSamples = hasStencil ? std::min(bits, 8) : 1;
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glPolygonOffset(-2.5f, -2.5f);
    initLighting();
    initTextures();
    buildShell();
}

struct Vec2 {
    float x, y;
};

struct Vec3 {
    float x, y, z;
};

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

struct Configuration {
    ModuleType slots[4] = {MOD_LSTICK, MOD_DPAD, MOD_ABXY, MOD_RSTICK};
    CenterType center   = CENTER_OLED;
    RearType   rear     = REAR_PADDLE_4;
};

struct Feedback {
    float clock = 0.0f;
    float pulse = 0.0f;
    float press() const { return sin(float(PI) * pulse); }
};

constexpr float FOV_Y = 34.0f, TARGET_Y = -0.15f;
constexpr float MODEL_LIFT = 0.28f, MODEL_TILT = -10.0f;
constexpr float FRONT_YAW = -22.0f, REAR_YAW = 152.0f;
constexpr float VIEW_PITCH = 14.0f;
const float RAD = float(PI) / 180.0f;

enum class Swap { None, Left, Center, Rear };

struct Scene {
    Configuration parts;
    Feedback input;
    float yaw = FRONT_YAW, pitch = VIEW_PITCH;
    bool guide = true;
    bool exploded = false;
    float spread = 0.0f;
    Swap swap = Swap::None;
    float elapsed = 0.0f;
    float startYaw = FRONT_YAW, startPitch = VIEW_PITCH;
    float targetYaw = FRONT_YAW;
    float transferTime = 0, endTime = 0;
} scene;

float aspect() { return float(windowWidth) / windowHeight; }
float distanceToModel() {
    return (14.85f + 3.6f * scene.spread) * fmaxf(1.0f, 1.23f / aspect());
}

constexpr float WORLD_SCALE = 4.5f / 100.0f;
constexpr float GROUND_Y = -60.0f;
const GLfloat KEY_LIGHT_POSITION[] = {-4.2f, 15.0f, 7.8f, 1.0f};
const GLfloat FILL_LIGHT_POSITION[] = {9.5f, 0.2f, 9.5f, 0.0f};
const GLfloat RIM_LIGHT_POSITION[] = {5.5f, 8.5f, -11.5f, 0.0f};

struct Pose {
    float separation, slide, progress;
    Vec3 front[4], outgoing, incoming;
};

Pose controllerPose();
void drawBackground();
void drawGroundAndShadow(const Pose& pose, float eyeY);
void drawController(const Pose& pose, bool shadow);
void drawKeyboardGuide();

float setupCamera() {
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    if (scene.guide) glTranslatef(0, 6.5f / 100.0f, 0);
    gluPerspective(FOV_Y, aspect(), 0.5, 160.0);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();

    float yaw = scene.yaw * RAD, pitch = scene.pitch * RAD;
    float distance = distanceToModel();
    float radius = distance * cos(pitch);
    float eyeY = TARGET_Y + distance * sin(pitch);
    constexpr float centerZ = -0.65f;
    gluLookAt(radius * sin(yaw), eyeY, centerZ + radius * cos(yaw),
              0, TARGET_Y, centerZ, 0, 1, 0);
    return eyeY;
}

void display() {
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    drawBackground();
    float eyeY = setupCamera();
    glLightfv(GL_LIGHT0, GL_POSITION, KEY_LIGHT_POSITION);
    glLightfv(GL_LIGHT1, GL_POSITION, FILL_LIGHT_POSITION);
    glLightfv(GL_LIGHT2, GL_POSITION, RIM_LIGHT_POSITION);

    const Pose pose = controllerPose();
    glEnable(GL_CULL_FACE);
    drawGroundAndShadow(pose, eyeY);
    drawController(pose, false);
    drawKeyboardGuide();
    glutSwapBuffers();
}

void reshape(int w, int h) {
    windowWidth = w > 0 ? w : 1;
    windowHeight = h > 0 ? h : 1;
    glViewport(0, 0, windowWidth, windowHeight);
}

float limitValue(float x, float low, float high) {
    return fmaxf(low, fminf(high, x));
}

static inline float smoothStep(float x) {
    x = limitValue(x, 0, 1);
    return x * x * (3.0f - 2.0f * x);
}

constexpr float TURN_TIME = 0.55f, UNLOCK_TIME = 0.28f, LIFT_TIME = 0.38f;
constexpr float TRANSFER_START_TIME = UNLOCK_TIME + LIFT_TIME;

void startSwap(Swap action) {
    scene.input.pulse = 0;
    scene.swap = action;
    scene.transferTime = action == Swap::Left ? 0.55f : 0.85f;
    scene.endTime = 2 * TRANSFER_START_TIME + scene.transferTime;
    scene.targetYaw = action == Swap::Rear ? REAR_YAW : FRONT_YAW;
    scene.startYaw = scene.targetYaw + remainder(scene.yaw - scene.targetYaw, 360.0f);
    scene.startPitch = scene.pitch;
    bool turn = fabs(scene.startYaw - scene.targetYaw) > 1 || fabs(scene.pitch - VIEW_PITCH) > 1;
    scene.elapsed = turn ? -TURN_TIME : 0;
}

void keyboard(unsigned char key, int, int) {
    if (key >= 'A' && key <= 'Z') key += 'a' - 'A';
    if (key == 27) exit(0);
    if (key == 'r') scene = Scene{};
    if (key == 'h') scene.guide = !scene.guide;
    if (scene.swap != Swap::None) return;
    if (key == 'e') {
        scene.input.pulse = 0;
        scene.exploded = !scene.exploded;
        return;
    }
    if (scene.exploded || scene.spread > 0) return;
    switch (key) {
        case '1': startSwap(Swap::Left); break;
        case '2': startSwap(Swap::Center); break;
        case '3': startSwap(Swap::Rear); break;
        case ' ': scene.input.pulse = 1; break;
    }
}

void orbit(float dx, float dy) {
    if (scene.swap != Swap::None) return;
    scene.yaw = remainder(scene.yaw + dx, 360.0f);
    scene.pitch = limitValue(scene.pitch + dy, -45.0f, 72.0f);
}

void specialKey(int key, int, int) {
    switch (key) {
        case GLUT_KEY_LEFT:  orbit(-8, 0); break;
        case GLUT_KEY_RIGHT: orbit( 8, 0); break;
        case GLUT_KEY_UP:    orbit(0,  5); break;
        case GLUT_KEY_DOWN:  orbit(0, -5); break;
    }
}

void mouse(int button, int state, int x, int y) {
    if (button != GLUT_LEFT_BUTTON) return;
    dragging = state == GLUT_DOWN;
    lastX = x;
    lastY = y;
}

void drag(int x, int y) {
    if (dragging) orbit((x - lastX) * 0.45f, (y - lastY) * 0.35f);
    lastX = x;
    lastY = y;
}

CenterType nextCenterModule() {
    return scene.parts.center == CENTER_OLED ? CENTER_TOUCHPAD : CENTER_OLED;
}

RearType nextRearPlate() {
    return RearType((scene.parts.rear + 1) % 3);
}

void finishSwap() {
    Configuration& parts = scene.parts;
    switch (scene.swap) {
        case Swap::Left:   std::swap(parts.slots[0], parts.slots[1]); break;
        case Swap::Center: parts.center = nextCenterModule(); break;
        case Swap::Rear:   parts.rear = nextRearPlate(); break;
        case Swap::None:   break;
    }
    scene.swap = Swap::None;
}

void updateAnimation(float dt) {
    scene.input.clock += dt;
    scene.input.pulse = fmaxf(0.0f, scene.input.pulse - dt / 0.75f);
    float step = (scene.exploded ? dt : -dt) / 0.8f;
    scene.spread = limitValue(scene.spread + step, 0.0f, 1.0f);
    if (scene.swap == Swap::None) return;

    scene.elapsed += dt;
    float t = smoothStep(1.0f + scene.elapsed / TURN_TIME);
    scene.yaw = scene.startYaw + (scene.targetYaw - scene.startYaw) * t;
    scene.pitch = scene.startPitch + (VIEW_PITCH - scene.startPitch) * t;
    if (scene.elapsed >= scene.endTime) finishSwap();
}

void timer(int) {
    static int last = glutGet(GLUT_ELAPSED_TIME);
    int now = glutGet(GLUT_ELAPSED_TIME);
    float seconds = (now - last) / 1000.0f;
    updateAnimation(limitValue(seconds, 0.0f, 0.05f));
    last = now;
    glutPostRedisplay();
    glutTimerFunc(16, timer, 0);
}

constexpr Vec2 BAY_CENTERS[4] = {
    {-45.7f,  19.7f},
    {-28.8f,  -3.9f},
    { 45.7f,  19.7f},
    { 28.8f,  -3.9f}
};

constexpr float REAR_PULL_MM   = 32.0f;
constexpr float REAR_SLIDE_MAX_MM  =  2.25f;

constexpr float LOW_LIFT_MM    = 20.5f;
constexpr float HIGH_LIFT_MM   = 41.0f;

constexpr float CTR_LIFT_OLD_Z      =  26.0f;
constexpr float CTR_LIFT_NEW_Z      =  36.0f;
constexpr float REAR_LIFT_OLD_Z     =  38.0f;
constexpr float REAR_LIFT_NEW_Z     =  68.0f;

void drawShell(bool shadow);
void drawFrontModule(ModuleType type, const Feedback& input, bool shadow);
void drawCenterModule(CenterType type, const Feedback& input, bool shadow);
void drawRearModule(RearType type, const Feedback& input, float slideOffsetMm, bool shadow);

Vec3 replacementPose(bool incoming, float travel, float lift) {
    bool rear = scene.swap == Swap::Rear;
    float side = incoming ? 1.0f : -1.0f;
    float height = rear ? (incoming ? REAR_LIFT_NEW_Z : REAR_LIFT_OLD_Z)
                        : (incoming ? CTR_LIFT_NEW_Z : CTR_LIFT_OLD_Z);
    float z = (rear ? -height : height) * lift;
    float extra = fmaxf(0.0f, travel - 145.0f);
    float edge = rear ? -side : side;
    float depth = -edge * extra * sin(scene.yaw * RAD);
    return {side * (travel - extra) + edge * extra * cos(scene.yaw * RAD),
            depth * sin(MODEL_TILT * RAD), z + depth * cos(MODEL_TILT * RAD)};
}

Pose controllerPose() {
    Pose pose = {};
    pose.separation = smoothStep((scene.spread - 0.25f) / 0.75f);
    float latch = smoothStep(scene.spread / 0.25f);
    float lift = 0;
    if (scene.swap != Swap::None) {
        float edgeTime = fminf(scene.elapsed, scene.endTime - scene.elapsed);
        latch = smoothStep(edgeTime / UNLOCK_TIME);
        lift = smoothStep((edgeTime - UNLOCK_TIME) / LIFT_TIME);
        pose.progress = smoothStep((scene.elapsed - TRANSFER_START_TIME) / scene.transferTime);
    }
    pose.slide = latch * REAR_SLIDE_MAX_MM;

    for (int i = 0; i < 4; ++i) {
        Vec2 p = BAY_CENTERS[i];
        float z = 42.0f * pose.separation;
        if (scene.swap == Swap::Left && i < 2) {
            Vec2 other = BAY_CENTERS[1 - i];
            p.x += (other.x - p.x) * pose.progress;
            p.y += (other.y - p.y) * pose.progress;
            z = (i == 0 ? LOW_LIFT_MM : HIGH_LIFT_MM) * lift;
        }
        pose.front[i] = {p.x, p.y, z};
    }
    if (scene.swap == Swap::Center || scene.swap == Swap::Rear) {
        float halfWidth = distanceToModel() * tan(FOV_Y * RAD / 2) * aspect() / WORLD_SCALE;
        float travel = halfWidth * 1.35f + 110.0f;
        pose.outgoing = replacementPose(false, travel * pose.progress, lift);
        pose.incoming = replacementPose(true, travel * (1.0f - pose.progress), lift);
    }
    return pose;
}

void drawReplaceableModule(Swap bay, const Pose& pose, bool shadow) {
    const Configuration& parts = scene.parts;
    bool active = scene.swap == bay;
    bool center = bay == Swap::Center;
    for (bool incoming : {false, true}) {
        if (incoming && (!active || pose.progress == 0)) continue;
        if (!incoming && active && pose.progress == 1) continue;
        Vec3 p = {0, 0, pose.separation * (center ? 50.0f : -REAR_PULL_MM)};
        if (active) p = incoming ? pose.incoming : pose.outgoing;
        glPushMatrix();
        glTranslatef(p.x, p.y, p.z);
        if (center)
            drawCenterModule(incoming ? nextCenterModule() : parts.center, scene.input, shadow);
        else
            drawRearModule(incoming ? nextRearPlate() : parts.rear, scene.input, pose.slide, shadow);
        glPopMatrix();
    }
}

void drawController(const Pose& pose, bool shadow) {
    glPushMatrix();
    glTranslatef(0, MODEL_LIFT + 0.55f * pose.separation, 0);
    glRotatef(MODEL_TILT, 1, 0, 0);
    glScalef(WORLD_SCALE, WORLD_SCALE, WORLD_SCALE);
    drawShell(shadow);
    for (int i = 0; i < 4; ++i) {
        Vec3 p = pose.front[i];
        glPushMatrix();
        glTranslatef(p.x, p.y, p.z);
        drawFrontModule(scene.parts.slots[i], scene.input, shadow);
        glPopMatrix();
    }
    drawReplaceableModule(Swap::Center, pose, shadow);
    drawReplaceableModule(Swap::Rear, pose, shadow);
    glPopMatrix();
}

GLuint gripDiamond, oledBase, sphereMetal;

static GLuint uploadMipmapRGB(int w, int h, const unsigned char rgb[], GLint wrapMode) {
    GLuint id = 0;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrapMode);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrapMode);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    gluBuild2DMipmaps(GL_TEXTURE_2D, GL_RGB, w, h, GL_RGB, GL_UNSIGNED_BYTE, rgb);
    glBindTexture(GL_TEXTURE_2D, 0);
    return id;
}

static void makeGripTexture(unsigned char img[]) {
    const int W = 256, H = 256;
    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) {
            int u = (x + y) & 15;
            int v = (x - y + 256) & 15;
            float du = fabs((float)u - 7.5f) / 7.5f;
            float dv = fabs((float)v - 7.5f) / 7.5f;
            float ridge = fmaxf(du, dv);
            float sm = smoothStep((ridge - 0.62f) / 0.34f);
            float shade = 0.99f - 0.11f * sm - 0.03f * ridge;
            unsigned char c = (unsigned char)limitValue(shade * 255.0f, 0.0f, 255.0f);
            int idx = (y * W + x) * 3;
            img[idx + 0] = c;
            img[idx + 1] = c;
            img[idx + 2] = c;
        }
    }
    gripDiamond = uploadMipmapRGB(W, H, img, GL_REPEAT);
}

static void makeOLEDTexture(unsigned char img[]) {
    const int W = 512, H = 256;
    for (int y = 0; y < H; ++y) {
        float ny = (float)y / H;
        float base = 20.0f + 8.0f * ny;
        float glow = exp(-fabs(y - 12.0f) / 26.0f);
        for (int x = 0; x < W; ++x) {
            float nx = (float)x / W;
            float d = (nx * 0.75f + (1.0f - ny) * 0.65f - 0.38f) / 0.22f;
            float sheen = 18.0f * exp(-d * d) + 14.0f * fmaxf(0.0f, ny - 0.55f);
            bool border = x < 10 || x >= W - 10 || y < 10 || y >= H - 10;
            int idx = (y * W + x) * 3;
            img[idx]     = border ? 10 : (unsigned char)(base + 70 * glow + 0.92f * sheen);
            img[idx + 1] = border ? 11 : (unsigned char)(base + 2 + 30 * glow + 0.96f * sheen);
            img[idx + 2] = border ? 13 : (unsigned char)(base + 6 + 7 * glow + 1.05f * sheen);
        }
    }
    oledBase = uploadMipmapRGB(W, H, img, GL_CLAMP);
}

static void makeMetalTexture(unsigned char img[]) {
    const int W = 256, H = 256;
    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) {
            float nx = ((float)x / (W - 1)) * 2.0f - 1.0f;
            float ny = ((float)y / (H - 1)) * 2.0f - 1.0f;
            float r2 = nx * nx + ny * ny;
            float base  = 0.78f + 0.13f * ny;
            float band1 = exp(-((ny - 0.44f) * (ny - 0.44f) * 10.0f + nx * nx * 1.2f)) * 0.22f;
            float diagonal = (nx - ny) * 0.7f + 0.35f;
            float band2 = exp(-(diagonal * diagonal * 12.0f)) * 0.10f;
            float brush = 0.02f * sin((float)y * 1.45f);
            float v = limitValue(base + band1 + band2 + brush - 0.06f * fminf(1.0f, r2), 0.66f, 0.99f);
            int idx = (y * W + x) * 3;
            img[idx + 0] = (unsigned char)(v * 244.0f);
            img[idx + 1] = (unsigned char)(v * 246.0f);
            img[idx + 2] = (unsigned char)(v * 250.0f);
        }
    }
    sphereMetal = uploadMipmapRGB(W, H, img, GL_CLAMP);
}

void initTextures() {
    static unsigned char img[512 * 256 * 3];
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexGeni(GL_S, GL_TEXTURE_GEN_MODE, GL_SPHERE_MAP);
    glTexGeni(GL_T, GL_TEXTURE_GEN_MODE, GL_SPHERE_MAP);
    makeGripTexture(img);
    makeOLEDTexture(img);
    makeMetalTexture(img);
}

void initLighting() {
    const GLfloat globalAmbient[] = {0.20f, 0.20f, 0.21f, 1};
    const GLfloat ambient[3][4] = {
        {0.08f, 0.08f, 0.08f, 1},
        {0.04f, 0.05f, 0.05f, 1},
        {0.05f, 0.05f, 0.06f, 1}
    };
    const GLfloat diffuse[3][4] = {
        {0.73f, 0.74f, 0.76f, 1},
        {0.44f, 0.46f, 0.50f, 1},
        {0.68f, 0.68f * 0.99f, 0.68f * 0.97f, 1}
    };
    const GLfloat specular[3][4] = {
        {0.42f, 0.41f, 0.39f, 1},
        {0.22f, 0.23f, 0.25f, 1},
        {0.52f, 0.52f, 0.54f, 1}
    };

    glEnable(GL_LIGHTING);
    glEnable(GL_NORMALIZE);
    glLightModeli(GL_LIGHT_MODEL_LOCAL_VIEWER, GL_TRUE);
    glLightModelfv(GL_LIGHT_MODEL_AMBIENT, globalAmbient);
    for (int i = 0; i < 3; ++i) {
        GLenum light = GL_LIGHT0 + i;
        glEnable(light);
        glLightfv(light, GL_AMBIENT, ambient[i]);
        glLightfv(light, GL_DIFFUSE, diffuse[i]);
        glLightfv(light, GL_SPECULAR, specular[i]);
    }
}

struct Material {
    GLfloat ambient[4], diffuse[4], specular[4];
    GLfloat shininess;
};

const Material CERAMIC       = {{0.38f, 0.37f, 0.35f, 1}, {0.89f, 0.88f, 0.84f, 1}, {0.27f, 0.27f, 0.25f, 1}, 24.0f};
const Material CERAMIC_BEVEL = {{0.36f, 0.35f, 0.34f, 1}, {0.91f, 0.89f, 0.85f, 1}, {0.42f, 0.41f, 0.39f, 1}, 42.0f};
const Material TITANIUM      = {{0.18f, 0.19f, 0.20f, 1}, {0.44f, 0.45f, 0.47f, 1}, {0.30f, 0.30f, 0.32f, 1}, 28.0f};
const Material DARK_SEAM     = {{0.09f, 0.09f, 0.10f, 1}, {0.19f, 0.20f, 0.21f, 1}, {0.14f, 0.14f, 0.15f, 1}, 18.0f};
const Material SOCKET_FLOOR  = {{0.11f, 0.12f, 0.13f, 1}, {0.23f, 0.24f, 0.26f, 1}, {0.20f, 0.20f, 0.22f, 1}, 26.0f};
const Material RUBBER        = {{0.10f, 0.10f, 0.11f, 1}, {0.23f, 0.24f, 0.25f, 1}, {0.16f, 0.16f, 0.17f, 1}, 18.0f};
const Material METAL_ACCENT  = {{0.44f, 0.45f, 0.47f, 1}, {0.86f, 0.87f, 0.89f, 1}, {0.88f, 0.89f, 0.91f, 1}, 64.0f};
const Material GOLD_CONTACT  = {{0.30f, 0.22f, 0.07f, 1}, {0.84f, 0.64f, 0.22f, 1}, {0.92f, 0.80f, 0.46f, 1}, 88.0f};
const Material ORANGE_ACCENT = {{0.34f, 0.13f, 0.04f, 1}, {0.94f, 0.38f, 0.11f, 1}, {0.34f, 0.24f, 0.18f, 1}, 32.0f};
const Material BUTTON_CAP    = {{0.11f, 0.12f, 0.13f, 1}, {0.25f, 0.26f, 0.28f, 1}, {0.34f, 0.34f, 0.36f, 1}, 38.0f};

void setMaterial(const Material& mat) {
    glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT, mat.ambient);
    glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, mat.diffuse);
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, mat.specular);
    glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, mat.shininess);
}

void beginTexturedSurface(GLuint texId, GLenum envMode) {
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, texId);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, envMode);
}

void endTexturedSurface() {
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glBindTexture(GL_TEXTURE_2D, 0);
    glDisable(GL_TEXTURE_2D);
}

void beginMetalReflection() {
    setMaterial(METAL_ACCENT);
    beginTexturedSurface(sphereMetal, GL_MODULATE);
    glEnable(GL_TEXTURE_GEN_S);
    glEnable(GL_TEXTURE_GEN_T);
}

void endMetalReflection() {
    glDisable(GL_TEXTURE_GEN_S);
    glDisable(GL_TEXTURE_GEN_T);
    endTexturedSurface();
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

void drawBackground() {
    beginHUD(windowWidth, windowHeight);
    const int steps = 24;
    for (int row = 0; row < steps; ++row) {
        glBegin(GL_QUAD_STRIP);
        for (int i = 0; i <= steps; ++i) {
            for (int j = row; j <= row + 1; ++j) {
                float u = (float)i / steps, v = (float)j / steps;
                float x = u - 0.26f, y = v - 0.56f;
                float light = 0.76f + 0.21f * exp(-3.1f * x * x - 2.6f * y * y);
                light += (0.95f - light) * smoothStep((0.42f - v) / 0.31f);
                glColor3f(light - 0.01f, light, light + 0.01f);
                glVertex2f(u * windowWidth, v * windowHeight);
            }
        }
        glEnd();
    }
    endHUD();
}

void drawGround() {
    const float y = GROUND_Y * WORLD_SCALE;
    const float radius = 18.0f;
    const int segments = 48;
    glBegin(GL_TRIANGLE_FAN);
    glColor4f(0.74f, 0.76f, 0.79f, 0.30f);
    glVertex3f(0, y, 0);
    glColor4f(0.88f, 0.89f, 0.90f, 0);
    for (int i = segments; i >= 0; --i) {
        float angle = i * 2.0f * (float)PI / segments;
        glVertex3f(radius * cos(angle), y, radius * sin(angle));
    }
    glEnd();
}

void buildPlanarShadowMatrix(GLfloat out[16], const GLfloat plane[4], const GLfloat light[4]) {
    GLfloat dot = plane[0]*light[0] + plane[1]*light[1] + plane[2]*light[2] + plane[3]*light[3];

    for (int col = 0; col < 4; ++col)
        for (int row = 0; row < 4; ++row)
            out[4 * col + row] = (row == col ? dot : 0.0f) - light[row] * plane[col];
}

void drawShadow(const Pose& pose) {
    const GLfloat plane[] = {0, 1, 0, -GROUND_Y * WORLD_SCALE};
    glDepthMask(GL_FALSE);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glDisable(GL_CULL_FACE);
    glStencilOp(GL_KEEP, GL_KEEP, GL_ZERO);
    glColor4f(0.09f, 0.10f, 0.13f, hasStencil ? 0.22f / shadowSamples : 0.03f);

    for (int i = 0; i < shadowSamples; ++i) {
        float angle = (float)PI * 2 * i / shadowSamples;
        float spread = shadowSamples > 1 ? (i % 2 ? 0.53f : 0.27f) : 0;
        GLfloat light[] = {KEY_LIGHT_POSITION[0] + spread * cos(angle), KEY_LIGHT_POSITION[1],
                           KEY_LIGHT_POSITION[2] + spread * sin(angle), 1};
        GLfloat projection[16];
        buildPlanarShadowMatrix(projection, plane, light);
        glStencilMask(1 << i);
        glStencilFunc(GL_EQUAL, 0xFF, 1 << i);
        glPushMatrix();
        glMultMatrixf(projection);
        drawController(pose, true);
        glPopMatrix();
    }
    glStencilMask(0xFF);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glDepthMask(GL_TRUE);
    glEnable(GL_CULL_FACE);
}

void drawGroundAndShadow(const Pose& pose, float eyeY) {
    bool showShadow = eyeY > GROUND_Y * WORLD_SCALE + 0.02f;
    glDisable(GL_LIGHTING);
    glEnable(GL_BLEND);
    if (showShadow && hasStencil) {
        glEnable(GL_STENCIL_TEST);
        glStencilFunc(GL_ALWAYS, 0xFF, 0xFF);
        glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
    }
    drawGround();
    if (showShadow) drawShadow(pose);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_BLEND);
    glEnable(GL_LIGHTING);
}

void drawBitmapText(float x, float y, void* font, const char* text) {
    glRasterPos2f(x, y);
    for (const char* p = text; *p; ++p) glutBitmapCharacter(font, *p);
}

void drawBitmapRight(float rightX, float y, void* font, const char* text) {
    drawBitmapText(rightX - glutBitmapLength(font, (const unsigned char*)text), y, font, text);
}

float drawStrokeTextBold(float x, float y, float scale, const char* text) {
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

void drawKeyboardGuide() {
    if (!scene.guide) return;
    beginHUD(windowWidth, windowHeight);
    bool small = windowWidth < 960 || windowHeight < 600;
    float pad = small ? 18 : 40;
    float top = windowHeight - pad;
    void* font = small ? GLUT_BITMAP_HELVETICA_12 : GLUT_BITMAP_HELVETICA_18;
    const float ink[] = {0.11f, 0.12f, 0.14f};
    const float muted[] = {0.29f, 0.31f, 0.34f};

    glColor3fv(ink);
    drawStrokeTextBold(pad, top - (small ? 21 : 32), small ? 0.19f : 0.30f, "MODUPLAY");
    glColor3fv(muted);
    drawBitmapText(pad, top - (small ? 39 : 59), font, "Modular Game Controller");

    const Configuration& parts = scene.parts;
    bool oled = parts.center == CENTER_OLED;
    if (windowWidth >= 400) {
        char status[48];
        snprintf(status, sizeof(status), "%s   /   %d paddles", oled ? "OLED" : "Touchpad", 2 * parts.rear);
        glColor3fv(ink);
        drawBitmapRight(windowWidth - pad, top - (small ? 18 : 28), font,
                        parts.slots[0] == MOD_LSTICK ? "Offset sticks" : "Aligned sticks");
        glColor3fv(muted);
        drawBitmapRight(windowWidth - pad, top - (small ? 39 : 59), font, status);
    }

    float bar = small ? 68 : 96;
    glEnable(GL_BLEND);
    glBegin(GL_QUAD_STRIP);
    for (int i = 0; i <= 12; ++i) {
        float t = i / 12.0f;
        float y = bar * (0.85f + 0.72f * t);
        glColor4f(0.94f, 0.95f, 0.96f, 1 - smoothStep(t));
        glVertex2f(0, i == 0 ? 0 : y);
        glVertex2f(windowWidth, i == 0 ? 0 : y);
    }
    glEnd();
    glDisable(GL_BLEND);
    glColor3f(0.74f, 0.76f, 0.78f);
    glRectf(pad, bar, windowWidth - pad, bar + 1);
    bool compact = windowWidth < 1100;
    bool narrow = windowWidth < 600;
    const char* notice = nullptr;
    if (scene.swap != Swap::None)
        notice = scene.elapsed < 0 ? "Turning to the module..." : "Swapping modules...";
    else if (scene.exploded || scene.spread > 0)
        notice = scene.exploded ? "E   Reassemble" : "Reassembling...";
    if (notice) {
        glColor3fv(ink);
        drawBitmapText(pad, small ? 40 : 58, font, notice);
    } else {
        struct Action { const char* key; const char* label; };
        const Action actions[] = {
            {"1", compact ? "Swap left" : "Swap left modules"},
            {"2", oled ? (narrow ? "Touchpad" : "Fit touchpad") : "Fit OLED"},
            {"3", compact ? "Rear plate" : "Change rear plate"},
            {"E", compact ? "Explode" : "Exploded view"},
            {"Space", compact ? "Test" : "Test controls"}
        };
        float x = pad, y = small ? 40 : 57;
        float gap = small ? 19 : 29;
        float widths[5], labels[5], freeWidth = windowWidth - 2 * pad;
        for (int i = 0; i < 5; ++i) {
            widths[i] = glutBitmapLength(font, (const unsigned char*)actions[i].key);
            labels[i] = glutBitmapLength(font, (const unsigned char*)actions[i].label);
            if (narrow) labels[i] = fmaxf(labels[i], widths[i]);
            freeWidth -= narrow ? labels[i] : widths[i] + gap + labels[i];
        }
        for (int i = 0; i < 5; ++i) {
            glColor3fv(ink);
            drawBitmapText(x, narrow ? 50 : y, font, actions[i].key);
            if (!narrow) {
                x += widths[i];
                glColor3f(0.56f, 0.58f, 0.61f);
                drawBitmapText(x + gap * 0.40f, y, font, "/");
                x += gap;
            }
            glColor3fv(muted);
            drawBitmapText(x, narrow ? 32 : y, font, actions[i].label);
            x += labels[i] + freeWidth / 4;
        }
    }
    glColor3fv(muted);
    const char* navigation = narrow ? "Arrows or drag" : "Arrows or drag to rotate";
    if (scene.swap != Swap::None) navigation = "Wait for the lock";
    font = small ? GLUT_BITMAP_HELVETICA_12 : GLUT_BITMAP_9_BY_15;
    float y = small ? 10 : 19;
    drawBitmapText(pad, y, font, navigation);
    drawBitmapRight(windowWidth - pad, y, font, compact ? "H  Guide    R  Reset    Esc  Quit" :
                                                "H   Toggle guide     R   Reset     Esc   Quit");
    endHUD();
}

constexpr float Z_FRONT         =   0.0f;
constexpr float Z_REAR_DECK     = -29.0f;

constexpr float SOCK_HALF           = 12.0f;
constexpr float SOCK_CHAMFER        =  5.4f;
constexpr float SOCK_DEPTH          =  5.15f;
constexpr float SOCK_RIM_BEVEL      =  0.30f;
constexpr float SOCK_THROAT_HALF    = SOCK_HALF - SOCK_RIM_BEVEL;
constexpr float SOCK_THROAT_CHAMFER = SOCK_CHAMFER - 0.15f;
constexpr float CART_GAP            =  0.25f;
constexpr float CART_HALF           = SOCK_THROAT_HALF - CART_GAP;
constexpr float CART_CHAMFER        = SOCK_THROAT_CHAMFER - 0.13f;
constexpr float CART_TOP_Z          =  0.30f;
constexpr float CART_SHOULDER_Z     = -0.05f;
constexpr float CART_BOTTOM_Z       = -4.20f;

constexpr float CTR_Y_TOP      = 36.2f;
constexpr float CTR_Y_BOT      = 10.2f;
constexpr float CTR_HALF_TOP   = 23.5f;
constexpr float CTR_HALF_BOT   = 17.0f;
constexpr float CTR_DEPTH      =  5.0f;
constexpr float CTR_RIM_BEVEL  =  0.40f;
constexpr float CTR_CART_GAP   =  0.30f;
constexpr float CTR_TOP_Z      =  0.35f;

constexpr float CTR_SLOPE_DEG  = 14.04f;

constexpr float LED_HALF_W     = 13.5f;
constexpr float LED_Y_BOT      =  5.4f;
constexpr float LED_Y_TOP      =  7.0f;

constexpr float HOME_HALF_W    =  5.5f;
constexpr float HOME_Y_BOT     =  0.0f;
constexpr float HOME_Y_TOP     =  2.6f;

constexpr float FKEY_CX        = 24.85f;
constexpr float FKEY_CY        = 27.95f;
constexpr float FKEY_LEN       = 10.0f;
constexpr float FKEY_WID       =  3.1f;
constexpr float FKEY_PROUD     =  1.25f;

constexpr float STICK_TILT_MAX_DEG  =  22.0f;
constexpr float PADDLE_FLEX_MAX_DEG =   4.8f;
constexpr float FACE_BTN_TRAVEL_MM  =   1.15f;

inline Vec3 subtract(const Vec3& a, const Vec3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 crossProduct(const Vec3& a, const Vec3& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline Vec3 normalize(const Vec3& v) {
    float len = sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    if (len < 1e-6f) return {0.0f, 0.0f, 1.0f};
    return {v.x / len, v.y / len, v.z / len};
}

static void makeChamferOctagon(Vec2 p[8], float cx, float cy, float halfSize, float chamfer) {
    float a = halfSize - chamfer, b = halfSize;
    p[0] = {cx - a, cy - b};
    p[1] = {cx + a, cy - b};
    p[2] = {cx + b, cy - a};
    p[3] = {cx + b, cy + a};
    p[4] = {cx + a, cy + b};
    p[5] = {cx - a, cy + b};
    p[6] = {cx - b, cy + a};
    p[7] = {cx - b, cy - a};
}

struct TessTriMesh {
    vector<Vec2> verts;
};

struct Contour {
    Vec2* points;
    int count;
};

struct TessCollector {
    TessTriMesh mesh;
    vector<Vec2*> intersections;
};

typedef void (CALLBACK *TessFuncPtr)();

static void CALLBACK requestSeparateTriangles(GLboolean) {}

static void CALLBACK tessVertexCB(void* data, void* polygon) {
    TessCollector* result = (TessCollector*)polygon;
    result->mesh.verts.push_back(*(Vec2*)data);
}

static void CALLBACK tessCombineCB(GLdouble coords[3], void* [4], GLfloat [4], void** data, void* polygon) {
    TessCollector* result = (TessCollector*)polygon;
    Vec2* point = new Vec2{(float)coords[0], (float)coords[1]};
    result->intersections.push_back(point);
    *data = point;
}

static void CALLBACK tessErrorCB(GLenum err) {
    fprintf(stderr, "[GLU Tess Error] %s\n", (const char*)gluErrorString(err));
}

static void addContour(GLUtesselator* tess, Contour contour) {
    if (contour.count == 0) return;
    gluTessBeginContour(tess);
    for (int i = 0; i < contour.count; ++i) {
        Vec2& p = contour.points[i];
        GLdouble coords[3] = {p.x, p.y, 0};
        gluTessVertex(tess, coords, &p);
    }
    gluTessEndContour(tess);
}

static TessTriMesh tessellatePolygonWithHoles(Contour outer, Contour hole1 = {}, Contour hole2 = {}) {
    TessCollector result;

    GLUtesselator* tess = gluNewTess();
    gluTessProperty(tess, GLU_TESS_WINDING_RULE, GLU_TESS_WINDING_ODD);
    gluTessNormal(tess, 0.0, 0.0, 1.0);
    gluTessCallback(tess, GLU_TESS_EDGE_FLAG, (TessFuncPtr)requestSeparateTriangles);
    gluTessCallback(tess, GLU_TESS_VERTEX_DATA, (TessFuncPtr)tessVertexCB);
    gluTessCallback(tess, GLU_TESS_COMBINE_DATA, (TessFuncPtr)tessCombineCB);
    gluTessCallback(tess, GLU_TESS_ERROR,   (TessFuncPtr)tessErrorCB);

    gluTessBeginPolygon(tess, &result);
    addContour(tess, outer);
    addContour(tess, hole1);
    addContour(tess, hole2);
    gluTessEndPolygon(tess);

    gluDeleteTess(tess);
    for (Vec2* p : result.intersections) delete p;
    TessTriMesh mesh;
    mesh.verts.swap(result.mesh.verts);
    return mesh;
}

static inline Vec3 v3MirrorX(const Vec3& v) { return {-v.x, v.y, v.z}; }

static inline Vec3 toModelPoint(const float p[3]) {
    return {p[0], p[1], -p[2]};
}

static inline Vec3 add(const Vec3& a, const Vec3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
static inline Vec3 scaleVector(const Vec3& a, float s) { return {a.x * s, a.y * s, a.z * s}; }

static void cubicBasis(float t, float* b, float* db) {
    float s = 1.0f - t;
    b[0] = s*s*s;   b[1] = 3*s*s*t;     b[2] = 3*s*t*t;   b[3] = t*t*t;
    db[0] = -3*s*s; db[1] = 3*s*s - 6*s*t; db[2] = 6*s*t - 3*t*t; db[3] = 3*t*t;
}

using Patch = GLfloat[4][4][3];
struct Sample { Vec3 point, normal; };

static Sample samplePatch(const Patch& patch, float u, float v) {
    float bu[4], du[4], bv[4], dv[4];
    cubicBasis(u, bu, du);
    cubicBasis(v, bv, dv);
    Vec3 p{}, su{}, sv{};
    for (int j = 0; j < 4; ++j) {
        for (int i = 0; i < 4; ++i) {
            const GLfloat* c = patch[j][i];
            Vec3 q{c[0], c[1], c[2]};
            p  = add(p,  scaleVector(q, bv[j] * bu[i]));
            su = add(su, scaleVector(q, bv[j] * du[i]));
            sv = add(sv, scaleVector(q, dv[j] * bu[i]));
        }
    }
    return {p, normalize(crossProduct(su, sv))};
}

static void vertex(Vec3 p) { glVertex3f(p.x, p.y, p.z); }

static void flatTriangle(Vec3 a, Vec3 b, Vec3 c) {
    Vec3 n = normalize(crossProduct(subtract(b, a), subtract(c, a)));
    glNormal3f(n.x, n.y, n.z);
    vertex(a);
    vertex(b);
    vertex(c);
}

static void drawWallFace(Vec3 a, Vec3 b, Vec3 c, Vec3 d, bool reverse) {
    if (reverse) std::swap(b, d);
    flatTriangle(a, b, c);
    flatTriangle(a, c, d);
}

static void drawPaddleEdge(const Vec3 a[], const Vec3 b[], int n, bool reverse) {
    glBegin(GL_TRIANGLES);
    for (int i = 1; i < n; ++i)
        drawWallFace(a[i-1], a[i], b[i], b[i-1], reverse);
    glEnd();
}

static void smoothVertex(Vec3 p, Vec3 normal) {
    glNormal3f(normal.x, normal.y, normal.z);
    vertex(p);
}

static void drawLoftStrip(const Vec3 a[], const Vec3 b[], int n,
                          bool closed, bool reverse) {
    const int maxPoints = 16;
    if (n < 2 || n > maxPoints) return;
    int segments = closed ? n : n-1;
    Vec3 normals[maxPoints] = {};
    for (int i = 0; i < segments; ++i) {
        int j = (i+1) % n;
        Vec3 u = subtract(a[j], a[i]), v = subtract(b[i], a[i]);
        Vec3 face = normalize(reverse ? crossProduct(v, u) : crossProduct(u, v));
        normals[i] = add(normals[i], face);
        normals[j] = add(normals[j], face);
    }
    for (int i = 0; i < n; ++i) normals[i] = normalize(normals[i]);
    glBegin(GL_TRIANGLES);
    for (int i = 0; i < segments; ++i) {
        int j = (i+1) % n;
        smoothVertex(a[i], normals[i]);
        if (reverse) smoothVertex(b[i], normals[i]); else smoothVertex(a[j], normals[j]);
        smoothVertex(b[j], normals[j]);
        smoothVertex(a[i], normals[i]);
        smoothVertex(b[j], normals[j]);
        if (reverse) smoothVertex(a[j], normals[j]); else smoothVertex(b[i], normals[i]);
    }
    glEnd();
}

const int WAIST_NU = 6, WAIST_NV = 8;
const int WAIST_ROWS = WAIST_NV * 2 + 1;
const int GRIP_ROWS = 8 + WAIST_ROWS + 2;
typedef Vec3 Grid[GRIP_ROWS][22];

struct HullBand {
    Grid rows, normals;
    int rowCount, columns;
    bool rear;

    HullBand(int height, int width, bool back = false)
        : rowCount(height), columns(width), rear(back) {}

    void setPair(int r, Vec3 a, Vec3 b) {
        rows[r][0] = a;
        rows[r][1] = b;
    }

    struct Index { int r, c; };
    void addFaceNormal(Index a, Index b, Index c) {
        Vec3 p = rows[a.r][a.c];
        Vec3 face = crossProduct(subtract(rows[b.r][b.c], p), subtract(rows[c.r][c.c], p));
        for (Index i : {a, b, c}) {
            Vec3& n = normals[i.r][i.c];
            n = add(n, face);
        }
    }

    void accumulate() {
        for (int r = 0; r < rowCount; ++r)
            for (int c = 0; c < columns; ++c)
                normals[r][c] = {};
        for (int r = 0; r+1 < rowCount; ++r) {
            for (int c = 0; c+1 < columns; ++c) {
                Index a{r,c}, b{r,c+1}, d{r+1,c}, e{r+1,c+1};
                if (rear) std::swap(b, d);
                addFaceNormal(a, b, e);
                addFaceNormal(a, e, d);
            }
        }
    }

    void draw() const {
        glBegin(GL_TRIANGLES);
        for (float side : {1.0f, -1.0f}) {
            for (int r = 0; r+1 < rowCount; ++r) {
                for (int c = 0; c+1 < columns; ++c) {
                    Index a{r,c}, b{r,c+1}, d{r+1,c}, e{r+1,c+1};
                    if (rear != (side < 0)) std::swap(b, d);
                    for (Index i : {a, b, e, a, e, d}) {
                        Vec3 n = normals[i.r][i.c], p = rows[i.r][i.c];
                        glNormal3f(side * n.x, n.y, n.z);
                        glTexCoord2f(side * p.x * 0.14f, p.y * 0.14f);
                        glVertex3f(side * p.x, p.y, p.z);
                    }
                }
            }
        }
        glEnd();
    }
};

void drawExtrudedPolyWalls(int n, const Vec2 a[], float za, const Vec2 b[], float zb,
                           bool inward, bool closed = true) {
    int segments = closed ? n : n-1;
    glBegin(GL_TRIANGLES);
    for (int i = 0; i < segments; ++i) {
        int j = (i+1) % n;
        drawWallFace({a[i].x, a[i].y, za}, {a[j].x, a[j].y, za},
                     {b[j].x, b[j].y, zb}, {b[i].x, b[i].y, zb}, !inward);
    }
    glEnd();
}

void drawConvexCap(int n, const Vec2 poly[], float z, bool flipNormal) {
    glBegin(GL_POLYGON);
    glNormal3f(0, 0, flipNormal ? -1 : 1);
    for (int i = 0; i < n; ++i) {
        Vec2 p = poly[flipNormal ? n-1-i : i];
        glVertex3f(p.x, p.y, z);
    }
    glEnd();
}

void drawBeveledBox(float w, float h, float d, float bevel, bool flush = false) {
    float hw = w * 0.5f, hh = h * 0.5f, hd = d * 0.5f;
    float bw = fmaxf(0.05f, hw - bevel);
    float bh = fmaxf(0.05f, hh - bevel);
    Vec2 topR[4] = {{-bw, -bh}, {bw, -bh}, {bw, bh}, {-bw, bh}};
    Vec2 midR[4] = {{-hw, -hh}, {hw, -hh}, {hw, hh}, {-hw, hh}};
    drawConvexCap(4, topR,  hd, false);
    drawExtrudedPolyWalls(4, topR,  hd, midR,  hd - bevel, false);
    drawExtrudedPolyWalls(4, midR,  hd - bevel, midR, -hd + bevel, false);
    drawExtrudedPolyWalls(4, midR, -hd + bevel, topR, -hd, false);
    if (!flush) drawConvexCap(4, topR, -hd, true);
}

static void emitOrientedTri(Vec3 a, Vec3 b, Vec3 c, Vec3 ref, bool mirrorX) {
    if (mirrorX) {
        a.x = -a.x;
        b.x = -b.x;
        c.x = -c.x;
        ref.x = -ref.x;
    }
    Vec3 n = crossProduct(subtract(b, a), subtract(c, a));
    if (n.x * n.x + n.y * n.y + n.z * n.z < 1e-10f) return;
    if (n.x * ref.x + n.y * ref.y + n.z * ref.z < 0.0f) {
        std::swap(b, c);
        n = {-n.x, -n.y, -n.z};
    }
    n = normalize(n);
    glNormal3f(n.x, n.y, n.z);
    glVertex3f(a.x, a.y, a.z);
    glVertex3f(b.x, b.y, b.z);
    glVertex3f(c.x, c.y, c.z);
}

static void emitOrientedQuad(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d,
                             const Vec3& refOut, bool mirrorX) {
    emitOrientedTri(a, b, c, refOut, mirrorX);
    emitOrientedTri(a, c, d, refOut, mirrorX);
}

static void drawQuad(Vec3 normal, Vec3 a, Vec3 b, Vec3 c, Vec3 d) {
    glBegin(GL_QUADS);
    glNormal3f(normal.x, normal.y, normal.z);
    for (Vec3 p : {a, b, c, d}) vertex(p);
    glEnd();
}

static void drawQuadY(float x0, float x1, float z0, float z1, float y, bool up) {
    if (!up) std::swap(z0, z1);
    drawQuad({0, up ? 1.f : -1.f, 0}, {x0,y,z0}, {x0,y,z1}, {x1,y,z1}, {x1,y,z0});
}

static void drawQuadZ(float x0, float x1, float y0, float y1, float z, bool front) {
    if (!front) std::swap(x0, x1);
    drawQuad({0, 0, front ? 1.f : -1.f}, {x0,y0,z}, {x1,y0,z}, {x1,y1,z}, {x0,y1,z});
}

static void drawQuadX(float y0, float y1, float z0, float z1, float x, bool right) {
    if (right) std::swap(z0, z1);
    drawQuad({right ? 1.f : -1.f, 0, 0}, {x,y0,z0}, {x,y0,z1}, {x,y1,z1}, {x,y1,z0});
}

static void emitTessMeshZ(const TessTriMesh& mesh, float z, bool flipNormal) {
    glBegin(GL_TRIANGLES);
    glNormal3f(0.0f, 0.0f, flipNormal ? -1.0f : 1.0f);
    for (size_t i = 0; i + 2 < mesh.verts.size(); i += 3) {
        const Vec2& a = mesh.verts[i];
        const Vec2& b = mesh.verts[flipNormal ? i + 2 : i + 1];
        const Vec2& c = mesh.verts[flipNormal ? i + 1 : i + 2];
        glVertex3f(a.x, a.y, z);
        glVertex3f(b.x, b.y, z);
        glVertex3f(c.x, c.y, z);
    }
    glEnd();
}

static void centerOutline(Vec2 p[4], float inset, float bevel = 0) {
    float bottom = CTR_HALF_BOT - inset - bevel, top = CTR_HALF_TOP - inset - bevel;
    float y0 = CTR_Y_BOT + inset + bevel, y1 = CTR_Y_TOP - inset - bevel;
    p[0] = {-bottom, y0};
    p[1] = { bottom, y0};
    p[2] = { top, y1};
    p[3] = {-top, y1};
}

static void drawContacts(float x, float y, float z, bool socket) {
    setMaterial(GOLD_CONTACT);
    for (int i = 0; i < 4; ++i) {
        glPushMatrix();
        glTranslatef(x - 4.2f + i * 2.8f, y - 3.5f, z);
        if (socket) drawBeveledBox(1.3f, 1.3f, 0.24f, 0.05f, true);
        else drawBeveledBox(1.35f, 1.35f, 0.25f, 0.06f);
        glPopMatrix();
    }
}

static void drawCartridgeBase(bool shadowPass) {
    Vec2 bodyPoly[8], topBevel[8], botBevel[8];
    makeChamferOctagon(bodyPoly, 0.0f, 0.0f, CART_HALF, CART_CHAMFER);
    makeChamferOctagon(topBevel, 0.0f, 0.0f, CART_HALF - 0.35f, CART_CHAMFER - 0.18f);
    makeChamferOctagon(botBevel, 0.0f, 0.0f, CART_HALF - 0.70f, CART_CHAMFER - 0.35f);

    const float zSkirtBot = -3.80f;

    if (!shadowPass) setMaterial(TITANIUM);
    drawConvexCap(8, botBevel, CART_BOTTOM_Z, true);
    drawExtrudedPolyWalls(8, bodyPoly, zSkirtBot, botBevel, CART_BOTTOM_Z, false);
    drawExtrudedPolyWalls(8, bodyPoly, CART_SHOULDER_Z, bodyPoly, zSkirtBot, false);

    if (!shadowPass) setMaterial(CERAMIC_BEVEL);
    drawExtrudedPolyWalls(8, topBevel, CART_TOP_Z, bodyPoly, CART_SHOULDER_Z, false);

    if (!shadowPass) setMaterial(CERAMIC);
    drawConvexCap(8, topBevel, CART_TOP_Z, false);

    if (!shadowPass) drawContacts(0, 0, CART_BOTTOM_Z - 0.25f / 2, false);
}

static void drawJoystick(int stickIdx, const Feedback& input, bool shadowPass) {
    glPushMatrix();
    glTranslatef(0.0f, 0.0f, CART_TOP_Z + 0.06f);
    if (!shadowPass) beginMetalReflection();
    glutSolidTorus(0.30, 7.85, 14, 32);
    if (!shadowPass) {
        endMetalReflection();
        setMaterial(DARK_SEAM);
    }
    gluDisk(quadric, 0.0, 7.75, 28, 1);
    glPopMatrix();

    glPushMatrix();
    glTranslatef(0.0f, 0.0f, CART_TOP_Z - 0.60f);
    glScalef(1.0f, 1.0f, 0.45f);
    glutSolidSphere(6.5, 22, 14);
    glPopMatrix();

    glPushMatrix();
    glTranslatef(0.0f, 0.0f, CART_TOP_Z + 0.30f);
    if (stickIdx == 0) glRotatef(input.press() * STICK_TILT_MAX_DEG, -1.0f, 1.0f, 0.0f);

    if (!shadowPass) setMaterial(TITANIUM);
    gluCylinder(quadric, 2.45, 2.05, 7.0, 18, 2);

    glTranslatef(0.0f, 0.0f, 7.0f);
    if (!shadowPass) {
        setMaterial(RUBBER);
        beginTexturedSurface(gripDiamond, GL_MODULATE);
        gluQuadricTexture(quadric, GL_TRUE);
    }
    gluCylinder(quadric, 6.7, 7.2, 2.5, 26, 2);
    glTranslatef(0.0f, 0.0f, 2.5f);
    glutSolidTorus(0.68, 6.55, 12, 28);
    gluDisk(quadric, 0.0, 6.40, 24, 2);
    if (!shadowPass) {
        gluQuadricTexture(quadric, GL_FALSE);
        endTexturedSurface();
    }
    glPopMatrix();
}

static void drawDPad(bool shadowPass) {

    if (!shadowPass) setMaterial(DARK_SEAM);
    glPushMatrix();
    glTranslatef(0.0f, 0.0f, CART_TOP_Z + 0.02f);
    gluCylinder(quadric, 8.2, 8.05, 0.42, 28, 1);
    glTranslatef(0.0f, 0.0f, 0.42f);
    gluDisk(quadric, 0.0, 8.05, 28, 1);
    glPopMatrix();

    if (!shadowPass) setMaterial(BUTTON_CAP);
    glPushMatrix();
    glTranslatef(0.0f, 0.0f, CART_TOP_Z + 1.45f);
    drawBeveledBox(15.4f, 4.8f, 2.1f, 0.56f);
    drawBeveledBox(4.8f, 15.4f, 2.1f, 0.56f);
    glPopMatrix();

    if (!shadowPass) setMaterial(DARK_SEAM);
    glPushMatrix();
    glTranslatef(0.0f, 0.0f, CART_TOP_Z + 2.52f);
    gluDisk(quadric, 0.0, 1.7, 16, 1);
    glPopMatrix();
}

static void drawABXYLetter(char ch) {
    glDisable(GL_LIGHTING);
    glColor3f(0.92f, 0.90f, 0.86f);
    glLineWidth(1.6f);
    float s = 2.3f / 100.0f;
    float w = (float)glutStrokeWidth(GLUT_STROKE_ROMAN, ch) * s;
    glPushMatrix();
    glTranslatef(-w * 0.5f, -1.05f, 0.0f);
    glScalef(s, s, 1.0f);
    glutStrokeCharacter(GLUT_STROKE_ROMAN, ch);
    glPopMatrix();
    glLineWidth(1.0f);
    glEnable(GL_LIGHTING);
}

static void drawABXYButtons(const Feedback& input, bool shadowPass) {

    struct Btn { float x, y; char label; };
    const Btn btns[4] = {
        { 0.0f,  5.4f, 'Y'},
        {-5.4f,  0.0f, 'X'},
        { 5.4f,  0.0f, 'B'},
        { 0.0f, -5.4f, 'A'}
    };
    for (int i = 0; i < 4; ++i) {
        float p = (i == 3) ? input.press() : 0.0f;
        glPushMatrix();
        glTranslatef(btns[i].x, btns[i].y, CART_TOP_Z + 0.02f - FACE_BTN_TRAVEL_MM * p);
        if (!shadowPass) setMaterial(BUTTON_CAP);

        gluCylinder(quadric, 2.65, 2.28, 2.05, 22, 1);
        glTranslatef(0.0f, 0.0f, 2.05f);
        gluDisk(quadric, 0.0, 2.28, 22, 1);
        if (!shadowPass) {
            glTranslatef(0.0f, 0.0f, 0.09f);
            drawABXYLetter(btns[i].label);
        }
        glPopMatrix();
    }
}

void drawFrontModule(ModuleType type,
                     const Feedback& input,
                     bool shadowPass) {
    drawCartridgeBase(shadowPass);
    switch (type) {
        case MOD_LSTICK: drawJoystick(0, input, shadowPass); break;
        case MOD_RSTICK: drawJoystick(1, input, shadowPass); break;
        case MOD_DPAD:   drawDPad(shadowPass);           break;
        case MOD_ABXY:   drawABXYButtons(input, shadowPass);     break;
    }
}

static void drawTouchRipple(const Feedback& input) {
    bool active = input.pulse > 0.01f;
    float tx = 0.0f;
    float ty = (CTR_Y_BOT + CTR_Y_TOP) * 0.5f;
    float dotR = active ? 1.5f : 1.0f;
    glDisable(GL_LIGHTING);
    glEnable(GL_BLEND);
    glColor4f(1.0f, 0.52f, 0.16f, active ? 0.85f : 0.28f);
    glBegin(GL_TRIANGLE_FAN);
    glVertex3f(tx, ty, CTR_TOP_Z + 0.14f);
    for (int i = 0; i <= 20; ++i) {
        float ang = i * 2.0f * (float)PI / 20.0f;
        glVertex3f(tx + cos(ang) * dotR, ty + sin(ang) * dotR, CTR_TOP_Z + 0.14f);
    }
    glEnd();
    if (active) {
        float rad = 2.0f + (1.0f - input.pulse) * 6.5f;
        glColor4f(1.0f, 0.52f, 0.16f, input.pulse * 0.75f);
        glLineWidth(2.0f);
        glBegin(GL_LINE_LOOP);
        for (int i = 0; i < 24; ++i) {
            float ang = i * 2.0f * (float)PI / 24.0f;
            glVertex3f(tx + cos(ang) * rad, ty + sin(ang) * rad, CTR_TOP_Z + 0.18f);
        }
        glEnd();
    }
    glLineWidth(1.0f);
    glDisable(GL_BLEND);
    glEnable(GL_LIGHTING);
}

static void drawBezierWave(const Feedback& input) {
    float t = input.clock;
    float amp = 2.2f + 1.8f * input.press();
    GLfloat curveCtrl[4][3] = {
        {-11.8f, 17.6f, CTR_TOP_Z + 0.16f},
        { -4.0f, 17.6f + sin(t * 3.1f) * amp, CTR_TOP_Z + 0.16f},
        {  4.0f, 17.6f - cos(t * 2.7f) * amp, CTR_TOP_Z + 0.16f},
        { 11.8f, 17.6f, CTR_TOP_Z + 0.16f}
    };
    glColor3f(1.0f, 0.52f, 0.14f);
    glLineWidth(1.9f);
    glMap1f(GL_MAP1_VERTEX_3, 0.0f, 1.0f, 3, 4, &curveCtrl[0][0]);
    glEnable(GL_MAP1_VERTEX_3);
    glMapGrid1f(24, 0.0f, 1.0f);
    glEvalMesh1(GL_LINE, 0, 24);
    glDisable(GL_MAP1_VERTEX_3);
}

void drawCenterModule(CenterType type,
                      const Feedback& input,
                      bool shadowPass) {
    const float inset = CTR_RIM_BEVEL + CTR_CART_GAP;
    Vec2 body[4], topFace[4];
    centerOutline(body, inset);
    centerOutline(topFace, inset, 0.65f);

    const bool touch = type == CENTER_TOUCHPAD;
    float pressDz = touch ? (-0.70f * input.press()) : 0.0f;
    glPushMatrix();
    glTranslatef(0.0f, 0.0f, pressDz);

    if (!shadowPass) setMaterial(TITANIUM);
    drawConvexCap(4, body, -4.20f, true);
    drawExtrudedPolyWalls(4, body, 0.02f, body, -4.20f, false);

    if (!shadowPass) setMaterial(DARK_SEAM);
    drawExtrudedPolyWalls(4, topFace, CTR_TOP_Z, body, 0.02f, false);

    if (!shadowPass && !touch) {
        glDisable(GL_LIGHTING);
        beginTexturedSurface(oledBase, GL_REPLACE);
        glColor3f(1, 1, 1);
    }
    glBegin(GL_QUADS);
    glNormal3f(0, 0, 1);
    for (int i = 0; i < 4; ++i) {
        glTexCoord2f(i == 1 || i == 2 ? 1 : 0, i >= 2 ? 1 : 0);
        glVertex3f(topFace[i].x, topFace[i].y, CTR_TOP_Z);
    }
    glEnd();
    if (!shadowPass) {
        if (touch) {
            drawTouchRipple(input);
        } else {
            endTexturedSurface();
            drawBezierWave(input);
            glLineWidth(1);
            glEnable(GL_LIGHTING);
        }
    }

    glPopMatrix();
}

static void lockOutline(Vec2 points[18], float length, float width) {
    int n = 0;
    float radius = width * 0.5f;
    float offset = (length - width) * 0.5f;
    for (float side : {1.0f, -1.0f}) {
        for (int i = 0; i <= 8; ++i) {
            float angle = float(PI) * i / 8.0f - side * float(PI) * 0.5f;
            points[n++] = {side * offset + radius * cos(angle), 19.05f + radius * sin(angle)};
        }
    }
}

static void drawLock(float halfWidth, float slide, bool shadowPass) {
    Vec2 edge[] = {{-halfWidth, 14.5f}, {halfWidth, 14.5f}, {halfWidth, 23}, {-halfWidth, 23}};
    Vec2 track[18], base[18], bevel[18], top[18];
    lockOutline(track, 14.8f, 5.90f);
    lockOutline(base, 7.85f, 5.00f);
    lockOutline(bevel, 7.42f, 4.57f);
    lockOutline(top, 6.68f, 3.83f);
    static const TessTriMesh frame = tessellatePolygonWithHoles({edge, 4}, {track, 18});

    glPushMatrix();
    glRotatef(-90, 1, 0, 0);
    emitTessMeshZ(frame, 38.85f, false);
    if (!shadowPass) setMaterial(DARK_SEAM);
    drawExtrudedPolyWalls(18, track, 38.85f, track, 38.16f, true);
    drawConvexCap(18, track, 38.16f, false);

    if (!shadowPass) setMaterial(ORANGE_ACCENT);
    glTranslatef(slide, 0, 0);
    drawExtrudedPolyWalls(18, base, 39.32f, base, 38.16f, false);
    drawExtrudedPolyWalls(18, bevel, 39.82f, base, 39.32f, false);
    drawExtrudedPolyWalls(18, top, 40.08f, bevel, 39.82f, false);
    drawConvexCap(18, top, 40.08f, false);
    glPopMatrix();
}

const float paddleStartX = 20.77f, paddlePivotX = 23.92f, paddleBendX = 33.6f;
const float paddleRadius = 6.5f, paddleThickness = 1.25f, paddleDepth = 31.16f, paddleBaseDepth = 29.0f;
const float paddleAngle    = 40.0f * (float)PI / 180.0f;
const float paddleSlope  = tan(paddleAngle);

static float paddleLift(float x, float r) {
    float t = fmaxf(0.0f, x - paddleBendX);
    float q = fminf(t, r * sin(paddleAngle));
    return r - sqrt(fmaxf(0.0f, r * r - q * q)) + (t - q) * paddleSlope;
}

static float paddleInside(float x) {
    return -(paddleDepth + paddleLift(x, paddleRadius));
}

static float paddleOutside(float x) {
    return -(paddleDepth + paddleThickness + paddleLift(x, paddleRadius - paddleThickness));
}

const int paddleArc = 8, paddleTail = 4;
const int paddlePoints = 2 + paddleArc + 1 + paddleTail;

static void paddlePath(Vec2 cpts[], float cy, float arcR, float tipX, float tipY) {
    const float arcX = 31.5f;
    const float arcY = cy - arcR;
    float dx = tipX - arcX, dy = tipY - arcY;
    float dist = hypot(dx, dy);
    float angEnd = atan2(dx, dy) - acos(limitValue(arcR / dist, -1.0f, 1.0f));

    int n = 0;
    cpts[n++] = {paddlePivotX - 0.15f, cy};
    cpts[n++] = {(paddlePivotX + arcX) * 0.5f, cy};
    for (int i = 0; i <= paddleArc; ++i) {
        float a = angEnd * (float)i / paddleArc;
        cpts[n++] = {arcX + arcR * sin(a), arcY + arcR * cos(a)};
    }
    Vec2 tail0 = cpts[n-1];
    for (int i = 1; i <= paddleTail; ++i) {
        float t = (float)i / paddleTail;
        cpts[n++] = {tail0.x + (tipX - tail0.x) * t, tail0.y + (tipY - tail0.y) * t};
    }
}

static void drawRearPaddle(float sideSign, int wingIdx, float press, bool shadowPass) {
    const float cy   = (wingIdx == 0) ?  4.0f   : -6.15f;
    const float arcR = (wingIdx == 0) ?  6.0f   :  6.6f;
    const float half = (wingIdx == 0) ?  2.86f  :  3.05f;
    const float tipX = (wingIdx == 0) ? 38.95f  : 40.6f;
    const float tipY = (wingIdx == 0) ? -2.25f  : -17.15f;

    bool mir = (sideSign < 0.0f);
    if (!shadowPass) beginMetalReflection();
    {
        float cx = sideSign * (paddleStartX + paddlePivotX) * 0.5f;
        float w  = (paddlePivotX - paddleStartX);
        float d  = (paddleDepth + paddleThickness - paddleBaseDepth);
        glPushMatrix();
        glTranslatef(cx, cy, -(paddleBaseDepth + d * 0.5f));
        drawBeveledBox(w, half * 2.0f, d, 0.25f);
        glPopMatrix();
    }

    if (press > 1e-4f) {
        glPushMatrix();
        glTranslatef(sideSign * paddlePivotX, cy, -paddleDepth);
        glRotatef(-sideSign * press * PADDLE_FLEX_MAX_DEG, 0.0f, 1.0f, 0.0f);
        glTranslatef(-sideSign * paddlePivotX, -cy, paddleDepth);
    }
    Vec2 cpts[paddlePoints];
    paddlePath(cpts, cy, arcR, tipX, tipY);
    Vec3 topOut[paddlePoints], botOut[paddlePoints], topIn[paddlePoints], botIn[paddlePoints];
    for (int i = 0; i < paddlePoints; ++i) {
        Vec2 p0 = cpts[(i == 0) ? 0 : i - 1];
        Vec2 p1 = cpts[(i + 1 < paddlePoints) ? i + 1 : paddlePoints - 1];
        float tx = p1.x - p0.x, ty = p1.y - p0.y;
        float tl = fmaxf(1e-5f, hypot(tx, ty));
        float px = cpts[i].x, py = cpts[i].y;
        float nx = -ty / tl, ny = tx / tl;
        float x0 = fmaxf(paddleStartX, px + nx * half);
        float y0 = py + ny * half;
        float x1 = fmaxf(paddleStartX, px - nx * half);
        float y1 = py - ny * half;
        topOut[i] = {sideSign * x0, y0, paddleOutside(x0)};
        botOut[i] = {sideSign * x1, y1, paddleOutside(x1)};
        topIn[i] = {sideSign * x0, y0, paddleInside(x0)};
        botIn[i] = {sideSign * x1, y1, paddleInside(x1)};
    }

    Vec2 last = cpts[paddlePoints-1], prev = cpts[paddlePoints-2];
    float tipAng0 = atan2(last.y - prev.y, last.x - prev.x);
    const int nTip = 8;
    Vec3 tipRimOut[nTip+1], tipRimIn[nTip+1];
    for (int i = 0; i <= nTip; ++i) {
        float a = tipAng0 + (float)PI * 0.5f - (float)PI * (float)i / nTip;
        float vx = tipX + half * cos(a);
        float vy = tipY + half * sin(a);
        tipRimOut[i] = {sideSign * vx, vy, paddleOutside(vx)};
        tipRimIn[i] = {sideSign * vx, vy, paddleInside(vx)};
    }

    drawLoftStrip(topOut, botOut, paddlePoints, false,  mir);
    drawLoftStrip(topIn,  botIn, paddlePoints, false, !mir);

    drawPaddleEdge(topOut, topIn, paddlePoints, !mir);
    drawPaddleEdge(botOut, botIn, paddlePoints, mir);

    Vec3 tipCOut = {sideSign * tipX, tipY, paddleOutside(tipX)};
    Vec3 tipCIn  = {sideSign * tipX, tipY, paddleInside(tipX)};
    glBegin(GL_TRIANGLES);
    for (int i = 0; i < nTip; ++i) {
        emitOrientedTri(tipCOut, tipRimOut[i], tipRimOut[i+1], {0,0,-1}, false);
        emitOrientedTri(tipCIn, tipRimIn[i], tipRimIn[i+1], {0,0,1}, false);
    }
    glEnd();
    drawLoftStrip(tipRimOut, tipRimIn, nTip+1, false, !mir);
    if (press > 1e-4f) glPopMatrix();
    if (!shadowPass) endMetalReflection();
}

static void rearPlateOutline(Vec2 poly[28]) {
    static const float kHalfRearXY[][2] = {
        { 0.00f, 32.85f}, {27.55f, 32.85f}, {27.55f, 13.40f}, {27.35f, 12.30f},
        {26.80f, 11.55f}, {24.25f,  9.45f}, {23.65f,  8.72f}, {23.50f,  7.80f},
        {23.50f,-10.75f}, {22.60f,-11.10f}, {15.60f,-11.10f}, {14.60f,-10.10f},
        {14.60f, -4.00f}, {13.40f, -2.80f}, { 0.00f, -2.80f}
    };
    constexpr int n = sizeof(kHalfRearXY) / sizeof(kHalfRearXY[0]);
    int count = 0;
    for (int i = 1; i < n-1; ++i) poly[count++] = {-kHalfRearXY[i][0], kHalfRearXY[i][1]};
    for (int i = n-1; i >= 0; --i) poly[count++] = {kHalfRearXY[i][0], kHalfRearXY[i][1]};
}

void drawRearModule(RearType type,
                    const Feedback& input,
                    float slideOffsetMm,
                    bool shadowPass) {
    Vec2 backCCW[28];
    rearPlateOutline(backCCW);
    static const TessTriMesh panel = tessellatePolygonWithHoles({backCCW, 28});
    if (!shadowPass) setMaterial(TITANIUM);
    emitTessMeshZ(panel, -29.0f, true);
    emitTessMeshZ(panel, -25.2f, false);
    drawExtrudedPolyWalls(28, backCCW, -25.2f, backCCW, -29.0f, false);

    const int nArc = 8;
    const float wHalf = 27.55f;
    Vec3 arcOutL[nArc+1], arcOutR[nArc+1];
    for (int i = 0; i <= nArc; ++i) {
        float a = ((float)PI * 0.5f) * (float)i / nArc;
        float dOut = 23.0f + 6.0f * sin(a);
        float yOut = 32.85f + 6.0f * cos(a);

        arcOutL[i] = {-wHalf, yOut, -dOut};
        arcOutR[i] = { wHalf, yOut, -dOut};
    }
    drawLoftStrip(arcOutL, arcOutR, nArc+1, false, true);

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

    drawQuadY(-wHalf, wHalf, -23, -14.5f, 35.9f, false);
    drawQuadZ(-wHalf, wHalf, 35.9f, 38.85f, -14.5f, true);
    drawQuadX(35.9f, 38.85f, -23, -14.5f, -wHalf, false);
    drawQuadX(35.9f, 38.85f, -23, -14.5f,  wHalf, true);

    drawLock(wHalf, slideOffsetMm, shadowPass);
    for (int wing = 0; wing < type; ++wing) {
        drawRearPaddle(-1.0f, wing, input.press(), shadowPass);
        drawRearPaddle( 1.0f, wing, input.press(), shadowPass);
    }
}

static const GLfloat kMainFront[14][7][3] = {
    {{0.0f,-21.6f,2.72f}, {33.5f,-21.6f,2.72f}, {42.21f,-21.6f,3.21f}, {76.08f,-21.6f,17.71f},
     {77.52f,-21.6f,20.8f}, {78.04f,-21.6f,23.57f}, {78.08f,-21.6f,24.15f}},
    {{0.0f,-21.0f,2.13f}, {24.0f,-21.0f,2.13f}, {41.38f,-21.0f,2.62f}, {75.98f,-21.0f,17.43f},
     {77.42f,-21.0f,20.50f}, {77.94f,-21.0f,23.26f}, {77.98f,-21.0f,23.83f}},
    {{0.0f,-18.8f,0.0f}, {24.0f,-18.8f,0.0f}, {37.32f,-18.8f,0.0f}, {75.6f,-18.8f,16.38f},
     {77.04f,-18.8f,19.44f}, {77.56f,-18.8f,22.18f}, {77.6f,-18.8f,22.75f}},
    {{0.0f,-3.0f,0.0f}, {24.0f,-3.0f,0.0f}, {52.10f,-3.0f,0.0f}, {71.93f,-3.0f,8.49f}, {73.37f,-3.0f,12.06f},
     {73.89f,-3.0f,15.26f}, {73.93f,-3.0f,15.93f}},
    {{0.0f,4.0f,0.0f}, {24.0f,4.0f,0.0f}, {58.64f,4.0f,0.0f}, {70.01f,4.0f,4.87f}, {71.45f,4.0f,9.36f},
     {71.97f,4.0f,13.39f}, {72.01f,4.0f,14.23f}},
    {{0.0f,10.0f,0.0f}, {24.0f,10.0f,0.0f}, {64.25f,10.0f,0.0f}, {68.32f,10.0f,1.74f}, {69.76f,10.0f,7.49f},
     {70.28f,10.0f,12.64f}, {70.32f,10.0f,13.71f}},
    {{0.0f,13.0f,0.0f}, {24.0f,13.0f,0.0f}, {65.19f,13.0f,0.0f}, {67.46f,13.0f,1.88f}, {68.91f,13.0f,7.62f},
     {69.44f,13.0f,12.77f}, {69.48f,13.0f,13.84f}},
    {{0.0f,18.0f,0.0f}, {24.0f,18.0f,0.0f}, {63.76f,18.0f,0.0f}, {65.54f,18.0f,4.86f}, {67.19f,18.0f,9.87f},
     {68.00f,18.0f,13.64f}, {68.06f,18.0f,14.28f}},
    {{0.0f,21.0f,0.0f}, {24.0f,21.0f,0.0f}, {62.90f,21.0f,0.0f}, {64.40f,21.0f,5.92f}, {66.28f,21.0f,10.02f},
     {67.13f,21.0f,14.08f}, {67.18f,21.0f,14.59f}},
    {{0.0f,23.0f,0.0f}, {24.0f,23.0f,0.0f}, {62.33f,23.0f,0.0f}, {63.77f,23.0f,5.74f}, {65.68f,23.0f,9.80f},
     {66.53f,23.0f,14.27f}, {66.57f,23.0f,14.77f}},
    {{0.0f,26.0f,0.0f}, {24.0f,26.0f,0.0f}, {61.47f,26.0f,0.0f}, {62.83f,26.0f,4.26f}, {64.73f,26.0f,9.08f},
     {65.58f,26.0f,14.46f}, {65.63f,26.0f,14.96f}},
    {{0.0f,29.0f,0.0f}, {24.0f,29.0f,0.0f}, {60.53f,29.0f,0.0f}, {61.72f,29.0f,2.05f}, {63.62f,29.0f,7.80f},
     {64.47f,29.0f,14.32f}, {64.52f,29.0f,14.82f}},
    {{0.0f,32.0f,0.0f}, {24.0f,32.0f,0.0f}, {59.57f,32.0f,0.0f}, {60.19f,32.0f,0.61f}, {62.09f,32.0f,6.88f},
     {62.95f,32.0f,14.05f}, {62.99f,32.0f,14.55f}},
    {{0.0f,39.0f,0.0f}, {24.0f,39.0f,0.0f}, {58.78f,35.41f,0.0f}, {58.8f,35.4f,0.61f}, {60.70f,34.16f,6.64f},
     {61.56f,33.61f,13.5f}, {61.6f,33.58f,14.0f}},
};
static const GLfloat kMainBack[14][13][3] = {
    {{0.0f,-21.6f,29.0f}, {24.0f,-21.6f,29.0f}, {28.75f,-21.6f,29.0f}, {33.5f,-21.6f,29.0f},
     {37.0f,-21.6f,29.57f}, {40.5f,-21.6f,31.76f}, {44.0f,-21.6f,34.78f}, {49.85f,-21.6f,37.75f},
     {55.70f,-21.6f,40.72f}, {71.58f,-21.6f,41.88f}, {76.98f,-21.6f,32.84f}, {77.53f,-21.6f,28.49f},
     {78.08f,-21.6f,24.15f}},
    {{0.0f,-21.0f,29.0f}, {24.0f,-21.0f,29.0f}, {28.75f,-21.0f,29.0f}, {33.5f,-21.0f,29.0f},
     {37.0f,-21.0f,29.57f}, {40.5f,-21.0f,31.76f}, {44.0f,-21.0f,34.78f}, {49.76f,-21.0f,37.68f},
     {55.51f,-21.0f,40.57f}, {71.48f,-21.0f,41.72f}, {76.88f,-21.0f,32.60f}, {77.43f,-21.0f,28.22f},
     {77.98f,-21.0f,23.83f}},
    {{0.0f,-18.8f,29.0f}, {24.0f,-18.8f,29.0f}, {28.75f,-18.8f,29.0f}, {33.5f,-18.8f,29.0f},
     {37.0f,-18.8f,29.57f}, {40.5f,-18.8f,31.76f}, {44.0f,-18.8f,34.78f}, {49.41f,-18.8f,37.43f},
     {54.83f,-18.8f,40.07f}, {71.1f,-18.8f,41.14f}, {76.5f,-18.8f,31.76f}, {77.05f,-18.8f,27.26f},
     {77.6f,-18.8f,22.75f}},
    {{0.0f,-3.0f,29.0f}, {24.0f,-3.0f,29.0f}, {28.75f,-3.0f,29.0f}, {33.5f,-3.0f,29.0f}, {37.0f,-3.0f,29.56f},
     {40.5f,-3.0f,31.69f}, {44.0f,-3.0f,34.13f}, {46.97f,-3.0f,35.62f}, {49.93f,-3.0f,37.10f},
     {67.43f,-3.0f,37.00f}, {72.83f,-3.0f,26.25f}, {73.38f,-3.0f,21.09f}, {73.93f,-3.0f,15.93f}},
    {{0.0f,4.0f,29.0f}, {24.0f,4.0f,29.0f}, {28.75f,4.0f,29.0f}, {33.5f,4.0f,29.0f}, {37.0f,4.0f,29.56f},
     {40.5f,4.0f,31.66f}, {44.0f,4.0f,33.12f}, {46.3f,4.0f,33.87f}, {48.6f,4.0f,34.62f}, {65.51f,4.0f,34.52f},
     {70.91f,4.0f,24.17f}, {71.46f,4.0f,19.20f}, {72.01f,4.0f,14.23f}},
    {{0.0f,10.0f,29.0f}, {24.0f,10.0f,29.0f}, {28.75f,10.0f,29.02f}, {33.5f,10.0f,29.13f},
     {37.0f,10.0f,29.74f}, {40.5f,10.0f,30.62f}, {44.0f,10.0f,30.95f}, {45.8f,10.0f,31.36f},
     {47.6f,10.0f,31.76f}, {63.6f,10.0f,31.64f}, {69.22f,10.0f,22.56f}, {69.77f,10.0f,18.13f},
     {70.32f,10.0f,13.71f}},
    {{0.0f,13.0f,29.0f}, {24.0f,13.0f,29.0f}, {28.75f,13.0f,29.02f}, {33.5f,13.0f,29.53f},
     {37.0f,13.0f,30.14f}, {40.5f,13.0f,30.67f}, {44.0f,13.0f,30.14f}, {45.6f,13.0f,30.55f},
     {47.2f,13.0f,30.95f}, {62.65f,13.0f,30.68f}, {67.89f,13.0f,22.46f}, {68.76f,13.0f,18.13f},
     {69.48f,13.0f,13.84f}},
    {{0.0f,18.0f,29.0f}, {24.0f,18.0f,29.0f}, {28.75f,18.0f,29.02f}, {33.5f,18.0f,29.63f},
     {37.0f,18.0f,30.35f}, {40.5f,18.0f,31.01f}, {44.0f,18.0f,30.8f}, {45.45f,18.0f,31.07f},
     {46.9f,18.0f,31.33f}, {61.15f,18.0f,30.97f}, {64.63f,18.0f,24.23f}, {67.38f,18.0f,18.70f},
     {68.06f,18.0f,14.28f}},
    {{0.0f,21.0f,29.0f}, {24.0f,21.0f,29.0f}, {28.75f,21.0f,29.03f}, {33.5f,21.0f,29.98f},
     {37.0f,21.0f,31.08f}, {40.5f,21.0f,32.06f}, {44.0f,21.0f,32.0f}, {45.45f,21.0f,32.25f},
     {46.9f,21.0f,32.5f}, {60.2f,21.0f,31.98f}, {62.99f,21.0f,26.30f}, {66.82f,21.0f,19.36f},
     {67.18f,21.0f,14.59f}},
    {{0.0f,23.0f,29.0f}, {24.0f,23.0f,29.0f}, {28.75f,23.0f,29.05f}, {33.5f,23.0f,30.45f},
     {37.0f,23.0f,31.98f}, {40.5f,23.0f,33.30f}, {44.0f,23.0f,33.25f}, {45.5f,23.0f,33.5f},
     {47.0f,23.0f,33.75f}, {59.65f,23.0f,33.14f}, {62.32f,23.0f,27.99f}, {66.25f,23.0f,19.92f},
     {66.57f,23.0f,14.77f}},
    {{0.0f,26.0f,29.0f}, {24.0f,26.0f,29.0f}, {28.75f,26.0f,29.08f}, {33.5f,26.0f,31.26f},
     {37.0f,26.0f,33.51f}, {40.5f,26.0f,35.37f}, {44.0f,26.0f,35.15f}, {45.6f,26.0f,35.50f},
     {47.2f,26.0f,35.84f}, {59.05f,26.0f,35.18f}, {61.91f,26.0f,30.32f}, {65.31f,26.0f,20.71f},
     {65.63f,26.0f,14.96f}},
    {{0.0f,29.0f,29.0f}, {24.0f,29.0f,29.0f}, {28.75f,29.0f,29.10f}, {33.5f,29.0f,31.76f},
     {37.0f,29.0f,34.49f}, {40.5f,29.0f,36.76f}, {44.0f,29.0f,36.85f}, {45.75f,29.0f,37.09f},
     {47.5f,29.0f,37.33f}, {58.45f,29.0f,36.30f}, {61.40f,29.0f,31.13f}, {64.20f,29.0f,20.93f},
     {64.52f,29.0f,14.82f}},
    {{0.0f,32.0f,29.0f}, {24.0f,32.0f,29.0f}, {28.75f,32.0f,29.08f}, {33.5f,32.0f,31.62f},
     {37.0f,32.0f,34.46f}, {40.5f,32.0f,36.95f}, {44.0f,32.0f,37.8f}, {45.9f,32.0f,37.87f},
     {47.8f,32.0f,37.94f}, {57.8f,32.0f,36.44f}, {60.47f,32.0f,31.36f}, {62.67f,32.0f,20.67f},
     {62.99f,32.0f,14.55f}},
    {{0.0f,39.0f,29.0f}, {24.0f,39.0f,29.0f}, {28.75f,39.07f,29.04f}, {33.5f,39.55f,30.70f},
     {37.0f,40.0f,32.73f}, {40.5f,39.95f,34.62f}, {44.0f,39.74f,35.62f}, {45.9f,39.42f,35.63f},
     {47.8f,39.03f,35.64f}, {57.8f,36.05f,34.0f}, {59.78f,34.77f,29.62f}, {61.40f,33.71f,19.5f},
     {61.6f,33.58f,14.0f}},
};

static const GLfloat kGripFront[8][6][3] = {
    {{36.95f,-22.86f,3.83f}, {43.26f,-22.77f,4.13f}, {76.16f,-22.20f,17.98f}, {77.62f,-22.24f,21.34f},
     {78.12f,-22.24f,23.99f}, {78.16f,-22.24f,24.55f}},
    {{39.99f,-25.39f,6.05f}, {45.24f,-25.11f,5.92f}, {76.32f,-23.41f,18.53f}, {77.83f,-23.53f,22.41f},
     {78.28f,-23.53f,24.83f}, {78.32f,-23.53f,25.34f}},
    {{41.18f,-26.66f,7.16f}, {46.18f,-26.28f,6.79f}, {76.40f,-24.01f,18.81f}, {77.93f,-24.17f,22.94f},
     {78.37f,-24.17f,25.25f}, {78.40f,-24.17f,25.73f}},
    {{43.49f,-29.19f,9.39f}, {48.00f,-28.63f,8.50f}, {76.56f,-25.22f,19.36f}, {78.14f,-25.46f,24.01f},
     {78.53f,-25.46f,26.09f}, {78.56f,-25.46f,26.53f}},
    {{46.95f,-32.98f,12.75f}, {50.63f,-32.14f,11.03f}, {76.80f,-27.02f,20.19f},
     {78.45f,-27.39f,25.62f}, {78.77f,-27.39f,27.35f}, {78.80f,-27.39f,27.71f}},
    {{51.56f,-38.03f,17.30f}, {54.19f,-36.82f,14.43f}, {77.12f,-29.43f,21.29f},
     {78.86f,-29.96f,27.76f}, {79.10f,-29.96f,29.03f}, {79.12f,-29.96f,29.30f}},
    {{55.01f,-41.83f,20.77f}, {57.08f,-40.33f,17.08f}, {77.36f,-31.24f,22.11f},
     {79.17f,-31.89f,29.37f}, {79.35f,-31.89f,30.29f}, {79.36f,-31.89f,30.48f}},
    {{64.23f,-51.94f,30.43f}, {65.63f,-49.7f,24.48f}, {78.0f,-36.06f,24.32f}, {80.0f,-37.04f,33.65f},
     {80.0f,-37.04f,33.65f}, {80.0f,-37.04f,33.65f}},
};
static const GLfloat kGripRear[8][10][3] = {
    {{36.95f,-22.86f,29.47f}, {39.94f,-22.84f,31.12f}, {42.92f,-22.80f,33.51f},
     {45.91f,-22.76f,35.62f}, {50.96f,-22.66f,38.25f}, {56.01f,-22.54f,40.87f}, {71.66f,-22.08f,42.02f},
     {77.07f,-22.24f,33.12f}, {77.61f,-22.24f,28.83f}, {78.16f,-22.24f,24.55f}},
    {{39.99f,-25.39f,30.53f}, {42.59f,-25.31f,32.27f}, {45.18f,-25.2f,34.34f}, {47.78f,-25.06f,36.22f},
     {52.20f,-24.77f,38.72f}, {56.62f,-24.42f,41.19f}, {71.83f,-23.04f,42.32f}, {77.25f,-23.53f,33.62f},
     {77.78f,-23.53f,29.48f}, {78.32f,-23.53f,25.34f}},
    {{41.18f,-26.66f,30.38f}, {43.64f,-26.54f,32.16f}, {46.10f,-26.39f,34.11f},
     {48.56f,-26.20f,36.23f}, {52.74f,-25.82f,38.81f}, {56.93f,-25.36f,41.38f},
     {71.92f,-23.52f,42.48f}, {77.35f,-24.17f,33.83f}, {77.87f,-24.17f,29.78f},
     {78.40f,-24.17f,25.73f}},
    {{43.49f,-29.19f,28.38f}, {45.69f,-28.99f,30.18f}, {47.88f,-28.76f,32.71f},
     {50.07f,-28.47f,35.53f}, {53.81f,-27.91f,38.65f}, {57.55f,-27.24f,41.8f}, {72.08f,-24.48f,42.84f},
     {77.55f,-25.46f,34.20f}, {78.06f,-25.46f,30.36f}, {78.56f,-25.46f,26.53f}},
    {{46.95f,-32.98f,23.17f}, {48.75f,-32.65f,25.85f}, {50.54f,-32.29f,29.42f},
     {52.34f,-31.84f,33.30f}, {55.41f,-31.02f,37.73f}, {58.48f,-30.06f,42.44f}, {72.34f,-25.91f,43.4f},
     {77.89f,-27.39f,34.60f}, {78.34f,-27.39f,31.15f}, {78.80f,-27.39f,27.71f}},
    {{51.56f,-38.03f,21.34f}, {52.83f,-37.50f,24.51f}, {54.09f,-36.93f,28.34f},
     {55.36f,-36.27f,32.41f}, {57.54f,-35.11f,37.47f}, {59.71f,-33.81f,42.97f},
     {72.67f,-27.83f,44.15f}, {78.38f,-29.96f,34.82f}, {78.75f,-29.96f,32.06f},
     {79.12f,-29.96f,29.30f}},
    {{55.01f,-41.83f,22.67f}, {55.89f,-41.12f,25.77f}, {56.76f,-40.36f,29.35f}, {57.63f,-39.54f,33.09f},
     {59.14f,-38.15f,37.96f}, {60.64f,-36.63f,43.25f}, {72.93f,-29.27f,44.67f},
     {78.78f,-31.89f,34.76f}, {79.07f,-31.89f,32.62f}, {79.36f,-31.89f,30.48f}},
    {{64.23f,-51.94f,30.43f}, {64.04f,-50.64f,32.62f}, {63.86f,-49.34f,34.81f}, {63.67f,-48.04f,37.01f},
     {63.39f,-46.09f,40.29f}, {63.11f,-44.15f,43.58f}, {73.6f,-33.1f,45.54f}, {80.0f,-37.04f,33.65f},
     {80.0f,-37.04f,33.65f}, {80.0f,-37.04f,33.65f}},
};
static const float kHeelT[3] = {65.02f,-52.82f,30.85f};
static const float kHeelC[3] = {63.11f,-44.15f,43.58f};
static const float kHeelA[3] = {73.60f,-33.10f,45.54f};
static const float kHeelO[3] = {80.00f,-37.04f,33.65f};
static const float kHeelP[3] = {64.23f,-51.94f,30.43f};
static const float kHeelF[3] = {65.63f,-49.70f,24.48f};
static const float kHeelE[3] = {78.00f,-36.06f,24.32f};
static const GLfloat kWaistLowCtrl[4][4][3] = {
    {{33.50f,10.00f,29.13f}, {37.07f,10.00f,29.48f}, {40.48f,10.00f,30.35f}, {44.00f,10.00f,30.95f}},
    {{33.50f,-0.53f,29.29f}, {37.48f,-0.53f,29.75f}, {40.93f,-0.53f,33.93f}, {44.00f,-0.53f,36.11f}},
    {{33.50f,-11.07f,29.09f}, {35.93f,-11.07f,29.00f}, {39.71f,-11.07f,30.80f}, {44.00f,-11.07f,33.40f}},
    {{33.50f,-21.60f,29.00f}, {37.79f,-21.60f,28.78f}, {41.05f,-21.60f,32.16f}, {44.00f,-21.60f,34.78f}},
};
static const GLfloat kWaistHighCtrl[4][4][3] = {
    {{33.50f,29.00f,31.54f}, {36.96f,29.00f,33.92f}, {40.30f,29.00f,36.58f}, {44.00f,29.00f,36.72f}},
    {{33.50f,22.67f,31.08f}, {37.19f,22.67f,33.29f}, {41.25f,22.67f,33.68f}, {44.00f,22.67f,33.83f}},
    {{33.50f,16.33f,29.04f}, {36.81f,16.33f,29.33f}, {39.98f,16.33f,28.20f}, {44.00f,16.33f,27.85f}},
    {{33.50f,10.00f,29.13f}, {37.07f,10.00f,29.48f}, {40.48f,10.00f,30.35f}, {44.00f,10.00f,30.95f}},
};
static const float kBumper[7][12][3] = {
    {{30.85f,37.5f,3.0f}, {30.85f,38.84f,3.29f}, {30.85f,39.19f,4.61f}, {30.85f,39.17f,6.00f},
     {30.85f,38.28f,6.87f}, {30.85f,36.89f,6.88f}, {30.85f,35.5f,6.78f}, {30.85f,34.13f,6.59f},
     {30.85f,33.74f,5.33f}, {30.85f,33.71f,3.95f}, {30.85f,34.73f,3.20f}, {30.85f,36.11f,3.04f}},
    {{34.86f,40.61f,1.41f}, {34.86f,42.10f,2.58f}, {34.86f,42.28f,4.66f}, {34.86f,42.32f,6.76f},
     {34.86f,42.20f,8.85f}, {34.86f,40.86f,10.12f}, {34.86f,38.78f,9.89f}, {34.86f,37.02f,9.04f},
     {34.86f,36.86f,6.96f}, {34.86f,36.81f,4.86f}, {34.86f,36.92f,2.78f}, {34.86f,38.53f,1.63f}},
    {{39.4f,42.19f,1.4f}, {39.4f,43.68f,2.56f}, {39.4f,43.87f,4.64f}, {39.4f,43.90f,6.73f},
     {39.4f,43.79f,8.81f}, {39.4f,42.44f,10.08f}, {39.4f,40.36f,9.85f}, {39.4f,38.60f,9.00f},
     {39.4f,38.45f,6.92f}, {39.4f,38.40f,4.83f}, {39.4f,38.5f,2.75f}, {39.4f,40.12f,1.62f}},
    {{44.87f,41.60f,1.49f}, {44.87f,43.09f,2.62f}, {44.87f,43.27f,4.68f}, {44.87f,43.31f,6.74f},
     {44.87f,43.19f,8.80f}, {44.87f,41.81f,10.01f}, {44.87f,39.77f,9.78f}, {44.87f,38.01f,8.96f},
     {44.87f,37.85f,6.90f}, {44.87f,37.80f,4.84f}, {44.87f,37.91f,2.78f}, {44.87f,39.55f,1.70f}},
    {{50.88f,40.01f,1.66f}, {50.88f,41.50f,2.77f}, {50.88f,41.68f,4.81f}, {50.88f,41.72f,6.86f},
     {50.88f,41.59f,8.90f}, {50.88f,40.21f,10.07f}, {50.88f,38.17f,9.84f}, {50.88f,36.43f,9.04f},
     {50.88f,36.26f,7.0f}, {50.88f,36.22f,4.95f}, {50.88f,36.34f,2.92f}, {50.88f,37.98f,1.87f}},
    {{55.89f,38.03f,2.00f}, {55.89f,39.52f,3.10f}, {55.89f,39.71f,5.13f}, {55.89f,39.74f,7.17f},
     {55.89f,39.61f,9.20f}, {55.89f,38.22f,10.35f}, {55.89f,36.19f,10.13f}, {55.89f,34.45f,9.33f},
     {55.89f,34.28f,7.30f}, {55.89f,34.24f,5.26f}, {55.89f,34.36f,3.24f}, {55.89f,36.00f,2.2f}},
    {{59.9f,35.0f,4.4f}, {59.9f,36.36f,4.75f}, {59.9f,36.68f,6.12f}, {59.9f,36.69f,7.56f},
     {59.9f,35.88f,8.58f}, {59.9f,34.44f,8.61f}, {59.9f,33.01f,8.5f}, {59.9f,31.60f,8.28f},
     {59.9f,31.25f,6.95f}, {59.9f,31.21f,5.52f}, {59.9f,32.14f,4.63f}, {59.9f,33.56f,4.45f}},
};
static const float kTrigger[8][16][3] = {
    {{33.7f,37.55f,13.8f}, {33.7f,38.36f,13.81f}, {33.7f,39.18f,13.87f}, {33.7f,39.70f,14.14f},
     {33.7f,39.43f,14.90f}, {33.7f,39.03f,15.51f}, {33.7f,38.22f,15.58f}, {33.7f,37.40f,15.59f},
     {33.7f,36.58f,15.60f}, {33.7f,35.76f,15.58f}, {33.7f,34.94f,15.55f}, {33.7f,34.22f,15.24f},
     {33.7f,34.56f,14.53f}, {33.7f,35.09f,13.94f}, {33.7f,35.91f,13.84f}, {33.7f,36.73f,13.81f}},
    {{37.0f,39.67f,11.65f}, {37.0f,41.86f,13.16f}, {37.0f,41.37f,15.90f}, {37.0f,40.29f,18.55f},
     {37.0f,39.54f,21.29f}, {37.0f,39.61f,24.14f}, {37.0f,40.25f,26.92f}, {37.0f,38.76f,28.77f},
     {37.0f,35.90f,28.70f}, {37.0f,33.07f,28.38f}, {37.0f,32.05f,26.03f}, {37.0f,32.70f,23.26f},
     {37.0f,33.79f,20.62f}, {37.0f,34.84f,17.96f}, {37.0f,35.82f,15.28f}, {37.0f,37.12f,12.76f}},
    {{40.60f,39.68f,11.44f}, {40.60f,41.93f,14.12f}, {40.60f,40.83f,17.80f}, {40.60f,39.59f,21.46f},
     {40.60f,39.35f,25.3f}, {40.60f,40.37f,29.02f}, {40.60f,41.6f,32.68f}, {40.60f,39.94f,35.66f},
     {40.60f,36.08f,35.67f}, {40.60f,32.24f,35.22f}, {40.60f,30.91f,32.03f}, {40.60f,31.66f,28.25f},
     {40.60f,32.92f,24.59f}, {40.60f,34.18f,20.93f}, {40.60f,35.34f,17.24f}, {40.60f,36.70f,13.63f}},
    {{44.05f,39.24f,11.4f}, {44.05f,41.49f,14.20f}, {44.05f,40.35f,17.98f}, {44.05f,39.12f,21.75f},
     {44.05f,38.97f,25.70f}, {44.05f,40.05f,29.51f}, {44.05f,41.21f,33.30f}, {44.05f,39.62f,36.50f},
     {44.05f,35.66f,36.52f}, {44.05f,31.72f,36.04f}, {44.05f,30.48f,32.67f}, {44.05f,31.24f,28.78f},
     {44.05f,32.49f,25.01f}, {44.05f,33.74f,21.24f}, {44.05f,34.90f,17.44f}, {44.05f,36.25f,13.71f}},
    {{48.36f,38.37f,11.53f}, {48.36f,40.61f,14.22f}, {48.36f,39.49f,17.92f}, {48.36f,38.26f,21.59f},
     {48.36f,38.06f,25.45f}, {48.36f,39.10f,29.18f}, {48.36f,40.31f,32.86f}, {48.36f,38.64f,35.86f},
     {48.36f,34.77f,35.87f}, {48.36f,30.92f,35.42f}, {48.36f,29.61f,32.21f}, {48.36f,30.35f,28.41f},
     {48.36f,31.62f,24.74f}, {48.36f,32.87f,21.07f}, {48.36f,34.03f,17.36f}, {48.36f,35.39f,13.73f}},
    {{51.80f,37.39f,11.83f}, {51.80f,39.63f,14.21f}, {51.80f,38.59f,17.65f}, {51.80f,37.36f,21.04f},
     {51.80f,37.01f,24.61f}, {51.80f,37.89f,28.10f}, {51.80f,39.11f,31.50f}, {51.80f,37.33f,33.93f},
     {51.80f,33.72f,33.89f}, {51.80f,30.13f,33.52f}, {51.80f,28.65f,30.74f}, {51.80f,29.38f,27.21f},
     {51.80f,30.65f,23.84f}, {51.80f,31.91f,20.45f}, {51.80f,33.09f,17.04f}, {51.80f,34.48f,13.72f}},
    {{55.25f,36.31f,12.39f}, {55.25f,38.48f,13.77f}, {55.25f,37.90f,16.40f}, {55.25f,36.86f,18.93f},
     {55.25f,36.18f,21.58f}, {55.25f,36.28f,24.31f}, {55.25f,36.90f,26.98f}, {55.25f,35.43f,28.74f},
     {55.25f,32.70f,28.67f}, {55.25f,29.97f,28.37f}, {55.25f,28.97f,26.13f}, {55.25f,29.58f,23.47f},
     {55.25f,30.61f,20.93f}, {55.25f,31.61f,18.37f}, {55.25f,32.56f,15.8f}, {55.25f,33.83f,13.39f}},
    {{58.7f,33.94f,14.4f}, {58.7f,34.75f,14.41f}, {58.7f,35.57f,14.47f}, {58.7f,36.06f,14.76f},
     {58.7f,35.75f,15.50f}, {58.7f,35.42f,16.18f}, {58.7f,34.61f,16.27f}, {58.7f,33.80f,16.29f},
     {58.7f,32.98f,16.30f}, {58.7f,32.17f,16.28f}, {58.7f,31.35f,16.24f}, {58.7f,30.66f,15.90f},
     {58.7f,31.01f,15.18f}, {58.7f,31.51f,14.56f}, {58.7f,32.31f,14.45f}, {58.7f,33.12f,14.41f}},
};

static Patch gWaistLowR, gWaistLowL, gWaistHighR, gWaistHighL;

static Vec3 heelCorner;

static void drawBezierGrips(bool textured) {
    glEnable(GL_MAP2_VERTEX_3);
    glEnable(GL_AUTO_NORMAL);
    if (textured) glEnable(GL_MAP2_TEXTURE_COORD_2);

    glMapGrid2f(WAIST_NU, 0, 1, WAIST_NV, 1, 0);
    for (const Patch* patch : {&gWaistLowR, &gWaistHighR, &gWaistLowL, &gWaistHighL}) {
        const Patch& p = *patch;
        if (textured) {
            GLfloat uv[2][2][2];
            for (int j : {0, 1})
                for (int i : {0, 1})
                    for (int axis : {0, 1})
                        uv[j][i][axis] = p[3*j][3*i][axis] * 0.14f;
            glMap2f(GL_MAP2_TEXTURE_COORD_2, 0, 1, 2, 2, 0, 1, 4, 2, &uv[0][0][0]);
        }
        glMap2f(GL_MAP2_VERTEX_3, 0, 1, 3, 4, 0, 1, 12, 4, &p[0][0][0]);
        glEvalMesh2(GL_FILL, 0, WAIST_NU, 0, WAIST_NV);
    }
    if (textured) glDisable(GL_MAP2_TEXTURE_COORD_2);
    glDisable(GL_AUTO_NORMAL);
    glDisable(GL_MAP2_VERTEX_3);
}

static inline Vec3 interpolate(const Vec3& a, const Vec3& b, float t) {
    return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t};
}
static inline float vectorLength(const Vec3& a) { return sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }

static Vec3 bodyPoint(bool rear, int row, int column) {
    return toModelPoint(rear ? kMainBack[row][column] : kMainFront[row][column]);
}

static Vec3 sampleMainByY(bool rear, int col, float y) {
    Vec3 a = bodyPoint(rear, 0, col);
    if (y <= a.y) return a;
    for (int r = 1; r <= 12; ++r) {
        Vec3 b = bodyPoint(rear, r, col);
        if (y <= b.y) return interpolate(a, b, (y - a.y) / (b.y - a.y));
        a = b;
    }
    return a;
}

static Vec3 palmTangent(Vec3 edge, Vec3 e) {
    Vec3 dir = normalize(add(normalize(edge), normalize(e)));
    return subtract(scaleVector(dir, vectorLength(e)), e);
}

static void palmSection(const Vec3 row[], int col, Vec3 section[]) {
    Vec3 p = row[col], q = row[col+1], e = subtract(q, p);
    float weight = col == 0 ? 0.0f : smoothStep((p.y - 14) / 11) * (1 - smoothStep((p.y - 26) / 6));
    Vec3 a = {}, b = {};
    if (weight > 1e-5f && vectorLength(e) > 1e-5f) {
        a = palmTangent(subtract(p, row[col-1]), e);
        b = palmTangent(subtract(row[col+2], q), e);
    }
    for (int k = 0; k <= WAIST_NU; ++k) {
        float t = float(k) / WAIST_NU;
        Vec3 point = interpolate(p, q, t);
        if (weight > 1e-5f) {
            Vec3 correction = subtract(scaleVector(a, 1-t), scaleVector(b, t));
            point = add(point, scaleVector(correction, weight * t * (1-t)));
        }
        section[k] = point;
    }
}

static TessTriMesh gFrontCenterMesh;
static TessTriMesh gFrontPanelRMesh;
static TessTriMesh gFrontPanelLMesh;
static TessTriMesh gRearBridgeTabMesh;
static TessTriMesh gRearBridgeSideRMesh;
static TessTriMesh gRearBridgeSideLMesh;
static TessTriMesh gRearSeatFloorMesh;
static Vec2 gSeatPoly[26];
static const int kRailCols = 7;

static HullBand gFrontGripInnerBevel(9, 2);
static HullBand gFrontGripSlope(GRIP_ROWS, 2);
static HullBand gFrontOuterMicroBevel(GRIP_ROWS, 2);
static HullBand gFrontOuterFlank(GRIP_ROWS, 3);
static HullBand gFrontPanelReturn(14, kRailCols);
static HullBand gFrontPanelRamp(13, 2);
static Vec3 gRoof1OuterPts[GRIP_ROWS+2];
static int roofPointCount;

static HullBand gRearReliefLower(11, 22, true);
static HullBand gRearReliefSide(9, 15, true);
static HullBand gRearReliefTop(2, 20, true);

static inline float ventDepth(float x, float y) {
    if (y >= -11.32f) return 29.0f;
    float t = smoothStep((y + 21.6f) / 9.8f);
    float u = smoothStep((fabs(x) - 1.0f - 6.0f * t) / (32.5f - 19.0f * t));
    float v = smoothStep((y + 15.9f) / 4.58f);
    v = v * v * (3.0f - 2.0f * v);
    float c = limitValue((-y - 16.6f) / 5.0f, 0.0f, 1.0f);
    float offset = 0.85f * c * c;
    float d = 29.01f - (13.41f + offset) * (1.0f - u) * (1.0f - v);
    return fminf(29.0f, d);
}
static inline float ventHalfWidth(float y) {
    float t = (y + 15.90f) / 4.45f;
    return 12.30f + t * (10.55f - 12.30f);
}
static inline float frontLipDepth(float x) {
    float ax = fabs(x);
    if (ax <= 15.0f) return 3.40f;
    if (ax <= 22.0f) return 3.40f + (ax - 15.0f) / 7.0f * (3.05f - 3.40f);
    return 3.05f + fminf(1.0f, (ax - 22.0f) / 11.5f) * (2.72f - 3.05f);
}

struct RailStation { float y, leftX, rightX, drop; };
static const RailStation kRailStations[13] = {
    { -9.10f, 10.85f, 12.20f, 0.23f},
    { -4.25f,  6.90f,  8.25f, 0.23f},
    {  2.70f, 11.97f, 13.32f, 0.23f},
    {  4.00f, 12.92f, 14.27f, 0.23f},
    {  6.00f, 14.38f, 15.73f, 0.23f},
    {  8.00f, 15.84f, 17.19f, 0.23f},
    { 10.20f, 17.45f, 18.80f, 0.23f},
    { 15.00f, 20.00f, 22.30f, 0.23f},
    { 20.00f, 24.98f, 25.95f, 0.23f},
    { 26.00f, 29.36f, 30.33f, 0.23f},
    { 27.00f, 29.91f, 31.06f, 0.23f},
    { 34.00f, 32.17f, 36.17f, 0.23f},
    { 35.98f, 32.83f, 37.62f, 0.23f}
};

static inline float roof0Depth(float x, float y) {
    float edgeY = 34.45f + (54.40f - x) * (1.53f / 16.78f);
    return (y - edgeY) * (0.47f / 1.79f);
}
static inline float roof1Depth(float x, float y) {
    return 0.21f * (x - 54.40f) + 0.19f * (y - 34.45f);
}
static inline float frontTopRimY(float x) {
    return 39.0f - (x - 24.0f) * (3.59f / 34.78f);
}

static void drawFrontRim() {
    const Vec3 frontRef = {0.0f, 0.0f, 1.0f};
    const Vec3 downRef  = {0.0f, -1.0f, 0.0f};

    const Vec3 r0_bl = {37.62f, 35.98f,  0.00f};
    const Vec3 r0_br = {54.40f, 34.45f,  0.00f};
    const Vec3 r0_tr = {54.99f, 35.95f, -roof0Depth(54.99f, 35.95f)};
    const Vec3 r0_tl = {37.58f, 37.77f, -roof0Depth(37.58f, 37.77f)};

    glBegin(GL_TRIANGLES);
    for (bool mir : {false, true}) {
        const Vec3 railBotL = {kRailStations[0].leftX,  -9.10f, 0.0f};
        const Vec3 railBotR = {kRailStations[0].rightX, -9.10f, 0.0f};
        for (int c = 0; c + 1 < kRailCols; ++c) {
            emitOrientedTri(railBotL, gFrontPanelReturn.rows[0][c], gFrontPanelReturn.rows[0][c + 1], downRef, mir);
        }
        emitOrientedTri(railBotL, gFrontPanelReturn.rows[0][kRailCols - 1], railBotR, downRef, mir);

        const Vec3& topVal = gFrontPanelReturn.rows[12][kRailCols - 1];
        const Vec3& rimVal = gFrontPanelReturn.rows[13][kRailCols - 1];
        emitOrientedTri(topVal, r0_bl, r0_tl, frontRef, mir);
        if (vectorLength(subtract(rimVal, r0_tl)) > 1e-4f) {
            emitOrientedTri(topVal, r0_tl, rimVal, frontRef, mir);
        }

        Vec3 n0 = normalize(crossProduct(subtract(r0_br, r0_bl), subtract(r0_tr, r0_bl)));
        if (n0.z < 0.0f) n0 = scaleVector(n0, -1.0f);
        emitOrientedTri(r0_bl, r0_br, r0_tr, n0, mir);
        emitOrientedTri(r0_bl, r0_tr, r0_tl, n0, mir);

        if (roofPointCount >= 2) {
            Vec3 n1 = normalize(crossProduct(subtract(gRoof1OuterPts[0], r0_br), subtract(r0_tr, r0_br)));
            if (n1.z < 0.0f) n1 = scaleVector(n1, -1.0f);
            for (int i = 0; i + 1 < roofPointCount; ++i) {
                emitOrientedTri(r0_br, gRoof1OuterPts[i], gRoof1OuterPts[i + 1], n1, mir);
            }
            emitOrientedTri(r0_br, gRoof1OuterPts[roofPointCount-1], r0_tr, n1, mir);
        }
    }
    glEnd();
}

static HullBand gRearCenterBridge(0, 2, true);
static HullBand gRearGripWaist(9, WAIST_NU+1, true);
static HullBand gRearWaistTopStrip(3, WAIST_NU+1, true);
static HullBand gRearInnerPalm(GRIP_ROWS, 3, true);
static HullBand gRearPalmBack(GRIP_ROWS, WAIST_NU+1, true);
static HullBand gRearOuterTransition(GRIP_ROWS, WAIST_NU+1, true);
static HullBand gRearOuterSideA(GRIP_ROWS, WAIST_NU+1, true);
static HullBand gRearOuterSideB(GRIP_ROWS, 2, true);
static HullBand gInnerCrotchWall(9, 2, true);

static float queryRearFlankZ(float x, float y);

static float triggerCradleY(float x) {
    static const float kX[12] = {
        33.5f, 35.0f, 37.0f, 39.0f, 41.0f, 44.0f,
        47.0f, 50.0f, 52.0f, 55.0f, 57.5f, 59.15f};
    static const float kY[12] = {
        39.55f, 35.88f, 34.59f, 32.50f, 31.28f, 30.46f,
        30.18f, 30.55f, 31.12f, 32.66f, 34.01f, 34.79f};
    float ax = fabs(x);
    if (ax <= kX[0] || ax >= kX[11]) return 40.0f;
    for (int i = 0; i < 11; ++i) {
        if (ax <= kX[i + 1]) {
            float t = (ax - kX[i]) / (kX[i + 1] - kX[i]);
            return kY[i] + t * (kY[i + 1] - kY[i]);
        }
    }
    return 40.0f;
}

static inline void applyCradleMidAndCrown(const Vec3& p29, Vec3& pMid, Vec3& pTop) {
    float cy = triggerCradleY(pTop.x);
    if (cy < pTop.y) {
        pTop.y = cy;
        float zLip = queryRearFlankZ(pTop.x, fminf(32.0f, cy));
        if (zLip < pTop.z) pTop.z = zLip;
    }
    if (pTop.y < 32.4f) {
        pMid.x = p29.x + 0.55f * (pTop.x - p29.x);
        pMid.y = p29.y + 0.55f * (pTop.y - p29.y);
        pMid.z = queryRearFlankZ(pMid.x, pMid.y);
    }
}

static void drawFrontVent(bool shadowPass) {
    if (!shadowPass) setMaterial(CERAMIC);
    const Vec3 apronRef = {0.0f, -0.7f, 0.7f};
    const Vec3 cMid0 = { 0.00f, -19.60f, -1.45f};
    const Vec3 cMid1 = {15.00f, -19.60f, -1.45f};
    const Vec3 cSide = {15.55f, -19.61f, -1.44f};
    const Vec3 lipR  = {15.75f, -18.15f,  0.00f};
    const Vec3 t22   = {22.00f, -18.52f,  0.00f};
    const Vec3 t33   = {33.50f, -18.77f,  0.00f};
    const Vec3 t37   = {37.32f, -18.80f,  0.00f};
    const Vec3 b0    = { 0.00f, -21.60f, -3.40f};
    const Vec3 b15   = {15.00f, -21.60f, -3.40f};
    const Vec3 b155  = {15.55f, -21.60f, -3.37f};
    const Vec3 b22   = {22.00f, -21.60f, -3.05f};
    const Vec3 b33   = toModelPoint(kMainFront[0][1]);
    const Vec3 b42   = toModelPoint(kMainFront[0][2]);

    glBegin(GL_TRIANGLES);
    for (bool mir : {false, true}) {
        emitOrientedQuad(b0,   b15,  cMid1, cMid0, apronRef, mir);
        emitOrientedQuad(b15,  b155, cSide, cMid1, apronRef, mir);
        emitOrientedTri(b155, b22,  cSide, apronRef, mir);
        emitOrientedTri(cSide,b22,  lipR,  apronRef, mir);
        emitOrientedTri(lipR, b22,  t22,   apronRef, mir);
        emitOrientedQuad(b22,  b33,  t33,   t22,   apronRef, mir);
        emitOrientedQuad(b33,  b42,  t37,   t33,   apronRef, mir);
        emitOrientedTri(b42,  gFrontGripSlope.rows[9][0], t37, apronRef, mir);

        const Vec3 vt0 = { 0.00f,  -9.10f,  0.0f}, vt1 = {12.20f,  -9.10f,  0.0f};
        const Vec3 dt0 = { 0.00f, -11.45f, -4.8f}, dt1 = {10.55f, -11.45f, -4.8f};
        emitOrientedQuad(vt0, dt0, dt1, vt1, {0.0f, -1.0f, 1.0f}, mir);

        const Vec3 db0 = { 0.00f, -15.90f, -4.8f}, db1 = {12.30f, -15.90f, -4.8f};
        emitOrientedQuad(cMid0, cMid1, db1, db0, {0.0f, 1.0f, 1.0f}, mir);
        emitOrientedTri(cMid1, cSide, db1, {0.0f, 1.0f, 1.0f}, mir);

        const Vec3 sideRef = {-1.0f, 0.0f, 1.0f};
        emitOrientedTri(vt1, lipR,  cSide, sideRef, mir);
        emitOrientedTri(vt1, cSide, db1,   sideRef, mir);
        emitOrientedTri(vt1, db1,   dt1,   sideRef, mir);
    }
    glEnd();
}

static void drawVentWall(Vec3 a, Vec3 b, Vec3 ref, bool mir) {
    Vec3 p = {a.x, a.y, -4.8f}, q = {b.x, b.y, -4.8f};
    emitOrientedQuad(p, q, b, a, ref, mir);
}

static void drawRearSocket(bool shadowPass) {
    if (!shadowPass) setMaterial(TITANIUM);
    emitTessMeshZ(gRearBridgeTabMesh,   Z_REAR_DECK, true);
    emitTessMeshZ(gRearBridgeSideRMesh, Z_REAR_DECK, true);
    emitTessMeshZ(gRearBridgeSideLMesh, Z_REAR_DECK, true);

    gRearReliefLower.draw();
    gRearReliefSide.draw();
    gRearReliefTop.draw();

    if (!shadowPass) setMaterial(DARK_SEAM);
    emitTessMeshZ(gRearSeatFloorMesh, -25.0f, true);

    drawExtrudedPolyWalls(26, gSeatPoly, Z_REAR_DECK, gSeatPoly, -25, false, false);

    if (!shadowPass) setMaterial(TITANIUM);
    glBegin(GL_TRIANGLES);
    for (bool mir : {false, true}) {
        const Vec3* top = gRearReliefTop.rows[0];
        const Vec3* bottom = gRearReliefLower.rows[gRearReliefLower.rowCount-1];
        const Grid& side = gRearReliefSide.rows;
        for (int c = 0; c < 5; ++c) drawVentWall(top[c], top[c+1], {0,-1,0}, mir);
        for (int c = 0; c < 7; ++c) drawVentWall(bottom[c], bottom[c+1], {0,1,0}, mir);
        for (int r = 1; r < gRearReliefSide.rowCount; ++r)
            drawVentWall(side[r-1][0], side[r][0], {-0.93f,-0.36f,0}, mir);
    }
    glEnd();
}

static void drawSocket(int n, const Vec2 rim[], const Vec2 throat[],
                       float bevel, float depth, bool shadowPass) {
    if (!shadowPass) setMaterial(CERAMIC_BEVEL);
    drawExtrudedPolyWalls(n, rim, Z_FRONT, throat, -bevel, true);
    if (!shadowPass) setMaterial(SOCKET_FLOOR);
    drawExtrudedPolyWalls(n, throat, -bevel, throat, -depth, true);
    drawConvexCap(n, throat, -depth, false);
}

static void drawSocketsAndButtons(bool shadowPass) {
    for (Vec2 pos : BAY_CENTERS) {
        Vec2 rim[8], throat[8];
        makeChamferOctagon(rim, pos.x, pos.y, SOCK_HALF, SOCK_CHAMFER);
        makeChamferOctagon(throat, pos.x, pos.y, SOCK_THROAT_HALF, SOCK_THROAT_CHAMFER);
        drawSocket(8, rim, throat, SOCK_RIM_BEVEL, SOCK_DEPTH, shadowPass);
        if (!shadowPass) drawContacts(pos.x, pos.y, -SOCK_DEPTH + 0.12f, true);
    }
    Vec2 rim[4], throat[4];
    centerOutline(rim, 0);
    centerOutline(throat, CTR_RIM_BEVEL);
    drawSocket(4, rim, throat, CTR_RIM_BEVEL, CTR_DEPTH, shadowPass);

    for (int i = 0; i < 2; ++i) {
        float side = (i == 0) ? -1.0f : 1.0f;
        if (!shadowPass) setMaterial(BUTTON_CAP);
        glPushMatrix();
        glTranslatef(side * FKEY_CX, FKEY_CY, Z_FRONT + FKEY_PROUD * 0.45f);
        glRotatef(-side * CTR_SLOPE_DEG, 0.0f, 0.0f, 1.0f);
        drawBeveledBox(FKEY_WID, FKEY_LEN, FKEY_PROUD + 0.5f, 0.36f, true);
        glPopMatrix();
    }

    if (!shadowPass) {
        setMaterial(ORANGE_ACCENT);
        const GLfloat glow[] = {0.68f, 0.18f, 0.02f, 1};
        glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, glow);
    }
    glPushMatrix();
    glTranslatef(0.0f, (LED_Y_BOT + LED_Y_TOP) * 0.5f, Z_FRONT + 0.16f);
    drawBeveledBox(LED_HALF_W * 2.0f, LED_Y_TOP - LED_Y_BOT, 0.45f, 0.12f, true);
    glPopMatrix();
    if (!shadowPass) {
        const GLfloat off[] = {0, 0, 0, 1};
        glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, off);
        setMaterial(DARK_SEAM);
    }
    glPushMatrix();
    glTranslatef(0.0f, (HOME_Y_BOT + HOME_Y_TOP) * 0.5f, Z_FRONT + 0.25f);
    drawBeveledBox(HOME_HALF_W * 2.0f, HOME_Y_TOP - HOME_Y_BOT, 0.65f, 0.18f, true);
    glPopMatrix();
}

enum ShoulderButton { BUMPER, TRIGGER };

static void drawShoulderButton(ShoulderButton button, bool mirror) {
    const bool trigger = button == TRIGGER;
    const int rows = trigger ? 8 : 7;
    const int cols = trigger ? 16 : 12;
    Vec3 previous[16], current[16];
    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < cols; ++c) {
            Vec3 p = toModelPoint(trigger ? kTrigger[r][c] : kBumper[r][c]);
            current[c] = mirror ? v3MirrorX(p) : p;
        }
        if (r) drawLoftStrip(previous, current, cols, true, !mirror);
        if (r == 0 || r == rows-1) {
            Vec3 center = {};
            for (int c = 0; c < cols; ++c) center = add(center, current[c]);
            center = scaleVector(center, 1.0f / cols);
            Vec3 outward = {(r == 0) == mirror ? 1.0f : -1.0f, 0, 0};
            glBegin(GL_TRIANGLES);
            for (int c = 0; c < cols; ++c)
                emitOrientedTri(center, current[c], current[(c+1) % cols], outward, false);
            glEnd();
        }
        std::copy(current, current + cols, previous);
    }
}

static void drawUSBPortAndPlateSeat(bool shadowPass) {
    if (!shadowPass) setMaterial(CERAMIC);

    drawQuadY(-27.77f,  27.77f,  -7.20f,   0.00f, 39.0f, true);
    drawQuadY(-27.77f,  27.77f, -14.30f, -10.40f, 39.0f, true);
    drawQuadY(-27.77f,  -4.30f, -10.40f,  -7.20f, 39.0f, true);
    drawQuadY(  4.30f,  27.77f, -10.40f,  -7.20f, 39.0f, true);

    drawQuadY(-28.75f, -27.77f, -29, 0, 39, true);
    drawQuadY( 27.77f,  28.75f, -29, 0, 39, true);

    if (!shadowPass) setMaterial(DARK_SEAM);
    drawQuadY(-4.3f, 4.3f, -10.4f, -7.2f, 36.2f, true);
    drawQuadZ(-4.3f, 4.3f, 36.2f, 39.0f,  -7.2f, false);
    drawQuadZ(-4.3f, 4.3f, 36.2f, 39.0f, -10.4f, true);
    drawQuadX(36.2f, 39.0f, -10.4f, -7.2f, -4.3f, true);
    drawQuadX(36.2f, 39.0f, -10.4f, -7.2f,  4.3f, false);

    drawQuad({0,0.7f,-0.7f}, {-4.3f,38.6f,-7.5f}, {4.3f,38.6f,-7.5f},
             {4.3f,39,-7.2f}, {-4.3f,39,-7.2f});
    drawQuad({0,0.7f,0.7f}, {4.3f,38.6f,-10.1f}, {-4.3f,38.6f,-10.1f},
             {-4.3f,39,-10.4f}, {4.3f,39,-10.4f});

    drawQuadY(-27.77f, 27.77f, -29.0f, -14.3f, 35.7f, true);
    drawQuadZ(-27.77f, 27.77f, 35.7f, 39.0f, -14.3f, false);
    drawQuadX(35.7f, 39.0f, -29.0f, -14.3f, -27.77f, true);
    drawQuadX(35.7f, 39.0f, -29.0f, -14.3f,  27.77f, false);
}

static Vec3 pointAtX(Vec3 a, Vec3 b, float x) {
    return interpolate(a, b, (x-a.x)/(b.x-a.x));
}

static void drawShoulderEdge(Vec3 a, Vec3 b, float y, Vec3 normal, bool mir) {
    emitOrientedQuad({a.x, y, a.z}, {b.x, y, b.z}, b, a, normal, mir);
}

static void drawTriggerLiner(bool mir, float rear, const float divY[], Vec3 pCross) {
    struct Section { float x, y, lipZ, floorZ, lowerZ, upperZ; };
    static constexpr Section rim[] = {
        {33.20f, 39.52f, -30.44f, -29.99f, -31.07f, -31.01f},
        {35.50f, 35.56f, -33.09f, -31.03f, -32.85f, -32.79f},
        {38.20f, 33.34f, -35.16f, -32.22f, -34.41f, -34.86f},
        {41.50f, 31.14f, -36.92f, -33.13f, -35.32f, -36.47f},
        {45.00f, 30.37f, -37.22f, -33.24f, -35.23f, -36.63f},
        {48.50f, 30.36f, -37.36f, -33.53f, -35.61f, -36.85f},
        {52.00f, 31.12f, -37.04f, -33.35f, -35.53f, -36.59f},
        {55.80f, 33.09f, -36.59f, -33.16f, -35.63f, -36.26f},
        {59.15f, 35.17f, -30.86f, -32.97f, -34.62f, -33.42f},
    };
    Vec3 previous[5];
    for (int i = 0; i < 9; ++i) {
        const Section& s = rim[i];
        float height = s.y - rear;
        Vec3 line[] = {{s.x, rear, -11.15f}, {s.x, rear, s.floorZ},
                       {s.x, rear + height * 0.45f, s.lowerZ},
                       {s.x, rear + height * 0.85f, s.upperZ}, {s.x, s.y, s.lipZ}};
        if (i > 0) {
            for (int j = 0; j < 4; ++j)
                emitOrientedQuad(previous[j], line[j], line[j+1], previous[j+1],
                                 j == 0 ? Vec3{0,1,0} : Vec3{0,0,1}, mir);
        }
        if (i == 0 || i == 8) {
            Vec3 corner = {s.x, divY[i == 0 ? 0 : 7], -11.15f};
            Vec3 inward = {i == 0 ? 1.0f : -1.0f, 0, 0};
            if (i == 8) line[4] = pCross;
            for (int j = 0; j < 4; ++j)
                emitOrientedTri(corner, line[j], line[j+1], inward, mir);
        }
        std::copy(line, line+5, previous);
    }
}

static void drawShoulderHousing(bool shadowPass) {
    const Vec3 up = {0.0f, 1.0f, 0.0f};
    Vec3 fr[7], mb[13];
    for (int i = 0; i < 7; ++i)  fr[i] = toModelPoint(kMainFront[13][i]);
    for (int i = 0; i < 13; ++i) mb[i] = toModelPoint(kMainBack[13][i]);

    drawUSBPortAndPlateSeat(shadowPass);

    const float kDivX[8] = {33.20f, 37.00f, 41.00f, 45.00f, 49.00f, 53.00f, 56.50f, 59.15f};
    const float kDivY[8] = {39.52f, 39.00f, 38.30f, 37.55f, 36.80f, 35.95f, 35.05f, 34.15f};

    const Vec3 rimPts[6] = {
        {30.35f, frontTopRimY(30.35f),  0.00f},
        {33.60f, 38.01f,                0.00f},
        {37.58f, 37.77f,               -roof0Depth(37.58f, 37.77f)},
        {54.99f, 35.95f,               -roof0Depth(54.99f, 35.95f)},
        {57.47f, 35.83f,               -roof1Depth(57.47f, 35.83f)},
        {58.78f, 35.41f,               -roof1Depth(58.78f, 35.41f)}
    };

    Vec3 c28 = mb[2], c30 = pointAtX(mb[2], mb[3], 30.35f), c33 = pointAtX(mb[2], mb[3], 33.20f);
    float t10 = (10.65f - (-fr[4].z)) / ((-fr[5].z) - (-fr[4].z));
    float t11 = (11.15f - (-fr[4].z)) / ((-fr[5].z) - (-fr[4].z));
    Vec3 pDivOut  = interpolate(fr[4], fr[5], t10);
    Vec3 pDivOutR = interpolate(fr[4], fr[5], t11);
    Vec3 fr3Top   = gFrontOuterMicroBevel.rows[gFrontOuterMicroBevel.rowCount-1][0];
    Vec3 rF = {58.78f, 35.41f, -1.30f}, rM = {60.20f, 34.35f, -4.00f}, rR = {60.20f, 34.10f, -10.65f};

    if (!shadowPass) setMaterial(CERAMIC);
    glBegin(GL_TRIANGLES);
    for (bool mir : {false, true}) {
        emitOrientedQuad({28.75f, 39.00f, 0.00f}, {30.35f, frontTopRimY(30.35f), 0.00f},
                         {30.35f, c30.y, -10.65f}, {28.75f, c28.y, -10.65f}, up, mir);

        for (int i = 0; i < 5; ++i) {
            Vec3 a = rimPts[i], b = rimPts[i + 1];
            emitOrientedQuad(a, b, {b.x, b.y, -1.30f}, {a.x, a.y, -1.30f}, up, mir);
        }

        emitOrientedTri(rimPts[5], fr3Top, rF, up, mir);
        emitOrientedTri(rF, fr3Top, fr[4], up, mir);
        emitOrientedTri(rF, fr[4], rM, up, mir);
        emitOrientedTri(rM, fr[4], pDivOut, up, mir);
        emitOrientedTri(rM, pDivOut, rR, up, mir);
        emitOrientedTri(rR, pDivOut, {59.15f, 34.15f, -10.65f}, up, mir);

        emitOrientedQuad({30.35f, c30.y, -10.65f}, {kDivX[0], kDivY[0], -10.65f},
                         {kDivX[0], kDivY[0], -11.15f}, {30.35f, c30.y, -11.15f}, up, mir);
        for (int i = 0; i < 7; ++i) {
            Vec3 a = {kDivX[i], kDivY[i], -10.65f}, b = {kDivX[i + 1], kDivY[i + 1], -10.65f};
            emitOrientedQuad(a, b, {b.x, b.y, -11.15f}, {a.x, a.y, -11.15f}, up, mir);
        }

        emitOrientedQuad({59.15f, 34.15f, -10.65f}, pDivOut, pDivOutR, {59.15f, 34.15f, -11.15f}, up, mir);
    }
    glEnd();

    if (!shadowPass) setMaterial(TITANIUM);
    glBegin(GL_TRIANGLES);
    for (bool mir : {false, true}) {
        emitOrientedQuad({28.75f, c28.y, -10.65f}, {30.35f, c30.y, -10.65f},
                         {30.35f, c30.y, c30.z}, {28.75f, c28.y, c28.z}, up, mir);
        emitOrientedQuad({30.35f, c30.y, -11.15f}, {33.20f, c33.y, -11.15f},
                         {33.20f, c33.y, c33.z}, {30.35f, c30.y, c30.z}, up, mir);
    }
    glEnd();

    const Vec3* otTop = gRearOuterTransition.rows[gRearOuterTransition.rowCount-1];
    const Vec3& ot4 = otTop[4];
    const Vec3& ot5 = otTop[5];
    Vec3 pCross = interpolate(ot4, ot5, (59.15f - ot4.x) / (ot5.x - ot4.x));

    if (!shadowPass) setMaterial(DARK_SEAM);
    glBegin(GL_TRIANGLES);
    for (bool mir : {false, true}) {
        constexpr float front = 30.8f, rear = 23.5f;
        Vec3 first = {30.35f, rimPts[0].y, -1.30f};
        Vec3 end = {30.35f, c30.y, -10.65f};
        for (int i = 1; i < 6; ++i) {
            Vec3 a = rimPts[i-1], b = rimPts[i];
            a.z = b.z = -1.30f;
            drawShoulderEdge(a, b, front, {0,0,-1}, mir);
        }
        drawShoulderEdge(rF, rM, front, {0,0,-1}, mir);
        drawShoulderEdge(rM, rR, front, {-1,0,0}, mir);
        drawShoulderEdge(first, end, front, {1,0,0}, mir);
        drawShoulderEdge(end, {kDivX[0], kDivY[0], end.z}, front, {0,0,1}, mir);
        drawShoulderEdge({kDivX[7], kDivY[7], end.z}, rR, front, {0,0,1}, mir);
        for (int i = 0; i < 7; ++i) {
            Vec3 a = {kDivX[i], kDivY[i], -10.65f}, b = {kDivX[i+1], kDivY[i+1], -10.65f};
            drawShoulderEdge(a, b, front, {0,0,1}, mir);
            a.z = b.z = -11.15f;
            drawShoulderEdge(a, b, rear, {0,0,-1}, mir);
        }
        emitOrientedQuad({first.x,front,first.z}, {rM.x,front,first.z},
                         {rM.x,front,end.z}, {first.x,front,end.z}, up, mir);

        drawTriggerLiner(mir, rear, kDivY, pCross);

    }
    glEnd();

    if (!shadowPass) setMaterial(TITANIUM);
    glBegin(GL_TRIANGLES);
    for (bool mir : {false, true}) {
        emitOrientedQuad({60.20f, 30.8f, -10.65f}, {pDivOut.x, 30.8f, -10.65f}, pDivOut, rR, {0.0f, 0.0f, 1.0f}, mir);
        emitOrientedQuad({59.15f, 30.8f, -11.15f}, {pDivOutR.x, 30.8f, -11.15f},
                         pDivOutR, {59.15f, 34.15f, -11.15f}, {0.0f, 0.0f, -1.0f}, mir);

        Vec3 wFront = {59.15f, 34.15f, -11.15f};
        Vec3 wOuter = pDivOutR;
        emitOrientedTri(wFront, wOuter, fr[5],  up, mir);
        emitOrientedTri(wFront, fr[5],  mb[12], up, mir);
        emitOrientedTri(wFront, mb[12], mb[11], up, mir);
        emitOrientedTri(wFront, mb[11], mb[10], up, mir);
        emitOrientedTri(wFront, mb[10], ot5,    up, mir);
        emitOrientedTri(wFront, ot5,    pCross, up, mir);
    }
    glEnd();
}

static void drawHeelSkirt(const Vec3* edge, Vec3 iA, Vec3 iB, Vec3 down, bool mir) {
    for (int k = 0; k < WAIST_NU; ++k)
        emitOrientedQuad(edge[k], edge[k + 1], 
                         interpolate(iA, iB, (float)(k + 1) / WAIST_NU), interpolate(iA, iB, (float)k / WAIST_NU), down, mir);
}

static void drawGripBase(bool shadowPass) {
    if (!shadowPass) setMaterial(TITANIUM);

    const Vec3 down = {0.0f, -1.0f, 0.0f};
    const Vec3 innerDown = {-0.5f, -0.8f, -0.3f};

    Vec3 T = toModelPoint(kHeelT);
    Vec3 C = toModelPoint(kHeelC);
    Vec3 A = toModelPoint(kHeelA);
    Vec3 O = toModelPoint(kHeelO);
    Vec3 P = heelCorner;
    Vec3 F = toModelPoint(kHeelF);
    Vec3 E = toModelPoint(kHeelE);

    Vec3 ctr = scaleVector(add(add(T, C), add(A, O)), 0.25f);
    Vec3 inNrm = normalize(crossProduct(subtract(O, T), subtract(C, T)));
    if (inNrm.y < 0.0f) inNrm = scaleVector(inNrm, -1.0f);

    float tT = limitValue((-51.55f - T.y) / (ctr.y - T.y), 0.0f, 0.25f);
    Vec3 Tp = add(interpolate(T, ctr, tT), scaleVector(inNrm, 0.12f));
    Vec3 Cp = add(interpolate(C, ctr, 0.06f), scaleVector(inNrm, 0.35f));
    Vec3 Ap = add(interpolate(A, ctr, 0.06f), scaleVector(inNrm, 0.35f));
    Vec3 Op = add(interpolate(O, ctr, 0.06f), scaleVector(inNrm, 0.35f));

    glBegin(GL_TRIANGLES);
    for (bool mir : {false, true}) {
        const Vec3* rBot = gRearReliefLower.rows[0];
        for (int c = 0; c + 1 < gRearReliefLower.columns; ++c) {
            Vec3 f0 = {rBot[c].x,     -21.60f, -frontLipDepth(rBot[c].x)};
            Vec3 f1 = {rBot[c + 1].x, -21.60f, -frontLipDepth(rBot[c + 1].x)};
            emitOrientedQuad(f0, f1, rBot[c + 1], rBot[c], down, mir);
        }

        emitOrientedTri(P, F, E, down, mir);
        emitOrientedTri(P, E, O, down, mir);

        for (int k = 0; k < WAIST_NU; ++k) {
            emitOrientedTri(Tp, gRearGripWaist.rows[0][k], gRearGripWaist.rows[0][k + 1], innerDown, mir);
        }

        emitOrientedTri(P, Tp, Op, down, mir);
        emitOrientedTri(P, Op, O, down, mir);
        emitOrientedTri(Tp, gRearInnerPalm.rows[0][0], gRearInnerPalm.rows[0][1], innerDown, mir);
        emitOrientedTri(Tp, gRearInnerPalm.rows[0][1], gRearInnerPalm.rows[0][2], innerDown, mir);
        emitOrientedTri(Tp, gRearInnerPalm.rows[0][2], Cp, {0.0f, -0.4f, -0.9f}, mir);
        drawHeelSkirt(gRearPalmBack.rows[0], Cp, Ap, down, mir);
        drawHeelSkirt(gRearOuterTransition.rows[0], Ap, Op, down, mir);

        emitOrientedTri(Tp, Cp, Ap, down, mir);
        emitOrientedTri(Tp, Ap, Op, down, mir);
    }
    glEnd();
}

static constexpr Vec2 roofStart = {61.14f, 27.04f};
static constexpr Vec2 roofCorner = {54.40f, 34.45f};

static TessTriMesh buildSidePanel(float sx, Vec3 seamPoint, int firstBay) {
    const Vec2 r0Bl  = {37.62f, 35.98f};
    const Vec2 ventLipR  = {15.75f, -18.15f};
    Vec2 pts[28] = {
        {sx * 12.20f,  -9.10f},
        {sx * ventLipR.x, ventLipR.y},
        {sx * 22.00f, -18.52f},
        {sx * 33.50f, -18.77f}
    };
    int n = 4;
    for (int r = 2; r <= 10; ++r) {
        pts[n++] = {sx * kMainFront[r][2][0], kMainFront[r][2][1]};
        if (r == 2) pts[n++] = {sx * seamPoint.x, seamPoint.y};
    }
    pts[n++] = {sx * roofStart.x, roofStart.y};
    pts[n++] = {sx * roofCorner.x,  roofCorner.y};
    pts[n++] = {sx * r0Bl.x,  r0Bl.y};
    for (int i = 11; i >= 1; --i) pts[n++] = {sx * kRailStations[i].rightX, kRailStations[i].y};
    if (sx < 0) std::reverse(pts, pts + n);
    Vec2 holes[2][8];
    for (int i = 0; i < 2; ++i) {
        Vec2 pos = BAY_CENTERS[firstBay+i];
        makeChamferOctagon(holes[i], pos.x, pos.y, SOCK_HALF, SOCK_CHAMFER);
        std::reverse(holes[i], holes[i]+8);
    }
    return tessellatePolygonWithHoles({pts, n}, {holes[0], 8}, {holes[1], 8});
}

static void buildFrontDeck(float seamY) {
    const Vec2 retTopRim = {33.60f, 38.01f};

    Vec2 ctrOuter[30] = {{-10.85f, -9.10f}, {10.85f, -9.10f}};
    int n = 2;
    for (int i = 1; i < 13; ++i) ctrOuter[n++] = {kRailStations[i].leftX, kRailStations[i].y};
    ctrOuter[n++] = retTopRim;
    ctrOuter[n++] = { kMainFront[13][1][0], kMainFront[13][1][1]};
    ctrOuter[n++] = {-kMainFront[13][1][0], kMainFront[13][1][1]};
    ctrOuter[n++] = {-retTopRim.x, retTopRim.y};
    for (int i = 12; i >= 1; --i) ctrOuter[n++] = {-kRailStations[i].leftX, kRailStations[i].y};

    Vec2 opening[4];
    centerOutline(opening, 0);
    std::reverse(opening, opening+4);
    gFrontCenterMesh = tessellatePolygonWithHoles({ctrOuter, n}, {opening, 4});

    Vec3 seamPoint = sampleMainByY(false, 2, seamY);
    gFrontPanelRMesh = buildSidePanel( 1, seamPoint, 2);
    gFrontPanelLMesh = buildSidePanel(-1, seamPoint, 0);

    for (int r = 0; r < 13; ++r) {
        const RailStation& st = kRailStations[r];
        float spanRun = st.rightX - st.leftX - 0.55f;
        for (int c = 0; c < kRailCols; ++c) {
            float s = (float)c / (kRailCols - 1);
            float x = st.leftX + s * spanRun;
            float d = st.drop * pow(s, 1.85f);
            gFrontPanelReturn.rows[r][c] = {x, st.y, -d};
        }
        gFrontPanelRamp.setPair(r, {st.rightX - 0.55f, st.y, -st.drop}, {st.rightX, st.y, 0});
    }

    {
        const float y0 = retTopRim.y, y1 = 37.77f;
        for (int c = 0; c < kRailCols; ++c) {
            float s = (float)c / (kRailCols - 1);
            float y = y0 + s * (y1 - y0);
            float t = limitValue((y - 36.0f) / 2.5f, 0.0f, 1.0f);
            float lx = 32.83f + t * (33.80f - 32.83f);
            float rx = 37.63f + t * (39.80f - 37.63f);
            float dr = 0.23f  + t * (0.01f  - 0.23f);
            float x = (c == kRailCols - 1) ? 37.58f : (lx + s * (rx - lx - 0.55f));
            float dRail = dr * pow(s, 1.85f);
            float d = (c == kRailCols - 1) ? roof0Depth(x, y) : fmaxf(dRail, fmaxf(0.0f, roof0Depth(x, y)));
            gFrontPanelReturn.rows[13][c] = {x, y, -d};
        }
    }
}

static TessTriMesh buildBridgeSide(float sx, const float seat[][2]) {
    Vec2 pts[11] = {
        {sx * 22.64f, -11.32f}, {sx * 28.75f, -11.32f}, {sx * 28.75f, 39.00f}
    };
    for (int i = 0; i <= 7; ++i) pts[3+i] = {sx * seat[i][0], seat[i][1]};
    if (sx < 0) std::reverse(pts, pts+11);
    return tessellatePolygonWithHoles({pts, 11});
}

static void buildRearSeat() {
    static const float kSeatHalf[][2] = {
        {27.77f, 39.00f}, {27.77f, 13.38f}, {27.56f, 12.21f}, {26.96f, 11.40f},
        {24.41f,  9.29f}, {23.86f,  8.63f}, {23.72f,  7.78f}, {23.72f,-10.90f},
        {22.64f,-11.32f}, {15.51f,-11.32f}, {14.38f,-10.19f}, {14.38f, -4.09f},
        {13.31f, -3.02f}
    };
    const int nS = (int)(sizeof(kSeatHalf) / sizeof(kSeatHalf[0]));
    for (int i = 0; i < nS; ++i) {
        gSeatPoly[i] = {-kSeatHalf[i][0], kSeatHalf[i][1]};
        gSeatPoly[2*nS-1-i] = {kSeatHalf[i][0], kSeatHalf[i][1]};
    }

    Vec2 bridgeTab[8] = {
        {-15.51f,-11.32f}, { 15.51f,-11.32f}, { 14.38f,-10.19f}, { 14.38f, -4.09f},
        { 13.31f, -3.02f}, {-13.31f, -3.02f}, {-14.38f, -4.09f}, {-14.38f,-10.19f}
    };
    gRearBridgeTabMesh   = tessellatePolygonWithHoles({bridgeTab, 8});
    gRearBridgeSideRMesh = buildBridgeSide( 1, kSeatHalf);
    gRearBridgeSideLMesh = buildBridgeSide(-1, kSeatHalf);
    gRearSeatFloorMesh   = tessellatePolygonWithHoles({gSeatPoly, 2*nS});
}

struct GripSeams {
    Sample inner[WAIST_ROWS], outer[WAIST_ROWS];
    float midY[WAIST_ROWS];
    Vec3 bridgeNormals[WAIST_ROWS+1], lowerNormals[11], sideNormals[9];
    Vec3 lowNormals[WAIST_NU+1], highNormals[WAIST_NU+1];
};

static void mirrorBezierPatches(const Patch& source, Patch& right, Patch& left) {
    for (int v = 0; v < 4; ++v) {
        for (int u = 0; u < 4; ++u) {
            const GLfloat* p = source[v][u];
            GLfloat* a = right[v][u];
            GLfloat* b = left[v][3-u];
            a[0] = p[0];
            b[0] = -p[0];
            a[1] = b[1] = p[1];
            a[2] = b[2] = -p[2];
        }
    }
}

static Sample sampleWaistEdge(int r, float u) {
    float v = 1.0f - float(r) / WAIST_NV;
    if (r < WAIST_NV) return samplePatch(gWaistLowR, u, v);
    Sample top = samplePatch(gWaistHighR, u, v + 1);
    if (r > WAIST_NV) return top;
    Sample joint = samplePatch(gWaistLowR, u, 0);
    joint.normal = normalize(add(top.normal, joint.normal));
    return joint;
}

static void buildBezierGrips(GripSeams& seams) {
    mirrorBezierPatches(kWaistLowCtrl, gWaistLowR, gWaistLowL);
    mirrorBezierPatches(kWaistHighCtrl, gWaistHighR, gWaistHighL);

    Vec3 P0 = toModelPoint(kHeelP);
    Vec3 F0 = toModelPoint(kHeelF);
    Vec3 C0 = toModelPoint(kHeelC);
    heelCorner = interpolate(P0, scaleVector(add(F0, C0), 0.5f), 0.08f);
    for (int r = 0; r < WAIST_ROWS; ++r) {
        seams.inner[r] = sampleWaistEdge(r, 0);
        seams.outer[r] = sampleWaistEdge(r, 1);
        seams.midY[r] = seams.inner[r].point.y;
    }
}

static Vec3 frontGripPoint(int r, int c) {
    return r == 7 && c == 0 ? heelCorner : toModelPoint(kGripFront[r][c]);
}

static Vec3 rearGripPoint(int r, int c) {
    return r == 7 && c == 0 ? heelCorner : toModelPoint(kGripRear[r][c]);
}

static void sampleGrip(Vec3 rows[][5], bool rear, const GripSeams& seams) {
    int firstGrip = rear ? 5 : 1;
    int firstBody = rear ? 8 : 2;
    for (int i = 0; i < 5; ++i) {
        int c = firstGrip + i;
        for (int r = 0; r < 8; ++r)
            rows[r][i] = rear ? rearGripPoint(7-r, c) : frontGripPoint(7-r, c);
        for (int r = 0; r < WAIST_ROWS; ++r)
            rows[8+r][i] = sampleMainByY(rear, firstBody+i, seams.midY[r]);
        rows[8+WAIST_ROWS][i] = bodyPoint(rear, 12, firstBody+i);
        rows[9+WAIST_ROWS][i] = bodyPoint(rear, 13, firstBody+i);
    }
}

static bool onRoof(Vec3 p) {
    return p.y > roofStart.y && p.x > roofCorner.x;
}

static void buildFrontGrip(const GripSeams& seams) {
    for (int r = 7; r >= 0; --r)
        gFrontGripInnerBevel.setPair(7-r, frontGripPoint(r, 0), frontGripPoint(r, 1));
    gFrontGripInnerBevel.setPair(8, toModelPoint(kMainFront[0][1]), toModelPoint(kMainFront[0][2]));
    roofPointCount = 1;
    gRoof1OuterPts[0] = {roofStart.x, roofStart.y, 0};
    Vec3 grip[GRIP_ROWS][5];
    sampleGrip(grip, false, seams);
    for (int r = 0; r < GRIP_ROWS; ++r) {
        Vec3* row = grip[r];
        for (int i : {0, 1}) {
            Vec3& p = row[i];
            if (onRoof(p)) {
                float d = roof1Depth(p.x, p.y);
                if (d > 0) p.z = fminf(p.z, -d);
            }
        }
        if (onRoof(row[0])) gRoof1OuterPts[roofPointCount++] = row[0];
        gFrontGripSlope.setPair(r, row[0], row[1]);
        gFrontOuterMicroBevel.setPair(r, row[1], row[2]);
        for (int c = 0; c < 3; ++c) gFrontOuterFlank.rows[r][c] = row[c+2];
    }
    gRoof1OuterPts[roofPointCount++] = {57.47f, 35.83f, -roof1Depth(57.47f, 35.83f)};
}

static Sample waistEdgeAtY(float y) {
    float lo = 0, hi = 1;
    for (int i = 0; i < 24; ++i) {
        float v = (lo + hi) * 0.5f;
        if (samplePatch(gWaistLowR, 0, v).point.y > y) lo = v;
        else hi = v;
    }
    return samplePatch(gWaistLowR, 0, (lo + hi) * 0.5f);
}

static void buildRearBridge(GripSeams& seams) {
    Sample foot = waistEdgeAtY(-11.32f);
    HullBand& bridge = gRearCenterBridge;
    bridge.setPair(0, {28.75f, -11.32f, Z_REAR_DECK}, foot.point);
    seams.bridgeNormals[0] = foot.normal;
    int n = 1;
    for (int r = 0; r < WAIST_ROWS; ++r) {
        if (seams.midY[r] <= -11.32f) continue;
        bridge.setPair(n, sampleMainByY(true, 2, seams.midY[r]), seams.inner[r].point);
        seams.bridgeNormals[n++] = seams.inner[r].normal;
    }
    for (int r : {12, 13})
        bridge.setPair(n++, toModelPoint(kMainBack[r][2]), toModelPoint(kMainBack[r][3]));
    bridge.rowCount = n;
}

static void addVentRow(HullBand& band, int r, Vec3 normals[], float y, bool side) {
    static const float kRelX[22] = {
        0.0f, 2.0f, 4.0f, 6.0f, 8.0f, 10.0f, 11.2f, 12.30f,
        14.0f, 16.0f, 18.0f, 20.0f, 22.0f, 24.0f, 26.0f, 28.0f,
        28.75f, 30.0f, 31.0f, 32.0f, 32.75f, 33.5f
    };
    int first = side ? 7 : 0;
    float x0 = ventHalfWidth(y);
    for (int c = first; c < 21; ++c) {
        float x = kRelX[c];
        if (side) x = x0 + (x - kRelX[7]) / (kRelX[21] - kRelX[7]) * (kRelX[21] - x0);
        band.rows[r][c-first] = {x, y, -ventDepth(x, y)};
    }
    Sample rim = waistEdgeAtY(y);
    band.rows[r][band.columns-1] = rim.point;
    normals[r] = rim.normal;
}

static void buildVent(GripSeams& seams) {
    static const float kRelLowY[11] = {
        -21.60f, -21.20f, -20.70f, -20.00f, -19.00f, -18.00f,
        -17.00f, -16.50f, -16.10f, -16.00f, -15.90f
    };
    for (int r = 0; r < gRearReliefLower.rowCount; ++r)
        addVentRow(gRearReliefLower, r, seams.lowerNormals, kRelLowY[r], false);
    for (int r = 0; r <= 8; ++r)
        addVentRow(gRearReliefSide, r, seams.sideNormals, -15.90f + r / 8.0f * (15.90f - 11.45f), true);

    Grid& top = gRearReliefTop.rows;
    int c = 0;
    for (float x : {0.f, 2.f, 4.f, 6.f, 8.f, 10.55f})
        top[0][c++] = {x, -11.45f, -ventDepth(x, -11.45f)};
    const Vec3* last = gRearReliefSide.rows[gRearReliefSide.rowCount-1];
    for (int i = 1; i < gRearReliefSide.columns; ++i) top[0][c++] = last[i];
    for (int i = 0; i < c; ++i) top[1][i] = {top[0][i].x, -11.32f, Z_REAR_DECK};
}

static void waistRow(Vec3 row[], int r, bool crown) {
    for (int i = 0; i < 4; ++i) {
        Vec3 p = crown ? bodyPoint(true, r, 3+i) : rearGripPoint(r, i);
        if (i > 0) row[2*i-1] = interpolate(row[2*i-2], p, 0.5f);
        row[2*i] = p;
    }
}

static void setPalmRow(Vec3 row[], Vec3 a, Vec3 b) {
    row[0] = a;
    row[1] = interpolate(a, b, 0.5f);
    row[2] = b;
}

static void buildPalm(GripSeams& seams) {
    Grid& grip = gRearGripWaist.rows;
    Grid& crown = gRearWaistTopStrip.rows;
    Grid& palm = gRearInnerPalm.rows;
    for (int r = 7; r >= 0; --r) {
        waistRow(grip[7-r], r, false);
        for (int c = 0; c < 3; ++c) palm[7-r][c] = rearGripPoint(r, 3+c);
    }
    for (int k = 0; k <= WAIST_NU; ++k) {
        float u = float(k) / WAIST_NU;
        Sample low = samplePatch(gWaistLowR, u, 1);
        Sample high = samplePatch(gWaistHighR, u, 0);
        grip[8][k] = low.point;
        crown[0][k] = high.point;
        seams.lowNormals[k] = low.normal;
        seams.highNormals[k] = high.normal;
    }
    for (int r : {12, 13}) waistRow(crown[r-11], r, true);
    for (int k = 0; k <= WAIST_NU; ++k)
        applyCradleMidAndCrown(crown[0][k], crown[1][k], crown[2][k]);
    for (int r = 0; r < WAIST_ROWS; ++r)
        setPalmRow(palm[8+r], seams.outer[r].point, sampleMainByY(true, 8, seams.midY[r]));
    Vec3 mid = toModelPoint(kMainBack[12][8]), lip = toModelPoint(kMainBack[13][8]);
    applyCradleMidAndCrown(palm[GRIP_ROWS-3][2], mid, lip);
    setPalmRow(palm[GRIP_ROWS-2], crown[1][WAIST_NU], mid);
    setPalmRow(palm[GRIP_ROWS-1], crown[2][WAIST_NU], lip);
}

static void buildRearGrip(const GripSeams& seams) {
    Vec3 grip[GRIP_ROWS][5];
    sampleGrip(grip, true, seams);
    for (int r = 0; r < GRIP_ROWS; ++r) {
        palmSection(grip[r], 0, gRearPalmBack.rows[r]);
        palmSection(grip[r], 1, gRearOuterTransition.rows[r]);
        palmSection(grip[r], 2, gRearOuterSideA.rows[r]);
        gRearOuterSideB.setPair(r, grip[r][3], grip[r][4]);
    }
    for (HullBand* band : {&gRearPalmBack, &gRearOuterTransition}) {
        Grid& rows = band->rows;
        int end = GRIP_ROWS - 1;
        for (int k = 0; k <= WAIST_NU; ++k)
            applyCradleMidAndCrown(rows[end-2][k], rows[end-1][k], rows[end][k]);
    }

    for (int r = 7; r >= 0; --r)
        gInnerCrotchWall.setPair(7-r, frontGripPoint(r, 0), rearGripPoint(r, 0));
    gInnerCrotchWall.setPair(8, toModelPoint(kMainFront[0][1]), toModelPoint(kMainBack[0][3]));
}

static void joinNormals(Vec3& a, Vec3& b) {
    a = b = add(a, b);
}

static void setRightNormals(HullBand& band, const Vec3 normals[], int count) {
    for (int r = 0; r < count; ++r)
        band.normals[r][band.columns-1] = normals[r];
}

static HullBand* hullBands[] = {
    &gFrontGripInnerBevel, &gFrontGripSlope, &gFrontOuterMicroBevel,
    &gFrontOuterFlank, &gFrontPanelReturn, &gFrontPanelRamp,
    &gRearReliefLower, &gRearReliefSide, &gRearReliefTop,
    &gRearCenterBridge, &gRearGripWaist, &gRearWaistTopStrip,
    &gRearInnerPalm, &gRearPalmBack, &gRearOuterTransition,
    &gRearOuterSideA, &gRearOuterSideB, &gInnerCrotchWall,
};

static void smoothGripNormals(const GripSeams& seams) {
    for (HullBand* band : hullBands) band->accumulate();
    Grid& gripN = gRearGripWaist.normals;
    Grid& palmN = gRearInnerPalm.normals;
    Grid& crownN = gRearWaistTopStrip.normals;
    Grid& bridgeN = gRearCenterBridge.normals;
    int bridgeRows = gRearCenterBridge.rowCount;
    for (int r = 0; r < 8; ++r)
        joinNormals(gripN[r][WAIST_NU], palmN[r][0]);
    for (int i = 1; i < 3; ++i) {
        joinNormals(crownN[i][0], bridgeN[bridgeRows-3+i][1]);
        joinNormals(crownN[i][WAIST_NU], palmN[GRIP_ROWS-3+i][0]);
    }
    for (HullBand* band : hullBands)
        for (int r = 0; r < band->rowCount; ++r)
            for (int c = 0; c < band->columns; ++c)
                band->normals[r][c] = normalize(band->normals[r][c]);
    setRightNormals(gRearCenterBridge, seams.bridgeNormals, bridgeRows-2);
    setRightNormals(gRearReliefLower, seams.lowerNormals, gRearReliefLower.rowCount);
    setRightNormals(gRearReliefSide, seams.sideNormals, gRearReliefSide.rowCount);
    for (int k = 0; k <= WAIST_NU; ++k) {
        gripN[8][k] = seams.lowNormals[k];
        crownN[0][k] = seams.highNormals[k];
    }
    for (int r = 0; r < WAIST_ROWS; ++r)
        palmN[8+r][0] = seams.outer[r].normal;
    for (int r = 0; r < gFrontPanelReturn.rowCount; ++r)
        gFrontPanelReturn.normals[r][0] = {0, 0, 1};
}

void buildShell() {
    GripSeams seams;
    buildBezierGrips(seams);
    buildFrontDeck(seams.midY[1]);
    buildRearSeat();
    buildFrontGrip(seams);
    buildRearBridge(seams);
    buildVent(seams);
    buildPalm(seams);
    buildRearGrip(seams);
    smoothGripNormals(seams);
}

static float rearDepthAtX(int r, float ax) {
    if (ax <= kMainBack[r][0][0]) return kMainBack[r][0][2];
    for (int c = 0; c < 12; ++c) {
        float x0 = kMainBack[r][c][0], x1 = kMainBack[r][c + 1][0];
        if (ax >= x0 && ax <= x1) {
            float tx = (fabs(x1 - x0) > 1e-4f) ? (ax - x0) / (x1 - x0) : 0.0f;
            return kMainBack[r][c][2] + (kMainBack[r][c + 1][2] - kMainBack[r][c][2]) * tx;
        }
    }
    return kMainBack[r][12][2];
}

static float queryRearFlankZ(float x, float y) {
    float ax = fabs(x);
    if (ax <= 24.0f) return -29.0f;
    int r0 = 0;
    for (int r = 0; r < 12; ++r)
        if (y >= kMainBack[r][0][1]) r0 = r;
    int r1 = r0 < 13 ? r0 + 1 : 13;
    float y0 = kMainBack[r0][0][1], y1 = kMainBack[r1][0][1];
    float ty = (fabs(y1 - y0) > 1e-4f) ? limitValue((y - y0) / (y1 - y0), 0.0f, 1.0f) : 0.0f;
    return -(rearDepthAtX(r0, ax) * (1.0f - ty) + rearDepthAtX(r1, ax) * ty);
}

void drawShell(bool shadowPass) {
    if (!shadowPass) setMaterial(CERAMIC);
    emitTessMeshZ(gFrontCenterMesh, Z_FRONT, false);
    emitTessMeshZ(gFrontPanelRMesh, Z_FRONT, false);
    emitTessMeshZ(gFrontPanelLMesh, Z_FRONT, false);
    gFrontPanelReturn.draw();
    gFrontPanelRamp.draw();
    drawFrontRim();
    drawFrontVent(shadowPass);
    gFrontGripInnerBevel.draw();
    gFrontGripSlope.draw();

    if (!shadowPass) setMaterial(CERAMIC_BEVEL);
    gFrontOuterMicroBevel.draw();

    if (!shadowPass) setMaterial(DARK_SEAM);
    gFrontOuterFlank.draw();

    if (!shadowPass) setMaterial(TITANIUM);
    bool useTex = (!shadowPass);
    if (useTex) beginTexturedSurface(gripDiamond, GL_MODULATE);
    gRearCenterBridge.draw();
    gRearGripWaist.draw();
    gRearWaistTopStrip.draw();
    gRearInnerPalm.draw();
    gRearPalmBack.draw();
    gRearOuterTransition.draw();
    gRearOuterSideA.draw();
    gRearOuterSideB.draw();

    drawBezierGrips(useTex);
    if (useTex) endTexturedSurface();

    drawRearSocket(shadowPass);
    gInnerCrotchWall.draw();
    drawShoulderHousing(shadowPass);
    drawGripBase(shadowPass);

    if (!shadowPass) setMaterial(TITANIUM);
    for (bool mirror : {false, true}) {
        drawShoulderButton(BUMPER, mirror);
        drawShoulderButton(TRIGGER, mirror);
    }
    drawSocketsAndButtons(shadowPass);
}
