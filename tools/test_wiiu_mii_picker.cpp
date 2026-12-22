#include "mii_select.h"
#include <array>
#include <atomic>
#include <cassert>
#include <climits>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <mutex>

using u8 = uint8_t;
using u16 = uint16_t;
using u32 = uint32_t;
#define LOG(...) ((void)0)

static bool show = true;
bool mii_select_shown() { return show; }

namespace kernel {
using Mii = std::array<u8, 0x60>;
using Lock = std::lock_guard<std::mutex>;
static std::mutex kmutex;
static std::vector<Mii> miis(3012);
static std::vector<int> database_slots(miis.size(), -1);
static std::vector<u8> applet_reply;
static int personal = 1;

struct Parameter {
    u32 id, dest, signal;
    void *object;
    std::vector<u8> data;
};
void send_parameter(Parameter p) {
    assert(p.dest == 0x300 && p.signal == 10);
    applet_reply = std::move(p.data);
}
const std::vector<Mii> &console_miis(int *mine) { *mine = personal; return miis; }
Mii console_mii(u32 row) { return miis.at(row); }
Mii player_mii() { return miis.at(personal); }
int mii_maker_place(u32 row) { return database_slots.at(row); }
static std::vector<std::pair<int, Mii>> others;  // only in the game's own Mii Maker
std::vector<std::pair<int, Mii>> mii_maker_others() { return others; }
void run_when_quiescent(auto f) { f(); }
void schedule_async() {}

#include "mii_applet.inc"
} // namespace kernel
#include "mii_requests.inc"

enum : u32 {
    VPAD_BUTTON_UP = 1, VPAD_BUTTON_DOWN = 2, VPAD_BUTTON_LEFT = 4, VPAD_BUTTON_RIGHT = 8,
    VPAD_BUTTON_A = 16, VPAD_BUTTON_B = 32, VPAD_BUTTON_L = 64, VPAD_BUTTON_R = 128, VPAD_BUTTON_Y = 256,
    VPAD_BUTTON_ZL = 512, VPAD_BUTTON_ZR = 1024
};
static u32 clock_ms = 0xFFFFFF00;  // about to start over
static u32 ms_clock() { return clock_ms; }
#include "mii_input.inc"

static void reply(bool selected, unsigned id = 0) {
    const auto &r = kernel::applet_reply;
    assert(r.size() == 0x84 && r[0] == (selected ? 0 : 1));
    assert(r[4] == 0 && r[8] == 0xFF && r[11] == 0xFF);
    if (selected) assert((r[0x0C + 0x0C] << 8 | r[0x0C + 0x0D]) == id);
    kernel::applet_reply.clear();
}

