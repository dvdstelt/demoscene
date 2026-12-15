// The release's files: loads HYPER.exe's PMW1 program as PMODE/W does (hyper/re/unpack.py does the same), checks the
// three files against the Remedy '98 release's and reads Hyper.dat's table (hyper/re/NOTES.md "Hyper.dat").
#include "exe.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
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

namespace {
// The release (b-hyper.zip in Byterapers' folder on scene.org; hyper/original/README.md): the program image
// 0x400000..0x5adec0 with its 15,396 offset fixups, Hyper.dat and Hypermmx.xm.
constexpr uint32_t kImageSize = 0x1adec0;
constexpr uint64_t kImageHash = 0x9df569c92d2d765cull;
constexpr int kFixups = 15396;
constexpr size_t kDatSize = 3342147;
constexpr uint64_t kDatHash = 0xa313584d03440cbdull;
constexpr size_t kXmSize = 1009022;
constexpr uint64_t kXmHash = 0xfc0d6329e1ef6a6aull;
constexpr size_t kDatHeader = 16, kDatEntry = 48;

struct Reader {
    std::span<const uint8_t> d;
    bool ok = true;
    uint32_t u8(size_t p) { return p < d.size() ? d[p] : (ok = false, 0u); }
    uint32_t u16(size_t p) { return u8(p) | u8(p + 1) << 8; }
    uint32_t u32(size_t p) { return u16(p) | u16(p + 2) << 16; }
};

std::string lower(std::string s) {
    for (char& c : s) c = char(std::tolower(uint8_t(c)));
    return s;
}

void put32(std::vector<uint8_t>& b, size_t at, uint32_t v) {
    for (int i = 0; i < 4; ++i) b[at + size_t(i)] = uint8_t(v >> (8 * i));
}
}  // namespace

bool pmwDecompress(std::span<const uint8_t> src, size_t pos, std::vector<uint8_t>& out, size_t* used) {
    // A bit stream of 32-bit little-endian words, read from the top bit down and refilled from the same byte stream
    // as the literals, where the next bit is needed (the extender's code reads them in this order).
    size_t i = pos;
    bool ok = true;
    auto byte = [&]() -> uint32_t {
        if (i >= src.size()) { ok = false; return 0; }
        return src[i++];
    };
    uint32_t bits = 0;
    int nbits = 0;
    auto bit = [&]() -> uint32_t {
        if (nbits == 0) {
            bits = byte();
            bits |= byte() << 8;
            bits |= byte() << 16;
            bits |= byte() << 24;
            nbits = 32;
        }
        --nbits;
        uint32_t b = bits >> 31;
        bits <<= 1;
        return b;
    };
    out.clear();
    out.push_back(uint8_t(byte()));   // the first byte is always a literal
    while (ok) {
        if (!bit()) {
            out.push_back(uint8_t(byte()));
            continue;
        }
        const uint32_t lo = byte();   // the low 8 bits of the distance
        uint32_t dist, length = 0;
        if (bit()) {
            uint32_t hi = 0;
            if (bit()) {                                    // 2 or 4 more high bits
                const int n = 2 * (1 + int(bit()));
                for (int k = 0; k < n; ++k) hi = hi << 1 | bit();
            }
            for (uint32_t k = 0; k < 4 && !length; ++k)     // unary: 3..6
                if (bit()) length = 3 + k;
            if (!length) {
                if (bit()) length = byte() + 15;           // 15..270
                else {
                    uint32_t v = 0;
                    for (int k = 0; k < 3; ++k) v = v << 1 | bit();
                    length = v + 7;                         // 7..14
                }
            }
            dist = (hi << 8 | lo) + 1;
        } else if (bit()) {
            uint32_t hi = 0;
            for (int k = 0; k < 3; ++k) hi = hi << 1 | bit();
            dist = (hi << 8 | lo) + 1;
            length = 2;
        } else {
            if (lo == 0) break;       // the end marker
            dist = lo;
            length = 2;
        }
        if (dist > out.size()) return false;
        for (uint32_t k = 0; k < length; ++k) out.push_back(out[out.size() - dist]);
    }
    if (used) *used = i - pos;
    return ok;
}

