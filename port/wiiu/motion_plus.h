// When a Wii Remote's MotionPlus (the 3DS's gyro) is on, and in which mode (frontend_wiiu.cpp's motion_plus). Alone here, so
// tools/test_motion_plus.cpp can check it on a PC.
// With MotionPlus on, what is plugged into the Wii Remote is read through it, and only in the mode made for it: in the mode for MotionPlus alone
// a Nunchuk is still named, but its stick never moves, and a Classic Controller's buttons do nothing. 2.3.0 asked for that mode whenever the Wii
// Remote was seen before its Nunchuk, and never changed it (issue 470, 2026-12-19). So:
// - the Nunchuk's mode always, with one plugged in or not: one plugged in later works at once;
// - off for a Classic Controller, beside which the Wii Remote lies aside and its gyro isn't used (remote_motion);
// - off for good, until the Wii Remote connects again, if the Nunchuk's data still doesn't come or there is no MotionPlus: the stick comes first.
#pragma once
#include <cstdint>

struct MotionPlus {
    enum Do { NOTHING, ON, OFF };  // ON: KPADEnableMpls in the Nunchuk's mode; OFF: KPADDisableMpls
    // KPADStatus's extensionType (WPADExtensionType)
    enum : uint8_t { CORE = 0, NUNCHUK = 1, CLASSIC = 2, MPLUS = 5, MPLUS_NUNCHUK = 6, MPLUS_CLASSIC = 7, GONE = 0xfd };
    static constexpr uint32_t kSteady = 1500;  // ms a Wii Remote is seen the same before MotionPlus is asked for: it is first named without its Nunchuk
    static constexpr uint32_t kPatience = 3000;  // ms without a MotionPlus, or without the Nunchuk's data through it

    bool on = false, refused = false;
    uint8_t type = GONE;
    uint32_t since = 0, good = 0;

    // nunchuk_data: the sample holds the Nunchuk's own data, read through MotionPlus
    Do step(uint8_t now_type, bool nunchuk_data, uint32_t ms) {
        if (now_type == GONE) {
            const bool was = on;
            *this = MotionPlus{};
            return was ? OFF : NOTHING;
        }
        if (now_type != type) type = now_type, since = ms;
        if (type == CLASSIC || type == MPLUS_CLASSIC) {
            const bool was = on || type == MPLUS_CLASSIC;
            on = false;
            return was ? OFF : NOTHING;
        }
        if (!on) {
            const bool known = type == CORE || type == NUNCHUK || type == MPLUS || type == MPLUS_NUNCHUK;
            if (refused || !known || ms - since < kSteady) return NOTHING;
            on = true;
            good = ms;
            return ON;
        }
        if (type == MPLUS || (type == MPLUS_NUNCHUK && nunchuk_data)) good = ms;
        if (ms - good < kPatience) return NOTHING;
        on = false;
        refused = true;
        return OFF;
    }
};
