// The number a Citra or Azahar texture pack gives a texture in its file's name (tex1_<w>x<h>_<hash>_<format>.png): CityHash64 of its largest
// level, either as the game keeps it ("use_new_hash" in the pack's pack.json) or, in most packs, unpacked to rows, the bottom one first.
// Nothing here is a Wii U's, so tools/test_tex_pack.cpp runs it on a PC.
#pragma once
#include <cstdint>
#include <cstring>
#include <utility>

namespace texhash {
using u8 = uint8_t;
using u32 = uint32_t;
using u64 = uint64_t;

// CityHash64 1.1, Copyright (c) 2011 Google, Inc. (MIT licence), by Geoff Pike and Jyrki Alakuijala
constexpr u64 k0 = 0xc3a5c85c97cb3127ull, k1 = 0xb492b66fbe98f273ull, k2 = 0x9ae16a3b2f90404full;
inline u64 f64(const u8 *p) {
    u64 v;
    memcpy(&v, p, 8);
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    v = __builtin_bswap64(v);
#endif
    return v;
}
inline u64 f32(const u8 *p) {
    u32 v;
    memcpy(&v, p, 4);
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    v = __builtin_bswap32(v);
#endif
    return v;
}
inline u64 rot(u64 v, int s) { return s ? (v >> s) | (v << (64 - s)) : v; }
inline u64 mix(u64 v) { return v ^ (v >> 47); }
inline u64 len16(u64 u, u64 v, u64 mul = 0x9ddfea08eb382d69ull) {
    u64 a = (u ^ v) * mul;
    a ^= a >> 47;
    u64 b = (v ^ a) * mul;
    b ^= b >> 47;
    return b * mul;
}
inline std::pair<u64, u64> weak32(const u8 *s, u64 a, u64 b) {
    const u64 w = f64(s), x = f64(s + 8), y = f64(s + 16), z = f64(s + 24);
    a += w;
    b = rot(b + a + z, 21);
    const u64 c = a;
    a += x;
    a += y;
    b += rot(a, 44);
    return {a + z, b + c};
}
inline u64 city64(const u8 *s, size_t len) {
    if (len <= 16) {
        if (len >= 8) {
            const u64 mul = k2 + len * 2, a = f64(s) + k2, b = f64(s + len - 8);
            return len16(rot(b, 37) * mul + a, (rot(a, 25) + b) * mul, mul);
        }
        if (len >= 4) return len16(len + (f32(s) << 3), f32(s + len - 4), k2 + len * 2);
        if (!len) return k2;
        const u32 y = (u32)s[0] + ((u32)s[len >> 1] << 8), z = (u32)len + ((u32)s[len - 1] << 2);
        return mix(y * k2 ^ z * k0) * k2;
    }
    if (len <= 32) {
        const u64 mul = k2 + len * 2, a = f64(s) * k1, b = f64(s + 8), c = f64(s + len - 8) * mul, d = f64(s + len - 16) * k2;
        return len16(rot(a + b, 43) + rot(c, 30) + d, a + rot(b + k2, 18) + c, mul);
    }
    if (len <= 64) {
        const u64 mul = k2 + len * 2;
        u64 a = f64(s) * k2, b = f64(s + 8);
        const u64 c = f64(s + len - 24), d = f64(s + len - 32), e = f64(s + 16) * k2, f = f64(s + 24) * 9, g = f64(s + len - 8), h = f64(s + len - 16) * mul;
        const u64 u = rot(a + g, 43) + (rot(b, 30) + c) * 9, v = ((a + g) ^ d) + f + 1;
        const u64 w = __builtin_bswap64((u + v) * mul) + h, x = rot(e + f, 42) + c, y = (__builtin_bswap64((v + w) * mul) + g) * mul, z = e + f + c;
        a = __builtin_bswap64((x + z) * mul + y) + b;
        b = mix((z + a) * mul + d + h) * mul;
        return b + x;
    }
    u64 x = f64(s + len - 40), y = f64(s + len - 16) + f64(s + len - 56), z = len16(f64(s + len - 48) + len, f64(s + len - 24));
    auto v = weak32(s + len - 64, len, z), w = weak32(s + len - 32, y + k1, x);
    x = x * k1 + f64(s);
    len = (len - 1) & ~(size_t)63;
    do {
        x = rot(x + y + v.first + f64(s + 8), 37) * k1;
        y = rot(y + v.second + f64(s + 48), 42) * k1;
        x ^= w.second;
        y += v.first + f64(s + 40);
        z = rot(z + w.first, 33) * k1;
        v = weak32(s, v.second * k1, x + w.first);
        w = weak32(s + 32, z + w.second, y + f64(s + 16));
        std::swap(z, x);
        s += 64;
        len -= 64;
    } while (len);
    return len16(len16(v.first, w.first) + mix(y) * k1 + z, len16(v.second, w.second) + x);
}

constexpr u8 BITS[14] = {32, 24, 16, 16, 16, 16, 16, 8, 8, 8, 4, 4, 4, 8};        // a texel as the game keeps it
constexpr u8 BYTES[14] = {4, 3, 2, 2, 2, 4, 4, 4, 4, 4, 4, 4, 4, 4};               // and unpacked: the first five stay as they are
inline u32 raw_size(u32 w, u32 h, u32 fmt) { return w * h / 8 * BITS[fmt]; }
inline u32 row_size(u32 w, u32 h, u32 fmt) { return w * h * BYTES[fmt]; }

inline u8 clamp8(int v) { return (u8)(v < 0 ? 0 : v > 255 ? 255 : v); }
// a 4x4 ETC1 block, out[4 * y + x][3]
inline void etc1(u64 b, u8 out[16][3]) {
    static const int table[8][2] = {{2, 8}, {5, 17}, {9, 29}, {13, 42}, {18, 60}, {24, 80}, {33, 106}, {47, 183}};
    const u32 hi = (u32)(b >> 32), lo = (u32)b;
    int c[2][3];
    for (int k = 0; k < 3; k++) {
        const int s = 24 - 8 * k;
        if (hi & 2) {
            const int a = (hi >> (s + 3)) & 31, d = (int)((hi >> s) & 7), e = (a + (d > 3 ? d - 8 : d)) & 31;
            c[0][k] = a << 3 | a >> 2;
            c[1][k] = e << 3 | e >> 2;
        } else {
            c[0][k] = (int)((hi >> (s + 4)) & 15) * 17;
            c[1][k] = (int)((hi >> s) & 15) * 17;
        }
    }
    const int *t[2] = {table[(hi >> 5) & 7], table[(hi >> 2) & 7]};
    u8 made[2][4][3];  // a half's four colours: near and far, up and down
    for (int half = 0; half < 2; half++)
        for (int i = 0; i < 4; i++)
            for (int k = 0; k < 3; k++) made[half][i][k] = clamp8(c[half][k] + (i & 2 ? -t[half][i & 1] : t[half][i & 1]));
    for (u32 x = 0; x < 4; x++)
        for (u32 y = 0; y < 4; y++) {
            const u32 n = 4 * x + y;
            memcpy(out[4 * y + x], made[hi & 1 ? y >> 1 : x >> 1][(lo >> n & 1) | (lo >> (16 + n) & 1) << 1], 3);
        }
}

// src's 8x8 tiles as rows in out (row_size bytes), the bottom one first. Both sides of the texture are multiples of 8.
inline void rows(const u8 *src, u32 w, u32 h, u32 fmt, u8 *out) {
    u8 at[8][8];
    for (u32 y = 0; y < 8; y++)
        for (u32 x = 0; x < 8; x++) at[y][x] = (u8)((x & 1) | (y & 1) << 1 | (x & 2) << 1 | (y & 2) << 2 | (x & 4) << 2 | (y & 4) << 3);
    const u32 tile = 8 * BITS[fmt], px = BYTES[fmt];
    for (u32 ty = 0; ty < h / 8; ty++)
        for (u32 tx = 0; tx < w / 8; tx++, src += tile) {
            u8 colour[4][16][3];
            if (fmt >= 12)
                for (u32 b = 0; b < 4; b++) etc1(f64(src + (fmt == 13 ? 16 * b + 8 : 8 * b)), colour[b]);
            for (u32 y = 0; y < 8; y++) {
                u8 *o = out + ((size_t)(h - 1 - (ty * 8 + y)) * w + tx * 8) * px;
                for (u32 x = 0; x < 8; x++, o += px) {
                    const u32 m = at[y][x];
                    u8 r = 0, g = 0, b = 0, a = 255;
                    switch (fmt) {
                    case 0: memcpy(o, src + m * 4, 4); continue;
                    case 1: memcpy(o, src + m * 3, 3); continue;
                    case 2: case 3: case 4: memcpy(o, src + m * 2, 2); continue;
                    case 5: r = g = b = src[m * 2 + 1], a = src[m * 2]; break;
                    case 6: r = src[m * 2 + 1], g = src[m * 2]; break;
                    case 7: r = g = b = src[m]; break;
                    case 8: a = src[m]; break;
                    case 9: r = g = b = (u8)((src[m] >> 4) * 17), a = (u8)((src[m] & 15) * 17); break;
                    case 10: r = g = b = (u8)((src[m / 2] >> (m & 1) * 4 & 15) * 17); break;
                    case 11: a = (u8)((src[m / 2] >> (m & 1) * 4 & 15) * 17); break;
                    default: {
                        const u32 k = x / 4 + 2 * (y / 4), n = (x & 3) * 4 + (y & 3);
                        const u8 *c = colour[k][4 * (y & 3) + (x & 3)];
                        r = c[0], g = c[1], b = c[2];
                        if (fmt == 13) a = (u8)((src[16 * k + n / 2] >> (n & 1) * 4 & 15) * 17);
                    }
                    }
                    o[0] = r, o[1] = g, o[2] = b, o[3] = a;
                }
            }
        }
}
}  // namespace texhash
