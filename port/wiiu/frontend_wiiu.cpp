// The Wii U frontend: guest threads share core 1 (the 2 MB L2), the GPU work runs on core 2, input and audio on core 0.
// VBlank timing mirrors runtime/frontend.cpp. Files: the game in the title's content, saves in the title's save storage on the console (save_storage.cpp); the log goes to the PC over the network (net_console.cpp).
#include <coreinit/context.h>
#include <coreinit/debug.h>
#include <coreinit/dynload.h>
#include <coreinit/event.h>
#include <coreinit/exception.h>
#include <coreinit/filesystem.h>
#include <coreinit/mutex.h>
#include <coreinit/thread.h>
#include <coreinit/systeminfo.h>
#include <coreinit/time.h>
#include <coreinit/title.h>
#include <coreinit/userconfig.h>
#include <gx2/display.h>
#include <gx2/event.h>
#include <proc_ui/procui.h>
#include <sysapp/launch.h>
#include <sysapp/title.h>
#include <sys/stat.h>
#include <malloc.h>
#include <nn/act.h>
#include <nn/save/save.h>
#include <padscore/kpad.h>
#include <padscore/wpad.h>
#include <unistd.h>
#include <vpad/input.h>
#include <whb/gfx.h>
#include <whb/proc.h>

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <csetjmp>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <mutex>
#include <new>
#include <string>

#include "audio/host.h"
#include "audio_iface.h"
#include "frontend.h"
#include "gpu_iface.h"
#include "kernel.h"
#include "loader.h"
#include "menu_shortcut.h"
#include "network_menu.h"
#include "overlay_pack.h"
#include "network_keyboard.h"
#include "network_settings.h"
#include "wup_update_guard.h"
#include "motion_input.h"
#include "motion_plus.h"
#include "button_map.h"
#include "remote_map.h"
#include "balance_board.h"
#include "gc_adapter.h"
#include "service.h"
#include "services/services.h"
#include "settings.h"
#include "save_backup.h"
#include "wiiu.h"
#include "physical_file.h"
#include "shader_compile.h"
#include "checkpoint.h"

static const char *const CONTENT_DIR = "fs:/vol/content";
void rt_log_sync();
static volatile bool want_dump, crash_pending;
static volatile u32 want_hang_dump;  // seconds without drawing, plus one
static std::atomic<u32> card_sync_requested{0}, card_sync_completed{0};
static volatile u32 idle_samples, all_samples;
static char crash_msg[512];

// How start-up went, in the log: only memory until the PC or the end of the game takes it
static OSTime trace_start;
static const char *volatile trace_stage = "before main";

// (measuring builds) the start, step by step, in sd:/3dii-u/<title id>/start.txt, each line written and closed at once from the first line of
// main on, before the log is up: a title that stops starting (a console's error 199-9999 on a new title) still says how far it got
static void start_mark(const char *what) {
    static bool done;
    if (!kMeasure || done) return;
    static char path[80];
    if (!path[0]) {
        char dir[64];
        snprintf(dir, sizeof dir, "fs:/vol/external01/3dii-u/%016llx", (unsigned long long)OSGetTitleID());
        mkdir("fs:/vol/external01/3dii-u", 0777);
        mkdir(dir, 0777);
        snprintf(path, sizeof path, "%s/start.txt", dir);
        remove(path);
    }
    if (FILE *f = fopen(path, "a")) {
        fprintf(f, "%u ms %s\n", (u32)OSTicksToMilliseconds(OSGetSystemTime() - trace_start), what);
        fclose(f);
    }
    done = !strcmp(what, "the game is drawing");
}

static void stage(const char *name) {
    trace_stage = name;
    const u32 elapsed = OSTicksToMilliseconds(OSGetSystemTime() - trace_start);
    OSReport("[3dii-u startup] %s at %u ms\n", name, elapsed);
    LOG("[stage] %s at %u ms\n", name, elapsed);
    start_mark(name);
}

static char last_note[80];
volatile u32 wiiu::last_vs, wiiu::last_ps;

void wiiu::note(const char *fmt, ...) {
    va_list a;
    va_start(a, fmt);
    vsnprintf(last_note, sizeof last_note, fmt, a);
    va_end(a);
    LOG("[note] %s\n", last_note);  // memory: this runs on threads that must never wait for the card
}

// On a console in the middle of a freeze, listing the SD card hung while the network and the OS carried on, so the file system is what to keep away from. Only one
// thread at a time goes near it, and never the ones that draw. The game's own reads and saves have to wait their turn; everything else waits on the card thread.
static OSMutex file_m;
static volatile u32 file_op;
static volatile OSTime file_since;

void wiiu::fs_begin(u32 op) {
    const OSTime wait_started = kMeasure ? OSGetSystemTime() : 0;
    OSLockMutex(&file_m);
    const OSTime acquired = OSGetSystemTime();
    file_since = acquired;
    file_op = op;
    if (kMeasure) {
        const u32 waited = (u32)OSTicksToMilliseconds(acquired - wait_started);
        if (waited >= 16) LOG("[fs] operation %04x waited %u ms for storage\n", op, waited);
    }
}

void wiiu::fs_end() {
    file_op = 0;
    OSUnlockMutex(&file_m);
}

// The game's RomFS reads (fs.cpp's FsIo 0x0802) only wait for each other: the card thread holds file_m for as long as a save takes to write out and flush
// (6 s for Tomodachi Life's 2 MB saves, 0.4-1.2 s for Bowser's Inside Story's), and loading waited all that time (2026-11-08). The content is read only and on
// another device than the saves. The freeze that once made every file call take turns was the FTP plugin's heap lock, not the file system.
static OSMutex romfs_m;
void wiiu::romfs_begin() { OSLockMutex(&romfs_m); }
void wiiu::romfs_end() { OSUnlockMutex(&romfs_m); }

// Each game keeps its saves and logs in its own title's save storage, on the console wherever the game is installed
const std::string &wiiu::data_dir() {
    static const std::string dir = "fs:/vol/save/common";
    return dir;
}

volatile bool wiiu::log_soon;
std::string g_save_base;  // set at the start of main: files can't be read any earlier
char **g_argv;
std::string g_start_game;

static OSEvent gpu_event;  // an event, not a timed condition wait: see tq_event in kernel.cpp

namespace kernel {
extern const char *g_live_path;
void frontend_wake() { OSSignalEvent(&gpu_event); }
}  // namespace kernel
void frontend_live_text(const std::string &) {}
// A route's "KEY quit" quits as choosing Quit in the options menu does. Cemu has no Wii U Menu to leave for, so there the main loop ends
// itself, as if the system had said so: what a game does as it closes then runs in a check too.
static volatile bool route_quit;
void frontend_live_key(const std::string &key) {  // a route's "KEY <name>"
    if (key == "menu") wiiu::menu_input(0, true);
    static const std::pair<const char *, u32> k_menu[] = {{"up", VPAD_BUTTON_UP}, {"down", VPAD_BUTTON_DOWN}, {"left", VPAD_BUTTON_LEFT}, {"right", VPAD_BUTTON_RIGHT},
                                                          {"a", VPAD_BUTTON_A}, {"b", VPAD_BUTTON_B}, {"l", VPAD_BUTTON_L}, {"r", VPAD_BUTTON_R}, {"x", VPAD_BUTTON_X}};
    for (const auto &[name, button] : k_menu)
        if (key == name && wiiu::menu_open()) wiiu::menu_input(button, false);
    if (key != "quit") return;
    if (wiiu::debug_flag("cemu")) route_quit = true;
    else wiiu::menu_quit_now();
}
namespace onescreen {
u32 host_mask(const char *) { return 0; }
}  // namespace onescreen

void frontend_init() {
    OSInitEvent(&gpu_event, FALSE, OS_EVENT_MODE_AUTO);
    gpu::init();
    audio::init();
}

static OSThread *spawn(OSThreadEntryPointFn fn, int core, int prio, u32 stack_size, const char *name) {
    auto *t = (OSThread *)memalign(16, sizeof(OSThread));
    void *stack = memalign(16, stack_size);
    const OSThreadAttributes attr = core < 0 ? OS_THREAD_ATTRIB_AFFINITY_ANY : core == 0 ? OS_THREAD_ATTRIB_AFFINITY_CPU0 : core == 1 ? OS_THREAD_ATTRIB_AFFINITY_CPU1 : OS_THREAD_ATTRIB_AFFINITY_CPU2;
    if (!OSCreateThread(t, fn, 0, nullptr, (u8 *)stack + stack_size, stack_size, prio, attr)) FATAL("cannot create thread %s\n", name);
    OSSetThreadName(t, name);
    OSResumeThread(t);
    return t;
}

static volatile bool quitting, gpu_parked, audio_parked, gfx_may_close, gpu_done;
static OSEvent video_job, video_done;
static OSMutex video_mutex;
static void (*video_work)(void *);
static void *video_context;
static std::atomic<bool> video_worker_enabled{false};

void wiiu::set_video_worker(bool enabled) { video_worker_enabled.store(enabled); }

static int video_thread(int, void *) {
    for (;;) {
        OSWaitEvent(&video_job);
        video_work(video_context);
        OSSignalEvent(&video_done);
    }
    return 0;
}

bool wiiu::video_conversion_worker(void (*work)(void *), void *context) {
    if (!video_worker_enabled.load()) return false;
    // Called outside the guest kernel lock. The caller's context stays alive
    // until conversion completes; serialize requests before publishing it.
    OSLockMutex(&video_mutex);
    video_work = work;
    video_context = context;
    OSSignalEvent(&video_job);
    OSWaitEvent(&video_done);
    OSUnlockMutex(&video_mutex);
    return true;
}
static volatile bool gpu_pause, foreground_back;
#ifdef LAYTON_PROF
extern "C" BOOL GfxHeapInitMEM1();
extern "C" BOOL GfxHeapDestroyMEM1();
extern "C" void *GfxHeapAllocMEM1(uint32_t, uint32_t);
extern "C" void GfxHeapFreeMEM1(void *);
#endif

namespace gpu {
extern bool gx2_skip_pass;
}
static volatile bool home_slow;  // on_release's stack is small, so the watchdog does its logging
static volatile int home_release_ms = -1;

// The system is taking the GPU back, for the HOME Menu or for good: stop using it first. ProcUI waits for this before it goes on.
// This runs on the GPU thread's core with a higher priority than WHB's own callback, which frees the screens' memory and waits for the GPU from a thread that can stop the GPU thread
// anywhere, even in the middle of a command. On a console both used to run while the game kept drawing, and the GPU thread was still at it when GX2 went away a second later.
static uint32_t on_release(void *) {
    wiiu::camera_pause(true);
    const OSTime t0 = OSGetSystemTime();
    foreground_back = false;
    kernel::gx_hold = true;
    gpu::gx2_skip_pass = true;  // what's left of the list it's on only sets registers
    gpu_pause = true;
    for (int i = 0; i < 500 && !gpu_parked; i++) {
        OSSleepTicks(OSMillisecondsToTicks(2));
        if (i == 100) home_slow = !gpu_parked;
    }
    home_release_ms = (int)OSTicksToMilliseconds(OSGetSystemTime() - t0);
    return 0;
}

// Closing, step by step: each has its own time limit, and past it the watchdog ends the process. A step that never came back left the console
// at a Wii U Menu that loads for ever, with holding the power button as the only way out (issues #18, #35, #254, #404, #429, #486).
static const char *volatile quit_step;
static std::atomic<OSTime> quit_limit{0};
static void closing(const char *step, u32 seconds) {
    quit_step = step;
    quit_limit.store(OSGetSystemTime() + OSSecondsToTicks(seconds));
    OSReport("[3dii-u quit] %s\n", step);
}

static uint32_t on_acquire(void *) {
    wiiu::camera_pause(false);
    foreground_back = true;
    return 0;
}

// on_exception sends the GPU thread here if GX2 went away under it anyway
static jmp_buf gpu_restart;
static volatile bool gpu_tripped;
static void gpu_trip() {
    gpu_tripped = true;
    longjmp(gpu_restart, 1);
}

// Opt-in hardware sample. Keep timing and reporting on the GPU thread.
static bool perf_trace;
static bool cpu_summary;  // per-title diagnostic marker; heavy kernel tracing remains opt-in
static std::atomic<bool> av_timing{false};
void wiiu::set_av_timing(bool on) { av_timing.store(on, std::memory_order_relaxed); }
bool wiiu::av_timing_enabled() { return av_timing.load(std::memory_order_relaxed); }
static std::atomic<OSTime> diagnostics_deadline{0};
void wiiu::set_diagnostics_level(u32 level) {
    level = std::min(level, 3u);
    kernel::set_diagnostics_level(level);
    set_av_timing(level != 0);
    gfx_set("cputime", level >= 2 || (cpu_summary && level != 0));
    gfx_set("gputime", level >= 3);
    diagnostics_deadline.store(level >= 2 ? OSGetSystemTime() + OSSecondsToTicks(10) : 0);
    LOG("[diag] level %u: summaries %u, all-thread/SVC/CPU timing %u, GPU stamps %u; detailed capture expires after 10 seconds\n",
        level, level != 0, level >= 2, level >= 3);
}

