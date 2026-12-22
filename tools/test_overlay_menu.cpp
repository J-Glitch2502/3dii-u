// The options menu's pages (port/wiiu/overlay_menu.cpp): every way through them, by buttons and by touch, and what they draw.
//   test_overlay_menu                            the checks
//   test_overlay_menu <folder> <font.ttf> [pieces.bin]   also a picture (.ppm) of every page, on the GamePad and on the TV; pieces: the
//                                                art made from System Settings (tools/test_overlay_pack.py --real);
//                                                <folder>/controller<n>.rgba: the controllers' pictures, 588x456
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "../port/wiiu/network_menu_model.h"
#include "../port/wiiu/overlay_controllers.h"
#include "../port/wiiu/overlay_menu.h"
#include "../port/wiiu/screen_layouts.h"
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "../third_party/stb/stb_truetype.h"

using namespace overlay;
static int checks, failures;
#define CHECK(test) do { ++checks; if (!(test)) { ++failures; std::printf("FAIL line %d: %s\n", __LINE__, #test); } } while (0)

static std::vector<uint8_t> pictures[buttons::kKinds];  // their pictures in RGBA, for the pictures

struct Picture : Canvas {
    int w, h, pieces = 0, outside = 0;
    bool moving = false;  // on its way, words may stick out past the edge
    float k, clip0 = 0, clip1 = kHeight;
    std::vector<float> px;
    const std::vector<uint8_t> &art;
    const stbtt_fontinfo *font;
    Picture(int w_, int h_, const std::vector<uint8_t> &a, const stbtt_fontinfo *f) : w(w_), h(h_), k(h_ / kHeight), px(w_ * h_ * 3), art(a), font(f) {}
    void put(int x, int y, Colour c, float a) {
        float *o = &px[(y * w + x) * 3];
        const float s[3] = {c.r, c.g, c.b};
        for (int i = 0; i < 3; i++) o[i] = std::clamp(s[i], 0.0f, 1.0f) * a + o[i] * (1 - a);
    }
    void quad(art::Piece p, const Point (&at)[4], float u0, float v0, float u1, float v1, Colour black, Colour white, float alpha) override {
        ++pieces;
        CHECK(p < art::kPieces && alpha > 0 && alpha <= 1);
        CHECK(std::min({u0, u1, v0, v1}) >= 0 && std::max({u0, u1, v0, v1}) <= 1);
        CHECK(std::fabs(at[1].x - at[0].x - at[3].x + at[2].x) < 0.01f && std::fabs(at[1].y - at[0].y - at[3].y + at[2].y) < 0.01f);  // a parallelogram
        const art::Cell c = art::kCells[p];
        fill(at, alpha, [&](float u, float v, float (&out)[4]) {
            const float tx = c.x + (u0 + (u1 - u0) * u) * c.w - 0.5f, ty = c.y + (v0 + (v1 - v0) * v) * c.h - 0.5f;
            const int ix = (int)std::floor(tx), iy = (int)std::floor(ty);
            float l = 0, a = 0;
            for (int j = 0; j < 2; j++)
                for (int i = 0; i < 2; i++) {
                    const uint8_t *s = &art[(std::clamp(iy + j, 0, art::kHeight - 1) * art::kWidth + std::clamp(ix + i, 0, art::kWidth - 1)) * 2];
                    const float f = (i ? tx - ix : 1 - tx + ix) * (j ? ty - iy : 1 - ty + iy);
                    l += s[0] / 255.0f * f, a += s[1] / 255.0f * f;
                }
            out[0] = black.r + (white.r - black.r) * l, out[1] = black.g + (white.g - black.g) * l, out[2] = black.b + (white.b - black.b) * l, out[3] = a;
        });
    }
    // the pixels of a parallelogram, each with where it is across it and down it
    template <class F> void fill(const Point (&at)[4], float alpha, F &&colour) {
        const float sx = w / kWidth, ox = at[0].x * sx, oy = at[0].y * k;
        const float ax = at[1].x * sx - ox, ay = at[1].y * k - oy, bx = at[2].x * sx - ox, by = at[2].y * k - oy, area = ax * by - ay * bx;
        if (std::fabs(area) < 1e-6f) return;
        const auto [x0, x1] = std::minmax({at[0].x, at[1].x, at[2].x, at[3].x});
        const auto [y0, y1] = std::minmax({at[0].y, at[1].y, at[2].y, at[3].y});
        for (int y = std::max(0, (int)(std::max(y0, clip0) * k - 1)); y < h && y + 0.5f < std::min(y1, clip1) * k; y++)
            for (int x = std::max(0, (int)(x0 * sx - 1)); x < w && x + 0.5f < x1 * sx; x++) {
                const float px_ = x + 0.5f - ox, py = y + 0.5f - oy, u = (px_ * by - py * bx) / area, v = (py * ax - px_ * ay) / area;
                if (u < 0 || u >= 1 || v < 0 || v >= 1 || y + 0.5f < clip0 * k) continue;
                float o[4];
                colour(u, v, o);
                put(x, y, {o[0], o[1], o[2]}, o[3] * alpha);
            }
    }
    void controller(buttons::Kind kind, float x0, float y0, float x1, float y1, float alpha) override {
        ++pieces;
        CHECK(kind < buttons::kKinds);
        const auto &p = pictures[kind];
        constexpr int pw = (int)(kPictureW * 1.5f), ph = (int)(kPictureH * 1.5f);
        if (p.size() != pw * ph * 4u) return;
        fill({{x0, y0}, {x1, y0}, {x0, y1}, {x1, y1}}, alpha, [&](float u, float v, float (&out)[4]) {
            const uint8_t *s = &p[((int)(v * ph) * pw + (int)(u * pw)) * 4];
            for (int i = 0; i < 4; i++) out[i] = s[i] / 255.0f;
        });
    }
    float text_width(const char *text, float size) override {
        if (!font) return 0.52f * size * strlen(text);
        const float s = stbtt_ScaleForPixelHeight(font, size);
        float x = 0;
        for (; *text; text++) {
            int advance;
            stbtt_GetCodepointHMetrics(font, (unsigned char)*text, &advance, nullptr);
            x += advance * s;
        }
        return x;
    }
    void text(const char *text, float x, float y, float size, Colour c, float alpha = 1) override {
        if (x < 0 || x + text_width(text, size) > kWidth || y < 0 || y + size > kHeight) {
            if (!moving && y >= clip0 && y + size <= clip1) std::printf("outside: %s at %.0f, %.0f\n", text, x, y), ++outside;
        }
        if (!font) return;
        x *= w / kWidth, y *= k, size *= k;
        const float s = stbtt_ScaleForPixelHeight(font, size);
        int ascent;
        stbtt_GetFontVMetrics(font, &ascent, nullptr, nullptr);
        for (; *text; text++) {
            int gw, gh, ox, oy, advance;
            unsigned char *b = stbtt_GetCodepointBitmap(font, s, s, (unsigned char)*text, &gw, &gh, &ox, &oy);
            for (int j = 0; j < gh; j++)
                for (int i = 0; i < gw; i++) {
                    const int px_ = (int)(x + 0.5f) + ox + i, py = (int)(y + ascent * s + 0.5f) + oy + j;
                    if (px_ >= 0 && py >= clip0 * k && px_ < w && py < std::min((float)h, clip1 * k)) put(px_, py, c, alpha * b[j * gw + i] / 255.0f);
                }
            stbtt_FreeBitmap(b, nullptr);
            stbtt_GetCodepointHMetrics(font, (unsigned char)*text, &advance, nullptr);
            x += advance * s;
        }
    }
    void clip(float y0, float y1) override { clip0 = y0, clip1 = y1; }
    void save(const std::string &path) {
        FILE *f = fopen(path.c_str(), "wb");
        if (!f) return;
        fprintf(f, "P6 %d %d 255\n", w, h);
        std::vector<uint8_t> b(px.size());
        for (size_t i = 0; i < b.size(); i++) b[i] = (uint8_t)(px[i] * 255 + 0.5f);
        fwrite(b.data(), 1, b.size(), f);
        fclose(f);
    }
};

