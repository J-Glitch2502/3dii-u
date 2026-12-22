// The options menu's pages (overlay_menu.h)
#include "overlay_menu.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "screen_layouts.h"

namespace overlay {
namespace {
constexpr Colour hex(uint32_t v) { return {(v >> 16 & 255) / 255.0f, (v >> 8 & 255) / 255.0f, (v & 255) / 255.0f}; }
constexpr Colour mix(Colour a, Colour b, float f) { return {a.r + (b.r - a.r) * f, a.g + (b.g - a.g) * f, a.b + (b.b - a.b) * f}; }
constexpr Colour k_white = hex(0xffffff), k_black = hex(0), k_text = hex(0x3e4147), k_note = hex(0x5d636b), k_teal = hex(0x137d86), k_frame = hex(0x1fc3c8);
constexpr Colour k_top_screen = hex(0x2a9aa0), k_bottom_screen = hex(0xe8b030), k_shade = hex(0x5a606e);

constexpr const char *k_pages[kPages] = {"Game", "Screens", "Saves", "Online", "System", "Exit"};
constexpr Colour k_colours[kPages] = {hex(0xb7c800), hex(0xe8a200), hex(0xa80060), hex(0x1858a8), hex(0xc80022), hex(0xa1451c)};
constexpr const char *k_labels[kItems] = {
    "Game speed", "Volume", "Frame limit", "TV display", "GamePad display", "Resolution", "Screen filter", "FPS counter",
    "Save state", "Load state", "Back up save to SD card", "Restore newest backup",
    "Wireless communication", "Connect to server", "Browse public rooms", "Room, players and chat", "Server settings",
    "Language", "Keyboard", "Restart game", "Return to Wii U Menu"};

bool adjustable(Item i) {
    return i == Speed || i == Volume || i == Limit || i == Resolution || i == Filter || i == Fps || i == Wireless || i == Language || i == Keyboard;
}
bool asks(Item i) { return i == Restore || i == Restart || i == Quit; }

// where things are
constexpr float kPanelTop = 46, kPanelBottom = 364, kListLeft = 338, kListRight = 780, kRow = 54;
constexpr float kIcons = 233, kIconStep = 111;  // the row of small icons: the first one's middle, and from one to the next
constexpr float kCloseW = 158, kCloseH = 112, kBackW = 128, kBackH = 88;
constexpr float kCellX = 70, kCellY = 78, kCellW = 136, kCellH = 143, kCellStepX = 144, kCellStepY = 153;
constexpr int kColumns = 5;
constexpr float kGo[4] = {247, 286, 607, 350};  // a question's button
float row_gap(int count) { return (kPanelBottom - kPanelTop - count * kRow) / (count + 1); }
float row_top(int row, int count) { return kPanelTop + row_gap(count) * (row + 1) + kRow * row; }

int cells(int sub) { return sub == ChooseTv ? screens::kTvLayouts : screens::kPadLayouts; }

void go_page(State &s, int step) { s.page = (uint8_t)((s.page + step + kPages) % kPages), s.row = 0; }

Event open(State &s, const Features &f, int tv, int pad) {  // A on a line
    const Item item = chosen(s, f);
    if (item == Tv || item == Pad) {
        s.sub = item == Tv ? ChooseTv : ChoosePad;
        s.cell = 0;
        for (int i = 0; i < cells(s.sub); i++) {
            State at = s;
            at.cell = (uint8_t)i;
            if (layout_of(at) == (item == Tv ? tv : pad)) s.cell = (uint8_t)i;
        }
        return {Event::Moved, item, 0};
    }
    if (asks(item)) {
        s.sub = Confirm;
        return {Event::Moved, item, 0};
    }
    if (item == Speed || item == Volume) return {};  // only left and right
    return {adjustable(item) ? Event::Change : Event::Act, item, 1};
}
Event accept(State &s, const Features &f) {  // A on a subpage
    const Event e{s.sub == Confirm ? Event::Act : Event::Pick, chosen(s, f), s.sub == Confirm ? 0 : layout_of(s)};
    s.sub = Main;
    return e;
}
}  // namespace

Lines lines(int page, const Features &f) {
    Lines l{};
    const auto add = [&](Item i, bool has = true) {
        if (has) l.item[l.count++] = i;
    };
    switch (page) {
    case PageGame: add(Speed), add(Volume), add(Limit, f.cap); break;
    case PageScreens: add(Tv), add(Pad), add(Resolution), add(Filter), add(Fps); break;
    case PageSaves: add(SaveState, f.resumable), add(LoadState, f.resumable), add(Backup), add(Restore); break;
    case PageOnline: add(Wireless), add(Connect), add(Rooms), add(Room), add(Server); break;
    case PageSystem: add(Language), add(Keyboard); break;
    default: add(Restart, f.restart), add(Quit); break;
    }
    return l;
}

Item chosen(const State &s, const Features &f) {
    const Lines l = lines(s.page, f);
    return s.row < l.count ? l.item[s.row] : NoItem;
}

int layout_of(const State &s) {
    return s.sub == ChooseTv ? screens::kTvOrder[s.cell % screens::kTvLayouts] : screens::kPadOrder[s.cell % screens::kPadLayouts];
}

const char *layout_name(bool tv, int layout) {
    static constexpr const char *k_tv[screens::kTvLayouts] = {"Top screen", "Side by side", "Stacked", "Big top, small bottom", "Bottom screen",
                                                              "Big bottom, small top", "Top screen, stretched", "Book, touch right", "Book, touch left"};
    static constexpr const char *k_pad[screens::kPadLayouts] = {"Bottom screen", "Top screen", "Stacked", "Side by side", "Top screen, stretched",
                                                                "Big top, small bottom", "Book, touch right", "Book, touch left",
                                                                "Big bottom, small top", "Bottom screen, stretched"};
    return tv ? k_tv[layout % screens::kTvLayouts] : k_pad[layout % screens::kPadLayouts];
}

Event press(State &s, const Features &f, Button b, int tv, int pad) {
    if (s.sub == Confirm) {
        if (b == Button::A) return accept(s, f);
        if (b != Button::B) return {};
        s.sub = Main;
        return {Event::Moved};
    }
    if (s.sub != Main) {
        const int count = cells(s.sub);
        int to = s.cell;
        switch (b) {
        case Button::Left: to = (to + count - 1) % count; break;
        case Button::Right: to = (to + 1) % count; break;
        case Button::Up: to -= kColumns; break;
        case Button::Down: to += kColumns; break;
        case Button::A: return accept(s, f);
        case Button::B: s.sub = Main; return {Event::Moved};
        default: return {};
        }
        if (to < 0 || to >= count || to == s.cell) return {};
        s.cell = (uint8_t)to;
        return {Event::Moved};
    }
    const int count = lines(s.page, f).count;
    const Item item = chosen(s, f);
    switch (b) {
    case Button::Up: s.row = (uint8_t)((s.row + count - 1) % count); break;
    case Button::Down: s.row = (uint8_t)((s.row + 1) % count); break;
    case Button::Left:
    case Button::Right:
        if (adjustable(item)) return {Event::Change, item, b == Button::Right ? 1 : -1};
        go_page(s, b == Button::Right ? 1 : -1);  // a line with nothing to change: a Wii Remote has no L and R
        break;
    case Button::Previous: go_page(s, -1); break;
    case Button::Next: go_page(s, 1); break;
    case Button::A: return open(s, f, tv, pad);
    case Button::B: return {Event::Close};
    }
    return {Event::Moved};
}

bool on_back(float x, float y) { return x < kBackW && y >= kHeight - kBackH; }

Event touch(State &s, const Features &f, float x, float y, float split, int tv, int pad) {
    if (s.sub != Main) {
        if (on_back(x, y)) return press(s, f, Button::B, tv, pad);
        if (s.sub == Confirm) return x >= kGo[0] && x < kGo[2] && y >= kGo[1] && y < kGo[3] ? accept(s, f) : Event{};
        for (int i = 0; i < cells(s.sub); i++) {
            const float x0 = kCellX + i % kColumns * kCellStepX, y0 = kCellY + i / kColumns * kCellStepY;
            if (x < x0 || x >= x0 + kCellW || y < y0 || y >= y0 + kCellH) continue;
            if (s.cell == i) return accept(s, f);
            s.cell = (uint8_t)i;  // the first tap looks, the second takes it
            return {Event::Moved};
        }
        return {};
    }
    if (x < kCloseW && y >= kHeight - kCloseH) return {Event::Close};
    if (y >= kPanelBottom) {  // the small icons
        const int page = (int)std::floor((x - kIcons + kIconStep / 2) / kIconStep);
        if (page < 0 || page >= kPages || page == s.page) return {};
        s.page = (uint8_t)page, s.row = 0;
        return {Event::Moved};
    }
    if (y >= 124 && y < 286 && (x < 76 || x >= 784)) {  // the arrows at the sides
        go_page(s, x < 76 ? -1 : 1);
        return {Event::Moved};
    }
    const int count = lines(s.page, f).count;
    if (x < kListLeft || x >= kListRight) return {};
    for (int i = 0; i < count; i++) {
        const float y0 = row_top(i, count);
        if (y < y0 || y >= y0 + kRow) continue;
        if (s.row != i) {  // chosen before anything happens, so a stray tap does nothing
            s.row = (uint8_t)i;
            return {Event::Moved};
        }
        const Item item = chosen(s, f);
        if (adjustable(item)) return {Event::Change, item, x < split ? -1 : 1};
        return open(s, f, tv, pad);
    }
    return {};
}

// ---------------------------------------------------------------- drawing

namespace {
constexpr float kDisk = 31.0f / 64;  // the disk's radius in its cell
void flat(Canvas &c, float x0, float y0, float x1, float y1, Colour k, float alpha = 1) { c.piece(art::Disk, x0, y0, x1, y1, 0.5f, 0.5f, 0.5f, 0.5f, k, k, alpha); }
void ramp(Canvas &c, float x0, float y0, float x1, float y1, Colour top, Colour bottom, float alpha = 1) {
    c.piece(art::Ramp, x0, y0, x1, y1, 0.5f, 0.5f / 64, 0.5f, 63.5f / 64, top, bottom, alpha);
}

enum Corners { TopLeft = 1, TopRight = 2, BottomLeft = 4, BottomRight = 8, All = 15 };
// a rectangle with round corners, from one colour at its top to another at its foot: the corners' rows in a few bands of one colour each
void round(Canvas &c, float x0, float y0, float x1, float y1, float r, Colour top, Colour bottom, float alpha = 1, int corners = All) {
    r = std::min({r, (x1 - x0) / 2, (y1 - y0) / 2});
    const bool even = !memcmp(&top, &bottom, sizeof top);
    const int bands = even ? 1 : std::clamp((int)(r / 6), 2, 6);
    for (const bool foot : {false, true}) {
        const bool left = corners & (foot ? BottomLeft : TopLeft), right = corners & (foot ? BottomRight : TopRight);
        for (int i = 0; i < bands; i++) {
            const float a = (float)i / bands, b = (float)(i + 1) / bands;
            const float ya = foot ? y1 - r + r * a : y0 + r * a, yb = foot ? y1 - r + r * b : y0 + r * b;
            const float va = foot ? 0.5f + kDisk * a : 0.5f - kDisk * (1 - a), vb = foot ? 0.5f + kDisk * b : 0.5f - kDisk * (1 - b);
            const Colour k = mix(top, bottom, ((ya + yb) / 2 - y0) / (y1 - y0));
            if (left) c.piece(art::Disk, x0, ya, x0 + r, yb, 0.5f - kDisk, va, 0.5f, vb, k, k, alpha);
            if (right) c.piece(art::Disk, x1 - r, ya, x1, yb, 0.5f, va, 0.5f + kDisk, vb, k, k, alpha);
            flat(c, left ? x0 + r : x0, ya, right ? x1 - r : x1, yb, k, alpha);
        }
    }
    if (y1 - y0 > 2 * r) ramp(c, x0, y0 + r, x1, y1 - r, mix(top, bottom, r / (y1 - y0)), mix(top, bottom, 1 - r / (y1 - y0)), alpha);
}
void round(Canvas &c, float x0, float y0, float x1, float y1, float r, Colour k, float alpha = 1, int corners = All) { round(c, x0, y0, x1, y1, r, k, k, alpha, corners); }

// a soft shadow reaching `spread` past a rectangle with corners of r
void shadow(Canvas &c, float x0, float y0, float x1, float y1, float r, float spread, float alpha) {
    x0 -= spread, y0 -= spread, x1 += spread, y1 += spread;
    const float s = std::min({r + 2 * spread, (x1 - x0) / 2, (y1 - y0) / 2});
    const float xs[4] = {x0, x0 + s, x1 - s, x1}, ys[4] = {y0, y0 + s, y1 - s, y1}, t[4] = {0, 0.5f, 0.5f, 1};
    for (int j = 0; j < 3; j++)
        for (int i = 0; i < 3; i++)
            if (xs[i + 1] > xs[i] && ys[j + 1] > ys[j]) c.piece(art::Shadow, xs[i], ys[j], xs[i + 1], ys[j + 1], t[i], t[j], t[i + 1], t[j + 1], k_shade, k_shade, alpha);
}

void picture(Canvas &c, art::Piece p, float x, float y, float w, float h, Colour black, Colour white, float alpha = 1, bool mirrored = false) {
    c.piece(p, x - w / 2, y - h / 2, x + w / 2, y + h / 2, mirrored ? 1 : 0, 0, mirrored ? 0 : 1, 1, black, white, alpha);
}
void icon(Canvas &c, int which, float x, float y, float size, Colour k, Colour white = k_white, float alpha = 1) {
    picture(c, (art::Piece)(which <= art::Exit && size <= 60 ? which + art::GameSmall : which), x, y, size, size, k, white, alpha);
}
void triangle(Canvas &c, float x, float y, float size, bool left, Colour k) { picture(c, art::Triangle, x, y, size, size, k, k, 1, left); }

void centred(Canvas &c, const char *s, float x, float y, float size, Colour k) { c.text(s, x - c.text_width(s, size) / 2, y, size, k); }
std::string fitted(Canvas &c, std::string s, float size, float most) {
    if (c.text_width(s.c_str(), size) <= most) return s;
    while (!s.empty() && c.text_width((s + "...").c_str(), size) > most) {
        size_t end = s.size() - 1;
        while (end && ((unsigned char)s[end] & 0xc0) == 0x80) --end;
        s.resize(end);
    }
    return s + "...";
}

void brackets(Canvas &c, float x0, float y0, float x1, float y1) {  // the chosen one's frame: its four corners
    constexpr float out = 4, thick = 5, len = 18, r = 2.5f;
    x0 -= out, y0 -= out, x1 += out, y1 += out;
    for (const float y : {y0, y1 - thick}) {
        round(c, x0, y, x0 + len, y + thick, r, k_frame);
        round(c, x1 - len, y, x1, y + thick, r, k_frame);
    }
    for (const float x : {x0, x1 - thick}) {
        round(c, x, y0, x + thick, y0 + len, r, k_frame);
        round(c, x, y1 - len, x + thick, y1, r, k_frame);
    }
}

void key(Canvas &c, art::Piece p, float x, float y, float size) { picture(c, p, x, y, size, size * 58 / 55, k_black, k_white); }

void heading(Canvas &c, int page, const std::string &title) {
    const Colour k = k_colours[page], top = mix(k, k_white, 0.12f), foot = mix(k, k_white, 0.3f);
    ramp(c, 0, 0, kWidth, kHeight, hex(0xf3f4f3), hex(0xe6e8e8));
    c.piece(art::Curve, 0, 47, kWidth, 67, 0, 0, 1, 1, k_shade, k_shade, 0.3f);
    c.piece(art::Curve, 0, 45, kWidth, 65, 0, 0, 1, 1, k_white, k_white, 0.8f);
    ramp(c, 0, 0, kWidth, 43, top, foot);
    c.piece(art::Curve, 0, 43, kWidth, 63, 0, 0, 1, 1, foot, foot, 1);
    round(c, 0, 0, 94, 58, 40, k_white, 0.85f, BottomRight);
    icon(c, page, 44, 27, 45, k);
    const std::string t = fitted(c, title, 28, 620);
    centred(c, t.c_str(), kWidth / 2 + 1, 11, 28, mix(k, k_black, 0.35f));
    centred(c, t.c_str(), kWidth / 2, 10, 28, k_white);
}
void back(Canvas &c, const char *word) {
    shadow(c, -40, kHeight - kBackH, kBackW, kHeight + 40, 44, 5, 0.5f);
    round(c, 0, kHeight - kBackH, kBackW, kHeight, 44, hex(0xfcfdfc), 1, TopRight);
    icon(c, art::Back, 44, 420, 52, hex(0x5d636b));
    key(c, art::KeyB, 87, 421, 30);
    centred(c, word, 62, 445, 21, k_text);
}
void legend(Canvas &c) {
    float x = kWidth - 70;
    for (const auto &[name, k] : {std::pair<const char *, Colour>{"Bottom screen", k_bottom_screen}, {"Top screen", k_top_screen}}) {
        x -= c.text_width(name, 21);
        c.text(name, x, 436, 21, k_note);
        round(c, x - 24, 439, x - 8, 455, 3, k);
        x -= 46;
    }
}

void draw_chooser(Canvas &c, const State &s) {
    const bool tv = s.sub == ChooseTv;
    heading(c, PageScreens, tv ? "TV display" : "GamePad display");
    for (int i = 0; i < cells(s.sub); i++) {
        const float x = kCellX + i % kColumns * kCellStepX, y = kCellY + i / kColumns * kCellStepY;
        State at = s;
        at.cell = (uint8_t)i;
        const int layout = layout_of(at);
        shadow(c, x, y + 3, x + kCellW, y + kCellH + 3, 20, 4, 0.55f);
        round(c, x, y, x + kCellW, y + kCellH, 20, k_white, hex(0xe2e5e1));
        const float px = x + 10, py = y + 11, k = 116 / kWidth;  // the display, in small
        flat(c, px, py, px + 116, py + 65, hex(0x434a50));
        for (int which = 0; which < 2; which++) {
            screens::Rect r, own;
            if (!(tv ? screens::tv_rect(layout, which, (uint32_t)kWidth, (uint32_t)kHeight, r) : screens::pad_rect(layout, which, (uint32_t)kWidth, (uint32_t)kHeight, r, own))) continue;
            flat(c, px + r.x * k + 0.75f, py + r.y * k + 0.75f, px + (r.x + r.w) * k - 0.75f, py + (r.y + r.h) * k - 0.75f, which ? k_bottom_screen : k_top_screen);
        }
        std::string name = layout_name(tv, layout), first = name;  // on two lines if it doesn't fit one
        while (c.text_width(first.c_str(), 19) > kCellW - 12 && first.find(' ') != std::string::npos) first.resize(first.find_last_of(' '));
        centred(c, first.c_str(), x + kCellW / 2, y + 82, 19, k_text);
        if (first.size() < name.size()) centred(c, name.c_str() + first.size() + 1, x + kCellW / 2, y + 102, 19, k_text);
        if (i == s.cell) brackets(c, x, y, x + kCellW, y + kCellH);
    }
    const int layout = layout_of(s);
    if (!tv && (layout == 1 || layout == 4)) c.text("Touch is off in this layout.", 148, 436, 21, k_note);
    legend(c);
    back(c, "Back");
}

void draw_question(Canvas &c, int page, Item item) {
    const char *question = "Return to the Wii U Menu?", *note = "Progress you have not saved will be lost.", *yes = "Return";
    if (item == Restore) question = "Restore the newest backup?", note = "It replaces this save the next time the game starts.", yes = "Restore";
    if (item == Restart) question = "Restart the game?", yes = "Restart";
    heading(c, page, k_labels[item]);
    shadow(c, 127, 106, 727, 256, 16, 4, 0.4f);
    round(c, 127, 104, 727, 254, 16, k_white);
    centred(c, question, kWidth / 2, 140, 30, k_text);
    centred(c, note, kWidth / 2, 188, 24, k_note);
    shadow(c, kGo[0], kGo[1] + 2, kGo[2], kGo[3] + 2, 9, 4, 0.55f);
    round(c, kGo[0], kGo[1], kGo[2], kGo[3], 9, hex(0x1a7fcd));
    round(c, kGo[0] + 1, kGo[1] + 1, kGo[2] - 1, kGo[3] - 1, 8, hex(0x5dc0fb), hex(0x1b8de4));
    const float wide = 32 + 10 + c.text_width(yes, 28), x = (kWidth - wide) / 2, y = (kGo[1] + kGo[3]) / 2;
    key(c, art::KeyA, x + 16, y + 1, 32);
    c.text(yes, x + 42, y - 14, 28, k_white);
    brackets(c, kGo[0], kGo[1], kGo[2], kGo[3]);
    back(c, "Cancel");
}

void draw_page(Canvas &c, const Content &m, float &split) {
    const State &s = m.state;
    const Lines l = lines(s.page, m.features);
    ramp(c, 0, 0, kWidth, 192, hex(0xc6cad5), hex(0xd2d8df));
    ramp(c, 0, 192, kWidth, 365, hex(0xd2d8df), hex(0xd8dbe1));
    ramp(c, 0, 365, kWidth, kHeight, hex(0xd8dbe1), hex(0xfafdfa));
    c.piece(art::Shadow, 330, -190, 900, 190, 0, 0, 1, 1, hex(0xe6f0f3), hex(0xe6f0f3), 0.9f);  // a light from above
    if (!m.status.empty()) {
        const std::string status = fitted(c, m.status, 19, kWidth - 128);
        c.text(status.c_str(), 64, 14, 19, k_note);
    }
    // the panel, and the edges of its neighbours
    const auto panel = [&](float x0, float x1, int corners) {
        round(c, x0, kPanelTop, x1, kPanelBottom, 12, hex(0xf6fbfc), 0.75f, corners);
        const bool left = corners & TopLeft, right = corners & TopRight;
        round(c, left ? x0 + 1.5f : x0, kPanelTop + 2, right ? x1 - 1.5f : x1, kPanelBottom - 1.5f, 11, hex(0xdfe6ea), hex(0xd6dce3), 1, corners);
    };
    panel(58, 796, All);
    panel(0, 44, TopRight | BottomRight);
    panel(810, kWidth, TopLeft | BottomLeft);
    // the tile
    constexpr float tx0 = 88, ty0 = 84, tx1 = 324, ty1 = 326, middle = (tx0 + tx1) / 2;
    shadow(c, tx0, ty0 + 5, tx1, ty1 + 5, 46, 8, 0.65f);
    round(c, tx0, ty0, tx1, ty1, 46, k_white, hex(0xcfd4d3));
    round(c, tx0 + 3, ty0 + 3, tx1 - 3, ty1 - 5, 43, k_white, hex(0xe6e9e6));
    round(c, tx0 + 9, ty0 + 7, tx1 - 9, ty0 + 100, 40, k_white, hex(0xf8f9f8), 0.8f, TopLeft | TopRight);
    icon(c, s.page, middle, 180, 128, k_colours[s.page]);
    centred(c, k_pages[s.page], middle, 250, 30, k_text);
    // the lines
    for (int i = 0; i < l.count; i++) {
        const Item item = l.item[i];
        const float y0 = row_top(i, l.count), y1 = y0 + kRow, mid = (y0 + y1) / 2, ty = mid - 12;
        const bool on = i == s.row, spin = on && adjustable(item);
        if (on) round(c, kListLeft, y0, kListRight, y1, 6, hex(0xf6f8f6), 0.7f);
        if (!on) triangle(c, 356, mid + 1.5f, 12, false, hex(0x9aa1ab));
        triangle(c, 356, mid, 12, false, on ? k_frame : k_white);
        const char *label = item == Limit ? m.limit : k_labels[item];
        c.text(label, 376, ty, 24, k_text);
        const std::string &value = m.value[item];
        if (!value.empty()) {
            const float end = spin ? 750 : 766;
            const std::string v = fitted(c, value, 21, end - 390 - c.text_width(label, 24) - (spin ? 24 : 0));
            const float vx = end - c.text_width(v.c_str(), 21);
            c.text(v.c_str(), vx, ty + 2, 21, on ? k_teal : k_note);
            float start = vx;
            if (item == Volume) {  // as ten blocks before its number
                start = end - c.text_width("100%", 21) - 12 - 10 * 12 + 3;
                for (int b = 0; b < 10; b++) {
                    const bool lit = b < m.volume / 10;
                    round(c, start + b * 12, mid - 8, start + b * 12 + 9, mid + 8, 2, lit ? hex(0x6fdde0) : hex(0xbcc3ca), lit ? hex(0x12a5ab) : hex(0xb2b9c1));
                }
            }
            if (spin) {
                triangle(c, start - 14, mid, 13, true, k_frame);
                triangle(c, 764, mid, 13, false, k_frame);
                split = (start - 14 + 764) / 2;
            }
        }
        if (on) brackets(c, kListLeft, y0, kListRight, y1);
    }
    picture(c, art::SideArrow, 33, 205, 74, 122, k_black, k_white, 1, true);
    picture(c, art::SideArrow, kWidth - 33, 205, 74, 122, k_black, k_white);
    // the foot: the corner that closes, and the six pages
    shadow(c, -50, kHeight - kCloseH, kCloseW, kHeight + 50, 50, 5, 0.6f);
    round(c, 0, kHeight - kCloseH, kCloseW, kHeight, 50, hex(0x5b5e61), hex(0x35373a), 1, TopRight);
    icon(c, art::Close, 60, 408, 62, hex(0x55585b), hex(0xdfe1e2));
    key(c, art::KeyB, 103, 409, 30);
    centred(c, m.close, 79, 435, 21, k_white);
    for (int i = 0; i < kPages; i++) {
        const bool on = i == s.page;
        icon(c, i, kIcons + i * kIconStep, on ? 416 : 426, on ? 60 : 45, k_colours[i]);
    }
}
}  // namespace

void draw(Canvas &c, const Content &content, float &split) {
    if (content.state.sub == Confirm) draw_question(c, content.state.page, chosen(content.state, content.features));
    else if (content.state.sub != Main) draw_chooser(c, content.state);
    else draw_page(c, content, split);
}

void draw_caption(Canvas &c, const char *name) {
    const float name_w = c.text_width(name, 24), choose = c.text_width("Choose", 19), leave = c.text_width("Back", 19);
    const float wide = 24 + 16 + 12 + name_w + 12 + 16 + 30 + 28 + choose + 22 + 28 + leave + 24, y = 446;
    float x = (kWidth - wide) / 2;
    round(c, x, y - 21, x + wide, y + 21, 21, hex(0x35373a), 0.88f);
    x += 24;
    triangle(c, x + 6, y, 13, true, k_frame), x += 28;
    c.text(name, x, y - 12, 24, k_white), x += name_w + 12;
    triangle(c, x + 6, y, 13, false, k_frame), x += 46;
    key(c, art::KeyA, x + 11, y, 24), x += 28;
    c.text("Choose", x, y - 10, 19, k_white), x += choose + 22;
    key(c, art::KeyB, x + 11, y, 24), x += 28;
    c.text("Back", x, y - 10, 19, k_white);
}

void draw_list(Canvas &c, const std::string &title, const std::string &status, const std::vector<ListRow> &rows, int selected, float scroll, const ListPlace &at) {
    heading(c, PageOnline, title);
    c.clip(at.top - 6, at.bottom + 4);
    for (size_t i = 0; i < rows.size(); i++) {
        const float y0 = at.top + i * at.row - scroll + 2, y1 = y0 + at.row - 6, mid = (y0 + y1) / 2;
        if (y1 < at.top - 6 || y0 > at.bottom + 4) continue;
        const ListRow &r = rows[i];
        shadow(c, at.left, y0 + 2, at.right, y1 + 2, 10, 3, 0.45f);
        round(c, at.left, y0, at.right, y1, 10, k_white, hex(0xeef0ee));
        const std::string value = fitted(c, r.value, 20, 330);
        const float vw = value.empty() ? 0 : c.text_width(value.c_str(), 20);
        const std::string label = fitted(c, r.label, 23, at.right - at.left - 44 - vw - (vw > 0 ? 20 : 0));
        c.text(label.c_str(), at.left + 22, mid - 12, 23, r.enabled ? k_text : hex(0xa4a9af));
        if (vw > 0) c.text(value.c_str(), at.right - 22 - vw, mid - 10, 20, r.enabled ? k_teal : hex(0xa4a9af));
        if ((int)i == selected) brackets(c, at.left + 4, y0 + 4, at.right - 4, y1 - 4);
    }
    c.clip(0, kHeight);
    const float area = at.bottom - at.top, total = rows.size() * at.row;
    if (total > area) {
        const float thumb = std::clamp(area * area / total, 24.0f, area), y = at.top + (area - thumb) * scroll / (total - area);
        round(c, at.scrollbar + 6, at.top, at.scrollbar + 18, at.bottom, 6, hex(0xcfd4d8));
        round(c, at.scrollbar + 6, y, at.scrollbar + 18, y + thumb, 6, k_frame);
    }
    const std::string line = fitted(c, status, 19, kWidth - 190);
    c.text(line.c_str(), 154, 436, 19, k_note);
    back(c, "Back");
}
}  // namespace overlay