static void report_gpu_timing(OSTime begin) {
    static OSTime start, last_flip;
    static u64 previous_flips;
    static u32 count, longest_gap, longest_pump;
    const OSTime now = OSGetSystemTime();
    const u64 flips = wiiu::gfx_flips();
    if (!start) { start = last_flip = now; previous_flips = flips; return; }
    if (flips != previous_flips) {
        if (last_flip)
            longest_gap = std::max(longest_gap, (u32)OSTicksToMicroseconds(now - last_flip));
        last_flip = now;
        count += (u32)(flips - previous_flips);
        previous_flips = flips;
    }
    longest_pump = std::max(longest_pump, (u32)OSTicksToMicroseconds(now - begin));
    if (now - start < OSSecondsToTicks(2)) return;
    const auto elapsed = (u32)OSTicksToMilliseconds(now - start);
    LOG("[perf] presents=%u window_ms=%u max_present_gap_us=%u max_gpu_work_us=%u\n",
        count, elapsed, longest_gap, longest_pump);
    OSReport("[3dii-u perf] presents=%u window_ms=%u max_present_gap_us=%u max_gpu_work_us=%u\n",
        count, elapsed, longest_gap, longest_pump);
    start = now;
    count = longest_gap = longest_pump = 0;
}

// WHB sizes and hands over the GamePad's picture for the mode the system is in as the game starts. With the GamePad off then, there was no
// picture for it, and one switched on later showed scrambled memory (issue #97). One GamePad is always counted on, as Wii U games do.
extern "C" GX2DrcRenderMode __real_GX2GetSystemDRCMode();
extern "C" GX2DrcRenderMode __wrap_GX2GetSystemDRCMode() {
    const GX2DrcRenderMode mode = __real_GX2GetSystemDRCMode();
    return mode == GX2_DRC_RENDER_MODE_DISABLED ? GX2_DRC_RENDER_MODE_SINGLE : mode;
}

static int gpu_thread(int, void *) {
    wiiu::profile_this_core();
    wiiu::gfx_thread_init();
    stage("gpu thread ready");
    setjmp(gpu_restart);
    bool drained = false;
    while (!quitting) {
        const OSTime deadline = diagnostics_deadline.load();
        if (deadline && OSGetSystemTime() >= deadline) {
            // Expensive probes run only for a bounded sample. The summaries
            // stay active so the before/after measurements remain available.
            wiiu::set_diagnostics_level(1);
            kernel::diagnostics_report();
            wiiu::gfx_report();
        }
        if (gpu_pause) {
            if (gpu_tripped) LOG("[home] the GPU thread was still drawing when GX2 went away\n");
            else { wiiu::gfx_shutdown(); drained = true; }
            gpu_tripped = false;
            gpu_parked = true;
            while (gpu_pause && !quitting) OSSleepTicks(OSMillisecondsToTicks(2));
            if (quitting) break;
            wiiu::gfx_reacquire();
            gpu_parked = false;
            drained = false;
            continue;
        }
        // quiet: two milliseconds went by with nothing asked of the GPU, and nothing came in at the last moment either, which is when a
        // finished frame may be shown
        const bool waited = !OSWaitEventWithTimeout(&gpu_event, 2000000);  // nanoseconds
        const u64 done = kernel::gx_stats.cmdlists + kernel::gx_stats.transfers;
        const bool timed = perf_trace || av_timing.load(std::memory_order_relaxed);
        const OSTime t0 = (kMeasure || timed) ? OSGetSystemTime() : 0;
        {
            checkpoint::Scope state_lock(checkpoint::gate());
            kernel::gsp_process_gx();
            if (!gpu_pause) wiiu::gfx_pump(waited && done == kernel::gx_stats.cmdlists + kernel::gx_stats.transfers);
        }
#ifdef RECOMP_RESUMABLE
        checkpoint::pump(); // never upgrade a reader into an exclusive capture
#endif
        if (kMeasure || timed) wiiu::gfx_note_busy((u32)OSTicksToMicroseconds(OSGetSystemTime() - t0));
        if (timed) report_gpu_timing(t0);
        if (cpu_summary && av_timing.load(std::memory_order_relaxed)) {
            static OSTime report_at;
            const OSTime now = OSGetSystemTime();
            if (now >= report_at) {
                wiiu::gfx_report();
                report_at = now + OSSecondsToTicks(2);
            }
        }
    }
    if (!gpu_parked) { wiiu::gfx_shutdown(); drained = true; }
    if (kMeasure && drained) wiiu::gfx_report_final();
    gpu_parked = true;
    // GX2 has to close on the core it started on, once the system has taken the foreground back
    while (!gfx_may_close) OSSleepTicks(OSMillisecondsToTicks(2));
    WHBGfxShutdown();
    gpu_done = true;
    return 0;
}

// The buttons that work as a 3DS's (button_map.h), in the GamePad's bits and in a Pro Controller's
static constexpr struct { buttons::Key key; u32 pad, pro; } k_keys[] = {
    {buttons::A, VPAD_BUTTON_A, WPAD_PRO_BUTTON_A},          {buttons::B, VPAD_BUTTON_B, WPAD_PRO_BUTTON_B},
    {buttons::X, VPAD_BUTTON_X, WPAD_PRO_BUTTON_X},          {buttons::Y, VPAD_BUTTON_Y, WPAD_PRO_BUTTON_Y},
    {buttons::Plus, VPAD_BUTTON_PLUS, WPAD_PRO_BUTTON_PLUS}, {buttons::Minus, VPAD_BUTTON_MINUS, WPAD_PRO_BUTTON_MINUS},
    {buttons::L, VPAD_BUTTON_L, WPAD_PRO_BUTTON_L},          {buttons::R, VPAD_BUTTON_R, WPAD_PRO_BUTTON_R},
    {buttons::ZL, VPAD_BUTTON_ZL, WPAD_PRO_BUTTON_ZL},       {buttons::ZR, VPAD_BUTTON_ZR, WPAD_PRO_BUTTON_ZR},
    {buttons::Up, VPAD_BUTTON_UP, WPAD_PRO_BUTTON_UP},       {buttons::Down, VPAD_BUTTON_DOWN, WPAD_PRO_BUTTON_DOWN},
    {buttons::Left, VPAD_BUTTON_LEFT, WPAD_PRO_BUTTON_LEFT}, {buttons::Right, VPAD_BUTTON_RIGHT, WPAD_PRO_BUTTON_RIGHT},
};
static_assert(std::size(k_keys) == buttons::kKeys);
static void press_as_3ds(buttons::Kind kind, u32 hold, bool extra_pad, buttons::Pressed &to) {
    u32 held = 0;
    for (const auto &k : k_keys)
        if (hold & (kind == buttons::GamePad ? k.pad : k.pro)) held |= buttons::bit(k.key);
    buttons::press(g_settings.buttons[kind], held, extra_pad, to);
}
static buttons::Kind remote_kind(const KPADStatus &ks) {
    switch (ks.extensionType) {
    case WPAD_EXT_NUNCHUK: case WPAD_EXT_MPLUS_NUNCHUK: return buttons::Nunchuk;
    case WPAD_EXT_CLASSIC: case WPAD_EXT_MPLUS_CLASSIC: return buttons::Classic;
    default: return buttons::Sideways;
    }
}

// A Wii Remote, with a Nunchuk or a Classic Controller or alone, as the Pro Controller it stands in for (players asked, 2026-12-17): its
// buttons in a Pro Controller's bits and its sticks, so press_as_3ds, the menu and the rest take it as they take one. False for a controller
// that isn't one of these (a Pro Controller, a Balance Board, a guitar).
// - With a Nunchuk, held upright: the Nunchuk's stick is the Circle Pad, A and B are A and B, 1 and 2 are X and Y, Z and C are L and R.
// - With a Classic Controller (Pro): its buttons are a Pro Controller's (remote_map.h).
// - Alone, held sideways as for an NES game: the D-pad turned with it, 2 and 1 are A and B, A and B are X and Y.
// + and - are START and SELECT. Holding both opens the options menu (menu_chord), which these have no other button for: HOME is the console's.
// a_touches: its A touches the bottom screen where its pointer is (pointer_to_bottom), and isn't a button.
static_assert(remote::kHome == WPAD_CLASSIC_BUTTON_HOME && remote::kPlus == WPAD_CLASSIC_BUTTON_PLUS && remote::kMinus == WPAD_CLASSIC_BUTTON_MINUS &&
              remote::kPlus == WPAD_PRO_BUTTON_PLUS && remote::kMinus == WPAD_PRO_BUTTON_MINUS);
static bool remote_as_pro(const KPADStatus &ks, u32 &hold, float &x, float &y, float &rx, float &ry, bool a_touches = false) {
    const u32 h = ks.hold & ~(a_touches ? (u32)WPAD_BUTTON_A : 0u);
    hold = 0;
    x = y = rx = ry = 0;
    auto map = [&](u32 from, u32 to) { if (h & from) hold |= to; };
    switch (ks.extensionType) {
    case WPAD_EXT_NUNCHUK:
    case WPAD_EXT_MPLUS_NUNCHUK:
        map(WPAD_BUTTON_UP, WPAD_PRO_BUTTON_UP), map(WPAD_BUTTON_DOWN, WPAD_PRO_BUTTON_DOWN);
        map(WPAD_BUTTON_LEFT, WPAD_PRO_BUTTON_LEFT), map(WPAD_BUTTON_RIGHT, WPAD_PRO_BUTTON_RIGHT);
        map(WPAD_BUTTON_A, WPAD_PRO_BUTTON_A), map(WPAD_BUTTON_B, WPAD_PRO_BUTTON_B);
        map(WPAD_BUTTON_1, WPAD_PRO_BUTTON_X), map(WPAD_BUTTON_2, WPAD_PRO_BUTTON_Y);
        map(WPAD_BUTTON_Z, WPAD_PRO_BUTTON_L), map(WPAD_BUTTON_C, WPAD_PRO_BUTTON_R);
        x = ks.nunchuk.stick.x, y = ks.nunchuk.stick.y;
        break;
    case WPAD_EXT_CLASSIC:
    case WPAD_EXT_MPLUS_CLASSIC:
        hold = remote::classic_buttons(ks.classic.hold);
        x = ks.classic.leftStick.x, y = ks.classic.leftStick.y;
        rx = ks.classic.rightStick.x, ry = ks.classic.rightStick.y;
        break;
    case WPAD_EXT_CORE:
    case WPAD_EXT_MPLUS:
        map(WPAD_BUTTON_UP, WPAD_PRO_BUTTON_LEFT), map(WPAD_BUTTON_DOWN, WPAD_PRO_BUTTON_RIGHT);  // sideways, the D-pad on the left
        map(WPAD_BUTTON_LEFT, WPAD_PRO_BUTTON_DOWN), map(WPAD_BUTTON_RIGHT, WPAD_PRO_BUTTON_UP);
        map(WPAD_BUTTON_2, WPAD_PRO_BUTTON_A), map(WPAD_BUTTON_1, WPAD_PRO_BUTTON_B);
        map(WPAD_BUTTON_A, WPAD_PRO_BUTTON_X), map(WPAD_BUTTON_B, WPAD_PRO_BUTTON_Y);
        break;
    default:
        return false;
    }
    if (ks.extensionType != WPAD_EXT_CLASSIC && ks.extensionType != WPAD_EXT_MPLUS_CLASSIC)
        map(WPAD_BUTTON_PLUS, WPAD_PRO_BUTTON_PLUS), map(WPAD_BUTTON_MINUS, WPAD_PRO_BUTTON_MINUS);
    return true;
}

static bool remote_is_remote(const KPADStatus &ks) {
    switch (ks.extensionType) {
    case WPAD_EXT_CORE: case WPAD_EXT_NUNCHUK: case WPAD_EXT_CLASSIC:
    case WPAD_EXT_MPLUS: case WPAD_EXT_MPLUS_NUNCHUK: case WPAD_EXT_MPLUS_CLASSIC:
        return true;
    default:
        return false;
    }
}

