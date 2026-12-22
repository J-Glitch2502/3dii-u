"""Compile the actual menu input handler with host controls; never launches a game."""
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools' / 'win'))
import build3ds


def function(source, signature):
    start = source.index(signature)
    brace = source.index('{', start)
    depth = 1
    end = brace + 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[start:end]


source = (ROOT / 'port' / 'wiiu' / 'gx2_backend.cpp').read_text()
code = r'''
#undef NDEBUG
#include <cstring>
#include <cassert>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <string>
#include <type_traits>
#include "menu_shortcut.h"
#include "overlay_menu.h"
#include "save_backup.h"
using u32 = unsigned;
enum { VPAD_BUTTON_STICK_L=1, VPAD_BUTTON_ZL=2, VPAD_BUTTON_ZR=4,
       VPAD_BUTTON_A=8, VPAD_BUTTON_B=16, VPAD_BUTTON_UP=32,
       VPAD_BUTTON_DOWN=64, VPAD_BUTTON_LEFT=128, VPAD_BUTTON_RIGHT=256,
       VPAD_BUTTON_L=512, VPAD_BUTTON_R=1024, VPAD_BUTTON_MINUS=2048, VPAD_BUTTON_PLUS=4096, VPAD_BUTTON_X=8192 };
std::string settings_directory;
namespace kernel { bool extra_pad_connected() { return false; } void set_clock_speed(int) {} std::string save_root() { return settings_directory; } }
namespace audio { void set_volume(float) {} void menu_click() {} }
namespace network_menu {
enum class Start { Everything, Server, Rooms, Connect, Room };
bool shown, on; int backs; Start started;
bool active() { return shown; } void open(Start s) { started = s; shown = true; } void close() { shown = false; }
void buttons(unsigned b) { if (b & VPAD_BUTTON_B) { ++backs; shown = false; } }
void toggle_wireless() { on = !on; }
}
namespace network_keyboard { bool active() { return false; } }
SETTINGS_DECLARATION
namespace wiiu {
save_backup::Requests save_backup::requests;
int cap_game, cap_fps;
struct { unsigned long long program_id; } g_game{};
bool has_darkmoon_profile() { return false; }
void apply_darkmoon_profile() {}
static volatile bool menu_is_open, menu_quit;
static std::atomic<bool> screen_smooth{true};
static bool menu_can_restart, menu_restart;
static volatile bool menu_closing, menu_fresh;
static volatile int menu_pushed = 1;
static std::atomic<int> menu_kind{0};
void menu_controller(buttons::Kind kind) { menu_kind = kind; }
// what draw_menu does once the menu has gone from the screen
static void gone() { if (menu_closing) { menu_is_open = false; menu_closing = false; } }
static std::atomic<overlay::State> menu_at;
static std::atomic<float> menu_split{660};
int tv_layout, pad_layout;
static volatile int menu_speed=100, menu_volume=100;
static bool menu_allowed=true, settings_due;
static bool vc_enabled; static volatile bool vc_fresh, vc_options;  // the DS Virtual Console menu (off here)
void next_language(int) {} void next_tv_layout(int) {} void next_pad_layout(int) {}
'''
settings = (ROOT / 'third_party/3dsrecomp/runtime/settings.cpp').read_text()
header = (ROOT / 'third_party/3dsrecomp/runtime/settings.h').read_text()
declaration = '#define TARGET_OS_IOS 0\nusing s64 = long long;\n' + function(header, 'struct Settings {') + ';\nSettings g_settings;'
code = code.replace('SETTINGS_DECLARATION', declaration)
settings_code = 'int test_setenv(const char *, const char *, int) { return 0; }\n#define setenv test_setenv\n'
for signature in ['static std::string settings_path()', 'void settings_load()', 'void settings_save()']:
    settings_code += function(settings, signature) + '\n'
code = code.replace('namespace wiiu {', settings_code + '\nnamespace wiiu {', 1)
code += 'u32 top_rows = 720; int start_resolution = 720;\n'
startup = next(line for line in source.splitlines() if line.strip().startswith('top_rows = start_resolution = '))
code += 'void start_resolution_for_test() { ' + startup + '\n}\n'
code += function(source, 'void rt_scale(') + '\n' + function(source, 'static void next_resolution(') + '\n'
for signature in ['static overlay::Features menu_features()', 'static void menu_to_top()', 'static void menu_change(', 'static void menu_act(', 'static void menu_leave()',
                  'static void menu_did(', 'void menu_input(u32 pressed, bool toggle)', 'void menu_touch(int x, int y)']:
    code += function(source, signature) + '\n'
