// The metaballs of meta1 and metamap (hyper/re/notes-scenes-a.md 8.3 .. 8.6, notes-fx2d.md 6): the soft-object field
// of the parts' field functions 0x407698 (meta1) and 0x406ac0 (metamap), and beISO's surface (the polygoniser
// 0x41997c with Paul Bourke's marching-cubes tables 0x457d20 / 0x458120, the vertex routine 0x41a7fc: position,
// normal, spherical texture coordinates), made into an eng::Mesh the engine draws with the part's material. Header
// only, so that each part builds on its own (HYPER_PARTS builds <name>.cpp and <name>_*.cpp).
//
// The field: every ball adds Wyvill's soft-object kernel 1 - a d^6 + b d^4 - c d^2 (d^2 the squared distance;
// a = 4 / (9 R^6), b = 17 / (9 R^4), c = 22 / (9 R^2), R = 0.55 h) where d^2 < 0.999 R^2; the surface is the level
// 0.12 of the sum (beISO +0x174), the inside above it.
//
// What the original does and what is evaluated exactly instead:
// - The original samples the field on beISO's 17^3 grid (h = half the grid's extent, cells of h / 8) and polygonises
//   it cell by cell with the vertices placed by linear interpolation along the cell edges, which makes a faceted blob
//   whose outline and creases move in steps of the grid. Here the same field is sampled on a grid `fine` times finer
//   (cells of about 10 to 25 units) and every vertex is moved onto the exact level along its edge (false position on
//   the continuous field).
// - Normals: the original takes forward differences of the grid values (one-sided, at the grid's spacing) and
//   normalises them through a 12-bit table; here the field's analytic gradient at the vertex, normalised. As in the
//   original it points into the blob (towards the centres): the engine's environment map reads it as stored.
// - Texture coordinates: the original gives each vertex u = 4 + 4 atan2(z, x) / pi and v = 4 + 4 atan2(z, y) / pi
//   (or, with beISO's flag +0x184 bit 0, which metamap sets, v = 4 + 4 y / h) from its position in the object's space,
//   and interpolates them linearly over its large triangles. The angles have poles on the y and the x axis, which
//   cross the blobs: evaluated at every vertex of the fine surface they fan the texture out in long radial streaks
//   from where an axis meets the surface, which the original does not show (its few vertices near a pole make a
//   small patch of compressed texture there instead). So the fine surface takes the texture coordinates of the
//   original's own surface: beISO's polygonisation is made on its grid as the original makes it (vertices by linear
//   interpolation of the grid values along the cell edges, 0x41a7fc's coordinates at them), and every fine vertex
//   takes the coordinates that the original's triangle nearest to it gives at its nearest point (in the same cell of
//   beISO's grid, or in the cells around it; the exact ones where the original has no triangle nearby). Away from the
//   poles these are the exact coordinates to a small fraction of a repeat. A polygon that crosses the atan2 seam
//   interpolates across all 8 repeats in the original (a streak of compressed texture along the seam); here the
//   corners of the original's triangles and of the fine faces are taken on the same side of the seam, which is the
//   same texel (the coordinates differ by 8 whole repeats).
// - Kept: only the region the original polygonises, the first N - 1 cells of the grid on each axis ([-h, h - 2h / N]
//   on every axis: the last row of cells is never visited); the surface ends open where it leaves that box, as in the
//   original. The corner numbering and the face order of the tables (each triangle's corners reversed, which makes
//   the planes face outwards), and the material.
#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <thread>
#include <vector>

#include "exe.h"
#include "hyper/engine.h"

