// The GameCube controllers of Nintendo's GameCube Controller Adapter for Wii U (WUP-028, the one sold with Super Smash Bros. for Wii U), read
// over USB (gc_adapter.cpp): the console's own controller libraries don't know it. Players asked, 2026-12-17.
// The packet's arithmetic is here, alone, so tools/test_gc_adapter.cpp can check it on a PC.
#pragma once
#include <algorithm>
#include <cstdint>

namespace gc {
constexpr uint16_t kVendor = 0x057e, kProduct = 0x0337;
// The console hands a device's IDs over in USB's byte order, low byte first: 057e reads as 7e05 here. Either order is taken.
constexpr bool is_adapter(uint16_t vid, uint16_t pid) {
    constexpr auto swapped = [](uint16_t v) { return (uint16_t)(v << 8 | v >> 8); };
    return (vid == kVendor && pid == kProduct) || (vid == swapped(kVendor) && pid == swapped(kProduct));
}
constexpr uint8_t kStart = 0x13;    // written once: the adapter then sends its packets
constexpr uint32_t kPacket = 37;    // 0x21, then 9 bytes for each of its 4 ports

// a port's buttons, as the adapter sends them (the first byte, then the second shifted up by 8)
enum : uint16_t {
    A = 0x0001, B = 0x0002, X = 0x0004, Y = 0x0008, LEFT = 0x0010, RIGHT = 0x0020, DOWN = 0x0040, UP = 0x0080,
    START = 0x0100, Z = 0x0200, R = 0x0400, L = 0x0800,
};

struct Pad {
    bool there = false;
    uint16_t buttons = 0;
    float x = 0, y = 0, cx = 0, cy = 0;  // the sticks, -1 to 1, up and right positive
    uint8_t l = 0, r = 0;                // the analog shoulders, 0 to 255
};

// Where each stick rests: read when a controller is plugged in (a GameCube controller calibrates the same way), for the 4 ports.
struct Centres {
    bool known[4] = {};
    uint8_t c[4][4] = {};
};

// a packet as the 4 ports' controllers; false for a packet that isn't the adapter's input
inline bool parse(const uint8_t *p, uint32_t n, Centres &centres, Pad (&out)[4]) {
    if (n < kPacket || p[0] != 0x21) return false;
    for (int i = 0; i < 4; i++) {
        const uint8_t *q = p + 1 + 9 * i;
        Pad &o = out[i];
        o = Pad{};
        o.there = (q[0] & 0x30) != 0;  // 0x10 wired, 0x20 a WaveBird
        if (!o.there) {
            centres.known[i] = false;  // the next one plugged in sets them anew
            continue;
        }
        if (!centres.known[i]) {
            for (int a = 0; a < 4; a++) centres.c[i][a] = q[3 + a];
            centres.known[i] = true;
        }
        auto axis = [&](int a) {
            const float v = (q[3 + a] - (float)centres.c[i][a]) / 100.0f;  // a stick reaches about 100 from its middle
            return std::clamp(v, -1.0f, 1.0f);
        };
        o.buttons = (uint16_t)(q[1] | q[2] << 8);
        o.x = axis(0), o.y = axis(1), o.cx = axis(2), o.cy = axis(3);
        o.l = q[7], o.r = q[8];
        if (o.l > 0xc0) o.buttons |= L;  // pressed far without the click: as good as one
        if (o.r > 0xc0) o.buttons |= R;
    }
    return true;
}
}  // namespace gc

namespace wiiu {
void gc_adapter_start();  // looks for the adapter, now and whenever one is plugged in
bool gc_pad(int port, gc::Pad &pad);  // port 0-3's controller as last read; false when there is none
}
