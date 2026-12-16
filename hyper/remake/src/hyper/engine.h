// The 3D engine of Hyperventilation (Byterapers' "be" classes; hyper/re/notes-engine.md, notes-raster.md): the 3D
// Studio loader 0x40ef23, the keyframer (0x41b0c8 .. 0x41cc10), the camera 0x415128 / 0x41502c, the lights and the
// scene update 0x414148 (0x42d8e4, 0x4292c8, 0x4293e8), the particle systems (bePARTICLE_SYSTEM 0x4138c0 .. 0x413f40,
// 0x415f10) and the light flares 0x414180, drawn with OpenGL in the look of the polygon fillers 0x425d48 .. 0x444e00 and
// the sprite blit 0x425738.
//
// ---------------------------------------------------------------------------------------------------------- usage
//
//   #include "hyper/engine.h"
//   namespace eng = hyper::eng;
//
//   // init(c): the part's initialiser 0x40ef23(Q, name, 1.0); the file name is read from HYPER.exe by address
//   scene = eng::load3ds(c, c.exe->cstr(0x450410));               // throws std::runtime_error on a bad file
//
//   // render(c, r): the part's frame routine, at the part's exact (fractional) keyframe
//   double f = 1.2 * c.counter(r);                                // the frame number the part passes (scenes notes)
//   eng::View view = eng::cameraView(scene.cameras[0], f, c.overlay->zoom(c, r));   // 0x415128; [0] = scene+0xa0
//   scene.update(f);                                              // 0x414148: tracks, morphs, light positions, flashes
//   eng::Frame fr(c, view, eng::environment(scene));              // 0x4148cc: the scene's fog or distance cue
//   fr.env.lens = true;                                           // engine flag 8: the flares' lens elements
//   fr.clear(Vec3(0, 0, 0));                                      // 0x40cb24; without it the frame draws over c.out
//   fr.scene(scene);                                              // every visible mesh, as the flush 0x40de88 draws
//   fr.particles(system, physics, frac);                          // 0x414168: a ParticleSystem the part steps
//   fr.flares(scene);                                             // 0x414180: glows and lens elements
//   fr.draw();                                                    // everything above, into c.out (or draw(&target))
//
// Nothing touches OpenGL before Frame::draw(), so a part may render other frames (c.renderFrame) between the Frame's
// construction and draw(). Hooks for the special parts:
//   - Own geometry (meta1's and metamap's metaballs, fil's and blob's objects): fill an eng::Mesh (verts, faces with
//     their corner uv and material index; normals given or averageNormals()), call finish() after every change, and
//     queue it with fr.mesh(mesh, transform, &scene or nullptr, &materials). The transform is object -> world (Xform).
//   - Materials made in code (0x419470 + 0x4194e0 / 0x4194f0 / 0x419500): eng::material(c, texture, env, bump, maps,
//     shading) with the archive's file names; per-object overrides: pass another material vector to fr.mesh().
//   - A picture behind the 3D (dmoykk2, meta1, ball2 copy a photograph first): draw it into c.out and skip clear().
//   - tvfin's "feedback" material (the previous frame on its screens): render it with
//     c.renderFrame(c.previousFrame(r), target) and pass target.tex with fr.feedback(tex).
//   - Into another target: fr.draw(&target) (c.out is bound again afterwards).
//   - Light changes the parts make (hallu's particle lights: flare type 4 and multiplier x 5): edit scene.lights
//     after scene.update().
//   - Stepped state: eng::ParticleSystem is stepped by the part once per pass of the capture's main loop, with that
//     pass's dt (Ctx::frameAt), inside a TickStepper, replayed from the run's start after a backwards seek;
//     fr.particles() draws it moved on by the fraction `frac` of the next step. eng::WatcomRand is the original's
//     rand() 0x40b182 (seed [0x4557f4]): seeded per pass from the shared sequence (hyper/rand_stream.h).
//
// ---------------------------------------------------------------------------------------------- what is evaluated
//
// As the original: the loader's rules (y and z swapped, -v, the chunks it drops, materials by name, the .png fallback
// of the map names, the texture coordinates and face materials one mesh leaves to the next, the seam fix and face
// maps, the pivot subtracted after the planes, the "lock" meshes that follow the camera, hidden morph targets), the
// tracks (Kochanek-Bartels tangents without the key-spacing adjustment, the scalar tracks' position-count rule with 0
// past the key array, ease, the loop at last + 1, the rotations' Bezier of slerps with the original's control
// quaternions, the linear morph with normalised normals, scale keys ignored), the camera (look-at, roll, the FOV clamp
// at 86.4 degrees before the zoom factor, the far plane from the camera's ranges), back faces culled by the polygon's
// plane as loaded (two-sided materials drawn from both sides), the clipper's six planes with the attributes of new
// vertices taken along the edges in camera space, the drop of polygons nearer than F / 4999, the lights that reach a
// mesh (sqrt(2 x^2 + y^2) - radius < outer: the original's distance, which leaves room3's pillars unlit), the
// per-vertex light (point lights with the smooth window between the inner and outer range, Lambert with the stored
// normal, the multiplier, ambient + 2, clamp at 250, the flash lights' pulse), the distance cue per vertex, Gouraud
// shades interpolated linearly on the screen, texel * light / 256, fog towards the fog colour after the shade, the
// sphere map from the camera-space normal, the averaged texture + environment fillers and the bump-displaced
// environment, the previous frame on feedback polygons, the flares' glows and lens elements with their fixed pixel
// sizes, the point z test of their centres (geometry beyond half the far range does not hide them), the particles'
// projection and sizes, saturating additive sprites.
//
// Evaluated exactly instead of the original's shortcuts: fractional keyframes, float maths instead of the 24-bit chop,
// perspective-correct texture coordinates on every polygon (the original divides every 16 pixels and maps small
// polygons affinely), filtered texels (mipmapped, anisotropic) and the 4x upscales' detail instead of the nearest
// texel, continuous shades and fog instead of 64 steps, the GPU's z-buffer instead of 16 bits over 0 .. F, the fog by
// perspective-correct depth, MSAA edges, sprites placed and scaled at sub-pixel precision and filtered, the point z
// test at twice the original's resolution.
//
// Dropped (frame-rate or 320 x 200 artefacts, notes-engine.md 13, notes-raster.md 3.8 / 4.4): the one-frame lag of
// lights traversed after the meshes they light, the NaN refresh of an ease without "ease to" (u = 1 there), the plane
// groups' shared back-face test after a morph (every polygon is tested), the blue shade lag of the perspective
// Gouraud loops, the sprites' lost u phase, the feedback filler's late v carry, the full-screen flash of the flares
// (engine flag 0x10, off in every part).
#pragma once
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "render.h"