namespace meta {

namespace eng = hyper::eng;

constexpr uint32_t kEdgeTable = 0x457d20;    // 256 dwords: the edges a cube's surface crosses (Bourke's edgeTable)
constexpr uint32_t kTriTable = 0x458120;     // 256 x 16 bytes: its triangles' edges, 0xff ends (Bourke's triTable)
constexpr uint32_t kIsoLevel = 0x4197e7;     // the level beISO's constructor 0x419550 sets: mov [ecx + 0x174], imm32
constexpr uint32_t kUvBase = 0x451c28;       // 4.0 (double): the vertex routine 0x41a7fc's u, v = 4 + 4 atan2 / pi
constexpr uint32_t kInvPi = 0x451c30;        // 1 / pi (double)
constexpr uint32_t kHalfScale = 0x451c10;    // 0.5 (double): beISO's constructor's +0x1d4 = 1 / (size x 0.5 x N) = 1 / h

// The addresses of a field function's constants (doubles): R = k h, the threshold, and Wyvill's coefficients.
struct KernelConstants {
    uint32_t radius, threshold, nine, a, b, c;   // 0.55, 0.999, 9, 4, 17, 22
};

// Wyvill's soft-object kernel of one ball, as a function of the squared distance.
struct Kernel {
    float thr = 0, a = 0, b = 0, c = 0;

    // The coefficients the field function computes from h = beISO +0x17c.
    void set(const HyperExe& exe, const KernelConstants& k, double h) {
        double R2 = std::pow(h * exe.f64(k.radius), 2.0);
        double nine = exe.f64(k.nine);
        thr = float(R2 * exe.f64(k.threshold));
        a = float(exe.f64(k.a) / (nine * R2 * R2 * R2));
        b = float(exe.f64(k.b) / (nine * R2 * R2));
        c = float(exe.f64(k.c) / (nine * R2));
    }
    float value(float d2) const { return d2 < thr ? 1.0f + d2 * (-c + d2 * (b - a * d2)) : 0.0f; }
    // d value / d (d^2)
    float slope(float d2) const { return d2 < thr ? -c + d2 * (2.0f * b - 3.0f * a * d2) : 0.0f; }
};

// The sum of the balls' kernels.
struct Field {
    Kernel kernel;
    std::vector<Vec3> balls;

    float value(const Vec3& p) const {
        float f = 0;
        for (const Vec3& b : balls) {
            Vec3 d = p - b;
            f += kernel.value(d.dot(d));
        }
        return f;
    }
    // The gradient (it points into the blob, towards higher values).
    Vec3 gradient(const Vec3& p) const {
        Vec3 g(0, 0, 0);
        for (const Vec3& b : balls) {
            Vec3 d = p - b;
            g = g + d * (2.0f * kernel.slope(d.dot(d)));
        }
        return g;
    }
};

// beISO's grid: N + 1 points per axis from -h in steps of `cell`; the polygoniser visits cells 0 .. N - 2.
struct Grid {
    int n = 16;          // +0x178
    float cell = 45;     // +0x170
    bool linearV = false;   // +0x184 bit 0 (metamap's start-up sets it): v = 4 + 4 y / h instead of the angle
    float half() const { return cell * 0.5f * float(n); }   // +0x17c
};

// fn(item) for items 0 .. n - 1 on up to 8 threads (the calling one included).
template <class F> void parallelFor(int n, F&& fn) {
    std::atomic<int> next{0};
    auto worker = [&] {
        for (int i; (i = next.fetch_add(1)) < n;) fn(i);
    };
    const int threads = std::clamp(int(std::thread::hardware_concurrency()), 1, std::clamp(n, 1, 8));
    std::vector<std::thread> pool;
    for (int t = 1; t < threads; t++) pool.emplace_back(worker);
    worker();
    for (std::thread& t : pool) t.join();
}

// The polygoniser and vertex routine on a finer grid (`fine` cells per cell of beISO's grid). The work is split by
// layers of the grid (z) and joined in layer order, so the mesh does not depend on the number of threads.
class Surface {
public:
    void init(const HyperExe& exe, int fine) {
        for (int i = 0; i < 256; i++) {
            edges_[i] = exe.u32(kEdgeTable + 4 * uint32_t(i));
            for (int k = 0; k < 16; k++) tris_[i][k] = exe.u8(kTriTable + 16 * uint32_t(i) + uint32_t(k));
        }
        iso_ = exe.f32(kIsoLevel);
        uvBase_ = float(exe.f64(kUvBase));
        uvScale_ = float(exe.f64(kUvBase) * exe.f64(kInvPi));
        halfScale_ = float(exe.f64(kHalfScale));
        fine_ = std::max(1, fine);
    }

