// Run the real scheduler and SVC dispatch with scripted guest continuations.
#undef NDEBUG
#include <cassert>
#include "kernel.cpp"

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/mman.h>
#endif

GameInfo g_game;
u8 *g_mem;
int g_verbose;
u64 rt_lookups, rt_lookup_misses;
void rt_log(const char *, ...) {}
[[noreturn]] void rt_fatal(const char *, ...) { abort(); }
std::string read_cstr(u32, size_t) { abort(); }
namespace kernel {
u64 g_missing_system_archive;
void gsp_cache_op(u32, u32, bool) { abort(); }
u32 service_request(std::shared_ptr<Session>, Thread *, Lock &) { abort(); }
std::shared_ptr<Service> find_port(const std::string &) { abort(); }
const char *system_archive_name(u64) { abort(); }
#ifdef RECOMP_RESUMABLE
bool ro_has_modules() { return false; }
u32 persistent_sharedmem_callback(const SharedMem &) { abort(); }
bool persistent_sharedmem_callback(SharedMem &, u32) { abort(); }
std::shared_ptr<Service> persistent_service(const std::string &) { abort(); }
void persistent_gsp_irq(u32) { abort(); }
#endif
}

using namespace kernel;
static constexpr u32 kFirst = 0x100000, kFinish = 0x100004;
static constexpr u64 kHour = 3600ULL * 1000000000;

static auto service_mutex = std::make_shared<Mutex>();
static auto event = make_event(ONESHOT, "fixture wake");
static Handle event_handle, service_handle;

static void guest_first(CPU *c) {
    {
        Lock lk(kmutex);
        assert(current_thread() == c->thread);
        assert(!service_mutex->owner);
        service_mutex->acquire(current_thread());
        service_mutex->acquire(current_thread());
        if (service_handle) {
            assert(close_handle(service_handle));
            service_handle = 0;
        }
    }
    c->pc = kFinish;
    c->r[0] = event_handle;
    c->r[2] = u32(kHour);
    c->r[3] = u32(kHour >> 32);
    rt_svc(c, 0x24); // WaitSynchronization1
}

static void guest_finish(CPU *c) {
    assert(c->r[0] == RES_OK);
    if (current_thread()->id % 2 == 0)
        rt_svc(c, 0x09); // ExitThread
    else
        c->pc = EXIT_MAGIC; // return from the guest entry point
}

#ifndef RECOMP_RESUMABLE
void run_guest(CPU *c) {
    guest_first(c);
    guest_finish(c);
}
#else
extern "C" const u32 guest_resumable = 1;
volatile u32 rt_checkpoint_requested;
void run_guest_step(CPU *c) {
    static const auto runner = std::this_thread::get_id();
    assert(std::this_thread::get_id() == runner);
    if (c->pc == kFirst) guest_first(c);
    else { assert(c->pc == kFinish); guest_finish(c); }
}
namespace checkpoint {
Gate &gate() { static auto *gate = new Gate; return *gate; }
void Gate::lock() {}
void Gate::unlock() {}
}
#endif

template<class Predicate> static void wait_locked(Lock &lk, Predicate done) {
    const u64 deadline = real_ns() + 5000000000ULL;
    while (!done()) {
        assert(real_ns() < deadline);
        lk.unlock();
        std::this_thread::yield();
        lk.lock();
    }
}

static void stress() {
    constexpr u32 iterations = 25000;
    Lock lk(kmutex);
    event_handle = add_handle(event);
    service_handle = add_handle(service_mutex);
    for (u32 i = 1; i <= iterations; ++i) {
        auto thread = create_thread(kFirst, 0, 0x10001000, 0x30, true);
        assert(thread->id == i && threads.size() == 1);
        assert(thread->tls == mem::TLS_BASE);
        auto original = add_handle(thread);
        auto duplicate = add_handle(get_object(original));
        std::weak_ptr<Thread> lifetime = thread;
        assert(close_handle(original));
        schedule_async();
        wait_locked(lk, [&] { return thread->status == TStatus::WaitSync; });
        assert(guest_idle() && get<Thread>(duplicate)->should_wait(nullptr));
        assert(tq.q.size() == 1 && tq.q.begin()->second.waiter == thread.get());
        assert(service_mutex->owner == thread.get() && !service_handle);
        const bool retain_handle = i % 4 < 2;
        if (!retain_handle) {
            assert(close_handle(duplicate));
            thread.reset();
        }
        event->signal();
        assert(tq.q.empty());
        schedule_async();
        if (retain_handle) {
            wait_locked(lk, [&] { return thread->status == TStatus::Dead; });
            assert(get<Thread>(duplicate) == thread);
            Thread observer;
            observer.cpu.r[0] = duplicate;
            set_current_thread(&observer);
            svc_locked(&observer.cpu, 0x24, lk);
            set_current_thread(nullptr);
            assert(observer.cpu.r[0] == RES_OK);
            assert(close_handle(duplicate));
            thread.reset();
        }
        // The resumable runner may be finishing the current SVC/batch.
        wait_locked(lk, [&] { return lifetime.expired(); });
        assert(threads.empty() && guest_idle() && tls_used.empty());
        assert(!service_mutex->owner && service_mutex->lock_count == 0);
        assert(registered_objects().size() <= 66);
    }
    assert(close_handle(event_handle));
    std::printf("%u thread cycles passed: guest entry return or SVC exit, duplicate handle, wait cancellation, closed-handle mutex, stable IDs\n",
                iterations);
}

