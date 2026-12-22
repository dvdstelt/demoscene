// The end part (main 0x1eb5a): 41 PCX pictures of 320x256 pixels from overlay file 15, shown one after the other: a boy in a
// far too large sweater blinks, sinks into it and falls on his back; "FASHION for men" fades in, "by" is written, "Logic Design"
// fades in; all fades to black. fashion/re/notes-p14-end.md. Ports 0x1de5e (PCX), 0x1e4f6 (show), 0x1e53e (wait), 0x1f2b3 (fade).
//
// Pictures 0 to 13 are drawings of their own. From 13 on the figure stays as it is and only the lettering changes, so those
// pictures are made from the last one (40): the program's fades, which its 256 colours turn into steps with wrong hues, become
// even fades, as strong as the picture each step shows; "by" grows from picture to picture along its strokes.
#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <stdexcept>

#include "demo.h"
#include "exe.h"

namespace {
using namespace fashion;

constexpr int kW = 320, kH = 256;
constexpr uint32_t kPalette = 0x1e556;
constexpr double kTallRefresh = 546.0 / 449.0;      // a refresh of the 320x256 mode (800 x 546 clocks) in units of r
constexpr double kLoad = 0.1572 * kRefreshHz;       // from main's call to the first picture: loading file 15 (capture)
constexpr double kBlack = 64;                       // refreshes of the fade to black, 4 / 256 each

// What the code shows, in order: the picture, and how many times 0x1e53e waits for four retraces. The picture after it appears
// one retrace later (0x1e4f6 waits for it).
constexpr struct { int picture, waits; } kShows[] = {
    {0, 30}, {1, 2},  {0, 7},  {1, 2},  {2, 1},  {3, 1},  {4, 1},  {5, 1},  {6, 1},  {7, 1},  {8, 1},
    {9, 1},  {10, 1}, {11, 1}, {12, 1}, {13, 2}, {14, 1}, {15, 1}, {16, 1}, {17, 1}, {18, 1}, {19, 1},
    {20, 1}, {21, 1}, {22, 11}, {23, 1}, {24, 1}, {25, 1}, {26, 1}, {27, 1}, {28, 1}, {29, 1}, {30, 1},
    {31, 1}, {32, 2}, {33, 1}, {34, 1}, {35, 1}, {36, 1}, {37, 1}, {38, 1}, {39, 1}, {40, 50}};
constexpr int refreshesOf(int waits) { return 4 * waits + 1; }

constexpr int kFlat = 13, kLast = 40;               // from kFlat on the figure does not move; the finished picture

struct Box {
    int x0, y0, x1, y1;
};
constexpr Box kTitle{0, 0, 320, 96}, kBy{144, 120, 172, 154}, kGroup{0, 224, 320, 256}, kInitials{193, 226, 214, 242};

using Darkness = std::vector<float>;                // 1 - brightness per pixel of a picture

float darknessIn(const Darkness& d, const Box& b) {
    float sum = 0;
    for (int y = b.y0; y < b.y1; y++)
        for (int x = b.x0; x < b.x1; x++) sum += d[size_t(y * kW + x)];
    return sum;
}

// 0x1de5e: skips the header, unpacks the run-length code, then byte 0x0c and a palette, which it skips too. Moves `at` to the
// next file.
std::vector<uint8_t> unpackPcx(const ProgramImage& f, uint32_t& at) {
    if (f.u8(at + 3) != 8 || f.u8(at + 0x41) != 1) throw std::runtime_error("the end part's pictures are damaged");
    std::vector<uint8_t> px;
    for (at += 0x80; px.size() < size_t(kW * kH);) {
        const uint8_t b = f.u8(at++);
        if (b < 0xc0) px.push_back(b);
        else px.insert(px.end(), b & 0x3f, f.u8(at++));
    }
    px.resize(size_t(kW * kH));
    at += 1 + 768;
    return px;
}

class End : public Scene {
public:
    ~End() override { cover_.destroy(); }

