// The DS Virtual Console menu's pack, made in the game from the console's own DS Virtual Console title (vcmenu_pack.h): what
// builder/vcmenu.py's pack() makes on the PC. Its pictures are read a row at a time and written as they come, so the largest (2048x2048)
// never lies whole in memory. tools/test_vcmenu_pack.py compares it with vcmenu.py's.
#include "vcmenu_pack.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <memory>

namespace vcmenu_pack {
namespace {

using u8 = uint8_t;
using u16 = uint16_t;
using u32 = uint32_t;
using u64 = uint64_t;

// the first thing that went wrong (the console's build has no exceptions): each step stops once there's one
std::string g_error;
bool bad() { return !g_error.empty(); }
void fail(const std::string &why) {
    if (g_error.empty()) g_error = why;
}
void about(const std::string &file) {  // what went wrong, with the file it was in
    if (!g_error.empty()) g_error = file + ": " + g_error;
}

u32 be32(const u8 *p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }
std::string lower(std::string s) {
    for (char &c : s) c = (char)tolower((unsigned char)c);
    return s;
}
bool ends_with(const std::string &s, const char *end) {
    const size_t n = strlen(end);
    return s.size() >= n && !lower(s.substr(s.size() - n)).compare(end);
}

// ---------------------------------------------------------------- deflate, out through a window of 64 KB in parts of 32 KB

class Inflate {
public:
    using Out = std::function<bool(const u8 *, size_t)>;
    Inflate(const u8 *in, size_t n, Out out) : p_(in), end_(in + n), out_(std::move(out)), win_((u8 *)malloc(1 << 16)) {}
    ~Inflate() { free(win_); }

    bool run() {
        if (!win_) return fail("not enough memory"), false;
        if (end_ - p_ < 2 || (p_[0] & 15) != 8 || (p_[0] << 8 | p_[1]) % 31 || p_[1] & 0x20) return fail("not a zlib stream"), false;
        p_ += 2;
        for (bool last = false; !last && !bad();) {
            last = bits(1);
            switch (bits(2)) {
            case 0: stored(); break;
            case 1: fixed(); break;
            case 2: dynamic(); break;
            default: fail("a damaged picture");
            }
        }
        if (!bad() && pad_ * 8 > (u32)count_) fail("a picture cut short");
        if (!bad()) flush();
        return !bad();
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
            if ((left = (left << 1) - count[l]) < 0) return fail("a damaged picture"), false;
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
        if (!e) return fail("a damaged picture"), -1;
        buf_ >>= e >> 9;
        count_ -= e >> 9;
        return e & 511;
    }
    void flush() {
        if (pos_ > done_ && !out_(win_ + (done_ & 0xffff), pos_ - done_)) fail("a picture not as it says");
        done_ = pos_;
    }
    void put(u8 b) {
        win_[pos_ & 0xffff] = b;
        if (!(++pos_ & 0x7fff)) flush();
    }
    void stored() {
        bits(count_ & 7);
        const u32 len = bits(16), inverse = bits(16);
        if ((len ^ 0xffff) != inverse) return fail("a damaged picture");
        for (u32 i = 0; i < len && !bad(); i++) put((u8)bits(8));
    }
    void codes(const Huffman &lit, const Huffman &dist) {
        static const u16 k_len[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
        static const u8 k_len_extra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
        static const u16 k_dist[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073,
                                       4097, 6145, 8193, 12289, 16385, 24577};
        static const u8 k_dist_extra[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
        while (!bad()) {
            int s = decode(lit);
            if (s < 0) return;
            if (s < 256) {
                put((u8)s);
                continue;
            }
            if (s == 256) return;
            if ((s -= 257) >= 29) return fail("a damaged picture");
            const u32 len = k_len[s] + bits(k_len_extra[s]);
            const int d = decode(dist);
            if (d < 0 || d >= 30) return fail("a damaged picture");
            const u64 back = k_dist[d] + bits(k_dist_extra[d]);
            if (back > pos_) return fail("a damaged picture");
            for (u32 i = 0; i < len && !bad(); i++) put(win_[(pos_ - back) & 0xffff]);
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
        if (nlit > 286 || ndist > 30) return fail("a damaged picture");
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
                if (!i) return fail("a damaged picture");
                value = len[i - 1];
                repeat = 3 + bits(2);
            } else if (s == 17) repeat = 3 + bits(3);
            else repeat = 11 + bits(7);
            if (i + repeat > nlit + ndist) return fail("a damaged picture");
            while (repeat--) len[i++] = value;
        }
        if (!len[256]) return fail("a damaged picture");
        if (build(*lit, len, nlit) && build(*dist, len + nlit, ndist)) codes(*lit, *dist);
    }

    const u8 *p_, *end_;
    Out out_;
    u8 *win_;
    u64 pos_ = 0, done_ = 0, buf_ = 0;
    int count_ = 0;
    u32 pad_ = 0;
};

// ---------------------------------------------------------------- PNG, a row at a time as RGBA

struct Png {
    int w = 0, h = 0, type = 0;
    bool alpha = false;  // as Pillow's mode has one: RGBA, LA, or a palette's with tRNS
    u8 palette[256][4] = {};
    std::vector<u8> idat;

