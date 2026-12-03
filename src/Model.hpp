#pragma once
// Pure C++ model loading + projection. No Geode/GD dependencies on purpose.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace g3d {

struct Vec3 { float x = 0, y = 0, z = 0; };
struct P2   { float x = 0, y = 0, z = 0; };
struct Face { int n = 0; int idx[4] = {0, 0, 0, 0}; };

struct Model {
    std::string name;
    std::vector<Vec3> verts;
    std::vector<Face> faces;
};

struct View {
    float yaw = 0.f;      // radians
    float pitch = 0.f;    // radians
    float size = 1.f;     // output units for a radius-1 model
    float camDist = 3.2f;
    bool perspective = true;
};

struct Keys {
    int dotId = 1764;
    int gradId = 2903;
    int vertexMode = 525;
    int corner[4] = {202, 203, 204, 205}; // BL, BR, TL, TR
};

struct Plan {
    std::vector<P2> pts;                    // projected verts
    std::vector<int> used;                  // dot i -> source vertex
    std::vector<int> groupOf;               // source vertex -> dot i (or -1)
    std::vector<std::array<int, 4>> grads;  // BL, BR, TL, TR (source vertices)
};

// File format (.gd3d, plain text, 0-based indices):
//   v x y z
//   f a b c [d]
inline bool loadModel(std::filesystem::path const& path, Model& out, std::string& err) {
    std::ifstream in(path);
    if (!in) { err = "Could not open the file."; return false; }
    out = Model{};
    out.name = path.stem().string();

    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream ss(line);
        std::string tag;
        ss >> tag;
        if (tag == "v") {
            Vec3 v;
            if (ss >> v.x >> v.y >> v.z) out.verts.push_back(v);
        } else if (tag == "f") {
            Face f;
            int i;
            while (f.n < 4 && (ss >> i)) f.idx[f.n++] = i;
            if (f.n >= 3) out.faces.push_back(f);
        }
    }

    if (out.verts.empty()) { err = "No vertices found in the file."; return false; }
    int vc = static_cast<int>(out.verts.size());
    for (auto const& f : out.faces)
        for (int k = 0; k < f.n; k++)
            if (f.idx[k] < 0 || f.idx[k] >= vc) { err = "A face points to a vertex that doesn't exist."; return false; }

    // Center + normalise to a unit sphere.
    Vec3 mn{1e30f, 1e30f, 1e30f}, mx{-1e30f, -1e30f, -1e30f};
    for (auto const& v : out.verts) {
        mn.x = std::min(mn.x, v.x); mn.y = std::min(mn.y, v.y); mn.z = std::min(mn.z, v.z);
        mx.x = std::max(mx.x, v.x); mx.y = std::max(mx.y, v.y); mx.z = std::max(mx.z, v.z);
    }
    Vec3 c{(mn.x + mx.x) / 2, (mn.y + mx.y) / 2, (mn.z + mx.z) / 2};
    float r = 0.f;
    for (auto& v : out.verts) {
        v.x -= c.x; v.y -= c.y; v.z -= c.z;
        r = std::max(r, std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z));
    }
    if (r < 1e-6f) r = 1.f;
    for (auto& v : out.verts) { v.x /= r; v.y /= r; v.z /= r; }
    return true;
}

inline P2 project(Vec3 const& v, View const& vw) {
    float cy = std::cos(vw.yaw), sy = std::sin(vw.yaw);
    float x1 = v.x * cy + v.z * sy;
    float z1 = -v.x * sy + v.z * cy;
    float cp = std::cos(vw.pitch), sp = std::sin(vw.pitch);
    float y2 = v.y * cp - z1 * sp;
    float z2 = v.y * sp + z1 * cp;
    float f = vw.perspective ? vw.camDist / (vw.camDist - z2) : 1.f;
    return {x1 * f * vw.size, y2 * f * vw.size, z2};
}

inline float signedArea(Face const& f, std::vector<P2> const& p) {
    float a = 0.f;
    for (int k = 0; k < f.n; k++) {
        auto const& s = p[f.idx[k]];
        auto const& e = p[f.idx[(k + 1) % f.n]];
        a += s.x * e.y - e.x * s.y;
    }
    return a * 0.5f;
}

