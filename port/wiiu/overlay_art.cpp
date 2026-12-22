// The options menu's own drawings (overlay_art.h): each a few shapes painted over one another, by their distance to a pixel's middle
#include "overlay_art.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <initializer_list>
#include <vector>

namespace overlay::art {
namespace {
struct P {
    float x, y;
};

// distances to a shape's edge, positive inside it
float disk(P p, float x, float y, float r) { return r - std::hypot(p.x - x, p.y - y); }
float box(P p, float x0, float y0, float x1, float y1, float r) {
    const float dx = std::fabs(p.x - (x0 + x1) / 2) - (x1 - x0) / 2 + r, dy = std::fabs(p.y - (y0 + y1) / 2) - (y1 - y0) / 2 + r;
    return r - std::hypot(std::max(dx, 0.0f), std::max(dy, 0.0f)) - std::min(std::max(dx, dy), 0.0f);
}
float segment(P p, P a, P b, float half) {
    const float dx = b.x - a.x, dy = b.y - a.y, len = dx * dx + dy * dy;
    const float t = len > 0 ? std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) / len, 0.0f, 1.0f) : 0;
    return half - std::hypot(p.x - a.x - dx * t, p.y - a.y - dy * t);
}
float polygon(P p, std::initializer_list<P> points) {
    float d = 1e9f;
    bool inside = false;
    P a = *(points.end() - 1);
    for (const P b : points) {
        d = std::min(d, -segment(p, a, b, 0));
        if ((a.y > p.y) != (b.y > p.y) && p.x < (b.x - a.x) * (p.y - a.y) / (b.y - a.y) + a.x) inside = !inside;
        a = b;
    }
    return inside ? d : -d;
}
float ring(float d, float half) { return half - std::fabs(d); }  // the line along a shape's edge

// a drawing `units` wide on a piece: paint is given each pixel's middle and puts shapes on it
class Pixel {
public:
    P p;
    float per_unit;
    float l = 0, a = 0;
    void put(float distance, float luminance, float alpha = 1) {
        const float c = std::clamp(distance * per_unit + 0.5f, 0.0f, 1.0f) * alpha, out = c + a * (1 - c);
        if (out > 0) l = (luminance * c + l * a * (1 - c)) / out;
        a = out;
    }
    void cut(float distance) { a *= 1 - std::clamp(distance * per_unit + 0.5f, 0.0f, 1.0f); }
};
template <class F>
void draw(uint8_t *la, Piece piece, float units, F &&paint) {
    const Cell c = kCells[piece];
    for (int y = 0; y < c.h; y++)
        for (int x = 0; x < c.w; x++) {
            Pixel px;
            px.per_unit = c.w / units;
            px.p = {(x + 0.5f) / px.per_unit, (y + 0.5f) / px.per_unit};
            paint(px);
            uint8_t *o = la + ((c.y + y) * kWidth + c.x + x) * 2;
            o[0] = (uint8_t)(std::clamp(px.l, 0.0f, 1.0f) * 255 + 0.5f);
            o[1] = (uint8_t)(std::clamp(px.a, 0.0f, 1.0f) * 255 + 0.5f);
        }
}

// a piece of `from` (its own kWidth rows) resized into a cell: each pixel the mean of what it covers, weighted by alpha
void resize(const uint8_t *from, int stride, int w, int h, uint8_t *la, Cell to) {
    for (int y = 0; y < to.h; y++)
        for (int x = 0; x < to.w; x++) {
            const float x0 = (float)x * w / to.w, x1 = (float)(x + 1) * w / to.w, y0 = (float)y * h / to.h, y1 = (float)(y + 1) * h / to.h;
            float l = 0, a = 0, area = 0;
            for (int sy = (int)y0; sy < h && sy < y1; sy++)
                for (int sx = (int)x0; sx < w && sx < x1; sx++) {
                    const float part = (std::min(x1, sx + 1.0f) - std::max(x0, (float)sx)) * (std::min(y1, sy + 1.0f) - std::max(y0, (float)sy));
                    if (part <= 0) continue;
                    const uint8_t *s = from + (sy * stride + sx) * 2;
                    l += s[0] * (float)s[1] * part, a += s[1] * part, area += part;
                }
            uint8_t *o = la + ((to.y + y) * kWidth + to.x + x) * 2;
            o[0] = a > 0 ? (uint8_t)(l / a + 0.5f) : 0;
            o[1] = area > 0 ? (uint8_t)(a / area + 0.5f) : 0;
        }
}
void make_small(uint8_t *la, Piece piece) {
    if (piece > Exit) return;
    const Cell c = kCells[piece];
    resize(la + (c.y * kWidth + c.x) * 2, kWidth, c.w, c.h, la, kCells[piece + GameSmall]);
}

