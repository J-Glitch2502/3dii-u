#include "mii_accounts.h"

#include <array>
#include <cstdio>
#include <cstring>

#include <nn/act.h>

#include "services/services.h"
#include "wiiu.h"

namespace wiiu::mii_accounts {
std::vector<Account> all() {
    std::vector<Account> found;
    if (debug_flag("nowiimiis") || nn::act::Initialize().IsFailure()) return found;
    const nn::act::SlotNo me = nn::act::GetSlotNo();
    for (nn::act::SlotNo s = 1; s <= 12; s++) {
        FFLStoreData d;
        if (!nn::act::IsSlotOccupied(s) || nn::act::GetMiiEx(&d, s).IsFailure()) continue;
        std::array<uint8_t, 0x60> host, mii;
        memcpy(host.data(), &d, host.size());
        if (!kernel::mii_3ds(host, mii)) continue;
        Account a{s, s == me, {}};
        memcpy(a.mii_id, &mii[0x0C], sizeof a.mii_id);
        found.push_back(a);
    }
    nn::act::Finalize();
    return found;
}

// The first of an account's pictures is an uncompressed TGA: an 18-byte header, then B, G, R, A a pixel, the bottom row first.
std::vector<uint8_t> face(uint8_t slot) {
    constexpr size_t side = 128, pixels = side * side * 4, header = 18;
    std::vector<uint8_t> tga(0x10100), tex;  // a footer may follow the pixels
    size_t size = 0;
    bool got = false;
    if (debug_flag("cemu")) {  // Cemu has no such pictures to give: a check can supply one, as test_mii.bin is its Mii (frontend_wiiu.cpp)
        if (FILE *f = fopen((data_dir() + "/test_mii_face.tga").c_str(), "rb")) {
            size = fread(tga.data(), 1, tga.size(), f);
            got = true;
            fclose(f);
        }
    } else if (nn::act::Initialize().IsSuccess()) {
        got = nn::act::GetMiiImageEx(&size, tga.data(), tga.size(), 0, slot).IsSuccess();
        nn::act::Finalize();
    }
    LOG("[mii] account %u's picture: %s, %u bytes, kind %u, %ux%u, %u bits\n", slot, got ? "given" : "refused", (unsigned)size, tga[2],
        tga[12] | tga[13] << 8, tga[14] | tga[15] << 8, tga[16]);
    if (!got || size > tga.size() || size < header + pixels || tga[0] || tga[1] || tga[2] != 2 || (tga[12] | tga[13] << 8) != side ||
        (tga[14] | tga[15] << 8) != side || tga[16] != 32)
        return tex;
    const bool top_first = tga[17] & 0x20;
    const uint8_t head[28] = {'V', 'C', 'T', '1', 0, 0, 0, side, 0, 0, 0, side, 0, 0, 0, 0, 0, 0, 0, side, 0, 0, 0, side,
                              0, (uint8_t)(pixels >> 16), (uint8_t)(pixels >> 8), (uint8_t)pixels};
    tex.resize(sizeof head + pixels);
    memcpy(tex.data(), head, sizeof head);
    uint8_t *out = tex.data() + sizeof head;
    for (size_t y = 0; y < side; y++) {
        const uint8_t *in = &tga[header + (top_first ? y : side - 1 - y) * side * 4];
        for (size_t x = 0; x < side; x++, in += 4, out += 4) out[0] = in[2], out[1] = in[1], out[2] = in[0], out[3] = in[3];
    }
    return tex;
}
}  // namespace wiiu::mii_accounts
