"""Exercise production quit storage requests with an injected clock and FS worker."""
from pathlib import Path
import os
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools' / 'win'))
import build3ds


def function(source, signature):
    start = source.index(signature)
    brace = source.index('{', start)
    depth, end = 1, brace + 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[start:end]


frontend = (ROOT / 'port/wiiu/frontend_wiiu.cpp').read_text()
code = r'''
#undef NDEBUG
#include <algorithm>
#include <atomic>
#include <cassert>
#include <functional>
#include <string>
using u32 = unsigned;
using OSTime = long long;
static std::atomic<u32> card_sync_requested{0}, card_sync_completed{0};
static OSTime now;
static bool pending;
static bool in_flight;
static unsigned timeouts, stream_flushes, locks;
static std::function<void()> sleep_hook, log_hook, save_hook;
static std::string calls;
OSTime OSGetSystemTime() { return now; }
OSTime OSMillisecondsToTicks(unsigned ms) { return ms; }
void OSSleepTicks(OSTime ticks) { now += ticks; if (sleep_hook) sleep_hook(); }
void OSReport(const char *, ...) { ++timeouts; }
void rt_log_sync() { calls += 'L'; if (log_hook) log_hook(); }
int test_fflush(void *all) { assert(!all && locks == 1); ++stream_flushes; calls += 'F'; return 0; }
#define fflush test_fflush
namespace wiiu {
void fs_begin(u32) { assert(!locks); ++locks; }
void fs_end() { assert(locks == 1); --locks; }
void gfx_write_misses() { assert(locks == 1); calls += 'G'; }
void save_flush(bool force) { assert(force && !locks); calls += 'S'; if (save_hook) save_hook(); }
bool save_pending(bool include_in_flight = false) { return pending || (include_in_flight && in_flight); }
}
'''
code += function(frontend, 'static void sync_card(') + '\n'
code += function(frontend, 'static bool let_card_catch_up(') + '\n'
code += r'''
int main() {
    sync_card(0);
    assert(card_sync_completed == 0 && calls == "LG" && stream_flushes == 0);

    // A request arriving during periodic I/O cannot be acknowledged by that I/O.
    log_hook = [] { card_sync_requested = 1; };
    sync_card(0);
    assert(card_sync_completed == 0);
    log_hook = nullptr;
    sync_card(1);
    assert(card_sync_completed == 1 && stream_flushes == 1);

    // Nor can a new request be cleared by a previous explicit sync.
    log_hook = [] { card_sync_requested = 2; };
    sync_card(1);
    assert(card_sync_requested == 2 && card_sync_completed == 1);
    log_hook = nullptr;
    sync_card(2);
    assert(card_sync_completed == 2);

    unsigned attempts = 0;
    pending = true;
    save_hook = [&] { pending = ++attempts < 3; };
    sleep_hook = [] { sync_card(card_sync_requested.load()); };
    now = 0;
    assert(let_card_catch_up());
    assert(attempts == 3 && now == 15 && timeouts == 0);
    assert(card_sync_completed == card_sync_requested);

    // A blocked worker never calls back. The frontend still has a deadline.
    sleep_hook = nullptr;
    now = 0;
    let_card_catch_up();
    assert(now == 3000 && timeouts == 1);
    in_flight = true;
    now = 0;
    let_card_catch_up();
    assert(now == 30000 && timeouts == 2);
    // Storage that never answered gets no second half minute at the end of closing; with nothing to save, no longer than before.
    now = 0;
    assert(!let_card_catch_up(3000) && now == 3000 && timeouts == 3);
    in_flight = false;
    now = 0;
    assert(!let_card_catch_up() && now == 3000 && timeouts == 4);
    assert(card_sync_completed != card_sync_requested);
}
'''
out = Path(os.environ.get('THREEDII_CARD_TEST_OUT', Path(build3ds.WORK) / 'selftest/card_sync'))
out.mkdir(parents=True, exist_ok=True)
cpp, exe = out / 'card_sync.cpp', out / 'card_sync.exe'
cpp.write_text(code, encoding='utf-8')
subprocess.run([*build3ds.HOST_CXX, '-std=c++20', '-O1', str(cpp), '-o', str(exe)], check=True)
subprocess.run([str(exe)], check=True, timeout=10)
print('PASS: quit sync generations, failed-save retries, and 3/30-second storage deadlines')