// A Wii MotionPlus, or a Wii Remote Plus's own, gives the 3DS's gyro: KPAD reads it once asked to. When, and why in the Nunchuk's mode: motion_plus.h.
static void motion_plus(int ch, u8 type) {
    static MotionPlus state[4];
    bool nunchuk_data = false;
    if (type == WPAD_EXT_MPLUS_NUNCHUK) {
        KPADUnifiedWpadStatus raw{};
        KPADGetUnifiedWpadStatus((KPADChan)ch, &raw, 1);
        constexpr u8 both = WPAD_MPLS_STATUS_ATTACHED | WPAD_MPLS_STATUS_EXT_VALID;
        const auto *plus = (const WPADStatusMotionPlus *)&raw;
        nunchuk_data = raw.format == WPAD_FMT_MPLUS && (plus->status & both) == both;
    }
    const MotionPlus::Do act = state[ch].step(type, nunchuk_data, (u32)OSTicksToMilliseconds(OSGetSystemTime()));
    if (act == MotionPlus::NOTHING) return;
    static void *work = [] {
        void *w = memalign(64, KPADGetMplsWorkSize());
        if (w) KPADSetMplsWorkarea(w);
        return w;
    }();
    if (!work) return;
    LOG("[pad] controller %d: MotionPlus %s (type %02x)\n", ch + 1, act == MotionPlus::ON ? "on" : "off", type);
    if (act == MotionPlus::ON) KPADEnableMpls((KPADChan)ch, WPAD_MPLS_MODE_MPLS_NUNCHUK);
    else KPADDisableMpls((KPADChan)ch);
}

// A Wii Remote's motion as the 3DS's (motion_input): pointing at the TV with a Nunchuk, sideways alone (remote_map.h). Its accelerometer is in every Wii Remote; the gyro only with MotionPlus
// (motion_plus), else none. A Wii Remote with a Classic Controller lies aside: false, and the GamePad's motion stays.
static bool remote_motion(const KPADStatus &ks, s16 (&accel)[3], s16 (&gyro)[3]) {
    struct V { float x, y, z; };
    const u8 e = ks.extensionType;
    if (e == WPAD_EXT_CLASSIC || e == WPAD_EXT_MPLUS_CLASSIC) return false;
    const bool mpls = e == WPAD_EXT_MPLUS || e == WPAD_EXT_MPLUS_NUNCHUK;
    const V a{ks.acc.x, ks.acc.y, ks.acc.z}, g = mpls ? V{ks.mplus.vel.x, ks.mplus.vel.y, ks.mplus.vel.z} : V{0, 0, 0};
    const bool alone = e == WPAD_EXT_CORE || e == WPAD_EXT_MPLUS;
    auto turn = [&](const V &v) { return alone ? remote::sideways(v) : remote::upright(v); };
    wiiu::motion_input(turn(a), turn(g), accel, gyro);
    return true;
}

// The Wii Balance Board as the 3DS's motion, while someone stands on it: leaning tips and turns it (balance_board.h). Both its tilt and its
// gyro, in place of the Wii Remote's and the GamePad's: a GamePad left lying said the 3DS lay still, which a game steered by tilting goes by
// (Fluidity, issue 470). false when nobody stands on it.
static bool board_motion(const KPADStatus &ks, s16 (&accel)[3], s16 (&gyro)[3]) {
    const double *w = ks.balance.weights;
    static board::Reader reader;
    static board::Posture held;
    static OSTime last_read, last_report;
    const OSTime now = OSGetSystemTime();
    const double seconds = last_read ? std::clamp(OSTicksToMicroseconds(now - last_read) / 1e6, 0.0, 0.1) : 0;
    last_read = now;
    const board::Lean l = reader.read(w, seconds);
    if (l.on) held.step(l, seconds);
    else held = {};
    if (OSTicksToMilliseconds(now - last_report) > 2000) {  // for tuning on the console: what it reads
        last_report = now;
        LOG("[board] %s, right %.2f forward %.2f, middle %.2f %.2f, empty %.1f (%.1f %.1f %.1f %.1f)\n", !l.on ? "empty" : reader.ready() ? "stood on" : "finding the middle",
            l.right, l.forward, reader.middle_right, reader.middle_forward, reader.least, w[0], w[1], w[2], w[3]);
    }
    if (!l.on) return false;
    struct V { float x, y, z; };
    wiiu::motion_input(V{held.accel[0], held.accel[1], held.accel[2]}, V{held.gyro[0], held.gyro[1], held.gyro[2]}, accel, gyro);
    return true;
}

// A GameCube controller (gc_adapter.h) as a Pro Controller: A, B, X, Y and the D-pad as they are, L and R (pressed or pushed far), START
// as START, Z as SELECT, the C-stick as the New 3DS's. START and Z together open the options menu, as + and - do on a Wii Remote.
static u32 gc_as_pro(const gc::Pad &p) {
    static constexpr struct { u16 from; u32 to; } k_map[] = {
        {gc::A, WPAD_PRO_BUTTON_A},       {gc::B, WPAD_PRO_BUTTON_B},         {gc::X, WPAD_PRO_BUTTON_X},
        {gc::Y, WPAD_PRO_BUTTON_Y},       {gc::UP, WPAD_PRO_BUTTON_UP},       {gc::DOWN, WPAD_PRO_BUTTON_DOWN},
        {gc::LEFT, WPAD_PRO_BUTTON_LEFT}, {gc::RIGHT, WPAD_PRO_BUTTON_RIGHT}, {gc::L, WPAD_PRO_BUTTON_L},
        {gc::R, WPAD_PRO_BUTTON_R},       {gc::START, WPAD_PRO_BUTTON_PLUS},  {gc::Z, WPAD_PRO_BUTTON_MINUS},
    };
    u32 hold = 0;
    for (const auto &m : k_map)
        if (p.buttons & m.from) hold |= m.to;
    return hold;
}

// Its buttons as the GamePad's for the options menu, keyboard and Mii selector.
static u32 pro_as_gamepad(u32 t) {
    u32 v = 0;
    if (t & WPAD_PRO_BUTTON_STICK_L) v |= VPAD_BUTTON_STICK_L;
    if (t & WPAD_PRO_BUTTON_STICK_R) v |= VPAD_BUTTON_STICK_R;
    if (t & WPAD_PRO_TRIGGER_ZL) v |= VPAD_BUTTON_ZL;
    if (t & WPAD_PRO_TRIGGER_ZR) v |= VPAD_BUTTON_ZR;
    if (t & WPAD_PRO_TRIGGER_L) v |= VPAD_BUTTON_L;
    if (t & WPAD_PRO_TRIGGER_R) v |= VPAD_BUTTON_R;
    if (t & WPAD_PRO_BUTTON_A) v |= VPAD_BUTTON_A;
    if (t & WPAD_PRO_BUTTON_B) v |= VPAD_BUTTON_B;
    if (t & WPAD_PRO_BUTTON_X) v |= VPAD_BUTTON_X;
    if (t & WPAD_PRO_BUTTON_Y) v |= VPAD_BUTTON_Y;
    if (t & WPAD_PRO_BUTTON_PLUS) v |= VPAD_BUTTON_PLUS;
    if (t & WPAD_PRO_BUTTON_MINUS) v |= VPAD_BUTTON_MINUS;
    if (t & WPAD_PRO_BUTTON_UP) v |= VPAD_BUTTON_UP;
    if (t & WPAD_PRO_BUTTON_DOWN) v |= VPAD_BUTTON_DOWN;
    if (t & WPAD_PRO_BUTTON_LEFT) v |= VPAD_BUTTON_LEFT;
    if (t & WPAD_PRO_BUTTON_RIGHT) v |= VPAD_BUTTON_RIGHT;
    return v;
}

static u32 overlay_combo;

static void load_overlay_combo() {
    constexpr menu_shortcut::Button buttons[] = {
        {"L", VPAD_BUTTON_L}, {"R", VPAD_BUTTON_R}, {"ZL", VPAD_BUTTON_ZL}, {"ZR", VPAD_BUTTON_ZR},
        {"L Stick", VPAD_BUTTON_STICK_L}, {"R Stick", VPAD_BUTTON_STICK_R},
        {"A", VPAD_BUTTON_A}, {"B", VPAD_BUTTON_B}, {"X", VPAD_BUTTON_X}, {"Y", VPAD_BUTTON_Y},
        {"Plus", VPAD_BUTTON_PLUS}, {"Minus", VPAD_BUTTON_MINUS}, {"D-Pad Up", VPAD_BUTTON_UP},
        {"D-Pad Down", VPAD_BUTTON_DOWN}, {"D-Pad Left", VPAD_BUTTON_LEFT}, {"D-Pad Right", VPAD_BUTTON_RIGHT},
    };
    if (FILE *f = fopen((std::string(CONTENT_DIR) + "/menu_shortcut.txt").c_str(), "rb")) {
        char data[40];
        const size_t size = fread(data, 1, sizeof data, f);
        if (!ferror(f) && size < sizeof data) {
            std::string_view chord(data, size);
            while (!chord.empty() && (chord.back() == '\n' || chord.back() == '\r')) chord.remove_suffix(1);
            overlay_combo = menu_shortcut::parse(chord, buttons);
        }
        fclose(f);
    }
}

static bool overlay_pressed(u32 down, u32 held) {
    if (overlay_combo) return menu_shortcut::pressed(overlay_combo, down, held);
    // A click of the left stick, which a 3DS game never asks for. ZL + ZR was the default too, but without a Circle Pad Pro they are the
    // game's L and R as well: drifting and using an item in Mario Kart 7 opened the menu. It can still be chosen as the shortcut.
    return (down & VPAD_BUTTON_STICK_L) != 0;
}

// The list is on the TV too, and every controller works it
bool mii_select_shown() { return true; }

