// The 3D Studio loader 0x40ef23 (hyper/re/notes-engine.md 4): the editor chunks (ambient 0x40f1f2, fog 0x40f2e4,
// distance cue 0x40f459, materials 0x40f502, named objects 0x40fa20: trimeshes 0x40fbd3 with their geometry 0x415630,
// planes 0x415a7c, texture coordinates 0x415c40 / 0x415e00 / 0x415e80, lights 0x40ff85, cameras 0x40facf) and the
// keyframer 0x410f34 (object 0x4113e1, camera 0x410fff, target 0x4111fe and light 0x4117b2 nodes; tracks 0x411b64 ..
// 0x412580; pivots 0x4116d8). Only the chunks the original reads are read, with its rules: y and z swapped, -v, the
// globals that one mesh leaves to the next (texture coordinates, face materials, local axes), names compared without
// regard to case where the original does (0x428aea), the strings it compares with read from HYPER.exe.
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

#include "demo.h"
#include "exe.h"
#include "hyper/engine.h"
#include "hyper/engine_impl.h"

namespace hyper::eng {
namespace {

// The prefixes the loader compares names with (0x428aea: case-insensitive, the prefix's length).
constexpr uint32_t kGlow = 0x451615, kFlare = 0x45161a, kFlash = 0x451620, kLock = 0x451640, kFeedback = 0x4515cc;
constexpr uint32_t kShadingTable = 0x455ac4;   // 0xa100's value % 5 -> material +0x21 (dwords)

bool startsWith(const std::string& s, const std::string& prefix) {
    if (s.size() < prefix.size()) return false;
    for (size_t i = 0; i < prefix.size(); i++) {
        char a = s[i], b = prefix[i];
        if (a >= 'A' && a <= 'Z') a = char(a + 32);
        if (b >= 'A' && b <= 'Z') b = char(b + 32);
        if (a != b) return false;
    }
    return true;
}

struct Reader {
    std::span<const uint8_t> d;
    void need(size_t o, size_t n) const {
        if (o + n > d.size()) throw std::runtime_error("3ds: read past the end");
    }
    uint16_t u16(size_t o) const { need(o, 2); return uint16_t(d[o] | d[o + 1] << 8); }
    int16_t s16(size_t o) const { return int16_t(u16(o)); }
    uint32_t u32(size_t o) const { need(o, 4); return uint32_t(d[o] | d[o + 1] << 8 | d[o + 2] << 16 | uint32_t(d[o + 3]) << 24); }
    float f32(size_t o) const { uint32_t v = u32(o); float f; std::memcpy(&f, &v, 4); return f; }
    std::string cstr(size_t o, size_t* next) const {
        size_t e = o;
        while (e < d.size() && d[e]) e++;
        if (next) *next = std::min(e + 1, d.size());
        return std::string(reinterpret_cast<const char*>(d.data() + o), e - o);
    }
    // the chunks in [a, b): id, data start, end
    template <class F> void chunks(size_t a, size_t b, F&& f) const {
        size_t o = a;
        while (o + 6 <= b) {
            uint16_t id = u16(o);
            uint32_t len = u32(o + 2);
            if (len < 6 || o + len > b) return;
            f(id, o + 6, o + len);
            o += len;
        }
    }
};

struct Loader {
    Ctx& c;
    Reader r;
    float scale;
    Scene s;
    // globals that persist from one mesh to the next in the original
    std::vector<float> gu = std::vector<float>(16384, 0.0f), gv = std::vector<float>(16384, 0.0f);   // 0x4fe8e0, 0x50e8e0
    std::vector<int> faceMat = std::vector<int>(8096, -1);   // 0x53e2e0
    M3 axes = zeroM3();                                       // 0x4ce8a8
    Vec3 origin;                                              // 0x4ce8cc
    std::string glow, flare, flash, lock, feedback;

    static M3 zeroM3() {
        M3 m;
        for (auto& row : m.m)
            for (float& v : row) v = 0;
        return m;
    }

    Loader(Ctx& c_, std::span<const uint8_t> d, float sc) : c(c_), r{d}, scale(sc) {
        glow = c.exe->cstr(kGlow);
        flare = c.exe->cstr(kFlare);
        flash = c.exe->cstr(kFlash);
        lock = c.exe->cstr(kLock);
        feedback = c.exe->cstr(kFeedback);
    }

    Vec3 colourChunk(size_t a, size_t b) const {   // sub-chunk 0x10: float r, g, b
        Vec3 col;
        r.chunks(a, b, [&](uint16_t id, size_t p, size_t) {
            if (id == 0x10) col = {r.f32(p), r.f32(p + 4), r.f32(p + 8)};
        });
        return col;
    }

