// FASHION.EXE: loads the release, checks that it is the X'96 version and gives access to the program and to its overlay's
// files. Every table, picture, palette, mesh and string the remake uses is read from here, at the addresses in
// fashion/re/notes-*.md. Nothing from the original is copied into the remake's source.
//
// FASHION.EXE is a chain of three MZ programs and an overlay (fashion/re/NOTES.md "File layout"). The third program is the
// demo, packed with WWPACK: the 16-bit PMODE kernel (0xea0 bytes) and the 32-bit program. The overlay has 16 files, each
// byte XORed with 0xab, packed with LZW: the module (0), pictures (1, 2, 15) and the parts (3..14), which are 32-bit
// programs of their own ("LD" files: a 32-byte header, then the image). unpack.py in fashion/re does the same.
#pragma once
#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <vector>

// A program image, read by near pointer: main's 32-bit segment, or a part's. Throws std::out_of_range outside it.
class ProgramImage {
public:
    ProgramImage() = default;
    explicit ProgramImage(std::span<const uint8_t> d) : d_(d) {}
    size_t size() const { return d_.size(); }
    std::span<const uint8_t> bytes(uint32_t a, size_t n) const;
    uint8_t u8(uint32_t a) const { return bytes(a, 1)[0]; }
    int8_t s8(uint32_t a) const { return int8_t(u8(a)); }
    uint16_t u16(uint32_t a) const { return get<uint16_t>(a); }
    int16_t s16(uint32_t a) const { return get<int16_t>(a); }
    uint32_t u32(uint32_t a) const { return get<uint32_t>(a); }
    int32_t s32(uint32_t a) const { return get<int32_t>(a); }

private:
    template <class T> T get(uint32_t a) const { T v; std::memcpy(&v, bytes(a, sizeof(T)).data(), sizeof(T)); return v; }
    std::span<const uint8_t> d_;
};

class FashionExe : public ProgramImage {   // the image is main's 32-bit segment
public:
    static constexpr int kFiles = 16;
    static constexpr int kFirstPart = 3, kLastPart = 14;   // the overlay's "LD" programs

    bool load(const std::string& path, std::string* err);
    std::span<const uint8_t> file(int n) const { return files_.at(size_t(n)); }   // overlay file n, unpacked
    const ProgramImage& part(int n) const { return parts_.at(size_t(n)); }        // overlay program n's image

private:
    std::vector<uint8_t> segment_;
    std::vector<std::vector<uint8_t>> files_;
    std::vector<ProgramImage> parts_;
};

std::vector<uint8_t> readFile(const std::string& path, bool* ok = nullptr);
uint64_t fnv1a64(std::span<const uint8_t> d);

// WWPACK's decompressor; `pos` is where the packed data starts. Throws std::out_of_range on a malformed stream.
std::vector<uint8_t> wwUnpack(std::span<const uint8_t> src, size_t pos);
// An overlay file as it is in the EXE (XORed): the unpacked bytes. Throws std::runtime_error if it is malformed.
std::vector<uint8_t> unpackOverlayFile(std::span<const uint8_t> packed);