    bool open(const std::vector<u8> &f) {
        static const u8 k_sig[8] = {0x89, 'P', 'N', 'G', 13, 10, 26, 10};
        if (f.size() < 8 + 25 || memcmp(f.data(), k_sig, 8)) return fail("not a PNG picture"), false;
        for (int i = 0; i < 256; i++) palette[i][3] = 255;
        bool trns = false;
        for (size_t p = 8; p + 12 <= f.size();) {
            const u32 n = be32(&f[p]);
            if (n > f.size() - p - 12) return fail("a PNG picture cut short"), false;
            const u8 *kind = &f[p + 4], *d = &f[p + 8];
            if (!memcmp(kind, "IHDR", 4) && n >= 13) {
                w = (int)be32(d), h = (int)be32(d + 4), type = d[9];
                if (d[8] != 8 || d[12] || (type != 0 && type != 2 && type != 3 && type != 4 && type != 6) || w <= 0 || h <= 0 || w > 8192 || h > 8192)
                    return fail("a PNG picture of a kind this doesn't read"), false;
            } else if (!memcmp(kind, "PLTE", 4)) {
                for (u32 i = 0; i < n / 3 && i < 256; i++) palette[i][0] = d[i * 3], palette[i][1] = d[i * 3 + 1], palette[i][2] = d[i * 3 + 2];
            } else if (!memcmp(kind, "tRNS", 4)) {
                trns = true;
                if (type == 3)
                    for (u32 i = 0; i < n && i < 256; i++) palette[i][3] = d[i];
            } else if (!memcmp(kind, "IDAT", 4)) {
                idat.insert(idat.end(), d, d + n);
            } else if (!memcmp(kind, "IEND", 4)) {
                break;
            }
            p += 12 + n;
        }
        if (!w) return fail("a PNG picture without its header"), false;
        alpha = type == 4 || type == 6 || (type == 3 && trns);
        return true;
    }