    // ------------------------------------------------------------------------------------------- editor
    void editor(size_t a, size_t b) {
        r.chunks(a, b, [&](uint16_t id, size_t p, size_t e) {
            switch (id) {
                case 0x2100: s.ambient = colourChunk(p, e) * 255.0f; break;
                case 0x2200: {   // near plane, near density, far plane, far density; the planes are dropped
                    s.fogNear = r.f32(p + 4) / 100.0f;
                    s.fogFar = r.f32(p + 12) / 100.0f;
                    Vec3 col = colourChunk(p + 16, e);
                    s.fogColour = Vec3(std::trunc(col.x * 255.9f), std::trunc(col.y * 255.9f),
                                       std::trunc(col.z * 255.9f)) * (1.0f / 255.0f);
                    break;
                }
                case 0x2201: s.fogOn = true; break;
                case 0x2300:
                    s.cueNear = r.f32(p + 4) / 100.0f;
                    s.cueFar = r.f32(p + 12) / 100.0f;
                    break;
                case 0x2301: s.cueOn = true; break;
                case 0x4000: object(p, e); break;
                case 0xafff: material(p, e); break;
                default: break;
            }
        });
    }

    std::string mapFile(size_t a, size_t b) const {
        std::string f;
        r.chunks(a, b, [&](uint16_t id, size_t p, size_t) {
            if (id == 0xa300) f = r.cstr(p, nullptr);
        });
        return f;
    }

    void material(size_t a, size_t b) {
        Material m;
        r.chunks(a, b, [&](uint16_t id, size_t p, size_t e) {
            switch (id) {
                case 0xa000:
                    m.name = r.cstr(p, nullptr);
                    std::replace(m.name.begin(), m.name.end(), ' ', '_');
                    if (startsWith(m.name, feedback)) m.flags |= 0x88;
                    break;
                case 0xa010:
                    r.chunks(p, e, [&](uint16_t id2, size_t q, size_t) {
                        if (id2 == 0x11) m.ambient = Vec3(r.d[q], r.d[q + 1], r.d[q + 2]) * (1.0f / 255.0f);
                    });
                    break;
                case 0xa081: m.flags |= 0x20; break;
                case 0xa083: m.maps |= 0x80; break;
                case 0xa088: m.flags |= 0x40; break;
                case 0xa100: {
                    int v = r.s16(p) % 5;
                    if (v < 0) v += 5;
                    m.shading |= c.exe->u8(kShadingTable + 4 * uint32_t(v));
                    break;
                }
                case 0xa200: m.texture = loadTexture(c, mapFile(p, e)); m.maps |= 1; break;
                case 0xa204: m.env = loadTexture(c, mapFile(p, e)); m.maps |= 0x74; break;
                case 0xa210: m.maps |= 8; break;
                case 0xa220: m.env = loadTexture(c, mapFile(p, e)); m.maps |= 0x44; break;
                case 0xa230: m.bump = loadBumpMap(c, mapFile(p, e)); m.maps |= 0x42; break;
                case 0xa33c: m.env = loadTexture(c, mapFile(p, e)); m.maps |= 0x54; break;
                default: break;
            }
        });
        s.materials.push_back(std::move(m));
    }

    void object(size_t a, size_t b) {
        size_t p;
        std::string name = r.cstr(a, &p);
        r.chunks(p, b, [&](uint16_t id, size_t q, size_t e) {
            if (id == 0x4100) trimesh(name, q, e);
            else if (id == 0x4600) light(name, q, e);
            else if (id == 0x4700) camera(name, q, e);
        });
    }

    void camera(const std::string& name, size_t a, size_t b) {
        Camera cam;   // the eight floats (position, target, roll, lens) are dropped: the tracks drive the camera
        cam.name = name;
        r.chunks(a + 32, b, [&](uint16_t id, size_t p, size_t) {
            if (id == 0x4720) cam.farZ = std::max(r.f32(p), r.f32(p + 4));
        });
        s.cameras.push_back(std::move(cam));
    }

