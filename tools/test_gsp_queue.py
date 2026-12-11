#!/usr/bin/env python3
"""Exercise the production GX command drain with host GPU and kernel stubs."""
import argparse
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

sys.dont_write_bytecode = True


STUBS = r"""
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <mutex>
#include <new>
#include <optional>
#include <vector>

#define __WIIU__ 1
#define LOG(...) ((void)0)
#define STATE_TIMEOUT(...) , __VA_ARGS__
using u32 = std::uint32_t;
using u64 = std::uint64_t;
using Command = std::array<u32, 8>;
using Lock = std::lock_guard<std::mutex>;

static unsigned allocations;
void *operator new(std::size_t size) {
    ++allocations;
    if (void *memory = std::malloc(size ? size : 1)) return memory;
    throw std::bad_alloc();
}
void operator delete(void *memory) noexcept { std::free(memory); }
void operator delete(void *memory, std::size_t) noexcept { std::free(memory); }

struct Event {
    enum Kind { Dma, List, FinishList, Fill, Transfer, Copy, Invalidate, Service,
                Read, Interrupt, Timeout, Schedule } kind;
    std::array<u64, 6> args{};
    bool operator==(const Event &) const = default;
};
static std::array<Event, 64> events;
static std::size_t event_count;
static void record(Event event) { events.at(event_count++) = event; }

static struct {
    std::mutex qm;
    std::deque<Command> queue;
    unsigned busy;
} gsp;
static struct {
    unsigned cmdlists, transfers;
    u64 gpu_ns;
} gx_stats;
static std::mutex kmutex;
volatile bool gx_hold;
static int dump_state;
static FILE *dump_ops;
static void dump_begin() { assert(false && "GX dump unexpectedly enabled"); }
static constexpr bool kMeasure = false;
static u64 real_ns() { return 0; }
static u64 last_pickup, max_list_work;
static u64 OSGetSystemTime() { return 0; }
namespace wiiu { bool av_timing_enabled() { return false; } }

static std::array<unsigned char, 64> memory;
static auto gptr(u32 addr) { return &memory.at(addr); }
static u32 va2pa(u32 addr) { return addr ? addr + 0x1000 : 0; }

namespace gpu {
void dma_written(u32 pa, u32 size) { record({Event::Dma, {pa, size}}); }
void process_command_list(u32 pa, u32 size) { record({Event::List, {pa, size}}); }
void gx2_finish_list() { record({Event::FinishList}); }
void memory_fill(u32 start, u32 end, u32 value, u32 ctl) {
    record({Event::Fill, {start, end, value, ctl}});
}
void display_transfer(u32 src, u32 dst, u32 in, u32 out, u32 flags) {
    record({Event::Transfer, {src, dst, in, out, flags}});
}
void texture_copy(u32 src, u32 dst, u32 size, u32 in, u32 out, u32 flags) {
    record({Event::Copy, {src, dst, size, in, out, flags}});
}
void invalidate_memory(u32 pa, u32 size) { record({Event::Invalidate, {pa, size}}); }
void service_written(u32 pa, u32 size) { record({Event::Service, {pa, size}}); }
void gx2_cpu_will_read(u32 pa, u32 size) { record({Event::Read, {pa, size}}); }
}
"""

KERNEL = r"""
static void signal_irq(Irq irq) { record({Event::Interrupt, {u64(irq)}}); }
static void schedule_async() { record({Event::Schedule, {gsp.busy}}); }

enum class TimeoutKind { GspIrq };
static constexpr u64 clock_ns = 123456789;
static u64 now_ns() { return clock_ns; }
static void (*pending_timeout)();
static void add_timeout(u64 deadline, void (*callback)(), TimeoutKind kind,
                        void *first, void *second, u64 value, Irq irq) {
    assert(!pending_timeout);
    assert(kind == TimeoutKind::GspIrq && !first && !second && !value);
    pending_timeout = callback;
    record({Event::Timeout, {deadline, u64(irq)}});
}
"""

