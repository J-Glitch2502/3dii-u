// The options menu's pictures, all in one texture of luminance and alpha: a picture's black takes one colour and its white another
// (overlay::Canvas), so one drawing serves in any. draw_own makes our own, with no file needed; where the console has System Settings, its
// icons, arrows and buttons take their places (overlay_pack.h). Nothing here knows of the Wii U: tools/test_overlay_menu.cpp runs it on the PC.
#pragma once
#include <cstdint>

namespace overlay::art {
constexpr int kWidth = 1280, kHeight = 416, kBytes = kWidth * kHeight * 2;

struct Cell {
    short x, y, w, h;
};
enum Piece {
    Game, Screens, Saves, Online, System, Exit,  // the pages' icons, and each again for the small ones
    GameSmall, ScreensSmall, SavesSmall, OnlineSmall, SystemSmall, ExitSmall,
    Back, Close, SideArrow, KeyA, KeyB,
    Disk, Triangle, Shadow, Ramp, Curve,  // shapes: ours always
    kPieces
};
// Each about as large as the TV's 1280x720 shows it: the menu's own 854x480 is half as large again there, and a smaller picture looks blurred.
constexpr Cell kCells[kPieces] = {
    {0, 0, 192, 192}, {192, 0, 192, 192}, {384, 0, 192, 192}, {576, 0, 192, 192}, {768, 0, 192, 192}, {960, 0, 192, 192},
    {0, 192, 88, 88}, {88, 192, 88, 88}, {176, 192, 88, 88}, {0, 280, 88, 88}, {88, 280, 88, 88}, {176, 280, 88, 88},
    {1152, 0, 96, 96}, {1152, 96, 96, 96}, {272, 192, 114, 187}, {392, 192, 56, 60}, {392, 256, 56, 60},
    {456, 192, 128, 128}, {456, 324, 32, 32}, {592, 192, 64, 64}, {668, 192, 8, 64}, {592, 264, 512, 32},
};

void draw_own(uint8_t *la);  // every piece; la: kBytes, a pixel's luminance then its alpha, the rows top first
// a picture in RGBA over a piece, resized to its cell (a page's icon to its small one's too)
void place(uint8_t *la, Piece piece, const uint8_t *rgba, int w, int h);
}  // namespace overlay::art
