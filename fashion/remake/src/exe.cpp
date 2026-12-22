// The release's file: walks FASHION.EXE's chain of programs, unpacks the demo (WWPACK) and the overlay (XOR and LZW) as
// fashion/re/unpack.py does, and checks the result against the X'96 release. Ports WWPACK's decompressor (in the EXE's
// first and third program) and main's LZW decoder 0x1db9e.
#include "exe.h"

#include <array>
#include <cstdio>
#include <future>
#include <stdexcept>

std::vector<uint8_t> readFile(const std::string& path, bool* ok) {
    std::vector<uint8_t> out;
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) {
        if (ok) *ok = false;
        return out;
    }
    std::fseek(f, 0, SEEK_END);
    long n = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    out.resize(n > 0 ? size_t(n) : 0);
    bool good = out.empty() || std::fread(out.data(), 1, out.size(), f) == out.size();
    std::fclose(f);
    if (ok) *ok = good;
    return out;
}

uint64_t fnv1a64(std::span<const uint8_t> d) {
    uint64_t h = 0xcbf29ce484222325ull;
    for (uint8_t b : d) h = (h ^ b) * 0x100000001b3ull;
    return h;
}

std::span<const uint8_t> ProgramImage::bytes(uint32_t a, size_t n) const {
    if (a > d_.size() || n > d_.size() - a) throw std::out_of_range("address outside the program");
    return d_.subspan(a, n);
}

namespace {
// The X'96 release (fashion/original/README.md).
constexpr size_t kExeSize = 2113053;
constexpr uint64_t kExeHash = 0x2e0632395da6bfa4ull;
constexpr size_t kKernelSize = 0xea0;     // the 16-bit PMODE kernel before the 32-bit segment
constexpr size_t kPackedData = 0x41;      // WWPACK's data in the third program's image
constexpr size_t kEntrySegment = 0xc;     // word in the unpacker's code: the segment of the program's relocation code,
                                          // which follows the program in the unpacked data
constexpr uint8_t kOverlayXor = 0xab;
constexpr size_t kPartHeader = 0x20;

uint16_t rd16(std::span<const uint8_t> d, size_t p) {
    if (p + 2 > d.size()) throw std::out_of_range("the file ends too early");
    return uint16_t(d[p] | d[p + 1] << 8);
}
uint32_t rd32(std::span<const uint8_t> d, size_t p) { return rd16(d, p) | uint32_t(rd16(d, p + 2)) << 16; }

// WWPACK's bit stream: bits come from little-endian words, most significant bit first; the next word is read as soon as
// the 16th bit is taken, so words and literal bytes are interleaved.
struct WwReader {
    std::span<const uint8_t> d;
    size_t p;
    uint32_t word = 0;
    int left = 0;
    WwReader(std::span<const uint8_t> src, size_t pos) : d(src), p(pos) { refill(); }
    void refill() {
        word = rd16(d, p);
        p += 2;
        left = 16;
    }
    int bits(int n) {
        int v = 0;
        while (n--) {
            v = v << 1 | int(word >> 15);
            word = word << 1 & 0xffff;
            if (!--left) refill();
        }
        return v;
    }
    uint8_t byte() {
        if (p >= d.size()) throw std::out_of_range("the file ends too early");
        return d[p++];
    }
};

// Distance and length of a match of three or more bytes (its first bits, 1 0c, are taken: c = 1 means three bytes).
void longMatch(WwReader& r, bool three, int& distance, int& length) {
    const int k = r.bits(3);
    const int width = k < 3 ? k + 5 : k == 3 ? 8 + r.bits(1) : k == 4 ? 10 + r.bits(1) : k + 7;
    distance = k == 7 ? r.bits(15) + 0x3fe1 : r.bits(width) + (1 << width) - 31;
    if (three) { length = 3; return; }
    if (!r.bits(1)) { length = 4 + r.bits(1); return; }
    if (int n = r.bits(3)) { length = n + 5; return; }
    if (int n = r.bits(4)) { length = n + 12; return; }
    if (r.bits(1)) length = r.bits(5) + 28;
    else if (r.bits(1)) length = r.bits(6) + 60;
    else if (r.bits(1)) length = r.bits(7) + 124;
    else length = r.bits(14);
}

// The (n + 1)th distinct byte value, going back from the end of the output.
uint8_t distinctByte(const std::vector<uint8_t>& out, int n) {
    std::array<bool, 256> seen{};
    for (size_t i = out.size(); i-- > 0;) {
        if (seen[out[i]]) continue;
        seen[out[i]] = true;
        if (n-- == 0) return out[i];
    }
    throw std::out_of_range("malformed packed data");
}
}  // namespace

std::vector<uint8_t> wwUnpack(std::span<const uint8_t> src, size_t pos) {
    std::vector<uint8_t> out;
    out.reserve(src.size() * 5);
    WwReader r(src, pos);
    out.push_back(r.byte());                             // the first byte has no flag bit
    for (;;) {
        if (!r.bits(1)) {
            out.push_back(r.byte());
            continue;
        }
        const int c = r.bits(2);
        int distance = 0, length = 2;
        if (c == 2) {
            out.push_back(distinctByte(out, r.bits(4)));
            continue;
        }
        if (c == 3) {                                    // two bytes from nearby
            const int k = r.bits(2), width = k < 2 ? 5 + k : 6 + k;
            const int v = r.bits(width);
            distance = v + (1 << width) - (k < 2 ? 31 : 159);
            if (k == 3 && v == 0x1ff) {
                if (!r.bits(1)) return out;              // the end
                continue;                                // only a segment change for the 16-bit pointers
            }
        } else {
            longMatch(r, c == 1, distance, length);
        }
        if (distance <= 0 || size_t(distance) > out.size()) throw std::out_of_range("malformed packed data");
        for (int i = 0; i < length; ++i) out.push_back(out[out.size() - size_t(distance)]);
    }
}

