// What a Wii Remote's and a Classic Controller's readings mean, without the console's library (frontend_wiiu.cpp's hid_thread), so
// tools/test_remote_map.cpp can check it on a PC.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace remote {
// A Classic Controller's buttons share a Pro Controller's bits, but only the buttons do: from bit 16 on it says where its sticks are pushed,
// where a Pro Controller has its sticks' clicks. The left stick to the right was a click of the left one, which opens the menu (issue 470).
constexpr uint32_t kHome = 0x0800, kPlus = 0x0400, kMinus = 0x1000;
constexpr uint32_t classic_buttons(uint32_t hold) { return hold & 0xFFFF & ~kHome; }

// + and - held together open the options menu, whatever shortcut the game was built with, and the game gets neither. hold: a Pro Controller's
// bits. True while both are held.
constexpr bool menu_chord(uint32_t &hold) {
    constexpr uint32_t both = kPlus | kMinus;
    if ((hold & both) != both) return false;
    hold &= ~both;
    return true;
}

// KPAD's axes on a Wii Remote: x to its right, y out of its buttons' face, z along it to the end you hold. The 3DS's, as the GamePad's: x to
// the right, y out of its screen, z down its screen. Flat on a table both read (0, -1, 0).
// Upright, pointing at the TV with a Nunchuk, as a 3DS held up in front of you: the pointer end is the 3DS's back.
template <class V> constexpr V upright(const V &v) { return V{v.x, v.z, -v.y}; }
// Alone and sideways, the D-pad on the left, as a 3DS in the same place in the hands: its buttons' face is the 3DS's screen, the end you hold
// is the 3DS's right, and the Wii Remote's right side is the 3DS's top edge.
template <class V> constexpr V sideways(const V &v) { return V{v.z, v.y, -v.x}; }

// The pointer, steadied: a hand's shaking hardly moves it, a real move does at once. In the TV's halves (-1 to 1), as KPAD gives it.
struct Steady {
    bool on = false;
    float x = 0, y = 0;
    void lost() { on = false; }
    void step(float to_x, float to_y, float seconds) {
        if (!on) { on = true, x = to_x, y = to_y; return; }
        const float away = std::hypot(to_x - x, to_y - y);
        const float speed = 6 + 400 * away;  // a second's worth of catching up: slow within a few pixels, at once past them
        const float part = 1 - std::exp(-speed * std::clamp(seconds, 0.0f, 0.1f));
        x += (to_x - x) * part, y += (to_y - y) * part;
    }
};
}  // namespace remote