// A picture made larger with its edges as sharp as they were. The console's icons are flat shapes, so each pixel is taken between the least and
// the most around it, and the way from the one to the other, which enlarging stretches, is made as short again.
std::vector<uint8_t> enlarge(const std::vector<uint8_t> &from, int w, int h, int to_w, int to_h) {
    std::vector<uint8_t> out((size_t)to_w * to_h * 2);
    const auto weigh = [](float t, float *k) {  // Catmull-Rom
        k[0] = ((2 - t) * t - 1) * t / 2, k[1] = ((3 * t - 5) * t * t + 2) / 2, k[2] = ((4 - 3 * t) * t + 1) * t / 2, k[3] = (t - 1) * t * t / 2;
    };
    const float steep = 1.2f * to_w / w;
    const auto sharp = [steep](float v, float low, float high) {
        if (high - low < 32) return std::clamp(v, low, high);  // no edge: the grain of a flat part
        return low + (high - low) * std::clamp(((v - low) / (high - low) - 0.5f) * steep + 0.5f, 0.0f, 1.0f);
    };
    for (int y = 0; y < to_h; y++) {
        const float sy = (y + 0.5f) * h / to_h - 0.5f;
        const int iy = (int)std::floor(sy);
        float ky[4], kx[4];
        weigh(sy - iy, ky);
        for (int x = 0; x < to_w; x++) {
            const float sx = (x + 0.5f) * w / to_w - 0.5f;
            const int ix = (int)std::floor(sx);
            weigh(sx - ix, kx);
            float l = 0, a = 0, l0 = 255, l1 = 0, a0 = 255, a1 = 0;
            for (int j = 0; j < 4; j++)
                for (int i = 0; i < 4; i++) {
                    const uint8_t *s = &from[((size_t)std::clamp(iy - 1 + j, 0, h - 1) * w + std::clamp(ix - 1 + i, 0, w - 1)) * 2];
                    const float k = kx[i] * ky[j];
                    a += s[1] * k, l += (float)s[0] * s[1] * k;
                    a0 = std::min(a0, (float)s[1]), a1 = std::max(a1, (float)s[1]);
                    if (s[1]) l0 = std::min(l0, (float)s[0]), l1 = std::max(l1, (float)s[0]);
                }
            uint8_t *o = &out[((size_t)y * to_w + x) * 2];
            o[0] = a1 > 0 ? (uint8_t)(sharp(a > 1 ? std::clamp(l / a, l0, l1) : (l0 + l1) / 2, l0, l1) + 0.5f) : 0;
            o[1] = (uint8_t)(sharp(a, a0, a1) + 0.5f);
        }
    }
    return out;
}
}  // namespace

