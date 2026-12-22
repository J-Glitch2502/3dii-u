// The pictures of amiibo Settings' Mii picker, from the console's own copy (mii_picker_pack.h). make() is builder/miipicker.py's unpack,
// layouts, picture and parts, and gives the same pictures to within a shade (tools/test_mii_picker_pack.py compares them); the resizing,
// layering and putting together follow Pillow's, which miipicker.py uses. The rest reads amiibo Settings and keeps the pictures on the SD card.
// The options menu's icons, from System Settings, come the same way (overlay_pack.h): their archives and pictures are of the same kinds.
#include "mii_picker_pack.h"
#include "overlay_pack.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <functional>
#include <map>
#include <memory>

namespace mii_picker_pack {
namespace {

using u8 = uint8_t;
using u16 = uint16_t;
using u32 = uint32_t;
using u64 = uint64_t;

constexpr u32 k_max_archive = 64u << 20;
[[maybe_unused]] constexpr u32 k_version = 2;  // miipicker.py's VERSION: a pack of another is made anew

u32 be32(const u8 *p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }
u16 be16(const u8 *p) { return (u16)(p[0] << 8 | p[1]); }

// the first thing that went wrong (the console's build has no exceptions): each step stops once there's one
std::string g_error;
bool bad() { return !g_error.empty(); }
void fail(const std::string &why) {
    if (g_error.empty()) g_error = why;
}

// ---------------------------------------------------------------- the archive: 'ZCMP', 128 bytes of header, one zlib stream

class Inflater {
public:
    Inflater(const u8 *in, size_t n, u8 *out, size_t size) : p_(in), end_(in + n), out_(out), size_(size) {}

    size_t run() {
        if (end_ - p_ < 2 || (p_[0] & 15) != 8 || (p_[0] << 8 | p_[1]) % 31 || p_[1] & 0x20) return fail("not a zlib stream"), 0;
        p_ += 2;
        for (bool last = false; !last && !bad();) {
            last = bits(1);
            switch (bits(2)) {
            case 0: stored(); break;
            case 1: fixed(); break;
            case 2: dynamic(); break;
            default: fail("a damaged archive");
            }
        }
        if (pad_ * 8 > (u32)count_) fail("an archive cut short");
        return bad() ? 0 : at_;
    }

private:
    struct Huffman {
        u16 t[1 << 15];  // by the next 15 bits: its length << 9 | its symbol, 0 for no code
    };

