// Exercise the production Wii U keyboard handlers without the console SDK runtime.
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
bool cemu, memory_full, no_japan;
int game_language = 1;
nn::swkbd::RegionType region;
nn::swkbd::ConfigArg config;
VPADStatus seen;
bool up, muted;  // the form is on the screen; no sounds
int fade, destroyed;
enum class Decision { none, ok, cancel };
Decision decision;
std::u16string input_text, hint_shown;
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
namespace kernel { int cfg_language() { return game_language; } }
namespace wiiu {
bool debug_flag(const char *) { return cemu; }
volatile bool log_soon;
void *gfx_memalign(u32, u32 size) { return memory_full ? nullptr : std::malloc(size); }
#include "keyboard_requests.inc"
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
uint32_t GetWorkMemorySize(uint32_t) { return 64; }
bool Create(const CreateArg &arg) { region = arg.regionType; return !no_japan || region != RegionType::Japan; }
void Destroy() { assert(!up || fade == 0); assert(muted); up = false; ++destroyed; }
bool AppearInputForm(const AppearArg &args) {
    config = args.keyboardArg.configArg;
    input_text = args.inputFormArg.initialText;
    hint_shown = args.inputFormArg.hintText ? args.inputFormArg.hintText : u"";
    enabled = up = true;
    return true;
}
void SetEnableOkButton(bool enable) { enabled = enable; }
bool DisappearInputForm() { ++dismissed; fade = 30; return true; }
State GetStateInputForm() { return up && fade ? State::FadeOut : up ? State::Visible : State::Hidden; }
void MuteAllSound(bool mute) { muted = mute; }
void Calc(const ControllerInfo &info) {
    seen = *info.vpad;
    if (fade && !--fade) up = false;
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

static void press() { keyboard_input(); }

// one frame, and the ones the keyboard needs to go away once the player is done
static bool shown() {
    const int before = dismissed;
    const bool r = network_keyboard::draw();
    for (int i = 0; i < 200 && dismissed != before && destroyed != dismissed; ++i) {
        std::string early;
        bool accepted;
        assert(!network_keyboard::take(early, accepted) && !network_keyboard::take(early, accepted, true));  // no reply before it is gone
        assert(network_keyboard::draw());
    }
    assert(destroyed == dismissed);
    return r;
}

int main() {
    guest.valid = 1;
    waiting = true;
    press();
    assert(shown());
    assert(!enabled);

    decision = Decision::cancel;
    assert(shown());
    press();
    assert(waiting && keyboard_open() && !replies && !dismissed);

    decision = Decision::ok;
    assert(shown());
    press();
    assert(waiting && !replies && !dismissed);

    input_text = u"Link";
    decision = Decision::none;
    assert(shown() && enabled && waiting);
    decision = Decision::ok;
    assert(shown());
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
    assert(shown());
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
    assert(shown());
    decision = Decision::ok;
    for (const auto *invalid : {u"a@", u"a\\", u"x", u"\U0001F600a"}) {
        input_text = invalid;
        assert(shown());
        press();
        assert(waiting && !enabled && dismissed == 2 && replies == 2);
    }
    input_text = u"\U0001F600";
    assert(shown());
    press();
    assert(!waiting && guest_ok && guest_text == "\xf0\x9f\x98\x80" && replies == 3);

    // A Japanese game gets the Japanese keyboard, or the American one on a console without it.
    game_language = 0;
    for (const bool missing : {false, true}) {
        no_japan = missing;
        guest = {};
        guest.valid = 1;
        waiting = true;
        decision = Decision::none;
        press();
        assert(shown());
        assert(region == (missing ? nn::swkbd::RegionType::USA : nn::swkbd::RegionType::Japan));
        assert(config.languageType == (missing ? nn::swkbd::LanguageType::English : nn::swkbd::LanguageType::Japanese));
        assert(config.keyboardMode == nn::swkbd::KeyboardMode::Full);
        // The other controllers work it, and each press counts once.
        VPADStatus pad{};
        pad.hold = VPAD_BUTTON_B;
        network_keyboard::input(pad);
        network_keyboard::buttons(VPAD_BUTTON_A, VPAD_BUTTON_A);
        assert(shown() && seen.trigger == VPAD_BUTTON_A && seen.hold == (VPAD_BUTTON_A | VPAD_BUTTON_B));
        assert(shown() && !seen.trigger);
        network_keyboard::buttons(0, 0);
        network_keyboard::no_gamepad();
        assert(shown() && !seen.hold);
        input_text = u"\u3042";
        decision = Decision::ok;
        assert(shown());
        press();
        assert(!waiting && guest_ok && guest_text == "\xe3\x81\x82");
    }
    game_language = 1;
    no_japan = false;

    // Without the console's keyboard the game still goes on, with a text it takes.
    const auto without = [&](const std::string &want) {
        waiting = true;
        press();
        assert(!shown());
        press();
        assert(!waiting && guest_ok && guest_text == want && !keyboard_open() && !network_keyboard::active());
        assert(swkbd::confirmable(guest, want));
    };
    guest = {};
    guest.valid = 1;
    cemu = true;
    without("Player");
    cemu = false;
    memory_full = true;
    guest.max_len = 4;
    without("Play");
    memory_full = false;
    guest.max_len = 513;
    guest.valid = 4;
    without(std::string(513, 'A'));
    cemu = true;
    guest = {};
    guest.valid = 4;
    guest.max_len = 3;
    guest.numpad = true;
    without("111");
    guest = {};
    guest.initial = "Link";
    without("Link");
    cemu = false;

    g_settings.keyboard = 2;  // Off
    waiting = true;
    press();
    assert(!waiting && guest_ok && guest_text == "Link" && !keyboard_open());
    // A text the game refused: the player is asked again, also with the keyboard off, and without a
    // keyboard our own text isn't offered a second time.
    guest = {};
    guest.refused = guest.can_cancel = waiting = true;
    guest.hint = "No digits";
    guest.initial = "12";
    decision = Decision::none;
    press();
    assert(waiting && keyboard_open() && shown() && hint_shown.empty() && input_text == u"12");
    input_text = u"Zelda";
    decision = Decision::ok;
    assert(shown());
    press();
    assert(!waiting && guest_ok && guest_text == "Zelda");
    cemu = waiting = true;
    press();
    assert(!shown());
    press();
    assert(!waiting && !guest_ok && guest_text.empty());
    cemu = false;
    g_settings.keyboard = 1;

    network_keyboard::request("Room", "", 16);
    decision = Decision::ok;
    assert(shown());
    assert(network_keyboard::take(text, accepted) && accepted && text.empty());
    network_keyboard::request("Room", "", 16);
    decision = Decision::cancel;
    assert(shown());
    assert(network_keyboard::take(text, accepted) && !accepted && text.empty());
    cemu = true;
    waiting = true;
    network_keyboard::request("Room", "keep", 16);
    press();  // The network menu started its request earlier in this input frame.
    assert(!keyboard_open() && waiting && !network_keyboard::request(guest));
    assert(!shown());
    press();  // The completed network reply still belongs to the menu.
    assert(!keyboard_open() && waiting && !network_keyboard::take(text, accepted, true));
    assert(network_keyboard::take(text, accepted) && !accepted && text.empty());

    guest = {};
    guest.valid = 2;
    assert(!swkbd::confirmable(guest, "") && !swkbd::confirmable(guest, " \t"));
    guest.valid = 3;
    assert(swkbd::confirmable(guest, "") && !swkbd::confirmable(guest, " \t"));
    assert(swkbd::confirmable(guest, " Link "));
}
