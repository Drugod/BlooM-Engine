// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from Obsidian v20 (cdb1b64d) source_files/obsidian_main/csg_main.cc.
// The Lua glue is replaced by V20::Table access; the algorithms are unchanged.
// Copyright (C) 2006-2017 Andrew Apted, 2018-2022 the OBSIDIAN Team.
// GPL-2.0-or-later, used under the GPLv3 option.
#include "csg_main.h"

#include "../v20_data.h"

#include <cmath>
#include <cstring>

namespace BloomProc::Obsidian::V20::Csg
{
using V20::Table;
using V20::Value;

#define EPSILON 0.001

std::vector<csg_brush_c *> all_brushes;
std::vector<csg_entity_c *> all_entities;
std::map<std::string, csg_property_set_c *> all_tex_props;
std::string dummy_wall_tex;
std::string dummy_plane_tex;
double CHUNK_SIZE = 512.0;
static unsigned int next_brush_serial = 0;

// csg_spots.cc
#define SPOT_LOW_CEIL 1
#define SPOT_WALL 2
#define SPOT_LEDGE 3

int spot_low_h = 72;
int spot_high_h = 128;

void SPOT_FillPolygon(byte content, const int *shape, int count);

double quake_plane_c::CalcZ(double ax, double ay) const {
    if (fabs(nz) < 0.01) {
        return 0;
    }
    if (fabs(nz) > 0.999) {
        return z;
    }
    double tx = (double)nx * (ax - (double)x);
    double ty = (double)ny * (ay - (double)y);
    double dz = (tx + ty) / (double)nz;
    return (double)z - dz;
}

void csg_property_set_c::Add(std::string key, std::string value) {
    dict[key] = std::string(value);
}

void csg_property_set_c::Remove(std::string key) { dict.erase(key); }

void csg_property_set_c::DebugDump() {}

std::string csg_property_set_c::getStr(std::string key,
                                       std::string def_val) const {
    std::map<std::string, std::string>::const_iterator PI = dict.find(key);

    if (PI == dict.end()) {
        return def_val;
    }

    return PI->second.c_str();
}

double csg_property_set_c::getDouble(std::string key, double def_val) const {
    std::string str = getStr(key);

    return !str.empty() ? StringToDouble(str) : def_val;
}

int csg_property_set_c::getInt(std::string key, int def_val) const {
    std::string str = getStr(key);

    return !str.empty() ? I_ROUND(StringToDouble(str)) : def_val;
}

void csg_property_set_c::getHexenArgs(u8_t *arg5) const {
    arg5[0] = getInt("arg1");
    arg5[1] = getInt("arg2");
    arg5[2] = getInt("arg3");
    arg5[3] = getInt("arg4");
    arg5[4] = getInt("arg5");
}

void uv_matrix_c::Clear() {
    s[0] = s[1] = s[2] = s[3] = 0;
    t[0] = t[1] = t[2] = t[3] = 0;
}

void uv_matrix_c::Set(const uv_matrix_c *other) {
    for (int i = 0; i < 4; i++) {
        s[i] = other->s[i];
        t[i] = other->t[i];
    }
}

float uv_matrix_c::Calc_S(float x, float y, float z) const {
    return s[0] * x + s[1] * y + s[2] * z + s[3];
}

float uv_matrix_c::Calc_T(float x, float y, float z) const {
    return t[0] * x + t[1] * y + t[2] * z + t[3];
}

brush_vert_c::brush_vert_c(csg_brush_c *_parent, double _x, double _y)
    : parent(_parent), x(_x), y(_y), face(), uv_mat(NULL) {}

brush_vert_c::~brush_vert_c() {
    if (uv_mat) {
        delete uv_mat;
    }
}

#if 0  // needed?
brush_plane_c::brush_plane_c(const brush_plane_c& other) :
    z(other.z), slope(NULL), face(other.face), uv_mat(NULL)
{
    // NOTE: slope not cloned
}
#endif

brush_plane_c::~brush_plane_c() {
    if (slope) {
        delete slope;
    }

    if (uv_mat) {
        delete uv_mat;
    }
}

double brush_plane_c::CalcZ(double ax, double ay) const {
    if (slope) {
        return slope->CalcZ(ax, ay);
    }

    return z;
}

csg_brush_c::csg_brush_c()
    : bkind(BKIND_Solid),
      bflags(0),
      props(),
      verts(),
      b(-EXTREME_H),
      t(EXTREME_H),
      link_ent(NULL),
      serial(next_brush_serial++) {}

csg_brush_c::csg_brush_c(const csg_brush_c *other)
    : bkind(other->bkind),
      bflags(other->bflags),
      props(other->props),
      verts(),
      b(other->b),
      t(other->t),
      link_ent(other->link_ent),
      serial(next_brush_serial++) {
    // NOTE: verts and slopes not cloned

    bflags &= ~BRU_IF_Quad;
}

csg_brush_c::~csg_brush_c() {
    for (int i = 0; i < verts.size(); i++) {
        if (verts[i]) {
            delete verts[i];
        }
    }

    if (b.slope) {
        delete b.slope;
    }

    if (t.slope) {
        delete t.slope;
    }
}

const char *csg_brush_c::Validate() {
    if (verts.size() < 3) {
        return "Line loop contains less than 3 vertices!";
    }

    // check bbox
    if ((max_x - min_x) < EPSILON) {
        return "Line loop has zero width!";
    }

    if ((max_y - min_y) < EPSILON) {
        return "Line loop has zero height!";
    }

    // make sure brush is convex (co-linear lines is OK), and
    // that the vertices run anti-clockwise

    double average_ang = 0;

    bflags |= BRU_IF_Quad;

    for (unsigned int k = 0; k < verts.size(); k++) {
        brush_vert_c *v1 = verts[k];
        brush_vert_c *v2 = verts[(k + 1) % (int)verts.size()];
        brush_vert_c *v3 = verts[(k + 2) % (int)verts.size()];

        if (fabs(v2->x - v1->x) < EPSILON && fabs(v2->y - v1->y) < EPSILON) {
            return "Line loop contains a zero length line!";
        }

        double ang1 = CalcAngle(v2->x, v2->y, v1->x, v1->y);
        double ang2 = CalcAngle(v2->x, v2->y, v3->x, v3->y);

        double diff = ang1 - ang2;

        if (diff < 0) {
            diff += 360.0;
        }
        if (diff >= 360) {
            diff -= 360.0;
        }

        /*if (diff > 180.1) {
            return "Line loop is not convex!";
        }*/

        average_ang += diff;

        if (fabs(v1->x - v2->x) >= EPSILON && fabs(v1->y - v2->y) >= EPSILON) {
            bflags &= ~BRU_IF_Quad;  // not a quad
        }
    }

    average_ang /= (double)verts.size();

    // fprintf(stderr, "Average angle = %1.4f\n\n", average_ang);

    /*if (average_ang > 180.0) {
        return "Line loop is not anti-clockwise!";
    }*/

    return NULL;  // OK
}

void csg_brush_c::ComputeBBox() {
    min_x = +9e7;
    min_y = +9e7;
    max_x = -9e7;
    max_y = -9e7;

    for (unsigned int i = 0; i < verts.size(); i++) {
        brush_vert_c *V = verts[i];

        if (V->x < min_x) {
            min_x = V->x;
        }
        if (V->y < min_y) {
            min_y = V->y;
        }

        if (V->x > max_x) {
            max_x = V->x;
        }
        if (V->y > max_y) {
            max_y = V->y;
        }
    }
}

void csg_brush_c::ComputePlanes() {
    // for sloped tops and bottom faces, compute the coordinate
    // which defines each plane (i.e. a point ON the plane).

    if (t.slope) {
        // find the vertex with the HIGHEST computed Z value.
        // the plane position is still unset (at the origin) here.

        unsigned int best_v = 0;
        double best_z = -9e9;

        for (unsigned int i = 0; i < verts.size(); i++) {
            brush_vert_c *V = verts[i];

            double z = t.slope->CalcZ(V->x, V->y);

            if (z > best_z) {
                best_v = i;
                best_z = z;
            }
        }

        brush_vert_c *best_vert = verts[best_v];

        t.slope->SetPos(best_vert->x, best_vert->y, t.z);
    }

    if (b.slope) {
        // for bottom plane we want the LOWEST computed Z.

        unsigned int best_v = 0;
        double best_z = +9e9;

        for (unsigned int i = 0; i < verts.size(); i++) {
            brush_vert_c *V = verts[i];

            double z = b.slope->CalcZ(V->x, V->y);

            if (z < best_z) {
                best_v = i;
                best_z = z;
            }
        }

        brush_vert_c *best_vert = verts[best_v];

        b.slope->SetPos(best_vert->x, best_vert->y, b.z);
    }
}

int csg_brush_c::CalcMedium() const {
    if (bflags & BFLAG_NoDraw) {
        return -1;
    }
    if (bflags & BFLAG_NoClip) {
        return -1;
    }

    switch (bkind) {
        case BKIND_Solid:
            return MEDIUM_SOLID;

        case BKIND_Liquid: {
            std::string str = props.getStr("medium", "");

            if (StringCaseCmp(str, "slime") == 0) {
                return MEDIUM_SLIME;
            }

            if (StringCaseCmp(str, "lava") == 0) {
                return MEDIUM_LAVA;
            }

            return MEDIUM_WATER;
        }

        default:
            return -1;
    }
}

bool csg_brush_c::ContainsPoint(float x, float y, float z) const {
    // the test uses a slightly expanded brush
    const double epsilon = 0.01;

    // see if point lies inside the 2D sides
    for (unsigned int k = 0; k < verts.size(); k++) {
        brush_vert_c *v1 = verts[k];
        brush_vert_c *v2 = verts[(k + 1) % (int)verts.size()];

        double d = PerpDist(x, y, v1->x, v1->y, v2->x, v2->y);

        if (d > epsilon) {
            return false;
        }
    }

    // check the 3rd dimension...
    if (z < b.CalcZ(x, y) - epsilon) {
        return false;
    }
    if (z > t.CalcZ(x, y) + epsilon) {
        return false;
    }

    return true;
}

bool csg_brush_c::IntersectRay(float x1, float y1, float z1, float x2, float y2,
                               float z2) const {
    // clip the 2D line to the brush sides

    for (unsigned int k = 0; k < verts.size(); k++) {
        brush_vert_c *v1 = verts[k];
        brush_vert_c *v2 = verts[(k + 1) % (int)verts.size()];

        double a = PerpDist(x1, y1, v1->x, v1->y, v2->x, v2->y);
        double b = PerpDist(x2, y2, v1->x, v1->y, v2->x, v2->y);

        // ray is completely outside the brush?
        if (a > 0 && b > 0) {
            return false;
        }

        // ray is completely inside it?
        if (a <= 0 && b <= 0) {
            continue;
        }

        // gotta clip the ray

        double frac = a / (double)(a - b);

        if (a > 0) {
            x1 = x1 + (x2 - x1) * frac;
            y1 = y1 + (y2 - y1) * frac;
            z1 = z1 + (z2 - z1) * frac;
        } else {
            x2 = x1 + (x2 - x1) * frac;
            y2 = y1 + (y2 - y1) * frac;
            z2 = z1 + (z2 - z1) * frac;
        }
    }

    // at here, the clipped ray lies inside the brush

    double bz = b.CalcZ(x1, y1);
    double tz = t.CalcZ(x1, y1);

    if (CSG_MAX(z1, z2) < bz - 0.1) {
        return false;
    }
    if (CSG_MIN(z1, z2) > tz + 0.1) {
        return false;
    }

    return true;
}

csg_entity_c::csg_entity_c() : id(), x(0), y(0), z(0), props(), ex_floor(-1) {}

csg_entity_c::~csg_entity_c() {}

bool csg_entity_c::Match(std::string want_name) const {
    return (StringCaseCmp(id, want_name) == 0);
}

//------------------------------------------------------------------------

#define QUAD_NODE_SIZE 320

class brush_quad_node_c {
   public:
    int lo_x, lo_y, size;