std::vector<uint8_t> unpackOverlayFile(std::span<const uint8_t> packed) {
    std::vector<uint8_t> in(packed.begin(), packed.end());
    for (uint8_t& b : in) b ^= kOverlayXor;
    if (in.size() < 6 || in[0] != 'L' || in[1] != 'Z') throw std::runtime_error("an overlay file is not packed");
    const size_t size = rd32(in, 2);
    in.insert(in.end(), 4, 0);

    constexpr uint32_t kClear = 0x100, kEnd = 0x101, kFirst = 0x102;
    std::vector<uint8_t> out;
    out.reserve(size);
    struct Entry { uint32_t at, length; };               // a table entry: where its bytes are in the output
    std::array<Entry, 4097> table;
    uint32_t next = kFirst;
    int width = 9;
    size_t bit = 6 * 8;
    auto code = [&] {                                    // 9 to 12 bits, least significant bit first
        const uint32_t v = rd32(in, bit >> 3) >> (bit & 7);
        bit += size_t(width);
        return v & ((1u << width) - 1);
    };
    uint32_t prevAt = 0, prevLength = 0;
    for (;;) {
        uint32_t c = code();
        if (c == kEnd) break;
        if (c == kClear) {
            width = 9;
            next = kFirst;
            c = code();
            prevAt = uint32_t(out.size());
            prevLength = 1;
            out.push_back(uint8_t(c));
            continue;
        }
        const uint32_t at = uint32_t(out.size());
        // the entry of this round: the previous string and the first byte of this one, which follow each other
        if (next < table.size()) table[next] = {prevAt, prevLength + 1};
        uint32_t length = 1;
        if (c < 0x100) {
            out.push_back(uint8_t(c));
        } else {
            if (c > next || c >= table.size()) throw std::runtime_error("an overlay file is damaged");
            length = table[c].length;
            for (uint32_t i = 0; i < length; ++i) out.push_back(out[table[c].at + i]);
        }
        prevAt = at;
        prevLength = length;
        ++next;
        if (next >= 1u << width && width < 12) ++width;
        if (out.size() > size) break;
    }
    if (out.size() != size) throw std::runtime_error("an overlay file has another size than its header says");
    return out;
}

bool FashionExe::load(const std::string& path, std::string* err) {
    bool ok = false;
    const std::vector<uint8_t> d = readFile(path, &ok);
    if (!ok) {
        if (err) *err = "cannot read " + path;
        return false;
    }
    if (d.size() != kExeSize || fnv1a64(d) != kExeHash) {
        if (err) *err = path + " is not the FASHION.EXE of the X'96 release";
        return false;
    }
    try {
        // the chain of MZ programs: each header gives its program's size
        size_t off = 0, headerSize = 0, programSize = 0;
        for (int i = 0; i < 3; ++i) {
            off += programSize;
            const uint32_t last = rd16(d, off + 2), pages = rd16(d, off + 4);
            programSize = last ? (pages - 1) * 512 + last : pages * 512;
            headerSize = size_t(rd16(d, off + 8)) * 16;
        }
        const std::span<const uint8_t> packed = std::span(d).subspan(off + headerSize, programSize - headerSize);
        std::vector<uint8_t> image = wwUnpack(packed, kPackedData);
        const size_t end = size_t(rd16(packed, kEntrySegment)) * 16;   // what follows is the relocation code
        if (end < kKernelSize || end > image.size()) throw std::runtime_error("the program is damaged");
        segment_.assign(image.begin() + kKernelSize, image.begin() + std::ptrdiff_t(end));

        const uint32_t count = rd32(d, d.size() - 4);
        if (count != kFiles) throw std::runtime_error("the overlay is damaged");
        const size_t directory = d.size() - 4 - 8 * size_t(count);
        std::vector<std::future<std::vector<uint8_t>>> jobs;
        for (uint32_t i = 0; i < count; ++i) {
            const size_t at = rd32(d, directory + 8 * i), size = rd32(d, directory + 8 * i + 4);
            if (at > d.size() || size > d.size() - at) throw std::runtime_error("the overlay is damaged");
            jobs.push_back(std::async(std::launch::async, unpackOverlayFile, std::span(d).subspan(at, size)));
        }
        for (auto& j : jobs) files_.push_back(j.get());
    } catch (const std::exception& e) {
        if (err) *err = path + ": " + e.what();
        return false;
    }
    static_cast<ProgramImage&>(*this) = ProgramImage(segment_);
    parts_.assign(size_t(kFiles), ProgramImage());
    for (int n = kFirstPart; n <= kLastPart; ++n) parts_[size_t(n)] = ProgramImage(file(n).subspan(kPartHeader));
    return true;
}
