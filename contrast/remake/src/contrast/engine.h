// Contrast's 3D engine (contrast/re/notes-engine.md), the core library of the 3D parts 3, 5, 7, 8 and 9: the .3dm
// loader 0x133b0 (with the bounding sphere 0x15580, the face and vertex normals 0x15760 / 0x15a10, the flat colours of
// 0x10e40 and the hierarchy 0x15470 / 0x15490), the camera 0x147d0, the object keys 0x14aa0, the hierarchy walk
// 0x154d0 / 0x15520, the transform 0x14de0 (the bounding sphere cull 0x15690, light, environment map, shade), the
// face list 0x13c40 with its sort 0x13210 / 0x132dc, the drawing 0x14164 with its three rasterizers 0x1716f
// (texture), 0x17855 (texture through the .cpl shade table) and 0x180d0 (flat), and the screen distortion 0x100b5 of
// parts 3 and 5.
//
// Evaluated exactly instead of the original's shortcuts (notes-engine.md sections 0, 7, 8, 9):
//  - float matrices from the keys, interpolated by the fraction of a frame (positions and the camera linearly, the
//    camera's roll the short way round, rotations as normalised quaternions), instead of whole frames, 1.15 matrices
//    and 4096-step trig tables;
//  - float vertices projected with the original's numbers (screen x = 160 + 256 x / z, y = 100 - 256 y' / z with
//    y' = 512/596 y, i.e. 219.92 y / z), drawn with subpixel precision, 4x MSAA and a near plane at z = 16 instead of
//    whole pixels and the clamp of z at 64 (the faces that cross the camera plane are not drawn stretched); column 319
//    is drawn;
//  - textures read perspective-correct and filtered in colour (each texel's palette colour, bilinear with mipmaps; by
//    default their 4x upscales, art/tex_<name>.jpg, which keep every texel where it is),
//    with texel centres where the original's walkers start (u + 1/2 at a vertex); Draw::affine maps them linearly
//    in screen space as the original does, which shows other texels on large faces near the camera;
//  - the Gouraud shade continuous: brightness clamp(32 cos a + 18, 2, 33) / 34 of the texel's colour, cos a
//    interpolated across the face (the .cpl table rounds this to 32 rows and the nearest palette entry; the table is
//    not used);
//  - the environment map's coordinates 127 + 128 n.x, 127 + 128 n.y' from float vertex normals (normalised sums of
//    the faces' unit normals);
//  - visibility by a depth buffer instead of the painter's sort (Draw::painter keeps the original's order);
//  - the distortion per output pixel in float (sin instead of the 256-entry table, no 2 x 2 blocks, no floor of the
//    offsets), read filtered.
//
// Use (a part, Scene::init and render; parts 3, 5, 8, 9):
//   contrast::Flight flight;  flight.init(c, modelNameAddr, paletteNameAddr);      // the .3dm and the part's GIF
//   const Target& img = flight.draw(c, F, {level});                                 // anti-aliased, faded picture
//   c.out->bind(); c.drawTarget(img);  or  contrast::distort(c, img, amp, p0, p1);
// Lower level (part 7): Model3D::load, pose(model, F), transform(model, pose, view), faceList(model, view, mode).
#pragma once
#include <cmath>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "contrast/images.h"
#include "render.h"

class ContrastExe;
struct Ctx;

