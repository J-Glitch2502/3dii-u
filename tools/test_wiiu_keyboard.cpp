// Exercise the production Wii U native and fallback keyboard handlers without the console SDK runtime.
#include <atomic>
#include <cassert>
#include <cstdlib>
#include <mutex>
#include <string>
#include <utility>

static void *test_memalign(size_t, size_t size) { return std::malloc(size); }
#define memalign test_memalign
#include "../port/wiiu/network_keyboard.cpp"
#undef memalign

namespace {
bool cemu;
enum class Decision { none, ok, cancel };
Decision decision;
std::u16string input_text;
bool enabled;
int dismissed;
bool waiting;
swkbd::Request guest;
std::string guest_text;
bool guest_ok;
int replies;
struct { int keyboard = 1; } g_settings;
}

void rt_log(const char *, ...) {}
namespace wiiu {
bool debug_flag(const char *) { return cemu; }
volatile bool log_soon;
#include "keyboard_overlay.inc"
}
namespace swkbd {
bool pending(Request *out) {
    if (!waiting) return false;
    *out = guest;
    return true;
}
void finish(const std::string &text, bool ok) {
    assert(waiting);
    waiting = false;
    guest_text = text;
    guest_ok = ok;
    ++replies;
}
}

OSDynLoad_Error OSDynLoad_Acquire(const char *, OSDynLoad_Module *) { return OS_DYNLOAD_OK; }
OSDynLoad_Error OSDynLoad_FindExport(OSDynLoad_Module, OSDynLoad_ExportType, const char *, void **p) {
    *p = &cemu;
    return OS_DYNLOAD_OK;
}
void OSDynLoad_Release(OSDynLoad_Module) {}
FSStatus FSAddClient(FSClient *, FSErrorFlag) { return FS_STATUS_OK; }
FSStatus FSDelClient(FSClient *, FSErrorFlag) { return FS_STATUS_OK; }
BOOL GX2DrawDone() { return true; }

namespace nn::swkbd {
static State state;
static int frames_closing, destroyed;
static bool stuck;
uint32_t GetWorkMemorySize(uint32_t) { return 64; }
bool Create(const CreateArg &) { return true; }
void Destroy() { assert(state == State::Hidden || frames_closing > 100); ++destroyed; }
State GetStateInputForm() { return state; }
void MuteAllSound(bool) {}
bool AppearInputForm(const AppearArg &args) {
    input_text = args.inputFormArg.initialText;
    enabled = true;
    state = State::Visible;
    frames_closing = 0;
    return true;
}
void SetEnableOkButton(bool enable) { enabled = enable; }
bool DisappearInputForm() { ++dismissed; frames_closing = 1; state = State::FadeOut; return true; }
u32 calc_hold, calc_trigger;
void Calc(const ControllerInfo &info) {  // the fade out takes 20 frames, or never ends
    calc_hold = info.vpad->hold;
    calc_trigger = info.vpad->trigger;
    if (frames_closing) {
        assert(!info.vpad->trigger && !info.vpad->hold && !info.vpad->tpNormal.touched);
        if (++frames_closing == 20 && !stuck) state = State::Hidden;
    }
}
bool IsNeedCalcSubThreadFont() { return false; }
bool IsNeedCalcSubThreadPredict() { return false; }
void CalcSubThreadFont() {}
void CalcSubThreadPredict() {}
bool IsDecideOkButton(bool *) { return decision == Decision::ok; }
bool IsDecideCancelButton(bool *) { return decision == Decision::cancel; }
const char16_t *GetInputFormString() { return input_text.c_str(); }
void DrawTV() {}
void DrawDRC() {}
}

using namespace wiiu;

// a frame, and when the player was done in it the frames of the keyboard's fade: no reply before it is gone
static bool draw() {
    const int before = dismissed, gone = nn::swkbd::destroyed;
    const bool shown = network_keyboard::draw();
    int frames = 0;
    if (dismissed != before) {
        VPADStatus held{};
        held.hold = held.trigger = VPAD_BUTTON_A;
        for (; nn::swkbd::destroyed == gone; ++frames) {
            std::string early;
            bool accepted;
            assert(frames < 200 && network_keyboard::active() && !network_keyboard::take(early, accepted) && !network_keyboard::take(early, accepted, true));
            network_keyboard::input(held);
            assert(network_keyboard::draw());
        }
        assert(frames >= 15 && nn::swkbd::destroyed == gone + 1);
    }
    return shown;
}

static void press(u32 button = 0) { keyboard_input(button, false, 0, 0); }
static void touch(u16 x, u16 y) { keyboard_input(0, true, x, y); }

