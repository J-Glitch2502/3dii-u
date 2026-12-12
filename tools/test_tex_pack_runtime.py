"""Exercise the production Wii U texture pack lookup, worker, and eviction on a host."""
import argparse
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True
from test_vertex_cache import function  # noqa: E402


STUBS = r'''
#include <algorithm>
#include <atomic>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <memory>
#include <new>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "tex_hash.h"
#include "tex_tile.h"

using u8 = uint8_t;
using u16 = uint16_t;
using u32 = uint32_t;
using u64 = uint64_t;

struct GX2Surface {
    u32 dim{}, width{}, height{}, depth{}, mipLevels{}, format{}, aa{}, use{}, tileMode{};
    u32 imageSize{}, mipmapSize{}, alignment = 256;
    void *image{}, *mipmaps{};
};
struct GX2Texture { GX2Surface surface; u32 viewNumMips{}, viewNumSlices{}, compMap{}; };
enum {
    GX2_SURFACE_DIM_TEXTURE_2D, GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8,
    GX2_SURFACE_FORMAT_UNORM_BC1, GX2_SURFACE_FORMAT_UNORM_BC3, GX2_AA_MODE1X,
    GX2_SURFACE_USE_TEXTURE, GX2_TILE_MODE_TILED_1D_THIN1, GX2_INVALIDATE_MODE_CPU_TEXTURE
};
void GX2CalcSurfaceSizeAndAlignment(GX2Surface *s) {
    assert(s->mipLevels == 1 && s->format == GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8);
    s->imageSize = textile::level_size(s->width, s->height, 4);
}
void GX2InitTextureRegs(GX2Texture *) {}
void GX2Invalidate(int, void *, u32) {}
void DCFlushRange(void *, u32) {}
namespace wiiu { void romfs_begin() {} void romfs_end() {} }
#define LOG(...) do {} while (0)

struct OSMutex {};
void OSLockMutex(OSMutex *) {}
void OSUnlockMutex(OSMutex *) {}
struct OSSemaphore { unsigned pending = 0; };
struct WorkerIdle {};
void OSWaitSemaphore(OSSemaphore *s) { if (!s->pending) throw WorkerIdle{}; --s->pending; }
void OSSignalSemaphore(OSSemaphore *s) { ++s->pending; }

static bool fail_probe, fail_alignment, probe_held;
static int probe_token;
static unsigned gpu_waits;
static void *retired_image;
static void *probe_memory(size_t) {
    assert(!probe_held);
    if (fail_probe) return nullptr;
    probe_held = true;
    return &probe_token;
}
static void *allocate_image(size_t, size_t bytes) {
    return fail_alignment ? nullptr : std::malloc(bytes);
}
static void free_memory(void *p) {
    if (p == &probe_token) {
        assert(probe_held);
        probe_held = false;
        return;
    }
    if (p == retired_image) assert(gpu_waits == 1 && "GPU must be done before releasing an old image");
    std::free(p);
}
static void wait_for_gpu() { ++gpu_waits; }

// Observe the production vector's actual deallocation, before the worker publishes completion.
static void (*on_delete)(void *);
void *operator new(size_t size) {
    if (void *p = std::malloc(size ? size : 1)) return p;
    throw std::bad_alloc{};
}
void operator delete(void *p) noexcept {
    if (on_delete) on_delete(p);
    std::free(p);
}
void operator delete(void *p, size_t) noexcept { ::operator delete(p); }
'''

RENDERER_STUBS = r'''
struct Tex {
    u32 addr{}, w = 32, h = 32, fmt = 0, levels = 1, hash{}, sample{};
    bool hash_stale = false;
    GX2Texture t{};
    texpack::Use pack;
};
static u64 st_flips = 1200, use_counter = 10;
static u32 guest[2][32 * 32]{};
static const u8 *pptr(u32 addr) { return reinterpret_cast<const u8 *>(guest[addr]); }
'''