    // The surface of `f` on grid `g` into `m` (object space; material 0).
    void build(const Field& f, const Grid& g, eng::Mesh& m) {
        lo_ = -g.half();
        step_ = g.cell / float(fine_);
        pts_ = (g.n - 1) * fine_ + 1;
        linearV_ = g.linearV;
        vScale_ = uvBase_ / (g.cell * halfScale_ * float(g.n));   // 4 x [+0x1d4]
        const size_t points = size_t(pts_) * size_t(pts_) * size_t(pts_);
        val_.resize(points);
        in_.resize(points);
        row_.resize(size_t(pts_) * size_t(pts_));
        cache_.resize(points * 3);
        layers_.resize(size_t(pts_));
        reach_ = std::sqrt(f.kernel.thr);
        parallelFor(pts_, [&](int z) { sample(f, z); });
        coarse(g.n);
        parallelFor(pts_, [&](int z) { vertices(f, z); });
        first_.assign(size_t(pts_) + 1, 0);
        for (int z = 0; z < pts_; z++) first_[size_t(z) + 1] = first_[size_t(z)] + int(layers_[size_t(z)].verts.size());
        parallelFor(pts_ - 1, [&](int z) { cubes(z); });
        m.verts.clear();
        m.normals.clear();
        m.faces.clear();
        for (const Layer& l : layers_) {
            m.verts.insert(m.verts.end(), l.verts.begin(), l.verts.end());
            m.normals.insert(m.normals.end(), l.normals.begin(), l.normals.end());
        }
        for (int z = 0; z + 1 < pts_; z++)
            m.faces.insert(m.faces.end(), layers_[size_t(z)].faces.begin(), layers_[size_t(z)].faces.end());
        m.finish(true);
    }

private:
    // Cube corners as beISO numbers them (offsets x, y, z from the cell's first point; notes 8.3) and the edges.
    static constexpr int kCorner[8][3] = {{0, 0, 1}, {1, 0, 1}, {1, 0, 0}, {0, 0, 0},
                                          {0, 1, 1}, {1, 1, 1}, {1, 1, 0}, {0, 1, 0}};
    static constexpr int kEdge[12][2] = {{0, 1}, {1, 2}, {2, 3}, {3, 0}, {4, 5}, {5, 6},
                                         {6, 7}, {7, 4}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};

    // A triangle of the original's own surface (beISO's grid) with its corners' texture coordinates.
    struct CoarseTri {
        Vec3 p[3];
        float uv[3][2];
    };

    // What one layer of the grid makes: the vertices on the edges from its points, the faces of its cells.
    struct Layer {
        std::vector<Vec3> verts, normals;
        std::vector<float> uv;   // u, v per vertex
        std::vector<eng::Face> faces;
    };

    uint32_t edges_[256] = {};
    uint8_t tris_[256][16] = {};
    float iso_ = 0.12f, uvBase_ = 4, uvScale_ = 1, halfScale_ = 0.5f, vScale_ = 0;
    bool linearV_ = false;
    int fine_ = 1;
    float lo_ = 0, step_ = 1, reach_ = 0;
    int pts_ = 2;
    std::vector<float> val_;      // the field at the grid points, x fastest
    std::vector<uint8_t> in_;     // 1 where the point is inside (not below the level)
    std::vector<uint8_t> row_;    // per row of points along x (y, z): 0 all outside, 1 all inside, 2 both
    std::vector<int> cache_;      // the vertex on the x, y, z edge from each point (in its layer), where it has one
    std::vector<Layer> layers_;
    std::vector<CoarseTri> coarse_;   // the original's triangles, cell by cell
    std::vector<int> coarseFirst_;    // per cell of beISO's grid: its first triangle (and one past the last cell's)
    int cells_ = 1;                   // cells of beISO's grid per axis that are polygonised (N - 1)
    std::vector<int> first_;      // each layer's first vertex in the mesh

