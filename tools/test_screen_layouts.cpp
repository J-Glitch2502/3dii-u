// port/wiiu/screen_layouts.h on every TV size a Wii U gives (480p, 720p, 1080p) and its GamePad: every screen a layout shows lies inside the
// display with its own shape, the two never overlap, the part of the GamePad a screen paints around it holds it and no part of the other
// screen's, the two parts cover the GamePad, a touch's corners land on the bottom screen's own, and the menu steps through every TV layout
// once. Built and run by tools/selftest.py.
#include <cstdio>
#include <cstdlib>

#include "screen_layouts.h"
#include "overlay_rows.h"

using screens::Rect;
static int failures;
#define CHECK(c, ...)                                  \
    do {                                               \
        if (!(c)) {                                    \
            printf("FAILED %s: ", #c);                 \
            printf(__VA_ARGS__);                       \
            printf("\n");                              \
            failures++;                                \
        }                                              \
    } while (0)

static bool inside(const Rect &r, unsigned w, unsigned h) { return r.w && r.h && r.x + r.w <= w && r.y + r.h <= h; }
static bool overlap(const Rect &a, const Rect &b) { return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h; }
// the 3DS's top screen is 400x240, its bottom one 320x240: a rect of either keeps that shape within a pixel or two of rounding
static bool shaped(const Rect &r, int which) {
    const unsigned w = r.turn ? r.h : r.w, h = r.turn ? r.w : r.h;  // a turned screen is as tall as it is wide
    return abs((int)(w * 240) - (int)(h * (which ? 320 : 400))) <= 2 * 240;
}

int main() {
    const unsigned tvs[][2] = {{854, 480}, {1280, 720}, {1920, 1080}};
    for (const auto &tv : tvs)
        for (int layout = 0; layout < screens::kTvLayouts; layout++) {
            Rect r[2];
            bool shown[2];
            for (int which = 0; which < 2; which++) {
                shown[which] = screens::tv_rect(layout, which, tv[0], tv[1], r[which]);
                if (shown[which]) {
                    CHECK(inside(r[which], tv[0], tv[1]), "TV %ux%u layout %d screen %d at %u,%u %ux%u", tv[0], tv[1], layout, which, r[which].x, r[which].y, r[which].w, r[which].h);
                    if (layout == 6)  // the top screen stretched: the whole TV
                        CHECK(!r[which].x && !r[which].y && r[which].w == tv[0] && r[which].h == tv[1], "TV %ux%u layout 6 is %ux%u", tv[0], tv[1], r[which].w, r[which].h);
                    else
                        CHECK(shaped(r[which], which), "TV %ux%u layout %d screen %d is %ux%u", tv[0], tv[1], layout, which, r[which].w, r[which].h);
                }
            }
            CHECK(shown[0] == (layout != 4) && shown[1] == (layout != 0 && layout != 6), "TV layout %d shows top %d bottom %d", layout, shown[0], shown[1]);
            if (shown[0] && shown[1]) CHECK(!overlap(r[0], r[1]), "TV %ux%u layout %d: the screens overlap", tv[0], tv[1], layout);
            CHECK((layout == 7 || layout == 8) == (r[0].turn != 0), "TV layout %d turn %u", layout, r[0].turn);
        }

    const unsigned dw = 854, dh = 480;
    for (int layout = 0; layout < screens::kPadLayouts; layout++) {
        Rect r[2], own[2];
        bool shown[2];
        for (int which = 0; which < 2; which++) {
            shown[which] = screens::pad_rect(layout, which, dw, dh, r[which], own[which]);
            if (!shown[which]) continue;
            const Rect &a = r[which], &o = own[which];
            CHECK(inside(a, dw, dh), "GamePad layout %d screen %d at %u,%u %ux%u", layout, which, a.x, a.y, a.w, a.h);
            if (layout == 4 || layout == 9)
                CHECK(!a.x && !a.y && a.w == dw && a.h == dh, "GamePad layout %d (16:9) does not fill the display: %u,%u %ux%u", layout, a.x, a.y, a.w, a.h);
            else
                CHECK(shaped(a, which), "GamePad layout %d screen %d is %ux%u", layout, which, a.w, a.h);
            CHECK(inside(o, dw, dh) && o.x <= a.x && o.y <= a.y && a.x + a.w <= o.x + o.w && a.y + a.h <= o.y + o.h, "GamePad layout %d screen %d outside its part %u,%u %ux%u",
                  layout, which, o.x, o.y, o.w, o.h);
        }
        CHECK(shown[0] == (layout != 0 && layout != 9) && shown[1] == (layout != 1 && layout != 4), "GamePad layout %d shows top %d bottom %d", layout, shown[0], shown[1]);
        if (shown[0] && shown[1]) {
            CHECK(!overlap(r[0], r[1]), "GamePad layout %d: the screens overlap", layout);
            CHECK(!overlap(own[0], own[1]), "GamePad layout %d: one screen paints over the other's part", layout);
        }
        if (layout == 6 || layout == 7) {  // a book: both turned, side by side, the touch screen on the right (6) or left (7), centred on one line
            CHECK(r[0].turn == (layout == 6 ? 3u : 1u) && r[1].turn == r[0].turn, "GamePad layout %d turns %u and %u", layout, r[0].turn, r[1].turn);
            CHECK(layout == 6 ? r[0].x + r[0].w == r[1].x : r[1].x + r[1].w == r[0].x, "GamePad layout %d: the screens are not side by side", layout);
            CHECK(r[0].w == r[1].w && r[0].y + r[0].h / 2 == r[1].y + r[1].h / 2, "GamePad layout %d: the screens are not on one line", layout);
        } else
            CHECK(!r[0].turn && !r[1].turn, "GamePad layout %d turns a screen", layout);
        if (layout == 3)  // side by side: one scale for both, touching, on one line
            CHECK(r[0].y == r[1].y && r[0].h == r[1].h && r[0].x + r[0].w == r[1].x, "GamePad side by side: top %u,%u %ux%u, bottom %u,%u %ux%u", r[0].x,
                  r[0].y, r[0].w, r[0].h, r[1].x, r[1].y, r[1].w, r[1].h);
        unsigned area = 0;  // the parts cover the GamePad, so nothing an earlier layout or the menu left there stays
        for (int which = 0; which < 2; which++) area += shown[which] ? own[which].w * own[which].h : 0;
        CHECK(area == dw * dh, "GamePad layout %d: its parts cover %u of %u pixels", layout, area, dw * dh);

        unsigned tx, ty;
        if (shown[1]) {
            const Rect &b = r[1];
            // the corner pixels of the rect land on the screen's corners, turned with the picture: counter-clockwise the rect's top left is
            // the screen's top right, clockwise its bottom left
            const unsigned cx[4] = {b.x, b.x + b.w - 1, b.x, b.x + b.w - 1}, cy[4] = {b.y, b.y, b.y + b.h - 1, b.y + b.h - 1};
            for (int c = 0; c < 4; c++) {
                const unsigned want_x = (b.turn == 3 ? (c >> 1) == 0 : b.turn == 1 ? (c >> 1) == 1 : (c & 1) == 1) ? 319 : 0;
                const unsigned want_y = (b.turn == 3 ? (c & 1) == 1 : b.turn == 1 ? (c & 1) == 0 : (c >> 1) == 1) ? 239 : 0;
                CHECK(screens::pad_touch(layout, cx[c], cy[c], dw, dh, tx, ty) && tx == want_x && ty == want_y,
                      "GamePad layout %d: corner %d is %u,%u, not %u,%u", layout, c, tx, ty, want_x, want_y);
            }
            if (b.turn) {  // a touch a little right of the rect's middle moves the point the way the picture is turned
                unsigned mx, my, rx, ry;
                screens::pad_touch(layout, b.x + b.w / 2, b.y + b.h / 2, dw, dh, mx, my);
                screens::pad_touch(layout, b.x + b.w / 2 + 20, b.y + b.h / 2, dw, dh, rx, ry);
                CHECK(rx == mx && (b.turn == 3 ? ry > my : ry < my), "GamePad layout %d: a touch to the right goes to %u,%u from %u,%u", layout, rx, ry, mx, my);
            }
            CHECK(!screens::pad_touch(layout, b.x + b.w, b.y, dw, dh, tx, ty), "GamePad layout %d: a touch right of the bottom screen counts", layout);
            if (b.x) CHECK(!screens::pad_touch(layout, b.x - 1, b.y, dw, dh, tx, ty), "GamePad layout %d: a touch left of the bottom screen counts", layout);
            if (b.y) CHECK(!screens::pad_touch(layout, b.x, b.y - 1, dw, dh, tx, ty), "GamePad layout %d: a touch above the bottom screen counts", layout);
        } else {
            for (unsigned y = 0; y < dh; y += 7)
                for (unsigned x = 0; x < dw; x += 7) CHECK(!screens::pad_touch(layout, x, y, dw, dh, tx, ty), "GamePad layout %d touches at %u,%u", layout, x, y);
        }
    }

    // the menu's TV line: every layout once each way round, back where it started; a number no layout has goes to the first
    for (int dir : {1, -1}) {
        bool seen[screens::kTvLayouts] = {};
        int layout = 0;
        for (int i = 0; i < screens::kTvLayouts; i++) {
            CHECK(layout >= 0 && layout < screens::kTvLayouts && !seen[layout], "the TV line (step %d) comes to %d twice", dir, layout);
            if (layout >= 0 && layout < screens::kTvLayouts) seen[layout] = true;
            layout = screens::next_tv_layout(layout, dir);
        }
        CHECK(layout == 0, "the TV line (step %d) ends at %d", dir, layout);
    }
    CHECK(screens::next_tv_layout(9, 1) == screens::kTvOrder[0], "an unknown layout steps to %d", screens::next_tv_layout(9, 1));

    for (int dir : {1, -1}) {
        bool seen[screens::kPadLayouts] = {};
        int layout = 0;
        for (int i = 0; i < screens::kPadLayouts; i++) {
            CHECK(layout >= 0 && layout < screens::kPadLayouts && !seen[layout], "the GamePad line (step %d) comes to %d twice", dir, layout);
            if (layout >= 0 && layout < screens::kPadLayouts) seen[layout] = true;
            layout = screens::next_pad_layout(layout, dir);
        }
        CHECK(layout == 0, "the GamePad line (step %d) ends at %d", dir, layout);
    }
    CHECK(screens::next_pad_layout(1, 1) == 4 && screens::next_pad_layout(4, -1) == 1,
          "the GamePad 16:9 choice must follow the top screen without renumbering saved layouts");
    CHECK(screens::next_pad_layout(99, 1) == screens::kPadOrder[0], "an unknown GamePad layout steps to %d", screens::next_pad_layout(99, 1));

    for (bool cap : {false, true})
        for (bool states : {false, true})
            for (bool reload : {false, true}) {
                const wiiu::overlay::Rows modern(cap, states, true, reload);
                const wiiu::overlay::Rows classic(cap, states, false, reload);
                CHECK(classic.count() == 10 + cap + 2 * states, "classic menu rows shifted");
                CHECK(classic.keyboard == -1 && modern.keyboard == modern.smooth + 1 && modern.states == modern.keyboard + 1,
                      "the keyboard row is not between the screen filter and the actions");
                CHECK(modern.restore == modern.backup + 1 && modern.quit == modern.restore + 1 + reload,
                      "backup, restore and quit rows overlap");
                CHECK(modern.restart == (reload ? modern.quit - 1 : -1), "restart visibility is wrong");
                const wiiu::overlay::Rows syncing(cap, states, true, reload, true);
                CHECK(modern.sync == -1 && syncing.sync == syncing.restore + 1 && syncing.count() == modern.count() + 1 &&
                          syncing.restart == (reload ? syncing.sync + 1 : -1) && syncing.height() > 8,
                      "the 3dssavesync row is misplaced");
                CHECK(modern.network == modern.states + 2 * states, "checkpoint controls overlap another action");
                for (int row = 0; row < modern.count(); ++row) {
                    const int middle = (int)(modern.top(row) + modern.height() / 2);
                    CHECK(modern.hit(427, middle) == row, "tap missed menu row %d", row);
                    CHECK(modern.hit(814, middle) < 0, "tap outside the panel selected row %d", row);
                    CHECK(modern.hit(427, (int)(modern.top(row) + modern.height() + 2)) < 0,
                          "tap in a gap selected an action after row %d", row);
                }
            }

    // the Wii Remote's pointer touches the bottom screen where the TV shows it, corner to corner, and nothing elsewhere
    for (int layout = 0; layout < screens::kTvLayouts; layout++)
        for (uint32_t tw : {1280u, 1920u}) {
            const uint32_t th = tw * 9 / 16;
            screens::Rect b;
            uint32_t x, y;
            const bool shown = screens::tv_rect(layout, 1, tw, th, b);
            if (!shown) {
                for (uint32_t py = 0; py < th; py += 37)
                    for (uint32_t px = 0; px < tw; px += 41) CHECK(!screens::tv_touch(layout, px, py, tw, th, x, y), "TV %d touched without the bottom screen", layout);
                continue;
            }
            // a quarter turn puts another of the screen's corners at the rect's own
            const uint32_t cx = b.turn == 3 ? 319 : 0, cy = b.turn == 1 ? 239 : 0;
            CHECK(screens::tv_touch(layout, b.x, b.y, tw, th, x, y) && x == cx && y == cy, "TV %d pointer corner %u,%u", layout, x, y);
            CHECK(screens::tv_touch(layout, b.x + b.w - 1, b.y + b.h - 1, tw, th, x, y) && x == 319 - cx && y == 239 - cy, "TV %d far corner %u,%u", layout, x, y);
            CHECK(!screens::tv_touch(layout, b.x + b.w, b.y, tw, th, x, y), "TV %d touched right of the bottom screen", layout);
            if (b.y) CHECK(!screens::tv_touch(layout, b.x, b.y - 1, tw, th, x, y), "TV %d touched above the bottom screen", layout);
        }

    if (failures) {
        printf("%d checks failed\n", failures);
        return 1;
    }
    printf("screen layouts: all TV and GamePad layouts right\n");
    return 0;
}