void draw_own(uint8_t *la) {
    memset(la, 0, kBytes);
    constexpr float strong = 0, light = 0.62f, white = 1;
    draw(la, Game, 44, [&](Pixel &p) {  // a GamePad
        p.put(box(p.p, 2, 9, 42, 35, 8), strong);
        p.put(box(p.p, 12, 14, 32, 29, 1), light);
        p.put(box(p.p, 5.8f, 15, 8.2f, 23, 0.4f), white), p.put(box(p.p, 3, 17.8f, 11, 20.2f, 0.4f), white);
        p.put(disk(p.p, 37, 15.5f, 1.5f), white), p.put(disk(p.p, 37, 22.5f, 1.5f), white);
        p.put(disk(p.p, 33.9f, 19, 1.5f), white), p.put(disk(p.p, 40.1f, 19, 1.5f), white);
    });
    draw(la, Screens, 44, [&](Pixel &p) {  // two screens, the lower one narrower
        p.put(box(p.p, 3, 4, 41, 25, 3), strong), p.put(box(p.p, 7, 8, 37, 21, 1), light);
        p.put(box(p.p, 9, 28, 35, 41, 3), strong), p.put(box(p.p, 13, 31, 31, 38, 1), light);
    });
    draw(la, Saves, 44, [&](Pixel &p) {  // an SD card, and an arrow into it
        p.put(polygon(p.p, {{8, 3}, {27, 3}, {36, 12}, {36, 41}, {8, 41}}) + 1, light);
        p.put(polygon(p.p, {{18.5f, 13}, {25.5f, 13}, {25.5f, 23}, {31.5f, 23}, {22, 34}, {12.5f, 23}, {18.5f, 23}}), strong);
    });
    draw(la, Online, 44, [&](Pixel &p) {  // a globe
        const float globe = disk(p.p, 22, 22, 18);
        p.put(globe, light);
        const float inside = globe + 1;
        p.put(ring(globe, 1.4f), strong);
        p.put(std::min(inside, segment(p.p, {4, 22}, {40, 22}, 1.2f)), strong);
        p.put(std::min(inside, segment(p.p, {22, 4}, {22, 40}, 1.2f)), strong);
        const float squeezed = 18 - std::hypot((p.p.x - 22) * 2.1f, p.p.y - 22);  // the meridians
        p.put(std::min(inside, ring(squeezed, 1.6f)), strong);
    });
    draw(la, System, 44, [&](Pixel &p) {  // sliders
        const float at[3] = {14, 30, 18};
        for (int i = 0; i < 3; i++) {
            const float y = 11 + 11.0f * i;
            p.put(box(p.p, 3, y - 2.5f, 41, y + 2.5f, 2.5f), light), p.put(disk(p.p, at[i], y, 5.5f), strong);
        }
    });
    draw(la, Exit, 44, [&](Pixel &p) {  // a door, and the way out
        p.put(box(p.p, 4, 3, 28, 41, 1), light);
        p.put(polygon(p.p, {{4, 3}, {18, 8}, {18, 43}, {4, 41}}), strong);
        p.put(polygon(p.p, {{23, 19}, {32, 19}, {32, 12}, {42, 22}, {32, 32}, {32, 25}, {23, 25}}), strong);
    });
    draw(la, Back, 44, [&](Pixel &p) {
        p.put(box(p.p, 12, 12.5f, 37, 36, 11.7f), strong), p.cut(box(p.p, 5, 19, 30.5f, 29.5f, 5.2f)), p.cut(box(p.p, 0, 19, 16, 44, 0));
        p.put(polygon(p.p, {{18, 5}, {18, 27}, {5, 16}}), strong);
    });
    draw(la, Close, 44, [&](Pixel &p) {
        p.put(std::max(segment(p.p, {13, 13}, {31, 31}, 4.2f), segment(p.p, {31, 13}, {13, 31}, 4.2f)), white);
    });
    for (int i = Game; i <= Exit; i++) make_small(la, (Piece)i);
    draw(la, SideArrow, 78, [&](Pixel &p) {  // a wide arrow head to the right, its back hollow
        const float d = std::min(polygon(p.p, {{8, 6}, {70, 64}, {8, 122}}), std::hypot(p.p.x + 106, p.p.y - 64) - 128);
        p.put(polygon({p.p.x - 1, p.p.y - 3}, {{10, 8}, {70, 64}, {10, 120}}), 0.2f, 0.25f);
        p.cut(128 - std::hypot(p.p.x + 106, p.p.y - 64));
        p.put(d, p.p.y < 64 ? 0.98f : 0.89f);
    });
    const auto key = [&](Pixel &p) {
        p.put(disk(p.p, 28, 32, 26), 0.45f, 0.9f), p.put(disk(p.p, 28, 29, 25), 0.98f);
        return P{p.p.x - 28, p.p.y - 29};
    };
    draw(la, KeyA, 56, [&](Pixel &p) {
        const P q = key(p);
        p.put(std::max({segment(q, {-8, 10}, {0, -11}, 2), segment(q, {0, -11}, {8, 10}, 2), segment(q, {-5, 3.5f}, {5, 3.5f}, 2)}), 0.25f);
    });
    draw(la, KeyB, 56, [&](Pixel &p) {
        const P q = key(p);
        p.put(std::max(ring(box(q, -7, -11, 6, 0, 4), 2), ring(box(q, -7, 0, 8, 10, 4), 2)), 0.25f);
        p.put(segment(q, {-7, -11}, {-7, 10}, 2), 0.25f);
    });
    draw(la, Disk, 64, [&](Pixel &p) { p.put(disk(p.p, 32, 32, 31), white); });
    draw(la, Triangle, 32, [&](Pixel &p) { p.put(polygon(p.p, {{6, 3}, {28, 16}, {6, 29}}), white); });
    draw(la, Shadow, 64, [&](Pixel &p) {
        const float in = std::clamp(1 - std::hypot(p.p.x - 32, p.p.y - 32) / 31, 0.0f, 1.0f);
        p.put(100, white, in * in * (3 - 2 * in));
    });
    draw(la, Ramp, 8, [&](Pixel &p) { p.put(100, p.p.y / 64); });
    draw(la, Curve, 512, [&](Pixel &p) {  // the foot of a subpage's heading: lowest in the middle
        const float across = (p.p.x - 256) / 256 * 0.83f;
        p.put(30 * std::sqrt(1 - across * across) - p.p.y, white);
    });
}

void place(uint8_t *la, Piece piece, const uint8_t *rgba, int w, int h) {
    std::vector<uint8_t> grey((size_t)w * h * 2);
    for (size_t i = 0; i < (size_t)w * h; i++) {
        const uint8_t *s = rgba + i * 4;
        grey[i * 2] = (uint8_t)((s[0] * 77 + s[1] * 150 + s[2] * 29) >> 8);
        grey[i * 2 + 1] = s[3];
    }
    const Cell c = kCells[piece];
    if (c.w > w + w / 8) grey = enlarge(grey, w, h, c.w, c.h), w = c.w, h = c.h;
    resize(grey.data(), w, w, h, la, c);
    make_small(la, piece);
}
}  // namespace overlay::art
