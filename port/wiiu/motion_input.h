#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace wiiu {

struct MotionFilter {
    float gyro_sens[3] = {0.4f, 0.4f, 0.6f};  // x = pitch (vertical), y = roll, z = yaw (horizontal)
    float gyro_deadzone = 0.008f;  // turns/s (~2.9 deg/s), kills rest noise
    float gyro_alpha = 0.4f;       // light smoothing, ~2-3 frames of lag at 60 Hz
    float accel_alpha = 0.25f;     // gravity reference doesn't need to be fast
    float g[3] = {0, 0, 0};
    float a[3] = {0, 0, 0};
};

// One shared instance for the whole program (C++17 inline variable).
inline MotionFilter g_motion_filter;

// VPAD and the 3DS HID history use the same axis order; rotating y/z makes flat rest look like a 90-degree tilt.
template <class Vec3>
inline void motion_input(MotionFilter &f, const Vec3 &acc, const Vec3 &gyro,
                         int16_t (&accel)[3], int16_t (&angular)[3]) {
    auto raw = [](float v, float scale) {
        return (int16_t)std::clamp(v * scale, -32767.0f, 32767.0f);
    };
    const float av[3] = {acc.x, acc.y, acc.z};
    const float gv[3] = {gyro.x, gyro.y, gyro.z};

    for (int i = 0; i < 3; i++) {
        // Accel: simple low-pass, 512 raw units per g.
        f.a[i] += f.accel_alpha * (av[i] - f.a[i]);
        accel[i] = raw(f.a[i], 512.0f);

        // Gyro: soft deadzone (subtract threshold so there's no jump at the edge),
        // then sensitivity scale, then low-pass.
        // VPAD: turns/second. HID: 14.375 raw units per degree/second.
        float v = gv[i];
        float mag = std::max(std::fabs(v) - f.gyro_deadzone, 0.0f);
		v = std::copysign(mag, v) * f.gyro_sens[i];
        f.g[i] += f.gyro_alpha * (v - f.g[i]);
        angular[i] = raw(f.g[i], 360.0f * 14.375f);
    }
}

// Convenience overload: uses the global filter, so existing call sites work unchanged.
template <class Vec3>
inline void motion_input(const Vec3 &acc, const Vec3 &gyro,
                         int16_t (&accel)[3], int16_t (&angular)[3]) {
    motion_input(g_motion_filter, acc, gyro, accel, angular);
}

// Call when a game starts or motion is re-enabled, to avoid a jump from stale state.
inline void reset_motion_filter() {
    g_motion_filter = MotionFilter{};
}

}  // namespace wiiu