static std::vector<uint8_t> whole(const char *path) {
    std::vector<uint8_t> d;
    if (FILE *f = fopen(path, "rb")) {
        uint8_t b[65536];
        for (size_t n; (n = fread(b, 1, sizeof b, f)) > 0;) d.insert(d.end(), b, b + n);
        fclose(f);
    }
    return d;
}

static void moving() {
    const Features all{true, true, true}, few{false, false, false};
    CHECK(lines(PageGame, all).count == 3 && lines(PageGame, few).count == 2);
    CHECK(lines(PageSaves, all).count == 4 && lines(PageSaves, few).count == 2);
    CHECK(lines(PageExit, all).count == 2 && lines(PageExit, few).count == 1);
    std::set<int> seen;
    for (int p = 0; p < kPages; p++)
        for (int i = 0; i < lines(p, all).count; i++) seen.insert(lines(p, all).item[i]);
    CHECK(seen.size() == kItems);  // every line is on a page, once

    State s;
    for (int p = 1; p <= kPages; p++) CHECK(press(s, all, Button::Next, 0, 0).kind == Event::Moved && s.page == p % kPages && s.row == 0);
    CHECK(press(s, all, Button::Previous, 0, 0).kind == Event::Moved && s.page == PageExit);
    CHECK(press(s, all, Button::Right, 0, 0).kind == Event::Moved && s.page == PageGame);  // nothing to change there: the next page
    Event e = press(s, all, Button::Right, 0, 0);
    CHECK(e.kind == Event::Change && e.item == Speed && e.value == 1 && s.page == PageGame);
    CHECK(press(s, all, Button::A, 0, 0).kind == Event::None);
    press(s, all, Button::Up, 0, 0);
    e = press(s, all, Button::Left, 0, 0);
    CHECK(s.row == 2 && e.item == Limit && e.value == -1);
    CHECK(press(s, all, Button::B, 0, 0).kind == Event::Close);

    // a chooser starts at the layout there is now, and gives any of them
    for (const bool tv : {true, false}) {
        const int count = tv ? screens::kTvLayouts : screens::kPadLayouts;
        for (int now = 0; now < count; now++) {
            State c{PageScreens, (uint8_t)(tv ? 0 : 1)};
            CHECK(press(c, all, Button::A, now, now).kind == Event::Moved && c.sub == (tv ? ChooseTv : ChoosePad) && layout_of(c) == now);
            const Event pick = press(c, all, Button::A, now, now);
            CHECK(pick.kind == Event::Pick && pick.item == (tv ? Tv : Pad) && pick.value == now && c.sub == Main && c.page == PageScreens);
        }
        State c{PageScreens, (uint8_t)(tv ? 0 : 1)};
        press(c, all, Button::A, 0, 0);
        std::set<int> all_of_them;
        for (int i = 0; i < count; i++) all_of_them.insert(layout_of(c)), press(c, all, Button::Right, 0, 0);
        CHECK((int)all_of_them.size() == count && c.cell == 0);
        press(c, all, Button::Down, 0, 0); CHECK(c.cell == 5);
        press(c, all, Button::Down, 0, 0); CHECK(c.cell == 5);
        press(c, all, Button::Left, 0, 0), press(c, all, Button::Down, 0, 0); CHECK(c.cell == (tv ? 4 : 9));
        CHECK(press(c, all, Button::B, 0, 0).kind == Event::Moved && c.sub == Main);
    }

    // nothing that can't be undone happens at the first press or tap, and B or the corner takes it back
    for (const auto &[page, item] : {std::pair<Page, Item>{PageSaves, Restore}, {PageExit, Restart}, {PageExit, Quit}}) {
        State q{(uint8_t)page};
        while (chosen(q, all) != item) press(q, all, Button::Down, 0, 0);
        const State before = q;
        CHECK(press(q, all, Button::A, 0, 0).kind == Event::Moved && q.sub == Confirm);
        for (const Button b : {Button::Left, Button::Right, Button::Up, Button::Down, Button::Next}) CHECK(press(q, all, b, 0, 0).kind == Event::None && q.sub == Confirm);
        CHECK(press(q, all, Button::B, 0, 0).kind == Event::Moved && !memcmp(&q, &before, sizeof q));
        press(q, all, Button::A, 0, 0);
        CHECK(touch(q, all, 427, 180, 0, 0, 0).kind == Event::None && q.sub == Confirm);
        CHECK(touch(q, all, 50, 440, 0, 0, 0).kind == Event::Moved && q.sub == Main);
        press(q, all, Button::A, 0, 0);
        const Event act = touch(q, all, 427, 318, 0, 0, 0);
        CHECK(act.kind == Event::Act && act.item == item && q.sub == Main);
    }

    // touch: a line is chosen first, then changed or opened
    State t;
    CHECK(touch(t, all, 50, 440, 0, 0, 0).kind == Event::Close);
    CHECK(touch(t, all, 233 + 111 * 2, 426, 0, 0, 0).kind == Event::Moved && t.page == PageSaves);
    CHECK(touch(t, all, 830, 205, 0, 0, 0).kind == Event::Moved && t.page == PageOnline);
    CHECK(touch(t, all, 20, 205, 0, 0, 0).kind == Event::Moved && t.page == PageSaves);
    t = State{};
    CHECK(touch(t, all, 700, 205, 660, 0, 0).kind == Event::Moved && t.row == 1);
    e = touch(t, all, 700, 205, 660, 0, 0);
    CHECK(e.kind == Event::Change && e.item == Volume && e.value == 1);
    e = touch(t, all, 600, 205, 660, 0, 0);
    CHECK(e.kind == Event::Change && e.value == -1);
    State c{PageScreens, 0, ChooseTv, 0};
    CHECK(touch(c, all, 80, 240, 0, 0, 0).kind == Event::Moved && c.cell == 5);
    e = touch(c, all, 80, 240, 0, 0, 0);
    CHECK(e.kind == Event::Pick && e.value == screens::kTvOrder[5]);
}

