// port/wiiu/tex_hash.h and tex_tile.h on made-up textures. The hashes are what the code gave on 2026-12-08, when it found over 1300 textures of
// Ocarina of Time 3D by the names existing packs give them, in ten of the fourteen formats.
#include "../port/wiiu/tex_hash.h"
#include "../port/wiiu/tex_tile.h"
#include <cstdio>
#include <set>
#include <vector>

int main(int argc, char **) {
    static const uint64_t want[14] = {
        0x45a1866dc400d1e3ull, 0xabce2fce6b7b4242ull, 0x794e7bb90ef99befull, 0x9afae312d5c63305ull,
        0xc31700569fd7b27bull, 0x97db21048979b3c7ull, 0xab89464b51a0f8a2ull, 0xea647c028cdbe984ull,
        0x9d652c248276327aull, 0x48edd378e657e95dull, 0xcec63c2eea1d064dull, 0xbc084089eb0b05fcull,
        0xfb3593881be1e3f2ull, 0xa4d36bf8a7d06219ull,
    };
    int bad = 0;
    for (uint32_t f = 0; f < 14; f++) {
        std::vector<uint8_t> raw(texhash::raw_size(16, 32, f)), rows(texhash::row_size(16, 32, f));
        uint32_t v = 12345 + f;
        for (auto &b : raw) v = v * 1103515245 + 12345, b = (uint8_t)(v >> 16);
        texhash::rows(raw.data(), 16, 32, f, rows.data());
        const uint64_t got = texhash::city64(rows.data(), rows.size());
        if (argc > 1) printf("0x%016llxull,%s", (unsigned long long)got, f % 4 == 3 || f == 13 ? "\n" : " ");
        else if (got != want[f]) bad++, printf("format %u: %016llx\n", f, (unsigned long long)got);
    }
    for (uint32_t unit : {4u, 8u, 16u}) {
        std::set<uint32_t> seen;
        for (uint32_t i = 0; i < 64; i++) seen.insert(textile::place(i & 7, i >> 3, unit));
        bad += seen.size() != 64 || *seen.rbegin() != 63;
    }
    return bad != 0;
}
