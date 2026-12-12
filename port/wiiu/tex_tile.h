// Rows of texels (or of BC blocks) into the Wii U GPU's plainest tiled layout, 1D_TILED_THIN1: 8x8 elements at a time, the tiles in rows.
// Done by the CPU, since a console stopped on block-compressed textures left linear (vc_texture in gx2_backend.cpp).
#pragma once
#include <cstdint>
#include <cstring>

namespace textile {
using u8 = uint8_t;
using u32 = uint32_t;
inline u32 up8(u32 v) { return (v + 7) & ~7u; }
// a level's bytes, w by h elements of unit bytes each
inline u32 level_size(u32 w, u32 h, u32 unit) { return up8(w) * up8(h) * unit; }
// where an element lies in its tile, which differs by its size (4, 8 or 16 bytes)
inline u32 place(u32 x, u32 y, u32 unit) {
    const u32 x0 = x & 1, x1 = x >> 1 & 1, x2 = x >> 2 & 1, y0 = y & 1, y1 = y >> 1 & 1, y2 = y >> 2 & 1;
    if (unit == 4) return x0 | x1 << 1 | y0 << 2 | x2 << 3 | y1 << 4 | y2 << 5;
    if (unit == 8) return x0 | y0 << 1 | x1 << 2 | x2 << 3 | y1 << 4 | y2 << 5;
    return y0 | x0 << 1 | x1 << 2 | x2 << 3 | y1 << 4 | y2 << 5;
}
inline void tile(const u8 *src, u32 w, u32 h, u32 unit, u8 *dst) {
    const u32 pitch = up8(w);
    u32 at[64];
    for (u32 i = 0; i < 64; i++) at[i] = place(i & 7, i >> 3, unit) * unit;
    for (u32 y = 0; y < h; y++) {
        u8 *row = dst + (size_t)(y >> 3) * pitch * 8 * unit;
        const u32 *in = at + (y & 7) * 8;
        for (u32 x = 0; x < w; x++, src += unit) memcpy(row + (size_t)(x >> 3) * 64 * unit + in[x & 7], src, unit);
    }
}
}  // namespace textile
