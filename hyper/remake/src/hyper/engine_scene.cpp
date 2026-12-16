// The engine's scene state (hyper/re/notes-engine.md 6.6, 7, 8.1, 11): the animation of meshes 0x4299bc (position,
// rotation, the morph 0x41cc10 / 0x429a38) and lights 0x428e50 (position and the flash lights' pulse), the planes
// 0x415b30, the camera update 0x415128 with the look-at and roll 0x4152dc and the view matrix 0x415430, the clip code
// 0x427020, the environment 0x4148cc and materials made in code 0x419470.
#include <algorithm>
#include <cmath>

#include "demo.h"
#include "hyper/engine.h"
#include "hyper/engine_impl.h"

namespace hyper::eng {

void Mesh::finish(bool planes) {
    if (planes) {
        for (Face& f : faces) {
            Vec3 A = verts[size_t(f.v[0])], B = verts[size_t(f.v[1])], C = verts[size_t(f.v[2])];
            f.n = (((B - A).cross(C - B)) * -1.0f).norm();
            f.d = f.n.dot(A);
        }
    }
    radius = 0;
    for (const Vec3& v : verts) radius = std::max(radius, v.len());
    version++;
}

// The loader's vertex normals (0x40ef23 after 0x415a7c): the faces' plane normals summed and divided by their count.
void Mesh::averageNormals() {
    std::vector<Vec3> sum(verts.size());
    std::vector<int> count(verts.size(), 0);
    for (Face& f : faces) {
        Vec3 A = verts[size_t(f.v[0])], B = verts[size_t(f.v[1])], C = verts[size_t(f.v[2])];
        f.n = (((B - A).cross(C - B)) * -1.0f).norm();
        f.d = f.n.dot(A);
        for (int k = 0; k < 3; k++) {
            sum[size_t(f.v[k])] = sum[size_t(f.v[k])] + f.n;
            count[size_t(f.v[k])]++;
        }
    }
    normals.resize(verts.size());
    for (size_t i = 0; i < verts.size(); i++) normals[i] = count[i] ? sum[i] * (1.0f / float(count[i])) : Vec3();
}

// 0x429a38: the blend of two targets' own geometry (their +0x168 if they have one, else what they draw).
static void morphBlend(Mesh& m, const Mesh& A, const Mesh& B, float u) {
    const std::vector<Vec3>& av = A.baseVerts.empty() ? A.verts : A.baseVerts;
    const std::vector<Vec3>& an = A.baseNormals.empty() ? A.normals : A.baseNormals;
    const std::vector<Vec3>& bv = B.baseVerts.empty() ? B.verts : B.baseVerts;
    const std::vector<Vec3>& bn = B.baseNormals.empty() ? B.normals : B.baseNormals;
    size_t n = std::min({m.verts.size(), av.size(), bv.size()});
    for (size_t i = 0; i < n; i++) {
        m.verts[i] = av[i] + (bv[i] - av[i]) * u;
        m.normals[i] = (an[i] + (bn[i] - an[i]) * u).norm();
    }
    m.finish(true);
}

static void morph(Scene& s, Mesh& m, double frame) {
    const Track& t = m.tracks.morph;
    int k;
    double u;
    if (t.segment(frame, k, u)) {
        morphBlend(m, s.meshes[size_t(t.keys[size_t(k)].mesh)], s.meshes[size_t(t.keys[size_t(k + 1)].mesh)],
                   float(u));
        return;
    }
    int n = int(t.keys.size());
    if (n > 1 && k == n - 1) {   // held after the last key: the last target
        const Mesh& last = s.meshes[size_t(t.keys[size_t(k)].mesh)];
        morphBlend(m, last, last, 0.0f);
        return;
    }
    // frame 0 (or a single key): the mesh's own geometry and its planes as loaded
    m.verts = m.baseVerts;
    m.normals = m.baseNormals;
    m.faces = m.baseFaces;
    m.finish(false);
}

void Scene::update(double f) {
    frame = f;
    for (Mesh& m : meshes) {
        if (m.hidden || !m.animated) continue;
        m.world = m.base;
        if (!m.tracks.pos.empty()) m.world.t = m.tracks.pos.vec(f);
        if (!m.tracks.rot.empty()) m.world.r = qmatrix(m.tracks.rot.rot(f));
        if (!m.tracks.morph.empty()) morph(*this, m, f);
    }
    for (Light& L : lights) {
        L.pos = L.tracks.pos.empty() ? L.base : L.tracks.pos.vec(f);
        L.brightness = 1;
        if (L.flash) {   // 0x428e50: a half sine over 50 frames, then 50 dark, from the phase in the name
            double p = std::fmod(double(L.phase) + f, 100.0);
            if (p < 0) p += 100.0;
            L.brightness = p <= 50.0 ? float(std::sin(p * 0.0628318531)) : 0.0f;
        }
        L.inner = L.inner0 * L.brightness;
        L.outer = L.outer0 * L.brightness;
    }
}

Mesh* Scene::mesh(const std::string& name) {
    for (Mesh& m : meshes)
        if (m.name == name) return &m;
    return nullptr;
}

Light* Scene::light(const std::string& name) {
    for (Light& l : lights)
        if (l.name == name) return &l;
    return nullptr;
}

Camera* Scene::camera(const std::string& name) {
    for (Camera& c : cameras)
        if (c.name == name) return &c;
    return nullptr;
}

int Scene::materialIndex(const std::string& name) const {
    for (size_t i = 0; i < materials.size(); i++)
        if (materials[i].name == name) return int(i);
    return -1;
}

// ------------------------------------------------------------------------------------------------------ camera
// 0x413244 and the roll of 0x4152dc: rows right, up, forward; roll by -roll.
static M3 lookAt(Vec3 pos, Vec3 target, float roll) {
    Vec3 f = (target - pos).norm();
    float h = 1.0f / std::sqrt(f.x * f.x + f.z * f.z);
    Vec3 r0(f.z * h, 0, -f.x * h);
    Vec3 r1(-f.x * h * f.y, (f.x * f.x + f.z * f.z) * h, -f.z * h * f.y);
    float th = -roll, c = std::cos(th), s = std::sin(th);
    Vec3 a = r0 * c + r1 * s, b = r1 * c - r0 * s;
    M3 m;
    const Vec3 rows[3] = {a, b, f};
    for (int i = 0; i < 3; i++) {
        m.m[i][0] = rows[i].x;
        m.m[i][1] = rows[i].y;
        m.m[i][2] = rows[i].z;
    }
    return m;
}

static View makeView(Vec3 pos, Vec3 target, float roll, float fov, float farZ, double zoom) {
    View v;
    M3 r = lookAt(pos, target, roll);
    v.toCam = {r, (r * pos) * -1.0f};
    v.toWorld = {r.transposed(), pos};
    v.pos = pos;
    if (fov >= 1.50796447f) fov = 1.50796447f;   // 86.4 degrees, before the zoom factor
    v.cot = float(1.0 / std::tan(double(fov) * zoom / 2.0));
    v.farZ = farZ;
    return v;
}

View cameraView(const Camera& cam, double frame, double zoom) {
    Vec3 pos = cam.tracks.pos.vec(frame);
    Vec3 target = cam.target.empty() ? pos + Vec3(0, 0, 1) : cam.target.vec(frame);
    float fov = cam.tracks.fov.empty() ? 0.785398163f : cam.tracks.fov.scalar(frame);
    return makeView(pos, target, cam.tracks.roll.scalar(frame), fov, cam.farZ, zoom);
}

View lookAtView(Vec3 pos, Vec3 target, float rollRad, float fovDeg, float farZ, double zoom) {
    return makeView(pos, target, rollRad, fovDeg * 0.0174532925f, farZ, zoom);
}

bool View::inside(const Vec3& p) const {
    if (p.z < nearZ || p.z > farZ) return false;
    float x = p.x * cot, y = p.y * 1.6f * cot;
    return !(x > p.z || x < -p.z || y > p.z || y < -p.z);
}

Environment environment(const Scene& s) {
    Environment e;
    if (s.fogOn) {
        e.fog = true;
        e.fogColour = s.fogColour;
        e.fogNear = s.fogNear;
        e.fogFar = s.fogFar;
    } else if (s.cueOn) {
        e.cue = true;
        e.cueNear = s.cueNear;
        e.cueFar = s.cueFar;
    }
    return e;
}

Material material(Ctx& c, const std::string& texture, const std::string& env, const std::string& bump, uint8_t maps,
                  uint8_t shading) {
    Material m;
    if (!texture.empty()) m.texture = loadTexture(c, texture);
    if (!env.empty()) m.env = loadTexture(c, env);
    if (!bump.empty()) m.bump = loadBumpMap(c, bump);
    m.maps = maps;
    m.shading = shading;
    return m;
}

}  // namespace hyper::eng