    brush_quad_node_c *children[2][2];  // [x][y]

    std::vector<csg_brush_c *> brushes;

   public:
    inline int hi_x() const { return lo_x + size; }
    inline int hi_y() const { return lo_y + size; }

    inline int mid_x() const { return lo_x + size / 2; }
    inline int mid_y() const { return lo_y + size / 2; }

   public:
    brush_quad_node_c(int x1, int y1, int _size)
        : lo_x(x1), lo_y(y1), size(_size), brushes() {
        children[0][0] = NULL;
        children[0][1] = NULL;
        children[1][0] = NULL;
        children[1][1] = NULL;

        Subdivide();
    }

    ~brush_quad_node_c() {
        brushes.clear();
        delete children[0][0];
        delete children[0][1];
        delete children[1][0];
        delete children[1][1];
    }

   private:
    void Subdivide() {
        if (size <= QUAD_NODE_SIZE) {
            return;
        }

        int new_size = (size + 1) / 2;

        for (int cx = 0; cx < 2; cx++) {
            for (int cy = 0; cy < 2; cy++) {
                int new_x = cx ? mid_x() : lo_x;
                int new_y = cy ? mid_y() : lo_y;

                children[cx][cy] =
                    new brush_quad_node_c(new_x, new_y, new_size);
            }
        }
    }