static int hid_thread(int, void *) {
    wiiu::profile_this_core();
    // Debug aid: with a file named "autoplay" in the data folder, presses A and taps around the bottom screen by itself
    bool autoplay = false;
    if (FILE *f = fopen((wiiu::data_dir() + "/autoplay").c_str(), "rb")) {
        fclose(f);
        autoplay = true;
    }
    // Debug aid: with a file named "live.txt" in the data folder, plays the input commands in it (services/hid.cpp)
    static const std::string live_path = wiiu::data_dir() + "/live.txt";
    if (FILE *f = fopen(live_path.c_str(), "rb")) {
        fclose(f);
        kernel::g_live_path = live_path.c_str();
    }
    const bool hold_mii_picker = wiiu::debug_flag("hold_mii_picker");  // scripted capture of the picker itself
    // Pro Controllers beside the GamePad: what either holds counts, and the stick pushed further is the circle pad
    KPADInit();
    wiiu::gc_adapter_start();
    WPADEnableURCC(TRUE);
    WPADEnableWBC();  // the Wii Balance Board, whose leaning moves the 3DS (board_motion)
    u32 tick = 0;
    bool touch_was = false, leaving = false;
    VPADStatus st{};
    VPADTouchData cal{};
    // a Pro Controller's buttons, or a Wii Remote's as one (remote_as_pro), for the 4 controller channels; then the 4 ports of a GameCube
    // adapter (gc_as_pro)
    constexpr int kSlots = 8;
    u32 pad_held = 0, pro_hold[kSlots] = {};
    buttons::Kind kinds[kSlots] = {buttons::Pro, buttons::Pro, buttons::Pro, buttons::Pro, buttons::GameCube, buttons::GameCube, buttons::GameCube, buttons::GameCube};
    float pad_x = 0, pad_y = 0, pro_x[kSlots] = {}, pro_y[kSlots] = {};
    float pad_rx = 0, pad_ry = 0, pro_rx[kSlots] = {}, pro_ry[kSlots] = {};  // the right sticks: the C-stick
    s16 cx = 0, cy = 0;
    // What each channel's Wii Remote or Balance Board last said. They're asked more often than they send: with nothing new, the last still
    // counts. Without it the GamePad's motion came through in between, and the pointer and its touch went out and on (issue 470).
    KPADStatus last_read[4] = {};
    OSTime last_read_at[4] = {}, pointed_at = 0;
    remote::Steady pointer[4];
    bool chord[kSlots] = {};  // + and - held together there
    bool touch = false, remote_touching = false;  // remote_touching: the touch is the Wii Remote pointer's (pointer_to_bottom)
    u16 tx = 0, ty = 0;
    u16 network_px=0,network_py=0;
    bool network_touch=false;
    for (;;) {
        u32 presses = 0;  // the GamePad's way, from either, for the options menu
        bool toggle_menu = false;
        float network_ry = pad_ry;
        bool tap = false;  // a touch on the GamePad began, at px, py
        u16 px = 0, py = 0;
        bool pad_motion = false;  // a fresh GamePad sample: its motion, unless a Wii Remote's is used (remote_motion)
        s16 pad_accel[3] = {}, pad_gyro[3] = {};
        if (remote_touching) touch = false;  // last time's touch by the pointer: the GamePad's own reading or the pointer's anew
        VPADReadError err = VPAD_READ_SUCCESS;
        VPADRead(VPAD_CHAN_0, &st, 1, &err);
        if (err == VPAD_READ_INVALID_CONTROLLER) {  // no GamePad: nothing held on it
            pad_held = 0;
            pad_x = pad_y = pad_rx = pad_ry = 0;
            touch = touch_was = false;
            network_touch=false;
            wiiu::network_keyboard::no_gamepad();
            wiiu::mic_blow(false);
        }
        if (err == VPAD_READ_SUCCESS) {
            pad_held = st.hold;
            pad_rx = st.rightStick.x;
            pad_ry = st.rightStick.y;
            VPADStatus calibrated = st;  // the Wii U's keyboard takes touches in screen coordinates
            VPADGetTPCalibratedPoint(VPAD_CHAN_0, &calibrated.tpNormal, &st.tpNormal);
            wiiu::network_keyboard::input(calibrated);
            network_ry = st.rightStick.y;
            presses |= st.trigger;
            toggle_menu = overlay_pressed(st.trigger, st.hold);
            wiiu::mic_blow(st.hold & VPAD_BUTTON_STICK_R);
            pad_x = st.leftStick.x;
            pad_y = st.leftStick.y;
            s16 accel[3], gyro[3];
            wiiu::motion_input(st.accelerometer.acc, st.gyro, accel, gyro);
            memcpy(pad_accel, accel, sizeof accel);
            memcpy(pad_gyro, gyro, sizeof gyro);
            pad_motion = true;
            touch = false;
            bool down = false;
            if (st.tpNormal.touched && !st.tpNormal.validity) {
                VPADGetTPCalibratedPoint(VPAD_CHAN_0, &cal, &st.tpNormal);
                px = (u16)(cal.x * 854 / 1280);
                py = (u16)(cal.y * 480 / 720);
                down = true;
                wiiu::touch_to_bottom(px, py, touch, tx, ty);
            }
            if(down){network_px=px;network_py=py;}
            network_touch = down;
            tap = down && !touch_was;
            touch_was = down;
        }
        const u32 pad_presses = presses;  // the other controllers' apart, for the Wii U's keyboard
        presses = 0;
        const bool extra_pad = kernel::extra_pad_connected();
        buttons::Pressed pressed;
        press_as_3ds(buttons::GamePad, pad_held, extra_pad, pressed);
        if (pad_presses) wiiu::menu_controller(buttons::GamePad);
        float sx = pad_x, sy = pad_y;
        bool pointed = false, remote_touch = false, moved = false, leaned = false;
        s16 board_accel[3] = {}, board_gyro[3] = {};
        u16 touch_x = 0, touch_y = 0;
        s16 remote_accel[3] = {}, remote_gyro[3] = {};
        for (int ch = 0; ch < 4; ch++) {
            KPADStatus ks{};
            KPADError kerr = KPAD_ERROR_OK;
            const bool read = KPADReadEx((KPADChan)ch, &ks, 1, &kerr) > 0 && kerr == KPAD_ERROR_OK;
            static u8 told[4] = {0xfd, 0xfd, 0xfd, 0xfd};  // (WPAD_EXT_DEV_NOT_FOUND)
            if (const u8 now = read ? ks.extensionType : kerr == KPAD_ERROR_INVALID_CONTROLLER ? (u8)0xfd : told[ch]; now != told[ch]) {
                LOG("[pad] controller %d: type %02x, was %02x, format %02x\n", ch + 1, now, told[ch], ks.format);
                told[ch] = now;
            }
            if (read ? ks.extensionType != WPAD_EXT_PRO_CONTROLLER && ks.extensionType != WPAD_EXT_BALANCE_BOARD : kerr == KPAD_ERROR_INVALID_CONTROLLER)
                motion_plus(ch, read ? ks.extensionType : (u8)MotionPlus::GONE);
            const OSTime now = OSGetSystemTime();
            bool usable = read;
            if (read) last_read[ch] = ks, last_read_at[ch] = now;
            else if (kerr == KPAD_ERROR_INVALID_CONTROLLER) last_read_at[ch] = 0;
            else if (last_read_at[ch] && OSTicksToMilliseconds(now - last_read_at[ch]) < 200 &&
                     (remote_is_remote(last_read[ch]) || last_read[ch].extensionType == WPAD_EXT_BALANCE_BOARD))
                ks = last_read[ch], usable = true;
            if (read && ks.extensionType == WPAD_EXT_PRO_CONTROLLER) {
                pro_hold[ch] = ks.pro.hold;
                kinds[ch] = buttons::Pro;
                pro_x[ch] = ks.pro.leftStick.x;
                pro_y[ch] = ks.pro.leftStick.y;
                pro_rx[ch] = ks.pro.rightStick.x;
                pro_ry[ch] = ks.pro.rightStick.y;
                if(std::abs(pro_ry[ch])>std::abs(network_ry))network_ry=pro_ry[ch];
                const u32 down = pro_as_gamepad(ks.pro.trigger);
                if (down) wiiu::menu_controller(buttons::Pro);
                presses |= down;
                toggle_menu |= overlay_pressed(down, pro_as_gamepad(pro_hold[ch]));
            } else if (u32 hold; usable && remote_is_remote(ks)) {
                // the first Wii Remote that sees the sensor bar points; its A touches where it points at the bottom screen on the TV
                u16 ptx = 0, pty = 0;
                bool on_bottom = false;
                if (ks.posValid <= 0) pointer[ch].lost();
                else if (!pointed) {
                    pointer[ch].step(ks.pos.x, ks.pos.y, pointed_at ? OSTicksToMicroseconds(now - pointed_at) / 1e6f : 0);
                    pointed_at = now;
                    on_bottom = wiiu::pointer_to_bottom(true, pointer[ch].x, pointer[ch].y, ptx, pty);
                    pointed = true;
                }
                // an A that began as a touch stays one until it's let go, wherever the pointer goes meanwhile: never the game's A halfway
                static bool a_touching[4];
                a_touching[ch] = (ks.hold & WPAD_BUTTON_A) && (a_touching[ch] || on_bottom);
                if (a_touching[ch] && on_bottom && !touch) remote_touch = true, touch_x = ptx, touch_y = pty;
                remote_as_pro(ks, hold, pro_x[ch], pro_y[ch], pro_rx[ch], pro_ry[ch], a_touching[ch] || on_bottom);
                const bool both = remote::menu_chord(hold);
                toggle_menu |= both && !chord[ch];
                chord[ch] = both;
                if (!moved) moved = remote_motion(ks, remote_accel, remote_gyro);
                const u32 down = pro_as_gamepad(hold & ~pro_hold[ch]);  // (KPAD's trigger is in the Wii Remote's own bits)
                pro_hold[ch] = hold;
                kinds[ch] = remote_kind(ks);
                if (down || both) wiiu::menu_controller(kinds[ch]);
                if(std::abs(pro_ry[ch])>std::abs(network_ry))network_ry=pro_ry[ch];
                presses |= down;
                toggle_menu |= overlay_pressed(down, pro_as_gamepad(hold));
            } else if (usable && ks.extensionType == WPAD_EXT_BALANCE_BOARD) {
                pro_hold[ch] = 0;
                pro_x[ch] = pro_y[ch] = pro_rx[ch] = pro_ry[ch] = 0;
                if (!leaned) leaned = board_motion(ks, board_accel, board_gyro);
            } else if (read || kerr == KPAD_ERROR_INVALID_CONTROLLER) {  // another kind of controller there, or none
                pro_hold[ch] = 0;
                pro_x[ch] = pro_y[ch] = pro_rx[ch] = pro_ry[ch] = 0;
            }
            press_as_3ds(kinds[ch], pro_hold[ch], extra_pad, pressed);
            if (std::fabs(pro_x[ch]) + std::fabs(pro_y[ch]) > std::fabs(sx) + std::fabs(sy)) {
                sx = pro_x[ch];
                sy = pro_y[ch];
            }
        }
        for (int port = 0; port < 4; port++) {  // a GameCube adapter's controllers, as Pro Controllers
            const int i = 4 + port;
            gc::Pad gp;
            u32 hold = wiiu::gc_pad(port, gp) ? gc_as_pro(gp) : 0;
            const bool both = remote::menu_chord(hold);
            toggle_menu |= both && !chord[i];
            chord[i] = both;
            const u32 down = pro_as_gamepad(hold & ~pro_hold[i]);
            pro_hold[i] = hold;
            pro_x[i] = gp.x, pro_y[i] = gp.y, pro_rx[i] = gp.cx, pro_ry[i] = gp.cy;
            presses |= down;
            toggle_menu |= overlay_pressed(down, pro_as_gamepad(hold));
            press_as_3ds(kinds[i], hold, extra_pad, pressed);
            if (down || both) wiiu::menu_controller(kinds[i]);
            if (std::fabs(pro_x[i]) + std::fabs(pro_y[i]) > std::fabs(sx) + std::fabs(sy)) sx = pro_x[i], sy = pro_y[i];
        }
        u32 other_hold = 0;
        for (const u32 hold : pro_hold) other_hold |= pro_as_gamepad(hold);
        wiiu::network_keyboard::buttons(presses, other_hold);
        presses |= pad_presses;
        if (!pointed) wiiu::pointer_to_bottom(false, 0, 0, touch_x, touch_y);  // no cursor
        remote_touching = remote_touch;
        wiiu::pointer_pressed(remote_touch);
        if (remote_touch) touch = true, tx = touch_x, ty = touch_y;
        // a Wii Remote in the hand moves the 3DS, not a GamePad left lying; someone on the Balance Board does before either
        s16 *accel = moved ? remote_accel : pad_accel, *gyro = moved ? remote_gyro : pad_gyro;
        if (leaned) accel = board_accel, gyro = board_gyro;
        if (moved || pad_motion || leaned) kernel::hid_motion(*(s16(*)[3])accel, *(s16(*)[3])gyro);
        float rx = pad_rx, ry = pad_ry;
        for (int ch = 0; ch < kSlots; ch++) {
            if (std::fabs(pro_rx[ch]) + std::fabs(pro_ry[ch]) > std::fabs(rx) + std::fabs(ry)) {
                rx = pro_rx[ch];
                ry = pro_ry[ch];
            }
        }
        cx = (s16)(sx * 156.0f);
        cy = (s16)(sy * 156.0f);
        const bool menu_was_open = wiiu::menu_open();
        wiiu::menu_pad(pad_held, pad_x, pad_y, pad_rx, pad_ry, touch_was, px, py);
        if(wiiu::network_menu::active()) {
            static OSTime last_network_input;
            const auto now=OSGetSystemTime();
            float seconds=last_network_input?OSTicksToMicroseconds(now-last_network_input)/1000000.f:0.016f;
            last_network_input=now;
            wiiu::network_menu::pointer(network_touch,network_px,network_py,network_ry,seconds);
        }
        wiiu::menu_input(presses, toggle_menu);
        if (tap && !presses && !toggle_menu && menu_was_open && wiiu::menu_open() && !wiiu::network_keyboard::active()) wiiu::menu_touch(px, py);
        const bool menu_took_input = menu_was_open || wiiu::menu_open();
        if (!menu_took_input || wiiu::network_keyboard::active()) {
            wiiu::keyboard_input();
            wiiu::mii_selector_input(presses, tap, px, py);
        }
        if (!leaving && wiiu::menu_wants_quit()) {
            leaving = true;
            SYSLaunchMenu();
        }
        if (!leaving && (wiiu::menu_wants_restart() || (wiiu::menu_wants_reset() && !wiiu::save_backup::requests.view().busy))) {  // (the VC menu's: a restore staged first)
            leaving = true;
            SYSRelaunchTitle(0, nullptr);
        }
        if (autoplay || kernel::g_live_path || wiiu::test_run()) {
            tick++;
            if (!hold_mii_picker && wiiu::mii_selector_open()) wiiu::mii_selector_input(VPAD_BUTTON_A, false, 0, 0);
        }
        if (autoplay) {
            const u32 phase = tick % 468;
            if (phase < 12) pressed.pad |= 1;
            if (phase >= 234 && phase < 246) {
                static const u16 spots[][2] = {{240, 206}, {160, 206}, {160, 120}, {240, 206}, {280, 30}, {40, 30}};
                const u16 *s = spots[(tick / 468) % 6];
                touch = true;
                tx = s[0];
                ty = s[1];
            }
        }
        wiiu::input_override(pressed.pad, touch, tx, ty);
        if (menu_took_input) {
            pressed = {};
            cx = cy = 0;
            touch = false;
            kernel::hid_extra_pad(0, 0, false, false, false);
        }
        else kernel::hid_extra_pad(rx, ry, pressed.zl, pressed.zr, pressed.r);
        kernel::hid_update(pressed.pad, cx, cy, touch, tx, ty);
        if (kMeasure) {
            all_samples = all_samples + 1;
            if (kernel::guest_idle()) idle_samples = idle_samples + 1;
        }
        OSSleepTicks(OSMicrosecondsToTicks(4273));  // 234 Hz, as on the 3DS
    }
    return 0;
}

constexpr int AUDIO_CUSHION = 1600;  // samples kept queued, about 50 ms: audio_wiiu.cpp's CUSHION, which starts the voices at twice this