    void fill() {
        while (count_ <= 56) {
            u64 b = 0;
            if (p_ < end_) b = *p_++;
            else pad_++;
            buf_ |= b << count_;
            count_ += 8;
        }
    }
    u32 bits(int k) {
        if (count_ < k) fill();
        const u32 v = (u32)(buf_ & ((1ull << k) - 1));
        buf_ >>= k;
        count_ -= k;
        return v;
    }
    static bool build(Huffman &h, const u8 *len, int n) {
        int count[16] = {}, next[16] = {};
        for (int i = 0; i < n; i++) count[len[i]]++;
        count[0] = 0;
        int left = 1;
        for (int l = 1; l < 16; l++)
            if ((left = (left << 1) - count[l]) < 0) return fail("a damaged archive"), false;
        for (int l = 1, code = 0; l < 16; l++) next[l] = code = (code + count[l - 1]) << 1;
        memset(h.t, 0, sizeof h.t);
        for (int s = 0; s < n; s++) {
            const int l = len[s];
            if (!l) continue;
            u32 code = next[l]++, r = 0;
            for (int i = 0; i < l; i++) r |= (code >> i & 1) << (l - 1 - i);
            for (u32 k = r; k < (1u << 15); k += 1u << l) h.t[k] = (u16)(l << 9 | s);
        }
        return true;
    }
    int decode(const Huffman &h) {
        if (count_ < 15) fill();
        const u16 e = h.t[buf_ & 0x7fff];
        if (!e) return fail("a damaged archive"), -1;
        buf_ >>= e >> 9;
        count_ -= e >> 9;
        return e & 511;
    }
    bool put(u8 b) {
        if (at_ >= size_) return fail("an archive larger than it says"), false;
        out_[at_++] = b;
        return true;
    }
    void stored() {
        bits(count_ & 7);
        const u32 len = bits(16), inverse = bits(16);
        if ((len ^ 0xffff) != inverse) return fail("a damaged archive");
        for (u32 i = 0; i < len; i++)
            if (!put((u8)bits(8))) return;
    }
    void codes(const Huffman &lit, const Huffman &dist) {
        static const u16 k_len[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
        static const u8 k_len_extra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
        static const u16 k_dist[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073,
                                       4097, 6145, 8193, 12289, 16385, 24577};
        static const u8 k_dist_extra[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
        for (;;) {
            int s = decode(lit);
            if (s < 0) return;
            if (s < 256) {
                if (!put((u8)s)) return;
                continue;
            }
            if (s == 256) return;
            if ((s -= 257) >= 29) return fail("a damaged archive");
            const u32 len = k_len[s] + bits(k_len_extra[s]);
            const int d = decode(dist);
            if (d < 0 || d >= 30) return fail("a damaged archive");
            const u32 back = k_dist[d] + bits(k_dist_extra[d]);
            if (back > at_ || len > size_ - at_) return fail("a damaged archive");
            for (u32 i = 0; i < len; i++, at_++) out_[at_] = out_[at_ - back];
        }
    }
    void fixed() {
        auto lit = std::make_unique<Huffman>(), dist = std::make_unique<Huffman>();
        u8 len[30], lit_len[288];
        memset(len, 5, 30);
        memset(lit_len, 8, 144);
        memset(lit_len + 144, 9, 112);
        memset(lit_len + 256, 7, 24);
        memset(lit_len + 280, 8, 8);
        if (build(*lit, lit_len, 288) && build(*dist, len, 30)) codes(*lit, *dist);
    }
    void dynamic() {
        static const u8 k_order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
        const int nlit = bits(5) + 257, ndist = bits(5) + 1, ncode = bits(4) + 4;
        if (nlit > 286 || ndist > 30) return fail("a damaged archive");
        u8 len[320] = {};
        for (int i = 0; i < ncode; i++) len[k_order[i]] = (u8)bits(3);
        auto lit = std::make_unique<Huffman>(), dist = std::make_unique<Huffman>();
        if (!build(*lit, len, 19)) return;
        memset(len, 0, sizeof len);
        for (int i = 0; i < nlit + ndist;) {
            const int s = decode(*lit);
            if (s < 0) return;
            if (s < 16) {
                len[i++] = (u8)s;
                continue;
            }
            int repeat;
            u8 value = 0;
            if (s == 16) {
                if (!i) return fail("a damaged archive");
                value = len[i - 1];
                repeat = 3 + bits(2);
            } else if (s == 17) repeat = 3 + bits(3);
            else repeat = 11 + bits(7);
            if (i + repeat > nlit + ndist) return fail("a damaged archive");
            while (repeat--) len[i++] = value;
        }
        if (!len[256]) return fail("a damaged archive");
        if (build(*lit, len, nlit) && build(*dist, len + nlit, ndist)) codes(*lit, *dist);
    }

    const u8 *p_, *end_;
    u8 *out_;
    size_t size_, at_ = 0;
    u64 buf_ = 0;
    int count_ = 0;
    u32 pad_ = 0;
};

struct Bundle {
    u8 *data = nullptr;
    size_t size = 0;
    Bundle() = default;
    Bundle(const Bundle &) = delete;
    ~Bundle() { free(data); }
};

// (malloc, not a vector: the console's build has no exceptions, so a vector that can't be had would end the game)
void unpack(const u8 *data, size_t n, Bundle &out) {
    if (n < 132 || memcmp(data, "ZCMP", 4)) return fail("not the archive of amiibo Settings");
    const u32 size = be32(data + 16);
    if (!size || size > k_max_archive) return fail("an archive larger than any known");
    if (!(out.data = (u8 *)malloc(size))) return fail("not enough memory");
    out.size = size;
    if (Inflater(data + 128, n - 128, out.data, size).run() != size) fail("an archive cut short");
}

// ---------------------------------------------------------------- its layouts' SARC archives

using Files = std::vector<std::pair<std::string, std::pair<const u8 *, size_t>>>;  // in the archive's order

Files sarc(const u8 *d, size_t n) {
    Files files;
    if (n < 20 || memcmp(d, "SARC", 4)) return fail("not a SARC archive"), files;
    const u32 header = be16(d + 4), data = be32(d + 12);
    if (header + 12 > n || memcmp(d + header, "SFAT", 4) || data > n) return fail("not a SARC archive"), files;
    const u32 count = be16(d + header + 6), entries = header + 12, names = entries + 16 * count + 8;
    if (names > n) return fail("a damaged SARC archive"), files;
    for (u32 i = 0; i < count; i++) {
        const u8 *e = d + entries + 16 * i;
        const u32 name = be32(e + 4), start = be32(e + 8), end = be32(e + 12);
        const size_t p = names + (size_t)(name & 0xffffff) * 4;
        if (!(p < n && start <= end && end <= n - data)) return fail("a damaged SARC archive"), Files{};
        const u8 *z = (const u8 *)memchr(d + p, 0, n - p);
        if (!z) return fail("a damaged SARC archive"), Files{};
        files.push_back({std::string((const char *)d + p, z - (d + p)), {d + data + start, end - start}});
    }
    return files;
}

std::string basename(const std::string &path) {
    const size_t slash = path.find_last_of('/');
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

std::map<std::string, Files> layouts(const Bundle &bundle) {
    std::map<std::string, Files> found;
    const u8 *b = bundle.data;
    const size_t n = bundle.size;
    for (size_t p = 0; p + 12 <= n && !bad(); p++) {
        if (memcmp(b + p, "SARC", 4) || b[p + 6] != 0xfe || b[p + 7] != 0xff) continue;
        const u32 size = be32(b + p + 8);
        const Files files = sarc(b + p, std::min<size_t>(size, n - p));
        for (const auto &f : files) {
            const std::string &name = f.first;
            if (name.size() > 6 && !name.compare(name.size() - 6, 6, ".bflyt")) {
                const std::string base = basename(name);
                found[base.substr(0, base.size() - 6)] = files;
            }
        }
    }
    return found;
}

// ---------------------------------------------------------------- pictures, RGBA

struct Image {
    int w = 0, h = 0;
    std::vector<u8> px;  // RGBA rows
    Image() = default;
    Image(int w_, int h_) : w(w_), h(h_), px((size_t)w_ * h_ * 4) {}
    u8 *at(int x, int y) { return &px[((size_t)y * w + x) * 4]; }
    const u8 *at(int x, int y) const { return &px[((size_t)y * w + x) * 4]; }
};

// a GX2 picture as rows (miipicker.untile): w and h in elements of size bytes
std::vector<u8> untile(const u8 *data, size_t n, int w, int h, int size, int tiling) {
    static const char *const k_micro[17] = {nullptr, "x0 x1 x2 y1 y0 y2", "x0 x1 x2 y0 y1 y2", nullptr, "x0 x1 y0 x2 y1 y2", nullptr, nullptr,
                                            nullptr, "x0 y0 x1 x2 y1 y2", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
                                            "y0 x0 x1 x2 y1 y2"};
    const int mode = tiling & 0x1f, swizzle = tiling >> 5;
    if (mode != 2 && mode != 4) return fail("a picture in tile mode " + std::to_string(mode)), std::vector<u8>{};
    if (size > 16 || !k_micro[size]) return fail("a picture of an unknown element size"), std::vector<u8>{};
    const int pitch_align = mode == 4 ? std::max(32, 32 * (256 / (size * 8) / 8)) : std::max(8, 256 / size / 8), rows = mode == 4 ? 16 : 8;
    const int pitch = (w + pitch_align - 1) / pitch_align * pitch_align;
    if (n < (size_t)pitch * ((h + rows - 1) / rows * rows) * size) return fail("too few bytes for a tiled picture"), std::vector<u8>{};
    bool is_y[6];
    int bit[6];
    for (int i = 0; i < 6; i++) is_y[i] = k_micro[size][i * 3] == 'y', bit[i] = k_micro[size][i * 3 + 1] - '0';
    int micro[8][8];
    for (int y = 0; y < 8; y++)
        for (int x = 0; x < 8; x++) {
            int v = 0;
            for (int i = 0; i < 6; i++) v |= ((is_y[i] ? y : x) >> bit[i] & 1) << i;
            micro[y][x] = v * size;
        }
    std::vector<u8> out((size_t)w * h * size);
    u8 *o = out.data();
    if (mode == 2) {
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++, o += size) {
                const size_t a = (size_t)(y / 8 * (pitch / 8) + x / 8) * 64 * size + micro[y & 7][x & 7];
                memcpy(o, data + a, size);
            }
        return out;
    }
    const size_t macro_bytes = 512 * size, per_row = pitch / 32;
    for (int y = 0; y < h; y++) {
        const size_t macro_y = y / 16 * per_row;
        for (int x = 0; x < w; x++, o += size) {
            const int pipe = (y >> 3 ^ x >> 3) & 1;
            const int bank = ((y >> 5 ^ x >> 3) & 1) | ((y >> 4 ^ x >> 4) & 1) << 1;
            const int turned = (pipe | bank << 1) ^ swizzle;
            const size_t total = micro[y & 7][x & 7] + ((x / 32 + macro_y) * macro_bytes >> 3);
            const size_t a = (total & ~(size_t)0xff) << 3 | (size_t)(turned >> 1) << 9 | (size_t)(turned & 1) << 8 | (total & 0xff);
            if (a + size > n) return fail("too few bytes for a tiled picture"), std::vector<u8>{};
            memcpy(o, data + a, size);
        }
    }
    return out;
}

// Pillow's BC decoding (BcnDecode.c): one channel of a BC3 alpha / BC4 / BC5 block
void bc_channel(const u8 *b, u8 out[16]) {
    const int a0 = b[0], a1 = b[1];
    u8 a[8] = {(u8)a0, (u8)a1};
    if (a0 > a1)
        for (int i = 2; i < 8; i++) a[i] = (u8)(((8 - i) * a0 + (i - 1) * a1) / 7);
    else {
        for (int i = 2; i < 6; i++) a[i] = (u8)(((6 - i) * a0 + (i - 1) * a1) / 5);
        a[6] = 0, a[7] = 255;
    }
    const u32 lut1 = b[2] | b[3] << 8 | b[4] << 16, lut2 = b[5] | b[6] << 8 | b[7] << 16;
    for (int i = 0; i < 8; i++) out[i] = a[lut1 >> (3 * i) & 7], out[8 + i] = a[lut2 >> (3 * i) & 7];
}
// a BC3 block's colours, always four (as Pillow does where alpha is apart)
void bc_colour(const u8 *b, u8 out[16][3]) {
    const u16 c[2] = {(u16)(b[0] | b[1] << 8), (u16)(b[2] | b[3] << 8)};
    int p[4][3];
    for (int i = 0; i < 2; i++) {
        int r = (c[i] & 0xf800) >> 8, g = (c[i] & 0x7e0) >> 3, bl = (c[i] & 0x1f) << 3;
        p[i][0] = r | r >> 5, p[i][1] = g | g >> 6, p[i][2] = bl | bl >> 5;
    }
    for (int k = 0; k < 3; k++) p[2][k] = (2 * p[0][k] + p[1][k]) / 3, p[3][k] = (p[0][k] + 2 * p[1][k]) / 3;
    const u32 lut = b[4] | b[5] << 8 | b[6] << 16 | (u32)b[7] << 24;
    for (int i = 0; i < 16; i++)
        for (int k = 0; k < 3; k++) out[i][k] = (u8)p[lut >> (2 * i) & 3][k];
}

// a .bflim as RGBA (miipicker.picture)
Image picture(const u8 *flim, size_t n) {
    if (n < 0x28 || memcmp(flim + n - 0x28, "FLIM", 4)) return fail("not a FLIM picture"), Image{};
    const u8 *im = flim + n - 0x0c;
    const int w = be16(im), h = be16(im + 2), fmt = im[6], tiling = im[7];
    struct Kind {
        int size;
        bool block;
    };
    static const std::map<int, Kind> k_formats = {{0x00, {1, false}}, {0x01, {1, false}}, {0x03, {2, false}}, {0x09, {4, false}},
                                                  {0x0e, {16, true}}, {0x0f, {8, true}},  {0x10, {8, true}},  {0x11, {16, true}},
                                                  {0x14, {4, false}}, {0x17, {16, true}}};
    const auto kind = k_formats.find(fmt);
    if (kind == k_formats.end() || !w || !h || w > 4096 || h > 4096) return fail("a picture in format " + std::to_string(fmt)), Image{};
    const int size = kind->second.size;
    const int ew = kind->second.block ? (w + 3) / 4 : w, eh = kind->second.block ? (h + 3) / 4 : h;
    const std::vector<u8> d = untile(flim, n - 0x28, ew, eh, size, tiling);
    if (d.empty()) return Image{};
    Image out(w, h);
    if (kind->second.block) {
        for (int by = 0; by < eh; by++)
            for (int bx = 0; bx < ew; bx++) {
                const u8 *b = &d[((size_t)by * ew + bx) * size];
                u8 one[16], two[16], rgb[16][3];
                if (fmt == 0x0e || fmt == 0x17) bc_channel(b, two), bc_colour(b + 8, rgb);
                else if (fmt == 0x11) bc_channel(b, one), bc_channel(b + 8, two);
                else bc_channel(b, one);
                for (int i = 0; i < 16; i++) {
                    const int x = bx * 4 + (i & 3), y = by * 4 + (i >> 2);
                    if (x >= w || y >= h) continue;
                    u8 *o = out.at(x, y);
                    if (fmt == 0x0e || fmt == 0x17) o[0] = rgb[i][0], o[1] = rgb[i][1], o[2] = rgb[i][2], o[3] = two[i];
                    else if (fmt == 0x0f) o[0] = o[1] = o[2] = one[i], o[3] = 255;
                    else if (fmt == 0x10) o[0] = o[1] = o[2] = 255, o[3] = one[i];
                    else o[0] = o[1] = o[2] = one[i], o[3] = two[i];
                }
            }
        return out;
    }
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            const u8 *s = &d[((size_t)y * w + x) * size];
            u8 *o = out.at(x, y);
            switch (fmt) {
            case 0x00: o[0] = o[1] = o[2] = s[0], o[3] = 255; break;
            case 0x01: o[0] = o[1] = o[2] = 255, o[3] = s[0]; break;
            case 0x03: o[0] = o[1] = o[2] = s[0], o[3] = s[1]; break;
            default: memcpy(o, s, 4); break;
            }
        }
    return out;
}

// ---------------------------------------------------------------- Pillow's ways with them

using Colour = std::array<int, 4>;
constexpr Colour k_black{0, 0, 0, 0}, k_white{255, 255, 255, 255};
Colour grey(int v, int a) { return {v, v, v, a}; }

// miipicker.layer: each channel from black to white, as Python rounds (half to even)
Image layer(const Image &im, Colour black = k_black, Colour white = k_white, int alpha = 255) {
    u8 lut[4][256];
    for (int c = 0; c < 4; c++)
        for (int i = 0; i < 256; i++) {
            const double v = std::nearbyint(black[c] + (double)((white[c] - black[c]) * i) / 255);
            lut[c][i] = (u8)std::clamp(v, 0.0, 255.0);
        }
    for (int i = 0; i < 256; i++) lut[3][i] = (u8)std::nearbyint((double)(lut[3][i] * alpha) / 255);
    Image out = im;
    for (size_t i = 0; i < out.px.size(); i++) out.px[i] = lut[i & 3][out.px[i]];
    return out;
}

// Image.alpha_composite (AlphaComposite.c)
void composite(Image &dst, const Image &src) {
    for (size_t i = 0; i < dst.px.size(); i += 4) {
        const u8 *s = &src.px[i];
        u8 *d = &dst.px[i];
        if (!s[3]) continue;
        const u32 blend = d[3] * (255u - s[3]), outa255 = s[3] * 255u + blend;
        const u32 coef1 = s[3] * 255u * 255u * (1u << 7) / outa255, coef2 = 255u * (1u << 7) - coef1;
        const auto div255 = [](u32 a) { return ((a >> 8) + a) >> 8; };
        for (int c = 0; c < 3; c++) d[c] = (u8)(div255(s[c] * coef1 + d[c] * coef2 + (0x80u << 7)) >> 7);
        d[3] = (u8)div255(outa255 + 0x80);
    }
}

int floordiv2(int v) { return v >= 0 ? v / 2 : -((-v + 1) / 2); }

// miipicker.stack: layers over each other, each in the middle
Image stack(int w, int h, std::initializer_list<Image> layers) {
    Image out(w, h);
    for (const Image &im : layers) {
        Image placed(w, h);
        const int ox = floordiv2(w - im.w), oy = floordiv2(h - im.h);
        for (int y = 0; y < im.h; y++)
            for (int x = 0; x < im.w; x++)
                if (x + ox >= 0 && x + ox < w && y + oy >= 0 && y + oy < h) memcpy(placed.at(x + ox, y + oy), im.at(x, y), 4);
        composite(out, placed);
    }
    return out;
}

// Image.resize of an RGBA picture: premultiplied, then Resample.c's two passes in fixed point
double bicubic(double x) {
    const double a = -0.5;
    if (x < 0) x = -x;
    if (x < 1) return ((a + 2) * x - (a + 3)) * x * x + 1;
    if (x < 2) return (((x - 5) * x + 8) * x - 4) * a;
    return 0;
}
double sinc(double x) {
    if (x == 0) return 1;
    x *= 3.14159265358979323846;
    return std::sin(x) / x;
}
double lanczos(double x) { return -3 <= x && x < 3 ? sinc(x) * sinc(x / 3) : 0; }

struct Coefficients {
    std::vector<int> first, count, k;
    int ksize = 0;
};
Coefficients coefficients(int in, int out, double (*filter)(double), double support_of_filter) {
    constexpr int precision = 32 - 8 - 2;
    const double scale = (double)in / out, filterscale = std::max(scale, 1.0), support = support_of_filter * filterscale;
    Coefficients c;
    c.ksize = (int)std::ceil(support) * 2 + 1;
    c.k.assign((size_t)out * c.ksize, 0);
    std::vector<double> w(c.ksize);
    for (int xx = 0; xx < out; xx++) {
        const double center = (xx + 0.5) * scale, ss = 1 / filterscale;
        const int xmin = std::max((int)(center - support + 0.5), 0), xmax = std::min((int)(center + support + 0.5), in) - xmin;
        double total = 0;
        for (int x = 0; x < xmax; x++) total += w[x] = filter((x + xmin - center + 0.5) * ss);
        for (int x = 0; x < xmax; x++) {
            const double v = total != 0 ? w[x] / total : w[x];
            c.k[(size_t)xx * c.ksize + x] = (int)(v < 0 ? -0.5 + v * (1 << precision) : 0.5 + v * (1 << precision));
        }
        c.first.push_back(xmin);
        c.count.push_back(xmax);
    }
    return c;
}

Image resize(const Image &im, int w, int h, bool use_lanczos) {
    if (w == im.w && h == im.h) return im;
    if (im.px.empty()) return Image(w, h);
    constexpr int precision = 32 - 8 - 2;
    const auto clip = [](int v) { return (u8)std::clamp(v >> precision, 0, 255); };
    const auto muldiv255 = [](int a, int b) {
        const int t = a * b + 128;
        return ((t >> 8) + t) >> 8;
    };
    Image pre = im;  // RGBa
    for (size_t i = 0; i < pre.px.size(); i += 4) {
        const int a = pre.px[i + 3];
        if (a != 255)
            for (int c = 0; c < 3; c++) pre.px[i + c] = (u8)muldiv255(pre.px[i + c], a);
    }
    double (*filter)(double) = use_lanczos ? lanczos : bicubic;
    const double support = use_lanczos ? 3 : 2;
    const auto across = [&](const Image &in) {  // one pass along the rows
        if (in.w == w) return in;
        const Coefficients c = coefficients(in.w, w, filter, support);
        Image out(w, in.h);
        for (int y = 0; y < in.h; y++)
            for (int x = 0; x < w; x++)
                for (int ch = 0; ch < 4; ch++) {
                    int ss = 1 << (precision - 1);
                    for (int i = 0; i < c.count[x]; i++) ss += in.at(c.first[x] + i, y)[ch] * c.k[(size_t)x * c.ksize + i];
                    out.at(x, y)[ch] = clip(ss);
                }
        return out;
    };
    const auto down = [&](const Image &in) {  // and along the columns
        if (in.h == h) return in;
        const Coefficients c = coefficients(in.h, h, filter, support);
        Image out(in.w, h);
        for (int y = 0; y < h; y++)
            for (int x = 0; x < in.w; x++)
                for (int ch = 0; ch < 4; ch++) {
                    int ss = 1 << (precision - 1);
                    for (int i = 0; i < c.count[y]; i++) ss += in.at(x, c.first[y] + i)[ch] * c.k[(size_t)y * c.ksize + i];
                    out.at(x, y)[ch] = clip(ss);
                }
        return out;
    };
    // the rows first, unless it gets more than twice as much shorter as it gets narrower (Resample.c's horizontal_first)
    Image out = im.h - h > 0 && im.h - h > (im.w - w) * 2 ? across(down(pre)) : down(across(pre));
    for (size_t i = 0; i < out.px.size(); i += 4) {  // back to RGBA
        const int a = out.px[i + 3];
        if (a != 255 && a)
            for (int c = 0; c < 3; c++) out.px[i + c] = (u8)std::min(255, out.px[i + c] * 255 / a);
    }
    return out;
}

// ---------------------------------------------------------------- the picker's parts (miipicker.parts)

std::vector<u8> tex(const Image &im) {
    std::vector<u8> b(28 + im.px.size());
    const u32 v[7] = {0, (u32)im.w, (u32)im.h, 0 /* FMT_RGBA8 */, (u32)im.w, (u32)im.h, (u32)im.px.size()};
    memcpy(b.data(), "VCT1", 4);
    for (int i = 1; i < 7; i++)
        for (int k = 0; k < 4; k++) b[i * 4 + k] = (u8)(v[i] >> (24 - 8 * k));
    memcpy(b.data() + 28, im.px.data(), im.px.size());
    return b;
}

void parts(const Bundle &bundle, std::vector<Picture> &out) {
    const std::map<std::string, Files> found = layouts(bundle);
    const auto get = [&](const std::string &layout, const std::string &name) {
        const auto l = found.find(layout);
        if (l != found.end())
            for (const auto &f : l->second) {
                const std::string base = basename(f.first);
                if (base.substr(0, base.find('^')) == name) return picture(f.second.first, f.second.second);
            }
        fail("this amiibo Settings has no " + layout + "/" + name);
        return Image{};
    };
    std::map<std::string, Image> made;
    const Image grd = get("MiiSelectBg", "MiiSelGrd");
    {
        const Image scan = layer(resize(get("MiiSelectBg", "ScanBg"), grd.w, grd.h, false), {0, 0x38, 0x13, 0});
        const Image green = layer(grd, {0x38, 0xe0, 0x5c, 0});
        Image bg(grd.w, grd.h);
        for (size_t i = 0; i < bg.px.size(); i += 4) {
            for (int c = 0; c < 3; c++) bg.px[i + c] = (u8)(scan.px[i + c] * green.px[i + c] / 255);
            bg.px[i + 3] = 255;
        }
        made["bg"] = std::move(bg);
    }
    const Image card = get("BtnMii", "BtnMii_01"), gloss = get("BtnMii", "BtnMiiAccount_01");
    made["card"] = stack(card.w, card.h, {card, gloss});
    made["card_on"] = stack(card.w, card.h, {layer(card, {0, 48, 0, 0}, {158, 227, 255, 255}), gloss});
    made["head"] = layer(get("BtnMii", "BtnMiiLoading_00"), {255, 255, 255, 0});
    made["crown_me"] = get("IconMii", "IconLoginAccountMii");
    made["crown_account"] = get("IconMii", "IconAccountMii");
    made["crown_favourite"] = get("IconMii", "IconFavoriteMii");
    made["back"] = layer(get("BtnCornerSgrSmallBody", "PictReturnB"), grey(0x46, 0));
    made["next"] = layer(get("BtnCornerCbnRB", "PictNextB"), grey(0x46, 0));
    made["key_b"] = get("BtnCornerSgrSmallLB", "BtnKeyB_s");
    made["key_a"] = get("BtnCornerCbnRB", "BtnKeyA_s");
    made["corner"] = stack(246, 200, {layer(get("BtnCornerSgrSmallLB", "BtnCornerShadowL"), k_black, k_white, 150), get("BtnCornerSgrSmallLB", "BtnCornerL")});
    made["side"] = stack(319, 112, {layer(get("BtnMiiSelectScaleUp", "BtnSideSdw2"), grey(0x50, 0)),
                                    layer(get("BtnMiiSelectScaleUp", "BtnSide"), grey(0xba, 0), grey(0xf0, 255)),
                                    layer(get("BtnMiiSelectScaleUp", "BtnSideSdw1"), grey(0xc8, 0))});
    made["side_off"] = layer(get("BtnMiiSelectScaleUp", "BtnSide"), grey(0x96, 0), grey(0x96, 0x50));
    made["larger"] = layer(get("BtnMiiSelectScaleUp", "BtnScaleUp"), grey(255, 0), grey(0x5c, 255));
    made["smaller"] = layer(get("BtnMiiSelectScaleDown", "BtnScaleDown"), grey(255, 0), grey(0x5c, 255));
    made["frame"] = layer(get("SelectFrame", "SelectFrame_04"), {0, 0xa8, 0xca, 0}, {0, 0xd0, 0xe8, 255});
    made["glow"] = layer(get("SelectFrame", "SelectFrameGlow_00"), {0, 0x9d, 0xce, 0}, {0, 0xc1, 0xf2, 0x66});
    made["balloon"] = layer(get("MiiBalloon", "BalloonCornerLNew"), k_black, grey(0x3c, 255));
    made["balloon_tip"] = layer(get("MiiBalloon", "BalloonCornerC"), k_black, grey(0x3c, 255));
    for (const auto &[side, way] : {std::pair<const char *, const char *>{"B", "down"}, {"T", "up"}}) {
        const std::string name = std::string("BtnArrowMiiSelect_03") + side, tri = std::string("BtnTransTri") + side;
        made[std::string("arrow_") + way] = stack(212, 106, {layer(get(name, tri + "_00"), grey(0x2d, 255), grey(0x2d, 0)),
                                                             layer(get(name, tri + "_02"), grey(0xa0, 0), grey(0xf0, 0xf5), 220),
                                                             layer(get(name, tri + "_01"), k_black, grey(255, 0xf0))});
    }
    for (const char *name : {"card", "card_on", "head", "crown_me", "crown_account", "crown_favourite"}) {
        const Image &im = made[name];
        made[std::string(name) + "_half"] = resize(im, (im.w + 1) / 2, (im.h + 1) / 2, true);
    }
    if (!bad())
        for (auto &[name, im] : made) out.push_back({name, tex(im)});
}

}  // namespace

bool make(const uint8_t *archive, size_t size, std::vector<Picture> &out, std::string &error) {
    out.clear();
    g_error.clear();
    {
        Bundle bundle;
        unpack(archive, size, bundle);
        if (!bad()) parts(bundle, out);
    }
    if (!bad()) return true;
    error = g_error;
    out.clear();
    return false;
}

}  // namespace mii_picker_pack

// ---------------------------------------------------------------- the options menu's pictures, from System Settings (overlay_pack.h)

namespace overlay::pack {
namespace {
using namespace mii_picker_pack;

// Yaz0, which each layout of Set2.pack is in: a bit a step, whether a byte follows as it is or a length and a distance back
void yaz0(const u8 *d, size_t n, Bundle &out) {
    if (n < 16 || memcmp(d, "Yaz0", 4) || !be32(d + 4) || be32(d + 4) > k_max_archive) return fail("not a Yaz0 file");
    const size_t size = be32(d + 4);
    if (!(out.data = (u8 *)malloc(size))) return fail("not enough memory");
    size_t at = 0, p = 16;
    for (u32 flags = 0, left = 0; at < size; left--, flags <<= 1) {
        if (!left) {
            if (p >= n) break;
            flags = d[p++], left = 8;
        }
        if (flags & 0x80) {
            if (p >= n) break;
            out.data[at++] = d[p++];
            continue;
        }
        if (p + 2 > n) break;
        const u32 pair = be16(d + p);
        p += 2;
        size_t count = pair >> 12, back = (pair & 0xfff) + 1;
        if (count) count += 2;
        else if (p < n) count = d[p++] + 0x12;
        else break;
        if (back > at || count > size - at) break;
        for (; count; count--, at++) out.data[at] = out.data[at - back];
    }
    if (at != size) return fail("a damaged Yaz0 file");
    out.size = size;
}

enum Also { HandShadow = art::kPieces, HandWhite, HandLine, PadFront };  // what isn't one of the menu's pieces
struct Wanted {
    int piece;
    const char *layout, *picture;
};
constexpr Wanted k_wanted[] = {
    {art::Game, "ConfigScrollTop_01", "PictB_120"},   {art::Screens, "ConfigScrollTop_01", "PictB_239"}, {art::Saves, "ConfigScrollTop_01", "PictB_174"},
    {art::Online, "ConfigScrollTop_01", "PictB_171"}, {art::System, "ConfigScrollTop_01", "PictB_132"},  {art::Exit, "ConfigScrollTop_01", "PictB_500"},
    {art::Back, "BtnCornerLB", "PictB_012"},          {art::Close, "BtnCornerLB", "PictT_029"},          {art::KeyB, "BtnCornerLB", "BtnKeyB_s"},
    {art::KeyA, "BtnCornerRB", "BtnKeyA_s"},          {art::SideArrow, "BtnSlide_00", "BtnLauncherR_00"},
    {HandShadow, "Cursor", "CursorBaseShadow"},       {HandWhite, "Cursor", "CursorBase_00"},      {HandLine, "Cursor", "CursorBaseAlpha_01"},
    {PadFront, "ConfigReminderDRC", "FirstBootPict_04"}};

// a picture over what is in luminance and alpha there, of the same size; dark: what its black becomes
bool lay(uint8_t *la, int w, int h, const Image &im, float dark) {
    if (im.w != w || im.h != h) return false;
    for (size_t i = 0; i < (size_t)w * h; i++) {
        const u8 *s = &im.px[i * 4];
        const float l = dark + (1 - dark) * ((s[0] * 77 + s[1] * 150 + s[2] * 29) >> 8) / 255.0f, a = s[3] / 255.0f;
        const float under = la[i * 2 + 1] / 255.0f * (1 - a), out = a + under;
        la[i * 2] = out > 0 ? (u8)((l * a + la[i * 2] / 255.0f * under) / out * 255 + 0.5f) : 0;
        la[i * 2 + 1] = (u8)(out * 255 + 0.5f);
    }
    return true;
}
}  // namespace

int make(const Read &read, uint8_t *la, std::string &error) {
    int placed = 0;
    uint8_t *const hand = la + art::kBytes, *const gamepad = hand + kHandBytes;
    memset(hand, 0, kHandBytes + kPadBytes);
    error.clear();
    g_error.clear();
    std::vector<u8> head;
    Files files;
    if (!read(0, 20, head) || memcmp(head.data(), "SARC", 4)) return error = "not a SARC archive", 0;
    const u32 size = be32(&head[8]), data = be32(&head[12]);
    if (data < 20 || data > (1u << 20) || size < data || !read(0, data, head)) return error = "a damaged SARC archive", 0;
    // the names and places alone: the archive is 8 MB, more than a running game may have left, and seven files of it are wanted
    const u32 header = be16(&head[4]);
    if (header + 12 > data || memcmp(&head[header], "SFAT", 4)) return error = "a damaged SARC archive", 0;
    const u32 count = be16(&head[header + 6]), entries = header + 12, names = entries + 16 * count + 8;
    std::string open;
    Bundle layout;
    for (const Wanted &w : k_wanted) {
        if (open != w.layout) {
            open = w.layout;
            files.clear();
            free(layout.data);
            layout.data = nullptr;
            g_error.clear();
            const std::string path = "Common/Layout/" + open + ".szs";
            std::vector<u8> packed;
            for (u32 i = 0; i < count && names <= data && packed.empty(); i++) {
                const u8 *e = &head[entries + 16 * i];
                const size_t p = names + (size_t)(be32(e + 4) & 0xffffff) * 4;
                const u32 start = be32(e + 8), end = be32(e + 12);
                if (p + path.size() + 1 > data || memcmp(&head[p], path.c_str(), path.size() + 1)) continue;
                if (end <= start || end > size - data || end - start > (4u << 20) || !read(data + start, end - start, packed)) break;
            }
            if (packed.empty()) {
                if (error.empty()) error = "no " + open;
                continue;
            }
            yaz0(packed.data(), packed.size(), layout);
            if (!bad()) files = sarc(layout.data, layout.size);
            // the layout itself is an archive in that one
            for (const auto &f : Files(files))
                if (f.first.size() > 4 && !f.first.compare(f.first.size() - 4, 4, ".arc")) {
                    files = sarc(f.second.first, f.second.second);
                    break;
                }
        }
        g_error.clear();
        for (const auto &f : files) {
            const std::string base = basename(f.first);
            if (base.substr(0, base.find('^')) != w.picture) continue;
            const Image im = picture(f.second.first, f.second.second);
            if (bad() || !im.w) break;
            bool fits = true;
            switch (w.piece) {
            case HandShadow: fits = lay(hand, kHand, kHand, im, 0.2f); break;
            case HandWhite: fits = lay(hand, kHand, kHand, im, 0); break;
            case HandLine: fits = lay(hand + kHandBytes / 2, kHand, kHand, im, 0); break;
            case PadFront: fits = lay(gamepad, kPadWidth, kPadHeight, im, 0); break;
            default: art::place(la, (art::Piece)w.piece, im.px.data(), im.w, im.h);
            }
            placed += fits;
            break;
        }
        if (bad() && error.empty()) error = g_error;
    }
    g_error.clear();
    return placed;
}
}  // namespace overlay::pack

#ifdef __WIIU__
// ---------------------------------------------------------------- on the console: amiibo Settings' archive, and the pack on the SD card
#include <atomic>

#include <coreinit/filesystem_fsa.h>
#include <coreinit/ios.h>
#include <coreinit/mutex.h>
#include <coreinit/time.h>
#include <malloc.h>
#include <sys/stat.h>

#include <cstdio>

#include "rt.h"
#include "wiiu.h"

namespace mii_picker_pack {
namespace {

// a file of a system title, through a client of our own that Aroma (Mocha) lets past the game's limits, as quota_growth.cpp's
class SystemFile {
public:
    explicit SystemFile(const char *path) : fd_(FSAAddClient(nullptr)) {
        if (fd_ < 0) return;
        alignas(64) u32 request[16]{};
        request[0] = 0xF8;
        const int mcp = IOS_Open("/dev/mcp", IOS_OPEN_READ);
        bool unlocked = false;
        if (mcp >= 0) {
            const int result = IOS_Ioctl(mcp, 100, request, 4, request, 8);
            IOS_Close(mcp);
            if (!result && request[0] == 0xCAFEBABE && request[1] >= 1) {
                memset(request, 0, sizeof request);
                unlocked = IOS_Ioctl(fd_, 0x28, request, sizeof request, request, sizeof request) == 0;
            }
        }
        if (!unlocked) LOG("[system] the console's own titles can't be read: Aroma's Mocha isn't there\n");
        FSAStat stat{};
        if (unlocked && !FSAGetStat(fd_, path, &stat) && stat.size && stat.size <= k_max_archive &&
            !FSAOpenFileEx(fd_, path, "r", (FSMode)0x660, FS_OPEN_FLAG_NONE, 0, &file_))
            size_ = stat.size;
    }
    ~SystemFile() {
        if (size_) FSACloseFile(fd_, file_);
        if (fd_ >= 0) FSADelClient(fd_);
    }
    SystemFile(const SystemFile &) = delete;
    SystemFile &operator=(const SystemFile &) = delete;
    u32 size() const { return size_; }  // 0: it isn't there, or can't be read
    bool read(u32 from, u32 n, std::vector<u8> &out) {
        out.clear();
        if (from > size_ || n > size_ - from) return false;
        u8 *buf = (u8 *)memalign(64, (n + 63) & ~63u);  // whole cache lines of its own, none shared with the heap's next block
        u32 at = 0;
        for (int got; buf && at < n; at += got)  // in parts, as other file calls of ours read
            if ((got = FSAReadFileWithPos(fd_, buf + at, 1, std::min<u32>(n - at, 256 << 10), from + at, file_, 0)) <= 0) break;
        const bool ok = buf && at == n;
        if (ok) out.assign(buf, buf + n);
        free(buf);
        return ok;
    }

private:
    FSAClientHandle fd_;
    FSAFileHandle file_{};
    u32 size_ = 0;
};

bool have_pack() {
    FILE *f = fopen((std::string(folder) + "/version.txt").c_str(), "r");
    if (!f) return false;
    unsigned v = 0;
    const bool ok = fscanf(f, "%u", &v) == 1 && v == k_version;
    fclose(f);
    return ok;
}

bool write(const std::string &path, const std::vector<u8> &data) {
    FILE *f = fopen(path.c_str(), "wb");
    if (!f) return false;
    const bool ok = fwrite(data.data(), 1, data.size(), f) == data.size();
    return fclose(f) == 0 && ok;
}

// one at a time makes pictures: the Mii list's and the options menu's are asked for by different threads
class Making {
public:
    Making() {
        static OSMutex lock;
        static const bool once = (OSInitMutex(&lock), true);
        (void)once;
        OSLockMutex(lock_ = &lock);
    }
    ~Making() { OSUnlockMutex(lock_); }

private:
    OSMutex *lock_;
};
bool tried, made;

}  // namespace

bool ready() {
    Making one;
    if (!tried) {
        tried = true;
        wiiu::fs_begin(0xC014);
        made = have_pack();
        wiiu::fs_end();
        if (!made) {
            const OSTime t0 = OSGetSystemTime();
            std::vector<u8> archive;
            const char *which = nullptr;
            for (const char *title : {"1006d10a", "1006d20a", "1006d00a"}) {  // Europe, America, Japan
                char path[128];
                snprintf(path, sizeof path, "/vol/storage_mlc01/sys/title/00050030/%s/content/arcmain/main.cbarc.cmp", title);
                wiiu::fs_begin(0xC014);
                {
                    SystemFile file(path);
                    if (file.size()) file.read(0, file.size(), archive);
                }
                wiiu::fs_end();
                if (!archive.empty()) {
                    which = title;
                    break;
                }
            }
            std::vector<Picture> pictures;
            std::string error;
            if (!which) LOG("[mii] no amiibo Settings on this console: the list keeps its plain look\n");
            else if (!make(archive.data(), archive.size(), pictures, error)) LOG("[mii] amiibo Settings (%s): %s\n", which, error.c_str());
            std::vector<u8>().swap(archive);
            if (!pictures.empty()) {
                wiiu::fs_begin(0xC014);
                mkdir("fs:/vol/external01/3dii-u", 0777);
                mkdir(folder, 0777);
                remove((std::string(folder) + "/version.txt").c_str());
                bool ok = true;
                for (const auto &p : pictures) ok = ok && write(std::string(folder) + "/" + p.first + ".tex", p.second);
                ok = ok && write(std::string(folder) + "/version.txt", std::vector<u8>{(u8)('0' + k_version), '\n'});  // last, so a pack that has it is whole
                wiiu::fs_end();
                made = ok;
                LOG("[mii] the Mii list's pictures from this console's amiibo Settings (%s): %s in %u ms\n", which,
                    ok ? "kept on the SD card" : "couldn't be written to the SD card", (u32)OSTicksToMilliseconds(OSGetSystemTime() - t0));
            }
        }
    }
    return made;
}

}  // namespace mii_picker_pack

namespace overlay::pack {
namespace {
constexpr char k_folder[] = "fs:/vol/external01/3dii-u/overlay", k_file[] = "fs:/vol/external01/3dii-u/overlay/pieces.bin";
constexpr u8 k_head[8] = {'O', 'V', 'A', 'R', 0, 0, 0, 3};  // the last its version: another when overlay_art.h's cells or drawings change
std::atomic<bool> done;
u8 *pointing;  // the hand, kept here for whenever it's first drawn

bool there(FILE *f) {
    u8 head[sizeof k_head];
    return fread(head, 1, sizeof head, f) == sizeof head && !memcmp(head, k_head, sizeof head) && !fseek(f, 0, SEEK_END) &&
           ftell(f) == (long)sizeof head + kBytes && !fseek(f, sizeof head, SEEK_SET);
}

void make_pieces() {
    wiiu::fs_begin(0xC015);
    FILE *f = fopen(k_file, "rb");
    const bool have = f && there(f);
    if (f) fclose(f);
    wiiu::fs_end();
    if (have) return;
    const OSTime t0 = OSGetSystemTime();
    for (const char *title : {"10047200", "10047100", "10047000"}) {  // Europe, America, Japan
        char path[128];
        snprintf(path, sizeof path, "/vol/storage_mlc01/sys/title/00050010/%s/content/Common/Package/Set2.pack", title);
        wiiu::fs_begin(0xC015);
        SystemFile file(path);
        wiiu::fs_end();
        if (!file.size()) continue;
        u8 *la = (u8 *)malloc(kBytes);
        if (!la) return;
        art::draw_own(la);
        std::string error;
        const int placed = make(
            [&](u32 at, u32 n, std::vector<u8> &out) {
                wiiu::fs_begin(0xC015);
                const bool ok = file.read(at, n, out);
                wiiu::fs_end();
                return ok;
            },
            la, error);
        bool ok = false;
        if (placed) {
            wiiu::fs_begin(0xC015);
            mkdir("fs:/vol/external01/3dii-u", 0777);
            mkdir(k_folder, 0777);
            if ((f = fopen(k_file, "wb"))) {
                ok = fwrite(k_head, 1, sizeof k_head, f) == sizeof k_head && fwrite(la, 1, kBytes, f) == (size_t)kBytes;
                ok = fclose(f) == 0 && ok;
            }
            wiiu::fs_end();
        }
        free(la);
        LOG("[menu] %d of its pictures from this console's System Settings (%s)%s%s: %s in %u ms\n", placed, title, error.empty() ? "" : ", ", error.c_str(),
            ok ? "kept on the SD card" : "not kept", (u32)OSTicksToMilliseconds(OSGetSystemTime() - t0));
        return;
    }
    LOG("[menu] no System Settings to take pictures from: the options menu has its own\n");
}

bool read_part(u32 at, u32 n, u8 *to) {
    wiiu::fs_begin(0xC015);
    FILE *f = fopen(k_file, "rb");
    const bool ok = f && there(f) && !fseek(f, (long)(sizeof k_head + at), SEEK_SET) && fread(to, 1, n, f) == n;
    if (f) fclose(f);
    wiiu::fs_end();
    return ok;
}
}  // namespace

void prepare() {
    {
        Making one;
        make_pieces();
    }
    u8 *h = (u8 *)malloc(kHandBytes);
    if (h && read_part(art::kBytes, kHandBytes, h) && std::any_of(h, h + kHandBytes, [](u8 b) { return b; })) pointing = h;
    else free(h);
    done.store(true, std::memory_order_release);
}
bool ready() { return done.load(std::memory_order_acquire); }

bool load(uint8_t *la) { return read_part(0, art::kBytes, la); }
bool load_gamepad(uint8_t *la) { return read_part(art::kBytes + kHandBytes, kPadBytes, la); }
const uint8_t *hand() { return ready() ? pointing : nullptr; }
}  // namespace overlay::pack
#endif
