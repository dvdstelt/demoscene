// The running order: when main (0xc41) starts each part. A part begins when main has unpacked its file and the part before it
// has returned; most of them wait for the music, so the starts follow the song, and the rest is the time the capture's
// machine took to load files (measured in fashion/re/dump/full.log; PARTS.md).
#pragma once
#include <string>
#include <vector>

namespace fashion {

constexpr double kRefreshHz = 25175000.0 / (800.0 * 449.0);   // 70.0863: the 320x200 mode
// The timer interrupt that the parts' `dt` counts (main 0x603d programs the count 0x4295): 70.002 Hz.
constexpr double kTimerHz = 1193182.0 / 0x4295;
// The 640x480 mode of the picture "sys". (The 320x256 mode of parts 05, 13 and 14 and of the end part runs at 57.635 Hz.)
constexpr double kSvgaHz = 25175000.0 / (800.0 * 525.0);      // 59.9405

struct Part {
    std::string scene;   // the scene's name: "p03" .. "p14", "sys", "end"
    int number;          // the overlay program (3..14), 0 for main's own
    double start, end;   // r: from main's call to the next part's start
};

class Timeline {
public:
    Timeline();
    const std::vector<Part>& parts() const { return parts_; }
    const Part* partAt(double r) const;                      // nullptr before the first part and after the end
    const Part* find(const std::string& scene) const;
    double end() const { return parts_.back().end; }         // main sets the text mode

private:
    std::vector<Part> parts_;
};

}  // namespace fashion