    float coord(int i) const { return lo_ + float(i) * step_; }
    size_t index(int x, int y, int z) const { return (size_t(z) * size_t(pts_) + size_t(y)) * size_t(pts_) + size_t(x); }
    // the range of grid coordinates within the kernel's reach of c
    void span(float c, int& first, int& last) const {
        first = std::max(0, int(std::ceil((c - reach_ - lo_) / step_)));
        last = std::min(pts_ - 1, int(std::floor((c - lo_ + reach_) / step_)));
    }

    // The field at the points of layer z, ball by ball over the points its kernel reaches, and which are inside.
    void sample(const Field& f, int z) {
        float* layer = &val_[index(0, 0, z)];
        std::fill(layer, layer + size_t(pts_) * size_t(pts_), 0.0f);
        std::vector<float> dx2(static_cast<size_t>(pts_));
        for (const Vec3& b : f.balls) {
            const float dz = coord(z) - b.z;
            if (dz * dz >= f.kernel.thr) continue;
            int x0, x1, y0, y1;
            span(b.x, x0, x1);
            span(b.y, y0, y1);
            if (x0 > x1 || y0 > y1) continue;
            for (int x = x0; x <= x1; x++) dx2[size_t(x)] = (coord(x) - b.x) * (coord(x) - b.x);
            for (int y = y0; y <= y1; y++) {
                const float dyz = (coord(y) - b.y) * (coord(y) - b.y) + dz * dz;
                if (dyz >= f.kernel.thr) continue;
                float* row = layer + size_t(y) * size_t(pts_);
                for (int x = x0; x <= x1; x++) row[x] += f.kernel.value(dx2[size_t(x)] + dyz);
            }
        }
        for (int y = 0; y < pts_; y++) {
            const size_t first = index(0, y, z);
            int inside = 0;
            for (size_t i = first; i < first + size_t(pts_); i++) {
                in_[i] = val_[i] < iso_ ? 0 : 1;
                inside += in_[i];
            }
            row_[size_t(z) * size_t(pts_) + size_t(y)] = inside == 0 ? 0 : inside == pts_ ? 1 : 2;
        }
    }

    // Is the row of points (y, z) all inside or all outside, like the row (y2, z2)?
    bool same(int y, int z, int y2, int z2) const {
        const uint8_t r = row_[size_t(z) * size_t(pts_) + size_t(y)];
        return r < 2 && r == row_[size_t(z2) * size_t(pts_) + size_t(y2)];
    }

    // The vertices on the edges from the points of layer z (along x, y and z) that cross the level.
    void vertices(const Field& f, int z) {
        Layer& l = layers_[size_t(z)];
        l.verts.clear();
        l.normals.clear();
        l.uv.clear();
        const size_t P = size_t(pts_), PP = P * P;
        for (int y = 0; y < pts_; y++) {
            if (same(y, z, y, z) && (y + 1 == pts_ || same(y, z, y + 1, z)) && (z + 1 == pts_ || same(y, z, y, z + 1)))
                continue;
            for (int x = 0; x < pts_; x++) {
                const size_t i = index(x, y, z);
                const uint8_t a = in_[i];
                if (x + 1 < pts_ && in_[i + 1] != a) cache_[i * 3] = vertex(f, x, y, z, 0, l);
                if (y + 1 < pts_ && in_[i + P] != a) cache_[i * 3 + 1] = vertex(f, x, y, z, 1, l);
                if (z + 1 < pts_ && in_[i + PP] != a) cache_[i * 3 + 2] = vertex(f, x, y, z, 2, l);
            }
        }
    }

