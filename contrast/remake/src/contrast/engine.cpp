// Contrast's 3D engine (engine.h; contrast/re/notes-engine.md): the .3dm loader 0x133b0, the camera 0x147d0, the
// object keys 0x14aa0, the hierarchy 0x154d0 / 0x15520, the transform 0x14de0, the face list and sort 0x13c40 /
// 0x13210 / 0x132dc, the drawing 0x14164 (rasterizers 0x1716f, 0x17855, 0x180d0) and the distortion 0x100b5.
#include "contrast/engine.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstring>
#include <functional>
#include <map>
#include <stdexcept>

#include "demo.h"
#include "exe.h"

namespace contrast {

// ================================================================================================= matrices
M34 M34::operator*(const M34& b) const {
    M34 r;
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 4; j++)
            r.m[i][j] = m[i][0] * b.m[0][j] + m[i][1] * b.m[1][j] + m[i][2] * b.m[2][j] + (j == 3 ? m[i][3] : 0.0);
    return r;
}

V3 M34::apply(const V3& p) const {
    return {m[0][0] * p.x + m[0][1] * p.y + m[0][2] * p.z + m[0][3],
            m[1][0] * p.x + m[1][1] * p.y + m[1][2] * p.z + m[1][3],
            m[2][0] * p.x + m[2][1] * p.y + m[2][2] * p.z + m[2][3]};
}

V3 M34::rotate(const V3& v) const {
    return {m[0][0] * v.x + m[0][1] * v.y + m[0][2] * v.z, m[1][0] * v.x + m[1][1] * v.y + m[1][2] * v.z,
            m[2][0] * v.x + m[2][1] * v.y + m[2][2] * v.z};
}

V3 M34::rotateT(const V3& v) const {
    return {m[0][0] * v.x + m[1][0] * v.y + m[2][0] * v.z, m[0][1] * v.x + m[1][1] * v.y + m[2][1] * v.z,
            m[0][2] * v.x + m[1][2] * v.y + m[2][2] * v.z};
}

// ================================================================================================= the .3dm file
namespace {

constexpr uint32_t kMagic = 0x3a380;   // "3DM!", the bytes 0x133b0 compares the file's first four with

// 0x10e40: the palette entry 1..255 nearest to an 8-bit colour (squared distance, the first minimum, stops at 0).
int nearestEntry(const Pal8& pal, const uint8_t rgb[3]) {
    int best = 0x2fffd, bi = 0;
    for (int i = 1; i < 256; i++) {
        int dr = pal[size_t(3 * i)] - rgb[0], dg = pal[size_t(3 * i + 1)] - rgb[1], db = pal[size_t(3 * i + 2)] - rgb[2];
        int d = dr * dr + dg * dg + db * db;
        if (d < best) {
            best = d;
            bi = i;
            if (d == 0) break;
        }
    }
    return bi;
}

struct Reader {
    std::span<const uint8_t> d;
    void need(size_t o, size_t n) const {
        if (o + n > d.size()) throw std::runtime_error("a block runs past the end of the file");
    }
    int s16(size_t o) const { need(o, 2); return int16_t(uint16_t(d[o] | d[o + 1] << 8)); }
    uint32_t u32(size_t o) const { need(o, 4); return uint32_t(d[o] | d[o + 1] << 8 | d[o + 2] << 16) | uint32_t(d[o + 3]) << 24; }
    std::string str(size_t o, size_t n) const {
        need(o, n);
        size_t k = 0;
        while (k < n && d[o + k]) k++;
        return std::string(reinterpret_cast<const char*>(d.data() + o), k);
    }
    // a vector as the file stores it (x, z, y), in memory order (x, y, z)
    V3 vec(size_t o) const { return V3(s16(o), s16(o + 4), s16(o + 2)); }
};

// 0x15760 / 0x15a10: face normals (B - A) x (B - C), vertex normals the sum of the unit face normals, normalised.
void normals(Model3D::Object& o) {
    std::vector<V3> sum(o.v.size());
    for (const Model3D::Face& f : o.f) {
        const V3 &A = o.v[size_t(f.a)], &B = o.v[size_t(f.b)], &C = o.v[size_t(f.c)];
        V3 n = (B - A).cross(B - C).norm();
        sum[size_t(f.a)] = sum[size_t(f.a)] + n;
        sum[size_t(f.b)] = sum[size_t(f.b)] + n;
        sum[size_t(f.c)] = sum[size_t(f.c)] + n;
    }
    o.n.resize(o.v.size());
    for (size_t i = 0; i < sum.size(); i++) o.n[i] = sum[i].norm();
}

// 0x15580: the centre is the mean of the vertices, the radius the largest distance from it (+ 1).
void boundingSphere(Model3D::Object& o) {
    V3 s;
    for (const V3& p : o.v) s = s + p;
    o.centre = o.v.empty() ? V3() : s * (1.0 / double(o.v.size()));
    double r2 = 0;
    for (const V3& p : o.v) r2 = std::max(r2, (p - o.centre).dot(p - o.centre));
    o.radius = std::sqrt(r2) + 1;
}

}  // namespace