int main() {
    for (unsigned i = 0; i < kernel::miis.size(); ++i) {
        kernel::miis[i][0x0C] = u8(i >> 8);
        kernel::miis[i][0x0D] = u8(i);
        kernel::miis[i][0x1A] = 'M';
    }
    kernel::database_slots[4] = 0;
    kernel::database_slots[1] = 7;
    kernel::database_slots[9] = 99;
    kernel::miis[4][0x1A] = 'Z';
    kernel::miis[1][0x1A] = 'A';
    kernel::miis[9][0x1A] = 0x55;  // さ
    kernel::miis[9][0x1B] = 0x30;

    std::vector<u8> cfg(0x104);
    std::fill(cfg.begin() + 0x9A, cfg.begin() + 0xFE, 1);
    cfg[0x90] = 99; // preselect a sparse guest database slot
    kernel::mii_select_run(0x402, cfg);
    auto request = mii_select::pending();
    assert(request && request->entries.size() == 3012 && request->initial == 2);
    assert(request->entries[2].name == "\xE3\x81\x95");
    assert(request->entries[2].store_data == kernel::miis[9]);
    mii_selector_input(0, false, 0, 0);
    assert(mii_selector_open() && ms.sel == 2 && ms.top() == 0);
    mii_selector_input(VPAD_BUTTON_B, false, 0, 0);
    assert(mii_selector_open() && kernel::applet_reply.empty());
    mii_selector_input(VPAD_BUTTON_RIGHT, false, 0, 0);
    assert(ms.sel == 3 && ms.top() == 0);
    mii_selector_input(VPAD_BUTTON_DOWN, false, 0, 0);
    assert(ms.sel == 8 && ms.top() == 0);
    mii_selector_input(VPAD_BUTTON_UP, false, 0, 0);
    mii_selector_input(VPAD_BUTTON_LEFT, false, 0, 0);
    assert(ms.sel == 2 && ms.top() == 0);
    mii_selector_input(VPAD_BUTTON_UP, false, 0, 0);
    assert(ms.sel == 2 && ms.top() == 0);
    ms_presented_layout = ms.layout;
    mii_selector_input(VPAD_BUTTON_R, false, 0, 0);
    assert(ms.sel == 12 && ms.top() == 10);
    mii_selector_input(0, true, MS_X + 2, MS_Y + 2);
    assert(mii_selector_open() && kernel::applet_reply.empty()); // the previous page is still on screen
    mii_selector_input(0, true, MS_L + 10, MS_FOOTER + 10);
    assert(ms.sel == 2 && ms.top() == 0);
    for (int i = 0; i < 380; ++i) mii_selector_input(VPAD_BUTTON_R, false, 0, 0);
    assert(ms.sel == 3011 && ms.top() == 3010);
    mii_selector_input(VPAD_BUTTON_DOWN, false, 0, 0);
    assert(ms.sel == 3011);
    ms_presented_layout = ms.layout;
    mii_selector_input(0, true, MS_X + 2 * (MS_W + MS_GAP) + 2, MS_Y + 2);
    mii_selector_input(0, true, MS_X + MS_W + 2, MS_Y + 2);
    assert(mii_selector_open() && kernel::applet_reply.empty()); // empty cells and gaps don't choose
    mii_selector_input(0, true, MS_X + MS_W + MS_GAP + 2, MS_Y + 2);
    assert(!mii_selector_open() && !mii_select::pending());
    reply(true, 3011);

    cfg[0] = 1;
    cfg[0x9A + 99] = 0;
    kernel::mii_select_run(0x402, cfg);
    const auto restricted = mii_select::pending();
    assert(restricted && restricted->entries.size() == 2 && restricted->initial == 1);
    mii_select::finish(*request, 0);
    assert(mii_select::pending() == restricted); // completion from an old rendered request
    mii_selector_input(0, false, 0, 0);
    mii_selector_input(VPAD_BUTTON_Y, false, 0, 0);
    assert(ms.sel == 0 && ms.row(ms.sel) == 1);
    mii_selector_input(VPAD_BUTTON_Y, false, 0, 0);
    assert(ms.sel == 1 && ms.row(ms.sel) == 1);
    mii_selector_input(VPAD_BUTTON_B, false, 0, 0);
    reply(false);

    kernel::mii_select_run(0x402, cfg);
    mii_selector_input(0, false, 0, 0);
    mii_selector_input(VPAD_BUTTON_Y, false, 0, 0);
    ms_presented_layout = ms.layout;
    mii_selector_input(0, true, MS_X + MS_W + MS_GAP + 2, MS_Y + 2);
    reply(true, 4); // sorting moves the tiles without changing who the game receives

    show = false;
    kernel::mii_select_run(0x402, cfg);
    reply(true, 1); // a controller-only fallback respects the whitelist
    cfg[0x9A] = cfg[0x9A + 7] = 0;
    kernel::mii_select_run(0x402, cfg);
    reply(false);

    show = true;
    cfg.resize(0x94); // older shortened requests lack a whitelist
    cfg[0x90] = 17;
    kernel::database_slots[1] = -1;
    kernel::mii_select_run(0x402, cfg);
    assert(mii_select::pending()->entries.size() == 3012);
    mii_selector_input(0, false, 0, 0);
    mii_selector_input(VPAD_BUTTON_A, false, 0, 0);
    reply(true, 1);

    // drawn with the Wii U's pictures: its layout's numbers are touched at two thirds, and up and down go on to the next page
    const auto at = [](float v) { return u16(v / 1.5f); };
    const auto id_at = [&](int pos) {
        const auto &m = ms.request->entries[ms.row(pos)].store_data;
        return unsigned(m[0x0C] << 8 | m[0x0D]);
    };
    const auto open = [&] {
        kernel::mii_select_run(0x402, cfg);
        mii_selector_input(0, false, 0, 0);
        ms_presented_layout = ms.layout;
    };
    const MsGrid &grid = k_ms_grids[0];
    const float MP_X = grid.x, MP_Y = grid.y, MP_DX = grid.dx, MP_DY = grid.dy;
    const auto gone = [&] {  // the list leaves with an animation; what's pressed meanwhile does nothing
        assert(mii_selector_open() && ms.picked != -2 && kernel::applet_reply.empty());
        const int picked = ms.picked, sel = ms.sel;
        mii_selector_input(VPAD_BUTTON_B | VPAD_BUTTON_RIGHT, false, 0, 0);
        assert(ms.picked == picked && ms.sel == sel && kernel::applet_reply.empty());
        clock_ms += MS_LEAVE;
        mii_selector_input(0, false, 0, 0);
        assert(!mii_selector_open());
    };
    ms_pictures = true;
    cfg[0] = 1;
    open();
    const int first = ms.sel;
    assert(ms.top() == 0 && first < MS_PAGE);
    mii_selector_input(VPAD_BUTTON_UP, false, 0, 0);
    mii_selector_input(VPAD_BUTTON_UP, false, 0, 0);
    assert(ms.top() == 0 && ms.sel == first % MS_COLS && ms.bump == -1 && ms.bumps == (first < MS_COLS ? 2 : 1));
    mii_selector_input(VPAD_BUTTON_DOWN, false, 0, 0);
    mii_selector_input(VPAD_BUTTON_DOWN, false, 0, 0);
    assert(ms.sel == MS_PAGE + first % MS_COLS);
    mii_selector_input(0, true, at(MP_X), at(MP_Y));
    assert(mii_selector_open());  // the page before is still on screen
    mii_selector_input(VPAD_BUTTON_UP, false, 0, 0);
    assert(ms.sel == MS_COLS + first % MS_COLS);
    mii_selector_input(0, true, at(640), at(660));
    assert(ms.top() == MS_PAGE);
    mii_selector_input(0, true, at(640), at(60));
    assert(ms.top() == 0);
    const int held = ms.row(ms.sel);
    mii_selector_input(0, true, at(1230), at(MP_SORT_Y));
    assert(ms.by_name && ms.row(ms.sel) == held);
    mii_selector_input(0, true, at(1230), at(MP_SORT_Y));
    assert(!ms.by_name && ms.row(ms.sel) == held);
    ms_presented_layout = ms.layout;
    mii_selector_input(0, true, at(MP_X + MP_DX / 2), at(MP_Y));
    mii_selector_input(0, true, at(MP_X), at(MP_Y + MP_DY / 2));
    assert(mii_selector_open() && kernel::applet_reply.empty());  // between the cards
    const unsigned ninth = id_at(9);
    mii_selector_input(0, true, at(MP_X + 4 * MP_DX), at(MP_Y + MP_DY));
    assert(ms.sel == 9);  // where its animation plays
    gone();
    reply(true, ninth);

    // the grid's four sizes keep the chosen Mii, and the next list has the last one
    open();
    const int kept = ms.row(ms.sel), sizes[] = {10, 21, 40, 60};
    mii_selector_input(0, true, at(50), at(MP_UP_Y));
    assert(ms.grid == 0);
    for (int i = 1; i < 5; ++i) {
        if (i & 1) mii_selector_input(0, true, at(50), at(MP_DOWN_Y));
        else mii_selector_input(VPAD_BUTTON_ZR, false, 0, 0);
        assert(ms.grid == std::min(i, 3) && ms.page() == sizes[ms.grid] && ms.row(ms.sel) == kept);
    }
    ms_presented_layout = ms.layout;
    mii_selector_input(VPAD_BUTTON_R, false, 0, 0);
    assert(ms.top() == 60 && ms.sel == 60 + kept);
    mii_selector_input(VPAD_BUTTON_L, false, 0, 0);
    ms_presented_layout = ms.layout;
    const MsGrid &fullest = k_ms_grids[3];
    const unsigned last = id_at(59);
    mii_selector_input(0, true, at(fullest.x + 11 * fullest.dx), at(fullest.y + 4 * fullest.dy));
    gone();
    reply(true, last);
    open();
    assert(ms.grid == 3);
    for (int i = 0; i < 3; ++i) mii_selector_input(VPAD_BUTTON_ZL, false, 0, 0);
    assert(ms.grid == 0 && ms.row(ms.sel) == kept);
    mii_selector_input(VPAD_BUTTON_B, false, 0, 0);
    gone();
    reply(false);
    open();
    mii_selector_input(0, true, at(60), at(660));
    gone();
    reply(false);  // Back, in its corner
    open();
    const unsigned chosen = id_at(ms.sel);
    mii_selector_input(0, true, at(1220), at(660));
    gone();
    reply(true, chosen);
    cfg[0] = 0;
    open();
    mii_selector_input(0, true, at(60), at(660));
    assert(mii_selector_open());  // this game takes no cancelling
    mii_selector_input(VPAD_BUTTON_A, false, 0, 0);
    gone();
    kernel::applet_reply.clear();
    ms_pictures = false;

    cfg.resize(0x104);
    kernel::Mii guest{};
    guest[0x0C] = 0x77;
    guest[0x1A] = 'G';
    kernel::others = {{50, guest}};
    cfg[0x9A + 50] = 1;  // the only Mii this request allows was made in the game
    kernel::mii_select_run(0x402, cfg);
    assert(mii_select::pending()->entries.size() == 1 && mii_select::pending()->entries[0].name == "G");
    mii_selector_input(0, false, 0, 0);
    mii_selector_input(VPAD_BUTTON_A, false, 0, 0);
    reply(true, 0x7700);

    cfg[0] = 0;
    cfg[0x9A + 50] = 0;  // none at all: the player is told, and leaves the list
    kernel::mii_select_run(0x402, cfg);
    mii_selector_input(0, false, 0, 0);
    assert(mii_selector_open() && kernel::applet_reply.empty());
    mii_selector_input(VPAD_BUTTON_RIGHT, false, 0, 0);
    mii_selector_input(VPAD_BUTTON_A, false, 0, 0);
    reply(false);
    puts("Mii applet whitelist, grid browsing, sorting, UTF-8 names, cancel and request identity passed");
}