// the Buttons page: every button of every controller can be reached and made to work as anything, and nothing else happens
static void controls() {
    Features f{true, true, true};
    f.controller = buttons::GameCube;
    State s{PageSystem};
    CHECK(chosen(s, f) == Buttons);
    CHECK(press(s, f, Button::A, 0, 0).kind == Event::Moved && s.sub == Controls && s.kind == buttons::GameCube && s.spot == 0);
    CHECK(press(s, f, Button::B, 0, 0).kind == Event::Moved && s.sub == Main && chosen(s, f) == Buttons);
    f.controller = buttons::GamePad;
    press(s, f, Button::A, 0, 0);
    for (int kind = 0; kind < buttons::kKinds; kind++) {
        const Controller &c = controllers::k_all[kind];
        CHECK((int)s.kind == kind);
        std::set<int> keys;
        for (int i = 0; i < c.count; i++) {
            keys.insert(c.spot[i].key);
            CHECK(c.spot[i].right == (i >= c.left) && buttons::has((buttons::Kind)kind, c.spot[i].key));
            const float x = c.spot[i].x, y = c.spot[i].y;
            CHECK(x > kPictureX && x < kPictureX + kPictureW && y > kPictureY && y < kPictureY + kPictureH);
        }
        int all = 0;
        for (int k = 0; k < buttons::kKeys; k++) all += buttons::has((buttons::Kind)kind, (buttons::Key)k);
        CHECK((int)keys.size() == c.count && all == c.count);  // each button once, none left out
        for (const bool right : {false, true}) {  // down a column and round, then across to the other
            const int first = right ? c.left : 0, count = right ? c.count - c.left : c.left;
            CHECK((s.spot >= (unsigned)c.left) == right);
            std::set<int> seen;
            for (int i = 0; i < count; i++) seen.insert(s.spot), press(s, f, Button::Down, 0, 0);
            CHECK((int)seen.size() == count && *seen.begin() == first);
            press(s, f, Button::Up, 0, 0), press(s, f, Button::Down, 0, 0);
            CHECK(press(s, f, right ? Button::Right : Button::Left, 0, 0).kind == Event::None);
            CHECK(press(s, f, right ? Button::Left : Button::Right, 0, 0).kind == Event::Moved);
        }
        press(s, f, Button::Next, 0, 0);
    }
    CHECK(s.kind == 0 && s.spot == 0);
    CHECK(press(s, f, Button::Previous, 0, 0).kind == Event::Moved && s.kind == buttons::Classic);
    CHECK(press(s, f, Button::X, 0, 0).kind == Event::Reset && s.sub == Controls);
    // the card starts at what the button works as, and gives any of them
    s.kind = buttons::Nunchuk, s.spot = 5;  // its Z, an L
    CHECK(button_of(s) == buttons::L);
    press(s, f, Button::A, 0, 0);
    CHECK(s.sub == Works && s.cell == buttons::AsL);
    CHECK(press(s, f, Button::X, 0, 0).kind == Event::None && press(s, f, Button::Next, 0, 0).kind == Event::None);
    CHECK(press(s, f, Button::B, 0, 0).kind == Event::Moved && s.sub == Controls && s.spot == 5);
    for (int t = 0; t < buttons::kTargets; t++) {
        press(s, f, Button::A, 0, 0);
        for (int i = 0; i < 5 && s.cell % 5 != t % 5u; i++) press(s, f, Button::Right, 0, 0);
        for (int i = 0; i < 3 && s.cell / 5 != t / 5u; i++) press(s, f, Button::Down, 0, 0);
        const Event e = press(s, f, Button::A, 0, 0);
        CHECK(e.kind == Event::Work && e.value == t && s.sub == Controls && s.spot == 5);
        buttons::choose(f.map[s.kind], button_of(s), (buttons::Target)e.value);
        CHECK(buttons::target(f.map[s.kind], button_of(s)) == t);
    }
    CHECK(buttons::missing(buttons::Nunchuk, f.map[buttons::Nunchuk], false) == 1u << buttons::AsL);
    // by touch
    State t{PageSystem, 0, Controls};
    CHECK(touch(t, f, 750, 125, 0, 0, 0).kind == Event::Moved && t.spot == 6 && t.sub == Controls);
    CHECK(touch(t, f, 750, 125, 0, 0, 0).kind == Event::Moved && t.sub == Works);
    Event e = touch(t, f, 240, 170, 0, 0, 0);
    CHECK(e.kind == Event::Work && e.value == buttons::AsA && t.sub == Controls);
    touch(t, f, 750, 125, 0, 0, 0);
    CHECK(touch(t, f, 400, 85, 0, 0, 0).kind == Event::None && t.sub == Works);
    CHECK(touch(t, f, 60, 440, 0, 0, 0).kind == Event::Moved && t.sub == Controls);
    CHECK(touch(t, f, 610, 85, 0, 0, 0).kind == Event::Moved && t.kind == 1);
    CHECK(touch(t, f, 244, 85, 0, 0, 0).kind == Event::Moved && t.kind == 0);
    CHECK(touch(t, f, 760, 446, 0, 0, 0).kind == Event::Reset);
    CHECK(touch(t, f, 60, 440, 0, 0, 0).kind == Event::Moved && t.sub == Main);
}