TESTS = r'''
using namespace texpack;

static void run_worker() {
    try { worker(0, nullptr); } catch (const WorkerIdle &) {}
    assert(jobs.empty() && !wake.pending);
}
static Image &loaded(int n, u64 last_use) {
    auto &im = *(images[n] = std::make_unique<Image>());
    im.mem = textile::level_size(32, 32, 4);
    im.t.surface.image = std::malloc(im.mem);
    assert(im.t.surface.image);
    im.last_use = last_use;
    im.state = 3;
    in_memory += im.mem;
    return im;
}
static Tex game_texture(u32 addr, u32 white) {
    guest[addr][white] = ~0u;
    Tex e;
    e.addr = addr;
    u32 slices[SLICES];
    e.hash = hash_guest(pptr(addr), sizeof guest[addr], slices);
    e.sample = sample_guest(pptr(addr), sizeof guest[addr]);
    return e;
}
static void enter_pack(u32 addr) {
    entries.push_back({texhash::city64(pptr(addr), sizeof guest[addr]), 32, 32, 32, 32, 0, 0, 1, 0, 0, sizeof guest[addr], 0});
    shapes.insert(shape(32, 32, 0));
}
static void collisions() {
    auto first = game_texture(0, 2), second = game_texture(1, 33);
    assert(first.hash == second.hash && first.sample == second.sample && first.hash);
    assert(texhash::city64(pptr(0), sizeof guest[0]) != texhash::city64(pptr(1), sizeof guest[1]));
    enter_pack(1);
    GX2Texture *replacement = &loaded(0, 0).t;
    assert(shown_texture(first) == &first.t && jobs.size() == 1);
    run_worker();
    assert(shown_texture(first) == &first.t && first.pack.entry == NONE);
    assert(shown_texture(second) == &second.t && jobs.size() == 1 && "a different Use must do its own full lookup");
    run_worker();
    assert(shown_texture(second) == replacement && second.pack.entry == 0);
    assert(shown_texture(first) == &first.t && shown_texture(second) == replacement);
    assert(!first.pack.job && !second.pack.job && jobs.empty());
}

static Job *watched;
static const u8 *watched_bytes;
static bool released_before_refund;
static void release_observer(void *p) {
    if (p == watched_bytes) released_before_refund = waiting == sizeof guest[0] && !watched->done;
}
static void lookup_memory() {
    auto e = game_texture(0, 2);
    enter_pack(0);
    assert(shown_texture(e) == &e.t && e.pack.job && waiting == sizeof guest[0]);
    watched = e.pack.job.get();
    watched_bytes = watched->bytes.data();
    on_delete = release_observer;
    run_worker();
    on_delete = nullptr;
    assert(e.pack.job.get() == watched && watched->entry == 0 && watched->done && waiting == 0);
    assert(watched->bytes.capacity() == 0 && released_before_refund && "refund must follow real deallocation");
}

static void memory_pressure(bool probe) {
    auto &old = loaded(0, st_flips - 5);
    retired_image = old.t.surface.image;
    loaded(1, st_flips - 4);
    loaded(2, st_flips);
    const u32 before = in_memory;
    Image candidate;
    const Entry e{.tw = 32, .th = 32, .levels = 1};
    assert(before + sizeof guest[0] < LIMIT);
    fail_probe = probe;
    fail_alignment = !probe;
    for (unsigned i = 0; i < 32; ++i) assert(!make_room_for(candidate, e));
    assert(wanted == candidate.mem && !probe_held && in_memory == before && "repeated failures request bounded eviction");
    flip(st_flips, wait_for_gpu);
    assert(!wanted && gpu_waits == 1 && !images.count(0) && images.count(1) && images.count(2));
    assert(in_memory == before - candidate.mem);
    fail_probe = fail_alignment = false;
    retired_image = nullptr;
    assert(make_room_for(candidate, e) && !probe_held && in_memory == before);
    free_memory(candidate.t.surface.image);
}

static void renderer_clock() {
    Tex e;
    e.pack.entry = 0;
    auto &im = loaded(0, 0);
    assert(shown_texture(e) == &im.t);
    assert(im.last_use == st_flips && "replacement last_use must use the host flip clock");
}

int main(int argc, char **argv) {
    assert(argc == 2);
    file = std::tmpfile();
    assert(file);
    const std::string_view check = argv[1];
    if (check == "collision") collisions();
    else if (check == "worker memory") lookup_memory();
    else if (check == "spare probe") memory_pressure(true);
    else if (check == "aligned allocation") memory_pressure(false);
    else if (check == "renderer clock") renderer_clock();
    else return 2;
    std::fclose(file);
    return 0;
}
'''


def production_sources(port):
    source = (port / 'tex_pack.cpp').read_text(encoding='utf-8')
    header = (port / 'tex_pack.h').read_text(encoding='utf-8')
    backend = (port / 'gx2_backend.cpp').read_text(encoding='utf-8')
    # init() opens the console's pack path and starts an OS thread. The fixture
    # provides the pack and advances the same worker deterministically.
    pack = source[source.index('namespace texpack {'):].replace(function(source, 'void init() {'), '')
    hashes = backend[backend.index('constexpr u32 SLICES'):backend.index('// Expand the upload')]
    return '\n'.join((
        STUBS, header[header.index('namespace texpack {'):],
        '#define malloc probe_memory\n#define memalign allocate_image\n#define free free_memory',
        pack, '#undef free\n#undef memalign\n#undef malloc',
        RENDERER_STUBS, hashes, function(backend, 'u32 sample_guest('),
        function(backend, 'GX2Texture *shown_texture('), TESTS,
    )), backend


def check_clock_callers(backend):
    passed = True
    for call, position in (('texpack::find', -1), ('e.pack.changed', 0), ('texpack::flip', 0), ('texpack::trim', 0)):
        calls = re.findall(rf'\b{re.escape(call)}\(([^;]+)\);', backend)
        if len(calls) != 1 or calls[0].split(',')[position].strip() != 'st_flips':
            print(f'{call} must use st_flips: {calls}', flush=True)
            passed = False
    return passed


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path(__file__).resolve().parents[1])
    root = parser.parse_args().root.resolve()
    sys.path.insert(0, str(root / 'tools/win'))
    import build3ds

    port = root / 'port/wiiu'
    harness, backend = production_sources(port)
    with tempfile.TemporaryDirectory(prefix='3dii-tex-pack-') as directory:
        src, exe = Path(directory) / 'test.cpp', Path(directory) / ('test.exe' if os.name == 'nt' else 'test')
        src.write_text(harness, encoding='utf-8')
        link_flags = ['-static', '-lpthread'] if os.name == 'nt' else []
        subprocess.run([*build3ds.HOST_CXX, '-std=c++20', '-O1', '-I' + str(port), str(src), *link_flags, '-o', str(exe)], check=True)
        passed = check_clock_callers(backend)
        for check in ('collision', 'worker memory', 'spare probe', 'aligned allocation', 'renderer clock'):
            ok = subprocess.run([str(exe), check]).returncode == 0
            print(f'{"PASS" if ok else "FAIL"} {check}', flush=True)
            passed &= ok
    return 0 if passed else 1


if __name__ == '__main__':
    raise SystemExit(main())
