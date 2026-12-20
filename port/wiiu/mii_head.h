// Draws a Mii's head and shoulders as the Wii U's pictures of its accounts show theirs, from the face parts every Wii U has in its own
// files (FFLResHigh.dat of the shared title 0005001b10056000). On the processor, so any thread can do it and a PC can test it.
#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

namespace wiiu::mii_head {
using Read = std::function<bool(uint32_t at, void *to, uint32_t size)>;  // a part of the file

struct Part {
    uint32_t at = 0, size = 0, packed = 0;
};
struct Parts {
    Read read;
    std::vector<Part> textures, shapes;
    bool open(Read from);  // false: not such a file
};
// The Mii (its 96 bytes as a 3DS keeps them) as a picture of side x side with alpha, as a .tex (builder/vcmenu.py); empty if it isn't one
std::vector<uint8_t> draw(const Parts &parts, const uint8_t *mii, int side);

bool inflate(const uint8_t *in, size_t size, uint8_t *out, size_t out_size);  // a zlib stream of exactly out_size bytes
}  // namespace wiiu::mii_head
