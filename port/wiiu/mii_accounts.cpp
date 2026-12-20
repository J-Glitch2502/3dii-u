#include "mii_accounts.h"

#include <array>
#include <cstdio>
#include <cstring>
#include <utility>

#include <nn/act.h>

#include "mii_face_fit.h"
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

// One of an account's pictures as R, G, B, A rows from the top, or nothing. They are uncompressed TGAs: an 18-byte header, then B, G, R, A a pixel,
// the bottom row first.
static std::vector<uint8_t> picture(uint8_t slot, int type, size_t wide, size_t tall) {
    constexpr size_t header = 18;
    const size_t pixels = wide * tall * 4;
    std::vector<uint8_t> tga(header + pixels + 256), rgba;  // a footer may follow the pixels
    size_t size = 0;
    bool got = false;
    if (debug_flag("cemu")) {  // Cemu has no such pictures to give: a check can supply them, as test_mii.bin is its Mii (frontend_wiiu.cpp)
        if (FILE *f = fopen((data_dir() + (type ? "/test_mii_body.tga" : "/test_mii_face.tga")).c_str(), "rb")) {
            size = fread(tga.data(), 1, tga.size(), f);
            got = true;
            fclose(f);
        }
    } else if (nn::act::Initialize().IsSuccess()) {
        got = nn::act::GetMiiImageEx(&size, tga.data(), tga.size(), type, slot).IsSuccess();
        nn::act::Finalize();
    }
    LOG("[mii] account %u's picture %d: %s, %u bytes, kind %u, %ux%u, %u bits\n", slot, type, got ? "given" : "refused", (unsigned)size, tga[2],
        tga[12] | tga[13] << 8, tga[14] | tga[15] << 8, tga[16]);
    if (!got || size > tga.size() || size < header + pixels || tga[0] || tga[1] || tga[2] != 2 || (size_t)(tga[12] | tga[13] << 8) != wide ||
        (size_t)(tga[14] | tga[15] << 8) != tall || tga[16] != 32)
        return rgba;
    const bool top_first = tga[17] & 0x20;
    rgba.resize(pixels);
    uint8_t *out = rgba.data();
    for (size_t y = 0; y < tall; y++) {
        const uint8_t *in = &tga[header + (top_first ? y : tall - 1 - y) * wide * 4];
        for (size_t x = 0; x < wide; x++, in += 4, out += 4) out[0] = in[2], out[1] = in[1], out[2] = in[0], out[3] = in[3];
    }
    return rgba;
}

// Picture 0 is the face at 128x128. Number 7 is the whole Mii, 270x360, where that face is larger and shaded as the Wii U's own lists have it:
// the same part of that one, where it can be found.
std::vector<uint8_t> face(uint8_t slot) {
    using namespace mii_face;
    std::vector<uint8_t> tex, from = picture(slot, 0, FACE, FACE);
    if (from.empty()) return tex;
    Part part{0, 0, FACE};
    int wide = FACE;
    if (auto body = picture(slot, 7, BODY_W, BODY_H); !body.empty()) {
        const Part found = fit(from.data(), body.data());
        LOG("[mii] account %u's face in picture 7: %dx%d at %d,%d\n", slot, found.side, found.side, found.x, found.y);
        if (found.side) part = found, wide = BODY_W, from = std::move(body);
    }
    const uint32_t side = part.side, pixels = side * side * 4;
    const uint8_t s = (uint8_t)side;
    const uint8_t head[28] = {'V', 'C', 'T', '1', 0, 0, 0, s, 0, 0, 0, s, 0, 0, 0, 0, 0, 0, 0, s, 0, 0, 0, s,
                              0, (uint8_t)(pixels >> 16), (uint8_t)(pixels >> 8), (uint8_t)pixels};
    tex.resize(sizeof head + pixels);
    memcpy(tex.data(), head, sizeof head);
    for (uint32_t y = 0; y < side; y++)
        memcpy(tex.data() + sizeof head + y * side * 4, &from[((part.y + y) * wide + part.x) * 4], side * 4);
    return tex;
}
}  // namespace wiiu::mii_accounts