// Every movement ends where the menu stands still, whatever is pressed on the way, and draws nothing it can't
static void movements(const std::vector<uint8_t> &art) {
    Content m;
    m.features = {true, true, true};
    for (auto &v : m.value) v = "On";
    Animator a;
    float split = 660;
    unsigned random = 1;
    const auto settled = [&] {
        for (int i = 0; i < 40; i++) m.motion = a.step(m, 1 / 60.0f, false);
        const Motion &o = m.motion;
        CHECK(o.open == 1 && o.page == 0 && o.sub == 1 && o.works == 1 && o.kind == 1 && o.line == 1 && o.nudge == 0);
        Animator other;
        const Motion there = other.step(m, 1, false);
        CHECK(o.framed == there.framed && (!o.framed || !memcmp(o.frame, there.frame, sizeof o.frame)));
    };
    settled();
    State s;
    for (int i = 0; i < 1500; i++) {
        random = random * 1103515245 + 12345;
        const Event e = press(s, m.features, (Button)((random >> 16) % 9), 0, 0);
        m.state = s;
        if (e.kind == Event::Change) m.value[e.item] = m.value[e.item] == "On" ? "Off" : "On", m.pushed = e.value;
        for (int k = 0; k < (int)(random >> 24) % 3; k++) m.motion = a.step(m, 1 / 60.0f, false);
        for (const float v : {m.motion.open, m.motion.sub, m.motion.works, m.motion.kind, m.motion.line, m.motion.pulse, std::fabs(m.motion.page)}) CHECK(v >= 0 && v <= 1);
        if (i % 25 == 0) {
            Picture p(214, 120, art, nullptr);
            p.moving = true;
            draw(p, m, split);
            CHECK(p.pieces > 0 && p.pieces < 2200);
        }
        if (i % 100 == 0) settled();
    }
    for (int i = 0; i < 20 && !a.closed(); i++) m.motion = a.step(m, 1 / 60.0f, true);
    CHECK(a.closed() && m.motion.open == 0);
    a.opened();
    m.motion = a.step(m, 1 / 60.0f, false);
    CHECK(m.motion.open > 0 && m.motion.open < 1 && !a.closed());
}

