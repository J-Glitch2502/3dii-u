// The Wii Balance Board as a 3DS (frontend_wiiu.cpp's board_motion). Alone here, so tools/test_balance_board.cpp can check it on a PC.
// KPAD gives each sensor's weight (in kilograms, by that log: 88 more with a player on it), but never takes off what the sensor reads empty, and that differs a lot: a player's board
// read 17, 25, 158 and 52 with nobody on it (issue 470, 2026-12-19). So each sensor is read against its own empty value.
#pragma once
#include <algorithm>
#include <cmath>

namespace board {
struct Lean {
    bool on = false;                // someone stands on it
    double right = 0, forward = 0;  // -1 to 1
};

struct Reader {
    bool known = false;
    double empty[4] = {}, least = 0;  // what each sensor read when they read least together
    // Nobody stands exactly in the middle (that player's weight was a tenth behind it), so how they stand once they've stepped on is the middle
    double stood = 0, summed = 0, middle_right = 0, middle_forward = 0;  // seconds on it, seconds summed; the sums, then the middle

    // w: top right, bottom right, top left, bottom left (wiibrew.org/wiki/Wii_Balance_Board; the power button's side is the bottom, the
    // heels'). seconds: since the last reading
    Lean read(const double *w, double seconds) {
        Lean l;
        const double total = w[0] + w[1] + w[2] + w[3];
        if (!std::isfinite(total) || total == 0) return l;  // zeros until its first sample: not an empty board
        if (!known || total < least) {
            known = true;
            least = total;
            std::copy(w, w + 4, empty);
        }
        const double load = total - least;
        constexpr double kStanding = 12;  // kilograms: less is noise, a foot going on or off, or something put down on it
        if (load < kStanding) {
            stood = summed = middle_right = middle_forward = 0;
            return l;
        }
        l.on = true;
        double v[4];
        for (int i = 0; i < 4; i++) v[i] = w[i] - empty[i];
        const double right = (v[0] + v[1] - v[2] - v[3]) / load, forward = (v[0] + v[2] - v[1] - v[3]) / load;
        constexpr double kSettle = 1, kMeasure = 1;  // seconds: both feet on, then how they stand
        if (stood < kSettle + kMeasure) {
            stood += seconds;
            if (stood > kSettle) summed += seconds, middle_right += right * seconds, middle_forward += forward * seconds;
            if (stood >= kSettle + kMeasure) {
                // no further than people stand off it: someone leaning already would have a lean for a middle
                middle_right = std::clamp(middle_right / summed, -0.25, 0.25);
                middle_forward = std::clamp(middle_forward / summed, -0.25, 0.25);
            }
            return l;
        }
        auto lean = [](double a) {
            constexpr double dead = 0.05, full = 0.35;
            return std::fabs(a) <= dead ? 0.0 : std::copysign(std::min(1.0, (std::fabs(a) - dead) / (full - dead)), a);
        };
        l.right = lean(right - middle_right);
        l.forward = lean(forward - middle_forward);
        return l;
    }
    bool ready() const { return stood >= 2; }
};

// A lean as the motion of a 3DS held up in front of you, for both kinds of game. Leaning right tips it right as a steering wheel, as far as
// one leans (games steered by tilting: Fluidity), and also keeps turning it right (games aimed by turning it: a bow, a camera). Forward and
// back tip its screen down and up as far as one leans. What the gyro says is what the tilt does, as a real 3DS's agree.
// The 3DS's axes: x right, y out of its screen, z down its screen; it reads gravity's pull, (0, -1, 0) flat on a table.
struct Posture {
    double roll = 0, up = kUp;  // radians: tipped right; its screen from flat (0) to upright
    static constexpr double kDegree = 3.14159265358979 / 180, kUp = 50 * kDegree, kRoll = 40 * kDegree, kPitch = 30 * kDegree;
    static constexpr double kTurn = 0.4;    // a full lean's turning, in turns per second
    static constexpr double kFollow = 0.1;  // seconds it takes to follow a lean, most of the way
    float accel[3] = {}, gyro[3] = {};      // g, and turns per second, as the GamePad's (motion_input.h)

    void step(const Lean &l, double seconds) {
        seconds = std::clamp(seconds, 0.001, 0.1);
        const double part = 1 - std::exp(-seconds / kFollow);
        const double roll_by = (l.right * kRoll - roll) * part, up_by = (kUp - l.forward * kPitch - up) * part;
        roll += roll_by, up += up_by;
        const double g[3] = {std::sin(roll) * std::sin(up), -std::cos(up), std::cos(roll) * std::sin(up)};
        const double turn = l.right * kTurn, rolling = roll_by / seconds / (360 * kDegree), tipping = up_by / seconds / (360 * kDegree);
        for (int i = 0; i < 3; i++) accel[i] = (float)g[i];
        gyro[0] = (float)(tipping * std::cos(roll) + turn * g[0]);
        gyro[1] = (float)(-rolling + turn * g[1]);
        gyro[2] = (float)(-tipping * std::sin(roll) + turn * g[2]);
    }
};
}  // namespace board
