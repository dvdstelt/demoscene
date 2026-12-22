// test_music: checks the soundtrack (src/vrfplay.*, src/gf1.*, src/music.*) against the capture of the original in
// fashion/re/dump (run_fashion.py), and measures how long the rendering takes.
//
// usage: test_music FASHION.EXE CAPTURE [--rate N] [--bench N] [--wav FILE] [--log FILE]
//   CAPTURE      the capture's prefix, for example fashion/re/dump/full. A capture that is still being written (or was cut
//                off) is checked as far as it goes.
//   --rate N     the rendering's rate (48000)
//   --bench N    renders N times and prints the times
//   --wav FILE   writes the rendering
//   --log FILE   writes the port's register log
//
// The checks:
//   registers    every register write, port write and timer interrupt of CAPTURE.gus, in order and with its tick
//   interrupts   the instants of the timer interrupts
//   memory       CAPTURE.dram: the card's memory
//   positions    order, row and ticks left at every refresh (CAPTURE.ticks) and at every frame the parts draw
//                (CAPTURE.clock) against Soundtrack::positionAt; a refresh that the capture noted while the program was
//                inside the player's interrupt is counted apart
//   rendering    rows in time order, the length, the level; the same samples from a second rendering
//
// Without the CMake project: g++ -std=c++20 -O2 -Isrc tools/test_music.cpp src/{vrfplay,gf1,music,exe}.cpp -pthread
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "exe.h"
#include "music.h"