struct Ctx;

namespace hyper::eng {

// ------------------------------------------------------------------------------------------- vectors, matrices
// The engine's matrices: 3x3 rows and a translation, p' = r p + t (notes-engine.md 2). Engine axes: x right, y up,
// z forward (the 3DS file's y and z swapped).
struct M3 {
    float m[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    Vec3 row(int i) const { return {m[i][0], m[i][1], m[i][2]}; }
    Vec3 operator*(const Vec3& v) const;
    M3 operator*(const M3& b) const;
    M3 transposed() const;
};
struct Xform {
    M3 r;
    Vec3 t;
    Vec3 operator*(const Vec3& p) const { return r * p + t; }
    Xform operator*(const Xform& b) const;   // 0x413040: apply b first
    Xform inverse() const;                   // transpose and -R^T t (the engine's matrices are rotations)
};
struct Quat {
    float w = 1, x = 0, y = 0, z = 0;
};
Quat slerp(const Quat& a, const Quat& b, float t);   // 0x41371c (no shortest-path flip)
Quat qmul(const Quat& a, const Quat& b);              // 0x413474 (Hamilton product)
M3 qmatrix(const Quat& q);                            // 0x4135e4

// ------------------------------------------------------------------------------------------------------- tracks
// A key of any track (bePOSKEY 0x3c, the rotation key 0x48, roll / FOV 0x24, morph keys). Tangents and control
// quaternions are computed by the finaliser 0x41b0c8 when the scene is loaded.
struct Key {
    float frame = 0;
    float tension = 0, continuity = 0, bias = 0, easeTo = 0, easeFrom = 0;
    float v[4] = {0, 0, 0, 0};     // position (engine axes), quaternion (w, x, y, z), roll / FOV (radians)
    float in[4] = {0, 0, 0, 0};    // incoming tangent TS or control quaternion
    float out[4] = {0, 0, 0, 0};   // outgoing tangent TD or control quaternion
    int mesh = -1;                 // morph: the target mesh
};
struct Track {
    bool loop = false;             // 3DS track flags & 3 == 3
    std::vector<Key> keys;
    bool empty() const { return keys.empty(); }
    // The keys around a fractional frame and the eased fraction (0x41bfc0's frame handling, the search and the ease).
    // Returns false when the track holds one key (`k0`).
    bool segment(double frame, int& k0, double& u) const;
    Vec3 vec(double frame) const;      // position 0x41bfc0
    float scalar(double frame) const;  // roll 0x41c430, FOV 0x41c658
    Quat rot(double frame) const;      // 0x41c880
};
// A node's track set (0x78 bytes).
struct Tracks {
    Track pos, rot, scale, roll, fov, morph;
};

// -------------------------------------------------------------------------------------------------- scene data
struct Texture3d;   // the renderer's textures (engine_gl.cpp)

// A material (0x30 bytes, 0x419470; the 3DS chunk 0xafff, notes-engine.md 4.3).
struct Material {
    std::string name;
    Vec3 ambient{1, 1, 1};           // +4 .. +0xc: 0xa010's colour / 255 (only untextured polygons use it)
    uint8_t flags = 0;               // +0x1c: 0x20 two-sided, 0x40 face map, 0x80 "feedback" (the previous frame)
    uint8_t maps = 0;                // +0x20: 1 texture, 0x44 reflection, 0x42 bump, 0x74 specular, 0x54 shininess
                                     //   (all environment maps), 8 opacity (the transparent list), 0x80 additive
    uint8_t shading = 0;             // +0x21: 0 / 1 unlit, 3 Gouraud (0xa100 through the table 0x455ac4)
    const Texture3d* texture = nullptr;   // +0x24
    const Texture3d* bump = nullptr;      // +0x28 (0x42d208: height gradients)
    const Texture3d* env = nullptr;       // +0x2c (reflection, specular or shininess map)
    bool twoSided() const { return flags & 0x20; }
    bool feedback() const { return flags & 0x80; }
};
// A material made in code (meta1 0x40727c, metamap 0x40659c): file names as the archive has them, or "".
Material material(Ctx& c, const std::string& texture, const std::string& env, const std::string& bump, uint8_t maps,
                  uint8_t shading);

// A polygon (bePOLY 0x38).
struct Face {
    int v[3] = {0, 0, 0};        // vertex indices, in the file's order
    int material = -1;           // index into the scene's materials (or the mesh's own, Mesh::materials)
    float uv[3][2] = {};         // corner texture coordinates (0 .. 1 over the texture, beyond for repeats)
    Vec3 n;                      // plane (0x415a7c): n = normalize(-(B - A) x (C - B)), d = n . A
    float d = 0;
    int index = 0;               // the face's number in the file (the face map's odd / even)
    uint16_t flags = 0;          // the file's face flags
};

// A mesh (beMESH 0x170).
struct GpuGeometry;
struct Mesh {
    std::string name;
    bool lock = false;           // +0x78 & 4: name "lock...": follows the camera's position (sky boxes)
    bool hidden = false;         // +0x78 & 8: keyframer flags1 & 0x800 (the morph targets): not drawn
    std::vector<Vec3> verts;     // object space (after the local axes and the pivot), the geometry drawn
    std::vector<Vec3> normals;   // vertex normals: averages of the face normals (morphs: normalised)
    std::vector<Face> faces;
    std::vector<Vec3> baseVerts, baseNormals;   // +0x168: the mesh's own geometry when it has a morph track
    std::vector<Face> baseFaces;                // ... and its planes as loaded
    Xform base;                  // the loader's matrix (local axes transposed, translation = origin)
    Xform world;                 // object -> world after Scene::update
    Tracks tracks;
    bool animated = false;       // has a node (a track set)
    std::vector<Material> materials;   // a mesh made in code: its own materials (Face::material indexes these)
    float radius = 0;            // largest |vertex| (the lights' reach test 0x4292c8)
    uint64_t version = 1;        // bumped by finish(): the GPU copy follows
    mutable std::shared_ptr<GpuGeometry> gpu;
    // After changing verts / normals / faces: face planes (0x415b30), radius, and a new GPU copy.
    void finish(bool planes = true);
    // Vertex normals as the loader makes them: the sum of the faces' plane normals over their count (not unit length).
    void averageNormals();
};

// A light (beLIGHT 0xf4).
struct Light {
    std::string name;
    Vec3 base;                   // position as loaded (+0xa0 at load)
    Vec3 colour;                 // +0xb8 .. +0xc0: 0 .. 255
    float inner0 = 0, outer0 = 0;   // +0xd8, +0xdc: the ranges as loaded
    float multiplier = 1;        // +0xe0
    bool flash = false;          // +0xe4 & 2: name "flash...": the ranges pulse
    int flare = 0;               // +0xe8: 1 "glow..." / "flash...", 2 "flare...", or what a part sets (0: no flare)
    int phase = 0;               // +0xec: the flash's phase (name characters 5 and 6)
    Tracks tracks;
    // after Scene::update
    Vec3 pos;                    // +0xa0 / +0x2c: world position
    float inner = 0, outer = 0;  // +0xc8, +0xcc: ranges x the flash brightness
    float brightness = 1;        // +0xf0: the flash's half sine, 1 for other lights
};

// A camera (beCAMERA 0xc8).
struct Camera {
    std::string name;
    float farZ = 5000;           // +0xa8: the larger of the 0x4720 ranges, else 5000
    Tracks tracks;               // position, roll, FOV
    Track target;                // the target node's position track
};

// A loaded .3DS scene (beSCENE 0xf4) and its state at the frame of the last update().
struct Scene {
    std::vector<Material> materials;
    std::vector<Mesh> meshes;
    std::vector<Light> lights;
    std::vector<Camera> cameras;
    Vec3 ambient;                // +0xa4 .. +0xac: 0 .. 255
    bool fogOn = false;          // +0xc0
    Vec3 fogColour;              // +0xb4: the colour bytes / 255
    float fogNear = 0, fogFar = 0;    // +0xb8, +0xbc: densities 0 .. 1
    bool cueOn = false;          // +0xc1
    float cueNear = 0, cueFar = 0;    // +0xc4, +0xc8: dims 0 .. 1
    int kfStart = 0, kfEnd = 0;  // KFSEG
    double frame = 0;            // +0xe4