static int audio_thread(int, void *) {
    const OSTime period = OSNanosecondsToTicks(1000000000ll * 160 / 32728);
    OSTime next = OSGetSystemTime();
    bool silent = false;
    u32 gaps = 0;
    OSTime gaps_logged = 0;
    // for the report of a gap, since the last one: the longest this thread went between two rounds, and the longest a frame took to make
    OSTime round = OSGetSystemTime(), away = 0, making = 0;
    OSTime timing_report = round;
    OSTime timing_away = 0, timing_making = 0;
    while (!quitting) {
        if (gpu_pause != silent) {
            silent = gpu_pause;
            audio::pause(silent);
            next = OSGetSystemTime();
        }
        if (silent) {
            OSSleepTicks(OSMillisecondsToTicks(5));
            continue;
        }
        const OSTime now = OSGetSystemTime();
        away = std::max(away, now - round);
        timing_away = std::max(timing_away, now - round);
        round = now;
        if (av_timing.load(std::memory_order_relaxed) && now - timing_report >= OSSecondsToTicks(2)) {
            LOG("[audio-time] max wake gap %u us; max DSP tick %u us\n",
                (u32)OSTicksToMicroseconds(timing_away), (u32)OSTicksToMicroseconds(timing_making));
            audio::report_output_timing();
            audio::report_dsp_timing();
            timing_report = now;
            timing_away = timing_making = 0;
        }
        if (const int queued = audio::hle::host_queued(); queued >= 0) {
            // Once the voices play, a frame is made whenever what's queued falls under the cushion, so the sound keeps to the console's audio
            // clock. Made by the timer alone, production ran half a percent behind what the voices played, and the queue ran dry about once
            // a second with the game at full speed and the CPU mostly idle (NSMB2 in Cemu, 2026-11-10).
            if (queued >= AUDIO_CUSHION) {
                OSSleepTicks(OSMillisecondsToTicks(1));
                continue;
            }
        } else {  // before the voices start: by the timer
            next += period;
            if (next > now) OSSleepTicks(next - now);
            else if (now - next > period * 8) next = now;  // never try to catch up on more than a short stall
        }
        // Nearly nothing left queued: this thread came too late, and the voices are about to play old sound again. Every time is on the log, so
        // a run can be held to none (tools/check_ports.py).
        if (const int queued = audio::hle::host_queued(); queued >= 0 && queued < 160) gaps++;
        const OSTime tick_begin = OSGetSystemTime();
        kernel::dsp_tick();
        const OSTime tick_time = OSGetSystemTime() - tick_begin;
        making = std::max(making, tick_time);
        timing_making = std::max(timing_making, tick_time);
        if (gaps && now - gaps_logged > (OSTime)OSSecondsToTicks(1)) {
            LOG("[audio] %u gaps: the sound ran out before the next frame of it was made (this thread was away for up to %u ms, a frame took up to %u ms)\n", gaps,
                (u32)OSTicksToMilliseconds(away), (u32)OSTicksToMilliseconds(making));
            gaps = 0;
            away = making = 0;
            gaps_logged = now;
        }
        // Give the guest time to submit between frames when AX needs several at once.
        OSSleepTicks(OSMillisecondsToTicks(1));
    }
    audio_parked = true;
    return 0;
}

// The threads this file knows, for hang reports: a thread's saved state and return addresses say where it's stuck
static OSThread *host_threads[4];
static const char *const host_names[4] = {"main", "gpu", "hid", "audio"};

void wiiu::log_status() {
    const u32 op_now = file_op;
    LOG("[st] frame %llu, gx lists %llu, shown %llu, guest %s, stage \"%s\", note \"%s\", file op %x for %u s, gpu retired %llu of %llu, shaders %08x %08x\n", (unsigned long long)g_frame,
        (unsigned long long)kernel::gx_stats.cmdlists, (unsigned long long)wiiu::gfx_flips(), kernel::guest_idle() ? "idle" : "busy", trace_stage, last_note, op_now,
        op_now ? (u32)OSTicksToSeconds(OSGetSystemTime() - file_since) : 0, (unsigned long long)GX2GetRetiredTimeStamp(), (unsigned long long)GX2GetLastSubmittedTimeStamp(), wiiu::last_vs,
        wiiu::last_ps);
}

static void dump_hang(u32 seconds) {
    LOG("[hang] no new drawing for %u s, or asked for\n", seconds);
    wiiu::log_threads();
    // this waits for locks a stuck thread may hold, which is why what's above goes first
    kernel::dump_threads();
}

// Built by hand: this has to work whatever a stuck thread holds, so no C library and no card, and the screen is the one way out left.
static char *put_text(char *p, const char *s) {
    while (*s) *p++ = *s++;
    return p;
}

static char *put_hex(char *p, u32 v) {
    for (int i = 28; i >= 0; i -= 4) *p++ = "0123456789abcdef"[(v >> i) & 15];
    *p++ = ' ';
    return p;
}

static void report_stuck(const char *what);

// The heap's reserve (wiiu.h heap_low): 8 MB put aside at start, which the new handler gives back when an allocation finds the heap full, so it
// and those after it succeed until the GPU thread has emptied the caches at its next picture and taken the reserve again.
namespace wiiu {
std::atomic<bool> heap_low;
}
static std::atomic<void *> heap_reserve;
static std::atomic<u32> heap_reliefs;  // times the GPU thread made room: a thread's tries below start over after each
constexpr size_t kHeapReserve = 8u << 20;
void wiiu::heap_relieved() {
    if (!heap_reserve.load()) heap_reserve.store(malloc(kHeapReserve));  // (nullptr if there isn't room yet: the next picture tries again)
    heap_reliefs.fetch_add(1);
    heap_low.store(!heap_reserve.load(), std::memory_order_release);
}
bool wiiu::heap_spend_reserve() {
    void *r = heap_reserve.exchange(nullptr);
    if (!r) return false;
    free(r);
    heap_low.store(true, std::memory_order_release);
    return true;
}
static void on_out_of_memory() {  // the new handler: any thread, so nothing here may allocate
    if (void *r = heap_reserve.exchange(nullptr)) {
        free(r);
        wiiu::heap_low.store(true, std::memory_order_release);
        return;  // operator new tries again
    }
    // The reserve is spent. The GPU thread owns the caches, so it empties them itself (not again from inside that: what it frees didn't
    // help); another thread waits up to 2 s for the GPU thread's next picture to do it.
    // (No thread_local: its first use on a thread may itself allocate.) The tries are counted for all threads together, from the last relief.
    static std::atomic<u32> seen, tries;
    static std::atomic<bool> relieving;
    if (const u32 now = heap_reliefs.load(); seen.exchange(now) != now) tries = 0;
    if (OSGetCurrentThread() == host_threads[1]) {
        if (!relieving.exchange(true)) {
            const bool again = ++tries <= 2;
            if (again) wiiu::gfx_relieve_heap();
            relieving = false;
            if (again) return;
        }
    } else if (++tries <= 40) {
        wiiu::heap_low.store(true, std::memory_order_release);
        OSSleepTicks(OSMillisecondsToTicks(50));
        return;
    }
    report_stuck("Out of memory.");
}

static void report_stuck(const char *what) {
    static char msg[2048];
    char *p = put_text(msg, what);
    p = put_text(p, "\nPlease send a photo of this screen.\nStage: ");
    p = put_text(p, trace_stage);
    p = put_text(p, "\nLast note: ");
    p = put_text(p, last_note);
    p = put_text(p, "\nframe ");
    p = put_hex(p, (u32)g_frame);
    p = put_text(p, "lists ");
    p = put_hex(p, (u32)kernel::gx_stats.cmdlists);
    p = put_text(p, "shown ");
    p = put_hex(p, (u32)wiiu::gfx_flips());
    p = put_text(p, kernel::guest_idle() ? "idle\n" : "busy\n");
    p = put_text(p, "shaders ");
    p = put_hex(p, wiiu::last_vs);
    p = put_hex(p, wiiu::last_ps);
    p = put_text(p, "\nfile op ");
    const u32 op_now = file_op;
    p = put_hex(p, op_now);
    p = put_hex(p, op_now ? (u32)OSTicksToSeconds(OSGetSystemTime() - file_since) : 0);
    p = put_text(p, "\n");
    for (u32 i = 0; i < 4; i++) {
        if (!host_threads[i]) continue;
        const OSContext &c = host_threads[i]->context;
        p = put_text(p, host_names[i]);
        p = put_text(p, " ");
        p = put_hex(p, c.srr0);
        p = put_hex(p, c.lr);
        u32 sp = c.gpr[1];
        for (int n = 0; n < 4 && sp >= 0x10000000 && sp < 0x42000000 && !(sp & 3); n++) {
            const u32 *frame = (const u32 *)sp;
            p = put_hex(p, frame[1]);
            sp = frame[0];
        }
        p = put_text(p, "\n");
    }
    // the game's own threads, two to a line: a thread's number, then what it's doing, then where
    u32 shown = 0;
    for (u32 i = 0; i < 64 && shown < 24; i++) {
        const auto *t = (const OSThread *)kernel::guest_host_thread(i);
        if (!t) continue;
        p = put_text(p, "g");
        p = put_hex(p, i << 8 | t->state);
        p = put_hex(p, t->context.srr0);
        p = put_hex(p, t->context.lr);
        p = put_text(p, ++shown % 2 ? " " : "\n");
    }
    *p = 0;
    // the screen is about to be all there is, and this thread may hold anything: only a word to the PC if it's listening
    if (wiiu::net_connected()) {
        LOG("[report] %s\n", msg);
        OSSleepTicks(OSMillisecondsToTicks(500));
    }
    OSFatal(msg);
}

// Nothing here can be stuck behind what it watches: it has its own thread, above the others on its core. It goes near neither the card nor the memory heap, so a frozen game
// ends on the screen even if one of those is what's stuck, unless the PC is connected: a frozen game is what it most wants to look at.
static int watchdog_thread(int, void *) {
    u64 last = ~0ull;
    u32 tenths = 0, seconds = 0, still = 0, next_dump = 10;
    u32 asked = 0, quiet = 0;  // what the game had asked of the system a second ago, and for how many seconds that hasn't moved
    bool drawn = false;
    for (;;) {
        OSSleepTicks(OSMillisecondsToTicks(200));
        if (crash_pending) {
            OSReport("[3dii-u crash] %s\n", crash_msg);
            LOG("[crash] %s\n", crash_msg);
            wiiu::log_threads();
            rt_log_sync();  // the log to the card too: a crash took everything that led up to it with it (Super Mario 3D Land in Cemu, 2026-11-08)
            crash_pending = false;
            return 0;
        }
        if (const OSTime limit = quit_limit.load()) {  // closing: nothing below applies any more
            if (OSGetSystemTime() < limit) continue;
            OSReport("[3dii-u quit] stuck at: %s. Ending the process\n", quit_step);
            _Exit(0);
        }
        if (home_slow) {
            home_slow = false;
            LOG("[home] the GPU thread still hasn't stopped\n");
            wiiu::log_threads();
        }
        if (home_release_ms >= 0) {
            LOG("[home] %s after %d ms\n", gpu_parked ? "the GPU thread stopped" : "gave up on the GPU thread", home_release_ms);
            home_release_ms = -1;
        }
        if (want_dump) {
            want_dump = false;
            want_hang_dump = 1;
        }
        if (++tenths < 5) continue;
        tenths = 0;
        // Drawing nothing isn't being stopped. A game that asks nothing of the system for half a minute has stopped; one that goes on asking
        // (reading its files, setting up its save on a first start, which a console's storage takes its time over) is at work, and gets three
        // minutes before the screen says otherwise. Counted by drawing alone, any start slower than 30 s ended as "frozen": a tester's Mario
        // Kart 7 ended 30 s after its second list on its first start, its last note the save it had just written, and started the second
        // time (2026-11-12). Whether that one was at work or stopped, the screen couldn't say.
        const u32 asking = kernel::svcs + (u32)kernel::gx_stats.transfers + wiiu::files_copied;  // and saves copied as it starts (save_copy_tree, save_from_content)
        quiet = asking == asked ? quiet + 1 : 0;
        asked = asking;
        if (++seconds >= 41 && !drawn && (quiet >= 30 || seconds >= 180) && !wiiu::net_connected()) report_stuck("The game got stuck starting up.");
        const u64 lists = kernel::gx_stats.cmdlists;
        if (lists != last || gpu_pause || wiiu::menu_open() || wiiu::keyboard_open() || wiiu::mii_selector_open()) {
            if (lists && !drawn) {
                drawn = true;
                stage("the game is drawing");
            }
            last = lists;
            still = 0;
            next_dump = 10;
        } else if (drawn) {
            if (++still == next_dump) {
                OSReport("[3dii-u watchdog] no new GX2 lists for %u s, frame=%llu, lists=%llu, shown=%llu, file op=%x, shaders=%08x/%08x\n",
                    still, (unsigned long long)g_frame, (unsigned long long)lists,
                    (unsigned long long)wiiu::gfx_flips(), (u32)file_op, wiiu::last_vs, wiiu::last_ps);
                next_dump *= 2;
                want_hang_dump = still + 1;
            }
            if (still >= 30 && (quiet >= 30 || still >= 180) && !wiiu::net_connected()) report_stuck("The game has frozen.");
        }
    }
    return 0;
}