   private:
    void DoAddBrush(csg_brush_c *B, int x1, int y1, int x2, int y2) {
        // does it fit in a child node?
        if (children[0][0]) {
            int cx = -1;
            int cy = -1;

            if (x1 > lo_x && x2 < mid_x()) {
                cx = 0;
            }
            if (x1 > mid_x() && x2 < hi_x()) {
                cx = 1;
            }

            if (y1 > lo_y && y2 < mid_y()) {
                cy = 0;
            }
            if (y1 > mid_y() && y2 < hi_y()) {
                cy = 1;
            }

            if (cx >= 0 && cy >= 0) {
                children[cx][cy]->DoAddBrush(B, x1, y1, x2, y2);
                return;
            }
        }

        // nope -- gotta go in this node
        brushes.push_back(B);
    }

   public:
    void Add(csg_brush_c *B) {
        int x1 = floor(B->min_x);
        int y1 = floor(B->min_y);
        int x2 = ceil(B->max_x);
        int y2 = ceil(B->max_y);

        DoAddBrush(B, x1, y1, x2, y2);
    }

   private:
    bool IntersectBrush(const csg_brush_c *B, double x1, double y1, double z1,
                        double x2, double y2, double z2, std::string mode) {
        if (mode[0] == 'v') {
            if ((B->bflags & BFLAG_NoDraw) || B->bkind == BKIND_Light ||
                B->bkind == BKIND_Rail || B->bkind == BKIND_Trigger) {
                return false;
            }
        } else if (mode[0] == 'p') {
            if ((B->bflags & BFLAG_NoClip) || B->bkind == BKIND_Liquid ||
                B->bkind == BKIND_Light || B->bkind == BKIND_Rail ||
                B->bkind == BKIND_Trigger) {
                return false;
            }
        }

        return B->IntersectRay(x1, y1, z1, x2, y2, z2);
    }