namespace contrast {

// ------------------------------------------------------------------------------------------------- small maths
struct V3 {
    double x = 0, y = 0, z = 0;
    V3() = default;
    V3(double a, double b, double c) : x(a), y(b), z(c) {}
    V3 operator+(const V3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    V3 operator-(const V3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    V3 operator*(double s) const { return {x * s, y * s, z * s}; }
    double dot(const V3& o) const { return x * o.x + y * o.y + z * o.z; }
    V3 cross(const V3& o) const { return {y * o.z - z * o.y, z * o.x - x * o.z, x * o.y - y * o.x}; }
    double len() const { return std::sqrt(dot(*this)); }
    V3 norm() const { double l = len(); return l > 0 ? *this * (1 / l) : *this; }
};

// A 3 x 4 matrix as the engine keeps them (rows 0..2 of its 4 x 4 matrices): rotation in columns 0..2, translation in
// column 3.
struct M34 {
    double m[3][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}};
    M34 operator*(const M34& b) const;                 // 0x14c7c
    V3 apply(const V3& p) const;                       // rotation and translation
    V3 rotate(const V3& v) const;                      // rotation only
    V3 rotateT(const V3& v) const;                     // the transposed rotation
};

// ------------------------------------------------------------------------------------------------- the .3dm scene
class Model3D {
public:
    struct Material {               // 36-byte record: name, texture GIF, type, colour
        std::string name, texture;  // texture: a CONTRAST.BIN name ("" = flat)
        uint8_t type = 0;           // & 3 == 2: Gouraud through the .cpl; & 0x80: environment map
        uint8_t rgb[3] = {0, 0, 0};
        int flat = 0;               // the palette entry nearest to rgb (0x10e40): the colour of flat faces
        bool shaded() const { return (type & 3) == 2; }
        bool env() const { return (type & 0x80) != 0; }
    };
    struct Face {
        int a = 0, b = 0, c = 0;    // vertex indices
        uint16_t word = 0;          // material index, or 0x4000 + edge flags 4 (a-b), 2 (c-b), 1 (a-c) (line3.3dm)
    };
    struct Object {
        int id = 0, parentId = -1;
        int parent = -1;            // index of the parent object (-1: none)
        std::vector<V3> v;          // vertices, object space (the file's (x, z, y) as (x, y, z): y up)
        std::vector<V3> n;          // unit vertex normals: the normalised sum of the unit face normals
        std::vector<double> u, t;   // texture coordinates (texels of the 256 x 256 texture; 0 without)
        std::vector<Face> f;
        std::vector<V3> pos;        // position keys (relative to the parent), one per animation frame
        std::vector<double> rot;    // rotation keys, 4 per frame: unit quaternions w, x, y, z
        V3 centre;                  // bounding sphere (0x15580)
        double radius = 0;
        bool shade = false, env = false;   // the first face's material decides for the object (0x14de0)
    };
    struct CamKey {
        V3 pos, tgt;
        int roll = 0;               // 4096 per turn
    };

    // Reads a .3dm (format notes-engine.md section 2) with the part's palette (8-bit, for the flat colours). The magic
    // "3DM!" is compared with the 4 bytes the loader compares (0x3a380 in CONTRAST.EXE).
    bool load(const ContrastExe& exe, const std::string& name, const Pal8& pal, std::string* err);