volatile bool wiiu::settings_due;
wiiu::save_backup::Requests wiiu::save_backup::requests;

// The log of a measuring build played on a console: on the SD card, sd:/3dii-u/<title id>/log.txt, for the PC to read, kept up to date every
// 10 s (card_thread) so a freeze leaves what led up to it. In storage of its own in a test run the PC drives (live.txt), or with no card to write.
static std::string log_path() {
    const std::string own = wiiu::data_dir() + "/log.txt";
    struct stat st;
    if (!kMeasure || stat((wiiu::data_dir() + "/live.txt").c_str(), &st) == 0) return own;
    char dir[64];
    snprintf(dir, sizeof dir, "fs:/vol/external01/3dii-u/%016llx", (unsigned long long)OSGetTitleID());
    wiiu::fs_begin(0xC00D);
    mkdir("fs:/vol/external01/3dii-u", 0777);
    mkdir(dir, 0777);
    const bool there = stat(dir, &st) == 0;
    wiiu::fs_end();
    return there ? std::string(dir) + "/log.txt" : own;
}

// Slow work for later, at the lowest priority on its core: flushing saves, and the log, which only reaches storage when the game ends: the PC and the report on the screen don't need it.
static void sync_card(u32 request) {
    wiiu::fs_begin(0xC001);
    rt_log_sync();
    wiiu::fs_end();
    wiiu::fs_begin(0xC004);
    wiiu::gfx_write_misses();
    wiiu::fs_end();
    if (request) {
        wiiu::save_flush(true);
        wiiu::fs_begin(0xC001);
        fflush(nullptr);
        wiiu::fs_end();
        if (!wiiu::save_pending(true)) card_sync_completed.store(request, std::memory_order_release);
    }
}

static int card_thread(int, void *) {
    for (u32 pass = 1;; pass++) {
        OSSleepTicks(OSMillisecondsToTicks(200));
        checkpoint::Scope state_lock(checkpoint::gate());
        wiiu::gfx_report_draw_trace();
        const auto backup = wiiu::save_backup::requests.take();
        if (backup != wiiu::save_backup::Action::None) {
            std::string message;
            const bool ok = backup == wiiu::save_backup::Action::Export ? wiiu::save_backup::export_to_card(message) : wiiu::save_backup::stage_restore(message);
            LOG("[save backup] %s: %s\n", ok ? "done" : "not completed", message.c_str());
            wiiu::save_backup::requests.complete(message);
        }
        if (pass == 1 || backup == wiiu::save_backup::Action::Export) {  // the newest backup's date, for the DS Virtual Console menu (which draws, so never reads the card)
            wiiu::fs_begin(0xC011);
            wiiu::save_backup::note_newest();
            wiiu::fs_end();
        }
#ifndef RECOMP_CLASSIC_MENU
        if (pass == 25) overlay::pack::prepare();  // the options menu's pictures, once the game's own start is behind it
#endif
        if (want_hang_dump) {
            const u32 seconds = want_hang_dump - 1;
            want_hang_dump = 0;
            if (perf_trace && seconds) {
                OSReport("[3dii-u perf] no new GPU command lists for %u s\n", seconds);
                wiiu::log_status();
                rt_log_sync();
            }
            dump_hang(seconds);
            if (perf_trace && seconds) rt_log_sync();
        }
        if (wiiu::settings_due) {  // before the flush below, and so before the one a quit asks for
            wiiu::settings_due = false;
            wiiu::fs_begin(0xC00E);
            settings_save();
            wiiu::fs_end();
            wiiu::save_dirty();
        }
        if (kMeasure && pass % 300 == 0) {
            const struct mallinfo m = mallinfo();
            LOG("[wiiu] memory: %u KB in use, %u KB taken from the system, free %u KB in %u blocks, top free %u KB, top at %p\n",
                (u32)m.uordblks >> 10, (u32)m.arena >> 10, (u32)m.fordblks >> 10, (u32)m.ordblks, (u32)m.keepcost >> 10, sbrk(0));
        }
        wiiu::save_flush(false);
        // a live.txt means a test run, likely in Cemu, which gets killed rather than quit
        const u32 request = card_sync_requested.load(std::memory_order_acquire);
        const bool leaving = request != card_sync_completed.load(std::memory_order_acquire);
        if (leaving || wiiu::log_soon || (kernel::g_live_path && pass % 150 == 0) || (kMeasure && pass % 50 == 0)) {
            wiiu::log_soon = false;
            sync_card(leaving ? request : 0);
        }
        if (pass % 300 == 0) {
            wiiu::fs_begin(0xC005);
            wiiu::profile_write();
            wiiu::fs_end();
        }
    }
    return 0;
}

// A recovery report uses a separate, pre-opened physical SD file. No log mutex,
// redirected fopen, heap allocation, thread cancellation or forced lock release.
extern "C" { volatile u32 g_3dii_safe_fault_test = 0; }
extern "C" const char g_build_stamp[];
static wiiu::PhysicalFile recovery_file;
static std::atomic<u32> recovery_kind{0};
static std::atomic<bool> recovery_report_done{false};
static OSContext recovery_fault_context;
// Capture the faulting thread's own stack while it is stopped, including
// Aroma module stacks in mapped memory. Never follow an arbitrary address.
static u32 recovery_stack_count, recovery_stack_frames[32][3];
static u32 recovery_stack_low, recovery_stack_high;
static void recovery_capture_stack(const OSContext *ctx) {
    recovery_stack_count = 0;
    const auto *thread = OSGetCurrentThread();
    recovery_stack_low = (u32)thread->stackEnd;
    recovery_stack_high = (u32)thread->stackStart;
    u32 sp = ctx->gpr[1];
    while (recovery_stack_count < 32 && !(sp & 3) &&
           recovery_stack_high >= 8 && sp >= recovery_stack_low && sp <= recovery_stack_high - 8) {
        const auto *frame = reinterpret_cast<const u32 *>(sp);
        const u32 next = frame[0];
        auto *out = recovery_stack_frames[recovery_stack_count++];
        out[0] = sp; out[1] = next; out[2] = frame[1];
        if (next <= sp) break;
        sp = next;
    }
}
alignas(64) static u8 recovery_bytes[8192];
static_assert(320 + 5 * sizeof(OSContext) + 16 + sizeof recovery_stack_frames <= sizeof recovery_bytes);
static char recovery_path[192];
static bool recovery_file_open;

static void recovery_prepare() {
    // the folder isn't there on a new card, and without it no crash left a report
    for (const char *dir : {"fs:/vol/external01/wiiu", "fs:/vol/external01/wiiu/3dii-u", "fs:/vol/external01/wiiu/3dii-u/reports"}) mkdir(dir, 0777);
    snprintf(recovery_path, sizeof recovery_path,
        "/vol/external01/wiiu/3dii-u/reports/%016llx_%016llx.bin",
        (unsigned long long)g_game.program_id, (unsigned long long)OSGetSystemTime());
    recovery_file_open = recovery_file.open(recovery_path, "w");
    OSReport("[3dii-u safety] report storage %s: %s\n", recovery_file_open ? "ready" : "unavailable", recovery_path);
}

// Nothing went wrong: the empty report made at the start goes again, or the card would gather one for every time a game was played.
static void recovery_discard() {
    if (recovery_kind.load(std::memory_order_acquire) || !recovery_file_open) return;
    recovery_file_open = false;
    recovery_file.close();
    remove((std::string("fs:") + recovery_path).c_str());
}

static void recovery_write_report(u32 kind) {
    memset(recovery_bytes, 0, sizeof recovery_bytes);
    memcpy(recovery_bytes, "3DSAFE1", 7);
    auto *words = (u32 *)recovery_bytes;
    words[2] = 2; words[3] = kind;
    words[4] = (u32)(g_game.program_id >> 32); words[5] = (u32)g_game.program_id;
    const u64 time = OSGetSystemTime(), frame = g_frame, lists = kernel::gx_stats.cmdlists;
    words[6] = (u32)(time >> 32); words[7] = (u32)time;
    words[8] = (u32)(frame >> 32); words[9] = (u32)frame;
    words[10] = (u32)(lists >> 32); words[11] = (u32)lists;
    words[13] = file_op; words[14] = wiiu::last_vs; words[15] = wiiu::last_ps;
    strncpy((char*)recovery_bytes + 64, g_build_stamp, 63);
    const char *reason = kind == 1 ? "SYNTHETIC fault requested by debugger" :
                         kind == 2 ? "physical shader-cache I/O stalled" : "CPU exception; native dump handler follows";
    strncpy((char*)recovery_bytes + 128, reason, 159);
    words[72] = sizeof(OSContext);
    unsigned contexts = 0;
    if (kind == 3) {
        memcpy(recovery_bytes + 320, &recovery_fault_context, sizeof(OSContext)); contexts++;
    }
    for (unsigned i = 0; i < 4; i++) {
        if (!host_threads[i]) continue;
        memcpy(recovery_bytes + 320 + contexts * sizeof(OSContext), &host_threads[i]->context, sizeof(OSContext));
        contexts++;
    }
    words[12] = contexts;
    unsigned size = 320 + contexts * sizeof(OSContext);
    if (kind == 3) {
        auto *stack = reinterpret_cast<u32 *>(recovery_bytes + size);
        stack[0] = 0x53544B31; // STK1: bounded native stack records
        stack[1] = recovery_stack_count;
        stack[2] = recovery_stack_low; stack[3] = recovery_stack_high;
        memcpy(stack + 4, recovery_stack_frames, recovery_stack_count * sizeof recovery_stack_frames[0]);
        size += 16 + recovery_stack_count * sizeof recovery_stack_frames[0];
    }
    words[73] = size;
    const bool saved = recovery_file_open && recovery_file.write(recovery_bytes, size) && recovery_file.flush();
    recovery_file.close();
    recovery_file_open = false;
    OSReport("[3dii-u safety] kind=%u frame=%llu contexts=%u report=%s path=%s\n", kind,
        (unsigned long long)frame, contexts, saved ? "SAVED" : "FAILED", recovery_path);
    recovery_report_done.store(true, std::memory_order_release);
}

static int recovery_thread(int, void*) {
    for (;;) {
        OSSleepTicks(OSMillisecondsToTicks(100));
        u32 kind = recovery_kind.load(std::memory_order_acquire);
        if (g_3dii_safe_fault_test == 1) { g_3dii_safe_fault_test = 0; kind = 1; }
        const bool cache_stalled = gpu::shader_cache_io_stalled(OSSecondsToTicks(4));
        if (!kind && cache_stalled) kind = 2;
        if (!kind) continue;
        recovery_write_report(kind);
        if (kind != 3) {
            OSReport("[3dii-u safety] requesting Wii U Menu; no fatal exception was raised\n");
            SYSLaunchMenu();
        }
        // Actual exceptions retain the native handler and its normal crash dump.
        // A wedged kernel/core cannot be guaranteed to honor a menu request.
        return 0;
    }
}

// the last of the saves and what led up to the end are still in memory: give the card thread a moment, but the screen comes first. A save the game made that isn't
// in storage yet gets as long as it takes, up to 30 s: the game showed the player it saved.
static bool let_card_catch_up(u32 longest = 30000) {
    const u32 ms = wiiu::save_pending(true) ? longest : std::min(longest, 3000u);
    const u32 request = card_sync_requested.fetch_add(1, std::memory_order_acq_rel) + 1;
    for (const OSTime until = OSGetSystemTime() + OSMillisecondsToTicks(ms);
         card_sync_completed.load(std::memory_order_acquire) != request && OSGetSystemTime() < until;)
        OSSleepTicks(OSMillisecondsToTicks(5));
    if (card_sync_completed.load(std::memory_order_acquire) == request) return true;
    OSReport("[3dii-u quit] storage sync %u timed out after %u ms; pending saves: %s\n", request, ms, wiiu::save_pending(true) ? "yes" : "no");
    return false;
}

