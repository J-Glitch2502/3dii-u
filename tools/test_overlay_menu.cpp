// The options menu's pages (port/wiiu/overlay_menu.cpp): every way through them, by buttons and by touch, and what they draw.
//   test_overlay_menu                            the checks
//   test_overlay_menu <folder> <font.ttf> [pieces.bin]   also a picture (.ppm) of every page, on the GamePad and on the TV; pieces: the
//                                                art made from System Settings (tools/test_overlay_pack.py --real)
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "../port/wiiu/network_menu_model.h"
#include "../port/wiiu/overlay_menu.h"
#include "../port/wiiu/screen_layouts.h"
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "../third_party/stb/stb_truetype.h"

using namespace overlay;
static int checks, failures;
#define CHECK(test) do { ++checks; if (!(test)) { ++failures; std::printf("FAIL line %d: %s\n", __LINE__, #test); } } while (0)

struct Picture : Canvas {
    int w, h, pieces = 0, outside = 0;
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
    void piece(art::Piece p, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, Colour black, Colour white, float alpha) override {
        ++pieces;
        CHECK(x1 >= x0 && y1 >= y0 && p < art::kPieces && alpha > 0 && alpha <= 1);
        CHECK(std::min({u0, u1, v0, v1}) >= 0 && std::max({u0, u1, v0, v1}) <= 1);
        const art::Cell c = art::kCells[p];
        x0 *= w / kWidth, x1 *= w / kWidth, y0 *= k, y1 *= k;
        for (int y = std::max(0, (int)std::ceil(std::max(y0, clip0 * k) - 0.5f)); y < h && y + 0.5f < std::min(y1, clip1 * k); y++)
            for (int x = std::max(0, (int)std::ceil(x0 - 0.5f)); x < w && x + 0.5f < x1; x++) {
                const float tx = c.x + (u0 + (u1 - u0) * (x + 0.5f - x0) / (x1 - x0)) * c.w - 0.5f, ty = c.y + (v0 + (v1 - v0) * (y + 0.5f - y0) / (y1 - y0)) * c.h - 0.5f;
                const int ix = (int)std::floor(tx), iy = (int)std::floor(ty);
                float l = 0, a = 0;
                for (int j = 0; j < 2; j++)
                    for (int i = 0; i < 2; i++) {
                        const uint8_t *s = &art[(std::clamp(iy + j, 0, art::kHeight - 1) * art::kWidth + std::clamp(ix + i, 0, art::kWidth - 1)) * 2];
                        const float f = (i ? tx - ix : 1 - tx + ix) * (j ? ty - iy : 1 - ty + iy);
                        l += s[0] / 255.0f * f, a += s[1] / 255.0f * f;
                    }
                put(x, y, {black.r + (white.r - black.r) * l, black.g + (white.g - black.g) * l, black.b + (white.b - black.b) * l}, a * alpha);
            }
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
    void text(const char *text, float x, float y, float size, Colour c) override {
        if (x < 0 || x + text_width(text, size) > kWidth || y < 0 || y + size > kHeight) {
            if (y >= clip0 && y + size <= clip1) std::printf("outside: %s at %.0f, %.0f\n", text, x, y), ++outside;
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
                    if (px_ >= 0 && py >= clip0 * k && px_ < w && py < std::min((float)h, clip1 * k)) put(px_, py, c, b[j * gw + i] / 255.0f);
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

int main(int argc, char **argv) {
    moving();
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
    stbtt_fontinfo info{};
    const char *folder = argc > 2 ? argv[1] : nullptr;
    if (folder) {
        font_file = whole(argv[2]);
        if (font_file.empty() || !stbtt_InitFont(&info, font_file.data(), 0)) return std::printf("no font at %s\n", argv[2]), 1;
        if (argc > 3) {
            const auto pieces = whole(argv[3]);
            if (pieces.size() < art.size()) return std::printf("no pieces at %s\n", argv[3]), 1;
            std::copy(pieces.end() - art.size(), pieces.end(), art.begin());
        }
    }
    Content m;
    m.features = {true, true, true};
    m.volume = 80;
    const char *values[kItems] = {"100%", "80%", "30 fps", "Big top, small bottom", "Bottom screen, stretched", "720p", "Smooth", "Off", "", "Empty", "", "", "On", "", "", "", "",
                                  "Chinese (Taiwan)", "Off (game's text)", "", ""};
    for (int i = 0; i < kItems; i++) m.value[i] = values[i];
    struct Shot {
        const char *name;
        State s;
        const char *status;
    };
    const Shot shots[] = {
        {"1-game", {PageGame, 1}, ""}, {"2-screens", {PageScreens, 0}, ""}, {"2a-tv", {PageScreens, 0, ChooseTv, 5}, ""}, {"2b-pad", {PageScreens, 1, ChoosePad, 2}, ""},
        {"3-saves", {PageSaves, 2}, "Your save is backed up to the SD card."}, {"3a-restore", {PageSaves, 3, Confirm}, ""},
        {"4-online", {PageOnline, 0}, "A status that is far too long for the line it has been given here, so it ends in dots where the room for it ends, before the edge."},
        {"5-system", {PageSystem, 0}, "The game changes language when it next starts."}, {"6-exit", {PageExit, 1}, ""}, {"6a-restart", {PageExit, 0, Confirm}, ""}, {"6b-quit", {PageExit, 1, Confirm}, ""}};
    for (const auto &[w, h, on] : {std::tuple<int, int, const char *>{854, 480, "pad"}, {1280, 720, "tv"}}) {
        const auto finish = [&](Picture &p, const char *name) {
            CHECK(p.pieces > 0 && p.pieces < 1500 && !p.outside);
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