bool loadPmw(std::span<const uint8_t> d, const std::vector<uint32_t>& bases, PmwImage& out, std::string* err) {
    auto fail = [&](const char* m) {
        if (err) *err = std::string("HYPER.exe: ") + m;
        return false;
    };
    Reader r{d};
    const size_t pmw = r.u32(0x3c);
    if (!r.ok || pmw + 0x28 > d.size() || std::memcmp(d.data() + pmw, "PMW1", 4) != 0)
        return fail("no PMW1 program");
    auto h = [&](size_t off) { return r.u32(pmw + off); };
    const uint32_t eipObj = h(0x08), eip = h(0x0c), espObj = h(0x10), esp = h(0x14);
    const size_t objtab = pmw + h(0x18), fixtab = pmw + h(0x20);
    const uint32_t nobj = h(0x1c);
    size_t data = pmw + h(0x24);
    if (!r.ok || nobj == 0 || nobj != bases.size() || eipObj == 0 || eipObj > nobj || espObj == 0 || espObj > nobj)
        return fail("malformed PMW1 header");

    struct Obj { uint32_t vsize, csize, fixIdx, fixBlocks, dsize; size_t data; std::vector<uint8_t> mem; };
    std::vector<Obj> objs(nobj);
    for (uint32_t k = 0; k < nobj; ++k) {
        const size_t e = objtab + size_t(k) * 24;
        Obj& o = objs[k];
        o.vsize = r.u32(e);
        o.csize = r.u32(e + 4);
        o.fixIdx = r.u32(e + 12);
        o.fixBlocks = r.u32(e + 16);
        o.dsize = r.u32(e + 20);
        o.data = data;
        data += o.csize;
    }
    if (!r.ok || data != d.size()) return fail("object data does not end at the end of the file");

    std::vector<uint8_t> buf;
    for (Obj& o : objs) {
        size_t used = 0;
        if (!pmwDecompress(d, o.data, buf, &used) || used != o.csize || buf.size() != o.dsize || o.dsize > o.vsize)
            return fail("bad compressed object");
        o.mem = buf;
        o.mem.resize(o.vsize, 0);
    }
    out = PmwImage{};
    for (uint32_t k = 0; k < nobj; ++k) {
        Obj& o = objs[k];
        size_t p = fixtab + o.fixIdx;
        for (uint32_t b = 0; b < o.fixBlocks; ++b) {
            const uint32_t csize = r.u16(p), dsize = r.u16(p + 2);
            size_t used = 0;
            if (!r.ok || !pmwDecompress(d, p + 4, buf, &used) || used != csize || buf.size() != dsize ||
                dsize % 10 != 0)
                return fail("bad fixup block");
            p += 4 + csize;
            // 10-byte records {u8 type; int32 source offset; u8 target object; uint32 target offset}
            for (size_t i = 0; i < buf.size(); i += 10) {
                const uint32_t type = buf[i];
                int32_t src;
                uint32_t toff;
                std::memcpy(&src, &buf[i + 1], 4);
                const uint32_t tobj = buf[i + 5];
                std::memcpy(&toff, &buf[i + 6], 4);
                if (src < 0) continue;   // the part before the page start: the previous page applies it
                if ((type & 0x0f) != 7 || tobj == 0 || tobj > nobj || size_t(src) + 4 > o.mem.size())
                    return fail("unexpected fixup");
                put32(o.mem, size_t(src), bases[tobj - 1] + toff);
                ++out.fixups;
            }
        }
    }

    uint32_t lo = UINT32_MAX, hi = 0;
    for (uint32_t k = 0; k < nobj; ++k) {
        lo = std::min(lo, bases[k]);
        hi = std::max(hi, bases[k] + objs[k].vsize);
    }
    out.base = lo;
    out.image.assign(hi - lo, 0);
    for (uint32_t k = 0; k < nobj; ++k)
        std::copy(objs[k].mem.begin(), objs[k].mem.end(), out.image.begin() + std::ptrdiff_t(bases[k] - lo));
    out.entry = bases[eipObj - 1] + eip;
    out.stack = bases[espObj - 1] + esp;
    return true;
}

