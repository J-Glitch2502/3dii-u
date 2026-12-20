// The software keyboard applet (services/apt.cpp) as a game sees it: the button, the text, and the game's own look at the text.
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include "swkbd.h"
using u8 = uint8_t;
using u16 = uint16_t;
using u32 = uint32_t;
using s32 = int32_t;
#define LOG(...) ((void)0)
namespace kernel {
struct Object { virtual ~Object() = default; };
using ObjPtr = std::shared_ptr<Object>;
struct SharedMem : Object { u32 size = 0, backing = 0; };
struct Parameter { u32 sender = 0, dest = 0x300, signal = 0; ObjPtr object; std::vector<u8> buffer; };
using Lock = std::lock_guard<std::mutex>;
std::mutex kmutex;
u8 ram[0x2000];
std::vector<Parameter> sent;
u32 le32(u32 v) { return v; }
u16 r16(u32 a) { u16 v; memcpy(&v, ram + a, 2); return v; }
u32 r32(u32 a) { u32 v; memcpy(&v, ram + a, 4); return v; }
void w16(u32 a, u16 v) { memcpy(ram + a, &v, 2); }
void send_parameter(Parameter p) { sent.push_back(std::move(p)); }
void run_when_quiescent(std::function<void()> f) { f(); }
void schedule_async() {}
#include "swkbd_applet.inc"
}
#include "swkbd_finish.inc"
using namespace kernel;

static u32 word(const std::vector<u8> &c, u32 o) { u32 v; memcpy(&v, &c[o], 4); return v; }
static std::shared_ptr<SharedMem> mem_;

static void start(u32 buttons, u32 filters) {
    sent.clear();
    std::vector<u8> cfg(0x400);
    const u32 last = buttons - 1, none = ~0u;
    memcpy(&cfg[4], &last, 4);
    memcpy(&cfg[0x18], &filters, 4);
    cfg[0x20] = 16;
    memcpy(&cfg[0x120], &none, 4);
    memcpy(&cfg[0x144], &none, 4);
    assert(!swkbd_run(0x401, cfg, mem_) && swkbd::pending(nullptr));
}
static std::string text() {
    std::u16string s;
    for (u32 a = mem_->backing; r16(a); a += 2) s += (char16_t)r16(a);
    return utf8(s);
}
static void answer(u32 result, const char16_t *why) {  // the game's reply, in its own memory
    std::vector<u8> cfg = sent.back().buffer;
    memcpy(&cfg[0x14C], &result, 4);
    for (u32 i = 0; why[i]; i++) memcpy(&cfg[0x150 + 2 * i], &why[i], 2);
    memcpy(ram + 0x1000, cfg.data(), cfg.size());
    sent.clear();
    swkbd_answer(0x1000, (u32)cfg.size());
}

int main() {
    mem_ = std::make_shared<SharedMem>();
    mem_->size = 0x800;
    mem_->backing = 0x100;

    start(2, 0);
    swkbd::finish("Hello", true);
    assert(sent.size() == 1 && sent[0].signal == 10 && word(sent[0].buffer, 0x138) == 2 && word(sent[0].buffer, 0x144) == 0);
    assert(sent[0].buffer[0x148] == 5 && text() == "Hello" && !swkbd::pending(nullptr));
    swkbd_answer(0x1000, 0x400);  // nothing asked for it
    assert(sent.size() == 1);

    start(2, 0x3F);  // cancelled: no text, and the game isn't asked
    swkbd::finish("", false);
    assert(sent.size() == 1 && sent[0].signal == 10 && word(sent[0].buffer, 0x138) == 1 && word(sent[0].buffer, 0x144) == ~0u);
    assert(!sent[0].buffer[0x148]);

    start(2, 0x3F);  // refused, then fine
    swkbd::finish("12", true);
    assert(sent.size() == 1 && sent[0].signal == 5 && text() == "12" && !swkbd::pending(nullptr));
    answer(2, u"Letters only");
    swkbd::Request again;
    assert(sent.empty() && swkbd::pending(&again) && again.refused && again.hint == "Letters only" && again.initial == "12");
    swkbd::finish("Ab", true);
    assert(sent.size() == 1 && sent[0].signal == 5);
    answer(0, u"");
    assert(sent.size() == 1 && sent[0].signal == 10 && word(sent[0].buffer, 0x138) == 2 && text() == "Ab" && !swkbd::pending(nullptr));

    start(1, 0x20);  // the game closes it
    swkbd::finish("x", true);
    answer(1, u"");
    assert(sent.size() == 1 && sent[0].signal == 10 && word(sent[0].buffer, 0x138) == 30);
    puts("Software keyboard applet: buttons, cancelled text, the game's own check passed");
}
