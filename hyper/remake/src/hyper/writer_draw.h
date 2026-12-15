// Draws the writer's layer and the end of frame that hyper::writer::Model computes for an iteration (writer.h),
// at the fraction of the refresh, over the frame (hyper/re/notes-writer.md "Colours, for the remake", "Shortcuts to
// evaluate exactly"; notes-core.md "End of frame").
//
// Ports the drawing of 0x405a48 and what it calls: the full-screen blends 0x418e4c / 0x418ebf / 0x418db5 (photographs,
// colour flashes, noise frames), the sprite renderer 0x425738 with its fillers 0x436a39 (colour key), 0x436ecc /
// 0x436ff8 (index added / subtracted as a grey level) and 0x436d6c (palette colour added), the glitch blur 0x4191c4;
// and of the end of frame 0x40c6fc: the horizontal blur 0x426d00, the saturating white add of the converters, the
// line jitter.
#pragma once
#include <array>
#include <memory>
#include <vector>

#include "hyper/writer.h"
#include "render.h"

struct Ctx;
struct Target;

namespace hyper::writer {

class Drawer {
public:
    void init(Ctx& c, const Model& m);
    // The writer's layer of pass `pass`'s picture moved on by `refreshes` (the refreshes since the pass's counter,
    // up to the next pass's dt) over c.out, then the end of frame on c.out.
    void render(Ctx& c, const Model& m, int pass, double refreshes);

private:
    // How a picture is read.
    enum Source : int { kRedraw = 0, kSmooth = 1, kSharp = 2, kBox = 3, kBicubic = 4 };
    struct Pic {
        bool card = false;            // a song-lyric picture: no redraw, drawn smooth from its own pixels
        const Texture* redraw = nullptr;
        const Texture* colour = nullptr;   // the original's colours (palette pictures through their palette)
        const Texture* index = nullptr;    // a palette picture's indices / 255
        Texture mask;                 // type 1: where the picture is not pure black (its colour key)
        Texture prefix;               // jitter sprites: sums along each row of the brightness, for the glitch blur
        int prefixW = 0, prefixH = 0;
    };

    void loadPicture(Ctx& c, const Model& m, int i);
    void buildPrefix(Pic& p, const std::vector<float>& level, int w, int h);
    void drawFull(Ctx& c, const Model& m, const Item& it, float frac);
    void drawSprite(Ctx& c, const Model& m, const Item& it, float frac, bool moving);
    void bindSource(const Shader& s, const Pic& p, int source, const Texture* tex) const;
    void copyFrame(Ctx& c, Target& t);
    void blur(Ctx& c, int radius);
    void wobble(Ctx& c, const Model& m, const Frame& f);

    std::vector<Pic> pics_;
    Shader full_, half_, gauss_, lines_;
    bool art_ = true;
};

}  // namespace hyper::writer