// Order a face's corners as BL, BR, TL, TR by screen position (triangles repeat a corner).
inline std::array<int, 4> cornerOrder(Face const& f, std::vector<P2> const& p) {
    if (f.n == 4) {
        std::array<int, 4> id{f.idx[0], f.idx[1], f.idx[2], f.idx[3]};
        std::sort(id.begin(), id.end(), [&](int a, int b) { return p[a].y > p[b].y; });
        int tl = id[0], tr = id[1], bl = id[2], br = id[3];
        if (p[tl].x > p[tr].x) std::swap(tl, tr);
        if (p[bl].x > p[br].x) std::swap(bl, br);
        return {bl, br, tl, tr};
    }
    std::array<int, 3> id{f.idx[0], f.idx[1], f.idx[2]};
    std::sort(id.begin(), id.end(), [&](int a, int b) { return p[a].y > p[b].y; });
    float gapTop = p[id[0]].y - p[id[1]].y;
    float gapBot = p[id[1]].y - p[id[2]].y;
    int tl, tr, bl, br;
    if (gapTop >= gapBot) {
        tl = tr = id[0];
        bl = id[1]; br = id[2];
        if (p[bl].x > p[br].x) std::swap(bl, br);
    } else {
        bl = br = id[2];
        tl = id[0]; tr = id[1];
        if (p[tl].x > p[tr].x) std::swap(tl, tr);
    }
    return {bl, br, tl, tr};
}

inline Plan buildPlan(Model const& m, View const& v, bool gradients, bool cull, int maxGrads) {
    Plan pl;
    size_t n = m.verts.size();
    pl.pts.resize(n);
    for (size_t i = 0; i < n; i++) pl.pts[i] = project(m.verts[i], v);

    std::vector<char> used(n, 0);
    if (gradients) {
        float thr = 1e-4f * v.size * v.size;
        for (auto const& f : m.faces) {
            if (static_cast<int>(pl.grads.size()) >= maxGrads) break;
            float a = signedArea(f, pl.pts);
            if (cull ? (a <= thr) : (std::fabs(a) <= thr)) continue;
            pl.grads.push_back(cornerOrder(f, pl.pts));
            for (int k = 0; k < f.n; k++) used[f.idx[k]] = 1;
        }
    }
    bool any = false;
    for (char u : used) any = any || u;
    if (!any) std::fill(used.begin(), used.end(), 1); // dots-only fallback

    pl.groupOf.assign(n, -1);
    for (size_t i = 0; i < n; i++) {
        if (used[i]) {
            pl.groupOf[i] = static_cast<int>(pl.used.size());
            pl.used.push_back(static_cast<int>(i));
        }
    }
    return pl;
}

inline std::string buildObjectString(Plan const& pl, float ox, float oy, int groupStart, Keys const& k) {
    std::string out;
    char buf[320];
    for (size_t i = 0; i < pl.used.size(); i++) {
        auto const& p = pl.pts[pl.used[i]];
        std::snprintf(buf, sizeof buf, "1,%d,2,%.2f,3,%.2f,57,%d;",
                      k.dotId, ox + p.x, oy + p.y, groupStart + static_cast<int>(i));
        out += buf;
    }
    for (auto const& g : pl.grads) {
        std::snprintf(buf, sizeof buf, "1,%d,2,%.2f,3,%.2f,%d,%d,%d,%d,%d,%d,%d,%d,%d,1;",
                      k.gradId, ox - 90.f, oy,
                      k.corner[0], groupStart + pl.groupOf[g[0]],
                      k.corner[1], groupStart + pl.groupOf[g[1]],
                      k.corner[2], groupStart + pl.groupOf[g[2]],
                      k.corner[3], groupStart + pl.groupOf[g[3]],
                      k.vertexMode);
        out += buf;
    }
    return out;
}

inline char const* sampleCube() {
    return
        "# Sample cube (GD 3D Importer .gd3d format)\n"
        "v -1 -1 -1\nv 1 -1 -1\nv 1 1 -1\nv -1 1 -1\n"
        "v -1 -1 1\nv 1 -1 1\nv 1 1 1\nv -1 1 1\n"
        "f 4 5 6 7\nf 1 0 3 2\nf 5 1 2 6\nf 0 4 7 3\nf 7 6 2 3\nf 0 1 5 4\n";
}

} // namespace g3d