namespace {

int failures = 0;

void report(bool good, const std::string& what, const std::string& detail) {
    std::printf("%-8s %s: %s\n", good ? "ok" : "DIFFERS", what.c_str(), detail.c_str());
    if (!good) ++failures;
}

template <class... A> std::string format(const char* f, A... a) {
    char b[600];
    std::snprintf(b, sizeof b, f, a...);
    return b;
}

std::string readText(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}

// The complete lines of a text that do not start with '#'.
std::vector<std::string_view> linesOf(const std::string& text) {
    std::vector<std::string_view> lines;
    for (size_t at = 0, end; (end = text.find('\n', at)) != std::string::npos; at = end + 1)
        if (end > at && text[at] != '#') lines.emplace_back(text.data() + at, end - at);
    return lines;
}

// "<tick> irq t <time>": the line without its time, and the time (-1 for other lines).
std::pair<std::string_view, double> splitTime(std::string_view line) {
    const size_t at = line.find(" irq t ");
    if (at == std::string_view::npos) return {line, -1};
    return {line.substr(0, at + 6), std::strtod(std::string(line.substr(at + 7)).c_str(), nullptr)};
}

void checkRegisters(const std::string& capture, const MusicTrace& trace, bool complete) {
    const std::string text = readText(capture + ".gus");
    const std::vector<std::string_view> theirs = linesOf(text), ours = linesOf(trace.log);
    size_t same = 0, interrupts = 0;
    double worst = 0;
    for (; same < std::min(theirs.size(), ours.size()); ++same) {
        const auto [a, timeA] = splitTime(theirs[same]);
        const auto [b, timeB] = splitTime(ours[same]);
        if (a != b) break;
        if (timeA < 0) continue;
        ++interrupts;
        worst = std::max(worst, std::fabs(timeA - timeB));
    }
    const bool good = same > 0 && same == theirs.size() && (!complete || same == ours.size());
    auto line = [](const std::vector<std::string_view>& v, size_t i) { return i < v.size() ? std::string(v[i]) : "(end)"; };
    report(good, "registers",
           good ? format("all %zu lines of the capture%s are the port's (the port has %zu)", theirs.size(),
                         complete ? "" : ", which is not complete,", ours.size())
                : format("the first %zu of %zu lines are the same (the port has %zu); then the capture has '%s', the port '%s'",
                         same, theirs.size(), ours.size(), line(theirs, same).c_str(), line(ours, same).c_str()));
    report(interrupts > 0 && worst < 0.0005, "interrupts",
           format("%zu, at most %.3f ms from the capture's instants", interrupts, worst * 1000));
}

void checkMemory(const std::string& capture, const MusicTrace& trace) {
    const std::string theirs = readText(capture + ".dram");
    size_t different = theirs.size() == trace.memory.size() ? 0 : 1, first = 0;
    for (size_t i = std::min(theirs.size(), trace.memory.size()); i-- > 0;)
        if (uint8_t(theirs[i]) != trace.memory[i]) {
            ++different;
            first = i;
        }
    report(different == 0, "memory", different ? format("%zu bytes differ, the first at %#zx", different, first)
                                               : format("%zu bytes, all the same", theirs.size()));
}

// The columns of a .ticks or .clock line: program time, order, row, ticks left. A .ticks line has the time of the start of a
// refresh and what the variables are at its end, so its instant is the time of the line after it.
struct Columns { size_t time, order, row, left; bool atEnd; };

std::vector<std::string> words(std::string_view line) {
    std::istringstream in{std::string(line)};
    return {std::istream_iterator<std::string>(in), {}};
}

// Whether a .ticks line was noted while the program was inside the player's interrupt (its last column is main's selector and
// address, "08:06870"): then the variables can be between two rows.
bool insidePlayer(const std::vector<std::string>& w) {
    constexpr long kFirst = 0x5e09, kEnd = 0x7cc9;
    if (w.back().rfind("08:", 0) != 0) return false;
    const long address = std::strtol(w.back().c_str() + 3, nullptr, 16);
    return address >= kFirst && address < kEnd;
}

void checkPositions(const std::string& path, const Soundtrack& s, Columns c) {
    const std::string text = readText(path);
    // The capture notes the position up to one quantum (0.2 ms) before or after a tick that comes at the same time.
    constexpr double kQuantum = 0.0003;
    size_t count = 0, same = 0, near = 0, inside = 0;
    std::string first;
    const std::vector<std::string_view> lines = linesOf(text);
    for (size_t i = 0; i + (c.atEnd ? 1 : 0) < lines.size(); ++i) {
        const std::vector<std::string> w = words(lines[i]);
        const std::string time = c.atEnd ? words(lines[i + 1])[c.time] : w[c.time];
        const double at = std::atof(time.c_str()) - Soundtrack::kProgramStart;
        const int order = std::atoi(w[c.order].c_str()), row = std::atoi(w[c.row].c_str()), left = std::atoi(w[c.left].c_str());
        auto matches = [&](double t) {
            const Soundtrack::Position p = s.positionAt(t);
            return p.order == order && p.row == row && p.ticksLeft == left;
        };
        if (at < 0) continue;
        ++count;
        if (matches(at)) ++same;
        else if (matches(at - kQuantum) || matches(at + kQuantum)) ++near;
        else if (c.atEnd && insidePlayer(w)) ++inside;
        else if (first.empty()) {
            const Soundtrack::Position p = s.positionAt(at);
            first = format("; first at program time %s: %d:%d %d, the port has %d:%d %d", time.c_str(), order, row, left,
                           p.order, p.row, p.ticksLeft);
        }
    }
    report(count > 0 && same + near + inside == count, "positions",
           format("%s: %zu of %zu the same, %zu more within 0.3 ms, %zu noted in the middle of a tick%s",
                  path.substr(path.find_last_of('/') + 1).c_str(), same, count, near, inside, first.c_str()));
}

void checkRendering(const FashionExe& exe, const Soundtrack& s) {
    const bool ordered = std::is_sorted(s.rows.begin(), s.rows.end(), [](const auto& a, const auto& b) { return a.at < b.at; });
    report(ordered && !s.rows.empty(), "rows",
           format("%zu, from %d:%d at %.6f s to %d:%d at %.6f s", s.rows.size(), s.rows.front().order, s.rows.front().row,
                  s.rows.front().at, s.rows.back().order, s.rows.back().row, s.rows.back().at));
    int peak = 0;
    double sumL = 0, sumR = 0;
    for (size_t i = 0; i + 1 < s.pcm.size(); i += 2) {
        peak = std::max({peak, std::abs(int(s.pcm[i])), std::abs(int(s.pcm[i + 1]))});
        sumL += double(s.pcm[i]) * s.pcm[i];
        sumR += double(s.pcm[i + 1]) * s.pcm[i + 1];
    }
    const double frames = double(s.pcm.size() / 2);
    report(std::fabs(frames / s.rate - s.length) < 0.001 && peak > 29000 && peak < 29300, "rendering",
           format("%.3f s at %d Hz, peak %d, level left %.0f, right %.0f", frames / s.rate, s.rate, peak,
                  std::sqrt(sumL / frames), std::sqrt(sumR / frames)));
    report(renderSoundtrack(exe, s.rate).pcm == s.pcm, "repeat", "a second rendering gives the same samples");
}

void writeWav(const std::string& path, const Soundtrack& s) {
    std::ofstream f(path, std::ios::binary);
    auto put = [&f](uint32_t v, int bytes) { for (int i = 0; i < bytes; ++i) f.put(char(v >> (8 * i) & 0xff)); };
    const uint32_t size = uint32_t(s.pcm.size() * 2), rate = uint32_t(s.rate);
    f << "RIFF"; put(36 + size, 4);
    f << "WAVEfmt "; put(16, 4); put(1, 2); put(2, 2); put(rate, 4); put(rate * 4, 4); put(4, 2); put(16, 2);
    f << "data"; put(size, 4);
    for (int16_t v : s.pcm) put(uint16_t(v), 2);
}

double seconds(std::chrono::steady_clock::time_point since) {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - since).count();
}