TEST = r"""
int main() {
    memory[1] = 0xaa;
    memory[2] = 0xbb;
    gsp.queue = {
        {0, 1, 8, 2},
        {0x101, 0x20, 0x30},
        {2, 0x10, 0xa1, 0x18, 0x20, 0xb2, 0x2c, 0x43211234},
        {2, 0x10, 0xa1, 0x18, 0, 0, 0, 0x1234},
        {2, 0, 0, 0, 0x20, 0xb2, 0x2c, 0x43210000},
        {2},
        {3, 0x20, 0x30, 11, 12, 13},
        {4, 0x40, 0x50, 21, 22, 23, 24},
        {5, 0x60, 32, 0x70, 0, 0x80, 64},
        {CPU_WRITE, 0x1090, 128},
        {CPU_FLUSH, 0xa0, 256},
        {CPU_INVALIDATE, 0xb0, 512},
    };
    gsp.busy = static_cast<unsigned>(gsp.queue.size());
    const auto queued = gsp.queue;
    const unsigned held_busy = gsp.busy;
    gx_hold = true;
    gsp_process_gx();
    assert(gsp.queue == queued && gsp.busy == held_busy);
    assert(event_count == 0 && !pending_timeout);

    gx_hold = false;
    const unsigned before = allocations;
    gsp_process_gx();
    const unsigned during = allocations - before;
    assert(gsp.queue.empty() && gsp.busy == 0);
    assert(memory[8] == 0xaa && memory[9] == 0xbb);
    assert(gx_stats.cmdlists == 1 && gx_stats.transfers == 1);
    assert(pending_timeout);
    gsp_process_gx();
    const Event expected[] = {
        {Event::Dma, {0x1008, 2}}, {Event::Interrupt, {DMA}}, {Event::Schedule, {11}},
        {Event::List, {0x1020, 0x30}}, {Event::FinishList},
        {Event::Interrupt, {P3D}}, {Event::Schedule, {10}},
        {Event::Fill, {0x1010, 0x1018, 0xa1, 0x1234}},
        {Event::Fill, {0x1020, 0x102c, 0xb2, 0x4321}},
        {Event::Interrupt, {PSC0}}, {Event::Schedule, {9}},
        {Event::Fill, {0x1010, 0x1018, 0xa1, 0x1234}},
        {Event::Interrupt, {PSC0}}, {Event::Schedule, {8}},
        {Event::Fill, {0x1020, 0x102c, 0xb2, 0x4321}},
        {Event::Interrupt, {PSC1}}, {Event::Schedule, {7}},
        {Event::Schedule, {6}},
        {Event::Transfer, {0x1020, 0x1030, 11, 12, 13}},
        {Event::Interrupt, {PPF}}, {Event::Schedule, {5}},
        {Event::Copy, {0x1040, 0x1050, 21, 22, 23, 24}},
        {Event::Timeout, {clock_ns + 1000000, PPF}}, {Event::Schedule, {4}},
        {Event::Invalidate, {0x1060, 32}}, {Event::Invalidate, {0x1080, 64}},
        {Event::Schedule, {3}},
        {Event::Service, {0x1090, 128}}, {Event::Schedule, {2}},
        {Event::Invalidate, {0x10a0, 256}}, {Event::Schedule, {1}},
        {Event::Invalidate, {0x10b0, 512}}, {Event::Read, {0x10b0, 512}},
        {Event::Schedule, {0}},
    };
    assert(event_count == std::size(expected));
    for (std::size_t index = 0; index < event_count; ++index) {
        if (events[index] != expected[index]) {
            std::fprintf(stderr, "GX event %zu differs (actual kind %d, expected kind %d)\n",
                         index, events[index].kind, expected[index].kind);
            return 1;
        }
    }
    pending_timeout();
    const Event completion{Event::Interrupt, {PPF}};
    assert(event_count == std::size(expected) + 1 && events[event_count - 1] == completion);
    if (during != 0) {
        std::fprintf(stderr, "GX drain made %u heap allocations\n", during);
        return 1;
    }
    std::puts("GX queue passed: FIFO operations and IRQs, delayed PPF, hold, scheduling, zero allocations");
}
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path(__file__).resolve().parents[1])
    args = parser.parse_args()
    root = args.root.resolve()
    sys.path[:0] = [str(root / 'tools'), str(root / 'tools/win')]
    import build3ds
    from test_vertex_cache import function

    source = (root / 'third_party/3dsrecomp/runtime/services/gsp.cpp').read_text(encoding='utf-8')
    irq = function(source, 'enum Irq') + ';'
    constants = next(line for line in source.splitlines() if line.startswith('constexpr u32 CPU_WRITE'))
    production = function(source, 'void gsp_process_gx()')
    with TemporaryDirectory(prefix='gsp-queue-') as temp:
        cpp = Path(temp) / 'gsp_queue.cpp'
        cpp.write_text('\n'.join([STUBS, irq, constants, KERNEL, production, TEST]), encoding='utf-8')
        exe = str(Path(temp) / ('gsp_queue' + build3ds.EXE))
        # Keep allocation counting observable even for short-lived production locals.
        subprocess.run(build3ds.HOST_CXX + ['-std=c++20', '-O0', '-Wall', '-Wextra', '-static',
                       str(cpp), '-lpthread', '-o', exe], check=True)
        return subprocess.run([exe]).returncode


if __name__ == '__main__':
    raise SystemExit(main())