int main(int argc, char **argv) {
    moving();
    controls();
    std::vector<uint8_t> art(art::kBytes), font_file;
    art::draw_own(art.data());
    for (int i = 0; i < art::kPieces; i++) {  // each is there, and in its own cell
        const art::Cell c = art::kCells[i];
        int shown = 0;
        for (int y = 0; y < c.h; y++)
            for (int x = 0; x < c.w; x++) shown += art[((c.y + y) * art::kWidth + c.x + x) * 2 + 1] > 127;
        CHECK(shown > c.w * c.h / 12);
        CHECK(c.x + c.w <= art::kWidth && c.y + c.h <= art::kHeight);
        for (int j = 0; j < i; j++) {
            const art::Cell o = art::kCells[j];
            CHECK(c.x + c.w <= o.x || o.x + o.w <= c.x || c.y + c.h <= o.y || o.y + o.h <= c.y);
        }
    }
    movements(art);
    stbtt_fontinfo info{};
    const char *folder = argc > 2 ? argv[1] : nullptr;
    if (folder) {
        font_file = whole(argv[2]);
        if (font_file.empty() || !stbtt_InitFont(&info, font_file.data(), 0)) return std::printf("no font at %s\n", argv[2]), 1;
        if (argc > 3) {
            const auto pieces = whole(argv[3]);
            if (pieces.size() < art.size() + 8) return std::printf("no pieces at %s\n", argv[3]), 1;
            std::copy(pieces.begin() + 8, pieces.begin() + 8 + art.size(), art.begin());
        }
        for (int i = 0; i < buttons::kKinds; i++) pictures[i] = whole((std::string(folder) + "/controller" + std::to_string(i) + ".rgba").c_str());
    }
    Content m;
    m.features = {true, true, true};
    m.volume = 80;
    const char *values[kItems] = {"100%", "80%", "30 fps", "Big top, small bottom", "Bottom screen, stretched", "720p", "Smooth", "Off", "", "Empty", "", "", "On", "", "", "", "",
                                  "Chinese (Taiwan)", "Off (game's text)", "", "", ""};
    for (int i = 0; i < kItems; i++) m.value[i] = values[i];
    struct Shot {
        const char *name;
        State s;
        const char *status;
    };
    m.features.map[buttons::Nunchuk][buttons::R] = buttons::AsZL + 1, m.features.map[buttons::Nunchuk][buttons::Up] = buttons::AsNothing + 1;
    const Shot shots[] = {
        {"7a-gamepad", {PageSystem, 0, Controls, 0, 0, 0}, ""}, {"7b-pro", {PageSystem, 0, Controls, 0, 1, 10}, ""}, {"7c-gamecube", {PageSystem, 0, Controls, 0, 2, 7}, ""},
        {"7d-nunchuk", {PageSystem, 0, Controls, 0, 3, 4}, ""}, {"7e-sideways", {PageSystem, 0, Controls, 0, 4, 9}, ""}, {"7f-classic", {PageSystem, 0, Controls, 0, 5, 2}, ""},
        {"7g-works", {PageSystem, 0, Works, 7, 0, 7}, ""},
        {"1-game", {PageGame, 1}, ""}, {"2-screens", {PageScreens, 0}, ""}, {"2a-tv", {PageScreens, 0, ChooseTv, 5}, ""}, {"2b-pad", {PageScreens, 1, ChoosePad, 2}, ""},
        {"3-saves", {PageSaves, 2}, "Your save is backed up to the SD card."}, {"3a-restore", {PageSaves, 3, Confirm}, ""},
        {"4-online", {PageOnline, 0}, "A status that is far too long for the line it has been given here, so it ends in dots where the room for it ends, before the edge."},
        {"5-system", {PageSystem, 0}, "The game changes language when it next starts."}, {"6-exit", {PageExit, 1}, ""}, {"6a-restart", {PageExit, 0, Confirm}, ""}, {"6b-quit", {PageExit, 1, Confirm}, ""}};
    for (const auto &[w, h, on] : {std::tuple<int, int, const char *>{854, 480, "pad"}, {1280, 720, "tv"}}) {
        const auto finish = [&](Picture &p, const char *name) {
            CHECK(p.pieces > 0 && p.pieces < 1600 && !p.outside);
            if (folder) p.save(std::string(folder) + "/" + name + "-" + on + ".ppm");
        };
        for (const Shot &shot : shots) {
            Picture p(w, h, art, folder ? &info : nullptr);
            m.state = shot.s, m.status = shot.status;
            float split = 0;
            draw(p, m, split);
            const Item item = chosen(m.state, m.features);
            if (m.state.sub == Main && (item == Volume || item == Language || item == Wireless)) CHECK(split > 560 && split < 764);
            finish(p, shot.name);
        }
        for (const auto &[name, state, set] : {std::tuple<const char *, State, void (*)(Motion &)>{"8a-page", {PageScreens, 1}, [](Motion &o) { o.page = 0.4f; }},
                                               {"8b-controls", {PageSystem, 0, Controls}, [](Motion &o) { o.sub = 0.5f, o.line = 0.5f; }},
                                               {"8c-works", {PageSystem, 0, Works, 3}, [](Motion &o) { o.works = 0.5f; }}, {"8d-open", {PageGame}, [](Motion &o) { o.open = 0.3f; }}}) {
            Picture p(w, h, art, folder ? &info : nullptr);
            p.moving = true;
            m.state = state, m.status.clear();
            set(m.motion);
            float split = 0;
            draw(p, m, split);
            m.motion = {};
            finish(p, name);
        }
        {
            Picture p(w, h, art, folder ? &info : nullptr);
            draw_caption(p, "Big bottom, small top");
            finish(p, "2c-caption");
        }
        using G = wiiu::network::ListGesture;
        std::vector<std::pair<std::string, std::string>> rows = {{"Server address", "Not set"}, {"Server port", "24872"}, {"Nickname", "Active Mii"},
                                                                 {"A public room with a name that goes on for far longer than there is room for on a line - Mario Kart 7", "3/8  [password]  120 ms"}};
        for (int i = 0; i < 12; i++) rows.push_back({"Room " + std::to_string(i), "1/4"});
        std::vector<ListRow> list;
        for (const auto &r : rows) list.push_back({r.first, r.second, list.size() != 4});
        Picture p(w, h, art, folder ? &info : nullptr);
        draw_list(p, "Server settings", "Not connected", list, 1, 30, {G::top, G::bottom, G::row, G::left, G::right, G::scrollbar});
        finish(p, "4a-list");
    }
    std::printf("overlay menu: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
