// The running order (timeline.h), with the starts measured in the capture.
#include "fashion/timeline.h"

namespace fashion {

Timeline::Timeline() {
    // program time (s) of main's call, from full.log ("part NN starts")
    static constexpr struct { const char* scene; int number; double seconds; } kStarts[] = {
        {"p03", 3, 0.5659},  {"p04", 4, 9.8153},  {"p05", 5, 32.6348}, {"p06", 6, 34.2397}, {"p07", 7, 45.7197},
        {"p08", 8, 54.8362}, {"p09", 9, 60.3170}, {"p10", 10, 80.0466}, {"sys", 0, 89.8203}, {"p11", 11, 90.0296},
        {"p12", 12, 133.2188}, {"p13", 13, 142.3641}, {"p14", 14, 161.7069},  {"end", 0, 219.6318},
    };
    constexpr double kTextMode = 231.4302;   // main sets the text mode
    for (const auto& s : kStarts) {
        if (!parts_.empty()) parts_.back().end = s.seconds * kRefreshHz;
        parts_.push_back({s.scene, s.number, s.seconds * kRefreshHz, kTextMode * kRefreshHz});
    }
}

const Part* Timeline::partAt(double r) const {
    for (const Part& p : parts_)
        if (r >= p.start && r < p.end) return &p;
    return nullptr;
}

const Part* Timeline::find(const std::string& scene) const {
    for (const Part& p : parts_)
        if (p.scene == scene) return &p;
    return nullptr;
}

}  // namespace fashion
