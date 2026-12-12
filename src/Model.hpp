#pragma once
// Pure C++ model loading, shading, colour quantising and projection.
// No Geode/GD dependencies on purpose (so it can be unit-tested anywhere).
#include <algorithm>
#include <array>
#include <cctype>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <numeric>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace g3d {

struct Vec3 { float x = 0, y = 0, z = 0; };
struct P2   { float x = 0, y = 0, z = 0; };
struct Rgb  { float r = 0.85f, g = 0.85f, b = 0.85f; }; // sRGB 0..1
struct Face { int n = 0; int idx[4] = {0, 0, 0, 0}; int mat = -1; };

struct Model {
    std::string name;
    std::vector<Vec3> verts;
    std::vector<Face> faces;
    std::vector<Rgb> mats;  // per-material diffuse colour
    std::vector<Rgb> vcol;  // per-vertex colour (empty if the file has none)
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
    int colorTrigId = 899;
    int colorChannelStart = 600;
    int gradColor1 = 21;
    int gradColor2 = 22;
    int blockId = 1;         // vanilla block used for "Blocks" mode
    int lineId = 1;          // block used for wireframe edges
    float lineThickness = 3.f;
};

struct Plan {
    std::vector<P2> pts;                    // projected verts
    std::vector<int> used;                  // dot i -> source vertex
    std::vector<int> groupOf;               // source vertex -> dot i (or -1)
    std::vector<std::array<int, 4>> grads;  // BL, BR, TL, TR (source vertices)
    std::vector<Rgb> palette;               // quantised colours (empty = uncoloured)
    std::vector<int> gradPal;               // palette index per gradient
    std::vector<int> dotPal;                // palette index per dot
    std::vector<std::array<int, 2>> edges;  // wireframe edges (source vertices)
    std::vector<int> edgePal;               // palette index per edge
};

// ---------------------------------------------------------------- loading

inline std::string trimStr(std::string s) {
    while (!s.empty() && (s.back() == '\r' || s.back() == '\n' || s.back() == ' ' || s.back() == '\t')) s.pop_back();
    size_t i = 0;
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) i++;
    return s.substr(i);
}

inline void addFace(Model& m, std::vector<int> const& ids, int mat) {
    int n = static_cast<int>(ids.size());
    if (n == 3 || n == 4) {
        Face f; f.n = n; f.mat = mat;
        for (int k = 0; k < n; k++) f.idx[k] = ids[k];
        m.faces.push_back(f);
    } else if (n > 4) { // fan-triangulate big n-gons
        for (int k = 1; k + 1 < n; k++) {
            Face f; f.n = 3; f.mat = mat;
            f.idx[0] = ids[0]; f.idx[1] = ids[k]; f.idx[2] = ids[k + 1];
            m.faces.push_back(f);
        }
    }
}

// .gd3d (plain text, 0-based):  v x y z   /   f a b c [d]
inline void parseGd3d(std::istream& in, Model& out) {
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
            std::vector<int> ids;
            int i;
            while (ss >> i) ids.push_back(i);
            addFace(out, ids, -1);
        }
    }
}

inline int objIndex(std::string const& tok, int count) {
    std::string head = tok.substr(0, tok.find('/'));
    char* end = nullptr;
    long i = std::strtol(head.c_str(), &end, 10);
    if (end == head.c_str() || i == 0) return INT_MIN;
    return i > 0 ? static_cast<int>(i) - 1 : count + static_cast<int>(i);
}

inline void parseMtl(std::filesystem::path const& file, Model& out, std::unordered_map<std::string, int>& names) {
    std::ifstream in(file);
    if (!in) return;
    std::string line;
    int cur = -1;
    while (std::getline(in, line)) {
        std::istringstream ss(line);
        std::string tag;
        ss >> tag;
        if (tag == "newmtl") {
            std::string name;
            std::getline(ss, name);
            name = trimStr(name);
            out.mats.push_back(Rgb{});
            cur = static_cast<int>(out.mats.size()) - 1;
            names[name] = cur;
        } else if (tag == "Kd" && cur >= 0) {
            Rgb c;
            if (ss >> c.r >> c.g >> c.b) out.mats[cur] = c;
        }
    }
}