// Whether what a database slot held, as a 3DS game would read it, is a Mii: a name of printable characters, an author's name of them, the
// padding empty, a birthday and a favourite colour that exist, a height and a build within their 128
static bool looks_like_mii(const std::array<u8, 0x60> &m) {
    const u32 about = m[0x18] | m[0x19] << 8;
    if (m[0x16] || m[0x17] || (about >> 1 & 15) > 12 || (about >> 10 & 15) > 11 || m[0x2E] > 128 || m[0x2F] > 128) return false;
    for (u32 name : {0x1Au, 0x48u})
        for (u32 at = name; at < name + 20; at += 2) {
            const u32 c = m[at] | m[at + 1] << 8;
            if (!c) break;
            if (c < 0x20 || (c >= 0xDC00 && c < 0xE000) || c >= 0xFFFE) return false;
            if (c >= 0xD800 && c < 0xDC00) {
                if (at + 2 == name + 20) return false;
                at += 2;
                const u32 low = m[at] | m[at + 1] << 8;
                if (low < 0xDC00 || low >= 0xE000) return false;
            }
        }
    return m[0x1A] || m[0x1B];
}

// FFLiDatabaseFileOfficial: big-endian FFOC, 3000 Official records, a regular-Mii list and a checksum at EOF.
// https://github.com/aboood40091/ffl/blob/master/include/nn/ffl/FFLiDatabaseFileOfficial.h
static bool read_mii_maker(FILE *f) {
    constexpr long size = 0x43840;
    if (fseek(f, 0, SEEK_END) != 0 || ftell(f) != size || fseek(f, 0, SEEK_SET) != 0) return false;
    std::vector<u8> db(size);
    if (fread(db.data(), 1, db.size(), f) != db.size() ||
        memcmp(db.data(), "FFOC", 4) || kernel::mii_crc16(db.data(), db.size()) != 0)
        return false;
    for (u32 slot = 0; slot < 3000; slot++) {
        std::array<u8, 0x60> m{};
        memcpy(m.data(), db.data() + 8 + slot * 0x5C, 0x5C);
        if (kernel::mii_id_empty(m.data() + 0x0C) || (m[0x0C] & 0x20)) continue;
        // Camera-created Wii U Miis can carry version 0. The 3DS expects version 3.
        if (m[3] != 3 && !(m[3] == 0 && (m[0] & 0x70) == 0x40)) continue;
        std::reverse(m.begin(), m.begin() + 4);
        m[0] = 3;
        for (size_t at = 0x18; at < 0x5C; at += 2)
            if (at != 0x2E) std::swap(m[at], m[at + 1]);  // height and build are bytes
        if (!looks_like_mii(m)) continue;
        const u16 crc = kernel::mii_crc16(m.data(), 0x5E);
        m[0x5E] = (u8)(crc >> 8);
        m[0x5F] = (u8)crc;
        kernel::g_host_miis.push_back(m);
    }
    return true;
}

static void read_console_mii_maker() {
    // Resolve the shared path as FFL does. save_mount() has already initialized nn_save.
    const u64 maker = _SYSGetSystemApplicationTitleId(SYSTEM_APP_ID_MII_MAKER);
    if (!maker) return;
    for (const char *name : {"db/FFL_ODB.dat", "db/FFL_ODB_OLD.dat"}) {
        char path[256] = "fs:";
        if (!wiiu::shared_save_path(maker, name, path + 3, sizeof path - 3) || path[3] != '/') continue;
        if (FILE *f = fopen(path, "rb")) {
            const size_t before = kernel::g_host_miis.size();
            const bool valid = read_mii_maker(f);
            fclose(f);
            if (valid) {
                LOG("[wiiu] %s: %zu Mii(s) read\n", name, kernel::g_host_miis.size() - before);
                break;
            }
            LOG("[wiiu] %s: invalid Mii database\n", name);
        }
    }
}

void frontend_run() {
    wiiu::profile_this_core();
    OSInitEvent(&video_job, FALSE, OS_EVENT_MODE_AUTO);
    OSInitEvent(&video_done, FALSE, OS_EVENT_MODE_AUTO);
    OSInitMutex(&video_mutex);
    spawn(video_thread, 0, 18, 256 << 10, "video converter");
    LOG("[diag] comprehensive capture available: set diag 0..3, diag, stats, ps, bounded mem, screenshots and renderer switches\n");
    if (FILE *f = fopen("fs:/vol/content/video-worker-enable", "rb")) {
        fclose(f);
        wiiu::set_video_worker(true);
        LOG("[video] conversion worker enabled from content marker\n");
    }
    OSThread *gpu = spawn(gpu_thread, 2, 16, 2 << 20, "gpu");
    host_threads[1] = gpu;
    host_threads[2] = spawn(hid_thread, 0, 16, 256 << 10, "hid");
    // The cores: 0 for files, input, the network, the log, the sound and the shader compiler; 1, with the large cache, for the game's code
    // alone; 2 for the GPU thread alone. The sound was tried on core 2, ahead of the GPU thread: NSMB2's slowest frames fell from 50 fps to
    // 14 to 16 and its restart from 60 fps to 39 to 44, twice over, and came back with the sound here (Cemu, 2026-11-11). Core 0's own
    // threads mostly sleep, and the sound has had no gaps from here.
    host_threads[3] = spawn(audio_thread, 0, 15, 512 << 10, "audio");
    spawn(card_thread, 0, 20, 256 << 10, "card");
    stage("threads started");
    while (!wiiu::gfx_ready()) OSSleepTicks(OSMillisecondsToTicks(5));
    stage("graphics ready");
    OSTime next_clock = OSGetSystemTime();
    u64 frames = 0;
    while (WHBProcIsRunning() && !route_quit) {
        // While the HOME Menu is up nothing may touch GX2, and with no VBlanks the game waits. WHBProcIsRunning blocks until we're back.
        if (gpu_pause) {
            if (!foreground_back) continue;
            for (int i = 0; i < 1000 && !gpu_parked; i++) OSSleepTicks(OSMillisecondsToTicks(2));
            gpu::gx2_skip_pass = false;
            gpu_pause = false;
            kernel::gx_hold = false;
            while (gpu_parked) OSSleepTicks(OSMillisecondsToTicks(1));
            LOG("[wiiu] back in the foreground\n");
        }
        GX2WaitForVsync();  // the guest's VBlank is the TV's, so frames line up with its refresh
        kernel::timers_poke();  // a timer whose wake-up went missing, whatever the reason, costs a frame rather than the game: frames carry on even when everything else waits
        // the game waits for VBlank, so it pauses while the menu is open; faster speeds get more VBlanks per TV frame
        if (!wiiu::menu_open() || wiiu::network_menu::active() || wiiu::network::connected()) {
            const int extra = wiiu::game_speed() / 100 - 1;
            for (int i = 0; i < extra; i++) {
                kernel::gsp_vblank();
                OSSleepTicks(OSMillisecondsToTicks(16 / (extra + 1)));
            }
            kernel::gsp_vblank();
        }
        wiiu::gfx_vblank();
        g_frame = ++frames;
        if (frames == 1) stage("first frame");
#ifdef LAYTON_PROF
        if (frames % 1800 == 0) {
            LOG("[homesim] release at frame %llu\n", (unsigned long long)frames);
            on_release(nullptr);
            GX2ColorBuffer *const cbs[2] = {WHBGfxGetTVColourBuffer(), WHBGfxGetDRCColourBuffer()};
            GX2DepthBuffer *const dbs[2] = {WHBGfxGetTVDepthBuffer(), WHBGfxGetDRCDepthBuffer()};
            for (auto *c : cbs)
                if (c->surface.image) { GfxHeapFreeMEM1(c->surface.image); c->surface.image = nullptr; }
            for (auto *d : dbs)
                if (d->surface.image) { GfxHeapFreeMEM1(d->surface.image); d->surface.image = nullptr; }
            GfxHeapDestroyMEM1();
            OSSleepTicks(OSMillisecondsToTicks(500));
            GfxHeapInitMEM1();
            for (auto *c : cbs) c->surface.image = GfxHeapAllocMEM1(c->surface.imageSize, c->surface.alignment);
            for (auto *d : dbs) d->surface.image = GfxHeapAllocMEM1(d->surface.imageSize, d->surface.alignment);
            LOG("[homesim] acquire\n");
            on_acquire(nullptr);
        }
#endif
        if (OSGetSystemTime() >= next_clock) {
            update_shared_page_time();
            next_clock = OSGetSystemTime() + OSSecondsToTicks(1);
        }
        if (kMeasure && frames % 300 == 0) {
            const u32 idle = all_samples ? idle_samples * 100 / all_samples : 0;
            LOG("[wiiu] frame %llu: gx lists %llu, transfers %llu, guest threads idle %u%%\n", (unsigned long long)frames, (unsigned long long)kernel::gx_stats.cmdlists,
                (unsigned long long)kernel::gx_stats.transfers, idle);
            idle_samples = all_samples = 0;
            if (kernel::kstats.ipc) LOG("%s", kernel::kstats_report(300).c_str());
            // still drawing a frame or two of nothing, with nobody busy: stuck waiting for something, which only the threads can show
            static u32 quiet;
            quiet = wiiu::gfx_report() < 4 && idle >= 90 ? quiet + 1 : 0;
            if (quiet == 4) want_dump = true;
        }
    }
    closing("the file readers", 10);
    kernel::shutdown_romfs_workers();
    closing("the network", 10);
    kernel::shutdown_room_uds();
    // The saves first: what the game was stuck on is written by the same thread, and waits for locks a stuck game may hold for ever. With
    // that first, a save not yet in storage was lost behind it, and closing took both waits below in full, over a minute.
    closing("the saves", 40);
    const bool saved = let_card_catch_up();
    closing("the threads' report", 10);
    want_hang_dump = 1;  // a player who shuts down a frozen game shows what it was stuck on
    for (int i = 0; i < 100 && want_hang_dump; i++) OSSleepTicks(OSMillisecondsToTicks(10));
    closing("the graphics", 15);
    wiiu::profile_stop();
    quitting = true;
    gfx_may_close = true;
    // A GPU thread stuck in a draw kept the game from closing at all (Nintendogs' check, 2026-11-17: blocked in the vertex pool's lock). It gets
    // 2 s, as the sound does, and the game closes either way; GX2 then goes with the process, as when HOME gives up on it (on_release).
    for (int i = 0; i < 1000 && !gpu_done; i++) OSSleepTicks(OSMillisecondsToTicks(2));
    if (gpu_done) OSJoinThread(gpu, nullptr);
#ifdef RECOMP_RESUMABLE
    closing("the save state", 60);
    checkpoint::finish_pending_write();
#endif
    // The sound system is always shut down before the game goes: left running, its voices play from memory the system is about to take back, and
    // the Wii U Menu hangs as it starts (testers' NSMB2 and 3D Land, 2026-11-09). The audio thread used to get 100 ms to stop, and a late one
    // meant no shutdown at all, with nothing logged. A busy game's can be late, so it gets 2 s, and the shutdown happens either way.
    closing("the sound", 10);
    const OSTime audio_asked = OSGetSystemTime();
    for (int i = 0; i < 1000 && !audio_parked; i++) OSSleepTicks(OSMillisecondsToTicks(2));
    LOG("[quit] audio thread %s after %d ms\n", audio_parked ? "stopped" : "still running", (int)OSTicksToMilliseconds(OSGetSystemTime() - audio_asked));
    audio::shutdown();
    wiiu::camera_shutdown();
    LOG("[quit] sound system shut down\n");
    // The storage worker owns all final I/O too: a plugin or device stalled in
    // a filesystem call must not turn the earlier bounded wait into a hang.
    closing("the last of the storage", 40);
    recovery_discard();
    let_card_catch_up(saved ? 30000 : 3000);  // storage that didn't answer in all that time won't now
}

static void sleep_for_good() {
    for (;;) OSSleepTicks(OSSecondsToTicks(1));
}

// a crash shows what happened on the screen, so it can be reported: the addresses can be looked up against build/game.nm
static BOOL on_exception(OSContext *ctx, const char *what) {
    static char msg[512];
    const u32 *sp = (const u32 *)ctx->gpr[1];
    u32 lr1 = 0, lr2 = 0;
    if ((uintptr_t)sp > 0x10000000 && (uintptr_t)sp < 0x50000000) {
        const u32 *b1 = (const u32 *)sp[0];
        if ((uintptr_t)b1 > 0x10000000 && (uintptr_t)b1 < 0x50000000) {
            lr1 = b1[1];
            const u32 *b2 = (const u32 *)b1[0];
            if ((uintptr_t)b2 > 0x10000000 && (uintptr_t)b2 < 0x50000000) lr2 = b2[1];
        }
    }
    // the process is closing: threads that can't be stopped trip over what's been freed, and nothing is lost. Such a thread goes to sleep, as
    // the GPU's below goes on elsewhere: kept in here, it held its core, and closing waited for that core for ever.
    if (quitting) {
        ctx->srr0 = (u32)sleep_for_good;
        return TRUE;
    }
    // the same when the HOME Menu took GX2 from a GPU thread on_release couldn't stop in time: it just waits for the game to come back
    if (kernel::gx_hold && OSGetCurrentThread() == host_threads[1]) {
        ctx->srr0 = (u32)gpu_trip;
        return TRUE;
    }
    snprintf(msg, sizeof msg, "The game crashed: %s\npc %08x lr %08x\ncalled from %08x %08x\ndar %08x sp %08x\nframe %llu\n", what, ctx->srr0, ctx->lr, lr1, lr2, ctx->dar, ctx->gpr[1], (unsigned long long)g_frame);
    // the watchdog thread logs it: the exception's own stack is small, and this thread may hold the log's lock
    memcpy(crash_msg, msg, sizeof crash_msg);
    memcpy(&recovery_fault_context, ctx, sizeof(OSContext));
    recovery_capture_stack(ctx);
    recovery_kind.store(3, std::memory_order_release);
    OSReport("[3dii-u crash] %s", msg);
    for (const OSTime until = OSGetSystemTime() + OSMillisecondsToTicks(1500);
         !recovery_report_done.load(std::memory_order_acquire) && OSGetSystemTime() < until;) {}
    return FALSE;  // native exception/crash-dump policy; never hide a real CPU fault

}
static BOOL on_dsi(OSContext *c) { return on_exception(c, "bad memory access"); }
static BOOL on_isi(OSContext *c) { return on_exception(c, "bad jump"); }
static BOOL on_program(OSContext *c) { return on_exception(c, "program exception"); }