bool Model3D::load(const ContrastExe& exe, const std::string& name, const Pal8& pal, std::string* err) {
    cam.clear();
    objs.clear();
    mats.clear();
    vertexCount = faceCount = 0;
    try {
        Reader r{exe.file(name)};
        r.need(0, 0x12);
        if (std::memcmp(r.d.data(), exe.at(kMagic, 4), 4) != 0) throw std::runtime_error("not a .3dm file");
        // the camera: n keys of position (x, z, y), target (x, z, y), roll
        size_t co = r.u32(4);
        int nc = r.s16(co);
        for (int i = 0; i < nc; i++) {
            size_t k = co + 2 + 14 * size_t(i);
            cam.push_back({r.vec(k), r.vec(k + 6), r.s16(k + 12)});
        }
        int nobj = r.s16(0xe);
        size_t mo = 0x10 + 4 * size_t(std::max(nobj, 0));
        int nmat = r.s16(mo);
        for (int i = 0; i < nmat; i++) {
            size_t a = r.u32(mo + 2 + 4 * size_t(i));
            Material m;
            m.name = r.str(a, 16);
            m.texture = r.str(a + 16, 16);
            r.need(a + 32, 4);
            m.type = r.d[a + 32];
            for (int k = 0; k < 3; k++) m.rgb[k] = r.d[a + 33 + size_t(k)];
            m.flat = nearestEntry(pal, m.rgb);
            mats.push_back(m);
        }
        for (int i = 0; i < nobj; i++) {
            size_t o = r.u32(0x10 + 4 * size_t(i));
            size_t vo = o + r.u32(o), fo = o + r.u32(o + 4), po = o + r.u32(o + 8), ro = o + r.u32(o + 12),
                   uo = o + r.u32(o + 16);
            Object ob;
            ob.id = r.s16(o + 0x14);
            ob.parentId = r.s16(o + 0x16);
            int nv = r.s16(vo);
            for (int k = 0; k < nv; k++) ob.v.push_back(r.vec(vo + 2 + 6 * size_t(k)));
            int nf = r.s16(fo);
            for (int k = 0; k < nf; k++) {
                size_t f = fo + 2 + 8 * size_t(k);
                Face face{r.s16(f), r.s16(f + 2), r.s16(f + 4), uint16_t(r.s16(f + 6))};
                if (face.a < 0 || face.a >= nv || face.b < 0 || face.b >= nv || face.c < 0 || face.c >= nv)
                    throw std::runtime_error("a face with a vertex index out of range");
                ob.f.push_back(face);
            }
            ob.u.assign(size_t(nv), 0.0);
            ob.t.assign(size_t(nv), 0.0);
            int nuv = std::min(int(r.s16(uo)), nv);
            for (int k = 0; k < nuv; k++) {
                ob.u[size_t(k)] = r.s16(uo + 2 + 4 * size_t(k));
                ob.t[size_t(k)] = r.s16(uo + 4 + 4 * size_t(k));
            }
            int np = r.s16(po);
            for (int k = 0; k < np; k++) ob.pos.push_back(r.vec(po + 2 + 6 * size_t(k)));
            if (ob.pos.empty()) ob.pos.push_back(V3());
            int nr = r.s16(ro);
            for (int k = 0; k < nr; k++) {   // the file's (q0, q1, q2, q3) are w, x, z, y
                size_t q = ro + 2 + 8 * size_t(k);
                double w = r.s16(q), x = r.s16(q + 2), z = r.s16(q + 4), y = r.s16(q + 6);
                double l = std::sqrt(w * w + x * x + y * y + z * z);
                if (l <= 0) { w = 1; l = 1; }
                for (double c : {w, x, y, z}) ob.rot.push_back(c / l);
            }
            if (ob.rot.empty()) ob.rot = {1, 0, 0, 0};
            boundingSphere(ob);
            normals(ob);
            if (!ob.f.empty() && !(ob.f[0].word & 0x4000) && ob.f[0].word < mats.size()) {
                ob.shade = mats[ob.f[0].word].shaded();
                ob.env = mats[ob.f[0].word].env();
            }
            vertexCount += nv;
            faceCount += nf;
            objs.push_back(std::move(ob));
        }
        // 0x15470 / 0x15490: the parents by id
        for (Object& ob : objs) {
            if (ob.parentId == -1) continue;
            for (size_t k = 0; k < objs.size(); k++)
                if (objs[k].id == ob.parentId) { ob.parent = int(k); break; }
            if (ob.parent < 0) throw std::runtime_error("an object's parent is missing");
        }
        if (cam.empty()) throw std::runtime_error("no camera keys");
    } catch (const std::exception& e) {
        if (err) *err = name + ": " + e.what();
        cam.clear();
        objs.clear();
        mats.clear();
        return false;
    }
    return true;
}

