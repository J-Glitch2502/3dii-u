// The DS Virtual Console menu (port/wiiu/vcmenu_scene.cpp and vcmenu_lua.cpp, its own scripts running) on a PC: some frames played with
// buttons pressed when asked, then what the TV's or the GamePad's camera sees, as one quad a line, for tools/vcmenu_preview.py to draw.
//   vcmenu_preview <pack folder> <language> <tv|drc> <frames> [<frame>:<button>|<frame>:touch:<x>:<y> ...]
// A button (a b x y up down left right l r zl zr plus minus) is held for 4 frames from that frame; a touch on the GamePad for 4 frames.
// The host's calls go to stderr.
#include <climits>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>

#include "vcmenu_scene.h"

struct PcHost : vcmenu::Host {
    std::string dir;
    int current = 1;
    bool smooth = true;
    std::string read(const std::string &path) override {
        std::ifstream f(dir + "/" + path, std::ios::binary);
        std::stringstream s;
        s << f.rdbuf();
        return s.str();
    }
    bool has_state() override { return true; }
    void state_date(int d[6]) override { d[0] = 2026, d[1] = 11, d[2] = 29, d[3] = 21, d[4] = 30, d[5] = 0; }
    void save_state() override { fprintf(stderr, "host: save_state\n"); }
    void restore_state() override { fprintf(stderr, "host: restore_state\n"); }
    void reset() override { fprintf(stderr, "host: reset\n"); }
    void quit() override { fprintf(stderr, "host: quit\n"); }
    bool bilinear() override { return smooth; }
    void set_bilinear(bool b) override { smooth = b, fprintf(stderr, "host: bilinear %d\n", b); }
    int layout() override { return current; }
    void set_layout(int l) override { current = l, fprintf(stderr, "host: layout %d\n", l); }
    void play_sound(const std::string &file, float v) override { fprintf(stderr, "host: sound %s\n", file.c_str()); }
    void log(const char *line) override { fprintf(stderr, "%s\n", line); }
};

int main(int argc, char **argv) {
    if (argc < 5) {
        fprintf(stderr, "vcmenu_preview <pack folder> <language> <tv|drc> <frames> [<frame>:<button> ...]\n");
        return 2;
    }
    PcHost host;
    host.dir = argv[1];
    vcmenu::Scene scene(host);
    const std::string lang = argv[2];
    if (!scene.load(host.read("data.lua"), lang, lang == "nl" ? 8 : 1)) {
        fprintf(stderr, "%s\n", scene.error().c_str());
        return 1;
    }
    const bool drc = std::string(argv[3]) == "drc";
    const int frames = atoi(argv[4]);
    struct Press {
        int frame;
        uint32_t button;
        bool touch;
        float x, y;
    };
    std::vector<Press> presses;
    static const struct {
        const char *name;
        uint32_t bit;
    } names[] = {{"a", vcmenu::Input::A}, {"b", vcmenu::Input::B}, {"x", vcmenu::Input::X}, {"y", vcmenu::Input::Y}, {"up", vcmenu::Input::UP},
                 {"down", vcmenu::Input::DOWN}, {"left", vcmenu::Input::LEFT}, {"right", vcmenu::Input::RIGHT}, {"l", vcmenu::Input::L},
                 {"r", vcmenu::Input::R}, {"zl", vcmenu::Input::ZL}, {"zr", vcmenu::Input::ZR}, {"plus", vcmenu::Input::PLUS},
                 {"minus", vcmenu::Input::MINUS}};
    for (int i = 5; i < argc; i++) {
        Press p{atoi(argv[i]), 0, false, 0, 0};
        const char *what = strchr(argv[i], ':');
        if (!what) continue;
        what++;
        if (!strncmp(what, "touch:", 6)) {
            p.touch = true;
            sscanf(what + 6, "%f:%f", &p.x, &p.y);
        }
        for (auto &n : names)
            if (!strcmp(what, n.name)) p.button = n.bit;
        presses.push_back(p);
    }
    for (int f = 0; f < frames; f++) {
        vcmenu::Input in;
        for (auto &p : presses)
            if (f >= p.frame && f < p.frame + 4) {
                in.buttons |= p.button;
                if (p.touch) in.touch = true, in.tx = p.x, in.ty = p.y;
            }
        scene.update(1.0f / 60, in);
    }
    const float w = drc ? 854 : 1280, h = drc ? 480 : 720;
    const float none[4] = {0, 0, 0, 0};
    std::vector<vcmenu::Quad> quads;
    scene.draw(drc, w, h, none, none, quads);
    printf("size %g %g\n", w, h);
    for (size_t i = 0; i < scene.textures.size(); i++)
        printf("texture %zu %s %u %u %u\n", i, scene.textures[i].file.c_str(), scene.textures[i].w, scene.textures[i].h, scene.textures[i].format);
    for (const auto &q : quads)
        printf("quad %d %d %g %g %g %g %g %g %g %g %g %g %g %g %d %d %u\n", q.texture, q.screen, q.x0, q.y0, q.x1, q.y1, q.u0, q.v0, q.u1, q.v1, q.r,
               q.g, q.b, q.a, q.repeat ? 1 : 0, q.linear ? 1 : 0, q.turn);
    return 0;
}