frontend = (ROOT / 'port' / 'wiiu' / 'frontend_wiiu.cpp').read_text()
code += 'u32 overlay_combo;\n' + function(frontend, 'static bool overlay_pressed(')
code += r'''
}
int main(int argc, char **argv) {
    assert(argc == 2); settings_directory = argv[1];
    int checks = 0, failures = 0;
#define CHECK(test) do { ++checks; if (!(test)) { ++failures; std::printf("FAIL line %d: %s\n", __LINE__, #test); } } while (0)
    using namespace wiiu;
    using save_backup::Action;
    // to a line, by the buttons a player has
    auto go = [&](overlay::Item item) {
        for (int page = 0; page < overlay::kPages; page++) {
            for (int i = 0; i < overlay::lines(menu_at.load().page, menu_features()).count; i++) {
                if (overlay::chosen(menu_at, menu_features()) == item) return true;
                menu_input(VPAD_BUTTON_DOWN, false);
            }
            menu_input(VPAD_BUTTON_R, false);
        }
        return false;
    };
    auto asking = [&] { return menu_at.load().sub == overlay::Confirm; };
    auto press = [&](u32 b) { menu_input(b, false); };

    constexpr menu_shortcut::Button keys[] = {{"A", VPAD_BUTTON_A}, {"B", VPAD_BUTTON_B}};
    constexpr u32 ab = VPAD_BUTTON_A | VPAD_BUTTON_B;
    constexpr u32 triggers = VPAD_BUTTON_ZL | VPAD_BUTTON_ZR;
    CHECK(overlay_pressed(VPAD_BUTTON_STICK_L, VPAD_BUTTON_STICK_L));
    CHECK(!overlay_pressed(VPAD_BUTTON_ZR, triggers));  // a 3DS game's L and R too (Mario Kart 7: drift and item): not the default any more
    CHECK(!overlay_pressed(VPAD_BUTTON_ZR, VPAD_BUTTON_ZR));
    CHECK(!overlay_pressed(0, triggers));
    {
        constexpr menu_shortcut::Button z[] = {{"ZL", VPAD_BUTTON_ZL}, {"ZR", VPAD_BUTTON_ZR}};
        overlay_combo = menu_shortcut::parse("ZL+ZR", z);  // still there as a chosen shortcut
        CHECK(overlay_combo == triggers && overlay_pressed(VPAD_BUTTON_ZR, triggers) && !overlay_pressed(VPAD_BUTTON_STICK_L, VPAD_BUTTON_STICK_L));
        overlay_combo = 0;
    }
    for (auto invalid : {"", "A", "A+A", "A+B+C", "A+X", "A+"})
        CHECK(menu_shortcut::parse(invalid, keys) == 0);
    overlay_combo = menu_shortcut::parse("B+A", keys);
    CHECK(overlay_combo == ab && menu_shortcut::parse("A+B", keys) == ab);
    CHECK(!overlay_pressed(VPAD_BUTTON_STICK_L, VPAD_BUTTON_STICK_L));
    CHECK(!overlay_pressed(VPAD_BUTTON_ZR, triggers));
    CHECK(!overlay_pressed(VPAD_BUTTON_A, VPAD_BUTTON_A));
    CHECK(!overlay_pressed(VPAD_BUTTON_B, VPAD_BUTTON_B));
    CHECK(overlay_pressed(VPAD_BUTTON_A, ab | VPAD_BUTTON_STICK_L));
    CHECK(!overlay_pressed(0, ab));
    menu_input(VPAD_BUTTON_B, overlay_pressed(VPAD_BUTTON_B, ab));
    CHECK(menu_is_open);
    CHECK(go(overlay::Restore)); press(VPAD_BUTTON_A); CHECK(asking());
    menu_input(VPAD_BUTTON_B, overlay_pressed(VPAD_BUTTON_B, ab));
    CHECK(menu_closing); gone();
    CHECK(!menu_is_open);
    menu_input(0, true); CHECK(!menu_closing && menu_fresh && !asking() && menu_at.load().page == overlay::PageSaves); menu_input(0, true); gone();
    menu_allowed = false;
    menu_input(VPAD_BUTTON_A, overlay_pressed(VPAD_BUTTON_A, ab));
    CHECK(!menu_is_open);
    menu_allowed = true;
    overlay_combo = 0;

    CHECK(Settings{}.resolution == 720);
    for (int rows : {240, 440, 480, 720}) {
        g_settings = Settings{}; g_settings.resolution = rows; settings_save();
        g_settings = Settings{}; settings_load();
        CHECK(g_settings.resolution == rows);
        start_resolution_for_test();
        CHECK(top_rows == (u32)rows && start_resolution == rows);
        float sx, sy;
        rt_scale(240, 400, sx, sy);
        CHECK(std::fabs(sx - rows / 240.0f) < 0.000001f && std::fabs(sy - rows / 240.0f) < 0.000001f);
        CHECK((u32)(240 * sx) == (u32)rows);
        std::printf("resolution %dp: top target %ux%u, scale %.8f\n", rows, (u32)(400 * sy), (u32)(240 * sx), sx);
        rt_scale(480, 400, sx, sy);
        CHECK(std::fabs(sx - rows / 480.0f) < 0.000001f && std::fabs(sy - rows / 240.0f) < 0.000001f);
        rt_scale(256, 416, sx, sy);
        CHECK(std::fabs(sx - rows / 240.0f) < 0.000001f && std::fabs(sy - rows / 240.0f) < 0.000001f);
        rt_scale(240, 320, sx, sy); CHECK(sx == 2 && sy == 2);
        rt_scale(256, 512, sx, sy, 240, 400);
        CHECK(std::fabs(sx - rows / 240.0f) < 0.000001f && sx == sy);
        rt_scale(512, 800, sx, sy); CHECK(sx == 1.5f && sy == 1.5f);
        rt_scale(64, 64, sx, sy); CHECK(sx == 1 && sy == 1);
    }
    for (const char *invalid : {"0", "-1", "241", "439", "441", "479", "481", "721", "1080", "bad"}) {
        { std::ofstream file(settings_directory + "/settings.ini"); file << "resolution=" << invalid << '\n'; }
        g_settings = Settings{}; settings_load(); CHECK(g_settings.resolution == 720);
    }
    g_settings = Settings{}; top_rows = start_resolution = 720; menu_is_open = true; CHECK(go(overlay::Resolution));
    for (int rows : {240, 440, 480, 720, 240, 440, 480, 720}) {
        settings_due = false; menu_input(VPAD_BUTTON_RIGHT, 0);
        CHECK(g_settings.resolution == rows && settings_due);
        CHECK(top_rows == 720 && start_resolution == 720);
    }
    for (int rows : {480, 440, 240, 720, 480, 440, 240, 720}) {
        settings_due = false; menu_input(VPAD_BUTTON_LEFT, 0);
        CHECK(g_settings.resolution == rows && settings_due);
        CHECK(top_rows == 720 && start_resolution == 720);
    }
    menu_is_open = false;
    for (int cap : {0,30}) {
        cap_game=cap; cap_fps=cap; menu_is_open=false; menu_quit=false;
        menu_input(0, true);
        assert(menu_is_open && !asking());
        assert(go(overlay::Limit) == (cap != 0));
        assert(go(overlay::Restore));
        press(VPAD_BUTTON_A);
        assert(asking() && !save_backup::requests.view().busy);
        press(VPAD_BUTTON_B);
        assert(!asking() && menu_is_open);
        press(VPAD_BUTTON_A); press(VPAD_BUTTON_A);
        assert(save_backup::requests.take() == Action::StageRestore);
        assert(!asking() && save_backup::requests.view().busy);
        press(VPAD_BUTTON_B);
        assert(menu_is_open); // cannot unpause/quit during the snapshot
        menu_touch(50, 440);
        assert(menu_is_open);
        assert(!save_backup::requests.request(Action::Export));
        save_backup::requests.complete("Restore pending");
        assert(go(overlay::Backup));
        press(VPAD_BUTTON_A);
        assert(save_backup::requests.take() == Action::Export);
        save_backup::requests.complete("Backup complete");
        if (cap) {
            assert(go(overlay::Limit)); press(VPAD_BUTTON_A);
            assert(!cap_fps && !save_backup::requests.view().busy);
        }
        assert(go(overlay::Quit)); press(VPAD_BUTTON_A);
        assert(!menu_quit && asking());
        press(VPAD_BUTTON_A);
        assert(menu_quit);
    }
    menu_quit = false;
    menu_can_restart = true;
    g_settings = Settings{};

    // the speed and the volume stop at their ends
    CHECK(go(overlay::Speed));
    for (int want : {200, 400, 400}) { press(VPAD_BUTTON_RIGHT); CHECK(menu_speed == want); }
    for (int want : {200, 100, 100}) { press(VPAD_BUTTON_LEFT); CHECK(menu_speed == want); }
    CHECK(go(overlay::Volume));
    for (int i = 0; i < 12; i++) press(VPAD_BUTTON_LEFT);
    CHECK(menu_volume == 0);
    for (int i = 0; i < 12; i++) press(VPAD_BUTTON_RIGHT);
    CHECK(menu_volume == 100);

    // a layout from the chooser is kept
    CHECK(go(overlay::Tv)); settings_due = false;
    press(VPAD_BUTTON_A); press(VPAD_BUTTON_RIGHT); CHECK(tv_layout == 0 && !settings_due);
    press(VPAD_BUTTON_A); CHECK(tv_layout == 6 && g_settings.tv_layout == 6 && settings_due);
    CHECK(go(overlay::Pad)); press(VPAD_BUTTON_A); press(VPAD_BUTTON_LEFT); press(VPAD_BUTTON_B); CHECK(pad_layout == 0);
    press(VPAD_BUTTON_A); press(VPAD_BUTTON_DOWN); press(VPAD_BUTTON_A); CHECK(pad_layout == 3 && g_settings.pad_layout == 3);

    // the network's lines, and the way back from them by touch
    CHECK(go(overlay::Wireless)); press(VPAD_BUTTON_A); CHECK(network_menu::on && !network_menu::shown);
    for (auto [item, start] : {std::pair{overlay::Connect, network_menu::Start::Connect}, {overlay::Rooms, network_menu::Start::Rooms},
                               {overlay::Room, network_menu::Start::Room}, {overlay::Server, network_menu::Start::Server}}) {
        CHECK(go(item)); press(VPAD_BUTTON_A);
        CHECK(network_menu::shown && network_menu::started == start);
        const int backs = network_menu::backs;
        menu_touch(400, 300); CHECK(network_menu::backs == backs);
        menu_touch(50, 440); CHECK(network_menu::backs == backs + 1 && menu_is_open);
    }

    CHECK(go(overlay::Filter)); press(VPAD_BUTTON_A); CHECK(!g_settings.smooth && !screen_smooth);
    settings_save();
    g_settings = Settings{}; settings_load();
    CHECK(!g_settings.smooth);

    // KEYBOARD: Wii U, Off, around again; kept in settings.ini
    g_settings = Settings{};
    CHECK(go(overlay::Keyboard) && g_settings.keyboard == 1);  // the Wii U's own keyboard by default
    for (int want : {2, 1, 2}) {
        settings_due = false; menu_input(VPAD_BUTTON_RIGHT, 0);
        CHECK(g_settings.keyboard == want && settings_due);
    }
    settings_save();  // Off, chosen: kept
    g_settings = Settings{}; settings_load();
    CHECK(g_settings.keyboard == 2);
    menu_input(VPAD_BUTTON_LEFT, 0);
    CHECK(g_settings.keyboard == 1);
    {  // a settings.ini from before: the GamePad keyboard of our own is gone, whichever way it was written down
        FILE *chosen = fopen(settings_path().c_str(), "w");
        fputs("keyboard_choice=0\n", chosen);
        fclose(chosen);
        g_settings = Settings{}; settings_load();
        CHECK(g_settings.keyboard == 1);
        FILE *old = fopen(settings_path().c_str(), "w");
        fputs("keyboard=0\n", old);
        fclose(old);
        g_settings = Settings{}; settings_load();
        CHECK(g_settings.keyboard == 1);
        old = fopen(settings_path().c_str(), "w");
        fputs("keyboard=2\n", old);
        fclose(old);
        g_settings = Settings{}; settings_load();
        CHECK(g_settings.keyboard == 2);
    }
    g_settings.keyboard = 1;

    // a controller's buttons: chosen, kept in settings.ini by themselves, and the usual again
    menu_controller(buttons::Nunchuk);
    CHECK(go(overlay::Buttons)); press(VPAD_BUTTON_A);
    CHECK(menu_at.load().sub == overlay::Controls && menu_at.load().kind == buttons::Nunchuk);
    settings_due = false;
    press(VPAD_BUTTON_A); press(VPAD_BUTTON_LEFT); CHECK(!settings_due);
    press(VPAD_BUTTON_A);  // the D-pad's up, whose card opened at up: one to the left, round to Nothing
    CHECK(settings_due && buttons::target(g_settings.buttons[buttons::Nunchuk], buttons::Up) == buttons::AsNothing);
    settings_save();
    g_settings = Settings{}; settings_load();
    for (int kind = 0; kind < buttons::kKinds; kind++)
        for (int k = 0; k < buttons::kKeys; k++)
            CHECK(buttons::target(g_settings.buttons[kind], (buttons::Key)k) == (kind == buttons::Nunchuk && k == buttons::Up ? buttons::AsNothing : buttons::usual((buttons::Key)k)));
    { std::ofstream file(settings_path()); file << "buttons3=1,99,x,300,-4,,2\nbuttons9=1\nbuttons0=15\n"; }  // a damaged one
    { const auto keep = g_settings; g_settings = Settings{}; settings_load();
      CHECK(buttons::target(g_settings.buttons[3], buttons::A) == buttons::AsA && buttons::target(g_settings.buttons[3], buttons::B) == buttons::AsB);
      CHECK(buttons::target(g_settings.buttons[0], buttons::A) == buttons::AsNothing && buttons::target(g_settings.buttons[0], buttons::B) == buttons::AsB);
      g_settings = keep; }
    settings_due = false; press(VPAD_BUTTON_X);
    CHECK(settings_due && buttons::target(g_settings.buttons[buttons::Nunchuk], buttons::Up) == buttons::AsUp);
    press(VPAD_BUTTON_B); CHECK(menu_at.load().sub == overlay::Main && menu_is_open && !menu_closing);

    CHECK(go(overlay::Restart));
    press(VPAD_BUTTON_A); CHECK(asking() && !menu_restart);
    menu_touch(50, 440); CHECK(!asking() && menu_is_open && !menu_restart);
    press(VPAD_BUTTON_A); menu_touch(427, 318);
    CHECK(!asking() && menu_restart && !menu_quit);
    press(VPAD_BUTTON_B); CHECK(menu_closing && menu_is_open);
    const auto still = menu_at.load();
    press(VPAD_BUTTON_DOWN); menu_touch(233, 426); menu_input(0, true);  // nothing more as it goes
    CHECK(menu_at.load().row == still.row && menu_at.load().page == still.page && menu_closing);
    gone(); CHECK(!menu_is_open);

    std::printf("overlay checks: %d, failures: %d\n", checks, failures);
    return failures ? 1 : 0;
}
'''
out = ROOT / 'build_win' / 'checkpoint_backup'
out.mkdir(parents=True, exist_ok=True)
cpp = out / 'test_menu.cpp'
exe = out / 'test_menu.exe'
cpp.write_text(code)
subprocess.run(build3ds.HOST_CXX + ['-std=c++20', '-O1', '-static', '-I' + str(ROOT / 'port' / 'wiiu'), str(cpp),
                                      str(ROOT / 'port' / 'wiiu' / 'overlay_menu.cpp'), str(ROOT / 'port' / 'wiiu' / 'overlay_art.cpp'), '-lpthread', '-o', str(exe)], check=True)
with tempfile.TemporaryDirectory(prefix='3dii-resolution-') as folder:
    subprocess.run([str(exe), folder], check=True, timeout=10)
print('backup menu: actual input confirmation, cancellation, queue and capped/uncapped rows passed')