struct Options {
    std::vector<std::string> files;
    int rate = 48000, bench = 0;
    std::string wav, log;
};

Options readOptions(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const char* value = i + 1 < argc ? argv[i + 1] : "";
        if (a == "--rate") o.rate = std::atoi(value), ++i;
        else if (a == "--bench") o.bench = std::atoi(value), ++i;
        else if (a == "--wav") o.wav = value, ++i;
        else if (a == "--log") o.log = value, ++i;
        else o.files.push_back(a);
    }
    return o;
}

int run(const Options& o) {
    FashionExe exe;
    std::string error;
    if (!exe.load(o.files[0], &error)) {
        std::printf("%s\n", error.c_str());
        return 2;
    }
    const std::string& capture = o.files[1];
    const bool complete = readText(capture + ".log").find("ended at frame") != std::string::npos;
    const MusicTrace trace = traceMusic(exe);
    if (!o.log.empty()) std::ofstream(o.log, std::ios::binary) << trace.log;
    const Soundtrack s = renderSoundtrack(exe, o.rate);
    checkRegisters(capture, trace, complete);
    checkMemory(capture, trace);
    checkPositions(capture + ".ticks", s, {1, 2, 3, 4, true});
    checkPositions(capture + ".clock", s, {2, 6, 7, 8, false});
    checkRendering(exe, s);
    for (int i = 0; i < o.bench; ++i) {
        const auto t = std::chrono::steady_clock::now();
        const Soundtrack again = renderSoundtrack(exe, o.rate);
        std::printf("rendered %.1f s in %.3f s\n", again.length, seconds(t));
    }
    if (!o.wav.empty()) writeWav(o.wav, s);
    std::printf(failures ? "%d checks failed\n" : "all checks passed\n", failures);
    return failures ? 1 : 0;
}

}  // namespace

int main(int argc, char** argv) {
    const Options o = readOptions(argc, argv);
    if (o.files.size() != 2) {
        std::printf("usage: test_music FASHION.EXE CAPTURE [--rate N] [--bench N] [--wav FILE] [--log FILE]\n");
        return 2;
    }
    try {
        return run(o);
    } catch (const std::exception& e) {
        std::printf("%s\n", e.what());
        return 2;
    }
}