bool HyperExe::load(const std::string& exePath, const std::string& datPath, const std::string& xmPath,
                    std::string* err) {
    auto check = [&](const std::string& path, const char* name, std::vector<uint8_t>& data, size_t size,
                     uint64_t hash) {
        bool ok = false;
        data = readFile(path, &ok);
        if (!ok) {
            if (err) *err = std::string("cannot read ") + name + (path.empty() ? "" : " (" + path + ")");
            return false;
        }
        if (size && (data.size() != size || fnv1a64(data) != hash)) {
            char b[240];
            std::snprintf(b, sizeof b, "%s is not the Remedy '98 release's (%zu bytes, hash %016llx)", name,
                          data.size(), (unsigned long long)fnv1a64(data));
            if (err) *err = b;
            return false;
        }
        return true;
    };
    std::vector<uint8_t> exe;
    if (!check(exePath, "HYPER.exe", exe, 0, 0)) return false;
    if (!loadPmw(exe, {kBase, kData}, img_, err)) return false;
    if (img_.base != kBase || img_.image.size() != kImageSize || fnv1a64(image()) != kImageHash ||
        img_.fixups != kFixups) {
        char b[240];
        std::snprintf(b, sizeof b,
                      "HYPER.exe is not the Remedy '98 release's (program image %zu bytes, hash %016llx, %d fixups)",
                      img_.image.size(), (unsigned long long)fnv1a64(image()), img_.fixups);
        if (err) *err = b;
        return false;
    }
    if (!check(datPath, "Hyper.dat", dat_, kDatSize, kDatHash)) return false;
    if (!check(xmPath, "Hypermmx.xm", xm_, kXmSize, kXmHash)) return false;

    files_.clear();
    Reader r{dat_};
    const uint32_t count = r.u32(12);
    if (std::memcmp(dat_.data(), "(B)ZIP", 6) != 0 || kDatHeader + size_t(count) * kDatEntry > dat_.size()) {
        if (err) *err = "Hyper.dat: not a (B)ZIP archive";
        return false;
    }
    for (uint32_t k = 0; k < count; ++k) {
        const size_t p = kDatHeader + size_t(k) * kDatEntry;
        const char* name = reinterpret_cast<const char*>(dat_.data() + p);
        FileEntry f{std::string(name, strnlen(name, 32)), r.u32(p + 32), r.u32(p + 36)};
        if (r.u32(p + 40) != f.size || size_t(f.offset) + f.size > dat_.size()) {
            if (err) *err = "Hyper.dat: " + f.name + " is compressed or outside the file";
            return false;
        }
        files_.push_back(f);
    }
    return true;
}

const uint8_t* HyperExe::at(uint32_t a, size_t n) const {
    if (a < kBase || size_t(a - kBase) + n > img_.image.size())
        throw std::out_of_range("HYPER.exe address out of range");
    return img_.image.data() + (a - kBase);
}

std::string HyperExe::cstr(uint32_t a) const {
    std::string s;
    for (const uint8_t* p = at(a); *p; p = at(++a)) s.push_back(char(*p));
    return s;
}

const HyperExe::FileEntry* HyperExe::find(const std::string& name) const {
    const std::string n = lower(name);
    for (const FileEntry& f : files_)
        if (lower(f.name) == n) return &f;
    return nullptr;
}

bool HyperExe::has(const std::string& name) const { return find(name) != nullptr; }

std::span<const uint8_t> HyperExe::file(const std::string& name) const {
    const FileEntry* f = find(name);
    if (!f) throw std::out_of_range("Hyper.dat has no file " + name);
    return {dat_.data() + f->offset, f->size};
}
