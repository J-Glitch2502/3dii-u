// The options menu over the game, in the manner of the Wii U's System Settings: six pages, each an icon on a white tile with its lines beside
// it, choosers for where the 3DS's screens go, and a question before anything that can't be undone. This is how it moves and how it looks;
// what a line does and what it's set to are gx2_backend.cpp's. Nothing here knows of the Wii U: tools/test_overlay_menu.cpp runs and draws it
// on the PC. Everything is in the GamePad's 854x480, whichever screen it's drawn on.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "button_map.h"
#include "overlay_art.h"

namespace overlay {
constexpr float kWidth = 854, kHeight = 480;

enum Page : uint8_t { PageGame, PageScreens, PageSaves, PageOnline, PageSystem, PageExit, kPages };
enum Item : uint8_t {
    Speed, Volume, Limit,
    Tv, Pad, Resolution, Filter, Fps,
    SaveState, LoadState, Backup, Restore,
    Wireless, Connect, Rooms, Room, Server,
    Language, Keyboard, Buttons,
    Restart, Quit,
    kItems, NoItem = kItems
};
struct Features {  // the lines only some games have
    bool cap, resumable, restart;
    // for the Buttons page: what each controller's buttons work as, the one in use, and whether the game has a Circle Pad Pro's ZL and ZR
    buttons::Row map[buttons::kKinds] = {};
    buttons::Kind controller = buttons::GamePad;
    bool extra_pad = false;
};
struct Lines {
    Item item[5];
    int count;
};
Lines lines(int page, const Features &f);

enum Sub : uint8_t { Main, ChooseTv, ChoosePad, Confirm, Controls, Works };  // Controls: the Buttons page; Works: what one works as, over it
struct State {  // four bytes, so that one thread can move through the menu while another draws it (std::atomic)
    uint32_t page : 4 = 0, row : 4 = 0, sub : 4 = Main, cell : 8 = 0;
    uint32_t kind : 4 = 0, spot : 8 = 0;  // the Buttons page's controller, and which of its buttons (overlay_controllers.h)
};
Item chosen(const State &s, const Features &f);

enum class Button { Up, Down, Left, Right, A, B, X, Previous, Next };
struct Event {
    enum Kind { None, Moved, Close, Change, Pick, Act, Work, Reset } kind = None;
    Item item = NoItem;
    int value = 0;  // Change: 1 or -1. Pick: the layout, as screen_layouts.h numbers them. Work: the 3DS's button
                    // (buttons::Target) that button_of(state) works as now. Reset: the usual for all of state's controller
};
// tv, pad: the layouts now, where a chooser starts
Event press(State &s, const Features &f, Button b, int tv, int pad);
// split: between the chosen line's two arrows, as draw gave it
Event touch(State &s, const Features &f, float x, float y, float split, int tv, int pad);

int layout_of(const State &s);  // the layout a chooser's cell stands for
const char *layout_name(bool tv, int layout);
buttons::Key button_of(const State &s);  // the Buttons page's chosen one

struct Colour {
    float r, g, b;
};
struct Point {
    float x, y;
};
struct Canvas {
    virtual ~Canvas() = default;
    // part of a piece (u, v from 0 to 1 across its cell) over a parallelogram, from its top left, top right, bottom left and bottom right: its
    // black as `black`, its white as `white`
    virtual void quad(art::Piece p, const Point (&at)[4], float u0, float v0, float u1, float v1, Colour black, Colour white, float alpha) = 0;
    void piece(art::Piece p, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, Colour black, Colour white, float alpha) {
        quad(p, {{x0, y0}, {x1, y0}, {x0, y1}, {x1, y1}}, u0, v0, u1, v1, black, white, alpha);
    }
    virtual void controller(buttons::Kind kind, float x0, float y0, float x1, float y1, float alpha) = 0;  // its picture, if there is one
    virtual float text_width(const char *text, float size) = 0;
    virtual void text(const char *text, float x, float y, float size, Colour c, float alpha = 1) = 0;  // y: its top
    virtual void clip(float y0, float y1) = 0;
};
// How far each movement is on its way: what a step of the Animator gives, and as it stands here all of them are done
struct Motion {
    float open = 1;            // the menu appears, 0 to 1 (and back to 0 as it closes)
    float page = 0;            // how far the page still has to go: 1 a page to the left, -1 one to the right
    uint8_t from = 0;          // the page it was
    float sub = 1, works = 1;  // a subpage, and the card over the Buttons page, come up
    float kind = 1;            // another controller comes from the right (1) or left (-1): kind_from
    float kind_from = 1;
    float line = 1;            // the line from a button's box to the button draws itself
    float nudge = 0;           // a changed value moves, 1 to 0, to the side it was changed to
    float pulse = 0;           // 0 to 1 and back, forever
    bool framed = false;       // the chosen one's frame is at frame[] on its way
    float frame[4] = {};
};
struct Content {
    Features features;
    State state;
    std::string value[kItems];
    std::string status;       // a line above the panel
    const char *limit = "Frame limit";
    const char *close = "Close";
    int volume = 100;         // percent
    int pushed = 1;           // the way the last change went: 1 or -1
    Motion motion;
};
// Told what the menu shows as each picture is drawn, and how long since the last: gives where its movements are. (The thread that draws)
class Animator {
public:
    void opened() { *this = {}; }
    Motion step(const Content &c, float seconds, bool closing);
    bool closed() const { return open_ <= 0; }

private:
    bool any_ = false;
    State last_;
    std::string value_;
    float open_ = 0, page_ = 1, way_ = 1, sub_ = 1, works_ = 1, kind_ = 1, kind_way_ = 1, line_ = 1, nudge_ = 1, time_ = 0;
    uint8_t from_ = 0;
    float frame_[4] = {};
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
