// The Wii Balance Board's weights as a lean (frontend_wiiu.cpp's board_gyro). Alone here, so tools/test_balance_board.cpp can check it on a PC.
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

    // w: top right, bottom right, top left, bottom left (the power button's side is the bottom)
    Lean read(const double *w) {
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
        if (load < kStanding) return l;
        l.on = true;
        double v[4];
        for (int i = 0; i < 4; i++) v[i] = w[i] - empty[i];
        // past a dead middle: that player stood still about 0.1 off it
        auto lean = [](double a) {
            constexpr double dead = 0.12, full = 0.5;
            return std::fabs(a) <= dead ? 0.0 : std::copysign(std::min(1.0, (std::fabs(a) - dead) / (full - dead)), a);
        };
        l.right = lean((v[0] + v[1] - v[2] - v[3]) / load);
        l.forward = lean((v[0] + v[2] - v[1] - v[3]) / load);
        return l;
    }
};
}  // namespace board
