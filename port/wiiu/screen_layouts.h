// Where the 3DS's two screens go on the Wii U's TV and GamePad: the options menu's TV and GAMEPAD lines (settings.ini's tv_layout and
// pad_layout), which split the screens either way between the two or put both on one, as the Wii U's DS Virtual Console lets a player do.
// Only arithmetic, so tools/test_screen_layouts.cpp can check every layout on every screen size.
#pragma once
#include <algorithm>
#include <cstdint>

namespace screens {
struct Rect {
    uint32_t x, y, w, h;
    // How the screen is turned inside the rect: 0 upright, 1 a quarter turn clockwise, 3 a quarter turn counter-clockwise. A turned screen's
    // rect is as tall as the screen is wide. Book-style games (Brain Age) draw their pictures sideways for a 3DS held like a book.
    uint32_t turn = 0;
};

// A point of a rect, as fractions of its width and height, as the same point of the screen shown in it (fractions of the screen's own width and
// height): draw_screen and pad_touch both use this, so a touch lands where the picture is.
inline void screen_point(uint32_t turn, float dx, float dy, float &sx, float &sy) {
    if (turn == 3) sx = 1 - dy, sy = dx;       // counter-clockwise: the screen's top edge is on the left
    else if (turn == 1) sx = dy, sy = 1 - dx;  // clockwise: its top edge is on the right
    else sx = dx, sy = dy;
}

// The TV's layouts as settings.ini numbers them: builds already given out hold 0-3, so those added later come after them, and the menu
// steps through them in its own order (kTvOrder): either screen alone, then both.
// 0 the top screen alone, 1 side by side, 2 the top above the bottom, 3 the top large and the bottom at half its scale beside its lower half,
// 4 the bottom screen alone, 5 the bottom large and the top at half its scale beside its upper half, 6 the top screen stretched to fill the
// TV, 16:9 (players asked, 2026-11-16), 7 and 8 both turned a quarter, as the GamePad's book layouts 6 and 7
constexpr int kTvLayouts = 9;
constexpr int kTvOrder[kTvLayouts] = {0, 6, 4, 1, 2, 3, 5, 7, 8};

// a 3DS held like a book on a display of dw x dh: each screen turned, 240 wide, the top 400 tall and the bottom 320, centred on one line as
// on the 3DS; `right` the touch screen on the right (turned counter-clockwise), else on the left (clockwise). The part of the display a screen
// has is its half, split between the two.
inline void book_rect(bool right, int which, uint32_t dw, uint32_t dh, Rect &r, Rect &own) {
    const float k = std::min(dw / 480.0f, dh / 400.0f);
    const uint32_t w = (uint32_t)(240 * k), th = (uint32_t)(400 * k), bh = (uint32_t)(320 * k), x0 = (dw - 2 * w) / 2;
    const bool first = (which == 0) == right;  // the screen on the left
    r = Rect{first ? x0 : x0 + w, (dh - (which ? bh : th)) / 2, w, which ? bh : th, right ? 3u : 1u};
    own = first ? Rect{0, 0, x0 + w, dh} : Rect{x0 + w, 0, dw - x0 - w, dh};
}
inline int next_tv_layout(int layout, int dir) {
    int at = 0;
    while (at < kTvLayouts - 1 && kTvOrder[at] != layout) at++;
    return kTvOrder[(at + dir + kTvLayouts) % kTvLayouts];
}

// where screen `which` (0 the top, 1 the bottom) goes on a TV of tw x th; false where the layout leaves it off the TV
inline bool tv_rect(int layout, int which, uint32_t tw, uint32_t th, Rect &r) {
    auto fit = [&](float w, float h) { return std::min(tw / w, th / h); };  // the scale of a w x h arrangement that fills the TV one way
    switch (layout) {
    case 1: {  // side by side: 720x240
        const float k = fit(720, 240);
        const uint32_t x0 = (uint32_t)((tw - 720 * k) / 2), y = (uint32_t)((th - 240 * k) / 2);
        r = which == 0 ? Rect{x0, y, (uint32_t)(400 * k), (uint32_t)(240 * k)} : Rect{x0 + (uint32_t)(400 * k), y, (uint32_t)(320 * k), (uint32_t)(240 * k)};
        return true;
    }
    case 2: {  // the top screen above the bottom one: 400x480
        const float k = fit(400, 480);
        const uint32_t y0 = (uint32_t)((th - 480 * k) / 2);
        r = which == 0 ? Rect{(uint32_t)((tw - 400 * k) / 2), y0, (uint32_t)(400 * k), (uint32_t)(240 * k)}
                       : Rect{(uint32_t)((tw - 320 * k) / 2), y0 + (uint32_t)(240 * k), (uint32_t)(320 * k), (uint32_t)(240 * k)};
        return true;
    }
    case 3: {  // the top screen large, the bottom one at half its scale beside its lower half: 560x240
        const float k = fit(560, 240);
        const uint32_t x0 = (uint32_t)((tw - 560 * k) / 2), y = (uint32_t)((th - 240 * k) / 2);
        r = which == 0 ? Rect{x0, y, (uint32_t)(400 * k), (uint32_t)(240 * k)}
                       : Rect{x0 + (uint32_t)(400 * k), y + (uint32_t)(120 * k), (uint32_t)(160 * k), (uint32_t)(120 * k)};
        return true;
    }
    case 6:  // the top screen alone, filling the TV
        if (which) return false;
        r = Rect{0, 0, tw, th};
        return true;
    case 4:  // the bottom screen alone, as tall as the TV
        if (!which) return false;
        r = Rect{(tw - th * 4 / 3) / 2, 0, th * 4 / 3, th};
        return true;
    case 5: {  // the bottom screen large, the top one at half its scale beside its upper half: 520x240
        const float k = fit(520, 240);
        const uint32_t x0 = (uint32_t)((tw - 520 * k) / 2), y = (uint32_t)((th - 240 * k) / 2);
        r = which == 1 ? Rect{x0, y, (uint32_t)(320 * k), (uint32_t)(240 * k)} : Rect{x0 + (uint32_t)(320 * k), y, (uint32_t)(200 * k), (uint32_t)(120 * k)};
        return true;
    }
    case 7:
    case 8: {  // held like a book
        Rect own;
        book_rect(layout == 7, which, tw, th, r, own);
        return true;
    }
    default:  // the top screen alone, as tall as the TV
        if (which) return false;
        r = Rect{(tw - th * 5 / 3) / 2, 0, th * 5 / 3, th};
        return true;
    }
}

// The GamePad's layouts: 0 the bottom screen, which it touches, 1 the top screen, 2 both at the 3DS's own size, the top above the bottom,
// 3 both side by side, as large as they fit, 4 the top screen stretched to fill the GamePad, 5 the top screen large and the bottom one at half
// its scale beside its lower half, as the TV's layout 3, 6 both turned a quarter counter-clockwise side by side, the top on the left: a 3DS held
// like a book with the touch screen on the right (Brain Age), 7 the same the other way round, the touch screen on the left (players asked,
// 2026-12-17), 8 the bottom screen large and the top one at half its scale beside its upper half, as the TV's layout 5, 9 the bottom screen
// stretched to fill the GamePad: a touch still lands on the point under it, as the stretch is the same both ways.
// Where screen `which` goes on a GamePad of dw x dh (854x480), and the part of the GamePad that
// screen alone has, which is painted around it when it's drawn (black, or the game's bezel picture); false where the layout leaves it off.
constexpr int kPadLayouts = 10;
constexpr int kPadOrder[kPadLayouts] = {0, 9, 1, 4, 2, 3, 5, 8, 6, 7};
inline int next_pad_layout(int layout, int dir) {
    int at = 0;
    while (at < kPadLayouts - 1 && kPadOrder[at] != layout) at++;
    return kPadOrder[(at + dir + kPadLayouts) % kPadLayouts];
}
inline bool pad_rect(int layout, int which, uint32_t dw, uint32_t dh, Rect &r, Rect &own) {
    switch (layout) {
    case 4:  // the top screen alone, filling the GamePad
        if (which) return false;
        r = own = Rect{0, 0, dw, dh};
        return true;
    case 1:  // the top screen, twice the 3DS's size
        if (which) return false;
        r = Rect{(dw - 800) / 2, (dh - 480) / 2, 800, 480};
        own = Rect{0, 0, dw, dh};
        return true;
    case 2:  // both at the 3DS's own size
        r = which ? Rect{(dw - 320) / 2, dh / 2, 320, 240} : Rect{(dw - 400) / 2, dh / 2 - 240, 400, 240};
        own = which ? Rect{0, dh / 2, dw, dh - dh / 2} : Rect{0, 0, dw, dh / 2};
        return true;
    case 3: {  // side by side, as the TV's layout 1: 720x240 scaled to the GamePad's width
        const float k = std::min(dw / 720.0f, dh / 240.0f);
        const uint32_t tw = (uint32_t)(400 * k), bw = (uint32_t)(320 * k), h = (uint32_t)(240 * k), x0 = (dw - tw - bw) / 2, y = (dh - h) / 2;
        r = which ? Rect{x0 + tw, y, bw, h} : Rect{x0, y, tw, h};
        own = which ? Rect{x0 + tw, 0, dw - x0 - tw, dh} : Rect{0, 0, x0 + tw, dh};
        return true;
    }
    case 5: {  // the top screen large, the bottom one at half its scale beside its lower half: 560x240 scaled to the GamePad
        const float k = std::min(dw / 560.0f, dh / 240.0f);
        const uint32_t tw = (uint32_t)(400 * k), th = (uint32_t)(240 * k), bw = (uint32_t)(160 * k), bh = (uint32_t)(120 * k);
        const uint32_t x0 = (dw - tw - bw) / 2, y = (dh - th) / 2;
        r = which ? Rect{x0 + tw, y + th - bh, bw, bh} : Rect{x0, y, tw, th};
        own = which ? Rect{x0 + tw, 0, dw - x0 - tw, dh} : Rect{0, 0, x0 + tw, dh};
        return true;
    }
    case 8: {  // the bottom screen large, the top one at half its scale beside its upper half: 520x240 scaled to the GamePad
        const float k = std::min(dw / 520.0f, dh / 240.0f);
        const uint32_t bw = (uint32_t)(320 * k), bh = (uint32_t)(240 * k), tw = (uint32_t)(200 * k), th = (uint32_t)(120 * k);
        const uint32_t x0 = (dw - bw - tw) / 2, y = (dh - bh) / 2;
        r = which ? Rect{x0, y, bw, bh} : Rect{x0 + bw, y, tw, th};
        own = which ? Rect{0, 0, x0 + bw, dh} : Rect{x0 + bw, 0, dw - x0 - bw, dh};
        return true;
    }
    case 9:  // the bottom screen alone, filling the GamePad
        if (!which) return false;
        r = own = Rect{0, 0, dw, dh};
        return true;
    case 6:
    case 7:  // held like a book
        book_rect(layout == 6, which, dw, dh, r, own);
        return true;
    default:  // the bottom screen, twice the 3DS's size
        if (!which) return false;
        r = Rect{(dw - 640) / 2, (dh - 480) / 2, 640, 480};
        own = Rect{0, 0, dw, dh};
        return true;
    }
}

// the Wii Remote's pointer at TV pixel (x, y) as the bottom screen's point (tx, ty) in its 320x240; false where the TV doesn't show the
// bottom screen there
inline bool tv_touch(int layout, uint32_t x, uint32_t y, uint32_t tw, uint32_t th, uint32_t &tx, uint32_t &ty) {
    Rect r;
    if (!tv_rect(layout, 1, tw, th, r) || x < r.x || x >= r.x + r.w || y < r.y || y >= r.y + r.h) return false;
    if (r.turn) {  // held like a book: as pad_touch, by the pixel's centre
        float sx, sy;
        screen_point(r.turn, (x - r.x + 0.5f) / r.w, (y - r.y + 0.5f) / r.h, sx, sy);
        tx = std::min((uint32_t)(sx * 320), 319u);
        ty = std::min((uint32_t)(sy * 240), 239u);
        return true;
    }
    tx = (x - r.x) * 320 / r.w;
    ty = (y - r.y) * 240 / r.h;
    return true;
}

// a touch at GamePad pixel (x, y) as the bottom screen's point (tx, ty) in its 320x240; false where the GamePad doesn't show the bottom screen
inline bool pad_touch(int layout, uint32_t x, uint32_t y, uint32_t dw, uint32_t dh, uint32_t &tx, uint32_t &ty) {
    Rect r, own;
    if (!pad_rect(layout, 1, dw, dh, r, own) || x < r.x || x >= r.x + r.w || y < r.y || y >= r.y + r.h) return false;
    if (!r.turn && r.w >= 320 && r.h >= 240) {  // as before; a turned or smaller screen goes by pixel centres, so its far corner is reachable
        tx = (x - r.x) * 320 / r.w;
        ty = (y - r.y) * 240 / r.h;
        return true;
    }
    float sx, sy;  // the pixel's centre, so the four corner pixels land on the screen's corners whichever way it's turned
    screen_point(r.turn, (x - r.x + 0.5f) / r.w, (y - r.y + 0.5f) / r.h, sx, sy);
    tx = std::min((uint32_t)(sx * 320), 319u);
    ty = std::min((uint32_t)(sy * 240), 239u);
    return true;
}
}  // namespace screens