// ================================================================================================= one frame
namespace {

// Key interpolation: keys i0 and i1 and the fraction between them at frame F, clamped at the last key.
struct Track {
    size_t i0 = 0, i1 = 0;
    double t = 0;
    Track(size_t n, double F) {
        double f = std::floor(F);
        if (n == 0) return;
        if (f >= double(n - 1)) { i0 = i1 = n - 1; return; }
        i0 = size_t(f);
        i1 = i0 + 1;
        t = F - f;
    }
};

V3 lerp(const V3& a, const V3& b, double t) { return a + (b - a) * t; }

// 0x147d0 in float: forward f = the direction to the target, right0 = (f.z, 0, -f.x) / |..|, up0 = f x right0, both
// turned by the roll; row 1 (y) times 512/596.
M34 cameraMatrix(const V3& eye, const V3& tgt, double roll) {
    V3 f = (tgt - eye).norm();
    double h = std::sqrt(f.x * f.x + f.z * f.z);
    V3 r0 = h > 0 ? V3(f.z / h, 0, -f.x / h) : V3(1, 0, 0);
    V3 u0 = f.cross(r0);
    double a = roll * (2 * kPi / 4096.0), c = std::cos(a), s = std::sin(a);
    V3 rows[3] = {r0 * c - u0 * s, (r0 * s + u0 * c) * (512.0 / 596.0), f};
    M34 m;
    for (int i = 0; i < 3; i++) {
        m.m[i][0] = rows[i].x;
        m.m[i][1] = rows[i].y;
        m.m[i][2] = rows[i].z;
        m.m[i][3] = -rows[i].dot(eye);
    }
    return m;
}

// 0x14aa0 in float: the rotation of the (interpolated, normalised) quaternion and the position.
M34 localMatrix(const Model3D::Object& o, double F) {
    Track tp(o.pos.size(), F), tr(o.rot.size() / 4, F);
    V3 p = lerp(o.pos[tp.i0], o.pos[tp.i1], tp.t);
    const double* q0 = &o.rot[4 * tr.i0];
    const double* q1 = &o.rot[4 * tr.i1];
    double sgn = q0[0] * q1[0] + q0[1] * q1[1] + q0[2] * q1[2] + q0[3] * q1[3] < 0 ? -1 : 1;
    double q[4], l = 0;
    for (int k = 0; k < 4; k++) {
        q[k] = q0[k] + (sgn * q1[k] - q0[k]) * tr.t;
        l += q[k] * q[k];
    }
    l = std::sqrt(l);
    double w = q[0] / l, x = q[1] / l, y = q[2] / l, z = q[3] / l;
    M34 m;
    m.m[0][0] = 1 - 2 * (y * y + z * z); m.m[0][1] = 2 * (x * y - w * z);     m.m[0][2] = 2 * (x * z + w * y);
    m.m[1][0] = 2 * (x * y + w * z);     m.m[1][1] = 1 - 2 * (x * x + z * z); m.m[1][2] = 2 * (y * z - w * x);
    m.m[2][0] = 2 * (x * z - w * y);     m.m[2][1] = 2 * (y * z + w * x);     m.m[2][2] = 1 - 2 * (x * x + y * y);
    m.m[0][3] = p.x;
    m.m[1][3] = p.y;
    m.m[2][3] = p.z;
    return m;
}

}  // namespace

