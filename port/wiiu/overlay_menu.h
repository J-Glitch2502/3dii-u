// The options menu over the game, in the manner of the Wii U's System Settings: six pages, each an icon on a white tile with its lines beside
// it, choosers for where the 3DS's screens go, and a question before anything that can't be undone. This is how it moves and how it looks;
// what a line does and what it's set to are gx2_backend.cpp's. Nothing here knows of the Wii U: tools/test_overlay_menu.cpp runs and draws it
// on the PC. Everything is in the GamePad's 854x480, whichever screen it's drawn on.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "overlay_art.h"

namespace overlay {
constexpr float kWidth = 854, kHeight = 480;

enum Page : uint8_t { PageGame, PageScreens, PageSaves, PageOnline, PageSystem, PageExit, kPages };
enum Item : uint8_t {
    Speed, Volume, Limit,
    Tv, Pad, Resolution, Filter, Fps,
    SaveState, LoadState, Backup, Restore,
    Wireless, Connect, Rooms, Room, Server,
    Language, Keyboard,
    Restart, Quit,
    kItems, NoItem = kItems
};
struct Features {  // the lines only some games have
    bool cap, resumable, restart;
};
struct Lines {
    Item item[5];
    int count;
};
Lines lines(int page, const Features &f);

enum Sub : uint8_t { Main, ChooseTv, ChoosePad, Confirm };
struct State {  // four bytes, so that one thread can move through the menu while another draws it (std::atomic)
    uint8_t page = 0, row = 0, sub = Main, cell = 0;
};
Item chosen(const State &s, const Features &f);

enum class Button { Up, Down, Left, Right, A, B, Previous, Next };
struct Event {
    enum Kind { None, Moved, Close, Change, Pick, Act } kind = None;
    Item item = NoItem;
    int value = 0;  // Change: 1 or -1. Pick: the layout, as screen_layouts.h numbers them
};
// tv, pad: the layouts now, where a chooser starts
Event press(State &s, const Features &f, Button b, int tv, int pad);
// split: between the chosen line's two arrows, as draw gave it
Event touch(State &s, const Features &f, float x, float y, float split, int tv, int pad);

int layout_of(const State &s);  // the layout a chooser's cell stands for
const char *layout_name(bool tv, int layout);

struct Colour {
    float r, g, b;
};
struct Canvas {
    virtual ~Canvas() = default;
    // part of a piece (u, v from 0 to 1 across its cell) over a rectangle: its black as `black`, its white as `white`
    virtual void piece(art::Piece p, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, Colour black, Colour white, float alpha) = 0;
    virtual float text_width(const char *text, float size) = 0;
    virtual void text(const char *text, float x, float y, float size, Colour c) = 0;  // y: its top
    virtual void clip(float y0, float y1) = 0;
};
struct Content {
    Features features;
    State state;
    std::string value[kItems];
    std::string status;       // a line above the panel
    const char *limit = "Frame limit";
    const char *close = "Close";
    int volume = 100;         // percent
};
void draw(Canvas &c, const Content &content, float &split);
void draw_caption(Canvas &c, const char *name);  // over the game's own picture, in the layout a chooser is at

// a list under a heading: the network menu's pages. Its rows are where network::ListGesture has them
struct ListRow {
    const std::string &label, &value;
    bool enabled;
};
struct ListPlace {
    float top, bottom, row, left, right, scrollbar;
};
void draw_list(Canvas &c, const std::string &title, const std::string &status, const std::vector<ListRow> &rows, int selected, float scroll, const ListPlace &at);
bool on_back(float x, float y);  // the corner that goes back
}  // namespace overlay
