// remote_map.h on a PC: every button and stick direction of a Classic Controller, + and - together, how a Wii Remote's axes become a 3DS's,
// and the steadied pointer. Build: g++ -std=c++20 -Iport/wiiu tools/test_remote_map.cpp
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
    if (failures) return printf("%d checks failed\n", failures), 1;
    printf("remote map: buttons, sticks, the menu, axes and pointer\n");
    return 0;
}
