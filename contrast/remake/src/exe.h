// CONTRAST.EXE, CONTRAST.BIN and CONTRAST.XM: loads the release, checks that it is the final version's, and gives
// access to the program image by linear address and to CONTRAST.BIN's files by name. Every table, parameter,
// picture, palette and object the remake uses is read from here, at the addresses and names in
// contrast/re/notes-*.md. Nothing from the originals is copied into the remake's source.
//
// CONTRAST.EXE is a DOS/4GW Professional bound executable (contrast/re/NOTES.md "The program"): the extender, then the
// program's own MZ stub (file offset 0x2beb4) and its LE program, not compressed. The program is loaded as DOS/4GW
// and the headless run load it: object 1 (code) at linear 0x10000, object 2 (data, then BSS and stack) at 0x30000,
// with the 32-bit offset fixups applied, so address A is image byte A - 0x10000.
//
// CONTRAST.BIN (NOTES.md "CONTRAST.BIN") is a table of 24-byte entries {char name[16]; uint32 offset; uint32 size},
// offsets from the start of the file, then the files. The program looks a name up in lower case (0x104c4).
#pragma once
#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <vector>

// An LE program as DOS/4GW loads it.
struct LeImage {
    std::vector<uint8_t> image;  // every object at its base, from the lowest base to the highest object end
    uint32_t base = 0;           // linear address of image[0] (object 1's base)
    uint32_t entry = 0;          // linear entry point
    uint32_t stack = 0;          // linear initial ESP
    int fixups = 0;              // 32-bit offset fixups applied
    int selectors = 0;           // 16-bit selector fixups (left as the object number)
};
// Loads the last bound LE program in a DOS/4GW executable. False with a message on a malformed file.
bool loadLe(std::span<const uint8_t> exe, LeImage& out, std::string* err);

class ContrastExe {
public:
    static constexpr uint32_t kBase = 0x10000;   // object 1 (code)
    static constexpr uint32_t kData = 0x30000;   // object 2 (data)

    // Reads CONTRAST.EXE, CONTRAST.BIN and CONTRAST.XM and checks them against the final version's (sizes and
    // hashes).
    bool load(const std::string& exePath, const std::string& binPath, const std::string& xmPath, std::string* err);

    std::span<const uint8_t> image() const { return {le_.image.data(), le_.image.size()}; }
    uint32_t end() const { return kBase + uint32_t(le_.image.size()); }  // 0x6aac0: the stack top

    // Linear address -> data. Throws std::out_of_range outside the image. The BSS (0x3ae09 up) is zero, as at load.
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

    // CONTRAST.BIN's files (0x104c4): names in any letter case, as the program lowers them.
    bool has(const std::string& name) const;
    std::span<const uint8_t> file(const std::string& name) const;   // throws std::out_of_range if there is none
    struct FileEntry { std::string name; uint32_t offset, size; };
    const std::vector<FileEntry>& files() const { return files_; }

    std::span<const uint8_t> xm() const { return {xm_.data(), xm_.size()}; }   // CONTRAST.XM

private:
    template <class T> T get(uint32_t a) const { T v; std::memcpy(&v, at(a, sizeof(T)), sizeof(T)); return v; }
    const FileEntry* find(const std::string& name) const;
    LeImage le_;
    std::vector<uint8_t> bin_, xm_;
    std::vector<FileEntry> files_;
};

std::vector<uint8_t> readFile(const std::string& path, bool* ok = nullptr);
uint64_t fnv1a64(std::span<const uint8_t> d);
