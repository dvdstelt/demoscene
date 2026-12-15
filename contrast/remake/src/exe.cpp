// The release's files: loads CONTRAST.EXE's LE program as DOS/4GW does (contrast/re/unpack.py does the same), checks
// the three files against the final version's and reads CONTRAST.BIN's table (contrast/re/NOTES.md "CONTRAST.BIN").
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
// The final version (oxg_cont.zip in Hornet's mirror; contrast/original/README.md): the program image 0x10000..0x6aac0
// with its 5,678 offset fixups, CONTRAST.BIN and CONTRAST.XM.
constexpr uint32_t kImageSize = 0x5aac0;
constexpr uint64_t kImageHash = 0x2306525d0f3efb30ull;
constexpr int kFixups = 5678;
constexpr size_t kBinSize = 2595696;
constexpr uint64_t kBinHash = 0x46eaec941b3860b9ull;
constexpr size_t kXmSize = 542976;
constexpr uint64_t kXmHash = 0xc2191ec85d5ba0c6ull;
constexpr int kEntrySize = 24;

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

bool loadLe(std::span<const uint8_t> d, LeImage& out, std::string* err) {
    auto fail = [&](const char* m) {
        if (err) *err = std::string("CONTRAST.EXE: ") + m;
        return false;
    };
    Reader r{d};
    // The bound program's own MZ stub: the last MZ header whose e_lfanew points at an 'LE' header.
    size_t stub = SIZE_MAX;
    for (size_t i = 0; i + 0x40 < d.size(); ++i) {
        if (d[i] != 'M' || d[i + 1] != 'Z') continue;
        size_t lf = r.u32(i + 0x3c);
        if (i + lf + 2 <= d.size() && d[i + lf] == 'L' && d[i + lf + 1] == 'E') stub = i;
    }
    if (stub == SIZE_MAX) return fail("no bound LE program");
    const size_t le = stub + r.u32(stub + 0x3c);
    auto h = [&](size_t off) { return r.u32(le + off); };
    const uint32_t npages = h(0x14), pgsize = h(0x28), lastpg = h(0x2c);
    const uint32_t eipObj = h(0x18), eip = h(0x1c), espObj = h(0x20), esp = h(0x24);
    const size_t objtab = le + h(0x40), pgtab = le + h(0x48), fxpg = le + h(0x68), fxrec = le + h(0x6c);
    const uint32_t nobj = h(0x44);
    const size_t datapg = stub + h(0x80);
    if (!r.ok || nobj == 0 || nobj > 8 || npages == 0 || pgsize != 0x1000) return fail("malformed LE header");
    if (datapg + size_t(npages - 1) * pgsize + lastpg != d.size()) return fail("pages do not end at the end of the file");

    struct Obj { uint32_t vsize, base, pidx, pcnt; std::vector<uint8_t> mem; };
    std::vector<Obj> objs(nobj);
    for (uint32_t i = 0; i < nobj; ++i) {
        const size_t e = objtab + size_t(i) * 24;
        Obj& o = objs[i];
        o.vsize = r.u32(e);
        o.base = r.u32(e + 4);
        o.pidx = r.u32(e + 12);
        o.pcnt = r.u32(e + 16);
        if (o.pidx == 0 || o.pidx - 1 + o.pcnt > npages) return fail("object pages out of range");
        o.mem.assign(std::max<size_t>(o.vsize, size_t(o.pcnt) * pgsize), 0);
        for (uint32_t k = 0; k < o.pcnt; ++k) {
            const size_t pe = pgtab + size_t(o.pidx - 1 + k) * 4;
            const uint32_t pn = r.u8(pe) << 16 | r.u8(pe + 1) << 8 | r.u8(pe + 2);
            if (r.u8(pe + 3) != 0 || pn == 0 || pn > npages) return fail("unexpected page type");
            const size_t src = datapg + size_t(pn - 1) * pgsize, n = pn == npages ? lastpg : pgsize;
            if (src + n > d.size()) return fail("page outside the file");
            std::copy_n(d.begin() + std::ptrdiff_t(src), n, o.mem.begin() + std::ptrdiff_t(size_t(k) * pgsize));
        }
    }
    if (!r.ok || eipObj == 0 || eipObj > nobj || espObj == 0 || espObj > nobj) return fail("malformed LE header");

    out = LeImage{};
    for (uint32_t oi = 0; oi < nobj; ++oi) {
        Obj& o = objs[oi];
        for (uint32_t k = 0; k < o.pcnt; ++k) {
            const uint32_t g = o.pidx - 1 + k;
            size_t p = fxrec + r.u32(fxpg + size_t(g) * 4);
            const size_t end = fxrec + r.u32(fxpg + size_t(g + 1) * 4);
            while (p < end && r.ok) {
                const uint32_t src = r.u8(p), flg = r.u8(p + 1);
                p += 2;
                uint32_t cnt = 1;
                int32_t single = 0;
                if (src & 0x20) cnt = r.u8(p++);
                else { single = int16_t(r.u16(p)); p += 2; }
                if (flg & 3) return fail("external fixup");
                uint32_t tobj;
                if (flg & 0x40) { tobj = r.u16(p); p += 2; }
                else tobj = r.u8(p++);
                if (tobj == 0 || tobj > nobj) return fail("fixup target out of range");
                const uint32_t stype = src & 0x0f;
                uint32_t toff = 0;
                if (stype != 2) {
                    if (flg & 0x10) { toff = r.u32(p); p += 4; }
                    else { toff = r.u16(p); p += 2; }
                }
                const uint32_t tgt = objs[tobj - 1].base + toff;
                for (uint32_t j = 0; j < cnt; ++j) {
                    int32_t so = single;
                    if (src & 0x20) { so = int16_t(r.u16(p)); p += 2; }
                    const int64_t at = int64_t(k) * pgsize + so;
                    // a fixup that crosses into the next page is listed on both pages; the other one applies it
                    if (at < 0 || size_t(at) + 4 > o.mem.size()) continue;
                    const size_t a = size_t(at);
                    switch (stype) {
                        case 7: put32(o.mem, a, tgt); ++out.fixups; break;
                        case 8: put32(o.mem, a, tgt - (o.base + uint32_t(a) + 4)); ++out.fixups; break;
                        case 2:  // selector: the object number, as the headless run leaves it
                            o.mem[a] = uint8_t(tobj);
                            o.mem[a + 1] = uint8_t(tobj >> 8);
                            ++out.selectors;
                            break;
                        default: return fail("unexpected fixup type");
                    }
                }
            }
        }
    }
    if (!r.ok) return fail("fixups outside the file");

    uint32_t lo = UINT32_MAX, hi = 0;
    for (const Obj& o : objs) {
        lo = std::min(lo, o.base);
        hi = std::max(hi, o.base + o.vsize);
    }
    out.base = lo;
    out.image.assign(hi - lo, 0);
    for (const Obj& o : objs) std::copy_n(o.mem.begin(), o.vsize, out.image.begin() + std::ptrdiff_t(o.base - lo));
    out.entry = objs[eipObj - 1].base + eip;
    out.stack = objs[espObj - 1].base + esp;
    return true;
}

