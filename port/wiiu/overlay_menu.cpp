// The options menu's pages (overlay_menu.h)
#include "overlay_menu.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "overlay_controllers.h"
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
    "Language", "Keyboard", "Buttons", "Restart game", "Return to Wii U Menu"};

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
// the Buttons page: its boxes, and the card of what a button can work as
constexpr float kBoxW = 158, kBoxH = 34, kBoxLeft = 24, kBoxRight = 672;
constexpr float kSwitchY = 85, kSwitchW = 34, kSwitchH = 26, kSwitchL = 227, kSwitchR = 593;  // the L and R beside the controller's name
constexpr float kChangeX = 614, kResetX = 734, kHintY = 433;
constexpr float kCardX = 167, kCardY = 70, kCardW = 520, kCardH = 316, kKeyX = kCardX + 32, kKeyY = kCardY + 72, kKeyW = 84, kKeyH = 62, kKeyStepX = 93, kKeyStepY = 76;
struct Box {
    float x0, y0, x1, y1;
    bool holds(float x, float y) const { return x >= x0 && x < x1 && y >= y0 && y < y1; }
};
const Controller &controller(const State &s) { return controllers::k_all[s.kind % buttons::kKinds]; }
Box spot_box(const Controller &c, int i) {
    const bool right = i >= c.left;
    const int count = right ? c.count - c.left : c.left, at = right ? i - c.left : i;
    const float step = std::min(40.0f, (right ? 322.0f : 282.0f) / count);
    const float x = right ? kBoxRight : kBoxLeft, y = 108 + std::max(0.0f, 282 - step * count) / 2 + at * step;
    return {x, y, x + kBoxW, y + kBoxH};
}
Box key_box(int i) {
    const float x = kKeyX + i % 5 * kKeyStepX, y = kKeyY + i / 5 * kKeyStepY;
    return {x, y, x + kKeyW, y + kKeyH};
}
constexpr Box k_switch[2] = {{kSwitchL, kSwitchY - kSwitchH / 2, kSwitchL + kSwitchW, kSwitchY + kSwitchH / 2}, {kSwitchR, kSwitchY - kSwitchH / 2, kSwitchR + kSwitchW, kSwitchY + kSwitchH / 2}};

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
    if (item == Buttons) {
        s.sub = Controls, s.kind = f.controller, s.spot = 0;
        return {Event::Moved, item, 0};
    }
    if (item == Speed || item == Volume) return {};  // only left and right
    return {adjustable(item) ? Event::Change : Event::Act, item, 1};
}
Event press_controls(State &s, const Features &f, Button b) {
    const Controller &c = controller(s);
    const bool right = (int)s.spot >= c.left;
    const int first = right ? c.left : 0, count = right ? c.count - c.left : c.left, others = c.count - count;
    switch (b) {
    case Button::Up: s.spot = first + (s.spot - first + count - 1) % count; break;
    case Button::Down: s.spot = first + (s.spot - first + 1) % count; break;
    case Button::Left:
    case Button::Right: {  // to the box beside it
        if ((b == Button::Right) == right) return {};
        const float y = spot_box(c, s.spot).y0;
        int best = right ? 0 : c.left;
        for (int i = best; i < (right ? 0 : c.left) + others; i++)
            if (std::fabs(spot_box(c, i).y0 - y) < std::fabs(spot_box(c, best).y0 - y)) best = i;
        s.spot = best;
        break;
    }
    case Button::Previous:
    case Button::Next: s.kind = (s.kind + (b == Button::Next ? 1 : buttons::kKinds - 1)) % buttons::kKinds, s.spot = 0; break;
    case Button::A: s.sub = Works, s.cell = buttons::target(f.map[s.kind], button_of(s)); break;
    case Button::B: s.sub = Main, s.cell = 0; break;
    case Button::X: return {Event::Reset, Buttons, 0};
    }
    return {Event::Moved};
}
Event press_works(State &s, Button b) {
    int to = s.cell;
    switch (b) {
    case Button::Left: to = to % 5 ? to - 1 : to + 4; break;
    case Button::Right: to = to % 5 < 4 ? to + 1 : to - 4; break;
    case Button::Up: to = (to + 10) % 15; break;
    case Button::Down: to = (to + 5) % 15; break;
    case Button::A: s.sub = Controls; return {Event::Work, Buttons, to};
    case Button::B: s.sub = Controls; return {Event::Moved};
    default: return {};
    }
    s.cell = to;
    return {Event::Moved};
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
    case PageSystem: add(Buttons), add(Language), add(Keyboard); break;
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

buttons::Key button_of(const State &s) { return controller(s).spot[s.spot % controller(s).count].key; }

const char *layout_name(bool tv, int layout) {
    static constexpr const char *k_tv[screens::kTvLayouts] = {"Top screen", "Side by side", "Stacked", "Big top, small bottom", "Bottom screen",
                                                              "Big bottom, small top", "Top screen, stretched", "Book, touch right", "Book, touch left"};
    static constexpr const char *k_pad[screens::kPadLayouts] = {"Bottom screen", "Top screen", "Stacked", "Side by side", "Top screen, stretched",
                                                                "Big top, small bottom", "Book, touch right", "Book, touch left",
                                                                "Big bottom, small top", "Bottom screen, stretched"};
    return tv ? k_tv[layout % screens::kTvLayouts] : k_pad[layout % screens::kPadLayouts];
}

Event press(State &s, const Features &f, Button b, int tv, int pad) {
    if (s.sub == Controls) return press_controls(s, f, b);
    if (s.sub == Works) return press_works(s, b);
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
    case Button::X: return {};
    }
    return {Event::Moved};
}