    std::vector<CamKey> cam;
    std::vector<Object> objs;
    std::vector<Material> mats;
    int vertexCount = 0, faceCount = 0;
};

// The scene at animation frame F (fractional; keys clamped at each track's last key): the camera (0x147d0), the light
// point the parts set (camera position + target), the object matrices (0x14aa0, 0x154d0).
struct Pose3D {
    double F = 0;
    V3 eye, target, light;
    M34 view;                       // world -> camera space: x right, y up times 512/596, z forward
    std::vector<M34> world, toCam;  // per object: object -> world, object -> camera space
};
Pose3D pose(const Model3D& m, double F);

// The vertices of every object in camera space with their texture coordinates and shade (0x14de0).
struct View3D {
    struct Obj {
        std::vector<V3> p;          // camera space (as Pose3D::view)
        std::vector<float> s, t;    // texture sample points (texels; texel n covers [n, n + 1), wrapping at 256)
        std::vector<float> cosA;    // shaded objects: cos of the angle between the normal and the light direction
        bool visible = false;       // false: culled by its bounding sphere (0x15690), none of its faces is drawn
    };
    std::vector<Obj> objs;
};
void transform(const Model3D& m, const Pose3D& p, View3D& out);

// Screen position (VGA coordinates, x 0..320, y 0..200 downwards) of a camera-space point with z > 0.
inline double screenX(const V3& c) { return 160 + 256 * c.x / c.z; }
inline double screenY(const V3& c) { return 100 - 256 * c.y / c.z; }

// The face list (0x13c40, sorted as 0x13210 / 0x132dc return it): the faces that face the camera with a vertex in
// front of it, far first by the sort mode's key (1: the nearest vertex, 2: the farthest, else the sum of the three
// depths; a sum <= 0 comes first, as its 16-bit key wraps), equal keys by object and face.
struct ListedFace {
    int obj = 0, face = 0;
    double key = 0;
};
std::vector<ListedFace> faceList(const Model3D& m, const View3D& v, int mode);
// The facing test of 0x13c40 in camera space: front-facing (counter-clockwise on the screen) when > 0.
inline double facing(const V3& a, const V3& b, const V3& c) { return a.dot(b.cross(c)); }

// The camera plane the remake clips at (the original clamps z at 64 instead).
constexpr double kNear = 16;

// ------------------------------------------------------------------------------------------------- drawing
// A model's textures on the GPU and its drawing: textured, textured and shaded, flat (0x14164 with 0x1716f, 0x17855,
// 0x180d0), into a shared multisampled target resolved into a single-sample one.
class Renderer3D {
public:
    Renderer3D() = default;
    Renderer3D(const Renderer3D&) = delete;
    Renderer3D& operator=(const Renderer3D&) = delete;
    ~Renderer3D();
    // The textures through the part's palette (8-bit, shown as (v >> 2) / 63), as colours with mipmaps.
    void init(Ctx& c, const Model3D& m, const Pal8& pal);
    struct Draw {
        double level = 1;           // the palette's fade: every colour times this
        bool painter = false;       // true: the original's order (sortMode), no depth test
        int sortMode = 2;
        bool affine = false;        // true: textures mapped linearly in screen space, as the original's rasterizers
    };
    // The picture (the size of ctx.out; valid until the next draw of any Renderer3D).
    const Target& draw(Ctx& c, const Model3D& m, const View3D& v, const Draw& d);

private:
    unsigned tex_ = 0, vao_ = 0, vbo_ = 0;
    std::vector<int> layer_;        // per material: texture layer (-1: flat)
    std::vector<Vec3> flat_;        // per material: the flat colour
    std::vector<float> verts_;
    size_t capacity_ = 0;
};

// One 3D part's scene: the model, its palette and renderer (parts 3, 5, 8, 9).
class Flight {
public:
    // modelName, paletteName: addresses of the file names the part passes (strings in CONTRAST.EXE).
    void init(Ctx& c, uint32_t modelName, uint32_t paletteName);
    // The scene at animation frame F (d.level: the palette's fade).
    const Target& draw(Ctx& c, double F, const Renderer3D::Draw& d);
    const Model3D& model() const { return model_; }
    const Pal8& palette() const { return pal_; }

private:
    Model3D model_;
    Pal8 pal_{};
    Renderer3D renderer_;
    View3D view_;
};

// The screen distortion 0x100b5 (parts 3 and 5) of the picture `src` into the bound target: the picture read at
// (x + dx, y + dy), dy = amp (100 - |y - 100|) / 256 sin(pi (p0 + x / 2) / 128), dx = amp (160 - |x - 160|) / 256
// sin(pi (p1 + y) / 128), (x, y) the top-left of the original's 2 x 2 block (VGA coordinates).
void distort(Ctx& c, const Target& src, double amp, double p0, double p1);

// The fade in of parts 3, 5, 8, 9 (fade[c] while the counter is below 63, black -> the palette in 64 steps; it stays
// at fade[62]): the palette's level at counter c.
inline double fadeInLevel(double c) { return c <= 0 ? 0 : (c < 62 ? c : 62) / 64.0; }

}  // namespace contrast
