// Axis/sign contract: the same SDL sensor input through Cemu's VPAD and Azahar's HID paths.
// https://github.com/cemu-project/Cemu/blob/main/src/input/api/SDL/SDLControllerProvider.cpp
// https://github.com/cemu-project/Cemu/blob/main/src/input/motion/MotionSample.h
// https://github.com/azahar-emu/azahar/blob/master/src/input_common/sdl/sdl_impl.cpp
#include <cassert>
#include <cmath>
#include <cstdio>
#include "motion_input.h"

struct Vec3 { float x, y, z; };

// Pass-through filter: no deadzone, no smoothing, unit sensitivity.
// A fresh (zeroed) state per call keeps the contract tests stateless and exact.
static wiiu::MotionFilter identity_filter() {
    wiiu::MotionFilter f;
    f.gyro_sens[0] = 1.0f;
    f.gyro_sens[1] = 1.0f;
    f.gyro_sens[2] = 1.0f;
    f.gyro_deadzone = 0.0f;
    f.gyro_alpha = 1.0f;
    f.accel_alpha = 1.0f;
    return f;
}

static void convert(const Vec3 &acc, const Vec3 &gyro, int16_t (&a)[3], int16_t (&g)[3]) {
    wiiu::MotionFilter f = identity_filter();
    wiiu::motion_input(f, acc, gyro, a, g);
}

int main() {
    int16_t a[3], g[3];

    // --- Contract: axis order, signs, units, clipping (filter disabled) ---
    convert(Vec3{0, -1, 0}, Vec3{}, a, g);
    assert(a[0] == 0 && a[1] == -512 && a[2] == 0);  // face up, at rest
    assert(g[0] == 0 && g[1] == 0 && g[2] == 0);

    const Vec3 axes[] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    for (int axis = 0; axis < 3; ++axis) {
        for (float sign : {-1.0f, 1.0f}) {
            const Vec3 v{axes[axis].x * sign, axes[axis].y * sign, axes[axis].z * sign};
            convert(v, v, a, g);
            for (int i = 0; i < 3; ++i) {
                assert(a[i] == (i == axis ? sign * 512 : 0));
                assert(g[i] == (i == axis ? sign * 5175 : 0));
            }
            assert(std::abs(g[axis] / 14.375f - sign * 360) < 0.001f);
        }
    }
    convert(Vec3{100, -100, 0.5f}, Vec3{100, -100, 0.25f}, a, g);
    assert(a[0] == 32767 && a[1] == -32767 && a[2] == 256);
    assert(g[0] == 32767 && g[1] == -32767 && g[2] == 1293);

    // --- Filter behavior ---
    {
        // Sensitivity scales gyro only.
        wiiu::MotionFilter f = identity_filter();
        f.gyro_sens[0] = 0.5f;
        f.gyro_sens[1] = 1.0f;
        f.gyro_sens[2] = 1.0f;
        wiiu::motion_input(f, Vec3{0, 0, 1}, Vec3{1, 0, 0}, a, g);
        assert(a[2] == 512);
        assert(g[0] == 2587);  // 0.5 * 5175 = 2587.5, truncated
    }
    {
        // Deadzone: below threshold is zeroed, above is reduced by the threshold (no jump).
        wiiu::MotionFilter f = identity_filter();
        f.gyro_deadzone = 0.1f;
        wiiu::motion_input(f, Vec3{}, Vec3{0.05f, -0.05f, 0}, a, g);
        assert(g[0] == 0 && g[1] == 0);
        f = identity_filter();
        f.gyro_deadzone = 0.1f;
        wiiu::motion_input(f, Vec3{}, Vec3{0.2f, -0.2f, 0}, a, g);
        assert(std::abs(g[0] - 517) <= 1 && std::abs(g[1] + 517) <= 1);  // 0.1 * 5175
    }
    {
        // Gyro smoothing: step response approaches the target over frames (alpha 0.5).
        wiiu::MotionFilter f = identity_filter();
        f.gyro_alpha = 0.5f;
        wiiu::motion_input(f, Vec3{}, Vec3{1, 0, 0}, a, g);
        assert(g[0] == 2587);  // 0.50 * 5175
        wiiu::motion_input(f, Vec3{}, Vec3{1, 0, 0}, a, g);
        assert(g[0] == 3881);  // 0.75 * 5175
    }
    {
        // Accel smoothing (alpha 0.5).
        wiiu::MotionFilter f = identity_filter();
        f.accel_alpha = 0.5f;
        wiiu::motion_input(f, Vec3{1, 0, 0}, Vec3{}, a, g);
        assert(a[0] == 256);
        wiiu::motion_input(f, Vec3{1, 0, 0}, Vec3{}, a, g);
        assert(a[0] == 384);
    }

    // --- Global-filter overload with default tuning ---
    {
        wiiu::reset_motion_filter();
        wiiu::motion_input(Vec3{0, -1, 0}, Vec3{}, a, g);
        assert(a[1] == -128);  // accel_alpha 0.25 * 512
        assert(g[0] == 0 && g[1] == 0 && g[2] == 0);

        // Gyro inside the default deadzone stays at zero.
        wiiu::reset_motion_filter();
        wiiu::motion_input(Vec3{}, Vec3{0.005f, -0.005f, 0.005f}, a, g);
        assert(g[0] == 0 && g[1] == 0 && g[2] == 0);

        // Above the deadzone: (0.108 - 0.008) * 0.4 sens * 0.4 alpha = 0.016 turns/s.
        wiiu::reset_motion_filter();
        wiiu::motion_input(Vec3{}, Vec3{0.108f, 0, 0}, a, g);
        assert(g[0] >= 82 && g[0] <= 83);

        // Reset clears accumulated state.
        wiiu::motion_input(Vec3{}, Vec3{1, 1, 1}, a, g);
        wiiu::reset_motion_filter();
        wiiu::motion_input(Vec3{}, Vec3{}, a, g);
        assert(a[0] == 0 && a[1] == 0 && a[2] == 0);
        assert(g[0] == 0 && g[1] == 0 && g[2] == 0);
    }

    puts("motion: contract (axes, signs, units, clipping), deadzone, smoothing, sensitivity, global filter passed");
}
