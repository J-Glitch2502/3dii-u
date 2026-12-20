// gc_adapter.h's packet arithmetic on a PC: which ports have a controller, its buttons, its sticks against where they rested when it was
// plugged in, and the analog shoulders pushed far as presses. Build: g++ -std=c++20 -Iport/wiiu tools/test_gc_adapter.cpp
#include "gc_adapter.h"

#include <cmath>
#include <cstdio>

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf(__VA_ARGS__); printf("\n"); } } while (0)

int main() {
    CHECK(gc::is_adapter(0x7e05, 0x3703) && gc::is_adapter(0x057e, 0x0337), "the adapter's IDs, as the console gives them and as written");
    CHECK(!gc::is_adapter(0x7e05, 0x0337) && !gc::is_adapter(0x057e, 0x0306), "another device's IDs");
    uint8_t p[gc::kPacket] = {0x21};
    auto port = [&](int i) { return p + 1 + 9 * i; };
    gc::Centres centres;
    gc::Pad pads[4];
    // port 1 (the second) wired, sticks at rest a little off the middle; port 3 a WaveBird
    uint8_t *a = port(1);
    a[0] = 0x10, a[3] = 130, a[4] = 126, a[5] = 128, a[6] = 128;
    port(3)[0] = 0x20, port(3)[3] = port(3)[4] = port(3)[5] = port(3)[6] = 128;
    CHECK(gc::parse(p, sizeof p, centres, pads), "the adapter's packet");
    CHECK(!pads[0].there && pads[1].there && !pads[2].there && pads[3].there, "ports %d%d%d%d", pads[0].there, pads[1].there, pads[2].there, pads[3].there);
    CHECK(pads[1].x == 0 && pads[1].y == 0, "rest is the middle: %f %f", pads[1].x, pads[1].y);
    // A and the D-pad's up, START and Z; the stick right and up, the C-stick down; L pushed far, R a little
    a[1] = 0x01 | 0x80, a[2] = 0x01 | 0x02, a[3] = 230, a[4] = 176, a[6] = 78, a[7] = 0xd0, a[8] = 0x40;
    gc::parse(p, sizeof p, centres, pads);
    const gc::Pad &g = pads[1];
    CHECK(g.buttons == (gc::A | gc::UP | gc::START | gc::Z | gc::L), "buttons %04x", g.buttons);
    CHECK(g.x == 1 && std::fabs(g.y - 0.5f) < 1e-6 && g.cy == -0.5f && g.cx == 0, "sticks %f %f %f %f", g.x, g.y, g.cx, g.cy);
    CHECK(g.l == 0xd0 && g.r == 0x40, "shoulders %d %d", g.l, g.r);
    // unplugged and another plugged in: its own rest
    a[0] = 0;
    gc::parse(p, sizeof p, centres, pads);
    CHECK(!pads[1].there, "unplugged");
    a[0] = 0x10, a[3] = 120;
    gc::parse(p, sizeof p, centres, pads);
    CHECK(pads[1].x == 0, "a new controller's rest: %f", pads[1].x);
    uint8_t other[gc::kPacket] = {0x22};
    CHECK(!gc::parse(other, sizeof other, centres, pads) && !gc::parse(p, 10, centres, pads), "not the adapter's input");
    if (failures) return printf("%d checks failed\n", failures), 1;
    printf("gc adapter: ports, buttons, sticks and shoulders right\n");
    return 0;
}