    void light(const std::string& name, size_t a, size_t b) {
        Light L;
        L.name = name;
        L.base = Vec3(r.f32(a), r.f32(a + 8), r.f32(a + 4));
        L.pos = L.base;
        r.chunks(a + 12, b, [&](uint16_t id, size_t p, size_t) {
            switch (id) {
                case 0x10: L.colour = Vec3(r.f32(p), r.f32(p + 4), r.f32(p + 8)) * 255.0f; break;
                case 0x4659: L.inner0 = r.f32(p); break;
                case 0x465a: L.outer0 = r.f32(p); break;
                case 0x465b: L.multiplier = r.f32(p); break;
                default: break;
            }
        });
        if (startsWith(name, glow)) L.flare = 1;
        if (startsWith(name, flare)) L.flare = 2;
        if (startsWith(name, flash)) {
            L.flare = 1;
            L.flash = true;
            L.phase = name.size() >= 7 ? (uint8_t(name[5]) - '0') * 10 + (uint8_t(name[6]) - '0') : 0;
        }
        L.inner = L.inner0;
        L.outer = L.outer0;
        s.lights.push_back(std::move(L));
    }

    void trimesh(const std::string& name, size_t a, size_t b) {
        std::vector<Vec3> v;
        struct F { uint16_t a, b, c, flags; };
        std::vector<F> faces;
        r.chunks(a, b, [&](uint16_t id, size_t p, size_t e) {
            switch (id) {
                case 0x4110: {   // engine (x, y, z) = file (x, z, y)
                    int n = r.u16(p);
                    v.resize(size_t(n));
                    for (int i = 0; i < n; i++) {
                        size_t q = p + 2 + 12 * size_t(i);
                        v[size_t(i)] = Vec3(r.f32(q), r.f32(q + 8), r.f32(q + 4)) * scale;
                    }
                    break;
                }
                case 0x4120: {
                    int n = r.u16(p);
                    if (n > 8096) throw std::runtime_error("3ds: too many faces in " + name);
                    faces.resize(size_t(n));
                    for (int i = 0; i < n; i++) {
                        size_t q = p + 2 + 8 * size_t(i);
                        faces[size_t(i)] = {r.u16(q), r.u16(q + 2), r.u16(q + 4), r.u16(q + 6)};
                    }
                    r.chunks(p + 2 + 8 * size_t(n), e, [&](uint16_t id2, size_t q, size_t) {
                        if (id2 != 0x4130) return;
                        size_t q2;
                        int mat = s.materialIndex(r.cstr(q, &q2));
                        int count = r.u16(q2);
                        for (int k = 0; k < count; k++) {
                            int f = r.u16(q2 + 2 + 2 * size_t(k));
                            if (f < int(faceMat.size())) faceMat[size_t(f)] = mat;
                        }
                    });
                    break;
                }
                case 0x4140: {
                    int n = std::min<int>(r.u16(p), 16384);
                    for (int i = 0; i < n; i++) {
                        gu[size_t(i)] = r.f32(p + 2 + 8 * size_t(i));
                        gv[size_t(i)] = -r.f32(p + 6 + 8 * size_t(i));
                    }
                    break;
                }
                case 0x4160: {   // rows: the axes X, file Z, file Y, each with y and z swapped and normalised
                    auto axis = [&](int k) {
                        size_t q = p + 12 * size_t(k);
                        return Vec3(r.f32(q), r.f32(q + 8), r.f32(q + 4)).norm();
                    };
                    Vec3 X = axis(0), Y = axis(1), Z = axis(2);
                    const Vec3 rows[3] = {X, Z, Y};
                    for (int i = 0; i < 3; i++) {
                        axes.m[i][0] = rows[i].x;
                        axes.m[i][1] = rows[i].y;
                        axes.m[i][2] = rows[i].z;
                    }
                    origin = Vec3(r.f32(p + 36), r.f32(p + 44), r.f32(p + 40));
                    break;
                }
                default: break;
            }
        });
        if (faces.empty()) throw std::runtime_error("3ds: " + name + " has no polygons");
        if (v.empty()) throw std::runtime_error("3ds: " + name + " has no vertices");
        buildMesh(name, v, faces);
    }

    template <class FaceList>
    void buildMesh(const std::string& name, const std::vector<Vec3>& v, const FaceList& faces) {
        Mesh m;
        m.name = name;
        m.lock = startsWith(name, lock);
        m.verts.resize(v.size());
        for (size_t i = 0; i < v.size(); i++) m.verts[i] = axes * (v[i] - origin);
        m.base = {axes.transposed(), origin};
        m.world = m.base;
        m.faces.reserve(faces.size());
        for (size_t f = 0; f < faces.size(); f++) {
            Face F;
            F.v[0] = faces[f].a;
            F.v[1] = faces[f].b;
            F.v[2] = faces[f].c;
            if (F.v[0] >= int(v.size()) || F.v[1] >= int(v.size()) || F.v[2] >= int(v.size())) continue;
            F.flags = faces[f].flags;
            F.index = int(f);
            F.material = faceMat[f];
            plane(m.verts, F);
            for (int k = 0; k < 3; k++) {
                size_t vi = size_t(F.v[k]);
                F.uv[k][0] = vi < gu.size() ? gu[vi] : 0.0f;
                F.uv[k][1] = vi < gv.size() ? gv[vi] : 0.0f;
            }
            const Material* mat = F.material >= 0 ? &s.materials[size_t(F.material)] : nullptr;
            if (mat && mat->feedback()) foldFeedback(F);
            else seamFix(F);
            if (mat && (mat->flags & 0x40)) faceMap(F);
            m.faces.push_back(F);
        }
        m.averageNormals();
        m.finish(false);
        s.meshes.push_back(std::move(m));
    }