    bool BoxTouchesThis(double x1, double y1, double x2, double y2) const {
        if (CSG_MAX(x1, x2) < lo_x) {
            return false;
        }
        if (CSG_MAX(y1, y2) < lo_y) {
            return false;
        }

        if (CSG_MIN(x1, x2) > hi_x()) {
            return false;
        }
        if (CSG_MIN(y1, y2) > hi_y()) {
            return false;
        }

        return true;
    }

    bool RayTouchesBox(double x1, double y1, double x2, double y2) const {
        // TODO: a _proper_ line/box test will be much more optimal
        //       (assuming the average ray is fairly long).

        return BoxTouchesThis(x1, y1, x2, y2);
    }

   public:
    bool TraceRay(double x1, double y1, double z1, double x2, double y2,
                  double z2, std::string mode) {
        for (unsigned int k = 0; k < brushes.size(); k++) {
            if (IntersectBrush(brushes[k], x1, y1, z1, x2, y2, z2, mode)) {
                return true;
            }
        }

        if (children[0][0]) {
            for (int cx = 0; cx < 2; cx++) {
                for (int cy = 0; cy < 2; cy++) {
                    if (children[cx][cy]->RayTouchesBox(x1, y1, x2, y2)) {
                        if (children[cx][cy]->TraceRay(x1, y1, z1, x2, y2, z2,
                                                       mode)) {
                            return true;
                        }
                    }
                }
            }
        }

        return false;  // did not hit anything
    }