#ifdef RECOMP_RESUMABLE
static void restore_image(checkpoint::Image &image) {
    for (auto &restore : image.restore) restore();
    assert(image.after_restore);
    image.after_restore();
}

static void checkpoint_roundtrip() {
    auto live = std::make_shared<Thread>();
    auto dead = std::make_shared<Thread>();
    auto waiter = std::make_shared<Thread>();
    live->id = 1;
    live->status = TStatus::Running;
    dead->id = 2;
    dead->status = TStatus::Dead;
    waiter->id = 3;
    waiter->status = TStatus::WaitArb;
    live->cpu.thread = live.get();
    dead->cpu.thread = dead.get();
    waiter->cpu.thread = waiter.get();
    next_thread_id = 4;
    threads = {live, dead, waiter}; // model a state created by the old scheduler
    set_running(live.get());
    Handle dead_handle = add_handle(dead);
    Handle waiter_handle = add_handle(waiter);
    const auto arbiter = std::make_shared<Arbiter>();
    const auto arb_handle = add_handle(arbiter);
    assert(close_handle(arb_handle));
    waiter->arb = arbiter;
    dead->arb = arbiter; // legacy stale arbiter reference
    service_mutex->acquire(dead.get());
    add_wait_timeout(now_ns() + kHour, dead.get(), [] { abort(); },
                     TimeoutState{TimeoutKind::WaitSync, dead});
    add_wait_timeout(now_ns() + kHour * 2, waiter.get(), [] { abort(); },
                     TimeoutState{TimeoutKind::WaitArb, waiter});
    // Avoid copying unallocated linear memory.
    linear_free[mem::LINEAR_BASE] = mem::LINEAR_SIZE;
    {
        checkpoint::Image ram;
        assert(checkpoint::kernel_capture(ram));
        set_running(nullptr);
        restore_image(ram);
        assert(!guest_idle());
        assert(threads.size() == 2 && tq.q.size() == 1);
        assert(get<Thread>(dead_handle) == dead && !dead->should_wait(nullptr));
        assert(!dead->arb && waiter->arb == arbiter);
        assert(!service_mutex->owner);
    }

    // Save legacy state again. Treat the service mutex as an object introduced
    // by service serialization after the kernel fields were queued.
    threads.push_back(dead);
    service_mutex->acquire(dead.get());
    add_wait_timeout(now_ns() + kHour, dead.get(), [] { abort(); },
                     TimeoutState{TimeoutKind::WaitSync, dead});
    FILE *file = std::tmpfile();
    assert(file);
    {
        checkpoint::Archive out(file, false);
        checkpoint::Image writer;
        writer.archive = &out;
        assert(checkpoint::kernel_persist(writer));
        writer.take(service_mutex);
        assert(out.ok && writer.ok);
        writer.archive_graph.reset();
        // Persistent save also supplies a same-session RAM restore image.
        set_running(nullptr);
        restore_image(writer);
        assert(!guest_idle() && threads.size() == 2 && tq.q.size() == 1);
        assert(!service_mutex->owner);
    }
    std::rewind(file);
    {
        checkpoint::Archive in(file, true);
        checkpoint::Image reader;
        reader.archive = &in;
        assert(checkpoint::kernel_persist(reader));
        reader.take(service_mutex);
        assert(in.ok && reader.ok);
        reader.archive_graph.reset();
        set_running(nullptr);
        restore_image(reader);
        assert(!guest_idle() && running_id.load() == 1);
        assert(threads.size() == 2 && tq.q.size() == 1);
        auto restored_waiter = get<Thread>(waiter_handle);
        auto restored_dead = get<Thread>(dead_handle);
        assert(restored_dead && restored_dead != dead && !restored_dead->should_wait(nullptr));
        assert(restored_waiter && restored_waiter != waiter && restored_waiter->arb);
        assert(restored_waiter->cpu.thread == restored_waiter.get());
        assert(tq.q.begin()->second.waiter == restored_waiter.get());
        assert(!service_mutex->owner);
        resume_thread(restored_waiter.get());
        assert(tq.q.empty() && !restored_waiter->arb);
        assert(next_thread_id == 4);
    }
    std::fclose(file);
    std::puts("RAM checkpoint, persistent save RAM replay and legacy persistent reload passed");
}
#endif

int main(int argc, char **) {
#ifdef _WIN32
    g_mem = static_cast<u8 *>(VirtualAlloc(nullptr, 0x20000000, MEM_RESERVE, PAGE_READWRITE));
    assert(g_mem && VirtualAlloc(gptr(mem::HLE_BASE), 0x02000000, MEM_COMMIT, PAGE_READWRITE));
#else
    g_mem = static_cast<u8 *>(mmap(nullptr, 0x20000000, PROT_READ | PROT_WRITE,
                                  MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
    assert(g_mem != MAP_FAILED);
#endif
#ifdef RECOMP_RESUMABLE
    if (argc == 2) checkpoint_roundtrip();
    else stress();
#else
    assert(argc == 1);
    stress();
#endif
    std::fflush(stdout);
    std::_Exit(0); // the resumable mode's sole guest host otherwise keeps running
}
