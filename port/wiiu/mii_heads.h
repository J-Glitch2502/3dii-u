// The heads of a list's Miis, drawn (mii_head.h) by a low-priority thread of their own from the console's face parts.
#pragma once
#include <array>
#include <cstdint>
#include <vector>

namespace wiiu::mii_heads {
struct Want {
    int row;   // the list's, to know it again by
    int side;  // the picture's
    std::array<uint8_t, 0x60> mii;
};
struct Head {
    int row = 0, side = 0;
    std::vector<uint8_t> tex;  // a .tex (builder/vcmenu.py), empty if there's none to be had
};
void want(std::vector<Want> list);  // these next, in this order, instead of what was still to do
bool take(Head &head);              // one that's done
void close();                       // the list has closed: no more, and the memory back
}  // namespace wiiu::mii_heads
