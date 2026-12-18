// The DS Virtual Console menu's engine: see vcmenu_scene.h. Its scene, animations and drawing here; what the scripts call in vcmenu_lua.cpp.
#include <climits>  // before Lua's headers (lua_all.cpp says why)

#include "vcmenu_scene.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>

#include "../../third_party/lua/lauxlib.h"
#include "../../third_party/lua/lua.h"
#include "../../third_party/lua/lualib.h"
#include "screen_layouts.h"

namespace vcmenu {

// The layouts the settings page offers, a group at a time: one layout a group, but for the book, whose group pairs the right-handed one with
// the left-handed one, as a DS's do (the page's switch-hand button). Their words are this port's own (Scene::text has them in English and Dutch); the menu's own describe a DS's screens.
const Layout layouts[] = {
    {0, 0, "TDU_LAYOUT_1_NAME", "TDU_LAYOUT_1_DESC", true},
    {6, 0, "TDU_LAYOUT_2_NAME", "TDU_LAYOUT_2_DESC", false},
    {1, 0, "TDU_LAYOUT_3_NAME", "TDU_LAYOUT_3_DESC", false},
    {2, 0, "TDU_LAYOUT_4_NAME", "TDU_LAYOUT_4_DESC", false},
    {3, 0, "TDU_LAYOUT_5_NAME", "TDU_LAYOUT_5_DESC", false},
    {5, 0, "TDU_LAYOUT_6_NAME", "TDU_LAYOUT_6_DESC", false},
    {4, 1, "TDU_LAYOUT_7_NAME", "TDU_LAYOUT_7_DESC", false},
    {2, 2, "TDU_LAYOUT_8_NAME", "TDU_LAYOUT_8_DESC", false},
    {1, 3, "TDU_LAYOUT_9_NAME", "TDU_LAYOUT_9_DESC", false},
    {0, 9, "TDU_LAYOUT_10_NAME", "TDU_LAYOUT_10_DESC", false},
    {3, 5, "TDU_LAYOUT_11_NAME", "TDU_LAYOUT_11_DESC", false},
    {5, 8, "TDU_LAYOUT_12_NAME", "TDU_LAYOUT_12_DESC", false},
    {7, 6, "TDU_LAYOUT_13_NAME", "TDU_LAYOUT_13_DESC", false},
    {8, 7, "TDU_LAYOUT_14_NAME", "TDU_LAYOUT_14_DESC", false},
};
const int layout_count = sizeof layouts / sizeof layouts[0];
const int layout_groups[] = {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2};
const int layout_group_count = sizeof layout_groups / sizeof layout_groups[0];

namespace {
// this port's words, for what the menu's own don't say: English, then Dutch
struct Own {
    const char *id, *en, *nl;
};
const Own k_own[] = {
    {"VCM_MANUAL_BUTTON_LABEL", "Options", "Opties"},  // the ZL button opens this port's options (Host::manual), not a manual
    {"TDU_LAYOUT_1_NAME", "Top Screen on the TV", "Bovenscherm op de tv"},
    {"TDU_LAYOUT_1_DESC", "The top screen fills the TV's height. The touch screen is on the GamePad, at twice its size.",
     "Het bovenscherm vult de hoogte van de tv. Het aanraakscherm staat op de GamePad, twee keer zo groot."},
    {"TDU_LAYOUT_2_NAME", "Top Screen, Stretched", "Bovenscherm, uitgerekt"},
    {"TDU_LAYOUT_2_DESC", "The top screen stretched to fill the whole TV. The touch screen is on the GamePad.",
     "Het bovenscherm uitgerekt over de hele tv. Het aanraakscherm staat op de GamePad."},
    {"TDU_LAYOUT_3_NAME", "Side by Side", "Naast elkaar"},
    {"TDU_LAYOUT_3_DESC", "Both screens side by side on the TV. The touch screen is on the GamePad too.",
     "Beide schermen naast elkaar op de tv. Het aanraakscherm staat ook op de GamePad."},
    {"TDU_LAYOUT_4_NAME", "Stacked", "Onder elkaar"},
    {"TDU_LAYOUT_4_DESC", "The top screen above the bottom one on the TV, as on a 3DS. The touch screen is on the GamePad too.",
     "Het bovenscherm boven het onderscherm op de tv, zoals op een 3DS. Het aanraakscherm staat ook op de GamePad."},
    {"TDU_LAYOUT_5_NAME", "Large Top Screen", "Groot bovenscherm"},
    {"TDU_LAYOUT_5_DESC", "The top screen large on the TV, the bottom one small beside it. The touch screen is on the GamePad too.",
     "Het bovenscherm groot op de tv, het onderscherm klein ernaast. Het aanraakscherm staat ook op de GamePad."},
    {"TDU_LAYOUT_6_NAME", "Large Bottom Screen", "Groot onderscherm"},
    {"TDU_LAYOUT_6_DESC", "The bottom screen large on the TV, the top one small beside it. The touch screen is on the GamePad too.",
     "Het onderscherm groot op de tv, het bovenscherm klein ernaast. Het aanraakscherm staat ook op de GamePad."},
    {"TDU_LAYOUT_7_NAME", "Swapped", "Omgewisseld"},
    {"TDU_LAYOUT_7_DESC", "The bottom screen on the TV, the top screen on the GamePad. Touch is off.",
     "Het onderscherm op de tv, het bovenscherm op de GamePad. Aanraken werkt dan niet."},
    {"TDU_LAYOUT_8_NAME", "Both on the GamePad", "Beide op de GamePad"},
    {"TDU_LAYOUT_8_DESC", "Both screens on the GamePad at a 3DS's own size, for play without the TV.",
     "Beide schermen op de GamePad, op de grootte van een 3DS, om zonder tv te spelen."},
    {"TDU_LAYOUT_9_NAME", "Side by Side Everywhere", "Overal naast elkaar"},
    {"TDU_LAYOUT_9_DESC", "Both screens side by side, on the TV and on the GamePad.",
     "Beide schermen naast elkaar, op de tv en op de GamePad."},
    {"TDU_LAYOUT_10_NAME", "Large Touch Screen", "Groot aanraakscherm"},
    {"TDU_LAYOUT_10_DESC", "The top screen on the TV. The touch screen stretched to fill the GamePad; touches land where you tap.",
     "Het bovenscherm op de tv. Het aanraakscherm uitgerekt over de hele GamePad; aanraken komt aan waar je tikt."},
    {"TDU_LAYOUT_11_NAME", "Large Top Screen Everywhere", "Overal groot bovenscherm"},
    {"TDU_LAYOUT_11_DESC", "The top screen large and the bottom one small beside it, on the TV and on the GamePad.",
     "Het bovenscherm groot en het onderscherm klein ernaast, op de tv en op de GamePad."},
    {"TDU_LAYOUT_12_NAME", "Large Bottom Screen Everywhere", "Overal groot onderscherm"},
    {"TDU_LAYOUT_12_DESC", "The bottom screen large and the top one small beside it, on the TV and on the GamePad.",
     "Het onderscherm groot en het bovenscherm klein ernaast, op de tv en op de GamePad."},
    {"TDU_LAYOUT_13_NAME", "Book", "Boek"},
    {"TDU_LAYOUT_13_DESC", "Both screens turned, for games held like a book, such as Brain Age. The touch screen is on the right.",
     "Beide schermen gedraaid, voor spellen die je als een boek vasthoudt, zoals Brain Age. Het aanraakscherm staat rechts."},
    {"TDU_LAYOUT_14_NAME", "Book", "Boek"},
    {"TDU_LAYOUT_14_DESC", "Both screens turned, for games held like a book, such as Brain Age. The touch screen is on the left.",
     "Beide schermen gedraaid, voor spellen die je als een boek vasthoudt, zoals Brain Age. Het aanraakscherm staat links."},
};
bool dutch;

// ---- reading data.lua's tables: the value of `key` in the table on the top of the stack, left on the stack by get(), popped by the rest
bool get(lua_State *L, const char *key) {
    if (!lua_istable(L, -1)) {
        lua_pushnil(L);
        return false;
    }
    lua_getfield(L, -1, key);
    return !lua_isnil(L, -1);
}
double num(lua_State *L, const char *key, double def = 0) {
    get(L, key);
    const double v = lua_isnumber(L, -1) ? lua_tonumber(L, -1) : def;
    lua_pop(L, 1);
    return v;
}
bool flag(lua_State *L, const char *key, bool def) {
    get(L, key);
    const bool v = lua_isboolean(L, -1) ? lua_toboolean(L, -1) != 0 : def;
    lua_pop(L, 1);
    return v;
}
std::string str(lua_State *L, const char *key) {
    get(L, key);
    size_t n = 0;
    const char *s = lua_type(L, -1) == LUA_TSTRING ? lua_tolstring(L, -1, &n) : nullptr;
    std::string v = s ? std::string(s, n) : std::string();
    lua_pop(L, 1);
    return v;
}
void nums(lua_State *L, const char *key, float *out, int n) {
    if (get(L, key) && lua_istable(L, -1))
        for (int i = 0; i < n; i++) {
            lua_rawgeti(L, -1, i + 1);
            if (lua_isnumber(L, -1)) out[i] = (float)lua_tonumber(L, -1);
            lua_pop(L, 1);
        }
    lua_pop(L, 1);
}
int anchor(const std::string &s) { return s == "Left" || s == "Top" ? -1 : s == "Right" || s == "Bottom" ? 1 : 0; }
// a value of n floats from the table (or number) on the top of the stack
void value(lua_State *L, float *out, int n) {
    if (lua_isnumber(L, -1)) {
        out[0] = (float)lua_tonumber(L, -1);
        return;
    }
    if (!lua_istable(L, -1)) return;
    for (int i = 0; i < n; i++) {
        lua_rawgeti(L, -1, i + 1);
        if (lua_isnumber(L, -1)) out[i] = (float)lua_tonumber(L, -1);
        lua_pop(L, 1);
    }
}
void mul(const float *a, const float *b, float *out) {  // out = a then b: a's frame holds b
    out[0] = a[0] * b[0] + a[1] * b[3];
    out[1] = a[0] * b[1] + a[1] * b[4];
    out[2] = a[0] * b[2] + a[1] * b[5] + a[2];
    out[3] = a[3] * b[0] + a[4] * b[3];
    out[4] = a[3] * b[1] + a[4] * b[4];
    out[5] = a[3] * b[2] + a[4] * b[5] + a[5];
}
}  // namespace

uint32_t next_code_point(const char *&s) {
    const unsigned char c = (unsigned char)*s++;
    if (c < 0x80) return c;
    int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    uint32_t cp = c & (0x3F >> more);
    while (more-- > 0 && ((unsigned char)*s & 0xC0) == 0x80) cp = cp << 6 | ((unsigned char)*s++ & 0x3F);
    return cp;
}

const Glyph *Font::find(uint32_t cp) const {
    auto it = std::lower_bound(glyphs.begin(), glyphs.end(), cp, [](const auto &g, uint32_t c) { return g.first < c; });
    return it != glyphs.end() && it->first == cp ? &it->second : nullptr;
}
float Font::kern(uint32_t a, uint32_t b) const {
    const uint64_t k = (uint64_t)a << 32 | b;
    auto it = std::lower_bound(kernings.begin(), kernings.end(), k, [](const auto &p, uint64_t v) { return p.first < v; });
    return it != kernings.end() && it->first == k ? it->second : 0;
}

Scene::~Scene() {
    if (lua) lua_close(lua);
}

void Scene::log(const char *fmt, ...) const {
    char line[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    host.log(line);
}

// ---------------------------------------------------------------- strings

void Scene::set_variable(const std::string &name, const std::string &v) {
    for (auto &p : variables)
        if (p.first == name) return void(p.second = v);
    variables.emplace_back(name, v);
}

std::string Scene::text(const std::string &id) const {
    for (const Own &o : k_own)
        if (id == o.id) return dutch ? o.nl : o.en;
    auto it = std::lower_bound(strings.begin(), strings.end(), id, [](const auto &p, const std::string &k) { return p.first < k; });
    if (it == strings.end() || it->first != id) return id;
    // a string with variables (dates, the buttons' glyphs) is stored as its parts: \x01name\x02format\x01 marks a variable
    const std::string &s = it->second;
    if (s.find('\x01') == std::string::npos) return s;
    std::string out;
    for (size_t i = 0; i < s.size();) {
        if (s[i] != '\x01') {
            out += s[i++];
            continue;
        }
        const size_t sep = s.find('\x02', i), end = s.find('\x01', i + 1);
        if (sep == std::string::npos || end == std::string::npos) break;
        const std::string name = s.substr(i + 1, sep - i - 1), format = s.substr(sep + 1, end - sep - 1);
        std::string v;
        for (auto &p : variables)
            if (p.first == name) v = p.second;
        if (format.find('d') != std::string::npos) {
            char b[32];
            snprintf(b, sizeof b, format.c_str(), atoi(v.c_str()));
            out += b;
        } else {
            out += v;
        }
        i = end + 1;
    }
    return out;
}

// ---------------------------------------------------------------- the scene

int Scene::resource(const std::string &id, const char *type) const {
    const auto *list = !strcmp(type, "texture") ? &texture_ids : !strcmp(type, "font") ? &font_ids : !strcmp(type, "anim") ? &anim_ids
                       : !strcmp(type, "sound") ? &sound_ids : nullptr;
    if (list) {
        for (auto &p : *list)
            if (p.first == id) return p.second;
        return -1;
    }
    if (!strcmp(type, "sheet")) {
        for (size_t i = 0; i < sheets.size(); i++)
            if (sheets[i].id == id) return (int)i;
        return -1;
    }
    for (size_t i = 0; i < resources.size(); i++)  // scenes and the rest: their index in resources
        if (resources[i].first == id && !strncmp(resources[i].second.c_str(), type, strlen(type))) return (int)i;
    return -1;
}

int Scene::child(int node, const std::string &name) const {
    if (node < 0) return -1;
    for (int c : nodes[node].children)
        if (nodes[c].alive && nodes[c].name == name) return c;
    return -1;
}

int Scene::node_path(int from, const std::vector<std::string> &path) const {
    int at = from;
    for (const auto &p : path) {
        if (at < 0) return -1;
        at = p == ".." ? nodes[at].parent : child(at, p);
    }
    return at;
}

int Scene::component_by_id(const std::string &id) const {
    for (size_t i = comps.size(); i-- > 0;)  // the newest first: a prefab made again has the same ids, and its newest copy is the one meant
        if (comps[i].id == id && nodes[comps[i].node].alive) return (int)i;
    return -1;
}

int Scene::node_by_id(const std::string &id) const {
    for (size_t i = nodes.size(); i-- > 0;)
        if (nodes[i].id == id && nodes[i].alive) return (int)i;
    return -1;
}

bool Scene::node_on(int node) const {
    for (; node >= 0; node = nodes[node].parent) {
        if (!nodes[node].alive || !nodes[node].enabled) return false;
        if (node == root) return true;
    }
    return false;
}

bool Scene::in_world(int node) const {
    while (node >= 0 && node != root) node = nodes[node].parent;
    return node == root && root >= 0;
}

// the node on top of the stack and its children, into nodes; its index. made: every component made, for linking scripts afterwards
int Scene::read_node(int parent, std::vector<int> &made) {
    lua_State *L = lua;
    const int index = (int)nodes.size();
    nodes.emplace_back();
    {
        Node &n = nodes.back();
        n.id = str(L, "id");
        n.name = str(L, "name");
        n.enabled = flag(L, "enabled", true);
        n.category = (int)num(L, "category");
        float m[6] = {1, 0, 0, 0, 1, 0};
        nums(L, "transform", m, 6);
        n.x = m[2], n.y = m[5];
        n.scale_x = std::sqrt(m[0] * m[0] + m[3] * m[3]);
        n.scale_y = std::sqrt(m[1] * m[1] + m[4] * m[4]);
        n.rotation = std::atan2(m[3], m[0]);
        n.parent = parent;
    }
    if (get(L, "components") && lua_istable(L, -1)) {
        const int count = (int)lua_rawlen(L, -1);
        for (int i = 1; i <= count; i++) {
            lua_rawgeti(L, -1, i);
            Component c;
            c.node = index;
            const std::string type = str(L, "type");
            c.id = str(L, "id");
            c.enabled = flag(L, "enabled", true);
            c.layer = (int)num(L, "layer");
            c.width = (float)num(L, "width");
            c.height = (float)num(L, "height");
            nums(L, "color", c.color, 4);
            c.linear = num(L, "magFilterMode", 1) != 0;
            if (type == "sprite") {
                c.kind = SPRITE;
                c.resource = str(L, "resourceId");
                c.repeat_x = (float)num(L, "repeatX", 1);
                c.repeat_y = (float)num(L, "repeatY", 1);
                c.texture = resource(c.resource, "texture");
                for (auto &r : replaced)
                    if (r.first == c.resource) c.screen = r.second;
                if (c.texture >= 0) c.sw = (float)textures[c.texture].w, c.sh = (float)textures[c.texture].h;
            } else if (type == "sheet_sprite") {
                c.kind = SHEET;
                c.sheet = resource(str(L, "spriteSheet"), "sheet");
                const std::string frame = str(L, "frame");
                if (c.sheet >= 0) {
                    c.texture = sheets[c.sheet].texture;
                    for (auto &f : sheets[c.sheet].slices)
                        if (f.first == frame && f.second.size() == 4) c.sx = f.second[0], c.sy = f.second[1], c.sw = f.second[2], c.sh = f.second[3];
                }
            } else if (type == "label") {
                c.kind = LABEL;
                c.font = resource(str(L, "fontResource"), "font");
                const std::string t = str(L, "text");
                if (!t.empty() && t[0] == '@') c.text_id = t.substr(1);
                else c.text = t;
                c.h_anchor = anchor(str(L, "horizontalAnchor"));
                c.v_anchor = anchor(str(L, "verticalAnchor"));
                c.align = anchor(str(L, "alignment"));
                c.wrap = flag(L, "wordWrap", false);
                c.wrap_width = (float)num(L, "wrapWidth");
                c.shadow = flag(L, "has_shadow", false);
                c.shadow_dx = (float)num(L, "shadowoffsetx");
                c.shadow_dy = (float)num(L, "shadowoffsety");
                nums(L, "shadowcolor", c.shadow_color, 4);
                nums(L, "gradientcolortop", c.grad_top, 4);
                nums(L, "gradientcolorbottom", c.grad_bottom, 4);
            } else if (type == "script") {
                c.kind = SCRIPT;
                c.script = str(L, "scriptType");
                if (get(L, "properties") && lua_istable(L, -1)) {
                    lua_pushnil(L);
                    while (lua_next(L, -2)) {
                        Component::Prop p;
                        p.name = lua_type(L, -2) == LUA_TSTRING ? lua_tostring(L, -2) : "";
                        if (lua_istable(L, -1)) {
                            p.type = str(L, "linkType");
                            p.value = str(L, "linkId");
                        } else if (lua_isboolean(L, -1)) {
                            p.type = "bool", p.boolean = lua_toboolean(L, -1) != 0;
                        } else if (lua_isnumber(L, -1)) {
                            p.type = "number", p.number = lua_tonumber(L, -1);
                        } else if (lua_type(L, -1) == LUA_TSTRING) {
                            p.type = "string", p.value = lua_tostring(L, -1);
                        }
                        if (!p.name.empty()) c.props.push_back(p);
                        lua_pop(L, 1);
                    }
                }
                lua_pop(L, 1);
            } else if (type == "animator") {
                c.kind = ANIMATOR;
                c.anim = resource(str(L, "animation"), "anim");
                c.looped = flag(L, "looped", false);
                c.speed = (float)num(L, "speed", 1);
                c.time = 0;  // ("time" in the scene is in another unit, and the scripts set it)
                c.listener = str(L, "listener");
                c.playing = c.enabled;  // an enabled animator plays from the start, as a looping light does
            } else if (type == "clickable") {
                c.kind = CLICKABLE;
                c.listener = str(L, "clickCallbackComponent");
                float centre[2] = {0, 0};
                nums(L, "center", centre, 2);
                c.cx = centre[0], c.cy = centre[1];
                if (get(L, "shape")) {
                    c.width = (float)num(L, "width");
                    c.height = (float)num(L, "height");
                }
                lua_pop(L, 1);
            } else if (type == "camera") {
                c.kind = CAMERA;
                c.mask = (uint32_t)num(L, "categoryMask");
                const bool bottom = str(L, "targetScreen") == "Bottom";
                c.ref_w = bottom ? 854.0f : 1280.0f;
                c.ref_h = bottom ? 480.0f : 720.0f;
            }
            const int ci = (int)comps.size();
            comps.push_back(std::move(c));
            nodes[index].comps.push_back(ci);
            made.push_back(ci);
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);
    if (get(L, "children") && lua_istable(L, -1)) {
        const int count = (int)lua_rawlen(L, -1);
        for (int i = 1; i <= count; i++) {
            lua_rawgeti(L, -1, i);
            const int c = read_node(index, made);
            nodes[index].children.push_back(c);
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);
    return index;
}

// a scene file's nodes, made anew: its root, with no parent
int Scene::instantiate(const std::string &path) {
    lua_State *L = lua;
    lua_getglobal(L, "VCMENU_DATA");
    get(L, "files");
    std::vector<int> made;
    int made_root = -1;
    if (get(L, path.c_str()) && get(L, "rootWorldNode")) made_root = read_node(-1, made);
    lua_pop(L, 4);
    // the cameras of the default scene
    for (int ci : made) {
        if (comps[ci].kind != CAMERA) continue;
        if (comps[ci].ref_w > 1000) tv = ci;
        else drc = ci;
    }
    // the scripts' tables, now that every component they may link to exists
    for (int ci : made)
        if (comps[ci].kind == SCRIPT) push_table(*this, ci), lua_pop(L, 1);
    return made_root;
}

void Scene::attach(int parent, int node) {
    if (node < 0 || parent < 0) return;
    detach(node);
    nodes[node].parent = parent;
    nodes[parent].children.push_back(node);
    if (in_world(node)) start_scripts(node);
}

void Scene::detach(int node) {
    const int p = nodes[node].parent;
    if (p < 0) return;
    auto &ch = nodes[p].children;
    ch.erase(std::remove(ch.begin(), ch.end(), node), ch.end());
    nodes[node].parent = -1;
}

void Scene::destroy(int node) {
    if (node < 0 || !nodes[node].alive) return;
    for (int c : std::vector<int>(nodes[node].children)) destroy(c);
    // (copies: a script's call may make nodes and components, and the vectors move)
    for (int ci : std::vector<int>(nodes[node].comps))
        if (comps[ci].kind == SCRIPT && comps[ci].started) call(ci, "stop");
    detach(node);
    nodes[node].alive = false;
}

// the scripts under a node that hasn't started them: children before their parents, as a parent's start may use what its children's set up
void Scene::start_scripts(int node) {
    for (int c : std::vector<int>(nodes[node].children)) start_scripts(c);
    for (int ci : std::vector<int>(nodes[node].comps))  // (a copy: a start may make nodes, and nodes move)
        if (comps[ci].kind == SCRIPT && !comps[ci].started) {
            comps[ci].started = true;
            call(ci, "start");
        }
}

void Scene::call(int comp, const char *method, float dt) {
    lua_State *L = lua;
    push_table(*this, comp);
    lua_getfield(L, -1, method);
    if (!lua_isfunction(L, -1)) {
        lua_pop(L, 2);
        return;
    }
    lua_pushvalue(L, -2);
    int args = 1;
    if (!strcmp(method, "update")) lua_pushnumber(L, dt), args++;
    if (lua_pcall(L, args, 0, 0) != LUA_OK) {
        if (lua_errors++ < 20) log("[vcmenu] %s:%s: %s", comps[comp].script.c_str(), method, lua_tostring(L, -1));
        lua_pop(L, 1);
    }
    lua_pop(L, 1);
}

bool Scene::load(const std::string &data, const std::string &language, int platform_language) {
    dutch = language == "nl";
    lua = luaL_newstate();
    if (!lua) return why = "no memory for Lua", false;
    lua_State *L = lua;
    const struct {
        const char *name;
        lua_CFunction open;
    } libs[] = {{LUA_GNAME, luaopen_base}, {LUA_COLIBNAME, luaopen_coroutine}, {LUA_TABLIBNAME, luaopen_table}, {LUA_STRLIBNAME, luaopen_string},
                {LUA_MATHLIBNAME, luaopen_math}, {LUA_UTF8LIBNAME, luaopen_utf8}};
    for (const auto &lib : libs) {
        luaL_requiref(L, lib.name, lib.open, 1);
        lua_pop(L, 1);
    }
    if (luaL_loadbuffer(L, data.data(), data.size(), "=data.lua") != LUA_OK || lua_pcall(L, 0, 1, 0) != LUA_OK)
        return why = std::string("data.lua: ") + (lua_tostring(L, -1) ? lua_tostring(L, -1) : "?"), false;
    if (!lua_istable(L, -1) || num(L, "version") != 1) return why = "a pack of another version", false;
    lua_setglobal(L, "VCMENU_DATA");
    lua_getglobal(L, "VCMENU_DATA");

    // The pictures in the order of their paths: a Lua table's own order changes from one Lua to the next, and the console keeps the
    // textures it made at the menu's first opening by these indices for every opening after (a second opening drew with the wrong ones)
    std::vector<std::pair<std::string, int>> by_path;
    std::vector<std::pair<std::string, Texture>> listed;
    if (get(L, "textures") && lua_istable(L, -1)) {
        lua_pushnil(L);
        while (lua_next(L, -2)) {
            Texture t;
            t.file = str(L, "file");
            t.w = (uint32_t)num(L, "w");
            t.h = (uint32_t)num(L, "h");
            t.format = (uint32_t)num(L, "format");
            listed.emplace_back(lua_tostring(L, -2), t);
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);
    std::sort(listed.begin(), listed.end(), [](const auto &x, const auto &y) { return x.first < y.first; });
    for (auto &l : listed) {
        by_path.emplace_back(l.first, (int)textures.size());
        textures.push_back(l.second);
    }
    auto texture_at = [&](std::string path) {
        for (auto &c : path) c = (char)tolower((unsigned char)c);
        for (auto &p : by_path) {
            std::string lower = p.first;
            for (auto &c : lower) c = (char)tolower((unsigned char)c);
            if (lower == path) return p.second;
        }
        return -1;
    };
    std::vector<std::pair<std::string, std::string>> sound_files;
    if (get(L, "sounds") && lua_istable(L, -1)) {
        lua_pushnil(L);
        while (lua_next(L, -2)) {
            sound_files.emplace_back(lua_tostring(L, -2), lua_tostring(L, -1) ? lua_tostring(L, -1) : "");
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);

    if (!get(L, "files") || !lua_istable(L, -1)) return why = "no files", false;
    // the strings: this language's, then the default file's for what it lacks; one with variables as its parts (see text())
    for (const std::string &file : {"/strings/" + language + "/strings.json", std::string("/strings/strings.json")}) {
        const size_t had = strings.size();
        auto known = [&](const char *k) {
            return std::binary_search(strings.begin(), strings.begin() + had, std::make_pair(std::string(k), std::string()),
                                      [](const auto &a, const auto &b) { return a.first < b.first; });
        };
        if (get(L, file.c_str())) {
            if (get(L, "exploded_strings") && lua_istable(L, -1)) {
                lua_pushnil(L);
                while (lua_next(L, -2)) {
                    const char *k = lua_type(L, -2) == LUA_TSTRING ? lua_tostring(L, -2) : nullptr;
                    if (k && !known(k) && lua_istable(L, -1)) {
                        std::string s;
                        const int parts = (int)lua_rawlen(L, -1);
                        for (int i = 1; i <= parts; i++) {
                            lua_rawgeti(L, -1, i);
                            if (str(L, "type") == "variable") s += "\x01" + str(L, "name") + "\x02" + str(L, "format") + "\x01";
                            else s += str(L, "value");
                            lua_pop(L, 1);
                        }
                        strings.emplace_back(k, s);
                    }
                    lua_pop(L, 1);
                }
            }
            lua_pop(L, 1);
            std::sort(strings.begin() + had, strings.end());
            const size_t exploded = strings.size();
            if (get(L, "strings") && lua_istable(L, -1)) {
                lua_pushnil(L);
                while (lua_next(L, -2)) {
                    const char *k = lua_type(L, -2) == LUA_TSTRING ? lua_tostring(L, -2) : nullptr, *v = lua_tostring(L, -1);
                    if (k && v && !known(k) &&
                        !std::binary_search(strings.begin() + had, strings.begin() + exploded, std::make_pair(std::string(k), std::string()),
                                            [](const auto &a, const auto &b) { return a.first < b.first; }))
                        strings.emplace_back(k, v);
                    lua_pop(L, 1);
                }
            }
            lua_pop(L, 1);
        }
        lua_pop(L, 1);
        std::sort(strings.begin(), strings.end());
    }
    // resources: textures, sheets, fonts, animations, scenes, sounds
    if (get(L, "/dependencies.json") && get(L, "resources") && lua_istable(L, -1)) {
        const int count = (int)lua_rawlen(L, -1);
        for (int i = 1; i <= count; i++) {
            lua_rawgeti(L, -1, i);
            const std::string id = str(L, "id"), type = str(L, "type"), path = str(L, "path");
            lua_pop(L, 1);
            resources.emplace_back(id, type + " " + path);
            if (type == "texture") {
                const int t = texture_at(path);
                if (t >= 0) texture_ids.emplace_back(id, t);
            } else if (type == "sound") {
                const std::string name = path.substr(path.rfind('/') + 1);
                for (auto &s : sound_files)
                    if (s.first.size() >= name.size() && s.first.compare(s.first.size() - name.size(), name.size(), name) == 0) {
                        sound_ids.emplace_back(id, (int)sounds.size());
                        sounds.push_back(s.second);
                    }
            } else if (type == "sprite_sheet" || type == "font" || type == "scene_animation") {
                lua_pushvalue(L, -3);  // files
                if (get(L, path.c_str()) && type == "sprite_sheet") {
                    Sheet s;
                    s.id = id;
                    s.texture = texture_at(path.substr(0, path.rfind('.')) + ".png");
                    if (get(L, "slices") && lua_istable(L, -1)) {
                        lua_pushnil(L);
                        while (lua_next(L, -2)) {
                            std::vector<float> r(4);
                            value(L, r.data(), 4);
                            s.slices.emplace_back(lua_tostring(L, -2), r);
                            lua_pop(L, 1);
                        }
                    }
                    lua_pop(L, 1);
                    if (s.texture >= 0) sheets.push_back(std::move(s));
                } else if (type == "font" && lua_istable(L, -1)) {
                    Font f;
                    get(L, "common");
                    f.line_height = (float)num(L, "lineHeight");
                    f.base = (float)num(L, "base");
                    lua_pop(L, 1);
                    const std::string dir = path.substr(0, path.rfind('/') + 1);
                    if (get(L, "pages") && lua_istable(L, -1)) {
                        const int pages = (int)lua_rawlen(L, -1);
                        for (int p = 1; p <= pages; p++) {
                            lua_rawgeti(L, -1, p);
                            f.pages.push_back(texture_at(dir + (lua_tostring(L, -1) ? lua_tostring(L, -1) : "")));
                            lua_pop(L, 1);
                        }
                    }
                    lua_pop(L, 1);
                    if (get(L, "chars") && lua_istable(L, -1)) {
                        lua_pushnil(L);
                        while (lua_next(L, -2)) {
                            Glyph g{(float)num(L, "x"), (float)num(L, "y"), (float)num(L, "w"), (float)num(L, "h"),
                                    (float)num(L, "xo"), (float)num(L, "yo"), (float)num(L, "xa"), (int)num(L, "page")};
                            f.glyphs.emplace_back((uint32_t)lua_tointeger(L, -2), g);
                            lua_pop(L, 1);
                        }
                    }
                    lua_pop(L, 1);
                    if (get(L, "kernings") && lua_istable(L, -1)) {
                        const int n = (int)lua_rawlen(L, -1);
                        for (int k = 1; k <= n; k++) {
                            lua_rawgeti(L, -1, k);
                            float v[3] = {0, 0, 0};
                            value(L, v, 3);
                            f.kernings.emplace_back((uint64_t)(uint32_t)v[0] << 32 | (uint32_t)v[1], v[2]);
                            lua_pop(L, 1);
                        }
                    }
                    lua_pop(L, 1);
                    std::sort(f.glyphs.begin(), f.glyphs.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
                    std::sort(f.kernings.begin(), f.kernings.end());
                    font_ids.emplace_back(id, (int)fonts.size());
                    fonts.push_back(std::move(f));
                } else if (type == "scene_animation" && lua_istable(L, -1)) {
                    Animation a;
                    a.id = id;
                    a.duration = (float)num(L, "duration");
                    if (get(L, "animations") && lua_istable(L, -1)) {
                        const int n = (int)lua_rawlen(L, -1);
                        for (int k = 1; k <= n; k++) {
                            lua_rawgeti(L, -1, k);
                            Track t;
                            const std::string vt = str(L, "type");
                            t.size = vt == "float4" ? 4 : vt == "float2" ? 2 : 1;
                            t.property = str(L, "propertyId");
                            t.component = str(L, "componentType");
                            if (get(L, "worldNodePath") && lua_istable(L, -1))
                                for (int p = 1; p <= (int)lua_rawlen(L, -1); p++) {
                                    lua_rawgeti(L, -1, p);
                                    t.path.push_back(lua_tostring(L, -1) ? lua_tostring(L, -1) : "");
                                    lua_pop(L, 1);
                                }
                            lua_pop(L, 1);
                            if (get(L, "keyCurves") && lua_istable(L, -1))
                                for (int q = 1; q <= (int)lua_rawlen(L, -1); q++) {
                                    lua_rawgeti(L, -1, q);
                                    Key key{};
                                    key.time = (float)num(L, "time");
                                    const std::string in = str(L, "interp");
                                    key.interp = in == "linear" ? 1 : in == "bezier" ? 2 : in == "hermite" ? 3 : 0;
                                    get(L, "value");
                                    if (key.interp == 0) {
                                        value(L, key.v[0], t.size);
                                    } else {  // a list of 2 (linear) or 4 values
                                        const int parts = lua_istable(L, -1) ? (int)lua_rawlen(L, -1) : 0;
                                        for (int part = 0; part < std::min(parts, 4); part++) {
                                            lua_rawgeti(L, -1, part + 1);
                                            value(L, key.v[part], t.size);
                                            lua_pop(L, 1);
                                        }
                                    }
                                    lua_pop(L, 1);
                                    t.keys.push_back(key);
                                    lua_pop(L, 1);
                                }
                            lua_pop(L, 1);
                            if (!t.keys.empty()) a.tracks.push_back(std::move(t));
                            lua_pop(L, 1);
                        }
                    }
                    lua_pop(L, 1);
                    if (get(L, "events") && lua_istable(L, -1))
                        for (int k = 1; k <= (int)lua_rawlen(L, -1); k++) {
                            lua_rawgeti(L, -1, k);
                            a.events.emplace_back((float)num(L, "time"), str(L, "name"));
                            lua_pop(L, 1);
                        }
                    lua_pop(L, 1);
                    anim_ids.emplace_back(id, (int)anims.size());
                    anims.push_back(std::move(a));
                }
                lua_pop(L, 2);  // the file, files
            }
        }
    }
    lua_pop(L, 3);  // resources, dependencies, files
    lua_pop(L, 1);  // the data

    // the scripts, in init.json's order, run as files: each class they define a global, as the menu's engine did
    register_functions(*this);
    lua_pushinteger(L, platform_language);
    lua_setglobal(L, "VCMENU_PLATFORM_LANGUAGE");
    std::string init_scene;
    {
        lua_getglobal(L, "VCMENU_DATA");
        get(L, "files");
        get(L, "/init.json");
        std::vector<std::string> scripts;
        if (get(L, "luaScripts") && lua_istable(L, -1))
            for (int i = 1; i <= (int)lua_rawlen(L, -1); i++) {
                lua_rawgeti(L, -1, i);
                scripts.push_back(lua_tostring(L, -1) ? lua_tostring(L, -1) : "");
                lua_pop(L, 1);
            }
        lua_pop(L, 1);
        const std::string scene_id = str(L, "defaultScene");
        lua_pop(L, 3);
        for (auto &r : resources)
            if (r.first == scene_id) init_scene = r.second.substr(r.second.find(' ') + 1);
        for (const auto &s : scripts) {
            lua_getglobal(L, "require");
            lua_pushstring(L, s[0] == '/' ? s.c_str() + 1 : s.c_str());
            if (lua_pcall(L, 1, 0, 0) != LUA_OK) return why = std::string("script ") + s + ": " + lua_tostring(L, -1), false;
        }
    }
    if (init_scene.empty()) init_scene = "/defaultscene.scene";
    // the world: the default scene's root is it
    root = instantiate(init_scene);
    if (root < 0) return why = "no scene", false;
    if (tv < 0 || drc < 0) return why = "the scene has no camera for the TV or the GamePad", false;
    start_scripts(root);
    return true;
}

// ---------------------------------------------------------------- a frame

void Scene::look() {
    // parents before children: walk from the root
    std::vector<int> stack{root};
    for (auto &n : nodes) n.on = false;
    float identity[6] = {1, 0, 0, 0, 1, 0};
    while (!stack.empty()) {
        const int i = stack.back();
        stack.pop_back();
        Node &n = nodes[i];
        const float c = std::cos(n.rotation), s = std::sin(n.rotation);
        const float local[6] = {c * n.scale_x, -s * n.scale_y, n.x, s * n.scale_x, c * n.scale_y, n.y};
        const float *pw = n.parent >= 0 ? nodes[n.parent].world : identity;
        mul(pw, local, n.world);
        n.on = n.alive && n.enabled && (n.parent < 0 || nodes[n.parent].on);
        for (auto it = n.children.rbegin(); it != n.children.rend(); ++it) stack.push_back(*it);
    }
}

namespace {
float eval(const Key &k, float t0, float t1, float t, int i) {
    const float s = t1 > t0 ? std::clamp((t - t0) / (t1 - t0), 0.0f, 1.0f) : 1.0f;
    switch (k.interp) {
    case 1: return k.v[0][i] + (k.v[1][i] - k.v[0][i]) * s;
    case 2: {  // a cubic Bezier from start to end, its two control values between
        const float u = 1 - s;
        return u * u * u * k.v[0][i] + 3 * u * u * s * k.v[2][i] + 3 * u * s * s * k.v[3][i] + s * s * s * k.v[1][i];
    }
    case 3: {  // Hermite, its tangents a second
        const float s2 = s * s, s3 = s2 * s, d = t1 - t0;
        return (2 * s3 - 3 * s2 + 1) * k.v[0][i] + (s3 - 2 * s2 + s) * k.v[2][i] * d + (-2 * s3 + 3 * s2) * k.v[1][i] + (s3 - s2) * k.v[3][i] * d;
    }
    default: return k.v[0][i];
    }
}
}  // namespace

void Scene::apply(Component &a) {
    if (a.anim < 0) return;
    const Animation &an = anims[a.anim];
    for (const Track &t : an.tracks) {
        const int n = node_path(a.node, t.path);
        if (n < 0) continue;
        // the key whose segment holds the time
        size_t k = 0;
        while (k + 1 < t.keys.size() && t.keys[k + 1].time <= a.time) k++;
        const Key &key = t.keys[k];
        const float t0 = key.time, t1 = k + 1 < t.keys.size() ? t.keys[k + 1].time : an.duration;
        float v[4];
        for (int i = 0; i < t.size; i++) v[i] = a.time < key.time ? key.v[0][i] : eval(key, t0, t1, a.time, i);
        Node &node = nodes[n];
        if (t.property == "LocalPosition") {
            node.x = v[0], node.y = v[1];
        } else if (t.property == "LocalScale") {
            node.scale_x = v[0], node.scale_y = t.size > 1 ? v[1] : v[0];
        } else {
            const Kind want = t.component == "label" ? LABEL : t.component == "sheet_sprite" ? SHEET : SPRITE;
            for (int ci : node.comps) {
                Component &c = comps[ci];
                if (c.kind != want) continue;
                if (t.property == "Color") memcpy(c.color, v, sizeof c.color);
                else if (t.property == "Alpha") c.color[3] = v[0];
                else if (t.property == "Layer") c.layer = (int)std::lround(v[0]);
                break;
            }
        }
    }
}

void Scene::update(float dt, const Input &now) {
    // what Input_freeze held back counts as up until it's let go
    ignored &= now.buttons;
    if (!now.touch) ignore_touch = false;
    prev = in;
    in = now;
    in.buttons &= ~ignored;
    if (ignore_touch) in.touch = false;
    look();
    // the scripts, from the root down
    std::vector<int> order;
    std::vector<int> stack{root};
    while (!stack.empty()) {
        const int i = stack.back();
        stack.pop_back();
        if (!nodes[i].alive || !nodes[i].on) continue;
        for (int ci : nodes[i].comps)
            if (comps[ci].kind == SCRIPT && comps[ci].enabled && comps[ci].started) order.push_back(ci);
        for (auto it = nodes[i].children.rbegin(); it != nodes[i].children.rend(); ++it) stack.push_back(*it);
    }
    for (int ci : order)
        if (nodes[comps[ci].node].alive) call(ci, "update", dt);
    // the animations
    look();
    // By index, and looked up again after each script call: an event's listener may make components (a prefab), which moves comps
    for (size_t ci = 0; ci < comps.size(); ci++) {
        if (comps[ci].kind != ANIMATOR || comps[ci].anim < 0 || !nodes[comps[ci].node].alive) continue;
        const Animation &an = anims[comps[ci].anim];
        if (comps[ci].enabled && comps[ci].playing) {
            Component &a = comps[ci];
            const float was = a.time;
            a.time += dt * a.speed;
            bool ended = false;
            if (a.time >= an.duration && a.speed > 0) {
                if (a.looped && an.duration > 0) a.time = std::fmod(a.time, an.duration);
                else a.time = an.duration, ended = true;
            } else if (a.time <= 0 && a.speed < 0) {
                if (a.looped && an.duration > 0) a.time = an.duration + std::fmod(a.time, an.duration);
                else a.time = 0, ended = true;
            }
            a.dirty = true;
            const float now = a.time, speed = a.speed;
            // its events passed over, to the listener's onAnimationEvent(name, its time, when)
            const int listener = a.listener.empty() ? -1 : component_by_id(a.listener);
            for (const auto &e : an.events) {
                const bool crossed = speed >= 0 ? was < e.first && now >= e.first : was > e.first && now <= e.first;
                if (!crossed || listener < 0) continue;
                push_table(*this, listener);
                lua_getfield(lua, -1, "onAnimationEvent");
                if (lua_isfunction(lua, -1)) {
                    lua_pushvalue(lua, -2);
                    lua_pushstring(lua, e.second.c_str());
                    lua_pushnumber(lua, e.first);
                    lua_pushnumber(lua, now);
                    if (lua_pcall(lua, 4, 0, 0) != LUA_OK) {
                        if (lua_errors++ < 20) log("[vcmenu] onAnimationEvent: %s", lua_tostring(lua, -1));
                        lua_pop(lua, 1);
                    }
                } else {
                    lua_pop(lua, 1);
                }
                lua_pop(lua, 1);
            }
            if (ended) comps[ci].playing = false;
        }
        if (comps[ci].dirty && comps[ci].enabled) {
            apply(comps[ci]);
            comps[ci].dirty = false;
        }
    }
}

// ---------------------------------------------------------------- drawing

void Scene::lines(const Component &c, std::vector<std::pair<std::string, float>> &out, float &widest) const {
    widest = 0;
    if (c.font < 0) return;
    const Font &f = fonts[c.font];
    const std::string t = c.text_id.empty() ? c.text : text(c.text_id);
    auto width_of = [&](const std::string &s) {
        float w = 0;
        uint32_t prev = 0;
        for (const char *p = s.c_str(); *p;) {
            const uint32_t cp = next_code_point(p);
            if (const Glyph *g = f.find(cp)) w += g->xa + (prev ? f.kern(prev, cp) : 0);
            prev = cp;
        }
        return w;
    };
    size_t start = 0;
    while (start <= t.size()) {
        size_t nl = t.find('\n', start);
        if (nl == std::string::npos) nl = t.size();
        std::string para = t.substr(start, nl - start);
        if (!para.empty() && para.back() == '\r') para.pop_back();
        if (c.wrap && c.wrap_width > 0) {
            std::string line;
            size_t i = 0;
            while (i <= para.size()) {
                size_t sp = para.find(' ', i);
                if (sp == std::string::npos) sp = para.size();
                const std::string word = para.substr(i, sp - i), tried = line.empty() ? word : line + " " + word;
                if (!line.empty() && width_of(tried) > c.wrap_width) {
                    out.emplace_back(line, width_of(line));
                    line = word;
                } else {
                    line = tried;
                }
                i = sp + 1;
            }
            out.emplace_back(line, width_of(line));
        } else {
            out.emplace_back(para, width_of(para));
        }
        start = nl + 1;
    }
    for (auto &l : out) widest = std::max(widest, l.second);
}

void Scene::label_size(const Component &c, float &w, float &h) const {
    std::vector<std::pair<std::string, float>> ls;
    lines(c, ls, w);
    h = c.font >= 0 ? fonts[c.font].line_height * ls.size() : 0;
}

void Scene::label(const Component &c, const float *wm, float sx, float sy, float ox, float oy, std::vector<Quad> &out) const {
    if (c.font < 0) return;
    const Font &f = fonts[c.font];
    std::vector<std::pair<std::string, float>> ls;
    float widest;
    lines(c, ls, widest);
    if (ls.empty()) return;
    const float block_h = f.line_height * ls.size();
    const float left = c.h_anchor < 0 ? 0 : c.h_anchor > 0 ? -widest : -widest / 2;
    const float top = c.v_anchor < 0 ? 0 : c.v_anchor > 0 ? -block_h : -block_h / 2;
    const float px = wm[2] * sx + ox, py = oy - wm[5] * sy;
    const float kx = std::hypot(wm[0], wm[3]) * sx, ky = std::hypot(wm[1], wm[4]) * sy;
    for (int pass = c.shadow ? 0 : 1; pass < 2; pass++) {
        const bool shadow = pass == 0;
        const float dx = shadow ? c.shadow_dx * sx : 0, dy = shadow ? -c.shadow_dy * sy : 0;
        for (size_t li = 0; li < ls.size(); li++) {
            float x = left + (c.align < 0 ? 0 : c.align > 0 ? widest - ls[li].second : (widest - ls[li].second) / 2);
            const float y = top + li * f.line_height;
            uint32_t prev = 0;
            for (const char *p = ls[li].first.c_str(); *p;) {
                const uint32_t cp = next_code_point(p);
                const Glyph *g = f.find(cp);
                if (!g) continue;
                if (prev) x += f.kern(prev, cp);
                prev = cp;
                if (g->w > 0 && g->h > 0 && g->page >= 0 && g->page < (int)f.pages.size() && f.pages[g->page] >= 0) {
                    const Texture &tex = textures[f.pages[g->page]];
                    const bool flat = shadow || memcmp(c.grad_top, c.grad_bottom, sizeof c.grad_top) == 0;
                    const int strips = flat ? 1 : 4;
                    for (int s = 0; s < strips; s++) {
                        const float a0 = (float)s / strips, a1 = (float)(s + 1) / strips;
                        Quad q;
                        q.texture = f.pages[g->page];
                        q.x0 = px + dx + (x + g->xo) * kx;
                        q.x1 = q.x0 + g->w * kx;
                        q.y0 = py + dy + (y + g->yo + g->h * a0) * ky;
                        q.y1 = py + dy + (y + g->yo + g->h * a1) * ky;
                        q.u0 = g->x / tex.w;
                        q.u1 = (g->x + g->w) / tex.w;
                        q.v0 = (g->y + g->h * a0) / tex.h;
                        q.v1 = (g->y + g->h * a1) / tex.h;
                        if (shadow) {
                            q.r = c.shadow_color[0], q.g = c.shadow_color[1], q.b = c.shadow_color[2], q.a = c.shadow_color[3] * c.color[3];
                        } else {
                            const float mid = std::clamp((g->yo + g->h * (a0 + a1) / 2) / std::max(1.0f, f.line_height), 0.0f, 1.0f);
                            float grad[4];
                            for (int k = 0; k < 4; k++) grad[k] = c.grad_top[k] + (c.grad_bottom[k] - c.grad_top[k]) * mid;
                            q.r = c.color[0] * grad[0], q.g = c.color[1] * grad[1], q.b = c.color[2] * grad[2], q.a = c.color[3] * grad[3];
                        }
                        out.push_back(q);
                    }
                }
                x += g->xa;
            }
        }
    }
}

void Scene::draw(bool on_drc, float w, float h, const float top[4], const float bottom[4], std::vector<Quad> &out) {
    look();
    const Component &camera = comps[on_drc ? drc : tv];
    const float *cw = nodes[camera.node].world;
    const float sx = w / camera.ref_w / cw[0], sy = h / camera.ref_h / cw[4];  // a world unit's size on the target
    const float ox = w / 2 - cw[2] * sx, oy = h / 2 + cw[5] * sy;               // the world's origin on the target
    struct Item {
        int layer, ci;
    };
    std::vector<Item> items;
    std::vector<int> stack{root};
    while (!stack.empty()) {
        const int i = stack.back();
        stack.pop_back();
        if (!nodes[i].on) continue;
        if (camera.mask >> nodes[i].category & 1)
            for (int ci : nodes[i].comps) {
                const Component &c = comps[ci];
                if (c.enabled && (c.kind == SPRITE || c.kind == SHEET || c.kind == LABEL)) items.push_back({c.layer, ci});
            }
        for (auto it = nodes[i].children.rbegin(); it != nodes[i].children.rend(); ++it) stack.push_back(*it);
    }
    std::stable_sort(items.begin(), items.end(), [](const Item &a, const Item &b) { return a.layer < b.layer; });
    for (const Item &it : items) {
        const Component &c = comps[it.ci];
        const Node &n = nodes[c.node];
        if (c.kind == LABEL) {
            label(c, n.world, sx, sy, ox, oy, out);
            continue;
        }
        Quad q;
        q.r = c.color[0], q.g = c.color[1], q.b = c.color[2], q.a = c.color[3];
        q.linear = c.linear;
        const float cx = n.world[2] * sx + ox, cy = oy - n.world[5] * sy;
        const float hw = c.width * std::hypot(n.world[0], n.world[3]) * sx / 2, hh = c.height * std::hypot(n.world[1], n.world[4]) * sy / 2;
        q.x0 = cx - hw, q.x1 = cx + hw, q.y0 = cy - hh, q.y1 = cy + hh;
        if (c.screen == 0 || c.screen == 1) {  // the game's screen itself, which the settings page turns for a book layout
            q.screen = c.screen;
            const float a = std::atan2(n.world[3], n.world[0]);  // its turn, counter-clockwise
            if (std::fabs(std::fabs(a) - 1.5708f) < 0.3f) {      // a quarter: the sprite's width runs up or down the target
                q.turn = a > 0 ? 3 : 1;
                q.x0 = cx - hh, q.x1 = cx + hh, q.y0 = cy - hw, q.y1 = cy + hw;
            }
            q.u0 = q.v0 = 0, q.u1 = q.v1 = 1;
            out.push_back(q);
            continue;
        }
        if (c.texture < 0 || c.screen >= 2) continue;  // (a restore point's pictures, and backgrounds, this port has none of)
        const Texture &t = textures[c.texture];
        q.texture = c.texture;
        if (c.kind == SHEET) {
            q.u0 = c.sx / t.w, q.v0 = c.sy / t.h, q.u1 = (c.sx + c.sw) / t.w, q.v1 = (c.sy + c.sh) / t.h;
        } else {
            q.u0 = q.v0 = 0, q.u1 = c.repeat_x, q.v1 = c.repeat_y;
            q.repeat = c.repeat_x != 1 || c.repeat_y != 1;
        }
        out.push_back(q);
    }
    (void)top, (void)bottom;
}

}  // namespace vcmenu