Pose3D pose(const Model3D& m, double F) {
    Pose3D p;
    p.F = F = std::max(F, 0.0);
    if (m.cam.empty()) return p;
    Track tc(m.cam.size(), F);
    const Model3D::CamKey &k0 = m.cam[tc.i0], &k1 = m.cam[tc.i1];
    p.eye = lerp(k0.pos, k1.pos, tc.t);
    p.target = lerp(k0.tgt, k1.tgt, tc.t);
    int r0 = k0.roll & 0xfff, dr = ((k1.roll & 0xfff) - r0 + 2048) & 0xfff;
    double roll = r0 + (dr - 2048) * tc.t;
    p.view = cameraMatrix(p.eye, p.target, roll);
    p.light = p.eye + p.target;   // the parts' set_light(camera position + target), 0x15bc0
    size_t n = m.objs.size();
    std::vector<M34> local(n);
    for (size_t i = 0; i < n; i++) local[i] = localMatrix(m.objs[i], F);
    p.world.assign(n, M34());
    std::vector<char> done(n, 0);   // 1: done, 2: in progress (a cycle makes the object a root)
    // world = parent's world * local (0x15520), parents first
    std::function<void(size_t)> worldOf = [&](size_t i) {
        if (done[i] == 1) return;
        done[i] = 2;
        int par = m.objs[i].parent;
        if (par >= 0 && done[size_t(par)] != 2) {
            worldOf(size_t(par));
            p.world[i] = p.world[size_t(par)] * local[i];
        } else {
            p.world[i] = local[i];
        }
        done[i] = 1;
    };
    for (size_t i = 0; i < n; i++) worldOf(i);
    p.toCam.resize(n);
    for (size_t i = 0; i < n; i++) p.toCam[i] = p.view * p.world[i];
    return p;
}

// 0x15690: the bounding sphere (centre cc in camera space) is off screen, or smaller than 5 pixels beyond z 2048. The
// depth is clamped at 16, so an object whose centre is behind the camera counts as off screen unless its centre is
// almost straight behind it: such objects are dropped although some of their faces are in front (part 5).
static bool sphereCulled(const V3& cc, double radius) {
    const double z = std::max(cc.z, 16.0);
    const double rs = 256 * radius / z;
    if (rs < 5 && z > 2048) return true;
    const double sx = 256 * cc.x / z, sy = 256 * cc.y / z;
    return sx - rs > 160 || sx + rs < -160 || sy - rs > 100 || sy + rs < -100;
}

void transform(const Model3D& m, const Pose3D& p, View3D& out) {
    out.objs.resize(m.objs.size());
    for (size_t i = 0; i < m.objs.size() && i < p.toCam.size(); i++) {
        const Model3D::Object& o = m.objs[i];
        const M34 &W = p.world[i], &C = p.toCam[i];
        View3D::Obj& v = out.objs[i];
        v.visible = !sphereCulled(C.apply(o.centre), o.radius);
        size_t nv = o.v.size();
        v.p.resize(nv);
        v.s.resize(nv);
        v.t.resize(nv);
        for (size_t k = 0; k < nv; k++) v.p[k] = C.apply(o.v[k]);
        if (o.env) {   // u = 127 + 128 n.x, v = 127 + 128 n.y' (camera space, y times 512/596)
            for (size_t k = 0; k < nv; k++) {
                V3 n = C.rotate(o.n[k]);
                v.s[k] = float(127 + 128 * n.x);
                v.t[k] = float(127 + 128 * n.y);
            }
        } else {       // the walkers start at the texel's centre
            for (size_t k = 0; k < nv; k++) {
                v.s[k] = float(o.u[k] + 0.5);
                v.t[k] = float(o.t[k] + 0.5);
            }
        }
        v.cosA.clear();
        if (o.shade) {   // the direction from the bounding centre to the light point, in object space
            V3 d = W.apply(o.centre) - p.light;
            d = d.len() > 0 ? d.norm() : V3(1, 0, 0);
            V3 lo = W.rotateT(d) * -1.0;
            v.cosA.resize(nv);
            for (size_t k = 0; k < nv; k++) v.cosA[k] = float(o.n[k].dot(lo));
        }
    }
}