    // 0x414148's animation at a fractional keyframe: meshes (position, rotation, morph), lights (position, flash).
    void update(double frame);
    Mesh* mesh(const std::string& name);       // by exact name (vtable +0x14)
    Light* light(const std::string& name);
    Camera* camera(const std::string& name);
    int materialIndex(const std::string& name) const;   // 0x4147d4, -1 if none
};

// 0x40ef23: the .3DS file `name` from Hyper.dat (names in any case). Throws std::runtime_error on a malformed file.
// Loads the maps through the renderer (GL context current).
Scene load3ds(Ctx& c, const std::string& name, float scale = 1.0f);

// --------------------------------------------------------------------------------------------- camera and view
// What the camera update 0x415128 and activation 0x41502c give the renderer.
struct View {
    Xform toCam;                 // world -> camera (cam+0x38)
    Xform toWorld;               // camera -> world (cam+8); toCam's rows are the camera's right, up and forward axes
    Vec3 pos;                    // cam+0x2c
    float cot = 1;               // cam+0xbc: cot(fov / 2) after the clamp and the zoom factor
    float nearZ = 1.5f;          // +0xa4
    float farZ = 5000;           // +0xa8
    // Camera space -> the original's screen (pixel centres at integers, centre 159.5, 99.5).
    float screenX(const Vec3& p) const { return 159.5f + 160.0f * cot * p.x / p.z; }
    float screenY(const Vec3& p) const { return 99.5f - 160.0f * cot * p.y / p.z; }
    // 0x427020: 0 when p (camera space) is inside the view volume.
    bool inside(const Vec3& p) const;
};
// 0x415128 at a fractional keyframe; `zoom` is the factor [0x455a88] that multiplies the clamped FOV.
View cameraView(const Camera& cam, double frame, double zoom = 1.0);
// A fixed camera (metamap 0x4069bc: look-at and roll 0x4152dc, FOV 0x4153a4): FOV in degrees.
View lookAtView(Vec3 pos, Vec3 target, float rollRad, float fovDeg, float farZ, double zoom = 1.0);

// The raster state a part's start-up sets: scene_environment 0x4148cc (fog: engine flag 2 and the fog tables
// 0x40d714; distance cue: flag 0x20 and 0x40d818) and engine flag 8 (lens elements).
struct Environment {
    bool fog = false;
    Vec3 fogColour;
    float fogNear = 0, fogFar = 0;      // density at z = 0 and at z = F
    bool cue = false;
    float cueNear = 0, cueFar = 0;      // dim at z = 0 and at z = F
    bool lens = false;
    bool lighting = true;               // engine flag 1: off draws every polygon unlit (fill mode 0)
};
Environment environment(const Scene& s);

// ------------------------------------------------------------------------------------------------- particles
// rand() 0x40b182 (Watcom's LCG).
struct WatcomRand {
    uint32_t seed = 0;
    int operator()() {
        seed = seed * 0x41c64e6du + 0x3039u;
        return int((seed >> 16) & 0x7fff);
    }
};

// bePARTICLE (0x44 bytes).
struct Particle {
    Vec3 pos, vel, acc;          // +8, +0x14, +0x20
    Vec3 colour;                 // +0x2e, +0x2d, +0x2c: R, G, B bytes
    float life = 0, left = 0;    // +0x30, +0x34: refreshes at birth, refreshes left
    float mass = 1, inv = 1;     // +0x38, +0x3c
    float size = 1;              // +0x40
};
// The physics globals the parts set: gravity 0x40e328 [0x498904..], wind 0x40e348 [0x4988f8..] and its strength
// [0x4988f4] (the constructor's defaults 0 and 0.02).
struct Physics {
    Vec3 gravity;
    Vec3 wind;
    float drag = 0.02f;
};
// bePARTICLE_SYSTEM (0x110 bytes). The emitter is the part's; step() is the default step 0x413a44 (with `grow`, the
// parts' steps 0x401c24 / 0x402858 / 0x40706c that also grow the size by grow ^ dtf).
struct ParticleSystem {
    std::vector<Particle> list;  // newest first, as the original's list (+0x98)
    int max = 1000;              // +0xa0
    Vec3 pos;                    // +0x2c
    void add(const Particle& p) { list.insert(list.begin(), p); }
    int count() const { return int(list.size()); }
    // One drawn frame's step, `dt` refreshes after the previous one (dtf = dt / 70 seconds): life, gravity, the drag
    // towards the wind (once per frame, not scaled by dt), position, growth.
    void step(const Physics& ph, double dt = 1.0, double grow = 1.0);
    // The state `frac` of the way to the next step, which comes `dt` refreshes after the last (for drawing between
    // steps).
    ParticleSystem preview(const Physics& ph, double frac, double grow = 1.0, double dt = 1.0) const;
};

// ------------------------------------------------------------------------------------------------------ frame
// One frame of 3D: what the part's frame routine queues, drawn into c.out by draw().
class Frame {
public:
    Frame(Ctx& c, const View& v, const Environment& e);
    Environment env;
    // Fill the picture first (0x40cb24 with the colour 0x40d6ec set); without it the frame draws over c.out.
    void clear(Vec3 colour);
    // Every mesh of the scene that is not hidden, in its state of the last Scene::update (the traversal 0x42d8e4 and
    // the flush 0x40de88 in mode 7: z-buffered, the transparent list after the opaque one).
    void scene(const Scene& s);
    // One mesh with its transform (object -> world), lit by the lights of `lights` (nullptr: no lights) and drawn
    // with `materials` (nullptr: the scene's or the mesh's own).
    void mesh(const Mesh& m, const Xform& toWorld, const Scene* lights, const std::vector<Material>* materials = nullptr);
    // The previous frame for "feedback" materials (tvfin): a texture of the whole frame (bottom row first, as
    // Targets are).
    void feedback(GLuint tex) { feedback_ = tex; }
    // A particle system's sprites (0x415f10 per particle: projection, size, the point z test, blit mode 3 of
    // particle.png), `frac` of the way to its next step, `dt` refreshes after its last.
    void particles(const ParticleSystem& ps, const Physics& ph, double frac = 0.0, double grow = 1.0, double dt = 1.0);
    // The lights' glows and lens elements (0x414180).
    void flares(const Scene& s);
    // Draws everything queued into `target` (nullptr: c.out), then binds c.out.
    void draw(Target* target = nullptr);

    struct DrawItem {
        const Mesh* mesh;
        Xform toWorld;
        const std::vector<Material>* materials;
        std::vector<const Light*> lights;
        Vec3 ambient;
    };
    struct Sprite {               // the sprite record 0x425738 is given (notes-raster.md 4.1)
        float x, y, w, h;         // centre and size in the original's pixels
        Vec3 colour;              // bytes 0 .. 255
        int mode;                 // 3: + colour * index / 128 (glow.png, particle.png); 4: + colour where lens.png
        int texture;              // 0 glow, 1 lens, 2 particle
        float px, py, pz;         // the point z test (0x40e6a8): screen position and camera z
    };

private:
    Ctx& c_;
    View view_;
    bool clear_ = false;
    Vec3 clearColour_;
    GLuint feedback_ = 0;
    std::vector<DrawItem> items_;
    std::vector<Sprite> sprites_;
};

}  // namespace hyper::eng