   private:
    void SpotTestBrush(const csg_brush_c *B, int x1, int y1, int x2, int y2,
                       int floor_h) {
        // ignore non-solid brushes
        if (B->bkind != BKIND_Solid || (B->bflags & BFLAG_NoClip)) {
            return;
        }

        // bbox check (skip if merely touching the bbox)
        if (B->max_x <= x1 || B->min_x >= x2 || B->max_y <= y1 ||
            B->min_y >= y2) {
            return;
        }

        double t_delta = B->t.face.getDouble("delta_z", 0);
        double b_delta = B->b.face.getDouble("delta_z", 0);

        int t_z = I_ROUND(B->t.z + t_delta);
        int b_z = I_ROUND(B->b.z + b_delta);

        // skip brushes underneath the floor (or the floor itself)
        if (t_z < floor_h + 1) {
            return;
        }

        // skip brushes far above the floor (like ceilings)
        if (b_z >= floor_h + spot_high_h) {
            return;
        }

        /* this brush is a potential blocker */

        int content = SPOT_LEDGE;

        if (b_z >= floor_h + spot_low_h) {
            content = SPOT_LOW_CEIL;

        } else if (b_z <= floor_h && t_z >= floor_h + spot_low_h) {
            content = SPOT_WALL;
        }

        // build the polygon
        std::vector<int> shape;

        int num_vert = (int)B->verts.size();

        for (int i = 0; i < num_vert; i++) {
            const brush_vert_c *V = B->verts[i];

            // rounding to integer here, I don't think it is any problem,
            // as the spot polygon-drawing code is fairly robust.
            shape.push_back(I_ROUND(V->x));
            shape.push_back(I_ROUND(V->y));
        }

        SPOT_FillPolygon(content, &shape[0], num_vert);
    }

   public:
    void SpotStuff(int x1, int y1, int x2, int y2, int floor_h) {
        for (unsigned int k = 0; k < brushes.size(); k++) {
            SpotTestBrush(brushes[k], x1, y1, x2, y2, floor_h);
        }

        if (children[0][0]) {
            for (int cx = 0; cx < 2; cx++) {
                for (int cy = 0; cy < 2; cy++) {
                    if (children[cx][cy]->BoxTouchesThis(x1, y1, x2, y2)) {
                        children[cx][cy]->SpotStuff(x1, y1, x2, y2, floor_h);
                    }
                }
            }
        }
    }