std::vector<ListedFace> faceList(const Model3D& m, const View3D& v, int mode) {
    std::vector<ListedFace> list;
    for (size_t i = 0; i < m.objs.size() && i < v.objs.size(); i++) {
        const Model3D::Object& o = m.objs[i];
        if (!v.objs[i].visible) continue;
        const std::vector<V3>& p = v.objs[i].p;
        for (size_t k = 0; k < o.f.size(); k++) {
            const Model3D::Face& f = o.f[k];
            const V3 &A = p[size_t(f.a)], &B = p[size_t(f.b)], &C = p[size_t(f.c)];
            if (A.z <= 0 && B.z <= 0 && C.z <= 0) continue;
            if (facing(A, B, C) <= 0) continue;
            if (A.z > 0 && B.z > 0 && C.z > 0) {   // the screen's bounding box test
                double x0 = screenX(A), x1 = screenX(B), x2 = screenX(C);
                double y0 = screenY(A), y1 = screenY(B), y2 = screenY(C);
                if (std::min({x0, x1, x2}) >= 320 || std::max({x0, x1, x2}) <= 0 || std::min({y0, y1, y2}) >= 200 ||
                    std::max({y0, y1, y2}) <= 0)
                    continue;
            }
            double depth = mode == 1 ? std::min({A.z, B.z, C.z}) : mode == 2 ? std::max({A.z, B.z, C.z}) : A.z + B.z + C.z;
            double key = std::fmod(-depth, 65536.0);   // the 16-bit key: -depth, wrapping
            if (key < 0) key += 65536;
            list.push_back({int(i), int(k), key});
        }
    }
    std::stable_sort(list.begin(), list.end(), [](const ListedFace& a, const ListedFace& b) { return a.key < b.key; });
    return list;
}

// ================================================================================================= the GPU side
namespace {

const char* kFacesVS = R"(
layout(location = 0) in vec3 aPos;     // camera space: x right, y up (times 512/596), z forward
layout(location = 1) in vec3 aTex;     // texture sample point (texels), shade: cos a (or < -2: not shaded)
layout(location = 2) in vec4 aCol;     // flat colour, texture layer (< 0: flat)
uniform vec4 uProj;                    // 256/160, 256/100, depth scale and offset
TEXQ out vec2 vST;
out float vShade;
flat out vec4 vCol;
void main() {
    gl_Position = vec4(uProj.x * aPos.x, uProj.y * aPos.y, uProj.z * aPos.z + uProj.w, aPos.z);
    vST = aTex.xy;
    vShade = aTex.z;
    vCol = aCol;
}
)";

const char* kFacesFS = R"(
TEXQ in vec2 vST;
in float vShade;
flat in vec4 vCol;
uniform sampler2DArray uTex;   // the textures as palette colours, mipmapped, wrapping
uniform float uLevel;          // the palette's fade
out vec4 o;
void main() {
    vec3 c = vCol.a < 0.0 ? vCol.rgb : texture(uTex, vec3(vST / 256.0, vCol.a)).rgb;
    // the .cpl's ramp: row clamp(s + 32, 16, 47) - 14 of 34, s = 32 cos a, continuous
    float b = vShade < -2.0 ? 1.0 : clamp(32.0 * vShade + 18.0, 2.0, 33.0) / 34.0;
    o = vec4(c * (b * uLevel), 1.0);
}
)";

const char* kDistortFS = R"(
in vec2 uv;
out vec4 o;
uniform sampler2D uSrc;
uniform vec3 uWave;            // amp, p0, p1
void main() {
    vec2 p = vec2(uv.x * 320.0, (1.0 - uv.y) * 200.0);    // VGA coordinates
    vec2 b = p - 1.0;                                     // the top-left of the 2 x 2 block centred here
    float dy = uWave.x * (100.0 - abs(b.y - 100.0)) / 256.0 * sin(PI * (uWave.y + 0.5 * b.x) / 128.0);
    float dx = uWave.x * (160.0 - abs(b.x - 160.0)) / 256.0 * sin(PI * (uWave.z + b.y) / 128.0);
    vec2 q = clamp(p + vec2(dx, dy), vec2(0.0), vec2(320.0, 200.0));
    o = texture(uSrc, vec2(q.x / 320.0, 1.0 - q.y / 200.0));
}
)";

constexpr int kSamples = 4;
constexpr double kFar = 65536;
constexpr int kFloats = 10;   // per vertex: position 3, texture 2, shade 1, colour 3, layer 1

