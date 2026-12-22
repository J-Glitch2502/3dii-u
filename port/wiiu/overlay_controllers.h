// The controllers the options menu's Buttons page shows: each one's buttons, where they are on its picture, and in which column its box is.
// The pictures are the Builder's (builder/controllerpics.py), which places every one of them, whoever drew it, by these same positions.
#pragma once
#include "button_map.h"

namespace overlay {
struct Spot {
    buttons::Key key;
    const char *name;   // what the button is called; null: an arrow of the D-pad
    bool right;         // its box is in the right column
    float x, y, w, h;   // its middle and size, in the menu's 854x480
    float turned;       // degrees
};
struct Controller {
    const char *name;
    int left, count;    // the left column's first, each from the top down
    Spot spot[buttons::kKeys];
};
constexpr float kPictureX = 232, kPictureY = 100, kPictureW = 392, kPictureH = 304;  // every picture's place: 588x456 on a 1280x720 TV
// where the GamePad's front from the console's own System Settings goes over the Builder's (overlay_pack.h), its buttons on the same places
constexpr float kFrontX = 232.3f, kFrontY = 167.4f, kFrontW = 387.7f, kFrontH = 230.8f;

namespace controllers {
using namespace buttons;
#define DPAD(x, y, arm, size) {Up, nullptr, false, x, y - arm, size, size, 0}, {Left, nullptr, false, x - arm, y, size, size, 0}, \
                              {Down, nullptr, false, x, y + arm, size, size, 0}, {Right, nullptr, false, x + arm, y, size, size, 0}
#define ROUND(key, name, right, x, y, r) {key, name, right, x, y, 2 * r, 2 * r, 0}
constexpr Controller k_all[kKinds] = {
    {"Wii U GamePad", 6, 14,
     {{ZL, "ZL", false, 293.1f, 122.5f, 25.2f, 11.3f, 0}, {L, "L", false, 295, 142.1f, 21.4f, 17.6f, 0}, DPAD(289.5f, 273.5f, 12, 10.8f),
      {ZR, "ZR", true, 559, 122.5f, 25.2f, 11.3f, 0}, {R, "R", true, 557.7f, 142.1f, 21.4f, 17.6f, 0}, ROUND(X, "X", true, 565.5f, 260, 8.2f),
      ROUND(A, "A", true, 581.2f, 274.2f, 8.2f), ROUND(B, "B", true, 565.5f, 289.2f, 8.2f), ROUND(Y, "Y", true, 549, 274.2f, 8.2f),
      ROUND(Plus, "+", true, 549, 311.8f, 6), ROUND(Minus, "-", true, 549, 330.5f, 6)}},
    {"Wii U Pro Controller", 7, 14,
     {{ZL, "ZL", false, 324.2f, 119.4f, 25.2f, 12.6f, 0}, {L, "L", false, 322.1f, 132.7f, 57.4f, 9.8f, -8}, DPAD(357.8f, 252.4f, 18.9f, 17),
      ROUND(Minus, "-", false, 394.9f, 210.4f, 9.1f), {ZR, "ZR", true, 525.8f, 119.4f, 25.2f, 12.6f, 0}, {R, "R", true, 529.3f, 132.7f, 57.4f, 9.8f, 8},
      ROUND(Plus, "+", true, 455.1f, 210.4f, 9.1f), ROUND(X, "X", true, 492.2f, 230.7f, 12.6f), ROUND(A, "A", true, 518.1f, 255.2f, 12.6f),
      ROUND(B, "B", true, 492.2f, 278.3f, 12.6f), ROUND(Y, "Y", true, 467, 253.8f, 12.6f)}},
    {"GameCube controller", 6, 12,
     {{L, "L", false, 306.9f, 160.9f, 47.5f, 21.6f, -24}, ROUND(Plus, "START", false, 427.2f, 236.5f, 9.4f), DPAD(368.8f, 317.8f, 17.3f, 15.6f),
      {R, "R", true, 544.5f, 154.4f, 36, 10.1f, 22}, {Minus, "Z", true, 548.8f, 167.4f, 61.9f, 13, 24}, {Y, "Y", true, 528, 202.6f, 38.9f, 23, -12},
      {X, "X", true, 576.9f, 230, 23, 38.9f, -10}, ROUND(A, "A", true, 538, 240.1f, 22.3f), ROUND(B, "B", true, 496.3f, 260.2f, 14.4f)}},
    {"Wii Remote + Nunchuk", 7, 12,
     {DPAD(476.7f, 136.4f, 7.3f, 6.6f), {R, "C", false, 345, 141.9f, 9.8f, 9.8f, 0}, {L, "Z", false, 340.7f, 157.7f, 9.8f, 17.1f, 0},
      ROUND(Minus, "-", false, 468.8f, 195.6f, 4.3f), {B, "B", true, 511.5f, 156.5f, 8.5f, 19.5f, 0}, ROUND(A, "A", true, 477.4f, 165.1f, 7.3f),
      ROUND(Plus, "+", true, 485.3f, 198.6f, 4.3f), ROUND(X, "1", true, 477.4f, 246.2f, 5.5f), ROUND(Y, "2", true, 477.4f, 262, 5.5f)}},
    {"Wii Remote, sideways", 7, 10,
     {DPAD(302.2f, 203, 15.8f, 14.2f), ROUND(X, "A", false, 356.2f, 203, 13.7f), {Y, "B", false, 339.7f, 267.8f, 24.5f, 10.1f, 0},
      ROUND(Minus, "-", false, 416.7f, 215.3f, 7.9f), ROUND(Plus, "+", true, 416.7f, 191.5f, 7.9f), ROUND(B, "1", true, 510.3f, 203, 10.1f),
      ROUND(A, "2", true, 542.7f, 203, 10.1f)}},
    {"Classic Controller", 7, 14,
     {{L, "L", false, 315.7f, 150.7f, 61.6f, 12.6f, -11}, {ZL, "ZL", false, 382.2f, 145.1f, 25.2f, 9.8f, 0}, DPAD(314.3f, 223.5f, 21.7f, 19.6f),
      ROUND(Minus, "-", false, 400.4f, 224.9f, 9.1f), {R, "R", true, 536.9f, 150.7f, 61.6f, 12.6f, 11}, {ZR, "ZR", true, 471.8f, 145.1f, 25.2f, 9.8f, 0},
      ROUND(Plus, "+", true, 454.3f, 224.9f, 9.1f), ROUND(X, "X", true, 540.4f, 201.1f, 14), ROUND(A, "A", true, 574.7f, 224.9f, 14),
      ROUND(B, "B", true, 537.6f, 248.7f, 14), ROUND(Y, "Y", true, 504, 225.6f, 14)}}};
#undef DPAD
#undef ROUND
}  // namespace controllers
}  // namespace overlay
