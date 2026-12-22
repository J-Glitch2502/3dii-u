// The options menu's pictures, all in one texture of luminance and alpha: a picture's black takes one colour and its white another
// (overlay::Canvas), so one drawing serves in any. draw_own makes our own, with no file needed; where the console has System Settings, its
// icons, arrows and buttons take their places (overlay_pack.h). Nothing here knows of the Wii U: tools/test_overlay_menu.cpp runs it on the PC.
#pragma once
#include <cstdint>

namespace overlay::art {
constexpr int kWidth = 1024, kHeight = 256, kBytes = kWidth * kHeight * 2;

struct Cell {
    short x, y, w, h;
};
enum Piece {
    Game, Screens, Saves, Online, System, Exit, Back, Close,  // the icons, and each at half its size
    GameSmall, ScreensSmall, SavesSmall, OnlineSmall, SystemSmall, ExitSmall, BackSmall, CloseSmall,
    SideArrow, KeyA, KeyB,
    Disk, Triangle, Shadow, Ramp, Curve,  // shapes: ours always
    kPieces
};
constexpr Cell kCells[kPieces] = {
    {0, 0, 128, 128}, {128, 0, 128, 128}, {256, 0, 128, 128}, {384, 0, 128, 128}, {512, 0, 128, 128}, {640, 0, 128, 128}, {768, 0, 128, 128}, {896, 0, 128, 128},
    {0, 128, 64, 64}, {64, 128, 64, 64}, {128, 128, 64, 64}, {192, 128, 64, 64}, {0, 192, 64, 64}, {64, 192, 64, 64}, {128, 192, 64, 64}, {192, 192, 64, 64},
    {256, 128, 78, 128}, {336, 128, 56, 60}, {336, 192, 56, 60},
    {400, 128, 64, 64}, {464, 128, 32, 32}, {400, 192, 64, 64}, {500, 128, 8, 64}, {512, 208, 512, 32},
};

void draw_own(uint8_t *la);  // every piece; la: kBytes, a pixel's luminance then its alpha, the rows top first
// a picture in RGBA over a piece, resized to its cell (and to its half's, if it has one)
void place(uint8_t *la, Piece piece, const uint8_t *rgba, int w, int h);
}  // namespace overlay::art