    // each row as RGBA, top first
    bool rows(const std::function<void(const u8 *, int)> &row) {
        const int channels = type == 0 ? 1 : type == 2 ? 3 : type == 3 ? 1 : type == 4 ? 2 : 4;
        const size_t bytes = (size_t)w * channels;
        std::vector<u8> cur(bytes + 1), prev(bytes), rgba((size_t)w * 4);
        size_t have = 0;
        int y = 0;
        Inflate in(idat.data(), idat.size(), [&](const u8 *data, size_t n) {
            while (n) {
                const size_t take = std::min(n, cur.size() - have);
                memcpy(&cur[have], data, take);
                have += take, data += take, n -= take;
                if (have < cur.size()) break;
                have = 0;
                if (y >= h) return false;  // more than the picture holds
                u8 *r = &cur[1];
                const int filter = cur[0];
                for (size_t i = 0; i < bytes; i++) {
                    const int a = i >= (size_t)channels ? r[i - channels] : 0, b = prev[i], c = i >= (size_t)channels ? prev[i - channels] : 0;
                    int add = 0;
                    switch (filter) {
                    case 0: break;
                    case 1: add = a; break;
                    case 2: add = b; break;
                    case 3: add = (a + b) / 2; break;
                    case 4: {
                        const int p = a + b - c, pa = abs(p - a), pb = abs(p - b), pc = abs(p - c);
                        add = pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
                        break;
                    }
                    default: return false;
                    }
                    r[i] = (u8)(r[i] + add);
                }
                memcpy(prev.data(), r, bytes);
                for (int x = 0; x < w; x++) {
                    u8 *o = &rgba[(size_t)x * 4];
                    const u8 *s = r + (size_t)x * channels;
                    switch (type) {
                    case 0: o[0] = o[1] = o[2] = s[0], o[3] = 255; break;
                    case 2: o[0] = s[0], o[1] = s[1], o[2] = s[2], o[3] = 255; break;
                    case 3: memcpy(o, palette[s[0]], 4); break;
                    case 4: o[0] = o[1] = o[2] = s[0], o[3] = s[1]; break;
                    default: memcpy(o, s, 4); break;
                    }
                }
                row(rgba.data(), y++);
            }
            return true;
        });
        if (!in.run()) return false;
        if (y != h) return fail("a PNG picture cut short"), false;
        return true;
    }
};

// ---------------------------------------------------------------- BC1 and BC3, as the GPU reads them (and Pillow's decoder)

void expand565(u16 c, int out[3]) {
    const int r = (c & 0xf800) >> 8, g = (c & 0x7e0) >> 3, b = (c & 0x1f) << 3;
    out[0] = r | r >> 5, out[1] = g | g >> 6, out[2] = b | b >> 5;
}
u16 pack565(const int c[3]) {
    const int r = std::clamp((c[0] * 31 + 127) / 255, 0, 31), g = std::clamp((c[1] * 63 + 127) / 255, 0, 63), b = std::clamp((c[2] * 31 + 127) / 255, 0, 31);
    return (u16)(r << 11 | g << 5 | b);
}

// four colours from the block's spread along its main direction (the box's corners, turned where a channel runs against green)
void encode_colour(const u8 px[16][4], u8 out[8]) {
    int lo[3] = {255, 255, 255}, hi[3] = {0, 0, 0}, mean[3] = {0, 0, 0};
    for (int i = 0; i < 16; i++)
        for (int c = 0; c < 3; c++) lo[c] = std::min<int>(lo[c], px[i][c]), hi[c] = std::max<int>(hi[c], px[i][c]), mean[c] += px[i][c];
    int cov[3] = {0, 0, 0};  // r and b against g, and r against b
    for (int i = 0; i < 16; i++) {
        const int d[3] = {px[i][0] * 16 - mean[0], px[i][1] * 16 - mean[1], px[i][2] * 16 - mean[2]};
        cov[0] += d[0] * d[1], cov[1] += d[2] * d[1], cov[2] += d[0] * d[2];
    }
    int a[3], b[3];
    for (int c = 0; c < 3; c++) {
        const int inset = (hi[c] - lo[c]) >> 4;
        a[c] = hi[c] - inset, b[c] = lo[c] + inset;
    }
    const int widest = hi[1] - lo[1] >= hi[0] - lo[0] && hi[1] - lo[1] >= hi[2] - lo[2] ? 1 : hi[0] - lo[0] >= hi[2] - lo[2] ? 0 : 2;
    if (widest == 1) {
        if (cov[0] < 0) std::swap(a[0], b[0]);
        if (cov[1] < 0) std::swap(a[2], b[2]);
    } else if (widest == 0) {
        if (cov[0] < 0) std::swap(a[1], b[1]);
        if (cov[2] < 0) std::swap(a[2], b[2]);
    } else {
        if (cov[1] < 0) std::swap(a[1], b[1]);
        if (cov[2] < 0) std::swap(a[0], b[0]);
    }
    u16 c0 = pack565(a), c1 = pack565(b);
    if (c0 < c1) std::swap(c0, c1);
    u32 idx = 0;
    if (c0 != c1) {
        int p[4][3];
        expand565(c0, p[0]);
        expand565(c1, p[1]);
        for (int k = 0; k < 3; k++) p[2][k] = (2 * p[0][k] + p[1][k]) / 3, p[3][k] = (p[0][k] + 2 * p[1][k]) / 3;
        for (int i = 0; i < 16; i++) {
            int best = 0, best_d = 1 << 30;
            for (int j = 0; j < 4; j++) {
                const int dr = px[i][0] - p[j][0], dg = px[i][1] - p[j][1], db = px[i][2] - p[j][2];
                const int dd = dr * dr * 3 + dg * dg * 4 + db * db * 2;
                if (dd < best_d) best_d = dd, best = j;
            }
            idx |= (u32)best << (2 * i);
        }
    }
    out[0] = (u8)c0, out[1] = (u8)(c0 >> 8), out[2] = (u8)c1, out[3] = (u8)(c1 >> 8);
    for (int i = 0; i < 4; i++) out[4 + i] = (u8)(idx >> (8 * i));
}

void encode_alpha(const u8 px[16][4], u8 out[8]) {
    int lo = 255, hi = 0;
    for (int i = 0; i < 16; i++) lo = std::min<int>(lo, px[i][3]), hi = std::max<int>(hi, px[i][3]);
    out[0] = (u8)hi, out[1] = (u8)lo;
    u64 idx = 0;
    if (hi != lo) {
        int a[8] = {hi, lo};
        for (int i = 2; i < 8; i++) a[i] = ((8 - i) * hi + (i - 1) * lo) / 7;
        for (int i = 0; i < 16; i++) {
            int best = 0, best_d = 1 << 30;
            for (int j = 0; j < 8; j++)
                if (abs(px[i][3] - a[j]) < best_d) best_d = abs(px[i][3] - a[j]), best = j;
            idx |= (u64)best << (3 * i);
        }
    }
    for (int i = 0; i < 6; i++) out[2 + i] = (u8)(idx >> (8 * i));
}

// ---------------------------------------------------------------- a picture as a .tex (vcmenu.texture)

constexpr u32 FMT_RGBA8 = 0, FMT_BC1 = 1, FMT_BC3 = 3, FMT_LA8 = 8;

bool texture(const std::vector<u8> &file, bool font, Sink &to, const std::string &name, int &w_out, int &h_out, u32 &fmt_out) {
    Png png;
    if (!png.open(file)) return false;
    const int w = png.w, h = png.h;
    u32 fmt = font ? FMT_LA8 : (size_t)w * h <= 64 * 64 ? FMT_RGBA8 : png.alpha ? FMT_BC3 : FMT_BC1;
    const bool blocks = fmt == FMT_BC1 || fmt == FMT_BC3;
    const int sw = blocks ? (w + 3) / 4 * 4 : w, sh = blocks ? (h + 3) / 4 * 4 : h;
    const u32 size = fmt == FMT_RGBA8 ? sw * sh * 4 : fmt == FMT_LA8 ? sw * sh * 2 : (sw / 4) * (sh / 4) * (fmt == FMT_BC3 ? 16 : 8);
    u8 head[28] = {'V', 'C', 'T', '1'};
    const u32 v[6] = {(u32)w, (u32)h, fmt, (u32)sw, (u32)sh, size};
    for (int i = 0; i < 6; i++)
        for (int k = 0; k < 4; k++) head[4 + i * 4 + k] = (u8)(v[i] >> (24 - 8 * k));
    if (!to.begin(name) || !to.write(head, sizeof head)) return fail("couldn't write " + name), false;
    std::vector<u8> out, strip(blocks ? (size_t)sw * 4 * 4 : 0);  // BC: four rows, each as wide as the blocks
    int strip_rows = 0;
    bool ok = true;
    const auto encode_strip = [&]() {
        for (int r = strip_rows; r < 4; r++) memcpy(&strip[(size_t)r * sw * 4], &strip[(size_t)(strip_rows - 1) * sw * 4], (size_t)sw * 4);
        out.resize((size_t)(sw / 4) * (fmt == FMT_BC3 ? 16 : 8));
        u8 *o = out.data();
        for (int bx = 0; bx < sw / 4; bx++) {
            u8 px[16][4];
            for (int i = 0; i < 16; i++) memcpy(px[i], &strip[((size_t)(i >> 2) * sw + bx * 4 + (i & 3)) * 4], 4);
            if (fmt == FMT_BC3) encode_alpha(px, o), o += 8;
            encode_colour(px, o), o += 8;
        }
        ok = ok && to.write(out.data(), out.size());
        strip_rows = 0;
    };
    const bool read = png.rows([&](const u8 *rgba, int y) {
        if (fmt == FMT_RGBA8) {
            ok = ok && to.write(rgba, (size_t)w * 4);
        } else if (fmt == FMT_LA8) {
            out.resize((size_t)w * 2);
            for (int x = 0; x < w; x++) {
                const u8 *s = &rgba[(size_t)x * 4];
                out[x * 2] = (u8)((s[0] * 19595 + s[1] * 38470 + s[2] * 7471 + 0x8000) >> 16);  // Pillow's L
                out[x * 2 + 1] = s[3];
            }
            ok = ok && to.write(out.data(), out.size());
        } else {
            u8 *r = &strip[(size_t)strip_rows * sw * 4];
            memcpy(r, rgba, (size_t)w * 4);
            for (int x = w; x < sw; x++) memcpy(r + (size_t)x * 4, rgba + (size_t)(w - 1) * 4, 4);  // the edge, repeated
            if (fmt == FMT_BC1)
                for (int x = 0; x < sw; x++) r[x * 4 + 3] = 255;
            if (++strip_rows == 4 || y == h - 1) encode_strip();
        }
    });
    if (!to.end()) ok = false;
    if (!read) return false;
    if (!ok) return fail("couldn't write " + name), false;
    w_out = w, h_out = h, fmt_out = fmt;
    return true;
}

// ---------------------------------------------------------------- JSON as Lua (vcmenu.lua)

void lua_string(const std::string &s, std::string &out) {
    out += '"';
    for (unsigned char c : s) {
        if (c >= 32 && c < 127 && c != '"' && c != '\\') out += (char)c;
        else {
            char b[8];
            snprintf(b, sizeof b, "\\%03d", c);
            out += b;
        }
    }
    out += '"';
}

class Json {
public:
    Json(const std::vector<u8> &d, std::string &out) : p_((const char *)d.data()), e_(p_ + d.size()), out_(out) {
        if (e_ - p_ >= 3 && !memcmp(p_, "\xef\xbb\xbf", 3)) p_ += 3;
    }
    bool run() {
        if (!value(0)) return false;
        space();
        return p_ == e_;
    }

private:
    void space() {
        while (p_ < e_ && (*p_ == ' ' || *p_ == '\t' || *p_ == '\n' || *p_ == '\r')) p_++;
    }
    bool word(const char *w) {
        const size_t n = strlen(w);
        if ((size_t)(e_ - p_) < n || memcmp(p_, w, n)) return false;
        p_ += n;
        return true;
    }
    static void utf8(u32 c, std::string &s) {
        if (c < 0x80) s += (char)c;
        else if (c < 0x800) s += (char)(0xc0 | c >> 6), s += (char)(0x80 | (c & 63));
        else if (c < 0x10000) s += (char)(0xe0 | c >> 12), s += (char)(0x80 | (c >> 6 & 63)), s += (char)(0x80 | (c & 63));
        else s += (char)(0xf0 | c >> 18), s += (char)(0x80 | (c >> 12 & 63)), s += (char)(0x80 | (c >> 6 & 63)), s += (char)(0x80 | (c & 63));
    }
    bool hex4(u32 &v) {
        if (e_ - p_ < 4) return false;
        v = 0;
        for (int i = 0; i < 4; i++) {
            const char c = *p_++;
            if (!isxdigit((unsigned char)c)) return false;
            v = v << 4 | (u32)(c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10);
        }
        return true;
    }
    bool string(std::string &s) {
        if (p_ >= e_ || *p_ != '"') return false;
        p_++;
        while (p_ < e_ && *p_ != '"') {
            if (*p_ != '\\') {
                s += *p_++;
                continue;
            }
            if (++p_ >= e_) return false;
            const char c = *p_++;
            switch (c) {
            case '"': s += '"'; break;
            case '\\': s += '\\'; break;
            case '/': s += '/'; break;
            case 'b': s += '\b'; break;
            case 'f': s += '\f'; break;
            case 'n': s += '\n'; break;
            case 'r': s += '\r'; break;
            case 't': s += '\t'; break;
            case 'u': {
                u32 v;
                if (!hex4(v)) return false;
                if (v >= 0xd800 && v < 0xdc00 && e_ - p_ >= 6 && p_[0] == '\\' && p_[1] == 'u') {
                    const char *keep = p_;
                    p_ += 2;
                    u32 low;
                    if (hex4(low) && low >= 0xdc00 && low < 0xe000) v = 0x10000 + ((v - 0xd800) << 10) + (low - 0xdc00);
                    else p_ = keep;
                }
                utf8(v, s);
                break;
            }
            default: return false;
            }
        }
        if (p_ >= e_) return false;
        p_++;
        return true;
    }
    bool value(int depth) {
        if (depth > 256) return false;
        space();
        if (p_ >= e_) return false;
        const char c = *p_;
        if (c == '{' || c == '[') {
            const bool object = c == '{';
            p_++;
            out_ += '{';
            space();
            if (p_ < e_ && *p_ == (object ? '}' : ']')) {
                p_++;
                out_ += '}';
                return true;
            }
            for (;;) {
                if (object) {
                    space();
                    std::string key;
                    if (!string(key)) return false;
                    out_ += '[';
                    lua_string(key, out_);
                    out_ += "]=";
                    space();
                    if (p_ >= e_ || *p_++ != ':') return false;
                }
                if (!value(depth + 1)) return false;
                out_ += ',';
                space();
                if (p_ >= e_) return false;
                if (*p_ == ',') {
                    p_++;
                    continue;
                }
                if (*p_++ != (object ? '}' : ']')) return false;
                out_ += '}';
                return true;
            }
        }
        if (c == '"') {
            std::string s;
            if (!string(s)) return false;
            lua_string(s, out_);
            return true;
        }
        if (word("true")) return out_ += "true", true;
        if (word("false")) return out_ += "false", true;
        if (word("null")) return out_ += "NULL", true;
        if (word("NaN") || word("Infinity") || word("-Infinity")) return out_ += "0", true;
        const char *start = p_;
        if (p_ < e_ && *p_ == '-') p_++;
        while (p_ < e_ && (isdigit((unsigned char)*p_) || *p_ == '.' || *p_ == 'e' || *p_ == 'E' || ((*p_ == '+' || *p_ == '-') && p_ > start && (p_[-1] == 'e' || p_[-1] == 'E')))) {
            p_++;
        }
        const std::string n(start, p_);
        if (n.empty() || n == "-" || !isdigit((unsigned char)n.back())) return false;
        out_ += n == "-0" ? "0" : n;  // (Lua reads a number as JSON writes it)
        return true;
    }