// Shaders and the multisampled target, shared by every 3D part (Ctx::shared).
struct Gpu3D {
    Shader faces, affine, warp;   // affine: the texture coordinates interpolated in screen space, as the original
    GLuint msFbo = 0, msColor = 0, msDepth = 0;
    int msW = 0, msH = 0, maxSamples = -1;
    Target resolved;

    explicit Gpu3D(Ctx&) {
        const std::string p = "#define TEXQ smooth\n", a = "#define TEXQ noperspective\n";
        faces.build(p + kFacesVS, p + kFacesFS, "engine3d faces");
        affine.build(a + kFacesVS, a + kFacesFS, "engine3d faces (affine)");
        warp.build(kFullscreenVS, kDistortFS, "engine3d distortion");
    }
    ~Gpu3D() {
        if (msFbo) gl::DeleteFramebuffers(1, &msFbo);
        if (msColor) gl::DeleteRenderbuffers(1, &msColor);
        if (msDepth) gl::DeleteRenderbuffers(1, &msDepth);
        resolved.destroy();
    }
    Gpu3D(const Gpu3D&) = delete;
    Gpu3D& operator=(const Gpu3D&) = delete;

    // Binds the multisampled target of w x h (false: none available, draw into `resolved` itself).
    bool bindMs(int w, int h) {
        if (maxSamples < 0) {
            GLint m = 0;
            gl::GetIntegerv(GL_MAX_SAMPLES, &m);
            maxSamples = m;
        }
        int s = std::min(kSamples, maxSamples);
        if (s <= 1) return false;
        if (!msFbo || msW != w || msH != h) {
            if (!msFbo) {
                gl::GenFramebuffers(1, &msFbo);
                gl::GenRenderbuffers(1, &msColor);
                gl::GenRenderbuffers(1, &msDepth);
            }
            gl::BindRenderbuffer(GL_RENDERBUFFER, msColor);
            gl::RenderbufferStorageMultisample(GL_RENDERBUFFER, s, GL_RGBA16, w, h);   // as `resolved`
            gl::BindRenderbuffer(GL_RENDERBUFFER, msDepth);
            gl::RenderbufferStorageMultisample(GL_RENDERBUFFER, s, GL_DEPTH24_STENCIL8, w, h);
            gl::BindFramebuffer(GL_FRAMEBUFFER, msFbo);
            gl::FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, msColor);
            gl::FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, msDepth);
            if (gl::CheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
                SDL_Log("engine3d: %d-sample target %dx%d incomplete, drawing without MSAA", s, w, h);
                maxSamples = 0;
                return false;
            }
            msW = w;
            msH = h;
        }
        gl::BindFramebuffer(GL_FRAMEBUFFER, msFbo);
        gl::Viewport(0, 0, w, h);
        return true;
    }
};

uint16_t unorm16(float v) { return uint16_t(std::lround(std::clamp(v, 0.0f, 1.0f) * 65535.0f)); }

}  // namespace

Renderer3D::~Renderer3D() {
    if (tex_) gl::DeleteTextures(1, &tex_);
    if (vbo_) gl::DeleteBuffers(1, &vbo_);
    if (vao_) gl::DeleteVertexArrays(1, &vao_);
}