    // The vertex on the edge from grid point (x, y, z) along `axis` (0x41a7fc): the level on the edge, the field's
    // gradient there, the texture coordinates.
    int vertex(const Field& f, int x, int y, int z, int axis, Layer& l) const {
        const int dx = axis == 0, dy = axis == 1, dz = axis == 2;
        const Vec3 p0(coord(x), coord(y), coord(z)), p1(coord(x + dx), coord(y + dy), coord(z + dz));
        float g0 = val_[index(x, y, z)] - iso_, g1 = val_[index(x + dx, y + dy, z + dz)] - iso_;
        // false position (Illinois) on the continuous field, from the original's linear interpolation
        float t0 = 0, t1 = 1, t = g0 / (g0 - g1);
        for (int it = 0; it < 2; it++) {
            const float gt = f.value(p0 + (p1 - p0) * t) - iso_;
            if (gt == 0) break;
            if ((gt < 0) == (g0 < 0)) {
                t0 = t;
                g0 = gt;
                g1 *= 0.5f;
            } else {
                t1 = t;
                g1 = gt;
                g0 *= 0.5f;
            }
            t = t0 + (t1 - t0) * g0 / (g0 - g1);
        }
        const Vec3 p = p0 + (p1 - p0) * t;
        const Vec3 n = f.gradient(p);   // into the blob, as the original's normal
        const float len = n.len();
        l.verts.push_back(p);
        l.normals.push_back(len > 0 ? n * (1.0f / len) : Vec3(0, 1, 0));
        float uv[2];
        uvAt(p, uv);
        l.uv.push_back(uv[0]);
        l.uv.push_back(uv[1]);
        return int(l.verts.size()) - 1;
    }

    // 0x41a7fc's texture coordinates at p: the angle around y (u), and the angle around x or the height (v).
    void exactUv(const Vec3& p, float uv[2]) const {
        uv[0] = uvBase_ + uvScale_ * std::atan2(p.z, p.x);
        uv[1] = linearV_ ? uvBase_ + vScale_ * p.y : uvBase_ + uvScale_ * std::atan2(p.z, p.y);
    }

    // The original's surface on beISO's own grid (0x41997c, 0x41a7fc): the cells 0 .. N - 2, the vertices by linear
    // interpolation of the grid values along the cell edges, their texture coordinates, each triangle's corners on
    // the side of the seam of its first corner. The grid's points are every `fine`-th point of the fine grid.
    void coarse(int n) {
        cells_ = std::max(1, n - 1);
        coarse_.clear();
        coarseFirst_.assign(size_t(cells_) * size_t(cells_) * size_t(cells_) + 1, 0);
        const float turn = uvScale_ * 6.28318531f;
        size_t cell = 0;
        for (int z = 0; z < cells_; z++)
            for (int y = 0; y < cells_; y++)
                for (int x = 0; x < cells_; x++, cell++) {
                    coarseFirst_[cell] = int(coarse_.size());
                    float val[8];
                    int code = 0;
                    for (int i = 0; i < 8; i++) {
                        val[i] = val_[index((x + kCorner[i][0]) * fine_, (y + kCorner[i][1]) * fine_,
                                            (z + kCorner[i][2]) * fine_)];
                        if (val[i] < iso_) code |= 1 << i;
                    }
                    const uint32_t e = edges_[code];
                    if (!e) continue;
                    Vec3 vp[12];
                    float vuv[12][2];
                    for (int i = 0; i < 12; i++) {
                        if (!(e & (1u << i))) continue;
                        const int a = kEdge[i][0], b = kEdge[i][1];
                        const Vec3 pa(coord((x + kCorner[a][0]) * fine_), coord((y + kCorner[a][1]) * fine_),
                                      coord((z + kCorner[a][2]) * fine_));
                        const Vec3 pb(coord((x + kCorner[b][0]) * fine_), coord((y + kCorner[b][1]) * fine_),
                                      coord((z + kCorner[b][2]) * fine_));
                        const float mu = (iso_ - val[a]) / (val[b] - val[a]);
                        vp[i] = pa + (pb - pa) * mu;
                        exactUv(vp[i], vuv[i]);
                    }
                    const uint8_t* t = tris_[code];
                    for (int i = 0; i + 2 < 16 && t[i] != 0xff; i += 3) {
                        CoarseTri tri;
                        for (int k = 0; k < 3; k++) {
                            tri.p[k] = vp[t[i + k]];
                            float u = vuv[t[i + k]][0], v = vuv[t[i + k]][1];
                            if (k > 0) {
                                u += turn * std::round((tri.uv[0][0] - u) / turn);
                                if (!linearV_) v += turn * std::round((tri.uv[0][1] - v) / turn);
                            }
                            tri.uv[k][0] = u;
                            tri.uv[k][1] = v;
                        }
                        coarse_.push_back(tri);
                    }
                }
        coarseFirst_[cell] = int(coarse_.size());
    }

