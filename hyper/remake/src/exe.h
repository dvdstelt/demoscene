// HYPER.exe, Hyper.dat and Hypermmx.xm: loads the release, checks that it is the Remedy '98 version and gives access
// to the program image by linear address and to Hyper.dat's files by name. Every table, parameter, picture, mesh and
// string the remake uses is read from here, at the addresses and names in hyper/re/notes-*.md. Nothing from the
// originals is copied into the remake's source.
//
// HYPER.exe is a PMODE/W 1.33 executable (hyper/re/NOTES.md "The program"): the extender, then at e_lfanew a "PMW1"
// program whose two objects and fixup blocks are compressed with the extender's LZ coder. The remake decompresses
// them as hyper/re/unpack.py does and applies the 32-bit offset fixups for the bases the headless run uses: object 1
// (code) at linear 0x400000, object 2 (data, then BSS and stack) at 0x450000, so address A is image byte A - 0x400000.
//
// Hyper.dat (NOTES.md "Hyper.dat") is a "(B)ZIP" archive: a 16-byte header with the file count, then 48-byte entries
// {char name[32]; uint32 offset, size, stored, 0}, all stored. The program looks names up in any letter case.
#pragma once
#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <vector>

// A PMW1 program as PMODE/W loads it.
struct PmwImage {
    std::vector<uint8_t> image;  // every object at its base, from the lowest base to the highest object end
    uint32_t base = 0;           // linear address of image[0] (object 1's base)
    uint32_t entry = 0;          // linear entry point
    uint32_t stack = 0;          // linear initial ESP
    int fixups = 0;              // 32-bit offset fixups applied
};
// PMODE/W's LZ decompressor (kernel offset 0x254b; hyper/re/unpack.py decompress). Returns false on a malformed
// stream; `used` is the number of input bytes read.
bool pmwDecompress(std::span<const uint8_t> src, size_t pos, std::vector<uint8_t>& out, size_t* used);
// Loads the PMW1 program of a PMODE/W executable with objects at `bases`. False with a message on a malformed file.
bool loadPmw(std::span<const uint8_t> exe, const std::vector<uint32_t>& bases, PmwImage& out, std::string* err);

class HyperExe {
public:
    static constexpr uint32_t kBase = 0x400000;   // object 1 (code)
    static constexpr uint32_t kData = 0x450000;   // object 2 (data)

    // Reads HYPER.exe, Hyper.dat and Hypermmx.xm and checks them against the release's (sizes and hashes).
    bool load(const std::string& exePath, const std::string& datPath, const std::string& xmPath, std::string* err);

    std::span<const uint8_t> image() const { return {img_.image.data(), img_.image.size()}; }
    uint32_t end() const { return kBase + uint32_t(img_.image.size()); }  // 0x5adec0: the stack top

    // Linear address -> data. Throws std::out_of_range outside the image. The BSS (0x45db4c up) is zero, as at load.
    const uint8_t* at(uint32_t a, size_t n = 1) const;
    uint8_t u8(uint32_t a) const { return *at(a); }
    int8_t s8(uint32_t a) const { return int8_t(*at(a)); }
    uint16_t u16(uint32_t a) const { return get<uint16_t>(a); }
    int16_t s16(uint32_t a) const { return get<int16_t>(a); }
    uint32_t u32(uint32_t a) const { return get<uint32_t>(a); }
    int32_t s32(uint32_t a) const { return get<int32_t>(a); }
    float f32(uint32_t a) const { return get<float>(a); }
    double f64(uint32_t a) const { return get<double>(a); }
    std::string cstr(uint32_t a) const;
    std::vector<uint8_t> bytes(uint32_t a, size_t n) const { const uint8_t* p = at(a, n); return {p, p + n}; }
    std::span<const uint8_t> span(uint32_t a, size_t n) const { return {at(a, n), n}; }

    // Hyper.dat's files: names in any letter case, as the program looks them up.
    bool has(const std::string& name) const;
    std::span<const uint8_t> file(const std::string& name) const;   // throws std::out_of_range if there is none
    struct FileEntry { std::string name; uint32_t offset, size; };  // name as stored (its letter case kept)
    const std::vector<FileEntry>& files() const { return files_; }

    std::span<const uint8_t> xm() const { return {xm_.data(), xm_.size()}; }   // Hypermmx.xm

private:
    template <class T> T get(uint32_t a) const { T v; std::memcpy(&v, at(a, sizeof(T)), sizeof(T)); return v; }
    const FileEntry* find(const std::string& name) const;
    PmwImage img_;
    std::vector<uint8_t> dat_, xm_;
    std::vector<FileEntry> files_;
};

std::vector<uint8_t> readFile(const std::string& path, bool* ok = nullptr);
uint64_t fnv1a64(std::span<const uint8_t> d);
