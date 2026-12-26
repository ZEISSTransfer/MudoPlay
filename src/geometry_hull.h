#ifndef MODUPLAY_GEOMETRY_HULL_H
#define MODUPLAY_GEOMETRY_HULL_H

#ifdef _WIN32
#include <windows.h>
#endif
#include <GL/gl.h>
#include <GL/glu.h>
#include <GL/glut.h>

#include "params.h"

namespace ModuPlay {

// Build cached tessellated front & rear decks, sculpted 3D grips, and contoured rear flanks
void initHullGeometry();
void cleanupHullGeometry();

// Draw complete controller fixed chassis (for normal render or fast shadow pass)
void drawControllerHull(const Configuration& cfg,
                        const SwapTransaction& tx,
                        const PresentationState& pres,
                        bool shadowPass = false,
                        bool includeMovableShoulders = true,
                        bool includeFrontDetails = true);

// Draw movable bumpers and/or hinged triggers only (partMode: 0=all, 1=bumper, 2=trigger)
void drawControllerShouldersOnly(const Configuration& cfg,
                                 const PresentationState& pres,
                                 int partMode = 0,
                                 float overrideTrigDeg = -1.0f);

// Startup runtime audit of ground clearance & paddle-to-flank clearance (rest + full press)
bool runSculptedClearanceAudit(bool verbose = true);

// Query rear flank surface Z at a given (x, y) position (negative = rear; returns Z_REAR_DECK inside bridge)
float queryRearFlankZ(float x, float y);

// ============================================================================
// Core Reusable Geometry Helpers (used by both hull & modules)
// ============================================================================
void drawBeveledBox(float w, float h, float d, float bevel);

void drawLoftStrip(const std::vector<Vec3>& ringA,
                   const std::vector<Vec3>& ringB,
                   bool closedLoop,
                   bool flipWinding = false,
                   bool smoothNormals = false);

void drawLoftGrid(const std::vector<std::vector<Vec3>>& rows,
                  bool flipWinding = false,
                  const std::vector<Vec3>* overrideFirstRowNormals = nullptr,
                  const std::vector<Vec3>* overrideLastRowNormals = nullptr,
                  const std::vector<Vec3>* overrideLeftColNormals = nullptr,
                  const std::vector<Vec3>* overrideRightColNormals = nullptr);

void evalBezierPatch(const GLfloat* ctrl, int uOrder, int vOrder,
                     float u, float v, Vec3& outP, Vec3& outSu, Vec3& outSv);

void drawBezierPatch(const GLfloat* ctrl, int uOrder, int vOrder,
                     int uSteps, int vSteps,
                     bool withTexCoords, bool showCtrl, bool showNrm, bool shadowPass);

void mirrorPatchX4x4(const GLfloat src[4][4][3], GLfloat dst[4][4][3]);

void drawExtrudedPolyWalls(const std::vector<Vec2>& ringA, float zA,
                           const std::vector<Vec2>& ringB, float zB,
                           bool inwardNormals = false);

void drawConvexCap(const std::vector<Vec2>& poly, float z, bool flipNormal = false);
void drawConcaveCapZ(const std::vector<Vec2>& poly, float z, bool flipNormal = false);

} // namespace ModuPlay

#endif // MODUPLAY_GEOMETRY_HULL_H