    // The weights of a, b and c of the point of triangle abc nearest to p.
    static void nearest(const Vec3& p, const Vec3& a, const Vec3& b, const Vec3& c, float w[3]) {
        const Vec3 ab = b - a, ac = c - a, ap = p - a;
        const float d1 = ab.dot(ap), d2 = ac.dot(ap);
        w[0] = 1, w[1] = 0, w[2] = 0;
        if (d1 <= 0 && d2 <= 0) return;
        const Vec3 bp = p - b;
        const float d3 = ab.dot(bp), d4 = ac.dot(bp);
        if (d3 >= 0 && d4 <= d3) {
            w[0] = 0, w[1] = 1;
            return;
        }
        const float vc = d1 * d4 - d3 * d2;
        if (vc <= 0 && d1 >= 0 && d3 <= 0) {
            const float t = d1 / (d1 - d3);
            w[0] = 1 - t, w[1] = t;
            return;
        }
        const Vec3 cp = p - c;
        const float d5 = ab.dot(cp), d6 = ac.dot(cp);
        if (d6 >= 0 && d5 <= d6) {
            w[0] = 0, w[2] = 1;
            return;
        }
        const float vb = d5 * d2 - d1 * d6;
        if (vb <= 0 && d2 >= 0 && d6 <= 0) {
            const float t = d2 / (d2 - d6);
            w[0] = 1 - t, w[2] = t;
            return;
        }
        const float va = d3 * d6 - d5 * d4;
        if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0) {
            const float t = (d4 - d3) / ((d4 - d3) + (d5 - d6));
            w[0] = 0, w[1] = 1 - t, w[2] = t;
            return;
        }
        if (!(va + vb + vc > 0)) return;
        const float den = 1.0f / (va + vb + vc);
        w[1] = vb * den, w[2] = vc * den, w[0] = 1 - w[1] - w[2];
    }