    // 0x415a7c: n = normalize(-(e1 x e2)), e1 = B - A, e2 = C - B; d = n . A
    static void plane(const std::vector<Vec3>& v, Face& F) {
        Vec3 A = v[size_t(F.v[0])], B = v[size_t(F.v[1])], C = v[size_t(F.v[2])];
        Vec3 n = ((B - A).cross(C - B)) * -1.0f;
        F.n = n.norm();
        F.d = F.n.dot(A);
    }
    // 0x415c40: a face across the wrap seam of a cylindrical or spherical mapping
    static void seamFix(Face& F) {
        for (int k = 0; k < 2; k++) {
            float lo = std::min({F.uv[0][k], F.uv[1][k], F.uv[2][k]});
            float hi = std::max({F.uv[0][k], F.uv[1][k], F.uv[2][k]});
            if (hi - lo > 1.2f) {
                float add = std::ceil(hi - lo);
                for (auto& c : F.uv)
                    if (std::fabs(c[k]) <= 0.001f) c[k] += add;
            }
        }
    }
    // 0x415e00: "feedback" polygons use |u|, |v| folded into 0 .. 1.01
    static void foldFeedback(Face& F) {
        for (auto& c : F.uv)
            for (float& x : c) {
                x = std::fabs(x);
                if (x > 1.01f) x -= std::floor(x);
            }
    }
    // 0x415e80: face-mapped materials
    static void faceMap(Face& F) {
        static const float odd3[3][2] = {{1, 0}, {0, 1}, {1, 1}}, odd[3][2] = {{1, 1}, {1, 0}, {0, 1}},
                           even[3][2] = {{1, 0}, {0, 0}, {0, 1}};
        const float(*t)[2] = (F.index & 1) ? ((F.flags & 7) == 3 ? odd3 : odd) : even;
        for (int k = 0; k < 3; k++) {
            F.uv[k][0] = t[k][0];
            F.uv[k][1] = t[k][1];
        }
    }

    // ---------------------------------------------------------------------------------------- keyframer
    void keyframer(size_t a, size_t b) {
        r.chunks(a, b, [&](uint16_t id, size_t p, size_t e) {
            switch (id) {
                case 0xb008: s.kfStart = int(r.u32(p)); s.kfEnd = int(r.u32(p + 4)); break;
                case 0xb002: objectNode(p, e); break;
                case 0xb003: cameraNode(p, e, false); break;
                case 0xb004: cameraNode(p, e, true); break;
                case 0xb005:
                case 0xb007: lightNode(p, e); break;
                default: break;   // 0xb001 ambient (no effect), 0xb006 light target
            }
        });
    }

    std::string nodeName(size_t a, size_t b, uint16_t* flags1) const {
        std::string n;
        r.chunks(a, b, [&](uint16_t id, size_t p, size_t) {
            if (id != 0xb010) return;
            size_t q;
            n = r.cstr(p, &q);
            if (flags1) *flags1 = r.u16(q);
        });
        return n;
    }