bool on_back(float x, float y) { return x < kBackW && y >= kHeight - kBackH; }

Event touch(State &s, const Features &f, float x, float y, float split, int tv, int pad) {
    if (s.sub == Works) {
        for (int i = 0; i < buttons::kTargets; i++)
            if (key_box(i).holds(x, y)) {
                s.cell = i;
                return press_works(s, Button::A);
            }
        const Box card{kCardX, kCardY, kCardX + kCardW, kCardY + kCardH};
        return card.holds(x, y) ? Event{} : press_works(s, Button::B);
    }
    if (s.sub == Controls) {
        if (on_back(x, y)) return press_controls(s, f, Button::B);
        for (int i = 0; i < 2; i++)
            if (Box{k_switch[i].x0 - 20, k_switch[i].y0 - 10, k_switch[i].x1 + 20, k_switch[i].y1 + 10}.holds(x, y)) return press_controls(s, f, i ? Button::Next : Button::Previous);
        if (y >= kHintY - 14 && x >= kChangeX - 8) return press_controls(s, f, x < kResetX - 8 ? Button::A : Button::X);
        for (int i = 0; i < controller(s).count; i++) {
            if (!spot_box(controller(s), i).holds(x, y)) continue;
            if ((int)s.spot == i) return press_controls(s, f, Button::A);
            s.spot = i;
            return {Event::Moved};
        }
        return {};
    }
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
void triangle(Canvas &c, float x, float y, float size, bool left, Colour k, float alpha = 1) { picture(c, art::Triangle, x, y, size, size, k, k, alpha, left); }

void centred(Canvas &c, const char *s, float x, float y, float size, Colour k, float alpha = 1) { c.text(s, x - c.text_width(s, size) / 2, y, size, k, alpha); }
std::string fitted(Canvas &c, std::string s, float size, float most) {
    if (c.text_width(s.c_str(), size) <= most) return s;
    while (!s.empty() && c.text_width((s + "...").c_str(), size) > most) {
        size_t end = s.size() - 1;
        while (end && ((unsigned char)s[end] & 0xc0) == 0x80) --end;
        s.resize(end);
    }
    return s + "...";
}

// What is drawn, moved, made larger about the screen's middle and let through: for a page, a card or the whole menu on its way
class Moved final : public Canvas {
public:
    Moved(Canvas &to, float dx, float dy, float alpha = 1, float scale = 1, float mx = kWidth / 2, float my = kHeight / 2)
        : to_(to), k_(scale), dx_(dx + mx * (1 - scale)), dy_(dy + my * (1 - scale)), alpha_(alpha) {}
    void quad(art::Piece p, const Point (&at)[4], float u0, float v0, float u1, float v1, Colour black, Colour white, float alpha) override {
        const Point m[4] = {on(at[0]), on(at[1]), on(at[2]), on(at[3])};
        if (alpha * alpha_ < 1 / 255.0f || std::max({m[0].x, m[1].x, m[2].x, m[3].x}) <= 0 || std::min({m[0].x, m[1].x, m[2].x, m[3].x}) >= kWidth) return;
        to_.quad(p, m, u0, v0, u1, v1, black, white, alpha * alpha_);
    }
    void controller(buttons::Kind kind, float x0, float y0, float x1, float y1, float alpha) override {
        const Point a = on({x0, y0}), b = on({x1, y1});
        if (alpha * alpha_ >= 1 / 255.0f) to_.controller(kind, a.x, a.y, b.x, b.y, alpha * alpha_);
    }
    float text_width(const char *text, float size) override { return to_.text_width(text, size * k_) / k_; }
    void text(const char *text, float x, float y, float size, Colour c, float alpha = 1) override {
        const Point a = on({x, y});
        if (alpha * alpha_ >= 1 / 255.0f && a.x < kWidth && a.x + to_.text_width(text, size * k_) > 0) to_.text(text, a.x, a.y, size * k_, c, alpha * alpha_);
    }
    void clip(float y0, float y1) override { to_.clip(on({0, y0}).y, on({0, y1}).y); }

private:
    Point on(Point p) const { return {p.x * k_ + dx_, p.y * k_ + dy_}; }
    Canvas &to_;
    float k_, dx_, dy_, alpha_;
};

// a line with soft edges, and a round rectangle turned about its middle
void line(Canvas &c, Point a, Point b, float width, Colour k, float alpha) {
    const float len = std::hypot(b.x - a.x, b.y - a.y);
    if (len < 0.1f) return;
    const float nx = -(b.y - a.y) / len * width, ny = (b.x - a.x) / len * width;  // twice as wide as it looks: the piece fades to its sides
    c.quad(art::Shadow, {{a.x + nx, a.y + ny}, {b.x + nx, b.y + ny}, {a.x - nx, a.y - ny}, {b.x - nx, b.y - ny}}, 0.5f, 0, 0.5f, 1, k, k, alpha);
}
void turned(Canvas &c, float x, float y, float w, float h, float degrees, float r, Colour k, float alpha) {
    r = std::min({r, w / 2, h / 2});
    const float cs = std::cos(degrees * 0.0174533f), sn = std::sin(degrees * 0.0174533f);
    const float xs[4] = {-w / 2, r - w / 2, w / 2 - r, w / 2}, ys[4] = {-h / 2, r - h / 2, h / 2 - r, h / 2}, t[4] = {0.5f - kDisk, 0.5f, 0.5f, 0.5f + kDisk};
    const auto at = [&](int i, int j) { return Point{x + xs[i] * cs - ys[j] * sn, y + xs[i] * sn + ys[j] * cs}; };
    for (int j = 0; j < 3; j++)
        for (int i = 0; i < 3; i++)
            if (xs[i + 1] > xs[i] && ys[j + 1] > ys[j]) c.quad(art::Disk, {at(i, j), at(i + 1, j), at(i, j + 1), at(i + 1, j + 1)}, t[i], t[j], t[i + 1], t[j + 1], k, k, alpha);
}
// a button's name about a middle: a word, or the arrow, plus or minus the console's font may not have
void name(Canvas &c, const char *s, float x, float y, float size, Colour k) {
    const float a = size * 0.36f, w = size * 0.055f;
    if (!strcmp(s, "+") || !strcmp(s, "-")) {
        round(c, x - a, y - w, x + a, y + w, 1, k);
        if (*s == '+') round(c, x - w, y - a, x + w, y + a, 1, k);
    } else {
        centred(c, s, x, y - size / 2, size, k);
    }
}
void arrow(Canvas &c, buttons::Key way, float x, float y, float size, Colour k) {
    const float h = size / 2;
    Point p[4] = {{x - h, y - h}, {x + h, y - h}, {x - h, y + h}, {x + h, y + h}};  // to the right, as the piece is
    if (way == buttons::Left) std::swap(p[0], p[1]), std::swap(p[2], p[3]);
    if (way == buttons::Down) std::swap(p[1], p[2]);
    if (way == buttons::Up) p[0] = {x - h, y + h}, p[1] = {x - h, y - h}, p[2] = {x + h, y + h}, p[3] = {x + h, y - h};
    c.quad(art::Triangle, p, 0, 0, 1, 1, k, k, 1);
}

void brackets(Canvas &c, float x0, float y0, float x1, float y1, const Motion *m = nullptr) {  // the chosen one's frame: its four corners
    constexpr float out = 4, thick = 5, len = 18, r = 2.5f;
    if (m && m->framed) x0 = m->frame[0], y0 = m->frame[1], x1 = m->frame[2], y1 = m->frame[3];  // on its way there
    const Colour k_frame = mix(overlay::k_frame, hex(0x63e3e4), m ? m->pulse : 0);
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

// there: 0 to 1, how far a subpage has come: its heading drops in
void heading(Canvas &to, int page, const std::string &title, float there = 1) {
    const Colour k = k_colours[page], top = mix(k, k_white, 0.12f), foot = mix(k, k_white, 0.3f);
    ramp(to, 0, 0, kWidth, kHeight, hex(0xf3f4f3), hex(0xe6e8e8));
    Moved c(to, 0, -40 * (1 - there));
    if (there < 1) flat(c, 0, 0, kWidth, 40, top);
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

void draw_chooser(Canvas &to, const State &s, const Motion &m) {
    const bool tv = s.sub == ChooseTv;
    heading(to, PageScreens, tv ? "TV display" : "GamePad display", m.sub);
    Moved c(to, 0, 24 * (1 - m.sub), m.sub);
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
        if (i == s.cell) brackets(c, x, y, x + kCellW, y + kCellH, &m);
    }
    const int layout = layout_of(s);
    if (!tv && (layout == 1 || layout == 4)) c.text("Touch is off in this layout.", 148, 436, 21, k_note);
    legend(c);
    back(c, "Back");
}

void draw_question(Canvas &to, int page, Item item, const Motion &m) {
    const char *question = "Return to the Wii U Menu?", *note = "Progress you have not saved will be lost.", *yes = "Return";
    if (item == Restore) question = "Restore the newest backup?", note = "It replaces this save the next time the game starts.", yes = "Restore";
    if (item == Restart) question = "Restart the game?", yes = "Restart";
    heading(to, page, k_labels[item], m.sub);
    Moved c(to, 0, 24 * (1 - m.sub), m.sub);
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
    brackets(c, kGo[0], kGo[1], kGo[2], kGo[3], &m);
    back(c, "Cancel");
}

// ---- the Buttons page
void letter_key(Canvas &c, const char *s, float x, float y, float w) {  // a small white key with a letter, as the console's A and B look
    shadow(c, x - w / 2, y - 12, x + w / 2, y + 14, 13, 2, 0.6f);
    round(c, x - w / 2, y - 13, x + w / 2, y + 13, 13, k_white);
    centred(c, s, x, y - 9, 18, hex(0x444444));
}
const char *work_name(buttons::Target t) {
    static constexpr const char *k[buttons::kTargets] = {"A", "B", "X", "Y", "START", "L", "R", "ZL", "ZR", "SELECT", nullptr, nullptr, nullptr, nullptr, "Nothing"};
    return k[t];
}
buttons::Key work_arrow(buttons::Target t) { return (buttons::Key)(buttons::Up + (t - buttons::AsUp)); }
void works_as(Canvas &c, buttons::Target t, float x, float y, float size, Colour k) {
    if (const char *s = work_name(t)) centred(c, s, x, y - size / 2, size, k);
    else arrow(c, work_arrow(t), x, y, size * 0.75f, k);
}
void spot_name(Canvas &c, const Spot &spot, float x, float y, float size, Colour k) {
    if (!spot.name) arrow(c, spot.key, x, y, size * 0.75f, k);
    else name(c, spot.name, x, y, strlen(spot.name) > 3 ? size * 0.7f : size, k);
}

void draw_controls(Canvas &to, const Content &m) {
    const State &s = m.state;
    const Motion &go = m.motion;
    const Controller &pad = controller(s);
    const buttons::Row &row = m.features.map[s.kind];
    const Spot &on = pad.spot[s.spot % pad.count];
    heading(to, PageSystem, "Buttons", go.sub);
    const float slid = go.kind * go.sub;
    {
        Moved c(to, 60 * go.kind_from * (1 - go.kind), 24 * (1 - go.sub), slid);
        centred(c, pad.name, kWidth / 2, kSwitchY - 12, 24, k_text);
        c.controller((buttons::Kind)(uint32_t)s.kind, kPictureX, kPictureY, kPictureX + kPictureW, kPictureY + kPictureH, 1);
    }
    for (int i = 0; i < 2; i++) letter_key(to, i ? "R" : "L", (k_switch[i].x0 + k_switch[i].x1) / 2, kSwitchY, kSwitchW);
    // the lines from the boxes to the buttons, the chosen one's last and drawing itself
    const auto lead = [&](int i, float width, Colour k, float alpha, float part) {
        const Box b = spot_box(pad, i);
        const bool right = i >= pad.left;
        const float y = (b.y0 + b.y1) / 2, x0 = right ? b.x0 : b.x1, x1 = right ? kBoxRight - 22 : kBoxLeft + kBoxW + 22;
        const Spot &spot = pad.spot[i];
        const float first = std::fabs(x1 - x0), whole = first + std::hypot(spot.x - x1, spot.y - y), far = whole * part;
        line(to, {x0, y}, {x0 + (x1 - x0) * std::min(1.0f, far / first), y}, width, k, alpha);
        if (far > first) {
            const float t = (far - first) / (whole - first);
            line(to, {x1, y}, {x1 + (spot.x - x1) * t, y + (spot.y - y) * t}, width, k, alpha);
        }
    };
    for (int i = 0; i < pad.count; i++)
        if (i != (int)s.spot) lead(i, 1.3f, hex(0x8a9199), 0.55f * slid, 1);
    const bool wide = on.w != on.h;
    const float r = wide || !on.name ? 4 : on.w;
    turned(to, on.x, on.y, on.w + 11, on.h + 11, on.turned, r + 5, k_frame, (0.5f - 0.3f * go.pulse) * slid);
    turned(to, on.x, on.y, on.w, on.h, on.turned, r, hex(0x12a5ab), 0.85f * slid);
    lead((int)s.spot, 2.6f, k_frame, slid, go.line);
    // the boxes: the controller's button, and the 3DS's it works as
    for (int i = 0; i < pad.count; i++) {
        const Box b = spot_box(pad, i);
        const Spot &spot = pad.spot[i];
        const bool chosen = i == (int)s.spot, changed = row[spot.key] != 0;
        Moved c(to, (i >= pad.left ? 40 : -40) * (1 - go.sub), 0, go.sub);
        shadow(c, b.x0, b.y0 + 2, b.x1, b.y1 + 2, 9, 3, 0.45f);
        round(c, b.x0, b.y0, b.x1, b.y1, 9, k_white, hex(0xe6e9e6));
        round(c, b.x0 + 4, b.y0 + 4, b.x0 + 48, b.y0 + 30, 7, chosen ? hex(0x12a5ab) : hex(0x4a4f56));
        spot_name(c, spot, b.x0 + 26, b.y0 + 17, 19, k_white);
        works_as(c, buttons::target(row, spot.key), b.x0 + 101, b.y0 + 17, 20, changed ? k_teal : k_text);
        if (changed) round(c, b.x1 - 12, b.y0 + 5, b.x1 - 5, b.y0 + 12, 3.5f, k_frame);
        if (chosen) brackets(c, b.x0, b.y0, b.x1, b.y1, s.sub == Controls ? &go : nullptr);
    }
    back(to, "Back");
    key(to, art::KeyA, kChangeX + 13, kHintY + 13, 27);
    to.text("Change", kChangeX + 34, kHintY + 3, 20, k_note);
    letter_key(to, "X", kResetX + 13, kHintY + 12, 26);
    to.text("Reset", kResetX + 34, kHintY + 3, 20, k_note);
    // a button of the 3DS's that nothing works as any more
    if (const uint32_t none = buttons::missing((buttons::Kind)(uint32_t)s.kind, row, m.features.extra_pad)) {
        static constexpr const char *k_ways[4] = {"up", "down", "left", "right"};
        std::string which;
        for (int t = 0; t < buttons::AsNothing; t++)
            if (none >> t & 1) which += (which.empty() ? "" : ", ") + std::string(work_name((buttons::Target)t) ? work_name((buttons::Target)t) : k_ways[t - buttons::AsUp]);
        to.text(fitted(to, "Nothing works as " + which + " now.", 19, kChangeX - 24 - 148).c_str(), 148, kHintY + 4, 19, k_colours[PageExit]);
    }
}

void draw_works(Canvas &to, const Content &m) {  // over it: what the chosen button is to work as
    const State &s = m.state;
    const Controller &pad = controller(s);
    const Spot &on = pad.spot[s.spot % pad.count];
    const float in = m.motion.works;
    flat(to, 0, 0, kWidth, kHeight, hex(0x2a2e34), 0.45f * in);
    Moved c(to, 0, 0, in, 0.9f + 0.1f * in, kCardX + kCardW / 2, kCardY + kCardH / 2);
    shadow(c, kCardX, kCardY + 8, kCardX + kCardW, kCardY + kCardH + 8, 22, 12, 0.8f);
    round(c, kCardX, kCardY, kCardX + kCardW, kCardY + kCardH, 22, k_white, hex(0xe9ecea));
    const float words = c.text_width("works as", 26), gap = 44, x = kCardX + (kCardW - words - gap) / 2;
    round(c, x - 18, kCardY + 21, x + gap - 8, kCardY + 53, 8, hex(0x4a4f56));
    spot_name(c, on, x - 13 + gap / 2, kCardY + 37, 21, k_white);
    c.text("works as", x + gap, kCardY + 24, 26, k_text);
    const buttons::Target now = buttons::target(m.features.map[s.kind], on.key);
    for (int i = 0; i < buttons::kTargets; i++) {
        const Box b = key_box(i);
        const char *word = work_name((buttons::Target)i);
        shadow(c, b.x0, b.y0 + 2, b.x1, b.y1 + 2, 14, 3, 0.55f);
        round(c, b.x0, b.y0, b.x1, b.y1, 14, k_white, hex(0xdfe3e0));
        works_as(c, (buttons::Target)i, (b.x0 + b.x1) / 2, (b.y0 + b.y1) / 2, word && strlen(word) > 2 ? 19 : 27, i == now ? k_teal : k_text);
    }
    const Box b = key_box(s.cell);
    brackets(c, b.x0, b.y0, b.x1, b.y1, &m.motion);
}

// a page's tile and lines, on the panel; now: the one the player is on
void draw_panel(Canvas &c, const Content &m, int page, bool now, float pop, float &split) {
    const State &s = m.state;
    const Lines l = lines(page, m.features);
    constexpr float tx0 = 88, ty0 = 84, tx1 = 324, ty1 = 326, middle = (tx0 + tx1) / 2;
    shadow(c, tx0, ty0 + 5, tx1, ty1 + 5, 46, 8, 0.65f);
    round(c, tx0, ty0, tx1, ty1, 46, k_white, hex(0xcfd4d3));
    round(c, tx0 + 3, ty0 + 3, tx1 - 3, ty1 - 5, 43, k_white, hex(0xe6e9e6));
    round(c, tx0 + 9, ty0 + 7, tx1 - 9, ty0 + 100, 40, k_white, hex(0xf8f9f8), 0.8f, TopLeft | TopRight);
    icon(c, page, middle, 180, 128 * pop, k_colours[page]);
    centred(c, k_pages[page], middle, 250, 30, k_text);
    for (int i = 0; i < l.count; i++) {
        const Item item = l.item[i];
        const float y0 = row_top(i, l.count), y1 = y0 + kRow, mid = (y0 + y1) / 2, ty = mid - 12;
        const bool on = now && i == (int)s.row, spin = on && adjustable(item);
        if (on) {  // its light goes with the frame
            const float at = m.motion.framed ? m.motion.frame[1] : y0;
            round(c, kListLeft, at, kListRight, at + kRow, 6, hex(0xf6f8f6), 0.7f);
        }
        if (!on) triangle(c, 356, mid + 1.5f, 12, false, hex(0x9aa1ab));
        triangle(c, 356, mid, 12, false, on ? k_frame : k_white);
        const char *label = item == Limit ? m.limit : k_labels[item];
        c.text(label, 376, ty, 24, k_text);
        const std::string &value = m.value[item];
        if (!value.empty()) {
            const float end = spin ? 750 : 766;
            const std::string v = fitted(c, value, 21, end - 390 - c.text_width(label, 24) - (spin ? 24 : 0));
            const float vx = end - c.text_width(v.c_str(), 21);
            c.text(v.c_str(), vx + (on ? 6 * m.motion.nudge * m.pushed : 0), ty + 2, 21, on ? k_teal : k_note);
            float start = vx;
            if (item == Volume) {  // as ten blocks before its number
                start = end - c.text_width("100%", 21) - 12 - 10 * 12 + 3;
                for (int b = 0; b < 10; b++) {
                    const bool lit = b < m.volume / 10;
                    round(c, start + b * 12, mid - 8, start + b * 12 + 9, mid + 8, 2, lit ? hex(0x6fdde0) : hex(0xbcc3ca), lit ? hex(0x12a5ab) : hex(0xb2b9c1));
                }
            }
            if (spin) {
                const float left = m.pushed < 0 ? 3 * m.motion.nudge : 0, right = m.pushed > 0 ? 3 * m.motion.nudge : 0;
                triangle(c, start - 14 - left, mid, 13, true, k_frame);
                triangle(c, 764 + right, mid, 13, false, k_frame);
                split = (start - 14 + 764) / 2;
            }
        }
    }
    if (now) brackets(c, kListLeft, row_top(s.row, l.count), kListRight, row_top(s.row, l.count) + kRow, &m.motion);
}

void draw_page(Canvas &c, const Content &m, float &split) {
    const State &s = m.state;
    const float go = m.motion.page, near = 1 - std::fabs(go);  // near: how much of the way is behind it
    ramp(c, 0, 0, kWidth, 192, hex(0xc6cad5), hex(0xd2d8df));
    ramp(c, 0, 192, kWidth, 365, hex(0xd2d8df), hex(0xd8dbe1));
    ramp(c, 0, 365, kWidth, kHeight, hex(0xd8dbe1), hex(0xfafdfa));
    c.piece(art::Shadow, 330, -190, 900, 190, 0, 0, 1, 1, hex(0xe6f0f3), hex(0xe6f0f3), 0.9f);  // a light from above
    if (!m.status.empty()) {
        const std::string status = fitted(c, m.status, 19, kWidth - 128);
        c.text(status.c_str(), 64, 14, 19, k_note);
    }
    // the panels stand side by side and move past: the page's own, and the edges of its neighbours
    constexpr float kStep = 752;
    for (int i = -1; i <= 1; i++) {
        const float x0 = 58 + (go + i) * kStep, x1 = x0 + 738;
        if (x1 <= 0 || x0 >= kWidth) continue;
        round(c, x0, kPanelTop, x1, kPanelBottom, 12, hex(0xf6fbfc), 0.75f);
        round(c, x0 + 1.5f, kPanelTop + 2, x1 - 1.5f, kPanelBottom - 1.5f, 11, hex(0xdfe6ea), hex(0xd6dce3));
    }
    float unused = 0;
    if (go != 0 && m.motion.from < kPages) {
        Moved was(c, (go + (go > 0 ? -1 : 1)) * kStep, 0, 1 - near);
        draw_panel(was, m, m.motion.from, false, 1, unused);
    }
    if (go != 0) {
        Moved is(c, go * kStep, 0, near);
        draw_panel(is, m, s.page, true, 0.86f + 0.14f * near, split);
    } else {
        draw_panel(c, m, s.page, true, 1, split);
    }
    picture(c, art::SideArrow, 33 - 6 * std::max(-go, 0.0f), 205, 74, 122, k_black, k_white, 1, true);
    picture(c, art::SideArrow, kWidth - 33 + 6 * std::max(go, 0.0f), 205, 74, 122, k_black, k_white);
    // the foot: the corner that closes, and the six pages
    shadow(c, -50, kHeight - kCloseH, kCloseW, kHeight + 50, 50, 5, 0.6f);
    round(c, 0, kHeight - kCloseH, kCloseW, kHeight, 50, hex(0x5b5e61), hex(0x35373a), 1, TopRight);
    icon(c, art::Close, 60, 408, 62, hex(0x55585b), hex(0xdfe1e2));
    key(c, art::KeyB, 103, 409, 30);
    centred(c, m.close, 79, 435, 21, k_white);
    for (int i = 0; i < kPages; i++) {
        const float up = i == s.page ? near : go != 0 && i == m.motion.from ? 1 - near : 0;
        icon(c, i, kIcons + i * kIconStep, 426 - 10 * up, 45 + 15 * up, k_colours[i]);
    }
}
}  // namespace

void draw(Canvas &to, const Content &content, float &split) {
    const Motion &m = content.motion;
    Moved larger(to, 0, 0, 1, 1.04f - 0.04f * m.open);  // the menu as it appears: larger, so that it covers the screen all the while
    Canvas &c = m.open < 1 ? (Canvas &)larger : to;
    switch (content.state.sub) {
    case Main: return draw_page(c, content, split);
    case Confirm: return draw_question(c, content.state.page, chosen(content.state, content.features), m);
    case Controls:
    case Works:
        draw_controls(c, content);
        if (content.state.sub == Works) draw_works(c, content);
        return;
    default: return draw_chooser(c, content.state, m);
    }
}

namespace {
bool framed(const State &s, const Features &f, Box &b) {  // where the chosen one's frame belongs
    switch (s.sub) {
    case Main: {
        const float y = row_top(s.row, lines(s.page, f).count);
        b = {kListLeft, y, kListRight, y + kRow};
        return true;
    }
    case Controls: b = spot_box(controller(s), s.spot); return true;
    case Works: b = key_box(s.cell); return true;
    case Confirm: return false;
    default: {
        const float x = kCellX + s.cell % kColumns * kCellStepX, y = kCellY + s.cell / kColumns * kCellStepY;
        b = {x, y, x + kCellW, y + kCellH};
        return true;
    }
    }
}
}  // namespace

Motion Animator::step(const Content &c, float seconds, bool closing) {
    const State &s = c.state;
    const Item item = s.sub == Main ? chosen(s, c.features) : NoItem;
    const std::string value = item == NoItem ? "" : c.value[item];
    seconds = std::clamp(seconds, 0.0f, 0.05f);  // a picture that took long doesn't skip a movement
    const auto on = [&](float &t, float whole) { t = std::min(1.0f, t + seconds / whole); };
    if (closing) open_ = std::max(0.0f, open_ - seconds / 0.14f);
    else on(open_, 0.18f);
    on(page_, 0.26f), on(sub_, 0.24f), on(works_, 0.2f), on(kind_, 0.24f), on(line_, 0.28f), on(nudge_, 0.16f);
    time_ = std::fmod(time_ + seconds, 1.5f);
    Box to{};
    const bool has = framed(s, c.features, to);
    const float target[4] = {to.x0, to.y0, to.x1, to.y1};
    bool jump = !any_;
    if (any_) {
        if (s.page != last_.page) {
            const int step = (s.page - last_.page + kPages) % kPages;
            way_ = step <= kPages / 2 ? 1 : -1, from_ = last_.page, page_ = 0, jump = true;
        }
        if (s.sub != last_.sub) {
            jump = true;
            if (s.sub == Works) works_ = 0;
            else if (s.sub != Main && last_.sub != Works) sub_ = 0, line_ = 0;
        }
        if (s.sub == Controls && last_.sub == Controls && s.kind != last_.kind)
            kind_way_ = (s.kind - last_.kind + buttons::kKinds) % buttons::kKinds <= buttons::kKinds / 2 ? 1 : -1, kind_ = 0, line_ = 0, jump = true;
        else if (s.spot != last_.spot) line_ = 0;
        if (item != NoItem && s.page == last_.page && s.row == last_.row && s.sub == last_.sub && value != value_) nudge_ = 0;
    }
    const float glide = jump ? 1 : 1 - std::exp(-seconds * 28);
    for (int i = 0; i < 4; i++) {
        frame_[i] += (target[i] - frame_[i]) * glide;
        if (std::fabs(target[i] - frame_[i]) < 0.3f) frame_[i] = target[i];
    }
    any_ = true, last_ = s, value_ = value;
    const auto eased = [](float t) { return 1 - (1 - t) * (1 - t) * (1 - t); };
    Motion m;
    m.open = eased(open_);
    m.page = page_ < 1 ? way_ * (1 - eased(page_)) : 0;
    m.from = from_;
    m.sub = eased(sub_), m.works = eased(works_), m.kind = eased(kind_), m.kind_from = kind_way_, m.line = eased(line_);
    m.nudge = nudge_ < 1 ? std::sin(nudge_ * 3.14159f) : 0;
    m.pulse = 0.5f - 0.5f * std::cos(time_ / 1.5f * 6.28318f);
    m.framed = has;
    std::copy(frame_, frame_ + 4, m.frame);
    return m;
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