    // The texture coordinates the original's triangles give the point of its surface nearest to p, from the cell of
    // beISO's grid that holds p or, where the original has no triangle there, from the cells around it; the exact ones
    // where it has none nearby.
    void uvAt(const Vec3& p, float uv[2]) const {
        const float cell = step_ * float(fine_);
        int c[3];
        const float pc[3] = {p.x, p.y, p.z};
        for (int a = 0; a < 3; a++) c[a] = std::clamp(int(std::floor((pc[a] - lo_) / cell)), 0, cells_ - 1);
        float best = INFINITY;
        auto search = [&](int x, int y, int z) {
            if (x < 0 || y < 0 || z < 0 || x >= cells_ || y >= cells_ || z >= cells_) return;
            const size_t k = (size_t(z) * size_t(cells_) + size_t(y)) * size_t(cells_) + size_t(x);
            for (int i = coarseFirst_[k]; i < coarseFirst_[k + 1]; i++) {
                const CoarseTri& t = coarse_[size_t(i)];
                float w[3];
                nearest(p, t.p[0], t.p[1], t.p[2], w);
                const Vec3 q = t.p[0] * w[0] + t.p[1] * w[1] + t.p[2] * w[2];
                const float d = (q - p).dot(q - p);
                if (d < best) {
                    best = d;
                    uv[0] = t.uv[0][0] * w[0] + t.uv[1][0] * w[1] + t.uv[2][0] * w[2];
                    uv[1] = t.uv[0][1] * w[0] + t.uv[1][1] * w[1] + t.uv[2][1] * w[2];
                }
            }
        };
        search(c[0], c[1], c[2]);
        if (best == INFINITY)
            for (int dz = -1; dz <= 1; dz++)
                for (int dy = -1; dy <= 1; dy++)
                    for (int dx = -1; dx <= 1; dx++)
                        if (dx || dy || dz) search(c[0] + dx, c[1] + dy, c[2] + dz);
        if (best == INFINITY) exactUv(p, uv);
    }

    // The faces of the cells of layer z (0x41997c's loop body): the cube index (bit i: corner i below the level),
    // its triangles from the tables with their corners reversed.
    void cubes(int z) {
        Layer& l = layers_[size_t(z)];
        l.faces.clear();
        const size_t P = size_t(pts_), PP = P * P;
        const float turn = uvScale_ * 6.28318531f;   // a whole turn of atan2: 8 repeats of the texture
        for (int y = 0; y + 1 < pts_; y++) {
            if (same(y, z, y + 1, z) && same(y, z, y, z + 1) && same(y, z, y + 1, z + 1)) continue;
            for (int x = 0; x + 1 < pts_; x++) {
                const uint8_t* p = &in_[index(x, y, z)];
                const uint8_t c[8] = {p[PP], p[PP + 1], p[1], p[0], p[PP + P], p[PP + P + 1], p[P + 1], p[P]};
                int code = 0;
                for (int i = 0; i < 8; i++) code |= (c[i] ^ 1) << i;
                const uint32_t e = edges_[code];
                if (!e) continue;
                int vert[12];
                const float* uv[12];
                for (int i = 0; i < 12; i++) {
                    if (!(e & (1u << i))) continue;
                    const int* a = kCorner[kEdge[i][0]];
                    const int* b = kCorner[kEdge[i][1]];
                    const int axis = a[0] != b[0] ? 0 : a[1] != b[1] ? 1 : 2;
                    const int* lo = a[axis] < b[axis] ? a : b;
                    const int lz = z + lo[2];
                    const int local = cache_[index(x + lo[0], y + lo[1], lz) * 3 + size_t(axis)];
                    vert[i] = first_[size_t(lz)] + local;
                    uv[i] = &layers_[size_t(lz)].uv[size_t(local) * 2];
                }
                const uint8_t* t = tris_[code];
                for (int i = 0; i + 2 < 16 && t[i] != 0xff; i += 3) {
                    eng::Face face;
                    face.material = 0;
                    for (int k = 0; k < 3; k++) {
                        const int edge = t[i + 2 - k];
                        face.v[k] = vert[edge];
                        float u = uv[edge][0], v = uv[edge][1];
                        if (k > 0) {   // on the side of the seam of the first corner
                            u += turn * std::round((face.uv[0][0] - u) / turn);
                            if (!linearV_) v += turn * std::round((face.uv[0][1] - v) / turn);
                        }
                        face.uv[k][0] = u;
                        face.uv[k][1] = v;
                    }
                    l.faces.push_back(face);
                }
            }
        }
    }
};

}  // namespace meta
