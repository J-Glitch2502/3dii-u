// balance_board.h on a PC, with what a player's board read (issue 470's log). Build: g++ -std=c++20 -Iport/wiiu tools/test_balance_board.cpp
#include "balance_board.h"

#include <cstdio>

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf(__VA_ARGS__); printf("\n"); } } while (0)

int main() {
    const double none[4] = {}, empty[4] = {16.9, 24.5, 157.7, 51.8}, stood[4] = {36.2, 49.2, 178.1, 75.4};
    board::Reader r;
    CHECK(!r.read(none).on && !r.known, "zeros before its first sample are no empty board");
    CHECK(!r.read(empty).on, "empty");
    const double noise[4] = {17.0, 24.6, 157.8, 51.9};
    CHECK(!r.read(noise).on, "noise on an empty board");
    board::Lean l = r.read(stood);
    CHECK(l.on && l.right == 0 && l.forward == 0, "standing still: %d %f %f", l.on, l.right, l.forward);
    const double right[4] = {16.9 + 40, 24.5 + 40, 157.7 + 4, 51.8 + 4}, forward[4] = {16.9 + 35, 24.5 + 9, 157.7 + 35, 51.8 + 9};
    l = r.read(right);
    CHECK(l.on && l.right == 1 && l.forward == 0, "leaning right: %f %f", l.right, l.forward);
    l = r.read(forward);
    CHECK(l.on && l.right == 0 && l.forward > 0.5, "leaning forward: %f %f", l.right, l.forward);
    CHECK(!r.read(empty).on, "stepped off");
    board::Reader late;  // stood on from the start: known once stepped off
    CHECK(!late.read(stood).on && !late.read(empty).on && late.read(stood).on, "stood on before the game started");
    if (failures) return printf("%d checks failed\n", failures), 1;
    printf("balance board: empty, standing and leaning right\n");
    return 0;
}