int main() {
    guest.valid = 1;
    waiting = true;
    press();
    assert(draw());
    assert(!enabled);

    // without a GamePad, another controller's buttons reach the keyboard: a press once, a held button for as long as it is held
    network_keyboard::controllers(VPAD_BUTTON_DOWN, VPAD_BUTTON_DOWN);
    assert(draw() && nn::swkbd::calc_hold == VPAD_BUTTON_DOWN && nn::swkbd::calc_trigger == VPAD_BUTTON_DOWN);
    assert(draw() && nn::swkbd::calc_hold == VPAD_BUTTON_DOWN && !nn::swkbd::calc_trigger);
    network_keyboard::controllers(0, 0);
    assert(draw() && !nn::swkbd::calc_hold);

    decision = Decision::cancel;
    assert(draw());
    press();
    assert(waiting && keyboard_open() && !replies && !dismissed);

    decision = Decision::ok;
    assert(draw());
    press();
    assert(waiting && !replies && !dismissed);

    input_text = u"Link";
    decision = Decision::none;
    assert(draw() && enabled && waiting);
    decision = Decision::ok;
    assert(draw());
    assert(network_keyboard::active() && dismissed == 1);
    std::string text;
    bool accepted;
    assert(!network_keyboard::take(text, accepted));
    press();
    press();
    assert(guest_ok && guest_text == "Link" && replies == 1 && !network_keyboard::active());

    guest.can_cancel = true;
    decision = Decision::cancel;
    waiting = true;
    press();
    assert(draw());
    press();
    assert(!guest_ok && guest_text.empty() && replies == 2);

    guest = {};
    guest.max_len = 2;
    guest.valid = 4;
    guest.no_at = true;
    guest.no_backslash = true;
    waiting = true;
    decision = Decision::none;
    press();
    assert(draw());
    decision = Decision::ok;
    for (const auto *invalid : {u"a@", u"a\\", u"x", u"\U0001F600a"}) {
        input_text = invalid;
        assert(draw());
        press();
        assert(waiting && !enabled && dismissed == 2 && replies == 2);
    }
    input_text = u"\U0001F600";
    assert(draw());
    press();
    assert(!waiting && guest_ok && guest_text == "\xf0\x9f\x98\x80" && replies == 3);

    cemu = true;
    guest = {};
    guest.initial = "A%1";
    guest.digits_limited = true;
    guest.max_digits = 1;
    guest.no_percent = true;
    guest.valid = 1;
    waiting = true;
    press();
    assert(!draw() && network_keyboard::fallback_pending());
    press();
    press(VPAD_BUTTON_PLUS);  // Initial text still fails the game's percent filter.
    touch(556, 400);        // The game's single OK button also disables Cancel in the fallback.
    press(VPAD_BUTTON_B);
    press(VPAD_BUTTON_B);
    assert(waiting && keyboard_open() && replies == 3);
    touch(110, 155);
    touch(110, 155);
    press(VPAD_BUTTON_PLUS);
    press();
    assert(!waiting && guest_ok && guest_text == "A1" && replies == 4);

    cemu = false;
    guest = {};
    guest.max_len = 513;
    const std::string tail = "\xf0\x9f\x98\x80" + std::string(63, 'x');
    guest.initial = std::string(448, 'a') + tail;
    guest.valid = 4;
    waiting = true;
    press();
    assert(!draw() && network_keyboard::fallback_pending());
    press();
    assert(kb_visible_text(kb_text, false) == tail);
    assert(kb_visible_text(kb_text, true) == std::string(64, '*'));
    press(VPAD_BUTTON_PLUS);
    press();
    assert(!waiting && guest_ok && guest_text == guest.initial && replies == 5);

    network_keyboard::request("Room", "", 16);
    decision = Decision::ok;
    assert(draw());
    assert(network_keyboard::take(text, accepted) && accepted && text.empty());
    nn::swkbd::stuck = true;  // a fade that never ends is not waited for for ever
    network_keyboard::request("Room", "", 16);
    decision = Decision::cancel;
    assert(draw());
    assert(network_keyboard::take(text, accepted) && !accepted && text.empty());

    cemu = true;
    network_keyboard::request("Room", "keep", 16);
    assert(!draw() && network_keyboard::fallback_pending());
    press();
    press(VPAD_BUTTON_B);
    assert(network_keyboard::take(text, accepted) && !accepted && text.empty());

    guest = {};
    guest.valid = 1;
    guest.initial = "Player";
    waiting = true;
    network_keyboard::request("Room", "keep", 16);
    press();  // The network menu started its request earlier in this input frame.
    assert(!keyboard_open() && waiting);
    assert(!network_keyboard::request(guest));
    assert(!draw() && network_keyboard::fallback_pending());
    press();
    press(VPAD_BUTTON_PLUS);
    assert(waiting && replies == 5);
    press();  // The completed network reply still belongs to the menu.
    assert(!keyboard_open() && waiting && network_keyboard::active());
    assert(!network_keyboard::request(guest));
    assert(!network_keyboard::take(text, accepted, true));
    assert(network_keyboard::take(text, accepted) && accepted && text == "keep");
    press();
    assert(!draw() && network_keyboard::fallback_pending());
    press();
    press(VPAD_BUTTON_PLUS);
    press();
    assert(!waiting && guest_ok && guest_text == "Player" && replies == 6);

    guest = {};
    guest.valid = 2;
    assert(!swkbd::confirmable(guest, "") && !swkbd::confirmable(guest, " \t"));
    guest.valid = 3;
    assert(swkbd::confirmable(guest, "") && !swkbd::confirmable(guest, " \t"));
    assert(swkbd::confirmable(guest, " Link "));
}