// Blender's Wavefront .obj (1-based, negative = relative, "a/b/c" tokens, n-gons, usemtl/.mtl colours,
// and optional per-vertex colours "v x y z r g b").
inline void parseObj(std::istream& in, Model& out, std::filesystem::path const& dir) {
    std::unordered_map<std::string, int> matNames;
    std::vector<Rgb> vc;
    bool anyVc = false;
    int curMat = -1;
    std::string line;
    while (std::getline(in, line)) {
        if (line.size() < 2) continue;
        std::istringstream ss(line);
        std::string tag;
        ss >> tag;
        if (tag == "v") {
            Vec3 v;
            if (ss >> v.x >> v.y >> v.z) {
                out.verts.push_back(v);
                Rgb c;
                if (ss >> c.r >> c.g >> c.b) { vc.push_back(c); anyVc = true; }
                else vc.push_back(Rgb{});
            }
        } else if (tag == "f") {
            std::vector<int> ids;
            std::string tok;
            bool bad = false;
            while (ss >> tok) {
                int ix = objIndex(tok, static_cast<int>(out.verts.size()));
                if (ix == INT_MIN) { bad = true; break; }
                ids.push_back(ix);
            }
            if (!bad) addFace(out, ids, curMat);
        } else if (tag == "mtllib") {
            std::string rest;
            std::getline(ss, rest);
            rest = trimStr(rest);
            if (!rest.empty()) parseMtl(dir / std::filesystem::path(rest), out, matNames);
        } else if (tag == "usemtl") {
            std::string rest;
            std::getline(ss, rest);
            rest = trimStr(rest);
            auto it = matNames.find(rest);
            curMat = it == matNames.end() ? -1 : it->second;
        }
    }
    if (anyVc) out.vcol = std::move(vc);
}

inline Rgb toSrgb(Rgb c) {
    auto f = [](float x) { return std::pow(std::clamp(x, 0.f, 1.f), 1.f / 2.2f); };
    return {f(c.r), f(c.g), f(c.b)};
}