extern "C" const char g_build_stamp[];  // tools/win/build3ds.py writes it at every link

int main(int argc, char **argv) {
    OSReport("[3dii-u startup] main entered, build %s\n", g_build_stamp);
    LOG("[loader] build %s\n", g_build_stamp);
    g_argv = argv;
    OSInitMutex(&file_m);
    OSInitMutex(&romfs_m);
    trace_start = OSGetSystemTime();
    OSSetExceptionCallbackEx(OS_EXCEPTION_MODE_GLOBAL_ALL_CORES, OS_EXCEPTION_TYPE_DSI, on_dsi);
    OSSetExceptionCallbackEx(OS_EXCEPTION_MODE_GLOBAL_ALL_CORES, OS_EXCEPTION_TYPE_ISI, on_isi);
    OSSetExceptionCallbackEx(OS_EXCEPTION_MODE_GLOBAL_ALL_CORES, OS_EXCEPTION_TYPE_PROGRAM, on_program);
    // both end in abort otherwise, which on a console stops everything with nothing on the screen
    heap_reserve.store(malloc(kHeapReserve));
    std::set_new_handler(on_out_of_memory);
    std::set_terminate([] { report_stuck("The game stopped: terminate."); });
    g_fatal_hook = [](const char *m) {
        let_card_catch_up();
        OSFatal(m);
    };
    host_threads[0] = OSGetCurrentThread();
    start_mark(g_build_stamp);
    stage("starting the watchdog");
    spawn(watchdog_thread, 0, 13, 64 << 10, "watchdog");
    stage("initializing system libraries");
    WHBProcInit();
    start_mark("system libraries up");
    // WHB registers its own at priority 100 from the GPU thread, on core 2. Each core has its own list, highest first: the GPU stops before WHB's goes, and starts after WHB's has made the screens again.
    ProcUIRegisterCallbackCore(PROCUI_CALLBACK_RELEASE, on_release, nullptr, 1000, 2);
    ProcUIRegisterCallbackCore(PROCUI_CALLBACK_ACQUIRE, on_acquire, nullptr, 50, 2);
    VPADInit();
    OSEnableHomeButtonMenu(TRUE);
    stage("mounting save storage");
    wiiu::save_mount();
    const auto update_match = wiiu::wup_update::check(CONTENT_DIR);
    if (update_match == wiiu::wup_update::Match::Invalid || update_match == wiiu::wup_update::Match::WrongBase)
        report_stuck("This WUP update does not match the installed base. Install the matching full base and update on the same device. Your saves have not been replaced.");
    start_mark(last_note);  // what the save storage said
    stage("system up");
    // A physical SD marker enables the lightweight console independently of the
    // per-frame profiling counters controlled by RECOMP_MEASURE.
    bool remote_console = kMeasure;
    {
        wiiu::PhysicalFile marker;
        remote_console |= marker.open("/vol/external01/wiiu/3dii-u/debug/console-enable", "r");
    }
    if (remote_console) {
        OSReport("[3dii-u debug] lightweight console enabled on TCP 4405\n");
        spawn(wiiu::net_thread, -1, 12, 64 << 10, "net");
    }
    std::error_code no_save;
    g_save_base = wiiu::save_folder();
    std::filesystem::create_directories(g_save_base, no_save);
    // better now than after hours of play that couldn't be kept
    if (no_save) report_stuck("Can't use this game's save storage on the console.");
    OSSetThreadPriority(OSGetCurrentThread(), 14);
    stage("initializing guest memory");
    mem::init();
    stage("memory up");
    stage("loading game content");
    load_game(CONTENT_DIR);
    stage("game loaded");
#ifdef RECOMP_RESUMABLE
    checkpoint::initialize_persistent();
#endif
#ifdef RECOMP_RESUMABLE
    if (FILE *state_check = fopen("fs:/vol/content/state-heap-check", "rb")) {
        fclose(state_check);
        checkpoint::set_heap_checks(true);
        OSReport("[state-heap] phased mapped-heap validation enabled\n");
    }
#endif
    recovery_prepare();
    spawn(recovery_thread, -1, 12, 128 << 10, "safety guard");
    std::filesystem::create_directories(kernel::save_root(), no_save);
    if (!wiiu::test_run()) {  // before services/guest file handles, including cached save files
        std::string message;
        const auto restored = wiiu::save_backup::take_staged_restore(message);
        if (!message.empty()) {
            LOG("[save backup] %s\n", message.c_str());
            wiiu::save_backup::requests.complete(message);
        }
        if (restored == wiiu::save_backup::Restore::Unsafe) report_stuck(message.c_str());
        // A pending explicit restore keeps the current save. A successful one marks save_imported.
        if (restored == wiiu::save_backup::Restore::None) {
            wiiu::save_from_vanilla(std::string(CONTENT_DIR) + "/vanilla_save.txt", kernel::save_root());
            wiiu::save_from_content(std::string(CONTENT_DIR) + "/save_import", kernel::save_root() + "/savedata", kernel::save_root() + "/save_imported");
        }
    }
    struct stat no_menu;
    if (!wiiu::wup_update::menu_enabled(CONTENT_DIR, stat((std::string(CONTENT_DIR) + "/no_menu").c_str(), &no_menu) != 0)) wiiu::menu_disable();
    else {
        load_overlay_combo();
        if (wiiu::wup_update::has_base_marker(CONTENT_DIR)) wiiu::menu_enable_restart();
    }
    rt_log_open(log_path());
    audio::init();  // early, for the start-up sound: it plays while the rest loads (frontend_init's own call then finds it done)
    audio::play_boot_sound((std::string(CONTENT_DIR) + "/boot_sound.btsnd").c_str());
    if (!wiiu::wup_update::option_enabled(CONTENT_DIR, "circle_pad_pro.txt", true)) {
        kernel::extra_pad_allow(false);
        LOG("[ir] built without the Circle Pad Pro\n");
    }
    perf_trace = wiiu::debug_flag("perftrace");
    // An immutable diagnostic release can enable timing before its opening
    // movie, without relying on a PC command arriving after boot.
    if (FILE *timing = fopen("fs:/vol/content/avtiming-enable", "rb")) {
        fclose(timing);
        wiiu::set_av_timing(true);
        LOG("[timing] audio/source and GPU-pump timing enabled by content marker\n");
    }
    if (FILE *timing = fopen("fs:/vol/content/cpu-timing-enable", "rb")) {
        fclose(timing);
        cpu_summary = true;
        wiiu::set_av_timing(true);
        wiiu::gfx_set("cputime", 1);
        LOG("[timing] CPU render phases and two-second summaries enabled by content marker; detailed thread/SVC capture remains bounded\n");
    }
    if (FILE *f = fopen((wiiu::data_dir() + "/logsync").c_str(), "rb")) {  // debug aid: each line to the card as it's logged (core.cpp)
        fclose(f);
        extern bool g_log_each_line;
        g_log_each_line = true;
        rt_log_sync();
    }
    if (FILE *f = fopen((wiiu::data_dir() + "/verbose").c_str(), "rb")) {  // debug aid: 1 (or empty) logs file opens and service errors, 2 every service call
        const int c = fgetc(f);
        g_verbose = c >= '1' && c <= '9' ? c - '0' : 1;
        fclose(f);
    }
    if (wiiu::test_run()) LOG("[test] a test run from the PC: this boot has a save of its own\n");
    // debug aid: "env.txt" in the data folder sets the runtime's own test switches, a NAME=value on each line. RECOMP_ROMFS_SWAP=<file>=<other>
    // (services/fs.cpp) loads a level in place of the one a test route enters: a tower or a castle no route reaches by playing.
    if (FILE *f = kMeasure ? fopen((wiiu::data_dir() + "/env.txt").c_str(), "r") : nullptr) {
        char line[512];
        while (fgets(line, sizeof line, f)) {
            line[strcspn(line, "\r\n")] = 0;
            if (char *eq = strchr(line, '=')) {
                *eq = 0;
                setenv(line, eq + 1, 1);
                LOG("[test] %s is %s\n", line, eq + 1);
            }
        }
        fclose(f);
    }
    LOG("[wiiu] guest memory at %p\n", g_mem);
    settings_load();
    if (wiiu::debug_flag("showfps")) g_settings.show_fps = true;  // a test run's picture of the counter, as the menu's FPS COUNTER: ON gives it
    // the Wii U's language: a game takes it when its region has it, until the player picks another in the options menu (services/cfg.cpp)
    if (const UCHandle uc = UCOpen(); uc >= 0) {
        u32 language = 0;
        UCSysConfig c = {"cafe.language", 0x777, UC_DATATYPE_UNSIGNED_INT, 0, sizeof language, &language};
        if (UCReadSysConfig(uc, 1, &c) == 0 && c.error == 0) kernel::g_system_language = (int)language;
        UCClose(uc);
    }
    // The console's Miis, one per account: the game finds them in Mii Maker and as the player's Mii (services/misc.cpp, fs.cpp). On since
    // the user's yes on 2026-11-08 ("Yes, next build"); a `nowiimiis` flag turns it off, and the games then get the stand-in Mii as before.
    if (!wiiu::debug_flag("nowiimiis") && nn::act::Initialize().IsSuccess()) {
        const nn::act::SlotNo me = nn::act::GetSlotNo();
        for (nn::act::SlotNo s = 1; s <= 12; s++) {
            FFLStoreData d;
            if (!nn::act::IsSlotOccupied(s) || nn::act::GetMiiEx(&d, s).IsFailure()) continue;
            std::array<u8, 0x60> m;
            memcpy(m.data(), &d, 0x60);
            std::array<u8, 0x60> usable;
            LOG("[wiiu] account %u's Mii: %02x %02x %02x %02x, %s%s\n", s, m[0], m[1], m[2], m[3], kernel::mii_3ds(m, usable) ? "usable" : "not usable",
                s == me ? ", the current account" : "");
            if (s == me) kernel::g_host_my_mii = (int)kernel::g_host_miis.size();
            kernel::g_host_miis.push_back(m);
        }
        nn::act::Finalize();
    }
    // Test aid: a Mii's store data (0x60 bytes) in a file named "test_mii.bin" in the data folder is taken as the current account's,
    // for Cemu, whose own account Mii is a placeholder
    if (FILE *f = wiiu::debug_flag("cemu") ? fopen((wiiu::data_dir() + "/test_mii.bin").c_str(), "rb") : nullptr) {
        std::array<u8, 0x60> m;
        if (fread(m.data(), 1, 0x60, f) == 0x60) {
            kernel::g_host_my_mii = (int)kernel::g_host_miis.size();
            kernel::g_host_miis.push_back(m);
            LOG("[wiiu] test Mii from test_mii.bin\n");
        }
        fclose(f);
    }
    // The rest of the console's Miis are in Mii Maker's shared save. Cemu checks can supply a fixture using the same file format.
    if (FILE *f = wiiu::debug_flag("cemu") ? fopen((wiiu::data_dir() + "/test_mii_maker.bin").c_str(), "rb") : nullptr) {
        read_mii_maker(f);
        fclose(f);
    }
    if (!wiiu::debug_flag("nowiimiis")) read_console_mii_maker();
    kernel::init_services();
    stage("services up");
    frontend_init();
    stage("frontend up");
    kernel::BootInfo bi{g_game.text_addr, g_game.stack_size, g_game.priority, g_game.program_id};
    kernel::start(bi);
    stage("game started");
    frontend_run();
    closing("the system libraries", 10);
    WHBProcShutdown();
    closing("the process", route_quit ? 3600 : 10);
    if (route_quit) OSExitThread(0);  // Cemu 2.6 spins in process exit, which prevents the runner from closing it.
    _exit(0);
    return 0;
}