void Renderer3D::init(Ctx& c, const Model3D& m, const Pal8& pal) {
    c.shared<Gpu3D>();
    // one layer per texture name (0x13aab loads each material's GIF), through the part's palette
    std::map<std::string, int> layers;
    std::vector<uint16_t> texels;
    layer_.assign(m.mats.size(), -1);
    flat_.assign(m.mats.size(), Vec3());
    std::vector<std::string> names;   // per layer: its texture file
    for (size_t i = 0; i < m.mats.size(); i++) {
        const Model3D::Material& mt = m.mats[i];
        int e = mt.flat;
        flat_[i] = Vec3(dac(pal[size_t(3 * e)]), dac(pal[size_t(3 * e + 1)]), dac(pal[size_t(3 * e + 2)]));
        if (mt.texture.empty()) continue;
        auto it = layers.find(mt.texture);
        if (it != layers.end()) { layer_[i] = it->second; continue; }
        try {
            Indexed pic = loadPicture(*c.exe, mt.texture);
            if (pic.w <= 0 || pic.h <= 0) continue;
            int l = int(layers.size());
            layers[mt.texture] = l;
            layer_[i] = l;
            names.push_back(mt.texture);
            texels.resize(size_t(l + 1) * 256 * 256 * 4);
            uint16_t* d = &texels[size_t(l) * 256 * 256 * 4];
            for (int y = 0; y < 256; y++)
                for (int x = 0; x < 256; x++, d += 4) {   // the engine wraps texel coordinates at 256
                    int e2 = pic.at(x % pic.w, y % pic.h);
                    for (int k = 0; k < 3; k++) d[k] = unorm16(dac(pal[size_t(3 * e2 + k)]));
                    d[3] = 65535;
                }
        } catch (const std::exception& ex) {
            SDL_Log("engine3d: texture %s: %s", mt.texture.c_str(), ex.what());
        }
    }
    int n = std::max(1, int(layers.size()));
    texels.resize(size_t(n) * 256 * 256 * 4, 0);
    // the textures' upscales (the texture coordinates are the same fractions of the texture), when every layer has
    // one of 1024 x 1024
    std::vector<const PictureStore::Upscale*> ups;
    for (const std::string& name : names) {
        const PictureStore::Upscale* u = c.pictures->upscale(PictureStore::artName(name));
        if (!u || u->isLevel() || u->w != 1024 || u->h != 1024) {
            ups.clear();
            break;
        }
        ups.push_back(u);
    }
    gl::GenTextures(1, &tex_);
    gl::BindTexture(GL_TEXTURE_2D_ARRAY, tex_);
    gl::PixelStorei(GL_UNPACK_ALIGNMENT, 1);
    if (!ups.empty()) {
        gl::TexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8, 1024, 1024, n, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        for (size_t l = 0; l < ups.size(); l++)
            gl::TexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, GLint(l), 1024, 1024, 1, GL_RGBA, GL_UNSIGNED_BYTE,
                              ups[l]->rgba.data());
    } else {
        gl::TexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA16, 256, 256, n, 0, GL_RGBA, GL_UNSIGNED_SHORT, texels.data());
    }
    gl::GenerateMipmap(GL_TEXTURE_2D_ARRAY);
    gl::TexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    gl::TexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl::TexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_REPEAT);
    gl::TexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_REPEAT);
    gl::TexParameterf(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAX_ANISOTROPY, 8.0f);
    gl::BindTexture(GL_TEXTURE_2D_ARRAY, 0);

    gl::GenVertexArrays(1, &vao_);
    gl::GenBuffers(1, &vbo_);
    gl::BindVertexArray(vao_);
    gl::BindBuffer(GL_ARRAY_BUFFER, vbo_);
    const GLsizei stride = kFloats * sizeof(float);
    gl::VertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, (void*)0);
    gl::VertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, (void*)(3 * sizeof(float)));
    gl::VertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, stride, (void*)(6 * sizeof(float)));
    for (GLuint i = 0; i < 3; i++) gl::EnableVertexAttribArray(i);
    gl::BindVertexArray(0);
}

