// remote_map.h on a PC: every button and stick direction of a Classic Controller, + and - together, how a Wii Remote's axes become a 3DS's,
// and the steadied pointer. Build: g++ -std=c++20 -Iport/wiiu tools/test_remote_map.cpp
#include "button_map.h"
#include "remote_map.h"

#include <cstdio>

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf(__VA_ARGS__); printf("\n"); } } while (0)

struct V { float x, y, z; };
static bool same(const V &a, const V &b) { return std::fabs(a.x - b.x) + std::fabs(a.y - b.y) + std::fabs(a.z - b.z) < 1e-5f; }

int main() {
    // wut's WPADClassicButton: 15 buttons, then 8 stick directions from bit 16; bits 16 and 17 are a Pro Controller's stick clicks
    constexpr uint32_t buttons[] = {0x1, 0x2, 0x4, 0x8, 0x10, 0x20, 0x40, 0x80, 0x200, 0x400, 0x1000, 0x2000, 0x4000, 0x8000};
    for (uint32_t b : buttons) {
        CHECK(remote::classic_buttons(b) == b, "button %x lost", b);
        for (int s = 16; s < 24; s++) CHECK(remote::classic_buttons(b | 1u << s) == b, "button %x with stick bit %d", b, s);
    }
    for (int s = 16; s < 24; s++) CHECK(!remote::classic_buttons(1u << s), "stick direction %d is a button", s);
    CHECK(!remote::classic_buttons(remote::kHome), "HOME is the console's");

    for (uint32_t b : buttons) {
        uint32_t h = b;
        CHECK(!remote::menu_chord(h) && h == b, "%x alone opens the menu", b);
    }
    uint32_t h = remote::kPlus | remote::kMinus | 0x10;
    CHECK(remote::menu_chord(h) && h == 0x10, "+ and - together: %x", h);

    // gravity's pull, as KPAD reads it. The 3DS upright reads (0, 0, 1), flat (0, -1, 0), its right side down (1, 0, 0)
    CHECK(same(remote::upright(V{0, -1, 0}), {0, 0, 1}), "pointing at the TV: a 3DS held up");
    CHECK(same(remote::sideways(V{0, -1, 0}), {0, -1, 0}), "sideways, face up: a 3DS lying flat");
    CHECK(same(remote::sideways(V{-1, 0, 0}), {0, 0, 1}), "sideways, face to you: a 3DS held up");
    CHECK(same(remote::sideways(V{0, 0, 1}), {1, 0, 0}), "sideways, the held end down: a 3DS tipped right");
    // a real turn stays one: neither mirrors (the axes' determinant is 1)
    auto turn = [](auto f) {
        const V a = f(V{1, 0, 0}), b = f(V{0, 1, 0}), c = f(V{0, 0, 1});
        return a.x * (b.y * c.z - b.z * c.y) - b.x * (a.y * c.z - a.z * c.y) + c.x * (a.y * b.z - a.z * b.y);
    };
    CHECK(turn([](V v) { return remote::upright(v); }) == 1 && turn([](V v) { return remote::sideways(v); }) == 1, "a mirrored axis");

    remote::Steady p;
    p.step(0.5f, 0.5f, 0);
    CHECK(p.x == 0.5f && p.y == 0.5f, "where it first points");
    float far = 0;
    for (int i = 0; i < 400; i++) p.step(0.5f + (i & 1 ? 0.004f : -0.004f), 0.5f, 0.0043f), far = std::max(far, std::fabs(p.x - 0.5f));
    CHECK(far < 0.001f, "a shaking hand moves it %f", far);
    int steps = 0;
    while (std::fabs(p.x + 0.5f) > 0.02f && steps < 1000) p.step(-0.5f, 0.5f, 0.0043f), steps++;
    CHECK(steps * 4.3f < 100, "a quick move across the TV takes %f ms", steps * 4.3f);
    p.lost(), p.step(0.9f, 0, 0.0043f);
    CHECK(p.x == 0.9f, "seen again: there at once");
    // the player's own buttons (button_map.h). As they come: what each controller always gave
    using namespace buttons;
    const Row usual_row{};
    const auto pressed = [](const Row &row, uint32_t held, bool extra) { Pressed p; press(row, held, extra, p); return p; };
    constexpr uint32_t k_3ds[kKeys] = {1 << 0, 1 << 1, 1 << 10, 1 << 11, 1 << 3, 1 << 2, 1 << 9, 1 << 8, 1 << 9, 1 << 8, 1 << 6, 1 << 7, 1 << 5, 1 << 4};
    uint32_t every = 0;
    for (int k = 0; k < kKeys; k++) {
        const uint32_t held = bit((Key)k);
        every |= held;
        const Pressed p = pressed(usual_row, held, false), q = pressed(usual_row, held, true);
        const bool z = k == ZL || k == ZR;
        CHECK(p.pad == k_3ds[k] && p.zl == (k == ZL) && p.zr == (k == ZR), "button %d gives %x", k, p.pad);
        CHECK(q.pad == (z ? 0 : k_3ds[k]) && q.zl == (k == ZL) && q.zr == (k == ZR) && q.r == (k == R), "with a Circle Pad Pro button %d gives %x", k, q.pad);
    }
    CHECK(pressed(usual_row, every, false).pad == 0xFFF, "all of them");
    for (int k = 0; k < kKeys; k++)
        for (int t = 0; t < kTargets; t++) {  // any as any other, the rest as they were
            Row row{};
            choose(row, (Key)k, (Target)t);
            CHECK(target(row, (Key)k) == t, "button %d as %d is %d", k, t, target(row, (Key)k));
            for (int o = 0; o < kKeys; o++) CHECK(o == k || (row[o] == 0 && target(row, (Key)o) == usual((Key)o)), "button %d changed with %d", o, k);
            const Pressed p = pressed(row, bit((Key)k), true);
            CHECK(t != AsNothing || (!p.pad && !p.zl && !p.zr && !p.r), "Nothing gives %x", p.pad);
            CHECK(t == AsNothing || p.pad || p.zl || p.zr, "button %d as %d gives nothing", k, t);
            choose(row, (Key)k, usual((Key)k));
            CHECK(row[k] == 0, "the usual isn't written down");
        }
    for (int kind = 0; kind < kKinds; kind++) CHECK(!missing((Kind)kind, usual_row, false) && !missing((Kind)kind, usual_row, true), "controller %d misses one", kind);
    Row row{};
    choose(row, L, AsNothing);
    CHECK(!missing(Pro, row, false) && missing(Pro, row, true) == 1u << AsL && missing(Nunchuk, row, false) == 1u << AsL, "L, and ZL in its place");
    CHECK(!missing(Sideways, row, false), "a sideways Wii Remote never had an L");
    row[A] = 200;  // out of a damaged settings.ini
    CHECK(target(row, A) == AsA, "no such button");

    if (failures) return printf("%d checks failed\n", failures), 1;
    printf("remote map: buttons, sticks, the menu, axes and pointer\n");
    return 0;
}
