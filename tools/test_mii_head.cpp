// Draws Miis with port/wiiu/mii_head.cpp on the PC: <parts file> <96-byte Miis, one after another> <side> <pictures out>; prints each one's size.
// tools/test_mii_head.py gives it made-up parts.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "mii_head.h"
using namespace wiiu::mii_head;

static std::vector<uint8_t> whole(const char *name) {
    std::vector<uint8_t> b;
    if (FILE *f = fopen(name, "rb")) {
        uint8_t part[4096];
        for (size_t n; (n = fread(part, 1, sizeof part, f)) > 0;) b.insert(b.end(), part, part + n);
        fclose(f);
    }
    return b;
}
int main(int argc, char **argv) {
    if (argc < 5) return 2;
    const auto file = whole(argv[1]), miis = whole(argv[2]);
    Parts parts;
    if (!parts.open([&](uint32_t at, void *to, uint32_t size) {
            if (at > file.size() || size > file.size() - at) return false;
            memcpy(to, &file[at], size);
            return true;
        })) {
        puts("no parts");
        return 0;
    }
    FILE *out = fopen(argv[4], "wb");
    if (!out) return 2;
    const auto t0 = std::chrono::steady_clock::now();
    for (size_t i = 0; i + 96 <= miis.size(); i += 96) {
        const auto tex = draw(parts, &miis[i], atoi(argv[3]));
        printf("%u\n", (unsigned)tex.size());
        if (tex.size() > 28) fwrite(&tex[28], 1, tex.size() - 28, out);
    }
    fclose(out);
    fprintf(stderr, "%d ms\n", (int)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count());
}
