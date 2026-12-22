// Which of the 3DS's buttons each button of a controller works as: the player's own choice, for each kind of controller by itself and for this
// game only (the options menu's Buttons, overlay_menu.cpp; kept in settings.ini). The menu itself never goes by it, so it can always be put
// right again. Nothing here knows of the Wii U: tools/test_remote_map.cpp checks it on a PC.
#pragma once
#include <cstdint>

namespace buttons {
enum Kind : uint8_t { GamePad, Pro, GameCube, Nunchuk, Sideways, Classic, kKinds };

// A controller's buttons by the Wii U Pro Controller's button each stands in for (frontend_wiiu.cpp's remote_as_pro and gc_as_pro), so a
// Nunchuk's Z is L here, and a sideways Wii Remote's 2 is A
enum Key : uint8_t { A, B, X, Y, Plus, Minus, L, R, ZL, ZR, Up, Down, Left, Right, kKeys };
constexpr uint32_t bit(Key k) { return 1u << k; }

// what a button can work as; ZL and ZR are the Circle Pad Pro's or New 3DS's where a game has them, and L and R as well where it hasn't
enum Target : uint8_t { AsA, AsB, AsX, AsY, AsStart, AsL, AsR, AsZL, AsZR, AsSelect, AsUp, AsDown, AsLeft, AsRight, AsNothing, kTargets };

constexpr Target usual(Key k) {
    constexpr Target t[kKeys] = {AsA, AsB, AsX, AsY, AsStart, AsSelect, AsL, AsR, AsZL, AsZR, AsUp, AsDown, AsLeft, AsRight};
    return t[k];
}
constexpr bool has(Kind kind, Key k) {
    if (k == ZL || k == ZR) return kind == GamePad || kind == Pro || kind == Classic;
    return (k != L && k != R) || kind != Sideways;
}

using Row = unsigned char[kKeys];  // 0: the usual, else the target + 1 (the numbers in settings.ini)
constexpr Target target(const Row &row, Key k) { return row[k] && row[k] <= kTargets ? (Target)(row[k] - 1) : usual(k); }
constexpr void choose(Row &row, Key k, Target t) { row[k] = t == usual(k) ? 0 : (unsigned char)(t + 1); }

// what the 3DS gets: its buttons as hid.cpp has them (A B Select Start Right Left Up Down R L X Y), and the extra pad's
struct Pressed {
    uint32_t pad = 0;
    bool zl = false, zr = false, r = false;
};
// held: the controller's buttons, bit() each. extra: the game reads a Circle Pad Pro's or a New 3DS's ZL and ZR
constexpr void press(const Row &row, uint32_t held, bool extra, Pressed &to) {
    constexpr uint8_t place[kTargets] = {0, 1, 10, 11, 3, 9, 8, 9, 8, 2, 6, 7, 5, 4, 32};
    for (int i = 0; i < kKeys; i++) {
        if (!(held & bit((Key)i))) continue;
        const Target t = target(row, (Key)i);
        to.zl |= t == AsZL, to.zr |= t == AsZR, to.r |= t == AsR;
        if (t != AsNothing && !(extra && (t == AsZL || t == AsZR))) to.pad |= 1u << place[t];
    }
}

// the 3DS's buttons that a kind of controller gives as it comes and doesn't now, a bit for each Target. extra: as press has it
constexpr uint32_t missing(Kind kind, const Row &row, bool extra) {
    uint32_t was = 0, is = 0;
    const auto as = [extra](Target t) { return 1u << (extra ? t : t == AsZL ? AsL : t == AsZR ? AsR : t); };
    for (int i = 0; i < kKeys; i++)
        if (has(kind, (Key)i)) was |= as(usual((Key)i)), is |= as(target(row, (Key)i));
    return was & ~is & ~(1u << AsNothing);
}
}  // namespace buttons
