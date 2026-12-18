// The Wii U's DS Virtual Console menu, from the player's own copy (builder/vcmenu.py packs it into content/vcmenu): a small engine that
// runs the menu as its own engine did. Its scene (nodes with sprites, sheet sprites, labels, clickables, animators, cameras and scripts),
// its animations, and its Lua scripts, unchanged, which drive it through the functions the engine gives them (vcmenu_lua.cpp). What the
// menu does to the game (a restore point, a reset, a layout, closing) goes to the Host. Only arithmetic and Lua here: vcmenu.cpp's half in
// gx2_backend.cpp draws the quads with GX2 on the console, and tools/vcmenu_preview.cpp on a PC into pictures.
//
// The world: x to the right from the middle, y up from the top edge of a 1280x720 screen (the TV camera sits at (0, -360)). A node's
// transform is [a, b, tx, c, d, ty]. A visual component's layer orders the drawing across the whole scene, the tree's order within one.
// Categories: a node draws for a camera whose mask has bit (1 << category).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

struct lua_State;

namespace vcmenu {

struct Texture {
    std::string file;  // in the pack: tex/<name>.tex
    uint32_t w = 0, h = 0, format = 0;
};

// one textured rectangle on the target, in its pixels: the texture (or a game screen) mapped onto it, times the colour
struct Quad {
    int texture = -1;  // into Scene::textures; -1: none (a game screen)
    int screen = -1;   // 0 the top screen, 1 the bottom one, drawn as the game shows it
    uint32_t turn = 0; // a game screen turned a quarter inside the rect, as screen_layouts.h's Rect::turn: 1 clockwise, 3 counter-clockwise
    float x0, y0, x1, y1;
    float u0, v0, u1, v1;
    float r, g, b, a;
    bool repeat = false;  // the texture tiles (u, v past 1)
    bool linear = true;   // filtered
};

// what the menu asks of the game, and what it reads of it
struct Host {
    virtual ~Host() = default;
    virtual std::string read(const std::string &path) = 0;  // a file of the pack, "" if none: "scripts/gui/gui.lua"
    virtual bool has_state() { return false; }             // a restore point to go back to
    virtual void state_date(int out[6]) {}                  // its year, month, day, hour, minute, second
    virtual void save_state() {}
    virtual void restore_state() {}
    virtual void reset() {}
    virtual void quit() {}  // the menu has closed itself
    virtual bool bilinear() { return true; }
    virtual void set_bilinear(bool) {}
    virtual int layout() { return 1; }  // the current one, 1-based (Scene::layouts)
    virtual void set_layout(int) {}
    virtual void play_sound(const std::string &file, float volume) {}  // a WAV of the pack, "snd/x.wav"
    virtual void stop_sounds() {}
    virtual void manual() {}  // the ZL button's: a DS game's manual in the browser there, this port's options here
    virtual void log(const char *line) {}
};

// the GamePad as the scripts read it, this frame
struct Input {
    enum : uint32_t { A = 1, B = 2, X = 4, Y = 8, UP = 16, DOWN = 32, LEFT = 64, RIGHT = 128, L = 256, R = 512, ZL = 1024, ZR = 2048,
                      PLUS = 4096, MINUS = 8192, STICK_L = 16384, STICK_R = 32768 };
    uint32_t buttons = 0;
    float lx = 0, ly = 0, rx = 0, ry = 0;  // -1 to 1, y up
    bool touch = false;
    float tx = 0, ty = 0;  // GamePad pixels, 854x480, from the top left
};

// a screen layout as the settings page offers it: the TV's and the GamePad's (screen_layouts.h), and the menu's words for it
struct Layout {
    int tv, pad;
    const char *name, *desc;  // string ids (Scene::text)
    bool pixel_perfect;
};
extern const Layout layouts[];
extern const int layout_count;
extern const int layout_groups[];  // how many layouts each group of the settings page has, in order
extern const int layout_group_count;

struct Glyph {
    float x, y, w, h, xo, yo, xa;
    int page;
};
struct Font {
    float line_height = 0, base = 0;
    std::vector<int> pages;                             // textures
    std::vector<std::pair<uint32_t, Glyph>> glyphs;     // by code point, sorted
    std::vector<std::pair<uint64_t, float>> kernings;   // (first << 32 | second), sorted
    const Glyph *find(uint32_t cp) const;
    float kern(uint32_t a, uint32_t b) const;
};

struct Key {  // one key of an animation's curve: its segment runs to the next key's time, or the animation's end
    float time;
    int interp;  // 0 constant/instant, 1 linear, 2 bezier (start, end, two control values), 3 hermite (start, end, two tangents a second)
    float v[4][4];
};
struct Track {
    std::vector<std::string> path;  // node names from the animator's node; ".." its parent
    std::string property;           // LocalPosition, LocalScale, Color, Alpha, Layer
    std::string component;          // the component type it sets on that node (sprite, sheet_sprite, label), for Color, Alpha and Layer
    int size;                       // the value's floats
    std::vector<Key> keys;
};
struct Animation {
    std::string id;
    float duration = 0;
    std::vector<Track> tracks;
    std::vector<std::pair<float, std::string>> events;
};

enum Kind { SPRITE, SHEET, LABEL, SCRIPT, ANIMATOR, CLICKABLE, CAMERA, OTHER };

struct Component {
    Kind kind = OTHER;
    std::string id;
    int node = -1;
    bool enabled = true;
    int layer = 0;
    float width = 0, height = 0;
    float color[4] = {1, 1, 1, 1};
    bool linear = true;
    // sprites and sheet sprites: the texture and the part of it, in texels
    int texture = -1;
    float sx = 0, sy = 0, sw = 0, sh = 0;
    float repeat_x = 1, repeat_y = 1;
    int sheet = -1;
    std::string resource;  // a sprite's resource id
    int screen = -1;       // a sprite VC_replaceTexture made one of the game's screens: 0 top, 1 bottom (2, 3: a restore point's, 4, 5 backgrounds)
    // labels
    int font = -1;
    std::string text_id;   // as LabelComponent_setTextFromStringId left it, or "" with text as it is
    std::string text;
    int h_anchor = 0, v_anchor = 0;  // -1 left/top, 0 centre, 1 right/bottom
    int align = 0;
    bool wrap = false;
    float wrap_width = 0;
    bool shadow = false;
    float shadow_dx = 0, shadow_dy = 0, shadow_color[4] = {0, 0, 0, 1};
    float grad_top[4] = {1, 1, 1, 1}, grad_bottom[4] = {1, 1, 1, 1};
    // scripts: their class, their properties (name, link type, link id or value), and their table (a Lua registry reference)
    std::string script;
    struct Prop {
        std::string name, type, value;
        bool boolean = false;
        double number = 0;
    };
    std::vector<Prop> props;
    int ref = -2;  // -2 none yet
    bool started = false;
    // animators
    int anim = -1;
    float time = 0, speed = 1;
    bool looped = false, playing = false, dirty = false;
    std::string listener;  // an animator's event listener, a clickable's click listener: a script component's id
    // clickables
    float cx = 0, cy = 0;  // the box's centre from the node
    // cameras
    uint32_t mask = 0;
    float ref_w = 0, ref_h = 0;
};

struct Node {
    std::string id, name;
    bool enabled = true, alive = true;
    int category = 0;
    float x = 0, y = 0, scale_x = 1, scale_y = 1, rotation = 0;  // rotation in radians
    int parent = -1;
    std::vector<int> children, comps;
    float world[6];  // set by look()
    bool on = false;  // it and its parents enabled, and in the world (look())
};

class Scene {
public:
    explicit Scene(Host &host) : host(host) {}
    ~Scene();
    // data: data.lua's text. language: a strings folder's name (nl, eur_en, ...), with strings/strings.json where it lacks one. false, and
    // why in error(), if it isn't a pack this understands, or its scripts fail as they start.
    bool load(const std::string &data, const std::string &language, int platform_language);
    const std::string &error() const { return why; }
    // one frame: the scripts see this input, then the animations move on
    void update(float dt, const Input &in);
    // The quads the TV's camera (drc false) or the GamePad's sees on a target w x h: what its screen shows, scaled to the target. top, bottom:
    // where the game's screens go on that target behind the menu (x, y, w, h; w 0 where it shows none).
    void draw(bool drc, float w, float h, const float top[4], const float bottom[4], std::vector<Quad> &out);