inline bool loadModelStream(std::istream& in, std::string ext, std::filesystem::path const& dir,
                            std::string const& name, Model& out, std::string& err) {
    out = Model{};
    out.name = name;
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (ext == ".obj") {
        parseObj(in, out, dir);
        // Blender writes colours in linear space; GD wants sRGB.
        for (auto& c : out.mats) c = toSrgb(c);
        for (auto& c : out.vcol) c = toSrgb(c);
    } else {
        parseGd3d(in, out);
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

inline bool loadModel(std::filesystem::path const& path, Model& out, std::string& err) {
    std::ifstream in(path);
    if (!in) { err = "Could not open the file (the game may not be allowed to read that folder)."; return false; }
    return loadModelStream(in, path.extension().string(), path.parent_path(), path.stem().string(), out, err);
}

// ---------------------------------------------------------------- simplify

inline int clusterModel(Model const& m, int res, Model* out) {
    size_t n = m.verts.size();
    std::unordered_map<long long, int> cell;
    cell.reserve(n);
    std::vector<int> remap(n);
    std::vector<Vec3> sum;
    std::vector<Rgb> csum;
    std::vector<int> cnt;
    bool hasVc = m.vcol.size() == n;
    for (size_t i = 0; i < n; i++) {
        auto const& v = m.verts[i];
        auto q = [&](float a) { return std::clamp(static_cast<int>((a + 1.f) * 0.5f * res), 0, res - 1); };
        long long key = (static_cast<long long>(q(v.x)) * res + q(v.y)) * res + q(v.z);
        auto it = cell.find(key);
        int id;
        if (it == cell.end()) {
            id = static_cast<int>(sum.size());
            cell.emplace(key, id);
            sum.push_back({0, 0, 0});
            csum.push_back({0, 0, 0});
            cnt.push_back(0);
        } else id = it->second;
        remap[i] = id;
        sum[id].x += v.x; sum[id].y += v.y; sum[id].z += v.z;
        if (hasVc) { csum[id].r += m.vcol[i].r; csum[id].g += m.vcol[i].g; csum[id].b += m.vcol[i].b; }
        cnt[id]++;
    }
    if (!out) return static_cast<int>(sum.size());

    out->name = m.name;
    out->mats = m.mats;
    out->verts.resize(sum.size());
    if (hasVc) out->vcol.resize(sum.size());
    for (size_t i = 0; i < sum.size(); i++) {
        out->verts[i] = {sum[i].x / cnt[i], sum[i].y / cnt[i], sum[i].z / cnt[i]};
        if (hasVc) out->vcol[i] = {csum[i].r / cnt[i], csum[i].g / cnt[i], csum[i].b / cnt[i]};
    }

    std::set<std::array<int, 4>> seen;
    for (auto const& f : m.faces) {
        std::vector<int> ids;
        for (int k = 0; k < f.n; k++) {
            int r = remap[f.idx[k]];
            if (std::find(ids.begin(), ids.end(), r) == ids.end()) ids.push_back(r);
        }
        if (ids.size() < 3) continue;
        std::array<int, 4> key{-1, -1, -1, -1};
        for (size_t k = 0; k < ids.size(); k++) key[k] = ids[k];
        std::sort(key.begin(), key.end());
        if (!seen.insert(key).second) continue;
        Face nf; nf.n = static_cast<int>(ids.size()); nf.mat = f.mat;
        for (int k = 0; k < nf.n; k++) nf.idx[k] = ids[k];
        out->faces.push_back(nf);
    }
    return static_cast<int>(sum.size());
}

// Merge vertices on a 3D grid, using the finest grid that stays <= target vertices.
inline Model simplify(Model const& m, int target) {
    if (static_cast<int>(m.verts.size()) <= target) return m;
    int lo = 1, hi = 1024, best = 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (clusterModel(m, mid, nullptr) <= target) { best = mid; lo = mid + 1; }
        else hi = mid - 1;
    }
    Model out;
    clusterModel(m, best, &out);
    return out;
}

// ---------------------------------------------------------------- projection + colour

inline Vec3 rotateV(Vec3 const& v, View const& vw) {
    float cy = std::cos(vw.yaw), sy = std::sin(vw.yaw);
    float x1 = v.x * cy + v.z * sy;
    float z1 = -v.x * sy + v.z * cy;
    float cp = std::cos(vw.pitch), sp = std::sin(vw.pitch);
    return {x1, v.y * cp - z1 * sp, v.y * sp + z1 * cp};
}

inline P2 project(Vec3 const& v, View const& vw) {
    Vec3 r = rotateV(v, vw);
    float f = vw.perspective ? vw.camDist / (vw.camDist - r.z) : 1.f;
    return {r.x * f * vw.size, r.y * f * vw.size, r.z};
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

inline Rgb faceBase(Model const& m, Face const& f) {
    if (m.vcol.size() == m.verts.size() && !m.vcol.empty()) {
        Rgb c{0, 0, 0};
        for (int k = 0; k < f.n; k++) { c.r += m.vcol[f.idx[k]].r; c.g += m.vcol[f.idx[k]].g; c.b += m.vcol[f.idx[k]].b; }
        return {c.r / f.n, c.g / f.n, c.b / f.n};
    }
    if (f.mat >= 0 && f.mat < static_cast<int>(m.mats.size())) return m.mats[f.mat];
    return Rgb{};
}

// Final colour of a face: Blender colour (if `colors`) x simple headlight/key-light shading (if `shade`).
inline Rgb faceColor(Model const& m, Face const& f, View const& view, bool colors, bool shade) {
    Rgb c = colors ? faceBase(m, f) : Rgb{};
    if (shade) {
        Vec3 a = rotateV(m.verts[f.idx[0]], view);
        Vec3 b = rotateV(m.verts[f.idx[1]], view);
        Vec3 d = rotateV(m.verts[f.idx[2]], view);
        Vec3 u{b.x - a.x, b.y - a.y, b.z - a.z}, w{d.x - a.x, d.y - a.y, d.z - a.z};
        Vec3 n{u.y * w.z - u.z * w.y, u.z * w.x - u.x * w.z, u.x * w.y - u.y * w.x};
        float len = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
        if (len > 1e-12f) {
            n.x /= len; n.y /= len; n.z /= len;
            const float lx = -0.35f, ly = 0.55f, lz = 0.75f;
            float ll = std::sqrt(lx * lx + ly * ly + lz * lz);
            float dif = std::max(0.f, (n.x * lx + n.y * ly + n.z * lz) / ll);
            float k = 0.30f + 0.70f * dif;
            c.r *= k; c.g *= k; c.b *= k;
        }
    }
    return c;
}

inline std::vector<Rgb> medianCut(std::vector<Rgb> const& cols, int k) {
    std::vector<Rgb> pal;
    if (cols.empty() || k < 1) return pal;
    auto chan = [&](int i, int c) { return c == 0 ? cols[i].r : (c == 1 ? cols[i].g : cols[i].b); };
    std::vector<std::vector<int>> boxes(1);
    boxes[0].resize(cols.size());
    std::iota(boxes[0].begin(), boxes[0].end(), 0);
    while (static_cast<int>(boxes.size()) < k) {
        int bi = -1, bc = 0;
        float bestRange = 1e-4f;
        for (size_t b = 0; b < boxes.size(); b++) {
            if (boxes[b].size() < 2) continue;
            for (int c = 0; c < 3; c++) {
                float mn = 1e9f, mx = -1e9f;
                for (int i : boxes[b]) { float v = chan(i, c); mn = std::min(mn, v); mx = std::max(mx, v); }
                if (mx - mn > bestRange) { bestRange = mx - mn; bi = static_cast<int>(b); bc = c; }
            }
        }
        if (bi < 0) break;
        auto& bx = boxes[bi];
        std::sort(bx.begin(), bx.end(), [&](int a, int b) { return chan(a, bc) < chan(b, bc); });
        std::vector<int> second(bx.begin() + bx.size() / 2, bx.end());
        bx.resize(bx.size() / 2);
        boxes.push_back(std::move(second));
    }
    for (auto const& bx : boxes) {
        Rgb s{0, 0, 0};
        for (int i : bx) { s.r += cols[i].r; s.g += cols[i].g; s.b += cols[i].b; }
        float n = static_cast<float>(bx.size());
        pal.push_back({s.r / n, s.g / n, s.b / n});
    }
    return pal;
}

inline int nearestPal(std::vector<Rgb> const& pal, Rgb const& c) {
    int best = 0;
    float bd = 1e30f;
    for (size_t i = 0; i < pal.size(); i++) {
        float dr = pal[i].r - c.r, dg = pal[i].g - c.g, db = pal[i].b - c.b;
        float d = dr * dr + dg * dg + db * db;
        if (d < bd) { bd = d; best = static_cast<int>(i); }
    }
    return best;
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

inline Plan buildPlan(Model const& m, View const& v, bool gradients, bool cull, int maxGrads,
                      bool colors = false, bool shade = false, int paletteSize = 32, bool wire = false) {
    Plan pl;
    size_t n = m.verts.size();
    pl.pts.resize(n);
    for (size_t i = 0; i < n; i++) pl.pts[i] = project(m.verts[i], v);

    std::vector<char> used(n, 0);
    std::vector<int> kept;      // faces that survive culling
    std::vector<int> gradFace;  // faces that got a gradient trigger
    if (gradients || wire) {
        float thr = 1e-4f * v.size * v.size;
        size_t cap = maxGrads > 0 ? static_cast<size_t>(maxGrads) : SIZE_MAX; // 0 = unlimited gradients
        // Visible faces, sorted far -> near so nearer gradients are created last (painter's order).
        std::vector<std::pair<float, int>> passing;
        for (size_t fi = 0; fi < m.faces.size(); fi++) {
            auto const& f = m.faces[fi];
            float a = signedArea(f, pl.pts);
            if (cull ? (a <= thr) : (std::fabs(a) <= thr)) continue;
            float z = 0.f;
            for (int k = 0; k < f.n; k++) z += pl.pts[f.idx[k]].z;
            passing.push_back({z / f.n, static_cast<int>(fi)});
        }
        std::stable_sort(passing.begin(), passing.end(),
                         [](auto const& a, auto const& b) { return a.first < b.first; });
        size_t skip = cap < passing.size() ? passing.size() - cap : 0; // if capped, keep the NEAREST faces
        for (size_t i = 0; i < passing.size(); i++) {
            int fi = passing[i].second;
            auto const& f = m.faces[fi];
            kept.push_back(fi);
            for (int k = 0; k < f.n; k++) used[f.idx[k]] = 1;
            if (gradients && i >= skip) {
                pl.grads.push_back(cornerOrder(f, pl.pts));
                gradFace.push_back(fi);
            }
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

    if (wire) {
        std::set<std::pair<int, int>> seen;
        for (int fi : kept) {
            auto const& f = m.faces[fi];
            for (int k = 0; k < f.n; k++) {
                int a = f.idx[k], b = f.idx[(k + 1) % f.n];
                if (a == b) continue;
                if (seen.insert({std::min(a, b), std::max(a, b)}).second) pl.edges.push_back({a, b});
            }
        }
    }

    if ((colors || shade) && paletteSize > 0) {
        std::vector<Rgb> fcol(m.faces.size());
        std::vector<char> hasCol(m.faces.size(), 0);
        auto colOf = [&](int fi) -> Rgb const& {
            if (!hasCol[fi]) { fcol[fi] = faceColor(m, m.faces[fi], v, colors, shade); hasCol[fi] = 1; }
            return fcol[fi];
        };
        std::vector<Rgb> vsum(n, Rgb{0, 0, 0});
        std::vector<int> vcnt(n, 0);
        for (int fi : kept) {
            auto const& f = m.faces[fi];
            auto const& c = colOf(fi);
            for (int k = 0; k < f.n; k++) {
                int vi = f.idx[k];
                vsum[vi].r += c.r; vsum[vi].g += c.g; vsum[vi].b += c.b;
                vcnt[vi]++;
            }
        }
        std::vector<Rgb> gcol;
        for (int fi : gradFace) gcol.push_back(colOf(fi));

        std::vector<Rgb> vcolor(n);
        for (size_t i = 0; i < n; i++) {
            if (vcnt[i] > 0) vcolor[i] = {vsum[i].r / vcnt[i], vsum[i].g / vcnt[i], vsum[i].b / vcnt[i]};
            else if (colors && m.vcol.size() == n) vcolor[i] = m.vcol[i];
            else vcolor[i] = Rgb{};
        }
        std::vector<Rgb> all = gcol;
        for (int vi : pl.used) all.push_back(vcolor[vi]);
        pl.palette = medianCut(all, paletteSize);
        for (auto const& c : gcol) pl.gradPal.push_back(nearestPal(pl.palette, c));
        for (int vi : pl.used) pl.dotPal.push_back(nearestPal(pl.palette, vcolor[vi]));
        for (auto const& e : pl.edges) {
            Rgb a = vcolor[e[0]], b = vcolor[e[1]];
            pl.edgePal.push_back(nearestPal(pl.palette, Rgb{(a.r + b.r) / 2, (a.g + b.g) / 2, (a.b + b.b) / 2}));
        }
    }
    return pl;
}

inline int to255(float x) { return std::clamp(static_cast<int>(std::lround(x * 255.f)), 0, 255); }

inline std::string buildObjectString(Plan const& pl, float ox, float oy, int groupStart, Keys const& k) {
    std::string out;
    char buf[400];
    char cp[64];
    auto ch = [&](int pal) { return k.colorChannelStart + pal; };

    // Colour triggers first (set each palette colour channel instantly).
    for (size_t i = 0; i < pl.palette.size(); i++) {
        auto const& c = pl.palette[i];
        std::snprintf(buf, sizeof buf, "1,%d,2,%.2f,3,%.2f,7,%d,8,%d,9,%d,10,0,23,%d,35,1;",
                      k.colorTrigId, ox - 140.f, oy, to255(c.r), to255(c.g), to255(c.b), ch(static_cast<int>(i)));
        out += buf;
    }
    for (size_t i = 0; i < pl.used.size(); i++) {
        auto const& p = pl.pts[pl.used[i]];
        cp[0] = '\0';
        if (i < pl.dotPal.size()) std::snprintf(cp, sizeof cp, ",21,%d", ch(pl.dotPal[i]));
        std::snprintf(buf, sizeof buf, "1,%d,2,%.2f,3,%.2f,57,%d%s;",
                      k.dotId, ox + p.x, oy + p.y, groupStart + static_cast<int>(i), cp);
        out += buf;
    }
    for (size_t ei = 0; ei < pl.edges.size(); ei++) {
        auto const& a = pl.pts[pl.edges[ei][0]];
        auto const& b = pl.pts[pl.edges[ei][1]];
        float dx = b.x - a.x, dy = b.y - a.y;
        float len = std::sqrt(dx * dx + dy * dy);
        if (len < 0.5f) continue;
        float rot = -std::atan2(dy, dx) * 180.f / 3.14159265f; // GD rotates clockwise
        cp[0] = '\0';
        if (ei < pl.edgePal.size()) std::snprintf(cp, sizeof cp, ",21,%d", ch(pl.edgePal[ei]));
        std::snprintf(buf, sizeof buf, "1,%d,2,%.2f,3,%.2f,6,%.2f,128,%.4f,129,%.4f%s;",
                      k.lineId, ox + (a.x + b.x) * 0.5f, oy + (a.y + b.y) * 0.5f, rot,
                      len / 30.f, k.lineThickness / 30.f, cp);
        out += buf;
    }
    for (size_t gi = 0; gi < pl.grads.size(); gi++) {
        auto const& g = pl.grads[gi];
        cp[0] = '\0';
        if (gi < pl.gradPal.size())
            std::snprintf(cp, sizeof cp, ",%d,%d,%d,%d", k.gradColor1, ch(pl.gradPal[gi]), k.gradColor2, ch(pl.gradPal[gi]));
        std::snprintf(buf, sizeof buf, "1,%d,2,%.2f,3,%.2f,%d,%d,%d,%d,%d,%d,%d,%d,%d,1%s;",
                      k.gradId, ox - 90.f, oy,
                      k.corner[0], groupStart + pl.groupOf[g[0]],
                      k.corner[1], groupStart + pl.groupOf[g[1]],
                      k.corner[2], groupStart + pl.groupOf[g[2]],
                      k.corner[3], groupStart + pl.groupOf[g[3]],
                      k.vertexMode, cp);
        out += buf;
    }
    return out;
}


// ---------------------------------------------------------------- vanilla "Blocks" mode
// Renders the model (z-buffer, flat colour per face) into a grid and turns the grid into plain GD
// blocks, merged into as few stretched rectangles as possible. No triggers, no group IDs.
struct Rect { float x = 0, y = 0, w = 0, h = 0; int pal = 0; }; // centre + size in GD units
struct BlockPlan {
    std::vector<Rect> rects;
    std::vector<Rgb> palette;
    int grid = 0;
};

inline BlockPlan renderBlocks(Model const& m, View const& v, bool cull, bool colors, bool shade,
                              int paletteSize, int budget) {
    BlockPlan out;
    size_t n = m.verts.size();
    if (n == 0 || m.faces.empty()) return out;

    std::vector<P2> p(n);
    float minx = 1e30f, miny = 1e30f, maxx = -1e30f, maxy = -1e30f;
    for (size_t i = 0; i < n; i++) {
        p[i] = project(m.verts[i], v);
        minx = std::min(minx, p[i].x); maxx = std::max(maxx, p[i].x);
        miny = std::min(miny, p[i].y); maxy = std::max(maxy, p[i].y);
    }
    float W = maxx - minx, Hh = maxy - miny;
    float dim = std::max(W, Hh);
    if (dim < 1e-3f) return out;

    std::vector<char> vis(m.faces.size(), 0);
    std::vector<Rgb> fcol(m.faces.size());
    std::vector<Rgb> cols;
    float thr = 1e-4f * v.size * v.size;
    for (size_t fi = 0; fi < m.faces.size(); fi++) {
        auto const& f = m.faces[fi];
        float a = signedArea(f, p);
        if (cull ? (a <= thr) : (std::fabs(a) <= thr)) continue;
        vis[fi] = 1;
        fcol[fi] = faceColor(m, f, v, colors, shade);
        cols.push_back(fcol[fi]);
    }
    if (cols.empty()) return out;
    out.palette = medianCut(cols, std::max(1, paletteSize));
    std::vector<int> facePal(m.faces.size(), 0);
    for (size_t fi = 0; fi < m.faces.size(); fi++)
        if (vis[fi]) facePal[fi] = nearestPal(out.palette, fcol[fi]);

    struct Cell { int x0, x1, y0, y1, pal; };
    float cx0 = (minx + maxx) * 0.5f, cy0 = (miny + maxy) * 0.5f;

    auto run = [&](int N, std::vector<Rect>* ro) -> int {
        float c = dim / static_cast<float>(N);
        int gw = static_cast<int>(std::ceil(W / c)) + 1;
        int gh = static_cast<int>(std::ceil(Hh / c)) + 1;
        std::vector<float> zb(static_cast<size_t>(gw) * gh, -1e30f);
        std::vector<int> fid(static_cast<size_t>(gw) * gh, -1);

        for (size_t fi = 0; fi < m.faces.size(); fi++) {
            if (!vis[fi]) continue;
            auto const& f = m.faces[fi];
            int tris = f.n == 4 ? 2 : 1;
            for (int t = 0; t < tris; t++) {
                int ia = f.idx[0], ib = f.idx[t + 1], id = f.idx[t + 2];
                float ax = (p[ia].x - minx) / c, ay = (p[ia].y - miny) / c;
                float bx = (p[ib].x - minx) / c, by = (p[ib].y - miny) / c;
                float dx = (p[id].x - minx) / c, dy = (p[id].y - miny) / c;
                float den = (by - dy) * (ax - dx) + (dx - bx) * (ay - dy);
                if (std::fabs(den) < 1e-9f) continue;
                int i0 = std::max(0, static_cast<int>(std::floor(std::min({ax, bx, dx}) - 0.5f)));
                int i1 = std::min(gw - 1, static_cast<int>(std::ceil(std::max({ax, bx, dx}))));
                int j0 = std::max(0, static_cast<int>(std::floor(std::min({ay, by, dy}) - 0.5f)));
                int j1 = std::min(gh - 1, static_cast<int>(std::ceil(std::max({ay, by, dy}))));
                for (int j = j0; j <= j1; j++) {
                    for (int i = i0; i <= i1; i++) {
                        float x = i + 0.5f, y = j + 0.5f;
                        float w0 = ((by - dy) * (x - dx) + (dx - bx) * (y - dy)) / den;
                        float w1 = ((dy - ay) * (x - dx) + (ax - dx) * (y - dy)) / den;
                        float w2 = 1.f - w0 - w1;
                        const float e = -1e-4f;
                        if (w0 < e || w1 < e || w2 < e) continue;
                        float z = w0 * p[ia].z + w1 * p[ib].z + w2 * p[id].z;
                        size_t k = static_cast<size_t>(j) * gw + i;
                        if (z > zb[k]) { zb[k] = z; fid[k] = static_cast<int>(fi); }
                    }
                }
            }
        }

        // Merge cells: horizontal runs of one colour, then stack identical runs in consecutive rows.
        std::vector<Cell> rcs;
        struct Act { int x0, x1, pal, idx; };
        std::vector<Act> prev, cur;
        for (int j = 0; j < gh; j++) {
            cur.clear();
            int i = 0;
            while (i < gw) {
                int f0 = fid[static_cast<size_t>(j) * gw + i];
                if (f0 < 0) { i++; continue; }
                int pal = facePal[f0];
                int xs = i;
                while (i < gw) {
                    int ff = fid[static_cast<size_t>(j) * gw + i];
                    if (ff < 0 || facePal[ff] != pal) break;
                    i++;
                }
                int xe = i - 1;
                int match = -1;
                for (auto const& a : prev)
                    if (a.x0 == xs && a.x1 == xe && a.pal == pal) { match = a.idx; break; }
                if (match >= 0) { rcs[match].y1 = j; cur.push_back({xs, xe, pal, match}); }
                else { rcs.push_back({xs, xe, j, j, pal}); cur.push_back({xs, xe, pal, static_cast<int>(rcs.size()) - 1}); }
            }
            std::swap(prev, cur);
            if (!ro && static_cast<int>(rcs.size()) > budget) return budget + 1;
        }
        if (ro) {
            for (auto const& r : rcs) {
                Rect o;
                o.w = (r.x1 - r.x0 + 1) * c;
                o.h = (r.y1 - r.y0 + 1) * c;
                o.x = minx + (r.x0 + (r.x1 - r.x0 + 1) * 0.5f) * c - cx0;
                o.y = miny + (r.y0 + (r.y1 - r.y0 + 1) * 0.5f) * c - cy0;
                o.pal = r.pal;
                ro->push_back(o);
            }
        }
        return static_cast<int>(rcs.size());
    };

    int lo = 4, hi = 800, best = 4;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (run(mid, nullptr) <= budget) { best = mid; lo = mid + 1; }
        else hi = mid - 1;
    }
    out.grid = best;
    run(best, &out.rects);
    return out;
}

inline std::string buildBlockString(BlockPlan const& bp, float ox, float oy, Keys const& k) {
    std::string out;
    char buf[300];
    auto ch = [&](int pal) { return k.colorChannelStart + pal; };
    for (size_t i = 0; i < bp.palette.size(); i++) {
        auto const& c = bp.palette[i];
        std::snprintf(buf, sizeof buf, "1,%d,2,%.2f,3,%.2f,7,%d,8,%d,9,%d,10,0,23,%d,35,1;",
                      k.colorTrigId, ox - 140.f, oy, to255(c.r), to255(c.g), to255(c.b), ch(static_cast<int>(i)));
        out += buf;
    }
    for (auto const& r : bp.rects) {
        std::snprintf(buf, sizeof buf, "1,%d,2,%.2f,3,%.2f,128,%.4f,129,%.4f,21,%d;",
                      k.blockId, ox + r.x, oy + r.y, (r.w + 0.3f) / 30.f, (r.h + 0.3f) / 30.f, ch(r.pal));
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