    // A track chunk (0x411b64 ..): flags, 8 unused bytes, key count; per key frame, spline flags, the TCB / ease
    // floats the flags announce, then the value.
    enum class Kind { Pos, Rot, Scale, Scalar, Morph };
    Track readTrack(size_t a, size_t b, Kind kind) const {
        Track t;
        t.loop = (r.u16(a) & 3) == 3;
        uint32_t n = r.u32(a + 10);
        size_t p = a + 14;
        for (uint32_t i = 0; i < n && p < b; i++) {
            Key k;
            k.frame = float(r.u32(p));
            uint16_t sf = r.u16(p + 4);
            p += 6;
            float* tcb[5] = {&k.tension, &k.continuity, &k.bias, &k.easeTo, &k.easeFrom};
            for (int bit = 0; bit < 5; bit++)
                if (sf & (1 << bit)) {
                    *tcb[bit] = r.f32(p);
                    p += 4;
                }
            switch (kind) {
                case Kind::Pos: k.v[0] = r.f32(p); k.v[1] = r.f32(p + 8); k.v[2] = r.f32(p + 4); p += 12; break;
                case Kind::Scale: k.v[0] = r.f32(p); k.v[1] = r.f32(p + 4); k.v[2] = r.f32(p + 8); p += 12; break;
                case Kind::Rot: {   // 0x413438 from (angle, axis), then y and z swapped (0x41b0c8)
                    float h = r.f32(p) * 0.5f;
                    float sn = std::sin(h);
                    k.v[0] = std::cos(h);
                    k.v[1] = r.f32(p + 4) * sn;
                    k.v[2] = r.f32(p + 12) * sn;
                    k.v[3] = r.f32(p + 8) * sn;
                    p += 16;
                    break;
                }
                case Kind::Scalar: k.v[0] = r.f32(p) * 0.0174532925f; p += 4; break;
                case Kind::Morph: {
                    std::string target = r.cstr(p, &p);
                    for (size_t m = 0; m < s.meshes.size(); m++)
                        if (s.meshes[m].name == target) k.mesh = int(m);
                    if (k.mesh < 0) throw std::runtime_error("3ds: morph target " + target + " not found");
                    break;
                }
            }
            t.keys.push_back(k);
        }
        return t;
    }

    void objectNode(size_t a, size_t b) {
        uint16_t flags1 = 0;
        Mesh* m = s.mesh(nodeName(a, b, &flags1));
        if (!m) return;   // dummy objects
        if (flags1 & 0x800) m->hidden = true;
        m->animated = true;
        r.chunks(a, b, [&](uint16_t id, size_t p, size_t e) {
            switch (id) {
                case 0xb013: {   // the pivot (x, z, y) is subtracted from the geometry (the planes are kept)
                    Vec3 pv(r.f32(p), r.f32(p + 8), r.f32(p + 4));
                    for (Vec3& v : m->verts) v = v - pv;
                    for (Vec3& v : m->baseVerts) v = v - pv;
                    break;
                }
                case 0xb020: m->tracks.pos = readTrack(p, e, Kind::Pos); break;
                case 0xb021: m->tracks.rot = readTrack(p, e, Kind::Rot); break;
                case 0xb022: m->tracks.scale = readTrack(p, e, Kind::Scale); break;
                case 0xb024: m->tracks.roll = readTrack(p, e, Kind::Scalar); break;
                case 0xb026:
                    m->tracks.morph = readTrack(p, e, Kind::Morph);
                    if (m->baseVerts.empty()) {   // 0x415824: the mesh's own geometry is kept
                        m->baseVerts = m->verts;
                        m->baseNormals = m->normals;
                        m->baseFaces = m->faces;
                    }
                    break;
                default: break;
            }
        });
        finishTracks(m->tracks);
        m->finish(false);
    }

    void cameraNode(size_t a, size_t b, bool target) {
        Camera* cam = s.camera(nodeName(a, b, nullptr));
        if (!cam) return;
        Tracks t;
        r.chunks(a, b, [&](uint16_t id, size_t p, size_t e) {
            switch (id) {
                case 0xb020: t.pos = readTrack(p, e, Kind::Pos); break;
                case 0xb021: t.rot = readTrack(p, e, Kind::Rot); break;
                case 0xb023: t.fov = readTrack(p, e, Kind::Scalar); break;
                case 0xb024: t.roll = readTrack(p, e, Kind::Scalar); break;
                default: break;
            }
        });
        finishTracks(t);
        if (target) cam->target = std::move(t.pos);
        else cam->tracks = std::move(t);
    }

    void lightNode(size_t a, size_t b) {
        Light* L = s.light(nodeName(a, b, nullptr));
        if (!L) return;
        r.chunks(a, b, [&](uint16_t id, size_t p, size_t e) {
            if (id == 0xb020) L->tracks.pos = readTrack(p, e, Kind::Pos);
        });
        finishTracks(L->tracks);
    }

    void run() {
        if (r.d.size() < 6 || r.u16(0) != 0x4d4d) throw std::runtime_error("3ds: not a 3DS file");
        r.chunks(0, r.d.size(), [&](uint16_t id, size_t p, size_t e) {
            if (id != 0x4d4d) return;
            r.chunks(p, e, [&](uint16_t id2, size_t q, size_t e2) {
                if (id2 == 0x3d3d) editor(q, e2);
                else if (id2 == 0xb000) keyframer(q, e2);
            });
        });
    }
};

}  // namespace

Scene load3ds(Ctx& c, const std::string& name, float scale) {
    Loader L(c, c.exe->file(name), scale);
    L.run();
    L.s.update(0);
    return std::move(L.s);
}

}  // namespace hyper::eng
