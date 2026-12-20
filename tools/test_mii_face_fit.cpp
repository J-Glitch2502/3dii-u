// An account's face is found again in the larger picture of its whole Mii, and another Mii's isn't.
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>
#include "mii_face_fit.h"
using namespace wiiu::mii_face;

// a head and a body, in the small picture's coordinates; ears set one Mii apart from another
static bool inside(float x, float y, float head, float ears) {
    const float dx = (x - 64) / head, dy = (y - 62) / 38;
    return dx * dx + dy * dy < 1 || (std::fabs(x - 64) < head + ears && std::fabs(y - 60) < 9) || (y > 100 && std::fabs(x - 64) < 14 + (y - 100) * 0.3f);
}
static std::vector<uint8_t> picture(int w, int h, float x0, float y0, float k, float head, float ears) {
    std::vector<uint8_t> p(w * h * 4);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) p[(y * w + x) * 4 + 3] = inside((x + 0.5f - x0) / k, (y + 0.5f - y0) / k, head, ears) ? 255 : 0;
    return p;
}

int main() {
    const auto face = picture(FACE, FACE, 0, 0, 1, 36, 6);
    for (const int side : {168, 177, 186}) {
        const int x = (BODY_W - side) / 2 + 1, y = 30;
        const Part got = fit(face.data(), picture(BODY_W, BODY_H, x, y, side / 128.0f, 36, 6).data());
        assert(std::abs(got.side - side) <= 2 && std::abs(got.x - x) <= 2 && std::abs(got.y - y) <= 2);
        assert(got.x >= 0 && got.y >= 0 && got.x + got.side <= BODY_W && got.y + got.side <= BODY_H);
    }
    assert(!fit(face.data(), picture(BODY_W, BODY_H, 46, 30, 1.38f, 52, 22).data()).side);
    assert(!fit(face.data(), std::vector<uint8_t>(BODY_W * BODY_H * 4).data()).side);
    assert(!fit(face.data(), std::vector<uint8_t>(BODY_W * BODY_H * 4, 255).data()).side);
    puts("Mii faces: found in the larger picture, others turned down");
}