    std::vector<Texture> textures;
    std::vector<Node> nodes;
    std::vector<Component> comps;
    std::vector<Font> fonts;
    std::vector<Animation> anims;
    int root = -1;  // the world's root node
    int tv = -1, drc = -1;  // the cameras' components

    std::string text(const std::string &id) const;  // a string by its id, its variables filled in; the id itself if there's none
    void set_variable(const std::string &name, const std::string &value);
    int node_path(int from, const std::vector<std::string> &path) const;
    int child(int node, const std::string &name) const;
    int component_by_id(const std::string &id) const;
    int resource(const std::string &id, const char *type) const;  // a resource's index of that kind: texture, font, sheet, scene, sound
    int instantiate(const std::string &scene_path);                // its root node, not yet in the world
    void attach(int parent, int node);                             // and the scripts under it start, once it's in the world
    void detach(int node);
    void destroy(int node);
    bool in_world(int node) const;
    void look();                                                    // nodes' world transforms and what's on
    void label_size(const Component &c, float &w, float &h) const;  // a label's text, in world units
    void apply(Component &animator);                                // an animator's tracks at its time
    void log(const char *fmt, ...) const;

    Host &host;
    lua_State *lua = nullptr;
    Input in, prev;
    uint32_t ignored = 0;   // buttons Input_freeze held back: they count as up until released
    bool ignore_touch = false;
    std::vector<std::pair<std::string, int>> replaced;  // VC_replaceTexture: a texture resource's id -> the game's screen it shows
    int node_by_id(const std::string &id) const;
    bool node_on(int node) const;  // it and its parents enabled, and in the world, now
    int lua_errors = 0;

    struct Sheet {
        std::string id;
        int texture;
        std::vector<std::pair<std::string, std::vector<float>>> slices;
    };
    std::vector<Sheet> sheets;
    std::vector<std::pair<std::string, std::string>> resources;  // id -> "type path"
    std::vector<std::pair<std::string, int>> texture_ids, font_ids, anim_ids, sound_ids;
    std::vector<std::string> sounds;  // pack files, by sound index

private:
    std::string why;
    std::vector<std::pair<std::string, std::string>> strings;  // sorted by id
    std::vector<std::pair<std::string, std::string>> variables;
    int read_node(int parent, std::vector<int> &made);
    void start_scripts(int node);
    void call(int comp, const char *method, float dt = 0);
    void label(const Component &c, const float *wm, float sx, float sy, float ox, float oy, std::vector<Quad> &out) const;
    void lines(const Component &c, std::vector<std::pair<std::string, float>> &out, float &widest) const;
    friend struct Binding;
};

uint32_t next_code_point(const char *&s);  // UTF-8
void register_functions(Scene &scene);    // vcmenu_lua.cpp: the engine's functions, for the scripts
void push_table(Scene &scene, int comp);  // a script component's table on the Lua stack (vcmenu_lua.cpp), made with its properties if new

}  // namespace vcmenu