    const char *p_, *e_;
    std::string &out_;
};

// ---------------------------------------------------------------- BMFont's binary format as Lua (vcmenu.bmfont); its pages' names

bool bmfont(const std::vector<u8> &d, std::string &out, std::vector<std::string> &pages) {
    if (d.size() < 4 || memcmp(d.data(), "BMF\x03", 4)) return fail("not a BMFont binary file of version 3"), false;
    const auto le16 = [](const u8 *p) { return (int)(p[0] | p[1] << 8); };
    const auto le32 = [](const u8 *p) { return (u32)(p[0] | p[1] << 8 | p[2] << 16 | (u32)p[3] << 24); };
    std::string info, common, chars = "{", kernings = "{";
    std::string page_list = "{";
    const auto field = [](std::string &s, const char *name, long long v) { s += std::string("[\"") + name + "\"]=" + std::to_string(v) + ","; };
    const auto flag = [](std::string &s, const char *name, bool v) { s += std::string("[\"") + name + "\"]=" + (v ? "true" : "false") + ","; };
    for (size_t p = 4; p + 5 <= d.size();) {
        const int kind = d[p];
        const u32 size = le32(&d[p + 1]);
        const u8 *b = &d[p + 5];
        const size_t n = std::min<size_t>(size, d.size() - p - 5);
        p += 5 + (size_t)size;
        if (p > d.size()) p = d.size();
        if (kind == 1) {
            if (n < 14) return fail("a font's block cut short"), false;
            info = "{";
            field(info, "size", (int16_t)le16(b));
            flag(info, "bold", b[2] & 0x10);
            flag(info, "italic", b[2] & 0x20);
            field(info, "stretchH", le16(b + 4));
            field(info, "aa", b[6]);
            info += "[\"padding\"]={" + std::to_string(b[7]) + "," + std::to_string(b[8]) + "," + std::to_string(b[9]) + "," + std::to_string(b[10]) + ",},";
            info += "[\"spacing\"]={" + std::to_string(b[11]) + "," + std::to_string(b[12]) + ",},";
            field(info, "outline", b[13]);
            const u8 *face = b + 14, *z = (const u8 *)memchr(face, 0, n - 14);
            info += "[\"face\"]=";
            lua_string(std::string((const char *)face, (const char *)(z ? z : b + n)), info);
            info += ",}";
        } else if (kind == 2) {
            if (n < 15) return fail("a font's block cut short"), false;
            common = "{";
            field(common, "lineHeight", le16(b));
            field(common, "base", le16(b + 2));
            field(common, "scaleW", le16(b + 4));
            field(common, "scaleH", le16(b + 6));
            field(common, "pages", le16(b + 8));
            flag(common, "packed", b[10] & 0x80);
            common += "[\"channels\"]={" + std::to_string(b[11]) + "," + std::to_string(b[12]) + "," + std::to_string(b[13]) + "," + std::to_string(b[14]) + ",},}";
        } else if (kind == 3) {
            pages.clear();
            page_list = "{";
            for (size_t i = 0; i < n;) {
                const u8 *z = (const u8 *)memchr(b + i, 0, n - i);
                const size_t len = (z ? z - b : n) - i;
                if (len) {
                    pages.emplace_back((const char *)b + i, len);
                    lua_string(pages.back(), page_list);
                    page_list += ',';
                }
                i += len + 1;
            }
        } else if (kind == 4) {
            for (size_t q = 0; q + 19 < n; q += 20) {
                const u8 *c = b + q;
                chars += "[" + std::to_string(le32(c)) + "]={";
                field(chars, "x", le16(c + 4));
                field(chars, "y", le16(c + 6));
                field(chars, "w", le16(c + 8));
                field(chars, "h", le16(c + 10));
                field(chars, "xo", (int16_t)le16(c + 12));
                field(chars, "yo", (int16_t)le16(c + 14));
                field(chars, "xa", (int16_t)le16(c + 16));
                field(chars, "page", c[18]);
                field(chars, "chnl", c[19]);
                chars += "},";
            }
        } else if (kind == 5) {
            for (size_t q = 0; q + 9 < n; q += 10)
                kernings += "{" + std::to_string(le32(b + q)) + "," + std::to_string(le32(b + q + 4)) + "," + std::to_string((int16_t)le16(b + q + 8)) + ",},";
        }
    }
    if (common.empty()) return fail("a font without its common block"), false;
    out += "{[\"pages\"]=" + page_list + "},[\"chars\"]=" + chars + "},[\"kernings\"]=" + kernings + "},";
    if (!info.empty()) out += "[\"info\"]=" + info + ",";
    out += "[\"common\"]=" + common + ",}";
    return true;
}

// ---------------------------------------------------------------- the pack (vcmenu.pack)

std::string normal(const std::string &path) {  // a path with . and .. gone, in lower case (the console's file names don't mind case)
    std::vector<std::string> parts;
    for (size_t i = 0; i <= path.size();) {
        size_t j = path.find_first_of("/\\", i);
        if (j == std::string::npos) j = path.size();
        const std::string part = path.substr(i, j - i);
        if (part == "..") {
            if (!parts.empty()) parts.pop_back();
        } else if (!part.empty() && part != ".") parts.push_back(lower(part));
        i = j + 1;
    }
    std::string s;
    for (const auto &p : parts) s += (s.empty() ? "" : "/") + p;
    return s;
}

bool walk(Source &from, const std::string &folder, std::vector<std::string> &files, int depth = 0) {
    std::vector<Source::Entry> entries;
    if (depth > 16 || !from.list(folder, entries)) return fail("couldn't list " + (folder.empty() ? std::string("the menu's folder") : folder)), false;
    std::sort(entries.begin(), entries.end(), [](const Source::Entry &a, const Source::Entry &b) { return a.name < b.name; });
    for (const auto &e : entries) {
        const std::string path = folder.empty() ? e.name : folder + "/" + e.name;
        if (e.folder) {
            if (!walk(from, path, files, depth + 1)) return false;
        } else files.push_back(path);
    }
    return true;
}

bool under(const std::string &path, const char *folder) {
    const size_t n = strlen(folder);
    return path.size() > n && !lower(path.substr(0, n)).compare(folder) && path[n] == '/';
}

bool copy(Source &from, Sink &to, const std::string &file, const std::string &name, size_t &bytes) {
    std::vector<u8> d;
    if (!from.read(file, d)) return fail("couldn't read " + file), false;
    if (!to.begin(name) || !to.write(d.data(), d.size()) || !to.end()) return fail("couldn't write " + name), false;
    bytes += d.size();
    return true;
}

bool pack(Source &from, Sink &to, std::string &told) {
    std::vector<std::string> all;
    if (!walk(from, "", all)) return false;
    bool marked = false;
    for (const auto &f : all) marked |= lower(f) == "data/scripts/vcmenus.lua";
    if (!marked) return fail("no DS Virtual Console menu here (data/scripts/vcmenus.lua)"), false;
    std::string files = "{", textures = "{", sounds = "{";
    std::vector<std::string> font_pages;
    size_t bytes = 0;
    int nfiles = 0, ntex = 0, nsnd = 0, nscripts = 0;
    std::vector<u8> d;
    for (const auto &f : all) {  // the data, and which pictures are a font's pages
        const bool data = under(f, "data");
        const bool conf = lower(f) == "configuration_cafe.json";
        if (!conf && !(data && (ends_with(f, ".json") || ends_with(f, ".scene") || ends_with(f, ".sceneanim") || ends_with(f, ".fnt")))) continue;
        if (!from.read(f, d)) return fail("couldn't read " + f), false;
        files += '[';
        lua_string(conf ? "/configuration_cafe.json" : f.substr(4), files);
        files += "]=";
        if (ends_with(f, ".fnt")) {
            std::vector<std::string> pages;
            if (!bmfont(d, files, pages)) return about(f), false;
            const std::string here = f.substr(0, f.find_last_of('/') + 1);
            for (const auto &p : pages) font_pages.push_back(normal(here + p));
        } else if (!Json(d, files).run()) {
            return fail(f + " isn't JSON as expected"), false;
        }
        files += ',';
        nfiles++;
    }
    for (const auto &f : all) {
        if (!ends_with(f, ".png") || !(under(f, "data") || under(f, "assets"))) continue;
        const std::string key = under(f, "data") ? f.substr(4) : "/" + f;
        std::string name = key.substr(1);
        for (size_t i; (i = name.find('/')) != std::string::npos;) name.replace(i, 1, "__");
        name = name.substr(0, name.rfind('.')) + ".tex";
        if (!from.read(f, d)) return fail("couldn't read " + f), false;
        const bool font = std::find(font_pages.begin(), font_pages.end(), normal(f)) != font_pages.end();
        int w, h;
        u32 fmt;
        if (!texture(d, font, to, "tex/" + name, w, h, fmt)) return about(f), false;
        textures += '[';
        lua_string(key, textures);
        textures += "]={[\"file\"]=";
        lua_string("tex/" + name, textures);
        textures += ",[\"w\"]=" + std::to_string(w) + ",[\"h\"]=" + std::to_string(h) + ",[\"format\"]=" + std::to_string(fmt) + ",},";
        ntex++;
    }
    for (const auto &f : all) {
        if (under(f, "data/sounds") && ends_with(f, ".wav")) {
            const std::string n = f.substr(f.find_last_of('/') + 1);
            if (!copy(from, to, f, "snd/" + n, bytes)) return false;
            sounds += '[';
            lua_string("/sounds/" + n, sounds);
            sounds += "]=";
            lua_string("snd/" + n, sounds);
            sounds += ',';
            nsnd++;
        } else if (under(f, "data/scripts")) {
            if (!copy(from, to, f, f.substr(5), bytes)) return false;
            nscripts++;
        }
    }
    std::string lua = "-- DS Virtual Console menu data, made in the game (port/wiiu/vcmenu_pack.cpp) from the console's own copy\n"
                      "local NULL = setmetatable({}, {__name = \"null\"})\nreturn {[\"version\"]=1,[\"files\"]=";
    lua += files + "},[\"textures\"]=" + textures + "},[\"sounds\"]=" + sounds + "},}\n";
    if (!to.begin("data.lua") || !to.write(lua.data(), lua.size()) || !to.end()) return fail("couldn't write data.lua"), false;
    told = std::to_string(nfiles) + " data files, " + std::to_string(ntex) + " pictures, " + std::to_string(nsnd) + " sounds, " +
           std::to_string(nscripts) + " scripts";
    return true;
}

}  // namespace

bool make(Source &from, Sink &to, std::string &error, std::string &told) {
    g_error.clear();
    told.clear();
    if (pack(from, to, told)) return true;
    error = g_error.empty() ? "?" : g_error;
    return false;
}

}  // namespace vcmenu_pack

#ifdef __WIIU__
// ---------------------------------------------------------------- on the console: a DS Virtual Console title's menu, and the pack on the SD card
#include <coreinit/filesystem_fsa.h>
#include <coreinit/ios.h>
#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <malloc.h>
#include <sys/stat.h>

#include <atomic>

#include "rt.h"
#include "wiiu.h"

namespace vcmenu_pack {
namespace {

constexpr char k_version[] = "1";  // of what's made here: one of another is made anew

// The thread that makes the pack never takes the file turn (wiiu::fs_begin), as the Mii heads' doesn't: it reads through a client of its
// own and writes files nothing else opens until the pack is whole. The game's saves wait for that turn, some of them holding the
// kernel's lock, so a slow read here would stop the whole game.

// a step on the card at once (the log otherwise reaches it only as the game ends), should the next one never end
#define STEP(...) (LOG(__VA_ARGS__), wiiu::log_soon = true)

// a client of our own that Aroma (Mocha) lets past the game's limits, as quota_growth.cpp's
struct Client {
    FSAClientHandle fd = FSAAddClient(nullptr);
    bool unlocked = false;
    Client() {
        if (fd < 0) return;
        alignas(64) u32 request[16]{};
        request[0] = 0xF8;
        const int mcp = IOS_Open("/dev/mcp", IOS_OPEN_READ);
        if (mcp < 0) return;
        const int result = IOS_Ioctl(mcp, 100, request, 4, request, 8);
        IOS_Close(mcp);
        if (result || request[0] != 0xCAFEBABE || request[1] < 1) return;
        memset(request, 0, sizeof request);
        unlocked = IOS_Ioctl(fd, 0x28, request, sizeof request, request, sizeof request) == 0;
    }
    ~Client() {
        if (fd >= 0) FSADelClient(fd);
    }
    bool list(const std::string &path, std::vector<Source::Entry> &out) {
        FSADirectoryHandle dir;
        if (FSAOpenDir(fd, path.c_str(), &dir)) return false;
        for (;;) {
            alignas(64) FSADirectoryEntry e;
            if (FSAReadDir(fd, dir, &e)) break;
            out.push_back({e.name, (e.info.flags & FS_STAT_DIRECTORY) != 0});
        }
        FSACloseDir(fd, dir);
        return true;
    }
    bool exists(const std::string &path) {
        FSAStat stat{};
        return !FSAGetStat(fd, path.c_str(), &stat);
    }
    bool read(const std::string &path, std::vector<u8> &out) {
        FSAStat stat{};
        FSAFileHandle f;
        if (FSAGetStat(fd, path.c_str(), &stat) || stat.size > (64u << 20) ||
            FSAOpenFileEx(fd, path.c_str(), "r", (FSMode)0x660, FS_OPEN_FLAG_NONE, 0, &f))
            return false;
        // whole cache lines of its own: on a last line shared with the heap's next block, what the system reads in and what other threads
        // write there meanwhile undo each other, and the heap is damaged
        u8 *buf = (u8 *)memalign(64, (stat.size + 64) & ~63u);
        u32 at = 0;
        for (int got; buf && at < stat.size; at += got) {
            if ((got = FSAReadFile(fd, buf + at, 1, std::min<u32>(stat.size - at, 256 << 10), f, 0)) <= 0) break;
        }
        FSACloseFile(fd, f);
        const bool ok = buf && at == stat.size;
        if (ok) out.assign(buf, buf + stat.size);
        free(buf);
        return ok;
    }
};

struct ConsoleSource : Source {
    Client &c;
    std::string root;
    ConsoleSource(Client &c_, std::string r) : c(c_), root(std::move(r)) {}
    bool list(const std::string &folder, std::vector<Entry> &out) override { return c.list(folder.empty() ? root : root + "/" + folder, out); }
    bool read(const std::string &file, std::vector<uint8_t> &out) override {
        out.clear();
        return c.read(root + "/" + file, out);
    }
};

struct CardSink : Sink {
    FILE *f = nullptr;
    std::vector<char> buffer = std::vector<char>(64 << 10);
    bool begin(const std::string &file) override {
        std::string path = folder;
        for (size_t i = 0; (i = file.find('/', i)) != std::string::npos; i++) mkdir((path + "/" + file.substr(0, i)).c_str(), 0777);
        f = fopen((path + "/" + file).c_str(), "wb");
        if (f) setvbuf(f, buffer.data(), _IOFBF, buffer.size());
        return f != nullptr;
    }
    bool write(const void *data, size_t size) override {
        return f && fwrite(data, 1, size, f) == size;
    }
    bool end() override {
        const bool ok = f && fclose(f) == 0;
        f = nullptr;
        return ok;
    }
};

std::atomic<bool> g_made{false};
bool g_started;

// the first DS Virtual Console title installed, by its menu's mark; "" if none
std::string find_title(Client &c) {
    for (const char *volume : {"/vol/storage_usb01", "/vol/storage_mlc01"}) {
        const std::string base = std::string(volume) + "/usr/title/00050000";
        std::vector<Source::Entry> titles;
        STEP("[vcmenu] looking in %s\n", base.c_str());
        if (!c.list(base, titles)) continue;
        STEP("[vcmenu] %u titles there\n", (u32)titles.size());
        for (const auto &t : titles)
            if (t.folder && c.exists(base + "/" + t.name + "/content/0010/data/scripts/vcmenus.lua")) return base + "/" + t.name + "/content/0010";
    }
    return {};
}

int worker(int, void *) {
    const OSTime t0 = OSGetSystemTime();
    STEP("[vcmenu] asking for a file client\n");
    Client c;
    if (!c.unlocked) {
        STEP("[vcmenu] the DS Virtual Console menu can't be read from the console: Aroma's Mocha isn't there\n");
        return 0;
    }
    const std::string root = find_title(c);
    if (root.empty()) {
        STEP("[vcmenu] no DS Virtual Console title on this console: the options menu stays\n");
        return 0;
    }
    STEP("[vcmenu] making the DS Virtual Console menu from %s\n", root.c_str());
    {
        mkdir("fs:/vol/external01/3dii-u", 0777);
        mkdir(folder, 0777);
        remove((std::string(folder) + "/version.txt").c_str());
    }
    ConsoleSource from(c, root);
    CardSink to;
    std::string error, told;
    if (!make(from, to, error, told)) {
        STEP("[vcmenu] the DS Virtual Console menu couldn't be made: %s\n", error.c_str());
        return 0;
    }
    bool ok = to.begin("version.txt") && to.write(k_version, strlen(k_version)) && to.end();  // last, so a pack that has it is whole
    STEP("[vcmenu] the DS Virtual Console menu, %s: %s in %u s\n", told.c_str(), ok ? "kept on the SD card" : "couldn't be written",
        (u32)OSTicksToSeconds(OSGetSystemTime() - t0));
    g_made = ok;
    return 0;
}

}  // namespace

bool ready() {
    wiiu::fs_begin(0xC015);
    char v[8] = {};
    if (FILE *f = fopen((std::string(folder) + "/version.txt").c_str(), "r")) {
        if (!fgets(v, sizeof v, f)) v[0] = 0;
        fclose(f);
    }
    wiiu::fs_end();
    return !strcmp(v, k_version);
}

void start() {
    if (g_started) return;
    g_started = true;
    constexpr u32 STACK = 256 << 10;
    auto *t = (OSThread *)memalign(16, sizeof(OSThread));
    void *stack = t ? memalign(16, STACK) : nullptr;
    // where the Mii heads are drawn: core 0, below its own threads (sound, input, files, shaders)
    if (stack && OSCreateThread(t, worker, 0, nullptr, (uint8_t *)stack + STACK, STACK, 22, OS_THREAD_ATTRIB_AFFINITY_CPU0)) {
        OSSetThreadName(t, "DS VC menu");
        OSResumeThread(t);
    } else {
        free(stack);
        free(t);
    }
}

bool made() { return g_made; }

}  // namespace vcmenu_pack
#endif
