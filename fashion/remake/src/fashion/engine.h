// The 3D engine the parts share (fashion/re/notes-engine.md; addresses of part 03): rotate 0x10e10, project 0x110e4, envSetup
// 0x166f8 and envMap 0x16900 (environment mapping), faces 0x13bfc (culling), sort 0x13eeb (the painter's order) and triangle
// 0x13fa8 (the affine texture filler), evaluated in floats and drawn with anti-aliased edges and filtered texels.
//
// usage, with a part's own routine addresses from the table in fashion/re/NOTES.md:
//
//   // init
//   const ProgramImage& p = c.exe->part(3);
//   obj_ = readObject(p, 0xa07c);                    // the header rotate reads: [vertices], [faces], pointers
//   axes_ = readEnvAxes(p, 0x166d4);                  // envSetup - 0x24
//   // render
//   Pose pose;
//   pose.angle = Vec3(...);                           // a, b, c in the program's units (2048 = a full turn), fractional
//   pose.post = Vec3(...);  pose.cx = 160; pose.cy = 100;
//   std::vector<Vertex> v;
//   transform(obj_, 0, int(obj_.verts.size()), pose, &axes_, v);
//   std::vector<Corner> tris;
//   for (int f : visibleFaces(obj_.faces, v)) addFace(tris, obj_.faces[size_t(f)], v);
//   c.shared<Painter>().draw(*c.out, tris, {{&tex, 256, 195, 0, tris.size()}});
#pragma once
#include <array>
#include <cstdint>
#include <vector>

#include "render.h"

class ProgramImage;
struct Ctx;

namespace fashion {

using Face = std::array<int, 3>;

struct Object {
    std::vector<Vec3> verts;       // signed words in the file
    std::vector<Vec3> normals;     // components as the program means them (about 498 long; the file has them doubled)
    std::vector<Face> faces;       // vertex numbers, in the file's order (it decides which side is visible)
};
// The object rotate's header describes: words {vertices, faces}, dwords {vertices, output, faces, normals}. A face's record
// holds pointers into the output array; they are turned into vertex numbers.
Object readObject(const ProgramImage& p, uint32_t header);
// The same from addresses, for a part that fills the header itself. normals = 0: none.
Object readObject(const ProgramImage& p, int verts, int faces, uint32_t vertsAt, uint32_t outputAt, uint32_t facesAt,
                  uint32_t normalsAt);

struct EnvAxes {
    Vec3 u, v;                     // the two axes the environment map's coordinates are measured from
};
EnvAxes readEnvAxes(const ProgramImage& p, uint32_t at);

constexpr double kTurn = 2048.0;   // the parts' angles: byte offsets into a table of 1024 words

struct Pose {
    Vec3 angle;                    // a, b, c: turns about x, then y, then z
    Vec3 pre, post;                // added before and after the rotation
    float cx = 160, cy = 100;      // the centre on the screen
};

struct Vertex {
    Vec3 p;                        // rotated and moved; towards the viewer is larger z
    float x = 0, y = 0;            // picture coordinates (the pixel (i, j) covers [i, i+1] x [j, j+1])
    float u = 0, v = 0;            // the environment map's texel coordinates (or the part's own)
};

// M (v + pre) + post with M = Rz(c) Ry(b) Rx(a).
struct Matrix {
    float m[3][3];
    Vec3 operator*(const Vec3& v) const;
    Vec3 transposed(const Vec3& v) const;   // the inverse rotation
};
Matrix rotation(const Vec3& angle);

// Perspective: x r + cx, y r 7/8 + cy with r = 16501271 / 65536 / (1147.37 - z).
constexpr double kViewer = 1147.37, kFocal = 16501271.0 / 65536.0, kAspect = 7.0 / 8.0;
void project(Vertex& v, float cx, float cy);

// Rotates, moves and projects vertices first .. first + count - 1 and appends them to `out`; with `axes`, u and v are the
// environment map's texel coordinates (envSetup and envMap).
void transform(const Object& o, int first, int count, const Pose& pose, const EnvAxes* axes, std::vector<Vertex>& out);

// Which faces are drawn, and in which order.
struct Culling {
    float zMin = -0x4000, zMax = 640;              // of z0/2 + 5 z1/16 + z2/4 (parts 04, 11, 13 and 14 have other limits)
    float x0 = 0, x1 = 320, y0 = 0, y1 = 200;      // the window
};
// The faces that turn clockwise on the screen (y down) and are inside the limits, farthest first; equal depths in the
// program's order (from the last face to the first).
std::vector<int> visibleFaces(const std::vector<Face>& faces, const std::vector<Vertex>& v, const Culling& cull = {});

// A corner of a triangle for the painter: picture coordinates, texel coordinates, and a number a part's own shader may use.
struct Corner {
    float x, y, u, v, a;
};
// The filler reads texel int(u + 1/8), int(v + 1/8) of the truncated coordinates; addFace adds that eighth.
void addFace(std::vector<Corner>& out, const Face& f, const std::vector<Vertex>& v, float a = 1.0f);

// Triangles first .. first + count - 1 (corners) that use one texture; w and h are the texture's size in the program's
// texels (an upscale has more pixels, but covers the same texels).
struct Batch {
    const Texture* tex;
    float w, h;
    size_t first, count;
};

// Draws triangles in the order given (no depth buffer: the painter's algorithm) with 4 samples per pixel.
class Painter {
public:
    explicit Painter(Ctx& c);
    ~Painter();
    Painter(const Painter&) = delete;
    Painter& operator=(const Painter&) = delete;

    struct Options {
        Vec3 tint{1, 1, 1};                      // multiplies the colour (palette fades towards black)
        float x0 = 0, y0 = 0, x1 = 320, y1 = 200;    // the window the triangles are clipped to
        float rows = 200;                          // lines of the mode: 256 in the 320x256 mode
        GLenum format = GL_RGBA8;                  // of the multisampled layer
        // A shader of the part's own, built with painterVS() and a fragment shader that gets `in vec2 uv` (texels / size),
        // `in float a` and the uniforms `tex`, `texSize` and `tint`; it must write premultiplied colour and coverage.
        const Shader* shader = nullptr;
    };
    // Over what `out` holds.
    void draw(Target& out, const std::vector<Corner>& tris, const std::vector<Batch>& batches, const Options& o);
    void draw(Target& out, const std::vector<Corner>& tris, const std::vector<Batch>& batches) { draw(out, tris, batches, Options()); }
    // Into a layer of its own (premultiplied colour, coverage in alpha), w x h, valid until the next call of draw or layer
    // with the same size and format.
    const Target& layer(int w, int h, const std::vector<Corner>& tris, const std::vector<Batch>& batches, const Options& o);

private:
    struct Buffers;
    Buffers& buffers(int w, int h, GLenum format);
    std::vector<Buffers*> buffers_;
    Shader shader_, compose_;
    GLuint vao_ = 0, vbo_ = 0;
};
const char* painterVS();

}  // namespace fashion