bool ContrastExe::load(const std::string& exePath, const std::string& binPath, const std::string& xmPath,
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
            std::snprintf(b, sizeof b, "%s is not the final version's (%zu bytes, hash %016llx)", name, data.size(),
                          (unsigned long long)fnv1a64(data));
            if (err) *err = b;
            return false;
        }
        return true;
    };
    std::vector<uint8_t> exe;
    if (!check(exePath, "CONTRAST.EXE", exe, 0, 0)) return false;
    if (!loadLe(exe, le_, err)) return false;
    if (le_.base != kBase || le_.image.size() != kImageSize || fnv1a64(image()) != kImageHash ||
        le_.fixups != kFixups) {
        char b[240];
        std::snprintf(b, sizeof b,
                      "CONTRAST.EXE is not the final version's (program image %zu bytes, hash %016llx, %d fixups)",
                      le_.image.size(), (unsigned long long)fnv1a64(image()), le_.fixups);
        if (err) *err = b;
        return false;
    }
    if (!check(binPath, "CONTRAST.BIN", bin_, kBinSize, kBinHash)) return false;
    if (!check(xmPath, "CONTRAST.XM", xm_, kXmSize, kXmHash)) return false;

    // The table runs up to the first file; an entry with an empty name pads it.
    files_.clear();
    Reader r{bin_};
    size_t first = bin_.size();
    for (size_t p = 0; p + kEntrySize <= first; p += kEntrySize) {
        const char* name = reinterpret_cast<const char*>(bin_.data() + p);
        std::string n(name, strnlen(name, 16));
        if (n.empty()) continue;
        FileEntry f{lower(n), r.u32(p + 16), r.u32(p + 20)};
        if (size_t(f.offset) + f.size > bin_.size()) {
            if (err) *err = "CONTRAST.BIN: " + n + " outside the file";
            return false;
        }
        first = std::min<size_t>(first, f.offset);
        files_.push_back(f);
    }
    return true;
}

const uint8_t* ContrastExe::at(uint32_t a, size_t n) const {
    if (a < kBase || size_t(a - kBase) + n > le_.image.size())
        throw std::out_of_range("CONTRAST.EXE address out of range");
    return le_.image.data() + (a - kBase);
}

std::string ContrastExe::cstr(uint32_t a) const {
    std::string s;
    for (const uint8_t* p = at(a); *p; p = at(++a)) s.push_back(char(*p));
    return s;
}

const ContrastExe::FileEntry* ContrastExe::find(const std::string& name) const {
    const std::string n = lower(name);
    for (const FileEntry& f : files_)
        if (f.name == n) return &f;   // the first entry, as 0x104c4 searches from the start
    return nullptr;
}

bool ContrastExe::has(const std::string& name) const { return find(name) != nullptr; }

std::span<const uint8_t> ContrastExe::file(const std::string& name) const {
    const FileEntry* f = find(name);
    if (!f) throw std::out_of_range("CONTRAST.BIN has no file " + name);
    return {bin_.data() + f->offset, f->size};
}
