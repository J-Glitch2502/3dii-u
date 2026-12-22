// balance_board.h on a PC, with what a player's board read (issue 470's logs). Build: g++ -std=c++20 -Iport/wiiu tools/test_balance_board.cpp
#include "balance_board.h"

#include <cstdio>

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf(__VA_ARGS__); printf("\n"); } } while (0)
constexpr double kStep = 1 / 234.0;

static board::Lean hold(board::Reader &r, const double *w, double seconds) {
    board::Lean l;
    for (double t = 0; t < seconds; t += kStep) l = r.read(w, kStep);
    return l;
}

// a posture's gyro and gravity must tell the same story: gravity seen from the 3DS turns against it, d(accel)/dt = -gyro x accel
static void lean_to(board::Posture &p, board::Lean l, double seconds) {
    for (double t = 0; t < seconds; t += kStep) {
        const board::Posture was = p;
        p.step(l, kStep);
        double worst = 0;
        for (int i = 0; i < 3; i++) {
            const int j = (i + 1) % 3, k = (i + 2) % 3;
            const double w = 3.14159265358979;  // turns to radians (2 pi), halved for the mean of both ends
            const double cross = p.gyro[j] * w * (p.accel[k] + was.accel[k]) - p.gyro[k] * w * (p.accel[j] + was.accel[j]);
            worst = std::max(worst, std::fabs((p.accel[i] - was.accel[i]) / kStep + cross));
        }
        CHECK(worst < 0.15, "gyro and gravity disagree by %f g/s", worst);
        const double g = std::hypot(p.accel[0], p.accel[1], p.accel[2]);
        CHECK(std::fabs(g - 1) < 1e-4, "gravity is %f g", g);
        if (failures > 5) return;
    }
}

int main() {
    const double none[4] = {}, empty[4] = {16.9, 24.5, 157.7, 51.8}, stood[4] = {34.4, 49.4, 177.5, 76.6};
    board::Reader r;
    CHECK(!r.read(none, kStep).on && !r.known, "zeros before its first sample are no empty board");
    CHECK(!r.read(empty, kStep).on, "empty");
    const double noise[4] = {17.0, 24.6, 157.8, 51.9};
    CHECK(!r.read(noise, kStep).on, "noise on an empty board");
    board::Lean l = hold(r, stood, 1.5);
    CHECK(l.on && !r.ready() && !l.right && !l.forward, "finding the middle");
    l = hold(r, stood, 1);
    CHECK(l.on && r.ready() && !l.right && !l.forward, "standing still: %d %f %f", l.on, l.right, l.forward);
    CHECK(r.middle_forward < -0.1, "that player stands a little back: %f", r.middle_forward);
    // moving kilograms from side to side, or heels to toes, from there: top right, bottom right, top left, bottom left
    auto shift = [&](double right, double forward) {
        const double w[4] = {stood[0] + right + forward, stood[1] + right - forward, stood[2] - right + forward, stood[3] - right - forward};
        return r.read(w, kStep);
    };
    CHECK((l = shift(8, 0)).right > 0.99 && l.forward == 0, "leaning right: %f %f", l.right, l.forward);
    CHECK((l = shift(-8, 0)).right < -0.99 && l.forward == 0, "leaning left: %f %f", l.right, l.forward);
    CHECK((l = shift(0, 8)).forward > 0.99 && l.right == 0, "leaning forward: %f %f", l.right, l.forward);
    CHECK((l = shift(0, -8)).forward < -0.99 && l.right == 0, "leaning back: %f %f", l.right, l.forward);
    CHECK((l = shift(3, 0)).right > 0.2 && l.right < 0.5, "a small lean counts: %f", l.right);
    CHECK((l = shift(0.8, 0.8)).right == 0 && l.forward == 0, "swaying doesn't: %f %f", l.right, l.forward);
    CHECK(!r.read(empty, kStep).on && !r.ready(), "stepped off: a new middle next time");
    board::Reader late;  // stood on from the start: known once stepped off
    CHECK(!late.read(stood, kStep).on && !late.read(empty, kStep).on && late.read(stood, kStep).on, "stood on before the game started");

    board::Posture p;
    p.step({true, 0, 0}, kStep);
    lean_to(p, {true, 0, 0}, 0.5);
    CHECK(std::fabs(p.accel[0]) < 1e-6 && p.accel[2] > 0.7 && p.accel[1] < -0.6, "held up in front: %f %f %f", p.accel[0], p.accel[1], p.accel[2]);
    CHECK(std::hypot(p.gyro[0], p.gyro[1], p.gyro[2]) < 1e-6, "standing still turns nothing");
    p.step({true, 1, 0}, kStep);
    CHECK(p.gyro[1] < 0, "tipping right goes clockwise as you look at it: %f", p.gyro[1]);
    lean_to(p, {true, 1, 0}, 1);
    CHECK(p.accel[0] > 0.45, "right: its right side down: %f", p.accel[0]);
    CHECK(p.gyro[2] > 0.2, "right: it keeps turning right: %f", p.gyro[2]);
    lean_to(p, {true, -1, 0}, 1);
    CHECK(p.accel[0] < -0.45 && p.gyro[2] < -0.2, "left: %f %f", p.accel[0], p.gyro[2]);
    lean_to(p, {true, 0, 0}, 1);
    p.step({true, 0, 1}, kStep);
    CHECK(p.gyro[0] < 0, "forward aims down: %f", p.gyro[0]);
    lean_to(p, {true, 0, 1}, 1);
    CHECK(p.accel[1] < -0.9 && std::fabs(p.gyro[0]) < 0.01, "forward: nearly flat, and it stops there: %f %f", p.accel[1], p.gyro[0]);
    lean_to(p, {true, 0, -1}, 1);
    CHECK(p.accel[2] > 0.95, "back: upright: %f", p.accel[2]);
    lean_to(p, {true, 0.7, -0.6}, 1);
    if (failures) return printf("%d checks failed\n", failures), 1;
    printf("balance board: empty, standing, leaning every way, and the 3DS it moves\n");
    return 0;
}