const Target& Renderer3D::draw(Ctx& c, const Model3D& m, const View3D& v, const Draw& d) {
    Gpu3D& g = c.shared<Gpu3D>();
    // the faces to draw, as triangles of (position, texture, shade, colour, layer)
    verts_.clear();
    auto corner = [&](const View3D::Obj& o, int k, int mat) {
        const V3& p = o.p[size_t(k)];
        float shade = o.cosA.empty() ? -10.0f : o.cosA[size_t(k)];
        const Vec3& f = flat_[size_t(mat)];
        float vals[kFloats] = {float(p.x), float(p.y), float(p.z), o.s[size_t(k)], o.t[size_t(k)], shade,
                               f.x, f.y, f.z, float(layer_[size_t(mat)])};
        verts_.insert(verts_.end(), vals, vals + kFloats);
    };
    auto face = [&](size_t i, size_t k) {
        const Model3D::Face& f = m.objs[i].f[k];
        if ((f.word & 0x4000) || f.word >= layer_.size()) return;   // line3.3dm's edges are not faces
        const View3D::Obj& o = v.objs[i];
        corner(o, f.a, f.word);
        corner(o, f.b, f.word);
        corner(o, f.c, f.word);
    };
    if (d.painter) {
        for (const ListedFace& lf : faceList(m, v, d.sortMode)) face(size_t(lf.obj), size_t(lf.face));
    } else {
        for (size_t i = 0; i < m.objs.size() && i < v.objs.size(); i++) {
            if (!v.objs[i].visible) continue;
            const std::vector<V3>& p = v.objs[i].p;
            for (size_t k = 0; k < m.objs[i].f.size(); k++) {
                const Model3D::Face& f = m.objs[i].f[k];
                const V3 &A = p[size_t(f.a)], &B = p[size_t(f.b)], &C = p[size_t(f.c)];
                if (A.z <= kNear && B.z <= kNear && C.z <= kNear) continue;
                if (facing(A, B, C) <= 0) continue;
                face(i, k);
            }
        }
    }
    gl::BindVertexArray(vao_);
    gl::BindBuffer(GL_ARRAY_BUFFER, vbo_);
    size_t bytes = verts_.size() * sizeof(float);
    if (bytes > capacity_) {
        capacity_ = std::max(bytes, capacity_ * 2);
        gl::BufferData(GL_ARRAY_BUFFER, GLsizeiptr(capacity_), nullptr, GL_STREAM_DRAW);
    }
    if (bytes) gl::BufferSubData(GL_ARRAY_BUFFER, 0, GLsizeiptr(bytes), verts_.data());

    int w = c.out ? c.out->w : c.w, h = c.out ? c.out->h : c.h;
    if (g.resolved.w != w || g.resolved.h != h) g.resolved.create(w, h, true, GL_RGBA16);
    bool ms = g.bindMs(w, h);
    if (!ms) g.resolved.bind();
    setBlend(Blend::None);
    gl::ClearColor(0, 0, 0, 1);
    gl::ClearDepth(1.0);
    gl::DepthMask(GL_TRUE);
    gl::Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if (d.painter) {
        gl::Disable(GL_DEPTH_TEST);
    } else {
        gl::Enable(GL_DEPTH_TEST);
        gl::DepthFunc(GL_LESS);
    }
    gl::Enable(GL_CULL_FACE);   // front faces run counter-clockwise on the screen
    gl::CullFace(GL_BACK);
    gl::Enable(GL_MULTISAMPLE);
    Shader& sh = d.affine ? g.affine : g.faces;
    sh.use();
    const double zs = (kFar + kNear) / (kFar - kNear), zo = -2 * kFar * kNear / (kFar - kNear);
    sh.set("uProj", 256.0f / 160.0f, 256.0f / 100.0f, float(zs), float(zo));
    sh.set("uLevel", float(d.level));
    sh.set("uTex", 0);
    gl::ActiveTexture(GL_TEXTURE0);
    gl::BindTexture(GL_TEXTURE_2D_ARRAY, tex_);
    gl::DrawArrays(GL_TRIANGLES, 0, GLsizei(verts_.size() / kFloats));
    gl::BindTexture(GL_TEXTURE_2D_ARRAY, 0);
    gl::BindVertexArray(0);
    gl::Disable(GL_DEPTH_TEST);
    gl::Disable(GL_CULL_FACE);
    if (ms) {   // resolve
        gl::BindFramebuffer(GL_READ_FRAMEBUFFER, g.msFbo);
        gl::BindFramebuffer(GL_DRAW_FRAMEBUFFER, g.resolved.fbo);
        gl::BlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    }
    if (c.out) c.out->bind();
    return g.resolved;
}

// ================================================================================================= a part's scene
void Flight::init(Ctx& c, uint32_t modelName, uint32_t paletteName) {
    pal_ = c.pictures->indexed(c.exe->cstr(paletteName)).pal;   // the parts read only its palette
    std::string err;
    if (!model_.load(*c.exe, c.exe->cstr(modelName), pal_, &err)) SDL_Log("engine3d: %s", err.c_str());
    renderer_.init(c, model_, pal_);
}

const Target& Flight::draw(Ctx& c, double F, const Renderer3D::Draw& d) {
    Pose3D p = pose(model_, F);
    transform(model_, p, view_);
    return renderer_.draw(c, model_, view_, d);
}

void distort(Ctx& c, const Target& src, double amp, double p0, double p1) {
    Gpu3D& g = c.shared<Gpu3D>();
    setBlend(Blend::None);
    g.warp.use();
    g.warp.set("uSrc", 0);
    g.warp.set("uWave", float(amp), float(std::fmod(p0, 256.0)), float(std::fmod(p1, 256.0)));
    src.bindTex(0);
    drawFullscreen();
}

}  // namespace contrast
