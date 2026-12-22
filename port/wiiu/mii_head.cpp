#include "mii_head.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>

namespace wiiu::mii_head {
namespace {
// ---- the file: big-endian, its parts each a zlib stream. A header, the sizes of the largest textures, the textures' list, those of the
// largest shapes, the shapes' list.
enum Textures { T_BEARD, T_CAP = 3, T_EYE = 135, T_BROW = 197, T_WRINKLE = 221, T_MAKEUP = 233, T_GLASSES = 245, T_MOLE = 254, T_MOUTH = 256,
                T_MOUSTACHE = 293, T_NOSE_LINE = 299, TEXTURES = 317 };
enum Shapes { S_BEARD, S_HAT = 4, S_FACE = 268, S_GLASSES = 280, S_MASK, S_NOSE_LINE = 293, S_NOSE = 311, S_HAIR = 329, S_FOREHEAD = 593,
              SHAPES = 857 };
constexpr uint32_t HEADER = 0x14, TEXTURE_LIST = HEADER + 11 * 4, SHAPE_LIST = TEXTURE_LIST + TEXTURES * 16 + 12 * 4;
constexpr uint32_t LARGEST = 1 << 20;

uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
uint32_t be16(const uint8_t *p) { return p[0] << 8 | p[1]; }
float be_float(const uint8_t *p) {
    const uint32_t v = be32(p);
    float f;
    memcpy(&f, &v, 4);
    return std::isfinite(f) ? f : 0;
}

struct Bits {
    const uint8_t *p, *end;
    uint32_t held = 0;
    int count = 0, past = 0;  // past: bits looked at past the end, which may not be used
    uint32_t peek(int n) {
        while (count < n) {
            if (p < end) held |= (uint32_t)*p++ << count;
            else past += 8;
            count += 8;
        }
        return held & ((1u << n) - 1);
    }
    void drop(int n) { held >>= n, count -= n; }
    uint32_t take(int n) {
        const uint32_t v = peek(n);
        drop(n);
        return v;
    }
    bool bad() const { return past > count; }
};
// codes by their first 9 bits, the longer ones by counting
struct Codes {
    uint16_t quick[512], symbols[288], counts[16];
    bool make(const uint8_t *lengths, int n) {
        memset(counts, 0, sizeof counts);
        memset(quick, 0, sizeof quick);
        for (int i = 0; i < n; i++) counts[lengths[i]]++;
        counts[0] = 0;
        uint16_t at[16] = {}, code[16] = {};
        int left = 1;
        for (int l = 1; l < 16; l++) {
            left = left * 2 - counts[l];
            if (left < 0) return false;
            at[l] = at[l - 1] + counts[l - 1];
            code[l] = (code[l - 1] + counts[l - 1]) << 1;
        }
        for (int i = 0; i < n; i++) {
            const int l = lengths[i];
            if (!l) continue;
            symbols[at[l]++] = i;
            uint32_t turned = 0;
            for (int b = 0, c = code[l]++; b < l; b++, c >>= 1) turned = turned << 1 | (c & 1);
            if (l <= 9)
                for (uint32_t k = turned; k < 512; k += 1u << l) quick[k] = i << 4 | l;
        }
        return true;
    }
    int next(Bits &in) const {
        if (const uint16_t q = quick[in.peek(9)]) {
            in.drop(q & 15);
            return q >> 4;
        }
        int code = 0, first = 0, index = 0;
        for (int l = 1; l < 16; l++) {
            code |= in.take(1);
            if (code - first < counts[l]) return symbols[index + code - first];
            index += counts[l];
            first = (first + counts[l]) << 1;
            code <<= 1;
        }
        return -1;
    }
};
}  // namespace

bool inflate(const uint8_t *in, size_t size, uint8_t *out, size_t out_size) {
    static constexpr uint16_t k_length[29] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                                              31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static constexpr uint8_t k_length_more[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static constexpr uint16_t k_back[30] = {1,   2,   3,   4,   5,   7,    9,    13,   17,   25,   33,   49,   65,    97,    129,
                                            193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    static constexpr uint8_t k_order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    if (size < 2 || (in[0] & 15) != 8 || (in[0] << 8 | in[1]) % 31 || in[1] & 0x20) return false;
    Bits b{in + 2, in + size};
    const auto codes = std::make_unique<Codes[]>(2);
    size_t at = 0;
    for (bool last = false; !last;) {
        last = b.take(1);
        const uint32_t kind = b.take(2);
        uint8_t lengths[320] = {};
        if (kind == 0) {
            b.drop(b.count & 7);
            const uint32_t n = b.take(16);
            if (b.take(16) != (n ^ 0xffff) || n > out_size - at) return false;
            for (uint32_t i = 0; i < n; i++) out[at++] = b.take(8);
            if (b.bad()) return false;
            continue;
        }
        if (kind == 1) {
            for (int i = 0; i < 288; i++) lengths[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
            for (int i = 0; i < 30; i++) lengths[288 + i] = 5;
            codes[0].make(lengths, 288);
            codes[1].make(lengths + 288, 30);
        } else if (kind == 2) {
            const int n = b.take(5) + 257, backs = b.take(5) + 1, few = b.take(4) + 4;
            if (n > 286 || backs > 30) return false;
            for (int i = 0; i < few; i++) lengths[k_order[i]] = b.take(3);
            if (!codes[0].make(lengths, 19)) return false;
            memset(lengths, 0, sizeof lengths);
            for (int i = 0; i < n + backs;) {
                const int s = codes[0].next(b);
                if (s < 0 || b.bad()) return false;
                if (s < 16) {
                    lengths[i++] = s;
                    continue;
                }
                if (s == 16 && !i) return false;
                const uint8_t v = s == 16 ? lengths[i - 1] : 0;
                int times = s == 16 ? 3 + b.take(2) : s == 17 ? 3 + b.take(3) : 11 + b.take(7);
                if (i + times > n + backs) return false;
                while (times--) lengths[i++] = v;
            }
            if (!codes[0].make(lengths, n) || !codes[1].make(lengths + n, backs)) return false;
        } else {
            return false;
        }
        for (;;) {
            const int s = codes[0].next(b);
            if (s < 0 || b.bad()) return false;
            if (s == 256) break;
            if (s < 256) {
                if (at == out_size) return false;
                out[at++] = s;
                continue;
            }
            if (s > 285) return false;
            size_t n = k_length[s - 257] + b.take(k_length_more[s - 257]);
            const int d = codes[1].next(b);
            if (d < 0 || d > 29) return false;
            const size_t back = k_back[d] + b.take(d < 4 ? 0 : d / 2 - 1);
            if (b.bad() || back > at || n > out_size - at) return false;
            for (; n; n--, at++) out[at] = out[at - back];
        }
    }
    return at == out_size;
}

bool Parts::open(Read from) {
    std::vector<uint8_t> b(SHAPE_LIST + SHAPES * 16);
    if (!from(0, b.data(), b.size()) || memcmp(b.data(), "FFRA", 4)) return false;
    const auto list = [&](uint32_t at, int n) {
        std::vector<Part> l(n);
        for (int i = 0; i < n; i++, at += 16) l[i] = {be32(&b[at]), be32(&b[at + 4]), be32(&b[at + 8])};
        return l;
    };
    textures = list(TEXTURE_LIST, TEXTURES);
    shapes = list(SHAPE_LIST, SHAPES);
    read = std::move(from);
    return true;
}

namespace {
std::vector<uint8_t> load(const Parts &parts, const Part &p) {
    std::vector<uint8_t> out;
    if (!p.size || !p.packed || p.size > LARGEST || p.packed > LARGEST) return out;
    std::vector<uint8_t> in(p.packed);
    if (!parts.read(p.at, in.data(), p.packed)) return out;
    out.resize(p.size);
    if (!inflate(in.data(), in.size(), out.data(), out.size())) out.clear();
    return out;
}

struct Texture {
    int w = 0, h = 0, bytes = 0;
    std::vector<uint8_t> rows;
    // between its pixels; mirrored: past its edges it goes back, else the edge goes on
    void at(float u, float v, bool mirrored, float *out) const {
        if (mirrored) {
            u = std::fabs(u - 2 * std::floor(u * 0.5f + 0.5f));
            v = std::fabs(v - 2 * std::floor(v * 0.5f + 0.5f));
        }
        const float x = std::clamp(u * w - 0.5f, 0.0f, w - 1.0f), y = std::clamp(v * h - 0.5f, 0.0f, h - 1.0f);
        const int x0 = (int)x, y0 = (int)y, dx = x0 + 1 < w ? bytes : 0, dy = y0 + 1 < h ? w * bytes : 0;
        const float fx = x - x0, fy = y - y0;
        const float a = (1 - fx) * (1 - fy) / 255, b = fx * (1 - fy) / 255, c = (1 - fx) * fy / 255, d = fx * fy / 255;
        const uint8_t *p = &rows[(y0 * w + x0) * bytes];
        for (int i = 0; i < bytes; i++) out[i] = p[i] * a + p[i + dx] * b + p[i + dy] * c + p[i + dx + dy] * d;
    }
    explicit operator bool() const { return !rows.empty(); }
};

// the rows of a picture as the Wii U's GPU keeps it (builder/miipicker.py untile)
Texture texture(const Parts &parts, int index) {
    Texture t;
    const std::vector<uint8_t> d = load(parts, parts.textures[index]);
    if (d.size() < 12) return t;
    const uint8_t *foot = &d[d.size() - 12];  // where the smaller copies start, the size, how many there are, the kind
    const uint32_t mips = be32(foot), w = be16(foot + 4), h = be16(foot + 6), kind = foot[9], all = d.size() - 12;
    const uint32_t have = mips ? std::min(mips, all) : all;
    if (!w || !h || w > 1024 || h > 1024 || kind > 2) return t;
    const uint32_t size = 1u << kind;  // a pixel's bytes
    const uint32_t wide = std::max(32u, 32 * (256 / (size * 8) / 8)), thin = std::max(8u, 256 / size / 8);
    bool macro = true;  // small ones are kept in the simpler way
    uint32_t pitch = (w + wide - 1) / wide * wide;
    if (pitch * ((h + 15) & ~15) * size > have) {
        macro = false;
        pitch = (w + thin - 1) / thin * thin;
        if (pitch * ((h + 7) & ~7) * size > have) return t;
    }
    std::vector<uint8_t> rows(w * h * size);
    uint8_t *out = rows.data();
    for (uint32_t y = 0; y < h; y++)
        for (uint32_t x = 0; x < w; x++, out += size) {
            const auto X = [&](int n, int to) { return (x >> n & 1) << to; };
            const auto Y = [&](int n, int to) { return (y >> n & 1) << to; };
            const uint32_t in = (size == 1   ? X(0, 0) | X(1, 1) | X(2, 2) | Y(1, 3) | Y(0, 4) | Y(2, 5)
                                 : size == 2 ? X(0, 0) | X(1, 1) | X(2, 2) | Y(0, 3) | Y(1, 4) | Y(2, 5)
                                             : X(0, 0) | X(1, 1) | Y(0, 2) | X(2, 3) | Y(1, 4) | Y(2, 5)) * size;
            uint32_t at = (y / 8 * (pitch / 8) + x / 8) * 64 * size + in;
            if (macro) {
                const uint32_t pipe = (y >> 3 ^ x >> 3) & 1, bank = ((y >> 5 ^ x >> 3) & 1) | ((y >> 4 ^ x >> 4) & 1) << 1;
                const uint32_t total = in + ((x / 32 + y / 16 * (pitch / 32)) * 512 * size >> 3);
                at = (total & ~0xffu) << 3 | bank << 9 | pipe << 8 | (total & 0xff);
            }
            if (at + size > d.size()) return t;
            memcpy(out, &d[at], size);
        }
    t.w = w, t.h = h, t.bytes = size;
    t.rows = std::move(rows);
    return t;
}

struct Vec {
    float x = 0, y = 0, z = 0;
    Vec operator+(const Vec &o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec operator*(float k) const { return {x * k, y * k, z * k}; }
    float dot(const Vec &o) const { return x * o.x + y * o.y + z * o.z; }
    Vec unit() const {
        const float l = dot(*this);
        return l > 1e-12f ? *this * (1 / std::sqrt(l)) : *this;
    }
};
struct Colour {
    float r = 0, g = 0, b = 0;
    Colour operator+(const Colour &o) const { return {r + o.r, g + o.g, b + o.b}; }
    Colour operator*(const Colour &o) const { return {r * o.r, g * o.g, b * o.b}; }
    Colour operator*(float k) const { return {r * k, g * k, b * k}; }
};
struct Point {
    Vec at, normal, along;  // along: the way the hair goes
    float u = 0, v = 0;
    float blunt = 1, gloss = 1, edge = 1;  // how its highlight is made, how strong that is, and the light at its edges
};
struct Shape {
    std::vector<Point> points;
    std::vector<uint16_t> corners;
    bool lit = false;
    Vec hair, nose, beard;  // a face's: where those go
    explicit operator bool() const { return !corners.empty(); }
};
Shape shape(const Parts &parts, int index) {
    Shape s;
    const std::vector<uint8_t> d = load(parts, parts.shapes[index]);
    if (d.size() < 72) return s;
    uint32_t at[6], size[6];  // positions, normals, places in the texture, ways of the hair, colours, corners (those by number)
    for (int i = 0; i < 6; i++) at[i] = be32(&d[i * 4]), size[i] = be32(&d[24 + i * 4]);
    const uint32_t n = size[0] / 16, corners = size[5];
    const auto fits = [&](uint32_t from, uint32_t bytes) { return from <= d.size() && bytes <= d.size() - from; };
    if (!n || n > 65535 || corners % 3 || corners > 65535 * 3 || !fits(at[0], size[0]) || !fits(at[5], corners * 2)) return s;
    s.lit = size[1] >= n * 4 && fits(at[1], n * 4);
    const bool uv = size[2] >= n * 8 && fits(at[2], n * 8), along = size[3] >= n * 4 && fits(at[3], n * 4),
               colours = size[4] >= n * 4 && fits(at[4], n * 4);
    const auto vec = [&](uint32_t p) { return Vec{be_float(&d[p]), be_float(&d[p + 4]), be_float(&d[p + 8])}; };
    s.points.resize(n);
    for (uint32_t i = 0; i < n; i++) {
        Point &p = s.points[i];
        p.at = vec(at[0] + i * 16);
        if (s.lit) {
            const uint32_t v = be32(&d[at[1] + i * 4]);
            const auto part = [&](int shift) { return (float)((int)((v >> shift & 1023) ^ 512) - 512); };
            p.normal = Vec{part(0), part(10), part(20)}.unit();
        }
        if (uv) p.u = be_float(&d[at[2] + i * 8]), p.v = be_float(&d[at[2] + i * 8 + 4]);
        if (along) {
            const int8_t *t = (const int8_t *)&d[at[3] + i * 4];
            p.along = Vec{(float)t[0], (float)t[1], (float)t[2]}.unit();
        }
        if (colours) {
            const uint8_t *c = &d[at[4] + i * 4];
            p.blunt = c[0] / 255.0f, p.gloss = c[1] / 255.0f, p.edge = c[3] / 255.0f;
        }
    }
    if (fits(72, 36)) s.hair = vec(72), s.nose = vec(84), s.beard = vec(96);
    std::vector<uint16_t> list(corners);
    for (uint32_t i = 0; i < corners; i++)
        if ((list[i] = be16(&d[at[5] + i * 2])) >= n) return s;
    s.corners = std::move(list);
    return s;
}

// ---- the colours and the light of the Wii U's pictures
constexpr Colour k_skin[6] = {{1, .827f, .678f}, {1, .714f, .42f}, {.871f, .475f, .259f}, {1, .667f, .549f}, {.678f, .318f, .161f}, {.388f, .173f, .094f}};
constexpr Colour k_hair[8] = {{.118f, .102f, .094f}, {.251f, .125f, .063f}, {.361f, .094f, .039f}, {.486f, .227f, .078f},
                              {.471f, .471f, .502f}, {.306f, .243f, .063f}, {.533f, .345f, .094f}, {.816f, .627f, .29f}};
constexpr Colour k_eye[6] = {{0, 0, 0}, {.424f, .439f, .439f}, {.4f, .235f, .173f}, {.376f, .369f, .188f}, {.275f, .329f, .659f}, {.22f, .439f, .345f}};
constexpr Colour k_lip[5] = {{.847f, .322f, .031f}, {.941f, .047f, .031f}, {.961f, .282f, .282f}, {.941f, .604f, .455f}, {.549f, .314f, .251f}};
constexpr Colour k_lip_dark[5] = {{.51f, .157f, .02f}, {.471f, .063f, .03f}, {.533f, .125f, .157f}, {.863f, .471f, .314f}, {.275f, .118f, .039f}};
constexpr Colour k_glasses[6] = {{.094f, .094f, .094f}, {.376f, .22f, .063f}, {.659f, .063f, .031f},
                                 {.125f, .188f, .408f}, {.659f, .376f, 0},    {.471f, .439f, .408f}};
constexpr Colour k_favourite[12] = {{.824f, .118f, .078f}, {1, .431f, .098f},      {1, .847f, .125f},     {.471f, .824f, .125f},
                                    {0, .471f, .188f},     {.039f, .282f, .706f},  {.235f, .667f, .871f}, {.961f, .353f, .49f},
                                    {.451f, .157f, .678f}, {.282f, .22f, .094f},   {.878f, .878f, .878f}, {.094f, .094f, .078f}};
// how each eye and brow is turned before the player turns it
constexpr uint8_t k_eye_turn[62] = {3, 4, 4, 4, 3, 4, 4, 4, 3, 4, 4, 4, 4, 3, 3, 4, 4, 4, 3, 3, 4, 3, 4, 3, 3, 4, 3, 4, 4, 3, 4,
                                    4, 4, 3, 3, 3, 4, 4, 3, 3, 3, 4, 4, 3, 3, 3, 3, 3, 3, 3, 3, 3, 4, 4, 4, 4, 3, 4, 4, 3, 4, 4};
constexpr uint8_t k_brow_turn[24] = {6, 6, 5, 7, 6, 7, 6, 7, 4, 7, 6, 8, 5, 5, 6, 6, 7, 7, 6, 6, 5, 6, 7, 5};

struct Material {
    Colour ambient, diffuse;
    float highlight, power;
    bool along;  // its highlight follows the hair
};
constexpr Material k_face{{.85f, .75f, .75f}, {.75f, .75f, .75f}, .30f, 1.2f, false};
constexpr Material k_nose{{.9f, .85f, .85f}, {.9f, .85f, .85f}, .22f, 1.5f, false};
constexpr Material k_locks{{1, 1, 1}, {.7f, .7f, .7f}, .35f, 10, true};
constexpr Material k_hat{{.75f, .75f, .75f}, {.72f, .72f, .72f}, .3f, 1.5f, false};
constexpr Material k_flat{{1, 1, 1}, {.7f, .7f, .7f}, 0, 1, false};
constexpr Material k_body{{.95622f, .95622f, .95622f}, {.496733f, .496733f, .496733f}, .2409f, 3, false};
constexpr Vec k_light{-.4531539381f, .4226179123f, .7848858833f};
constexpr float AMBIENT = .73f, DIFFUSE = .60f, HIGHLIGHT = .70f, EDGE = .30f;

struct Shine {  // x to the power, for x from 0 to 1
    float steps[130];
    explicit Shine(float power) {
        for (int i = 0; i < 130; i++) steps[i] = std::pow(i / 128.0f, power);
    }
    float operator()(float x) const {
        const float k = std::clamp(x, 0.0f, 1.0f) * 128;
        const int i = (int)k;
        return steps[i] + (steps[i + 1] - steps[i]) * (k - i);
    }
};

Colour light(const Material &m, const Shine &shine, const Colour &c, const Point &p) {
    const Vec n = p.normal.unit();
    const float facing = n.dot(k_light);
    const Colour out = c * (m.ambient * AMBIENT + m.diffuse * (DIFFUSE * std::max(facing, .1f)));
    float more = std::max(p.edge * (1 - std::fabs(n.z)), 0.0f);
    more *= more * EDGE;
    if (m.highlight > 0) {
        const Vec eye = (p.at * -1).unit();
        float s = shine((n * (2 * facing) + k_light * -1).dot(eye)), strength = 1;
        if (m.along) {
            const Vec t = p.along.unit();
            const float a = t.dot(k_light), b = t.dot(eye);
            s = shine(std::sqrt(std::max(1 - a * a, 0.0f) * std::max(1 - b * b, 0.0f)) - a * b) * (1 - p.blunt) + s * p.blunt;
            strength = p.gloss;
        }
        more += HIGHLIGHT * m.highlight * s * strength;
    }
    return {std::min(out.r + more, 1.0f), std::min(out.g + more, 1.0f), std::min(out.b + more, 1.0f)};
}

// ---- a picture being put together, its colours already times their alpha
struct Canvas {
    int side;
    std::vector<uint8_t> pixels;
    explicit Canvas(int s) : side(s), pixels((size_t)s * s * 4) {}
    static void over(uint8_t *p, const Colour &c, float alpha) {  // c is times its alpha
        const float keep = 1 - alpha;
        p[0] = (uint8_t)std::min(c.r * 255 + p[0] * keep + .5f, 255.0f);
        p[1] = (uint8_t)std::min(c.g * 255 + p[1] * keep + .5f, 255.0f);
        p[2] = (uint8_t)std::min(c.b * 255 + p[2] * keep + .5f, 255.0f);
        p[3] = (uint8_t)std::min(alpha * 255 + p[3] * keep + .5f, 255.0f);
    }
};

struct Mii {
    const uint8_t *d;
    int get(int at, int low, int bits) const { return (d[at] | d[at + 1] << 8 | d[at + 2] << 16 | (uint32_t)d[at + 3] << 24) >> low & ((1u << bits) - 1); }
    int favourite = get(0x18, 10, 4), tall = d[0x2e], wide = d[0x2f], face = get(0x30, 1, 4), skin = get(0x30, 5, 3), wrinkles = get(0x30, 8, 4),
        makeup = get(0x30, 12, 4), hair = d[0x32], hair_colour = get(0x30, 24, 3), turned = get(0x30, 27, 1);
    int eye = get(0x34, 0, 6), eye_colour = get(0x34, 6, 3), eye_size = get(0x34, 9, 4), eye_tall = get(0x34, 13, 3), eye_turn = get(0x34, 16, 5),
        eye_x = get(0x34, 21, 4), eye_y = get(0x34, 25, 5);
    int brow = get(0x38, 0, 5), brow_colour = get(0x38, 5, 3), brow_size = get(0x38, 8, 4), brow_tall = get(0x38, 12, 3), brow_turn = get(0x38, 16, 4),
        brow_x = get(0x38, 21, 4), brow_y = get(0x38, 25, 5);
    int nose = get(0x3c, 0, 5), nose_size = get(0x3c, 5, 4), nose_y = get(0x3c, 9, 5);
    int mouth = get(0x3c, 16, 6), lip = get(0x3c, 22, 3), mouth_size = get(0x3c, 25, 4), mouth_tall = get(0x3c, 29, 3), mouth_y = get(0x40, 0, 5);
    int moustache = get(0x40, 5, 3), beard = get(0x40, 16, 3), beard_colour = get(0x40, 19, 3), moustache_size = get(0x40, 22, 4),
        moustache_y = get(0x40, 26, 5);
    int glasses = get(0x44, 0, 4), glasses_colour = get(0x44, 4, 3), glasses_size = get(0x44, 7, 4), glasses_y = get(0x44, 11, 5);
    int mole = get(0x44, 16, 1), mole_size = get(0x44, 17, 4), mole_x = get(0x44, 21, 5), mole_y = get(0x44, 26, 5);
    explicit Mii(const uint8_t *data) : d(data) {}
    bool valid() const {
        return favourite < 12 && face < 12 && skin < 6 && wrinkles < 12 && makeup < 12 && hair < 132 && eye < 60 && eye_colour < 6 && brow < 24 && nose < 18 &&
               mouth < 36 && lip < 5 && moustache < 6 && beard < 6 && glasses < 9 && glasses_colour < 6 && tall < 128 && wide < 128;
    }
};

// What is flat on a face: its eyes, brows, mouth, moustache and mole, as one picture of 64x64 units that its mask's shape shows.
enum class Ink { Three, One };  // a texture whose red, green and blue stand for three colours, or whose red is how much of the one
struct Inks {
    Colour red, green, blue;
};
void stamp(Canvas &c, const Texture &t, Ink ink, const Inks &k, float cx, float cy, float w, float h, int turn, int to) {
    // to: the side it lies on of its place, 0 about it; the right one shows the picture the other way round
    if (!t || t.bytes != (ink == Ink::Three ? 4 : 1)) return;
    constexpr float KX = .88961464f, KY = .92750663f;
    const float angle = turn * 2 * 3.14159265f / 32, cosine = std::cos(angle), sine = std::sin(angle), unit = 64.0f / c.side;
    const float reach = std::sqrt(w * w * (to ? 1 : .25f) + h * h * .25f);
    const auto bound = [&](float v) { return std::clamp((int)std::floor(v / unit), 0, c.side); };
    const int x0 = bound(cx - reach * KX), x1 = bound(cx + reach * KX + 2 * unit), y0 = bound(cy - reach * KY), y1 = bound(cy + reach * KY + 2 * unit);
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) {
            const float px = ((x + .5f) * unit - cx) / KX, py = ((y + .5f) * unit - cy) / KY;
            float u = (px * cosine + py * sine) / w + (to == 0 ? .5f : to > 0 ? 0 : 1);
            const float v = (py * cosine - px * sine) / h + .5f;
            if (u < 0 || u >= 1 || v < 0 || v >= 1) continue;
            if (to > 0) u = 1 - u;
            float s[4];
            t.at(u, v, false, s);
            const float alpha = ink == Ink::Three ? s[3] : s[0];
            if (alpha <= 0) continue;
            c.over(&c.pixels[(y * c.side + x) * 4], (ink == Ink::Three ? k.red * s[0] + k.green * s[1] + k.blue * s[2] : k.red) * alpha, alpha);
        }
}
Texture face_mask(const Parts &parts, const Mii &m) {
    Canvas c(256);
    constexpr float STEP = 1.0760943f, KX = .88961464f;
    const Colour black{}, white{1, 1, 1};
    if (m.mole) {
        const float s = .4f * m.mole_size + 1;
        stamp(c, texture(parts, T_MOLE + 1), Ink::One, {{.06f, .06f, .06f}, {}, {}}, m.mole_x * 1.7792293f + 17.766165f, m.mole_y * STEP + 17.95986f, s, s, 0, 0);
    }
    {
        const Texture t = texture(parts, T_EYE + m.eye);
        const float s = .4f * m.eye_size + 1;
        const int turn = m.eye_turn + 32 - k_eye_turn[m.eye];
        for (const int to : {1, -1})
            stamp(c, t, Ink::Three, {black, white, k_eye[m.eye_colour]}, 32 + to * m.eye_x * KX, m.eye_y * STEP + 18.451487f, 5.34375f * s,
                  4.5f * s * (.12f * m.eye_tall + .64f), -to * turn, to);
    }
    {
        const Texture t = texture(parts, T_BROW + m.brow);
        const float s = .4f * m.brow_size + 1;
        const int turn = m.brow_turn + 32 - k_brow_turn[m.brow];
        for (const int to : {1, -1})
            stamp(c, t, Ink::One, {k_hair[m.brow_colour], {}, {}}, 32 + to * m.brow_x * KX, m.brow_y * STEP + 16.549807f, 5.0625f * s,
                  4.5f * s * (.12f * m.brow_tall + .64f), -to * turn, to);
    }
    const float s = .4f * m.mouth_size + 1;
    stamp(c, texture(parts, T_MOUTH + m.mouth), Ink::Three, {k_lip[m.lip], k_lip_dark[m.lip], white}, 32, m.mouth_y * STEP + 29.258892f, 6.1875f * s,
          4.5f * s * (.12f * m.mouth_tall + .64f), 0, 0);
    if (m.moustache) {
        const Texture t = texture(parts, T_MOUSTACHE + m.moustache);
        const float k = .4f * m.moustache_size + 1;
        for (const int to : {1, -1}) stamp(c, t, Ink::One, {k_hair[m.beard_colour], {}, {}}, 32, m.moustache_y * STEP + 31.763554f, 4.5f * k, 9 * k, 0, to);
    }
    Texture t;
    t.w = t.h = c.side, t.bytes = 4;
    t.rows = std::move(c.pixels);
    return t;
}

// a limb: rings of points about a line
struct Ring {
    Vec middle;
    float across, deep;
};
Shape limb(const std::vector<Ring> &rings, float kx, float ky) {
    constexpr int AROUND = 14;
    Shape s;
    s.lit = true;
    for (const Ring &r : rings)
        for (int i = 0; i < AROUND; i++) {
            const float a = 2 * 3.14159265f * i / AROUND;
            Point p;
            p.at = {(r.middle.x + r.across * std::cos(a)) * kx, r.middle.y * ky, (r.middle.z + r.deep * std::sin(a)) * kx};
            s.points.push_back(p);
        }
    for (size_t r = 0; r + 1 < rings.size(); r++)
        for (int i = 0; i < AROUND; i++) {
            const uint16_t a = r * AROUND + i, b = r * AROUND + (i + 1) % AROUND, c = a + AROUND, d = b + AROUND;
            for (const uint16_t v : {a, b, c, b, d, c}) s.corners.push_back(v);
        }
    for (size_t i = 0; i < s.corners.size(); i += 3) {
        Point *p[3];
        for (int k = 0; k < 3; k++) p[k] = &s.points[s.corners[i + k]];
        const Vec a = p[1]->at + p[0]->at * -1, b = p[2]->at + p[0]->at * -1;
        const Vec n{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
        for (Point *q : p) q->normal = q->normal + n;
    }
    for (size_t i = 0; i < s.points.size(); i++) {  // all of them outward
        const Vec &m = rings[i / AROUND].middle;
        Point &p = s.points[i];
        p.normal = p.normal.unit() * (p.normal.dot(p.at + Vec{m.x * kx, m.y * ky, m.z * kx} * -1) < 0 ? -1.0f : 1.0f);
    }
    return s;
}

struct Layer {
    Texture texture;
    const Colour *colour;  // none: the texture has its own
};
enum class Look { Plain, Face, Hat, Mask, Line, Glasses };
struct Place {
    Vec at;
    float scale = 1;
    bool turned = false;
};
struct Scene {
    Canvas c;
    std::vector<float> depth;
    explicit Scene(int side) : c(side), depth((size_t)side * side, 1e9f) {}

    void draw(const Shape &s, Look look, const Material &m, const Colour &colour, const Place &place, const Texture *t = nullptr,
              const std::vector<Layer> &layers = {}) {
        if (!s || (look != Look::Plain && look != Look::Face && (!t || !*t))) return;
        // the camera of the Wii U's picture of a whole Mii, and the part of that with the head
        constexpr float FAR_AWAY = 854.9266f, HALF = 55.3565f, EYE_Y = -7.9154f, SHIFT = 41.5702f;
        const bool solid = look == Look::Plain || look == Look::Face || look == Look::Hat;
        const Shine shine(m.power);
        std::vector<Point> points = s.points;
        struct Spot {
            float x, y, z;
        };
        std::vector<Spot> spots(points.size());
        const float middle = c.side * .5f, side = c.side;
        for (size_t i = 0; i < points.size(); i++) {
            Point &p = points[i];
            if (place.turned) p.at.x = -p.at.x, p.normal.x = -p.normal.x, p.along.x = -p.along.x;
            p.at = p.at * place.scale + place.at + Vec{0, -EYE_Y, -FAR_AWAY};
            const float z = std::max(-p.at.z, 1.0f), k = FAR_AWAY / HALF / z;
            spots[i] = {(p.at.x * k + 1) * middle, (1 - p.at.y * k + SHIFT / HALF) * middle, z};
        }
        for (size_t i = 0; i + 2 < s.corners.size(); i += 3) {
            const uint16_t ia = s.corners[i], ib = s.corners[i + 1], ic = s.corners[i + 2];
            const Spot &a = spots[ia], &b = spots[ib], &d = spots[ic];
            const float area = (b.x - a.x) * (d.y - a.y) - (d.x - a.x) * (b.y - a.y);
            if (!(std::fabs(area) > 1e-9f)) continue;
            const int x0 = (int)std::clamp(std::min({a.x, b.x, d.x}), 0.0f, side), x1 = (int)std::clamp(std::max({a.x, b.x, d.x}) + 1, 0.0f, side),
                      y0 = (int)std::clamp(std::min({a.y, b.y, d.y}), 0.0f, side), y1 = (int)std::clamp(std::max({a.y, b.y, d.y}) + 1, 0.0f, side);
            const Point &pa = points[ia], &pb = points[ib], &pc = points[ic];
            for (int y = y0; y < y1; y++)
                for (int x = x0; x < x1; x++) {
                    const float dx = x + .5f - a.x, dy = y + .5f - a.y;
                    const float wb = (dx * (d.y - a.y) - (d.x - a.x) * dy) / area, wc = ((b.x - a.x) * dy - dx * (b.y - a.y)) / area, wa = 1 - wb - wc;
                    if (wa < 0 || wb < 0 || wc < 0) continue;
                    const size_t at = (size_t)y * c.side + x;
                    const float z = a.z * wa + b.z * wb + d.z * wc;
                    if (z > depth[at]) continue;
                    const auto mix = [&](float Point::*v) { return pa.*v * wa + pb.*v * wb + pc.*v * wc; };
                    float alpha = 1, v[4] = {};
                    Colour k = colour;
                    if (look == Look::Face) {
                        for (const Layer &l : layers) {
                            l.texture.at(mix(&Point::u), mix(&Point::v), true, v);
                            const float much = l.colour ? v[0] : v[3];
                            k = k * (1 - much) + (l.colour ? *l.colour : Colour{v[0], v[1], v[2]}) * much;
                        }
                    } else if (look != Look::Plain) {
                        t->at(mix(&Point::u), mix(&Point::v), look == Look::Line || look == Look::Glasses, v);
                        if (look == Look::Hat) {
                            k = k * v[0];
                        } else {
                            alpha = look == Look::Mask ? v[3] : v[0];
                            if (alpha < .002f) continue;
                            if (look == Look::Mask) k = Colour{v[0], v[1], v[2]} * (1 / alpha);  // (its colours are times their alpha)
                            if (look == Look::Glasses) k = k * v[1];
                        }
                    }
                    if (s.lit) {
                        Point p;
                        p.at = pa.at * wa + pb.at * wb + pc.at * wc;
                        p.normal = pa.normal * wa + pb.normal * wb + pc.normal * wc;
                        p.edge = mix(&Point::edge);
                        if (m.along) p.along = pa.along * wa + pb.along * wb + pc.along * wc, p.blunt = mix(&Point::blunt), p.gloss = mix(&Point::gloss);
                        k = light(m, shine, k, p);
                    }
                    c.over(&c.pixels[at * 4], k * alpha, alpha);
                    if (solid) depth[at] = z;
                }
        }
    }
};

void draw_body(Scene &scene, const Mii &m) {
    // as wide and as tall as the Mii's build has it, next to the one these were measured on
    const auto wide = [](float tall, float build) { return build * (tall * .003671875f + .4f) / 128 + tall * .001796875f + .4f; };
    const auto tall = [](float t) { return t * .006015625f + .5f; };
    const float kx = wide(m.tall, m.wide) / wide(127, 45), ky = tall(m.tall) / tall(127);
    const Colour &c = k_favourite[m.favourite];
    constexpr float Z = -.449f, AZ = -2.376f;
    scene.draw(limb({{{0, 3, Z}, .5f, .4f}, {{0, 1.5f, Z}, 3.682f, 2.581f}, {{0, -3, Z}, 6.741f, 4.725f}, {{0, -8, Z}, 8.638f, 6.055f},
                     {{0, -16, Z}, 8.419f, 5.902f}, {{0, -30, Z}, 12.17f, 8.531f}, {{0, -60, Z}, 12.2f, 8.6f}}, kx, ky), Look::Plain, k_body, c, {});
    for (const float s : {1.0f, -1.0f})
        scene.draw(limb({{{s * 3.779f, .53f, AZ}, 1.2f, 1.2f}, {{s * 5.727f, -4, AZ}, 3.357f, 3.089f}, {{s * 8.863f, -9, AZ}, 3.534f, 3.251f},
                         {{s * 12.655f, -17, AZ}, 3.534f, 3.251f}, {{s * 18.293f, -30, AZ}, 3.357f, 3.089f}, {{s * 26, -60, AZ}, 3.2f, 3}}, kx, ky),
                   Look::Plain, k_body, c, {});
}
}  // namespace

std::vector<uint8_t> draw(const Parts &parts, const uint8_t *data, int side) {
    const Mii m(data);
    if (!m.valid() || side < 16 || side > 512 || parts.shapes.size() != SHAPES || parts.textures.size() != TEXTURES) return {};
    const Shape face = shape(parts, S_FACE + m.face);
    if (!face) return {};
    Scene scene(side * 2);  // four points a pixel
    const Colour &skin = k_skin[m.skin], &beard = k_hair[m.beard_colour], black{};
    {
        std::vector<Layer> layers;
        const auto layer = [&](int index, int bytes, const Colour *colour) {
            if (Texture t = texture(parts, index); t && t.bytes == bytes) layers.push_back({std::move(t), colour});
        };
        if (m.wrinkles) layer(T_WRINKLE + m.wrinkles, 1, &black);
        if (m.makeup) layer(T_MAKEUP + m.makeup, 4, nullptr);
        if (m.beard > 3) layer(T_BEARD + m.beard - 3, 1, &beard);
        scene.draw(face, Look::Face, k_face, skin, {}, nullptr, layers);
    }
    const Place on_top{face.hair, 1, !!m.turned};
    scene.draw(shape(parts, S_FOREHEAD + m.hair), Look::Plain, k_face, skin, on_top);
    scene.draw(shape(parts, S_HAIR + m.hair), Look::Plain, k_locks, k_hair[m.hair_colour], on_top);
    if (const Shape hat = shape(parts, S_HAT + m.hair)) {
        const Texture t = texture(parts, T_CAP + m.hair);
        scene.draw(hat, Look::Hat, k_hat, k_favourite[m.favourite], on_top, &t);
    }
    if (m.beard && m.beard < 4) scene.draw(shape(parts, S_BEARD + m.beard), Look::Plain, k_flat, beard, {face.beard});
    const Place nose{face.nose + Vec{0, (m.nose_y - 8) * -1.5f, 0}, .175f * m.nose_size + .4f};
    scene.draw(shape(parts, S_NOSE + m.nose), Look::Plain, k_nose, skin, nose);
    draw_body(scene, m);
    const Texture mask = face_mask(parts, m), line = texture(parts, T_NOSE_LINE + m.nose);
    scene.draw(shape(parts, S_MASK + m.face), Look::Mask, k_flat, {}, {}, &mask);
    scene.draw(shape(parts, S_NOSE_LINE + m.nose), Look::Line, k_flat, {}, nose, &line);
    if (m.glasses) {
        const Texture t = texture(parts, T_GLASSES + m.glasses);
        if (t.bytes == 2)
            scene.draw(shape(parts, S_GLASSES), Look::Glasses, k_flat, k_glasses[m.glasses_colour],
                       {face.nose + Vec{0, (m.glasses_y - 11) * -1.5f + 5, 2}, .175f * m.glasses_size + .4f}, &t);
    }

    const uint32_t size = side * side * 4;
    std::vector<uint8_t> tex(28 + size);
    const uint32_t head[7] = {0x56435431, (uint32_t)side, (uint32_t)side, 0, (uint32_t)side, (uint32_t)side, size};  // 'VCT1'
    for (int i = 0; i < 28; i++) tex[i] = head[i / 4] >> (24 - i % 4 * 8);
    uint8_t *const px = &tex[28], *out = px;
    const int wide = scene.c.side * 4;
    for (int y = 0; y < side; y++)
        for (int x = 0; x < side; x++, out += 4) {
            const uint8_t *p = &scene.c.pixels[y * 2 * wide + x * 8];
            int sum[4];
            for (int i = 0; i < 4; i++) sum[i] = p[i] + p[i + 4] + p[i + wide] + p[i + wide + 4];
            if (!sum[3]) continue;
            for (int i = 0; i < 3; i++) out[i] = std::min((sum[i] * 255 + sum[3] / 2) / sum[3], 255);
            out[3] = std::max((sum[3] + 2) / 4, 1);
        }
    // what is clear next to the head has the head's colour, so that a smaller or larger one gets no dark rim
    static constexpr int k_next[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    for (int y = 0; y < side; y++)
        for (int x = 0; x < side; x++) {
            uint8_t *p = px + (y * side + x) * 4;
            if (p[3]) continue;
            for (const auto &d : k_next) {
                const int nx = x + d[0], ny = y + d[1];
                if (nx < 0 || ny < 0 || nx >= side || ny >= side || !px[(ny * side + nx) * 4 + 3]) continue;
                memcpy(p, px + (ny * side + nx) * 4, 3);
                break;
            }
        }
    return tex;
}
}  // namespace wiiu::mii_head
