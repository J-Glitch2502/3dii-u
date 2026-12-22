// Finds the 128x128 picture of an account's face in the larger one of its whole Mii, where the same head is about 1.4 times as large:
// the part of the larger picture that shows the same as the small one. Both are R, G, B, A with the top row first.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdlib>

namespace wiiu::mii_face {
constexpr int FACE = 128, BODY_W = 270, BODY_H = 360;
struct Part {
    int x = 0, y = 0, side = 0;  // side 0: the two don't show the same
};
inline Part fit(const uint8_t *face, const uint8_t *body) {
    const auto alpha = [](const uint8_t *p, int w, int x, int y) { return (int)p[(y * w + x) * 4 + 3]; };
    const auto top = [&](const uint8_t *p, int w, int h) {
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++)
                if (alpha(p, w, x, y) > 127) return y;
        return -1;
    };
    const int face_top = top(face, FACE, FACE), body_top = top(body, BODY_W, BODY_H);
    Part best;
    if (face_top < 0 || body_top < 0) return best;
    constexpr int STEP = 4, SAMPLES = (FACE / STEP) * (FACE / STEP);
    int least = SAMPLES * 255 / 25;  // 4% off is another picture
    for (int side = 160; side <= 192; side++)
        for (int dx = -3; dx <= 3; dx++)
            for (int dy = -3; dy <= 3; dy++) {
                const int x0 = (BODY_W - side) / 2 + dx, y0 = body_top - (face_top * side + FACE / 2) / FACE + dy;
                if (y0 < 0 || y0 + side > BODY_H) continue;
                int off = 0;
                for (int y = STEP / 2; y < FACE && off < least; y += STEP)
                    for (int x = STEP / 2; x < FACE; x += STEP)
                        off += std::abs(alpha(face, FACE, x, y) - alpha(body, BODY_W, x0 + (2 * x + 1) * side / (2 * FACE), y0 + (2 * y + 1) * side / (2 * FACE)));
                if (off < least) least = off, best = {x0, y0, side};
            }
    return best;
}
}  // namespace wiiu::mii_face