    bool BrushContents(double x, double y, double z, int *result,
                       double *liquid_depth = NULL) {
        // check all brushes in this section of the quad-tree,
        // and update 'result' to be the hardest MEDIUM_XXX value
        // (e.g. MEDIUM_SOLID > MEDIUM_WATER > MEDIUM_AIR).
        //
        // returns true if hit solid (and hence no need to check
        // further nodes or brushes).

        for (unsigned int k = 0; k < brushes.size(); k++) {
            csg_brush_c *B = brushes[k];

            // ignore map-models
            if (B->link_ent) {
                continue;
            }

            if (!B->ContainsPoint(x, y, z)) {
                continue;
            }

            int med = B->CalcMedium();

            if (med > *result) {
                *result = med;

                if (liquid_depth && med >= MEDIUM_WATER && med <= MEDIUM_LAVA) {
                    *liquid_depth = B->t.CalcZ(x, y) - z;
                }
            }

            return (*result == MEDIUM_SOLID);
        }

        if (children[0][0]) {
            for (int cx = 0; cx < 2; cx++) {
                for (int cy = 0; cy < 2; cy++) {
                    if (children[cx][cy]->RayTouchesBox(x, y, x, y)) {
                        if (children[cx][cy]->BrushContents(x, y, z, result,
                                                            liquid_depth)) {
                            return true;
                        }
                    }
                }
            }
        }

        return false;
    }
};

brush_quad_node_c *brush_quad_tree;

static void CSG_CreateQuadTree() {
    // TODO : ability to set this via gui.property()
    int size = 65536;

    brush_quad_tree = new brush_quad_node_c(-(size / 2), -(size / 2), size);
}

static void CSG_DeleteQuadTree() {
    delete brush_quad_tree;

    brush_quad_tree = NULL;
}

//------------------------------------------------------------------------

//------------------------------------------------------------------------
//  Lua glue replaced by V20::Table access
//------------------------------------------------------------------------

namespace
{
std::string PropertyText(const Value &v)
{
    // lua_tostring: numbers use LUA_NUMBER_FMT "%.14g"
    if (v.IsNumber()) {
        char buffer[40];
        std::snprintf(buffer, sizeof(buffer), "%.14g", v.AsNumber());
        return buffer;
    }
    return v.AsString();
}

void Grab_Properties(const Table *t, csg_property_set_c *props, bool skip_singles = false) {
    if (!t) return;
    for (const auto &[k, v] : t->Pairs()) {
        if (!k.IsString()) continue;
        const std::string &key = k.AsString();
        if (skip_singles && key.size() == 1) continue;
        if (v.IsBoolean()) {
            props->Add(key, v.AsBoolean() ? "1" : "0");
            continue;
        }
        if (v.IsString() || v.IsNumber()) {
            props->Add(key, PropertyText(v));
            continue;
        }
    }
}

quake_plane_c *Grab_Slope(const Value &v, bool is_ceil) {
    if (v.IsNil()) return nullptr;
    if (!v.IsTable()) throw std::runtime_error("missing table: slope normal");
    quake_plane_c *P = new quake_plane_c();
    const Table *t = v.AsTable();
    P->nx = float(t->Get("nx").AsNumber());
    P->ny = float(t->Get("ny").AsNumber());
    P->nz = float(t->Get("nz").AsNumber());
    P->Normalize();
    if (fabs(P->nz) > 0.999) {
        delete P;
        return nullptr;
    }
    if (fabs(P->nz) < 0.1) throw std::runtime_error("bad slope: too steep!");
    if ((is_ceil ? 1 : -1) * P->nz > 0) throw std::runtime_error("bad slope: nz should be >0 for floor, <0 for ceiling");
    return P;
}

uv_matrix_c *Grab_UVMatrix(const Value &v) {
    if (v.IsNil()) return nullptr;
    if (!v.IsTable()) throw std::runtime_error("missing table: uv_matrix");
    uv_matrix_c *uv_mat = new uv_matrix_c;
    for (int n = 0; n < 8; n++) {
        const Value e = v.AsTable()->Get(double(1 + n));
        if (!e.IsNumber()) throw std::runtime_error("bad uv_matrix: too short");
        const float val = float(e.AsNumber());
        if (n < 4) uv_mat->s[n] = val;
        else uv_mat->t[n - 4] = val;
    }
    return uv_mat;
}

void Grab_BrushMode(csg_brush_c *B, const char *kind) {
    if (StringCaseCmp(kind, "solid") == 0) {
        B->bkind = BKIND_Solid;
    } else if (StringCaseCmp(kind, "liquid") == 0) {
        B->bkind = BKIND_Liquid;
    } else if (StringCaseCmp(kind, "trigger") == 0) {
        B->bkind = BKIND_Trigger;
    } else if (StringCaseCmp(kind, "light") == 0) {
        B->bkind = BKIND_Light;
    } else if (StringCaseCmp(kind, "rail") == 0) {
        B->bkind = BKIND_Rail;
    } else if (StringCaseCmp(kind, "sky") == 0) {
        B->bkind = BKIND_Solid;
        B->bflags |= BFLAG_Sky;
    } else if (StringCaseCmp(kind, "clip") == 0) {
        B->bkind = BKIND_Solid;
        B->bflags |= BFLAG_NoDraw | BFLAG_Detail;
    } else if (StringCaseCmp(kind, "detail") == 0) {
        B->bkind = BKIND_Solid;
        B->bflags |= BFLAG_Detail;
    } else {
        throw std::runtime_error(std::string("gui.add_brush: unknown kind '") + kind + "'");
    }
    if (B->props.getInt("detail") > 0) B->bflags |= BFLAG_Detail;
    if (B->props.getInt("sky") > 0) B->bflags |= BFLAG_Sky;
    if (B->props.getInt("noclip") > 0) B->bflags |= BFLAG_NoClip | BFLAG_Detail;
    if (B->props.getInt("nodraw") > 0) B->bflags |= BFLAG_NoDraw | BFLAG_Detail;
    if (B->props.getInt("noshadow") > 0) B->bflags |= BFLAG_NoShadow | BFLAG_Detail;
}

void Grab_Vertex(const Value &v, csg_brush_c *B) {
    if (!v.IsTable()) throw std::runtime_error("gui.add_brush: missing vertex info");
    const Table *t = v.AsTable();
    const Value m = t->Get("m");
    if (!m.IsNil()) {
        const std::string kind = PropertyText(m);
        Grab_Properties(t, &B->props, true);
        Grab_BrushMode(B, kind.c_str());
        return;
    }
    const Value uv = t->Get("uv_mat"), slope = t->Get("slope"), bv = t->Get("b"), tv = t->Get("t");
    if (!bv.IsNil() || !tv.IsNil()) {
        if (bv.IsNil()) {
            B->t.z = tv.AsNumber();
            B->t.slope = Grab_Slope(slope, false);
            B->t.uv_mat = Grab_UVMatrix(uv);
            Grab_Properties(t, &B->t.face, true);
        } else {
            B->b.z = bv.AsNumber();
            B->b.slope = Grab_Slope(slope, true);
            B->b.uv_mat = Grab_UVMatrix(uv);
            Grab_Properties(t, &B->b.face, true);
        }
    } else {
        brush_vert_c *V = new brush_vert_c(B);
        V->uv_mat = Grab_UVMatrix(uv);
        V->x = t->Get("x").AsNumber();
        V->y = t->Get("y").AsNumber();
        Grab_Properties(t, &V->face, true);
        B->verts.push_back(V);
    }
}
}

void CSG_begin_level() {
    CSG_Main_Free();
    CSG_CreateQuadTree();
}

void CSG_end_level() {
    CSG_Main_Free();
}

bool CSG_property(const std::string &key, const std::string &value) {
    if (StringCaseCmp(key, "error_tex") == 0) {
        dummy_wall_tex = value;
        return true;
    } else if (StringCaseCmp(key, "error_flat") == 0) {
        dummy_plane_tex = value;
        return true;
    } else if (StringCaseCmp(key, "spot_low_h") == 0) {
        spot_low_h = StringToInt(value);
        return true;
    } else if (StringCaseCmp(key, "spot_high_h") == 0) {
        spot_high_h = StringToInt(value);
        return true;
    } else if (StringCaseCmp(key, "chunk_size") == 0) {
        CHUNK_SIZE = StringToDouble(value);
        return true;
    }
    return false;
}

void CSG_tex_property(const std::string &texture, const std::string &key, const std::string &value) {
    csg_property_set_c *&props = all_tex_props[texture];
    if (!props) props = new csg_property_set_c;
    props->Add(key, value);
}

void CSG_add_brush(const Table *coords) {
    csg_brush_c *B = new csg_brush_c();
    for (int index = 1;; index++) {
        const Value v = coords->Get(double(index));
        if (v.IsNil()) break;
        Grab_Vertex(v, B);
    }
    B->ComputeBBox();
    B->ComputePlanes();
    if (const char *err_msg = B->Validate()) {
        delete B;
        throw std::runtime_error(err_msg);
    }
    all_brushes.push_back(B);
    if (!brush_quad_tree) CSG_CreateQuadTree();
    brush_quad_tree->Add(B);
}

void CSG_add_entity(const Table *props) {
    csg_entity_c *E = new csg_entity_c();
    Grab_Properties(props, &E->props);
    E->id = E->props.getStr("id", "");
    E->x = E->props.getDouble("x");
    E->y = E->props.getDouble("y");
    E->z = E->props.getDouble("z");
    E->flags = u16_t(E->props.getInt("flags"));
    E->props.Remove("id");
    E->props.Remove("x");
    E->props.Remove("y");
    E->props.Remove("z");
    E->props.Remove("flags");
    all_entities.push_back(E);
}

bool CSG_TraceRay(double x1, double y1, double z1, double x2, double y2, double z2, std::string mode) {
    if (fabs(x2 - x1) < 1 && fabs(y2 - y1) < 1 && fabs(z2 - z1) < 1) throw std::runtime_error("gui.trace_ray: zero-length vector");
    if (!(mode[0] == 'v' || mode[0] == 'p')) throw std::runtime_error("gui.trace_ray: bad mode string");
    if (!brush_quad_tree) CSG_CreateQuadTree();
    return brush_quad_tree->TraceRay(x1, y1, z1, x2, y2, z2, mode);
}

int CSG_BrushContents(double x, double y, double z, double *liquid_depth) {
    CSG_ASSERT(brush_quad_tree);
    int result = -1;
    brush_quad_tree->BrushContents(x, y, z, &result, liquid_depth);
    return result;
}

void CSG_spot_processing(int x1, int y1, int x2, int y2, int floor_h) {
    if (!brush_quad_tree) CSG_CreateQuadTree();
    brush_quad_tree->SpotStuff(x1, y1, x2, y2, floor_h);
}

csg_property_set_c *CSG_LookupTexProps(std::string name) {
    const auto TPI = all_tex_props.find(name);
    if (TPI == all_tex_props.end()) return nullptr;
    return TPI->second;
}

static void CSG_FreeTexProps() {
    for (auto &[name, props] : all_tex_props) delete props;
    all_tex_props.clear();
}

void CSG_LinkBrushToEntity(csg_brush_c *B, std::string link_key) {
    for (csg_entity_c *E : all_entities) {
        const std::string E_key = E->props.getStr("link_id");
        if (E_key.empty()) continue;
        if (StringCaseCmp(E_key, link_key) == 0) {
            B->link_ent = E;
            return;
        }
    }
    B->bkind = BKIND_Light;
}

void CSG_Main_Free() {
    CSG_DeleteQuadTree();
    for (csg_brush_c *B : all_brushes) delete B;
    for (csg_entity_c *E : all_entities) delete E;
    all_brushes.clear();
    all_entities.clear();
    CSG_FreeTexProps();
    dummy_wall_tex.clear();
    dummy_plane_tex.clear();
    spot_low_h = 72;
    spot_high_h = 128;
    CHUNK_SIZE = 512.0;
}
}
