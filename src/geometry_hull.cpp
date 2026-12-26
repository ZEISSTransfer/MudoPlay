#include "geometry_hull.h"
#include "materials.h"
#include <vector>
#include <cmath>
#include <cstdio>
#include <algorithm>

namespace ModuPlay {

struct [[maybe_unused]] TessTriMesh {
    std::vector<Vec2> verts; // triangles: every 3 entries form 1 CCW triangle
};

using Grid = std::vector<std::vector<Vec3>>;

// GLU Tessellator Collector (Standard GLU 1.2, runs once at startup)
// ============================================================================
struct TessCollector {
    GLenum curMode = GL_TRIANGLES;
    std::vector<Vec2> scratch;
    std::vector<Vec2> outTris;
    std::vector<GLdouble*> allocs;
};

static TessCollector* gCurTess = nullptr;

#ifndef CALLBACK
#define CALLBACK
#endif
typedef void (CALLBACK *TessFuncPtr)();

static void CALLBACK tessBeginCB(GLenum mode) {
    if (!gCurTess) return;
    gCurTess->curMode = mode;
    gCurTess->scratch.clear();
}

static void CALLBACK tessVertexCB(void* data) {
    if (!gCurTess || !data) return;
    const GLdouble* p = reinterpret_cast<const GLdouble*>(data);
    gCurTess->scratch.push_back({(float)p[0], (float)p[1]});
}

static void CALLBACK tessCombineCB(GLdouble coords[3], void* /*vdata*/[4], GLfloat /*w*/[4], void** outData) {
    GLdouble* nv = new GLdouble[3]{coords[0], coords[1], coords[2]};
    if (gCurTess) gCurTess->allocs.push_back(nv);
    *outData = nv;
}

static void CALLBACK tessEndCB() {
    if (!gCurTess) return;
    const auto& s = gCurTess->scratch;
    if (s.size() < 3) return;
    if (gCurTess->curMode == GL_TRIANGLES) {
        for (size_t i = 0; i + 2 < s.size(); i += 3) {
            gCurTess->outTris.push_back(s[i]);
            gCurTess->outTris.push_back(s[i + 1]);
            gCurTess->outTris.push_back(s[i + 2]);
        }
    } else if (gCurTess->curMode == GL_TRIANGLE_FAN) {
        for (size_t i = 1; i + 1 < s.size(); ++i) {
            gCurTess->outTris.push_back(s[0]);
            gCurTess->outTris.push_back(s[i]);
            gCurTess->outTris.push_back(s[i + 1]);
        }
    } else if (gCurTess->curMode == GL_TRIANGLE_STRIP) {
        for (size_t i = 0; i + 2 < s.size(); ++i) {
            if ((i & 1) == 0) {
                gCurTess->outTris.push_back(s[i]);
                gCurTess->outTris.push_back(s[i + 1]);
                gCurTess->outTris.push_back(s[i + 2]);
            } else {
                gCurTess->outTris.push_back(s[i + 1]);
                gCurTess->outTris.push_back(s[i]);
                gCurTess->outTris.push_back(s[i + 2]);
            }
        }
    }
    gCurTess->scratch.clear();
}

static void CALLBACK tessErrorCB(GLenum err) {
    std::fprintf(stderr, "[GLU Tess Error] %s\n", (const char*)gluErrorString(err));
}

static TessTriMesh tessellatePolygonWithHoles(const std::vector<Vec2>& outerCCW,
                                              const std::vector<std::vector<Vec2>>& holesCW) {
    TessCollector col;
    gCurTess = &col;

    GLUtesselator* tess = gluNewTess();
    gluTessProperty(tess, GLU_TESS_WINDING_RULE, GLU_TESS_WINDING_ODD);
    gluTessNormal(tess, 0.0, 0.0, 1.0);
    gluTessCallback(tess, GLU_TESS_BEGIN,   (TessFuncPtr)tessBeginCB);
    gluTessCallback(tess, GLU_TESS_VERTEX,  (TessFuncPtr)tessVertexCB);
    gluTessCallback(tess, GLU_TESS_COMBINE, (TessFuncPtr)tessCombineCB);
    gluTessCallback(tess, GLU_TESS_END,     (TessFuncPtr)tessEndCB);
    gluTessCallback(tess, GLU_TESS_ERROR,   (TessFuncPtr)tessErrorCB);

    std::vector<std::vector<GLdouble>> storage;
    size_t totalVerts = outerCCW.size();
    for (const auto& h : holesCW) totalVerts += h.size();
    storage.reserve(totalVerts);

    auto pushContour = [&](const std::vector<Vec2>& pts) {
        size_t base = storage.size();
        storage.resize(base + pts.size());
        gluTessBeginContour(tess);
        for (size_t i = 0; i < pts.size(); ++i) {
            storage[base + i] = {(GLdouble)pts[i].x, (GLdouble)pts[i].y, 0.0};
            gluTessVertex(tess, storage[base + i].data(), storage[base + i].data());
        }
        gluTessEndContour(tess);
    };

    gluTessBeginPolygon(tess, nullptr);
    pushContour(outerCCW);
    for (const auto& h : holesCW) pushContour(h);
    gluTessEndPolygon(tess);

    gluDeleteTess(tess);
    for (GLdouble* ptr : col.allocs) delete[] ptr;
    gCurTess = nullptr;

    TessTriMesh mesh;
    mesh.verts.swap(col.outTris);
    return mesh;
}

static inline Vec3 v3MirrorX(const Vec3& v) { return {-v.x, v.y, v.z}; }

static inline Vec3 xydToGl(const float p[3]) {
    return {p[0], p[1], -p[2]};
}

// ============================================================================
// Core Reusable Geometry Helpers
// ============================================================================
static void evalBernstein(int order, float t, float* b, float* db) {
    float s = 1.0f - t;
    if (order == 3) {
        b[0] = s*s;    b[1] = 2*s*t;        b[2] = t*t;
        db[0] = -2*s;  db[1] = 2*(s - t);   db[2] = 2*t;
    } else { // order == 4 (cubic)
        b[0] = s*s*s;   b[1] = 3*s*s*t;     b[2] = 3*s*t*t;   b[3] = t*t*t;
        db[0] = -3*s*s; db[1] = 3*s*s - 6*s*t; db[2] = 6*s*t - 3*t*t; db[3] = 3*t*t;
    }
}

void evalBezierPatch(const GLfloat* ctrl, int uOrder, int vOrder,
                     float u, float v, Vec3& outP, Vec3& outSu, Vec3& outSv) {
    float bu[4], dbu[4], bv[4], dbv[4];
    evalBernstein(uOrder, u, bu, dbu);
    evalBernstein(vOrder, v, bv, dbv);
    outP = {0, 0, 0}; outSu = {0, 0, 0}; outSv = {0, 0, 0};
    for (int j = 0; j < vOrder; ++j) {
        for (int i = 0; i < uOrder; ++i) {
            const GLfloat* c = ctrl + (j * uOrder + i) * 3;
            float w = bv[j] * bu[i], wu = bv[j] * dbu[i], wv = dbv[j] * bu[i];
            outP.x  += w  * c[0]; outP.y  += w  * c[1]; outP.z  += w  * c[2];
            outSu.x += wu * c[0]; outSu.y += wu * c[1]; outSu.z += wu * c[2];
            outSv.x += wv * c[0]; outSv.y += wv * c[1]; outSv.z += wv * c[2];
        }
    }
}

void mirrorPatchX4x4(const GLfloat src[4][4][3], GLfloat dst[4][4][3]) {
    // Mirror X and reverse u so Su x Sv keeps pointing -Z outward on BOTH sides!
    for (int v = 0; v < 4; ++v) {
        for (int u = 0; u < 4; ++u) {
            dst[v][3 - u][0] = -src[v][u][0];
            dst[v][3 - u][1] =  src[v][u][1];
            dst[v][3 - u][2] =  src[v][u][2];
        }
    }
}

void drawLoftStrip(const std::vector<Vec3>& ringA,
                   const std::vector<Vec3>& ringB,
                   bool closedLoop,
                   bool flipWinding,
                   bool smoothNormals) {
    size_t n = ringA.size();
    if (n != ringB.size() || n < 2) return;
    size_t segs = closedLoop ? n : (n - 1);

    std::vector<Vec3> nA, nB;
    if (smoothNormals) {
        nA.assign(n, {0, 0, 0});
        nB.assign(n, {0, 0, 0});
        for (size_t i = 0; i < segs; ++i) {
            size_t j = (i + 1) % n;
            Vec3 p0 = ringA[i], p1 = ringA[j], p3 = ringB[i];
            Vec3 fn = flipWinding
                ? v3Norm(v3Cross(v3Sub(p3, p0), v3Sub(p1, p0)))
                : v3Norm(v3Cross(v3Sub(p1, p0), v3Sub(p3, p0)));
            nA[i].x += fn.x; nA[i].y += fn.y; nA[i].z += fn.z;
            nA[j].x += fn.x; nA[j].y += fn.y; nA[j].z += fn.z;
            nB[i].x += fn.x; nB[i].y += fn.y; nB[i].z += fn.z;
            nB[j].x += fn.x; nB[j].y += fn.y; nB[j].z += fn.z;
        }
        for (size_t i = 0; i < n; ++i) {
            nA[i] = v3Norm(nA[i]);
            nB[i] = v3Norm(nB[i]);
        }
    }

    auto emitTri = [&](const Vec3& a, const Vec3& b, const Vec3& c,
                       const Vec3* na, const Vec3* nb, const Vec3* nc) {
        if (!smoothNormals) {
            Vec3 fn = v3Norm(v3Cross(v3Sub(b, a), v3Sub(c, a)));
            glNormal3f(fn.x, fn.y, fn.z);
            glVertex3f(a.x, a.y, a.z);
            glVertex3f(b.x, b.y, b.z);
            glVertex3f(c.x, c.y, c.z);
        } else {
            glNormal3f(na->x, na->y, na->z); glVertex3f(a.x, a.y, a.z);
            glNormal3f(nb->x, nb->y, nb->z); glVertex3f(b.x, b.y, b.z);
            glNormal3f(nc->x, nc->y, nc->z); glVertex3f(c.x, c.y, c.z);
        }
    };

    glBegin(GL_TRIANGLES);
    for (size_t i = 0; i < segs; ++i) {
        size_t j = (i + 1) % n;
        const Vec3& p0 = ringA[i];
        const Vec3& p1 = ringA[j];
        const Vec3& p2 = ringB[j];
        const Vec3& p3 = ringB[i];
        if (!flipWinding) {
            emitTri(p0, p1, p2, smoothNormals ? &nA[i] : nullptr, smoothNormals ? &nA[j] : nullptr, smoothNormals ? &nB[j] : nullptr);
            emitTri(p0, p2, p3, smoothNormals ? &nA[i] : nullptr, smoothNormals ? &nB[j] : nullptr, smoothNormals ? &nB[i] : nullptr);
        } else {
            emitTri(p0, p3, p2, smoothNormals ? &nA[i] : nullptr, smoothNormals ? &nB[i] : nullptr, smoothNormals ? &nB[j] : nullptr);
            emitTri(p0, p2, p1, smoothNormals ? &nA[i] : nullptr, smoothNormals ? &nB[j] : nullptr, smoothNormals ? &nA[j] : nullptr);
        }
    }
    glEnd();
}

void drawLoftGrid(const std::vector<std::vector<Vec3>>& rows,
                  bool flipWinding,
                  const std::vector<Vec3>* overrideFirstRowNormals,
                  const std::vector<Vec3>* overrideLastRowNormals,
                  const std::vector<Vec3>* overrideLeftColNormals,
                  const std::vector<Vec3>* overrideRightColNormals) {
    size_t numR = rows.size();
    if (numR < 2) return;
    size_t numC = rows[0].size();
    if (numC < 2) return;

    // Accumulate true grid-wide vertex normals across ALL rows & columns (eliminates horizontal banding!)
    std::vector<std::vector<Vec3>> nrm(numR, std::vector<Vec3>(numC, {0, 0, 0}));
    auto accumTri = [&](size_t r0, size_t c0, size_t r1, size_t c1, size_t r2, size_t c2) {
        const Vec3& a = rows[r0][c0];
        const Vec3& b = rows[r1][c1];
        const Vec3& c = rows[r2][c2];
        Vec3 fn = v3Cross(v3Sub(b, a), v3Sub(c, a)); // area-weighted normal!
        nrm[r0][c0].x += fn.x; nrm[r0][c0].y += fn.y; nrm[r0][c0].z += fn.z;
        nrm[r1][c1].x += fn.x; nrm[r1][c1].y += fn.y; nrm[r1][c1].z += fn.z;
        nrm[r2][c2].x += fn.x; nrm[r2][c2].y += fn.y; nrm[r2][c2].z += fn.z;
    };

    for (size_t r = 0; r + 1 < numR; ++r) {
        for (size_t c = 0; c + 1 < numC; ++c) {
            if (!flipWinding) {
                accumTri(r, c, r, c + 1, r + 1, c + 1);
                accumTri(r, c, r + 1, c + 1, r + 1, c);
            } else {
                accumTri(r, c, r + 1, c, r + 1, c + 1);
                accumTri(r, c, r + 1, c + 1, r, c + 1);
            }
        }
    }
    for (size_t r = 0; r < numR; ++r) {
        for (size_t c = 0; c < numC; ++c) {
            nrm[r][c] = v3Norm(nrm[r][c]);
        }
    }
    if (overrideLeftColNormals && overrideLeftColNormals->size() == numR) {
        for (size_t r = 0; r < numR; ++r) {
            const Vec3& o = (*overrideLeftColNormals)[r];
            if (o.x*o.x + o.y*o.y + o.z*o.z > 0.25f) nrm[r][0] = o;
        }
    }
    if (overrideRightColNormals && overrideRightColNormals->size() == numR) {
        for (size_t r = 0; r < numR; ++r) {
            const Vec3& o = (*overrideRightColNormals)[r];
            if (o.x*o.x + o.y*o.y + o.z*o.z > 0.25f) nrm[r][numC - 1] = o;
        }
    }
    if (overrideFirstRowNormals && overrideFirstRowNormals->size() == numC) {
        // Exact G1 seam continuity where rear flank meets Bezier patch!
        for (size_t c = 0; c < numC; ++c) {
            nrm[0][c] = (*overrideFirstRowNormals)[c];
        }
    }
    if (overrideLastRowNormals && overrideLastRowNormals->size() == numC) {
        for (size_t c = 0; c < numC; ++c) {
            nrm[numR - 1][c] = (*overrideLastRowNormals)[c];
        }
    }

    auto emitV = [&](size_t r, size_t c) {
        const Vec3& n = nrm[r][c];
        const Vec3& p = rows[r][c];
        glNormal3f(n.x, n.y, n.z);
        glTexCoord2f(p.x * 0.14f, p.y * 0.14f);
        glVertex3f(p.x, p.y, p.z);
    };

    glBegin(GL_TRIANGLES);
    for (size_t r = 0; r + 1 < numR; ++r) {
        for (size_t c = 0; c + 1 < numC; ++c) {
            if (!flipWinding) {
                emitV(r, c); emitV(r, c + 1);     emitV(r + 1, c + 1);
                emitV(r, c); emitV(r + 1, c + 1); emitV(r + 1, c);
            } else {
                emitV(r, c); emitV(r + 1, c);     emitV(r + 1, c + 1);
                emitV(r, c); emitV(r + 1, c + 1); emitV(r, c + 1);
            }
        }
    }
    glEnd();
}

void drawBezierPatch(const GLfloat* ctrl, int uOrder, int vOrder,
                     int uSteps, int vSteps,
                     bool withTexCoords, bool showCtrl, bool showNrm, bool shadowPass) {
    if (!shadowPass && withTexCoords) {
        const GLfloat* p00 = ctrl, *p10 = ctrl + (uOrder - 1) * 3;
        const GLfloat* p01 = ctrl + (vOrder - 1) * uOrder * 3, *p11 = p01 + (uOrder - 1) * 3;
        GLfloat texCtrl[2][2][2] = {{{p00[0]*0.14f, p00[1]*0.14f}, {p10[0]*0.14f, p10[1]*0.14f}},
                                    {{p01[0]*0.14f, p01[1]*0.14f}, {p11[0]*0.14f, p11[1]*0.14f}}};
        glMap2f(GL_MAP2_TEXTURE_COORD_2, 0.0f, 1.0f, 2, 2, 0.0f, 1.0f, 4, 2, &texCtrl[0][0][0]);
        glEnable(GL_MAP2_TEXTURE_COORD_2);
    }

    glMap2f(GL_MAP2_VERTEX_3, 0.0f, 1.0f, 3, uOrder, 0.0f, 1.0f, 3 * uOrder, vOrder, ctrl);
    glEnable(GL_MAP2_VERTEX_3);
    glEnable(GL_AUTO_NORMAL);

    // OpenGL 2.1 sec 5.1 canonical fix:
    // GL_AUTO_NORMAL computes (Su x Sv), while glEvalMesh2 emits (Sv x Su) for ascending grids.
    // Reversing ONLY V traversal aligns CCW front-face winding with GL_AUTO_NORMAL (zero culling bugs!).
    glMapGrid2f(uSteps, 0.0f, 1.0f, vSteps, 1.0f, 0.0f);
    glEvalMesh2(GL_FILL, 0, uSteps, 0, vSteps);

    glDisable(GL_AUTO_NORMAL);
    glDisable(GL_MAP2_VERTEX_3);

    if (!shadowPass && withTexCoords) {
        glDisable(GL_MAP2_TEXTURE_COORD_2);
    }

    if (shadowPass) return;

    if (showCtrl || showNrm) {
        glPushAttrib(GL_ENABLE_BIT | GL_LIGHTING_BIT | GL_CURRENT_BIT | GL_LINE_BIT | GL_POINT_BIT);
        glDisable(GL_LIGHTING);
        glDisable(GL_TEXTURE_2D);

        if (showCtrl) {
            glColor3f(1.0f, 0.52f, 0.14f);
            glLineWidth(1.4f);
            for (int v = 0; v < vOrder; ++v) {
                glBegin(GL_LINE_STRIP);
                for (int u = 0; u < uOrder; ++u) glVertex3fv(ctrl + (v * uOrder + u) * 3);
                glEnd();
            }
            for (int u = 0; u < uOrder; ++u) {
                glBegin(GL_LINE_STRIP);
                for (int v = 0; v < vOrder; ++v) glVertex3fv(ctrl + (v * uOrder + u) * 3);
                glEnd();
            }
            glPointSize(5.5f);
            glColor3f(1.0f, 0.90f, 0.25f);
            glBegin(GL_POINTS);
            for (int v = 0; v < vOrder; ++v)
                for (int u = 0; u < uOrder; ++u)
                    glVertex3fv(ctrl + (v * uOrder + u) * 3);
            glEnd();
        }

        if (showNrm) {
            glColor3f(0.15f, 0.85f, 0.95f);
            glLineWidth(1.3f);
            glBegin(GL_LINES);
            for (int iv = 0; iv <= 4; ++iv) {
                for (int iu = 0; iu <= 4; ++iu) {
                    Vec3 p, su, sv;
                    evalBezierPatch(ctrl, uOrder, vOrder, iu / 4.0f, iv / 4.0f, p, su, sv);
                    Vec3 n = v3Norm(v3Cross(su, sv));
                    glVertex3f(p.x, p.y, p.z);
                    glVertex3f(p.x + n.x * 5.0f, p.y + n.y * 5.0f, p.z + n.z * 5.0f);
                }
            }
            glEnd();
        }

        glPopAttrib();
    }
}

void drawExtrudedPolyWalls(const std::vector<Vec2>& ringA, float zA,
                           const std::vector<Vec2>& ringB, float zB,
                           bool inwardNormals) {
    if (ringA.size() != ringB.size() || ringA.size() < 3) return;
    std::vector<Vec3> a3, b3;
    a3.reserve(ringA.size()); b3.reserve(ringB.size());
    for (size_t i = 0; i < ringA.size(); ++i) {
        a3.push_back({ringA[i].x, ringA[i].y, zA});
        b3.push_back({ringB[i].x, ringB[i].y, zB});
    }
    drawLoftStrip(a3, b3, true, !inwardNormals, false);
}

void drawConcaveCapZ(const std::vector<Vec2>& poly, float z, bool flipNormal) {
    if (poly.size() < 3) return;
    TessTriMesh mesh = tessellatePolygonWithHoles(poly, {});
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

void drawConvexCap(const std::vector<Vec2>& poly, float z, bool flipNormal) {
    if (poly.size() < 3) return;
    glBegin(GL_POLYGON);
    if (!flipNormal) {
        glNormal3f(0.0f, 0.0f, 1.0f);
        for (const auto& p : poly) glVertex3f(p.x, p.y, z);
    } else {
        glNormal3f(0.0f, 0.0f, -1.0f);
        for (int i = (int)poly.size() - 1; i >= 0; --i) glVertex3f(poly[i].x, poly[i].y, z);
    }
    glEnd();
}

void drawBeveledBox(float w, float h, float d, float bevel) {
    float hw = w * 0.5f, hh = h * 0.5f, hd = d * 0.5f;
    float bw = std::max(0.05f, hw - bevel);
    float bh = std::max(0.05f, hh - bevel);
    std::vector<Vec2> topR = {{-bw, -bh}, {bw, -bh}, {bw, bh}, {-bw, bh}};
    std::vector<Vec2> midR = {{-hw, -hh}, {hw, -hh}, {hw, hh}, {-hw, hh}};
    drawConvexCap(topR,  hd, false);
    drawExtrudedPolyWalls(topR,  hd, midR,  hd - bevel, false);
    drawExtrudedPolyWalls(midR,  hd - bevel, midR, -hd + bevel, false);
    drawExtrudedPolyWalls(midR, -hd + bevel, topR, -hd, false);
    drawConvexCap(topR, -hd, true);
}

// ============================================================================
// R20 Compact Half-Shell + 4x4 Bezier Waist Tables (mm, XYD: Z = -D in OpenGL)
// Generated offline by scratch/m1/extract_r20_stations.py
// ============================================================================
static const float kR20MainFront[14][7][3] = {
    {{0.000f,-21.600f,2.716f}, {33.500f,-21.600f,2.716f}, {42.207f,-21.600f,3.211f}, {76.078f,-21.600f,17.708f}, {77.518f,-21.600f,20.800f}, {78.038f,-21.600f,23.570f}, {78.078f,-21.600f,24.150f}},
    {{0.000f,-21.000f,2.134f}, {24.000f,-21.000f,2.134f}, {41.383f,-21.000f,2.619f}, {75.979f,-21.000f,17.426f}, {77.419f,-21.000f,20.501f}, {77.939f,-21.000f,23.256f}, {77.979f,-21.000f,23.833f}},
    {{0.000f,-18.800f,0.000f}, {24.000f,-18.800f,0.000f}, {37.322f,-18.800f,0.000f}, {75.600f,-18.800f,16.383f}, {77.040f,-18.800f,19.439f}, {77.560f,-18.800f,22.177f}, {77.600f,-18.800f,22.750f}},
    {{0.000f,-3.000f,0.000f}, {24.000f,-3.000f,0.000f}, {52.095f,-3.000f,0.000f}, {71.929f,-3.000f,8.489f}, {73.369f,-3.000f,12.061f}, {73.889f,-3.000f,15.261f}, {73.929f,-3.000f,15.931f}},
    {{0.000f,4.000f,0.000f}, {24.000f,4.000f,0.000f}, {58.640f,4.000f,0.000f}, {70.011f,4.000f,4.867f}, {71.451f,4.000f,9.363f}, {71.971f,4.000f,13.390f}, {72.011f,4.000f,14.233f}},
    {{0.000f,10.000f,0.000f}, {24.000f,10.000f,0.000f}, {64.250f,10.000f,0.000f}, {68.319f,10.000f,1.741f}, {69.759f,10.000f,7.487f}, {70.279f,10.000f,12.635f}, {70.319f,10.000f,13.712f}},
    {{0.000f,13.000f,0.000f}, {24.000f,13.000f,0.000f}, {65.190f,13.000f,0.000f}, {67.455f,13.000f,1.876f}, {68.906f,13.000f,7.621f}, {69.435f,13.000f,12.767f}, {69.477f,13.000f,13.844f}},
    {{0.000f,18.000f,0.000f}, {24.000f,18.000f,0.000f}, {63.759f,18.000f,0.000f}, {65.540f,18.000f,4.862f}, {67.190f,18.000f,9.868f}, {67.996f,18.000f,13.641f}, {68.059f,18.000f,14.279f}},
    {{0.000f,21.000f,0.000f}, {24.000f,21.000f,0.000f}, {62.901f,21.000f,0.000f}, {64.401f,21.000f,5.919f}, {66.280f,21.000f,10.019f}, {67.131f,21.000f,14.078f}, {67.179f,21.000f,14.587f}},
    {{0.000f,23.000f,0.000f}, {24.000f,23.000f,0.000f}, {62.328f,23.000f,0.000f}, {63.773f,23.000f,5.742f}, {65.677f,23.000f,9.803f}, {66.528f,23.000f,14.267f}, {66.573f,23.000f,14.767f}},
    {{0.000f,26.000f,0.000f}, {24.000f,26.000f,0.000f}, {61.470f,26.000f,0.000f}, {62.827f,26.000f,4.259f}, {64.731f,26.000f,9.076f}, {65.582f,26.000f,14.463f}, {65.627f,26.000f,14.963f}},
    {{0.000f,29.000f,0.000f}, {24.000f,29.000f,0.000f}, {60.530f,29.000f,0.000f}, {61.718f,29.000f,2.052f}, {63.622f,29.000f,7.798f}, {64.473f,29.000f,14.320f}, {64.518f,29.000f,14.820f}},
    {{0.000f,32.000f,0.000f}, {24.000f,32.000f,0.000f}, {59.570f,32.000f,0.000f}, {60.190f,32.000f,0.612f}, {62.094f,32.000f,6.884f}, {62.945f,32.000f,14.050f}, {62.990f,32.000f,14.550f}},
    {{0.000f,39.000f,0.000f}, {24.000f,39.000f,0.000f}, {58.780f,35.413f,0.000f}, {58.800f,35.400f,0.612f}, {60.704f,34.162f,6.637f}, {61.555f,33.609f,13.500f}, {61.600f,33.580f,14.000f}},
};
static const float kR20MainBack[14][13][3] = {
    {{0.000f,-21.600f,29.000f}, {24.000f,-21.600f,29.000f}, {28.750f,-21.600f,29.000f}, {33.500f,-21.600f,29.000f}, {37.000f,-21.600f,29.570f}, {40.500f,-21.600f,31.760f}, {44.000f,-21.600f,34.780f}, {49.848f,-21.600f,37.751f}, {55.696f,-21.600f,40.722f}, {71.578f,-21.600f,41.880f}, {76.978f,-21.600f,32.838f}, {77.528f,-21.600f,28.494f}, {78.078f,-21.600f,24.150f}},
    {{0.000f,-21.000f,29.000f}, {24.000f,-21.000f,29.000f}, {28.750f,-21.000f,29.000f}, {33.500f,-21.000f,29.000f}, {37.000f,-21.000f,29.570f}, {40.500f,-21.000f,31.760f}, {44.000f,-21.000f,34.780f}, {49.755f,-21.000f,37.675f}, {55.510f,-21.000f,40.571f}, {71.479f,-21.000f,41.721f}, {76.879f,-21.000f,32.598f}, {77.429f,-21.000f,28.216f}, {77.979f,-21.000f,23.833f}},
    {{0.000f,-18.800f,29.000f}, {24.000f,-18.800f,29.000f}, {28.750f,-18.800f,29.000f}, {33.500f,-18.800f,29.000f}, {37.000f,-18.800f,29.570f}, {40.500f,-18.800f,31.760f}, {44.000f,-18.800f,34.780f}, {49.414f,-18.800f,37.426f}, {54.828f,-18.800f,40.072f}, {71.100f,-18.800f,41.137f}, {76.500f,-18.800f,31.760f}, {77.050f,-18.800f,27.255f}, {77.600f,-18.800f,22.750f}},
    {{0.000f,-3.000f,29.000f}, {24.000f,-3.000f,29.000f}, {28.750f,-3.000f,29.000f}, {33.500f,-3.000f,29.000f}, {37.000f,-3.000f,29.560f}, {40.500f,-3.000f,31.692f}, {44.000f,-3.000f,34.133f}, {46.965f,-3.000f,35.615f}, {49.930f,-3.000f,37.096f}, {67.429f,-3.000f,36.996f}, {72.829f,-3.000f,26.253f}, {73.379f,-3.000f,21.092f}, {73.929f,-3.000f,15.931f}},
    {{0.000f,4.000f,29.000f}, {24.000f,4.000f,29.000f}, {28.750f,4.000f,29.000f}, {33.500f,4.000f,29.000f}, {37.000f,4.000f,29.560f}, {40.500f,4.000f,31.661f}, {44.000f,4.000f,33.120f}, {46.300f,4.000f,33.870f}, {48.600f,4.000f,34.620f}, {65.511f,4.000f,34.520f}, {70.911f,4.000f,24.174f}, {71.461f,4.000f,19.204f}, {72.011f,4.000f,14.233f}},
    {{0.000f,10.000f,29.000f}, {24.000f,10.000f,29.000f}, {28.750f,10.000f,29.016f}, {33.500f,10.000f,29.133f}, {37.000f,10.000f,29.744f}, {40.500f,10.000f,30.622f}, {44.000f,10.000f,30.950f}, {45.800f,10.000f,31.355f}, {47.600f,10.000f,31.761f}, {63.600f,10.000f,31.640f}, {69.219f,10.000f,22.556f}, {69.769f,10.000f,18.134f}, {70.319f,10.000f,13.712f}},
    {{0.000f,13.000f,29.000f}, {24.000f,13.000f,29.000f}, {28.750f,13.000f,29.015f}, {33.500f,13.000f,29.529f}, {37.000f,13.000f,30.138f}, {40.500f,13.000f,30.670f}, {44.000f,13.000f,30.140f}, {45.600f,13.000f,30.545f}, {47.200f,13.000f,30.952f}, {62.650f,13.000f,30.679f}, {67.885f,13.000f,22.463f}, {68.756f,13.000f,18.133f}, {69.477f,13.000f,13.844f}},
    {{0.000f,18.000f,29.000f}, {24.000f,18.000f,29.000f}, {28.750f,18.000f,29.018f}, {33.500f,18.000f,29.625f}, {37.000f,18.000f,30.349f}, {40.500f,18.000f,31.007f}, {44.000f,18.000f,30.800f}, {45.450f,18.000f,31.065f}, {46.900f,18.000f,31.330f}, {61.150f,18.000f,30.973f}, {64.625f,18.000f,24.230f}, {67.377f,18.000f,18.695f}, {68.059f,18.000f,14.279f}},
    {{0.000f,21.000f,29.000f}, {24.000f,21.000f,29.000f}, {28.750f,21.000f,29.029f}, {33.500f,21.000f,29.979f}, {37.000f,21.000f,31.079f}, {40.500f,21.000f,32.062f}, {44.000f,21.000f,32.000f}, {45.450f,21.000f,32.250f}, {46.900f,21.000f,32.500f}, {60.200f,21.000f,31.975f}, {62.991f,21.000f,26.301f}, {66.824f,21.000f,19.361f}, {67.179f,21.000f,14.587f}},
    {{0.000f,23.000f,29.000f}, {24.000f,23.000f,29.000f}, {28.750f,23.000f,29.047f}, {33.500f,23.000f,30.453f}, {37.000f,23.000f,31.984f}, {40.500f,23.000f,33.304f}, {44.000f,23.000f,33.250f}, {45.500f,23.000f,33.500f}, {47.000f,23.000f,33.750f}, {59.650f,23.000f,33.141f}, {62.323f,23.000f,27.993f}, {66.253f,23.000f,19.917f}, {66.573f,23.000f,14.767f}},
    {{0.000f,26.000f,29.000f}, {24.000f,26.000f,29.000f}, {28.750f,26.000f,29.078f}, {33.500f,26.000f,31.264f}, {37.000f,26.000f,33.507f}, {40.500f,26.000f,35.372f}, {44.000f,26.000f,35.150f}, {45.600f,26.000f,35.495f}, {47.200f,26.000f,35.840f}, {59.050f,26.000f,35.175f}, {61.910f,26.000f,30.322f}, {65.307f,26.000f,20.714f}, {65.627f,26.000f,14.963f}},
    {{0.000f,29.000f,29.000f}, {24.000f,29.000f,29.000f}, {28.750f,29.000f,29.095f}, {33.500f,29.000f,31.756f}, {37.000f,29.000f,34.487f}, {40.500f,29.000f,36.757f}, {44.000f,29.000f,36.850f}, {45.750f,29.000f,37.090f}, {47.500f,29.000f,37.330f}, {58.450f,29.000f,36.304f}, {61.397f,29.000f,31.126f}, {64.198f,29.000f,20.929f}, {64.518f,29.000f,14.820f}},
    {{0.000f,32.000f,29.000f}, {24.000f,32.000f,29.000f}, {28.750f,32.000f,29.078f}, {33.500f,32.000f,31.622f}, {37.000f,32.000f,34.456f}, {40.500f,32.000f,36.947f}, {44.000f,32.000f,37.800f}, {45.900f,32.000f,37.870f}, {47.800f,32.000f,37.940f}, {57.800f,32.000f,36.435f}, {60.466f,32.000f,31.363f}, {62.670f,32.000f,20.668f}, {62.990f,32.000f,14.550f}},
    {{0.000f,39.000f,29.000f}, {24.000f,39.000f,29.000f}, {28.750f,39.074f,29.039f}, {33.500f,39.552f,30.698f}, {37.000f,40.000f,32.729f}, {40.500f,39.946f,34.617f}, {44.000f,39.739f,35.620f}, {45.900f,39.420f,35.630f}, {47.800f,39.030f,35.635f}, {57.800f,36.050f,34.000f}, {59.776f,34.766f,29.620f}, {61.399f,33.711f,19.500f}, {61.600f,33.580f,14.000f}},
};
static const float kR20TopSeam[11][3] = {
    {0.000f,39.000f,5.650f},
    {24.000f,39.000f,5.650f},
    {28.750f,39.074f,5.783f},
    {33.500f,39.552f,6.183f},
    {37.000f,40.000f,6.648f},
    {40.500f,39.946f,7.258f},
    {44.000f,39.739f,8.012f},
    {47.500f,39.108f,8.912f},
    {51.000f,38.251f,9.956f},
    {57.800f,36.050f,12.398f},
    {61.600f,33.580f,14.000f},
};
static const float kR20GripFront[8][6][3] = {
    {{36.954f,-22.864f,3.827f}, {43.257f,-22.771f,4.129f}, {76.158f,-22.203f,17.983f}, {77.621f,-22.243f,21.336f}, {78.119f,-22.243f,23.990f}, {78.158f,-22.243f,24.546f}},
    {{39.987f,-25.393f,6.048f}, {45.239f,-25.113f,5.915f}, {76.318f,-23.408f,18.534f}, {77.828f,-23.530f,22.406f}, {78.283f,-23.530f,24.830f}, {78.318f,-23.530f,25.337f}},
    {{41.176f,-26.657f,7.160f}, {46.181f,-26.283f,6.786f}, {76.398f,-24.010f,18.809f}, {77.931f,-24.173f,22.942f}, {78.365f,-24.173f,25.250f}, {78.398f,-24.173f,25.733f}},
    {{43.492f,-29.185f,9.389f}, {47.997f,-28.625f,8.501f}, {76.558f,-25.215f,19.360f}, {78.138f,-25.460f,24.013f}, {78.528f,-25.460f,26.090f}, {78.558f,-25.460f,26.525f}},
    {{46.949f,-32.977f,12.753f}, {50.627f,-32.138f,11.032f}, {76.798f,-27.023f,20.186f}, {78.448f,-27.390f,25.619f}, {78.773f,-27.390f,27.350f}, {78.798f,-27.390f,27.712f}},
    {{51.557f,-38.034f,17.299f}, {54.186f,-36.821f,14.429f}, {77.119f,-29.433f,21.288f}, {78.862f,-29.963f,27.760f}, {79.101f,-29.963f,29.030f}, {79.119f,-29.963f,29.296f}},
    {{55.013f,-41.827f,20.773f}, {57.083f,-40.333f,17.075f}, {77.359f,-31.240f,22.114f}, {79.173f,-31.893f,29.367f}, {79.346f,-31.893f,30.290f}, {79.359f,-31.893f,30.483f}},
    {{64.230f,-51.940f,30.430f}, {65.626f,-49.700f,24.480f}, {78.000f,-36.060f,24.317f}, {80.000f,-37.040f,33.650f}, {80.000f,-37.040f,33.650f}, {80.000f,-37.040f,33.650f}},
};
static const float kR20GripRear[8][10][3] = {
    {{36.954f,-22.864f,29.473f}, {39.938f,-22.838f,31.121f}, {42.922f,-22.804f,33.505f}, {45.906f,-22.758f,35.624f}, {50.956f,-22.660f,38.250f}, {56.005f,-22.539f,40.870f}, {71.662f,-22.079f,42.015f}, {77.065f,-22.243f,33.119f}, {77.611f,-22.243f,28.832f}, {78.158f,-22.243f,24.546f}},
    {{39.987f,-25.393f,30.526f}, {42.585f,-25.307f,32.266f}, {45.184f,-25.200f,34.342f}, {47.782f,-25.059f,36.224f}, {52.203f,-24.770f,38.718f}, {56.623f,-24.418f,41.189f}, {71.830f,-23.038f,42.318f}, {77.250f,-23.530f,33.617f}, {77.784f,-23.530f,29.477f}, {78.318f,-23.530f,25.337f}},
    {{41.176f,-26.657f,30.378f}, {43.636f,-26.537f,32.163f}, {46.096f,-26.392f,34.113f}, {48.556f,-26.202f,36.226f}, {52.744f,-25.820f,38.812f}, {56.932f,-25.358f,41.375f}, {71.915f,-23.517f,42.484f}, {77.348f,-24.173f,33.834f}, {77.873f,-24.173f,29.784f}, {78.398f,-24.173f,25.733f}},
    {{43.492f,-29.185f,28.380f}, {45.685f,-28.992f,30.178f}, {47.879f,-28.763f,32.705f}, {50.073f,-28.473f,35.527f}, {53.812f,-27.909f,38.651f}, {57.550f,-27.237f,41.800f}, {72.083f,-24.475f,42.837f}, {77.553f,-25.460f,34.203f}, {78.056f,-25.460f,30.364f}, {78.558f,-25.460f,26.525f}},
    {{46.949f,-32.977f,23.166f}, {48.746f,-32.654f,25.848f}, {50.543f,-32.287f,29.416f}, {52.339f,-31.844f,33.296f}, {55.409f,-31.017f,37.726f}, {58.478f,-30.055f,42.441f}, {72.336f,-25.913f,43.400f}, {77.886f,-27.390f,34.595f}, {78.342f,-27.390f,31.154f}, {78.798f,-27.390f,27.712f}},
    {{51.557f,-38.034f,21.336f}, {52.825f,-37.504f,24.511f}, {54.093f,-36.928f,28.344f}, {55.361f,-36.271f,32.407f}, {57.538f,-35.114f,37.472f}, {59.714f,-33.812f,42.965f}, {72.673f,-27.829f,44.152f}, {78.376f,-29.963f,34.817f}, {78.748f,-29.963f,32.056f}, {79.119f,-29.963f,29.296f}},
    {{55.013f,-41.827f,22.672f}, {55.885f,-41.116f,25.770f}, {56.756f,-40.364f,29.346f}, {57.628f,-39.540f,33.089f}, {59.135f,-38.150f,37.955f}, {60.641f,-36.631f,43.249f}, {72.926f,-29.267f,44.668f}, {78.779f,-31.893f,34.757f}, {79.069f,-31.893f,32.620f}, {79.359f,-31.893f,30.483f}},
    {{64.230f,-51.940f,30.430f}, {64.044f,-50.641f,32.622f}, {63.858f,-49.342f,34.813f}, {63.672f,-48.043f,37.005f}, {63.393f,-46.094f,40.292f}, {63.114f,-44.146f,43.580f}, {73.600f,-33.100f,45.540f}, {80.000f,-37.040f,33.650f}, {80.000f,-37.040f,33.650f}, {80.000f,-37.040f,33.650f}},
};
static const float kR20HeelT[3] = {65.020f,-52.820f,30.850f};
static const float kR20HeelC[3] = {63.114f,-44.146f,43.580f};
static const float kR20HeelA[3] = {73.600f,-33.100f,45.540f};
static const float kR20HeelO[3] = {80.000f,-37.040f,33.650f};
static const float kR20HeelP[3] = {64.230f,-51.940f,30.430f};
static const float kR20HeelF[3] = {65.626f,-49.700f,24.480f};
static const float kR20HeelE[3] = {78.000f,-36.060f,24.317f};
static const float kR20WaistLowCtrl[4][4][3] = {
    {{33.500f,10.000f,29.133f}, {37.074f,10.000f,29.484f}, {40.477f,10.000f,30.350f}, {44.000f,10.000f,30.950f}},
    {{33.500f,-0.533f,29.291f}, {37.475f,-0.533f,29.747f}, {40.927f,-0.533f,33.931f}, {44.000f,-0.533f,36.111f}},
    {{33.500f,-11.067f,29.088f}, {35.930f,-11.067f,29.000f}, {39.711f,-11.067f,30.800f}, {44.000f,-11.067f,33.400f}},
    {{33.500f,-21.600f,29.000f}, {37.789f,-21.600f,28.778f}, {41.047f,-21.600f,32.161f}, {44.000f,-21.600f,34.780f}},
};
static const float kR20WaistHighCtrl[4][4][3] = {
    {{33.500f,29.000f,31.537f}, {36.963f,29.000f,33.915f}, {40.295f,29.000f,36.577f}, {44.000f,29.000f,36.715f}},
    {{33.500f,22.667f,31.077f}, {37.185f,22.667f,33.292f}, {41.252f,22.667f,33.679f}, {44.000f,22.667f,33.833f}},
    {{33.500f,16.333f,29.038f}, {36.805f,16.333f,29.326f}, {39.984f,16.333f,28.197f}, {44.000f,16.333f,27.847f}},
    {{33.500f,10.000f,29.133f}, {37.074f,10.000f,29.484f}, {40.477f,10.000f,30.350f}, {44.000f,10.000f,30.950f}},
};
static const float kR20Bumper[7][12][3] = {
    {{30.850f,37.500f,3.000f}, {30.850f,38.837f,3.294f}, {30.850f,39.185f,4.608f}, {30.850f,39.174f,5.996f}, {30.850f,38.275f,6.871f}, {30.850f,36.886f,6.876f}, {30.850f,35.500f,6.779f}, {30.850f,34.126f,6.592f}, {30.850f,33.744f,5.334f}, {30.850f,33.714f,3.945f}, {30.850f,34.730f,3.195f}, {30.850f,36.111f,3.041f}},
    {{34.857f,40.606f,1.413f}, {34.857f,42.099f,2.578f}, {34.857f,42.280f,4.662f}, {34.857f,42.315f,6.756f}, {34.857f,42.202f,8.845f}, {34.857f,40.860f,10.124f}, {34.857f,38.782f,9.890f}, {34.857f,37.018f,9.042f}, {34.857f,36.861f,6.957f}, {34.857f,36.812f,4.863f}, {34.857f,36.915f,2.776f}, {34.857f,38.529f,1.634f}},
    {{39.400f,42.190f,1.400f}, {39.400f,43.682f,2.559f}, {39.400f,43.865f,4.638f}, {39.400f,43.899f,6.727f}, {39.400f,43.785f,8.811f}, {39.400f,42.438f,10.079f}, {39.400f,40.364f,9.845f}, {39.400f,38.603f,9.002f}, {39.400f,38.445f,6.922f}, {39.400f,38.396f,4.834f}, {39.400f,38.500f,2.752f}, {39.400f,40.117f,1.619f}},
    {{44.874f,41.597f,1.492f}, {44.874f,43.087f,2.621f}, {44.874f,43.272f,4.675f}, {44.874f,43.306f,6.739f}, {44.874f,43.185f,8.797f}, {44.874f,41.814f,10.006f}, {44.874f,39.765f,9.776f}, {44.874f,38.013f,8.958f}, {44.874f,37.852f,6.904f}, {44.874f,37.803f,4.840f}, {44.874f,37.912f,2.784f}, {44.874f,39.548f,1.703f}},
    {{50.884f,40.009f,1.661f}, {50.884f,41.498f,2.770f}, {50.884f,41.684f,4.807f}, {50.884f,41.718f,6.855f}, {50.884f,41.592f,8.896f}, {50.884f,40.206f,10.065f}, {50.884f,38.173f,9.838f}, {50.884f,36.427f,9.037f}, {50.884f,36.263f,7.000f}, {50.884f,36.215f,4.952f}, {50.884f,36.336f,2.915f}, {50.884f,37.976f,1.866f}},
    {{55.893f,38.029f,1.998f}, {55.893f,39.518f,3.098f}, {55.893f,39.705f,5.127f}, {55.893f,39.739f,7.167f}, {55.893f,39.610f,9.201f}, {55.893f,38.218f,10.352f}, {55.893f,36.192f,10.125f}, {55.893f,34.448f,9.333f}, {55.893f,34.284f,7.303f}, {55.893f,34.235f,5.263f}, {55.893f,34.361f,3.235f}, {55.893f,36.003f,2.200f}},
    {{59.900f,35.000f,4.400f}, {59.900f,36.364f,4.746f}, {59.900f,36.684f,6.122f}, {59.900f,36.685f,7.558f}, {59.900f,35.877f,8.582f}, {59.900f,34.444f,8.608f}, {59.900f,33.011f,8.500f}, {59.900f,31.597f,8.283f}, {59.900f,31.245f,6.953f}, {59.900f,31.210f,5.518f}, {59.900f,32.140f,4.627f}, {59.900f,33.564f,4.447f}},
};
static const float kR20Trigger[8][16][3] = {
    {{33.700f,37.545f,13.800f}, {33.700f,38.364f,13.812f}, {33.700f,39.181f,13.865f}, {33.700f,39.702f,14.140f}, {33.700f,39.431f,14.896f}, {33.700f,39.033f,15.509f}, {33.700f,38.217f,15.576f}, {33.700f,37.398f,15.594f}, {33.700f,36.579f,15.599f}, {33.700f,35.760f,15.581f}, {33.700f,34.941f,15.545f}, {33.700f,34.219f,15.241f}, {33.700f,34.562f,14.529f}, {33.700f,35.094f,13.936f}, {33.700f,35.907f,13.843f}, {33.700f,36.725f,13.812f}},
    {{37.000f,39.670f,11.650f}, {37.000f,41.860f,13.155f}, {37.000f,41.369f,15.903f}, {37.000f,40.286f,18.545f}, {37.000f,39.539f,21.294f}, {37.000f,39.608f,24.137f}, {37.000f,40.251f,26.918f}, {37.000f,38.755f,28.768f}, {37.000f,35.903f,28.699f}, {37.000f,33.068f,28.382f}, {37.000f,32.054f,26.029f}, {37.000f,32.702f,23.259f}, {37.000f,33.787f,20.617f}, {37.000f,34.835f,17.961f}, {37.000f,35.823f,15.282f}, {37.000f,37.119f,12.756f}},
    {{40.597f,39.678f,11.442f}, {40.597f,41.929f,14.118f}, {40.597f,40.831f,17.804f}, {40.597f,39.585f,21.462f}, {40.597f,39.353f,25.300f}, {40.597f,40.370f,29.023f}, {40.597f,41.600f,32.684f}, {40.597f,39.937f,35.662f}, {40.597f,36.075f,35.666f}, {40.597f,32.237f,35.218f}, {40.597f,30.912f,32.032f}, {40.597f,31.659f,28.246f}, {40.597f,32.923f,24.592f}, {40.597f,34.176f,20.933f}, {40.597f,35.340f,17.244f}, {40.597f,36.704f,13.631f}},
    {{44.045f,39.242f,11.400f}, {44.045f,41.485f,14.198f}, {44.045f,40.349f,17.983f}, {44.045f,39.116f,21.753f}, {44.045f,38.969f,25.698f}, {44.045f,40.050f,29.512f}, {44.045f,41.214f,33.298f}, {44.045f,39.619f,36.496f}, {44.045f,35.655f,36.521f}, {44.045f,31.718f,36.035f}, {44.045f,30.484f,32.671f}, {44.045f,31.235f,28.780f}, {44.045f,32.494f,25.014f}, {44.045f,33.739f,21.243f}, {44.045f,34.895f,17.443f}, {44.045f,36.246f,13.714f}},
    {{48.355f,38.371f,11.529f}, {48.355f,40.610f,14.222f}, {48.355f,39.494f,17.918f}, {48.355f,38.261f,21.594f}, {48.355f,38.064f,25.447f}, {48.355f,39.102f,29.178f}, {48.355f,40.314f,32.858f}, {48.355f,38.643f,35.864f}, {48.355f,34.768f,35.870f}, {48.355f,30.918f,35.417f}, {48.355f,29.606f,32.206f}, {48.355f,30.353f,28.407f}, {48.355f,31.617f,24.738f}, {48.355f,32.869f,21.065f}, {48.355f,34.031f,17.362f}, {48.355f,35.394f,13.734f}},
    {{51.803f,37.394f,11.833f}, {51.803f,39.626f,14.212f}, {51.803f,38.586f,17.646f}, {51.803f,37.356f,21.037f}, {51.803f,37.012f,24.611f}, {51.803f,37.886f,28.102f}, {51.803f,39.105f,31.498f}, {51.803f,37.328f,33.928f}, {51.803f,33.721f,33.892f}, {51.803f,30.131f,33.522f}, {51.803f,28.653f,30.739f}, {51.803f,29.376f,27.213f}, {51.803f,30.648f,23.835f}, {51.803f,31.914f,20.453f}, {51.803f,33.091f,17.040f}, {51.803f,34.484f,13.715f}},
    {{55.252f,36.311f,12.394f}, {55.252f,38.475f,13.770f}, {55.252f,37.903f,16.397f}, {55.252f,36.860f,18.932f}, {55.252f,36.176f,21.580f}, {55.252f,36.280f,24.310f}, {55.252f,36.904f,26.979f}, {55.252f,35.434f,28.736f}, {55.252f,32.696f,28.674f}, {55.252f,29.973f,28.372f}, {55.252f,28.966f,26.129f}, {55.252f,29.577f,23.466f}, {55.252f,30.613f,20.927f}, {55.252f,31.611f,18.374f}, {55.252f,32.557f,15.800f}, {55.252f,33.825f,13.390f}},
    {{58.700f,33.939f,14.400f}, {58.700f,34.754f,14.413f}, {58.700f,35.567f,14.469f}, {58.700f,36.059f,14.758f}, {58.700f,35.751f,15.499f}, {58.700f,35.417f,16.177f}, {58.700f,34.610f,16.270f}, {58.700f,33.795f,16.292f}, {58.700f,32.980f,16.299f}, {58.700f,32.165f,16.279f}, {58.700f,31.351f,16.239f}, {58.700f,30.662f,15.896f}, {58.700f,31.005f,15.180f}, {58.700f,31.505f,14.559f}, {58.700f,32.310f,14.447f}, {58.700f,33.124f,14.413f}},
};

// ============================================================================
// M1-B R20 Half-Shell Builders, Bezier Waist Patches & Watertight Closures
// ============================================================================
static const int WAIST_NU = 6;
static const int WAIST_NV = 8;

static GLfloat gWaistLowR[4][4][3], gWaistLowL[4][4][3];
static GLfloat gWaistHighR[4][4][3], gWaistHighL[4][4][3];

static Vec3 gHeelP_bev;

static inline float smooth01(float x) {
    x = std::max(0.0f, std::min(1.0f, x));
    return x * x * (3.0f - 2.0f * x);
}

static inline Vec3 v3Add(const Vec3& a, const Vec3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
static inline Vec3 v3Scale(const Vec3& a, float s) { return {a.x * s, a.y * s, a.z * s}; }
static inline Vec3 v3Mix(const Vec3& a, const Vec3& b, float t) {
    return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t};
}
static inline float v3Len(const Vec3& a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }

static void drawMirroredGrid(const Grid& g, bool rightFlip,
                             const std::vector<Vec3>* leftColNrm = nullptr,
                             const std::vector<Vec3>* rightColNrm = nullptr,
                             const std::vector<Vec3>* topRowNrm = nullptr,
                             const std::vector<Vec3>* botRowNrm = nullptr) {
    if (g.size() < 2) return;
    drawLoftGrid(g, rightFlip, botRowNrm, topRowNrm, leftColNrm, rightColNrm);

    Grid mir;
    mir.reserve(g.size());
    for (const auto& r : g) {
        std::vector<Vec3> mr;
        mr.reserve(r.size());
        for (const auto& p : r) mr.push_back(v3MirrorX(p));
        mir.push_back(std::move(mr));
    }
    auto mirVec = [](const std::vector<Vec3>* src, std::vector<Vec3>& dst) -> const std::vector<Vec3>* {
        if (!src) return nullptr;
        dst.resize(src->size());
        for (size_t i = 0; i < src->size(); ++i) dst[i] = v3MirrorX((*src)[i]);
        return &dst;
    };
    std::vector<Vec3> mL, mR, mT, mB;
    drawLoftGrid(mir, !rightFlip,
                 mirVec(botRowNrm, mB),
                 mirVec(topRowNrm, mT),
                 mirVec(leftColNrm, mL),
                 mirVec(rightColNrm, mR));
}

static Vec3 sampleMainByY(const float (*table)[3], int stride, int col, float y) {
    // Rows 0..12 span Y = -21.6 .. 32.0 monotonically
    if (y <= table[0 * stride + col][1]) return xydToGl(table[0 * stride + col]);
    for (int r = 0; r < 12; ++r) {
        Vec3 a = xydToGl(table[r * stride + col]);
        Vec3 b = xydToGl(table[(r + 1) * stride + col]);
        if (y <= b.y) {
            float t = (std::fabs(b.y - a.y) > 1e-5f) ? (y - a.y) / (b.y - a.y) : 0.0f;
            return v3Mix(a, b, t);
        }
    }
    return xydToGl(table[12 * stride + col]);
}

static std::vector<Vec3> getCol(const Grid& g, size_t c) {
    std::vector<Vec3> out;
    out.reserve(g.size());
    for (const auto& r : g) out.push_back(r[c]);
    return out;
}

// Lateral subdivision with R20 shoulder-under cubic Hermite blend inside Y in (14, 32)
static Grid subdivideBandLateral(const Grid& band2Col,
                                 const std::vector<Vec3>* prevCol,
                                 const std::vector<Vec3>* nextCol,
                                 int nSub,
                                 bool applyBlend) {
    Grid out;
    out.reserve(band2Col.size());
    for (size_t r = 0; r < band2Col.size(); ++r) {
        const Vec3& p = band2Col[r][0];
        const Vec3& q = band2Col[r][1];
        Vec3 e = v3Sub(q, p);
        float eLen = v3Len(e);
        float s = applyBlend ? smooth01((p.y - 14.0f) / 11.0f) * (1.0f - smooth01((p.y - 26.0f) / 6.0f)) : 0.0f;

        Vec3 a1 = {0, 0, 0}, a2 = {0, 0, 0};
        if (s > 1e-5f && eLen > 1e-5f) {
            if (prevCol) {
                Vec3 d0 = v3Add(v3Norm(v3Sub(p, (*prevCol)[r])), v3Norm(e));
                a1 = v3Sub(v3Scale(v3Norm(d0), eLen), e);
            }
            if (nextCol) {
                Vec3 d1 = v3Add(v3Norm(e), v3Norm(v3Sub((*nextCol)[r], q)));
                a2 = v3Sub(v3Scale(v3Norm(d1), eLen), e);
            }
        }

        std::vector<Vec3> row;
        row.reserve(nSub + 1);
        for (int k = 0; k <= nSub; ++k) {
            float t = (float)k / (float)nSub;
            Vec3 base = v3Mix(p, q, t);
            if (s > 1e-5f) {
                float w = s * t * (1.0f - t);
                Vec3 corr = v3Sub(v3Scale(a1, 1.0f - t), v3Scale(a2, t));
                base = v3Add(base, v3Scale(corr, w));
            }
            row.push_back(base);
        }
        out.push_back(std::move(row));
    }
    return out;
}

static void emitOrientedTri(const Vec3& aIn, const Vec3& bIn, const Vec3& cIn,
                            const Vec3& refOutIn, bool mirrorX,
                            const Vec3* naIn = nullptr, const Vec3* nbIn = nullptr, const Vec3* ncIn = nullptr) {
    Vec3 a = mirrorX ? v3MirrorX(aIn) : aIn;
    Vec3 b = mirrorX ? v3MirrorX(bIn) : bIn;
    Vec3 c = mirrorX ? v3MirrorX(cIn) : cIn;
    Vec3 ref = mirrorX ? v3MirrorX(refOutIn) : refOutIn;
    Vec3 na = naIn ? (mirrorX ? v3MirrorX(*naIn) : *naIn) : Vec3{0, 0, 0};
    Vec3 nb = nbIn ? (mirrorX ? v3MirrorX(*nbIn) : *nbIn) : Vec3{0, 0, 0};
    Vec3 nc = ncIn ? (mirrorX ? v3MirrorX(*ncIn) : *ncIn) : Vec3{0, 0, 0};

    Vec3 n = v3Cross(v3Sub(b, a), v3Sub(c, a));
    if (n.x * n.x + n.y * n.y + n.z * n.z < 1e-10f) return;
    if (n.x * ref.x + n.y * ref.y + n.z * ref.z < 0.0f) {
        std::swap(b, c);
        std::swap(nb, nc);
        n = {-n.x, -n.y, -n.z};
    }
    n = v3Norm(n);
    if (naIn) glNormal3f(na.x, na.y, na.z); else glNormal3f(n.x, n.y, n.z);
    glVertex3f(a.x, a.y, a.z);
    if (nbIn) glNormal3f(nb.x, nb.y, nb.z); else glNormal3f(n.x, n.y, n.z);
    glVertex3f(b.x, b.y, b.z);
    if (ncIn) glNormal3f(nc.x, nc.y, nc.z); else glNormal3f(n.x, n.y, n.z);
    glVertex3f(c.x, c.y, c.z);
}

static void emitOrientedQuad(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d,
                             const Vec3& refOut, bool mirrorX) {
    emitOrientedTri(a, b, c, refOut, mirrorX);
    emitOrientedTri(a, c, d, refOut, mirrorX);
}

// Cached R20 half-shell loft grids (right half X >= 0, OpenGL coords Z = -D, mm)
static TessTriMesh gR20FrontCenterMesh;
static TessTriMesh gR20FrontPanelRMesh;
static TessTriMesh gR20FrontPanelLMesh;
static TessTriMesh gR20RearBridgeTabMesh;
static TessTriMesh gR20RearBridgeSideRMesh;
static TessTriMesh gR20RearBridgeSideLMesh;
static TessTriMesh gR20RearSeatFloorMesh;
static std::vector<Vec2> gR20SeatPoly;

static Grid gR20FrontGripInnerBevel;
static Grid gR20FrontGripSlope;
static Grid gR20FrontOuterMicroBevel;
static Grid gR20FrontOuterFlank;
static Grid gR20FrontPanelReturn;
static Grid gR20FrontPanelRamp;
static std::vector<Vec3> gPanelReturnLeftNrm;
static std::vector<Vec3> gR20Roof1OuterPts; // right side X > 0, Y >= 27.04, matched to gripSlope col0

static Grid gR20RearReliefLower;
static Grid gR20RearReliefSide;
static Grid gR20RearReliefTop;
static std::vector<Vec3> gReliefLowerRightNrm;
static std::vector<Vec3> gReliefSideRightNrm;

static inline float r20Ease(float t) {
    t = std::max(0.0f, std::min(1.0f, t));
    return t * t * (3.0f - 2.0f * t);
}
static inline float r20ReliefDepth(float x, float y) {
    if (y >= -11.32f) return 29.0f;
    float t = r20Ease((y + 21.6f) / 9.8f);
    float u = r20Ease((std::fabs(x) - 1.0f - 6.0f * t) / (32.5f - 19.0f * t));
    float v = r20Ease((y + 15.9f) / 4.58f);
    v = v * v * (3.0f - 2.0f * v);
    float c = std::max(0.0f, std::min(1.0f, (-y - 16.6f) / 5.0f));
    float offset = 0.85f * c * c;
    float d = 29.005f - (13.405f + offset) * (1.0f - u) * (1.0f - v);
    return std::min(29.0f, d);
}
static inline float r20DuctHalfX(float y) {
    float t = (y + 15.90f) / 4.45f;
    return 12.296901f + t * (10.550f - 12.296901f);
}
static inline float r20ApronBotD(float x) {
    float ax = std::fabs(x);
    if (ax <= 15.0f) return 3.400f;
    if (ax <= 22.0f) return 3.400f + (ax - 15.0f) / 7.0f * (3.050f - 3.400f);
    return 3.050f + std::min(1.0f, (ax - 22.0f) / 11.5f) * (2.716f - 3.050f);
}

struct R20RailStation { float y, leftX, rightX, drop; };
static const R20RailStation kR20RailStations[13] = {
    { -9.100f, 10.8500f, 12.2000f, 0.23f},
    { -4.250f,  6.8975f,  8.2475f, 0.23f},
    {  2.700f, 11.9710f, 13.3210f, 0.23f},
    {  4.000f, 12.9200f, 14.2700f, 0.23f},
    {  6.000f, 14.3800f, 15.7300f, 0.23f},
    {  8.000f, 15.8400f, 17.1900f, 0.23f},
    { 10.200f, 17.4460f, 18.7960f, 0.23f},
    { 15.000f, 20.0000f, 22.3000f, 0.23f},
    { 20.000f, 24.9800f, 25.9500f, 0.23f},
    { 26.000f, 29.3600f, 30.3300f, 0.23f},
    { 27.000f, 29.9100f, 31.0600f, 0.23f},
    { 34.000f, 32.1700f, 36.1700f, 0.23f},
    { 35.984f, 32.8250f, 37.6180f, 0.23f}
};
static const int kR20RailCols = 7;

static inline float roof0Depth(float x, float y) {
    return 0.02406819f * x + 0.26324586f * y - 10.378130f;
}
static inline float roof1Depth(float x, float y) {
    return 0.20969245f * (x - 54.400f) + 0.19012116f * (y - 34.450f);
}
static inline float frontTopRimY(float x) {
    return 39.0f - (x - 24.0f) * (3.587f / 34.78f);
}

static void drawR20FrontPanelCapsAndRoofs() {
    const Vec3 frontRef = {0.0f, 0.0f, 1.0f};
    const Vec3 downRef  = {0.0f, -1.0f, 0.0f};

    // Exact Roof0 corners (right side)
    const Vec3 r0_bl = {37.618f, 35.984f,  0.0000f};
    const Vec3 r0_br = {54.400f, 34.450f,  0.0000f};
    const Vec3 r0_tr = {54.990f, 35.950f, -roof0Depth(54.990f, 35.950f)};
    const Vec3 r0_tl = {37.580f, 37.771f, -roof0Depth(37.580f, 37.771f)};

    glBegin(GL_TRIANGLES);
    for (int m = 0; m < 2; ++m) {
        bool mir = (m == 1);

        // 1. Rail bottom end-cap at Y = -9.10
        const Vec3 railBotL = {kR20RailStations[0].leftX,  -9.100f, 0.0f};
        const Vec3 railBotR = {kR20RailStations[0].rightX, -9.100f, 0.0f};
        for (int c = 0; c + 1 < kR20RailCols; ++c) {
            emitOrientedTri(railBotL, gR20FrontPanelReturn[0][c], gR20FrontPanelReturn[0][c + 1], downRef, mir);
        }
        emitOrientedTri(railBotL, gR20FrontPanelReturn[0][kR20RailCols - 1], railBotR, downRef, mir);

        // 2. Tiny transition sliver closing rail ramp top-right to Roof0 left edge (r0_bl -> r0_tl)
        const Vec3& topVal = gR20FrontPanelReturn[12][kR20RailCols - 1]; // (37.068, 35.984, -0.23)
        const Vec3& rimVal = gR20FrontPanelReturn[13][kR20RailCols - 1]; // r0_tl
        emitOrientedTri(topVal, r0_bl, r0_tl, frontRef, mir);
        if (v3Len(v3Sub(rimVal, r0_tl)) > 1e-4f) {
            emitOrientedTri(topVal, r0_tl, rimVal, frontRef, mir);
        }

        // 3. Roof0 planar bevel (flat split normal)
        Vec3 n0 = v3Norm(v3Cross(v3Sub(r0_br, r0_bl), v3Sub(r0_tr, r0_bl)));
        if (n0.z < 0.0f) n0 = v3Scale(n0, -1.0f);
        emitOrientedTri(r0_bl, r0_br, r0_tr, n0, mir);
        emitOrientedTri(r0_bl, r0_tr, r0_tl, n0, mir);

        // 4. Roof1 planar bevel (exact fan from r0_br across matched outer contour -> r0_tr)
        if (gR20Roof1OuterPts.size() >= 2) {
            Vec3 n1 = v3Norm(v3Cross(v3Sub(gR20Roof1OuterPts[0], r0_br), v3Sub(r0_tr, r0_br)));
            if (n1.z < 0.0f) n1 = v3Scale(n1, -1.0f);
            for (size_t i = 0; i + 1 < gR20Roof1OuterPts.size(); ++i) {
                emitOrientedTri(r0_br, gR20Roof1OuterPts[i], gR20Roof1OuterPts[i + 1], n1, mir);
            }
            emitOrientedTri(r0_br, gR20Roof1OuterPts.back(), r0_tr, n1, mir);
        }
    }
    glEnd();
}

static Grid gR20RearCenterBridge;
static Grid gR20RearGripWaist;
static Grid gR20RearWaistTopStrip;
static Grid gR20RearInnerPalm;
static Grid gR20RearPalmBack;
static Grid gR20RearOuterTransition;
static Grid gR20RearOuterSideA;
static Grid gR20RearOuterSideB;
static Grid gR20InnerCrotchWall;

// Exact analytical Bezier edge normal overrides
static std::vector<Vec3> gBridgeRightNrm;
static std::vector<Vec3> gInnerPalmLeftNrm;
static std::vector<Vec3> gWaistTopBotNrm;
static std::vector<Vec3> gGripWaistTopNrm;
static std::vector<Vec3> gGripWaistRightNrm;
static std::vector<Vec3> gWaistTopLeftNrm;
static std::vector<Vec3> gWaistTopRightNrm;

// R20 U-shaped rear trigger cradle lip Y(X) matching outer-rear shell silhouette (D >= 34)
static float triggerCradleY(float x) {
    static const float kX[12] = {33.5f, 35.0f, 37.0f, 39.0f, 41.0f, 44.0f, 47.0f, 50.0f, 52.0f, 55.0f, 57.5f, 59.15f};
    static const float kY[12] = {39.55f, 35.88f, 34.59f, 32.50f, 31.28f, 30.46f, 30.18f, 30.55f, 31.12f, 32.66f, 34.01f, 34.79f};
    float ax = std::fabs(x);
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
        pTop.y = cy; // Smooth R20 U-arc down to 30.18 mm (no 32.02 flat shelf!)
        float zLip = queryRearFlankZ(pTop.x, std::min(32.0f, cy));
        if (zLip < pTop.z) pTop.z = zLip;
    }
    if (pTop.y < 32.4f) {
        pMid.x = p29.x + 0.55f * (pTop.x - p29.x);
        pMid.y = p29.y + 0.55f * (pTop.y - p29.y);
        pMid.z = queryRearFlankZ(pMid.x, pMid.y);
    }
}

static void drawQuadY(float x0, float x1, float z0, float z1, float y, bool upNormal) {
    if (x1 <= x0 + 1e-4f || z1 <= z0 + 1e-4f) return;
    glBegin(GL_QUADS);
    if (upNormal) {
        glNormal3f(0.0f, 1.0f, 0.0f);
        glVertex3f(x0, y, z0); glVertex3f(x0, y, z1); glVertex3f(x1, y, z1); glVertex3f(x1, y, z0);
    } else {
        glNormal3f(0.0f, -1.0f, 0.0f);
        glVertex3f(x0, y, z1); glVertex3f(x0, y, z0); glVertex3f(x1, y, z0); glVertex3f(x1, y, z1);
    }
    glEnd();
}

static void drawQuadZ(float x0, float x1, float y0, float y1, float z, bool frontNormal) {
    glBegin(GL_QUADS);
    if (frontNormal) {
        glNormal3f(0.0f, 0.0f, 1.0f);
        glVertex3f(x0, y0, z); glVertex3f(x1, y0, z); glVertex3f(x1, y1, z); glVertex3f(x0, y1, z);
    } else {
        glNormal3f(0.0f, 0.0f, -1.0f);
        glVertex3f(x1, y0, z); glVertex3f(x0, y0, z); glVertex3f(x0, y1, z); glVertex3f(x1, y1, z);
    }
    glEnd();
}

static void drawQuadX(float y0, float y1, float z0, float z1, float x, bool posXNormal) {
    glBegin(GL_QUADS);
    if (posXNormal) {
        glNormal3f(1.0f, 0.0f, 0.0f);
        glVertex3f(x, y0, z1); glVertex3f(x, y0, z0); glVertex3f(x, y1, z0); glVertex3f(x, y1, z1);
    } else {
        glNormal3f(-1.0f, 0.0f, 0.0f);
        glVertex3f(x, y0, z0); glVertex3f(x, y0, z1); glVertex3f(x, y1, z1); glVertex3f(x, y1, z0);
    }
    glEnd();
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

static void drawR20FrontApronAndVentMouth(ThemeType theme, bool shadowPass) {
    // 1. Continuous lower front apron (matches vent-apron crest & kR20MainFront[0][1..2] exactly)
    if (!shadowPass) applyCeramicMaterial(theme);
    const Vec3 apronRef = {0.0f, -0.7f, 0.7f};
    const Vec3 cMid0 = { 0.000f, -19.595692f, -1.452958f};
    const Vec3 cMid1 = {15.000f, -19.595692f, -1.452958f};
    const Vec3 cSide = {15.551f, -19.607000f, -1.443000f};
    const Vec3 lipR  = {15.751f, -18.145000f,  0.000000f};
    const Vec3 t22   = {22.000f, -18.520000f,  0.000000f};
    const Vec3 t33   = {33.500f, -18.768000f,  0.000000f};
    const Vec3 t37   = {37.322f, -18.800000f,  0.000000f};
    const Vec3 b0    = { 0.000f, -21.600f, -3.4000f};
    const Vec3 b15   = {15.000f, -21.600f, -3.4000f};
    const Vec3 b155  = {15.551f, -21.600f, -3.3724f};
    const Vec3 b22   = {22.000f, -21.600f, -3.0500f};
    const Vec3 b33   = xydToGl(kR20MainFront[0][1]); // (33.5, -21.6, -2.716)
    const Vec3 b42   = xydToGl(kR20MainFront[0][2]); // (42.207, -21.6, -3.211)

    glBegin(GL_TRIANGLES);
    for (int m = 0; m < 2; ++m) {
        bool mir = (m == 1);
        emitOrientedQuad(b0,   b15,  cMid1, cMid0, apronRef, mir);
        emitOrientedQuad(b15,  b155, cSide, cMid1, apronRef, mir);
        emitOrientedTri(b155, b22,  cSide, apronRef, mir);
        emitOrientedTri(cSide,b22,  lipR,  apronRef, mir);
        emitOrientedTri(lipR, b22,  t22,   apronRef, mir);
        emitOrientedQuad(b22,  b33,  t33,   t22,   apronRef, mir);
        emitOrientedQuad(b33,  b42,  t37,   t33,   apronRef, mir);
        emitOrientedTri(b42,  gR20FrontGripSlope[9][0], t37, apronRef, mir);

        // 2. Flared vent mouth bevels (D = 0 -> 4.8, crisp split flat normals)
        const Vec3 vt0 = { 0.000f,  -9.100f,  0.0f}, vt1 = {12.200f,  -9.100f,  0.0f};
        const Vec3 dt0 = { 0.000f, -11.450f, -4.8f}, dt1 = {10.550f, -11.450f, -4.8f};
        emitOrientedQuad(vt0, dt0, dt1, vt1, {0.0f, -1.0f, 1.0f}, mir);

        const Vec3 db0 = { 0.000f, -15.900f, -4.8f}, db1 = {12.296901f, -15.900f, -4.8f};
        emitOrientedQuad(cMid0, cMid1, db1, db0, {0.0f, 1.0f, 1.0f}, mir);
        emitOrientedTri(cMid1, cSide, db1, {0.0f, 1.0f, 1.0f}, mir);

        const Vec3 sideRef = {-1.0f, 0.0f, 1.0f};
        emitOrientedTri(vt1, lipR,  cSide, sideRef, mir);
        emitOrientedTri(vt1, cSide, db1,   sideRef, mir);
        emitOrientedTri(vt1, db1,   dt1,   sideRef, mir);
    }
    glEnd();
}

static void drawR20RearBay(ThemeType theme, bool shadowPass) {
    if (!shadowPass) applyTitaniumMaterial(theme);
    emitTessMeshZ(gR20RearBridgeTabMesh,   Z_REAR_DECK, true);
    emitTessMeshZ(gR20RearBridgeSideRMesh, Z_REAR_DECK, true);
    emitTessMeshZ(gR20RearBridgeSideLMesh, Z_REAR_DECK, true);

    // Arched lower rear relief (Y = -21.6 .. -11.32, D = 14.78 .. 29.0)
    drawMirroredGrid(gR20RearReliefLower, true, nullptr, &gReliefLowerRightNrm);
    drawMirroredGrid(gR20RearReliefSide,  true, nullptr, &gReliefSideRightNrm);
    drawMirroredGrid(gR20RearReliefTop,   true);

    // Recessed bay floor (Z = -25.0) & inward dark side walls
    if (!shadowPass) applyDarkSeamMaterial();
    emitTessMeshZ(gR20RearSeatFloorMesh, -25.0f, true);
    glBegin(GL_TRIANGLES);
    for (size_t i = 0; i + 1 < gR20SeatPoly.size(); ++i) {
        const Vec2& a = gR20SeatPoly[i];
        const Vec2& b = gR20SeatPoly[i + 1];
        Vec3 p0 = {a.x, a.y, Z_REAR_DECK}, p1 = {b.x, b.y, Z_REAR_DECK};
        Vec3 p2 = {b.x, b.y, -25.0f},      p3 = {a.x, a.y, -25.0f};
        Vec3 fn = v3Norm(v3Cross(v3Sub(p2, p0), v3Sub(p1, p0)));
        glNormal3f(fn.x, fn.y, fn.z);
        glVertex3f(p0.x, p0.y, p0.z); glVertex3f(p2.x, p2.y, p2.z); glVertex3f(p1.x, p1.y, p1.z);
        glVertex3f(p0.x, p0.y, p0.z); glVertex3f(p3.x, p3.y, p3.z); glVertex3f(p2.x, p2.y, p2.z);
    }
    glEnd();

    // Shortened through-duct inner walls (D = 4.8 back to curved relief rear contour)
    if (!shadowPass) applyTitaniumMaterial(theme);
    glBegin(GL_TRIANGLES);
    for (int m = 0; m < 2; ++m) {
        bool mir = (m == 1);
        // Top wall (Y = -11.45, cols 0..5 match gR20RearReliefTop[0][0..5])
        for (int c = 0; c < 5; ++c) {
            const Vec3& r0 = gR20RearReliefTop[0][c];
            const Vec3& r1 = gR20RearReliefTop[0][c + 1];
            Vec3 f0 = {r0.x, r0.y, -4.8f}, f1 = {r1.x, r1.y, -4.8f};
            emitOrientedQuad(f0, f1, r1, r0, {0.0f, -1.0f, 0.0f}, mir);
        }
        // Bottom wall (Y = -15.90, cols 0..7 match gR20RearReliefLower.back()[0..7])
        const auto& botRear = gR20RearReliefLower.back();
        for (int c = 0; c < 7; ++c) {
            const Vec3& r0 = botRear[c];
            const Vec3& r1 = botRear[c + 1];
            Vec3 f0 = {r0.x, r0.y, -4.8f}, f1 = {r1.x, r1.y, -4.8f};
            emitOrientedQuad(f0, r0, r1, f1, {0.0f, 1.0f, 0.0f}, mir);
        }
        // Side wall (Y = -15.90 .. -11.45, col 0 matches gR20RearReliefSide[r][0])
        for (size_t r = 0; r + 1 < gR20RearReliefSide.size(); ++r) {
            const Vec3& r0 = gR20RearReliefSide[r][0];
            const Vec3& r1 = gR20RearReliefSide[r + 1][0];
            Vec3 f0 = {r0.x, r0.y, -4.8f}, f1 = {r1.x, r1.y, -4.8f};
            emitOrientedQuad(f0, f1, r1, r0, {-0.93f, -0.36f, 0.0f}, mir);
        }
    }
    glEnd();
}

static void drawR20FrontDetails(ThemeType theme, const PresentationState& pres, bool shadowPass) {
    // 1. 4 Unified 24x24 c=5.4 Recessed Chamfered-Octagonal Sockets
    for (int i = 0; i < 4; ++i) {
        float cx = BAY_CENTERS[i].x, cy = BAY_CENTERS[i].y;
        auto outer  = makeChamferOctagon(cx, cy, SOCK_HALF, SOCK_CHAMFER);
        auto throat = makeChamferOctagon(cx, cy, SOCK_THROAT_HALF, SOCK_THROAT_CHAMFER);
        if (!shadowPass) applyCeramicBevelMaterial(theme);
        drawExtrudedPolyWalls(outer, Z_FRONT, throat, -SOCK_RIM_BEVEL, true);
        if (!shadowPass) applySocketFloorMaterial();
        drawExtrudedPolyWalls(throat, -SOCK_RIM_BEVEL, throat, -SOCK_DEPTH, true);
        drawConvexCap(throat, -SOCK_DEPTH, false);
        if (!shadowPass) {
            applyGoldContactMaterial();
            for (int p = 0; p < 4; ++p) {
                glPushMatrix();
                glTranslatef(cx - 4.2f + p * 2.8f, cy - 3.5f, -SOCK_DEPTH + 0.12f);
                drawBeveledBox(1.3f, 1.3f, 0.24f, 0.05f);
                glPopMatrix();
            }
        }
    }

    // 2. Center Trapezoid Bay (OLED / Touchpad)
    std::vector<Vec2> ctrOut = {
        {-CTR_HALF_BOT, CTR_Y_BOT}, {CTR_HALF_BOT, CTR_Y_BOT},
        { CTR_HALF_TOP, CTR_Y_TOP}, {-CTR_HALF_TOP, CTR_Y_TOP}
    };
    std::vector<Vec2> ctrTh = {
        {-(CTR_HALF_BOT - CTR_RIM_BEVEL), CTR_Y_BOT + CTR_RIM_BEVEL},
        { (CTR_HALF_BOT - CTR_RIM_BEVEL), CTR_Y_BOT + CTR_RIM_BEVEL},
        { (CTR_HALF_TOP - CTR_RIM_BEVEL), CTR_Y_TOP - CTR_RIM_BEVEL},
        {-(CTR_HALF_TOP - CTR_RIM_BEVEL), CTR_Y_TOP - CTR_RIM_BEVEL}
    };
    if (!shadowPass) applyCeramicBevelMaterial(theme);
    drawExtrudedPolyWalls(ctrOut, Z_FRONT, ctrTh, -CTR_RIM_BEVEL, true);
    if (!shadowPass) applySocketFloorMaterial();
    drawExtrudedPolyWalls(ctrTh, -CTR_RIM_BEVEL, ctrTh, -CTR_DEPTH, true);
    drawConvexCap(ctrTh, -CTR_DEPTH, false);

    // 3. PS5-Style Flanking Function Keys (Capture / Menu)
    for (int i = 0; i < 2; ++i) {
        float side = (i == 0) ? -1.0f : 1.0f;
        float dz = -0.45f * pres.funcPress[i];
        if (!shadowPass) applyButtonCapMaterial(false);
        glPushMatrix();
        glTranslatef(side * FKEY_CX, FKEY_CY, Z_FRONT + FKEY_PROUD * 0.45f + dz);
        glRotatef(-side * CTR_SLOPE_DEG, 0.0f, 0.0f, 1.0f);
        drawBeveledBox(FKEY_WID, FKEY_LEN, FKEY_PROUD + 0.5f, 0.36f);
        if (!shadowPass && !isClayMaterialOverride()) {
            glDisable(GL_LIGHTING);
            glColor3f(0.86f, 0.84f, 0.80f);
            glLineWidth(1.4f);
            float zI = (FKEY_PROUD + 0.5f) * 0.5f + 0.08f;
            if (i == 0) {
                glBegin(GL_LINE_LOOP);
                glVertex3f(-0.7f, -1.3f, zI); glVertex3f(0.7f, -1.3f, zI);
                glVertex3f( 0.7f,  1.3f, zI); glVertex3f(-0.7f, 1.3f, zI);
                glEnd();
            } else {
                glBegin(GL_LINES);
                for (int b = -1; b <= 1; ++b) {
                    glVertex3f(-0.75f, b * 1.15f, zI);
                    glVertex3f( 0.75f, b * 1.15f, zI);
                }
                glEnd();
            }
            glLineWidth(1.0f);
            glEnable(GL_LIGHTING);
        }
        glPopMatrix();
    }

    // 4. Glowing Amber LED Slit & Flush Home Micro-Bar
    if (!shadowPass) {
        applyOrangeAccentMaterial();
        beginEmission(0.68f, 0.18f, 0.02f);
    }
    glPushMatrix();
    glTranslatef(0.0f, (LED_Y_BOT + LED_Y_TOP) * 0.5f, Z_FRONT + 0.16f);
    drawBeveledBox(LED_HALF_W * 2.0f, LED_Y_TOP - LED_Y_BOT, 0.45f, 0.12f);
    glPopMatrix();
    if (!shadowPass) endEmission();

    if (!shadowPass) applyDarkSeamMaterial();
    glPushMatrix();
    glTranslatef(0.0f, (HOME_Y_BOT + HOME_Y_TOP) * 0.5f, Z_FRONT + 0.25f - 0.3f * pres.funcPress[2]);
    drawBeveledBox(HOME_HALF_W * 2.0f, HOME_Y_TOP - HOME_Y_BOT, 0.65f, 0.18f);
    glPopMatrix();
}

static void drawClosedLoftSolid(const float (*table)[3], int nRows, int nCols, bool mirrorX) {
    Grid rows;
    rows.reserve(nRows);
    for (int r = 0; r < nRows; ++r) {
        std::vector<Vec3> row;
        row.reserve(nCols);
        for (int c = 0; c < nCols; ++c) {
            Vec3 p = xydToGl(table[r * nCols + c]);
            row.push_back(mirrorX ? v3MirrorX(p) : p);
        }
        rows.push_back(std::move(row));
    }
    // Smooth closed tubular loft (signed area checked negative in (Y,Z) -> flipWinding = true for +X)
    bool flipW = !mirrorX;
    for (int r = 0; r + 1 < nRows; ++r) {
        drawLoftStrip(rows[r], rows[r + 1], true, flipW, true);
    }
    // End caps (row 0 faces -X on right, +X on left; row last faces +X on right, -X on left)
    auto capRow = [&](const std::vector<Vec3>& ring, const Vec3& refOut) {
        Vec3 ctr = {0, 0, 0};
        for (const auto& p : ring) ctr = v3Add(ctr, p);
        ctr = v3Scale(ctr, 1.0f / (float)ring.size());
        glBegin(GL_TRIANGLES);
        for (int c = 0; c < nCols; ++c) {
            int cn = (c + 1) % nCols;
            emitOrientedTri(ctr, ring[c], ring[cn], refOut, false);
        }
        glEnd();
    };
    capRow(rows.front(), mirrorX ? Vec3{ 1, 0, 0} : Vec3{-1, 0, 0});
    capRow(rows.back(),  mirrorX ? Vec3{-1, 0, 0} : Vec3{ 1, 0, 0});
}

static void drawR20Shoulders(ThemeType theme, const PresentationState& pres, bool shadowPass,
                             int partMode = 0, float overrideTrigDeg = -1.0f) {
    // 1. Bumpers (LB / RB)
    if (partMode == 0 || partMode == 1) {
        if (!shadowPass) applyTitaniumMaterial(theme);
        drawClosedLoftSolid(&kR20Bumper[0][0], 7, 12, false);
        drawClosedLoftSolid(&kR20Bumper[0][0], 7, 12, true);
    }

    // 2. Hinged Triggers (LT / RT): pivot around GL (0, 37, -14), rotate -deg around +X so rear dips DOWN!
    if (partMode == 0 || partMode == 2) {
        for (int s = 0; s < 2; ++s) {
            bool mir = (s == 0); // [0]=LT (-X), [1]=RT (+X)
            float deg = (overrideTrigDeg >= 0.0f) ? overrideTrigDeg : pres.triggerDeg[s];
            glPushMatrix();
            glTranslatef(0.0f, 37.0f, -14.0f);
            glRotatef(-deg, 1.0f, 0.0f, 0.0f);
            glTranslatef(0.0f, -37.0f, 14.0f);
            drawClosedLoftSolid(&kR20Trigger[0][0], 8, 16, mir);
            glPopMatrix();
        }
    }
}

static void r20CrownRearAtX(float x, float& outY, float& outD) {
    float ax = std::fabs(x);
    for (int c = 2; c < 10; ++c) {
        float x0 = kR20MainBack[13][c][0], x1 = kR20MainBack[13][c + 1][0];
        if (ax <= x1 || c == 9) {
            float t = (std::fabs(x1 - x0) > 1e-4f) ? std::max(0.0f, std::min(1.0f, (ax - x0) / (x1 - x0))) : 0.0f;
            outY = kR20MainBack[13][c][1] + t * (kR20MainBack[13][c + 1][1] - kR20MainBack[13][c][1]);
            outD = kR20MainBack[13][c][2] + t * (kR20MainBack[13][c + 1][2] - kR20MainBack[13][c][2]);
            return;
        }
    }
    outY = kR20MainBack[13][10][1];
    outD = kR20MainBack[13][10][2];
}

static void drawR20TopCrown(ThemeType theme, bool shadowPass) {
    const Vec3 up = {0.0f, 1.0f, 0.0f};
    Vec3 fr[7], mb[13], ts[11];
    for (int i = 0; i < 7; ++i)  fr[i] = xydToGl(kR20MainFront[13][i]);
    for (int i = 0; i < 13; ++i) mb[i] = xydToGl(kR20MainBack[13][i]);
    for (int i = 0; i < 11; ++i) ts[i] = xydToGl(kR20TopSeam[i]);

    // 1. Center Bridge Top Crown (|X| <= 27.77): solid front land + USB-C recess + OPEN rear flange bay!
    if (!shadowPass) applyCeramicMaterial(theme);
    // Front strip around USB-C port (X in [-4.3, 4.3], Z in [-10.4, -7.2])
    drawQuadY(-27.77f,  27.77f,  -7.20f,   0.00f, 39.0f, true);
    drawQuadY(-27.77f,  27.77f, -14.30f, -10.40f, 39.0f, true);
    drawQuadY(-27.77f,  -4.30f, -10.40f,  -7.20f, 39.0f, true);
    drawQuadY(  4.30f,  27.77f, -10.40f,  -7.20f, 39.0f, true);
    // Narrow shoulder lands |X| in [27.77, 28.75] (solid full depth)
    for (int m = 0; m < 2; ++m) {
        float sx = (m == 0) ? 1.0f : -1.0f;
        float x0 = std::min(sx * 27.77f, sx * 28.75f);
        float x1 = std::max(sx * 27.77f, sx * 28.75f);
        drawQuadY(x0, x1, -29.0f, 0.0f, 39.0f, true);
    }

    // Dark recessed USB-C port cavity (with slight top lip bevel so slot reads cleanly even in clay ortho)
    if (!shadowPass) applyDarkSeamMaterial();
    drawQuadY(-4.3f, 4.3f, -10.4f, -7.2f, 36.2f, true);
    drawQuadZ(-4.3f, 4.3f, 36.2f, 39.0f,  -7.2f, false);
    drawQuadZ(-4.3f, 4.3f, 36.2f, 39.0f, -10.4f, true);
    drawQuadX(36.2f, 39.0f, -10.4f, -7.2f, -4.3f, true);
    drawQuadX(36.2f, 39.0f, -10.4f, -7.2f,  4.3f, false);
    // Angled 0.4 mm interior bevel around USB-C opening (strictly inside [-10.4, -7.2], zero z-fighting!)
    glBegin(GL_QUADS);
    glNormal3f(0.0f, 0.7f, -0.7f);
    glVertex3f(-4.3f, 38.6f, -7.5f); glVertex3f(4.3f, 38.6f, -7.5f); glVertex3f(4.3f, 39.0f, -7.2f); glVertex3f(-4.3f, 39.0f, -7.2f);
    glNormal3f(0.0f, 0.7f, 0.7f);
    glVertex3f(4.3f, 38.6f, -10.1f); glVertex3f(-4.3f, 38.6f, -10.1f); glVertex3f(-4.3f, 39.0f, -10.4f); glVertex3f(4.3f, 39.0f, -10.4f);
    glEnd();

    // Dark recessed rear-plate top flange seat (|X| <= 27.77, Z in [-29.0, -14.3], floor Y = 35.7)
    drawQuadY(-27.77f, 27.77f, -29.0f, -14.3f, 35.7f, true);
    drawQuadZ(-27.77f, 27.77f, 35.7f, 39.0f, -14.3f, false);
    drawQuadX(35.7f, 39.0f, -29.0f, -14.3f, -27.77f, true);
    drawQuadX(35.7f, 39.0f, -29.0f, -14.3f,  27.77f, false);

    // 2. Outboard Shoulders (|X| >= 28.75): contoured lands, divider & trigger/bumper pockets (E3)
    const float kDivX[8] = {33.20f, 37.00f, 41.00f, 45.00f, 49.00f, 53.00f, 56.50f, 59.15f};
    const float kDivY[8] = {39.52f, 39.00f, 38.30f, 37.55f, 36.80f, 35.95f, 35.05f, 34.15f};
    const float kTrigX[9] = {33.20f, 35.50f, 38.20f, 41.50f, 45.00f, 48.50f, 52.00f, 55.80f, 59.15f};

    auto evalDivY = [&](float x) -> float {
        if (x <= kDivX[0]) return kDivY[0];
        for (int i = 0; i < 7; ++i) {
            if (x <= kDivX[i + 1]) {
                float t = (x - kDivX[i]) / (kDivX[i + 1] - kDivX[i]);
                return kDivY[i] + t * (kDivY[i + 1] - kDivY[i]);
            }
        }
        return kDivY[7];
    };

    // Inner shoulder land X in [28.75, 33.20]: trimmed to actual rear crown depth (zero staircase!)
    float cy28, cd28, cy30, cd30, cy33, cd33;
    r20CrownRearAtX(28.75f, cy28, cd28);
    r20CrownRearAtX(30.35f, cy30, cd30);
    r20CrownRearAtX(33.20f, cy33, cd33);
    float t10 = (10.65f - (-fr[4].z)) / ((-fr[5].z) - (-fr[4].z));
    float t11 = (11.15f - (-fr[4].z)) / ((-fr[5].z) - (-fr[4].z));
    Vec3 pDivOut  = v3Mix(fr[4], fr[5], t10);
    Vec3 pDivOutR = v3Mix(fr[4], fr[5], t11);
    Vec3 fr3Top   = gR20FrontOuterMicroBevel.back()[0];
    Vec3 rF = {58.78f, 35.413f, -1.30f}, rM = {60.20f, 34.35f, -4.00f}, rR = {60.20f, 34.10f, -10.65f};

    if (!shadowPass) applyCeramicMaterial(theme);
    glBegin(GL_TRIANGLES);
    for (int m = 0; m < 2; ++m) {
        bool mir = (m == 1);
        // Solid front land X=28.75..30.35, D=0..10.65
        emitOrientedQuad({28.75f, 39.00f, 0.00f}, {30.35f, frontTopRimY(30.35f), 0.00f}, {30.35f, cy30, -10.65f}, {28.75f, cy28, -10.65f}, up, mir);

        // Front ceramic narrow rim along exact roof-cut curve back to Z = -1.30
        const Vec3 rimPts[6] = {
            {30.350f, frontTopRimY(30.350f),  0.0000f},
            {33.596f, 38.010f,                0.0000f},
            {37.580f, 37.771f,               -roof0Depth(37.580f, 37.771f)},
            {54.990f, 35.950f,               -roof0Depth(54.990f, 35.950f)},
            {57.470f, 35.830f,               -roof1Depth(57.470f, 35.830f)},
            {58.780f, 35.413f,               -roof1Depth(58.780f, 35.413f)}
        };
        for (int i = 0; i < 5; ++i) {
            Vec3 a = rimPts[i], b = rimPts[i + 1];
            emitOrientedQuad(a, b, {b.x, b.y, -1.30f}, {a.x, a.y, -1.30f}, up, mir);
        }
        // Outer-front ceramic bumper top deck strictly outside bumper (X >= 60.20 or D <= 4.00)
        emitOrientedTri(rimPts[5], fr3Top, rF, up, mir);
        emitOrientedTri(rF, fr3Top, fr[4], up, mir);
        emitOrientedTri(rF, fr[4], rM, up, mir);
        emitOrientedTri(rM, fr[4], pDivOut, up, mir);
        emitOrientedTri(rM, pDivOut, rR, up, mir);
        emitOrientedTri(rR, pDivOut, {59.15f, 34.15f, -10.65f}, up, mir);
        // Contoured mid divider top cap (D=10.65..11.15, X=30.35..59.15)
        emitOrientedQuad({30.35f, cy30, -10.65f}, {kDivX[0], kDivY[0], -10.65f}, {kDivX[0], kDivY[0], -11.15f}, {30.35f, cy30, -11.15f}, up, mir);
        for (int i = 0; i < 7; ++i) {
            Vec3 a = {kDivX[i], kDivY[i], -10.65f}, b = {kDivX[i + 1], kDivY[i + 1], -10.65f};
            emitOrientedQuad(a, b, {b.x, b.y, -11.15f}, {a.x, a.y, -11.15f}, up, mir);
        }
        // Extend divider top cap to exact outer-flank intersections pDivOut/pDivOutR
        emitOrientedQuad({59.15f, 34.15f, -10.65f}, pDivOut, pDivOutR, {59.15f, 34.15f, -11.15f}, up, mir);
    }
    glEnd();

    // Titanium inner land behind divider (X=28.75..33.20, D=10.65..exact rear crown edge!)
    if (!shadowPass) applyTitaniumMaterial(theme);
    glBegin(GL_TRIANGLES);
    for (int m = 0; m < 2; ++m) {
        bool mir = (m == 1);
        emitOrientedQuad({28.75f, cy28, -10.65f}, {30.35f, cy30, -10.65f}, {30.35f, cy30, -cd30}, {28.75f, cy28, -cd28}, up, mir);
        emitOrientedQuad({30.35f, cy30, -11.15f}, {33.20f, cy33, -11.15f}, {33.20f, cy33, -cd33}, {30.35f, cy30, -cd30}, up, mir);
    }
    glEnd();

    // Compute exact crossing on RearOuterTransition top edge (ot4->ot5) at X=59.15 (seals rear-outer corner gap)
    const auto& otTop = gR20RearOuterTransition.back();
    const Vec3& ot4 = otTop[4];
    const Vec3& ot5 = otTop[5];
    Vec3 pCross = v3Mix(ot4, ot5, (59.15f - ot4.x) / (ot5.x - ot4.x));

    // Dark recessed Bumper & Contoured Trigger Pockets (strictly clear of bumper & swept trigger 0..16 deg!)
    if (!shadowPass) applyDarkSeamMaterial();
    for (int m = 0; m < 2; ++m) {
        bool mir = (m == 1);
        float sx = mir ? -1.0f : 1.0f;

        // Bumper pocket: X in [30.35, 60.20], D in [1.30, 10.65], floor Y = 30.8 (NO X=59.5 wall!)
        float bx0 = std::min(sx * 30.35f, sx * 60.20f), bx1 = std::max(sx * 30.35f, sx * 60.20f);
        drawQuadY(bx0, bx1, -10.65f, -1.30f, 30.8f, true);
        const float rimX[6] = {30.350f, 33.596f, 37.580f, 54.990f, 57.470f, 58.780f};
        const float rimY[6] = {frontTopRimY(30.350f), 38.010f, 37.771f, 35.950f, 35.830f, 35.413f};
        glBegin(GL_TRIANGLES);
        for (int i = 0; i < 5; ++i) {
            emitOrientedQuad({rimX[i], 30.8f, -1.30f}, {rimX[i + 1], 30.8f, -1.30f}, {rimX[i + 1], rimY[i + 1], -1.30f}, {rimX[i], rimY[i], -1.30f}, {0.0f, 0.0f, -1.0f}, mir);
        }
        // Tapered outer corner behind front rim (strictly outside bumper X_max=59.90 / D_min=4.40)
        emitOrientedQuad(rF, {58.78f, 30.8f, -1.30f}, {60.20f, 30.8f, -4.00f}, rM, {0.0f, 0.0f, -1.0f}, mir);
        // Contoured bumper rear wall (D = 10.65, Y = 30.8 -> divider crest & outer extension to rR)
        emitOrientedQuad({30.35f, 30.8f, -10.65f}, {33.20f, 30.8f, -10.65f}, {33.20f, kDivY[0], -10.65f}, {30.35f, cy30, -10.65f}, {0.0f, 0.0f, 1.0f}, mir);
        for (int i = 0; i < 7; ++i) {
            emitOrientedQuad({kDivX[i], 30.8f, -10.65f}, {kDivX[i + 1], 30.8f, -10.65f}, {kDivX[i + 1], kDivY[i + 1], -10.65f}, {kDivX[i], kDivY[i], -10.65f}, {0.0f, 0.0f, 1.0f}, mir);
        }
        emitOrientedQuad({59.15f, 30.8f, -10.65f}, {60.20f, 30.8f, -10.65f}, rR, {59.15f, 34.15f, -10.65f}, {0.0f, 0.0f, 1.0f}, mir);
        // Outer recessed bumper step wall (X = 60.20, strictly outside bumper X_max=59.90)
        emitOrientedQuad({60.20f, 30.8f, -4.00f}, {60.20f, 30.8f, -10.65f}, rR, rM, {-1.0f, 0.0f, 0.0f}, mir);
        // Inner bumper wall (X = 30.35, D = 1.30..10.65)
        emitOrientedQuad({30.35f, 30.8f, -1.30f}, {30.35f, 30.8f, -10.65f}, {30.35f, cy30, -10.65f}, {30.35f, frontTopRimY(30.35f), -1.30f}, {1.0f, 0.0f, 0.0f}, mir);

        // Trigger pocket front wall (D = 11.15, X = 33.20..59.15, Y = 23.5 -> divider crest)
        for (int i = 0; i < 7; ++i) {
            emitOrientedQuad({kDivX[i], 23.5f, -11.15f}, {kDivX[i + 1], 23.5f, -11.15f}, {kDivX[i + 1], kDivY[i + 1], -11.15f}, {kDivX[i], kDivY[i], -11.15f}, {0.0f, 0.0f, -1.0f}, mir);
        }

        // Contoured trigger pocket trough (9 X-stations, 5-point profile strictly inside rear shell!)
        Vec3 prof[9][5];
        for (int i = 0; i < 9; ++i) {
            float x = kTrigX[i];
            float cy, cd;
            r20CrownRearAtX(x, cy, cd);
            float lipY = cy;
            float crY = triggerCradleY(x);
            float dTop = std::max(11.6f, cd - 0.15f);
            if (crY < lipY) {
                lipY = crY;
                dTop = std::max(11.6f, -queryRearFlankZ(x, std::min(32.0f, lipY)) - 0.15f);
            }
            float y2 = 23.5f + (lipY - 23.5f) * 0.45f;
            float y3 = 23.5f + (lipY - 23.5f) * 0.85f;
            float d23 = std::max(11.6f, -queryRearFlankZ(x, 23.5f) - 0.50f);
            float d27 = std::max(11.6f, -queryRearFlankZ(x, y2) - 0.45f);
            float d31 = std::max(11.6f, -queryRearFlankZ(x, y3) - 0.45f);
            prof[i][0] = {x, 23.5f, -11.15f};
            prof[i][1] = {x, 23.5f, -d23};
            prof[i][2] = {x, y2,    -d27};
            prof[i][3] = {x, y3,    -d31};
            prof[i][4] = {x, lipY,  -dTop};
        }
        const Vec3 kSegRef[4] = {{0,1,0}, {0,0.4f,0.9f}, {0,0.15f,0.98f}, {0,0.05f,0.99f}};
        for (int i = 0; i < 8; ++i) {
            for (int k = 0; k < 4; ++k) {
                emitOrientedQuad(prof[i][k], prof[i + 1][k], prof[i + 1][k + 1], prof[i][k + 1], kSegRef[k], mir);
            }
        }
        // Inner side wall (X = 33.20) & Outer side wall (X = 59.15, top-rear shared with pCross)
        for (int side = 0; side < 2; ++side) {
            int si = (side == 0) ? 0 : 8;
            Vec3 topF = {kTrigX[si], evalDivY(kTrigX[si]), -11.15f};
            Vec3 nIn = (side == 0) ? Vec3{1.0f, 0.0f, 0.0f} : Vec3{-1.0f, 0.0f, 0.0f};
            for (int k = 0; k < 4; ++k) {
                Vec3 pHi = (side == 1 && k == 3) ? pCross : prof[si][k + 1];
                emitOrientedTri(topF, prof[si][k], pHi, nIn, mir);
            }
        }
        glEnd();
    }

    // Rear outer corner shoulder top cap strictly outside trigger X_max=58.70 & bumper X_max=59.90
    if (!shadowPass) applyTitaniumMaterial(theme);
    glBegin(GL_TRIANGLES);
    for (int m = 0; m < 2; ++m) {
        bool mir = (m == 1);
        // Outer divider front/rear wall extension to pDivOut/pDivOutR (seals Angle-view slit)
        emitOrientedQuad({60.20f, 30.8f, -10.65f}, {pDivOut.x, 30.8f, -10.65f}, pDivOut, rR, {0.0f, 0.0f, 1.0f}, mir);
        emitOrientedQuad({59.15f, 30.8f, -11.15f}, {pDivOutR.x, 30.8f, -11.15f}, pDivOutR, {59.15f, 34.15f, -11.15f}, {0.0f, 0.0f, -1.0f}, mir);
        // Rear outer corner shoulder top cap sealed to shared RearOuterTransition edge (mb[10]->ot5->pCross)
        Vec3 wFront = {59.15f, 34.15f, -11.15f};
        Vec3 wOuter = pDivOutR;
        emitOrientedTri(wFront, wOuter, fr[5],  up, mir);
        emitOrientedTri(wFront, fr[5],  ts[10], up, mir);
        emitOrientedTri(wFront, ts[10], mb[11], up, mir);
        emitOrientedTri(wFront, mb[11], mb[10], up, mir);
        emitOrientedTri(wFront, mb[10], ot5,    up, mir);
        emitOrientedTri(wFront, ot5,    pCross, up, mir);
    }
    glEnd();
}

static void drawR20BottomBridgeAndHeel(ThemeType theme, bool shadowPass) {
    if (!shadowPass) applyTitaniumMaterial(theme);

    const Vec3 down = {0.0f, -1.0f, 0.0f};
    const Vec3 innerDown = {-0.5f, -0.8f, -0.3f};

    Vec3 T = xydToGl(kR20HeelT);
    Vec3 C = xydToGl(kR20HeelC);
    Vec3 A = xydToGl(kR20HeelA);
    Vec3 O = xydToGl(kR20HeelO);
    Vec3 P = gHeelP_bev;
    Vec3 F = xydToGl(kR20HeelF);
    Vec3 E = xydToGl(kR20HeelE);

    // Controlled beveled trapezoidal heel cap (matches R20 minY ~ -51.55 mm)
    Vec3 ctr = v3Scale(v3Add(v3Add(T, C), v3Add(A, O)), 0.25f);
    Vec3 inNrm = v3Norm(v3Cross(v3Sub(O, T), v3Sub(C, T)));
    if (inNrm.y < 0.0f) inNrm = v3Scale(inNrm, -1.0f);

    float tT = std::max(0.0f, std::min(0.25f, (-51.55f - T.y) / (ctr.y - T.y)));
    Vec3 Tp = v3Add(v3Mix(T, ctr, tT), v3Scale(inNrm, 0.12f));
    Vec3 Cp = v3Add(v3Mix(C, ctr, 0.06f), v3Scale(inNrm, 0.35f));
    Vec3 Ap = v3Add(v3Mix(A, ctr, 0.06f), v3Scale(inNrm, 0.35f));
    Vec3 Op = v3Add(v3Mix(O, ctr, 0.06f), v3Scale(inNrm, 0.35f));

    glBegin(GL_TRIANGLES);
    for (int m = 0; m < 2; ++m) {
        bool mir = (m == 1);
        // Curved bottom center bridge (Y = -21.6, X = 0..33.5, apron front -> curved rear relief)
        const auto& rBot = gR20RearReliefLower[0];
        for (size_t c = 0; c + 1 < rBot.size(); ++c) {
            Vec3 f0 = {rBot[c].x,     -21.60f, -r20ApronBotD(rBot[c].x)};
            Vec3 f1 = {rBot[c + 1].x, -21.60f, -r20ApronBotD(rBot[c + 1].x)};
            emitOrientedQuad(f0, f1, rBot[c + 1], rBot[c], down, mir);
        }

        // Grip heel front-bottom chamfer (P -> F -> E -> O)
        emitOrientedTri(P, F, E, down, mir);
        emitOrientedTri(P, E, O, down, mir);

        // Tip-bottom wedge fanning across all 7 resampled vertices P..C (zero T-junctions!)
        for (int k = 0; k < WAIST_NU; ++k) {
            emitOrientedTri(Tp, gR20RearGripWaist[0][k], gR20RearGripWaist[0][k + 1], innerDown, mir);
        }

        // 1-ring chamfer skirt connecting outer edges (C->A, A->O, O->P) to beveled trapezoid (Tp, Cp, Ap, Op)
        emitOrientedTri(P, Tp, Op, down, mir);
        emitOrientedTri(P, Op, O, down, mir);
        emitOrientedTri(Tp, gR20RearInnerPalm[0][0], gR20RearInnerPalm[0][1], innerDown, mir);
        emitOrientedTri(Tp, gR20RearInnerPalm[0][1], gR20RearInnerPalm[0][2], innerDown, mir);
        emitOrientedTri(Tp, gR20RearInnerPalm[0][2], Cp, {0.0f, -0.4f, -0.9f}, mir);
        auto emitSkirt = [&](const std::vector<Vec3>& edge, const Vec3& iA, const Vec3& iB) {
            for (int k = 0; k < WAIST_NU; ++k)
                emitOrientedQuad(edge[k], edge[k + 1], v3Mix(iA, iB, (float)(k + 1) / WAIST_NU), v3Mix(iA, iB, (float)k / WAIST_NU), down, mir);
        };
        emitSkirt(gR20RearPalmBack[0], Cp, Ap);
        emitSkirt(gR20RearOuterTransition[0], Ap, Op);

        // Flat beveled trapezoidal heel cap
        emitOrientedTri(Tp, Cp, Ap, down, mir);
        emitOrientedTri(Tp, Ap, Op, down, mir);
    }
    glEnd();
}

void initHullGeometry() {
    // 1. Initialize 4x4 cubic Bezier waist patches (v=0 top, v=1 bottom -> Su x Sv points -Z outward!)
    for (int v = 0; v < 4; ++v) {
        for (int u = 0; u < 4; ++u) {
            Vec3 pL = xydToGl(kR20WaistLowCtrl[v][u]);
            Vec3 pH = xydToGl(kR20WaistHighCtrl[v][u]);
            gWaistLowR[v][u][0] = pL.x; gWaistLowR[v][u][1] = pL.y; gWaistLowR[v][u][2] = pL.z;
            gWaistHighR[v][u][0] = pH.x; gWaistHighR[v][u][1] = pH.y; gWaistHighR[v][u][2] = pH.z;
        }
    }
    mirrorPatchX4x4(gWaistLowR, gWaistLowL);
    mirrorPatchX4x4(gWaistHighR, gWaistHighL);

    // Lightly blend P toward (F+C)/2 by ~0.39 mm so bottom silhouette aligns with R20 (-51.55 mm)
    Vec3 P0 = xydToGl(kR20HeelP);
    Vec3 F0 = xydToGl(kR20HeelF);
    Vec3 C0 = xydToGl(kR20HeelC);
    gHeelP_bev = v3Mix(P0, v3Scale(v3Add(F0, C0), 0.5f), 0.078f);

    const float (*mf)[3] = &kR20MainFront[0][0];
    const float (*mb)[3] = &kR20MainBack[0][0];

    // Sample the exact 17 middle Y rows matching WaistLow (r=0..8) + WaistHigh (r=8..16)
    const int nMid = WAIST_NV * 2 + 1; // 17 rows
    std::vector<float> midY(nMid);
    std::vector<Vec3> wU0(nMid), wU1(nMid), wN0(nMid), wN1(nMid);

    for (int r = 0; r < nMid; ++r) {
        Vec3 p0, su0, sv0, p1, su1, sv1;
        if (r < WAIST_NV) {
            float v = 1.0f - (float)r / WAIST_NV;
            evalBezierPatch(&gWaistLowR[0][0][0], 4, 4, 0.0f, v, p0, su0, sv0);
            evalBezierPatch(&gWaistLowR[0][0][0], 4, 4, 1.0f, v, p1, su1, sv1);
            wN0[r] = v3Norm(v3Cross(su0, sv0));
            wN1[r] = v3Norm(v3Cross(su1, sv1));
        } else if (r == WAIST_NV) {
            Vec3 su0b, sv0b, su1b, sv1b;
            evalBezierPatch(&gWaistLowR[0][0][0], 4, 4, 0.0f, 0.0f, p0, su0, sv0);
            evalBezierPatch(&gWaistHighR[0][0][0], 4, 4, 0.0f, 1.0f, p0, su0b, sv0b);
            evalBezierPatch(&gWaistLowR[0][0][0], 4, 4, 1.0f, 0.0f, p1, su1, sv1);
            evalBezierPatch(&gWaistHighR[0][0][0], 4, 4, 1.0f, 1.0f, p1, su1b, sv1b);
            wN0[r] = v3Norm(v3Add(v3Norm(v3Cross(su0, sv0)), v3Norm(v3Cross(su0b, sv0b))));
            wN1[r] = v3Norm(v3Add(v3Norm(v3Cross(su1, sv1)), v3Norm(v3Cross(su1b, sv1b))));
        } else {
            float v = 1.0f - (float)(r - WAIST_NV) / WAIST_NV;
            evalBezierPatch(&gWaistHighR[0][0][0], 4, 4, 0.0f, v, p0, su0, sv0);
            evalBezierPatch(&gWaistHighR[0][0][0], 4, 4, 1.0f, v, p1, su1, sv1);
            wN0[r] = v3Norm(v3Cross(su0, sv0));
            wN1[r] = v3Norm(v3Cross(su1, sv1));
        }
        wU0[r] = p0;
        wU1[r] = p1;
        midY[r] = p0.y;
    }

    auto gfPt = [&](int r, int c) -> Vec3 {
        if (r == 7 && c == 0) return gHeelP_bev;
        return xydToGl(kR20GripFront[r][c]);
    };
    auto grPt = [&](int r, int c) -> Vec3 {
        if (r == 7 && c == 0) return gHeelP_bev;
        return xydToGl(kR20GripRear[r][c]);
    };

    // 2. Front bands (unified 26-row outer seam matching rear Bezier rows -> zero T-junctions!)
    // Split coplanar Z=0 front deck into 3 clean meshes around rail valley, Roof0/1, and flared vent lip
    const Vec2 r1Bot = {61.144f, 27.040f};
    const Vec2 r0Br  = {54.400f, 34.450f};
    const Vec2 r0Bl  = {37.618f, 35.984f};
    const Vec2 retTopRim = {33.596f, 38.010f};
    const Vec2 ventLipR  = {15.751f, -18.145f};

    std::vector<Vec2> ctrOuter;
    ctrOuter.push_back({-10.850f, -9.100f});
    ctrOuter.push_back({ 10.850f, -9.100f});
    for (int i = 1; i < 13; ++i) ctrOuter.push_back({kR20RailStations[i].leftX, kR20RailStations[i].y});
    ctrOuter.push_back(retTopRim);
    ctrOuter.push_back({ kR20MainFront[13][1][0], kR20MainFront[13][1][1]});
    ctrOuter.push_back({-kR20MainFront[13][1][0], kR20MainFront[13][1][1]});
    ctrOuter.push_back({-retTopRim.x, retTopRim.y});
    for (int i = 12; i >= 1; --i) ctrOuter.push_back({-kR20RailStations[i].leftX, kR20RailStations[i].y});

    std::vector<Vec2> ctrCCW = {
        {-CTR_HALF_BOT, CTR_Y_BOT}, {CTR_HALF_BOT, CTR_Y_BOT},
        { CTR_HALF_TOP, CTR_Y_TOP}, {-CTR_HALF_TOP, CTR_Y_TOP}
    };
    gR20FrontCenterMesh = tessellatePolygonWithHoles(ctrOuter, {std::vector<Vec2>(ctrCCW.rbegin(), ctrCCW.rend())});

    Vec3 pMid1 = sampleMainByY(mf, 7, 2, midY[1]);
    auto buildSideDeckOuter = [&](float sx) -> std::vector<Vec2> {
        std::vector<Vec2> pts = {
            {sx * 12.200f,  -9.100f},
            {sx * ventLipR.x, ventLipR.y},
            {sx * 22.000f, -18.520f},
            {sx * 33.500f, -18.768f}
        };
        for (int r = 2; r <= 10; ++r) {
            pts.push_back({sx * kR20MainFront[r][2][0], kR20MainFront[r][2][1]});
            if (r == 2) pts.push_back({sx * pMid1.x, pMid1.y});
        }
        pts.push_back({sx * r1Bot.x, r1Bot.y});
        pts.push_back({sx * r0Br.x,  r0Br.y});
        pts.push_back({sx * r0Bl.x,  r0Bl.y});
        for (int i = 11; i >= 1; --i) pts.push_back({sx * kR20RailStations[i].rightX, kR20RailStations[i].y});
        if (sx < 0.0f) std::reverse(pts.begin(), pts.end());
        return pts;
    };
    auto octCW = [](int bayIdx) -> std::vector<Vec2> {
        auto oct = makeChamferOctagon(BAY_CENTERS[bayIdx].x, BAY_CENTERS[bayIdx].y, SOCK_HALF, SOCK_CHAMFER);
        return std::vector<Vec2>(oct.rbegin(), oct.rend());
    };
    gR20FrontPanelRMesh = tessellatePolygonWithHoles(buildSideDeckOuter( 1.0f), {octCW(2), octCW(3)});
    gR20FrontPanelLMesh = tessellatePolygonWithHoles(buildSideDeckOuter(-1.0f), {octCW(0), octCW(1)});

    // Build E1 rail curved return (7 cols, C1 at left edge) + linear ramp (2 cols, split normals)
    gR20FrontPanelReturn.clear();
    gR20FrontPanelRamp.clear();
    gPanelReturnLeftNrm.assign(14, {0.0f, 0.0f, 1.0f});
    for (int r = 0; r < 13; ++r) {
        const auto& st = kR20RailStations[r];
        float spanRun = st.rightX - st.leftX - 0.55f;
        std::vector<Vec3> retRow;
        for (int c = 0; c < kR20RailCols; ++c) {
            float s = (float)c / (kR20RailCols - 1);
            float x = st.leftX + s * spanRun;
            float d = st.drop * std::pow(s, 1.85f);
            retRow.push_back({x, st.y, -d});
        }
        gR20FrontPanelReturn.push_back(std::move(retRow));
        gR20FrontPanelRamp.push_back({
            {st.rightX - 0.55f, st.y, -st.drop},
            {st.rightX,         st.y,  0.0f}
        });
    }
    // Top row welded to front top rim -> Roof0 top-left corner (37.580, 37.771, -roof0D)
    {
        std::vector<Vec3> topRet;
        const float y0 = retTopRim.y, y1 = 37.771f;
        for (int c = 0; c < kR20RailCols; ++c) {
            float s = (float)c / (kR20RailCols - 1);
            float y = y0 + s * (y1 - y0);
            float t = std::max(0.0f, std::min(1.0f, (y - 36.0f) / 2.5f));
            float lx = 32.830f + t * (33.800f - 32.830f);
            float rx = 37.630f + t * (39.800f - 37.630f);
            float dr = 0.230f  + t * (0.012f  - 0.230f);
            float x = (c == kR20RailCols - 1) ? 37.580f : (lx + s * (rx - lx - 0.55f));
            float dRail = dr * std::pow(s, 1.85f);
            float d = (c == kR20RailCols - 1) ? roof0Depth(x, y) : std::max(dRail, std::max(0.0f, roof0Depth(x, y)));
            topRet.push_back({x, y, -d});
        }
        gR20FrontPanelReturn.push_back(std::move(topRet));
    }

    // Cached upper rear bridge flat meshes (Y >= -11.32, zero duct hole!) and rear seat floor
    static const float kSeatHalf[][2] = {
        {27.77f, 39.00f}, {27.77f, 13.38f}, {27.56f, 12.21f}, {26.96f, 11.40f},
        {24.41f,  9.29f}, {23.86f,  8.63f}, {23.72f,  7.78f}, {23.72f,-10.90f},
        {22.64f,-11.32f}, {15.51f,-11.32f}, {14.38f,-10.19f}, {14.38f, -4.09f},
        {13.31f, -3.02f}
    };
    const int nS = (int)(sizeof(kSeatHalf) / sizeof(kSeatHalf[0]));
    gR20SeatPoly.clear();
    for (int i = 0; i < nS; ++i)      gR20SeatPoly.push_back({-kSeatHalf[i][0], kSeatHalf[i][1]});
    for (int i = nS - 1; i >= 0; --i) gR20SeatPoly.push_back({ kSeatHalf[i][0], kSeatHalf[i][1]});

    std::vector<Vec2> bridgeTab = {
        {-15.51f,-11.32f}, { 15.51f,-11.32f}, { 14.38f,-10.19f}, { 14.38f, -4.09f},
        { 13.31f, -3.02f}, {-13.31f, -3.02f}, {-14.38f, -4.09f}, {-14.38f,-10.19f}
    };
    auto buildBridgeSide = [&](float sx) -> std::vector<Vec2> {
        std::vector<Vec2> pts = {
            {sx * 22.64f, -11.32f}, {sx * 28.75f, -11.32f}, {sx * 28.75f, 39.00f}
        };
        for (int i = 0; i <= 7; ++i) pts.push_back({sx * kSeatHalf[i][0], kSeatHalf[i][1]});
        if (sx < 0.0f) std::reverse(pts.begin(), pts.end());
        return pts;
    };
    gR20RearBridgeTabMesh   = tessellatePolygonWithHoles(bridgeTab, {});
    gR20RearBridgeSideRMesh = tessellatePolygonWithHoles(buildBridgeSide( 1.0f), {});
    gR20RearBridgeSideLMesh = tessellatePolygonWithHoles(buildBridgeSide(-1.0f), {});
    gR20RearSeatFloorMesh   = tessellatePolygonWithHoles(gR20SeatPoly, {});
    gR20FrontGripInnerBevel.clear();
    for (int r = 7; r >= 0; --r) gR20FrontGripInnerBevel.push_back({gfPt(r, 0), gfPt(r, 1)});
    gR20FrontGripInnerBevel.push_back({xydToGl(kR20MainFront[0][1]), xydToGl(kR20MainFront[0][2])});

    auto buildFrontBand = [&](int gC0, int gC1, int mC0, int mC1) -> Grid {
        Grid out;
        for (int r = 7; r >= 0; --r) {
            std::vector<Vec3> row;
            for (int c = gC0; c <= gC1; ++c) row.push_back(gfPt(r, c));
            out.push_back(std::move(row));
        }
        for (int r = 0; r < nMid; ++r) {
            std::vector<Vec3> row;
            for (int c = mC0; c <= mC1; ++c) row.push_back(sampleMainByY(mf, 7, c, midY[r]));
            out.push_back(std::move(row));
        }
        std::vector<Vec3> row32, topRow;
        for (int c = mC0; c <= mC1; ++c) {
            row32.push_back(xydToGl(kR20MainFront[12][c]));
            topRow.push_back(xydToGl(kR20MainFront[13][c]));
        }
        out.push_back(std::move(row32));
        out.push_back(std::move(topRow));
        return out;
    };
    gR20FrontGripSlope       = buildFrontBand(1, 2, 2, 3);
    gR20FrontOuterMicroBevel = buildFrontBand(2, 3, 3, 4);
    gR20FrontOuterFlank      = buildFrontBand(3, 5, 4, 6);

    // E1 Roof1 cut: clamp gripSlope / outerMicroBevel behind Roof1 plane and extract matched outer curve
    gR20Roof1OuterPts.clear();
    gR20Roof1OuterPts.push_back({r1Bot.x, r1Bot.y, 0.0f});
    for (size_t r = 0; r < gR20FrontGripSlope.size(); ++r) {
        for (int c = 0; c < 2; ++c) {
            Vec3& p = gR20FrontGripSlope[r][c];
            if (p.y > r1Bot.y && p.x > 54.4f) {
                float d1 = roof1Depth(p.x, p.y);
                if (d1 > 0.0f && -d1 < p.z) p.z = -d1;
            }
        }
        const Vec3& p0 = gR20FrontGripSlope[r][0];
        if (p0.y > r1Bot.y && p0.x > 54.4f) {
            gR20Roof1OuterPts.push_back(p0);
        }
    }
    gR20Roof1OuterPts.push_back({57.470f, 35.830f, -roof1Depth(57.470f, 35.830f)});
    for (size_t r = 0; r < gR20FrontOuterMicroBevel.size(); ++r) {
        Vec3& p = gR20FrontOuterMicroBevel[r][0];
        if (p.y > r1Bot.y && p.x > 54.4f) {
            float d1 = roof1Depth(p.x, p.y);
            if (d1 > 0.0f && -d1 < p.z) p.z = -d1;
        }
    }

    // 3. Rear Center Bridge wing (X=28.75..33.5, trimmed to Y >= -11.32; col 1 welded to Bezier u=0!)
    auto evalWaistLowAtY = [&](float targetY, Vec3& outP, Vec3& outN) {
        float lo = 0.0f, hi = 1.0f;
        Vec3 su, sv;
        for (int it = 0; it < 24; ++it) {
            float mid = 0.5f * (lo + hi);
            evalBezierPatch(&gWaistLowR[0][0][0], 4, 4, 0.0f, mid, outP, su, sv);
            if (outP.y > targetY) lo = mid;
            else hi = mid;
        }
        float v = 0.5f * (lo + hi);
        evalBezierPatch(&gWaistLowR[0][0][0], 4, 4, 0.0f, v, outP, su, sv);
        outN = v3Norm(v3Cross(su, sv));
    };

    gR20RearCenterBridge.clear();
    gBridgeRightNrm.clear();
    {
        Vec3 pS, nS;
        evalWaistLowAtY(-11.32f, pS, nS);
        gR20RearCenterBridge.push_back({{28.75f, -11.32f, Z_REAR_DECK}, pS});
        gBridgeRightNrm.push_back(nS);
    }
    for (int r = 0; r < nMid; ++r) {
        if (midY[r] <= -11.32f) continue;
        gR20RearCenterBridge.push_back({
            sampleMainByY(mb, 13, 2, midY[r]),
            wU0[r]
        });
        gBridgeRightNrm.push_back(wN0[r]);
    }
    gR20RearCenterBridge.push_back({xydToGl(kR20MainBack[12][2]), xydToGl(kR20MainBack[12][3])});
    gR20RearCenterBridge.push_back({xydToGl(kR20MainBack[13][2]), xydToGl(kR20MainBack[13][3])});
    gBridgeRightNrm.push_back({0, 0, 0});
    gBridgeRightNrm.push_back({0, 0, 0});

    // 3b. E2 Arched Lower Rear Relief (Y = -21.6 .. -11.32, X = 0 .. 33.5, exact R20 relief formula)
    static const float kRelX[22] = {
        0.0f, 2.0f, 4.0f, 6.0f, 8.0f, 10.0f, 11.2f, 12.296901f,
        14.0f, 16.0f, 18.0f, 20.0f, 22.0f, 24.0f, 26.0f, 28.0f,
        28.75f, 30.0f, 31.0f, 32.0f, 32.75f, 33.5f
    };
    static const float kRelLowY[11] = {
        -21.60f, -21.20f, -20.70f, -20.00f, -19.00f, -18.00f,
        -17.00f, -16.50f, -16.10f, -16.00f, -15.90f
    };
    gR20RearReliefLower.clear();
    gReliefLowerRightNrm.clear();
    for (int ry = 0; ry < 11; ++ry) {
        float y = kRelLowY[ry];
        std::vector<Vec3> row;
        for (int cx = 0; cx < 21; ++cx) {
            float x = kRelX[cx];
            row.push_back({x, y, -r20ReliefDepth(x, y)});
        }
        Vec3 pS, nS;
        evalWaistLowAtY(y, pS, nS);
        row.push_back(pS);
        gReliefLowerRightNrm.push_back(nS);
        gR20RearReliefLower.push_back(std::move(row));
    }

    gR20RearReliefSide.clear();
    gReliefSideRightNrm.clear();
    for (int ry = 0; ry < 9; ++ry) {
        float y = -15.90f + (float)ry / 8.0f * (-11.45f - (-15.90f));
        float x0 = r20DuctHalfX(y);
        std::vector<Vec3> row;
        for (int cx = 7; cx < 21; ++cx) {
            float tx = (kRelX[cx] - 12.296901f) / (33.5f - 12.296901f);
            float x = x0 + tx * (33.5f - x0);
            row.push_back({x, y, -r20ReliefDepth(x, y)});
        }
        Vec3 pS, nS;
        evalWaistLowAtY(y, pS, nS);
        row.push_back(pS);
        gReliefSideRightNrm.push_back(nS);
        gR20RearReliefSide.push_back(std::move(row));
    }

    gR20RearReliefTop.clear();
    {
        std::vector<Vec3> r0, r1;
        const float topInner[6] = {0.0f, 2.0f, 4.0f, 6.0f, 8.0f, 10.55f};
        for (int i = 0; i < 6; ++i) {
            r0.push_back({topInner[i], -11.45f, -r20ReliefDepth(topInner[i], -11.45f)});
            r1.push_back({topInner[i], -11.32f,  Z_REAR_DECK});
        }
        const auto& sTop = gR20RearReliefSide.back();
        for (size_t c = 1; c < sTop.size(); ++c) {
            r0.push_back(sTop[c]);
            r1.push_back({sTop[c].x, -11.32f, Z_REAR_DECK});
        }
        gR20RearReliefTop.push_back(std::move(r0));
        gR20RearReliefTop.push_back(std::move(r1));
    }

    // 4. Rear Grip Waist below Y=-21.6 (9 x 7, welded to WaistLow v=1!)
    gR20RearGripWaist.clear();
    for (int r = 7; r >= 0; --r) {
        std::vector<Vec3> row;
        for (int s = 0; s < 3; ++s) {
            row.push_back(grPt(r, s));
            row.push_back(v3Mix(grPt(r, s), grPt(r, s + 1), 0.5f));
        }
        row.push_back(grPt(r, 3));
        gR20RearGripWaist.push_back(std::move(row));
    }
    std::vector<Vec3> lowBotEdge(WAIST_NU + 1);
    gGripWaistTopNrm.resize(WAIST_NU + 1);
    for (int k = 0; k <= WAIST_NU; ++k) {
        Vec3 su, sv;
        evalBezierPatch(&gWaistLowR[0][0][0], 4, 4, (float)k / WAIST_NU, 1.0f, lowBotEdge[k], su, sv);
        gGripWaistTopNrm[k] = v3Norm(v3Cross(su, sv));
    }
    gR20RearGripWaist.push_back(std::move(lowBotEdge));

    // 5. Rear Waist Top Strip Y=29..39 (3 x 7, welded to WaistHigh v=0 & smooth U-arc cradle!)
    std::vector<Vec3> highTopEdge(WAIST_NU + 1), midWaistEdge(WAIST_NU + 1), crownWaistEdge(WAIST_NU + 1);
    gWaistTopBotNrm.resize(WAIST_NU + 1);
    for (int k = 0; k <= WAIST_NU; ++k) {
        Vec3 su, sv;
        evalBezierPatch(&gWaistHighR[0][0][0], 4, 4, (float)k / WAIST_NU, 0.0f, highTopEdge[k], su, sv);
        gWaistTopBotNrm[k] = v3Norm(v3Cross(su, sv));
    }
    for (int s = 0; s < 3; ++s) {
        midWaistEdge[s * 2]       = xydToGl(kR20MainBack[12][3 + s]);
        midWaistEdge[s * 2 + 1]   = v3Mix(xydToGl(kR20MainBack[12][3 + s]), xydToGl(kR20MainBack[12][4 + s]), 0.5f);
        crownWaistEdge[s * 2]     = xydToGl(kR20MainBack[13][3 + s]);
        crownWaistEdge[s * 2 + 1] = v3Mix(xydToGl(kR20MainBack[13][3 + s]), xydToGl(kR20MainBack[13][4 + s]), 0.5f);
    }
    midWaistEdge[6] = xydToGl(kR20MainBack[12][6]);
    crownWaistEdge[6] = xydToGl(kR20MainBack[13][6]);
    for (int k = 0; k <= WAIST_NU; ++k) applyCradleMidAndCrown(highTopEdge[k], midWaistEdge[k], crownWaistEdge[k]);
    gR20RearWaistTopStrip = {highTopEdge, midWaistEdge, crownWaistEdge};

    // 6. Rear Inner Palm (X=44..55.7, 27 rows; col 0 rows 8..24 welded to Bezier u=1!)
    gR20RearInnerPalm.clear();
    gInnerPalmLeftNrm.clear();
    for (int r = 7; r >= 0; --r) {
        gR20RearInnerPalm.push_back({grPt(r, 3), grPt(r, 4), grPt(r, 5)});
        gInnerPalmLeftNrm.push_back({0, 0, 0});
    }
    for (int r = 0; r < nMid; ++r) {
        Vec3 c8 = sampleMainByY(mb, 13, 8, midY[r]);
        gR20RearInnerPalm.push_back({wU1[r], v3Mix(wU1[r], c8, 0.5f), c8});
        gInnerPalmLeftNrm.push_back(wN1[r]);
    }
    {
        Vec3 m6 = xydToGl(kR20MainBack[12][6]), m8 = xydToGl(kR20MainBack[12][8]);
        Vec3 c6 = xydToGl(kR20MainBack[13][6]), c8 = xydToGl(kR20MainBack[13][8]);
        applyCradleMidAndCrown(gR20RearInnerPalm[24][0], m6, c6);
        applyCradleMidAndCrown(gR20RearInnerPalm[24][2], m8, c8);
        gR20RearInnerPalm.push_back({m6, v3Mix(m6, m8, 0.5f), m8});
        gR20RearInnerPalm.push_back({c6, v3Mix(c6, c8, 0.5f), c8});
    }
    gInnerPalmLeftNrm.push_back({0, 0, 0});
    gInnerPalmLeftNrm.push_back({0, 0, 0});

    // Unify area-weighted normals across internal inner-zone seams (keep main ridges crisp!)
    auto accumColEdgeNormals = [](const Grid& g, bool flipWinding, bool rightEdge) {
        size_t nR = g.size(), nC = g[0].size();
        size_t c = rightEdge ? (nC - 2) : 0, cEdge = rightEdge ? (nC - 1) : 0;
        std::vector<Vec3> out(nR, {0, 0, 0});
        auto acc = [&](size_t r0, size_t c0, size_t r1, size_t c1, size_t r2, size_t c2) {
            Vec3 fn = v3Cross(v3Sub(g[r1][c1], g[r0][c0]), v3Sub(g[r2][c2], g[r0][c0]));
            if (c0 == cEdge) out[r0] = v3Add(out[r0], fn);
            if (c1 == cEdge) out[r1] = v3Add(out[r1], fn);
            if (c2 == cEdge) out[r2] = v3Add(out[r2], fn);
        };
        for (size_t r = 0; r + 1 < nR; ++r) {
            if (!flipWinding) { acc(r, c, r, c + 1, r + 1, c + 1); acc(r, c, r + 1, c + 1, r + 1, c); }
            else              { acc(r, c, r + 1, c, r + 1, c + 1); acc(r, c, r + 1, c + 1, r, c + 1); }
        }
        return out;
    };
    auto gwR = accumColEdgeNormals(gR20RearGripWaist, true, true), ipL = accumColEdgeNormals(gR20RearInnerPalm, true, false);
    auto wtL = accumColEdgeNormals(gR20RearWaistTopStrip, true, false), wtR = accumColEdgeNormals(gR20RearWaistTopStrip, true, true);
    auto cbR = accumColEdgeNormals(gR20RearCenterBridge, true, true);
    gGripWaistRightNrm.assign(gR20RearGripWaist.size(), {0, 0, 0});
    for (int r = 0; r < 8; ++r) { gGripWaistRightNrm[r] = gInnerPalmLeftNrm[r] = v3Norm(v3Add(gwR[r], ipL[r])); }
    gGripWaistRightNrm[8] = wN1[0];
    Vec3 nMidR = v3Norm(v3Add(wtR[1], ipL[25])), nTopR = v3Norm(v3Add(wtR[2], ipL[26]));
    Vec3 nMidL = v3Norm(v3Add(cbR[cbR.size() - 2], wtL[1])), nTopL = v3Norm(v3Add(cbR.back(), wtL[2]));
    gWaistTopRightNrm = {wN1.back(), nMidR, nTopR}; gInnerPalmLeftNrm[25] = nMidR; gInnerPalmLeftNrm[26] = nTopR;
    gWaistTopLeftNrm  = {wN0.back(), nMidL, nTopL}; gBridgeRightNrm[gBridgeRightNrm.size() - 2] = nMidL; gBridgeRightNrm.back() = nTopL;


    // 7. Rear Outer Bands (27 rows, subdivided laterally with shoulder-under Hermite blend inside Y in 14..32!)
    auto buildRear2Col = [&](int gC, int mC) -> Grid {
        Grid out;
        for (int r = 7; r >= 0; --r) out.push_back({grPt(r, gC), grPt(r, gC + 1)});
        for (int r = 0; r < nMid; ++r) out.push_back({sampleMainByY(mb, 13, mC, midY[r]), sampleMainByY(mb, 13, mC + 1, midY[r])});
        out.push_back({xydToGl(kR20MainBack[12][mC]), xydToGl(kR20MainBack[12][mC + 1])});
        out.push_back({xydToGl(kR20MainBack[13][mC]), xydToGl(kR20MainBack[13][mC + 1])});
        return out;
    };
    Grid rawPalmBack   = buildRear2Col(5, 8);
    Grid rawOuterTrans = buildRear2Col(6, 9);
    Grid rawOuterSideA = buildRear2Col(7, 10);
    gR20RearOuterSideB = buildRear2Col(8, 11);

    auto colIP1   = getCol(gR20RearInnerPalm, 1);
    auto colPB0   = getCol(rawPalmBack, 0);
    auto colOT1   = getCol(rawOuterTrans, 1);
    auto colOSA0  = getCol(rawOuterTrans, 0);
    auto colOSA1  = getCol(rawOuterSideA, 1);
    auto colOSB1  = getCol(gR20RearOuterSideB, 1);

    gR20RearPalmBack        = subdivideBandLateral(rawPalmBack,   &colIP1,  &colOT1,  WAIST_NU, false);
    gR20RearOuterTransition = subdivideBandLateral(rawOuterTrans, &colPB0,  &colOSA1, WAIST_NU, true);
    gR20RearOuterSideA      = subdivideBandLateral(rawOuterSideA, &colOSA0, &colOSB1, WAIST_NU, true);
    // Smooth R20 U-arc trigger cradle lip across rows 25 & 26 of RearPalmBack & welded OuterTransition
    for (int k = 0; k <= WAIST_NU; ++k) {
        applyCradleMidAndCrown(gR20RearPalmBack[24][k], gR20RearPalmBack[25][k], gR20RearPalmBack[26][k]);
        applyCradleMidAndCrown(gR20RearOuterTransition[24][k], gR20RearOuterTransition[25][k], gR20RearOuterTransition[26][k]);
    }

    // 8. Inner grip crotch wall (9 x 2)
    gR20InnerCrotchWall.clear();
    for (int r = 7; r >= 0; --r) gR20InnerCrotchWall.push_back({gfPt(r, 0), grPt(r, 0)});
    gR20InnerCrotchWall.push_back({xydToGl(kR20MainFront[0][1]), xydToGl(kR20MainBack[0][3])});
}

void cleanupHullGeometry() {
    gR20FrontCenterMesh.verts.clear();
    gR20FrontPanelRMesh.verts.clear();
    gR20FrontPanelLMesh.verts.clear();
    gR20RearBridgeTabMesh.verts.clear();
    gR20RearBridgeSideRMesh.verts.clear();
    gR20RearBridgeSideLMesh.verts.clear();
    gR20RearSeatFloorMesh.verts.clear();
    gR20SeatPoly.clear();
    gR20FrontGripInnerBevel.clear();
    gR20FrontGripSlope.clear();
    gR20FrontOuterMicroBevel.clear();
    gR20FrontOuterFlank.clear();
    gR20FrontPanelReturn.clear();
    gR20FrontPanelRamp.clear();
    gPanelReturnLeftNrm.clear();
    gR20Roof1OuterPts.clear();
    gR20RearReliefLower.clear();
    gR20RearReliefSide.clear();
    gR20RearReliefTop.clear();
    gReliefLowerRightNrm.clear();
    gReliefSideRightNrm.clear();
    gR20RearCenterBridge.clear();
    gR20RearGripWaist.clear();
    gR20RearWaistTopStrip.clear();
    gR20RearInnerPalm.clear();
    gR20RearPalmBack.clear();
    gR20RearOuterTransition.clear();
    gR20RearOuterSideA.clear();
    gR20RearOuterSideB.clear();
    gR20InnerCrotchWall.clear();
    gBridgeRightNrm.clear();
    gInnerPalmLeftNrm.clear();
    gWaistTopBotNrm.clear();
    gGripWaistTopNrm.clear();
    gGripWaistRightNrm.clear();
    gWaistTopLeftNrm.clear();
    gWaistTopRightNrm.clear();
}

float queryRearFlankZ(float x, float y) {
    float ax = std::fabs(x);
    if (ax <= 24.0f) return -29.0f;
    int r0 = 0;
    for (int r = 0; r < 12; ++r)
        if (y >= kR20MainBack[r][0][1]) r0 = r;
    int r1 = std::min(13, r0 + 1);
    float y0 = kR20MainBack[r0][0][1], y1 = kR20MainBack[r1][0][1];
    float ty = (std::fabs(y1 - y0) > 1e-4f) ? std::max(0.0f, std::min(1.0f, (y - y0) / (y1 - y0))) : 0.0f;
    auto sampleRowD = [&](int r) -> float {
        if (ax <= kR20MainBack[r][0][0]) return kR20MainBack[r][0][2];
        for (int c = 0; c < 12; ++c) {
            float x0 = kR20MainBack[r][c][0], x1 = kR20MainBack[r][c + 1][0];
            if (ax >= x0 && ax <= x1) {
                float tx = (std::fabs(x1 - x0) > 1e-4f) ? (ax - x0) / (x1 - x0) : 0.0f;
                return kR20MainBack[r][c][2] + (kR20MainBack[r][c + 1][2] - kR20MainBack[r][c][2]) * tx;
            }
        }
        return kR20MainBack[r][12][2];
    };
    return -(sampleRowD(r0) * (1.0f - ty) + sampleRowD(r1) * ty);
}

bool runSculptedClearanceAudit(bool verbose) {
    float minX = 1e9f, maxX = -1e9f, minY = 1e9f, maxY = -1e9f, minZ = 1e9f, maxZ = -1e9f, minTiltY = 1e9f;
    const float tiltRad = -10.0f * (float)M_PI / 180.0f;
    const float cosT = std::cos(tiltRad), sinT = std::sin(tiltRad);
    auto visit = [&](const Vec3& p) {
        minX = std::min(minX, -p.x); maxX = std::max(maxX, p.x);
        minY = std::min(minY,  p.y); maxY = std::max(maxY, p.y);
        minZ = std::min(minZ,  p.z); maxZ = std::max(maxZ, p.z);
        minTiltY = std::min(minTiltY, p.y * cosT - p.z * sinT);
    };
    for (const auto* g : {&gR20FrontGripInnerBevel,
                          &gR20FrontGripSlope, &gR20FrontOuterMicroBevel, &gR20FrontOuterFlank,
                          &gR20RearCenterBridge, &gR20RearReliefLower, &gR20RearReliefSide,
                          &gR20RearReliefTop, &gR20RearGripWaist, &gR20RearWaistTopStrip,
                          &gR20RearInnerPalm, &gR20RearPalmBack, &gR20RearOuterTransition,
                          &gR20RearOuterSideA, &gR20RearOuterSideB}) {
        for (const auto& r : *g) for (const auto& p : r) visit(p);
    }
    for (int r = 0; r < 7; ++r) for (int c = 0; c < 12; ++c) visit(xydToGl(kR20Bumper[r][c]));
    for (int r = 0; r < 8; ++r) for (int c = 0; c < 16; ++c) visit(xydToGl(kR20Trigger[r][c]));
    visit({0.0f, 0.0f, 10.8f}); // stick thumb peak (nominal R20 <= 11.0 mm)

    // 1. Sampled trigger 0..16 deg (17 angles) vs pocket floor Y=23.5, front wall D=11.15, rear shell & bumper
    float trigFloorGap = 1e9f, trigRearGap = 1e9f, trigFrontGap = 1e9f;
    for (int deg = 0; deg <= 16; ++deg) {
        float th = -(float)deg * (float)M_PI / 180.0f;
        float cs = std::cos(th), sn = std::sin(th);
        for (int r = 0; r < 8; ++r) {
            for (int c = 0; c < 16; ++c) {
                Vec3 p = xydToGl(kR20Trigger[r][c]);
                float vy = p.y - 37.0f, vz = p.z + 14.0f;
                float ry = vy * cs - vz * sn + 37.0f;
                float rz = vy * sn + vz * cs - 14.0f;
                trigFloorGap = std::min(trigFloorGap, ry - 23.5f);
                trigFrontGap = std::min(trigFrontGap, (-rz) - 11.15f);
                if (ry <= 33.0f) {
                    float shellZ = queryRearFlankZ(p.x, ry);
                    trigRearGap = std::min(trigRearGap, rz - shellZ);
                }
            }
        }
    }
    float bumpFloorGap = 1e9f, bumpRearGap = 1e9f, bumpInnerGap = 1e9f;
    for (int r = 0; r < 7; ++r) {
        for (int c = 0; c < 12; ++c) {
            Vec3 p = xydToGl(kR20Bumper[r][c]);
            bumpFloorGap = std::min(bumpFloorGap, p.y - 30.8f);
            bumpRearGap  = std::min(bumpRearGap,  10.65f - (-p.z));
            bumpInnerGap = std::min(bumpInnerGap, p.x - 30.35f);
        }
    }

    // 2. Sampled rear 4-wing nominal Z-clearance vs rear shell (14 stations x 2 wings)
    float wingMinGap = 1e9f;
    const float kBendX = 33.6f, kRadius = 6.5f, kFlatD = 31.16f;
    const float kPhi = 40.0f * (float)M_PI / 180.0f, kSlope = std::tan(kPhi);
    for (int j = 0; j < 2; ++j) {
        float y0 = (j == 0) ? 4.0f : -6.15f;
        float y1 = (j == 0) ? -2.25f : -17.15f;
        float x1 = (j == 0) ? 38.95f : 40.6f;
        for (int s = 0; s < 14; ++s) {
            float t = (float)s / 13.0f;
            float wx = 24.0f + (x1 - 24.0f) * t;
            float wy = y0 + (y1 - y0) * t;
            float dt = std::max(0.0f, wx - kBendX);
            float q = std::min(dt, kRadius * std::sin(kPhi));
            float wingInD = kFlatD + (kRadius - std::sqrt(std::max(0.0f, kRadius * kRadius - q * q)) + (dt - q) * kSlope);
            float shellD = -queryRearFlankZ(wx, wy);
            wingMinGap = std::min(wingMinGap, wingInD - shellD);
        }
    }

    // 3. Nominal rear-plate bay clearance, flange seat gap & -32 mm straight separation
    float plateSideGap  = 27.77f - 27.55f;
    float flangeSeatGap = 35.90f - 35.70f;
    float pullEndSep    = (-25.2f - REAR_PULL_MAX_MM) - minZ; // negative => completely behind shell

    // 4. Staggered front-swap vertical margin
    float swapLowMargin  = SWAP_DZ_LOW  - (STICK_TOP_Z + 4.2f);
    float swapHighMargin = SWAP_DZ_HIGH - (SWAP_DZ_LOW + STICK_TOP_Z + 4.2f);

    float floorGap = (minTiltY + 0.28f / WORLD_SCALE) - GROUND_Y;
    bool okTrigFloor = (trigFloorGap >= 0.2f && trigFrontGap >= 0.1f && bumpFloorGap >= 0.1f && bumpRearGap >= 0.1f && bumpInnerGap >= 0.1f);
    bool okTrigRear  = (trigRearGap  >= 0.2f);
    bool okWing      = (wingMinGap   >= 0.0f);
    bool okPlate     = (plateSideGap >= 0.1f && flangeSeatGap >= 0.1f && pullEndSep < -5.0f);
    bool okSwap      = (swapLowMargin >= 0.5f && swapHighMargin >= 0.5f);
    bool allOk       = okTrigFloor && okTrigRear && okWing && okPlate && okSwap;

    if (verbose) {
        std::printf("[R20 M1-E Sampled 3D Clearance Audit (no continuous swept collision)]\n");
        std::printf("  BBox X / Y / Z (mm)        : [%.2f, %.2f] / [%.2f, %.2f] / [%.2f, %.2f]\n",
                    minX, maxX, minY, maxY, minZ, maxZ);
        std::printf("  Floor clearance (tilt -10) : %5.2f mm (informational)\n", floorGap);
        std::printf("  Trigger 0..16d flr/frt/shl : %.2f / %.2f / %.2f mm -> %s\n",
                    trigFloorGap, trigFrontGap, trigRearGap, (okTrigFloor && okTrigRear) ? "PASS" : "FAIL");
        std::printf("  Bumper flr/rear/inner gap  : %.2f / %.2f / %.2f mm -> %s\n",
                    bumpFloorGap, bumpRearGap, bumpInnerGap,
                    (bumpFloorGap >= 0.1f && bumpRearGap >= 0.1f && bumpInnerGap >= 0.1f) ? "PASS" : "FAIL");
        std::printf("  Rear wings Z-gap (sampled) : %5.2f mm -> %s\n", wingMinGap,   okWing      ? "PASS" : "FAIL");
        std::printf("  Rear plate side/flange/sep : %.2f / %.2f / %.2f mm -> %s\n",
                    plateSideGap, flangeSeatGap, -pullEndSep, okPlate ? "PASS" : "FAIL");
        std::printf("  Staggered swap margins     : %.2f / %.2f mm -> %s\n",
                    swapLowMargin, swapHighMargin, okSwap ? "PASS" : "FAIL");
    }
    return allOk;
}

void drawControllerShouldersOnly(const Configuration& cfg,
                                 const PresentationState& pres,
                                 int partMode,
                                 float overrideTrigDeg) {
    drawR20Shoulders(cfg.theme, pres, true, partMode, overrideTrigDeg);
}

void drawControllerHull(const Configuration& cfg,
                        const SwapTransaction& /*tx*/,
                        const PresentationState& pres,
                        bool shadowPass,
                        bool includeMovableShoulders,
                        bool includeFrontDetails) {
    // 1. R20 Front Half-Shell Bands (split normals at sharp creases)
    if (!shadowPass) applyCeramicMaterial(cfg.theme);
    emitTessMeshZ(gR20FrontCenterMesh, Z_FRONT, false);
    emitTessMeshZ(gR20FrontPanelRMesh, Z_FRONT, false);
    emitTessMeshZ(gR20FrontPanelLMesh, Z_FRONT, false);
    drawMirroredGrid(gR20FrontPanelReturn, false, &gPanelReturnLeftNrm);
    drawMirroredGrid(gR20FrontPanelRamp,   false);
    drawR20FrontPanelCapsAndRoofs();
    drawR20FrontApronAndVentMouth(cfg.theme, shadowPass);
    drawMirroredGrid(gR20FrontGripInnerBevel, false);
    drawMirroredGrid(gR20FrontGripSlope,      false);

    if (!shadowPass) applyCeramicBevelMaterial(cfg.theme);
    drawMirroredGrid(gR20FrontOuterMicroBevel, false);

    if (!shadowPass) applyDarkSeamMaterial();
    drawMirroredGrid(gR20FrontOuterFlank, false);

    // 2. R20 Rear Half-Shell Bands (G1-welded to Bezier waist patches with continuous world diamond UV!)
    if (!shadowPass) applyTitaniumMaterial(cfg.theme);
    bool useTex = (!shadowPass && !isClayMaterialOverride());
    if (useTex) beginTexturedSurface(gTex.gripDiamond, GL_MODULATE);
    drawMirroredGrid(gR20RearCenterBridge,    true, nullptr, &gBridgeRightNrm);
    drawMirroredGrid(gR20RearGripWaist,       true, nullptr, &gGripWaistRightNrm, &gGripWaistTopNrm);
    drawMirroredGrid(gR20RearWaistTopStrip,   true, &gWaistTopLeftNrm, &gWaistTopRightNrm, nullptr, &gWaistTopBotNrm);
    drawMirroredGrid(gR20RearInnerPalm,       true, &gInnerPalmLeftNrm);
    drawMirroredGrid(gR20RearPalmBack,        true);
    drawMirroredGrid(gR20RearOuterTransition, true);
    drawMirroredGrid(gR20RearOuterSideA,      true);
    drawMirroredGrid(gR20RearOuterSideB,      true);

    // 3. Stacked 4x4 Cubic Bezier Waist Patches (glMap2f + glMapGrid2f + glEvalMesh2 + GL_AUTO_NORMAL)
    drawBezierPatch(&gWaistLowR[0][0][0],  4, 4, WAIST_NU, WAIST_NV, useTex, pres.showControlNet, pres.showNormals, shadowPass);
    drawBezierPatch(&gWaistHighR[0][0][0], 4, 4, WAIST_NU, WAIST_NV, useTex, pres.showControlNet, pres.showNormals, shadowPass);
    drawBezierPatch(&gWaistLowL[0][0][0],  4, 4, WAIST_NU, WAIST_NV, useTex, pres.showControlNet, pres.showNormals, shadowPass);
    drawBezierPatch(&gWaistHighL[0][0][0], 4, 4, WAIST_NU, WAIST_NV, useTex, pres.showControlNet, pres.showNormals, shadowPass);
    if (useTex) endTexturedSurface();

    // 4. Recessed Rear Bay (|X| <= 28.75), Inner Crotch Wall, Crown & Pockets, Heel Cap
    drawR20RearBay(cfg.theme, shadowPass);
    drawMirroredGrid(gR20InnerCrotchWall, true);
    drawR20TopCrown(cfg.theme, shadowPass);
    drawR20BottomBridgeAndHeel(cfg.theme, shadowPass);

    // 5. Recessed Shoulder Bumpers & Hinged Triggers (0..16 deg)
    if (includeMovableShoulders) {
        drawR20Shoulders(cfg.theme, pres, shadowPass);
    }

    // 6. Front 4 Unified Sockets, Center Bay, Flanking Keys, Glowing LED & Home Bar
    if (includeFrontDetails) {
        drawR20FrontDetails(cfg.theme, pres, shadowPass);
    }
}

} // namespace ModuPlay