    void init(Ctx& c) override {
        const Palette pal = readPalette(c.exe->bytes(kPalette, 768));
        const ProgramImage file(c.exe->file(15));
        uint32_t at = 0;
        std::array<Darkness, kLast + 1> dark;
        for (int n = 0; n <= kLast; n++) {
            const std::vector<uint8_t> px = unpackPcx(file, at);
            for (uint8_t v : px) dark[size_t(n)].push_back(1.0f - (pal[v].x + pal[v].y + pal[v].z) / 3.0f);
            if (n > kFlat && n < kLast) continue;
            const std::string name = std::string("end_") + char('0' + n / 10) + char('0' + n % 10);
            const Texture* t = c.pictures->redraw(name);
            pictures_[size_t(n)] = t ? t : &c.pictures->colours(name, px, kW, kH, pal, false);
        }
        for (int n = kFlat; n <= kLast; n++) {
            Lettering& l = lettering_[size_t(n - kFlat)];
            const Darkness& d = dark[size_t(n)];
            l.title = darknessIn(d, kTitle) / darknessIn(dark[kLast], kTitle);
            l.group = n < 34 ? 0 : darknessIn(d, kGroup) / darknessIn(dark[kLast], kGroup);
            l.initials = n < 34 ? darknessIn(d, kInitials) / darknessIn(dark[kFlat], kInitials) : 0;
            l.by = written(d, dark[kLast]);
            if (n > kFlat) lettering_[size_t(n - kFlat - 1)].when = strokeOrder(lettering_[size_t(n - kFlat - 1)].by, l.by);
        }
        lettering_.back().when.assign(lettering_.back().by.size(), 0.0f);
        cover_.createRaw(kBy.x1 - kBy.x0, kBy.y1 - kBy.y0, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    }

    void render(Ctx& c, double r) override {
        double t = (r - c.part->start - kLoad) / kTallRefresh;      // refreshes since the first picture appeared
        size_t i = 0;
        for (; i + 1 < std::size(kShows) && t >= refreshesOf(kShows[i].waits); i++) t -= refreshesOf(kShows[i].waits);
        const int n = kShows[i].picture;
        setBlend(Blend::None);
        if (n < kFlat) {
            c.drawTexture(pictures_[size_t(n)]->id, 0, 0, 320, 200);
            return;
        }
        // Between two pictures the lettering changes evenly; a picture that stays longer changes in its last five refreshes.
        const double left = refreshesOf(kShows[i].waits) - t;
        flat(c, n, n == kLast ? 0.0f : float(std::clamp(1.0 - left / refreshesOf(1), 0.0, 1.0)));
        if (n == kLast && left < 0) {
            setBlend(Blend::Alpha);
            c.rect(0, 0, 320, 200, Vec3(0, 0, 0), float(std::min(-left / kBlack, 1.0)));
            setBlend(Blend::None);
        }
    }

private:
    struct Lettering {
        float title = 0, group = 0, initials = 0;     // how strong each is, 0..1 (the initials: of picture 13's)
        std::vector<float> by;                        // per pixel of kBy: how much of it is written
        std::vector<float> when;                      // ... and when the next picture's ink gets there, 0..1 of the way
    };

    // How much of the last picture's "by" the picture shows, per pixel. The pale pixels at the strokes' edges and the white ones
    // around them take their neighbours' value, so that a redraw's finer edges appear with the stroke.
    static std::vector<float> written(const Darkness& d, const Darkness& last) {
        std::vector<float> m;
        auto share = [&](int x, int y) {
            const float full = last[size_t(y * kW + x)];
            return full > 0.4f ? smoothstep(0.25f, 0.75f, d[size_t(y * kW + x)] / full) : -1.0f;
        };
        for (int y = kBy.y0; y < kBy.y1; y++)
            for (int x = kBy.x0; x < kBy.x1; x++) {
                float v = share(x, y);
                if (v < 0) {
                    v = 0;
                    for (int j = -1; j <= 1; j++)
                        for (int i = -1; i <= 1; i++) v = std::max(v, share(x + i, y + j));
                }
                m.push_back(v);
            }
        return m;
    }

    // The order in which the pen makes the ink that `next` has more than `now`: the distance along the new ink from the old
    // ink, or from its upper left end where it touches none; the farthest is 1.
    static std::vector<float> strokeOrder(const std::vector<float>& now, const std::vector<float>& next) {
        const int w = kBy.x1 - kBy.x0, h = kBy.y1 - kBy.y0;
        std::vector<int> steps(now.size(), -1), queue;
        auto fresh = [&](int i) { return next[size_t(i)] > now[size_t(i)] + 0.1f; };
        for (int i = 0; i < w * h; i++)
            if (now[size_t(i)] > 0.5f && !fresh(i)) {
                steps[size_t(i)] = 0;
                queue.push_back(i);
            }
        int most = 1;
        for (size_t at = 0;; at++) {
            if (at == queue.size()) {                 // a stroke that does not touch what is written
                int first = -1;
                for (int i = 0; i < w * h; i++)
                    if (steps[size_t(i)] < 0 && fresh(i) && (first < 0 || i % w + i / w < first % w + first / w)) first = i;
                if (first < 0) break;
                steps[size_t(first)] = most;
                queue.push_back(first);
            }
            const int x = queue[at] % w, y = queue[at] / w, n = steps[size_t(queue[at])] + 1;
            for (int j = std::max(y - 1, 0); j <= std::min(y + 1, h - 1); j++)
                for (int i = std::max(x - 1, 0); i <= std::min(x + 1, w - 1); i++)
                    if (steps[size_t(j * w + i)] < 0 && fresh(j * w + i)) {
                        steps[size_t(j * w + i)] = n;
                        most = std::max(most, n);
                        queue.push_back(j * w + i);
                    }
        }
        std::vector<float> when;
        for (int n : steps) when.push_back(float(std::max(n, 0)) / float(most));
        return when;
    }

    static void part(Ctx& c, const Texture& t, const Box& b, float alpha) {
        c.drawTexture(t.id, float(b.x0), float(b.y0) * 200 / kH, float(b.x1 - b.x0), float(b.y1 - b.y0) * 200 / kH, alpha,
                      float(b.x0) / kW, float(b.y0) / kH, float(b.x1) / kW, float(b.y1) / kH);
    }

    static void whiten(Ctx& c, const Box& b, float alpha) {
        if (alpha > 0) c.rect(float(b.x0), float(b.y0) * 200 / kH, float(b.x1 - b.x0), float(b.y1 - b.y0) * 200 / kH, Vec3(1, 1, 1), alpha);
    }

    // Pictures 13 .. 40, `f` of the way from picture n to the next: the last one, with white over what is not there yet.
    void flat(Ctx& c, int n, float f) {
        const Lettering &a = lettering_[size_t(n - kFlat)], &b = lettering_[size_t(std::min(n + 1, kLast) - kFlat)];
        c.drawTexture(pictures_[kLast]->id, 0, 0, 320, 200);
        setBlend(Blend::Alpha);
        whiten(c, kTitle, 1 - mix(a.title, b.title, f));
        whiten(c, kGroup, 1 - mix(a.group, b.group, f));
        const float initials = mix(a.initials, b.initials, f);
        if (initials > 0) part(c, *pictures_[kFlat], kInitials, initials);
        std::vector<uint8_t> white;
        float most = 0;
        for (size_t i = 0; i < a.by.size(); i++) {
            constexpr float kSoft = 0.3f;                 // the pen's front, as a part of the way
            const float inked = clamp01((f * (1 + kSoft) - a.when[i]) / kSoft);
            const float v = 1 - mix(a.by[i], b.by[i], inked);
            most = std::max(most, v);
            white.insert(white.end(), {255, 255, 255, uint8_t(std::lround(v * 255))});
        }
        if (most > 0) {
            cover_.update(white.data());
            c.drawTexture(cover_.id, float(kBy.x0), float(kBy.y0) * 200 / kH, float(kBy.x1 - kBy.x0), float(kBy.y1 - kBy.y0) * 200 / kH);
        }
        setBlend(Blend::None);
    }

    std::array<const Texture*, kLast + 1> pictures_{};            // 0 .. 13 and 40
    std::array<Lettering, kLast - kFlat + 1> lettering_;          // of pictures 13 .. 40
    Texture cover_;
};
REGISTER_SCENE(End, "end");
}  // namespace
