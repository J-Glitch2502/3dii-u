// The functions the DS Virtual Console menu's scripts call, as its own engine named them: nodes, components, animators, clickables,
// cameras, input, strings, and the VC_ functions, which reach the game through Scene::host. Handles are light userdata: a kind in the top
// bits, an index + 1 below (nil for none), so the scripts can compare them and keep them as table keys.
#include <climits>  // before Lua's headers (lua_all.cpp says why)

#include <algorithm>
#include <cmath>
#include <cstring>

#include "../../third_party/lua/lauxlib.h"
#include "../../third_party/lua/lua.h"
#include "screen_layouts.h"
#include "vcmenu_scene.h"

namespace vcmenu {
namespace {

Scene *S;  // the one menu: its functions find it here
enum : uintptr_t { H_NODE = 1, H_COMP = 2, H_RES = 3 };

void push(lua_State *L, uintptr_t kind, int index) {
    if (index < 0) lua_pushnil(L);
    else lua_pushlightuserdata(L, (void *)(kind << 24 | (uintptr_t)(index + 1)));
}
int handle(lua_State *L, int arg, uintptr_t kind) {
    if (!lua_islightuserdata(L, arg)) return -1;
    const uintptr_t v = (uintptr_t)lua_touserdata(L, arg);
    return v >> 24 == kind ? (int)(v & 0xFFFFFF) - 1 : -1;
}
int node(lua_State *L, int arg) {
    const int n = handle(L, arg, H_NODE);
    return n >= 0 && n < (int)S->nodes.size() ? n : -1;
}
Component *comp(lua_State *L, int arg) {
    const int c = handle(L, arg, H_COMP);
    return c >= 0 && c < (int)S->comps.size() ? &S->comps[c] : nullptr;
}
int comp_index(lua_State *L, int arg) {
    const int c = handle(L, arg, H_COMP);
    return c >= 0 && c < (int)S->comps.size() ? c : -1;
}
float fnum(lua_State *L, int arg) { return (float)luaL_optnumber(L, arg, 0); }
// a script's id for listeners: its own, or one made up for a component the scripts added
const std::string &id_of(int c) {
    static int made;
    if (S->comps[c].id.empty()) S->comps[c].id = "#" + std::to_string(++made);
    return S->comps[c].id;
}
Kind kind_named(const char *t) {
    return !strcmp(t, "sprite") ? SPRITE : !strcmp(t, "sheet_sprite") ? SHEET : !strcmp(t, "label") ? LABEL : !strcmp(t, "script") ? SCRIPT
           : !strcmp(t, "animator") ? ANIMATOR : !strcmp(t, "clickable") ? CLICKABLE : !strcmp(t, "camera") ? CAMERA : OTHER;
}

// ---- nodes
int WorldNode_setEnabled(lua_State *L) {
    if (int n = node(L, 1); n >= 0) S->nodes[n].enabled = lua_toboolean(L, 2);
    return 0;
}
int WorldNode_getChildByName(lua_State *L) {
    push(L, H_NODE, S->child(node(L, 1), luaL_optstring(L, 2, "")));
    return 1;
}
int WorldNode_getParentNode(lua_State *L) {
    const int n = node(L, 1);
    push(L, H_NODE, n >= 0 ? S->nodes[n].parent : -1);
    return 1;
}
int WorldNode_getName(lua_State *L) {
    const int n = node(L, 1);
    lua_pushstring(L, n >= 0 ? S->nodes[n].name.c_str() : "");
    return 1;
}
int WorldNode_setName(lua_State *L) {
    if (int n = node(L, 1); n >= 0) S->nodes[n].name = luaL_optstring(L, 2, "");
    return 0;
}
int WorldNode_setLocalPosition(lua_State *L) {
    if (int n = node(L, 1); n >= 0) S->nodes[n].x = fnum(L, 2), S->nodes[n].y = fnum(L, 3);
    return 0;
}
int WorldNode_getLocalPosition(lua_State *L) {
    const int n = node(L, 1);
    lua_pushnumber(L, n >= 0 ? S->nodes[n].x : 0);
    lua_pushnumber(L, n >= 0 ? S->nodes[n].y : 0);
    return 2;
}
int WorldNode_setLocalScale(lua_State *L) {
    if (int n = node(L, 1); n >= 0) S->nodes[n].scale_x = fnum(L, 2), S->nodes[n].scale_y = (float)luaL_optnumber(L, 3, fnum(L, 2));
    return 0;
}
int WorldNode_setLocalRotation(lua_State *L) {
    if (int n = node(L, 1); n >= 0) S->nodes[n].rotation = fnum(L, 2);
    return 0;
}
int WorldNode_getWorldPosition(lua_State *L) {
    S->look();
    const int n = node(L, 1);
    lua_pushnumber(L, n >= 0 ? S->nodes[n].world[2] : 0);
    lua_pushnumber(L, n >= 0 ? S->nodes[n].world[5] : 0);
    return 2;
}
int WorldNode_worldToLocalPosition(lua_State *L) {
    S->look();
    const int n = node(L, 1);
    float x = fnum(L, 2), y = fnum(L, 3);
    if (n >= 0) {
        const float *m = S->nodes[n].world, det = m[0] * m[4] - m[1] * m[3];
        const float dx = x - m[2], dy = y - m[5];
        if (det != 0) x = (m[4] * dx - m[1] * dy) / det, y = (-m[3] * dx + m[0] * dy) / det;
    }
    lua_pushnumber(L, x);
    lua_pushnumber(L, y);
    return 2;
}
int WorldNode_addChildNode(lua_State *L) {
    S->attach(node(L, 1), node(L, 2));
    return 0;
}
int WorldNode_removeChildNode(lua_State *L) {
    if (int c = node(L, 2); c >= 0) S->detach(c);
    return 0;
}
int WorldNode_destroy(lua_State *L) {
    S->destroy(node(L, 1));
    return 0;
}
int createWorldNode(lua_State *L) {
    S->nodes.emplace_back();
    push(L, H_NODE, (int)S->nodes.size() - 1);
    return 1;
}
int WorldNode_getComponentByTypeName(lua_State *L) {
    const int n = node(L, 1);
    const Kind k = kind_named(luaL_optstring(L, 2, ""));
    int found = -1;
    if (n >= 0)
        for (int ci : S->nodes[n].comps)
            if (S->comps[ci].kind == k) {
                found = ci;
                break;
            }
    push(L, H_COMP, found);
    return 1;
}
int WorldNode_getComponentsByTypeName(lua_State *L) {
    const int n = node(L, 1);
    const Kind k = kind_named(luaL_optstring(L, 2, ""));
    lua_newtable(L);
    int i = 0;
    if (n >= 0)
        for (int ci : S->nodes[n].comps)
            if (S->comps[ci].kind == k) push(L, H_COMP, ci), lua_rawseti(L, -2, ++i);
    return 1;
}
int WorldNode_getScriptComponent(lua_State *L) {
    const int n = node(L, 1);
    const char *type = luaL_optstring(L, 2, "");
    if (n >= 0)
        for (int ci : S->nodes[n].comps)
            if (S->comps[ci].kind == SCRIPT && S->comps[ci].script == type) return push_table(*S, ci), 1;
    lua_pushnil(L);
    return 1;
}
int WorldNodeManager_addHierarchyToWorld(lua_State *L) {
    S->attach(S->root, node(L, 1));
    return 0;
}
int Scene_instantiate(lua_State *L) {
    const int r = handle(L, 1, H_RES);
    int made = -1;
    if (r >= 0 && r < (int)S->resources.size()) {
        const std::string &t = S->resources[r].second;
        made = S->instantiate(t.substr(t.find(' ') + 1));
    }
    push(L, H_NODE, made);
    return 1;
}

// ---- components
int Component_getNode(lua_State *L) {
    const Component *c = comp(L, 1);
    push(L, H_NODE, c ? c->node : -1);
    return 1;
}
int Component_enable(lua_State *L) {
    if (Component *c = comp(L, 1)) {
        if (!c->enabled && c->kind == ANIMATOR) c->dirty = true;
        c->enabled = true;
    }
    return 0;
}
int Component_disable(lua_State *L) {
    if (Component *c = comp(L, 1)) c->enabled = false;
    return 0;
}
int Component_setEnabled(lua_State *L) {
    if (Component *c = comp(L, 1)) {
        if (!c->enabled && c->kind == ANIMATOR) c->dirty = true;
        c->enabled = lua_toboolean(L, 2);
    }
    return 0;
}
int Component_isEnabled(lua_State *L) {
    const Component *c = comp(L, 1);
    lua_pushboolean(L, c && c->enabled && S->node_on(c->node));
    return 1;
}
int Component_isSelfEnabled(lua_State *L) {
    const Component *c = comp(L, 1);
    lua_pushboolean(L, c && c->enabled);
    return 1;
}
int addNewComponentToNode(lua_State *L) {  // a clickable, the one kind the scripts add
    const int n = node(L, 1);
    if (n < 0) return lua_pushnil(L), 1;
    Component c;
    c.kind = CLICKABLE;
    c.node = n;
    S->comps.push_back(c);
    S->nodes[n].comps.push_back((int)S->comps.size() - 1);
    push(L, H_COMP, (int)S->comps.size() - 1);
    return 1;
}
int removeAndDestroyComponentFromNode(lua_State *L) {
    const int n = node(L, 1), c = comp_index(L, 2);
    if (n >= 0 && c >= 0) {
        auto &v = S->nodes[n].comps;
        v.erase(std::remove(v.begin(), v.end(), c), v.end());
        S->comps[c].enabled = false;
    }
    return 0;
}
int ScriptComponent_getScriptTable(lua_State *L) {
    const int c = comp_index(L, 1);
    if (c >= 0 && S->comps[c].kind == SCRIPT) push_table(*S, c);
    else lua_pushnil(L);
    return 1;
}

// ---- visuals
int VisualComponent_setAlpha(lua_State *L) {
    if (Component *c = comp(L, 1)) c->color[3] = fnum(L, 2);
    return 0;
}
int VisualComponent_getLayer(lua_State *L) {
    const Component *c = comp(L, 1);
    lua_pushinteger(L, c ? c->layer : 0);
    return 1;
}
int VisualComponent_setLayer(lua_State *L) {
    if (Component *c = comp(L, 1)) c->layer = (int)luaL_optinteger(L, 2, 0);
    return 0;
}
int VisualComponent_getSize(lua_State *L) {
    const Component *c = comp(L, 1);
    float w = 0, h = 0;
    if (c && c->kind == LABEL) S->label_size(*c, w, h);
    else if (c) w = c->width, h = c->height;
    lua_pushnumber(L, w);
    lua_pushnumber(L, h);
    return 2;
}
int VisualComponent_setFilters(lua_State *L) {
    if (Component *c = comp(L, 1)) c->linear = luaL_optinteger(L, 3, 1) != 0;
    return 0;
}
int SimpleSpriteComponent_setSize(lua_State *L) {
    if (Component *c = comp(L, 1)) c->width = fnum(L, 2), c->height = fnum(L, 3);
    return 0;
}
int SimpleSpriteComponent_setAnchor(lua_State *L) { return 0; }  // the sprites here are drawn about their centre already
int SheetSpriteComponent_setFrameByName(lua_State *L) {
    Component *c = comp(L, 1);
    const char *name = luaL_optstring(L, 2, "");
    if (c && c->sheet >= 0)
        for (auto &f : S->sheets[c->sheet].slices)
            if (f.first == name) c->sx = f.second[0], c->sy = f.second[1], c->sw = f.second[2], c->sh = f.second[3];
    return 0;
}
int LabelComponent_setTextFromStringId(lua_State *L) {
    if (Component *c = comp(L, 1)) c->text_id = luaL_optstring(L, 2, "");
    return 0;
}
int Localization_getText(lua_State *L) {
    lua_pushstring(L, S->text(luaL_optstring(L, 1, "")).c_str());
    return 1;
}
int TextVariableManager_setVariable(lua_State *L) {
    S->set_variable(luaL_optstring(L, 1, ""), luaL_optstring(L, 2, ""));
    return 0;
}
int TextVariableManager_setIntVariable(lua_State *L) {
    S->set_variable(luaL_optstring(L, 1, ""), std::to_string((long long)luaL_optinteger(L, 2, 0)));
    return 0;
}
int SoundComponent_play(lua_State *L) { return 0; }  // the menu's sounds come by VC_playSound
int SoundComponent_stop(lua_State *L) { return 0; }

// ---- animators
int AnimatorComponent_play(lua_State *L) {
    if (Component *c = comp(L, 1)) c->playing = true, c->dirty = true;
    return 0;
}
float duration(const Component *c) { return c->anim >= 0 ? S->anims[c->anim].duration : 0; }
int AnimatorComponent_replay(lua_State *L) {
    if (Component *c = comp(L, 1)) c->time = c->speed >= 0 ? 0 : duration(c), c->playing = true, c->dirty = true;
    return 0;
}
// a time the scripts set takes at once, playing or not, on or off: a page lays its items out by an animation's time
int AnimatorComponent_reset(lua_State *L) {
    if (Component *c = comp(L, 1)) c->time = c->speed >= 0 ? 0 : duration(c), S->apply(*c);
    return 0;
}
int AnimatorComponent_stop(lua_State *L) {
    if (Component *c = comp(L, 1)) c->playing = false;
    return 0;
}
int AnimatorComponent_isStopped(lua_State *L) {
    const Component *c = comp(L, 1);
    lua_pushboolean(L, !c || !c->playing);
    return 1;
}
int AnimatorComponent_isPlaying(lua_State *L) {
    const Component *c = comp(L, 1);
    lua_pushboolean(L, c && c->playing);
    return 1;
}
int AnimatorComponent_setSpeed(lua_State *L) {
    if (Component *c = comp(L, 1)) c->speed = fnum(L, 2);
    return 0;
}
int AnimatorComponent_getSpeed(lua_State *L) {
    const Component *c = comp(L, 1);
    lua_pushnumber(L, c ? c->speed : 0);
    return 1;
}
int AnimatorComponent_setCurrentTime(lua_State *L) {
    if (Component *c = comp(L, 1)) c->time = std::clamp(fnum(L, 2), 0.0f, duration(c)), S->apply(*c);
    return 0;
}
int AnimatorComponent_getCurrentTime(lua_State *L) {
    const Component *c = comp(L, 1);
    lua_pushnumber(L, c ? c->time : 0);
    return 1;
}
int AnimatorComponent_setEventListener(lua_State *L) {
    Component *c = comp(L, 1);
    const int l = comp_index(L, 2);
    if (c) c->listener = l >= 0 ? id_of(l) : "";
    return 0;
}
int AnimatorComponent_getEventListener(lua_State *L) {
    const Component *c = comp(L, 1);
    push(L, H_COMP, c && !c->listener.empty() ? S->component_by_id(c->listener) : -1);
    return 1;
}
int AnimatorComponent_resolveBindings(lua_State *L) { return 0; }  // tracks find their nodes by path as they play

// ---- clickables
int ClickableComponent_getCenter(lua_State *L) {
    const Component *c = comp(L, 1);
    lua_pushnumber(L, c ? c->cx : 0);
    lua_pushnumber(L, c ? c->cy : 0);
    return 2;
}
int ClickableComponent_setCenter(lua_State *L) {
    if (Component *c = comp(L, 1)) c->cx = fnum(L, 2), c->cy = fnum(L, 3);
    return 0;
}
int ClickableComponent_getBoxShapeSize(lua_State *L) {
    const Component *c = comp(L, 1);
    lua_pushnumber(L, c ? c->width : 0);
    lua_pushnumber(L, c ? c->height : 0);
    return 2;
}
int ClickableComponent_setBoxShape(lua_State *L) {
    if (Component *c = comp(L, 1)) c->width = fnum(L, 2), c->height = fnum(L, 3);
    return 0;
}
int ClickableComponent_setLayer(lua_State *L) {
    if (Component *c = comp(L, 1)) c->layer = (int)luaL_optinteger(L, 2, 0);
    return 0;
}
int ClickableComponent_setClickListener(lua_State *L) {
    Component *c = comp(L, 1);
    const int l = comp_index(L, 2);
    if (c) c->listener = l >= 0 ? id_of(l) : "";
    return 0;
}
int ClickableComponent_getClickListener(lua_State *L) {
    const Component *c = comp(L, 1);
    push(L, H_COMP, c && !c->listener.empty() ? S->component_by_id(c->listener) : -1);
    return 1;
}
// the enabled clickable on top (the highest layer) whose box holds the world point
int ClickableComponentManager_raycastNearest(lua_State *L) {
    S->look();
    const float x = fnum(L, 1), y = fnum(L, 2);
    int best = -1, best_layer = INT_MIN;
    for (size_t i = 0; i < S->comps.size(); i++) {
        const Component &c = S->comps[i];
        if (c.kind != CLICKABLE || !c.enabled || !S->nodes[c.node].on) continue;
        const float *m = S->nodes[c.node].world;
        const float kx = std::hypot(m[0], m[3]), ky = std::hypot(m[1], m[4]);
        const float cx = m[2] + c.cx * kx, cy = m[5] + c.cy * ky;
        if (std::fabs(x - cx) <= c.width * kx / 2 && std::fabs(y - cy) <= c.height * ky / 2 && c.layer >= best_layer) best = (int)i, best_layer = c.layer;
    }
    push(L, H_COMP, best);
    return 1;
}

// ---- cameras: a camera's screen, pixels from its bottom left, against the world
int CameraComponent_screenToWorldPosition(lua_State *L) {
    S->look();
    const Component *c = comp(L, 1);
    float x = fnum(L, 2), y = fnum(L, 3);
    if (c) {
        const float *m = S->nodes[c->node].world;
        x = m[2] + (x - c->ref_w / 2) * m[0], y = m[5] + (y - c->ref_h / 2) * m[4];
    }
    lua_pushnumber(L, x);
    lua_pushnumber(L, y);
    return 2;
}
int CameraComponent_worldToScreenPosition(lua_State *L) {
    S->look();
    const Component *c = comp(L, 1);
    float x = fnum(L, 2), y = fnum(L, 3);
    if (c) {
        const float *m = S->nodes[c->node].world;
        x = (x - m[2]) / m[0] + c->ref_w / 2, y = (y - m[5]) / m[4] + c->ref_h / 2;
    }
    lua_pushnumber(L, x);
    lua_pushnumber(L, y);
    return 2;
}

// ---- input: PAD_DEVICE's buttons and sticks, TOUCH_DEVICE's touch in GamePad pixels from the top left
enum { PAD = 0, TOUCH = 1 };
enum { C_A, C_B, C_X, C_Y, C_UP, C_DOWN, C_LEFT, C_RIGHT, C_L, C_R, C_ZL, C_ZR, C_PLUS, C_MINUS, C_STICK_L, C_STICK_R, C_AX, C_AY, C_RAX, C_RAY };
enum { T_TOUCHED, T_X, T_Y };
float state(const Input &in, int device, int control) {
    if (device == TOUCH) return control == T_TOUCHED ? (in.touch ? 1.0f : 0.0f) : control == T_X ? in.tx : in.ty;
    static const uint32_t bits[] = {Input::A, Input::B, Input::X, Input::Y, Input::UP, Input::DOWN, Input::LEFT, Input::RIGHT,
                                    Input::L, Input::R, Input::ZL, Input::ZR, Input::PLUS, Input::MINUS, Input::STICK_L, Input::STICK_R};
    if (control >= C_A && control <= C_STICK_R) return in.buttons & bits[control] ? 1.0f : 0.0f;
    switch (control) {  // the scripts take up as negative
    case C_AX: return in.lx;
    case C_AY: return -in.ly;
    case C_RAX: return in.rx;
    case C_RAY: return -in.ry;
    }
    return 0;
}
int Input_getState(lua_State *L) {
    lua_pushnumber(L, state(S->in, (int)luaL_optinteger(L, 1, 0), (int)luaL_optinteger(L, 2, 0)));
    return 1;
}
int Input_getPreviousState(lua_State *L) {
    lua_pushnumber(L, state(S->prev, (int)luaL_optinteger(L, 1, 0), (int)luaL_optinteger(L, 2, 0)));
    return 1;
}
int Input_freeze(lua_State *L) {  // what's held now counts as up until it's let go: one press, one action
    S->ignored = S->in.buttons;
    S->ignore_touch = S->in.touch;
    S->prev.buttons |= S->in.buttons;
    return 0;
}

// ---- the VC_ functions: the game behind the menu
int VC_hasState(lua_State *L) { return lua_pushboolean(L, S->host.has_state()), 1; }
int VC_saveState(lua_State *L) { return S->host.save_state(), 0; }
int VC_restoreState(lua_State *L) { return S->host.restore_state(), 0; }
int VC_getSaveStateDate(lua_State *L) {
    int d[6] = {2026, 1, 1, 0, 0, 0};
    S->host.state_date(d);
    for (int v : d) lua_pushinteger(L, v);
    return 6;
}
int VC_reset(lua_State *L) { return S->host.reset(), 0; }
int VC_quitMenu(lua_State *L) { return S->host.quit(), 0; }
int VC_false(lua_State *L) { return lua_pushboolean(L, 0), 1; }
int VC_nothing(lua_State *L) { return 0; }
int VC_getPlatformLanguage(lua_State *L) {
    lua_getglobal(L, "VCMENU_PLATFORM_LANGUAGE");
    return 1;
}
int VC_replaceTexture(lua_State *L) {  // a texture resource the game's screen 0 (top) or 1 (bottom) stands in for; 2 to 5, nothing this port has
    const int r = handle(L, 1, H_RES), screen = (int)luaL_optinteger(L, 2, -1);
    if (r < 0 || r >= (int)S->resources.size()) return 0;
    const std::string &id = S->resources[r].first;
    S->replaced.emplace_back(id, screen);
    for (auto &c : S->comps)
        if (c.kind == SPRITE && c.resource == id) c.screen = screen;
    return 0;
}
int VC_getBilinearMode(lua_State *L) { return lua_pushboolean(L, S->host.bilinear()), 1; }
int VC_setBilinearMode(lua_State *L) { return S->host.set_bilinear(lua_toboolean(L, 1)), 0; }
int VC_getCurrentConfiguration(lua_State *L) { return lua_pushinteger(L, std::clamp(S->host.layout(), 1, layout_count)), 1; }
int VC_setCurrentConfiguration(lua_State *L) {
    const int l = (int)luaL_optinteger(L, 1, 1);
    if (l >= 1 && l <= layout_count) S->host.set_layout(l);
    return 0;
}
const Layout &layout_arg(lua_State *L, int arg) { return layouts[std::clamp((int)luaL_optinteger(L, arg, 1), 1, layout_count) - 1]; }
int VC_getScreenConfigurationName(lua_State *L) { return lua_pushstring(L, layout_arg(L, 1).name), 1; }
int VC_getScreenConfigurationDesc(lua_State *L) { return lua_pushstring(L, layout_arg(L, 1).desc), 1; }
int VC_getScreenConfigurationCount(lua_State *L) { return lua_pushinteger(L, layout_count), 1; }
int VC_getLayoutGroupCount(lua_State *L) { return lua_pushinteger(L, layout_group_count), 1; }
int VC_getLayoutGroupConfigCount(lua_State *L) {
    const int g = (int)luaL_optinteger(L, 1, 1);
    return lua_pushinteger(L, g >= 1 && g <= layout_group_count ? layout_groups[g - 1] : 1), 1;
}
int VC_isScreenConfigurationPixelPerfect(lua_State *L) { return lua_pushboolean(L, layout_arg(L, 1).pixel_perfect), 1; }
int VC_getScreenMarginSize(lua_State *L) {
    lua_pushinteger(L, 0);
    lua_pushinteger(L, 0);
    return 2;
}
int VC_zero(lua_State *L) { return lua_pushinteger(L, 0), 1; }
int VC_empty(lua_State *L) { return lua_pushstring(L, ""), 1; }
// where a layout puts a screen (source 0 the top, 1 the bottom) on a target (0 the TV, 1 the GamePad), in that one's own pixels
bool rect_of(lua_State *L, screens::Rect &r) {
    const Layout &l = layout_arg(L, 1);
    const int target = (int)luaL_optinteger(L, 2, 0), source = (int)luaL_optinteger(L, 3, 0);
    screens::Rect own;
    return target == 0 ? screens::tv_rect(l.tv, source, 1280, 720, r) : screens::pad_rect(l.pad, source, 854, 480, r, own);
}
int VC_isScreenLayoutInitialized(lua_State *L) {
    screens::Rect r;
    return lua_pushboolean(L, rect_of(L, r)), 1;
}
int VC_getScreenLayoutPosition(lua_State *L) {
    screens::Rect r{0, 0, 0, 0};
    rect_of(L, r);
    lua_pushnumber(L, r.x);
    lua_pushnumber(L, r.y);
    return 2;
}
int VC_getScreenLayoutRotation(lua_State *L) {  // degrees counter-clockwise, as the scripts turn the screen's picture in the preview
    screens::Rect r{0, 0, 0, 0};
    rect_of(L, r);
    return lua_pushinteger(L, r.turn == 3 ? 90 : r.turn == 1 ? 270 : 0), 1;
}
int VC_getScreenLayoutSize(lua_State *L) {
    screens::Rect r{0, 0, 0, 0};
    rect_of(L, r);
    lua_pushnumber(L, r.w);
    lua_pushnumber(L, r.h);
    return 2;
}
int VC_playSound(lua_State *L) {
    const int r = handle(L, 1, H_RES);
    if (r >= 0 && r < (int)S->resources.size()) {
        const int s = S->resource(S->resources[r].first, "sound");
        if (s >= 0) S->host.play_sound(S->sounds[s], (float)luaL_optnumber(L, 2, 1));
    }
    return 0;
}
int VC_stopSounds(lua_State *L) { return S->host.stop_sounds(), 0; }
int VC_openBrowser(lua_State *L) { return S->host.manual(), 0; }  // (the manual's address, a DS game's, goes unused)

int print(lua_State *L) {
    std::string line = "[vcmenu] ";
    for (int i = 1; i <= lua_gettop(L); i++) line += std::string(i > 1 ? " " : "") + luaL_tolstring(L, i, nullptr), lua_pop(L, 1);
    S->host.log(line.c_str());
    return 0;
}
// require 'scripts/x.lua': the pack's file, run once
int require(lua_State *L) {
    std::string path = luaL_checkstring(L, 1);
    if (!path.empty() && path[0] == '/') path.erase(0, 1);
    lua_getfield(L, LUA_REGISTRYINDEX, "VCMENU_REQUIRED");
    lua_getfield(L, -1, path.c_str());
    if (lua_toboolean(L, -1)) return 0;
    lua_pop(L, 1);
    lua_pushboolean(L, 1);
    lua_setfield(L, -2, path.c_str());
    const std::string code = S->host.read(path);
    if (code.empty()) return luaL_error(L, "no script %s", path.c_str());
    if (luaL_loadbuffer(L, code.data(), code.size(), ("=" + path).c_str()) != LUA_OK) return lua_error(L);
    lua_call(L, 0, 0);
    return 0;
}

}  // namespace

// a script component's table: made at its first need, with its class as metatable and its properties linked
void push_table(Scene &scene, int ci) {
    lua_State *L = scene.lua;
    Component &c = scene.comps[ci];
    if (c.ref != -2) {
        lua_rawgeti(L, LUA_REGISTRYINDEX, c.ref);
        return;
    }
    lua_newtable(L);
    lua_pushvalue(L, -1);
    c.ref = luaL_ref(L, LUA_REGISTRYINDEX);  // before its links: a script linking back to it finds it made
    lua_getglobal(L, c.script.c_str());
    if (lua_istable(L, -1)) lua_setmetatable(L, -2);
    else lua_pop(L, 1), scene.log("[vcmenu] no script class %s", c.script.c_str());
    push(L, H_COMP, ci);
    lua_setfield(L, -2, "_ptr");
    push(L, H_NODE, c.node);
    lua_setfield(L, -2, "worldNode");
    const std::vector<Component::Prop> props = c.props;  // (comps may grow as links are made)
    for (const auto &p : props) {
        if (p.type == "WorldNode") push(L, H_NODE, scene.node_by_id(p.value));
        else if (p.type == "Component") push(L, H_COMP, scene.component_by_id(p.value));
        else if (p.type == "LuaTable") {
            const int other = scene.component_by_id(p.value);
            if (other >= 0) push_table(scene, other);
            else lua_pushnil(L);
        } else if (p.type == "LinkedResource") {
            int r = -1;
            for (size_t i = 0; i < scene.resources.size(); i++)
                if (scene.resources[i].first == p.value) r = (int)i;
            push(L, H_RES, r);
        } else if (p.type == "bool") lua_pushboolean(L, p.boolean);
        else if (p.type == "number") lua_pushnumber(L, p.number);
        else lua_pushstring(L, p.value.c_str());
        lua_setfield(L, -2, p.name.c_str());
    }
}

void register_functions(Scene &scene) {
    S = &scene;
    lua_State *L = scene.lua;
    lua_newtable(L);
    lua_setfield(L, LUA_REGISTRYINDEX, "VCMENU_REQUIRED");
    const luaL_Reg fns[] = {
        {"WorldNode_setEnabled", WorldNode_setEnabled}, {"WorldNode_getChildByName", WorldNode_getChildByName},
        {"WorldNode_getParentNode", WorldNode_getParentNode}, {"WorldNode_getName", WorldNode_getName}, {"WorldNode_setName", WorldNode_setName},
        {"WorldNode_setLocalPosition", WorldNode_setLocalPosition}, {"WorldNode_getLocalPosition", WorldNode_getLocalPosition},
        {"WorldNode_setLocalScale", WorldNode_setLocalScale}, {"WorldNode_setLocalRotation", WorldNode_setLocalRotation},
        {"WorldNode_getWorldPosition", WorldNode_getWorldPosition}, {"WorldNode_worldToLocalPosition", WorldNode_worldToLocalPosition},
        {"WorldNode_addChildNode", WorldNode_addChildNode}, {"WorldNode_removeChildNode", WorldNode_removeChildNode},
        {"WorldNode_destroy", WorldNode_destroy}, {"createWorldNode", createWorldNode},
        {"WorldNode_getComponentByTypeName", WorldNode_getComponentByTypeName},
        {"WorldNode_getComponentsByTypeName", WorldNode_getComponentsByTypeName},
        {"WorldNode_getScriptComponent", WorldNode_getScriptComponent}, {"WorldNodeManager_addHierarchyToWorld", WorldNodeManager_addHierarchyToWorld},
        {"Scene_instantiate", Scene_instantiate},
        {"Component_getNode", Component_getNode}, {"Component_enable", Component_enable}, {"Component_disable", Component_disable},
        {"Component_setEnabled", Component_setEnabled}, {"Component_isEnabled", Component_isEnabled},
        {"Component_isSelfEnabled", Component_isSelfEnabled}, {"addNewComponentToNode", addNewComponentToNode},
        {"removeAndDestroyComponentFromNode", removeAndDestroyComponentFromNode}, {"ScriptComponent_getScriptTable", ScriptComponent_getScriptTable},
        {"VisualComponent_setAlpha", VisualComponent_setAlpha}, {"VisualComponent_getLayer", VisualComponent_getLayer},
        {"VisualComponent_setLayer", VisualComponent_setLayer}, {"VisualComponent_getSize", VisualComponent_getSize},
        {"VisualComponent_setFilters", VisualComponent_setFilters}, {"SimpleSpriteComponent_setSize", SimpleSpriteComponent_setSize},
        {"SimpleSpriteComponent_setAnchor", SimpleSpriteComponent_setAnchor}, {"SheetSpriteComponent_setFrameByName", SheetSpriteComponent_setFrameByName},
        {"LabelComponent_setTextFromStringId", LabelComponent_setTextFromStringId}, {"Localization_getText", Localization_getText},
        {"TextVariableManager_setVariable", TextVariableManager_setVariable}, {"TextVariableManager_setIntVariable", TextVariableManager_setIntVariable},
        {"SoundComponent_play", SoundComponent_play}, {"SoundComponent_stop", SoundComponent_stop},
        {"AnimatorComponent_play", AnimatorComponent_play}, {"AnimatorComponent_replay", AnimatorComponent_replay},
        {"AnimatorComponent_reset", AnimatorComponent_reset}, {"AnimatorComponent_stop", AnimatorComponent_stop},
        {"AnimatorComponent_isStopped", AnimatorComponent_isStopped}, {"AnimatorComponent_isPlaying", AnimatorComponent_isPlaying},
        {"AnimatorComponent_setSpeed", AnimatorComponent_setSpeed}, {"AnimatorComponent_getSpeed", AnimatorComponent_getSpeed},
        {"AnimatorComponent_setCurrentTime", AnimatorComponent_setCurrentTime}, {"AnimatorComponent_getCurrentTime", AnimatorComponent_getCurrentTime},
        {"AnimatorComponent_setEventListener", AnimatorComponent_setEventListener},
        {"AnimatorComponent_getEventListener", AnimatorComponent_getEventListener},
        {"AnimatorComponent_resolveBindings", AnimatorComponent_resolveBindings},
        {"ClickableComponent_getCenter", ClickableComponent_getCenter}, {"ClickableComponent_setCenter", ClickableComponent_setCenter},
        {"ClickableComponent_getBoxShapeSize", ClickableComponent_getBoxShapeSize}, {"ClickableComponent_setBoxShape", ClickableComponent_setBoxShape},
        {"ClickableComponent_setLayer", ClickableComponent_setLayer}, {"ClickableComponent_setClickListener", ClickableComponent_setClickListener},
        {"ClickableComponent_getClickListener", ClickableComponent_getClickListener},
        {"ClickableComponentManager_raycastNearest", ClickableComponentManager_raycastNearest},
        {"CameraComponent_screenToWorldPosition", CameraComponent_screenToWorldPosition},
        {"CameraComponent_worldToScreenPosition", CameraComponent_worldToScreenPosition},
        {"Input_getState", Input_getState}, {"Input_getPreviousState", Input_getPreviousState}, {"Input_freeze", Input_freeze},
        {"VC_hasState", VC_hasState}, {"VC_saveState", VC_saveState}, {"VC_restoreState", VC_restoreState},
        {"VC_getSaveStateDate", VC_getSaveStateDate}, {"VC_reset", VC_reset}, {"VC_quitMenu", VC_quitMenu},
        {"VC_isFirstLaunch", VC_false}, {"VC_isLaunchedFromRestorePoint", VC_false}, {"VC_getPlatformLanguage", VC_getPlatformLanguage},
        {"VC_openBrowser", VC_openBrowser}, {"VC_hasBgTextureForScreen", VC_false}, {"VC_replaceTexture", VC_replaceTexture},
        {"VC_getBilinearMode", VC_getBilinearMode}, {"VC_setBilinearMode", VC_setBilinearMode},
        {"VC_getCurrentConfiguration", VC_getCurrentConfiguration}, {"VC_setCurrentConfiguration", VC_setCurrentConfiguration},
        {"VC_getScreenConfigurationName", VC_getScreenConfigurationName}, {"VC_getScreenConfigurationDesc", VC_getScreenConfigurationDesc},
        {"VC_getScreenConfigurationCount", VC_getScreenConfigurationCount}, {"VC_getLayoutGroupCount", VC_getLayoutGroupCount},
        {"VC_getLayoutGroupConfigCount", VC_getLayoutGroupConfigCount}, {"VC_isScreenConfigurationPixelPerfect", VC_isScreenConfigurationPixelPerfect},
        {"VC_getScreenMarginSize", VC_getScreenMarginSize}, {"VC_getScreenDrcRotation", VC_zero}, {"VC_getScreenLayoutRotation", VC_getScreenLayoutRotation},
        {"VC_getScreenLayoutBackgroundName", VC_empty}, {"VC_isScreenLayoutInitialized", VC_isScreenLayoutInitialized},
        {"VC_getScreenLayoutPosition", VC_getScreenLayoutPosition}, {"VC_getScreenLayoutSize", VC_getScreenLayoutSize},
        {"VC_playSound", VC_playSound}, {"VC_stopSounds", VC_stopSounds}, {"VC_switchToPreviousConfiguration", VC_nothing},
        {"VC_switchToNextConfiguration", VC_nothing},
        {"print", print}, {"require", require},
    };
    for (const auto &f : fns) {
        lua_pushcfunction(L, f.func);
        lua_setglobal(L, f.name);
    }
    const struct {
        const char *name;
        int value;
    } constants[] = {
        {"PAD_DEVICE", PAD}, {"TOUCH_DEVICE", TOUCH}, {"TOUCH_TOUCHED", T_TOUCHED}, {"TOUCH_X", T_X}, {"TOUCH_Y", T_Y},
        {"GAMEPAD_A", C_A}, {"GAMEPAD_B", C_B}, {"GAMEPAD_X", C_X}, {"GAMEPAD_Y", C_Y}, {"GAMEPAD_PAD_UP", C_UP}, {"GAMEPAD_PAD_DOWN", C_DOWN},
        {"GAMEPAD_PAD_LEFT", C_LEFT}, {"GAMEPAD_PAD_RIGHT", C_RIGHT}, {"GAMEPAD_LEFT_TRIGGER", C_L}, {"GAMEPAD_RIGHT_TRIGGER", C_R},
        {"GAMEPAD_LEFT_ZTRIGGER", C_ZL}, {"GAMEPAD_RIGHT_ZTRIGGER", C_ZR}, {"GAMEPAD_START", C_PLUS}, {"GAMEPAD_SELECT", C_MINUS},
        {"GAMEPAD_LEFT_STICK", C_STICK_L}, {"GAMEPAD_RIGHT_STICK", C_STICK_R}, {"GAMEPAD_AXIS_X", C_AX}, {"GAMEPAD_AXIS_Y", C_AY},
        {"GAMEPAD_RAXIS_X", C_RAX}, {"GAMEPAD_RAXIS_Y", C_RAY},
        {"SAMPLING_MINFILTER_NEAREST", 0}, {"SAMPLING_MINFILTER_LINEAR", 1}, {"SAMPLING_MAGFILTER_NEAREST", 0}, {"SAMPLING_MAGFILTER_LINEAR", 1},
        {"DISPLAY_TARGET_TV", 0}, {"DISPLAY_TARGET_DRC", 1}, {"DISPLAY_SOURCE_UPPER", 0}, {"DISPLAY_SOURCE_LOWER", 1},
        {"COMPONENT_TYPE_CLICKABLE", 1},
        {"LANGUAGE_JAPANESE", 0}, {"LANGUAGE_ENGLISH", 1}, {"LANGUAGE_FRENCH", 2}, {"LANGUAGE_GERMAN", 3}, {"LANGUAGE_ITALIAN", 4},
        {"LANGUAGE_SPANISH", 5}, {"LANGUAGE_CHINESE", 6}, {"LANGUAGE_KOREAN", 7}, {"LANGUAGE_DUTCH", 8}, {"LANGUAGE_PORTUGUESE", 9},
        {"LANGUAGE_RUSSIAN", 10},
    };
    for (const auto &c : constants) {
        lua_pushinteger(L, c.value);
        lua_setglobal(L, c.name);
    }
}

}  // namespace vcmenu
