#include "mii_heads.h"

#include <coreinit/semaphore.h>
#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <malloc.h>

#include <cstdio>
#include <deque>
#include <mutex>

#include "mii_head.h"
#include "services/services.h"
#include "wiiu.h"

namespace wiiu::mii_heads {
namespace {
std::mutex mutex;
std::deque<Want> jobs;
std::vector<Head> done;
uint32_t list;         // counts up as a list closes: what was being drawn for that one is thrown away
bool tried, running;
OSSemaphore wake;

FILE *open_parts() {
    char name[256] = "fs:";  // (nn_save's lookup, from the reference save_mount keeps: wiiu.h)
    if (!shared_title_path(0x0005001b10056000ull, "FFLResHigh.dat", name + 3, sizeof name - 3) || name[3] != '/') return nullptr;
    return fopen(name, "rb");
}

int worker(int, void *) {
    FILE *file = nullptr;
    mii_head::Parts parts;
    uint32_t mine = 0, drawn = 0;
    bool opened = false;
    OSTime spent = 0;
    for (;;) {
        OSWaitSemaphore(&wake);
        for (;;) {
            Want job;
            bool any = false, other;
            {
                std::lock_guard<std::mutex> lock(mutex);
                other = mine != list;
                mine = list;
                if (!jobs.empty()) any = true, job = jobs.front(), jobs.pop_front();
            }
            if (other) {
                if (drawn) LOG("[mii] %u heads drawn in %u ms\n", drawn, (unsigned)OSTicksToMilliseconds(spent));
                if (file) fclose(file);
                file = nullptr;
                parts = {};
                opened = false;
                drawn = 0, spent = 0;
            }
            if (!any) break;
            if (!opened) {
                opened = true;
                file = open_parts();
                const bool ok = file && parts.open([&file](uint32_t at, void *to, uint32_t size) {
                    return !fseek(file, (long)at, SEEK_SET) && fread(to, 1, size, file) == size;
                });
                if (!ok) parts = {};
                LOG("[mii] the console's face parts: %s\n", ok ? "found" : file ? "not as expected" : "none");
            }
            const OSTime t = OSGetSystemTime();
            Head head{job.row, job.side, {}};
            if (parts.read) head.tex = mii_head::draw(parts, job.mii.data(), job.side);
            spent += OSGetSystemTime() - t;
            drawn += !head.tex.empty();
            std::lock_guard<std::mutex> lock(mutex);
            if (mine == list) done.push_back(std::move(head));
        }
    }
    return 0;
}
}  // namespace

void want(std::vector<Want> next) {
    if (!tried) {
        tried = true;
        OSInitSemaphore(&wake, 0);
        constexpr uint32_t STACK = 128 << 10;
        auto *t = (OSThread *)memalign(16, sizeof(OSThread));
        void *stack = t ? memalign(16, STACK) : nullptr;
        if (stack && OSCreateThread(t, worker, 0, nullptr, (uint8_t *)stack + STACK, STACK, 22, OS_THREAD_ATTRIB_AFFINITY_CPU0)) {
            OSSetThreadName(t, "mii heads");
            OSResumeThread(t);
            running = true;
        } else {
            free(stack);
            free(t);
        }
    }
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (running) {
            jobs.assign(next.begin(), next.end());
        } else {
            for (const Want &w : next) done.push_back({w.row, w.side, {}});
        }
    }
    if (running) OSSignalSemaphore(&wake);
}

bool take(Head &head) {
    std::lock_guard<std::mutex> lock(mutex);
    if (done.empty()) return false;
    head = std::move(done.front());
    done.erase(done.begin());
    return true;
}

void close() {
    if (!tried) return;
    {
        std::lock_guard<std::mutex> lock(mutex);
        jobs.clear();
        std::vector<Head>().swap(done);
        list++;
    }
    if (running) OSSignalSemaphore(&wake);
}
}  // namespace wiiu::mii_heads
